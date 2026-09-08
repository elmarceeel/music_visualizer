#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "kiss_fftr.h"
#include <ctype.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


// CONSTANTES DE RÉGLAGE

// Fenêtre
#define LARGEUR_INITIALE 1280   // taille de la fenêtre de démarrage
#define HAUTEUR_INITIALE 720

// Analyse audio
#define N_FFT              2048     // taille du bloc analysé : 1024 (réactif) ou 2048 (précis dans les graves)
#define N_BANDES           32       // nombre de bandes du spectre affiché 16–64
#define LOG_GAIN           9.0f     // échelle log : log10(1 + LOG_GAIN·mag). 9 → une sinusoïde pleine échelle donne 1.0
#define CENTROIDE_MIN      500.0f   // le centroïde est normalisé entre ces deux fréquences (Hz) :
#define CENTROIDE_MAX      5000.0f  // la musique vit surtout là, pas sur 20–20000
#define AUTOGAIN_DECAY     0.5f     // décroissance du pic glissant (par seconde). 0.2 = très stable, 2.0 = suit vite
#define AUTOGAIN_PLANCHER  0.003f   // valeur minimale du pic : évite d'amplifier le silence (0.001–0.02)
#define ATTACK             0.05f    // constante de temps de montée (s). Plus petit = plus percutant (0.01–0.1)
#define RELEASE            0.3f     // constante de temps de descente (s). Plus grand = plus d'inertie (0.1–1.0)
#define GAIN_BRUT          4.0f     // gain fixe du mode comparaison (sinon le signal brut est presque invisible)

// Détection de beat
#define BEAT_MOYENNE_TAU   1.0f     // durée de la moyenne glissante de l'énergie des basses (s)
#define BEAT_SEUIL         1.5f     // beat si énergie > moyenne × seuil (1.3 sensible – 2.0 strict)
#define BEAT_DELAI_MIN     0.15f    // délai minimal entre deux beats (s) : évite le bégaiement
#define BEAT_ENVELOPPE_TAU 0.3f     // décroissance de l'enveloppe après un beat (s)
#define BEAT_ENERGIE_MIN   1e-5f    // énergie minimale pour accepter un beat (élimine le silence)

// Géométrie de la sphère
#define SPHERE_RINGS   96       // subdivisions en latitude (32 léger – 128 lourd)
#define SPHERE_SLICES  96       // subdivisions en longitude
#define R_BASE         1.0f     // rayon au repos
#define TAILLE         0.35f    // grossissement max piloté par le RMS (0.1–0.6)
#define AMPLITUDE      0.5f     // force des déformations (0.2 sage – 0.8 violent), multipliée par le preset
#define VITESSE_ROTATION_MOTIF 0.2f   // rotation lente des lobes (rad/s)
#define RESPIRATION    0.03f    // amplitude de la respiration au repos

// Particules
#define N_PARTICULES        10000   // nombre max de particules (1000–30000)
#define PART_TAUX_BASE      400.0f  // émission de base (particules/s)
#define PART_TAUX_AIGUS     4500.0f // émission supplémentaire quand les aigus sont à fond (particules/s)
#define PART_VIE_MIN        0.8f    // durée de vie minimale (s)
#define PART_VIE_MAX        2.0f    // durée de vie maximale (s)
#define PART_VITESSE        0.7f    // vitesse radiale de base
#define PART_VITESSE_AIGUS  1.5f    // vitesse supplémentaire quand les aigus sont à fond
#define PART_BRUIT          1.2f    // agitation aléatoire de la trajectoire
#define PART_FREIN          0.6f    // freinage (fraction de vitesse perdue par seconde)
#define PART_TAILLE         0.06f   // demi-largeur d'une particule
#define PART_IMPULSION_BEAT 1.0f    // poussée radiale ajoutée sur un beat

// Onde de choc
#define ONDE_VITESSE   3.0f     // vitesse d'expansion (unités/s)
#define ONDE_DUREE     0.7f     // durée de vie (s)
#define ONDE_LARGEUR   0.10f    // épaisseur de l'anneau

// Caméra
#define CAM_DISTANCE        5.0f    // distance initiale au centre
#define CAM_VITESSE_ORBITE  0.2f    // rotation automatique (rad/s)
#define CAM_FLOTTEMENT      0.2f    // amplitude du flottement vertical
#define RECUL_CAMERA        0.5f    // recul sur un beat (× enveloppe)

// Rendu
#define BLOOM_ACTIF        1        // 0 pour désactiver le bloom
#define BLOOM_SEUIL        0.6f     // luminance minimale pour briller (0.3 tout brille – 0.8 seuls les points forts)
#define BLOOM_PASSES       3        // nombre d'allers-retours de flou (1–5)
#define BLOOM_ETALEMENT    1.6f     // écartement des échantillons du flou (1.0–3.0)
#define FLASH_FORCE        0.2f     // intensité du flash blanc sur un beat
#define LUMINOSITE_MIN     0.45f    // luminosité (V en HSV) quand le RMS est nul

// Interface
#define SAUT_SECONDES     5.0f      // saut des flèches ← →
#define DUREE_MESSAGE     3.0f      // durée d'affichage d'un message (s)

// Le mesh est indexé sur 16 bits : on vérifie que la résolution reste possible
#if (SPHERE_RINGS + 1) * (SPHERE_SLICES + 1) > 65535
#error "SPHERE_RINGS x SPHERE_SLICES trop grand pour des indices 16 bits"
#endif


// STRUCTURES DE DONNÉES

// Les paramètres du mapping. Les cinq premiers sont ceux exposés ;
// les médiums ne servent qu'à la géométrie.
typedef enum Parametre
{
    PARAM_RMS = 0, PARAM_BASSES, PARAM_AIGUS, PARAM_CENTROIDE, PARAM_BEAT, PARAM_MEDIUMS, N_PARAMS
} Parametre;

static const char *NOMS_PARAMS[N_PARAMS] = { "RMS", "Basses", "Aigus", "Centroïde", "Beat", "Médiums" };

