// effets.c — Particules, étoiles et onde de choc.

#include "effets.h"
#include "outils.h"
#include "reglages.h"
#include "raymath.h"
#include "rlgl.h"
#include <stddef.h>

// ÉMISSION ET MOUVEMENT

bool CreerEffets(Effets *e)
{
    // MemAlloc remet la mémoire à zéro : toutes les particules naissent mortes (vie = 0).
    e->particules = MemAlloc(N_PARTICULES * sizeof(Particule));
    e->etoiles    = MemAlloc((N_ETOILES > 0 ? N_ETOILES : 1) * sizeof(Etoile));
    if (e->particules == NULL || e->etoiles == NULL)
    {
        TraceLog(LOG_ERROR, "Allocation des effets impossible");
        return false;
    }
    e->accumulateur = 0.0f;
    e->ageOnde = ONDE_DUREE;   // pas d'onde au démarrage

    // Étoiles : réparties uniformément sur une coquille épaisse autour de la scène.
    for (int i = 0; i < N_ETOILES; i++)
    {
        float theta = acosf(1.0f - 2.0f * Aleatoire01());   // acos(1 - 2u) évite l'accumulation aux pôles
        float phi   = 2.0f * PI * Aleatoire01();
        float r     = ETOILES_DISTANCE * (0.7f + 0.6f * Aleatoire01());
        e->etoiles[i].position = (Vector3){ r * sinf(theta) * cosf(phi), r * cosf(theta), r * sinf(theta) * sinf(phi) };
        e->etoiles[i].taille   = 0.04f + 0.10f * Aleatoire01() * Aleatoire01();   // surtout des petites
        e->etoiles[i].phase    = 2.0f * PI * Aleatoire01();
    }

    Image img = GenImageGradientRadial(64, 64, 0.0f, WHITE, BLANK);
    e->disque = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(e->disque, TEXTURE_FILTER_BILINEAR);
    return true;
}

// Fait naître une particule sur la surface déformée, avec une vitesse radiale
// proportionnelle à la déformation locale et aux aigus.
static void EmettreParticule(Particule *p, const Forme *forme)
{
    float theta = acosf(1.0f - 2.0f * Aleatoire01());
    float phi   = 2.0f * PI * Aleatoire01();
    float d;
    p->position = PointDeSurface(theta, phi, forme, &d);   // même formule que le mesh

    float vitesse = PART_VITESSE * (0.3f + fabsf(d)) + PART_VITESSE_AIGUS * forme->aigus;
    p->vitesse = Vector3Scale(Vector3Normalize(p->position), vitesse);

    p->vieInitiale = PART_VIE_MIN + (PART_VIE_MAX - PART_VIE_MIN) * Aleatoire01();
    p->vie    = p->vieInitiale;
    p->taille = PART_TAILLE * (0.5f + Aleatoire01());
    p->eclat  = 0.5f + 0.5f * Aleatoire01();
}

// Déplace les particules et en émet de nouvelles à la place des mortes.
void MettreAJourEffets(Effets *e, const Forme *forme, bool beat, float multiplicateurTaux, float dt)
{
    // Budget d'émission de cette frame (le reste fractionnaire est conservé).
    float taux = (PART_TAUX_BASE + PART_TAUX_AIGUS * forme->aigus) * multiplicateurTaux;
    e->accumulateur += taux * dt;
    int budget = (int)fminf(e->accumulateur, N_PARTICULES / 4);   // pas de rafale géante après un blocage
    e->accumulateur -= (float)budget;

    float bruit = PART_BRUIT * (0.3f + forme->aigus);   // les aigus agitent les trajectoires

    for (int i = 0; i < N_PARTICULES; i++)
    {
        Particule *p = &e->particules[i];
        if (p->vie <= 0.0f)
        {
            if (budget > 0) { EmettreParticule(p, forme); budget--; }
            continue;
        }

        p->vie -= dt;
        Vector3 agitation = { AleatoireSigne(), AleatoireSigne(), AleatoireSigne() };   // pas de lignes droites parfaites
        p->vitesse = Vector3Add(p->vitesse, Vector3Scale(agitation, bruit * dt));
        p->vitesse = Vector3Scale(p->vitesse, 1.0f - PART_FREIN * dt);
        if (beat) p->vitesse = Vector3Add(p->vitesse, Vector3Scale(Vector3Normalize(p->position), PART_IMPULSION_BEAT));
        p->position = Vector3Add(p->position, Vector3Scale(p->vitesse, dt));
    }

    e->ageOnde = beat ? 0.0f : e->ageOnde + dt;
}


// DESSIN

// Les particules, étoiles et l'onde sont des surfaces plates toujours tournées
// vers la caméra (« billboards »). Il faut pour cela les axes droite et haut de l'écran.
typedef struct Ecran { Vector3 droite, haut; } Ecran;

static Ecran AxesEcran(Camera3D camera)
{
    Vector3 avant  = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    Vector3 droite = Vector3Normalize(Vector3CrossProduct(avant, camera.up));
    return (Ecran){ droite, Vector3CrossProduct(droite, avant) };
}

