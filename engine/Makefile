# CF6.exe for Windows (7 or later, 64-bit), with mingw-w64: sudo apt install mingw-w64 make
# The program needs the game's Data folder; it finds the one in the folder above.
CC = x86_64-w64-mingw32-gcc
RC = x86_64-w64-mingw32-windres
SRC = src/game.c src/script/natives.c src/script/vm.c src/script/mps.c $(wildcard src/engine/*.c) $(wildcard src/rsc/*.c) \
      src/platform/win32/plat_win.c
PARTS = $(wildcard src/*.h src/*/*.h src/platform/*/*.h src/script/cf6/*.c)
CFLAGS = -std=gnu11 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -D_WIN32_WINNT=0x0601 -D__USE_MINGW_ANSI_STDIO=1
LIBS = -mwindows -static -lgdi32 -luser32 -lwinmm -lole32 -lshell32

build/CF6.exe: $(SRC) $(PARTS) src/platform/win32/cf6.rc src/platform/win32/cf6.manifest Makefile
	mkdir -p build
	$(RC) -I src/platform/win32 src/platform/win32/cf6.rc build/cf6rc.o
	$(CC) $(CFLAGS) -o $@ $(SRC) build/cf6rc.o $(LIBS)
	x86_64-w64-mingw32-strip $@
	rm -f build/cf6rc.o
	ls -l $@
