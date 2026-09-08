#version 330

// Fragment shader de la sphère : éclairage à deux lumières (une clé blanche,
// une contre-lumière colorée), halo de Fresnel sur les bords, lignes de niveau
// tracées à partir de la déformation, flash sur un beat.

in vec3 fragPosition;
in vec2 fragTexCoord;   // x = déformation du sommet (interpolée)
in vec3 fragNormal;

uniform sampler2D texture0;   // texture par défaut de Raylib (blanche 1×1)
uniform vec4  colDiffuse;     // teinte du matériau (blanc)

uniform vec3  viewPos;        // position de la caméra
uniform vec3  couleurBase;    // couleur principale (HSV -> RGB, calculée en C)
uniform vec3  couleurContre;  // couleur de la contre-lumière (dépend du preset)
uniform float densiteLignes;  // nombre de lignes de niveau par unité de déformation
uniform float flash;          // blanc ajouté sur un beat

const float FRESNEL = 1.3;    // force du halo sur les bords

out vec4 finalColor;

void main()
{
    vec3 N = normalize(fragNormal);
    vec3 V = normalize(viewPos - fragPosition);

    // Deux lumières directionnelles fixes : une clé en haut à droite,
    // une contre-lumière en bas à gauche derrière la sphère.
    vec3 dirCle    = normalize(vec3(0.6, 1.0, 0.5));
    vec3 dirContre = normalize(vec3(-0.7, -0.4, -0.6));
    float diffuse = max(dot(N, dirCle), 0.0);
    float contre  = max(dot(N, dirContre), 0.0);

    // Petit reflet spéculaire pour donner du volume.
    vec3  H          = normalize(dirCle + V);
    float speculaire = pow(max(dot(N, H), 0.0), 32.0) * 0.35;

    // Fresnel : les bords (normale perpendiculaire au regard) s'illuminent.
    float fresnel = pow(1.0 - max(dot(N, V), 0.0), 3.0) * FRESNEL;

    vec3 couleur = couleurBase * (0.12 + 0.88 * diffuse)
                 + couleurContre * contre * 0.7
                 + couleurBase * fresnel
                 + vec3(speculaire);

    // Lignes de niveau : on découpe la déformation en tranches régulières et
    // on ne garde qu'un trait fin au début de chaque tranche.
    float lignes = fract(fragTexCoord.x * densiteLignes);
    float trait  = smoothstep(0.0, 0.05, lignes) * smoothstep(0.1, 0.05, lignes);
    couleur += trait * (couleurBase * 0.8 + 0.3);

    couleur += vec3(flash);

    finalColor = vec4(couleur, 1.0) * colDiffuse * texture(texture0, fragTexCoord);
}