// Tout l'état de l'analyse audio.
typedef struct Analyse
{
    kiss_fftr_cfg cfg;                  // configuration kissfft (allouée une fois)
    int   sampleRate;                   // fréquence d'échantillonnage du morceau
    float fenetre[N_FFT];               // fenêtre de Hann précalculée
    float instantane[N_FFT];            // copie chronologique du tampon audio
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

// La musique en cours de lecture.
typedef struct Lecteur
{
    Music music;
    bool  valide;
    char  nomFichier[256];
} Lecteur;

// Ce qui détermine la forme de la sphère à un instant donné.
typedef struct Forme
{
    float rms, basses, mediums, aigus;   // valeurs 0–1
    float amplitude;                     // AMPLITUDE × preset
    float temps;                         // pour la rotation des lobes et la respiration
} Forme;

typedef struct Sphere
{
    Model modele;
    Mesh *mesh;   // raccourci vers modele.meshes[0]
} Sphere;

typedef struct Particule
{
    Vector3 position;
    Vector3 vitesse;
    float   vie;          // secondes restantes (≤ 0 : morte)
    float   vieInitiale;
    float   taille;
} Particule;

typedef struct Particules
{
    Particule *tableau;
    int        nombre;
    float      accumulateur;   // fraction de particule à émettre reportée à la frame suivante
    Texture2D  texture;        // disque doux dessiné pour chaque particule
} Particules;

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

static const Preset PRESETS[] = {
    { "Nébuleuse", 200.0f, 120.0f, 0.85f, 1.0f,  6.0f, 0.9f, 1.0f, { 0.55f, 0.15f, 1.00f } },
    { "Magma",       0.0f,  50.0f, 1.00f, 1.6f, 14.0f, 0.45f, 0.6f, { 1.00f, 0.30f, 0.00f } },
    { "Aurore",     90.0f,  90.0f, 0.90f, 1.3f, 10.0f, 0.5f, 1.5f, { 1.00f, 0.20f, 0.70f } },
};
#define N_PRESETS ((int)(sizeof(PRESETS) / sizeof(PRESETS[0])))

// Shaders, emplacements des uniforms et render textures.
typedef struct Rendu
{
    Shader surface, extraction, flou;
    bool   bloomActif;
    int locViewPos, locCouleurBase, locCouleurContre, locDensiteLignes, locFlash;   // surface
    int locSeuil;                                                                    // extraction
    int locDirection, locTailleTexel, locEtalement;                                  // flou
    RenderTexture2D scene, bloomA, bloomB;
    int largeur, hauteur;
} Rendu;

typedef struct CameraVisu
{
    Camera3D camera;
    float angle;         // rotation horizontale (rad)
    float inclinaison;   // élévation (rad)
    float distance;      // distance au centre (sans le recul de beat)
} CameraVisu;

typedef struct Onde
{
    float age;
    bool  active;
} Onde;

typedef struct Interface
{
    bool  debug;          // Tab
    bool  hud;            // H
    bool  modeBrut;       // M
    int   preset;         // index dans PRESETS
    char  message[256];   // message temporaire
    float messageTemps;   // temps restant d'affichage
} Interface;

static void ReinitialiserAnalyse(Analyse *a, int sampleRate);


// AUDIO (chargement et capture)

// Tampon circulaire rempli par le thread audio. Le thread principal en prend
// une copie à chaque frame. « volatile » : l'indice est écrit par un autre thread.
static float        g_tamponAudio[N_FFT];
static volatile int g_indiceEcriture = 0;

// Appelé par Raylib sur le thread audio à chaque bloc joué. Il ne fait qu'une
// copie : aucune analyse ici, pour ne jamais retarder la lecture.
// Raylib fournit toujours des float stéréo interleavés (G, D, G, D, ...).
static void ProcesseurAudio(void *donnees, unsigned int nFrames)
{
    const float *echantillons = (const float *)donnees;
    int indice = g_indiceEcriture;
    for (unsigned int i = 0; i < nFrames; i++)
    {
        float gauche = echantillons[2 * i];
        float droite = echantillons[2 * i + 1];
        g_tamponAudio[indice] = 0.5f * (gauche + droite);   // mixage mono
        indice = (indice + 1) % N_FFT;
    }
    g_indiceEcriture = indice;
}

// Vrai si le fichier se termine par .mp3 ou .wav, sans distinction de casse.
static bool ExtensionValide(const char *chemin)
{
    const char *ext = GetFileExtension(chemin);   // ".MP3" par exemple, ou NULL
    if (ext == NULL) return false;

    char minuscule[8] = { 0 };
    for (int i = 0; i < 7 && ext[i] != '\0'; i++)
    {
        minuscule[i] = (char)tolower((unsigned char)ext[i]);
    }
    return (strcmp(minuscule, ".mp3") == 0) || (strcmp(minuscule, ".wav") == 0);
}

// Détache le processeur audio et libère la musique courante.
static void DechargerMusique(Lecteur *lecteur)
{
    if (!lecteur->valide) return;
    DetachAudioStreamProcessor(lecteur->music.stream, ProcesseurAudio);
    UnloadMusicStream(lecteur->music);
    lecteur->valide = false;
    lecteur->nomFichier[0] = '\0';
}

// Charge un nouveau morceau (argument de départ ou glisser-déposer).
// Renvoie faux si le fichier est absent ou invalide : l'ancien morceau continue.
static bool ChargerMusique(Lecteur *lecteur, Analyse *analyse, const char *chemin)
{
    if (chemin == NULL || !FileExists(chemin))
    {
        TraceLog(LOG_WARNING, "Fichier introuvable : %s", chemin ? chemin : "(null)");
        return false;
    }
    if (!ExtensionValide(chemin))
    {
        TraceLog(LOG_WARNING, "Format non pris en charge (seulement .mp3 et .wav) : %s", chemin);
        return false;
    }

    // On charge d'abord le nouveau fichier : s'il est corrompu, on garde l'ancien.
    Music nouvelle = LoadMusicStream(chemin);
    if (!IsMusicValid(nouvelle))
    {
        TraceLog(LOG_WARNING, "Impossible de décoder : %s", chemin);
        return false;
    }

    DechargerMusique(lecteur);

    lecteur->music = nouvelle;
    lecteur->music.looping = true;
    lecteur->valide = true;
    strncpy(lecteur->nomFichier, GetFileName(chemin), sizeof(lecteur->nomFichier) - 1);
    lecteur->nomFichier[sizeof(lecteur->nomFichier) - 1] = '\0';

    // Remise à zéro AVANT de rattacher le processeur, pour ne pas effacer
    // le tampon pendant que le thread audio y écrit.
    memset(g_tamponAudio, 0, sizeof(g_tamponAudio));
    g_indiceEcriture = 0;
    ReinitialiserAnalyse(analyse, (int)lecteur->music.stream.sampleRate);

    AttachAudioStreamProcessor(lecteur->music.stream, ProcesseurAudio);
    PlayMusicStream(lecteur->music);

    TraceLog(LOG_INFO, "Morceau chargé : %s (%d Hz, %.1f s)", lecteur->nomFichier,
             lecteur->music.stream.sampleRate, GetMusicTimeLength(lecteur->music));
    return true;
}


// ANALYSE (FFT, bandes, paramètres, lissage, beat)

// Coefficient d'un filtre du premier ordre, indépendant du framerate :
// après une durée tau, la valeur a parcouru 63 % du chemin vers la cible.
static float Coefficient(float dt, float tau)
{
    return 1.0f - expf(-dt / tau);
}

// Lissage asymétrique : montée rapide (ATTACK), descente lente (RELEASE).
// Un coup de kick apparaît instantanément et retombe avec inertie.
static void Lisser(float *valeur, float cible, float dt)
{
    float tau = (cible > *valeur) ? ATTACK : RELEASE;
    *valeur += (cible - *valeur) * Coefficient(dt, tau);
}

// Allocation unique : configuration kissfft et fenêtre de Hann.
static bool InitialiserAnalyse(Analyse *a)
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

static void LibererAnalyse(Analyse *a)
{
    if (a->cfg != NULL)
    {
        kiss_fftr_free(a->cfg);
        a->cfg = NULL;
    }
}

// Convertit une fréquence en indice de bin, borné entre 1 et N_FFT/2.
static int BinDeFrequence(const Analyse *a, float freq)
{
    int bin = (int)(freq * (float)N_FFT / (float)a->sampleRate);
    if (bin < 1) bin = 1;                  // le bin 0 est la composante continue
    if (bin > N_FFT / 2) bin = N_FFT / 2;
    return bin;
}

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
        float fDebut = fMin * powf(fMax / fMin, (float)b / (float)N_BANDES);
        float fFin   = fMin * powf(fMax / fMin, (float)(b + 1) / (float)N_BANDES);
        a->bandeDebut[b] = BinDeFrequence(a, fDebut);
        a->bandeFin[b]   = BinDeFrequence(a, fFin);
        if (a->bandeFin[b] <= a->bandeDebut[b]) a->bandeFin[b] = a->bandeDebut[b] + 1;   // au moins un bin
    }
}

