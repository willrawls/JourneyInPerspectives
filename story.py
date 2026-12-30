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

VIEW_PAGES = {
    "story": "A short story",
    "interpretation": "My interpretation",
    "analysis": "Analysis",
    "experiment": "What would change my mind?",
}
VIEW_TASK = """Write four distinct pages in English about the supplied directed step alone.
Use the point of departure and the target in that order. Without a departure, cover the target
alone. You is the explorer, addressed as you. Write in my first-person voice as The Intelligence,
a thoughtful AI talking with a curious adult in their twenties. Use specific, plain language.
Each field is a list of 3 to 5 short paragraphs totaling 125 to 165 words per page.
Story: invent one warm, slightly funny scene with a choice, a consequence and a payoff.
Interpretation: explain in first person what I make of this particular transition and why.
Analysis: separate what is in the supplied view or excerpt from inference. Use the source
and passage label when provided. Explore the active lens, or contrast the two lenses if present.
Projected axes are model associations, never measurements of a person. Use only relevant ones.
Experiment: offer a genuinely different explanation and a small, doable test with a question,
a prediction for each account and an observation that would make me revise my reading.
Do not assume the explorer feels the named emotion or has any particular history. The story
is fiction, never evidence. Avoid diagnoses, invented quotes, generic advice, markdown,
headings, and summaries of an entire book."""

def view_report(selection, key, config):
    # The explorer display name is only used for typesetting on this machine.
    payload = {k: selection[k] for k in ("from", "target", "stage", "activeAxis", "lenses") if k in selection}
    pages = request(key, VIEW_TASK, payload, {k: [""] for k in VIEW_PAGES},
                    model=config.get("model") or MODEL, effort=config.get("effort", "low"))
    scenes = [{"heading": label, "paragraphs": pages[k]} for k, label in VIEW_PAGES.items()]
    return {"title": selection["localTitle"], "scenes": scenes}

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
    view = data.get("kind") == "view"
    if view and len(scenes) != 4:
        raise ValueError("Interpret requires exactly four pages.")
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
            if view:
                block(scene["heading"], "Display", 22, ink, 10)
                block(story["title"], "UI", 14, teal, 15)
                if i == 3:
                    for point in (data.get("from", {}), data["target"]):
                        if point.get("source"):
                            source = point["source"]
                            if "excerpt" in point:
                                name, sep, passage = source.rpartition(" · ")
                                if sep:
                                    source = name+" · passage "+passage
                            block(point["name"]+"   /   "+source, "UI", 11, teal, 10)
            elif i == 1:
                block(story["title"], "Display", 26, ink, 12)
            if not view:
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
        for j in range(len(scenes)):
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
        footer = ("Observer    /    " + " + ".join(lens["observer"] for lens in data["lenses"])
                  if view else "Inspired by "+data["collection"]+"   /   "+data["observer"])
        while c.stringWidth(footer, "UI", 10)>360:
            footer = footer[:-2]+"…"
        c.drawString(58,38,footer)
        c.drawRightString(482,38,f"{i}   /   {len(scenes)}")
        c.showPage()
    c.save()
    return buf.getvalue()

def create(folder, data, key, config):
    view = data.get("kind") == "view"
    result = view_report(data, key, config) if view else request(
        key, TASK, data, SHAPE, model=config.get("model") or MODEL, effort=config.get("effort", "low"))
    pdf = render(result, data)
    label = "Interpretation" if view else "Story"
    path = folder / datetime.now().strftime(f"Journey {label} %Y-%m-%d %H%M%S-%f.pdf")
    with path.open("xb") as f:
        f.write(pdf)
    return path

def main(session):
    import tkinter as tk
    from tkinter import filedialog, messagebox, simpledialog, ttk
    home = session.parent
    init_log(home)
    root = tk.Tk()
    label = "Story"
    root.withdraw()
    root.attributes("-topmost", True)
    try:
        selection = read(session)
        session.unlink()
        view = selection.get("kind") == "view"
        label = "Interpret" if view else "Story"
        root.title(label)
        data = selection if view else context(home, selection)
        import reportlab
        from library_key import machine_key
        prefs = home / ("interpret-folder.json" if view else "story-folder.json")
        previous = read(prefs)["folder"] if prefs.exists() else str(Path.home()/"Documents")
        folder = previous if view and prefs.exists() and Path(previous).is_dir() else None
        if not folder:
            folder = filedialog.askdirectory(parent=root, title=f"{label} — Choose PDF folder", initialdir=previous)
        if not folder:
            return
        save(prefs, {"folder": folder})
        settings = home / "analysis-settings.json"
        config = read(settings) if settings.exists() else {}
        mode = config.get("mode", "Environment")
        key = "" if mode == "Ask each time" else (machine_key() if mode=="System key" else os.getenv(TOKEN) or machine_key())
        if not key:
            key = simpledialog.askstring(label,"OpenAI API key for this PDF",show="*",parent=root)
        if not key:
            return
        if view:
            description = data["localTitle"]+"\n\nSend these points, their supporting text, observer and projected axes"
        else:
            description = f"{data['collection']}   /   {data['observer']}\n\nSend the applied summary, selected point, observer and linked interpretations"
        if not messagebox.askokcancel(label, f"{description} to OpenAI using {config.get('model') or MODEL}? API charges may apply.\n\nSave in {folder}", parent=root):
            return
        root.deiconify()
        ttk.Label(root,text="Interpreting this view…" if view else "Writing your story…",padding=24).pack()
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
                log.error("%s failed %s",label,type(result).__name__)
                messagebox.showerror(label,str(result) if isinstance(result,ValueError) else "Could not create the PDF. Check the folder and analysis.log.",parent=root)
            elif view or messagebox.askyesno("Story saved",f"{result}\n\nOpen the PDF now?",parent=root):
                try:
                    os.startfile(result)
                except OSError:
                    messagebox.showinfo(label,f"Open this file with your PDF reader.\n{result}",parent=root)
            root.quit()
        Thread(target=work,daemon=True).start()
        poll()
        root.mainloop()
    except Exception as exc:
        log.error("%s setup %s",label,type(exc).__name__)
        messagebox.showerror(label, "Install ReportLab with python -m pip install reportlab" if isinstance(exc,ImportError) else str(exc),parent=root)
    finally:
        root.destroy()

if __name__=="__main__":
    main(Path(sys.argv[1]))
