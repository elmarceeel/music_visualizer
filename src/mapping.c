// mapping.c — Comment le son devient image.
//
//   RMS (volume)        → taille de la sphère, luminosité, intensité du bloom
//   Basses              → grande onde nord-sud de la sphère
//   Médiums             → lobes qui tournent lentement
//   Aigus               → petits lobes, nombre et vitesse des particules
//   Centroïde (timbre)  → teinte : son sourd = début de la palette, son brillant = fin
//   Beat                → flash, onde de choc, recul de caméra, impulsion des particules

#include "mapping.h"
#include "outils.h"
#include "reglages.h"
#include "raymath.h"

const Preset PRESETS[] = {
    //  nom          teinte  étendue  sat.   ampl.  lignes  bloom  part.  contre-lumière
    { "Nébuleuse",   200.0f, 120.0f,  0.85f, 1.0f,   6.0f,  0.9f,  1.0f, { 0.55f, 0.15f, 1.00f } },
    { "Magma",         0.0f,  50.0f,  1.00f, 1.6f,  14.0f,  0.45f, 0.6f, { 1.00f, 0.30f, 0.00f } },
    { "Aurore",       90.0f,  90.0f,  0.90f, 1.3f,  10.0f,  0.5f,  1.5f, { 1.00f, 0.20f, 0.70f } },
};
const int N_PRESETS = sizeof(PRESETS) / sizeof(PRESETS[0]);

// Ramène une teinte dans [0, 360[.
static float Teinte(float degres)
{
    return fmodf(fmodf(degres, 360.0f) + 360.0f, 360.0f);
}

void FondreVersPreset(Preset *affiche, const Preset *cible, float dt)
{
    float k = Coefficient(dt, TRANSITION_PRESET);

    // La teinte est un angle : on tourne par le chemin le plus court
    // (de 350° à 10°, on passe par 0°, pas par 180°).
    float ecart = Teinte(cible->teinteDepart - affiche->teinteDepart + 180.0f) - 180.0f;
    affiche->teinteDepart = Teinte(affiche->teinteDepart + ecart * k);

    affiche->nom            = cible->nom;
    affiche->etendueTeinte += (cible->etendueTeinte - affiche->etendueTeinte) * k;
    affiche->saturation    += (cible->saturation    - affiche->saturation)    * k;
    affiche->amplitude     += (cible->amplitude     - affiche->amplitude)     * k;
    affiche->densiteLignes += (cible->densiteLignes - affiche->densiteLignes) * k;
    affiche->bloom         += (cible->bloom         - affiche->bloom)         * k;
    affiche->particules    += (cible->particules    - affiche->particules)    * k;
    affiche->couleurContre  = Vector3Lerp(affiche->couleurContre, cible->couleurContre, k);
}

Apparence CalculerApparence(const Preset *p, const Analyse *a)
{
    float rms  = a->lisse[PARAM_RMS];
    float beat = a->enveloppeBeat;

    // Teinte : le centroïde parcourt la plage du preset. Luminosité (V) : suit le RMS.
    float teinte     = p->teinteDepart + a->lisse[PARAM_CENTROIDE] * p->etendueTeinte;
    float luminosite = LUMINOSITE_MIN + (LUMINOSITE_MAX - LUMINOSITE_MIN) * rms;

    Apparence ap;
    ap.couleurBase       = ColorFromHSV(Teinte(teinte), p->saturation, luminosite);
    ap.couleurParticules = ColorFromHSV(Teinte(teinte + 25.0f), p->saturation * 0.6f, 1.0f);
    ap.couleurContre     = p->couleurContre;
    ap.couleurFond       = Vector3Scale(CouleurVersVec3(ap.couleurBase), LUEUR_FOND * (0.6f + 0.4f * rms + 0.5f * beat));
    ap.densiteLignes     = p->densiteLignes;
    ap.flash             = beat * FLASH_FORCE;
    ap.bloom             = Clamp(p->bloom * (0.5f + 0.5f * rms) + 0.3f * beat, 0.0f, 1.0f);
    ap.tauxParticules    = p->particules;
    return ap;
}

Forme CalculerForme(const Preset *p, const Analyse *a, float temps)
{
    return (Forme){
        .rms       = a->lisse[PARAM_RMS],
        .basses    = a->lisse[PARAM_BASSES],
        .mediums   = a->lisse[PARAM_MEDIUMS],
        .aigus     = a->lisse[PARAM_AIGUS],
        .amplitude = AMPLITUDE * p->amplitude,
        .temps     = temps,
    };
}
