# diva3ds · Hatsune Miku: Project DIVA Extend для Nintendo 3DS

Нативный движок на C11, который запускает PSP-игру **Hatsune Miku: Project DIVA extend (NPJH-50465)** на **Nintendo 3DS / 2DS** (Old и New). Без эмуляции PSP, GE и MIPS: движок сам читает оригинальные архивы игры (CPK/DSC/IGB/ADX/AIX) и рендерит всё через `citro3d`/PICA200.

> **В репозитории нет файлов игры.** Для запуска нужна ваша собственная легальная копия Project DIVA extend (образ PSP-диска или распакованные архивы), а также прошивка DSP `dspfirm.cdc`. Переводы и образы игры здесь не распространяются.

| | |
|---|---|
| ![Титульный экран](docs/screenshots/title.png) | ![Главное меню](docs/screenshots/home.png) |
| ![Выбор песни](docs/screenshots/song-select.png) | ![Ритм-игра](docs/screenshots/gameplay.png) |
| ![Сложность и модуль](docs/screenshots/difficulty.png) | ![Экран результата](docs/screenshots/result.png) |

<details>
<summary>Ещё скриншоты</summary>

| | |
|---|---|
| ![RHYTHM MODE](docs/screenshots/rhythm-mode.png) | ![Подтверждение](docs/screenshots/confirm.png) |
| ![PV START](docs/screenshots/pv-start.png) | ![Ритм-игра, крупный план](docs/screenshots/gameplay-2.png) |
| ![Таблица результата](docs/screenshots/result-score.png) | |

</details>

## Возможности

- **Нативный 3D-рендер PICA200** (`citro3d`): модели персонажей, скелетные анимации, морфы лица, 37 PV-сцен, камеры и режиссура из оригинальных `field_pv_*.igb`.
- **Полный игровой цикл**: TITLE → HOME → RHYTHM MODE → SONG SELECT → DIFFICULTY → CONFIRM → PV START → RHYTHM TRAINING → RESULT, а также DIVA ROOM, CHARACTER SELECT (167 модулей), SHOP, PLAY RECORDS, EDIT MODE, OPTIONS, SAVE.
- **Аутентичные экраны PSP**: макеты, атласы, шрифт, музыка меню, джингл, экраны `MISS×TAKE` и `CLEAR`, 11-шаговый мастер первого запуска (`ONBOARD`), обучение («Ievan Polkka»).
- **Звук через NDSP**: BGM, превью песен, SFX и голоса результатов; 3 слота сохранений с автосохранением и CRC32.
- **Две сборки**: `diva3ds.3dsx` (New 3DS / New 2DS XL) и `diva3ds_o3ds.3dsx` (Old 3DS / Old 2DS, `GPU_RGBA4`).
- **Стерео 3D**, опциональный объёмный 3D-баннер и установка в HOME Menu как обычное приложение (`diva3ds.cia`).
- **Опционально**: английский перевод (отдельный пакет `english`), субтитры `lyrics.bin`, опенинг `opening.dvf`.

## Что нужно