// Remise à zéro de tout l'état dépendant du morceau.
static void ReinitialiserAnalyse(Analyse *a, int sampleRate)
{
    if (sampleRate <= 0) sampleRate = 44100;
    a->sampleRate = sampleRate;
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

// Copie le tampon circulaire dans l'ordre chronologique, applique la fenêtre,
// calcule la FFT et les magnitudes. En mode brut : pas de fenêtre, pas de log.
static void CalculerSpectre(Analyse *a, bool modeBrut)
{
    // L'indice d'écriture pointe sur l'échantillon le plus ancien.
    int debut = g_indiceEcriture;
    for (int i = 0; i < N_FFT; i++)
    {
        a->instantane[i] = g_tamponAudio[(debut + i) % N_FFT];
        a->entree[i] = modeBrut ? a->instantane[i] : a->instantane[i] * a->fenetre[i];
    }

    kiss_fftr(a->cfg, a->entree, a->sortie);

    // Normalisation : une sinusoïde d'amplitude 1 donne un pic de N/2 sans
    // fenêtre, et de N/4 avec la fenêtre de Hann (qui « pèse » moitié moins).
    float normalisation = modeBrut ? (2.0f / (float)N_FFT) : (4.0f / (float)N_FFT);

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

// Moyenne du spectre entre deux bins (fin exclu).
static float MoyenneSpectre(const Analyse *a, int debut, int fin)
{
    if (fin <= debut) fin = debut + 1;
    float somme = 0.0f;
    for (int k = debut; k < fin; k++) somme += a->spectre[k];
    return somme / (float)(fin - debut);
}

// Énergie linéaire des basses (20–250 Hz), pour le beat. On utilise l'énergie
// linéaire et non l'échelle log : un kick doit ressortir nettement au-dessus
// de la moyenne, ce que le log aplatirait.
static float EnergieBasses(const Analyse *a)
{
    int debut = BinDeFrequence(a, 20.0f);
    int fin   = BinDeFrequence(a, 250.0f);
    if (fin <= debut) fin = debut + 1;
    float somme = 0.0f;
    for (int k = debut; k < fin; k++) somme += a->magnitude[k] * a->magnitude[k];
    return somme / (float)(fin - debut);
}

// Centroïde spectral : fréquence « centre de gravité » du spectre, en Hz.
// Renvoie -1 si le spectre est vide (silence) pour éviter une division par zéro.
static float CalculerCentroide(const Analyse *a)
{
    float freqParBin = (float)a->sampleRate / (float)N_FFT;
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

    a->pic[p] *= expf(-AUTOGAIN_DECAY * dt);
    if (a->brut[p] > a->pic[p]) a->pic[p] = a->brut[p];

    float diviseur = (a->pic[p] > AUTOGAIN_PLANCHER) ? a->pic[p] : AUTOGAIN_PLANCHER;
    float cible = Clamp(a->brut[p] / diviseur, 0.0f, 1.0f);
    Lisser(&a->lisse[p], cible, dt);
}

// Une mise à jour complète de l'analyse, appelée à chaque frame.
// audioActif = faux quand la musique est en pause ou absente : tout retombe à zéro.
static void MettreAJourAnalyse(Analyse *a, float dt, bool modeBrut, bool audioActif)
{
    a->beat = false;
    a->tempsDepuisBeat += dt;

    if (audioActif)
    {
        CalculerSpectre(a, modeBrut);

        float somme = 0.0f;
        for (int i = 0; i < N_FFT; i++) somme += a->instantane[i] * a->instantane[i];
        a->brut[PARAM_RMS] = sqrtf(somme / (float)N_FFT);

        a->brut[PARAM_BASSES]  = MoyenneSpectre(a, BinDeFrequence(a, 20.0f), BinDeFrequence(a, 250.0f));
        a->brut[PARAM_MEDIUMS] = MoyenneSpectre(a, BinDeFrequence(a, 250.0f), BinDeFrequence(a, 4000.0f));
        a->brut[PARAM_AIGUS]   = MoyenneSpectre(a, BinDeFrequence(a, 4000.0f), N_FFT / 2);
        a->energieBasses       = EnergieBasses(a);

        float centroide = CalculerCentroide(a);
        if (centroide >= 0.0f) a->brut[PARAM_CENTROIDE] = centroide;   // silence : on garde l'ancien

        for (int b = 0; b < N_BANDES; b++) a->bandes[b] = MoyenneSpectre(a, a->bandeDebut[b], a->bandeFin[b]);
    }
    else
    {
        a->brut[PARAM_RMS] = a->brut[PARAM_BASSES] = a->brut[PARAM_MEDIUMS] = a->brut[PARAM_AIGUS] = 0.0f;
        a->energieBasses = 0.0f;
        memset(a->bandes, 0, sizeof(a->bandes));
    }

    // Beat : énergie des basses comparée à sa moyenne glissante.
    // Le délai minimal est indispensable : un kick dure plusieurs frames au
    // dessus du seuil ; sans délai on détecterait plusieurs beats pour un seul
    // coup et le flash bégaierait.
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

    // Auto-gain et lissage des paramètres d'énergie
    NormaliserEtLisser(a, PARAM_RMS, dt, modeBrut);
    NormaliserEtLisser(a, PARAM_BASSES, dt, modeBrut);
    NormaliserEtLisser(a, PARAM_MEDIUMS, dt, modeBrut);
    NormaliserEtLisser(a, PARAM_AIGUS, dt, modeBrut);

    // Centroïde : c'est déjà une fréquence absolue, pas d'auto-gain
    float cible = Clamp((a->brut[PARAM_CENTROIDE] - CENTROIDE_MIN) / (CENTROIDE_MAX - CENTROIDE_MIN), 0.0f, 1.0f);
    if (modeBrut) a->lisse[PARAM_CENTROIDE] = cible;
    else Lisser(&a->lisse[PARAM_CENTROIDE], cible, dt);
}


// GÉOMÉTRIE (sphère déformée par superposition d'ondes)

// Vecteur unitaire du centre vers le point (theta, phi) de la sphère.
// theta : 0 au pôle nord, π au pôle sud. phi : 0 à 2π autour de l'axe vertical.
static Vector3 Direction(float theta, float phi)
{
    return (Vector3){ sinf(theta) * cosf(phi), cosf(theta), sinf(theta) * sinf(phi) };
}

// La formule de déformation, unique pour le mesh et les particules.
// Le facteur sin(theta) atténue les termes en phi près des pôles, où phi n'a
// plus de sens (tous les sommets d'un pôle sont au même point). La phase fait
// tourner lentement les lobes au lieu de les laisser figés.
static float Deformation(float theta, float phi, const Forme *f)
{
    float phase = f->temps * VITESSE_ROTATION_MOTIF;
    float att   = sinf(theta);
    return f->basses  * sinf(2.0f * theta)
         + f->mediums * sinf(3.0f * theta) * cosf(2.0f * (phi + phase)) * att
         + f->aigus   * sinf(6.0f * theta) * cosf(4.0f * (phi + phase)) * att;
}

// Rayon final d'un point à partir de sa déformation.
static float Rayon(float deformation, const Forme *f)
{
    float respiration = RESPIRATION * sinf(f->temps);   // toujours présente : la sphère ne semble jamais morte
    float facteur = 1.0f + f->amplitude * deformation + respiration;
    if (facteur < 0.15f) facteur = 0.15f;   // la surface ne traverse jamais le centre
    return R_BASE * (1.0f + TAILLE * f->rms) * facteur;
}

// Indice du sommet (anneau r, tranche s) dans les tableaux du mesh.
static int IndiceSommet(int r, int s)
{
    return r * (SPHERE_SLICES + 1) + s;
}

// Crée le mesh une seule fois (sphère au repos) et l'envoie au GPU en mode dynamique.
static bool CreerSphere(Sphere *sphere)
{
    int nSommets   = (SPHERE_RINGS + 1) * (SPHERE_SLICES + 1);
    int nTriangles = SPHERE_RINGS * SPHERE_SLICES * 2;

    Mesh mesh = { 0 };
    mesh.vertexCount   = nSommets;
    mesh.triangleCount = nTriangles;
    mesh.vertices  = (float *)MemAlloc((unsigned int)(nSommets * 3 * sizeof(float)));
    mesh.normals   = (float *)MemAlloc((unsigned int)(nSommets * 3 * sizeof(float)));
    mesh.texcoords = (float *)MemAlloc((unsigned int)(nSommets * 2 * sizeof(float)));
    mesh.indices   = (unsigned short *)MemAlloc((unsigned int)(nTriangles * 3 * sizeof(unsigned short)));
    if (mesh.vertices == NULL || mesh.normals == NULL || mesh.texcoords == NULL || mesh.indices == NULL)
    {
        TraceLog(LOG_ERROR, "Allocation du mesh impossible");
        MemFree(mesh.vertices);
        MemFree(mesh.normals);
        MemFree(mesh.texcoords);
        MemFree(mesh.indices);
        return false;
    }

    // Sommets. La dernière tranche (phi = 2π) duplique la première pour fermer la sphère.
    for (int r = 0; r <= SPHERE_RINGS; r++)
    {
        for (int s = 0; s <= SPHERE_SLICES; s++)
        {
            float theta = PI * (float)r / (float)SPHERE_RINGS;
            float phi   = 2.0f * PI * (float)s / (float)SPHERE_SLICES;
            Vector3 d = Direction(theta, phi);
            int i = IndiceSommet(r, s);
            mesh.vertices[3 * i] = d.x * R_BASE; mesh.vertices[3 * i + 1] = d.y * R_BASE; mesh.vertices[3 * i + 2] = d.z * R_BASE;
            mesh.normals[3 * i]  = d.x;          mesh.normals[3 * i + 1]  = d.y;          mesh.normals[3 * i + 2]  = d.z;
            mesh.texcoords[2 * i] = 0.0f;        mesh.texcoords[2 * i + 1] = 0.5f;
        }
    }

    // Triangles : chaque case (r, s) de la grille donne deux triangles, dans
    // le sens anti-horaire vu de l'extérieur (sinon Raylib, qui élimine les
    // faces arrière, ne dessinerait que l'intérieur).
    int n = 0;
    for (int r = 0; r < SPHERE_RINGS; r++)
    {
        for (int s = 0; s < SPHERE_SLICES; s++)
        {
            unsigned short a = (unsigned short)IndiceSommet(r, s);
            unsigned short b = (unsigned short)IndiceSommet(r + 1, s);
            unsigned short c = (unsigned short)IndiceSommet(r + 1, s + 1);
            unsigned short d = (unsigned short)IndiceSommet(r, s + 1);
            mesh.indices[n++] = a; mesh.indices[n++] = c; mesh.indices[n++] = b;
            mesh.indices[n++] = a; mesh.indices[n++] = d; mesh.indices[n++] = c;
        }
    }

    UploadMesh(&mesh, true);                  // true = dynamique : mis à jour chaque frame
    sphere->modele = LoadModelFromMesh(mesh);  // le modèle prend possession du mesh
    if (!IsModelValid(sphere->modele))
    {
        TraceLog(LOG_ERROR, "Modèle de la sphère invalide");
        UnloadModel(sphere->modele);
        return false;
    }
    sphere->mesh = &sphere->modele.meshes[0];
    return true;
}

// Recalcule les normales à partir des positions déformées. Sans cela, la
// surface serait bosselée mais éclairée comme une sphère lisse : le relief
// serait invisible. Méthode : normale de chaque triangle (produit vectoriel),
// sommée sur ses trois sommets, puis normalisée.
static void RecalculerNormales(Mesh *mesh)
{
    float *pos = mesh->vertices;
    float *nor = mesh->normals;
    memset(nor, 0, (size_t)mesh->vertexCount * 3 * sizeof(float));

    for (int t = 0; t < mesh->triangleCount; t++)
    {
        int i0 = mesh->indices[3 * t], i1 = mesh->indices[3 * t + 1], i2 = mesh->indices[3 * t + 2];
        Vector3 p0 = { pos[3 * i0], pos[3 * i0 + 1], pos[3 * i0 + 2] };
        Vector3 p1 = { pos[3 * i1], pos[3 * i1 + 1], pos[3 * i1 + 2] };
        Vector3 p2 = { pos[3 * i2], pos[3 * i2 + 1], pos[3 * i2 + 2] };
        Vector3 n = Vector3CrossProduct(Vector3Subtract(p1, p0), Vector3Subtract(p2, p0));
        nor[3 * i0] += n.x; nor[3 * i0 + 1] += n.y; nor[3 * i0 + 2] += n.z;
        nor[3 * i1] += n.x; nor[3 * i1 + 1] += n.y; nor[3 * i1 + 2] += n.z;
        nor[3 * i2] += n.x; nor[3 * i2 + 1] += n.y; nor[3 * i2 + 2] += n.z;
    }

    // Couture : la première et la dernière tranche sont au même endroit,
    // on leur donne la même normale (sinon une ligne sombre apparaît).
    for (int r = 0; r <= SPHERE_RINGS; r++)
    {
        int i0 = IndiceSommet(r, 0), i1 = IndiceSommet(r, SPHERE_SLICES);
        for (int c = 0; c < 3; c++)
        {
            float somme = nor[3 * i0 + c] + nor[3 * i1 + c];
            nor[3 * i0 + c] = somme;
            nor[3 * i1 + c] = somme;
        }
    }

    for (int i = 0; i < mesh->vertexCount; i++)
    {
        Vector3 n = { nor[3 * i], nor[3 * i + 1], nor[3 * i + 2] };
        float longueur = Vector3Length(n);
        if (longueur < 1e-8f) n = (Vector3){ 0.0f, 1.0f, 0.0f };
        else n = Vector3Scale(n, 1.0f / longueur);
        nor[3 * i] = n.x; nor[3 * i + 1] = n.y; nor[3 * i + 2] = n.z;
    }
}

// Déforme la sphère pour la frame courante et envoie les données au GPU.
static void MettreAJourSphere(Sphere *sphere, const Forme *forme)
{
    Mesh *mesh = sphere->mesh;
    for (int r = 0; r <= SPHERE_RINGS; r++)
    {
        for (int s = 0; s <= SPHERE_SLICES; s++)
        {
            float theta = PI * (float)r / (float)SPHERE_RINGS;
            float phi   = 2.0f * PI * (float)s / (float)SPHERE_SLICES;
            float d = Deformation(theta, phi, forme);
            Vector3 p = Vector3Scale(Direction(theta, phi), Rayon(d, forme));
            int i = IndiceSommet(r, s);
            mesh->vertices[3 * i] = p.x; mesh->vertices[3 * i + 1] = p.y; mesh->vertices[3 * i + 2] = p.z;
            mesh->texcoords[2 * i] = d;   // transmis au shader pour les lignes de niveau
        }
    }
    RecalculerNormales(mesh);

    // Buffers Raylib : 0 = positions, 1 = coordonnées de texture, 2 = normales.
    UpdateMeshBuffer(*mesh, 0, mesh->vertices, mesh->vertexCount * 3 * (int)sizeof(float), 0);
    UpdateMeshBuffer(*mesh, 1, mesh->texcoords, mesh->vertexCount * 2 * (int)sizeof(float), 0);
    UpdateMeshBuffer(*mesh, 2, mesh->normals, mesh->vertexCount * 3 * (int)sizeof(float), 0);
}

static void LibererSphere(Sphere *sphere)
{
    if (sphere->mesh == NULL) return;
    // Le shader de surface appartient au rendu : on remet le shader par défaut
    // dans le matériau, sinon UnloadModel le libérerait une première fois.
    sphere->modele.materials[0].shader.id   = rlGetShaderIdDefault();
    sphere->modele.materials[0].shader.locs = rlGetShaderLocsDefault();
    UnloadModel(sphere->modele);
    sphere->mesh = NULL;
}


// PARTICULES

static float Aleatoire01(void)
{
    return (float)GetRandomValue(0, 10000) / 10000.0f;
}

static float AleatoireSigne(void)
{
    return 2.0f * Aleatoire01() - 1.0f;
}

// Alloue le tableau une seule fois et prépare la texture (disque doux).
static bool CreerParticules(Particules *sp, int nombre)
{
    sp->tableau = (Particule *)MemAlloc((unsigned int)(nombre * sizeof(Particule)));
    if (sp->tableau == NULL)
    {
        TraceLog(LOG_ERROR, "Allocation des particules impossible");
        return false;
    }
    sp->nombre = nombre;
    sp->accumulateur = 0.0f;
    for (int i = 0; i < nombre; i++) sp->tableau[i].vie = 0.0f;   // toutes mortes au départ

    Image img = GenImageGradientRadial(64, 64, 0.0f, WHITE, BLANK);
    sp->texture = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(sp->texture, TEXTURE_FILTER_BILINEAR);
    return true;
}

// Fait naître une particule sur la surface déformée, avec une vitesse radiale
// proportionnelle à la déformation locale et aux aigus.
static void EmettreParticule(Particule *p, const Forme *forme, float aigus)
{
    // Point uniforme sur la sphère : acos(1 - 2u) évite l'accumulation aux pôles.
    float theta = acosf(1.0f - 2.0f * Aleatoire01());
    float phi   = 2.0f * PI * Aleatoire01();

    float d = Deformation(theta, phi, forme);   // même formule que le mesh
    Vector3 dir = Direction(theta, phi);
    p->position = Vector3Scale(dir, Rayon(d, forme));

    float vitesse = PART_VITESSE * (0.3f + fabsf(d)) + PART_VITESSE_AIGUS * aigus;
    p->vitesse = Vector3Scale(dir, vitesse);

    p->vieInitiale = PART_VIE_MIN + (PART_VIE_MAX - PART_VIE_MIN) * Aleatoire01();
    p->vie    = p->vieInitiale;
    p->taille = PART_TAILLE * (0.5f + Aleatoire01());
}

// Déplace les particules et en émet de nouvelles à la place des mortes.
static void MettreAJourParticules(Particules *sp, const Forme *forme, float aigus, bool beat,
                                  float multiplicateurTaux, float dt)
{
    // Budget d'émission de cette frame (le reste fractionnaire est conservé).
    float taux = (PART_TAUX_BASE + PART_TAUX_AIGUS * aigus) * multiplicateurTaux;
    sp->accumulateur += taux * dt;
    int budget = (int)sp->accumulateur;
    if (budget > sp->nombre / 4) budget = sp->nombre / 4;   // pas de rafale géante après un blocage
    sp->accumulateur -= (float)budget;

    float bruit = PART_BRUIT * (0.3f + aigus);   // les aigus agitent les trajectoires

    for (int i = 0; i < sp->nombre; i++)
    {
        Particule *p = &sp->tableau[i];

        if (p->vie <= 0.0f)
        {
            if (budget > 0)
            {
                EmettreParticule(p, forme, aigus);
                budget--;
            }
            continue;
        }

        p->vie -= dt;
        p->vitesse.x += AleatoireSigne() * bruit * dt;   // léger bruit : pas de lignes droites parfaites
        p->vitesse.y += AleatoireSigne() * bruit * dt;
        p->vitesse.z += AleatoireSigne() * bruit * dt;
        p->vitesse = Vector3Scale(p->vitesse, 1.0f - PART_FREIN * dt);
        if (beat)
        {
            Vector3 radial = Vector3Normalize(p->position);
            p->vitesse = Vector3Add(p->vitesse, Vector3Scale(radial, PART_IMPULSION_BEAT));
        }
        p->position = Vector3Add(p->position, Vector3Scale(p->vitesse, dt));
    }
}

// Dessine toutes les particules en un seul lot de quads orientés vers la caméra.
// À appeler dans BeginMode3D, avec le mode de fusion additif déjà activé.
static void DessinerParticules(const Particules *sp, Camera3D camera, Color couleur)
{
    // Base du plan de l'écran, pour orienter les billboards.
    Vector3 avant  = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    Vector3 droite = Vector3Normalize(Vector3CrossProduct(avant, camera.up));
    Vector3 haut   = Vector3CrossProduct(droite, avant);

    rlSetTexture(sp->texture.id);
    rlBegin(RL_QUADS);
    for (int i = 0; i < sp->nombre; i++)
    {
        const Particule *p = &sp->tableau[i];
        if (p->vie <= 0.0f) continue;

        float alpha = p->vie / p->vieInitiale;   // s'estompe en fin de vie
        Vector3 dx = Vector3Scale(droite, p->taille);
        Vector3 dy = Vector3Scale(haut, p->taille);
        Vector3 c = p->position;

        rlColor4f(couleur.r / 255.0f, couleur.g / 255.0f, couleur.b / 255.0f, alpha);
        rlTexCoord2f(0.0f, 0.0f); rlVertex3f(c.x - dx.x - dy.x, c.y - dx.y - dy.y, c.z - dx.z - dy.z);
        rlTexCoord2f(1.0f, 0.0f); rlVertex3f(c.x + dx.x - dy.x, c.y + dx.y - dy.y, c.z + dx.z - dy.z);
        rlTexCoord2f(1.0f, 1.0f); rlVertex3f(c.x + dx.x + dy.x, c.y + dx.y + dy.y, c.z + dx.z + dy.z);
        rlTexCoord2f(0.0f, 1.0f); rlVertex3f(c.x - dx.x + dy.x, c.y - dx.y + dy.y, c.z - dx.z + dy.z);
    }
    rlEnd();
    rlSetTexture(0);
}

static void LibererParticules(Particules *sp)
{
    if (sp->tableau != NULL)
    {
        MemFree(sp->tableau);
        sp->tableau = NULL;
    }
    if (sp->texture.id > 0)
    {
        UnloadTexture(sp->texture);
        sp->texture.id = 0;
    }
}


// RENDU (caméra, onde de choc, shaders, bloom)

static void InitialiserCamera(CameraVisu *c)
{
    c->camera.up         = (Vector3){ 0.0f, 1.0f, 0.0f };
    c->camera.fovy       = 45.0f;
    c->camera.projection = CAMERA_PERSPECTIVE;
    c->angle       = PI / 2.0f;
    c->inclinaison = 0.3f;
    c->distance    = CAM_DISTANCE;
}

// Orbite lente permanente ; la souris s'ajoute par-dessus (glisser avec le
// bouton gauche pour tourner, molette pour zoomer). Sur un beat, recul bref.
static void MettreAJourCamera(CameraVisu *c, float enveloppeBeat, float temps, float dt)
{
    c->angle += CAM_VITESSE_ORBITE * dt;
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT))
    {
        Vector2 delta = GetMouseDelta();
        c->angle += delta.x * 0.005f;
        c->inclinaison = Clamp(c->inclinaison + delta.y * 0.005f, -1.2f, 1.2f);
    }
    c->distance = Clamp(c->distance - GetMouseWheelMove() * 0.3f, 1.8f, 12.0f);

    float distance   = c->distance + enveloppeBeat * RECUL_CAMERA;
    float flottement = CAM_FLOTTEMENT * sinf(temps * 0.7f);
    c->camera.position.x = cosf(c->angle) * cosf(c->inclinaison) * distance;
    c->camera.position.y = sinf(c->inclinaison) * distance + flottement;
    c->camera.position.z = sinf(c->angle) * cosf(c->inclinaison) * distance;
    c->camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
}

