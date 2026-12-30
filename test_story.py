import json
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

from pypdf import PdfReader

import story


class StoryTests(unittest.TestCase):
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
            self.assertEqual(story.context(home, dict(observer="Atlas"))["collection"], "Second")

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
            opener.assert_called_once_with(next(home.glob("*.pdf")))
            self.assertEqual(story.read(home/"story-folder.json")["folder"], folder)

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
            choose = stack.enter_context(patch("tkinter.filedialog.askdirectory"))
            errors = stack.enter_context(patch("tkinter.messagebox.showerror"))
            opener = stack.enter_context(patch("os.startfile"))
            provider = stack.enter_context(patch("story.request",return_value=pages))
            story.main(session)
            errors.assert_not_called()
            ask.assert_not_called()
            choose.assert_not_called()
            output = next(home.glob("*.pdf"))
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
