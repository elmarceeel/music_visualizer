#version 330

// Vertex shader de la sphère.
// Il transmet au fragment shader la position dans le monde, la normale
// (recalculée sur le CPU à chaque frame) et la coordonnée de texture, dont la
// composante x contient la valeur de déformation du sommet (voir main.c,
// fonction MettreAJourSphere). Les noms des attributs et des uniforms sont ceux
// de Raylib, ce qui permet d'utiliser DrawModel sans rien configurer d'autre.

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;

uniform mat4 mvp;        // modèle × vue × projection
uniform mat4 matModel;   // matrice modèle (position dans le monde)
uniform mat4 matNormal;  // transposée de l'inverse de matModel (pour les normales)

out vec3 fragPosition;
out vec2 fragTexCoord;
out vec3 fragNormal;

void main()
{
    fragPosition = vec3(matModel * vec4(vertexPosition, 1.0));
    fragTexCoord = vertexTexCoord;
    fragNormal   = normalize(vec3(matNormal * vec4(vertexNormal, 0.0)));
    gl_Position  = mvp * vec4(vertexPosition, 1.0);
}
