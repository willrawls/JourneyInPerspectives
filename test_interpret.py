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

    def test_quote_ids(self):
        text='A "mark" remains. The hand holds.'
        def ask(key,task,data,shape):
            self.assertEqual(shape["axes"][0]["quote"],("E1","E2"))
            result=copy.deepcopy(GRAPH)
            for item in result["axes"]+result["views"]:
                item["quote"]="E2" if item["name"]=="Grip" else "E1"
            return result
        graph=ai.analyze("",{"1.1":text},CATALOG,{},lambda _:None,ask)
        self.assertEqual(graph["views"][0]["quote"],'A "mark" remains.')
        self.assertEqual(graph["axes"][1]["passage"],"1.1")

    def test_model_and_resume(self):
        self.assertEqual(ai.options(ai.MODEL,"low"),{"model":"gpt-6.3-astra","reasoning":{"effort":"low"}})
        self.assertEqual(ai.options("gpt-4.1-mini","auto"),{"model":"gpt-4.1-mini"})
        with self.assertRaises(ValueError):
            ai.options("invalid model","low")
        calls=[]
        def ask(key,task,data,shape):
            if "notes" in shape:
                calls.append(data["text"])
                return {"notes":[{"idea":"test","quote":data["text"]}]}
            return copy.deepcopy(GRAPH)
        with tempfile.TemporaryDirectory() as tmp:
            parts={"1.1":"A mark remains","2.1":"The hand holds"}
            for fresh in (False,False,True):
                ai.analyze("",parts,CATALOG,{},lambda _:None,ask,cache=Path(tmp),fresh=fresh)
            self.assertEqual(len(calls),4)
            ai.analyze("",parts,CATALOG,{},lambda _:None,ask,cache=Path(tmp),effort="medium")
            self.assertEqual(len(calls),6)

    def test_source_terms(self):
        from terms import index_terms
        text={"1.1":"A mark remains visible beside the witness. A mark remains on paper.",
              "2.1":"The hand holds a pencil beside another witness."}
        terms=index_terms(text,GRAPH)
        self.assertTrue(terms)
        self.assertTrue(any(t["near"] for t in terms))
        for t in terms:
            self.assertIn(t["term"],t["quote"].casefold())
            self.assertIn(t["quote"],text[t["passage"]])
            self.assertTrue(all(0<=w<=1 for w in t["weights"].values()))

    def test_switch_collection_without_another_pass(self):
        from unittest.mock import patch
        import json
        ui=runpy.run_path(str(Path(__file__).with_name("library.pyw")))
        with tempfile.TemporaryDirectory() as tmp:
            home=Path(tmp)
            session=home/"session.json"
            ai.save(session,dict(CATALOG,activeCollection="Second"))
            for name in ["First","Second"]:
                ai.collect(home/"PerspectiveSources",name,[])
            journal=home/"observers.jsonl"
            rows="".join(json.dumps(dict(collection=name,analysis=GRAPH))+"\n" for name in ["First","Second"])
            journal.write_text(rows,encoding="utf-8")
            root=ui["tk"].Tk()
            root.withdraw()
            library=ui["Library"](root,session)
            self.assertEqual(library.choice.get(),"Second")
            with patch.object(ui["simpledialog"],"askstring",return_value="New"):
                library.add(True)
            self.assertTrue((library.library/"New"/"Originals").is_dir())
            self.assertTrue(library.explore.instate(["!disabled"]))
            self.assertEqual(ai.read(session.with_suffix(".result")),{"exploreCollection":"New"})
            library.refresh("First")
            library.explore.invoke()
            self.assertEqual(ai.read(session.with_suffix(".result")),{"exploreCollection":"First"})
            self.assertEqual(journal.read_text(encoding="utf-8"),rows)

    def test_library(self):
        ui=runpy.run_path(str(Path(__file__).with_name("library.pyw")))
        with tempfile.TemporaryDirectory() as tmp:
            session=Path(tmp)/"network.json"
            ai.save(session,CATALOG)
            root=ui["tk"].Tk()
            root.withdraw()
            library=ui["Library"](root,session)
            library.model.set("gpt-4.1-mini")
            library.effort.set("auto")
            library.configure_model()
            self.assertEqual(ai.read(library.settings)["model"],"gpt-4.1-mini")
            ai.collect(library.library,"Example",[Path(__file__).with_name("sketch.txt")])
            library.refresh("Example")
            import json
            journal=Path(tmp)/"observers.jsonl"
            passes=[dict(collection="Example",analysis=dict(GRAPH,summary=f"Reading {i}"))
                    for i in range(1,4)]
            index=dict(collection="Example",terms=[{"term":"imprint"}])
            rows=[*passes,index,index]
            journal.write_text("".join(json.dumps(row)+"\n" for row in rows),encoding="utf-8")
            library.refresh("Example")
            self.assertEqual(library.passes.get(),"Pass 3")
            self.assertEqual(library.history,passes)
            self.assertEqual(library.prior["summary"],"Reading 3")
            library.passes.current(0)
            library.inspect()
            self.assertIn("A mark remains",library.text.get("1.0","end"))
            journal.write_text(json.dumps(index)+"\n",encoding="utf-8")
            library.refresh("Example")
            self.assertEqual(library.history,[])
            self.assertEqual(library.prior,{})
            self.assertIn("Ready for a first reading",library.text.get("1.0","end"))
            library.draft=GRAPH
            library.commit()
            self.assertEqual(ai.read(session.with_suffix(".result"))["analysis"],GRAPH)


if __name__=="__main__":
    unittest.main()