// Anneau qui s'étend depuis la sphère à chaque beat, dessiné dans le plan de
// l'écran. À appeler dans BeginMode3D, en mode de fusion additif.
static void DessinerOnde(const Onde *onde, Camera3D camera, Color couleur)
{
    if (!onde->active) return;
    const int nSegments = 48;

    Vector3 avant  = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    Vector3 droite = Vector3Normalize(Vector3CrossProduct(avant, camera.up));
    Vector3 haut   = Vector3CrossProduct(droite, avant);

    float progression = onde->age / ONDE_DUREE;                // 0 → 1
    float rayon = R_BASE * 1.2f + onde->age * ONDE_VITESSE;
    float alpha = (1.0f - progression) * (1.0f - progression);

    rlSetTexture(0);
    rlBegin(RL_QUADS);
    rlColor4f(0.5f + 0.5f * couleur.r / 255.0f, 0.5f + 0.5f * couleur.g / 255.0f, 0.5f + 0.5f * couleur.b / 255.0f, alpha);
    for (int s = 0; s < nSegments; s++)
    {
        float a0 = 2.0f * PI * (float)s / (float)nSegments;
        float a1 = 2.0f * PI * (float)(s + 1) / (float)nSegments;
        Vector3 d0 = Vector3Add(Vector3Scale(droite, cosf(a0)), Vector3Scale(haut, sinf(a0)));
        Vector3 d1 = Vector3Add(Vector3Scale(droite, cosf(a1)), Vector3Scale(haut, sinf(a1)));
        Vector3 p0 = Vector3Scale(d0, rayon), p1 = Vector3Scale(d1, rayon);
        Vector3 p2 = Vector3Scale(d1, rayon + ONDE_LARGEUR), p3 = Vector3Scale(d0, rayon + ONDE_LARGEUR);
        rlTexCoord2f(0.0f, 0.0f); rlVertex3f(p0.x, p0.y, p0.z);
        rlTexCoord2f(1.0f, 0.0f); rlVertex3f(p1.x, p1.y, p1.z);
        rlTexCoord2f(1.0f, 1.0f); rlVertex3f(p2.x, p2.y, p2.z);
        rlTexCoord2f(0.0f, 1.0f); rlVertex3f(p3.x, p3.y, p3.z);
    }
    rlEnd();
}

