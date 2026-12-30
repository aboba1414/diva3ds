.DEFAULT_GOAL := pc
# Path to the PSP AFS folder (PSP_GAME/USRDIR/media/afs) extracted from your own
# copy of NPJH-50465. Defaults to the Azahar SD layout used by the installer.
AFS ?= $(HOME)/.local/share/azahar-emu/sdmc/miku3ds/data/psp_game/usrdir/media/afs
# devkitPro (devkitARM + libctru + citro3d + 3ds portlibs). Override if installed elsewhere.
DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
export DEVKITPRO DEVKITARM
export PATH := $(DEVKITARM)/bin:$(DEVKITPRO)/tools/bin:$(PATH)
PYTHON ?= python3
COMMON := -Isrc -Isrc/formats -Ibuild -Wall -Wextra -Werror
PC := -std=c11 -O2 $(COMMON)
ARM := -std=gnu11 -O2 $(COMMON) -D__3DS__ -DARM11 -march=armv6k -mtune=mpcore -mfloat-abi=hard -mfpu=vfp -mtp=soft -mword-relocations -ffunction-sections -fdata-sections
CORE := src/video/movie.c src/enb/enbaya.c src/enb/help.c src/formats/igb.c src/render/pose.c src/formats/tex.c src/render/art.c src/render/ui.c src/formats/dsc.c src/game/save.c src/game/game.c src/formats/adx.c src/audio/audio_engine.c  src/formats/cpk.c src/probe.c
HEADERS := src/render/hud_pack.h src/video/movie.h src/formats/motion.inc src/enb/help.h src/enb/enbaya.h build/labels.h  src/formats/igb.h src/render/render_3d.h src/formats/tex.h src/render/art.h src/render/ui.h src/formats/dsc.h src/game/save.h src/game/game.h src/formats/adx.h src/audio/audio_engine.h  src/formats/cpk.h src/probe.h
.PHONY: pc 3ds inspect test sanitize run
build:
	mkdir -p $@
inspect:
	$(PYTHON) tools/inspect_cpk.py "$(AFS)"
build/diva3ds: $(CORE) src/platform/platform_pc.c $(HEADERS) Makefile | build
	$(CC) $(PC) $(filter %.c,$^) $$(pkg-config --cflags --libs sdl2) -lpng16 -llz4 -lm -o $@
build/test_cpk: src/formats/cpk.c tests/test_cpk.c $(HEADERS) Makefile | build
	$(CC) $(PC) $(filter %.c,$^) -lz -o $@
test: build/test_cpk build/test_adx
	./build/test_cpk "$(AFS)"
	./build/test_adx "$(AFS)"
pc: build/diva3ds test
	SDL_VIDEODRIVER=dummy ./build/diva3ds "$(AFS)" --headless
run: build/diva3ds
	./build/diva3ds "$(AFS)"
sanitize: build/labels.h | build
	$(CC) $(PC) -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer $(CORE) tests/test_motion.c -lpng16 -llz4 -lm -o build/sanitize_motion
	./build/sanitize_motion "$(AFS)"
	$(CC) $(PC) -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer src/formats/cpk.c tests/test_cpk.c -lz -o build/sanitize
	./build/sanitize "$(AFS)"
	$(CC) $(PC) -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer $(CORE) tests/test_adx.c -lpng16 -llz4 -lm -lz -o build/sanitize_adx
	./build/sanitize_adx "$(AFS)"
	$(CC) $(PC) -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer $(CORE) tests/test_game.c -lpng16 -llz4 -lm -o build/sanitize_game
	./build/sanitize_game "$(AFS)"
	$(CC) $(PC) -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer $(CORE) tests/test_tex.c -lpng16 -llz4 -lm -lz -o build/sanitize_tex
	./build/sanitize_tex "$(AFS)"
	$(CC) $(PC) -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer $(CORE) tests/test_igb.c -lpng16 -llz4 -lm -o build/sanitize_igb
	./build/sanitize_igb "$(AFS)"
	$(CC) $(PC) -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer $(CORE) tests/test_save.c -lpng16 -llz4 -lm -o build/sanitize_save
	./build/sanitize_save "$(AFS)"
build/diva3ds.elf: src/render/render_3d.c src/render/shader.S build/shader.shbin build/shader_skin.shbin $(CORE) src/platform/platform_3ds.c $(HEADERS) Makefile | build
	arm-none-eabi-gcc $(ARM) -isystem "$(DEVKITPRO)/portlibs/3ds/include" -isystem "$(DEVKITPRO)/libctru/include" -specs=3dsx.specs $(filter %.c %.S,$^) -L"$(DEVKITPRO)/libctru/lib" -L"$(DEVKITPRO)/portlibs/3ds/lib" -lpng16 -llz4 -lz -lcitro3d -lctru -lm -o $@
build/icon.png: tools/make_icon.py | build
	$(PYTHON) tools/make_icon.py "$(AFS)" $@
