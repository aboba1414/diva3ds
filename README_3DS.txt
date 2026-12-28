====================================================================
 Hatsune Miku: Project DIVA extend — Native 3DS Engine (diva3ds)
 Быстрый запуск на Nintendo 3DS / 2DS
====================================================================

1. ЧТО НУЖНО
------------
- CFW (Luma3DS) и Homebrew Launcher.
- Ваша собственная копия PSP-игры Project DIVA extend (NPJH-50465).
- Файл прошивки DSP: <SD>:/3ds/dspfirm.cdc (см. раздел 4).
- Опционально: английский перевод DIVA Fan Project (см. input/README.txt).

2. УСТАНОВКА СКРИПТОМ
---------------------
Положите образ игры в папку input рядом с установщиком (input/game.iso).
Для перевода положите готовый пропатченный образ как input/english.iso или
патч input/english.xdelta вместе с game.iso (см. input/README.txt).
Нужны Python 3.9+ и 7-Zip (для english.xdelta — ещё xdelta3).

Linux / macOS:
  ./install.sh
  # без интерактива:
  ./install.sh --sd /media/$USER/3DS --model both --yes

Windows:
  Дважды щёлкните install.bat
  # или из PowerShell:
  .\install.ps1 -Sd E:\ -Model both -Yes

Установщик извлекает из образа только 5 архивов CPK и копирует сборки на SD.
Ваш ISO никуда не копируется. Вместо образа можно указать уже распакованную
папку через --afs. Установка CIA в HOME Menu через FBI — необязательный шаг.

3. СТРУКТУРА НА microSD (если копировать вручную)
-------------------------------------------------
<SD>:\
├── 3ds\
│   ├── dspfirm.cdc                     (обязательно для звука!)
│   └── diva3ds\
│       ├── diva3ds_o3ds.3dsx           (Old 3DS / Old 2DS, GPU_RGBA4)
│       └── diva3ds.3dsx                (New 3DS / New 2DS XL)
├── miku3ds\data\psp_game\usrdir\media\afs\
│   ├── diva2exdata.cpk                 (из вашего образа NPJH-50465)
│   ├── diva2exscript.cpk
│   ├── diva2exsound.cpk
│   ├── diva2exstarting.cpk
│   └── diva2exumddata.cpk
├── diva3ds\
│   ├── english\                        (опционально: английские CPK-архивы)
│   ├── lyrics.bin                      (опционально, субтитры)
│   └── opening.dvf                     (опционально, опенинг ~380 МБ)
└── cias\diva3ds.cia                    (опционально, для установки через FBI)

Пакет diva3ds/english имеет приоритет над японскими архивами.
На старых профилях язык интерфейса выбирается в Options.

ВАЖНО: не копируйте файл <SD>:\diva3ds\m10_test (он включает автотест).

4. ПРОШИВКА DSP (dspfirm.cdc)
-----------------------------
Если файла <SD>:\3ds\dspfirm.cdc нет:
  1. Нажмите L + Вниз + SELECT на 3DS (меню Rosalina)
  2. Выберите "Miscellaneous options" -> "Dump DSP firmware"
  3. Нажмите B для выхода

5. ЗАПУСК И УПРАВЛЕНИЕ
----------------------
- Запуск из Homebrew Launcher: 3ds/diva3ds/diva3ds.3dsx (New 3DS) или
  diva3ds_o3ds.3dsx (Old 3DS / 2DS).
- Установка из HOME Menu: установите cias/diva3ds.cia через FBI.
  Идентификатор 000400000D3E3700. Архивы игры на SD нужны и после установки.
- Язык JP / EN: HOME -> OPTIONS -> LANGUAGE.
- Выход в Homebrew Launcher: SELECT + START.
- Лог диагностики: <SD>:\diva3ds\m10.log.
- Сохранения: <SD>:\diva3ds\save.bin, save2.bin, save3.bin.
  Для освобождения слота при закрытой игре перенесите его файл вместе с
  .bak, .old и .tmp в резервную папку.
- Стерео в 3D-сценах управляется ползунком 3D. Нулевое положение оставляет
  один проход. Пустой файл <SD>:\diva3ds\no_stereo отключает выделение
  памяти для второго глаза.

====================================================================
 Quick Start (EN)
====================================================================
1. Put your own ISO in input/game.iso (optionally input/english.iso or
   input/english.xdelta for the DIVA Fan Project translation).
2. Run ./install.sh (Linux/macOS) or install.bat (Windows), or copy the files
   as shown in the SD layout above.
3. Make sure <SD>/3ds/dspfirm.cdc exists (Rosalina: L+Down+SELECT ->
   Dump DSP firmware).
4. Launch diva3ds_o3ds.3dsx (Old 3DS/2DS) or diva3ds.3dsx (New 3DS/2DS XL)
   from Homebrew Launcher, or install cias/diva3ds.cia with FBI.
5. Press SELECT+START to exit. Do NOT place m10_test in <SD>/diva3ds/.
