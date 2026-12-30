from io import BytesIO
import json
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

from pypdf import PdfReader

import story


class StoryTests(unittest.TestCase):
    def tearDown(self):
        # Each dialog normally runs in its own process. Release any Tk cycles
        # on the GUI thread before the next test starts a worker.
        import gc
        gc.collect()

    def test_selection_latest_pass_and_related_meanings(self):
        def record(book, axis, meaning, target):
            return dict(collection=book, analysis=dict(summary=meaning, views=[],
                        axes=[dict(name=axis, meaning=meaning, quote="private passage",
                                   links=[dict(target=target, why="shared test")])]))
        with TemporaryDirectory() as folder:
            home = Path(folder)
            rows = [record("First", "Trust", "old", "Practice"),
                    record("First", "Trust", "new", "Practice"),
                    record("Second", "Practice", "follow through", "Trust")]
            (home/"observers.jsonl").write_text("\n".join(map(json.dumps, rows)), encoding="utf-8")
            data = story.context(home, dict(observer="Echo", collection="First"))
            self.assertEqual(data["summary"], "new")
            self.assertEqual(data["dimensions"][0]["connections"][0][2], "follow through")
            self.assertNotIn("private passage", json.dumps(data))
            self.assertEqual([(e["origin"], e["destination"]) for e in data["crossSourceLinks"]],
                             [("First", "Second"), ("Second", "First")])
            self.assertEqual(data["crossSourceLinks"][1]["targetMeaning"], "new")
            self.assertEqual(story.context(home, dict(observer="Atlas"))["collection"], "Second")

    def test_local_field_guide_has_all_screens_and_controls(self):
        import re
        import field_guide
        base = Path(__file__).parent
        guide, shortcuts = (base/"guide.h").read_text(encoding="utf-8").split("inline constexpr const wchar_t* shortcuts")
        fields = re.findall('L"([^"]*)"',guide)
        topics = [fields[i:i+4] for i in range(0,len(fields),4)]
        lines = re.findall('L"([^"]*)"',shortcuts)
        with TemporaryDirectory() as folder:
            home = Path(folder)
            collection = home/"PerspectiveSources"/"Test"
            (collection/"Originals").mkdir(parents=True)
            session = home/"guide.json"
            story.save(session,dict(kind="guide",collection="Test",topics=topics,shortcuts=lines))
            with patch("story.init_log"), patch("story.request") as api, patch("os.startfile") as opener, patch("tkinter.messagebox.showerror") as error:
                story.main(session)
                api.assert_not_called()
                error.assert_not_called()
                pdf = next((collection/"PDFs").glob("Journey Field Guide*.pdf"))
                opener.assert_called_once_with(pdf)
            reader = PdfReader(pdf)
            table = field_guide.Controls()
            table.feed((base/"Controls.html").read_text(encoding="utf-8-sig"))
            self.assertEqual(len(reader.outline),len(topics)+len(table.groups))
            content = "".join("".join(page.extract_text().split()) for page in reader.pages)
            expected = lines+[field for topic in topics for field in topic]
            expected.extend(cell for _,rows in table.groups for row in rows for cell in row)
            for value in expected:
                if "".join(value.split()) not in content:
                    self.fail("Missing field: "+ascii(value))

    def test_folder_save_and_open(self):
        import os
        from contextlib import ExitStack
        with TemporaryDirectory() as folder, ExitStack() as stack:
            home = Path(folder)
            session = home / "test.json"
            session.write_text(json.dumps(dict(observer="Atlas")), encoding="utf-8")
            graph = dict(summary="One question", axes=[], views=[])
            (home/"observers.jsonl").write_text(json.dumps(dict(collection="Test", analysis=graph)), encoding="utf-8")
            scene = dict(heading="Opening", paragraphs=["Hello."])
            stack.enter_context(patch.dict(os.environ, {"JIP_CHATGPT_TOKEN":"dummy"}))
            for name, value in [("story.init_log",None), ("tkinter.Tk.deiconify",None),
                                ("tkinter.filedialog.askdirectory",folder),
                                ("tkinter.messagebox.askokcancel",True),
                                ("tkinter.messagebox.askyesno",True),
                                ("story.request",dict(title="The first step", scenes=[scene]*3))]:
                stack.enter_context(patch(name, return_value=value))
            errors = stack.enter_context(patch("tkinter.messagebox.showerror"))
            opener = stack.enter_context(patch("os.startfile"))
            story.main(session)
            errors.assert_not_called()
            opener.assert_called_once_with(next((home/"PerspectiveSources"/"PDFs").glob("*.pdf")))
            self.assertFalse((home/"pdf-folder.json").exists())

    def test_view_is_four_scoped_pages_and_opens_automatically(self):
        import os
        from contextlib import ExitStack
        selection = dict(kind="view", localTitle="Casey → Doubt", target={"name":"Doubt","source":"Sample · 3 occurrences · 2.1","excerpt":"One line"},
                         lenses=[{"observer":"Echo"}], stage="inside", **{"from":{"name":"You"}})
        pages = {k:[f"Specific paragraph for {k}."] for k in story.VIEW_PAGES}
        with TemporaryDirectory() as folder, ExitStack() as stack:
            home = Path(folder)
            session = home/"view.json"
            session.write_text(json.dumps(selection),encoding="utf-8")
            story.save(home/"interpret-folder.json",dict(folder=folder))
            stack.enter_context(patch.dict(os.environ, {"JIP_CHATGPT_TOKEN":"dummy"}))
            for name, value in [("story.init_log",None), ("tkinter.Tk.deiconify",None),
                                ("tkinter.messagebox.askokcancel",True)]:
                stack.enter_context(patch(name,return_value=value))
            ask = stack.enter_context(patch("tkinter.messagebox.askyesno"))
            choose = stack.enter_context(patch("tkinter.filedialog.askdirectory", return_value=folder))
            errors = stack.enter_context(patch("tkinter.messagebox.showerror"))
            opener = stack.enter_context(patch("os.startfile"))
            provider = stack.enter_context(patch("story.request",return_value=pages))
            story.main(session)
            errors.assert_not_called()
            ask.assert_not_called()
            choose.assert_not_called()
            output = next((home/"PerspectiveSources"/"PDFs").glob("*.pdf"))
            opener.assert_called_once_with(output)
            self.assertNotIn("Casey",json.dumps(provider.call_args.args[2]))
            pdf = PdfReader(output)
            self.assertEqual(len(pdf.pages),4)
            self.assertIn("passage 2.1",pdf.pages[2].extract_text())
            for page, (key, label) in zip(pdf.pages,story.VIEW_PAGES.items()):
                text = page.extract_text()
                self.assertIn(label,text)
                self.assertIn(selection["localTitle"],text)
                self.assertIn(pages[key][0],text)

    def test_recorded_dialog_uses_saved_folder_and_opens_tale(self):
        import os
        from contextlib import ExitStack
        with TemporaryDirectory() as folder, ExitStack() as stack:
            home = Path(folder)
            session = home/"journey.json"
            stop = dict(observer="Atlas", name="River", startMs=0, endMs=10000)
            story.save(session,dict(kind="journey",localTitle="The route",stops=[stop]))
            story.save(home/"story-folder.json",dict(folder=folder))
            stack.enter_context(patch.dict(os.environ, {"JIP_CHATGPT_TOKEN":"dummy"}))
            for name in ["story.init_log", "tkinter.Tk.deiconify"]:
                stack.enter_context(patch(name))
            choose = stack.enter_context(patch("tkinter.filedialog.askdirectory",return_value=folder))
            consent = stack.enter_context(patch("tkinter.messagebox.askokcancel",return_value=True))
            errors = stack.enter_context(patch("tkinter.messagebox.showerror"))
            opener = stack.enter_context(patch("os.startfile"))
            chapter = dict(heading="My crossing",paragraphs=["I followed the river."])
            stack.enter_context(patch("story.request",return_value=dict(chapter_1=chapter)))
            story.main(session)
            errors.assert_not_called()
            choose.assert_not_called()
            self.assertIn("The route",consent.call_args.args[1])
            output = next((home/"PerspectiveSources"/"PDFs").glob("Journey Tale*.pdf"))
            opener.assert_called_once_with(output)
            self.assertEqual(PdfReader(output).metadata.author,"Atlas")

    def test_collection_and_mixed_folders(self):
        with TemporaryDirectory() as folder:
            home = Path(folder)
            root = home/"PerspectiveSources"
            (root/"First"/"Originals").mkdir(parents=True)
            self.assertEqual(story.pdf_folder(home,dict(collection="First")),root/"First"/"PDFs")
            group = [{"source":"First  ·  12 occurrences  ·  1.1"}]
            self.assertEqual(story.pdf_folder(home,dict(stops=group)),root/"First"/"PDFs")
            group.append({"source":"Second"})
            self.assertEqual(story.pdf_folder(home,dict(stops=group)),root/"PDFs")
            self.assertEqual(story.pdf_folder(home,dict(collection="../bad")),root/"PDFs")

    def test_half_hour_journey_preserves_evidence_and_prior_findings(self):
        stops = [dict(name="Practice" if i%2 else "Trust", observer="Atlas",
                      startMs=i*12000, endMs=(i+1)*12000, support="They followed through.",
                      linkReason="Practice makes follow-through observable.") for i in range(150)]
        data = dict(kind="journey", localTitle="Trust over time", stops=stops)
        def write(key, task, payload, shape, **options):
            return {name:dict(heading="Follow-through", paragraphs=["What changed?"]) for name in shape}
        with patch.object(story,"request",side_effect=write) as provider:
            report = story.journey_report(data,"dummy",{})
            calls = [call.args[2] for call in provider.call_args_list]
            self.assertEqual(len(calls),5)
            self.assertEqual([s for c in calls for group in c["chapters"].values() for s in group],stops)
            self.assertIn("Follow-through",calls[-1]["priorFindings"])
            self.assertEqual(len(calls[-1]["overview"]),19)
            self.assertEqual(len(PdfReader(BytesIO(story.render(report,data))).pages),19)
            self.assertTrue(report["scenes"][-1]["span"].endswith("30:00"))

    def test_whole_journey_preserves_returns_and_observer_switches(self):
        stops = [dict(name=name,observer=voice,startMs=i*1000,endMs=(i+1)*1000)
                 for i,(name,voice) in enumerate([("Rain","Atlas"),("Mist","Atlas"),
                     ("Rain","Echo"),("Wind","Sage"),("Wind","Echo"),
                     ("Rain","Atlas"),("Sun","Atlas"),("Home","Echo")])]
        data = dict(kind="journey",localTitle="A local file",stops=stops)
        def write(key, task, payload, shape, **options):
            self.assertNotIn(data["localTitle"],json.dumps(payload))
            return {name:dict(heading="The weather",paragraphs=["I followed a cloud."]) for name in shape}
        with TemporaryDirectory() as folder, patch.object(story,"request",side_effect=write) as provider:
            path = story.create(Path(folder),data,"dummy",{})
            pdf = PdfReader(path)
            self.assertEqual(len(pdf.pages),6)
            self.assertEqual(provider.call_count,2)
            calls = [call.args[2] for call in provider.call_args_list]
            self.assertEqual([stop for call in calls for group in call["chapters"].values() for stop in group],stops)
            self.assertFalse(calls[0]["last_batch"])
            self.assertTrue(calls[1]["last_batch"])
            self.assertIn("earlier_chapter",calls[1])
            for page, group in zip(pdf.pages,story.journey_chapters(stops)):
                text = page.extract_text()
                self.assertIn(group[0]["observer"],text)
                self.assertIn(" → ".join(s["name"] for s in group),text)
            self.assertIn("0:07 – 0:08",pdf.pages[-1].extract_text())

    def test_three_pages_and_overflow_guard(self):
        sample = dict(title="A & B", scenes=[
            dict(heading=f"Trip {i}", paragraphs=["I checked <twice> & smiled."]*5)
            for i in range(3)])
        data = dict(observer="Atlas", collection="Sample")
        with TemporaryDirectory() as folder, patch.object(story, "request", return_value=sample):
            output = story.create(Path(folder), data, "dummy", {})
            pages = PdfReader(output).pages
            self.assertEqual(len(pages), 3)
            for i, page in enumerate(pages):
                text = page.extract_text()
                self.assertIn(f"Trip {i}", text)
                self.assertEqual(text.count("<twice>"), 5)
            with self.assertRaises(ValueError):
                story.render(dict(sample, scenes=sample["scenes"]*2), data)
            sample["scenes"][0]["paragraphs"] = ["long sentence " * 1000]
            with self.assertRaises(ValueError):
                story.render(sample, data)
