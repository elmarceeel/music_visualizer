#version 330

// Première étape du bloom : ne garder que les zones lumineuses de la scène.
// La transition est douce (smoothstep) pour éviter un contour net autour
// des zones qui dépassent le seuil.

in vec2 fragTexCoord;
in vec4 fragColor;

uniform sampler2D texture0;
uniform vec4  colDiffuse;
uniform float seuil;      // luminance à partir de laquelle un pixel "brille"

out vec4 finalColor;

void main()
{
    vec3  c   = texture(texture0, fragTexCoord).rgb;
    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));   // luminance perçue
    float facteur = smoothstep(seuil, seuil + 0.4, lum);
    finalColor = vec4(c * facteur, 1.0);
}
