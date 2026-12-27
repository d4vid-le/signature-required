#!/usr/bin/env python3
"""Generate the web presentation branding for Signature Required (icons + social card).

Writes into the project's Wasm page template, so the next BuildCookRun stages them at the
site root:
  Build/Wasm/Branding/app-icon.png           512x512  PWA / install icon (rounded, transparent corners)
  Build/Wasm/Branding/app-icon-maskable.png  512x512  Android adaptive icon (full bleed, art in safe zone)
  Build/Wasm/Template/favicon-32.png / favicon-16.png / favicon.ico (16+32+48)
  Build/Wasm/Template/shell/og-image.png     1200x630 Open Graph / Twitter card

The art follows the start gate: near-black tile, gold (#f0b429) condensed monogram, off-white
signature swash (the same paths as shell/intro.js).

Needs Playwright + Chrome (the repo's web venv):
  /Users/dblab/ue-web-venv/bin/python tools/ue/make_web_branding.py
"""
import os
import struct
import sys

from playwright.sync_api import sync_playwright

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
OUT = os.path.join(REPO, "signature-required_ue", "SignatureRequired", "Build", "Wasm", "Template")
BRAND = os.path.join(REPO, "signature-required_ue", "SignatureRequired", "Build", "Wasm", "Branding")

SWASH_PATHS = (
    '<path d="M14 50 C38 12 58 58 78 30 C90 14 96 48 110 44 C120 41 118 24 132 29 C150 36 160 52 178 26 '
    'C191 8 196 48 210 44 C228 38 236 26 252 36 C270 47 285 38 300 26 C318 12 335 46 352 34 C371 21 389 30 418 19"/>'
    '<path d="M150 55 C205 48 260 58 324 49 C355 45 382 49 408 41"/>'
)

ICON_HTML = """<!doctype html><html><head><meta charset="utf-8"><style>
  html, body {{ margin:0; padding:0; background:transparent; overflow:hidden; }}
  .tile {{ position:relative; width:1024px; height:1024px; overflow:hidden;
    border-radius:{radius}px;
    background:radial-gradient(118% 100% at 30% 0%, #191d24 0%, #0a0c0f 44%, #050607 100%); }}
  .tile:after {{ content:''; position:absolute; inset:0; border-radius:{radius}px;
    box-shadow:inset 0 0 0 8px rgba(240,180,41,0.18); }}
  .glow {{ position:absolute; inset:0;
    background:radial-gradient(58% 46% at 50% 86%, rgba(240,180,41,0.24), transparent 70%); }}
  .grid {{ position:absolute; inset:0; opacity:0.05;
    background-image:linear-gradient(rgba(255,255,255,0.8) 1px, transparent 1px),
      linear-gradient(90deg, rgba(255,255,255,0.8) 1px, transparent 1px);
    background-size:96px 96px;
    -webkit-mask-image:radial-gradient(ellipse at 50% 48%, #000 10%, transparent 72%); }}
  .wrap {{ position:absolute; inset:0; display:flex; flex-direction:column; align-items:center;
    justify-content:center; transform:scale({scale}) translateY({shift}px); }}
  .mono {{ font-family:"Helvetica Neue", Helvetica, Arial, sans-serif; font-weight:900; font-stretch:condensed;
    font-size:560px; line-height:0.76; letter-spacing:-0.055em; padding-right:0.05em; text-align:center;
    background:linear-gradient(180deg, #ffd766 0%, #f0b429 52%, #d29212 100%);
    -webkit-background-clip:text; background-clip:text; color:transparent;
    filter:drop-shadow(0 18px 36px rgba(0,0,0,0.55)); }}
  .swash {{ width:660px; height:108px; margin-top:2px; overflow:visible; }}
  .swash path {{ fill:none; stroke:#f4f1ea; stroke-width:4.2; stroke-linecap:round; stroke-linejoin:round; opacity:0.92; }}
</style></head><body>
  <div class="tile">
    <div class="glow"></div><div class="grid"></div>
    <div class="wrap">
      <div class="mono">SR</div>
      <svg class="swash" viewBox="0 0 430 70">{swash}</svg>
    </div>
  </div>
</body></html>"""

