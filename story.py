"""Turn an applied reading into an illustrated short story."""
import os
import sys
import json
from pathlib import Path
from datetime import datetime
from queue import Queue, Empty
from threading import Thread
from xml.sax.saxutils import escape

from interpret import MODEL, TOKEN, init_log, log, read, request, save

SHAPE = {"title": "", "scenes": [{"heading": "", "paragraphs": [""]}]}
TASK = """Write an original short story inspired by this analysis. Fictional scenes and dialogue
are welcome. Keep the book's ideas accurate. Never invent quotations, personal history or
claims about its author. Speak as the AI called The Intelligence, in first person, telling a
friend in their twenties about a small adventure with the observer. Give the observer a
specific habit. If the observer is You, address the reader as you. Be warm, funny and
self-aware, with no forced slang. Start in the middle of a concrete, slightly ridiculous
problem. Make the central tension and two linked ideas change what the characters do.
Pay off a joke at the end. Avoid lectures, lists, an explicit moral, jargon and chapter
summaries. Write in English. Give a title under 40 characters and exactly three scenes.
Each scene has a short heading and 4 to 6 short paragraphs totaling 140 to 180 words.
Plain text only. No markdown."""

def context(home, selection):
    books = {}
    latest = None
    with (home / "observers.jsonl").open(encoding="utf-8-sig") as f:
        for line in f:
            if not line.strip():
                continue
            row = json.loads(line)
            if "analysis" in row:
                latest = row["collection"]
                books[latest] = row["analysis"]
    name = selection.get("collection") or latest
    if name not in books:
        raise ValueError("Apply a reading in the F6 library first.")
    graph = books[name]
    axes = {x["name"]: x["meaning"] for b in books.values() for x in b["axes"]}
    focus = selection.get("axis")
    ranked = sorted(graph["axes"], key=lambda x: x["name"] != focus)
    return dict(collection=name, observer=selection["observer"], focus=focus,
                point=selection.get("point"), summary=graph["summary"],
                dimensions=[dict(name=x["name"], meaning=x["meaning"],
                                 connections=[(t["target"], t["why"], axes.get(t["target"], ""))
                                              for t in x["links"][:5]]) for x in ranked[:12]],
                readings=[(v["name"], v["reading"]) for v in graph["views"][:10]])

def render(story, data):
    from io import BytesIO
    from reportlab.pdfgen.canvas import Canvas
    from reportlab.lib.styles import ParagraphStyle
    from reportlab.platypus import Paragraph
    from reportlab.pdfbase import pdfmetrics
    from reportlab.pdfbase.ttfonts import TTFont
    fonts = Path(os.environ["WINDIR"]) / "Fonts"
    for name, file in [("Book", "georgia.ttf"), ("Display", "georgiab.ttf"), ("UI", "segoeui.ttf")]:
        pdfmetrics.registerFont(TTFont(name, str(fonts / file)))
    scenes = story["scenes"]
    if not 1 <= len(scenes) <= 5 or not story["title"].strip():
        raise ValueError("Unexpected story length. Try Story again.")
    buf = BytesIO()
    c = Canvas(buf, pagesize=(540, 756))
    c.setTitle(story["title"])
    c.setAuthor("The Intelligence")
    ink, teal, gold = "#132C38", "#146D72", "#C46932"
    for i, scene in enumerate(scenes, 1):
        if not scene["paragraphs"] or not all(p.strip() for p in scene["paragraphs"]):
            raise ValueError("Incomplete story. Please try again.")
        for size in (15, 14, 13, 12.5, 12, 11.5, 11, 10.5, 10):
            blocks = []
            def block(text, font, pt, color, gap):
                style = ParagraphStyle("page", fontName=font, fontSize=pt, leading=pt*1.38, textColor=color)
                p = Paragraph(escape(text), style)
                blocks.append((p, p.wrap(424, 700)[1], gap))
            if i == 1:
                block(story["title"], "Display", 26, ink, 12)
            block(scene["heading"], "UI", 16, teal, 16)
            for para in scene["paragraphs"]:
                block(para, "Book", size, ink, 9)
            if sum(h+g for _, h, g in blocks) <= 592:
                break
        else:
            raise ValueError("One scene was too long for a page. Please retry.")
        c.setFillColorRGB(.994,.983,.953)
        c.rect(0,0,540,756,fill=1,stroke=0)
        c.setFillColor(teal)
        c.setFont("UI", 10)
        c.drawString(58,706,"JOURNEY IN PERSPECTIVES     /     THE INTELLIGENCE")
        c.setStrokeColor(teal)
        c.setLineWidth(.65)
        for j in range(3):
            x = 444+j*11
            c.circle(x,710,12)
            c.setFillColor(gold if j+1==i else teal)
            c.circle(x,710,3 if j+1==i else 1.4,fill=1,stroke=0)
        y = 671
        for p,h,gap in blocks:
            y -= h
            p.drawOn(c,58,y)
            y -= gap
        c.setStrokeColor(gold)
        c.line(58,59,482,59)
        c.setFont("UI",10)
        c.setFillColor(teal)
        c.drawString(58,38,("Inspired by "+data["collection"]+"   /   "+data["observer"])[:68])
        c.drawRightString(482,38,f"{i}   /   {len(scenes)}")
        c.showPage()
    c.save()
    return buf.getvalue()

