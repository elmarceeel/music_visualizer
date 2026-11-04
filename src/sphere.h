// sphere.h — La sphère déformée par le son.

#ifndef SPHERE_H
#define SPHERE_H

#include "raylib.h"
#include <stdbool.h>

// Ce qui détermine la forme de la sphère à un instant donné.
typedef struct Forme
{
    float rms, basses, mediums, aigus;   // valeurs 0–1 issues de l'analyse
    float amplitude;                     // force des déformations
    float temps;                         // pour la rotation des lobes et la respiration
} Forme;

typedef struct Sphere
{
    Mesh     mesh;
    Material materiau;
} Sphere;

bool CreerSphere(Sphere *sphere);
void MettreAJourSphere(Sphere *sphere, const Forme *forme);
void DessinerSphere(const Sphere *sphere, Shader shader);   // dans BeginMode3D
void LibererSphere(Sphere *sphere);

// Point de la surface déformée dans la direction (theta, phi).
// Écrit aussi la valeur de déformation en ce point dans *deformation.
Vector3 PointDeSurface(float theta, float phi, const Forme *forme, float *deformation);

#endif
