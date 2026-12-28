Place your own PSP files in this folder before running install.sh or install.bat.
Use one of these layouts:
  game.iso                   Original PSP disc image
  english.iso                Already translated disc image (e.g. *PATCHED.iso)
  game.iso + english.iso     Both versions, English takes priority
  game.iso + english.xdelta  Only for a compatible xdelta3 patch

ISO import requires Python 3.9+ and 7-Zip. The last option also requires xdelta3.
EXE, ZIP and PSP plugin patches are not run. Apply the author's patch on your
computer first, then name the resulting image english.iso.
The installer extracts only the five CPK files. It never copies your ISO.
If an English pack already exists on the SD card it takes priority over Japanese.
