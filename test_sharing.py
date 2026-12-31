import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

import sharing
import story


class PackageLayoutTests(unittest.TestCase):
    def test_only_current_recordings_are_preselected(self):
        import tkinter as tk
        from unittest.mock import patch

        def lists(parent):
            for child in parent.winfo_children():
                if isinstance(child, tk.Listbox):
                    yield child
                yield from lists(child)

        def inspect(win):
            try:
                box=next(lists(win))
                self.assertEqual(box.size(),2)
                self.assertIn("current",box.get(0))
                self.assertIn("legacy",box.get(1))
                self.assertEqual(box.curselection(),(0,))
            finally:
                win.destroy()

        with TemporaryDirectory() as tmp, patch.dict("os.environ",LOCALAPPDATA=tmp), patch.object(tk.Tk,"mainloop",inspect):
            home=Path(tmp)
            for file in ("collection-1/current.jip","collection-2/other.jip","legacy.jip"):
                target=home/"Journeys"/file
                target.parent.mkdir(parents=True,exist_ok=True)
                target.touch()
            session=home/"session.json"
            session.write_text('{"observations":[],"journeyFolder":"collection-1"}',encoding="utf-8")
            sharing.main("export",session)

    def test_two_rows_stay_visible_during_resize(self):
        import tkinter as tk
        import time
        from unittest.mock import patch

        def inspect(win):
            try:
                buttons = win.children["actions"].winfo_children()
                self.assertEqual(len(buttons), count)
                win.update()
                widths = []
                for size in ("610x420", "1060x640", "750x555", "610x420"):
                    win.geometry(size)
                    # Windows delivers resize events asynchronously on first show.
                    target = tuple(map(int, size.split("x")))
                    expected = tuple(max(v, floor) for v, floor in zip(target, win.minsize()))
                    deadline = time.monotonic() + 2
                    while True:
                        win.update()
                        if (win.winfo_width(), win.winfo_height()) == expected:
                            break
                        if time.monotonic() > deadline:
                            self.fail(f"Dialog did not settle at {expected}, got {win.winfo_geometry()}")
                        win.after(10)
                    win.update_idletasks()
                    self.assertEqual(len({b.winfo_y() for b in buttons}), 2)
                    widths.append(buttons[0].winfo_width())
                    for b in buttons:
                        self.assertTrue(b.winfo_ismapped())
                        self.assertGreaterEqual(b.winfo_width(), b.winfo_reqwidth())
                        self.assertGreaterEqual(b.winfo_height(), b.winfo_reqheight())
                        for axis in ("x", "y"):
                            offset = getattr(b, "winfo_root"+axis)() - getattr(win, "winfo_root"+axis)()
                            extent = "winfo_width" if axis == "x" else "winfo_height"
                            self.assertGreaterEqual(offset, 0)
                            self.assertLessEqual(offset + getattr(b, extent)(), getattr(win, extent)())
                self.assertGreater(widths[1], widths[0])
                self.assertEqual(widths[-1], widths[0])
            finally:
                win.destroy()

        with TemporaryDirectory() as tmp, patch.dict("os.environ", LOCALAPPDATA=tmp), patch.object(tk.Tk, "mainloop", inspect):
            for mode, count in [("export", 6), ("import", 4)]:
                session = Path(tmp)/"session.json"
                session.write_text('{"observations":[]}', encoding="utf-8")
                sharing.main(mode, session)


class SharingTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.home = Path(tmp.name)
        self.root = self.home/"PerspectiveSources"
        originals = self.root/"Book"/"Originals"
        originals.mkdir(parents=True)
        (originals/"private.txt").write_text("One test works. "+"Not for distribution. "*50, encoding="utf-8")
        term = dict(term="test", count=3, quote="One test works. Not for distribution.",
                    weights={"Field":0.9}, passage="1.1", ignored="private data")
        self.rows = [dict(collection="Book",terms=[term],files="private.txt")]
        (self.home/"observers.jsonl").write_text(json.dumps(self.rows[0])+"\n",encoding="utf-8")
        (self.home/"explorer.txt").write_text("Personal profile",encoding="utf-8")
        (self.home/"analysis-settings.json").write_text("Private setting",encoding="utf-8")

    def test_observer_edits_keep_recording_order(self):
        rows=[dict(name="Test",base="Echo",subjects=["Light"]),
              dict(updateObserver="Test",display="Lumen",subjects=["Paper"],axes=["Depth"]),
              dict(updateObserver="Test",deleted=True)]
        self.assertEqual(sharing.public_rows(rows,[],False),rows)
        with self.assertRaises(ValueError):
            sharing.public_rows([dict(updateObserver="Test",display="Unsafe",subjects=[])],[],False)

    def test_axis_only_perspective_survives_export(self):
        row=dict(name="Lumen",base="Echo",subjects=[],axes=["Light","Field","Hue","Depth","Scale"])
        self.assertEqual(sharing.public_rows([row],[],False),[row])
        with self.assertRaises(ValueError):
            sharing.public_rows([dict(row,axes=[])],[],False)

    def test_paintings_share_labels_and_round_trip_offline(self):
        self.assertEqual(sharing.painting_name(" Memory "),"paint-3348685368019988462.jpg")
        self.assertNotEqual(sharing.painting_name("Memories"),sharing.painting_name("Memory"))
        blob=(Path(__file__).parent/"art"/"memory.jpg").read_bytes()
        pictures=self.root/"Book"/"Paintings"
        pictures.mkdir()
        for name in ("test","Light","secret"):
            (pictures/sharing.painting_name(name)).write_bytes(blob)
        (pictures/"private.jpg").write_bytes(b"private data")
        tables=dict(nodes=["You","Book / test"],observers=["You"],dimensions=["Light","Test"])
        package = sharing.publish(self.home,self.root,[],[],[],tables=tables,validator=lambda f:None)
        data=json.loads(package.read_text(encoding="utf8"))
        self.assertEqual(set(data["paintings"]),{"test","light"})
        self.assertEqual(data["contents"]["paintingCount"],2)
        folder=sharing.install(package,self.root,lambda f:None)
        self.assertEqual((folder/"Paintings"/sharing.painting_name("TEST")).read_bytes(),blob)
        again=sharing.publish(folder,self.root,[],[],[],tables=tables,validator=lambda f:None)
        self.assertEqual(json.loads(again.read_text(encoding="utf8"))["paintings"],data["paintings"])
        for bad in [{"test":"YWJj"},{"../secret":data["paintings"]["test"]}]:
            data["paintings"]=bad
            package.write_text(json.dumps(data),encoding="utf8")
            with self.assertRaises(ValueError):
                sharing.install(package,self.root,lambda f:None)
        self.assertEqual(list((self.root/"Imports").iterdir()),[folder])

    def test_allowlist_and_isolated_install(self):
        path = sharing.publish(self.home,self.root,[],[],[],validator=lambda f:None)
        text=path.read_text(encoding="utf-8")
        self.assertTrue(path.name.endswith(".journey.json"))
        self.assertIn('\n  "format":', text)
        self.assertIn("One test works.", text)
        for excluded in ("private data","private.txt","Not for distribution","Personal profile","Private setting"):
            self.assertNotIn(excluded,text)
        folders = [sharing.install(path,self.root,lambda f:None) for _ in range(2)]
        self.assertNotEqual(*folders)
        self.assertFalse((folders[0]/"PerspectiveSources").exists())
        self.assertEqual(json.loads((self.home/"observers.jsonl").read_text(encoding="utf-8")),self.rows[0])

    def test_evidence_limits(self):
        tiny=self.root/"Book"/"Originals"/"private.txt"
        tiny.write_text("One test works.",encoding="utf-8")
        for evidence in (True,False):
            rows=sharing.public_rows(self.rows,[],evidence,self.home)
            self.assertEqual(rows[0]["terms"][0]["quote"],"")
        manual=dict(source="River | My private text. Another line.",base="Echo",anchor="You")
        meta=[[dict(title="River",mentions=["Water"])]]
        clean=sharing.public_rows([manual],meta,False,self.home)[0]
        self.assertNotIn("source",clean)
        self.assertNotIn("private",str(clean))
        self.assertEqual(clean["observations"][0]["mentions"],["Water"])
        with self.assertRaises(ValueError):
            sharing.public_rows([manual],[],True)

    def test_unsafe_or_extra_entries_are_rejected(self):
        path=self.home/"broken.jipack"
        for name in ("../bad.jip","C:\\bad.jip","NUL.jip","x.jip:other","bad.exe"):
            with self.assertRaises(ValueError):
                sharing.safe_name(name,".jip")
        with ZipFile(path,"w") as z:
            z.writestr("manifest.json",json.dumps(dict(format=sharing.LEGACY,journeys=[],network=[],reports=[])))
            z.writestr("../unexpected.txt","secret")
        with self.assertRaises(ValueError):
            sharing.install(path,self.root,lambda f:None)
        self.assertFalse(list((self.root/"Imports").iterdir()))

    def test_incompatible_recording_never_committed(self):
        path=self.home/"invalid.jip"
        path.write_bytes(b"JIP1 1 1 1 1 1 1\n")
        def reject(folder):
            raise ValueError("wrong graph")
        with self.assertRaises(ValueError):
            sharing.publish(self.home,self.root,[],[path],[],validator=reject)
        for sub in ("Imports","Exports"):
            self.assertFalse(list((self.root/sub).glob("*")))

    def test_legacy_archive(self):
        old=self.home/"legacy.jipack"
        with ZipFile(old,"w") as z:
            z.writestr("manifest.json",json.dumps(dict(format=sharing.LEGACY,network=self.rows,
                                                       journeys=["Trip.jip"],reports=[])))
            z.writestr("journeys/0.jip",b"JIP1 1 1 1 1 1 1\n")
        folder=sharing.install(old,self.root,lambda f:None)
        self.assertTrue((folder/"Journeys"/"Trip.jip").exists())

    def test_named_replay_and_bookmarks(self):
        path=self.home/"Trip.jip"
        frames="0 0 1 0 2 0 1 1 0 0 0 0 1 0 0 0 0 0 0 -1 1 1 0 0 -1 0 0 0 1 1 1 1 1 1 0.8 1 0.75 1 0 0.25"
        path.write_text("JIP1 2 2 1 18446744073709551610 100 1\n"+frames+"\n"+
                        "50 "+frames[2:]+"\n100 1 "+frames[4:]+"\n",encoding="ascii")
        tables=dict(nodes=["You","Café"],observers=["You","Atlas"],dimensions=["Time"])
        (self.home/"views.txt").write_text("Café\n1 0 0 2 1 0.8 1 0.75 0 0 0 1 0 0 0 0 1 -1 0 0 0.25\n",encoding="utf-8")
        package=sharing.publish(self.home,self.root,[],[path],[],validator=lambda f:None,tables=tables)
        text=package.read_text(encoding="utf-8")
        self.assertIn("Café",text)
        data=json.loads(text)
        trip=data["journeys"][0]
        self.assertEqual(data["contents"]["routes"][0]["stops"],["Atlas → You","Atlas → Café"])
        self.assertEqual(trip["visits"][0]["frames"][0]["space"],"Informational")
        self.assertEqual([v["point"] for v in trip["visits"]],["You","Café"])
        self.assertEqual(trip["visits"][0]["observer"],"Atlas")
        self.assertEqual(trip["visits"][0]["frames"][1],dict(atMs=50))
        self.assertEqual(data["bookmarks"][0]["pivots"],{"Time":0.25})
        folder=sharing.install(package,self.root,lambda f:None)
        self.assertEqual(sharing.Names(tables).journey(folder/"Journeys"/path.name),trip)
        self.assertEqual(sharing.Names(tables).bookmarks((folder/"views.txt").read_text(encoding="utf-8").splitlines()),data["bookmarks"])
        with self.assertRaises(ValueError):
            sharing.unique_keys([("time",0),("time",1)])

    def test_report_roundtrip(self):
        path=self.home/"Journey Story.pdf"
        data=dict(collection="Book", observer="Echo")
        path.write_bytes(story.render(dict(title="My story",scenes=[
            dict(heading="Rain → River",paragraphs=["We followed the water."])]),data))
        package=sharing.publish(self.home,self.root,[],[],[path],validator=lambda f:None)
        folder=sharing.install(package,self.root,lambda f:None)
        lines=sharing.pages(folder/"PDFs"/path.name)[0]
        self.assertIn("Rain → River",[line[3] for line in lines])
