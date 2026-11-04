// sphere.c — La sphère déformée par superposition d'ondes.
//
// La sphère est une grille (latitude × longitude) de sommets. À chaque frame,
// chaque sommet est éloigné ou rapproché du centre selon une formule qui
// mélange trois ondes : une pour les basses, une pour les médiums, une pour
// les aigus. Plus une bande est forte, plus son onde se voit.

#include "sphere.h"
#include "reglages.h"
#include "raymath.h"
#include <string.h>

// Angles du sommet (anneau r, tranche s).
// theta : 0 au pôle nord, π au pôle sud. phi : 0 à 2π autour de l'axe vertical.
static float Theta(int r) { return PI * (float)r / SPHERE_RINGS; }
static float Phi(int s)   { return 2.0f * PI * (float)s / SPHERE_SLICES; }

// Indice du sommet (anneau r, tranche s) dans les tableaux du mesh.
static int IndiceSommet(int r, int s)
{
    return r * (SPHERE_SLICES + 1) + s;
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

Vector3 PointDeSurface(float theta, float phi, const Forme *f, float *deformation)
{
    float d = Deformation(theta, phi, f);
    float respiration = RESPIRATION * sinf(f->temps);   // toujours présente : la sphère ne semble jamais morte
    float facteur = fmaxf(1.0f + f->amplitude * d + respiration, 0.15f);   // ne traverse jamais le centre
    float rayon = R_BASE * (1.0f + TAILLE * f->rms) * facteur;

    if (deformation != NULL) *deformation = d;
    Vector3 direction = { sinf(theta) * cosf(phi), cosf(theta), sinf(theta) * sinf(phi) };
    return Vector3Scale(direction, rayon);
}

// Place tous les sommets selon la forme. La déformation est aussi rangée dans
// les coordonnées de texture : le shader s'en sert pour tracer les lignes de niveau.
static void PlacerSommets(Mesh *mesh, const Forme *forme)
{
    Vector3 *positions = (Vector3 *)mesh->vertices;
    Vector2 *texcoords = (Vector2 *)mesh->texcoords;
    for (int r = 0; r <= SPHERE_RINGS; r++)
    {
        for (int s = 0; s <= SPHERE_SLICES; s++)
        {
            int i = IndiceSommet(r, s);
            float d;
            positions[i] = PointDeSurface(Theta(r), Phi(s), forme, &d);
            texcoords[i] = (Vector2){ d, 0.5f };
        }
    }
}

// Recalcule les normales à partir des positions déformées. Sans cela, la
// surface serait bosselée mais éclairée comme une sphère lisse : le relief
// serait invisible. Méthode : normale de chaque triangle (produit vectoriel),
// sommée sur ses trois sommets, puis normalisée.
static void RecalculerNormales(Mesh *mesh)
{
    const Vector3 *pos = (const Vector3 *)mesh->vertices;
    Vector3 *nor = (Vector3 *)mesh->normals;
    memset(nor, 0, (size_t)mesh->vertexCount * sizeof(Vector3));

    for (int t = 0; t < mesh->triangleCount; t++)
    {
        int i0 = mesh->indices[3 * t], i1 = mesh->indices[3 * t + 1], i2 = mesh->indices[3 * t + 2];
        Vector3 n = Vector3CrossProduct(Vector3Subtract(pos[i1], pos[i0]), Vector3Subtract(pos[i2], pos[i0]));
        nor[i0] = Vector3Add(nor[i0], n);
        nor[i1] = Vector3Add(nor[i1], n);
        nor[i2] = Vector3Add(nor[i2], n);
    }

    for (int r = 0; r <= SPHERE_RINGS; r++)
    {
        // Couture : la première et la dernière tranche sont au même endroit,
        // on leur donne la même normale (sinon une ligne sombre apparaît).
        int premier = IndiceSommet(r, 0), dernier = IndiceSommet(r, SPHERE_SLICES);
        nor[premier] = nor[dernier] = Vector3Add(nor[premier], nor[dernier]);
    }

    for (int i = 0; i < mesh->vertexCount; i++) nor[i] = Vector3Normalize(nor[i]);

    // Pôles : tous leurs sommets sont confondus et la déformation y est
    // symétrique, donc la normale est exactement verticale.
    for (int s = 0; s <= SPHERE_SLICES; s++)
    {
        nor[IndiceSommet(0, s)]            = (Vector3){ 0.0f, 1.0f, 0.0f };
        nor[IndiceSommet(SPHERE_RINGS, s)] = (Vector3){ 0.0f, -1.0f, 0.0f };
    }
}

bool CreerSphere(Sphere *sphere)
{
    int nSommets   = (SPHERE_RINGS + 1) * (SPHERE_SLICES + 1);   // la dernière tranche duplique la première
    int nTriangles = SPHERE_RINGS * SPHERE_SLICES * 2;

    Mesh mesh = { 0 };
    mesh.vertexCount   = nSommets;
    mesh.triangleCount = nTriangles;
    mesh.vertices  = MemAlloc((unsigned int)(nSommets * sizeof(Vector3)));
    mesh.normals   = MemAlloc((unsigned int)(nSommets * sizeof(Vector3)));
    mesh.texcoords = MemAlloc((unsigned int)(nSommets * sizeof(Vector2)));
    mesh.indices   = MemAlloc((unsigned int)(nTriangles * 3 * sizeof(unsigned short)));
    if (!mesh.vertices || !mesh.normals || !mesh.texcoords || !mesh.indices)
    {
        TraceLog(LOG_ERROR, "Allocation du mesh impossible");
        UnloadMesh(mesh);   // libère ce qui a pu être alloué
        return false;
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

    // Sphère au repos, puis envoi au GPU en mode dynamique (mis à jour à chaque frame).
    PlacerSommets(&mesh, &(Forme){ 0 });
    RecalculerNormales(&mesh);
    UploadMesh(&mesh, true);

    sphere->mesh = mesh;
    sphere->materiau = LoadMaterialDefault();
    return true;
}

void MettreAJourSphere(Sphere *sphere, const Forme *forme)
{
    Mesh *mesh = &sphere->mesh;
    PlacerSommets(mesh, forme);
    RecalculerNormales(mesh);

    // Buffers Raylib : 0 = positions, 1 = coordonnées de texture, 2 = normales.
    UpdateMeshBuffer(*mesh, 0, mesh->vertices,  mesh->vertexCount * (int)sizeof(Vector3), 0);
    UpdateMeshBuffer(*mesh, 1, mesh->texcoords, mesh->vertexCount * (int)sizeof(Vector2), 0);
    UpdateMeshBuffer(*mesh, 2, mesh->normals,   mesh->vertexCount * (int)sizeof(Vector3), 0);
}

void DessinerSphere(const Sphere *sphere, Shader shader)
{
    Material materiau = sphere->materiau;   // copie : le shader reste la propriété du rendu
    materiau.shader = shader;
    DrawMesh(sphere->mesh, materiau, MatrixIdentity());
}

void LibererSphere(Sphere *sphere)
{
    if (sphere->mesh.vertices == NULL) return;
    UnloadMesh(sphere->mesh);
    UnloadMaterial(sphere->materiau);
    *sphere = (Sphere){ 0 };
}
