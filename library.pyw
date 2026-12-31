"""Journey in Perspectives • local library window, launched by F6."""
import base64
import ctypes
import json
import os
from pathlib import Path
from queue import Queue, Empty
import sys
import threading
import tkinter as tk
from tkinter import filedialog, ttk
import journey_ui as messagebox, journey_ui as simpledialog
from tkinter.scrolledtext import ScrolledText
from library_key import machine_key

from terms import index_terms
from interpret import init_log, log, options, TOKEN, MODEL, Reading, excerpts, analyze, chunks, collect, read, save


def machine_prompt():
    # Only this fixed dialog runs elevated. The secret never travels in arguments.
    script = r"""
Add-Type -AssemblyName System.Windows.Forms
$f = New-Object Windows.Forms.Form
$f.Text = 'Set JIP_CHATGPT_TOKEN for all Windows users'
$f.BackColor=[Drawing.Color]::FromArgb(11,20,34)
$f.ForeColor=[Drawing.Color]::FromArgb(233,244,255)
$f.Width=520
$f.Height=195
$f.StartPosition='CenterScreen'
$l=New-Object Windows.Forms.Label
$l.Text='All users on this PC can read this API key. Saving replaces any existing machine value.'
$l.SetBounds(16,10,470,40)
$t=New-Object Windows.Forms.TextBox
$t.BackColor=[Drawing.Color]::FromArgb(18,36,58)
$t.ForeColor=$f.ForeColor
$t.UseSystemPasswordChar=$true
$t.SetBounds(16,56,470,28)
$b=New-Object Windows.Forms.Button
$b.BackColor=[Drawing.Color]::FromArgb(35,64,90)
$b.FlatStyle='Flat'
$b.Text='Save system key'
$b.SetBounds(300,96,182,32)
$b.DialogResult='OK'
$f.Controls.AddRange(@($l,$t,$b))
$f.TopMost=$true
if ($f.ShowDialog() -eq 'OK' -and $t.Text.Trim() -match '^[!-~]+$') {
    try {
        [Environment]::SetEnvironmentVariable('JIP_CHATGPT_TOKEN',$t.Text.Trim(),'Machine')
        [Windows.Forms.MessageBox]::Show('Saved. Select the system key in Journey.')
    } catch { [Windows.Forms.MessageBox]::Show('Unable to update the machine setting.') }
}
"""
    exe = Path(os.environ["SystemRoot"]) / "System32/WindowsPowerShell/v1.0/powershell.exe"
    args = "-NoProfile -STA -WindowStyle Hidden -EncodedCommand " + base64.b64encode(script.encode("utf-16le")).decode()
    result = ctypes.windll.shell32.ShellExecuteW(None, "runas", str(exe), args, None, 0)
    if result <= 32:
        messagebox.showwarning("Settings", "System key setup was cancelled or unavailable.")


def describe(graph):
    lines = [graph["summary"], "\nDIMENSIONS"]
    for a in graph["axes"]:
        lines += ["\n" + a["name"] + "   /   " + a["related"], a["meaning"]]
        lines.extend("  → " + l["target"] + "   " + l["why"] for l in a["links"])
        lines.append(f'  [{a["passage"]}] “{a["quote"]}”')
    lines.append("\nPERSPECTIVES")
    for v in graph["views"]:
        lines += ["\n" + v["name"] + "   /   " + v["base"], v["reading"],
                  "  → " + ", ".join(v["subjects"]), f'  [{v["passage"]}] “{v["quote"]}”']
    return "\n".join(lines)


