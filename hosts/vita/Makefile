VITASDK?=/opt/vitasdk
PREFIX=$(VITASDK)/bin/arm-vita-eabi
CC=$(PREFIX)-gcc
OPT?=-O2

# One source tree, two build systems: CMake for linux/win32/android, this
# makefile for vitasdk (which has no reliable CMake toolchain file). Same core,
# same debug library, same mod layer.
CFLAGS=$(OPT) -mcpu=cortex-a9 -mfpu=neon -mtune=cortex-a9 -fno-strict-aliasing -fwrapv \
       -ffunction-sections -Icore -Igen -Ihosts/vita -Idebug -Imod -w

# core/host_vita.c is the pre-unified copy; the Vita host lives in hosts/vita.
# Both were being compiled, which broke the link with 'multiple definition of host_fatal'.
CORE_SRC=$(filter-out core/host_linux.c core/host_android.c core/host_vita.c core/synth_null.c core/stub_gen.c,$(wildcard core/*.c))
DBG_SRC=$(wildcard debug/*.c)
MOD_SRC=$(wildcard mod/*.c)
RT=$(CORE_SRC) gen/stubs.c hosts/vita/host_vita.c $(DBG_SRC) $(MOD_SRC)

SYSROOT=hosts/vita/sce_sys_root
LIBS=-L$(VITASDK)/arm-vita-eabi/lib -lSceDisplay_stub -lSceCtrl_stub -lSceAudio_stub -lScePower_stub \
     -lSceAppUtil_stub -lSceAppMgr_stub -lSceSysmodule_stub -lSceCommonDialog_stub \
     -lSceGxm_stub -lSceNetCtl_stub -lSceNet_stub -lScePspnetAdhoc_stub \
     -lSceLibKernel_stub -lSceKernelThreadMgr_stub -lm

TITLE_ID=DMST00001
OUT=vbuild
SF2?=

GAME_FILES = ds1/Game.glb ds1/Game2.glb ds1/ds.exe sm1/GAME2.glb sm1/Game.glb sm1/Game3.glb \
             sm1/demon1.ifr sm1/ds.exe sm1/game1.glb sm1/player1.bmp sm1/player2.bmp
GAME_ASSETS = $(foreach g,$(GAME_FILES),-a games/$(g)=games/$(g))

all: $(OUT)/DemonStar.vpk

$(OUT)/%_code.a: gen/%_tables.c
	@mkdir -p $(OUT)/obj
	for f in gen/$*_code*.c gen/$*_tables.c; do $(CC) $(CFLAGS) -c $$f -o $(OUT)/obj/$$(basename $$f .c).o & done; wait
	$(PREFIX)-ar rcs $@ $(OUT)/obj/$*_code*.o $(OUT)/obj/$*_tables.o

$(OUT)/demonstar.elf: $(OUT)/ds1_code.a $(OUT)/sm1_code.a $(RT)
	$(CC) $(CFLAGS) $(RT) $(OUT)/ds1_code.a $(OUT)/sm1_code.a -o $@ $(LIBS)

$(OUT)/eboot.bin: $(OUT)/demonstar.elf
	$(VITASDK)/bin/vita-elf-create $< $(OUT)/demonstar.velf
	$(VITASDK)/bin/vita-make-fself -c -s $(OUT)/demonstar.velf $@

$(OUT)/param.sfo:
	@mkdir -p $(OUT)
	$(VITASDK)/bin/vita-mksfoex -s TITLE_ID=$(TITLE_ID) -s APP_VER=01.05 -d ATTRIBUTE2=12 "DemonStar" $@

$(OUT)/DemonStar.vpk: $(OUT)/eboot.bin $(OUT)/param.sfo
	$(VITASDK)/bin/vita-pack-vpk -s $(OUT)/param.sfo -b $(OUT)/eboot.bin \
		-a $(SYSROOT)/sce_sys/icon0.png=sce_sys/icon0.png \
		-a $(SYSROOT)/sce_sys/livearea/contents/bg.png=sce_sys/livearea/contents/bg.png \
		-a $(SYSROOT)/sce_sys/livearea/contents/startup.png=sce_sys/livearea/contents/startup.png \
		-a $(SYSROOT)/sce_sys/livearea/contents/template.xml=sce_sys/livearea/contents/template.xml \
		-a $(SYSROOT)/LICENSES.txt=LICENSES.txt \
		$(GAME_ASSETS) \
		$(if $(SF2),-a $(SF2)=GeneralUser-GS.sf2,) \
		$@

clean:
	rm -rf $(OUT)

.PHONY: all clean
