#version 330

// Flou gaussien séparable : on floute dans une seule direction par passe
// (horizontale puis verticale). Deux passes 1D coûtent 9 + 9 lectures au lieu
// de 81 pour un flou 2D équivalent.

in vec2 fragTexCoord;
in vec4 fragColor;

uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec2  direction;    // (1,0) = horizontal, (0,1) = vertical
uniform vec2  tailleTexel;  // 1 / résolution de la texture floutée
uniform float etalement;    // multiplicateur de la distance entre échantillons

out vec4 finalColor;

void main()
{
    float poids[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);

    vec3 somme = texture(texture0, fragTexCoord).rgb * poids[0];
    for (int i = 1; i < 5; i++)
    {
        vec2 decalage = direction * tailleTexel * float(i) * etalement;
        somme += texture(texture0, fragTexCoord + decalage).rgb * poids[i];
        somme += texture(texture0, fragTexCoord - decalage).rgb * poids[i];
    }
    finalColor = vec4(somme, 1.0);
}
