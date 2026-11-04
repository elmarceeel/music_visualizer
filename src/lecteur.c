// lecteur.c — Lecture du morceau et capture des échantillons joués.

#include "lecteur.h"
#include "raymath.h"
#include <stdio.h>
#include <string.h>

// Tampon circulaire rempli par le thread audio. Le thread principal en prend
// une copie à chaque frame. « volatile » : l'indice est écrit par un autre thread.
static float        tampon[N_FFT];
static volatile int indiceEcriture = 0;

// Appelé par Raylib sur le thread audio à chaque bloc joué. Il ne fait qu'une
// copie : aucune analyse ici, pour ne jamais retarder la lecture.
// Raylib fournit toujours des float stéréo entrelacés (G, D, G, D, ...).
static void ProcesseurAudio(void *donnees, unsigned int nFrames)
{
    const float *echantillons = (const float *)donnees;
    int indice = indiceEcriture;
    for (unsigned int i = 0; i < nFrames; i++)
    {
        tampon[indice] = 0.5f * (echantillons[2 * i] + echantillons[2 * i + 1]);   // mixage mono
        indice = (indice + 1) % N_FFT;
    }
    indiceEcriture = indice;
}

void CopierDernierBloc(float bloc[N_FFT])
{
    int debut = indiceEcriture;   // l'indice d'écriture pointe sur l'échantillon le plus ancien
    for (int i = 0; i < N_FFT; i++) bloc[i] = tampon[(debut + i) % N_FFT];
}

const char *ChargerMusique(Lecteur *lecteur, const char *chemin)
{
    // Sans sortie audio, Raylib ne peut pas créer le flux : on s'arrête ici
    // plutôt que de planter plus loin.
    if (!IsAudioDeviceReady())                         return "Aucune sortie audio";
    if (!FileExists(chemin))                           return "Fichier introuvable";
    if (!IsFileExtension(chemin, ".mp3;.wav;.ogg"))    return "Format non pris en charge";

    // On charge d'abord le nouveau fichier : s'il est corrompu, on garde l'ancien.
    Music nouvelle = LoadMusicStream(chemin);
    if (!IsMusicValid(nouvelle))                       return "Impossible de décoder";

    DechargerMusique(lecteur);
    lecteur->music = nouvelle;
    lecteur->music.looping = true;
    lecteur->valide = true;
    snprintf(lecteur->nomFichier, sizeof(lecteur->nomFichier), "%s", GetFileNameWithoutExt(chemin));

    // Remise à zéro AVANT de rattacher la capture, pour ne pas effacer le
    // tampon pendant que le thread audio y écrit.
    memset(tampon, 0, sizeof(tampon));
    indiceEcriture = 0;
    AttachAudioStreamProcessor(lecteur->music.stream, ProcesseurAudio);
    PlayMusicStream(lecteur->music);
    return NULL;
}

void DechargerMusique(Lecteur *lecteur)
{
    if (!lecteur->valide) return;
    DetachAudioStreamProcessor(lecteur->music.stream, ProcesseurAudio);
    UnloadMusicStream(lecteur->music);
    lecteur->valide = false;
}

void MettreAJourLecteur(Lecteur *lecteur)
{
    if (lecteur->valide) UpdateMusicStream(lecteur->music);
}

bool EnLecture(const Lecteur *lecteur)
{
    return lecteur->valide && IsMusicStreamPlaying(lecteur->music);
}

void BasculerPause(Lecteur *lecteur)
{
    if (!lecteur->valide) return;
    if (IsMusicStreamPlaying(lecteur->music)) PauseMusicStream(lecteur->music);
    else ResumeMusicStream(lecteur->music);
}

void Avancer(Lecteur *lecteur, float secondes)
{
    if (!lecteur->valide) return;
    float duree = GetMusicTimeLength(lecteur->music);
    float position = GetMusicTimePlayed(lecteur->music) + secondes;
    SeekMusicStream(lecteur->music, (duree > 0.5f) ? Clamp(position, 0.0f, duree - 0.5f) : 0.0f);
}