def create(folder, data, key, config):
    result = request(key, TASK, data, SHAPE, model=config.get("model") or MODEL,
                     effort=config.get("effort", "low"))
    pdf = render(result, data)
    path = folder / datetime.now().strftime("Journey Story %Y-%m-%d %H%M%S-%f.pdf")
    with path.open("xb") as f:
        f.write(pdf)
    return path

def main(session):
    import tkinter as tk
    from tkinter import filedialog, messagebox, simpledialog, ttk
    home = session.parent
    init_log(home)
    root = tk.Tk()
    root.title("Story")
    root.withdraw()
    root.attributes("-topmost", True)
    try:
        selection = read(session)
        session.unlink()
        data = context(home, selection)
        import reportlab
        from library_key import machine_key
        prefs = home / "story-folder.json"
        previous = read(prefs)["folder"] if prefs.exists() else str(Path.home()/"Documents")
        folder = filedialog.askdirectory(parent=root, title="Choose where to save your story", initialdir=previous)
        if not folder:
            return
        save(prefs, {"folder": folder})
        settings = home / "analysis-settings.json"
        config = read(settings) if settings.exists() else {}
        mode = config.get("mode", "Environment")
        key = "" if mode == "Ask each time" else (machine_key() if mode=="System key" else os.getenv(TOKEN) or machine_key())
        if not key:
            key = simpledialog.askstring("Story","OpenAI API key for this story",show="*",parent=root)
        if not key:
            return
        if not messagebox.askokcancel("Write a story?", f"{data['collection']}   /   {data['observer']}\n\nSend the applied summary, selected point, observer and linked interpretations to OpenAI using {config.get('model') or MODEL}? API charges may apply.\n\nSave in {folder}", parent=root):
            return
        root.deiconify()
        ttk.Label(root,text="Writing your story…",padding=24).pack()
        bar = ttk.Progressbar(root,mode="indeterminate",length=320)
        bar.pack(padx=24,pady=(0,22))
        bar.start()
        root.protocol("WM_DELETE_WINDOW",lambda: None)
        queue = Queue()
        def work():
            try:
                queue.put(create(Path(folder),data,key.strip(),config))
            except Exception as exc:
                queue.put(exc)
        def poll():
            try:
                result = queue.get_nowait()
            except Empty:
                root.after(150,poll)
                return
            if isinstance(result,Exception):
                log.error("Story failed %s",type(result).__name__)
                messagebox.showerror("Story",str(result) if isinstance(result,ValueError) else "Could not create the PDF. Check the folder and analysis.log.",parent=root)
            elif messagebox.askyesno("Story saved",f"{result}\n\nOpen the PDF now?",parent=root):
                try:
                    os.startfile(result)
                except OSError:
                    messagebox.showinfo("Story",f"Open this file with your PDF reader.\n{result}",parent=root)
            root.quit()
        Thread(target=work,daemon=True).start()
        poll()
        root.mainloop()
    except Exception as exc:
        log.error("Story setup %s",type(exc).__name__)
        messagebox.showerror("Story", "Install ReportLab with python -m pip install reportlab" if isinstance(exc,ImportError) else str(exc),parent=root)
    finally:
        root.destroy()

if __name__=="__main__":
    main(Path(sys.argv[1]))
