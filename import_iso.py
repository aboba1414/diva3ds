"""Install only the five local archives. Never execute bundled patch programs."""
import os
import shutil
import subprocess
import argparse
import struct
from tools.inspect_cpk import entries
import tempfile
from pathlib import Path

FILES = ['diva2ex'+n+'.cpk' for n in ('data','sound','script','starting','umddata')]

def install(image, dest):
    seven = shutil.which('7z') or shutil.which('7zz')
    if not seven:
        seven = Path(os.getenv('ProgramFiles','C:/Program Files'))/'7-Zip/7z.exe'
        if not seven.is_file():
            raise SystemExit('Install 7-Zip first.')
    dest.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest) as tmp:
        subprocess.run([seven,'e','-y','-ssc-','-o'+tmp,str(image),
                        *['PSP_GAME/USRDIR/media/afs/'+n for n in FILES]],check=True)
        files={p.name.lower():p for p in Path(tmp).iterdir()}
        for n in FILES:
            if n not in files or files[n].stat().st_size<16:
                raise SystemExit('Missing archive: '+n)
            with files[n].open('rb') as f:
                if f.read(4)!=b'CPK ':
                    raise SystemExit('Bad CPK header: '+n)
        for n in FILES:
            os.replace(files[n],dest/n)

def main(folder, sd):
    base, patch = folder/'game.iso',folder/'english.xdelta'
    translated=folder/'english.iso'
    afs=sd/'miku3ds/data/psp_game/usrdir/media/afs'
    if patch.exists() and translated.exists():
        raise SystemExit('Choose either english.iso or english.xdelta.')
    if patch.exists():
        if not base.is_file() or not shutil.which('xdelta3'):
            raise SystemExit('An xdelta patch requires game.iso and xdelta3.')
        with tempfile.TemporaryDirectory() as tmp:
            out=Path(tmp)/'translated.iso'
            subprocess.run(['xdelta3','-d','-s',str(base),str(patch),str(out)],check=True)
            install(out,sd/'diva3ds/english')
    elif translated.is_file():
        install(translated,sd/'diva3ds/english')
    elif not base.is_file():
        raise SystemExit('Missing game.iso or english.iso')
    if base.is_file():
        install(base,afs)

ROOT = Path(__file__).resolve().parent
AFS = Path("miku3ds/data/psp_game/usrdir/media/afs")
EN = Path("diva3ds/english")
EXPECTED = dict(zip(FILES, ("effect_mode.igb", "bgm_edit_00.aix",
                            "event_condition_table.bin", "wng_01.png",
                            "ef_candle_edit.igb")))


def validate(path):
    size = path.stat().st_size
    names = set()
    with path.open('rb') as f:
        for row in entries(f):
            if row['offset'] + row['FileSize'] > size:
                raise ValueError(f"Truncated CPK: {path}")
            names.add(row['path'].split('/')[-1].lower())
    if EXPECTED[path.name.lower()] not in names:
        raise ValueError(f"Unexpected NPJH-50465 archive: {path}")


def target(sd, rel):
    dest = sd/rel
    if rel.is_absolute() or '..' in rel.parts or dest.resolve() != dest:
        raise ValueError(f"Unsafe destination: {dest}")
    if dest.exists() and not dest.is_file():
        raise ValueError(f"Expected a file: {dest}")
    return dest


def commit(sd, stage, plan):
    previous = []
    try:
        for i, rel in enumerate(plan):
            dest = target(sd,rel)
            dest.parent.mkdir(parents=True,exist_ok=True)
            backup = None
            if dest.exists():
                backup = stage/f"backup-{i}"
                os.replace(dest,backup)
            previous.append((dest,backup))
            os.replace(stage/rel,dest)
    except BaseException:
        for dest,backup in reversed(previous):
            if backup:
                os.replace(backup,dest)
            elif dest.exists():
                dest.unlink()
        raise
    for _,backup in previous:
        if backup:
            backup.unlink()


def child(directory,name):
    found = [p for p in directory.iterdir() if p.name.lower()==name.lower()]
    if len(found)!=1:
        raise ValueError(f"Missing or ambiguous {name} in {directory}")
    return found[0]


