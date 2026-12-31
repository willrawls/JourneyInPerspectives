"""Explain an applied reading or recorded exploration in a short narrative."""
import os
import sys
import json
from pathlib import Path
from datetime import datetime
from queue import Queue, Empty
from threading import Thread
from xml.sax.saxutils import escape, quoteattr
from urllib.parse import urlsplit, unquote

from interpret import MODEL, TOKEN, init_log, log, read, request, save

SHAPE = {"title": "", "scenes": [{"heading": "", "paragraphs": [""]}]}
STYLE = """Write in plain conversational English. Use concrete verbs, ordinary situations
and short sentences. No extended metaphors, personified concepts, invented quotations,
imaginary travel, mystical language, forced jokes or strings of abstract nouns.
Name the actual ideas and explain how one changes the other. Distinguish what the source
supports from what you infer. An association, repetition or high weight cannot establish
cause, importance to the author, or anything about the reader's psychology. If evidence
is thin, say what remains unresolved. Never manufacture a surprising conclusion.
Use plain text without markdown."""

TASK = STYLE + """
Tell the story of a change in understanding. Speak as The Intelligence in first person
to a curious friend in their twenties. Be warm and occasionally wry. Keep one specific
question grounded in the selected point and observer throughout three scenes.
1. State the most plausible initial reading and why it matters in a real choice.
Use one brief everyday example if helpful and identify it as hypothetical.
2. Show where that reading falls short. Trace a less obvious connection through two
specific meanings or link reasons from the supplied analysis. Contrast what another
observer notices. When two sources are connected, name each and explain the difference.
3. Return to the original choice. Explain exactly what you would now do or expect
differently, the strongest competing explanation, and what would distinguish them.
You have an analysis, not the original text. Paraphrase it and attribute it accurately.
Give a title under 40 characters and exactly three scenes. Each needs a descriptive
heading and 3 to 5 paragraphs totaling 110 to 150 words. Prefer brevity to padding."""

