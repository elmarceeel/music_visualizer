// rendu.c — Caméra, shaders et post-traitement.
//
// Une frame se dessine en quatre étapes :
//   1. la scène 3D (sphère + effets) est dessinée dans une texture « scene » ;
//   2. on en extrait les zones lumineuses (bloomA, demi-résolution) ;
//   3. on les floute plusieurs fois (aller-retour entre bloomA et bloomB) ;
//   4. le shader de composition assemble scène + halo + fond + vignette à l'écran.
// Si un shader de post-traitement manque, la scène est dessinée directement.

#include "rendu.h"
#include "outils.h"
#include "reglages.h"
#include "raymath.h"
#include "rlgl.h"


// CAMÉRA

void InitialiserCamera(CameraVisu *c)
{
    c->camera = (Camera3D){ .up = { 0.0f, 1.0f, 0.0f }, .fovy = 45.0f, .projection = CAMERA_PERSPECTIVE };
    c->angle       = PI / 2.0f;
    c->inclinaison = 0.3f;
    c->distance    = CAM_DISTANCE;
}

// Orbite lente permanente ; la souris s'ajoute par-dessus (glisser avec le
// bouton gauche pour tourner, molette pour zoomer). Sur un beat, recul bref.
void MettreAJourCamera(CameraVisu *c, float enveloppeBeat, float temps, float dt)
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
    c->camera.position = (Vector3){
        cosf(c->angle) * cosf(c->inclinaison) * distance,
        sinf(c->inclinaison) * distance + flottement,
        sinf(c->angle) * cosf(c->inclinaison) * distance,
    };
    c->camera.target = Vector3Zero();
}


// OUTILS

// LoadShader remplace un shader introuvable ou incompilable par le shader par
// défaut de Raylib : on le détecte en comparant les identifiants.
static bool ShaderCharge(Shader s)
{
    return IsShaderValid(s) && (s.id != rlGetShaderIdDefault());
}

// Envoie une valeur à un uniform du shader, désigné par son nom dans le
// fichier GLSL. (Chercher l'emplacement à chaque fois est un peu plus lent
// que de le garder en mémoire, mais négligeable ici et bien plus lisible.)
static void Uniforme(Shader s, const char *nom, const void *valeur, int type)
{
    SetShaderValue(s, GetShaderLocation(s, nom), valeur, type);
}

// Dessine une texture sur toute la surface courante (écran ou render texture).
// La hauteur négative retourne l'image : OpenGL stocke les render textures
// à l'envers par rapport aux coordonnées 2D de Raylib.
static void DessinerPleinEcran(Texture2D tex, int largeur, int hauteur)
{
    Rectangle source = { 0.0f, 0.0f, (float)tex.width, -(float)tex.height };
    Rectangle dest   = { 0.0f, 0.0f, (float)largeur, (float)hauteur };
    DrawTexturePro(tex, source, dest, Vector2Zero(), 0.0f, WHITE);
}

// Une passe de post-traitement : source → shader → destination.
static void Passe(RenderTexture2D destination, Texture2D source, Shader shader)
{
    BeginTextureMode(destination);
    BeginShaderMode(shader);
    DessinerPleinEcran(source, destination.texture.width, destination.texture.height);
    EndShaderMode();
    EndTextureMode();
}


// CHARGEMENT

void ChargerRendu(Rendu *r)
{
    r->surface     = LoadShader(CheminRessource("shaders/surface.vs"), CheminRessource("shaders/surface.fs"));
    r->extraction  = LoadShader(NULL, CheminRessource("shaders/bloom_extract.fs"));
    r->flou        = LoadShader(NULL, CheminRessource("shaders/bloom_blur.fs"));
    r->composition = LoadShader(NULL, CheminRessource("shaders/composition.fs"));

    if (!ShaderCharge(r->surface)) TraceLog(LOG_WARNING, "Shader de surface absent : sphère non éclairée");
    r->postActif = BLOOM_ACTIF && ShaderCharge(r->extraction) && ShaderCharge(r->flou) && ShaderCharge(r->composition);
    if (!r->postActif) TraceLog(LOG_WARNING, "Post-traitement désactivé");
}

static void LibererTextures(Rendu *r)
{
    if (r->scene.id > 0)  UnloadRenderTexture(r->scene);
    if (r->bloomA.id > 0) UnloadRenderTexture(r->bloomA);
    if (r->bloomB.id > 0) UnloadRenderTexture(r->bloomB);
    r->scene = r->bloomA = r->bloomB = (RenderTexture2D){ 0 };
}

