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
            self.assertEqual(len(calls),4)

    def test_incomplete_copy_and_extraction(self):
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            first, second = root/"1.txt", root/"2.txt"
            first.write_text("A mark remains", encoding="utf-8")
            with self.assertRaises(FileNotFoundError):
                ai.collect(root, "Book", [first,second])
            second.write_text("", encoding="utf-8")
            folder = ai.collect(root, "Book", [first,second])
            with self.assertRaises(ValueError):
                ai.chunks(folder)
            (folder/"Originals"/second.name).write_text("The hand holds", encoding="utf-8")
            with patch.object(ai,"extract",wraps=ai.extract) as extract:
                self.assertEqual(len(ai.chunks(folder)),2)
                self.assertEqual(extract.call_count,1)

    def test_ocr_resumes_missing_page(self):
        from unittest.mock import patch
        from pypdf import PdfWriter
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            book=root/"scan.pdf"
            writer=PdfWriter()
            for _ in range(2):
                writer.add_blank_page(width=100,height=100)
            writer.write(book)
            folder=ai.collect(root,"Book",[book])
            def interrupt(path, numbers):
                yield 0,"A mark remains"
                raise InterruptedError
            with patch.object(ai,"ocr_pages",interrupt), self.assertRaises(InterruptedError):
                ai.chunks(folder)
            with patch.object(ai,"ocr_pages",return_value=[(1,"The hand holds")]) as ocr:
                self.assertEqual(ai.chunks(folder)["1.1"],"A mark remains The hand holds")
                self.assertEqual(ocr.call_args.args[1],[1])
            self.assertTrue(ai.garbled("\x98\x99\x99\x99"))

    def test_passage_resume_and_repair(self):
        from unittest.mock import Mock
        with tempfile.TemporaryDirectory() as tmp:
            folder=ai.collect(Path(tmp),"Book",[])
            cache=folder/"Excerpts"
            parts={"1.1":"A mark remains","2.1":"The hand holds"}
            def run(ask,fresh=False,effort="low"):
                reading=ai.Reading(folder,CATALOG,{},0)
                reading.begin(fresh)
                return ai.analyze("",parts,CATALOG,{},lambda _:None,ask,
                                  cache=cache,effort=effort,reading=reading)
            old=ai.hashlib.sha256((ai.MODEL+"|medium|A mark remains").encode()).hexdigest()
            ai.save(cache/(old+".json"),[dict(idea="mark",quote="A mark remains")])
            ask=Mock(side_effect=[{"notes":[]}, InterruptedError()])
            with self.assertRaises(InterruptedError):
                run(ask)
            self.assertEqual(ask.call_args_list[0].args[2]["text"],parts["2.1"])
            ask=Mock(side_effect=[{"notes":[dict(idea="hand",quote="S1")]},copy.deepcopy(GRAPH)])
            self.assertEqual(run(ask,effort="high"),GRAPH)
            self.assertIn("spans",ask.call_args_list[0].args[2])
            ask=Mock(side_effect=[{"notes":[dict(idea="mark",quote=parts["1.1"])]},InterruptedError()])
            with self.assertRaises(InterruptedError):
                run(ask,True)
            ask=Mock(side_effect=[{"notes":[dict(idea="hand",quote=parts["2.1"])]},copy.deepcopy(GRAPH)])
            self.assertEqual(run(ask),GRAPH)
            self.assertEqual(ask.call_args_list[0].args[2]["text"],parts["2.1"])

    def test_correction_index_review_and_apply_resume(self):
        from unittest.mock import Mock,patch
        ui=runpy.run_path(str(Path(__file__).with_name("library.pyw")))
        with tempfile.TemporaryDirectory() as tmp:
            home=Path(tmp)
            book=home/"source.txt"
            book.write_text("A mark remains. The hand holds.",encoding="utf-8")
            folder=ai.collect(home/"PerspectiveSources","Book",[book])
            parts=ai.chunks(folder)
            def reopen():
                reading=ai.Reading(folder,CATALOG,{},0)
                reading.begin()
                return reading
            def run(ask):
                return ai.analyze("",parts,CATALOG,{},lambda _:None,ask,reading=reopen())
            invalid=copy.deepcopy(GRAPH)
            invalid["axes"][0]["quote"]="Fake"
            with self.assertRaises(InterruptedError):
                run(Mock(side_effect=[invalid,InterruptedError()]))
            ask=Mock(return_value=copy.deepcopy(GRAPH))
            with patch.object(ai,"validate",side_effect=InterruptedError),self.assertRaises(InterruptedError):
                run(ask)
            self.assertIn("validation_error",ask.call_args.args[2])
            graph=run(Mock(side_effect=AssertionError))
            with patch("terms.index_terms",side_effect=InterruptedError),self.assertRaises(InterruptedError):
                reopen().finish(parts,lambda _:None)
            self.assertEqual(run(Mock(side_effect=AssertionError)),graph)
            reopen().finish(parts,lambda _:None)
            session=home/"network.json"
            ai.save(session,CATALOG)
            root=ui["tk"].Tk()
            root.withdraw()
            library=ui["Library"](root,session)
            self.assertEqual(library.draft,graph)
            with patch.dict(library.commit.__globals__,save=Mock(side_effect=[None,OSError()])), \
                    patch.object(ui["messagebox"],"showerror") as error:
                library.commit()
                error.assert_called_once()
            library.commit()
            self.assertEqual(ai.read(session.with_suffix(".result"))["analysis"],graph)
            self.assertFalse(ai.Reading(folder,CATALOG,graph,1).data)
            self.assertFalse(ai.Reading(folder,dict(CATALOG,points=["A"]),{},0).data)
            (folder/"Originals"/book.name).write_text("Change",encoding="utf-8")
            self.assertFalse(ai.Reading(folder,CATALOG,{},0).data)

    def test_dialog_resume_after_relaunch(self):
        from unittest.mock import patch
        import time
        ui=runpy.run_path(str(Path(__file__).with_name("library.pyw")))
        with tempfile.TemporaryDirectory() as tmp:
            home=Path(tmp)
            files=[home/"a.txt",home/"b.txt"]
            for f,text in zip(files,["A mark remains","The hand holds"]):
                f.write_text(text,encoding="utf-8")
            ai.collect(home/"PerspectiveSources","Book",files)
            session=home/"network.json"
            ai.save(session,CATALOG)
            answers=[{"notes":[dict(idea="mark",quote="A mark remains")]},
                     ValueError("Offline"),{"notes":[dict(idea="hand",quote="The hand holds")]},
                     copy.deepcopy(GRAPH)]
            with patch.object(ui["messagebox"],"askokcancel",return_value=True), \
                    patch.object(ui["messagebox"],"showerror") as error, \
                    patch.dict(ai.os.environ,{ai.TOKEN:"offline-test"}), \
                    patch.object(ai,"request",side_effect=answers) as request:
                for attempt in range(2):
                    root=ui["tk"].Tk()
                    root.withdraw()
                    library=ui["Library"](root,session)
                    library.mode.set("Environment")
                    library.run.invoke()
                    limit=time.monotonic()+5
                    while library.run.instate(["disabled"]) and time.monotonic()<limit:
                        root.update()
                        time.sleep(.01)
                    self.assertTrue(library.run.instate(["!disabled"]))
                    if attempt==0:
                        self.assertEqual(library.run.cget("text"),"Resume analysis")
                        self.assertIn("2.1",library.status.get())
                    else:
                        self.assertEqual(library.draft,GRAPH)
                        self.assertTrue(library.apply.instate(["!disabled"]))
                    root.destroy()
                error.assert_called_once()
                self.assertEqual(request.call_count,4)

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
