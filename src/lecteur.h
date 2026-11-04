// lecteur.h — Lecture du morceau et capture des échantillons joués.

#ifndef LECTEUR_H
#define LECTEUR_H

#include "raylib.h"
#include "reglages.h"
#include <stdbool.h>

typedef struct Lecteur
{
    Music music;
    bool  valide;            // vrai si un morceau est chargé
    char  nomFichier[256];
} Lecteur;

// Charge un morceau (.mp3, .wav ou .ogg). Renvoie NULL en cas de succès, sinon
// la raison de l'échec ; dans ce cas l'ancien morceau continue de jouer.
const char *ChargerMusique(Lecteur *lecteur, const char *chemin);
void        DechargerMusique(Lecteur *lecteur);

void MettreAJourLecteur(Lecteur *lecteur);      // à appeler à chaque frame
bool EnLecture(const Lecteur *lecteur);         // un morceau joue (pas en pause)
void BasculerPause(Lecteur *lecteur);
void Avancer(Lecteur *lecteur, float secondes); // négatif pour reculer

// Copie les N_FFT derniers échantillons joués (mono), du plus ancien au plus récent.
void CopierDernierBloc(float bloc[N_FFT]);

#endif
