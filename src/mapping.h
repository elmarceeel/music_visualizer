// mapping.h — Comment le son devient image : presets et traduction des
// paramètres audio en couleurs, formes et intensités.

#ifndef MAPPING_H
#define MAPPING_H

#include "analyse.h"
#include "raylib.h"
#include "sphere.h"

// Un preset = une identité visuelle complète.
typedef struct Preset
{
    const char *nom;
    float   teinteDepart;    // teinte (degrés) quand le centroïde est bas
    float   etendueTeinte;   // degrés ajoutés quand le centroïde est haut
    float   saturation;      // 0–1
    float   amplitude;       // multiplicateur des déformations
    float   densiteLignes;   // lignes de niveau par unité de déformation
    float   bloom;           // intensité du bloom (0–1)
    float   particules;      // multiplicateur du taux d'émission
    Vector3 couleurContre;   // couleur de la contre-lumière (RGB 0–1)
} Preset;

extern const Preset PRESETS[];
extern const int    N_PRESETS;

// Tout ce que le rendu doit savoir pour dessiner la frame.
typedef struct Apparence
{
    Color   couleurBase;        // couleur de la sphère
    Color   couleurParticules;
    Vector3 couleurContre;      // contre-lumière de la sphère
    Vector3 couleurFond;        // halo derrière la sphère
    float   densiteLignes;
    float   flash;              // blanc ajouté sur un beat
    float   bloom;              // intensité du halo lumineux
    float   tauxParticules;     // multiplicateur du taux d'émission
} Apparence;

// Fait glisser doucement le preset affiché vers le preset choisi : changer de
// preset donne un fondu au lieu d'une coupure.
void FondreVersPreset(Preset *affiche, const Preset *cible, float dt);

Apparence CalculerApparence(const Preset *preset, const Analyse *analyse);
Forme     CalculerForme(const Preset *preset, const Analyse *analyse, float temps);

#endif
