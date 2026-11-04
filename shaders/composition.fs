#version 330

// Dernière étape : assemble l'image finale à l'écran.
//   1. anti-crénelage (FXAA) de la scène : les render textures n'ont pas de
//      MSAA, les bords de la sphère seraient en escalier ;
//   2. ajout du halo (bloom) et d'une lueur colorée derrière la sphère ;
//   3. compression douce des hautes lumières, vignette, et un très léger
//      bruit (dithering) qui supprime les bandes dans les dégradés sombres.

in vec2 fragTexCoord;
in vec4 fragColor;

uniform sampler2D texture0;      // la scène
uniform sampler2D bloom;         // le halo flouté (demi-résolution)
uniform float intensiteBloom;    // 0–1
uniform vec3  couleurFond;       // lueur colorée derrière la sphère
uniform float vignette;          // assombrissement des coins (0–1)

const float GENOU = 0.75;        // au-dessus de cette valeur, la lumière est compressée

out vec4 finalColor;

float Luminance(vec3 c)
{
    return dot(c, vec3(0.299, 0.587, 0.114));
}

// FXAA simplifié : on repère la direction d'un bord grâce aux différences de
// luminance autour du pixel, puis on moyenne quelques échantillons le long
// de ce bord (jamais en travers). Les zones sans bord ne changent pas.
vec3 AntiCrenelage(vec2 uv, vec2 texel)
{
    vec3  m  = texture(texture0, uv).rgb;
    float lM  = Luminance(m);
    float lNO = Luminance(texture(texture0, uv + vec2(-1.0, -1.0) * texel).rgb);
    float lNE = Luminance(texture(texture0, uv + vec2( 1.0, -1.0) * texel).rgb);
    float lSO = Luminance(texture(texture0, uv + vec2(-1.0,  1.0) * texel).rgb);
    float lSE = Luminance(texture(texture0, uv + vec2( 1.0,  1.0) * texel).rgb);
    float lMin = min(lM, min(min(lNO, lNE), min(lSO, lSE)));
    float lMax = max(lM, max(max(lNO, lNE), max(lSO, lSE)));

    vec2 dir = vec2(-((lNO + lNE) - (lSO + lSE)), (lNO + lSO) - (lNE + lSE));
    float reduction = max((lNO + lNE + lSO + lSE) * 0.03125, 1.0 / 128.0);
    dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + reduction), -8.0, 8.0) * texel;

    vec3 proche = 0.5 * (texture(texture0, uv - dir / 6.0).rgb + texture(texture0, uv + dir / 6.0).rgb);
    vec3 large  = 0.5 * proche + 0.25 * (texture(texture0, uv - dir / 2.0).rgb + texture(texture0, uv + dir / 2.0).rgb);
    float lLarge = Luminance(large);
    return (lLarge < lMin || lLarge > lMax) ? proche : large;
}

// Identité sous le genou, puis approche douce de 1 : le bloom peut s'ajouter
// sans que les zones vives deviennent des aplats blancs.
vec3 Compresser(vec3 c)
{
    vec3 exces = max(c - GENOU, 0.0);
    return min(c, GENOU) + (1.0 - GENOU) * (1.0 - exp(-exces / (1.0 - GENOU)));
}

void main()
{
    vec2 uv = fragTexCoord;
    vec2 taille = vec2(textureSize(texture0, 0));
    vec2 centre = uv - 0.5;
    float dist = length(centre * vec2(taille.x / taille.y, 1.0));   // distance au centre, sans déformation

    vec3 scene = AntiCrenelage(uv, 1.0 / taille);
    vec3 halo  = texture(bloom, uv).rgb * intensiteBloom;
    vec3 fond  = couleurFond * (1.0 - smoothstep(0.0, 0.85, dist));

    vec3 c = Compresser(scene + halo + fond);
    c *= 1.0 - vignette * smoothstep(0.45, 1.1, dist);

    float bruit = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
    c += (bruit - 0.5) / 255.0;

    finalColor = vec4(c, 1.0);
}
