// interface.c — Clavier, textes à l'écran et panneau de debug.
//
// L'interface reste discrète : elle s'efface quelques secondes après le
// dernier mouvement de souris ou appui de touche, et revient aussitôt.

#include "interface.h"
#include "mapping.h"
#include "outils.h"
#include "reglages.h"
#include "raymath.h"
#include <stdio.h>

#define MARGE 28.0f   // distance des textes au bord de la fenêtre


// TEXTE

static void Texte(const Interface *ui, const char *texte, float x, float y, float taille, Color couleur)
{
    DrawTextEx(ui->police, texte, (Vector2){ roundf(x), roundf(y) }, taille, 0.0f, couleur);
}

static float LargeurTexte(const Interface *ui, const char *texte, float taille)
{
    return MeasureTextEx(ui->police, texte, taille, 0.0f).x;
}

static Color Blanc(float alpha)
{
    return Fade(RAYWHITE, alpha);
}


// CHARGEMENT

void ChargerInterface(Interface *ui)
{
    ui->hud = true;

    // Caractères à préparer : tout le latin (accents compris), plus les flèches et tirets.
    int caracteres[256];
    int n = 0;
    for (int c = 32; c < 256; c++) caracteres[n++] = c;
    int extras[] = { 0x2190, 0x2191, 0x2192, 0x2193, 0x2013, 0x2014, 0x2022 };   // ← ↑ → ↓ – — •
    for (int i = 0; i < (int)(sizeof(extras) / sizeof(extras[0])); i++) caracteres[n++] = extras[i];

    // La police est générée en grand puis réduite à l'affichage : les mipmaps
    // gardent le texte net à toutes les tailles.
    ui->police = LoadFontEx(CheminRessource("assets/fonts/Outfit-Regular.ttf"), 64, caracteres, n);
    if (IsFontValid(ui->police))
    {
        GenTextureMipmaps(&ui->police.texture);
        SetTextureFilter(ui->police.texture, TEXTURE_FILTER_TRILINEAR);
    }
    else
    {
        TraceLog(LOG_WARNING, "Police introuvable : police par défaut");
        ui->police = GetFontDefault();
    }
}

void LibererInterface(Interface *ui)
{
    if (ui->police.texture.id != GetFontDefault().texture.id) UnloadFont(ui->police);
}


// ENTRÉES

void AfficherMessage(Interface *ui, const char *texte)
{
    snprintf(ui->message, sizeof(ui->message), "%s", texte);
    ui->messageTemps = DUREE_MESSAGE;
}

// Touche appuyée, ou maintenue (répétition automatique).
static bool Appui(int touche)
{
    return IsKeyPressed(touche) || IsKeyPressedRepeat(touche);
}

void GererEntrees(Interface *ui, Lecteur *lecteur, float dt)
{
    // Toute action réveille l'interface.
    Vector2 souris = GetMouseDelta();
    bool action = GetKeyPressed() != 0 || souris.x != 0.0f || souris.y != 0.0f
               || GetMouseWheelMove() != 0.0f || IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    ui->inactivite = action ? 0.0f : ui->inactivite + dt;
    ui->messageTemps -= dt;

    if (IsKeyPressed(KEY_SPACE)) BasculerPause(lecteur);
    if (Appui(KEY_RIGHT))        Avancer(lecteur, SAUT_SECONDES);
    if (Appui(KEY_LEFT))         Avancer(lecteur, -SAUT_SECONDES);

    if ((Appui(KEY_UP) || Appui(KEY_DOWN)) && IsAudioDeviceReady())
    {
        float volume = GetMasterVolume() + (IsKeyDown(KEY_UP) ? PAS_VOLUME : -PAS_VOLUME);
        volume = Clamp(roundf(volume * 10.0f) / 10.0f, 0.0f, 1.0f);
        SetMasterVolume(volume);
        AfficherMessage(ui, TextFormat("Volume  %d %%", (int)(volume * 100.0f + 0.5f)));
    }

    if (IsKeyPressed(KEY_P))
    {
        ui->preset = (ui->preset + 1) % N_PRESETS;
        AfficherMessage(ui, PRESETS[ui->preset].nom);
    }
    if (IsKeyPressed(KEY_M))
    {
        ui->modeBrut = !ui->modeBrut;
        AfficherMessage(ui, ui->modeBrut ? "Mapping brut (comparaison)" : "Mapping traduit");
    }
    if (IsKeyPressed(KEY_F))   ToggleBorderlessWindowed();
    if (IsKeyPressed(KEY_H))   ui->hud = !ui->hud;
    if (IsKeyPressed(KEY_TAB)) ui->debug = !ui->debug;
}