VIEW_PAGES = {
    "story": "A short story",
    "interpretation": "My interpretation",
    "analysis": "Analysis",
    "experiment": "What would change my mind?",
}
VIEW_TASK = STYLE + "\n" + """Write four distinct pages in English about the supplied directed step alone.
Use the point of departure and the target in that order. Without a departure, cover the target
alone. You is the explorer, addressed as you. Write in my first-person voice as The Intelligence,
a thoughtful AI talking with a curious adult in their twenties. Use specific, plain language.
Each field is a list of 3 to 5 short paragraphs totaling 125 to 165 words per page.
Story: give one explicitly hypothetical everyday example of how this step changes a decision and its consequence.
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
    # Keep both directions of cross-source links. The important connection can
    # have been added by a later analysis of the other book.
    owners = {x["name"]: book for book, g in books.items() for x in g["axes"]}
    important = {focus, selection.get("point")}
    for v in graph["views"]:
        if v["name"] == selection["observer"]:
            important.update(v.get("subjects", []))
    ranked = sorted(graph["axes"], key=lambda x: (x["name"] != focus, x["name"] not in important))
    cross = []
    for book, g in books.items():
        for x in g["axes"]:
            for link in x["links"]:
                other = owners.get(link["target"])
                if other and other != book and name in (book, other):
                    cross.append(dict(origin=book, axis=x["name"], meaning=x["meaning"],
                                      destination=other, target=link["target"],
                                      targetMeaning=axes[link["target"]], reason=link["why"]))
    cross.sort(key=lambda x: not (x["axis"] in important or x["target"] in important))
    views = sorted(graph["views"], key=lambda v: v["name"] != selection["observer"])
    return dict(collection=name, observer=selection["observer"], focus=focus,
                point=selection.get("point"), summary=graph["summary"],
                dimensions=[dict(name=x["name"], meaning=x["meaning"],
                                 connections=[(t["target"], t["why"], axes.get(t["target"], ""))
                                              for t in x["links"][:5]]) for x in ranked],
                crossSourceLinks=cross[:12],
                readings=[(v["name"], v["reading"]) for v in views[:10]])

JOURNEY_TASK = STYLE + """
Tell the story of what the recorded observers came to understand. Narrate in first
person as each recorded observer. For You use I without inventing a biography.
Use each observer's subjects, reading and comparison partner to explain differences
in what they notice. Follow the recorded visits in order. The route is printed above
the prose, so focus on the change in thinking rather than reciting the stops.
Opening chapter: give a plain answer to the central question the route raises.
Each chapter should develop one specific finding. Connect a detail from a passage
or supplied meaning to a second idea that complicates it. Explain the intermediate
reasoning, including what a different observer could reasonably conclude. Attribute
evidence to its source when available. Link reasons are interpretations. Distinguish
them from excerpts. A selected or approached point is not a visit.
On a return, say what the intervening evidence changes or leaves unchanged.
Build on earlier chapters without repeating the same lesson. Use the route overview
only for context. In the final chapter revisit the opening answer, state the most
consequential supported insight, and describe a concrete decision or observation
that could test it against a competing account. No fictional subplot.
Write exactly the requested chapters, each with a specific heading under 45 characters
and 3 to 5 short paragraphs totaling 110 to 155 words."""

def journey_chapters(stops):
    if not stops:
        raise ValueError("The recording has no visits.")
    chapters = []
    per_page = min(8, max(2, (len(stops)+9)//10))
    for stop in stops:
        if not chapters or len(chapters[-1]) == per_page or chapters[-1][0]["observer"] != stop["observer"]:
            chapters.append([])
        chapters[-1].append(stop)
    return chapters

def timecode(ms):
    minutes, seconds = divmod(int(ms)//1000, 60)
    return f"{minutes}:{seconds:02d}"

def journey_report(data, key, config):
    chapters = journey_chapters(data["stops"])
    scenes = []
    # Orient later batches to the full trip without resending all passages.
    overview = [{"first": group[0]["name"], "last": group[-1]["name"],
                 "observer": group[0]["observer"]} for group in chapters]
    for start in range(0, len(chapters), 4):
        batch = {f"chapter_{i+1}": group for i,group in enumerate(chapters[start:start+4], start)}
        payload = {"chapters": batch, "last_batch": start+len(batch)==len(chapters),
                   "final_destination": chapters[-1][-1]["name"]}
        payload["overview"] = overview[:40]
        if scenes:
            payload["priorFindings"] = [scene["heading"] for scene in scenes[-20:]]
            payload["earlier_chapter"] = scenes[-1]["paragraphs"]
            payload["opening"] = scenes[0]["paragraphs"][0]
        shape = {k: {"heading":"", "paragraphs":[""]} for k in batch}
        response = request(key, JOURNEY_TASK, payload, shape,
                           model=config.get("model") or MODEL, effort=config.get("effort","low"))
        for k, group in batch.items():
            scenes.append(dict(response[k], narrator=group[0]["observer"],
                               route=" → ".join(s["name"] for s in group),
                               span=timecode(group[0]["startMs"])+" – "+timecode(group[-1]["endMs"])))
    return {"title":data["localTitle"], "scenes":scenes}

def pdf_folder(home, data):
    # A mixed journey belongs to the library, not whichever book was last opened.
    if home.parent.name=="Imports":
        return home/"PDFs"
    root = home/"PerspectiveSources"
    names = {data["collection"]} if data.get("collection") else set()
    for point in [data.get("from",{}),data.get("target",{}),*data.get("stops",[])]:
        if point.get("source"):
            names.add(point["source"].split("  ·  ")[0])
    if len(names)==1:
        name = names.pop()
        if name not in ("",".","..") and not any(c in name for c in "/\\:") and not os.path.isreserved(name):
            candidate = root/name
            if (candidate/"Originals").is_dir() and not candidate.is_symlink() and not candidate.is_junction():
                root=candidate
    return root/"PDFs"

def citation_label(url, title):
    link = urlsplit(url)
    if not title.strip() or title.lower().strip() in ("untitled", link.hostname):
        title = unquote(link.path.rsplit("/",1)[-1]).replace("_"," ") or "Source"
    if len(title)>64:
        title = title[:64].rsplit(" ",1)[0]+"…"
    page = link.fragment[5:] if link.fragment.startswith("page=") else ""
    return f"{link.hostname} - {title}"+(f" (p. {page})" if page.isdigit() else "")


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
    research = data.get("kind") == "research"
    view = research or data.get("kind") == "view"
    journey = data.get("kind") == "journey"
    if view and len(scenes) != 4:
        raise ValueError("Interpret requires exactly four pages.")
    if not scenes or (not journey and len(scenes)>5) or not story["title"].strip():
        raise ValueError("Unexpected story length. Try Story again.")
    buf = BytesIO()
    c = Canvas(buf, pagesize=(540, 756))
    c.setTitle(story["title"])
    c.setAuthor(", ".join(dict.fromkeys(s["narrator"] for s in scenes)) if journey else "The Intelligence")
    ink, teal, gold = "#132C38", "#146D72", "#C46932"
    for i, scene in enumerate(scenes, 1):
        if not scene["paragraphs"] or not all(p.strip() for p in scene["paragraphs"]):
            raise ValueError("Incomplete story. Please try again.")
        for size in (15, 14, 13, 12.5, 12, 11.5, 11, 10.5, 10):
            blocks = []
            def block(text, font, pt, color, gap, links=None):
                style = ParagraphStyle("page", fontName=font, fontSize=pt, leading=pt*1.38, textColor=color)
                markup = escape(text)
                if links:
                    markup += "<br/>" + "<br/>".join(
                        f'<link href={quoteattr(url)} color="{teal}"><u><font name="UI" size="10">'
                        f'{escape(citation_label(url,title))}</font></u></link>'
                        for url,title in links.items())
                p = Paragraph(markup, style)
                blocks.append((p, p.wrap(424, 700)[1], gap))
            if journey:
                block(scene["heading"], "Display", 22, ink, 9)
                block(scene["route"], "UI", 11 if len(scene["route"])>110 else 13, teal, 15)
            elif view:
                block(scene["heading"], "Display", 22, ink, 10)
                block(story["title"], "UI", 14, teal, 15)
                if research and i == 1:
                    query=" ".join(data["question"].split())
                    block(query if len(query)<=320 else query[:317]+"...", "UI", 12, ink, 14)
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
            if not view and not journey:
                block(scene["heading"], "UI", 16, teal, 16)
            for index,para in enumerate(scene["paragraphs"]):
                block(para, "Book", size, ink, 9, scene["citations"][index] if research else None)
            if sum(h+g for _, h, g in blocks) <= 592:
                break
        else:
            raise ValueError("One scene was too long for a page. Please retry.")
        c.setFillColorRGB(.994,.983,.953)
        c.rect(0,0,540,756,fill=1,stroke=0)
        c.setFillColor(teal)
        c.setFont("UI", 10)
        voice = scene["narrator"] if journey else "THE INTELLIGENCE"
        c.drawString(58,706,"JOURNEY IN PERSPECTIVES     /     "+voice[:32])
        c.setStrokeColor(teal)
        c.setLineWidth(.65)
        if journey:
            c.drawRightString(482,706,scene["span"])
        for j in range(0 if journey else len(scenes)):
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
        footer = story["title"] if journey else ("Observer    /    " + " + ".join(lens["observer"] for lens in data["lenses"])
                  if view else "Based on "+data["collection"]+"   /   "+data["observer"])
        if research:
            footer = story["date"]+"    /    "+footer
        while c.stringWidth(footer, "UI", 10)>360:
            footer = footer[:-2]+"…"
        c.drawString(58,38,footer)
        c.drawRightString(482,38,f"{i}   /   {len(scenes)}")
        c.showPage()
    c.save()
    return buf.getvalue()

def create(folder, data, key, config):
    view = data.get("kind") == "view"
    if data.get("kind") == "research":
        from research import investigate
        result = investigate(data, key, config)
    elif data.get("kind") == "journey":
        result = journey_report(data, key, config)
    elif view:
        result = view_report(data, key, config)
    else:
        result = request(key, TASK, data, SHAPE, model=config.get("model") or MODEL, effort=config.get("effort", "low"))
    pdf = render(result, data)
    label = "Investigation" if data.get("kind")=="research" else "Tale" if data.get("kind")=="journey" else "Interpretation" if view else "Story"
    path = folder / datetime.now().strftime(f"Journey {label} %Y-%m-%d %H%M%S-%f.pdf")
    with path.open("xb") as f:
        f.write(pdf)
    return path

def main(session):
    import tkinter as tk
    from tkinter import ttk
    import journey_ui as messagebox, journey_ui as simpledialog
    home = session.parent
    init_log(home)
    root = tk.Tk()
    label = "Story"
    root.withdraw()
    messagebox.theme(root)
    root.attributes("-topmost", True)
    try:
        selection = read(session)
        session.unlink()
        if selection.get("kind") == "guide":
            from field_guide import write_guide
            label = "Field guide"
            folder = pdf_folder(home, selection)
            folder.mkdir(exist_ok=True, parents=True)
            if folder.is_symlink() or folder.is_junction():
                raise ValueError("The PDF folder must be a local directory.")
            result = write_guide(folder, selection)
            try:
                os.startfile(result)
            except OSError:
                messagebox.showinfo(label, f"Open this file with your PDF reader.\n{result}", parent=root)
            return
        view = selection.get("kind") == "view"
        journey = selection.get("kind") == "journey"
        research = selection.get("kind") == "research"
        label = "Investigate" if research else "Interpret journey" if journey else "Interpret" if view else "Story"
        root.title(label)
        data = selection if view or journey or research else context(home, selection)
        if research:
            from research import question
            query = messagebox.panel(label,
                "Review the public question and remove any private details. Only this text goes "
                "to web search. Enter starts a new line.",
                parent=root,kind="question",initialvalue=question(data),buttons=("Continue","Cancel"))
            if not query:
                return
            data["question"] = query.strip()
        import reportlab
        from library_key import machine_key
        folder = pdf_folder(home,data)
        folder.mkdir(exist_ok=True,parents=True)
        if folder.is_symlink() or folder.is_junction():
            raise ValueError("The PDF folder must be a local directory.")
        settings = home / "analysis-settings.json"
        config = read(settings) if settings.exists() else {}
        mode = config.get("mode", "Environment")
        key = "" if mode == "Ask each time" else (machine_key() if mode=="System key" else os.getenv(TOKEN) or machine_key())
        if not key:
            key = simpledialog.askstring(label,"OpenAI API key for this PDF",show="*",parent=root)
        if not key:
            return
        if research:
            paths = ", ".join(p["destination"]["name"] for p in data["indirectPaths"])
            description = (f"{data['question']}\n\nFirst, research this question using web search. "
                           "Then, in a separate request without web access, send the results, "
                           "view, observer names, projected axes, and supporting text from the view "
                           f"and indirect connections ({paths or 'none'})")
        elif journey:
            chapters = journey_chapters(data["stops"])
            calls = (len(chapters)+3)//4
            description = (f"{data['localTitle']}\n{len(data['stops'])} visits, {len(chapters)} pages, "
                           f"{calls} API request(s)\n\nSend the route, timings, observers, axes and supporting text")
        elif view:
            description = data["localTitle"]+"\n\nSend these points, their supporting text, observer and projected axes"
        else:
            description = f"{data['collection']}   /   {data['observer']}\n\nSend the applied summary, selected point, observer and linked interpretations including related collections"
        if not messagebox.askokcancel(label, f"{description} to OpenAI using {config.get('model') or MODEL}? API charges may apply.\n\nSave in {folder}", parent=root):
            return
        root.deiconify()
        ttk.Label(root,text="Researching the question…" if research else "Telling the journey…" if journey else "Interpreting this view…" if view else "Writing your story…",padding=24).pack()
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
            bar.stop()
            if isinstance(result,Exception):
                log.error("%s failed %s",label,type(result).__name__)
                messagebox.showerror(label,str(result) if isinstance(result,ValueError) else "Could not create the PDF. Check the folder and analysis.log.",parent=root)
            elif research or journey or view or messagebox.askyesno("Story saved",f"{result}\n\nOpen the PDF now?",parent=root):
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
