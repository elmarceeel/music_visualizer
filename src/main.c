// main.c — Visualiseur musical 3D.
//
// Une sphère lumineuse qui se déforme, change de couleur et projette des
// particules au rythme de la musique.
//
// Organisation du code (chaque module a son fichier .h et .c) :
//   reglages.h   tous les réglages, au même endroit
//   lecteur      lecture du morceau, capture des échantillons joués
//   analyse      FFT et extraction des paramètres (volume, basses, beat...)
//   mapping      traduction son → image (presets, couleurs, intensités)
//   sphere       la sphère déformée
//   effets       particules, étoiles, onde de choc
//   rendu        caméra, shaders, bloom, composition finale
//   interface    clavier, textes à l'écran, panneau de debug

#include "analyse.h"
#include "effets.h"
#include "interface.h"
#include "lecteur.h"
#include "mapping.h"
#include "reglages.h"
#include "rendu.h"
#include "sphere.h"
#include "raylib.h"

// Charge un morceau et prévient l'utilisateur en cas d'échec.
static void Ouvrir(const char *chemin, Lecteur *lecteur, Analyse *analyse, Interface *ui)
{
    const char *erreur = ChargerMusique(lecteur, chemin);
    if (erreur != NULL)
    {
        TraceLog(LOG_WARNING, "%s : %s", erreur, chemin);
        AfficherMessage(ui, TextFormat("%s : %s", erreur, GetFileName(chemin)));
        return;
    }
    ReinitialiserAnalyse(analyse, (int)lecteur->music.stream.sampleRate);
}

int main(int argc, char **argv)
{
    // Pas de FLAG_WINDOW_HIGHDPI : ainsi GetScreenWidth/Height et la taille des
    // render textures coïncident.
    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(LARGEUR_INITIALE, HAUTEUR_INITIALE, "Visualiseur musical 3D");
    InitAudioDevice();

    Lecteur    lecteur = { 0 };
    Analyse    analyse = { 0 };
    Sphere     sphere  = { 0 };
    Effets     effets  = { 0 };
    Rendu      rendu   = { 0 };
    Interface  ui      = { 0 };
    CameraVisu camera;
    InitialiserCamera(&camera);
    Preset preset = PRESETS[0];   // le preset affiché, qui glisse vers celui choisi (ui.preset)

    bool ok = InitialiserAnalyse(&analyse) && CreerSphere(&sphere) && CreerEffets(&effets);
    if (ok)
    {
        ChargerRendu(&rendu);
        ChargerInterface(&ui);
        if (argc >= 2) Ouvrir(argv[1], &lecteur, &analyse, &ui);

        float temps = 0.0f;   // temps écoulé, pour les animations
        while (!WindowShouldClose())
        {
            // Après un blocage (déplacement de fenêtre, chargement), dt peut être
            // énorme : on le plafonne pour ne pas faire sauter les lissages.
            float dt = fminf(GetFrameTime(), 0.1f);
            temps += dt;

            // Entrées
            if (IsFileDropped())
            {
                FilePathList fichiers = LoadDroppedFiles();
                Ouvrir(fichiers.paths[0], &lecteur, &analyse, &ui);   // premier fichier seulement
                UnloadDroppedFiles(fichiers);
            }
            GererEntrees(&ui, &lecteur, dt);

            // Écoute
            MettreAJourLecteur(&lecteur);
            MettreAJourAnalyse(&analyse, dt, ui.modeBrut, EnLecture(&lecteur));

            // Traduction son → image
            FondreVersPreset(&preset, &PRESETS[ui.preset], dt);
            Apparence apparence = CalculerApparence(&preset, &analyse);
            Forme     forme     = CalculerForme(&preset, &analyse, temps);

            // Mise à jour du monde
            MettreAJourCamera(&camera, analyse.enveloppeBeat, temps, dt);
            MettreAJourSphere(&sphere, &forme);
            MettreAJourEffets(&effets, &forme, analyse.beat, apparence.tauxParticules, dt);

            // Dessin
            BeginDrawing();
            DessinerMonde(&rendu, &sphere, &effets, camera.camera, &apparence, temps);
            DessinerInterface(&ui, &lecteur, &analyse, temps);
            EndDrawing();
        }
    }

    // Libération, dans l'ordre inverse de la création. Chaque fonction ignore
    // ce qui n'a pas été créé : pas besoin de savoir où une erreur a eu lieu.
    DechargerMusique(&lecteur);
    LibererInterface(&ui);
    LibererRendu(&rendu);
    LibererEffets(&effets);
    LibererSphere(&sphere);
    LibererAnalyse(&analyse);
    CloseAudioDevice();
    CloseWindow();
    return ok ? 0 : 1;
}