// LoadShader remplace un shader introuvable ou incompilable par le shader par
// défaut de Raylib : on le détecte en comparant les identifiants.
static bool ShaderCharge(Shader s)
{
    return IsShaderValid(s) && (s.id != rlGetShaderIdDefault());
}

// Charge les trois shaders et récupère les emplacements des uniforms.
// Les noms ci-dessous doivent être identiques à ceux des fichiers GLSL.
static void ChargerShaders(Rendu *r)
{
    r->surface    = LoadShader("shaders/surface.vs", "shaders/surface.fs");
    r->extraction = LoadShader(NULL, "shaders/bloom_extract.fs");
    r->flou       = LoadShader(NULL, "shaders/bloom_blur.fs");
    if (!ShaderCharge(r->surface)) TraceLog(LOG_WARNING, "Shader de surface absent : sphère non éclairée");
    r->bloomActif = BLOOM_ACTIF && ShaderCharge(r->extraction) && ShaderCharge(r->flou);
    if (!r->bloomActif) TraceLog(LOG_WARNING, "Bloom désactivé");

    r->locViewPos       = GetShaderLocation(r->surface, "viewPos");
    r->locCouleurBase   = GetShaderLocation(r->surface, "couleurBase");
    r->locCouleurContre = GetShaderLocation(r->surface, "couleurContre");
    r->locDensiteLignes = GetShaderLocation(r->surface, "densiteLignes");
    r->locFlash         = GetShaderLocation(r->surface, "flash");
    r->locSeuil         = GetShaderLocation(r->extraction, "seuil");
    r->locDirection     = GetShaderLocation(r->flou, "direction");
    r->locTailleTexel   = GetShaderLocation(r->flou, "tailleTexel");
    r->locEtalement     = GetShaderLocation(r->flou, "etalement");
}

