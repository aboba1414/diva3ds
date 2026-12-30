# diva3ds · Hatsune Miku: Project DIVA Extend for Nintendo 3DS

[![CI](https://github.com/aboba1414/diva3ds/actions/workflows/ci.yml/badge.svg)](https://github.com/aboba1414/diva3ds/actions/workflows/ci.yml)

A native C11 engine that runs the PSP game **Hatsune Miku: Project DIVA extend (NPJH-50465)** on **Nintendo 3DS / 2DS** (Old and New models). No PSP/GE/MIPS emulation: the engine reads the original game archives (CPK/DSC/IGB/ADX/AIX) directly and renders everything through `citro3d`/PICA200.

> **This repository contains no game files.** Running the engine requires your own legally acquired copy of Project DIVA extend (PSP disc image or extracted archives) and the DSP firmware `dspfirm.cdc`. Game images and translations are not distributed here.

## [Download v1.1.1](https://github.com/aboba1414/diva3ds/releases/tag/v1.1.1) · Manual installation / Установка вручную

**Русский** · Скачайте [diva3ds-v1.1.1.zip](https://github.com/aboba1414/diva3ds/releases/download/v1.1.1/diva3ds-v1.1.1.zip) из Assets и распакуйте на компьютере. В архиве Source code нет готовых сборок. Перед обновлением закройте игру и сохраните копию папки `SD:/diva3ds/` на компьютере.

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

**English** · Download `diva3ds-v1.1.1.zip` from the release assets and extract it on your computer. Close the game and back up the SD card’s `diva3ds/` directory before updating.

1. For HOME Menu, copy `cias/diva3ds.cia` to `SD:/cias/` and install it with FBI. For Homebrew Launcher, copy `3ds/diva3ds/` to the same path on the card. Run `diva3ds_o3ds.3dsx` on Old models or `diva3ds.3dsx` on New models.
2. Open your NPJH-50465 ISO in 7-Zip. Extract the five files listed above from `PSP_GAME/USRDIR/media/afs/`. Keep the existing archives when updating a working installation.
3. For Japanese, copy the five files directly to `SD:/miku3ds/data/psp_game/usrdir/media/afs/`. For English, patch a copy of your ISO on the computer, then extract the five translated CPK files to `SD:/diva3ds/english/`. The English set takes priority and works on its own. Use lowercase filenames. Keep the ISO and patch on the computer.
4. If `SD:/3ds/dspfirm.cdc` is missing, open Rosalina with **L + Down + SELECT** and choose **Miscellaneous options → Dump DSP firmware**. Safely eject the card after copying files.
5. Launch the game. Select Performance, Quality or Stereo in **Options → Graphics** and set **Frame Limit** to 30 or 60 FPS. Start with Performance and 30 FPS on Old 3DS.

The public build uses a generated badge. The animated character banner requires a local build with your own files. В публичной сборке используется нейтральная иконка. Баннер с персонажем доступен при локальной сборке из своих файлов.

## Screenshots / Скриншоты · v1.1.1

Azahar · Old 3DS · Autoplay / Автоигра

| | |
|---|---|
| ![Title screen](docs/screenshots/title.png) | ![Home menu](docs/screenshots/home.png) |
| ![Song select](docs/screenshots/song-select.png) | ![Stage entry effect](docs/screenshots/stage-entry.png) |
| ![Rhythm gameplay and touch controls](docs/screenshots/gameplay.png) | ![Perfect score](docs/screenshots/result-score.png) |

<details>
<summary>More screenshots / Ещё скриншоты</summary>

| | |
|---|---|
| ![Rhythm mode](docs/screenshots/rhythm-mode.png) | ![Difficulty and module](docs/screenshots/difficulty.png) |
| ![Song confirmation](docs/screenshots/confirm.png) | ![PV start](docs/screenshots/pv-start.png) |
| ![Gameplay close-up](docs/screenshots/gameplay-2.png) | ![Result animation](docs/screenshots/result.png) |

</details>

## Features

- **Native PICA200 3D renderer** (`citro3d`): character models, skeletal animations, facial morphs, 37 PV scenes, cameras and choreography from the original `field_pv_*.igb` files.
- **Full game loop**: TITLE → HOME → RHYTHM MODE → SONG SELECT → DIFFICULTY → CONFIRM → PV START → RHYTHM TRAINING → RESULT, plus DIVA ROOM, CHARACTER SELECT (167 modules), SHOP, PLAY RECORDS, EDIT MODE and OPTIONS/SAVE.
- **Authentic PSP screens**: layouts, atlases, font, menu music, the SEGA jingle, `MISS×TAKE` and `CLEAR` result screens, the 11-step first-run `ONBOARD` wizard and the "Ievan Polkka" tutorial.
- **Audio through NDSP**: BGM, song previews, SFX and result voices; 3 save slots with autosave and CRC32.
- **Two builds**: `diva3ds.3dsx` (New 3DS / New 2DS XL) and `diva3ds_o3ds.3dsx` (Old 3DS / Old 2DS, `GPU_RGBA4`).
- **Stereoscopic 3D**, optional 3D banner and HOME Menu installation as a regular app (`diva3ds.cia`).
- **Optional**: English translation (separate `english` pack), subtitles (`lyrics.bin`) and opening video (`opening.dvf`).

## Requirements

1. A Nintendo 3DS / 2DS console with CFW (Luma3DS) and the Homebrew Launcher.
2. Your own copy of **Project DIVA extend (NPJH-50465)** — an `ISO` or an already extracted `PSP_GAME/USRDIR/media/afs` folder.
3. DSP firmware file `<SD>:/3ds/dspfirm.cdc` (required for sound, see below).
4. A computer with Python 3.9+ and [7-Zip](https://www.7-zip.org/) (`7z` in `PATH`). For xdelta translation patches, `xdelta3` is also needed.
5. Optional: the **DIVA Fan Project** English translation — apply the patch to your own copy on your computer (see below).

## Installation

### 1. Prepare the image and translation

Next to the installer there is an `input/` folder. Put **your own** image there:

| What you have | What to put into `input/` |
|---|---|
| Original Japanese game | `game.iso` |
| An image already patched with a translation (e.g. `*PATCHED.iso`) | `english.iso` |
| Original + translated image as separate files | `game.iso` and `english.iso` (English takes priority) |
| Original + xdelta3 translation patch | `game.iso` and `english.xdelta` (requires `xdelta3`) |

- The installer never runs `.exe`, `.zip` or PSP plugin patches: apply the patch yourself in its program and name the resulting image `english.iso`.
- The installer extracts **only five CPK archives** from the image (`diva2exdata`, `diva2exscript`, `diva2exsound`, `diva2exstarting`, `diva2exumddata`) and never copies the ISO itself.
- If the archives are already extracted, no ISO is needed: pass the folder with `--afs <path>` (`-Afs` in PowerShell).
- The English pack is installed to `<SD>:/diva3ds/english/` and takes priority over the Japanese archives. On older profiles the UI language can be switched in `OPTIONS → LANGUAGE`.

### 2. Get a build

Download a prebuilt package from the **Releases** section of this repository (the archive contains `install.sh` / `install.ps1` / `install.bat`, `3ds/diva3ds/*.3dsx` and `cias/diva3ds.cia`), or build it yourself (see "Building from source"). If you build from the repository, `make` places `diva3ds.3dsx` and `diva3ds_o3ds.3dsx` in the repository root, where the installer looks for them.

### 3. Run the installer

Insert the console's microSD card into the computer and run the installer from its folder:

**Linux / macOS**
```bash
./install.sh
# non-interactive:
./install.sh --sd /media/$USER/3DS --model both --yes
# if the archives are already extracted:
./install.sh --sd /media/$USER/3DS --afs /path/to/PSP_GAME/USRDIR/media/afs --model both --yes
# optional lyrics.bin / opening.dvf:
./install.sh --sd /media/$USER/3DS --extras /path/to/extras --model both --yes
```

**Windows**
```bat
install.bat
```
or from PowerShell:
```powershell
.\install.ps1 -Sd E:\ -Model both -Yes
.\install.ps1 -Sd E:\ -Afs D:\PSP_GAME\USRDIR\media\afs -Model both -Yes
```

The script copies the builds to `<SD>:/3ds/diva3ds/`, imports the 5 CPK archives to `<SD>:/miku3ds/data/psp_game/usrdir/media/afs/` (and the English pack from `input/english.iso` / `input/english.xdelta` to `<SD>:/diva3ds/english/`), copies `diva3ds.cia` to `<SD>:/cias/` and checks for `dspfirm.cdc`.

With `--afs` (an already extracted `afs` folder) the English pack is not processed — copy your English CPK archives to `<SD>:/diva3ds/english/` manually if you use one. Use `--skip-cpk` (`-SkipCpk` in PowerShell) to copy only the builds without touching game archives. With `--yes` / `-Yes` the installer never prompts: it fails instead if zero or several SD cards are detected (pass `--sd` / `-Sd` explicitly in that case).

### 4. DSP firmware (`dspfirm.cdc`)

If `<SD>:/3ds/dspfirm.cdc` does not exist yet:

1. On the 3DS press **L + Down + SELECT** (Rosalina menu).
2. `Miscellaneous options → Dump DSP firmware`.
3. Press **B** to exit.

Without `dspfirm.cdc` there will be no sound.

### 5. Launch

- **Homebrew Launcher**: `3ds/diva3ds/diva3ds_o3ds.3dsx` (Old 3DS / Old 2DS) or `3ds/diva3ds/diva3ds.3dsx` (New 3DS / New 2DS XL).
- **HOME Menu**: install `<SD>:/cias/diva3ds.cia` with **FBI** (copying the CIA alone does not install the app). Title ID `000400000D3E3700`. The game archives on the SD card are still required after installation.

### Where everything goes on the SD card (manual setup)

```text
<SD>:/
├── 3ds/
│   ├── dspfirm.cdc                      # required for sound
│   └── diva3ds/
│       ├── diva3ds.3dsx                 # New 3DS / New 2DS XL
│       └── diva3ds_o3ds.3dsx            # Old 3DS / Old 2DS
├── miku3ds/data/psp_game/usrdir/media/afs/
│   ├── diva2exdata.cpk                  # 5 archives from your image
│   ├── diva2exscript.cpk
│   ├── diva2exsound.cpk
│   ├── diva2exstarting.cpk
│   └── diva2exumddata.cpk
├── diva3ds/
│   ├── english/                         # optional: English CPK archives
│   ├── lyrics.bin                       # optional: subtitles
│   ├── opening.dvf                      # optional: opening video (~380 MB)
│   └── save.bin / save2.bin / save3.bin # saves (created by the game)
└── cias/diva3ds.cia                     # for installation with FBI
```

- Do **not** copy `<SD>:/diva3ds/m10_test` — that file enables the automated test instead of normal play.
- The diagnostic log is written to `<SD>:/diva3ds/m10.log`.
- In LOAD you can delete a profile. In NEW GAME you can overwrite a selected slot. Back up your saves first.
- Stereoscopic 3D in 3D scenes is controlled by the 3D slider; the zero position renders a single pass. An empty `<SD>:/diva3ds/no_stereo` file disables the allocation for the second eye.

A short SD quick-start sheet is available in [`README_3DS.txt`](README_3DS.txt).

### Optional files (subtitles and opening)

Two optional files can be prepared from your own copy of the game:

- `lyrics.bin` — song subtitles: `python3 tools/prepare_lyrics.py <diva.elf> lyrics.bin` (requires the ELF from your copy of NPJH-50465).
- `opening.dvf` — opening video: `python3 tools/prepare_opening.py <Opening.pmf or your ISO> opening.dvf` (requires `ffmpeg`, `7z` and the Python `lz4` module).

Put them in a folder and pass it to the installer with `--extras <folder>` (`-Extras` in PowerShell), or copy them manually to `<SD>:/diva3ds/`.

## Controls

| Screen | Buttons |
|---|---|
| Title | `START` or `A` — open the home menu |
| Menus (HOME, SONG SELECT, DIFFICULTY, etc.) | D-pad — navigate, `A` — select/OK, `B` — back; `L`/`R` — see the hints at the bottom of the screen |
| HOME, CHARACTER SELECT, DIVA ROOM | Circle Pad — rotate/zoom the character, `SELECT` — reset camera |
| SONG SELECT | D-pad — song, `Y` — preview, `X` — PV watch mode, `R` — character/module select |
| Rhythm game | Press `A`/`B`/`X`/`Y` (or touch the matching sector of the touch screen) when the notes reach the target; hold long notes |
| During a song | `START` — pause, `SELECT` — return to song select |
| Result | `A`/`B` — back to song list, `X` — retry |
| Quit the app | `SELECT + START` |

Button hints are always shown on the bottom screen.

The installer stages the update on the SD and checks the CPK tables before replacing files. Keep enough free space for the entire new set. Use `--skip-cpk` for a binary-only update. A disconnected card or a power failure can still damage data.

## Building from source

`make public` creates both 3DSX files and a CIA with generated artwork under `build/public/`. It requires the 3DS toolchain, makerom, bannertool and Pillow. Use `make cia` for the personal animated banner.

### Dependencies

- **3DS**: [devkitPro](https://devkitpro.org/) with `devkitARM`, `libctru`, `citro3d`, `3dstools` (`3dsxtool`, `smdhtool`, `picasso`), `libpng`, `liblz4`, `zlib`; Python 3 with Pillow (`PIL`) for `tools/make_icon.py`.
- **PC build and tests**: GCC/Clang, `make`, `pkg-config`, SDL2, libpng16, liblz4, zlib, Python 3.
- **CIA** (optional): `makerom`, `bannertool`, and `pycgfx` with `numpy`/`Pillow` (see below).

### Commands

```bash
# 1) Point AFS at the extracted game archives (CPK from your image):
#    after install.sh they live on the SD card; in Azahar use the default path below.
export AFS="$HOME/.local/share/azahar-emu/sdmc/miku3ds/data/psp_game/usrdir/media/afs"

# 2) PC build and tests (needs AFS)
make pc            # build + CPK/ADX/game-logic tests
make smoke         # smoke-test the game loop

# 3) 3DS builds
make 3ds           # diva3ds.3dsx      (New 3DS / New 2DS XL)
make 3ds-o3ds      # diva3ds_o3ds.3dsx (Old 3DS / Old 2DS)

# 4) Installable package
make dist          # creates dist/ with the installer and 3DSX builds

# 5) CIA for the HOME Menu (requires makerom, bannertool and pycgfx)
make cia
```

- `DEVKITPRO` defaults to `/opt/devkitpro` and `DEVKITARM` to `$(DEVKITPRO)/devkitARM`; export both `DEVKITPRO=... DEVKITARM=...` (or pass them to `make`) when installing devkitPro elsewhere. `PYTHON` (default `python3`) selects the Python used by the build helpers.
- `AFS` defaults to the Azahar path shown above; override it with `make pc AFS=/path/to/afs`.
- `make 3ds` / `make 3ds-o3ds` generate the app icon (`build/icon.png`) from your local game files (`$(AFS)`); if `$(AFS)` is unavailable, a generic fallback icon is drawn. The 3D HOME Menu banner (`build/actor.*`) is built only by `make cia` from `$(AFS)`; no game assets are stored in the repository.
- For `make cia`, put `makerom` and `bannertool` in `PATH`, and place `pycgfx/` (with `main.py`) in the repository root or pass `PYCGFX=/path/main.py`; the banner Python is `BANNER_PYTHON` (default `$(PYTHON)`) and needs `numpy`/`Pillow`.
- `build/labels.h` is generated automatically from `tools/menu_labels.py`.
- `make cia` writes `diva3ds.cia` to the repository root; the installers look for it in `cias/`, in the project root.
- On Windows, run `make` from MSYS2 or WSL (the Makefile recipes use POSIX shell commands).

## Legal

- **No game files are included in this repository**: no ISO images, CPK archives, `EBOOT`, translations, extracted textures/models/music, or builds containing original game art. You supply all of these from your own legally acquired copy.
- **Hatsune Miku: Project DIVA extend** is © SEGA / © Crypton Future Media, Inc. / © DINGO. This project is not affiliated with SEGA, Crypton Future Media or DINGO.
- The **English translation** was made by the *DIVA Fan Project* community; its patch is distributed by its authors under their own terms. This repository does not contain or redistribute translation files.
- The screenshots in `docs/screenshots/` were captured in an emulator using the game copy and are shown for demonstration.
- Third-party code: `src/enb/` (Enbaya/Enbrip, MIT, © 2020–2025 korenkonder) — license in [`src/enb/LICENSE`](src/enb/LICENSE).
- The engine's own code (`src/`, `tools/`, `tests/`, installers) is released under the MIT license — see [`LICENSE`](LICENSE).

## Contributing

Contributions are welcome! Commit message conventions (Conventional Commits), pull request rules and the list of required checks are described in [`CONTRIBUTING.md`](CONTRIBUTING.md); the PR description template lives in [`.github/pull_request_template.md`](.github/pull_request_template.md). Please never commit game files, game-derived assets, saves or build outputs. An optional commit template is provided in [`.gitmessage`](.gitmessage) (`git config commit.template .gitmessage`).

## Credits

- **korenkonder** — Enbaya/Enbrip (`src/enb/`) and Project DIVA format research.
- **devkitPro** — devkitARM, libctru, citro3d, picasso.
- **DIVA Fan Project** — the English translation.
- Everyone who tested builds on Old and New 3DS consoles.

---

## Русский

Для скриптов нужен Python 3.9 или новее. Оставьте на карте место под новый комплект целиком. Установщик проверяет таблицы CPK перед заменой файлов. Для обновления без копирования CPK используйте `--skip-cpk` или `-SkipCpk`. Не извлекайте карту во время записи.

**diva3ds** — нативный движок на C11, который запускает PSP-игру **Hatsune Miku: Project DIVA extend (NPJH-50465)** на **Nintendo 3DS / 2DS** (Old и New). Без эмуляции PSP, GE и MIPS: движок сам читает оригинальные архивы игры (CPK/DSC/IGB/ADX/AIX) и рендерит всё через `citro3d`/PICA200.

> **В репозитории нет файлов игры.** Для запуска нужна ваша собственная легальная копия Project DIVA extend (образ PSP-диска или распакованные архивы), а также прошивка DSP `dspfirm.cdc`. Переводы и образы игры здесь не распространяются.

### Что нужно

1. Консоль Nintendo 3DS / 2DS с CFW (Luma3DS) и Homebrew Launcher.
2. Ваша собственная копия **Project DIVA extend (NPJH-50465)** — `ISO` или уже распакованная папка `PSP_GAME/USRDIR/media/afs`.
3. Файл прошивки DSP `<SD>:/3ds/dspfirm.cdc` (нужен для звука, см. ниже).
4. Компьютер с Python 3.9+ и [7-Zip](https://www.7-zip.org/) (`7z` в PATH). Для xdelta-патча перевода — ещё `xdelta3`.
5. Опционально: английский перевод **DIVA Fan Project** — применяете патч на компьютере к своей копии игры (см. ниже).

### Установка

#### 1. Подготовьте образ и перевод

Рядом с установщиком есть папка `input/`. Положите туда **свой** образ:

| Что у вас есть | Что положить в `input/` |
|---|---|
| Оригинальная японская игра | `game.iso` |
| Уже пропатченный переводом образ (например, `*PATCHED.iso`) | `english.iso` |
| Оригинал + перевод отдельным образом | `game.iso` и `english.iso` (английский имеет приоритет) |
| Оригинал + xdelta3-патч перевода | `game.iso` и `english.xdelta` (нужен `xdelta3`) |

- Патчи в виде `.exe`, `.zip` или плагинов установщик не запускает: примените патч сами в его программе, а получившийся образ назовите `english.iso`.
- Установщик извлекает из образа **только 5 архивов CPK** (`diva2exdata`, `diva2exscript`, `diva2exsound`, `diva2exstarting`, `diva2exumddata`) и никогда не копирует ISO целиком.
- Если архивы уже распакованы, ISO не нужен: укажите папку с ними через `--afs <путь>` (`-Afs` в PowerShell).
- Пакет английского перевода кладётся в `<SD>:/diva3ds/english/` и имеет приоритет над японскими архивами. Язык интерфейса на старых профилях переключается в `OPTIONS → LANGUAGE`.

#### 2. Получите сборку

Возьмите готовую сборку из раздела **Releases** этого репозитория (архив содержит `install.sh` / `install.ps1` / `install.bat`, `3ds/diva3ds/*.3dsx`, `cias/diva3ds.cia`) или соберите сами — см. «Сборка из исходников». При сборке из репозитория `make` кладёт `diva3ds.3dsx` и `diva3ds_o3ds.3dsx` в корень репозитория, где установщик их и ищет.

#### 3. Запустите установщик

Вставьте microSD от консоли в компьютер и выполните из папки с установщиком:

**Linux / macOS**
```bash
./install.sh
# без вопросов:
./install.sh --sd /media/$USER/3DS --model both --yes
# если архивы уже распакованы:
./install.sh --sd /media/$USER/3DS --afs /path/to/PSP_GAME/USRDIR/media/afs --model both --yes
# дополнительные lyrics.bin / opening.dvf:
./install.sh --sd /media/$USER/3DS --extras /path/to/extras --model both --yes
```

**Windows**
```bat
install.bat
```
или из PowerShell:
```powershell
.\install.ps1 -Sd E:\ -Model both -Yes
.\install.ps1 -Sd E:\ -Afs D:\PSP_GAME\USRDIR\media\afs -Model both -Yes
```

Скрипт копирует сборки в `<SD>:/3ds/diva3ds/`, импортирует 5 CPK в `<SD>:/miku3ds/data/psp_game/usrdir/media/afs/` (а английский пакет из `input/english.iso` / `input/english.xdelta` — в `<SD>:/diva3ds/english/`), скопирует `diva3ds.cia` в `<SD>:/cias/` и проверит наличие `dspfirm.cdc`.

При использовании `--afs` (уже распакованная папка) английский пакет не обрабатывается — скопируйте английские CPK вручную в `<SD>:/diva3ds/english/`. Флаг `--skip-cpk` (`-SkipCpk` в PowerShell) копирует только сборки, не трогая архивы игры. С `--yes` / `-Yes` установщик не задаёт вопросов: если найдено ноль или несколько SD-карт, он завершается с ошибкой (укажите `--sd` / `-Sd` явно).

#### 4. Прошивка DSP (`dspfirm.cdc`)

Если файла `<SD>:/3ds/dspfirm.cdc` ещё нет:

1. На 3DS нажмите **L + Вниз + SELECT** (меню Rosalina).
2. `Miscellaneous options → Dump DSP firmware`.
3. Нажмите **B** для выхода.

Без `dspfirm.cdc` звук работать не будет.

#### 5. Запуск

- **Homebrew Launcher**: `3ds/diva3ds/diva3ds_o3ds.3dsx` (Old 3DS / Old 2DS) или `3ds/diva3ds/diva3ds.3dsx` (New 3DS / New 2DS XL).
- **HOME Menu**: установите `<SD>:/cias/diva3ds.cia` через **FBI** (простое копирование CIA приложение не устанавливает). ID `000400000D3E3700`. Архивы игры на SD нужны и после установки.

#### Куда что кладётся на SD-карте (ручная установка)

```text
<SD>:/
├── 3ds/
│   ├── dspfirm.cdc                      # обязательно для звука
│   └── diva3ds/
│       ├── diva3ds.3dsx                 # New 3DS / New 2DS XL
│       └── diva3ds_o3ds.3dsx            # Old 3DS / Old 2DS
├── miku3ds/data/psp_game/usrdir/media/afs/
│   ├── diva2exdata.cpk                  # 5 архивов из вашего образа
│   ├── diva2exscript.cpk
│   ├── diva2exsound.cpk
│   ├── diva2exstarting.cpk
│   └── diva2exumddata.cpk
├── diva3ds/
│   ├── english/                         # опционально: английские CPK
│   ├── lyrics.bin                       # опционально: субтитры
│   ├── opening.dvf                      # опционально: опенинг (~380 МБ)
│   └── save.bin / save2.bin / save3.bin # сохранения (создаются игрой)
└── cias/diva3ds.cia                     # для установки через FBI
```

- **Не** копируйте файл `<SD>:/diva3ds/m10_test` — он включает автотест вместо обычной игры.
- Лог диагностики пишется в `<SD>:/diva3ds/m10.log`.
- В LOAD можно удалить сохранение, в NEW GAME — перезаписать выбранный слот. Сначала сделайте резервную копию.
- Стерео в 3D-сценах регулируется штатным ползунком 3D; нулевое положение оставляет один проход. Пустой файл `<SD>:/diva3ds/no_stereo` отключает выделение памяти под второй глаз.

Краткая памятка для SD лежит в [`README_3DS.txt`](README_3DS.txt).

#### Опциональные файлы (субтитры и опенинг)

Два необязательных файла можно подготовить из своей копии игры:

- `lyrics.bin` — субтитры песен: `python3 tools/prepare_lyrics.py <diva.elf> lyrics.bin` (нужен ELF из вашей копии NPJH-50465).
- `opening.dvf` — опенинг: `python3 tools/prepare_opening.py <Opening.pmf или ваш ISO> opening.dvf` (нужны `ffmpeg`, `7z` и Python-модуль `lz4`).

Положите их в отдельную папку и передайте установщику `--extras <папка>` (`-Extras` в PowerShell), либо скопируйте вручную в `<SD>:/diva3ds/`.

### Управление

| Где | Кнопки |
|---|---|
| Титульный экран | `START` или `A` — в главное меню |
| Меню (HOME, SONG SELECT, DIFFICULTY и др.) | Крестовина — навигация, `A` — выбрать/OK, `B` — назад; `L`/`R` — подсказки внизу экрана |
| HOME, CHARACTER SELECT, DIVA ROOM | Circle Pad — вращение/зум персонажа, `SELECT` — сброс камеры |
| SONG SELECT | Крестовина — песня, `Y` — прослушать, `X` — PV-режим, `R` — выбор персонажа/модуля |
| Ритм-игра | Нажимайте `A`/`B`/`X`/`Y` (или касайтесь сенсорного экрана в его секторах), когда ноты доходят до мишени; длинные ноты удерживайте |
| Во время игры | `START` — пауза, `SELECT` — выход к выбору песен |
| Результат | `A`/`B` — к списку песен, `X` — повторить |
| Выход из приложения | `SELECT + START` |

Подсказки по кнопкам всегда показаны на нижнем экране.

### Сборка из исходников

**Зависимости**

- **3DS**: [devkitPro](https://devkitpro.org/) с пакетами `devkitARM`, `libctru`, `citro3d`, `3dstools` (`3dsxtool`, `smdhtool`, `picasso`), `libpng`, `liblz4`, `zlib`; Python 3 с Pillow (`PIL`) для `tools/make_icon.py`.
- **PC-сборка и тесты**: GCC/Clang, `make`, `pkg-config`, SDL2, libpng16, liblz4, zlib, Python 3.
- **CIA** (необязательно): `makerom`, `bannertool` и `pycgfx` с `numpy`/`Pillow` (см. ниже).

**Команды**

```bash
# 1) Укажите путь к распакованным архивам игры (CPK из вашего образа):
export AFS="$HOME/.local/share/azahar-emu/sdmc/miku3ds/data/psp_game/usrdir/media/afs"

# 2) ПК-сборка и тесты (нужен AFS)
make pc            # сборка + тесты CPK/ADX/игровой логики
make smoke         # smoke-тест игрового цикла

# 3) 3DS-сборки
make 3ds           # diva3ds.3dsx      (New 3DS / New 2DS XL)
make 3ds-o3ds      # diva3ds_o3ds.3dsx (Old 3DS / Old 2DS)

# 4) Пакет для установки
make dist          # собирает dist/ с установщиками и готовыми 3DSX

# 5) CIA для HOME Menu (требует makerom, bannertool и pycgfx)
make cia
```

- `DEVKITPRO` по умолчанию `/opt/devkitpro`, `DEVKITARM` — `$(DEVKITPRO)/devkitARM`; при другой установке devkitPro переопределите оба: `DEVKITPRO=... DEVKITARM=...` (или передайте в `make`). `PYTHON` (по умолчанию `python3`) задаёт Python для вспомогательных скриптов.
- `AFS` по умолчанию — путь Azahar из примера выше; переопределите: `make pc AFS=/путь/к/afs`.
- `make 3ds` / `make 3ds-o3ds` собирают иконку приложения (`build/icon.png`) из ваших локальных файлов игры (`$(AFS)`); если `$(AFS)` недоступен, рисуется простая запасная иконка. 3D-баннер для HOME Menu (`build/actor.*`) собирается только целью `make cia` из `$(AFS)`; в репозитории готовых ассетов игры нет.
- Для `make cia` положите `makerom` и `bannertool` в `PATH`, а `pycgfx` (каталог `pycgfx/` с `main.py`) — в корень репозитория или укажите `PYCGFX=/путь/main.py`; Python для баннера — `BANNER_PYTHON` (по умолчанию `$(PYTHON)`), ему нужны `numpy`/`Pillow`.
- `build/labels.h` генерируется автоматически из `tools/menu_labels.py`.
- `make cia` кладёт `diva3ds.cia` в корень репозитория; установщики ищут его в `cias/`, в корне проекта.
- В Windows запускайте `make` из MSYS2 или WSL (рецепты Makefile используют команды POSIX-shell).

### Правовая информация

- **В репозитории нет и не может быть файлов игры**: образов ISO, архивов CPK, `EBOOT`, переводов, извлечённых текстур/моделей/музыки, готовых сборок с оригинальной графикой. Всё это вы берёте из своей легальной копии.
- **Hatsune Miku: Project DIVA extend** — © SEGA / © Crypton Future Media, Inc. / © DINGO. Проект не связан с SEGA, Crypton Future Media и DINGO.
- **Английский перевод** сделан сообществом *DIVA Fan Project*; патч распространяется его авторами на их условиях. Репозиторий не содержит и не распространяет файлы перевода.
- Скриншоты в `docs/screenshots/` сняты в эмуляторе с использованием копии игры и приведены для демонстрации.
- Сторонний код: `src/enb/` (Enbaya/Enbrip, MIT, © 2020–2025 korenkonder) — лицензия в [`src/enb/LICENSE`](src/enb/LICENSE).
- Код самого движка (`src/`, `tools/`, `tests/`, установщики) распространяется под лицензией MIT — см. [`LICENSE`](LICENSE).

### Участие в разработке

Правила коммитов (Conventional Commits), требования к pull request и список проверок описаны в [`CONTRIBUTING.md`](CONTRIBUTING.md); шаблон PR — в [`.github/pull_request_template.md`](.github/pull_request_template.md), необязательный шаблон сообщения коммита — в [`.gitmessage`](.gitmessage) (`git config commit.template .gitmessage`). Не коммитьте файлы игры, извлечённые ассеты, сохранения и сборки.

### Благодарности

- **korenkonder** — Enbaya/Enbrip (`src/enb/`) и исследования форматов Project DIVA.
- **devkitPro** — devkitARM, libctru, citro3d, picasso.
- **DIVA Fan Project** — английский перевод игры.
- Всем, кто тестировал сборки на Old и New 3DS.