class Library:
    def __init__(self, root, session):
        self.root, self.session = root, session
        self.home = session.parent
        self.library = self.home / "PerspectiveSources"
        self.library.mkdir(exist_ok=True)
        self.catalog = read(session)
        self.active=self.catalog.pop("activeCollection","")
        self.settings = self.home / "analysis-settings.json"
        config=read(self.settings) if self.settings.exists() else {}
        self.mode=tk.StringVar(value=config.get("mode","Environment"))
        self.model=tk.StringVar(value=config.get("model",MODEL))
        self.effort=tk.StringVar(value=config.get("effort","low"))
        self.used={}
        self.reread=tk.BooleanVar(value=False)
        self.events = Queue()
        self.draft = None
        root.title("Journey in Perspectives   /   Source library")
        root.geometry("900x675")
        root.minsize(780,560)
        root.iconbitmap(str(Path(__file__).with_name("Journey.ico")))
        root.configure(bg="#0b1422")
        messagebox.theme(root)
        def row():
            f=tk.Frame(root,bg="#0b1422")
            f.pack(fill="x",padx=20,pady=6)
            return f
        def button(frame,text,fn):
            b=ttk.Button(frame,text=text,command=fn)
            b.pack(side="left",padx=4)
            return b
        tk.Label(row(), text="Collections",font=("Segoe UI",19,"bold"),
                 fg="#81e5f2",bg="#0b1422").pack(side="left")
        f=row()
        self.choice=ttk.Combobox(f,state="readonly",width=19)
        self.choice.pack(side="left",expand=True,fill="x")
        self.choice.bind("<<ComboboxSelected>>",self.show)
        self.explore=button(f,"Explore latest",self.open_saved)
        f=row()
        self.new=button(f,"New collection",lambda:self.add(True))
        self.addfile=button(f,"Add files",lambda:self.add(False))
        button(f,"Open folder",lambda:os.startfile(self.library/self.choice.get()))
        f=row()
        tk.Label(f,text=TOKEN,bg="#0b1422",fg="#c8def0").pack(side="left")
        mode=ttk.Combobox(f,state="readonly",textvariable=self.mode,width=17,
                          values=["Environment","Ask each time","System key"])
        mode.pack(side="left",padx=8)
        mode.bind("<<ComboboxSelected>>",lambda e:self.configure_model())
        button(f,"Set system key…",machine_prompt)
        button(f,"Open log",lambda:os.startfile(self.home/"analysis.log"))
        f=row()
        tk.Label(f,text="Model",bg="#0b1422",fg="#efc98a").pack(side="left")
        models=ttk.Combobox(f,textvariable=self.model,width=23,
                            values=[MODEL,"gpt-6.2-sol","gpt-5.4-mini","gpt-4.1-mini"])
        models.pack(side="left",padx=6)
        models.bind("<<ComboboxSelected>>",lambda e:self.effort.set("low" if self.model.get()==MODEL else "auto"))
        tk.Label(f,text="Effort",bg="#0b1422",fg="#efc98a").pack(side="left")
        ttk.Combobox(f,textvariable=self.effort,state="readonly",width=9,
                     values=["auto","low","medium","high"]).pack(side="left",padx=6)
        button(f,"Save settings",lambda:self.configure_model(True))
        ttk.Checkbutton(f,text="Reread files",variable=self.reread).pack(side="left",padx=4)
        self.status=tk.StringVar()
        tk.Label(row(),textvariable=self.status,fg="#efc98a",bg="#0b1422",anchor="w").pack(fill="x")
        f=row()
        self.run=button(f,"Analyze / refine",self.start)
        self.apply=button(f,"Apply and explore",self.commit)
        button(f,"Close",root.destroy)
        self.passes=ttk.Combobox(f,state="readonly",width=21)
        self.passes.pack(side="right")
        self.passes.bind("<<ComboboxSelected>>",self.inspect)
        self.text=ScrolledText(root,wrap="word",bg="#101f32",fg="#e0f0ff",font=("Segoe UI",11),
                               relief="flat",padx=16,pady=12)
        self.text.pack(fill="both",expand=True,padx=20,pady=12)
        self.refresh()
        self.poll_id=root.after(100,self.poll)
        root.bind("<Destroy>",lambda e:root.after_cancel(self.poll_id) if e.widget==root else None)

    def configure_model(self,notify=False):
        try:
            model=self.model.get().strip()
            effort=self.effort.get()
            options(model,effort)
            save(self.settings,dict(mode=self.mode.get(),model=model,effort=effort))
            if notify:
                self.status.set(f"Saved {model}   /   {effort} effort")
            return dict(model=model,effort=effort)
        except (ValueError,OSError) as exc:
            messagebox.showerror("Settings",str(exc))
            return None

    def refresh(self, name=None):
        choices=sorted(p.name for p in self.library.iterdir() if (p/"Originals").is_dir())
        self.choice["values"]=choices
        self.choice.set(name or (self.active if self.active in choices else choices[0] if choices else ""))
        self.show()

    def open_saved(self):
        if self.choice.get():
            save(self.session.with_suffix(".result"),dict(exploreCollection=self.folder.name))
            self.root.destroy()

    def add(self, new):
        name=self.choice.get()
        if new or not name:
            name=simpledialog.askstring("New collection","Name this source folder",parent=self.root)
            if not name:
                return
            name=name.strip()
            if name.casefold() in {"imports","exports","pdfs"} or any(
                    item.name.casefold()==name.casefold() for item in self.library.iterdir()):
                messagebox.showerror("Collections","That name is already in use. Choose another name.",parent=self.root)
                return
            try:
                self.refresh(collect(self.library,name,[]).name)
                # Closing after creation selects the new, empty recording shelf.
                save(self.session.with_suffix(".result"),dict(exploreCollection=self.folder.name))
            except (ValueError,OSError) as exc:
                messagebox.showerror("Collections",str(exc),parent=self.root)
            return
        files=filedialog.askopenfilenames(parent=self.root,filetypes=[("Books and text","*.txt *.md *.docx *.pdf")])
        if files:
            try:
                folder=collect(self.library,name,files)
                self.refresh(folder.name)
            except Exception as exc:
                self.refresh(name)
                messagebox.showerror("Adding files",f"{exc}\nSelect the same files again to resume the copy.")

    def display(self, text):
        self.text.configure(state="normal")
        self.text.delete("1.0","end")
        self.text.insert("end",text)
        self.text.configure(state="disabled")

    def inspect(self,event=None):
        index=self.passes.current()
        if index<0:
            return
        if index==len(self.history):
            self.display(self.files+"\n\n"+describe(self.draft))
            self.apply.configure(state="normal")
        else:
            entry=self.history[index]
            self.apply.configure(state="disabled")
            self.display(entry.get("files","")+"\n\n"+entry.get("model","Earlier analysis")+
                         "   /   "+entry.get("effort","auto")+"\n\n"+describe(entry["analysis"]))

    def show(self, event=None):
        self.reading=None
        self.run.configure(text="Analyze / refine")
        self.reread.set(False)
        self.draft=None
        self.apply.configure(state="disabled")
        self.prior={}
        self.history=[]
        self.explore.configure(state="disabled")
        self.passes.set("")
        self.passes["values"]=[]
        self.folder=self.library/self.choice.get()
        self.run.configure(state="normal" if self.choice.get() else "disabled")
        self.status.set("Add a book or group related files under one name.")
        if not self.choice.get():
            self.display("Choose New collection, then Add files to include a book or document.\n\n"
                         "Analyze reads every file in the collection. Review the proposed links, "
                         "then apply them to the network. Run again to reconsider earlier interpretations.")
            return
        journal=self.home/"observers.jsonl"
        count=0
        prior_files=""
        if journal.exists():
            for line in journal.read_text(encoding="utf-8").splitlines():
                try:
                    entry=json.loads(line)
                except ValueError:
                    continue
                # Term-only updates share the collection name but are not readings.
                if not isinstance(entry,dict) or entry.get("collection")!=self.folder.name:
                    continue
                if isinstance(entry.get("analysis"),dict):
                    self.history.append(entry)
                    self.prior=entry["analysis"]
                    prior_files=entry.get("files","")
                    count+=1
        self.explore.configure(text="Explore latest" if count else "Use collection",state="normal")
        self.passes["values"]=[f"Pass {i+1}" for i in range(count)]
        if count:
            self.passes.current(count-1)
        names=sorted((self.folder/"Originals").iterdir())
        self.status.set(f"{len(names)} files    /    {count} applied passes    /    Evidence labels use file.passage")
        if not names:
            self.run.configure(state="disabled")
            self.status.set("Empty collection. Choose Add files to include books or documents.")
        self.files="\n".join(f"{i}.  {p.name}" for i,p in enumerate(names,1))
        self.display(self.files+"\n\n"+("Last applied reading\n"+prior_files+"\n\n"+describe(self.prior)
                     if self.prior else "Ready for a first reading."))

        if names:
            try:
                self.reading=Reading(self.folder,self.catalog,self.prior,count)
            except OSError as exc:
                self.status.set(f"Cannot check files. {exc}")
                return
            saved=self.reading.data
            if "terms" in saved:
                self.review(saved["graph"],saved["terms"])
            elif saved:
                self.run.configure(text="Resume analysis")
                self.status.set("Resume   /   "+saved["stage"]+"   /   Completed work is saved.")
            elif not count and any((self.folder/"Excerpts").glob("*.json")):
                self.run.configure(text="Resume analysis")
                self.status.set("Saved excerpts found. Resume to verify them against the current files.")

    def start(self):
        if not self.reading:
            self.show()
            if not self.reading:
                return
        self.fresh = self.reread.get()
        self.local = "graph" in self.reading.data and "terms" not in self.reading.data and not self.fresh
        self.settings_used = self.reading.data["settings"] if self.local else self.configure_model()
        if not self.settings_used:
            return
        for w in [self.run,self.apply,self.new,self.explore,self.addfile,self.choice,self.passes]:
            w.configure(state="disabled")
        self.status.set("Checking saved progress...")
        self.background(self.prepare)

    def background(self, operation):
        def work():
            try:
                self.events.put(operation())
            except Exception as exc:
                log.error("Analysis stopped type=%s",type(exc).__name__)
                self.events.put(exc)
        threading.Thread(target=work,daemon=True).start()

    def prepare(self):
        self.reading.check()
        if not self.reading.data:
            self.reading.begin()
        def extraction(stage):
            if self.reading.data["stage"].startswith(("Reading files", "Checking file", "Local OCR", "Reading PDF")):
                self.reading.update(stage=stage)
            self.events.put(stage)
        parts = chunks(self.folder, extraction)
        self.reading.check()
        if self.local:
            return self.reading.finish(parts, self.events.put)
        missing = 0
        if len(parts)>1 or len(next(iter(parts.values())))>3000:
            resume_fresh = self.reading.data.get("fresh") and "terms" not in self.reading.data
            for text in parts.values():
                if self.fresh or not excerpts(self.folder/"Excerpts", text, **self.settings_used,
                                              fresh=resume_fresh, reading=self.reading)[1]:
                    missing += 1
        return dict(parts=parts, missing=missing)

    def confirm(self, parts, missing):
        settings = self.settings_used
        if not messagebox.askokcancel("Analyze with OpenAI",
                f"{settings['model']} ({settings['effort']})   /   {len(parts)} passages\n"
                f"{missing} need excerpt analysis. Verified work is reused unless you chose Reread files.\n\n"
                f"Send source text ({sum(map(len,parts.values())):,} characters in the collection), "
                "excerpts, network names, links and prior analysis to OpenAI? "
                f"Up to {missing*2+2} API calls including possible corrections. "
                "API charges apply. Only continue with material you may share."):
            return False
        mode=self.mode.get()
        if mode=="Ask each time":
            key=simpledialog.askstring("OpenAI","API key for this pass only",show="*",parent=self.root)
        elif mode=="System key":
            key=machine_key()
        else:
            key=os.environ.get(TOKEN) or machine_key()
        if not key or not key.strip():
            messagebox.showinfo("API key","Choose Ask each time or Set system key, then select System key.")
            return False
        self.reread.set(False)
        def work():
            self.reading.begin(self.fresh)
            analyze(key.strip(),parts,self.catalog,self.prior,self.events.put,**settings,
                    cache=self.folder/"Excerpts",reading=self.reading)
            return self.reading.finish(parts,self.events.put)
        self.background(work)
        return True

    def review(self, graph, terms):
        self.draft,self.terms=graph,terms
        self.used=self.reading.data["settings"]
        self.run.configure(text="Analyze again")
        self.passes["values"]=[f"Pass {i+1}" for i in range(len(self.history))]+["Proposed revision"]
        self.passes.current(len(self.history))
        self.status.set("Saved proposal. Review this revision before applying it.")
        self.display(self.files+"\n\n"+describe(self.draft)+"\n\nSource terms\n"+", ".join(t["term"] for t in self.terms))
        self.apply.configure(state="normal")

    def poll(self):
        try:
            result=self.events.get_nowait()
            # Drain progress bursts without delaying completion behind hundreds of pages.
            while isinstance(result,str):
                self.status.set(result)
                result=self.events.get_nowait()
            if isinstance(result,dict):
                try:
                    if self.confirm(**result):
                        return
                except Exception as exc:
                    result=exc
            for w in [self.run,self.new,self.addfile,self.explore]:
                w.configure(state="normal")
            self.choice.configure(state="readonly")
            self.passes.configure(state="readonly")
            if isinstance(result,tuple):
                self.review(*result)
            else:
                self.show()
                if isinstance(result,Exception):
                    messagebox.showerror("Analysis",str(result) if isinstance(result,(ValueError,OSError))
                                         else "Unable to complete analysis. Check the source and connection.")
        except Empty:
            pass
        finally:
            self.poll_id=self.root.after(100,self.poll)

    def commit(self):
        record=dict(collection=self.folder.name,analysis=self.draft,terms=getattr(self,"terms",[]),files=self.files,**self.used)
        from uuid import uuid4
        try:
            self.reading.check()
            identifier=self.reading.data.get("id") or uuid4().hex
            save(self.folder/("pass-"+identifier+".json"),record)
            save(self.session.with_suffix(".result"),record)
        except (OSError,ValueError) as exc:
            messagebox.showerror("Apply revision",str(exc))
            return
        log.info("Submitted revision for native import")
        self.root.destroy()


