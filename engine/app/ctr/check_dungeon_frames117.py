"""Make a contact sheet of the four in-game dungeon probe captures."""
from pathlib import Path
import sys
from PIL import Image, ImageChops, ImageStat

root = Path(sys.argv[1])
sheet = Image.new("RGB", (800, 480))
frames = {}
for index, frame in enumerate((48, 89, 180, 240)):
    pixels = (root/f"room117-{frame}.bgr").read_bytes()
    assert len(pixels) in (400*240*3, 800*240*3), frame
    image = Image.frombytes("RGB", (len(pixels)//720, 240), pixels, "raw", "BGR")
    image = image.resize((400, 240))
    frames[frame] = image.crop((50, 40, 350, 190))
    assert max(ImageStat.Stat(frames[frame]).stddev) > 2, f"Empty view at {frame}"
    sheet.paste(image, ((index%2)*400, (index//2)*240))
sheet.save(root/"dungeon117.png")
diff = ImageChops.difference(frames[89], frames[180])
assert max(ImageStat.Stat(diff).mean) > 2, "Cave camera did not move"
print("PASS: four non-empty views and changed cave image")