static void LibererRenderTextures(Rendu *r)
{
    if (r->scene.id > 0)  UnloadRenderTexture(r->scene);
    if (r->bloomA.id > 0) UnloadRenderTexture(r->bloomA);
    if (r->bloomB.id > 0) UnloadRenderTexture(r->bloomB);
    r->scene.id = r->bloomA.id = r->bloomB.id = 0;
    r->largeur = r->hauteur = 0;
}

// (Re)crée les render textures à la taille de la fenêtre.
// Le bloom est en demi-résolution : quatre fois moins de pixels à flouter.
static void CreerRenderTextures(Rendu *r, int largeur, int hauteur)
{
    LibererRenderTextures(r);
    if (largeur < 8) largeur = 8;
    if (hauteur < 8) hauteur = 8;
    r->largeur = largeur;
    r->hauteur = hauteur;
    r->scene  = LoadRenderTexture(largeur, hauteur);
    r->bloomA = LoadRenderTexture(largeur / 2, hauteur / 2);
    r->bloomB = LoadRenderTexture(largeur / 2, hauteur / 2);

    RenderTexture2D toutes[3] = { r->scene, r->bloomA, r->bloomB };
    for (int i = 0; i < 3; i++)
    {
        if (!IsRenderTextureValid(toutes[i]))
        {
            TraceLog(LOG_ERROR, "Render texture invalide : bloom désactivé");
            LibererRenderTextures(r);
            return;
        }
        SetTextureFilter(toutes[i].texture, TEXTURE_FILTER_BILINEAR);
    }
}

static void LibererRendu(Rendu *r)
{
    LibererRenderTextures(r);
    UnloadShader(r->surface);
    UnloadShader(r->extraction);
    UnloadShader(r->flou);
}

// Dessine une texture sur toute la surface courante (écran ou render texture).
// La hauteur négative retourne l'image : OpenGL stocke les render textures
// à l'envers par rapport aux coordonnées 2D de Raylib.
static void DessinerPleinEcran(Texture2D tex, int largeur, int hauteur, Color teinte)
{
    Rectangle source = { 0.0f, 0.0f, (float)tex.width, -(float)tex.height };
    Rectangle dest   = { 0.0f, 0.0f, (float)largeur, (float)hauteur };
    DrawTexturePro(tex, source, dest, (Vector2){ 0.0f, 0.0f }, 0.0f, teinte);
}

// Envoie au shader de surface les valeurs de la frame.
static void ConfigurerShaderSurface(Rendu *r, const Preset *preset, Color couleurBase, Camera3D camera, float flash)
{
    float base[3]   = { couleurBase.r / 255.0f, couleurBase.g / 255.0f, couleurBase.b / 255.0f };
    float contre[3] = { preset->couleurContre.x, preset->couleurContre.y, preset->couleurContre.z };
    float densite = preset->densiteLignes;
    SetShaderValue(r->surface, r->locViewPos, &camera.position, SHADER_UNIFORM_VEC3);
    SetShaderValue(r->surface, r->locCouleurBase, base, SHADER_UNIFORM_VEC3);
    SetShaderValue(r->surface, r->locCouleurContre, contre, SHADER_UNIFORM_VEC3);
    SetShaderValue(r->surface, r->locDensiteLignes, &densite, SHADER_UNIFORM_FLOAT);
    SetShaderValue(r->surface, r->locFlash, &flash, SHADER_UNIFORM_FLOAT);
}

// La scène 3D : sphère, puis particules et onde en fusion additive (lumineux),
// sans écriture dans le tampon de profondeur (pour qu'elles ne se masquent pas
// entre elles) et sans élimination des faces arrière.
static void DessinerScene3D(const Sphere *sphere, const Particules *particules, const Onde *onde,
                            Camera3D camera, Color couleurParticules)
{
    BeginMode3D(camera);
    DrawModel(sphere->modele, (Vector3){ 0.0f, 0.0f, 0.0f }, 1.0f, WHITE);

    BeginBlendMode(BLEND_ADDITIVE);
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    DessinerParticules(particules, camera, couleurParticules);
    DessinerOnde(onde, camera, couleurParticules);
    rlDrawRenderBatchActive();   // force le dessin avant de restaurer l'état OpenGL
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
    EndBlendMode();
    EndMode3D();
}