build/diva3ds.smdh: build/icon.png | build
	smdhtool --create "Project DIVA extend" "Hatsune Miku: Project DIVA extend (3DS Native Engine)" "diva3ds" $< $@
build/diva3ds_o3ds.smdh: build/icon.png | build
	smdhtool --create "Project DIVA extend (O3DS)" "Hatsune Miku: Project DIVA extend (Old 3DS RGBA4)" "diva3ds" $< $@
diva3ds.3dsx: build/diva3ds.elf build/diva3ds.smdh
	3dsxtool $< $@ --smdh=build/diva3ds.smdh
3ds: diva3ds.3dsx
.PHONY: 3ds-o3ds dist
build/diva3ds_o3ds.elf: src/render/render_3d.c src/render/shader.S build/shader.shbin build/shader_skin.shbin $(CORE) src/platform/platform_3ds.c $(HEADERS) Makefile | build
	arm-none-eabi-gcc $(ARM) -DOLD3DS -isystem "$(DEVKITPRO)/portlibs/3ds/include" -isystem "$(DEVKITPRO)/libctru/include" -specs=3dsx.specs $(filter %.c %.S,$^) -L"$(DEVKITPRO)/libctru/lib" -L"$(DEVKITPRO)/portlibs/3ds/lib" -lpng16 -llz4 -lz -lcitro3d -lctru -lm -o $@
diva3ds_o3ds.3dsx: build/diva3ds_o3ds.elf build/diva3ds_o3ds.smdh
	3dsxtool $< $@ --smdh=build/diva3ds_o3ds.smdh
3ds-o3ds: diva3ds_o3ds.3dsx
dist: diva3ds.3dsx diva3ds_o3ds.3dsx
	mkdir -p dist/input dist/cias dist/3ds/diva3ds
	mkdir -p dist/tools
	cp tools/inspect_cpk.py dist/tools/
	cp import_iso.py dist/
	cp input/README.txt dist/input/
	if [ -f diva3ds.cia ]; then cp diva3ds.cia dist/cias/; fi
	cp -f diva3ds.3dsx diva3ds_o3ds.3dsx dist/3ds/diva3ds/
	cp -f install.sh dist/install.sh
	chmod +x dist/install.sh
	cp -f install.ps1 install.bat README.md README_3DS.txt LICENSE dist/
	cp -f src/enb/LICENSE dist/LICENSE.enb

.PHONY: verify wav m0
build/test_adx: $(CORE) tests/test_adx.c $(HEADERS) Makefile | build
	$(CC) $(PC) $(filter %.c,$^) -lpng16 -llz4 -lm -lz -o $@
verify: build/test_adx
	./build/test_adx "$(AFS)" full
wav: build/diva3ds
	./build/diva3ds "$(AFS)" --wav build/check.wav
m0: | build
	$(CC) $(PC) src/formats/cpk.c src/probe.c src/probe_pc.c $$(pkg-config --cflags --libs sdl2) -o build/probe
	SDL_VIDEODRIVER=dummy ./build/probe "$(AFS)" --headless
.PHONY: smoke
smoke: build/diva3ds
	SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy timeout 8 ./build/diva3ds "$(AFS)" --game-test
	SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy timeout 8 ./build/diva3ds "$(AFS)" --smoke
build/test_game: $(CORE) tests/test_game.c $(HEADERS) Makefile | build
	$(CC) $(PC) $(filter %.c,$^) -lpng16 -llz4 -lm -o $@
.PHONY: charts
charts: build/test_game
	./build/test_game "$(AFS)"
pc: charts

.PHONY: m1-3ds
m1-3ds: $(CORE) src/platform/platform_3ds.c $(HEADERS) Makefile | build
	arm-none-eabi-gcc $(ARM) -isystem "$(DEVKITPRO)/portlibs/3ds/include" -DM1 -isystem "$(DEVKITPRO)/libctru/include" -specs=3dsx.specs $(filter %.c,$^) -L"$(DEVKITPRO)/libctru/lib" -L"$(DEVKITPRO)/portlibs/3ds/lib" -lpng16 -llz4 -lz -lcitro3d -lctru -lm -o build/m1.elf
	3dsxtool build/m1.elf build/m1.3dsx
.PHONY: textures
build/test_tex: $(CORE) tests/test_tex.c $(HEADERS) Makefile | build
	$(CC) $(PC) $(filter %.c,$^) -lpng16 -llz4 -lm -lz -o $@
textures: build/test_tex
	./build/test_tex "$(AFS)"
pc: textures
.PHONY: verify-png
verify-png: build/test_tex
	$(PYTHON) tools/verify_png.py "$(AFS)"
build/shader.shbin: src/render/shader_3d.v.pica | build
	picasso -o $@ $<
build/shader_skin.shbin: src/render/shader_skin.v.pica | build
	picasso -o $@ $<
build/test_igb: $(CORE) tests/test_igb.c $(HEADERS) Makefile | build
	$(CC) $(PC) $(filter %.c,$^) -lpng16 -llz4 -lm -o $@
