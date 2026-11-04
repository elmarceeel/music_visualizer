// analyse.h — Ce que l'on « entend » : spectre, énergie par bande, beat.

#ifndef ANALYSE_H
#define ANALYSE_H

#include "kiss_fftr.h"
#include "reglages.h"
#include <stdbool.h>

// Les paramètres extraits du son. Les cinq premiers sont affichés dans le
// panneau de debug ; les médiums ne servent qu'à la géométrie.
typedef enum Parametre
{
    PARAM_RMS = 0, PARAM_BASSES, PARAM_AIGUS, PARAM_CENTROIDE, PARAM_BEAT, PARAM_MEDIUMS, N_PARAMS
} Parametre;

extern const char *const NOMS_PARAMS[N_PARAMS];

typedef struct Analyse
{
    kiss_fftr_cfg cfg;                  // configuration kissfft (allouée une fois)
    int   sampleRate;                   // fréquence d'échantillonnage du morceau
    float fenetre[N_FFT];               // fenêtre de Hann précalculée
    float bloc[N_FFT];                  // derniers échantillons joués, dans l'ordre chronologique
    float entree[N_FFT];                // signal fenêtré envoyé à la FFT
    kiss_fft_cpx sortie[N_FFT / 2 + 1]; // résultat complexe de la FFT
    float magnitude[N_FFT / 2 + 1];     // magnitudes linéaires (≈1.0 pour une sinusoïde pleine échelle)
    float spectre[N_FFT / 2 + 1];       // magnitudes en échelle log (ou linéaires en mode brut)

    int   bandeDebut[N_BANDES];         // premier bin de chaque bande
    int   bandeFin[N_BANDES];           // dernier bin (exclu) de chaque bande
    float bandes[N_BANDES];             // valeur de chaque bande (pour le spectre affiché)

    float brut[N_PARAMS];               // valeur mesurée
    float lisse[N_PARAMS];              // après auto-gain et lissage : ce que le visuel utilise (0–1)
    float pic[N_PARAMS];                // maximum glissant pour l'auto-gain

    float energieBasses;                // énergie linéaire des basses (pour le beat)
    float moyenneBasses;                // moyenne glissante de cette énergie
    float tempsDepuisBeat;              // secondes écoulées depuis le dernier beat
    float enveloppeBeat;                // 1.0 au beat, puis décroissance exponentielle
    bool  beat;                         // vrai pendant une seule frame
} Analyse;

bool InitialiserAnalyse(Analyse *a);
void ReinitialiserAnalyse(Analyse *a, int sampleRate);   // à chaque nouveau morceau
void LibererAnalyse(Analyse *a);

// Une mise à jour complète, à chaque frame. audioActif = faux quand la
// musique est en pause ou absente : tout retombe doucement à zéro.
void MettreAJourAnalyse(Analyse *a, float dt, bool modeBrut, bool audioActif);

#endif
