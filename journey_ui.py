"""Shared dark panels, questions and notices for the desktop helpers."""
import ctypes
from pathlib import Path
from tkinter import ttk
import tkinter as tk

BG, PANEL, TEXT, CYAN, GOLD = "#0b1422", "#12243a", "#e9f4ff", "#67def1", "#f3c481"


def theme(root):
    root.configure(bg=BG)
    root.option_add("*Font", "{Segoe UI} 10")
    for widget in ("Listbox","Text","Entry"):
        for option,color in dict(background=PANEL,foreground=TEXT,selectBackground="#285976",
                                 selectForeground="white",insertBackground=CYAN).items():
            root.option_add(f"*{widget}.{option}",color)
    style = ttk.Style(root)
    style.theme_use("clam")
    style.configure(".",background=BG, foreground=TEXT,fieldbackground=PANEL,
                    font=("Segoe UI",10),bordercolor="#284861",lightcolor=BG,darkcolor=BG,
                    arrowcolor=CYAN,insertcolor=CYAN)
    style.configure("TButton",background="#23405a",padding=(11,6),borderwidth=0)
    style.configure("Primary.TButton",background="#126377",foreground="white")
    style.configure("TCheckbutton",indicatorbackground=PANEL,indicatorforeground=CYAN)
    style.configure("Horizontal.TProgressbar",background=CYAN,troughcolor=PANEL)
    for name in ("TButton","TCheckbutton","TCombobox"):
        style.map(name,background=[("active","#315977")],foreground=[("disabled","#8699ab"),("readonly",TEXT)],
                  fieldbackground=[("readonly",PANEL)])
    decorate(root)


def decorate(win):
    win.configure(bg=BG)
    try:
        win.iconbitmap(str(Path(__file__).with_name("Journey.ico")))
        dark = ctypes.c_int(1)
        handle = ctypes.c_void_p(int(win.wm_frame(), 0))
        ctypes.windll.dwmapi.DwmSetWindowAttribute(handle,20,ctypes.byref(dark),4)
    except (OSError,tk.TclError,ValueError):
        pass


def panel(title, message, parent=None, *, buttons=("OK",), kind="", initialvalue="", show=None):
    parent = parent or tk._default_root
    own = parent is None
    if own:
        parent=tk.Tk()
        parent.withdraw()
        theme(parent)
    win=tk.Toplevel(parent)
    win.withdraw()
    win.title(title)
    win.attributes("-topmost", True)
    if parent.winfo_viewable():
        win.transient(parent)
    decorate(win)
    win.columnconfigure(0,weight=1)
    win.rowconfigure(2,weight=1)
    ttk.Label(win,text=title,font=("Segoe UI",16,"bold"),foreground=CYAN).grid(
        row=0,column=0,sticky="w",padx=22,pady=(18,8))
    long = len(message)>490 or message.count("\n")>9
    if long:
        from tkinter.scrolledtext import ScrolledText
        info=ScrolledText(win,wrap="word",width=68,height=12,relief="flat",padx=10,pady=8)
        info.insert("1.0",message)
        info.configure(state="disabled")
    else:
        info=ttk.Label(win,text=message,wraplength=min(580,win.winfo_screenwidth()-110))
    info.grid(row=1,column=0,sticky="nsew",padx=22,pady=(0,10))
    actions=ttk.Frame(win)
    actions.grid(row=3,column=0,sticky="ew",padx=22,pady=(10,18))
    hint=ttk.Label(actions,foreground=GOLD)
    hint.pack(side="left")
    result=None
    field=None
    if kind=="question":
        from tkinter.scrolledtext import ScrolledText
        field=ScrolledText(win,wrap="word",height=8,width=67,undo=True,relief="flat",
                           highlightthickness=1,highlightcolor=CYAN,highlightbackground="#335573",
                           font=("Segoe UI",11),padx=12,pady=10)
        field.insert("1.0",initialvalue)
        field.mark_set("insert","end-1c")
        def update_count(*_):
            count=len(field.get("1.0","end-1c"))
            hint.configure(text=f"{count} / 2000    Ctrl+Enter to continue")
            accept.configure(state="normal" if 0<count<=2000 else "disabled")
            field.edit_modified(False)
        field.bind("<<Modified>>",update_count)
    elif kind=="entry":
        field=ttk.Entry(win,width=46,show=show or "")
        field.insert(0,initialvalue)
    if field is not None:
        field.grid(row=2,column=0,sticky="nsew",padx=22,pady=6)
    def submit():
        nonlocal result
        if kind=="question":
            value=field.get("1.0","end-1c")
            if not value.strip() or len(value)>2000:
                win.bell()
                return "break"
            result=value.strip()
        else:
            result=field.get() if field is not None else True
        win.destroy()
        return "break"
    accept=ttk.Button(actions,text=buttons[0],command=submit,style="Primary.TButton")
    accept.pack(side="right")
    if len(buttons)>1:
        cancel=ttk.Button(actions,text=buttons[1],command=win.destroy)
        cancel.pack(side="right",padx=8)
    if kind=="question":
        update_count()
        field.bind("<Control-Return>",lambda _:submit())
    elif field is not None:
        field.bind("<Return>",lambda _:submit())
    win.bind("<Escape>",lambda _:win.destroy())
    win.update_idletasks()
    w,h=win.winfo_reqwidth(),win.winfo_reqheight()
    win.geometry(f"+{max(0,(win.winfo_screenwidth()-w)//2)}+{max(0,(win.winfo_screenheight()-h)//2)}")
    win.minsize(min(w,win.winfo_screenwidth()-40),min(h,win.winfo_screenheight()-80))
    win.deiconify()
    win.grab_set()
    (field or (cancel if len(buttons)>1 else accept)).focus_set()
    win.wait_window()
    if own:
        parent.destroy()
    return result


def askstring(title,message,parent=None,**kwargs):
    return panel(title,message,parent,kind="entry",buttons=("Continue","Cancel"),**kwargs)


def askokcancel(title,message,parent=None):
    return bool(panel(title,message,parent,buttons=("Continue","Cancel")))


def askyesno(title,message,parent=None):
    return bool(panel(title,message,parent,buttons=("Yes","No")))


showerror=showwarning=showinfo=panel
