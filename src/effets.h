// effets.h — Tout ce qui brille autour de la sphère : particules, étoiles,
// onde de choc. Ces éléments sont dessinés en mode additif (ils s'ajoutent à
// la lumière de la scène au lieu de la masquer).

#ifndef EFFETS_H
#define EFFETS_H

#include "raylib.h"
#include "sphere.h"
#include <stdbool.h>

typedef struct Particule
{
    Vector3 position;
    Vector3 vitesse;
    float   vie;           // secondes restantes (≤ 0 : morte)
    float   vieInitiale;
    float   taille;
    float   eclat;         // luminosité propre (0.5–1) : toutes les particules ne brillent pas pareil
} Particule;

typedef struct Etoile
{
    Vector3 position;
    float   taille;
    float   phase;         // décalage du scintillement
} Etoile;

typedef struct Effets
{
    Particule *particules;     // N_PARTICULES
    float      accumulateur;   // fraction de particule à émettre reportée à la frame suivante
    Etoile    *etoiles;        // N_ETOILES
    float      ageOnde;        // temps depuis le dernier beat (onde visible si < ONDE_DUREE)
    Texture2D  disque;         // disque doux dessiné pour chaque particule et étoile
} Effets;

bool CreerEffets(Effets *e);
void MettreAJourEffets(Effets *e, const Forme *forme, bool beat, float multiplicateurTaux, float dt);
void DessinerEffets(const Effets *e, Camera3D camera, Color couleur, float temps);   // dans BeginMode3D
void LibererEffets(Effets *e);

#endif
