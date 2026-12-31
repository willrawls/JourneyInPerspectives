"""Portable, source-free editions of Journey in Perspectives."""
from datetime import datetime
from pathlib import Path
from zipfile import ZipFile, is_zipfile
from portable import Names, LINE
import json
import math
import os
import re
import shutil
import subprocess
import sys
import uuid

from interpret import read, extract

APP = Path(sys.executable if getattr(sys, "frozen", False) else __file__).with_name("JourneyInPerspectives.exe")
LIMIT = 256 * 1024 * 1024
LEGACY = "JourneyInPerspectives/1"
FORMAT = "JourneyInPerspectives/2"

def require(condition, message="Invalid or unsupported Journey package."):
    if not condition:
        raise ValueError(message)

def clean(value, limit=128):
    require(isinstance(value, str) and len(value) <= limit and "\0" not in value)
    return " ".join(value.split())

def sentence(text, word=""):
    pieces = re.split(r'(?<=[.!?])\s+|(?<=[.!?])(?=[A-Z])', " ".join(text.split()))
    part = next((p for p in pieces if word and word.casefold() in p.casefold()), pieces[0])
    return part if len(part)<=240 else part[:237].rsplit(" ",1)[0]+"…"

def weights(items):
    result = {}
    for key,num in items.items():
        require(type(num) in (int,float) and math.isfinite(num) and 0 <= num <= 1)
        result[clean(key)] = num
    return result