// Bloom : extraction des zones lumineuses de la scène, puis flou séparable
// (horizontal puis vertical) en demi-résolution. Résultat dans bloomA.
static void CalculerBloom(Rendu *r)
{
    int w = r->bloomA.texture.width;
    int h = r->bloomA.texture.height;
    float seuil = BLOOM_SEUIL;
    float etalement = BLOOM_ETALEMENT;
    float tailleTexel[2] = { 1.0f / (float)w, 1.0f / (float)h };
    float horizontal[2] = { 1.0f, 0.0f };
    float vertical[2]   = { 0.0f, 1.0f };

    BeginTextureMode(r->bloomA);
    BeginShaderMode(r->extraction);
    SetShaderValue(r->extraction, r->locSeuil, &seuil, SHADER_UNIFORM_FLOAT);
    DessinerPleinEcran(r->scene.texture, w, h, WHITE);
    EndShaderMode();
    EndTextureMode();

    for (int passe = 0; passe < BLOOM_PASSES; passe++)
    {
        BeginTextureMode(r->bloomB);
        BeginShaderMode(r->flou);
        SetShaderValue(r->flou, r->locDirection, horizontal, SHADER_UNIFORM_VEC2);
        SetShaderValue(r->flou, r->locTailleTexel, tailleTexel, SHADER_UNIFORM_VEC2);
        SetShaderValue(r->flou, r->locEtalement, &etalement, SHADER_UNIFORM_FLOAT);
        DessinerPleinEcran(r->bloomA.texture, w, h, WHITE);
        EndShaderMode();
        EndTextureMode();

        BeginTextureMode(r->bloomA);
        BeginShaderMode(r->flou);
        SetShaderValue(r->flou, r->locDirection, vertical, SHADER_UNIFORM_VEC2);
        SetShaderValue(r->flou, r->locTailleTexel, tailleTexel, SHADER_UNIFORM_VEC2);
        SetShaderValue(r->flou, r->locEtalement, &etalement, SHADER_UNIFORM_FLOAT);
        DessinerPleinEcran(r->bloomB.texture, w, h, WHITE);
        EndShaderMode();
        EndTextureMode();
    }
}


// INTERFACE

// Affiche un message temporaire en bas de l'écran.
static void AfficherMessage(Interface *ui, const char *texte)
{
    strncpy(ui->message, texte, sizeof(ui->message) - 1);
    ui->message[sizeof(ui->message) - 1] = '\0';
    ui->messageTemps = DUREE_MESSAGE;
}

static void GererClavier(Interface *ui, Lecteur *lecteur)
{
    if (IsKeyPressed(KEY_SPACE) && lecteur->valide)
    {
        if (IsMusicStreamPlaying(lecteur->music)) PauseMusicStream(lecteur->music);
        else ResumeMusicStream(lecteur->music);
    }

    if ((IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT)) && lecteur->valide)
    {
        float duree = GetMusicTimeLength(lecteur->music);
        float position = GetMusicTimePlayed(lecteur->music);
        position += IsKeyPressed(KEY_RIGHT) ? SAUT_SECONDES : -SAUT_SECONDES;
        position = (duree > 0.5f) ? Clamp(position, 0.0f, duree - 0.5f) : 0.0f;
        SeekMusicStream(lecteur->music, position);
    }

    if (IsKeyPressed(KEY_P))
    {
        ui->preset = (ui->preset + 1) % N_PRESETS;
        AfficherMessage(ui, TextFormat("Preset : %s", PRESETS[ui->preset].nom));
    }
    if (IsKeyPressed(KEY_TAB)) ui->debug = !ui->debug;
    if (IsKeyPressed(KEY_H))   ui->hud = !ui->hud;
    if (IsKeyPressed(KEY_M))
    {
        ui->modeBrut = !ui->modeBrut;
        AfficherMessage(ui, ui->modeBrut ? "Mode comparaison : mapping BRUT" : "Mapping traduit (normal)");
    }
}

// Écran d'attente quand aucun morceau n'est chargé.
static void DessinerEcranAttente(void)
{
    const char *texte = "Glissez un fichier .mp3 ou .wav ici";
    int taille = 28;
    int largeur = MeasureText(texte, taille);
    int x = (GetScreenWidth() - largeur) / 2;
    int y = GetScreenHeight() - 90;
    DrawRectangle(x - 20, y - 12, largeur + 40, taille + 24, Fade(BLACK, 0.5f));
    DrawText(texte, x, y, taille, RAYWHITE);
}

// HUD minimal : nom du fichier, barre de progression, preset, aide.
static void DessinerHUD(const Lecteur *lecteur, const Interface *ui)
{
    int largeurEcran = GetScreenWidth();
    int hauteurEcran = GetScreenHeight();

    if (lecteur->valide)
    {
        float duree = GetMusicTimeLength(lecteur->music);
        float position = GetMusicTimePlayed(lecteur->music);
        float fraction = (duree > 0.0f) ? Clamp(position / duree, 0.0f, 1.0f) : 0.0f;
        int marge = 20;
        int yBarre = hauteurEcran - 22;
        DrawRectangle(marge, yBarre, largeurEcran - 2 * marge, 4, Fade(WHITE, 0.2f));
        DrawRectangle(marge, yBarre, (int)((largeurEcran - 2 * marge) * fraction), 4, Fade(WHITE, 0.85f));
        const char *etat = IsMusicStreamPlaying(lecteur->music) ? "" : "  [PAUSE]";
        DrawText(TextFormat("%s%s", lecteur->nomFichier, etat), marge, yBarre - 26, 18, Fade(WHITE, 0.85f));
        DrawText(TextFormat("%d:%02d / %d:%02d", (int)position / 60, (int)position % 60, (int)duree / 60, (int)duree % 60),
                 largeurEcran - marge - 110, yBarre - 26, 18, Fade(WHITE, 0.85f));
    }

    DrawText(TextFormat("Preset : %s   (P)", PRESETS[ui->preset].nom), 20, 20, 18, Fade(WHITE, 0.7f));
    DrawText("Espace pause   <- -> ±5 s   Tab debug   H hud   M brut   souris : tourner / zoomer",
             20, 44, 14, Fade(WHITE, 0.45f));
}

// Panneau de debug : FPS, les cinq paramètres, le spectre.
static void DessinerDebug(const Analyse *a, const Interface *ui)
{
    int x = 20;
    int y = 80;
    DrawRectangle(x - 10, y - 10, 400, 300, Fade(BLACK, 0.65f));

    DrawText(TextFormat("FPS : %d    Fe : %d Hz    N_FFT : %d", GetFPS(), a->sampleRate, N_FFT), x, y, 16, WHITE);
    y += 28;

    // Barre = valeur lissée (0–1), nombre = valeur mesurée brute.
    Color couleurs[5] = { RAYWHITE, RED, SKYBLUE, VIOLET, GOLD };
    for (int p = 0; p < 5; p++)
    {
        int bx = x + 90, bw = 180;
        DrawText(NOMS_PARAMS[p], x, y, 15, LIGHTGRAY);
        DrawRectangle(bx, y + 1, bw, 12, Fade(WHITE, 0.12f));
        DrawRectangle(bx, y + 1, (int)(bw * Clamp(a->lisse[p], 0.0f, 1.0f)), 12, couleurs[p]);
        if (p == PARAM_CENTROIDE) DrawText(TextFormat("%.0f Hz", a->brut[p]), bx + bw + 10, y, 14, GRAY);
        else if (p == PARAM_BEAT) DrawText(TextFormat("x%.2f", a->brut[p]), bx + bw + 10, y, 14, GRAY);
        else DrawText(TextFormat("%.4f", a->brut[p]), bx + bw + 10, y, 14, GRAY);
        y += 22;
    }
    y += 6;

    // Spectre : une barre par bande, du grave (gauche) à l'aigu (droite).
    int hauteurSpectre = 90;
    int largeurBande = 360 / N_BANDES;
    for (int b = 0; b < N_BANDES; b++)
    {
        float v = Clamp(a->bandes[b] * 2.0f, 0.0f, 1.0f);
        int h = (int)(v * hauteurSpectre);
        Color c = ColorFromHSV(220.0f - 220.0f * (float)b / (float)N_BANDES, 0.8f, 0.4f + 0.6f * v);
        DrawRectangle(x + b * largeurBande, y + hauteurSpectre - h, largeurBande - 1, h, c);
    }
    DrawRectangleLines(x, y, largeurBande * N_BANDES, hauteurSpectre, Fade(WHITE, 0.2f));
    y += hauteurSpectre + 8;
    DrawText(TextFormat("%s   %s", PRESETS[ui->preset].nom, ui->modeBrut ? "BRUT" : "traduit"), x, y, 14, GRAY);
}

