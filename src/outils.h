// outils.h — Petites fonctions mathématiques utilisées un peu partout.

#ifndef OUTILS_H
#define OUTILS_H

#include "raylib.h"
#include <math.h>

// Coefficient d'un filtre du premier ordre, indépendant du framerate :
// après une durée tau, la valeur a parcouru 63 % du chemin vers la cible.
// Utilisation : valeur += (cible - valeur) * Coefficient(dt, tau);
static inline float Coefficient(float dt, float tau)
{
    return 1.0f - expf(-dt / tau);
}

// Nombre aléatoire entre 0 et 1.
static inline float Aleatoire01(void)
{
    return (float)GetRandomValue(0, 10000) / 10000.0f;
}

// Nombre aléatoire entre -1 et 1.
static inline float AleatoireSigne(void)
{
    return 2.0f * Aleatoire01() - 1.0f;
}

// Chemin d'un fichier du projet (shader, police), cherché à côté de
// l'exécutable : le programme fonctionne quel que soit le dossier de lancement.
static inline const char *CheminRessource(const char *fichier)
{
    return TextFormat("%s%s", GetApplicationDirectory(), fichier);
}

// Couleur Raylib (0–255) → composantes 0–1, pour les shaders.
static inline Vector3 CouleurVersVec3(Color c)
{
    return (Vector3){ c.r / 255.0f, c.g / 255.0f, c.b / 255.0f };
}

#endif