def public_rows(rows, manual, evidence, home=None):
    """Keep creation order for recording IDs. Only the last proof for a point can travel."""
    result = []
    latest = {}
    observations = iter(manual)
    budgets = {}
    def proof(item, owner, category, name):
        passage = clean(item.get("passage",""))
        ref = passage if re.fullmatch(r"\d+(\.\d+)?",passage) else ""
        record = dict(passage=ref,quote="")
        latest[owner,category,name] = (record,item.get("quote",""),ref)
        return record

    for row in rows:
        if "source" in row or "observations" in row:
            if "source" in row:
                require(home is not None)
                lines = [line.strip() for line in row["source"].split("\n") if line.strip()]
                derived = next(observations)
                require(len(lines)==len(derived))
                require(any("|" in line or len(line)>20 for line in lines),
                        "This text consists entirely of short source lines. Use distinct titles before sharing.")
                nodes = []
                for line,meta in zip(lines,derived):
                    title,sep,body = line.partition("|")
                    desc = sentence(body) if evidence and sep else ""
                    # A plain observation may itself be the whole input.
                    require(sep or meta["title"]!=line or len(lines)>1,
                            "Give a short one-line observation a distinct title before sharing.")
                    if desc==body.strip():
                        desc = ""
                    nodes.append(dict(title=meta["title"],mentions=meta["mentions"],
                                      description=desc or "Shared observation"))
            else:
                nodes=row["observations"]
                if home is not None:
                    next(observations)
            require(0<len(nodes)<=128)
            items = [dict(title=clean(n["title"],20),description=clean(n["description"],240) if evidence else "Shared observation",
                          mentions=[clean(t,160) for t in n["mentions"]]) for n in nodes]
            require(all("|" not in n["title"] and n["title"] for n in items))
            result.append(dict(base=clean(row["base"]),anchor=clean(row["anchor"],160),
                               explorerKey="You",observations=items))
            continue
        if "analysis" not in row and "terms" not in row:
            if "updateObserver" in row and row.get("deleted") is True:
                result.append(dict(updateObserver=clean(row["updateObserver"]),deleted=True))
                continue
            axes=row.get("axes",[])
            require(isinstance(axes,list) and len(axes)<=2048 and len(row["subjects"])<=2048)
            require(axes or row["subjects"])
            observer=dict(subjects=[clean(t,160) for t in row["subjects"]])
            if "updateObserver" in row:
                observer["updateObserver"]=clean(row["updateObserver"])
            else:
                observer.update(name=clean(row["name"]),base=clean(row["base"]))
            if "display" in row:
                observer["display"]=clean(row["display"])
            if axes:
                observer["axes"]=[clean(t,160) for t in axes]
            result.append(observer)
            continue
        owner = clean(row["collection"],80)
        require(owner and not os.path.isreserved(owner) and not any(c in owner for c in "/\\:") and owner not in (".",".."))
        out = dict(collection=owner)
        if "analysis" in row:
            g=row["analysis"]
            require(0<len(g["axes"])<=32 and 0<len(g["views"])<=32)
            axes,views=[],[]
            for a in g["axes"]:
                name=clean(a["name"],64)
                axes.append(dict(name=name,meaning=clean(a["meaning"],1200),related=clean(a["related"]),
                    links=[dict(target=clean(t["target"],160),why=clean(t.get("why",""),800)) for t in a["links"]],
                    proof=proof(a,owner,"axis",name)))
            for v in g["views"]:
                name=clean(v["name"],64)
                require(0<len(v["subjects"])<=2048)
                views.append(dict(name=name,base=clean(v["base"]),reading=clean(v["reading"],1800),
                    subjects=[clean(t,160) for t in v["subjects"]],proof=proof(v,owner,"view",name)))
            out["analysis"]=dict(summary=clean(g.get("summary",""),3000),axes=axes,views=views)
        if "terms" in row:
            out["terms"]=[]
            for t in row["terms"]:
                word=clean(t["term"],48)
                require(type(t["count"]) is int and 0<=t["count"]<=2**31-1)
                out["terms"].append(dict(term=word,count=t["count"],weights=weights(t["weights"]),
                    near=weights(t.get("near",{})),proof=proof(t,owner,"term",word)))
        result.append(out)

    if evidence:
        for (owner,kind,name),(record,quote,ref) in latest.items():
            excerpt=sentence(quote,name)
            if not excerpt:
                continue
            if home is not None:
                # Bound the aggregate even for a very short source. Never package originals.
                key=(owner,ref.split(".")[0])
                if key not in budgets:
                    budgets[key]=0
                    folder=home/"PerspectiveSources"/owner/"Originals"
                    if folder.is_dir() and ref and int(key[1])>0:
                        try:
                            path=sorted(folder.iterdir())[int(key[1])-1]
                            if path.is_file() and not path.is_symlink():
                                budgets[key]=len(extract(path))//5
                        except Exception:
                            pass
                    elif home.parent.name=="Imports":
                        budgets[key]=10000
                if budgets[key]<len(excerpt):
                    continue
                budgets[key]-=len(excerpt)
            record["quote"]=excerpt
    for row in result:
        graph=row.get("analysis",{})
        for item in graph.get("axes",[])+graph.get("views",[])+row.get("terms",[]):
            item.update(item.pop("proof"))
    return result

def journal(home,manual,evidence):
    file=home/"observers.jsonl"
    rows=[json.loads(x) for x in file.read_text(encoding="utf-8-sig").splitlines() if x.strip()] if file.exists() else []
    return public_rows(rows, manual, evidence,home)

def pages(path):
    """Read only printed lines from app reports, never attachments or active PDF objects."""
    from pypdf import PdfReader
    require(path.stat().st_size<=32*1024**2)
    pdf=PdfReader(path)
    result=[]
    for page in pdf.pages:
        lines=[]
        def line(text,cm,tm,font,size):
            if text.strip():
                face=str((font or {}).get("/BaseFont","")).lower()
                style="UI" if "segoe" in face or "→" in text else "Display" if "bold" in face else "Book"
                lines.append([round(cm[4]+tm[4],2),round(cm[5]+tm[5],2),round(size,2),clean(text,1600),style])
        page.extract_text(visitor_text=line)
        require(lines and lines[0][3].startswith("JOURNEY IN PERSPECTIVES"),"Only Journey PDFs can be included.")
        result.append(lines)
    return result

