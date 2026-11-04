// interface.h — Clavier, textes à l'écran et panneau de debug.

#ifndef INTERFACE_H
#define INTERFACE_H

#include "analyse.h"
#include "lecteur.h"
#include "raylib.h"
#include <stdbool.h>

typedef struct Interface
{
    Font  police;
    bool  hud;            // H : infos du morceau et aide
    bool  debug;          // Tab : panneau d'analyse
    bool  modeBrut;       // M : mapping brut, pour comparer
    int   preset;         // index dans PRESETS
    char  message[128];   // message temporaire en bas de l'écran
    float messageTemps;   // temps d'affichage restant
    float inactivite;     // secondes sans souris ni clavier : l'interface s'efface
} Interface;

void ChargerInterface(Interface *ui);
void LibererInterface(Interface *ui);

void AfficherMessage(Interface *ui, const char *texte);
void GererEntrees(Interface *ui, Lecteur *lecteur, float dt);
void DessinerInterface(const Interface *ui, const Lecteur *lecteur, const Analyse *analyse, float temps);

#endif
