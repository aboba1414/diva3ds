#!/usr/bin/env python3
"""Generate a 48x48 Homebrew Launcher icon (SMDH) for Project DIVA extend 3DS."""
import io
import os
import sys
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
try:
    from inspect_cpk import entries as cpk_entries
except Exception:
    cpk_entries = None

TEAL = (57, 197, 187, 255)      # #39C5BB
DARK_TEAL = (24, 126, 122, 255)
NAVY = (18, 30, 48, 255)
WHITE = (255, 255, 255, 255)
PINK = (232, 74, 134, 255)


def extract_psp_icon(afs_root):
    if not afs_root or not cpk_entries:
        return None
    cpk_path = os.path.join(afs_root, "diva2exdata.cpk")
    if not os.path.isfile(cpk_path):
        # Case-insensitive fallback
        try:
            for name in os.listdir(afs_root):
                if name.lower() == "diva2exdata.cpk":
                    cpk_path = os.path.join(afs_root, name)
                    break
        except OSError:
            return None
    if not os.path.isfile(cpk_path):
        return None

    try:
        with open(cpk_path, "rb") as f:
            items = list(cpk_entries(f))
            # Prefer menu_icon_big.png (rhythm tile at 80,80..120,120)
            for target in ("menu_icon_big.png", "rtmg_thum_01.png"):
                for r in items:
                    if r["FileName"].lower() != target:
                        continue
                    if r["FileSize"] != r["ExtractSize"]:
                        continue
                    f.seek(r["offset"])
                    blob = f.read(r["FileSize"])
                    if not blob.startswith(b"\x89PNG"):
                        continue
                    img = Image.open(io.BytesIO(blob)).convert("RGBA")
                    if target == "menu_icon_big.png" and img.width >= 120 and img.height >= 120:
                        tile = img.crop((80, 80, 120, 120))
                        # Ensure the cropped tile actually has visible pixels
                        if tile.getbbox() is not None:
                            return tile
                    if target == "rtmg_thum_01.png" and img.width >= 128 and img.height >= 64:
                        crop = img.crop((32, 0, 96, 64)).resize((40, 40), Image.Resampling.LANCZOS)
                        return crop
    except Exception as exc:
        print(f"make_icon: PSP extract skipped ({exc})", file=sys.stderr)
    return None


def make_badge():
    img = Image.new("RGBA", (48, 48), NAVY)
    draw = ImageDraw.Draw(img)
    # Rounded Miku-teal background with crisp white border
    draw.rounded_rectangle([1, 1, 46, 46], radius=9, fill=TEAL, outline=WHITE, width=2)
    # Subtle inner bottom stripe
    draw.rounded_rectangle([4, 34, 43, 43], radius=4, fill=DARK_TEAL)
    return img


def draw_fallback_note(img):
    draw = ImageDraw.Draw(img)
    # Stylized eighth-note icon
    draw.ellipse([12, 20, 23, 30], fill=WHITE)
    draw.ellipse([26, 17, 37, 27], fill=WHITE)
    draw.rectangle([20, 8, 23, 25], fill=WHITE)
    draw.rectangle([34, 6, 37, 22], fill=WHITE)
    draw.polygon([(20, 8), (37, 6), (37, 12), (20, 14)], fill=PINK)
    # Minimal "DIVA" pixel accent bar in bottom band
    draw.rectangle([11, 37, 17, 40], fill=WHITE)
    draw.rectangle([20, 37, 22, 40], fill=PINK)
    draw.rectangle([25, 37, 29, 40], fill=WHITE)
    draw.rectangle([32, 37, 37, 40], fill=WHITE)
    return img


def main():
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <afs_dir> <out_icon.png>", file=sys.stderr)
        sys.exit(2)
    afs_root, out_path = sys.argv[1], sys.argv[2]
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)

    icon = make_badge()
    psp_tile = extract_psp_icon(afs_root)
    if psp_tile is not None:
        # Center the 40x40 PSP rhythm icon cleanly onto the 48x48 badge
        icon.alpha_composite(psp_tile, dest=(4, 4))
        src = "PSP menu_icon_big/thumb"
    else:
        draw_fallback_note(icon)
        src = "fallback teal badge"

    # Save as standard 48x48 RGB PNG for maximum smdhtool compatibility
    rgb = Image.new("RGB", (48, 48), NAVY[:3])
    rgb.paste(icon, mask=icon.split()[3])
    rgb.save(out_path, "PNG")
    print(f"make_icon: wrote {out_path} ({src}, 48x48 PNG)")


if __name__ == "__main__":
    main()