def print_pages(target,doc):
    from reportlab.pdfgen.canvas import Canvas
    from reportlab.pdfbase import pdfmetrics
    from reportlab.pdfbase.ttfonts import TTFont
    fonts=Path(os.environ["WINDIR"])/"Fonts"
    for name,file in [("Book","georgia.ttf"),("UI","segoeui.ttf"),("Display","georgiab.ttf")]:
        pdfmetrics.registerFont(TTFont(name,str(fonts/file)))
    c=Canvas(str(target),pagesize=(540,756))
    require(0<len(doc)<=1000)
    for lines in doc:
        require(0<len(lines)<=300 and lines[0][3].startswith("JOURNEY IN PERSPECTIVES"))
        c.setFillColorRGB(.994,.983,.953)
        c.rect(0,0,540,756,fill=1,stroke=0)
        for x,y,size,text,font in lines:
            require(0<=x<=540 and 0<=y<=756 and 5<=size<=32)
            text=clean(text,1600)
            require(font in ("UI","Display","Book"))
            size=min(size,(535-x)*size/max(.1,pdfmetrics.stringWidth(text,font,size)))
            c.setFont(font,size)
            c.setFillColor("#146D72" if font=="UI" else "#132C38")
            c.drawString(x,y,text)
        c.setStrokeColor("#C46932")
        c.line(58,59,482,59)
        c.showPage()
    c.save()

def safe_name(name,suffix):
    require(isinstance(name,str) and 0<len(name)<=180 and name.endswith(suffix)
            and not os.path.isreserved(name) and not any(c in name for c in "/\\:\0"))
    return name

def check_text(obj):
    text=json.dumps(obj,ensure_ascii=False,allow_nan=False)
    require(not re.search(r"(?i)(?:[a-z]:[\\/]|\\\\\\\\|sk-(?:proj-)?[a-z0-9_-]{18,})",text),
            "A local path or possible key was detected. Review the selected material.")
    return text.encode("utf-8")

def validate(folder):
    proc=subprocess.run([str(APP),"--validate-pack="+folder.name],creationflags=subprocess.CREATE_NO_WINDOW,timeout=90)
    require(proc.returncode==0,"The graph or a recording does not match this version of Journey.")

def unique_keys(pairs):
    result=dict(pairs)
    require(len(result)==len(pairs),"Duplicate field in Journey JSON.")
    return result

def image_key(label):
    # Fold ASCII case and whitespace exactly as Pictures::motif does.
    return re.sub(r"[ \t\r\n\f\v]+", " ", label.strip(" \t\r\n\f\v")).translate(
        str.maketrans("ABCDEFGHIJKLMNOPQRSTUVWXYZ", "abcdefghijklmnopqrstuvwxyz"))


def painting_name(label):
    value = 14695981039346656037
    encoded = image_key(label).encode("utf-16-le")
    for pos in range(0, len(encoded), 2):
        value = ((value ^ (encoded[pos] + 256 * encoded[pos + 1])) * 1099511628211) & 0xffffffffffffffff
    return f"paint-{value}.jpg"


def painting_labels(tables, network):
    labels = {"human silhouette horizon", "neural network lights"}
    for field in ("dimensions", "nodes"):
        labels.update(image_key(name) for name in tables.get(field, []) if len(name)<=128)
    for row in network:
        labels.update(image_key(t["term"]) for t in row.get("terms", []))
        labels.update(image_key(a["name"]) for a in row.get("analysis", {}).get("axes", []))
    return labels - {""}


