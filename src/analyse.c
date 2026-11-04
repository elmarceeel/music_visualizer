// analyse.c — Ce que l'on « entend » : FFT, bandes, paramètres, lissage, beat.
//
// Chaque frame : on récupère les N_FFT derniers échantillons joués, on calcule
// leur spectre, on en tire quelques nombres (volume, basses, aigus, couleur du
// son, beat), puis on les normalise et on les lisse pour que le visuel reste
// fluide quel que soit le morceau.

#include "analyse.h"
#include "lecteur.h"
#include "outils.h"
#include "raymath.h"
#include <string.h>

const char *const NOMS_PARAMS[N_PARAMS] = { "RMS", "Basses", "Aigus", "Centroïde", "Beat", "Médiums" };


// OUTILS

// Lissage asymétrique : montée rapide (ATTACK), descente lente (RELEASE).
// Un coup de kick apparaît instantanément et retombe avec inertie.
static void Lisser(float *valeur, float cible, float dt)
{
    float tau = (cible > *valeur) ? ATTACK : RELEASE;
    *valeur += (cible - *valeur) * Coefficient(dt, tau);
}

// Convertit une fréquence en indice de bin, borné entre 1 et N_FFT/2.
static int BinDeFrequence(const Analyse *a, float freq)
{
    int bin = (int)(freq * (float)N_FFT / (float)a->sampleRate);
    if (bin < 1) bin = 1;                  // le bin 0 est la composante continue : on l'ignore
    if (bin > N_FFT / 2) bin = N_FFT / 2;
    return bin;
}

// Moyenne d'un tableau de magnitudes entre deux bins (fin exclu).
// Avec carre = vrai, c'est la moyenne des carrés (une énergie).
static float Moyenne(const float *valeurs, int debut, int fin, bool carre)
{
    if (fin <= debut) fin = debut + 1;
    float somme = 0.0f;
    for (int k = debut; k < fin; k++) somme += carre ? valeurs[k] * valeurs[k] : valeurs[k];
    return somme / (float)(fin - debut);
}


// INITIALISATION

// Découpe les bins en N_BANDES bandes à largeur géométriquement croissante,
// de 20 Hz à sampleRate/2. Les bins sont linéaires en fréquence : avec un
// découpage linéaire, 90 % des bandes seraient au-dessus de 2 kHz, là où il se
// passe peu de choses, et le spectre semblerait mort. L'oreille entend par
// octaves : on découpe donc en échelle log.
static void CalculerBandes(Analyse *a)
{
    float fMin = 20.0f;
    float fMax = (float)a->sampleRate * 0.5f;
    for (int b = 0; b < N_BANDES; b++)
    {
        a->bandeDebut[b] = BinDeFrequence(a, fMin * powf(fMax / fMin, (float)b / N_BANDES));
        a->bandeFin[b]   = BinDeFrequence(a, fMin * powf(fMax / fMin, (float)(b + 1) / N_BANDES));
        if (a->bandeFin[b] <= a->bandeDebut[b]) a->bandeFin[b] = a->bandeDebut[b] + 1;   // au moins un bin
    }
}

bool InitialiserAnalyse(Analyse *a)
{
    memset(a, 0, sizeof(*a));
    a->cfg = kiss_fftr_alloc(N_FFT, 0, NULL, NULL);
    if (a->cfg == NULL)
    {
        TraceLog(LOG_ERROR, "Allocation kissfft impossible");
        return false;
    }

    // Fenêtre de Hann. La FFT suppose que le bloc de N_FFT échantillons se
    // répète à l'infini ; sans fenêtre, la discontinuité entre la fin et le
    // début du bloc crée de la « fuite spectrale » : de l'énergie apparaît à
    // des fréquences qui n'existent pas dans le signal. La fenêtre ramène les
    // bords à zéro en douceur et supprime cette discontinuité.
    for (int i = 0; i < N_FFT; i++)
    {
        a->fenetre[i] = 0.5f * (1.0f - cosf(2.0f * PI * (float)i / (float)(N_FFT - 1)));
    }

    ReinitialiserAnalyse(a, 44100);   // valeur provisoire, remplacée au chargement d'un morceau
    return true;
}