.PHONY: models
models: build/test_igb
	./build/test_igb "$(AFS)"
pc: models
build/test_save: $(CORE) tests/test_save.c $(HEADERS) Makefile | build
	$(CC) $(PC) $(filter %.c,$^) -lpng16 -llz4 -lm -o $@
.PHONY: saves
saves: build/test_save
	./build/test_save "$(AFS)"
pc: saves motion
build/labels.h: tools/menu_labels.py | build
	$(PYTHON) $< $@

build/test_motion: $(CORE) tests/test_motion.c $(HEADERS) Makefile | build
	$(CC) $(PC) $(filter %.c,$^) -lpng16 -llz4 -lm -o $@
.PHONY: motion
motion: build/test_motion
	./build/test_motion "$(AFS)"

.PHONY: check-movie
check-movie: | build
	$(CC) $(PC) src/video/movie.c tests/test_movie.c -llz4 -o build/test_movie
	./build/test_movie build/opening.dvf

.PHONY: model-audit
model-audit: build/model-audit.3dsx
build/model-audit.elf: src/render/render_3d.c src/render/shader.S build/shader.shbin build/shader_skin.shbin $(CORE) src/platform/platform_3ds.c $(HEADERS) Makefile tests/model_audit.inc | build
	arm-none-eabi-gcc $(ARM) -DMODEL_AUDIT -isystem "$(DEVKITPRO)/portlibs/3ds/include" -isystem "$(DEVKITPRO)/libctru/include" -specs=3dsx.specs $(filter %.c %.S,$^) -L"$(DEVKITPRO)/libctru/lib" -L"$(DEVKITPRO)/portlibs/3ds/lib" -lpng16 -llz4 -lz -lcitro3d -lctru -lm -o $@
build/model-audit.3dsx: build/model-audit.elf
	3dsxtool $< $@

.PHONY: cia
cia: diva3ds.cia
# Optional: build a CIA for the HOME Menu (needs makerom, bannertool and pycgfx
# with numpy/Pillow installed as described in README.md "CIA").
PYCGFX ?= pycgfx/main.py
BANNER_PYTHON ?= $(PYTHON)
build/actor.cgfx: tools/banner_gltf.py tools/banner_spin.py build/actor.txt
	$(BANNER_PYTHON) tools/banner_gltf.py
	$(BANNER_PYTHON) tools/banner_spin.py $(PYCGFX) build/actor.gltf $@
	test $$(wc -c < $@) -lt 524288
build/extended.smdh: build/icon.png
	bannertool makesmdh -s "Project DIVA extend" -l "Project DIVA extend (3DS)" -p diva3ds -i $< -f "visible,allow3d,recordusage,extendedbanner" -o $@
build/diva.bnr: tools/banner.py build/actor.cgfx | build
	$(BANNER_PYTHON) tools/banner.py
	bannertool makebanner -ci build/actor.cgfx -a build/silent.wav -o $@
diva3ds.cia: build/diva3ds.elf build/extended.smdh build/diva.bnr tools/diva.rsf
	makerom -f cia -ver 55 -target t -exefslogo -rsf tools/diva.rsf -elf $< -icon build/extended.smdh -banner build/diva.bnr -o $@

build/banner_model: tools/banner_model.c $(CORE) $(HEADERS) | build
	$(CC) $(PC) $(filter %.c,$^) -lpng16 -llz4 -lm -o $@
build/actor.txt: build/banner_model
	./build/banner_model "$(AFS)" > $@.tmp && mv $@.tmp $@

# Distribution uses a generated badge and never opens the user's PSP image.
.PHONY: public
public: build/diva3ds.elf build/diva3ds_o3ds.elf tools/diva.rsf
	mkdir -p build/public/cias build/public/3ds/diva3ds
	$(PYTHON) tools/make_icon.py build/public/no-game build/public/icon.png
	$(PYTHON) -c 'from PIL import Image; i=Image.open("build/public/icon.png"); b=Image.new("RGB",(256,128),(17,39,53)); b.paste(i.resize((96,96)),(80,16)); b.save("build/public/banner.png")'
	$(PYTHON) tools/banner.py
	bannertool makebanner -i build/public/banner.png -a build/silent.wav -o build/public/diva.bnr
	bannertool makesmdh -s "diva3ds" -l "diva3ds 1.1.1" -p diva3ds -i build/public/icon.png -f "visible,allow3d,recordusage" -o build/public/icon.smdh
	3dsxtool $< build/public/3ds/diva3ds/diva3ds.3dsx --smdh=build/public/icon.smdh
	3dsxtool build/diva3ds_o3ds.elf build/public/3ds/diva3ds/diva3ds_o3ds.3dsx --smdh=build/public/icon.smdh
	makerom -f cia -ver 55 -target t -exefslogo -rsf tools/diva.rsf -elf $< -icon build/public/icon.smdh -banner build/public/diva.bnr -o build/public/cias/diva3ds.cia