def collect_paintings(home, tables, network, owners):
    import base64
    # Enumerate only the application's indexed filenames. Never walk Originals.
    folders = [home/"Paintings"] if home.parent.name=="Imports" else []
    if not folders:
        root = home/"PerspectiveSources"
        for owner in owners:
            folder=root/owner
            if not folder.is_symlink() and not folder.is_junction():
                folders.append(folder/"Paintings")
        folders.append(root/"Paintings")
    images={}
    total=0
    labels=painting_labels(tables,network)
    for folder in folders:
        if not folder.is_dir() or folder.is_symlink() or folder.is_junction():
            continue
        for key in sorted(labels-images.keys()):
            path=folder/painting_name(key)
            if not path.is_file() or path.is_symlink():
                continue
            size=path.stat().st_size
            require(0<size<=4*1024**2, "A cached painting exceeds the 4 MB image limit.")
            total+=4*((size+2)//3)
            require(total<LIMIT, "The paintings exceed the 256 MB package limit.")
            images[key]=base64.b64encode(path.read_bytes()).decode("ascii")
    return images


def restore_paintings(folder, manifest, rows):
    import base64
    from io import BytesIO
    from PIL import Image
    images=manifest.get("paintings",{})
    if not images:
        return
    allowed=painting_labels(manifest.get("names",{}),rows)
    require(isinstance(images,dict) and len(images)<=12000 and images.keys()<=allowed,
            "A painting is not associated with this graph.")
    target=folder/"Paintings"
    target.mkdir()
    for label,encoded in images.items():
        require(isinstance(encoded,str) and 0<len(encoded)<=5592408)
        try:
            raw=base64.b64decode(encoded,validate=True)
            require(len(raw)<=4*1024**2 and raw.endswith(b"\xff\xd9"))
            with Image.open(BytesIO(raw),formats=("JPEG",)) as im:
                require(im.size==(1536,768) and im.mode=="RGB")
                im.load()
            with (target/painting_name(label)).open("xb") as out:
                out.write(raw)
        except (OSError,ValueError,Image.DecompressionBombError) as exc:
            raise ValueError("The package contains an invalid panorama.") from exc


def read_package(path):
    require(path.stat().st_size<=LIMIT)
    if is_zipfile(path):
        with ZipFile(path) as z:
            entries=z.infolist()
            require(len(entries)<=1001 and sum(i.file_size for i in entries)<=LIMIT)
            require(z.getinfo("manifest.json").file_size<=32*1024**2)
            data=json.loads(z.read("manifest.json"),object_pairs_hook=unique_keys)
            require(data["format"]==LEGACY)
            names=data["journeys"]
            require(len(names)+1==len(entries) and len(set(z.namelist()))==len(entries))
            recordings=[(name,z.read(f"journeys/{i}.jip")) for i,name in enumerate(names)]
    else:
        data=json.loads(path.read_text(encoding="utf-8-sig"),object_pairs_hook=unique_keys)
        require(data["format"]==FORMAT,"Unsupported Journey JSON version.")
        require(len(data["journeys"])<=1000)
        names=Names(data["names"])
        recordings=[]
        for trip in data["journeys"]:
            recordings.append((trip["name"],"".join(names.restore_journey(trip)).encode("ascii")))
        data["bookmarks"]=names.restore_marks(data["bookmarks"])
        for report in data["reports"]:
            report["pages"]=[[[line[k] for k in LINE] for line in page] for page in report["pages"]]
    return data,recordings

def install(path,root,validator=validate,trial=False):
    folder=root/"Imports"/uuid.uuid4().hex
    folder.mkdir(parents=True)
    ready=False
    try:
        manifest,recordings=read_package(path)
        rows=public_rows(manifest["network"],[],True)
        require(len(rows)<=1000 and sum(len(r.get("terms",[]))+len(r.get("observations",[]))
                                        +len(r.get("analysis",{}).get("axes",[])) for r in rows)<=12000)
        with (folder/"observers.jsonl").open("x",encoding="utf-8") as f:
            for row in rows:
                f.write(check_text(row).decode("utf-8")+"\n")
        if recordings:
            (folder/"Journeys").mkdir()
        for name,blob in recordings:
            require(blob.startswith(b"JIP1 ") and re.fullmatch(rb"JIP1 [\d eE+.\r\n\t-]+",blob))
            with (folder/"Journeys"/safe_name(name,".jip")).open("xb") as f:
                f.write(blob)
        if manifest.get("bookmarks"):
            marks=manifest["bookmarks"]
            require(len(marks)<=16 and len(marks)%2==0 and all(len(x)<32768 and not any(c in x for c in "\r\n") for x in marks))
            (folder/"views.txt").write_text("\n".join(marks)+"\n",encoding="utf-8")
        restore_paintings(folder,manifest,rows)
        validator(folder)
        for item in manifest["reports"]:
            where=folder/"PDFs"
            where.mkdir(exist_ok=True)
            dest=where/safe_name(item["name"],".pdf")
            require(not dest.exists())
            print_pages(dest,item["pages"])
        if not trial:
            (folder/"edition.json").write_text(json.dumps({"name":path.stem}),encoding="utf-8")
        ready=True
        return folder
    finally:
        if trial or not ready:
            shutil.rmtree(folder)

def publish(home,root,manual,recordings,reports,evidence=True,bookmarks=True,validator=validate,tables=None,active=""):
    out=root/"Exports"
    out.mkdir(parents=True,exist_ok=True)
    dest=out/datetime.now().strftime("Journey %Y-%m-%d %H%M%S-%f.journey.json")
    tmp=dest.with_suffix(".part")
    marks=home/"views.txt"
    names=Names(tables or {})
    require(all(p.is_file() and not p.is_symlink() for p in recordings))
    require(sum(p.stat().st_size for p in recordings)<=LIMIT)
    network=journal(home,manual,evidence)
    journeys=[names.journey(p) for p in recordings]
    contents=dict(collections=list(dict.fromkeys(r["collection"] for r in network if "collection" in r)),
                  routes=[dict(title=Path(j["name"]).stem,
                               stops=[f"{v['observer']} → {v['point']}" for v in j["visits"]]) for j in journeys],
                  reports=[p.name for p in reports])
    data=dict(format=FORMAT,contents=contents,
              reports=[dict(name=p.name,pages=[[dict(zip(LINE,line)) for line in page] for page in pages(p)]) for p in reports],
              bookmarks=names.bookmarks(marks.read_text(encoding="utf-8").splitlines()) if bookmarks and marks.exists() else [],
              network=network,names=names.tables,journeys=journeys)
    check_text(data)
    owners=sorted(contents["collections"],key=lambda name:name!=active)
    data["paintings"]=collect_paintings(home,names.tables,network,owners)
    contents["paintingCount"]=len(data["paintings"])
    try:
        with tmp.open("x",encoding="utf-8",newline="\n") as f:
            json.dump(data,f,ensure_ascii=False,indent=2,allow_nan=False)
            f.write("\n")
        require(tmp.stat().st_size<=LIMIT,"Package exceeds 256 MB. Select fewer recordings or reports.")
        install(tmp,root,validator,trial=True)
        tmp.rename(dest)
        return dest
    finally:
        tmp.unlink(missing_ok=True)

def report_files(home):
    dirs=[home/"PDFs",home/"Story previews",home/"Interpret previews"]
    root=home/"PerspectiveSources"
    if root.exists():
        dirs += [root/"PDFs"]+[p/"PDFs" for p in root.iterdir() if (p/"Originals").is_dir()]
    for name in ("pdf-folder.json","story-folder.json","interpret-folder.json"):
        if (home/name).is_file():
            try:
                dirs.append(Path(read(home/name)["folder"]))
            except (OSError,ValueError,KeyError):
                pass
    return sorted({p for d in dirs if d.is_dir() and not d.is_symlink() and not d.is_junction() for p in d.glob("*.pdf")
                   if not p.is_symlink() and (p.name.startswith("Journey ") or d in [home/"PDFs",home/"Story previews",home/"Interpret previews"])})

def main(mode,session):
    import tkinter as tk
    from tkinter import filedialog, ttk
    import journey_ui as messagebox
    from tkinter.scrolledtext import ScrolledText
    home=session.parent
    root=Path(os.environ["LOCALAPPDATA"])/"JourneyInPerspectives"/"PerspectiveSources"
    info=read(session)
    manual=info["observations"]
    session.unlink()
    win=tk.Tk()
    messagebox.theme(win)
    win.title("Export a Journey package" if mode=="export" else "Import and open libraries")
    win.attributes("-topmost",True)
    win.geometry("750x555")
    def failure(kind,exc,tb):
        messagebox.showerror("Sharing",str(exc) if isinstance(exc,(ValueError,OSError)) else
            "Could not read the package or library. Check the format and try again.",parent=win)
    win.report_callback_exception=failure
    # Reserve both action rows before packing the flexible content.
    actions=ttk.Frame(win,name="actions",padding=(14,0,14,12))
    actions.pack(side="bottom",fill="x")
    columns=3 if mode=="export" else 2
    for column in range(columns):
        actions.columnconfigure(column,weight=1,uniform="buttons")
    body=ttk.Frame(win,padding=(18,18,18,0))
    body.pack(fill="both",expand=True)
    def label(text,title=False):
        ttk.Label(body,text=text,wraplength=675,font=("Segoe UI",15 if title else 10)).pack(anchor="w",pady=(0,8))
    def listing(multiple):
        line=ttk.Frame(body)
        line.pack(fill="both",expand=True,pady=6)
        items=tk.Listbox(line,selectmode="multiple" if multiple else "browse",exportselection=False,
                         font=("Segoe UI",11),height=6,activestyle="none")
        bar=ttk.Scrollbar(line,command=items.yview)
        items.configure(yscrollcommand=bar.set)
        items.pack(side="left",fill="both",expand=True)
        bar.pack(side="right",fill="y")
        return items
    def button(text,action):
        row,column=divmod(len(actions.winfo_children()),columns)
        ttk.Button(actions,text=text,command=action).grid(
            row=row,column=column,sticky="ew",padx=4,pady=4)
    if mode=="export":
        label("Export a readable JSON copy",True)
        label("All linked node sets, dimensions, cached paintings and perspectives travel together to keep replay IDs intact. Click recordings and reports below to include or remove them. Reports can contain names and quoted text.")
        evidence=tk.BooleanVar(value=True)
        marks=tk.BooleanVar(value=False)
        ttk.Checkbutton(body,text="Include short supporting sentences from sources",variable=evidence).pack(anchor="w")
        ttk.Checkbutton(body,text="Include my bookmarks",variable=marks).pack(anchor="w")
        items=listing(True)
        recordings=home/"Journeys"
        scope=info.get("journeyFolder")
        if scope:
            require(re.fullmatch(r"collection-[0-9]+",scope))
        files=sorted((recordings/scope if scope else recordings).glob("*.jip"))
        earlier=sorted(recordings.glob("*.jip")) if scope else []
        def add(p):
            if p not in files:
                files.append(p)
                items.insert("end","PDF       "+p.name)
        for p in files:
            items.insert("end","Replay   "+p.stem)
        items.select_set(0,"end")
        for p in earlier:
            files.append(p)
            items.insert("end","Earlier   "+p.stem)
        for p in report_files(home):
            add(p)
        label("Source files, the sketch photo, settings and keys stay on this device. Review names and text before distributing. Nothing is uploaded.")
        def selected(ext):
            return [files[i] for i in items.curselection() if files[i].suffix.lower()==ext]
        def more():
            for name in filedialog.askopenfilenames(parent=win,title="Add Journey reports",filetypes=[("Journey PDF","*.pdf")]):
                add(Path(name))
                i=files.index(Path(name))
                items.select_set(i)
                items.see(i)
        def preview():
            rows=journal(home,manual,evidence.get())
            content=["RECORDINGS"]+[p.name for p in selected(".jip")]
            if marks.get() and (home/"views.txt").exists():
                content+=["BOOKMARKS",(home/"views.txt").read_text(encoding="utf-8")]
            for p in selected(".pdf"):
                content+=[p.name]+[line[3] for page in pages(p) for line in page]
            content+=["NETWORK",json.dumps(rows,indent=2,ensure_ascii=False)]
            check_text(content)
            dialog=tk.Toplevel(win)
            messagebox.decorate(dialog)
            dialog.title("Review package text")
            dialog.attributes("-topmost",True)
            text=ScrolledText(dialog,wrap="word",width=92,height=32)
            text.pack(fill="both",expand=True)
            text.insert("end","\n".join(content))
            text.config(state="disabled")
        def export():
            if not messagebox.askokcancel("Export package", f"Include the linked graph and its cached paintings, {len(selected('.jip'))} recordings and {len(selected('.pdf'))} reports?\n\nReports keep their printed text, including any personal names and quotations. Review the text before sharing.",parent=win):
                return
            dest=publish(home,root,manual,selected(".jip"),selected(".pdf"),evidence.get(),marks.get(),tables=info["names"],active=info.get("activeCollection",""))
            if messagebox.askyesno("Export saved",f"{dest}\n\nShow the package in Explorer?",parent=win):
                os.startfile(dest.parent)
            win.destroy()
        button("Review text",preview)
        button("Add PDFs…",more)
        button("Select all",lambda:items.select_set(0,"end"))
        button("Clear",lambda:items.select_clear(0,"end"))
        button("Export JSON",export)
    else:
        label("Imported libraries",True)
        label("Choose a Journey JSON or older .jipack file to install a separate copy, or reopen a library below. Your personal network and recordings stay in place.")
        items=listing(False)
        libraries=[]
        for f in sorted((root/"Imports").glob("*/edition.json"),key=lambda p:p.stat().st_mtime,reverse=True):
            if not re.fullmatch("[a-f0-9]{32}",f.parent.name):
                continue
            libraries.append(f.parent)
            items.insert("end",read(f)["name"]+"    ·    "+str(len(list((f.parent/"PDFs").glob("*.pdf"))))+" PDFs")
        if libraries:
            items.select_set(0)
        def open_library(folder):
            subprocess.Popen([str(APP),"--edition="+folder.name])
            win.destroy()
        def pick():
            filename=filedialog.askopenfilename(parent=win,title="Open a Journey package",
                initialdir=root/"Exports" if (root/"Exports").is_dir() else Path.home()/"Downloads",
                filetypes=[("Journey files",("*.json","*.jipack"))])
            if filename:
                folder=install(Path(filename),root)
                items.insert(0,Path(filename).stem+"    ·    "+str(len(list((folder/"PDFs").glob("*.pdf"))))+" PDFs")
                libraries.insert(0,folder)
                items.select_clear(0,"end")
                items.select_set(0)
                if messagebox.askyesno("Imported","The library passed validation. Open it in a separate window?",parent=win):
                    open_library(folder)
        def current(pdfs=False):
            if not items.curselection():
                return
            folder=libraries[items.curselection()[0]]
            if not pdfs:
                open_library(folder)
            elif (folder/"PDFs").is_dir():
                os.startfile(folder/"PDFs")
            else:
                messagebox.showinfo("Reports","This library has no PDF reports.",parent=win)
        items.bind("<Double-Button-1>",lambda e:current())
        button("Choose package…",pick)
        button("Open library",current)
        button("Show PDFs",lambda:current(True))
    button("Close",win.destroy)
    win.update_idletasks()
    win.minsize(max(610,actions.winfo_reqwidth()),max(420,actions.winfo_reqheight()+260))
    win.bind("<Escape>",lambda e:win.destroy())
    win.mainloop()

if __name__=="__main__":
    main(sys.argv[1],Path(sys.argv[2]))
