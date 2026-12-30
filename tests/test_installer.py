"""Exercise installer writes in disposable directories without game assets."""
from pathlib import Path
from tempfile import TemporaryDirectory
import os
import shutil
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import import_iso as app


class InstallerTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.sd = Path(temp.name).resolve() / "SD with spaces"
        self.root = self.sd.parent / "installer"
        self.root.mkdir()
        for name in ("install.sh", "install.ps1", "install.bat", "import_iso.py"):
            shutil.copy(ROOT/name, self.root/name)
        (self.root/"tools").mkdir()
        shutil.copy(ROOT/"tools/inspect_cpk.py", self.root/"tools")
        (self.root/"diva3ds.3dsx").write_bytes(b"3DSXnew")
        self.output = self.sd/"3ds/diva3ds/diva3ds.3dsx"
        self.output.parent.mkdir(parents=True)
        self.output.write_bytes(b"old")
        (self.sd/"diva3ds").mkdir()
        for name in ("save.bin", "save2.bin", "video.cfg", "m10_test"):
            (self.sd/"diva3ds"/name).write_bytes(b"user")

    def tearDown(self):
        for name in ("save.bin", "save2.bin", "video.cfg", "m10_test"):
            self.assertEqual((self.sd/"diva3ds"/name).read_bytes(), b"user")
        self.assertFalse(list(self.sd.glob(".diva-update-*")))

    def test_wrapper(self):
        if os.name == "nt":
            cmd = ["cmd.exe", "/c", "install.bat", "-Sd", str(self.sd),
                   "-Model", "n3ds", "-SkipCpk", "-Yes"]
        else:
            cmd = ["bash", "install.sh", "--sd", str(self.sd),
                   "--model", "n3ds", "--skip-cpk", "--yes"]
        subprocess.run(cmd, cwd=self.root, check=True)
        self.assertEqual(self.output.read_bytes(), b"3DSXnew")

    def test_cancel_and_bad_inputs(self):
        for name in app.FILES:
            (self.root/name).write_bytes(b"CPK " + bytes(30))
        for extra in (["--model","n3ds","--skip-cpk"], ["--skip-cpk","--yes"],
                      ["--model","n3ds","--afs",str(self.root),"--yes"]):
            result = subprocess.run([sys.executable,"import_iso.py",str(self.sd),*extra],
                                    cwd=self.root, input=b"n\n", capture_output=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(self.output.read_bytes(), b"old")

    def test_rollback(self):
        stage = self.sd/"teststage"
        relative = self.output.relative_to(self.sd)
        (stage/relative).parent.mkdir(parents=True)
        (stage/relative).write_bytes(b"new")
        other = self.sd/"other"
        other.write_bytes(b"keep")
        with self.assertRaises(OSError):
            app.commit(self.sd, stage, [relative, Path("other")])
        self.assertEqual(self.output.read_bytes(), b"old")
        self.assertEqual(other.read_bytes(), b"keep")

    @unittest.skipIf(os.name=="nt","Symlinks may need developer mode")
    def test_symlink(self):
        (self.sd/"redirect").symlink_to(self.root, target_is_directory=True)
        with self.assertRaises(ValueError):
            app.target(self.sd,Path("redirect/diva3ds.3dsx"))


if __name__=="__main__":
    unittest.main()
