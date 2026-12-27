"""Verify the black frame, centred lettering and live scene in CartDSP."""
from pathlib import Path
import sys
from PIL import Image, ImageStat

root = Path(sys.argv[1])
sheet = Image.new("RGB", (400, 720))
for i, frame in enumerate((4, 45, 180)):
    pixels = (root / f"title123-{frame}.bgr").read_bytes()
    assert len(pixels) in (400*240*3, 800*240*3)
    shot = Image.frombytes("RGB", (len(pixels)//720,240),pixels,"raw","BGR").resize((400,240))
    sheet.paste(shot, (0, i*240))
sheet.save(root / "opening123.png")
assert max(ImageStat.Stat(sheet.crop((0,0,400,165))).mean) < 3, "Opening is not black"
title = sheet.crop((72,320,328,400)).convert("L")
assert sum(title.histogram()[125:]) > 450, "Title missing"
assert max(ImageStat.Stat(sheet.crop((0,260,400,300))).mean) < 10, "Background revealed early"
assert max(ImageStat.Stat(sheet.crop((0,510,400,670))).stddev) > 5, "Scene hidden"
print("PASS: opening blackout, title, scene reveal")
