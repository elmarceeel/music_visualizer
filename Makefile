# Makefile du visualiseur musical 3D (macOS, Linux ou Windows, avec Raylib 5.5)
#
#   make                 compile l'exécutable "visualizer"
#   make run             compile puis lance (MUSIQUE=chemin/vers/morceau.mp3 en option)
#   make clean           supprime les fichiers générés
#
# Raylib est cherché dans /opt/homebrew (macOS, Homebrew), /usr/local (Linux)
# ou /ucrt64 (Windows, MSYS2). Ailleurs : make RAYLIB=/chemin/vers/raylib

EXE = visualizer
SRC = $(wildcard src/*.c) lib/kissfft/kiss_fft.c lib/kissfft/kiss_fftr.c
OBJ = $(patsubst %.c,build/%.o,$(SRC))

CC = cc

ifeq ($(OS),Windows_NT)
    EXE     = visualizer.exe
    RAYLIB ?= /ucrt64
    CC      = gcc
    LIBS    = -lraylib -lopengl32 -lgdi32 -lwinmm
else ifeq ($(shell uname -s),Darwin)
    RAYLIB ?= /opt/homebrew
    LIBS    = -lraylib -framework IOKit -framework Cocoa -framework OpenGL
else
    RAYLIB ?= /usr/local
    LIBS    = -lraylib -lGL -lm -lpthread -ldl -lrt -lX11
endif

CFLAGS  = -std=gnu11 -O2 -Wall -Wextra -MMD -MP -I$(RAYLIB)/include -Ilib/kissfft
LDFLAGS = -L$(RAYLIB)/lib

all: $(EXE)

$(EXE): $(OBJ)
	$(CC) $(OBJ) -o $@ $(LDFLAGS) $(LIBS)

build/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

run: $(EXE)
	./$(EXE) $(MUSIQUE)

clean:
	rm -rf build $(EXE)

-include $(OBJ:.o=.d)

.PHONY: all run clean
