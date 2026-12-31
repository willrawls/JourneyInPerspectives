import html
import json
import tempfile
import unittest
from io import BytesIO
from pathlib import Path
from unittest.mock import patch
from PIL import Image
import node_pictures as pictures


def result(title="Ocean waves", host="ts1.mm.bing.net"):
    attrs = dict(t=title, murl="unused", purl="https://example.org/source",
                 turl=f"https://{host}/th?id=OIP.sample&pid=15.1")
    return '<a m="' + html.escape(json.dumps(attrs)) + '">'


class Pictures(unittest.TestCase):
    @patch("node_pictures.build_opener")
    def test_panorama(self, opener):
        import base64
        data = BytesIO()
        Image.new("RGB",(300,200)).save(data,"JPEG")
        payload = {"data":[{"b64_json":base64.b64encode(data.getvalue()).decode()}]}
        opener.return_value.open.return_value = BytesIO(json.dumps(payload).encode())
        with tempfile.TemporaryDirectory() as folder, patch.dict(pictures.os.environ,JIP_CHATGPT_TOKEN="dummy"):
            request = Path(folder)/"paint-123.txt"
            request.write_text("memory",encoding="utf-8")
            self.assertEqual(pictures.main(request),0)
            body=json.loads(opener.return_value.open.call_args.args[0].data)
            self.assertIn("memory",body["prompt"])
            self.assertNotIn("dummy",body["prompt"])
            with Image.open(request.with_suffix(".jpg")) as im:
                self.assertEqual(im.size,(1536,768))

    def test_filter(self):
        page = result("Roses") + result("Ocean logo") + result(host="evil.example") + result()
        rows = pictures.candidates(page, "Ocean waves")
        self.assertEqual([r["title"] for r in rows], ["Ocean waves"])
        self.assertEqual(pictures.candidates("invalid", "Ocean"), [])

    @patch("node_pictures.fetch")
    def test_preview(self, fetch):
        data = BytesIO()
        Image.new("RGB", (400, 300)).save(data, "PNG")
        fetch.side_effect = [result().encode(), data.getvalue()]
        with tempfile.TemporaryDirectory() as folder:
            request = Path(folder)/"room-1.txt"
            request.write_text("Ocean waves", encoding="utf-8")
            self.assertEqual(pictures.main(request), 0)
            with Image.open(request.with_suffix(".jpg")) as im:
                self.assertEqual(im.size, (640, 360))
            self.assertIn("example.org", request.with_suffix(".json").read_text(encoding="utf-8"))
            self.assertIn("adlt=strict", fetch.call_args_list[0].args[0])
            self.assertTrue(fetch.call_args.args[0].startswith("https://ts1.mm.bing.net/"))

    @patch("node_pictures.fetch", side_effect=TimeoutError)
    def test_skip_and_timeout(self, fetch):
        with tempfile.TemporaryDirectory() as folder:
            request = Path(folder)/"room-2.txt"
            request.write_text("private " * 12, encoding="utf-8")
            self.assertEqual(pictures.main(request), 1)
            fetch.assert_not_called()
            request.write_text("ocean", encoding="utf-8")
            self.assertEqual(pictures.main(request), 1)
            self.assertFalse(request.with_suffix(".jpg").exists())
