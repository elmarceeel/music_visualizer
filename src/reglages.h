// reglages.h — Tous les réglages du visualiseur, au même endroit.
//
// Pour changer le comportement ou le style : modifier une valeur ici puis
// recompiler (make). Rien d'autre à toucher. Les plages entre parenthèses
// sont des valeurs raisonnables à essayer.

#ifndef REGLAGES_H
#define REGLAGES_H

// Fenêtre
#define LARGEUR_INITIALE 1280
#define HAUTEUR_INITIALE 720

// Analyse audio
#define N_FFT              2048     // taille du bloc analysé : 1024 (réactif) ou 2048 (précis dans les graves)
#define N_BANDES           32       // nombre de bandes du spectre affiché (16–64)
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

// Sphère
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

// Étoiles (poussière lointaine qui donne de la profondeur quand la caméra tourne)
#define N_ETOILES           900     // 0 pour désactiver
#define ETOILES_DISTANCE    30.0f   // rayon moyen de la coquille d'étoiles

// Onde de choc
#define ONDE_VITESSE   3.0f     // vitesse d'expansion (unités/s)
#define ONDE_DUREE     0.7f     // durée de vie (s)
#define ONDE_LARGEUR   0.12f    // épaisseur de l'anneau

// Caméra
#define CAM_DISTANCE        5.0f    // distance initiale au centre
#define CAM_VITESSE_ORBITE  0.2f    // rotation automatique (rad/s)
#define CAM_FLOTTEMENT      0.2f    // amplitude du flottement vertical
#define RECUL_CAMERA        0.5f    // recul sur un beat (× enveloppe)

// Rendu
#define BLOOM_ACTIF        1        // 0 pour désactiver tout le post-traitement
#define BLOOM_SEUIL        0.6f     // luminance minimale pour briller (0.3 tout brille – 0.8 seuls les points forts)
#define BLOOM_PASSES       3        // nombre d'allers-retours de flou (1–5)
#define BLOOM_ETALEMENT    1.6f     // écartement des échantillons du flou (1.0–3.0)
#define FLASH_FORCE        0.2f     // intensité du flash blanc sur un beat
#define LUMINOSITE_MIN     0.45f    // luminosité (V en HSV) quand le RMS est nul…
#define LUMINOSITE_MAX     0.8f     // … et quand il est au maximum
#define LUEUR_FOND         0.12f    // halo coloré derrière la sphère (0 = fond noir)
#define VIGNETTE           0.6f     // assombrissement des coins (0–1)

// Presets
#define TRANSITION_PRESET  0.25f    // constante de temps du fondu entre deux presets (s)

// Interface
#define SAUT_SECONDES      5.0f     // saut des flèches ← →
#define PAS_VOLUME         0.1f     // pas des flèches ↑ ↓
#define DUREE_MESSAGE      2.5f     // durée d'affichage d'un message (s)
#define DELAI_MASQUAGE     4.0f     // l'interface s'efface après ce temps sans souris ni clavier (s)

// Le mesh est indexé sur 16 bits : on vérifie que la résolution reste possible
#if (SPHERE_RINGS + 1) * (SPHERE_SLICES + 1) > 65535
#error "SPHERE_RINGS x SPHERE_SLICES trop grand pour des indices 16 bits"
#endif

#endif
