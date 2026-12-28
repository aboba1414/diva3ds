====================================================================
 Hatsune Miku: Project DIVA extend — Native 3DS Engine (diva3ds)
 Quick Start for Nintendo 3DS / 2DS
====================================================================
 
1. WHAT YOU NEED
----------------
- CFW (Luma3DS) and the Homebrew Launcher.
- Your own copy of the PSP game Project DIVA extend (NPJH-50465).
- DSP firmware file: <SD>:/3ds/dspfirm.cdc (see section 4).
- Optional: DIVA Fan Project English translation (see input/README.txt).

2. INSTALL WITH THE SCRIPT
--------------------------
Put your game image into the input/ folder next to the installer (input/game.iso).
For the translation, use a patched image as input/english.iso, or an
input/english.xdelta patch together with game.iso (see input/README.txt).
Requires Python 3.9+ and 7-Zip (and xdelta3 for english.xdelta).

Linux / macOS:
  ./install.sh
  # non-interactive:
  ./install.sh --sd /media/$USER/3DS --model both --yes

Windows:
  Double-click install.bat
  # or from PowerShell:
  .\install.ps1 -Sd E:\ -Model both -Yes

The installer extracts only the 5 CPK archives from your image and copies the
builds to the SD card. Your ISO is never copied. An already extracted folder
can be used instead of an image via --afs. Installing the CIA into the HOME
Menu with FBI is an optional step.

3. SD CARD LAYOUT (manual copy)
-------------------------------
<SD>:/
├── 3ds/
│   ├── dspfirm.cdc                     (required for audio!)
│   └── diva3ds/
│       ├── diva3ds_o3ds.3dsx           (Old 3DS / Old 2DS, GPU_RGBA4)
│       └── diva3ds.3dsx                (New 3DS / New 2DS XL)
├── miku3ds/data/psp_game/usrdir/media/afs/
│   ├── diva2exdata.cpk                 (from your NPJH-50465 image)
│   ├── diva2exscript.cpk
│   ├── diva2exsound.cpk
│   ├── diva2exstarting.cpk
│   └── diva2exumddata.cpk
├── diva3ds/
│   ├── english/                        (optional: English CPK archives)
│   ├── lyrics.bin                      (optional: subtitles)
│   └── opening.dvf                     (optional: opening video ~380 MB)
└── cias/diva3ds.cia                    (optional: install with FBI)

The diva3ds/english pack takes priority over the Japanese archives.
On older profiles the UI language is selected in Options.

IMPORTANT: do not copy <SD>:/diva3ds/m10_test (it enables the automated test).

4. DSP FIRMWARE (dspfirm.cdc)
-----------------------------
If <SD>:/3ds/dspfirm.cdc is missing:
  1. Press L + Down + SELECT on the 3DS (Rosalina menu)
  2. Choose "Miscellaneous options" -> "Dump DSP firmware"
  3. Press B to exit

5. LAUNCH AND CONTROLS
----------------------
- Homebrew Launcher: 3ds/diva3ds/diva3ds.3dsx (New 3DS / New 2DS XL) or
  diva3ds_o3ds.3dsx (Old 3DS / Old 2DS).
- HOME Menu: install cias/diva3ds.cia with FBI.
  Title ID 000400000D3E3700. Game archives on the SD card are still required.
- Language JP / EN: HOME -> OPTIONS -> LANGUAGE.
- Quit to Homebrew Launcher: SELECT + START.
- Diagnostic log: <SD>:/diva3ds/m10.log.
- Saves: <SD>:/diva3ds/save.bin, save2.bin, save3.bin.
  To free a slot, close the game and move its save file together with
  .bak, .old and .tmp to a backup folder.
- Stereo 3D in 3D scenes follows the 3D slider (zero position renders one
  pass). An empty <SD>:/diva3ds/no_stereo file disables the second eye buffer.
- Button hints are always shown on the bottom screen. Title: START or A.

====================================================================
 Быстрая памятка (RU)
====================================================================
1. Положите свой образ в input/game.iso (для перевода — input/english.iso или
   input/english.xdelta вместе с game.iso, см. input/README.txt).
2. Запустите ./install.sh (Linux/macOS) или install.bat (Windows) — скрипт
   скопирует сборки в <SD>:/3ds/diva3ds/ и 5 CPK из вашего образа в
   <SD>:/miku3ds/data/psp_game/usrdir/media/afs/.
3. Убедитесь, что есть <SD>:/3ds/dspfirm.cdc (Rosalina: L+Вниз+SELECT ->
   Dump DSP firmware). Без него не будет звука.
4. Запускайте diva3ds_o3ds.3dsx (Old 3DS/2DS) или diva3ds.3dsx (New 3DS/2DS XL)
   из Homebrew Launcher, либо установите cias/diva3ds.cia через FBI.
5. Выход: SELECT+START. Не копируйте m10_test в <SD>:/diva3ds/.
