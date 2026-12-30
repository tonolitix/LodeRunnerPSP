TARGET=LodeRunnerPSP
OBJS=src/main.o src/game.o src/render.o src/audio.o src/levels.o
CFLAGS=-O2 -G0 -Wall
BUILD_PRX=1
LIBS=-lpspgu -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lm
EXTRA_TARGETS=EBOOT.PBP
PSP_EBOOT_TITLE=Lode Runner
PSPSDK=$(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