1. Консоль Nintendo 3DS / 2DS с CFW (Luma3DS) и Homebrew Launcher.
2. Ваша собственная копия **Project DIVA extend (NPJH-50465)** — `ISO` или уже распакованная папка `PSP_GAME/USRDIR/media/afs`.
3. Файл прошивки DSP `<SD>:/3ds/dspfirm.cdc` (нужен для звука, см. ниже).
4. Компьютер с Python 3.9+ и [7-Zip](https://www.7-zip.org/) (`7z` в PATH). Для xdelta-патча перевода — ещё `xdelta3`.
5. Опционально: английский перевод **DIVA Fan Project** — применяете патч на компьютере к своей копии игры (см. ниже).

## Установка

### 1. Подготовьте образ и перевод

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

### 2. Получите сборку

Возьмите готовую сборку из раздела **Releases** этого репозитория (архив содержит `install.sh` / `install.ps1` / `install.bat`, `3ds/diva3ds/*.3dsx`, `cias/diva3ds.cia`) или соберите сами — см. «Сборка из исходников». Для установки из репозитория после сборки положите `diva3ds.3dsx` и `diva3ds_o3ds.3dsx` в корень репозитория (туда их и кладёт `make`).

### 3. Запустите установщик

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

Скрипт копирует сборки в `<SD>:/3ds/diva3ds/`, импортирует 5 CPK в `<SD>:/miku3ds/data/psp_game/usrdir/media/afs/` (и английский пакет в `<SD>:/diva3ds/english/`), перенесёт `diva3ds.cia` в `<SD>:/cias/` и проверит наличие `dspfirm.cdc`.

### 4. Прошивка DSP (`dspfirm.cdc`)

Если файла `<SD>:/3ds/dspfirm.cdc` ещё нет:

1. На 3DS нажмите **L + Вниз + SELECT** (меню Rosalina).
2. `Miscellaneous options → Dump DSP firmware`.
3. Нажмите **B** для выхода.

Без `dspfirm.cdc` звук работать не будет.

### 5. Запуск

- **Homebrew Launcher**: `3ds/diva3ds/diva3ds_o3ds.3dsx` (Old 3DS / Old 2DS) или `3ds/diva3ds/diva3ds.3dsx` (New 3DS / New 2DS XL).
- **HOME Menu**: установите `<SD>:/cias/diva3ds.cia` через **FBI** (простое копирование CIA приложение не устанавливает). ID `000400000D3E3700`. Архивы игры на SD нужны и после установки.

### Куда что кладётся на SD-карте (ручная установка)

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
- Новый профиль в `NEW GAME` занимает пустой слот. Чтобы освободить слот, при закрытой игре перенесите `saveN.bin` вместе с `.bak`, `.old` и `.tmp` в резервную папку.
- Стерео в 3D-сценах регулируется штатным ползунком 3D; нулевое положение оставляет один проход. Пустой файл `<SD>:/diva3ds/no_stereo` отключает выделение памяти под второй глаз.

Краткая памятка для SD лежит в [`README_3DS.txt`](README_3DS.txt).

### Опциональные файлы (субтитры и опенинг)

Два необязательных файла можно подготовить из своей копии игры:

- `lyrics.bin` — субтитры песен: `python3 tools/prepare_lyrics.py <diva.elf> lyrics.bin` (нужен ELF из вашей копии NPJH-50465).
- `opening.dvf` — опенинг: `python3 tools/prepare_opening.py <Opening.pmf или ваш ISO> opening.dvf` (нужны `ffmpeg`, `7z` и Python-модуль `lz4`).

Положите их в отдельную папку и передайте установщику `--extras <папка>` (`-Extras` в PowerShell), либо скопируйте вручную в `<SD>:/diva3ds/`.

## Управление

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

## Сборка из исходников

### Зависимости

- **3DS**: [devkitPro](https://devkitpro.org/) с пакетами `devkitARM`, `libctru`, `citro3d`, `3dstools` (`3dsxtool`, `smdhtool`, `picasso`), `libpng`, `liblz4`, `zlib`.
- **PC-сборка и тесты**: GCC/Clang, `make`, `pkg-config`, SDL2, libpng16, liblz4, zlib, Python 3.
- **CIA** (необязательно): `makerom`, `bannertool`, и `pycgfx` с `numpy`/`Pillow` (см. ниже).

### Команды

```bash
# 1) Сначала укажите путь к распакованным архивам игры (CPK из вашего образа):
#    они же лежат на SD после install.sh или в папке Azahar:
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

- `DEVKITPRO` по умолчанию `/opt/devkitpro`; переопределите: `make 3ds DEVKITPRO=/ваш/путь`.
- `AFS` по умолчанию — путь Azahar из примера выше; переопределите: `make pc AFS=/путь/к/afs`.
- Во время `make 3ds` иконка приложения (`build/icon.png`) и 3D-баннер собираются **из ваших локальных файлов игры** (из `$(AFS)`), в репозитории готовых ассетов игры нет.
- Для `make cia` положите `makerom` и `bannertool` в `PATH`, а `pycgfx` (каталог `pycgfx/` с `main.py`) — в корень репозитория или укажите `PYCGFX=/путь/main.py`; Python для баннера — `BANNER_PYTHON` (по умолчанию `python3`).
- `build/labels.h` генерируется автоматически из `tools/menu_labels.py`.

## Правовая информация

- **В репозитории нет и не может быть файлов игры**: образов ISO, архивов CPK, `EBOOT`, переводов, извлечённых текстур/моделей/музыки, готовых сборок с оригинальной графикой. Всё это вы берёте из своей легальной копии.
- **Hatsune Miku: Project DIVA extend** — © SEGA / © Crypton Future Media, Inc. / © DINGO. Проект не связан с SEGA, Crypton Future Media и DINGO.
- **Английский перевод** сделан сообществом *DIVA Fan Project*; патч распространяется его авторами на их условиях. Репозиторий не содержит и не распространяет файлы перевода.
- Скриншоты в `docs/screenshots/` сняты в эмуляторе с использованием вашей копии игры и приведены для демонстрации.
- Сторонний код: `src/enb/` (Enbaya/Enbrip, MIT, © 2020–2025 korenkonder) — лицензия в [`src/enb/LICENSE`](src/enb/LICENSE).
- Код самого движка (`src/`, `tools/`, `tests/`, установщики) распространяется под лицензией MIT — см. [`LICENSE`](LICENSE).

## Благодарности

- **korenkonder** — Enbaya/Enbrip (`src/enb/`) и исследования форматов Project DIVA.
- **devkitPro** — devkitARM, libctru, citro3d, picasso.
- **DIVA Fan Project** — английский перевод игры.
- Всем, кто тестировал сборки на Old и New 3DS.

---

## English

**diva3ds** is a native C11 engine that runs *Hatsune Miku: Project DIVA extend* (PSP, NPJH-50465) on a real Nintendo 3DS / 2DS without emulating PSP. It reads the original game archives (CPK/DSC/IGB/ADX/AIX) and renders through `citro3d`/PICA200.

**This repository contains no game files.** You need your own legally acquired copy of the PSP game and the DSP firmware (`sdmc:/3ds/dspfirm.cdc`).

Quick start:

1. Put your own image in `input/game.iso` (optionally `input/english.iso`, or `input/english.xdelta` + `game.iso` for the DIVA Fan Project translation).
2. Run `./install.sh` (Linux/macOS) or `install.bat` (Windows) with the 3DS SD card mounted, or use `--afs <dir>` for already extracted archives. Required tools: Python 3.9+, 7-Zip (`xdelta3` for xdelta patches).
3. Install the `.3dsx` from `sdmc:/3ds/diva3ds/` via Homebrew Launcher, or install `cias/diva3ds.cia` with FBI.
4. Build from source: `make pc`, `make smoke`, `make 3ds`, `make 3ds-o3ds`, `make dist`, `make cia` (see the Russian section above for details and dependencies).

The engine code is MIT licensed; `src/enb/` is MIT © 2020–2025 korenkonder. Game content and translations are not included.