// DESSIN

// Écran d'accueil quand aucun morceau n'est chargé.
static void DessinerAccueil(const Interface *ui, float temps)
{
    const char *titre = "Glissez un morceau ici";
    const char *detail = IsAudioDeviceReady() ? "mp3  •  wav  •  ogg" : "Aucune sortie audio détectée";
    float y = GetScreenHeight() * 0.80f;
    float pulsation = 0.75f + 0.15f * sinf(temps * 2.0f);

    Texte(ui, titre, (GetScreenWidth() - LargeurTexte(ui, titre, 34)) / 2, y, 34, Blanc(pulsation));
    Texte(ui, detail, (GetScreenWidth() - LargeurTexte(ui, detail, 18)) / 2, y + 46, 18, Blanc(0.4f));
}

// En haut : le preset et l'aide. En bas : le morceau et sa progression.
static void DessinerHUD(const Interface *ui, const Lecteur *lecteur, float alpha)
{
    float largeur = (float)GetScreenWidth();
    float hauteur = (float)GetScreenHeight();

    Texte(ui, PRESETS[ui->preset].nom, MARGE, MARGE - 6, 28, Blanc(0.9f * alpha));

    // Aide : la touche en clair, l'action en plus discret.
    const char *aide[][2] = {
        { "Espace", "pause" }, { "← →", "±5 s" }, { "↑ ↓", "volume" }, { "P", "preset" },
        { "F", "plein écran" }, { "H", "interface" }, { "Tab", "analyse" }, { "M", "brut" },
    };
    float x = MARGE;
    for (int i = 0; i < (int)(sizeof(aide) / sizeof(aide[0])); i++)
    {
        Texte(ui, aide[i][0], x, MARGE + 30, 15, Blanc(0.75f * alpha));
        x += LargeurTexte(ui, aide[i][0], 15) + 6;
        Texte(ui, aide[i][1], x, MARGE + 30, 15, Blanc(0.4f * alpha));
        x += LargeurTexte(ui, aide[i][1], 15) + 22;
    }

    if (!lecteur->valide) return;

    float duree    = GetMusicTimeLength(lecteur->music);
    float position = GetMusicTimePlayed(lecteur->music);
    float fraction = (duree > 0.0f) ? Clamp(position / duree, 0.0f, 1.0f) : 0.0f;
    float yBarre   = hauteur - MARGE;
    float lBarre   = largeur - 2 * MARGE;

    DrawRectangleRec((Rectangle){ MARGE, yBarre, lBarre, 2 }, Blanc(0.15f * alpha));
    DrawRectangleRec((Rectangle){ MARGE, yBarre, lBarre * fraction, 2 }, Blanc(0.85f * alpha));
    DrawCircleV((Vector2){ MARGE + lBarre * fraction, yBarre + 1 }, 4, Blanc(alpha));

    const char *nom = EnLecture(lecteur) ? lecteur->nomFichier : TextFormat("%s   —   en pause", lecteur->nomFichier);
    Texte(ui, nom, MARGE, yBarre - 34, 22, Blanc(0.9f * alpha));

    const char *temps = TextFormat("%d:%02d / %d:%02d", (int)position / 60, (int)position % 60,
                                   (int)duree / 60, (int)duree % 60);
    Texte(ui, temps, largeur - MARGE - LargeurTexte(ui, temps, 18), yBarre - 30, 18, Blanc(0.6f * alpha));
}

