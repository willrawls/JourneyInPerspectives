"""Background check for the installed Windows build. No local data is uploaded."""
import ctypes
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import tempfile
from urllib.request import Request, urlopen

LATEST = "https://api.github.com/repos/willrawls/JourneyInPerspectives/releases/latest"
DOWNLOAD = "https://alreadyhere.training/journeys/latest"
ASSET = "JourneyInPerspectivesSetup.exe"


def version(value):
    if not re.fullmatch(r"\d{1,5}\.\d{1,5}\.\d{1,5}", value):
        raise ValueError("Invalid version")
    return tuple(map(int, value.split(".")))


def available(current, release):
    tag = release["tag_name"]
    if release.get("draft") or release.get("prerelease") or not tag.startswith("v"):
        return None
    if version(tag[1:]) <= version(current):
        return None
    for asset in release["assets"]:
        if asset["name"] == ASSET and 0 < asset["size"] <= 512 * 1024**2:
            digest = asset.get("digest") or ""
            if re.fullmatch(r"sha256:[a-f0-9]{64}", digest):
                return tag[1:], asset["size"], digest[7:]
    return None


def download(stream, folder, size, digest):
    if not stream.geturl().startswith("https://"):
        raise ValueError("Insecure download")
    target = folder / ASSET
    actual = hashlib.sha256()
    with target.open("xb") as output:
        while block := stream.read(256 * 1024):
            size -= len(block)
            if size < 0:
                raise ValueError("Unexpected installer size")
            actual.update(block)
            output.write(block)
    if size or actual.hexdigest() != digest:
        raise ValueError("Installer verification failed")
    return target


def startup(hwnd, pid):
    try:
        current = Path(sys.executable).with_name("version.txt").read_text(encoding="ascii").strip()
        with urlopen(Request(LATEST, headers={"User-Agent":"JourneyInPerspectives"}), timeout=6) as response:
            if not response.geturl().startswith("https://"):
                return
            update = available(current, json.loads(response.read(1024*1024)))
    except Exception:
        return  # Offline launches must not interrupt exploration.
    if not update:
        return
    user = ctypes.windll.user32
    kernel = ctypes.windll.kernel32
    window = ctypes.c_void_p(hwnd)
    owner = ctypes.c_ulong()
    user.GetWindowThreadProcessId(window, ctypes.byref(owner))
    if owner.value != pid:
        return
    kernel.OpenProcess.restype = ctypes.c_void_p
    process = ctypes.c_void_p(kernel.OpenProcess(0x100000, False, pid))
    if not process:
        return
    new, size, digest = update
    try:
        question = (f"Journey {new} is available. You have {current}.\n\n"
                    f"Download {size/1024**2:.1f} MB, close Journey and open Windows Setup?\n"
                    "Your collections and recordings will stay in place. Choose No to continue exploring.")
        if user.MessageBoxW(window, question, "Journey update", 0x124) != 6:
            return
        with tempfile.TemporaryDirectory(prefix="JourneyUpdate-") as tmp:
            with urlopen(DOWNLOAD, timeout=45) as stream:
                setup = download(stream, Path(tmp), size, digest)
            # Only the native app knows if a recording or other work is active.
            if kernel.WaitForSingleObject(process, 0) == 258:
                if user.SendMessageW(window, 0x8000+17, 0, 0) != 1:
                    user.MessageBoxW(window, "Finish your current activity and restart Journey to try again.",
                                     "Update postponed", 0x40)
                    return
            if kernel.WaitForSingleObject(process, 10000) != 0:
                raise OSError("App still running")
            # Move the verified file out of the temporary directory. Setup must
            # outlive this helper so it can replace JourneySupport.exe.
            import uuid
            destination = Path(tmp).parent / f"JourneySetup-{new}-{uuid.uuid4().hex}.exe"
            setup.rename(destination)
            kernel.SetDllDirectoryW(None)
            os.startfile(destination)
    except Exception:
        user.MessageBoxW(None, "Could not download, verify or start the update. Restart Journey to retry or visit\n"+DOWNLOAD,
                         "Journey update", 0x30)
    finally:
        kernel.CloseHandle(process)
