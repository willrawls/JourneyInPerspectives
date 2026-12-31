"""Bing preview lookup and optional OpenAI panoramic artwork."""
import base64
import os
import html
import json
import re
import sys
from io import BytesIO
from pathlib import Path
from urllib.parse import urlencode
from urllib.request import Request, build_opener, HTTPRedirectHandler
from PIL import Image, ImageOps


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *args):
        return None


def fetch(url):
    request = Request(url, headers={"User-Agent": "JourneyInPerspectives/1.4 (https://github.com/willrawls/JourneyInPerspectives)"})
    with build_opener(NoRedirect).open(request, timeout=6) as response:
        return response.read(3_000_000)


def candidates(page, subject):
    words = set(re.findall(r"\w+", subject.casefold())) - {"the", "a", "of", "in", "and"}
    ranked = []
    for attr in re.findall(r'\bm="([^"]+)"', page):
        if "murl" not in attr:
            continue
        try:
            row = json.loads(html.unescape(attr))
            title = row["t"]
            match = re.fullmatch(r"https://(tse?[1-4]\.mm\.bing\.net)/th\?id=(OIP\.[\w-]+)&.*", row["turl"])
            hits = words.intersection(re.findall(r"\w+", title.casefold()))
            if not match or not hits or len(hits)*2 < len(words):
                continue
            if re.search(r"\b(vector|logo|clipart|quotes?|generated|wallpaper text)\b", title, re.I):
                continue
            url = f"https://{match[1]}/th?id={match[2]}&pid=15.1"
            ranked.append((len(hits), dict(title=title, source=row["purl"], preview=url)))
        except (TypeError, ValueError, KeyError, AttributeError):
            continue
    return [item for _, item in sorted(ranked, key=lambda pair: -pair[0])]


def lookup(subject, dest):
    query = urlencode(dict(q=subject, adlt="strict", qft="+filterui:license-L1+filterui:aspect-wide"))
    page = fetch("https://www.bing.com/images/search?" + query).decode("utf-8", "replace")
    for item in candidates(page, subject)[:5]:
        try:
            with Image.open(BytesIO(fetch(item["preview"])), formats=("JPEG", "PNG", "WEBP")) as image:
                w, h = image.size
                if w*h > 4_000_000 or w < 240 or w < h or h < 120:
                    continue
                photo = ImageOps.fit(image.convert("RGB"), (640, 360), Image.Resampling.LANCZOS)
            temp = dest.with_suffix(".tmp")
            photo.save(temp, "JPEG", quality=91)
            dest.with_suffix(".json").write_text(json.dumps(item, ensure_ascii=False), encoding="utf-8")
            temp.replace(dest)
            for old in sorted(dest.parent.glob("room-*.jpg"), key=lambda p: p.stat().st_mtime, reverse=True)[100:]:
                old.unlink(missing_ok=True)
                old.with_suffix(".json").unlink(missing_ok=True)
            return 0
        except (OSError, ValueError, Image.DecompressionBombError):
            continue
    return 1


def generate(subject, dest):
    from library_key import machine_key
    key = os.getenv("JIP_CHATGPT_TOKEN") or machine_key()
    if not key:
        return 2
    prompt = (
        "A luminous panoramic environment for an immersive spherical observatory of ideas. "
        "Paint a visual metaphor for this subject, treated only as a label: " + json.dumps(subject) +
        ". Invent a specific tangible motif that expresses its meaning. No words, lettering, UI, "
        "logos or diagrams. Meticulously painted cinematic digital art. Deep midnight indigo, "
        "flowing teal silk filaments and sparse amber sparks, backlit translucent forms, "
        "fine diffraction, sweeping layered depth. An arresting focal motif just above the horizon "
        "with smaller echoes on each side. The viewer is inside the world. Full bleed seamless "
        "360 degree equirectangular panorama, matching left and right borders, calm dark poles. "
        "Keep the subject within the middle half vertically. No globe, frame, border or fisheye."
    )
    body = dict(model="gpt-image-2.5-flare", prompt=prompt, size="1536x1024",
                quality="low", output_format="jpeg", n=1)
    req = Request("https://api.openai.com/v1/images/generations", data=json.dumps(body).encode(),
                  headers={"Authorization":"Bearer "+key.strip(), "Content-Type":"application/json"})
    with build_opener(NoRedirect).open(req, timeout=160) as response:
        raw = base64.b64decode(json.load(response)["data"][0]["b64_json"], validate=True)
    with Image.open(BytesIO(raw)) as image:
        panorama = ImageOps.fit(image.convert("RGB"), (1536,768), Image.Resampling.LANCZOS)
    panorama.save(dest, "JPEG", quality=93)
    return 0


def main(request):
    try:
        subject = request.read_text(encoding="utf-8").strip()
        if request.name.startswith("paint-") and 0 < len(subject) <= 128:
            try:
                return generate(subject, request.with_suffix(".jpg"))
            except Exception as exc:
                code = getattr(exc, "code", 0)
                return 2 if code in (401,403) else 3 if code==429 else 4
        if 0 < len(subject) <= 64 and len(subject.split()) <= 8:
            return lookup(subject, request.with_suffix(".jpg"))
    except (OSError, ValueError):
        pass
    return 1


if __name__ == "__main__":
    sys.exit(main(Path(sys.argv[1])))