OG_HTML = """<!doctype html><html><head><meta charset="utf-8"><style>
  html, body {{ margin:0; padding:0; background:#040507; overflow:hidden;
    font-family:"Helvetica Neue", Helvetica, Arial, sans-serif; }}
  .card {{ position:relative; width:1200px; height:630px; overflow:hidden;
    background:radial-gradient(ellipse 70% 55% at 58% 46%, rgba(240,180,41,0.11), transparent 62%),
      radial-gradient(ellipse 80% 70% at 50% 112%, rgba(255,255,255,0.05), transparent 60%), #040507; }}
  .grid {{ position:absolute; inset:0; opacity:0.055;
    background-image:linear-gradient(rgba(255,255,255,0.7) 1px, transparent 1px),
      linear-gradient(90deg, rgba(255,255,255,0.7) 1px, transparent 1px);
    background-size:72px 72px;
    -webkit-mask-image:radial-gradient(ellipse at 55% 50%, #000 20%, transparent 74%); }}
  .kicker {{ position:absolute; left:64px; top:46px; font-size:13px; font-weight:700;
    letter-spacing:0.44em; color:rgba(244,241,234,0.58); }}
  .kicker b {{ color:#f0b429; }}
  .center {{ position:absolute; left:0; right:0; top:102px; text-align:center; }}
  .t {{ font-weight:900; font-stretch:condensed; font-size:158px; line-height:0.82;
    letter-spacing:-0.015em; text-shadow:0 14px 44px rgba(0,0,0,0.6); }}
  .t.w {{ color:#f4f1ea; }} .t.g {{ color:#f0b429; }}
  .swash {{ width:520px; height:86px; margin-top:10px; overflow:visible; }}
  .swash path {{ fill:none; stroke:#f0b429; stroke-width:3.6; stroke-linecap:round; stroke-linejoin:round; }}
  .tag {{ margin-top:2px; font-size:15px; letter-spacing:0.36em; color:rgba(244,241,234,0.52); }}
  .foot {{ position:absolute; left:64px; right:64px; bottom:36px; display:flex;
    justify-content:space-between; align-items:center; font-size:12.5px; letter-spacing:0.26em;
    color:rgba(244,241,234,0.5); }}
  .foot .url {{ color:#f0b429; font-weight:700; letter-spacing:0.3em; }}
</style></head><body>
  <div class="card">
    <div class="grid"></div>
    <div class="kicker">DBLAB PRESENTS <b>//</b> COURIER DISPATCH 05</div>
    <div class="center">
      <div class="t w">SIGNATURE</div>
      <div class="t g">REQUIRED</div>
      <svg class="swash" viewBox="0 0 430 70">{swash}</svg>
      <div class="tag">A FIXED-GEAR RUN THROUGH THE FIVE LOOPS</div>
    </div>
    <div class="foot">
      <span class="url">PLAY.DB-UI.COM</span>
      <span>OUTRIDE THE CRUISER &nbsp;·&nbsp; CHAIN RINGS &nbsp;·&nbsp; WHEELIE RUSH</span>
    </div>
  </div>
</body></html>"""


def make_ico(png_blobs):
    """Build a multi-size .ico from PNG frames: png_blobs = [(size, png_bytes), ...]."""
    count = len(png_blobs)
    header = struct.pack("<HHH", 0, 1, count)
    offset = 6 + 16 * count
    entries = bytearray()
    data = bytearray()
    for size, blob in png_blobs:
        w = 0 if size >= 256 else size
        entries += struct.pack("<BBBBHHII", w, w, 0, 0, 1, 32, len(blob), offset)
        data += blob
        offset += len(blob)
    return bytes(header + entries + data)


def render_icon(browser, out_path, size, radius, scale, shift):
    page = browser.new_page(viewport={"width": 1024, "height": 1024}, device_scale_factor=1)
    html = ICON_HTML.format(radius=radius, scale=scale, shift=shift, swash=SWASH_PATHS)
    page.set_content(html)
    page.evaluate("""(s) => {
        const root = document.querySelector('.tile');
        root.style.transformOrigin = '0 0';
        root.style.transform = 'scale(' + (s / 1024) + ')';
        document.documentElement.style.width = s + 'px';
        document.documentElement.style.height = s + 'px';
        document.body.style.width = s + 'px';
        document.body.style.height = s + 'px';
    }""", size)
    page.screenshot(path=out_path, omit_background=True,
                    clip={"x": 0, "y": 0, "width": size, "height": size})
    page.close()


def main():
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(BRAND, exist_ok=True)
    with sync_playwright() as pw:
        browser = pw.chromium.launch(channel="chrome", headless=True,
                                     args=["--disable-gpu", "--force-color-profile=srgb"])
        # Rounded tile icon (transparent corners) at 512 for install + 32/16/48 for favicons.
        render_icon(browser, os.path.join(BRAND, "app-icon.png"), 512, 112, 1.0, -14)
        for size in (48, 32, 16):
            render_icon(browser, "/tmp/sr_fav_%d.png" % size, size, max(2, round(size * 0.219)),
                        1.0, -14)
        # Maskable icon: full-bleed square, art kept inside the central safe zone.
        render_icon(browser, os.path.join(BRAND, "app-icon-maskable.png"), 512, 0, 0.72, 0)

        page = browser.new_page(viewport={"width": 1200, "height": 630}, device_scale_factor=1)
        page.set_content(OG_HTML.format(swash=SWASH_PATHS))
        page.screenshot(path=os.path.join(OUT, "shell", "og-image.png"),
                        clip={"x": 0, "y": 0, "width": 1200, "height": 630})
        page.close()
        browser.close()

    blobs = []
    for size in (16, 32, 48):
        with open("/tmp/sr_fav_%d.png" % size, "rb") as f:
            blobs.append((size, f.read()))
    with open(os.path.join(OUT, "favicon.ico"), "wb") as f:
        f.write(make_ico(blobs))
    for name in ("app-icon.png", "app-icon-maskable.png", "favicon-16.png", "favicon-32.png"):
        src = "/tmp/sr_fav_16.png" if name.endswith("16.png") else "/tmp/sr_fav_32.png" if name.endswith("32.png") else None
        if src:
            with open(src, "rb") as fi, open(os.path.join(OUT, name), "wb") as fo:
                fo.write(fi.read())
    for folder in (OUT, BRAND):
        for name in sorted(os.listdir(folder)):
            if name.endswith(".png") or name.endswith(".ico"):
                print("%-26s %8d bytes" % (name, os.path.getsize(os.path.join(folder, name))))


if __name__ == "__main__":
    sys.exit(main())