void ReinitialiserAnalyse(Analyse *a, int sampleRate)
{
    a->sampleRate = (sampleRate > 0) ? sampleRate : 44100;
    CalculerBandes(a);

    memset(a->bandes, 0, sizeof(a->bandes));
    memset(a->brut, 0, sizeof(a->brut));
    memset(a->lisse, 0, sizeof(a->lisse));
    memset(a->pic, 0, sizeof(a->pic));
    a->brut[PARAM_CENTROIDE] = CENTROIDE_MIN;
    a->energieBasses   = 0.0f;
    a->moyenneBasses   = 0.0f;
    a->tempsDepuisBeat = 10.0f;
    a->enveloppeBeat   = 0.0f;
    a->beat            = false;
}

void LibererAnalyse(Analyse *a)
{
    kiss_fftr_free(a->cfg);   // free(NULL) ne fait rien
    a->cfg = NULL;
}


// MESURES

// Applique la fenêtre, calcule la FFT et les magnitudes.
// En mode brut : pas de fenêtre, pas d'échelle log.
static void CalculerSpectre(Analyse *a, bool modeBrut)
{
    for (int i = 0; i < N_FFT; i++)
    {
        a->entree[i] = modeBrut ? a->bloc[i] : a->bloc[i] * a->fenetre[i];
    }

    kiss_fftr(a->cfg, a->entree, a->sortie);

    // Normalisation : une sinusoïde d'amplitude 1 donne un pic de N/2 sans
    // fenêtre, et de N/4 avec la fenêtre de Hann (qui « pèse » moitié moins).
    float normalisation = modeBrut ? (2.0f / N_FFT) : (4.0f / N_FFT);

    for (int k = 0; k <= N_FFT / 2; k++)
    {
        float re = a->sortie[k].r;
        float im = a->sortie[k].i;
        a->magnitude[k] = sqrtf(re * re + im * im) * normalisation;

        // Échelle log : l'oreille perçoit l'intensité en log. Sans cela, les
        // quelques pics forts écrasent tout le reste du spectre.
        a->spectre[k] = modeBrut ? a->magnitude[k] : log10f(1.0f + LOG_GAIN * a->magnitude[k]);
    }
}

// Centroïde spectral : fréquence « centre de gravité » du spectre, en Hz.
// Grave et sourd → centroïde bas ; brillant et aigu → centroïde haut.
// Renvoie -1 si le spectre est vide (silence) pour éviter une division par zéro.
static float CalculerCentroide(const Analyse *a)
{
    float freqParBin = (float)a->sampleRate / N_FFT;
    float sommePonderee = 0.0f;
    float sommeMagnitudes = 0.0f;
    for (int k = 1; k <= N_FFT / 2; k++)
    {
        sommePonderee   += (float)k * freqParBin * a->magnitude[k];
        sommeMagnitudes += a->magnitude[k];
    }
    if (sommeMagnitudes < 1e-9f) return -1.0f;
    return sommePonderee / sommeMagnitudes;
}

// Remplit a->brut à partir du son actuel (ou de zéros si rien ne joue).
static void Mesurer(Analyse *a, bool modeBrut, bool audioActif)
{
    if (!audioActif)
    {
        a->brut[PARAM_RMS] = a->brut[PARAM_BASSES] = a->brut[PARAM_MEDIUMS] = a->brut[PARAM_AIGUS] = 0.0f;
        a->energieBasses = 0.0f;
        memset(a->bandes, 0, sizeof(a->bandes));
        return;
    }

    CopierDernierBloc(a->bloc);
    CalculerSpectre(a, modeBrut);

    int b20  = BinDeFrequence(a, 20.0f);
    int b250 = BinDeFrequence(a, 250.0f);
    int b4k  = BinDeFrequence(a, 4000.0f);

    a->brut[PARAM_RMS]     = sqrtf(Moyenne(a->bloc, 0, N_FFT, true));   // volume global
    a->brut[PARAM_BASSES]  = Moyenne(a->spectre, b20, b250, false);
    a->brut[PARAM_MEDIUMS] = Moyenne(a->spectre, b250, b4k, false);
    a->brut[PARAM_AIGUS]   = Moyenne(a->spectre, b4k, N_FFT / 2, false);

    // Pour le beat, on prend l'énergie linéaire et non l'échelle log : un kick
    // doit ressortir nettement au-dessus de la moyenne, ce que le log aplatirait.
    a->energieBasses = Moyenne(a->magnitude, b20, b250, true);

    float centroide = CalculerCentroide(a);
    if (centroide >= 0.0f) a->brut[PARAM_CENTROIDE] = centroide;   // silence : on garde l'ancien

    for (int b = 0; b < N_BANDES; b++) a->bandes[b] = Moyenne(a->spectre, a->bandeDebut[b], a->bandeFin[b], false);
}

