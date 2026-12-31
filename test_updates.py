import hashlib
from io import BytesIO
from pathlib import Path
import tempfile
import unittest

import updates


class UpdateTests(unittest.TestCase):
    def setUp(self):
        self.content = b"fake installer"
        self.digest = hashlib.sha256(self.content).hexdigest()
        self.asset = dict(name=updates.ASSET, size=len(self.content), digest="sha256:"+self.digest)
        self.release = dict(tag_name="v1.10.0", assets=[self.asset])

    def test_numeric_stable_upgrades_only(self):
        self.assertEqual(updates.available("1.9.9", self.release), ("1.10.0", len(self.content), self.digest))
        for version in ["1.10.0", "2.0.0"]:
            self.assertIsNone(updates.available(version, self.release))
        for change in [dict(prerelease=True), dict(draft=True), dict(assets=[])]:
            self.assertIsNone(updates.available("1.0.0", self.release | change))
        self.asset["digest"] = None
        self.assertIsNone(updates.available("1.0.0", self.release))

    def test_download_verification(self):
        for payload in [self.content, b"X"*len(self.content), self.content+b"X", self.content[:-1]]:
            with tempfile.TemporaryDirectory() as tmp:
                stream = BytesIO(payload)
                stream.geturl = lambda: updates.DOWNLOAD
                args = stream, Path(tmp), len(self.content), self.digest
                if payload == self.content:
                    self.assertEqual(updates.download(*args).read_bytes(), payload)
                else:
                    with self.assertRaises(ValueError):
                        updates.download(*args)

    def test_consent_and_install_handoff(self):
        import json
        from unittest.mock import MagicMock, patch

        for choice, busy, corrupt in [(7,False,False),(6,True,False),(6,False,True),(6,False,False)]:
            with self.subTest(choice=choice,busy=busy,corrupt=corrupt), tempfile.TemporaryDirectory() as tmp:
                root=Path(tmp)
                (root/"version.txt").write_text("1.0.0",encoding="ascii")
                def stream(content):
                    data=BytesIO(content)
                    data.geturl=lambda: updates.DOWNLOAD
                    return data
                responses=[stream(json.dumps(self.release).encode()),stream(b"bad" if corrupt else self.content)]
                dll=MagicMock()
                user=dll.user32
                user.GetWindowThreadProcessId.side_effect=lambda h,p:setattr(p._obj,"value",12)
                notices=MagicMock()
                notices.askyesno.return_value=choice==6
                user.SendMessageW.return_value=0 if busy else 1
                dll.kernel32.OpenProcess.return_value=1
                dll.kernel32.WaitForSingleObject.side_effect=[258,0]
                with (patch.object(updates,"journey_ui",notices),
                      patch.object(updates.sys,"executable",str(root/"helper.exe")),
                      patch.object(updates.ctypes,"windll",dll),
                      patch.object(updates.tempfile,"tempdir",tmp),
                      patch.object(updates,"urlopen",side_effect=responses) as get,
                      patch.object(updates.os,"startfile") as launch):
                    updates.startup(1,12)
                    self.assertEqual(get.call_count,1 if choice==7 else 2)
                    self.assertEqual(user.SendMessageW.called,choice==6 and not corrupt)
                    self.assertEqual(launch.called,choice==6 and not corrupt and not busy)
                    if launch.called:
                        self.assertEqual(launch.call_args.args[0].read_bytes(),self.content)
