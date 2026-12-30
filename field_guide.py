"""Offline field guide from the native help data and shipped controls table."""
from datetime import datetime
from html.parser import HTMLParser
from io import BytesIO
import os
from pathlib import Path
import sys
from xml.sax.saxutils import escape


class Controls(HTMLParser):
    def __init__(self):
        super().__init__()
        self.groups = []
        self.intro = self.text = ""

    def handle_starttag(self, tag, attrs):
        self.text = ""
        if tag == "tr":
            self.row = []

    def handle_data(self, data):
        self.text += data

    def handle_endtag(self, tag):
        if tag == "p":
            self.intro = self.text
        elif tag == "caption":
            self.groups.append((self.text, []))
        elif tag == "td":
            self.row.append(self.text)
        elif tag == "tr" and self.row:
            self.groups[-1][1].append(self.row)


def write_guide(folder, data):
    from reportlab.pdfgen.canvas import Canvas
    from reportlab.pdfbase import pdfmetrics
    from reportlab.pdfbase.ttfonts import TTFont
    from reportlab.lib.styles import ParagraphStyle
    from reportlab.platypus import Paragraph

    base = Path(sys.executable if getattr(sys, "frozen", False) else __file__).parent
    table = Controls()
    table.feed((base/"Controls.html").read_text(encoding="utf-8-sig"))
    if not table.groups:
        raise ValueError("The controls table is missing.")
    for name, file in [("Guide", "segoeui.ttf"), ("BoldGuide", "segoeuib.ttf"),
                       ("SymbolGuide", "seguisym.ttf")]:
        pdfmetrics.registerFont(TTFont(name, str(Path(os.environ["WINDIR"])/"Fonts"/file)))
    ink, teal, amber = "#142E46", "#066D70", "#99520B"
    buf = BytesIO()
    c = Canvas(buf, pagesize=(612,792))
    c.setTitle("Journey in Perspectives | Field guide")
    c.setAuthor("Journey in Perspectives")

    def text(value, x, y, size=11, color=ink, bold=False):
        c.setFont("BoldGuide" if bold else "Guide", size)
        c.setFillColor(color)
        c.drawString(x, y, value)

    def para(value, width, size=11, bold=False):
        font = "BoldGuide" if bold else "Guide"
        style = ParagraphStyle("guide", fontName=font, fontSize=size, leading=size*1.32,
                               textColor=teal if bold else ink)
        value = escape(value)
        for arrow in "←→↑↓":
            value = value.replace(arrow, f'<font name="SymbolGuide">{arrow}</font>')
        block = Paragraph(value, style)
        return block, block.wrap(width, 800)[1]

    def page(section):
        if c.getPageNumber()>1 or section!="SHORTCUTS":
            c.showPage()
        text("JOURNEY IN PERSPECTIVES",44,751,10,teal,True)
        c.drawRightString(568,751,section)
        c.setStrokeColor("#C6DADD")
        for y in (738,49):
            c.line(44,y,568,y)
        text("Field guide",44,29,10,teal)
        c.drawRightString(568,29,str(c.getPageNumber()))

    def mark(title, key, y):
        c.bookmarkPage(key, fit="XYZ", left=0, top=y+35, zoom=0)
        c.addOutlineEntry(title,key)
        text(title,44,y,20,ink,True)

    page("SHORTCUTS")
    mark(data["topics"][0][0],"shortcuts",704)
    y = 683
    for line in data["shortcuts"]:
        if "  " not in line:
            y -= 9
            text(line,44,y,10,amber,True)
            y -= 19
        else:
            c.setFont("SymbolGuide",10.8)
            c.setFillColor(ink)
            c.drawString(44,y,line)
            y -= 21
    topics = data["topics"][1:]
    entries = [t[0] for t in topics]+[name for name,_ in table.groups]
    text("Go to a section",44,235,15,ink,True)
    for i, name in enumerate(entries):
        x,y = 44+(i//10)*264,211-(i%10)*16
        text(name,x,y,10,teal)
        c.linkRect("",str(i),(x,y-3,x+260,y+12),relative=0,thickness=0)

    y = 0
    for i,(title,purpose,controls,example) in enumerate(topics):
        blocks = [(label,*para(value,524,11.5)) for label,value in
                  [("",purpose),("HOW TO USE IT",controls),("TRY THIS",example)]]
        need = sum(h+12 for _,_,h in blocks)+91
        if y-need<52:
            page("FIELD GUIDE")
            y=704
        mark(title,str(i),y)
        y-=12
        for label,block,height in blocks:
            if label:
                text(label,44,y-10,9,amber,True)
                y-=16
            y-=height
            block.drawOn(c,44,y)
            y-=12
        y-=31

    for i,(title,rows) in enumerate(table.groups,len(topics)):
        page("ALL CONTROLS")
        mark(title,str(i),704)
        block,h=para(table.intro,524,10)
        block.drawOn(c,44,694-h)
        y=681-h
        for keys,action in rows:
            a,ha=para(keys,165,10,True)
            b,hb=para(action,339,10)
            height=max(ha,hb)+10
            if y-height<55:
                page("ALL CONTROLS")
                text(title+" (continued)",44,704,16,ink,True)
                y=685
            c.line(44,y,568,y)
            a.drawOn(c,44,y-ha-5)
            b.drawOn(c,229,y-hb-5)
            y-=height
    c.save()
    path=folder/datetime.now().strftime("Journey Field Guide %Y-%m-%d %H%M%S-%f.pdf")
    with path.open("xb") as out:
        out.write(buf.getvalue())
    return path