// Panneau de debug : FPS, les cinq paramètres, le spectre.
static void DessinerDebug(const Interface *ui, const Analyse *a)
{
    float x = MARGE, y = 100;
    DrawRectangleRounded((Rectangle){ x - 14, y - 14, 420, 320 }, 0.06f, 8, Fade(BLACK, 0.75f));

    Texte(ui, TextFormat("%d FPS    %d Hz    FFT %d", GetFPS(), a->sampleRate, N_FFT), x, y, 16, Blanc(0.9f));
    y += 32;

    // Barre = valeur lissée (0–1), nombre = valeur mesurée brute.
    Color couleurs[5] = { RAYWHITE, RED, SKYBLUE, VIOLET, GOLD };
    for (int p = 0; p < 5; p++)
    {
        float bx = x + 96, bw = 180;
        Texte(ui, NOMS_PARAMS[p], x, y - 2, 16, Blanc(0.7f));
        DrawRectangleRec((Rectangle){ bx, y + 2, bw, 10 }, Blanc(0.1f));
        DrawRectangleRec((Rectangle){ bx, y + 2, bw * Clamp(a->lisse[p], 0.0f, 1.0f), 10 }, couleurs[p]);

        const char *valeur = (p == PARAM_CENTROIDE) ? TextFormat("%.0f Hz", a->brut[p])
                           : (p == PARAM_BEAT)      ? TextFormat("x%.2f", a->brut[p])
                                                    : TextFormat("%.4f", a->brut[p]);
        Texte(ui, valeur, bx + bw + 12, y - 1, 14, Blanc(0.45f));
        y += 24;
    }
    y += 10;

    // Spectre : une barre par bande, du grave (gauche) à l'aigu (droite).
    float hauteurSpectre = 100;
    float largeurBande = 390.0f / N_BANDES;
    for (int b = 0; b < N_BANDES; b++)
    {
        float v = Clamp(a->bandes[b] * 2.0f, 0.0f, 1.0f);
        Color c = ColorFromHSV(220.0f - 220.0f * b / N_BANDES, 0.8f, 0.4f + 0.6f * v);
        DrawRectangleRec((Rectangle){ x + b * largeurBande, y + hauteurSpectre * (1 - v), largeurBande - 2, hauteurSpectre * v }, c);
    }
    DrawRectangleLinesEx((Rectangle){ x - 4, y - 4, 398, hauteurSpectre + 8 }, 1, Blanc(0.12f));
    y += hauteurSpectre + 14;
    Texte(ui, ui->modeBrut ? "Mapping brut" : "Mapping traduit", x, y, 14, Blanc(0.45f));
}

// Message temporaire centré à la hauteur y, qui s'estompe à la fin.
static void DessinerMessage(const Interface *ui, float y)
{
    if (ui->messageTemps <= 0.0f) return;
    float alpha = Clamp(ui->messageTemps / 0.4f, 0.0f, 1.0f);
    float taille = 20;
    float largeur = LargeurTexte(ui, ui->message, taille);
    float x = (GetScreenWidth() - largeur) / 2;
    DrawRectangleRounded((Rectangle){ x - 20, y - 10, largeur + 40, taille + 20 }, 1.0f, 12, Fade(BLACK, 0.5f * alpha));
    Texte(ui, ui->message, x, y, taille, Blanc(0.95f * alpha));
}

void DessinerInterface(const Interface *ui, const Lecteur *lecteur, const Analyse *analyse, float temps)
{
    // Pendant la lecture, le HUD s'efface après DELAI_MASQUAGE secondes d'inactivité.
    float alpha = 1.0f;
    if (EnLecture(lecteur)) alpha = 1.0f - Clamp(ui->inactivite - DELAI_MASQUAGE, 0.0f, 1.0f);

    if (!lecteur->valide) DessinerAccueil(ui, temps);
    if (ui->hud && alpha > 0.0f) DessinerHUD(ui, lecteur, alpha);
    if (ui->modeBrut)
    {
        const char *badge = "MAPPING BRUT";
        Texte(ui, badge, GetScreenWidth() - MARGE - LargeurTexte(ui, badge, 18), MARGE - 2, 18, ORANGE);
    }
    if (ui->debug) DessinerDebug(ui, analyse);
    // Le message s'affiche au-dessus du texte d'accueil, ou du nom du morceau.
    DessinerMessage(ui, lecteur->valide ? GetScreenHeight() - 120.0f : GetScreenHeight() * 0.80f - 64.0f);
}