// Beat : énergie des basses comparée à sa moyenne glissante.
// Le délai minimal est indispensable : un kick dure plusieurs frames au
// dessus du seuil ; sans délai on détecterait plusieurs beats pour un seul
// coup et le flash bégaierait.
static void DetecterBeat(Analyse *a, float dt)
{
    a->beat = false;
    a->tempsDepuisBeat += dt;
    a->moyenneBasses += (a->energieBasses - a->moyenneBasses) * Coefficient(dt, BEAT_MOYENNE_TAU);

    float ratio = (a->moyenneBasses > 1e-12f) ? a->energieBasses / a->moyenneBasses : 0.0f;
    if (a->energieBasses > BEAT_ENERGIE_MIN && ratio > BEAT_SEUIL && a->tempsDepuisBeat > BEAT_DELAI_MIN)
    {
        a->beat = true;
        a->tempsDepuisBeat = 0.0f;
        a->enveloppeBeat = 1.0f;
    }
    else
    {
        a->enveloppeBeat *= expf(-dt / BEAT_ENVELOPPE_TAU);
    }
    a->brut[PARAM_BEAT]  = ratio;
    a->lisse[PARAM_BEAT] = a->enveloppeBeat;   // c'est l'enveloppe que le visuel utilise
}

// Auto-gain puis lissage d'un paramètre d'énergie. L'auto-gain divise la
// valeur par son maximum glissant : un morceau calme et un morceau fort
// remplissent tous deux la plage 0–1.
static void NormaliserEtLisser(Analyse *a, Parametre p, float dt, bool modeBrut)
{
    if (modeBrut)
    {
        // Mode comparaison : ni auto-gain, ni lissage, juste un gain fixe.
        a->lisse[p] = Clamp(a->brut[p] * GAIN_BRUT, 0.0f, 1.0f);
        return;
    }

    a->pic[p] = fmaxf(a->pic[p] * expf(-AUTOGAIN_DECAY * dt), a->brut[p]);
    float cible = Clamp(a->brut[p] / fmaxf(a->pic[p], AUTOGAIN_PLANCHER), 0.0f, 1.0f);
    Lisser(&a->lisse[p], cible, dt);
}

void MettreAJourAnalyse(Analyse *a, float dt, bool modeBrut, bool audioActif)
{
    Mesurer(a, modeBrut, audioActif);
    DetecterBeat(a, dt);

    NormaliserEtLisser(a, PARAM_RMS, dt, modeBrut);
    NormaliserEtLisser(a, PARAM_BASSES, dt, modeBrut);
    NormaliserEtLisser(a, PARAM_MEDIUMS, dt, modeBrut);
    NormaliserEtLisser(a, PARAM_AIGUS, dt, modeBrut);

    // Centroïde : c'est déjà une fréquence absolue, pas d'auto-gain.
    float cible = Clamp((a->brut[PARAM_CENTROIDE] - CENTROIDE_MIN) / (CENTROIDE_MAX - CENTROIDE_MIN), 0.0f, 1.0f);
    if (modeBrut) a->lisse[PARAM_CENTROIDE] = cible;
    else Lisser(&a->lisse[PARAM_CENTROIDE], cible, dt);
}
