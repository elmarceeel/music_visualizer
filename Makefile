# Makefile du visualiseur musical 3D (macOS, Raylib via Homebrew)
#   make        -> compile l'exécutable "visualizer"
#   make clean  -> supprime les fichiers générés

CC      = cc
CFLAGS  = -std=gnu11 -O2 -Wall -Wextra -I/opt/homebrew/include
LDFLAGS = -L/opt/homebrew/lib -lraylib -lm \
          -framework IOKit -framework Cocoa -framework OpenGL

SRC = main.c kiss_fft.c kiss_fftr.c
OBJ = $(SRC:.c=.o)
EXE = visualizer

all: $(EXE)

$(EXE): $(OBJ)
	$(CC) $(OBJ) -o $(EXE) $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJ) $(EXE)

.PHONY: all clean
