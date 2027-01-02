## [Download v1.1.2](https://github.com/aboba1414/diva3ds/releases/tag/v1.1.2) · Manual installation / Установка вручную

**Русский** · Скачайте [diva3ds-v1.1.2.zip](https://github.com/aboba1414/diva3ds/releases/download/v1.1.2/diva3ds-v1.1.2.zip) из Assets и распакуйте на компьютере. В архиве Source code нет готовых сборок. Перед обновлением закройте игру и сохраните копию папки `SD:/diva3ds/` на компьютере.

1. Выберите способ запуска. Для HOME Menu скопируйте `cias/diva3ds.cia` в `SD:/cias/` и установите через FBI. Для Homebrew Launcher перенесите каталог `3ds/diva3ds/` на карту по тому же пути. На Old запускайте `diva3ds_o3ds.3dsx`, на New — `diva3ds.3dsx`.
2. Откройте свой ISO игры NPJH-50465 в 7-Zip. Из `PSP_GAME/USRDIR/media/afs/` извлеките пять файлов из списка ниже. При обновлении рабочей версии оставьте установленные CPK.
3. Для японской версии положите файлы в `SD:/miku3ds/data/psp_game/usrdir/media/afs/`. Для английской примените перевод к копии образа на ПК, затем извлеките пять CPK из переведённого ISO в `SD:/diva3ds/english/`. Английский комплект работает самостоятельно и имеет приоритет. Не смешивайте комплекты. Имена файлов пишите в нижнем регистре. ISO, патч и вложенная папка `afs` в этих каталогах не нужны.
4. Если отсутствует `SD:/3ds/dspfirm.cdc`, откройте Rosalina на консоли сочетанием **L + вниз + SELECT** и выберите **Miscellaneous options → Dump DSP firmware**. После работы с картой на ПК используйте безопасное извлечение.
5. Запустите игру. В **Options → Graphics** доступны Performance (400×240), Quality (сглаживание с 800×480 до 400×240) и Stereo (ползунок глубины). В **Frame Limit** выберите 30 или 60 FPS. На Old 3DS начните с Performance и 30 FPS. Настройки хранятся в `SD:/diva3ds/video.cfg` и действуют для всех слотов.

```text
diva2exdata.cpk
diva2exscript.cpk
diva2exsound.cpk
diva2exstarting.cpk
diva2exumddata.cpk
```

**English** · Download `diva3ds-v1.1.2.zip` from the release assets and extract it on your computer. Close the game and back up the SD card’s `diva3ds/` directory before updating.

1. For HOME Menu, copy `cias/diva3ds.cia` to `SD:/cias/` and install it with FBI. For Homebrew Launcher, copy `3ds/diva3ds/` to the same path on the card. Run `diva3ds_o3ds.3dsx` on Old models or `diva3ds.3dsx` on New models.
2. Open your NPJH-50465 ISO in 7-Zip. Extract the five files listed above from `PSP_GAME/USRDIR/media/afs/`. Keep the existing archives when updating a working installation.
3. For Japanese, copy the five files directly to `SD:/miku3ds/data/psp_game/usrdir/media/afs/`. For English, patch a copy of your ISO on the computer, then extract the five translated CPK files to `SD:/diva3ds/english/`. The English set takes priority and works on its own. Use lowercase filenames. Keep the ISO and patch on the computer.
4. If `SD:/3ds/dspfirm.cdc` is missing, open Rosalina with **L + Down + SELECT** and choose **Miscellaneous options → Dump DSP firmware**. Safely eject the card after copying files.
5. Launch the game. Select Performance, Quality or Stereo in **Options → Graphics** and set **Frame Limit** to 30 or 60 FPS. Start with Performance and 30 FPS on Old 3DS.

The public build uses a generated badge. The animated character banner requires a local build with your own files. В публичной сборке используется нейтральная иконка. Баннер с персонажем доступен при локальной сборке из своих файлов.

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
