"""Compare the five SD archives to a local, already patched PSP ISO."""
import argparse
import hashlib
from pathlib import Path
import subprocess

ARCHIVES = ("Starting", "Script", "Sound", "Data", "UmdData")


def digest(stream):
    h = hashlib.sha256()
    while block := stream.read(1024 * 1024):
        h.update(block)
    return h.digest()


def verify(image, folder):
    for suffix in ARCHIVES:
        name = f"Diva2Ex{suffix}.cpk"
        with (folder / name.lower()).open("rb") as src:
            expected = digest(src)
        with subprocess.Popen(["7z", "x", "-so", str(image.resolve()),
                               f"PSP_GAME/USRDIR/media/afs/{name}"],
                              stdout=subprocess.PIPE) as proc:
            actual = digest(proc.stdout)
        if proc.returncode or actual != expected:
            raise SystemExit(f"{name} mismatch or ISO read error")
        print(name, "MATCH")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("iso", type=Path)
    cli.add_argument("afs", type=Path)
    args = cli.parse_args()
    verify(args.iso, args.afs)
