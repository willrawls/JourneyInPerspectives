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
