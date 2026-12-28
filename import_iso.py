"""Install only the five local archives. Never execute bundled patch programs."""
import os
import shutil
import subprocess
import sys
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

if __name__=='__main__':
    main(Path(__file__).resolve().parent/'input',Path(sys.argv[1]).resolve())
