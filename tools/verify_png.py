"""Cross-check tiled PNG conversion against Pillow, without extracting assets."""
from io import BytesIO
from pathlib import Path
import subprocess
import sys
from zlib import crc32

from PIL import Image
from inspect_cpk import entries

root = Path(sys.argv[1])
out = subprocess.check_output(
    ["./build/test_tex", str(root), "--crc"], text=True
)
actual = {name: int(value, 16) for name, value in
          (line.rsplit(" ", 1) for line in out.splitlines() if ".png " in line)}
with (root / "diva2exdata.cpk").open("rb") as data:
    pngs = [item for item in entries(data) if item["FileName"].endswith(".png")]
    if len(actual) != len(pngs) or len(pngs) != 199:
        raise SystemExit("PNG count mismatch")
    for item in pngs:
        name = item["FileName"]
        data.seek(item["offset"])
        with Image.open(BytesIO(data.read(item["FileSize"]))) as im:
            expected = crc32(im.convert("RGBA").tobytes())
        if actual.get(name) != expected:
            raise SystemExit(f"RGBA mismatch in {name}")
print(f"Pillow vs tiled RGBA: {len(pngs)} PASS")