if __name__=="__main__":
    if getattr(sys, "frozen", False):
        # Native launches supply a script path. Dispatch only bundled code.
        tool = Path(sys.argv.pop(1)).name
        if tool == "node_pictures.py":
            import node_pictures
            sys.exit(node_pictures.main(Path(sys.argv[1])))
        import updates
        if tool == "--updates":
            sys.exit(updates.startup(int(sys.argv[1]),int(sys.argv[2])))
        import story
        import sharing
        if tool == "--self-test":
            import pypdf
            from reportlab.pdfgen.canvas import Canvas
            root = tk.Tk()
            root.withdraw()
            root.iconbitmap(str(Path(__file__).with_name("Journey.ico")))
            root.destroy()
            sys.exit(0 if sharing.APP.is_file() else 1)
        if tool == "story.py":
            sys.exit(story.main(Path(sys.argv[1])))
        if tool == "sharing.py":
            sys.exit(sharing.main(sys.argv[1], Path(sys.argv[2])))
        if tool != "library.pyw":
            sys.exit(2)
    session=Path(sys.argv[1])
    init_log(session.parent)
    log.info("Library opened")
    def failure(kind,exc,tb):
        import traceback
        frame=traceback.extract_tb(tb)[-1]
        log.error("Library exception %s at %s line %d",kind.__name__,frame.name,frame.lineno)
        messagebox.showerror("Source library","The operation failed. See analysis.log for diagnostic details.")
    sys.excepthook=failure
    app=tk.Tk()
    app.report_callback_exception=failure
    library=Library(app,session)
    app.mainloop()