def prepare(args,sd,stage):
    def copy(src,rel,magic=None):
        if not src.is_file() or src.is_symlink() or not src.stat().st_size:
            raise ValueError(f"Missing or invalid source: {src}")
        if magic:
            with src.open('rb') as f:
                if f.read(len(magic))!=magic:
                    raise ValueError(f"Wrong file format: {src}")
        dst=stage/rel
        dst.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(src,dst)
        if src.stat().st_size!=dst.stat().st_size:
            raise OSError(f"Incomplete copy: {src}")

    for model,name in (("n3ds","diva3ds.3dsx"),("o3ds","diva3ds_o3ds.3dsx")):
        if args.model in (model,"both"):
            rel=Path("3ds/diva3ds")/name
            copy(ROOT/rel if (ROOT/rel).exists() else ROOT/name,rel,b"3DSX")
    for cia in (ROOT/"cias/diva3ds.cia",ROOT/"diva3ds.cia"):
        if cia.is_file():
            copy(cia,Path("cias/diva3ds.cia"),b"\x20\x20\0\0")
            break
    if args.afs:
        directory=args.afs
        if not any(p.name.lower()==FILES[0] for p in directory.iterdir()):
            for part in ("psp_game","usrdir","media","afs"):
                directory=child(directory,part)
        for name in FILES:
            copy(child(directory,name),AFS/name,b"CPK ")
    elif not args.skip_cpk:
        folder=ROOT/"input"
        if any((folder/n).exists() for n in ("game.iso","english.iso","english.xdelta")):
            main(folder,stage)
        else:
            existing=next((sd/d for d in (EN,AFS) if all((sd/d/n).is_file() for n in FILES)),None)
            if not existing:
                raise ValueError("Add input/game.iso or input/english.iso, specify --afs or use --skip-cpk.")
            for n in FILES:
                validate(existing/n)
    for d in (AFS,EN):
        if (stage/d).exists():
            for n in FILES:
                validate(stage/d/n)
    if args.extras:
        if not args.extras.is_dir():
            raise ValueError("Invalid extras directory")
        for name in ("opening.dvf","lyrics.bin"):
            src=args.extras/name
            if not src.exists():
                continue
            if name=="lyrics.bin" and src.stat().st_size!=520000:
                raise ValueError("Invalid lyrics.bin size")
            if name=="opening.dvf":
                with src.open("rb") as f:
                    magic,frames=struct.unpack("<4sI",f.read(8))
                    if magic!=b"DVF1" or not 1<=frames<=18000:
                        raise ValueError("Invalid opening.dvf")
                    for _ in range(frames):
                        length,=struct.unpack("<I",f.read(4))
                        if not length:
                            raise ValueError("Empty movie frame")
                        f.seek(5880+length,1)
                    if f.tell()!=src.stat().st_size:
                        raise ValueError("Incomplete movie")
            copy(src,Path("diva3ds")/name)
    allowed = [d/n for d in (AFS, EN) for n in FILES]
    allowed.extend(map(Path, ("3ds/diva3ds/diva3ds.3dsx", "3ds/diva3ds/diva3ds_o3ds.3dsx",
                              "cias/diva3ds.cia", "diva3ds/lyrics.bin", "diva3ds/opening.dvf")))
    return [p for p in allowed if target(stage,p).is_file()]


def update(args):
    sd=args.sd.resolve(strict=True)
    if not sd.is_dir() or sd==Path.home() or (os.name!='nt' and sd==Path('/')):
        raise ValueError("Select the mounted console SD directory")
    stage=Path(tempfile.mkdtemp(dir=sd,prefix=".diva-update-"))
    try:
        plan=prepare(args,sd,stage)
        for rel in plan:
            dest=target(sd,rel)
            print("Replace" if dest.exists() else "Install",dest)
        if not args.yes and input("Apply update? [y/N] ").lower() not in ("y","yes"):
            raise SystemExit("Cancelled.")
        commit(sd,stage,plan)
    finally:
        if list(stage.glob("backup-*")):
            print("Recovery files retained in",stage)
        else:
            shutil.rmtree(stage)
    if not (sd/"3ds/dspfirm.cdc").is_file():
        print("Missing 3ds/dspfirm.cdc. Dump DSP firmware in Rosalina before playing.")
    if (sd/"diva3ds/m10_test").exists():
        print("Test mode detected. Move diva3ds/m10_test off the SD to play normally.")
    print("Installation complete.")


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("sd",type=Path)
    parser.add_argument("--model",choices=["n3ds","o3ds","both"],default="both")
    group=parser.add_mutually_exclusive_group()
    group.add_argument("--afs",type=Path)
    group.add_argument("--skip-cpk",action="store_true")
    parser.add_argument("--extras",type=Path)
    parser.add_argument("--yes",action="store_true")
    try:
        update(parser.parse_args())
    except (OSError,ValueError,subprocess.CalledProcessError,struct.error,KeyError,IndexError,StopIteration) as exc:
        raise SystemExit(f"Installation failed: {exc}")
