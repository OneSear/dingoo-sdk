# Banc de mesure

Ce dossier permet de refaire les mesures et les essais de l'[analyse des performances](../ANALYSE_PERFORMANCES.md). Il suffit d'avoir Docker.

```sh
./run.sh              # tous les tests, puis comparaison avec reference/
./run.sh gfx sound    # quelques tests seulement, avec leurs résultats
./run.sh qemu         # vérifie que QEMU calcule la même chose que le simulateur
./run.sh sdk          # compile le SDK complet et l'exemple sml_sprite_demo
./run.sh gcc12        # compile les bibliothèques C du SDK avec GCC 12 et affiche ce qui bloque
./run.sh clean        # vide build/
```

La première fois, le script prépare une image Docker d'environ 900 Mo, avec les deux compilateurs. Ensuite, tous les tests prennent environ une minute.

Le SDK est monté en lecture seule : les tests ne peuvent pas le modifier. Les résultats vont dans `build/out/`, que Git ignore.

## Lire les résultats

Les lignes `ROW` se lisent ainsi : `ROW|mesure|SDK|version réécrite|rapport`. Les durées sont en cycles ; à 336 MHz, une milliseconde en compte 336 000.

Sans modification du SDK, les résultats doivent être identiques à ceux de `reference/`. Après une modification, `./run.sh` affiche chaque ligne qui a changé. Un simple déplacement du code en mémoire peut faire varier une durée de quelques pour cent.

Seul `opt_O3_unroll` peut différer sans raison : avec `-funroll-loops`, GCC 4.1.2 ne produit pas toujours le même code. Il suffit alors de recompiler, après `./run.sh clean`.

Trois tests, `bugs_sqrt`, `bugs_mixer` et `bugs_mixer_fast`, finissent exprès sur `instruction budget exceeded` : ils montrent des boucles sans fin.

Pour adopter les nouveaux résultats comme références : `cp build/out/*.txt reference/`.

## Tests

| Tests | Contenu | Parties de l'analyse |
|---|---|---|
| `string`, `string_pref30` | Fonctions mémoire | 3.1 et A.1 |
| `sizes`, `sizes_pref30` | Fonctions mémoire : petites tailles et alignements | 2.1 |
| `gfx`, `gfx_pref30` | Fonctions de dessin | 3.2 |
| `edges`, `edges_pref30` | Fonctions de dessin : bords exacts de l'image | 2.1 et 6.1 |
| `frame`, `frame_*` | Image type, profil, effet de la vitesse de la mémoire | 3.2 et A.2 |
| `opt_*` | Image type avec d'autres options de compilation ou GCC 12 | 5 et A.5 |
| `float`, `float_crt` | Nombres flottants | 3.3 |
| `float2`, `float2_crt`, `float_ieee` | Nombres flottants : valeurs extrêmes, comparées à la norme IEEE 754 | 3.3 |
| `tga` | Chargement d'une image TGA | 3.4 |
| `mad_*`, `ogg_*` | Décodage MP3 et OGG | 3.5, 4, 6.1 et A.3 |
| `fixmath`, `trig` | Virgule fixe | 3.7, 6.1 et A.4 |
| `fixmath2`, `fix_all` | Virgule fixe : valeurs extrêmes, puis toutes les racines carrées possibles | 2.1 et 3.7 |
| `sound` | Mixeur audio | 4 et A.3 |
| `sdl`, `sdl_fast`, `misc` | SDL, `malloc` et `sprintf` | 3.1, 5 et A.6 |
| `bugs`, `bugs2`, `bugs3`, `bugs_sqrt`, `bugs_mixer`, `bugs_mixer_fast`, `assert`, `clip`, `exit`, `old_memcpy` | Bugs | 6.1 et 7 |

## Contenu du dossier

- `mipsim.c` : le simulateur. Ses options et ses hypothèses sont décrites au début du fichier.
- `src/` : les programmes de test (`t_*.c`), les fonctions réécrites (`fast_*`) et ce qui remplace le firmware (`stubs*.c`).
- `pcmdiff.c`, `ieee.c` et `fixall.c` : des outils qui vérifient les sons, les nombres flottants et la virgule fixe. Ils tournent directement sur l'ordinateur, sans le simulateur.
- `patches/` : les deux correctifs de Tremor.
- `media/` : deux secondes de son synthétique, sans droits d'auteur, en MP3 et en OGG.
- `crt/` : les routines flottantes de compiler-rt 3.9, sous licence MIT ou UIUC (`crt/LICENSE.TXT`).
- `reference/` : les résultats de l'analyse.

## Pour conserver le banc longtemps

La toolchain officielle (44 Mo) n'est pas dans le dépôt : elle est téléchargée depuis l'archive de Google Code, puis contrôlée. Les autres outils viennent de Debian 12. Pour ne pas dépendre de ces sites, on peut garder une copie de l'image avec `docker save dingoo-bench -o dingoo-bench.tar`.