// (Re)crée les render textures quand la taille de la fenêtre change.
// Le bloom est en demi-résolution : quatre fois moins de pixels à flouter.
static void AjusterTextures(Rendu *r)
{
    int largeur = (GetScreenWidth()  > 8) ? GetScreenWidth()  : 8;   // fenêtre réduite : taille nulle
    int hauteur = (GetScreenHeight() > 8) ? GetScreenHeight() : 8;
    if (r->scene.texture.width == largeur && r->scene.texture.height == hauteur) return;

    LibererTextures(r);
    r->scene  = LoadRenderTexture(largeur, hauteur);
    r->bloomA = LoadRenderTexture(largeur / 2, hauteur / 2);
    r->bloomB = LoadRenderTexture(largeur / 2, hauteur / 2);

    if (!IsRenderTextureValid(r->scene) || !IsRenderTextureValid(r->bloomA) || !IsRenderTextureValid(r->bloomB))
    {
        TraceLog(LOG_ERROR, "Render texture invalide : post-traitement désactivé");
        LibererTextures(r);
        r->postActif = false;
        return;
    }
    SetTextureFilter(r->scene.texture,  TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(r->bloomA.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(r->bloomB.texture, TEXTURE_FILTER_BILINEAR);
}

void LibererRendu(Rendu *r)
{
    LibererTextures(r);
    UnloadShader(r->surface);
    UnloadShader(r->extraction);
    UnloadShader(r->flou);
    UnloadShader(r->composition);
}


// DESSIN

static void DessinerScene3D(const Rendu *r, const Sphere *sphere, const Effets *effets, Camera3D camera,
                            const Apparence *ap, float temps)
{
    Vector3 base = CouleurVersVec3(ap->couleurBase);
    Uniforme(r->surface, "viewPos",       &camera.position,    SHADER_UNIFORM_VEC3);
    Uniforme(r->surface, "couleurBase",   &base,               SHADER_UNIFORM_VEC3);
    Uniforme(r->surface, "couleurContre", &ap->couleurContre,  SHADER_UNIFORM_VEC3);
    Uniforme(r->surface, "densiteLignes", &ap->densiteLignes,  SHADER_UNIFORM_FLOAT);
    Uniforme(r->surface, "flash",         &ap->flash,          SHADER_UNIFORM_FLOAT);

    BeginMode3D(camera);
    DessinerSphere(sphere, r->surface);
    DessinerEffets(effets, camera, ap->couleurParticules, temps);
    EndMode3D();
}

// Bloom : extraction des zones lumineuses de la scène, puis flou séparable
// (horizontal puis vertical) en demi-résolution. Résultat dans bloomA.
static void CalculerBloom(Rendu *r)
{
    Vector2 texel = { 1.0f / r->bloomA.texture.width, 1.0f / r->bloomA.texture.height };
    Uniforme(r->extraction, "seuil",       &(float){ BLOOM_SEUIL },     SHADER_UNIFORM_FLOAT);
    Uniforme(r->flou,       "tailleTexel", &texel,                      SHADER_UNIFORM_VEC2);
    Uniforme(r->flou,       "etalement",   &(float){ BLOOM_ETALEMENT }, SHADER_UNIFORM_FLOAT);

    Passe(r->bloomA, r->scene.texture, r->extraction);
    for (int i = 0; i < BLOOM_PASSES; i++)
    {
        Uniforme(r->flou, "direction", &(Vector2){ 1.0f, 0.0f }, SHADER_UNIFORM_VEC2);
        Passe(r->bloomB, r->bloomA.texture, r->flou);
        Uniforme(r->flou, "direction", &(Vector2){ 0.0f, 1.0f }, SHADER_UNIFORM_VEC2);
        Passe(r->bloomA, r->bloomB.texture, r->flou);
    }
}

void DessinerMonde(Rendu *r, const Sphere *sphere, const Effets *effets, Camera3D camera,
                   const Apparence *ap, float temps)
{
    if (r->postActif) AjusterTextures(r);   // peut désactiver le post-traitement si la carte graphique refuse
    if (!r->postActif)
    {
        ClearBackground(BLACK);
        DessinerScene3D(r, sphere, effets, camera, ap, temps);
        return;
    }

    BeginTextureMode(r->scene);
    ClearBackground(BLACK);
    DessinerScene3D(r, sphere, effets, camera, ap, temps);
    EndTextureMode();

    CalculerBloom(r);

    // Composition finale, directement à l'écran.
    BeginShaderMode(r->composition);
    SetShaderValueTexture(r->composition, GetShaderLocation(r->composition, "bloom"), r->bloomA.texture);
    Uniforme(r->composition, "intensiteBloom", &ap->bloom,       SHADER_UNIFORM_FLOAT);
    Uniforme(r->composition, "couleurFond",    &ap->couleurFond, SHADER_UNIFORM_VEC3);
    Uniforme(r->composition, "vignette",       &(float){ VIGNETTE }, SHADER_UNIFORM_FLOAT);
    DessinerPleinEcran(r->scene.texture, GetScreenWidth(), GetScreenHeight());
    EndShaderMode();
}
