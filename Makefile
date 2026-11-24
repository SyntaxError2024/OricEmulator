# ==============================================================================
# Makefile pour Oric Atmos Emulator (Win32 / Direct3D 11)
# Supporte à la fois :
#   - Windows (avec MinGW64 / mingw32-make ou make)
#   - Linux   (cross-compilation avec mingw-w64 : x86_64-w64-mingw32-gcc)
# ==============================================================================

TARGET      := Oric.exe
TEST_TARGET := oric_test.exe
OBJDIR      := obj

CFLAGS      := -O2 -UUNICODE -U_UNICODE
LDFLAGS     := -mwindows -s
LDLIBS      := -lgdi32 -lwinmm -lshell32 -luser32
TEST_LDLIBS := -lwinmm -lgdi32 -lm

# Détection de l'OS (Windows vs Linux / Unix)
ifeq ($(OS),Windows_NT)
    # --- Configuration Windows native ---
    ifeq ($(origin CC),default)
        CC := gcc
    endif
    CC      ?= gcc
    WINDRES ?= windres

    ifeq ($(findstring sh,$(SHELL)),sh)
        # Shell POSIX sous Windows (ex: Git Bash, MSYS2)
        MKDIR_OBJ := mkdir -p $(OBJDIR)
        RM_OBJ    := rm -rf $(OBJDIR)
        RM_FILE   := rm -f
        KILL_EXE  := -taskkill /f /im $(TARGET) 2>/dev/null || true
    else
        # CMD.EXE standard Windows
        MKDIR_OBJ := -@if not exist "$(OBJDIR)" mkdir "$(OBJDIR)"
        RM_OBJ    := -@if exist "$(OBJDIR)" rmdir /S /Q "$(OBJDIR)"
        RM_FILE   := -@if exist
        KILL_EXE  := -taskkill /f /im $(TARGET) >NUL 2>&1
    endif
    TEST_RUNNER := $(TEST_TARGET)
else
    # --- Configuration Linux / Unix (cross-compilation MinGW64) ---
    CROSS_GCC := $(shell which x86_64-w64-mingw32-gcc 2>/dev/null)
    ifneq ($(CROSS_GCC),)
        ifeq ($(origin CC),default)
            CC := x86_64-w64-mingw32-gcc
        endif
        CC      ?= x86_64-w64-mingw32-gcc
        WINDRES ?= x86_64-w64-mingw32-windres
    else
        ifeq ($(origin CC),default)
            CC := gcc
        endif
        CC      ?= gcc
        WINDRES ?= windres
    endif

    MKDIR_OBJ   := mkdir -p $(OBJDIR)
    RM_OBJ      := rm -rf $(OBJDIR)
    RM_FILE     := rm -f
    KILL_EXE    := @true

    WINE        := $(shell which wine 2>/dev/null)
    ifneq ($(WINE),)
        TEST_RUNNER := wine ./$(TEST_TARGET)
    else
        TEST_RUNNER := @echo "Note: wine non détecté, exécution de $(TEST_TARGET) ignorée."
    endif
endif

ALL_SOURCES := $(wildcard src/*.c)
APP_SOURCES := $(filter-out src/test_main.c src/oric.c, $(ALL_SOURCES))
OBJECTS     := $(patsubst src/%.c,$(OBJDIR)/%.o,$(APP_SOURCES))
RESOBJ      := $(OBJDIR)/res.o

TEST_SOURCES := src/common.c src/bus.c src/cpu.c src/via.c src/ay.c src/keyboard.c \
                src/fdc.c src/tape.c src/ula.c src/audio.c src/snap.c src/browser.c \
                src/render.c src/machine.c src/test_main.c

.PHONY: all clean test

all: $(TARGET)

$(TARGET): $(OBJECTS) $(RESOBJ)
	$(KILL_EXE)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(OBJDIR)/%.o: src/%.c
	$(MKDIR_OBJ)
	$(CC) $(CFLAGS) -c $< -o $@

$(RESOBJ): res/res.rc
	$(MKDIR_OBJ)
	$(WINDRES) $< -O coff -o $@

test: $(TEST_TARGET)
	$(TEST_RUNNER)

$(TEST_TARGET): $(TEST_SOURCES)
	$(CC) $(CFLAGS) -Wall $(TEST_SOURCES) $(TEST_LDLIBS) -o $@

clean:
ifeq ($(OS),Windows_NT)
    ifneq ($(findstring sh,$(SHELL)),sh)
	$(RM_OBJ)
	$(RM_FILE) $(TARGET) $(TEST_TARGET)
    else
	$(RM_OBJ)
	-@if exist "$(TARGET)" del /Q /F "$(TARGET)"
	-@if exist "$(TEST_TARGET)" del /Q /F "$(TEST_TARGET)"
    endif
else
	$(RM_OBJ)
	$(RM_FILE) $(TARGET) $(TEST_TARGET)
endif
