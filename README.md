# Visualiseur musical 3D

Une sphère lumineuse qui respire, se déforme, change de couleur et projette des
particules au rythme de la musique. Écrit en C avec [Raylib](https://www.raylib.com).

## Lancer

**macOS**

```bash
brew install raylib
make
./visualizer chemin/vers/morceau.mp3
```

**Linux** : installer Raylib 5.5 ([version précompilée](https://github.com/raysan5/raylib/releases)
ou compilée depuis les sources), puis :

```bash
make RAYLIB=/chemin/vers/raylib
./visualizer chemin/vers/morceau.mp3
```

**Windows** : installer [MSYS2](https://www.msys2.org), ouvrir le terminal
**MSYS2 UCRT64**, puis :

```bash
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-raylib make
cd /c/chemin/vers/music_visualizer
make
./visualizer.exe chemin/vers/morceau.mp3
```

On peut aussi lancer sans argument et **glisser un fichier** `.mp3`, `.wav` ou `.ogg` dans la fenêtre.

## Commandes

| Touche            | Action                                      |
|-------------------|---------------------------------------------|
| `Espace`          | pause / lecture                             |
| `←` `→`           | reculer / avancer de 5 s                    |
| `↑` `↓`           | volume                                      |
| `P`               | preset suivant (Nébuleuse, Magma, Aurore)   |
| `F`               | plein écran                                 |
| `H`               | afficher / masquer l'interface              |
| `Tab`             | panneau d'analyse (paramètres et spectre)   |
| `M`               | mapping brut, pour comparer avec le traduit |
| souris            | glisser pour tourner, molette pour zoomer   |

L'interface s'efface d'elle-même après quelques secondes sans toucher à rien.

## Comment ça marche

```
morceau ──► lecteur ──► analyse ──► mapping ──► sphère + effets ──► rendu ──► écran
           (capture)    (FFT)      (son→image)   (géométrie)        (bloom)
```

1. **Lecteur** : pendant la lecture, Raylib nous passe chaque bloc d'échantillons
   joué ; on le copie dans un tampon circulaire.
2. **Analyse** : à chaque image, on calcule la FFT des 2048 derniers échantillons et
   on en tire six nombres : volume (RMS), basses, médiums, aigus, centroïde spectral
   (le « timbre ») et beat. Un auto-gain et un lissage les ramènent entre 0 et 1,
   pour qu'un morceau calme et un morceau fort donnent la même énergie visuelle.
3. **Mapping** : ces nombres deviennent des choix visuels.

   | Son        | Image                                                     |
   |------------|-----------------------------------------------------------|
   | volume     | taille de la sphère, luminosité, intensité du halo        |
   | basses     | grande onde nord-sud                                      |
   | médiums    | lobes qui tournent lentement                              |
   | aigus      | petits lobes, nombre et vitesse des particules            |
   | timbre     | teinte : son sourd → début de la palette, brillant → fin  |
   | beat       | flash, onde de choc, recul de la caméra                   |

4. **Rendu** : la scène est dessinée dans une texture, puis un shader de composition
   y ajoute le halo (bloom), l'anti-crénelage, une lueur de fond et une vignette.

## Organisation du code

```
src/
  main.c        la boucle principale : se lit de haut en bas
  reglages.h    TOUS les réglages (couleurs, vitesses, tailles...) au même endroit
  lecteur.c     lecture du morceau, capture des échantillons
  analyse.c     FFT, paramètres, auto-gain, détection de beat
  mapping.c     presets et traduction son → image
  sphere.c      la sphère déformée
  effets.c      particules, étoiles, onde de choc
  rendu.c       caméra, shaders, bloom, composition
  interface.c   clavier, textes à l'écran, panneau d'analyse
shaders/        éclairage de la sphère et post-traitement (GLSL)
lib/kissfft/    la FFT (bibliothèque externe)
assets/fonts/   la police de l'interface
```

Pour changer le style, il suffit en général de modifier `src/reglages.h` (réglages
généraux) ou le tableau `PRESETS` de `src/mapping.c` (palettes), puis de relancer `make`.

## Licences

- [KISS FFT](https://github.com/mborgerding/kissfft) : BSD-3-Clause.
- Police [Outfit](https://github.com/Outfitio/Outfit-Fonts) : SIL Open Font License
  (voir `assets/fonts/OFL.txt`).
