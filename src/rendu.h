// rendu.h — Caméra, shaders et post-traitement (bloom, composition finale).

#ifndef RENDU_H
#define RENDU_H

#include "effets.h"
#include "mapping.h"
#include "raylib.h"
#include "sphere.h"
#include <stdbool.h>

typedef struct CameraVisu
{
    Camera3D camera;
    float angle;         // rotation horizontale (rad)
    float inclinaison;   // élévation (rad)
    float distance;      // distance au centre (sans le recul de beat)
} CameraVisu;

typedef struct Rendu
{
    Shader surface;                          // éclairage de la sphère
    Shader extraction, flou, composition;    // post-traitement
    bool   postActif;                        // faux si un shader de post-traitement manque
    RenderTexture2D scene, bloomA, bloomB;   // la scène, puis le bloom en demi-résolution
} Rendu;

void InitialiserCamera(CameraVisu *c);
void MettreAJourCamera(CameraVisu *c, float enveloppeBeat, float temps, float dt);

void ChargerRendu(Rendu *r);
void DessinerMonde(Rendu *r, const Sphere *sphere, const Effets *effets, Camera3D camera,
                   const Apparence *ap, float temps);   // entre BeginDrawing et EndDrawing
void LibererRendu(Rendu *r);

#endif