// Message temporaire en bas de l'écran.
static void DessinerMessage(Interface *ui, float dt)
{
    if (ui->messageTemps <= 0.0f) return;
    ui->messageTemps -= dt;
    int largeur = MeasureText(ui->message, 18);
    int x = (GetScreenWidth() - largeur) / 2;
    int y = GetScreenHeight() - 70;
    float alpha = Clamp(ui->messageTemps / 0.5f, 0.0f, 1.0f);   // fondu en fin d'affichage
    DrawRectangle(x - 12, y - 6, largeur + 24, 30, Fade(BLACK, 0.6f * alpha));
    DrawText(ui->message, x, y, 18, Fade(RAYWHITE, alpha));
}


// BOUCLE PRINCIPALE

int main(int argc, char **argv)
{
    // Pas de FLAG_WINDOW_HIGHDPI : ainsi GetScreenWidth/Height et la taille des
    // render textures coïncident.
    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(LARGEUR_INITIALE, HAUTEUR_INITIALE, "Visualiseur musical 3D");
    InitAudioDevice();
    if (!IsAudioDeviceReady()) TraceLog(LOG_WARNING, "Périphérique audio indisponible : visuel seul");

    // Création de tout ce qui vit pendant toute l'exécution
    Analyse analyse;
    if (!InitialiserAnalyse(&analyse))
    {
        CloseAudioDevice();
        CloseWindow();
        return 1;
    }

    Rendu rendu = { 0 };
    ChargerShaders(&rendu);
    CreerRenderTextures(&rendu, GetScreenWidth(), GetScreenHeight());

    Sphere sphere = { 0 };
    if (!CreerSphere(&sphere))
    {
        LibererRendu(&rendu);
        LibererAnalyse(&analyse);
        CloseAudioDevice();
        CloseWindow();
        return 1;
    }
    if (ShaderCharge(rendu.surface)) sphere.modele.materials[0].shader = rendu.surface;

    Particules particules = { 0 };
    if (!CreerParticules(&particules, N_PARTICULES))
    {
        LibererSphere(&sphere);
        LibererRendu(&rendu);
        LibererAnalyse(&analyse);
        CloseAudioDevice();
        CloseWindow();
        return 1;
    }

    Onde onde = { 0 };
    CameraVisu cam = { 0 };
    InitialiserCamera(&cam);
    Lecteur lecteur = { 0 };
    Interface ui = { 0 };
    ui.hud = true;

    if (argc >= 2 && !ChargerMusique(&lecteur, &analyse, argv[1]))
    {
        AfficherMessage(&ui, TextFormat("Fichier invalide : %s", GetFileName(argv[1])));
    }

    float temps = 0.0f;   // temps écoulé, pour les animations

    while (!WindowShouldClose())
    {
        // Après un blocage (déplacement de fenêtre, chargement), dt peut être
        // énorme : on le plafonne pour ne pas faire sauter les lissages.
        float dt = GetFrameTime();
        if (dt > 0.1f) dt = 0.1f;
        temps += dt;

        // Entrées
        if (IsFileDropped())
        {
            FilePathList fichiers = LoadDroppedFiles();
            if (fichiers.count > 0 && !ChargerMusique(&lecteur, &analyse, fichiers.paths[0]))   // premier fichier seulement
            {
                AfficherMessage(&ui, TextFormat("Fichier invalide : %s", GetFileName(fichiers.paths[0])));
            }
            UnloadDroppedFiles(fichiers);
        }
        GererClavier(&ui, &lecteur);
        if (IsWindowResized() && (GetScreenWidth() != rendu.largeur || GetScreenHeight() != rendu.hauteur))
        {
            CreerRenderTextures(&rendu, GetScreenWidth(), GetScreenHeight());
        }

        // Audio et analyse
        bool audioActif = false;
        if (lecteur.valide)
        {
            UpdateMusicStream(lecteur.music);
            audioActif = IsMusicStreamPlaying(lecteur.music);
        }
        MettreAJourAnalyse(&analyse, dt, ui.modeBrut, audioActif);

        // Mapping audio → visuel
        const Preset *preset = &PRESETS[ui.preset];
        float rms = analyse.lisse[PARAM_RMS];
        float aigus = analyse.lisse[PARAM_AIGUS];
        float enveloppeBeat = analyse.enveloppeBeat;

        // Teinte : le centroïde parcourt la plage du preset. Luminosité (V) : suit le RMS.
        float teinte = preset->teinteDepart + analyse.lisse[PARAM_CENTROIDE] * preset->etendueTeinte;
        float luminosite = LUMINOSITE_MIN + (0.8f - LUMINOSITE_MIN) * rms;
        Color couleurBase = ColorFromHSV(teinte, preset->saturation, luminosite);
        Color couleurParticules = ColorFromHSV(teinte + 25.0f, preset->saturation * 0.6f, 1.0f);
        float flash = enveloppeBeat * FLASH_FORCE;
        float bloomIntensite = Clamp(preset->bloom * (0.5f + 0.5f * rms) + 0.3f * enveloppeBeat, 0.0f, 1.0f);

        Forme forme;
        forme.rms       = rms;
        forme.basses    = analyse.lisse[PARAM_BASSES];
        forme.mediums   = analyse.lisse[PARAM_MEDIUMS];
        forme.aigus     = aigus;
        forme.amplitude = AMPLITUDE * preset->amplitude;
        forme.temps     = temps;

        // Mise à jour du monde
        MettreAJourCamera(&cam, enveloppeBeat, temps, dt);
        MettreAJourSphere(&sphere, &forme);
        MettreAJourParticules(&particules, &forme, aigus, analyse.beat, preset->particules, dt);
        if (analyse.beat) { onde.active = true; onde.age = 0.0f; }
        onde.age += dt;
        if (onde.age > ONDE_DUREE) onde.active = false;

        // Rendu : la scène va dans une texture, le bloom est calculé dessus,
        // puis les deux sont dessinés à l'écran (le bloom en mode additif).
        ConfigurerShaderSurface(&rendu, preset, couleurBase, cam.camera, flash);
        bool bloom = rendu.bloomActif && (rendu.scene.id > 0);
        if (bloom)
        {
            BeginTextureMode(rendu.scene);
            ClearBackground(BLACK);
            DessinerScene3D(&sphere, &particules, &onde, cam.camera, couleurParticules);
            EndTextureMode();
            CalculerBloom(&rendu);
        }

        BeginDrawing();
        ClearBackground(BLACK);
        if (bloom)
        {
            DessinerPleinEcran(rendu.scene.texture, GetScreenWidth(), GetScreenHeight(), WHITE);
            BeginBlendMode(BLEND_ADDITIVE);
            DessinerPleinEcran(rendu.bloomA.texture, GetScreenWidth(), GetScreenHeight(), Fade(WHITE, bloomIntensite));
            EndBlendMode();
        }
        else
        {
            DessinerScene3D(&sphere, &particules, &onde, cam.camera, couleurParticules);   // sans bloom
        }
        if (!lecteur.valide) DessinerEcranAttente();
        if (ui.hud) DessinerHUD(&lecteur, &ui);
        if (ui.modeBrut) DrawText("MODE BRUT (M)", GetScreenWidth() - 20 - MeasureText("MODE BRUT (M)", 20), 20, 20, ORANGE);
        if (ui.debug) DessinerDebug(&analyse, &ui);
        DessinerMessage(&ui, dt);
        EndDrawing();
    }

    // Libération, dans l'ordre inverse de la création
    DechargerMusique(&lecteur);
    LibererParticules(&particules);
    LibererSphere(&sphere);
    LibererRendu(&rendu);
    LibererAnalyse(&analyse);
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