// Un carré centré en c, de demi-largeur t, face à la caméra (entre rlBegin(RL_QUADS) et rlEnd).
static void Carre(Vector3 c, float t, Ecran e)
{
    Vector3 dx = Vector3Scale(e.droite, t);
    Vector3 dy = Vector3Scale(e.haut, t);
    rlTexCoord2f(0.0f, 0.0f); rlVertex3f(c.x - dx.x - dy.x, c.y - dx.y - dy.y, c.z - dx.z - dy.z);
    rlTexCoord2f(1.0f, 0.0f); rlVertex3f(c.x + dx.x - dy.x, c.y + dx.y - dy.y, c.z + dx.z - dy.z);
    rlTexCoord2f(1.0f, 1.0f); rlVertex3f(c.x + dx.x + dy.x, c.y + dx.y + dy.y, c.z + dx.z + dy.z);
    rlTexCoord2f(0.0f, 1.0f); rlVertex3f(c.x - dx.x + dy.x, c.y - dx.y + dy.y, c.z - dx.z + dy.z);
}

static void DessinerEtoiles(const Effets *e, Ecran ecran, Vector3 teinte, float temps)
{
    for (int i = 0; i < N_ETOILES; i++)
    {
        const Etoile *s = &e->etoiles[i];
        float scintillement = 0.35f + 0.25f * sinf(temps * 1.3f + s->phase);
        rlColor4f(0.8f + 0.2f * teinte.x, 0.8f + 0.2f * teinte.y, 0.8f + 0.2f * teinte.z, scintillement);
        Carre(s->position, s->taille * 5.0f, ecran);   // lointaines : on les grossit pour qu'elles restent visibles
    }
}

static void DessinerParticules(const Effets *e, Ecran ecran, Vector3 couleur)
{
    for (int i = 0; i < N_PARTICULES; i++)
    {
        const Particule *p = &e->particules[i];
        if (p->vie <= 0.0f) continue;

        // Apparition rapide puis extinction lente : pas de « pop » à la naissance.
        float age   = 1.0f - p->vie / p->vieInitiale;   // 0 → 1
        float alpha = fminf(age * 10.0f, 1.0f) * (1.0f - age) * p->eclat;
        rlColor4f(couleur.x, couleur.y, couleur.z, alpha);
        Carre(p->position, p->taille, ecran);
    }
}

// Anneau qui s'étend depuis la sphère à chaque beat. Chaque segment est fait
// de deux bandes : transparente au bord intérieur, lumineuse au milieu,
// transparente au bord extérieur. L'anneau est donc doux, sans arête.
static void DessinerOnde(const Effets *e, Ecran ecran, Vector3 couleur)
{
    if (e->ageOnde >= ONDE_DUREE) return;
    const int nSegments = 96;

    float progression = e->ageOnde / ONDE_DUREE;   // 0 → 1
    float rayon = R_BASE * 1.2f + e->ageOnde * ONDE_VITESSE;
    float alpha = (1.0f - progression) * (1.0f - progression);
    float rayons[3] = { rayon - ONDE_LARGEUR, rayon, rayon + ONDE_LARGEUR };
    float alphas[3] = { 0.0f, alpha, 0.0f };
    Vector3 c = Vector3Lerp(couleur, Vector3One(), 0.5f);   // plus clair que les particules

    for (int s = 0; s < nSegments; s++)
    {
        float a0 = 2.0f * PI * (float)s / nSegments;
        float a1 = 2.0f * PI * (float)(s + 1) / nSegments;
        Vector3 d0 = Vector3Add(Vector3Scale(ecran.droite, cosf(a0)), Vector3Scale(ecran.haut, sinf(a0)));
        Vector3 d1 = Vector3Add(Vector3Scale(ecran.droite, cosf(a1)), Vector3Scale(ecran.haut, sinf(a1)));
        for (int b = 0; b < 2; b++)
        {
            Vector3 p0 = Vector3Scale(d0, rayons[b]),     p1 = Vector3Scale(d1, rayons[b]);
            Vector3 p2 = Vector3Scale(d1, rayons[b + 1]), p3 = Vector3Scale(d0, rayons[b + 1]);
            rlColor4f(c.x, c.y, c.z, alphas[b]);     rlVertex3f(p0.x, p0.y, p0.z); rlVertex3f(p1.x, p1.y, p1.z);
            rlColor4f(c.x, c.y, c.z, alphas[b + 1]); rlVertex3f(p2.x, p2.y, p2.z); rlVertex3f(p3.x, p3.y, p3.z);
        }
    }
}

void DessinerEffets(const Effets *e, Camera3D camera, Color couleur, float temps)
{
    Ecran ecran = AxesEcran(camera);
    Vector3 c = CouleurVersVec3(couleur);

    // Fusion additive, sans écriture dans le tampon de profondeur (les
    // particules ne se masquent pas entre elles) ni élimination des faces arrière.
    BeginBlendMode(BLEND_ADDITIVE);
    rlDisableDepthMask();
    rlDisableBackfaceCulling();

    rlSetTexture(e->disque.id);
    rlBegin(RL_QUADS);
    DessinerEtoiles(e, ecran, c, temps);
    DessinerParticules(e, ecran, c);
    rlEnd();

    // L'onde utilise la texture blanche par défaut : sa douceur vient des
    // couleurs des sommets. (rlSetTexture(0) ne suffirait pas : il garderait
    // la texture précédente, ici le disque.)
    rlSetTexture(rlGetTextureIdDefault());
    rlBegin(RL_QUADS);
    DessinerOnde(e, ecran, c);
    rlEnd();
    rlSetTexture(0);

    rlDrawRenderBatchActive();   // force le dessin avant de restaurer l'état OpenGL
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
    EndBlendMode();
}

void LibererEffets(Effets *e)
{
    MemFree(e->particules);
    MemFree(e->etoiles);
    if (e->disque.id > 0) UnloadTexture(e->disque);
    *e = (Effets){ 0 };
}
