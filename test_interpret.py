import copy
from pathlib import Path
import runpy
import tempfile
import unittest
from zipfile import ZipFile

import interpret as ai

CATALOG = dict(points=["Hand", "Paper"], dimensions=["Time"], observers=["Echo"])
GRAPH = dict(summary="Trace", axes=[
    dict(name="Afterimage", related="Time", meaning="Brief to lasting", passage="1.1",
         quote="A mark remains", links=[dict(target="Paper", why="Surface"),
                                        dict(target="Grip", why="Pressure")]),
    dict(name="Grip", related="Time", meaning="Loose to firm", passage="2.1",
         quote="The hand holds", links=[dict(target="Hand", why="Action"),
                                        dict(target="Afterimage", why="Leaves trace")])],
    views=[dict(name="Witness", base="Echo", subjects=["Afterimage"], reading="Following a trace",
                passage="1.1", quote="A mark remains")])


class Tests(unittest.TestCase):
    def test_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            txt = root / "a.txt"
            txt.write_text("A mark remains", encoding="utf-8")
            book = root / "b.docx"
            with ZipFile(book,"w") as z:
                z.writestr("word/document.xml", '<p xmlns="doc"><p><t>The hand </t><t>holds</t></p></p>')
            folder = ai.collect(root,"Draft",[txt,book])
            parts = ai.chunks(folder)
            self.assertEqual(parts, {"1.1":"A mark remains","2.1":"The hand holds"})
            ai.collect(root,"Draft",[txt])
            self.assertEqual(len(ai.chunks(folder)),3)
            for bad in ("../escape", "..", "NUL", "C:"):
                with self.assertRaises(ValueError):
                    ai.collect(root,bad,[txt])
            txt.write_text("long text " * 6000,encoding="utf-8")
            self.assertEqual(len(ai.chunks(ai.collect(root,"Long",[txt]))),2)

    def test_analysis(self):
        parts = {"1.1":"A mark remains","2.1":"The hand holds"}
        def ask(key,task,data,shape):
            if "notes" in shape:
                return {"notes":[{"idea":"Observation", "quote":data["text"]}]}
            return copy.deepcopy(GRAPH)
        self.assertEqual(ai.analyze("",parts,CATALOG,{},lambda _:None,ask),GRAPH)
        for field, value in (("quote","Made up"),("links",[]),("related","Unknown")):
            graph=copy.deepcopy(GRAPH)
            graph["axes"][0][field]=value
            with self.assertRaises(ValueError):
                ai.validate(graph,CATALOG,{},parts)
        with self.assertRaises(ValueError):
            ai.validate(GRAPH,CATALOG,{"axes":[{"name":"Lost"}]},parts)

    def test_library(self):
        ui=runpy.run_path(str(Path(__file__).with_name("library.pyw")))
        with tempfile.TemporaryDirectory() as tmp:
            session=Path(tmp)/"network.json"
            ai.save(session,CATALOG)
            root=ui["tk"].Tk()
            root.withdraw()
            library=ui["Library"](root,session)
            ai.collect(library.library,"Example",[Path(__file__).with_name("sketch.txt")])
            library.refresh("Example")
            library.draft=GRAPH
            library.commit()
            self.assertEqual(ai.read(session.with_suffix(".result"))["analysis"],GRAPH)


if __name__=="__main__":
    unittest.main()
