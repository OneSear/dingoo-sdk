# Analyse des performances du SDK Dingoo A320

*Analyse du 24 décembre 2026, branche `master`, commit `74c3184`. Les chemins de fichiers partent de `dingoo_sdk/`. Vérifiée et corrigée le 25 décembre 2026, sur la branche `v2`.*

Ce document rassemble tout ce que l'analyse a révélé, des points majeurs aux simples détails. À cette date, le code du SDK n'avait pas été modifié. Depuis, seuls trois bugs du mixeur audio ont été corrigés (voir [6.1](#61-confirmés-par-lexécution)).

## Sommaire

1. [L'essentiel](#1-lessentiel)
2. [Méthode et fiabilité](#2-méthode-et-fiabilité)
3. [Améliorations prioritaires](#3-améliorations-prioritaires)
4. [Gains secondaires](#4-gains-secondaires)
5. [Ce qui ne sert à rien](#5-ce-qui-ne-sert-à-rien)
6. [Bugs](#6-bugs)
7. [Pourquoi `memcpy` est resté lent](#7-pourquoi-memcpy-est-resté-lent)
8. [Pistes non mesurées](#8-pistes-non-mesurées)
9. [Ordre conseillé](#9-ordre-conseillé)
10. [Annexe A. Mesures détaillées](#annexe-a-mesures-détaillées)
11. [Annexe B. Refaire les mesures](#annexe-b-refaire-les-mesures)
12. [Annexe C. Ce qui n'a pas été analysé](#annexe-c-ce-qui-na-pas-été-analysé)
13. [Annexe D. Sources](#annexe-d-sources)

## 1. L'essentiel

Les applications créées avec ce SDK peuvent devenir nettement plus rapides. Ce qui les freine n'est ni le compilateur ni ses options, mais le SDK lui-même : il copie la mémoire octet par octet et dessine pixel par pixel.

Le gain a été mesuré sur une image de jeu type, dessinée avec SML, la bibliothèque maison du SDK (affichage, sprites, son, manette). Cette image réunit un fond plein écran, 30 sprites, 40 tuiles, 6 rectangles et 4 lignes de texte.

| Version | Temps processeur par image |
|---|---:|
| SDK actuel | 21,4 ms |
| Dessin par lignes et copies par mots | 5,7 ms |
| Idem, sans la recopie finale vers l'écran | 3,9 ms |
| Idem, avec l'instruction `pref 30` (à valider sur console) | 3,5 ms |

À 60 images par seconde, on dispose de 16,7 ms par image. Aujourd'hui, le dessin seul dépasse cette durée.

Sept améliorations sont prioritaires :

| Partie | Amélioration | Gain mesuré | Risque |
|---|---|---|---|
| 3.1 | Copier et remplir la mémoire par mots de 32 bits | ×8 à ×10 en cache, ×2,2 sur une image entière | faible |
| 3.2 | Dessiner par lignes entières | fond ×5,3, sprites ×7,1, tuiles ×13,3, texte ×3,7 | faible |
| 3.3 | Changer l'émulation des nombres flottants | ×1,8 à ×7,9 selon l'opération | faible |
| 3.4 | Lire les images TGA ligne par ligne | 483 appels au firmware au lieu de 460 825 | faible |
| 3.5 | Activer l'instruction `madd` dans libmad | décodage MP3 : −26 % | très faible |
| 3.6 | Afficher sans recopier l'image | 1,8 ms par image | à valider sur console |
| 3.7 | Réécrire `fix16_sqrt()` et `fix16_sin()` | ×3,5 et ×6,3 | faible |

L'analyse a aussi révélé plus de quarante bugs, détaillés dans la [partie 6](#6-bugs). Les plus gênants :

- `fix16_atan()`, `fix16_asin()`, `fix16_acos()` et `fix16_atan2()` donnent des résultats faux ;
- un son WAV stéréo s'arrêtait à la moitié et pouvait bloquer le mixeur pour de bon (corrigé) ;
- `display_flip()`, `gfx_rect_draw()`, `gfx_line_draw()` et `gfx_tri_draw()` écrivent parfois hors du framebuffer ;
- `memalign()` peut renvoyer un pointeur invalide ;
- à la fermeture de chaque application, le SDK libère 256 pointeurs jamais initialisés.

**Principale réserve : rien n'a encore tourné sur une vraie console.** Toutes les durées viennent d'un simulateur.

## 2. Méthode et fiabilité

### 2.1 Mesures

- Le code du SDK a été compilé avec la toolchain officielle (GCC 4.1.2) et les options de ses Makefiles.
- Il a ensuite tourné dans `mipsim`, un simulateur écrit pour cette analyse et conservé dans le dossier [`bench/`](bench/README.md). Celui-ci compte les cycles d'après le manuel du JZ4740 : durée des instructions, caches, prédiction de branchement.
- Les résultats produits (pixels, sons, textes) sont identiques à ceux de QEMU sur tous les programmes comparés. Cela valide les calculs, pas les durées.
- Les durées en millisecondes supposent un processeur à 336 MHz, sa fréquence au démarrage.
- Les fonctions réécrites pour ces essais ont été comparées à celles du SDK, ou à un résultat exact. Il n'y a aucun écart, sauf dans de rares cas pour les nombres flottants (voir [3.3](#33-accélérer-les-nombres-flottants)) et la racine carrée (voir [3.7](#37-réécrire-fix16_sqrt-et-fix16_sin)) :
  - mémoire : 1 500 essais aléatoires pour chacune des quatre familles de fonctions, puis 78 592 essais sur les petites tailles et tous les alignements ;
  - dessin : 1 400 dessins aléatoires, dont certains débordent de l'écran, puis 38 088 autour des bords exacts d'une petite image ;
  - son : 60 mixages ;
  - virgule fixe : plus de 200 millions de divisions et toutes les racines carrées possibles ;
  - nombres flottants : 2 048 calculs, puis 60 528 autres comparés à la norme IEEE 754 ;
  - images TGA : une seule image.

### 2.2 Niveaux de preuve

| Mention | Signification |
|---|---|
| Mesuré | Nombre de cycles ou d'appels relevé dans le simulateur |
| Exécuté | Comportement constaté en faisant tourner le code du SDK |
| Lu | Constat tiré de la lecture du code, sans exécution |
| Déduit | Conclusion logique qui reste à confirmer |

### 2.3 Limites

- **Mémoire vive.** Sa vitesse réelle est la plus grande inconnue. Le simulateur suppose 40 cycles pour charger une ligne de cache et 36 pour la réécrire. Selon l'hypothèse retenue, le gain total sur l'image type va de ×2,6 à ×4,7, ou de ×3,9 à ×6,9 sans la recopie finale.
- **Image type.** Elle est artificielle. Le gain porte sur le dessin, pas sur la logique du jeu.
- **Fréquence.** Les sources ne s'accordent pas sur la fréquence nominale du processeur : 336, 360 ou 400 MHz.
- **Audio.** Les décodeurs ont été mesurés sur deux secondes de son stéréo à 44,1 kHz.
- **Applications existantes.** Les bibliothèques du SDK sont statiques. Il faut donc recompiler une application pour qu'elle profite des améliorations.
- **Gemei A330.** Cette console, équipée d'un autre processeur (CC1800, de type ARM), partage une partie du code. Toute modification doit rester compatible avec elle.

## 3. Améliorations prioritaires

### 3.1 Copier et remplir la mémoire par mots

**Constat.** Au lancement de chaque application, `dl_patch()` remplace les fonctions `memcpy` et `memset` du firmware par celles du SDK (`src/libc/entry_point.c:141`). Or ces dernières traitent un octet à la fois (`src/libc/string.c:261` et `:337`). Copier un octet coûte ainsi 6 instructions et environ 6 cycles. `memmove`, `memcmp` et `strlen` ont le même défaut.

SDL est touchée elle aussi, car `SDL_memcpy` n'est qu'un autre nom de `memcpy`. Les copies opaques, les sprites RLE et le curseur passent par là.

**Correction.** Aligner la destination, puis copier huit mots par tour de boucle. Si la source n'est pas alignée, les instructions `lwl` et `lwr` s'en chargent. La copie doit toujours progresser vers l'avant : `memmove` en dépend quand les deux zones se chevauchent.

**Gain mesuré**, en cycles :

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| `memcpy`, une image (153 600 octets) | 1 305 882 | 603 745 | ×2,2 |
| `memcpy`, 4 096 octets en cache | 24 687 | 2 943 | ×8,4 |
| `memset`, 4 096 octets en cache | 16 457 | 1 660 | ×9,9 |
| Copie SDL opaque, 320×240 | 1 315 030 | 611 796 | ×2,1 |
| Copie SDL opaque, 32×32 | 13 392 | 3 184 | ×4,2 |

**Points de vigilance.**

- Pour 8 octets, la nouvelle version est un peu plus lente : 138 cycles contre 119. Les très petites copies méritent un traitement à part.
- L'instruction `pref 30` réserve une ligne de cache sans la lire en mémoire. Elle accélère les gros blocs (remplissage d'une image : ×5,0 au lieu de ×2,3), mais ralentit les petits (tuile de 32×32 : 5 020 cycles au lieu de 2 928). Elle est à proscrire quand les deux zones se chevauchent à moins de 32 octets d'écart. Enfin, comme certains processeurs MIPS lui donnent un autre sens, il faut la valider sur console. Un indice est favorable : sur l'A320, le noyau OpenDingux s'en sert déjà pour effacer et copier ses pages de mémoire.

### 3.2 Dessiner par lignes

**Constat.** Les fonctions de dessin recalculent l'adresse et revérifient les bords de l'écran à chaque pixel. Les sprites ont beau être stockés par segments (RLE), `sprite_draw()` appelle `gfx_point_draw()` pour chacun de leurs pixels.

Sur l'image type, le temps se répartit ainsi : `gfx_tex_draw()` 68,7 %, `gfx_point_draw()` 13,1 %, `display_flip()` 8,4 %, `sprite_draw()` 6,8 %, `gfx_font_print()` 2,1 % et `gfx_rect_fill_draw()` 0,8 %.

**Correction.** Découper la zone à dessiner une seule fois, avant la boucle, puis copier ou remplir des lignes entières.

**Gain mesuré**, en cycles :

| Dessin | Emplacement | Avant | Après | Gain |
|---|---|---:|---:|---:|
| Fond 320×240 | `src/sml/graphics.c:785` | 3 236 287 | 608 714 | ×5,3 |
| Tuile 32×32 | `src/sml/graphics.c:785` | 39 008 | 2 928 | ×13,3 |
| Sprite 32×32, en forme de disque | `src/sml/sprite.c:258` | 45 071 | 6 342 | ×7,1 |
| Rectangle plein 100×50 | `src/sml/graphics.c:541` | 86 065 | 5 511 | ×15,6 |
| Texte, 13 caractères 8×8 | `src/sml/graphics.c:894` | 33 707 | 9 007 | ×3,7 |

### 3.3 Accélérer les nombres flottants

**Constat.** Le processeur n'a pas d'unité de calcul flottant. Chaque opération sur un `float` ou un `double` appelle donc une routine logicielle (soft-float). Celles de GCC 4.1.2 sont génériques et lentes.

**Correction.** Les remplacer par celles de compiler-rt, issues de LLVM (double licence MIT et UIUC). Elles se compilent avec le GCC du SDK. Le plus simple serait de les substituer dans `lib/libgcc.a`, que le script `install` recopie depuis la toolchain : les applications n'auraient rien à changer (déduit).

**Gain mesuré**, en cycles par opération :

| Opération | GCC 4.1.2 | compiler-rt | Gain |
|---|---:|---:|---:|
| `float` : multiplication | 225 | 67 | ×3,4 |
| `float` : addition | 245 | 96 | ×2,6 |
| `float` : division | 484 | 160 | ×3,0 |
| `float` : comparaison | 138 | 33 | ×4,2 |
| Conversion de `float` en `int` | 74 | 38 | ×1,9 |
| Conversion de `int` en `float` | 214 | 27 | ×7,9 |
| `double` : multiplication | 418 | 220 | ×1,9 |
| `double` : addition | 325 | 185 | ×1,8 |

**Points de vigilance.** Les 60 528 calculs comparés à la norme IEEE 754 comprennent les valeurs extrêmes : zéros signés, infinis, NaN, nombres minuscules. Deux différences sont apparues.

- **Résultats minuscules**, sous 10⁻³⁸ environ en `float` et 10⁻³⁰⁸ en `double`. La division de compiler-rt renvoie 0 au lieu du bon résultat. À l'inverse, sa multiplication est exacte, alors que celle de GCC 4.1.2 se trompe parfois sur le dernier bit.
- **Conversion en `int` de NaN ou d'un nombre trop grand.** Le C ne définit pas ce cas, et les deux bibliothèques ne renvoient pas toujours la même valeur. Une application qui en dépend changerait de comportement.

La virgule fixe garde l'avantage dans les boucles critiques. Une multiplication `float` coûte aujourd'hui près de dix fois plus cher qu'un appel à `fix16_mul()` (environ 23 cycles). Après correction, elle resterait près de trois fois plus chère.

### 3.4 Lire les images TGA ligne par ligne

**Constat.** Le chargement d'une image lit chaque pixel avec trois appels à `fread()` d'un octet (`src/sml/graphics.c:102`). Comme `fread()` n'a pas de buffer (`src/libc/stdio.c:297`), chacun de ces appels en déclenche deux vers le firmware. Une image de 320×240 en demande ainsi 460 825.

**Correction.** Lire l'en-tête de 18 octets d'un seul coup, puis une ligne complète à la fois.

**Gain mesuré.** On passe à 483 appels, et le temps processeur descend de 89 à 5,8 ms. Le coût réel du firmware et de la carte mémoire s'y ajoute : le simulateur ne le connaît pas.

Le dépôt contient un précédent. Le commit `88bcc55` a regroupé les écritures lors de l'enregistrement d'un TGA. D'après son message, l'opération est passée d'une minute à environ cinq secondes sur la Gemei A330.

### 3.5 Activer `madd` dans libmad

**Constat.** Le décodeur MP3 enchaîne une multiplication et une addition là où le processeur sait faire les deux en une instruction, `madd`. Le code existe, mais l'option qui l'active manque dans `src/libmad/Makefile:15`.

**Correction.** Ajouter `-DHAVE_MADD_ASM` à `MAD_OPTS`.

**Gain mesuré**, sur un MP3 à 128 kbit/s :

| Réglage | Cycles par trame | Part du processeur | Écart maximal sur le son |
|---|---:|---:|---:|
| Réglage actuel | 1 211 069 | 13,8 % | – |
| `-DHAVE_MADD_ASM` | 901 443 | 10,3 % | 1 sur 32 767 |
| `-DHAVE_MADD_ASM -O2` | 885 765 | 10,1 % | 1 sur 32 767 |
| `-DHAVE_MADD_ASM -DOPT_SPEED` | 710 926 | 8,1 % | 2 sur 32 767 |

Ces écarts sont inaudibles. La dernière ligne remplace `-DOPT_ACCURACY` par `-DOPT_SPEED`.

**Portée.** Seules les applications qui appellent libmad directement en profiteront. SDL_mixer est compilé sans le MP3 (`src/SDL/Makefile:50`), et aucun exemple du SDK n'utilise libmad.

### 3.6 Afficher sans recopier l'image

**Constat.** À chaque affichage, `display_flip()` recopie les 153 600 octets de l'image dans le framebuffer (`src/sml/display.c:377`). Cette recopie prend 1,8 ms, soit 10,8 % du processeur à 60 images par seconde.

**Correction.** Dessiner directement dans la mémoire de l'écran, en alternant deux buffers (page flip). `gfx_render_target_swap()` s'y prête déjà, car elle récupère l'adresse renvoyée par `display_flip()`. Le pilote vidéo de SDL fonctionne ainsi depuis le commit `ea5c930`.

**Points de vigilance.**

- On ignore si `_lcd_get_frame()`, fournie par le firmware, donne tour à tour deux adresses différentes. Si ce n'est pas le cas, il faudra piloter le DMA soi-même, comme le fait SDL.
- Ce mode doit rester facultatif. Après un échange, le buffer de dessin contient l'avant-dernière image : une application qui ne redessine pas tout l'écran s'afficherait mal.

### 3.7 Réécrire `fix16_sqrt()` et `fix16_sin()`

**Constat.** `fix16_sqrt()` calcule en 64 bits sur un processeur 32 bits (`src/sml/fixmath.c:220`). `fix16_sin()` déroule toute une série de calculs dès que l'angle n'est pas dans son cache (`src/sml/fixmath.c:113`).

**Correction.** Extraire la racine carrée en 32 bits, en deux passes. Pour le sinus, utiliser une table de 1 025 valeurs (4 Ko) avec interpolation. Les caches actuels de ces deux fonctions, soit 64 Ko, deviennent alors inutiles.

**Gain mesuré :**

| Fonction | Gain | Précision |
|---|---:|---|
| `fix16_sqrt()` | ×3,5 | résultats identiques, sauf 0,0065 % des valeurs |
| `fix16_sin()`, nouveaux angles | ×6,3 | erreur maximale ramenée de 409 à 2 (en 1/65 536), sur tous les angles de −π à π |
| `fix16_sin()`, angles déjà calculés | ×1,9 | idem |

**Point de vigilance.** La nouvelle racine carrée a été comparée au résultat exact pour chaque valeur possible. Sur 2 147 483 648, 139 482 donnent 1/65 536 de moins, toutes au-dessus de 16 513. L'erreur vient d'une constante de `n_sqrt()`, dans `bench/src/fast_fix.h` : avec `0x4000` au lieu de `0x8000` dans la soustraction, tous les résultats deviennent exacts (essayé), sans rien changer à la durée.

## 4. Gains secondaires

| Sujet | Constat et correction | Effet | Preuve |
|---|---|---|---|
| Mixeur audio, `src/sml/sound.c:66` | Relit ses variables globales à chaque valeur traitée. Il suffit de les garder dans des variables locales. | 8 voies stéréo : 2,5 % du processeur au lieu de 5,1 % | mesuré |
| Décodage OGG (Tremor), `src/tremor/misc.h:53` | `MULT32` passe par une union de 64 bits. Deux instructions assembleur suffisent : `mult` et `mfhi`. | −19 %, son identique au bit près | mesuré |
| `memmove`, `memcmp` et `strlen` | Octet par octet, comme `memcpy`. À traiter par mots. | ×9,5, ×3,9 et ×2,2 | mesuré |
| `fix16_div()` | Division en 64 bits. Mieux vaut s'appuyer sur l'instruction `divu`. | ×1,5, résultats identiques | mesuré |
| Affichage de nombres à virgule | `sprintf("%.2f")` calcule en `double` émulé. Préférer les entiers pour ce qui change à chaque image. | 37 352 cycles (0,11 ms), contre 3 102 pour `"%d"` | mesuré |
| `SDL_GetTicks()` | Formule en `double`, à passer en entiers. | 105 cycles au lieu de 1 656, sensible seulement dans une boucle d'attente | mesuré |
| `fgetc()` et `fgets()`, `src/libc/stdio.c:543` | Deux appels au firmware par caractère lu. Il faudrait un buffer de lecture. | non chiffré | lu |
| Caches de `src/sml/fixmath.c` | 96 Ko de tables, soit six fois le cache de données du processeur. Elles en chassent les autres données. | non chiffré | déduit |
| Étirement filtré, `src/sml/display.c:89` | Table de 64 Ko, soit quatre fois le cache de données. Elle n'est libérée qu'à la fermeture de l'application. | non chiffré | déduit |
| Latence du mixeur, `src/sml/sound.c:26` | Trois buffers de 43 ms : un son peut sortir avec plus d'un dixième de seconde de retard. Des buffers plus courts réduiraient ce délai. | meilleure réactivité | déduit |
| Pilote vidéo de SDL | Avant chaque affichage, il attend la fin du transfert précédent sans rendre la main. Si l'application ne met à jour qu'une partie de l'écran, il recopie en plus les pixels un par un. Mieux vaut donc toujours mettre à jour l'écran entier. | non chiffré | lu |
| `dma_wait()`, `src/jz4740/dma.c:24` | Attend par pas de 10 ms : c'est trop long pour une copie courte. Plus rien ne s'en sert aujourd'hui dans le SDK. | non chiffré | lu |

## 5. Ce qui ne sert à rien

Ces pistes semblaient prometteuses, mais les mesures les ont écartées :

| Piste | Résultat |
|---|---|
| `-O2` au lieu de `-O3` | identique à 0,02 % près |
| `-mtune=4kc` | identique |
| `-funroll-loops` | 0,3 à 0,7 % plus lent, et `graphics.o` grossit de 60 % |
| `-Os` | 4 % plus rapide avec le code actuel, mais 3 % plus lent une fois le dessin réécrit |
| Intégrer `fix16_mul()` à l'appelant (inlining) | ×1,09 seulement |
| Alléger le suivi des blocs de `malloc` | 140 à 307 cycles pour une allocation et une libération, jusqu'à 1 000 blocs en mémoire |
| Remplacer la boucle de `display_flip()` par un `memcpy` rapide | aucun gain, car c'est la mémoire vive qui limite (×1,3 avec `pref 30`) |
| Retirer `-D_DEBUG` | aucun effet, car rien dans le SDK n'en dépend (lu) |

**Changer de compilateur** rapporte un peu, mais bien moins que la réécriture des boucles. Avec GCC 12, le temps baisse de 11 % sur l'image type et d'environ 25 % sur le décodage OGG. Une fois le dessin réécrit, le gain sur l'image tombe à 2 %. Les bibliothèques C du SDK se compilent sans option supplémentaire, à deux réserves près (vérifié avec `bench/run.sh gcc12`) :

- garder `-fno-builtin`, déjà présente dans les Makefiles. Sans elle, GCC 12 remplace la boucle de `memset` par un appel à `memset`, qui s'appelle alors elle-même sans fin ;
- réécrire l'assembleur de libmad (`src/libmad/fixed.h:307`), dont la syntaxe n'est plus acceptée.

**À l'inverse, plusieurs parties sont déjà bien écrites** et n'ont pas besoin de retouche :

- `gfx_render_target_clear()` et `display_clear()` écrivent par mots ;
- les lignes horizontales et verticales sont tracées efficacement ;
- le pilote de SDL utilise deux buffers et le DMA en plein écran ;
- `wav_load()` lit les données audio en un seul appel ;
- `gfx_tex_save_tga()` prépare le fichier en mémoire avant de l'écrire.

## 6. Bugs

Sauf les trois bugs du mixeur marqués « Corrigé », tous sont encore dans le SDK.

### 6.1 Confirmés par l'exécution

**Calculs en virgule fixe** (`src/sml/fixmath.c`)

| Fonction | Problème | Cause |
|---|---|---|
| `fix16_atan()`, ligne 193 | Renvoie 0 au-delà de 0,45. En dessous, l'erreur grandit avec la valeur : +11 % pour 0,4. Pour −1, elle renvoie −1,88 au lieu de −0,79. | `1` écrit à la place de `fix16_one`, division entière sans décalage, termes de la série tous additionnés alors que leurs signes devraient alterner |
| `fix16_asin()`, ligne 152 | Renvoie toujours 0. | `1` écrit à la place de `fix16_one` |
| `fix16_acos()`, ligne 162 | Renvoie toujours π/2. | S'appuie sur `fix16_asin()` |
| `fix16_atan2()`, ligne 203 | Se trompe de quadrant, en plus des erreurs de `fix16_atan()`. Pour y = 0 et x = 1, elle donne π au lieu de 0. | Teste le signe de `inY` au lieu de celui de `inX` |
| `fix16_sqrt()`, ligne 220 | Boucle sans fin si la valeur est négative. | Signe non vérifié |

**Affichage** (`src/sml/`)

| Fonction | Problème | Cause |
|---|---|---|
| `display_flip()`, `display.c:377` | Ne remplit que la moitié de l'écran en CLUT8, le quart en CLUT4. GRAY8, RGB332, RGBA2222 et GRAY4 passent par le même code. | Fin de l'écran calculée d'après la taille de l'image source |
| `display_flip()`, `display.c:377` | Écrit hors du framebuffer : 76 800 octets en RGB888, 153 600 en RGBA8888, 460 800 lors d'une réduction filtrée de 640×480. | Même cause |
| Tables RGBA2222 et RGBA4444, `display.c:158` et `:196` | Leurs valeurs sont fausses et atterrissent dans la table d'un autre format. Si ce format n'est pas utilisé, l'écriture commence à l'adresse 0. | Mauvais indices, accolades oubliées |
| `DISPLAY_HFLIP`, `DISPLAY_VFLIP` et `DISPLAY_ROTATE` | `display_create()` les accepte, mais `display_flip()` n'affiche rien et renvoie `NULL`. Il en va de même pour une image d'une autre taille que l'écran, sauf en RGB565 avec `DISPLAY_STRETCH`. Combinés à ce dernier, les trois modes sont ignorés : l'image s'affiche sans être retournée ni tournée. | Modes prévus, mais jamais codés |
| `gfx_rect_draw()`, `graphics.c:511` | Écrit hors du framebuffer si le rectangle dépasse en haut ou en bas : 27 appels sur 300 lors d'un essai aléatoire. | Bords haut et bas non vérifiés |
| `gfx_line_draw()` et `gfx_tri_draw()`, `graphics.c:476` et `:480` | Écrivent sous le framebuffer quand une ligne finit exactement à y = 240 : 159 pixels pour une ligne de (0, 239) à (319, 240). Quand elle finit à x = 320, quelques pixels réapparaissent sur le bord gauche de l'écran. | Seconde extrémité comparée avec `>` au lieu de `>=` |
| `gfx_tri_fill_draw()`, `graphics.c:589` | Ne dessine rien si les trois sommets sortent de l'écran en largeur, ou tous les trois en hauteur, même quand le triangle recouvre l'écran. C'est le cas de (−10, −10), (700, −10) et (−10, 500). | Le côté par lequel chaque sommet sort n'est pas pris en compte |
| `gfx_rect_draw()`, `graphics.c:531` | Perd ses deux côtés verticaux quand y vaut −2 ou moins. | Numéro de ligne non signé |
| `gfx_rect_draw()` et `gfx_rect_fill_draw()`, `graphics.c:512` et `:542` | Un rectangle de largeur ou de hauteur négative peut disparaître alors qu'il est en partie visible. | Bords de l'écran vérifiés avant de redresser le rectangle |
| `gfx_render_target_swap()`, `graphics.c:85` | Après une image refusée par `display_flip()` (modes ci-dessus), les dessins suivants commencent à l'adresse 0. | `NULL` non vérifié |
| `gfx_font_delete()`, `graphics.c:842` | Ne libère jamais l'image de la police (fuite de mémoire). | Condition inversée |
| `gfx_font_print()`, `graphics.c:894` | Un caractère qui dépasse en haut ou à gauche disparaît entièrement au lieu d'être coupé. | Coordonnées négatives converties en entiers non signés |
| Chargement TGA, `graphics.c:102` | Image fausse si le fichier contient un champ d'identification ou des pixels de 32 bits. | Champs lus, puis ignorés. La compression n'est pas vérifiée non plus. |

Les autres fonctions de dessin (textures, sprites, texte, rectangles et triangles pleins) n'ont montré aucun débordement, même aux bords exacts de l'écran.

**Son**

| Fonction | Problème | Cause |
|---|---|---|
| Mixeur, `src/sml/sound.c:73` | **Corrigé.** Un WAV stéréo s'arrêtait à la moitié. L'exemple `sml_mixer_demo` était concerné. | `wav_load()` compte des paires gauche-droite, le mixeur des valeurs isolées |
| Mixeur, `src/sml/sound.c:77` | **Corrigé.** Boucle sans fin quand un son stéréo, avec un nombre impair de paires gauche-droite, se terminait pendant qu'un son mono jouait sur une voie suivante. `sound_play()` et `sound_stop()` se bloquaient ensuite à leur tour (déduit). Le fichier `test.wav` de `sml_mixer_demo` compte justement 62 399 paires. | Il restait une seule place dans le buffer, alors que chaque valeur mono en demande deux |
| Mixeur, `src/sml/sound.c:89` | **Corrigé.** Joué en boucle, un tel son échangeait la gauche et la droite à chaque tour. | Même confusion entre paires et valeurs |
| `mtaudio_init()`, `src/sml/mtaudio.c:56` | Si l'on ouvre la sortie à 44 100 Hz, puis que l'on envoie un buffer à 48 000 Hz, elle reste à 44 100 Hz : le son est ralenti. | Fréquence demandée jamais mémorisée |
| Tremor en flux, `src/tremor/vorbisfile.c:960` | `ov_read()` renvoie 0 dès le premier appel quand la source ne permet pas de revenir en arrière. | `_ov_open2()` ne passe pas à l'état `STREAMSET`. Une variable `ret` déclarée deux fois (ligne 874) masque ensuite l'erreur. Ces deux points corrigés, le décodage est parfait. |

Une seule ligne corrige les trois bugs du mixeur : `sound_play()` multiplie maintenant `sample_count` par le nombre de canaux (`src/sml/sound.c:249`). Une application qui contournait le bug en doublant elle-même `sample_count` doit donc cesser de le faire, sinon le mixeur lirait après la fin du son.

**Mémoire et système**

| Fonction | Problème | Cause |
|---|---|---|
| `memalign()`, `src/libc/malloc.c:252` | Renvoie un pointeur invalide (`0x1f` lors de l'essai) quand le firmware fournit une adresse non alignée. | Masque `(align - 1)` au lieu de `~(align - 1)` |
| `free()` après `memalign()`, `malloc.c:217` | Transmet au firmware l'adresse d'une table interne au lieu de celle du bloc. | `tempAlign` utilisé à la place de `tempAlign->real` |
| Fermeture de toute application, `malloc.c:158` | Transmet au firmware 256 pointeurs jamais initialisés, avec un risque de plantage (déduit). | Champ `real` oublié dans `_align_block_create()` |
| `memset()`, `src/libc/string.c:337` | Ne fait rien et renvoie `NULL` si la valeur sort de l'intervalle −128 à 255. | La norme C demande de la convertir en `unsigned char` |
| `memcmp()`, `src/libc/uclibc_memcmp.c:10` | Se trompe de signe quand un seul des deux octets comparés dépasse 127. | Comparaison en `char` signé |
| `strstr()`, `src/libc/string.c:57` | Quand le texte cherché est vide, renvoie la fin de la chaîne au lieu de son début. | Longueur de la chaîne ajoutée à tort |
| `assert()`, `src/libc/assert.h:12` | Une application qui l'utilise sans définir `NDEBUG` échoue à l'édition de liens. | `_app_name` déclarée, mais définie nulle part |
| `clock()`, `src/libc/time.c:4` | Repasse à zéro toutes les 71 min 35 s. `timer_total()` a la même limite, mais pas `timer_delta()` (lu). | Dépassement de capacité sur 32 bits |
| `gettimeofday()`, `src/libc/sys_time.c:5` | Microsecondes fausses, parfois négatives, dès que l'horloge système dépasse 35 min 47 s. | Dépassement de capacité sur 32 bits |
| `emc_sdram_refresh_set()`, `src/jz4740/emc.c:32` | Programme toujours le diviseur 0 qui, d'après le manuel, coupe l'horloge de rafraîchissement de la mémoire. L'effet réel reste inconnu : selon un commentaire du même fichier, un registre voisin refuse les écritures. | Diviseur calculé, mais jamais utilisé |

**Code désactivé**

| Fonction | Problème | Cause |
|---|---|---|
| Copie 16 bits de `memcpy`, en commentaire, `string.c:309` | Sur une taille impaire, oublie le dernier octet et en écrit un de trop. | Indice faux |
| `_memcpy_fast()`, `src/libc/memcpy.c` | Copie à l'envers : écrase la source et laisse la destination intacte. | Opérandes inversés dans l'assembleur, registres modifiés non déclarés |

### 6.2 Relevés à la lecture

Ces points n'ont pas été vérifiés par l'exécution.

- **`realloc()` sur un bloc aligné** recopie toujours l'ancienne taille : si la nouvelle est plus petite, la copie déborde du bloc (`src/libc/malloc.c:195`).
- **`SDL_SetVideoMode()`**, appelée une seconde fois, peut libérer la mémoire d'écran du firmware au lieu du buffer de SDL. Les deux sont échangés à chaque image plein écran (`src/SDL/src/video/slcd/SDL_slcd_video.c:206` et `:400`).
- **Le mixeur** contient deux attentes que ses auteurs signalent eux-mêmes comme des blocages possibles (`src/sml/sound.c:136` et `:148`).
- **`sound_volume_set()`** accepte une valeur de 0 à 100, mais le volume ne change plus au-delà de 30 (`src/sml/mtaudio.c:123`).
- **`sound_play()`** se contente de renvoyer 0 pour tout son qui n'est pas en 48 kHz et 16 bits (`src/sml/sound.c:237`).
- **`wav_load()`** refuse les fichiers qui contiennent, avant les données, un autre bloc que `fact`, par exemple `LIST` (`src/sml/wav.c:95`).
- **`time()`** renvoie toujours −1, donc `srand(time(NULL))` donne toujours la même suite. `localtime()` et `mktime()` ne calculent rien non plus (`src/libc/time.c`).
- **`dma_copy()`** n'invalide pas le cache après le transfert. Elle choisit aussi la taille des blocs d'après la seule longueur de la copie, sans regarder l'alignement des adresses (`src/jz4740/dma.c:36`).
- **L'étirement filtré et la réduction filtrée de 640×480** supposent que le `stride` de l'image est égal à sa largeur. Quand les deux diffèrent, l'image est déformée (`src/sml/display.c:592` et `:584`).
- **`setbuf()`** est une fonction vide (`src/libc/stdio.c:188`).
- **`strlen()`, `fread()` et `fwrite()`** sont déclarées avec le type de retour `int` au lieu de `size_t`.
- **Des échecs d'allocation** passent inaperçus dans `timer_create()` et dans les tables de couleurs de `display_create()`.

## 7. Pourquoi `memcpy` est resté lent

Les auteurs avaient écrit une version rapide dès avril 2010, puis l'ont désactivée faute de comprendre pourquoi elle provoquait des erreurs. Voici le déroulement, d'après l'historique du dépôt :

| Date | Commit | Événement |
|---|---|---|
| 12 avril | `5148b0c` | Ajout des copies par mots et par DMA |
| 13 avril | `f59c389` | `dl_patch()` redirige les fonctions du firmware au lancement, sans vider les caches |
| 14 avril | `ebf0011` | Retrait du DMA, soupçonné de provoquer des erreurs |
| 14 avril | `3bf0f43` | Correction de nombreux bugs de `memcpy` |
| 14 avril | `ccb447d` | Retrait des copies 16 bits, sans avoir compris l'origine de l'erreur |
| 14 avril | `6905f4d` | Mise en commentaire de toutes les optimisations, en attendant de comprendre pourquoi elles échouent |
| 17 avril | `55230fb` | Ajout de `_memcpy_fast()`, version en assembleur non testée |
| 17 avril | `e610319` | Vidage des caches après la redirection, pour corriger les dysfonctionnements des fonctions redirigées |
| 22 avril | `1e669cf` | `_memcpy_fast()` remplace `ld`, une instruction que ce processeur n'a pas, par `lw` |
| 17 mai | `dd4f59d` | Un commentaire signale que `_memcpy_fast()` ne marche pas encore. Elle n'a jamais été corrigée depuis. |

Une cause est certaine, une autre possible :

1. **Un vrai bug dans les copies 16 bits**, démontré par l'exécution (voir [6.1](#61-confirmés-par-lexécution)).
2. **L'absence de vidage des caches** entre le 13 et le 17 avril. Le processeur pouvait exécuter d'anciennes instructions après la redirection. Ce lien est déduit de l'historique, et il est fragile : ces anciennes instructions auraient seulement appelé le `memcpy` du firmware, qui fonctionne.

Le second problème a été corrigé trois jours après la mise en commentaire, mais personne n'a réactivé la version rapide. Rien ne s'oppose donc plus à son retour, à condition de la réécrire proprement.

## 8. Pistes non mesurées

- **Instructions MXU.** Le processeur sait traiter plusieurs pixels ou échantillons à la fois (SIMD). Le SDK fournit un en-tête (`include/dingoo/jz_mxu.h`) et un script qui traduit ces instructions (`lib/mxu_as`), mais ne s'en sert nulle part. C'est la piste la plus prometteuse pour la transparence, le mixage et les filtres. Le simulateur ne connaît pas ces instructions.
- **DMA en arrière-plan.** Les grosses copies pourraient se faire pendant que le processeur calcule autre chose.
- **Horloge plus fine.** Toutes les horloges du SDK avancent par pas de 10 ms : `clock()`, `timer_delta()`, `gettimeofday()` et `SDL_GetTicks()`. C'est trop grossier pour tenir une cadence régulière de 60 images par seconde. Un compteur matériel (TCU) ferait mieux.
- **Triangles pleins et contours de rectangles.** Ils sont encore tracés pixel par pixel. Un tracé par lignes les accélérerait.
- **Overclocking.** `cpu_clock_set()` change la fréquence du processeur, et l'exemple `sml_overclock` propose 336, 360, 400 et 430 MHz. Ce choix joue sur la stabilité et l'autonomie, il doit donc revenir à l'utilisateur. La mémoire suit : avec ces quatre réglages, elle tourne au tiers de la fréquence du processeur, soit de 112 à 143 MHz (lu).
- **Taille des fichiers `.app`.** L'option `--gc-sections` de l'éditeur de liens retirerait les fonctions inutilisées, à condition de compiler avec `-ffunction-sections`. Elle réduirait la taille, pas le temps de calcul. Il faudrait protéger les points d'entrée et `dingoo.o` avec `KEEP`.
- **Retrait de `-fno-builtin`.** GCC pourrait alors remplacer les petits appels à `memcpy` ou `strlen` par quelques instructions. Il faut d'abord corriger les prototypes cités en [6.2](#62-relevés-à-la-lecture) et, avec un GCC récent, garder l'option pour `src/libc/` (voir [partie 5](#5-ce-qui-ne-sert-à-rien)).
- **IPU.** Cette unité matérielle redimensionne les images, mais n'accepte que du YUV en entrée et ne peut pas agrandir plus de deux fois. Elle servirait à la vidéo, pas aux jeux.

## 9. Ordre conseillé

1. Réécrire les fonctions mémoire et le dessin, puis ajouter l'option de libmad (3.1, 3.2 et 3.5). L'essentiel du gain est là, sans changer le comportement des applications.
2. Corriger les bugs les plus gênants : trigonométrie, écritures hors du framebuffer, `memalign()` et fermeture des applications. Trois bugs du mixeur le sont déjà.
3. Traiter les nombres flottants, le chargement TGA et les fonctions `fix16` (3.3, 3.4 et 3.7).
4. Essayer le tout sur une console. En profiter pour valider `pref 30` et observer `_lcd_get_frame()`.
5. Proposer ensuite l'affichage sans recopie, en option (3.6).
6. Garder les gains secondaires pour la fin, selon les besoins.

Sur console, le processeur n'a pas de compteur de cycles et l'horloge avance par pas de 10 ms. Pour mesurer une opération, il faut donc la répéter pendant plusieurs secondes, puis calculer une moyenne.

## Annexe A. Mesures détaillées

Sauf mention contraire, les valeurs sont en cycles.

### A.1 Fonctions mémoire

| Opération | SDK actuel | Par mots | Gain | Avec `pref 30` |
|---|---:|---:|---:|---:|
| `memcpy`, 153 600 octets hors cache | 1 305 882 | 603 745 | ×2,2 | 462 081 |
| `memcpy`, 4 096 octets en cache | 24 687 | 2 943 | ×8,4 | 3 081 |
| `memcpy`, 640 octets en cache | 3 911 | 527 | ×7,4 | 557 |
| `memcpy`, 640 octets, source décalée de 2 | 3 911 | 806 | ×4,9 | 812 |
| `memcpy`, 32 octets | 303 | 146 | ×2,1 | 155 |
| `memcpy`, 8 octets | 119 | 138 | ×0,9 | 138 |
| `memset`, 153 600 octets hors cache | 806 643 | 352 928 | ×2,3 | 161 530 |
| `memset`, 4 096 octets en cache | 16 457 | 1 660 | ×9,9 | 1 791 |
| `memmove` vers l'arrière, 4 096 octets | 32 884 | 3 455 | ×9,5 | 3 458 |
| `memcmp`, 1 024 octets égaux | 11 373 | 2 930 | ×3,9 | – |
| `strlen`, 200 caractères | 1 470 | 674 | ×2,2 | – |

### A.2 Image type

| Version | Cycles | Temps à 336 MHz | Gain |
|---|---:|---:|---:|
| SDK actuel | 7 194 777 | 21,4 ms | – |
| Dessin et copies réécrits | 1 917 865 | 5,7 ms | ×3,8 |
| Dessin et copies réécrits, `pref 30` | 1 779 702 | 5,3 ms | ×4,0 |
| Dessin et copies réécrits, sans recopie finale | 1 320 679 | 3,9 ms | ×5,4 |
| Dessin et copies réécrits, sans recopie finale, `pref 30` | 1 182 761 | 3,5 ms | ×6,1 |

Le gain dépend de la vitesse supposée de la mémoire vive :

| Chargement et réécriture d'une ligne de cache | SDK actuel | Réécrit | Gain | Réécrit, sans recopie finale | Gain |
|---|---:|---:|---:|---:|---:|
| 25 et 20 cycles | 6 802 545 | 1 434 574 | ×4,7 | 982 595 | ×6,9 |
| 40 et 36 cycles (hypothèse retenue) | 7 194 777 | 1 917 865 | ×3,8 | 1 320 679 | ×5,4 |
| 60 et 50 cycles | 7 761 844 | 2 580 223 | ×3,0 | 1 742 482 | ×4,5 |
| 80 et 60 cycles | 8 326 412 | 3 220 174 | ×2,6 | 2 142 119 | ×3,9 |

### A.3 Son

| Décodage OGG | Cycles par échantillon stéréo | Part du processeur |
|---|---:|---:|
| SDK actuel | 1 228 | 16,1 % |
| `MULT32` en assembleur | 999 | 13,1 % |
| GCC 12, `-O2` | 928 | 12,2 % |
| GCC 12, `-O3` | 918 | 12,0 % |

| Mixeur, pour un buffer de 43 ms | SDK actuel | Réécrit | Gain |
|---|---:|---:|---:|
| 1 voie stéréo | 66 972 | 21 330 | ×3,1 |
| 8 voies stéréo | 732 198 | 354 357 | ×2,1 |
| 8 voies mono | 723 105 | 364 991 | ×2,0 |

Les fonctions qui pèsent le plus dans chaque décodeur :

- MP3 : `synth_full` 44 %, `III_decode` 19 %, `dct32` 13,5 %, `III_imdct_l` 11 % ;
- OGG : `mdct_backward` 45 %, `vorbis_book_decodevv_add` 11 %, fenêtrage 7 %.

### A.4 Virgule fixe

| Fonction, pour 1 024 appels | SDK actuel | Réécrite | Gain |
|---|---:|---:|---:|
| `fix16_mul()`, intégrée à l'appelant | 23 700 | 21 687 | ×1,09 |
| `fix16_div()` | 191 909 | 131 267 | ×1,5 |
| `fix16_sin()`, nouveaux angles | 303 841 | 48 471 | ×6,3 |
| `fix16_sin()`, 32 angles répétés | 70 763 | 38 153 | ×1,9 |
| `fix16_sqrt()`, nouvelles valeurs | 1 008 436 | 285 752 | ×3,5 |

### A.5 Compilateur et options, sur l'image type

| Compilateur et options | Code actuel | Code réécrit | Taille de `graphics.o`, en octets |
|---|---:|---:|---:|
| GCC 4.1.2, `-O3` (réglage du SDK) | 7 194 848 | 1 323 429 | 12 080 |
| GCC 4.1.2, `-O3 -mtune=4kc` | 7 194 848 | 1 323 429 | 12 080 |
| GCC 4.1.2, `-O3 -funroll-loops` | 7 213 458 | 1 332 401 | 19 328 |
| GCC 4.1.2, `-O2` | 7 194 436 | 1 323 187 | 11 120 |
| GCC 4.1.2, `-Os` | 6 899 569 | 1 363 323 | 9 856 |
| GCC 12, `-O2` | 6 398 958 | 1 294 505 | 10 472 |
| GCC 12, `-O2 -mtune=4kc` | 6 394 283 | 1 276 151 | 10 392 |
| GCC 12, `-O3` | 6 620 429 | 1 300 313 | 14 456 |

Dans ce tableau, le code réécrit affiche sans recopie finale et n'utilise pas `pref 30`. Ses valeurs diffèrent un peu de celles du tableau A.2, car le programme de test n'est pas tout à fait le même.

### A.6 SDL, `malloc` et `sprintf`

| Opération SDL, avec le nouveau `memcpy` | Avant | Après | Gain |
|---|---:|---:|---:|
| Copie opaque, 320×240 | 1 315 030 | 611 796 | ×2,1 |
| Copie opaque, 32×32 | 13 392 | 3 184 | ×4,2 |
| Copie avec couleur transparente, 32×32 | 12 747 | 12 747 | aucun |
| Remplissage, 200×100 | 95 598 | 95 598 | aucun |

| Blocs déjà en mémoire | 0 | 100 | 1 000 | 5 000 |
|---|---:|---:|---:|---:|
| Une allocation et une libération | 140 | 172 | 307 | 1 201 |

| Appel à `sprintf` | Cycles |
|---|---:|
| `"%d"` | 3 102 |
| Ligne de score avec deux nombres | 8 181 |
| `"%.2f"` | 37 352 |

## Annexe B. Refaire les mesures

Tout ce qui a servi aux mesures se trouve dans le dossier [`bench/`](bench/README.md) : le simulateur, les programmes de test, les fonctions réécrites et les résultats de référence. Avec Docker, une seule commande suffit :

```sh
bench/run.sh
```

Elle prépare les compilateurs, lance tous les tests, puis compare les résultats à ceux de cette analyse. Il faut compter environ une minute, plus quelques minutes la première fois.

Pour compiler le SDK complet avec la toolchain officielle, la commande est `bench/run.sh sdk`. La compilation se termine sans erreur, en un peu plus de quatre minutes de temps processeur. L'exemple `sml_sprite_demo` produit bien son fichier `.app` (86 352 octets).

La commande `bench/run.sh gcc12` compile les bibliothèques C du SDK avec GCC 12 et affiche ce qui bloque.

Le simulateur utilise les paramètres suivants :

| Paramètre | Valeur |
|---|---|
| Résultat d'une lecture en cache ou d'un `mul` | disponible après 4 cycles |
| Résultat d'un `div` | disponible après 2 à 34 cycles |
| Branchement mal prédit | 3 cycles de plus |
| Prédiction de branchement | 64 entrées |
| Caches d'instructions et de données | 16 Ko chacun, 4 voies, lignes de 32 octets |
| Chargement d'une ligne de cache | 40 cycles (hypothèse) |
| Réécriture d'une ligne de cache | 36 cycles (hypothèse) |

## Annexe C. Ce qui n'a pas été analysé

- **Compilées, mais non étudiées :** SDL_mixer, SDL_image, SDL_ttf, libmikmod, modplay, zlib, libpng, freetype, libm, libstdc++ et smlgui.
- **Ni compilées ni étudiées :** pthread et fgl_image, absentes du Makefile principal.
- **Sans code source :** le firmware et la bibliothèque 3D `fgl` (`lib/libfgl.a`). On sait seulement que cette dernière réserve 96 Ko de caches et ne peut pas être recompilée.
- **Gemei A330 :** aucune mesure n'a été faite pour son processeur.
- **SDL :** seuls le pilote vidéo, l'horloge, le son et les copies d'images ont été examinés. Le pilote n'accepte que le mode 320×240 en 16 bits.

## Annexe D. Sources

- [Toolchain GCC 4.1.2](https://storage.googleapis.com/google-code-archive-downloads/v2/code.google.com/dingoo-sdk/mipsel-4.1.2-nopic.tar.bz2), SHA-1 `c07fe5efcd7d3558ae4696148e4fed835b593f77`.
- [Manuel de programmation du JZ4740](https://storage.googleapis.com/google-code-archive-downloads/v2/code.google.com/dingoo-sdk/JZ4740_pm.pdf), section 2.3 pour la durée des instructions, SHA-1 `65f189500a6e5bf531d1e33f735d367662e26634`.
- Documentation du JZ4740 fournie avec le SDK, dans `doc/jz4740/` : caches, mémoire, DMA, IPU.
- [README du noyau OpenDingux pour l'A320](https://github.com/uli/opendingux-kernel/blob/jz-2.6.34/README-A320) : fréquence de 336 MHz au démarrage.
- [Caractéristiques du JZ4740 dans le noyau Linux 3.2](https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/arch/mips/include/asm/mach-jz4740/cpu-feature-overrides.h?h=v3.2) : MIPS32 R1, instruction `pref`, absence de compteur de cycles.
- [Gestion des pages dans le noyau OpenDingux](https://github.com/uli/opendingux-kernel/blob/jz-2.6.34/arch/mips/mm/page.c) : `pref 30` (`Pref_PrepareForStore`) y sert à effacer et à copier les pages.
- [Discussion NetBSD de 2002](https://mail-index.netbsd.org/port-mips/2002/10/01/0005.html) : `pref 30` n'a pas le même sens sur tous les processeurs MIPS.
- [Discussion sur l'overclocking](https://pyra-handheld.com/boards/threads/new-improved-overclocker-application.49581) : rapport entre fréquence du processeur et fréquence de la mémoire.
- [compiler-rt, version 3.9](https://github.com/llvm-mirror/compiler-rt/tree/release_39/lib/builtins) : routines flottantes de remplacement.
