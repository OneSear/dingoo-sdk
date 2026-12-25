# Banc de mesure

Ce dossier permet de refaire les mesures et les essais de l'[analyse des performances](../ANALYSE_PERFORMANCES.md). Il suffit d'avoir Docker.

```sh
./run.sh              # tous les tests, puis comparaison avec reference/
./run.sh gfx sound    # quelques tests seulement, avec leurs résultats
./run.sh qemu         # vérifie que QEMU calcule la même chose que le simulateur
./run.sh sdk          # compile tout le SDK, puis lance son application de test et ses 21 exemples
./run.sh gcc12        # compile les bibliothèques C du SDK avec GCC 12 et affiche ce qui bloque
./run.sh clean        # vide build/
```

La première fois, le script prépare une image Docker d'environ 900 Mo, avec les deux compilateurs. Ensuite, tous les tests prennent environ deux minutes avec quatre cœurs.

Chaque test est lancé deux fois : « avant », avec le SDK d'origine, puis « après », avec celui du dépôt. Chacun est compilé avec les options de ses propres Makefiles. Le script va chercher le SDK d'origine dans l'historique Git (commit `74c3184`).

Le SDK du dépôt est monté en lecture seule : les tests ne peuvent pas le modifier. Les résultats vont dans `build/out/`, que Git ignore.

## Lire les résultats

Les lignes `ROW` donnent les durées : `ROW|mesure|avant|après|rapport`. Elles sont en cycles ; à 336 MHz, une milliseconde en compte 336 000.

Les autres lignes donnent le résultat des vérifications. Quand il change d'un SDK à l'autre, il y a deux lignes, qui commencent par `avant :` et `apres :`.

Sans modification du SDK, les résultats doivent être identiques à ceux de `reference/`. Après une modification, `./run.sh` affiche chaque ligne qui a changé. Un simple déplacement du code en mémoire peut faire varier une durée de quelques pour cent.

Seul `opt_O3_unroll` peut différer sans raison : avec `-funroll-loops`, GCC 4.1.2 ne produit pas toujours le même code. Il suffit alors de recompiler, après `./run.sh clean`.

Avec le SDK d'origine, les tests `bugs_sqrt`, `bugs_mixer` et `trig` finissent exprès sur `instruction budget exceeded` : ils montrent des boucles sans fin.

Pour adopter les nouveaux résultats comme références : `cp build/out/*.txt reference/`.

## Tests

| Tests | Contenu | Parties de l'analyse |
|---|---|---|
| `string`, `string_nopref30` | Fonctions mémoire | 3.1 et A.1 |
| `sizes` | Fonctions mémoire : petites tailles et alignements | 2.1 et 3.1 |
| `gfx`, `gfx_nopref30`, `gfx_32bit` | Fonctions de dessin | 3.2 |
| `edges`, `edges_32bit`, `clip`, `bugs3` | Fonctions de dessin : bords exacts de l'image et débordements | 2.1 et 6.1 |
| `effects`, `effects_32bit` | Miroir, zoom, transparence, cercles et disques | 3.10 |
| `display` | `display_flip()` : formats, tailles, retournements et filtres | 4 et 6.1 |
| `frame`, `frame_*` | Image type, profil, effet de la vitesse de la mémoire | 3.2 et A.2 |
| `opt_*` | Image type avec d'autres options de compilation ou GCC 12 | 5 et A.5 |
| `float`, `float2`, `float_ieee` | Nombres flottants, comparés à la norme IEEE 754 | 3.3 |
| `libm`, `float_all` | Fonctions `float` de libm : durée, puis précision sur 70 millions de valeurs | 3.3 |
| `tga`, `stdio` | Images TGA et lecture de fichiers | 3.4, 4 et 6.1 |
| `resource` | Fichiers rangés dans l'application | 3.10 |
| `mad`, `mad_*`, `ogg`, `ogg_*` | Décodage MP3 et OGG | 3.5, 4, 6.1 et A.3 |
| `fixmath`, `fixmath2`, `trig` | Virgule fixe | 3.7, 6.1 et A.4 |
| `fix_all` | Virgule fixe : toutes les racines carrées possibles, tous les angles d'un tour | 2.1 et 3.7 |
| `sound`, `play`, `wav`, `bugs_mixer` | Mixeur, sortie audio et fichiers WAV | 4, 6.1 et A.3 |
| `sdl`, `slcd` | SDL : copies, remplissage, horloge et pilote vidéo | 3.1, 4, 6.1 et A.6 |
| `sdlblit`, `sdlrle`, `sdlmix` | SDL : pixels de chaque sorte de copie, surfaces RLE et mélange des sons, comparés au résultat exact | 3.8 et A.6 |
| `sdlgame`, `sdlgame_rle` | Image de jeu dessinée avec SDL, sans et avec l'option `SDL_RLEACCEL` | 3.8 et A.6 |
| `printf`, `printf_linux`, `fprintf` | Textes de `sprintf`, comparés à ceux de Linux, et longs textes de `fprintf` | 6.1 |
| `misc`, `malloc` | `malloc` et `sprintf` | 4, 6.1 et A.6 |
| `time` | Heure, date et durées | 6.1 |
| `hw` | Fréquence du processeur, réglage de la mémoire vive et DMA | 6.1 et 8 |
| `bugs`, `bugs2`, `bugs_sqrt`, `assert`, `exit`, `old_memcpy` | Autres bugs | 6.1 et 7 |
| `apps` (avec `./run.sh sdk`) | Les 21 exemples du SDK, du lancement à la fin | 2.1 et 3.9 |

Le suffixe `_nopref30` désigne le SDK compilé sans les instructions `pref 30` et `pref 4`, `_nopref4` un simulateur qui ignore `pref 4`, et `_32bit` la SML compilée avec des couleurs de 32 bits.

## Contenu du dossier

- `mipsim.c` : le simulateur. Ses options et ses hypothèses sont décrites au début du fichier.
- `src/` : les programmes de test (`t_*.c`) et ce qui remplace le firmware (`stubs*.c`, `fsys.h`).
- `src/firmware.c` : un petit firmware, qui lance les vrais fichiers `.app` et `.sim` des exemples. Il joue toujours la même partie, vérifie que la mémoire est rendue à la fin et résume les images et les sons. La dernière image de chaque exemple va dans `build/out/apps/`, au format PPM.
- `src/model.h`, `src/edges.h` et `src/exact.h` : des versions simples et lentes des fonctions du SDK, qui servent de modèle, et de quoi les comparer.
- `merge.awk` et `compare.sh` : ils réunissent les résultats des deux SDK, puis les comparent aux références.
- `pcmdiff.c`, `ieee.c`, `fixall.c` et `floatall.c` : des outils qui vérifient les sons, les nombres flottants, la virgule fixe et les fonctions `float` de libm. Ils tournent directement sur l'ordinateur, sans le simulateur.
- `media/` : deux secondes de son synthétique, sans droits d'auteur, en MP3 et en OGG.
- `reference/` : les résultats de l'analyse.
- `crt/`, `patches/`, `src/fast_*` et `src/old_memcpy.inc` : les premiers essais. Leur contenu est passé dans le SDK et le banc ne s'en sert plus.

## Pour conserver le banc longtemps

La toolchain officielle (44 Mo) n'est pas dans le dépôt : elle est téléchargée depuis l'archive de Google Code, puis contrôlée. Les autres outils viennent de Debian 12. Pour ne pas dépendre de ces sites, on peut garder une copie de l'image avec `docker save dingoo-bench -o dingoo-bench.tar`.
