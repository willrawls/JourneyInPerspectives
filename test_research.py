import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from pypdf import PdfReader

import research
import story


def response(url="https://example.org/study?a=1&b=2"):
    citation = dict(type="url_citation", title="Trial & replication", url=url, start_index=14, end_index=17)
    return dict(status="completed", output=[
        dict(type="web_search_call", status="completed"),
        dict(type="message", content=[dict(type="output_text", text="Sample result [1]\nUncited claim",
                                           annotations=[citation])])])


class Investigations(unittest.TestCase):
    def setUp(self):
        self.data = dict(kind="research", localTitle="Private name", target=dict(name="Practice", excerpt="Private passage"),
                         question="How does practice affect recall?", lenses=[dict(observer="Echo")],
                         indirectPaths=[dict(via=[dict(name="Time")], destination=dict(name="Recall"))])

    def test_untitled_source(self):
        self.assertEqual(story.citation_label("https://example.org/Study_2006.pdf#page=4","untitled"),
                         "example.org - Study 2006.pdf (p. 4)")

    def test_multiline_edit(self):
        import journey_ui as ui
        root=ui.tk.Tk()
        root.withdraw()
        ui.theme(root)
        def descendants(win):
            for child in win.winfo_children():
                yield child
                yield from descendants(child)
        def edit():
            field=next(w for w in descendants(root) if isinstance(w,ui.tk.Text))
            field.focus_force()
            field.event_generate("<Return>")
            field.insert("insert","Second line")
            field.event_generate("<Control-Return>")
        def timeout():
            for child in root.winfo_children():
                child.destroy()
        root.after(150,edit)
        root.after(2000,timeout)
        try:
            result=ui.panel("Investigate","Review the question",root,kind="question",
                            initialvalue="First line",buttons=("Continue","Cancel"))
            self.assertEqual(result,"First line\nSecond line")
        finally:
            root.destroy()

    def test_query(self):
        prompt = research.question(self.data)
        self.assertIn("Recall",prompt)
        self.assertNotIn("Private",prompt)
        self.assertEqual(research.question(dict(target=dict(name="You"))),"")

    def test_a_weak_citation_does_not_get_laundered_by_a_second_link(self):
        result = response()
        refs = result["output"][1]["content"][0]["annotations"]
        refs.append(dict(refs[0],url="https://www.sweetstudy.com/test"))
        with self.assertRaises(ValueError):
            research.evidence(result)
        refs[1].update(url="https://example.com/page", title="Psychology homework help")
        with self.assertRaises(ValueError):
            research.evidence(result)

    def test_no_search_no_citations_or_invalid_urls(self):
        for url in ["javascript:alert(1)", "file:///C:/file", "https://bad url", "https://a@b/"]:
            with self.assertRaises(ValueError):
                research.evidence(response(url))
        result = response()
        result["output"].pop(0)
        with self.assertRaises(ValueError):
            research.evidence(result)

    @patch("research.responses", return_value=response())
    @patch("research.request")
    def test_only_question_goes_to_search_and_pdf_has_source(self, analysis, web):
        analysis.return_value = {k:[dict(text="A result.",support=["E1"])] for k in research.SECTIONS}
        with TemporaryDirectory() as folder:
            path = story.create(Path(folder),self.data,"dummy",{})
            pdf = PdfReader(path)
            self.assertEqual(len(pdf.pages),4)
            for page in pdf.pages:
                link = page["/Annots"][0].get_object()["/A"]["/URI"]
                self.assertEqual(link,"https://example.org/study?a=1&b=2")
                self.assertIn("Trial & replication",page.extract_text())
        body = web.call_args.args[1]
        self.assertEqual(body["input"],self.data["question"])
        self.assertNotIn("Private",json.dumps(body))
        self.assertEqual(body["tool_choice"],"required")
        payload = json.dumps(analysis.call_args.args[2])
        self.assertNotIn("Uncited claim",payload)
        self.assertIn("Private passage",payload)
        self.assertNotIn("Private name",payload)
        analysis.return_value["evidence"][0]["support"] = ["E9"]
        with self.assertRaises(ValueError):
            research.investigate(self.data,"dummy",{})
