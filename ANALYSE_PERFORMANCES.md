# Analyse des performances du SDK Dingoo A320

*Analyse du 24 décembre 2026, corrections du 25 décembre 2026.*

Ce document rassemble tout ce que l'analyse du SDK a révélé, des points majeurs aux simples détails : ses lenteurs, ses bugs et ce que la documentation du processeur nous apprend. Toutes les corrections proposées sont maintenant dans le SDK. Il reste à les essayer sur une console (voir la [partie 10](#10-ce-qui-reste-à-valider-sur-console)).

- **Avant** désigne le SDK d'origine : branche `master`, commit `74c3184`. Les numéros de ligne s'y rapportent.
- **Après** désigne le SDK corrigé : branche `v2`.
- Les chemins de fichiers partent de `dingoo_sdk/`.

## Sommaire

1. [L'essentiel](#1-lessentiel)
2. [Méthode et fiabilité](#2-méthode-et-fiabilité)
3. [Améliorations prioritaires](#3-améliorations-prioritaires)
4. [Gains secondaires](#4-gains-secondaires)
5. [Ce qui ne sert à rien](#5-ce-qui-ne-sert-à-rien)
6. [Bugs](#6-bugs)
7. [Pourquoi `memcpy` est resté lent](#7-pourquoi-memcpy-est-resté-lent)
8. [Ce que dit la documentation du JZ4740](#8-ce-que-dit-la-documentation-du-jz4740)
9. [Pistes non mesurées](#9-pistes-non-mesurées)
10. [Ce qui reste à valider sur console](#10-ce-qui-reste-à-valider-sur-console)
11. [Annexe A. Mesures détaillées](#annexe-a-mesures-détaillées)
12. [Annexe B. Refaire les mesures](#annexe-b-refaire-les-mesures)
13. [Annexe C. Ce qui n'a pas été analysé](#annexe-c-ce-qui-na-pas-été-analysé)
14. [Annexe D. Sources](#annexe-d-sources)

## 1. L'essentiel

Ce qui freinait les applications n'était ni le compilateur ni ses options, mais le SDK lui-même : il copiait la mémoire octet par octet et dessinait pixel par pixel. Avec les corrections, une image de jeu type se dessine quatre fois plus vite.

Cette image est dessinée avec SML, la bibliothèque maison du SDK (affichage, sprites, son, manette). Elle réunit un fond plein écran, 30 sprites, 40 tuiles, 6 rectangles et 4 lignes de texte.

| Version | Temps processeur par image | Gain |
|---|---:|---:|
| SDK d'origine | 21,4 ms | – |
| SDK corrigé | 5,0 ms | ×4,2 |
| SDK corrigé, avec l'option `DISPLAY_DIRECT` | 3,7 ms | ×5,9 |

À 60 images par seconde, on dispose de 16,7 ms par image. Avant, le dessin seul dépassait cette durée. Il en occupe maintenant moins d'un tiers.

**Principale réserve : rien n'a encore tourné sur une vraie console.** Toutes les durées viennent d'un simulateur.

### Ce qui a été amélioré

| Partie | Amélioration | Gain mesuré |
|---|---|---|
| 3.1 | Copier et remplir la mémoire par mots de 32 bits | ×8,0 à ×9,4 en cache, ×2,8 pour copier une image entière |
| 3.2 | Dessiner par lignes entières | fond ×7,0, sprites ×6,6, tuiles ×10,9, texte ×3,5 |
| 3.3 | Remplacer l'émulation des nombres flottants | ×1,8 à ×7,9 selon l'opération |
| 3.4 | Lire les images TGA par paquets | 903 appels au firmware au lieu de 460 825 |
| 3.5 | Activer l'instruction `madd` dans libmad | décodage MP3 : −26 % |
| 3.6 | Afficher sans recopier l'image, en option | 1,4 ms de moins par image |
| 3.7 | Réécrire `fix16_sqrt()` et `fix16_sin()` | ×3,8 et ×6,4 |

L'analyse a aussi révélé plus de soixante bugs, tous corrigés (voir la [partie 6](#6-bugs)). Les plus gênants :

- `fix16_atan()`, `fix16_asin()`, `fix16_acos()` et `fix16_atan2()` donnaient des résultats faux ;
- un son WAV stéréo s'arrêtait à la moitié et pouvait bloquer le mixeur pour de bon ;
- l'écran des programmes SDL scintillait, et une partie du dessin pouvait se perdre ;
- `display_flip()`, `gfx_rect_draw()`, `gfx_line_draw()` et `gfx_tri_draw()` écrivaient parfois hors du framebuffer ;
- `memalign()` pouvait renvoyer un pointeur invalide ;
- à la fermeture de chaque application, le SDK libérait 256 pointeurs jamais initialisés ;
- `cpu_clock_set()` demandait l'arrêt du rafraîchissement de la mémoire vive (effet réel inconnu).

### Ce qui change pour les applications

Les bibliothèques du SDK sont statiques : il faut recompiler une application pour qu'elle profite des corrections. Le plus souvent, il n'y a rien d'autre à faire. Voici les exceptions :

| Fonction | Ce qui change | À faire |
|---|---|---|
| `sound_volume_set()` | Le volume va vraiment de 0 à 100. Avant, il ne changeait plus au-delà de 30. | Passer 100, et non 30, pour le volume maximal. |
| `sound_play()` | Pour un son stéréo, `sample_count` compte des paires gauche-droite, comme dans `wav_load()`. | Ne plus doubler cette valeur, sinon le mixeur lit après la fin du son. |
| `clock()`, `timer_delta()` et `timer_total()` | L'unité passe d'un millionième à un cent-millième de seconde. | Rien si l'application utilise `CLOCKS_PER_SEC` ou `timer_resolution`. Sinon, remplacer 1 000 000 par ces constantes. |
| `SDL_Flip()` sans `SDL_DOUBLEBUF` | L'image est recopiée, ce qui supprime le scintillement mais prend 1,5 ms. | Demander `SDL_DOUBLEBUF` pour garder l'échange immédiat, et redessiner alors tout l'écran à chaque image. |
| `strlen()`, `fread()` et `fwrite()` | Elles renvoient un `size_t`, comme le veut la norme C : la valeur n'est jamais négative. | Revoir les tests comme `fread(…) < 0` ou `strlen(texte) - 1 >= 0`. |
| `cpu_clock_set()` | Les fréquences au-delà de 500 MHz sont refusées : c'est la limite du processeur. | Vérifier la valeur renvoyée. |
| `cpm_pll_freq_set()` | Elle attend les valeurs du registre. | Rien si elles viennent de `cpm_pll_freq_calc()`. |

Trois nouveautés sont facultatives : l'affichage sans recopie (`DISPLAY_DIRECT`, voir [3.6](#36-afficher-sans-recopier-limage)), le réglage du délai du son (`sound_buffer_size_set()`, voir la [partie 4](#4-gains-secondaires)) et les sons de 8 bits ou d'une autre fréquence que 48 000 Hz.

## 2. Méthode et fiabilité

### 2.1 Mesures

- Le code du SDK a été compilé avec la toolchain officielle (GCC 4.1.2) et les options de ses Makefiles.
- Il a ensuite tourné dans `mipsim`, un simulateur écrit pour cette analyse et conservé dans le dossier [`bench/`](bench/README.md). Celui-ci compte les cycles d'après le manuel du JZ4740 : durée des instructions, caches, prédiction de branchement.
- Chaque test est lancé deux fois : avec le SDK d'origine, puis avec le SDK corrigé.
- Les 92 programmes de test donnent les mêmes résultats (pixels, sons, textes) dans QEMU. Cela valide les calculs, pas les durées.
- Les durées en millisecondes supposent un processeur à 336 MHz, sa fréquence au démarrage.
- Les 20 exemples du SDK se compilent, et l'application de test écrite par ses auteurs réussit tous ses essais.

Les fonctions réécrites ont été comparées au résultat exact, ou à une version simple et lente écrite pour l'occasion. Il n'y a aucun écart, sauf les arrondis chiffrés en [3.5](#35-activer-madd-dans-libmad), [3.7](#37-réécrire-fix16_sqrt-et-fix16_sin) et [6.3](#63-limites-connues) :

| Domaine | Essais |
|---|---|
| Mémoire | 1 500 essais au hasard pour chacune des quatre familles de fonctions, puis 78 592 sur les petites tailles et tous les alignements |
| Dessin | 1 800 dessins au hasard, puis 86 229 autour des bords exacts d'une petite image |
| Affichage | 528 images : tous les formats, plusieurs tailles, tous les retournements et filtres |
| Son | 120 mixages et 8 sortes de sons joués |
| Virgule fixe | plus de 200 millions de divisions, toutes les racines carrées possibles et 411 775 angles sur un tour |
| Nombres flottants | 60 528 calculs, comparés à la norme IEEE 754 |
| Fichiers et images | 12 000 opérations sur fichiers et 8 sortes d'images TGA |
| Dates | chaque jour de 1902 à 2037 |

### 2.2 Niveaux de preuve

| Mention | Signification |
|---|---|
| Mesuré | Nombre de cycles ou d'appels relevé dans le simulateur |
| Exécuté | Comportement constaté en faisant tourner le code du SDK |
| Lu | Constat tiré de la lecture du code ou de la documentation, sans exécution |
| Déduit | Conclusion logique qui reste à confirmer |

### 2.3 Limites

- **Mémoire vive.** Sa vitesse réelle est la plus grande inconnue. Le simulateur suppose 40 cycles pour charger une ligne de cache et 36 pour la réécrire. Selon l'hypothèse retenue, le gain sur l'image type va de ×3,2 à ×5,3, ou de ×4,5 à ×7,1 avec `DISPLAY_DIRECT`.
- **Instruction `pref 30`.** Elle est documentée pour ce processeur, mais son effet n'a pas été mesuré sur console. Sans elle, l'image type prendrait 5,9 ms au lieu de 5,0, ou 4,1 au lieu de 3,7 avec `DISPLAY_DIRECT`.
- **Image type.** Elle est artificielle. Le gain porte sur le dessin, pas sur la logique du jeu.
- **Audio.** Les décodeurs ont été mesurés sur deux secondes de son stéréo à 44,1 kHz.
- **Gemei A330.** Cette console, équipée d'un autre processeur (CC1800, de type ARM), partage une partie du code. Tout se compile pour elle, et les fonctions mémoire ont été essayées en version ARM, sans erreur. Mais aucune durée n'a été mesurée pour son processeur.

## 3. Améliorations prioritaires

### 3.1 Copier et remplir la mémoire par mots

**Avant.** Au lancement de chaque application, `dl_patch()` remplace les fonctions `memcpy` et `memset` du firmware par celles du SDK (`src/libc/entry_point.c:141`). Or ces dernières traitaient un octet à la fois (`src/libc/string.c:261` et `:337`), ce qui coûte 4 à 6 cycles par octet. `memmove`, `memcmp` et `strlen` avaient le même défaut. SDL était touchée elle aussi, car `SDL_memcpy` n'est qu'un autre nom de `memcpy`.

**Correction.** `memcpy` et `memset` alignent la destination, puis traitent huit mots par tour de boucle. Si la source n'est pas alignée, les instructions `lwl` et `lwr` s'en chargent. À partir de 512 octets, l'instruction `pref 30` réserve en plus chaque ligne de cache avant de l'écrire : le processeur ne lit plus en mémoire des données qu'il va écraser. `memmove`, `memcmp` et `strlen` travaillent aussi par mots.

**Gain mesuré**, en cycles :

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| `memcpy`, une image (153 600 octets) | 1 305 842 | 462 123 | ×2,8 |
| `memcpy`, 4 096 octets en cache | 24 688 | 3 085 | ×8,0 |
| `memset`, une image | 806 683 | 161 571 | ×5,0 |
| `memset`, 4 096 octets en cache | 16 457 | 1 757 | ×9,4 |
| Copie SDL opaque, 320×240 | 1 316 427 | 478 459 | ×2,8 |
| Copie SDL opaque, 32×32 | 13 590 | 3 481 | ×3,9 |

**Points de vigilance.**

- La copie doit toujours progresser vers l'avant : `memmove` en dépend quand les deux zones se chevauchent.
- `pref 30` efface le contenu de la ligne de cache. Le code ne l'utilise donc que pour des lignes entièrement réécrites, et jamais quand la source commence moins de 32 octets après la destination.
- D'autres processeurs MIPS donnent un autre sens à cette instruction. Pour s'en passer, il suffit de compiler le SDK avec `-DNO_PREF30`.

### 3.2 Dessiner par lignes

**Avant.** Les fonctions de dessin recalculaient l'adresse et revérifiaient les bords de l'écran à chaque pixel. Les sprites ont beau être stockés par segments (RLE), `sprite_draw()` appelait `gfx_point_draw()` pour chacun de leurs pixels.

**Correction.** La zone à dessiner est découpée une seule fois, avant la boucle, puis le code copie ou remplit des lignes entières.

**Gain mesuré**, en cycles :

| Dessin | Emplacement | Avant | Après | Gain |
|---|---|---:|---:|---:|
| Fond 320×240 | `src/sml/graphics.c:785` | 3 236 068 | 463 010 | ×7,0 |
| Tuile 32×32 | `src/sml/graphics.c:785` | 38 969 | 3 565 | ×10,9 |
| Sprite 32×32, en forme de disque | `src/sml/sprite.c:258` | 45 032 | 6 864 | ×6,6 |
| Rectangle plein 100×50 | `src/sml/graphics.c:541` | 86 028 | 6 305 | ×13,6 |
| Contour de rectangle 100×50 | `src/sml/graphics.c:511` | 5 021 | 1 302 | ×3,9 |
| Triangle plein de 100×100 | `src/sml/graphics.c:771` | 21 290 | 10 938 | ×1,9 |
| Texte, 13 caractères 8×8 | `src/sml/graphics.c:894` | 33 751 | 9 745 | ×3,5 |
| Effacement de l'écran | `src/sml/graphics.c:64` | 354 873 | 161 610 | ×2,2 |

Sur l'image type, 84 % du temps restant se passe dans `memcpy`. C'est donc la mémoire vive qui limite maintenant la vitesse, et non plus le calcul (déduit).

### 3.3 Accélérer les nombres flottants

**Avant.** Le processeur n'a pas d'unité de calcul flottant. Chaque opération sur un `float` ou un `double` appelle donc une routine logicielle (soft-float). Celles de GCC 4.1.2 sont génériques et lentes.

**Correction.** Celles de compiler-rt, issues de LLVM (double licence MIT et UIUC), les remplacent. Elles sont dans `src/libgcc/`, et le script `install` les place dans `lib/libgcc.a`. Les applications n'ont rien à changer.

**Gain mesuré**, en cycles par opération :

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| `float` : multiplication | 231 | 67 | ×3,4 |
| `float` : addition | 240 | 94 | ×2,6 |
| `float` : division | 484 | 159 | ×3,0 |
| `float` : comparaison | 145 | 33 | ×4,4 |
| Conversion de `float` en `int` | 74 | 38 | ×1,9 |
| Conversion de `int` en `float` | 214 | 27 | ×7,9 |
| `double` : multiplication | 418 | 220 | ×1,9 |
| `double` : addition | 325 | 185 | ×1,8 |

**Exactitude.** Les 60 528 calculs comparés à la norme IEEE 754 comprennent les valeurs extrêmes : zéros signés, infinis, NaN, nombres minuscules.

- Tous les résultats sont justes. Les multiplications de GCC 4.1.2 se trompaient parfois sur le dernier bit des résultats minuscules, sous 10⁻³⁸ environ en `float` et 10⁻³⁰⁸ en `double`.
- La division de compiler-rt renvoyait 0 pour ces mêmes résultats. Ce défaut est corrigé dans la copie du SDK.
- Une seule différence demeure : la conversion en `int` de NaN ou d'un nombre trop grand. Le C ne définit pas ce cas, et la valeur obtenue peut changer.

La virgule fixe garde l'avantage dans les boucles critiques : un appel à `fix16_mul()` coûte environ 23 cycles, contre 67 pour une multiplication `float`.

### 3.4 Lire les images TGA par paquets

**Avant.** Le chargement d'une image lisait chaque pixel avec trois appels à `fread()` d'un octet (`src/sml/graphics.c:102`). Chacun en déclenchait deux vers le firmware, car `fread()` n'avait pas de buffer (`src/libc/stdio.c:297`). Une image de 320×240 en demandait ainsi 460 825.

**Correction.** L'en-tête est lu d'un seul coup, puis l'image par paquets de 128 pixels. Les fichiers compressés, de 16 bits et de 32 bits sont maintenant acceptés.

**Gain mesuré.** On passe à 903 appels, et le temps processeur descend de 99,7 à 12,4 ms (×8,0). Le coût réel du firmware et de la carte mémoire s'y ajoute : le simulateur ne le connaît pas.

Le dépôt contient un précédent. Le commit `88bcc55` a regroupé les écritures lors de l'enregistrement d'un TGA. D'après son message, l'opération est passée d'une minute à environ cinq secondes sur la Gemei A330.

### 3.5 Activer `madd` dans libmad

**Avant.** Le décodeur MP3 enchaînait une multiplication et une addition là où le processeur sait faire les deux en une instruction, `madd`. Le code existait, mais l'option qui l'active manquait dans `src/libmad/Makefile:15`.

**Correction.** L'option `-DHAVE_MADD_ASM` a été ajoutée à `MAD_OPTS`.

**Gain mesuré**, sur un MP3 à 128 kbit/s :

| Réglage | Cycles par trame | Part du processeur | Écart maximal sur le son |
|---|---:|---:|---:|
| Avant | 1 210 975 | 13,8 % | – |
| Après | 896 170 | 10,2 % | 1 sur 32 767 |
| Après, compilé avec `-O2` | 880 594 | 10,0 % | 1 sur 32 767 |
| Après, avec `-DOPT_SPEED` au lieu de `-DOPT_ACCURACY` | 705 032 | 8,0 % | 2 sur 32 767 |

Ces écarts sont inaudibles. Les deux dernières lignes sont des variantes que le SDK n'utilise pas.

**Portée.** Seules les applications qui appellent libmad directement en profitent. SDL_mixer est compilé sans le MP3 (`src/SDL/Makefile:50`), et aucun exemple du SDK n'utilise libmad.

### 3.6 Afficher sans recopier l'image

**Avant.** À chaque affichage, `display_flip()` recopiait les 153 600 octets de l'image dans le framebuffer (`src/sml/display.c:377`). Cette recopie prenait 1,8 ms, soit 10,8 % du processeur à 60 images par seconde.

**Correction.** La recopie reste le réglage normal, mais ne prend plus que 1,4 ms. L'option `DISPLAY_DIRECT` la supprime : l'application dessine directement dans la mémoire de l'écran, et `display_flip()` ne coûte plus que 3 046 cycles, soit moins de 0,01 ms.

```c
display* tempDisplay = display_create(320, 240, 0, (DISPLAY_FORMAT_RGB565 | DISPLAY_DIRECT), NULL, NULL);
```

**Points de vigilance.**

- L'adresse du dessin change à chaque image. `gfx_render_target_swap()` s'en occupe. Sinon, il faut utiliser celle que renvoie `display_flip()`.
- Le buffer contient alors une ancienne image : il faut redessiner tout l'écran à chaque fois. C'est pourquoi ce mode reste facultatif.
- Il n'accepte que le format RGB565 en 320×240, sans retournement ni buffer fourni par l'application.
- On ignore si `_lcd_get_frame()`, fournie par le firmware, donne tour à tour deux adresses différentes. Si ce n'est pas le cas, l'image s'afficherait pendant qu'on la dessine.

### 3.7 Réécrire `fix16_sqrt()` et `fix16_sin()`

**Avant.** `fix16_sqrt()` calculait en 64 bits sur un processeur 32 bits (`src/sml/fixmath.c:220`). `fix16_sin()` déroulait toute une série de calculs dès que l'angle n'était pas dans son cache (`src/sml/fixmath.c:113`).

**Correction.** La racine carrée se calcule en 32 bits, en deux passes. Le sinus vient d'une table de 1 025 valeurs (4 Ko), avec interpolation.

**Gain mesuré :**

| Fonction | Gain | Précision |
|---|---:|---|
| `fix16_sqrt()` | ×3,8 | résultat exact pour toutes les valeurs positives |
| `fix16_sin()`, nouveaux angles | ×6,4 | erreur maximale ramenée de 409 à 1 (en 1/65 536), de −π à π |
| `fix16_sin()`, angles déjà calculés | ×1,6 | idem |

## 4. Gains secondaires

Tous sont appliqués. Sauf mention contraire, les effets sont mesurés.

| Sujet | Avant | Après | Effet |
|---|---|---|---|
| Mixeur audio, `src/sml/sound.c:66` | Relisait ses variables globales à chaque valeur traitée | Les garde dans des variables locales | 8 voies stéréo : 2,1 % du processeur au lieu de 5,1 % |
| Décodage OGG (Tremor), `src/tremor/misc.h:53` | `MULT32` passait par une union de 64 bits | Deux instructions suffisent : `mult` et `mfhi` | −22 % avec les nouvelles fonctions mémoire, son identique au bit près |
| `memmove`, `memcmp` et `strlen` | Octet par octet | Par mots | ×9,5, ×3,9 et ×2,3 |
| `fix16_div()` | Division en 64 bits | Instruction `divu` | ×1,6, résultats identiques |
| Affichage de nombres à virgule | `sprintf("%.2f")` : 45 541 cycles | 21 281 cycles, grâce aux nouvelles routines flottantes | ×2,1. C'est encore quatre fois plus qu'avec `"%d"` : mieux vaut des entiers pour ce qui change à chaque image. |
| `SDL_GetTicks()` | Formule en `double` | En entiers | 122 cycles au lieu de 1 612 |
| `fgetc()` et `fgets()`, `src/libc/stdio.c:543` | Deux appels au firmware par caractère lu | Buffer de lecture de 512 octets | 17 appels au lieu de 8 001 pour lire 4 000 octets, ×3,2 et ×4,0 en temps processeur |
| Mise à jour d'une partie de l'écran avec SDL | Pixels recopiés un par un | Lignes entières | ×8,3 pour une zone de 100×100 |
| Étirement filtré, `src/sml/display.c:89` | Table de 64 Ko | Calcul sans table | ×2,0 |
| Tables de `src/sml/fixmath.c` | 96 Ko, soit six fois le cache de données du processeur | 4 Ko | Les autres données restent en cache plus longtemps (déduit) |
| Délai du son, `src/sml/sound.c:26` | Trois buffers de 43 ms : plus d'un dixième de seconde de retard possible | `sound_buffer_size_set()` peut les réduire à 21 ms | Meilleure réactivité, à essayer sur console |
| `dma_wait()`, `src/jz4740/dma.c:24` | Attendait par pas de 10 ms | Surveille d'abord le transfert pendant environ 2 ms | 1 ms au lieu de 10 pour un transfert de 1 ms |
| Enregistrement d'un TGA quand la mémoire est presque pleine | Écrivait par petits morceaux | Écrit par paquets | 42 appels au firmware au lieu de 6 013 |

## 5. Ce qui ne sert à rien

Ces pistes semblaient prometteuses, mais les mesures les ont écartées. Sauf mention contraire, elles ont été refaites avec le SDK corrigé :

| Piste | Résultat |
|---|---|
| `-O2` au lieu de `-O3` | 0,5 % plus rapide au mieux, et `graphics.o` 39 % plus petit |
| `-Os` | 2 % plus lent, mais `graphics.o` 45 % plus petit |
| `-mtune=4kc` | identique |
| `-funroll-loops` | identique à 0,4 % près, et `graphics.o` 2,3 fois plus gros |
| Intégrer `fix16_mul()` à l'appelant (inlining) | ×1,09 seulement, mesuré avec le SDK d'origine |
| Alléger le suivi des blocs de `malloc` | 154 à 323 cycles pour une allocation et une libération, jusqu'à 1 000 blocs en mémoire |
| Retirer `-D_DEBUG` | aucun effet, car rien dans le SDK n'en dépend (lu) |

**Changer de compilateur** rapporte un peu, mais bien moins que la réécriture des boucles. Avec GCC 12, le temps baisse de 4 % sur l'image type, de 8 % sur le décodage OGG et de 11 % sur le décodage MP3. Les bibliothèques C du SDK se compilent désormais avec lui sans erreur (vérifié avec `bench/run.sh gcc12`). Il faut garder `-fno-builtin`, déjà présente dans les Makefiles : sans elle, GCC 12 remplace la boucle de `memset` par un appel à `memset`, qui s'appelle alors elle-même sans fin.

**À l'inverse, plusieurs parties étaient déjà bien écrites** et n'ont pas eu besoin d'être accélérées :

- les lignes horizontales et verticales sont tracées efficacement ;
- le pilote de SDL envoie l'image à l'écran par DMA, pendant que l'application continue ;
- `wav_load()` lit les données audio en un seul appel ;
- `gfx_tex_save_tga()` prépare le fichier en mémoire avant de l'écrire.

## 6. Bugs

Tous ces bugs sont corrigés, sauf les limites citées en [6.3](#63-limites-connues).

### 6.1 Confirmés par l'exécution

Chacun a été constaté avec le SDK d'origine, puis vérifié avec le SDK corrigé.

**Calculs en virgule fixe** (`src/sml/fixmath.c`)

| Fonction | Problème | Cause |
|---|---|---|
| `fix16_atan()`, ligne 193 | Renvoyait 0 au-delà de 0,45 et ne se terminait pas au-delà de 181. En dessous, l'erreur grandissait avec la valeur : +11 % pour 0,4. Pour −1, elle renvoyait −1,88 au lieu de −0,79. | `1` écrit à la place de `fix16_one`, division entière sans décalage, termes de la série tous additionnés alors que leurs signes devraient alterner |
| `fix16_asin()`, ligne 152 | Renvoyait toujours 0. | `1` écrit à la place de `fix16_one` |
| `fix16_acos()`, ligne 162 | Renvoyait toujours π/2. | S'appuie sur `fix16_asin()` |
| `fix16_atan2()`, ligne 203 | Se trompait de quadrant, en plus des erreurs de `fix16_atan()`. Pour y = 0 et x = 1, elle donnait π au lieu de 0. | Signe de `inY` testé au lieu de celui de `inX` |
| `fix16_sqrt()`, ligne 220 | Boucle sans fin si la valeur était négative. Elle renvoie maintenant 0. | Signe non vérifié |

Les quatre premières fonctions viennent maintenant de [libfixmath](https://github.com/PetteriAimonen/libfixmath), avec quelques corrections. Leur erreur ne dépasse pas 0,6°.

**Dessin et affichage** (`src/sml/`)

| Fonction | Problème | Cause |
|---|---|---|
| `display_flip()`, `display.c:377` | Ne remplissait que la moitié de l'écran en CLUT8, le quart en CLUT4. GRAY8, RGB332, RGBA2222 et GRAY4 passaient par le même code. | Fin de l'écran calculée d'après la taille de l'image source |
| `display_flip()`, `display.c:377` | Écrivait hors du framebuffer : 76 800 octets en RGB888, 153 600 en RGBA8888, 460 800 lors d'une réduction filtrée de 640×480. | Même cause |
| Tables RGBA2222 et RGBA4444, `display.c:158` et `:196` | Leurs valeurs étaient fausses et atterrissaient dans la table d'un autre format. Si ce format n'était pas utilisé, l'écriture commençait à l'adresse 0. | Mauvais indices, accolades oubliées |
| `DISPLAY_HFLIP`, `DISPLAY_VFLIP` et `DISPLAY_ROTATE` | `display_create()` les acceptait, mais `display_flip()` n'affichait rien et renvoyait `NULL`. Il en allait de même pour une image d'une autre taille que l'écran, sauf en RGB565 avec `DISPLAY_STRETCH`. Combinés à ce dernier, les trois modes étaient ignorés. | Modes prévus, mais jamais codés |
| Agrandissement, `display.c:377` | La dernière ligne et la dernière colonne de l'image ne s'affichaient jamais. | Position arrondie vers le bas |
| `gfx_rect_draw()`, `graphics.c:511` | Écrivait hors du framebuffer si le rectangle dépassait en haut ou en bas : 27 appels sur 300 lors d'un essai au hasard. | Bords haut et bas non vérifiés |
| `gfx_rect_draw()`, `graphics.c:531` | Perdait ses deux côtés verticaux quand y valait −2 ou moins. | Numéro de ligne non signé |
| `gfx_rect_draw()` et `gfx_rect_fill_draw()`, `graphics.c:512` et `:542` | Un rectangle de largeur ou de hauteur négative pouvait disparaître alors qu'il était en partie visible. | Bords de l'écran vérifiés avant de redresser le rectangle |
| `gfx_line_draw()` et `gfx_tri_draw()`, `graphics.c:476` et `:480` | Écrivaient sous le framebuffer quand une ligne finissait exactement à y = 240 : 159 pixels pour une ligne de (0, 239) à (319, 240). Quand elle finissait à x = 320, quelques pixels réapparaissaient sur le bord gauche de l'écran. | Seconde extrémité comparée avec `>` au lieu de `>=` |
| `gfx_tri_fill_draw()`, `graphics.c:589` | Ne dessinait rien si les trois sommets sortaient de l'écran en largeur, ou tous les trois en hauteur, même quand le triangle recouvrait l'écran. C'était le cas de (−10, −10), (700, −10) et (−10, 500). | Le côté par lequel chaque sommet sort n'était pas pris en compte |
| `gfx_tri_fill_draw()`, `graphics.c:606` et `:692` | Un triangle dont le haut est horizontal disparaissait quand sa pointe était trop décalée sur le côté. | Une largeur comparée à une pente |
| `gfx_render_target_swap()`, `graphics.c:85` | Après une image refusée par `display_flip()`, les dessins suivants commençaient à l'adresse 0. | `NULL` non vérifié |
| `gfx_font_delete()`, `graphics.c:842` | Ne libérait jamais l'image de la police (fuite de mémoire). | Condition inversée |
| `gfx_font_print()`, `graphics.c:894` | Un caractère qui dépassait en haut ou à gauche disparaissait entièrement au lieu d'être coupé. | Coordonnées négatives converties en entiers non signés |
| Chargement TGA, `graphics.c:102` | Image fausse si le fichier était compressé, en 16 ou 32 bits, ou s'il contenait un champ d'identification. | Champs lus, puis ignorés |

**SDL** (`src/SDL/src/video/slcd/SDL_slcd_video.c`)

| Fonction | Problème | Cause |
|---|---|---|
| Affichage, ligne 330 | L'écran scintillait et une partie du dessin pouvait se perdre ([issue 64](https://github.com/flatmush/dingoo-sdk/issues/64)). | Deux buffers échangés à chaque affichage, alors que l'application n'avait dessiné que dans l'un des deux |
| `SDL_SetVideoMode()`, lignes 206 et 400 | Appelée une seconde fois, elle pouvait libérer la mémoire d'écran du firmware au lieu du buffer de SDL. | Même cause |

**Son**

| Fonction | Problème | Cause |
|---|---|---|
| Mixeur, `src/sml/sound.c:73` | Un WAV stéréo s'arrêtait à la moitié. L'exemple `sml_mixer_demo` était concerné. | `wav_load()` compte des paires gauche-droite, le mixeur comptait des valeurs isolées |
| Mixeur, `src/sml/sound.c:77` | Boucle sans fin quand un son stéréo, avec un nombre impair de paires, se terminait pendant qu'un son mono jouait sur une voie suivante. Le fichier `test.wav` de `sml_mixer_demo` compte justement 62 399 paires. | Il restait une seule place dans le buffer, alors que chaque valeur mono en demande deux |
| Mixeur, `src/sml/sound.c:89` | Joué en boucle, un tel son échangeait la gauche et la droite à chaque tour. | Même confusion entre paires et valeurs |
| `sound_play()`, `src/sml/sound.c:237` | Refusait sans prévenir tout son qui n'était pas en 48 kHz et 16 bits. Elle accepte maintenant 8 ou 16 bits, de 1 à 192 000 Hz. | Conversion jamais codée |
| `sound_term()`, `src/sml/sound.c:136` et `:148` | Ne se terminait jamais si le son était en pause. | Attentes que les auteurs signalaient eux-mêmes comme des blocages possibles |
| `sound_volume_set()`, `src/sml/mtaudio.c:123` | Acceptait une valeur de 0 à 100, mais le volume ne changeait plus au-delà de 30. | Valeur transmise telle quelle au codec, qui va de 0 à 30 |
| Volume, `src/sml/sound.c:155` | Revenait au maximum dès qu'aucun son ne jouait. | Valeur 100 écrite en dur pour les silences |
| `mtaudio_init()`, `src/sml/mtaudio.c:56` | Si l'on ouvrait la sortie à 44 100 Hz, puis que l'on envoyait un buffer à 48 000 Hz, elle restait à 44 100 Hz : le son était ralenti. | Fréquence demandée jamais mémorisée |
| `wav_load()`, `src/sml/wav.c:95` | Refusait les fichiers coupés, et ceux qui contenaient un autre bloc que `fact` avant les données, par exemple `LIST`. | Blocs inconnus non sautés |
| Tremor en flux, `src/tremor/vorbisfile.c:960` | `ov_read()` renvoyait 0 dès le premier appel quand la source ne permet pas de revenir en arrière. | `_ov_open2()` ne passait pas à l'état `STREAMSET`. Une variable `ret` déclarée deux fois (ligne 874) masquait ensuite l'erreur. |
| `mad_f_mul()`, `src/libmad/mad.h:27` | Une application qui l'utilisait ne se compilait pas. | En-tête généré pour un PC |
| Assembleur de libmad, `src/libmad/fixed.h:307` | Refusé par GCC 4.4 et les versions suivantes. | Syntaxe retirée de GCC |

**Mémoire, fichiers et système**

| Fonction | Problème | Cause |
|---|---|---|
| `memalign()`, `src/libc/malloc.c:252` | Renvoyait un pointeur invalide (`0x1f` lors de l'essai) quand le firmware fournissait une adresse non alignée. | Masque `(align - 1)` au lieu de `~(align - 1)` |
| `free()` après `memalign()`, `src/libc/malloc.c:217` | Transmettait au firmware l'adresse d'une table interne au lieu de celle du bloc. | `tempAlign` utilisé à la place de `tempAlign->real` |
| Fermeture de toute application, `src/libc/malloc.c:158` | Transmettait au firmware 256 pointeurs jamais initialisés, avec un risque de plantage (déduit). | Champ `real` oublié dans `_align_block_create()` |
| `memset()`, `src/libc/string.c:337` | Ne faisait rien et renvoyait `NULL` si la valeur sortait de l'intervalle −128 à 255. | La norme C demande de la convertir en `unsigned char` |
| `memcmp()`, `src/libc/uclibc_memcmp.c:10` | Se trompait de signe quand un seul des deux octets comparés dépassait 127. | Comparaison en `char` signé |
| `strstr()`, `src/libc/string.c:57` | Quand le texte cherché était vide, renvoyait la fin de la chaîne au lieu de son début. | Longueur de la chaîne ajoutée à tort |
| Fichiers en mémoire (`fmemopen()`), `src/libc/stdio.c:197` | `feof()` restait vraie après un `fseek()`, et une lecture ou une écriture interdite renvoyait −1 au lieu de 0. | Indicateur de fin jamais remis à zéro |
| `assert()`, `src/libc/assert.h:12` | Une application qui l'utilisait sans définir `NDEBUG` échouait à l'édition de liens. | `_app_name` déclarée, mais définie nulle part |
| `clock()`, `src/libc/time.c:4` | Repassait à zéro toutes les 71 min 35 s, et `timer_total()` avec elle. La limite est maintenant de presque 12 heures. | Dépassement de capacité sur 32 bits |
| `gettimeofday()`, `src/libc/sys_time.c:5` | Microsecondes fausses, parfois négatives, dès que l'horloge système dépassait 35 min 47 s. | Dépassement de capacité sur 32 bits |
| `time()`, `localtime()` et `mktime()`, `src/libc/time.c:7` | `time()` renvoyait toujours −1, donc `srand(time(NULL))` donnait toujours la même suite. Les deux autres ne calculaient rien, et `gmtime()` n'existait pas. | Fonctions jamais écrites |

**Matériel** (`src/jz4740/`)

Ces bugs ont été constatés dans un modèle des registres, écrit d'après le manuel du processeur.

| Fonction | Problème | Cause |
|---|---|---|
| `emc_sdram_refresh_set()`, `emc.c:32` | Programmait toujours le diviseur 0 qui, d'après le manuel, coupe l'horloge de rafraîchissement de la mémoire. L'effet réel reste inconnu : selon un commentaire du même fichier, un registre voisin refusait les écritures. | Diviseur calculé, mais jamais utilisé |
| `cpu_clock_set()`, `cpu.c:21` | Les délais accordés à la mémoire ne convenaient qu'à une seule puce et pouvaient être plus courts que ceux du firmware. La latence CAS changeait aussi, sans que la puce en soit avertie. À 333 et 500 MHz, l'horloge de l'écran dépassait sa limite de 150 MHz. | Réglages du firmware ignorés, limites du manuel non vérifiées |
| Registres d'horloge et de mémoire, `cpm.h` et `emc.h` | Lus et écrits par morceaux, alors que le manuel impose des accès entiers. C'est sans doute pourquoi ils semblaient refuser les écritures (déduit). | Structures déclarées `__packed__` |
| `cpm_freq_set()`, `cpm.c:59` | Renvoyait toujours `false`, et changeait le diviseur de l'écran sans arrêter son horloge. | Dernière ligne de la fonction, étape oubliée |
| `cpm_freq_get()`, `cpm.c:43` et `:48` | Fréquences fausses pour les pixels de l'écran et pour la carte SD. | Diviseur lu sur 9 bits au lieu de 11, `+ 1` oublié |
| `cpm_pll_freq_calc()`, `cpm.c:180` | Acceptait des réglages hors des limites du manuel : 165 des 600 fréquences essayées, de 1 à 600 MHz. | Limites non vérifiées |
| `dma_free()` et `dma_copy()`, `dma.c:15` et `:36` | La première ne trouvait aucun canal libre au démarrage, la seconde refusait le premier transfert d'un canal. | Canal jamais utilisé pris pour un canal occupé |
| `dma_copy()`, `dma.c:36` | Copie fausse si le programme modifiait les octets voisins de la destination pendant le transfert : 299 essais sur 600. | Cache mal géré autour de la destination |
| `dma_copy()`, `dma.c:36` | Blocs mal alignés (174 essais sur 600), et bus gardé jusqu'à la fin du transfert, au détriment du son et de l'écran. | Taille des blocs choisie d'après la seule longueur, mode de transfert déconseillé par le manuel |
| `dma_set()`, `dma.c:106` | Remplissage faux dans 122 à 179 essais sur 600, selon la taille du motif. | Le DMA lit un bloc entier au lieu de répéter le motif |
| `dma_wait()`, `dma.c:24` | Attendait sans fin après une erreur d'adresse. | Bits d'erreur ignorés |

**Code désactivé**, maintenant retiré

| Fonction | Problème | Cause |
|---|---|---|
| Copie 16 bits de `memcpy`, en commentaire, `src/libc/string.c:309` | Sur une taille impaire, oubliait le dernier octet et en écrivait un de trop. | Indice faux |
| `_memcpy_fast()`, `src/libc/memcpy.c` | Copiait à l'envers : écrasait la source et laissait la destination intacte. | Opérandes inversés dans l'assembleur, registres modifiés non déclarés |

### 6.2 Relevés à la lecture

Ces points n'ont pas été reproduits avec le SDK d'origine, mais ils sont corrigés eux aussi.

- **`realloc()` sur un bloc aligné** recopiait toujours l'ancienne taille : si la nouvelle était plus petite, la copie débordait du bloc (`src/libc/malloc.c:195`).
- **L'étirement filtré et la réduction filtrée de 640×480** supposaient que le `stride` de l'image était égal à sa largeur. Quand les deux différaient, l'image était déformée (`src/sml/display.c:592` et `:584`).
- **`GetTickCount()`** donnait un résultat faux après 43 secondes (`include/dingoo/time.h:14`).
- **`setbuf()`** était une fonction vide (`src/libc/stdio.c:188`).
- **`strlen()`, `fread()` et `fwrite()`** étaient déclarées avec le type de retour `int` au lieu de `size_t`.
- **Des échecs d'allocation** passaient inaperçus, par exemple dans `timer_create()` et dans les tables de couleurs de `display_create()`.

### 6.3 Limites connues

- **Petits angles.** `fix16_asin()` et `fix16_atan()` sous-estiment les petites valeurs, jusqu'à 21 % : la première donne 0,090 pour 0,1, au lieu de 0,100. C'est l'approximation de libfixmath.
- **Attente du pilote SDL.** Avant chaque affichage, il attend la fin du transfert précédent sans rendre la main. Le système ne sait attendre que par pas de 10 ms, plus que la durée du transfert (déduit).
- **`SDL_DOUBLEBUF` et câble TV.** Si l'on branche le câble pendant le jeu, le téléviseur peut afficher le mauvais des deux buffers (déduit).
- **`SDL_Delay()`** ne peut pas attendre plus de 655 secondes environ.
- **Dates.** `localtime()` et `mktime()` ignorent les fuseaux horaires : l'heure est celle réglée sur la console.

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

Le second problème a été corrigé trois jours après la mise en commentaire, mais personne n'avait réactivé la version rapide. Elle est maintenant réécrite dans `src/libc/string.c`. L'ancien code a été retiré, y compris `src/libc/memcpy.c`, qui ne contenait que `_memcpy_fast()`.

## 8. Ce que dit la documentation du JZ4740

Les fiches techniques, le manuel de programmation et le guide de conception des cartes ont été lus, ainsi que les manuels du cœur XBurst, les notes et les programmes d'exemple du constructeur. Tous se trouvent dans le [dépôt de la communauté Ingenic](https://github.com/Ingenic-community/datasheets).

| Sujet | Ce que dit la documentation | Ce que le SDK en fait |
|---|---|---|
| Instruction `pref 30` | Elle est documentée pour le cœur XBurst-1, celui du JZ4740 : elle réserve une ligne de cache sans lire la mémoire. Elle est active par défaut. | `memcpy` et `memset` s'en servent (voir [3.1](#31-copier-et-remplir-la-mémoire-par-mots)). |
| Vitesse de la mémoire vive | D'après les chronogrammes du manuel, lire ou écrire une ligne de cache prend 10 à 15 cycles de mémoire. Si la mémoire tourne au tiers de la fréquence du processeur, cela fait 30 à 45 cycles de ce dernier (déduit). | L'hypothèse du simulateur, 40 et 36 cycles, est donc réaliste. |
| Fréquence | Le processeur est prévu pour 360 MHz, mais la console démarre à 336 MHz. Son horloge interne ne doit pas dépasser 500 MHz. | `cpu_clock_set(360000000)` apporte 7 % sans dépasser la fréquence prévue. Au-delà de 500 MHz, la fonction refuse. |
| Horloges, mémoire et DMA | Les registres ont des limites et un mode d'emploi précis. | Une dizaine de bugs corrigés (voir le tableau « Matériel » en [6.1](#61-confirmés-par-lexécution)) |
| Horloge temps réel (RTC) | Elle tient un compteur de secondes. | `time()` la lit. |
| Compteurs matériels (TCU) | Ils peuvent avancer 12 millions de fois par seconde. Dans les programmes du constructeur, le premier donne le rythme du système. | Rien encore (voir la [partie 9](#9-pistes-non-mesurées)) |
| Mesure des cycles (PMON) | Un registre interne sait compter les cycles, les instructions et les défauts de cache. Il est documenté pour le JZ4750, un processeur voisin. | Rien encore. S'il existe sur le JZ4740, il permettrait des mesures très précises sur console. |

Le reste ne concerne pas le SDK : le guide des cartes et les notes d'application traitent de l'alimentation, des quartz et du codec audio. Aucun de ces documents ne décrit les instructions MXU du JZ4740.

## 9. Pistes non mesurées

- **Instructions MXU.** Le processeur sait traiter plusieurs pixels ou échantillons à la fois (SIMD). Le SDK fournit un en-tête (`include/dingoo/jz_mxu.h`) et un script qui traduit ces instructions (`lib/mxu_as`), mais ne s'en sert nulle part. C'est la piste la plus prometteuse pour la transparence, le mixage et les filtres. Le simulateur ne connaît pas ces instructions.
- **DMA en arrière-plan.** Maintenant que `dma_copy()` fonctionne, les grosses copies pourraient se faire pendant que le processeur calcule autre chose.
- **Horloge plus fine.** Toutes les horloges du SDK avancent par pas de 10 ms : `clock()`, `timer_delta()`, `gettimeofday()` et `SDL_GetTicks()`. C'est trop grossier pour tenir une cadence régulière de 60 images par seconde. Un compteur matériel (TCU) ferait mieux.
- **Overclocking.** L'exemple `sml_overclock` propose 336, 360, 400 et 430 MHz. Au-delà de 360 MHz, le processeur sort de ses spécifications : ce choix joue sur la stabilité et l'autonomie, il doit donc revenir à l'utilisateur. La mémoire suit : avec ces quatre réglages, elle tourne au tiers de la fréquence du processeur, soit de 112 à 143 MHz.
- **Taille des fichiers `.app`.** L'option `--gc-sections` de l'éditeur de liens retirerait les fonctions inutilisées, à condition de compiler avec `-ffunction-sections`. Elle réduirait la taille, pas le temps de calcul. Il faudrait protéger les points d'entrée et `dingoo.o` avec `KEEP`.
- **Retrait de `-fno-builtin`.** GCC pourrait alors remplacer les petits appels à `memcpy` ou `strlen` par quelques instructions. Avec un GCC récent, il faudrait garder l'option pour `src/libc/` (voir la [partie 5](#5-ce-qui-ne-sert-à-rien)).
- **IPU.** Cette unité matérielle redimensionne les images, mais n'accepte que du YUV en entrée et ne peut pas agrandir plus de deux fois. Elle servirait à la vidéo, pas aux jeux.

## 10. Ce qui reste à valider sur console

Dans l'ordre conseillé :

| À essayer | Pourquoi | Ce qu'il faut voir |
|---|---|---|
| 1. Une application simple, recompilée | Les fonctions mémoire et l'instruction `pref 30` servent partout. | Image et son intacts. Sinon, recompiler le SDK avec `-DNO_PREF30` et comparer. |
| 2. `sml_overclock` | `cpu_clock_set()` règle désormais vraiment la mémoire vive. Au pire, la console se fige jusqu'à son redémarrage (déduit). | Aucun blocage après plusieurs minutes à chaque fréquence |
| 3. `DISPLAY_DIRECT` | On ignore si le firmware alterne deux buffers. | Aucun scintillement |
| 4. `sml_mixer_demo`, puis `sound_buffer_size_set(1024)` | Le mixeur a été réécrit, et un buffer court laisse moins de marge. | Son complet, sans craquement |
| 5. `time()` | La lecture de l'horloge matérielle vient du manuel. | La même heure que dans le menu de la console |
| 6. `dma_copy()` | Rien dans le SDK ne s'en sert, surtout vers l'écran. | Copie juste, sans gêner le son |

Une petite application pourrait enchaîner ces essais et afficher les durées. Elle reste à écrire. Comme l'horloge avance par pas de 10 ms, il faut répéter chaque opération pendant plusieurs secondes, puis calculer une moyenne.

## Annexe A. Mesures détaillées

Sauf mention contraire, les valeurs sont en cycles.

### A.1 Fonctions mémoire

| Opération | Avant | Après | Gain | Après, sans `pref 30` |
|---|---:|---:|---:|---:|
| `memcpy`, 153 600 octets hors cache | 1 305 842 | 462 123 | ×2,8 | 603 879 |
| `memcpy`, 4 096 octets en cache | 24 688 | 3 085 | ×8,0 | 2 951 |
| `memcpy`, 640 octets en cache | 3 952 | 601 | ×6,6 | 575 |
| `memcpy`, 640 octets, source décalée de 2 | 3 911 | 808 | ×4,8 | 811 |
| `memcpy`, 32 octets | 304 | 158 | ×1,9 | 154 |
| `memcpy`, 8 octets | 163 | 134 | ×1,2 | 134 |
| `memset`, 153 600 octets hors cache | 806 683 | 161 571 | ×5,0 | 353 109 |
| `memset`, 4 096 octets en cache | 16 457 | 1 757 | ×9,4 | 1 632 |
| `memmove` vers l'arrière, 4 096 octets | 32 884 | 3 457 | ×9,5 | 3 457 |
| `memcmp`, 1 024 octets égaux | 11 374 | 2 933 | ×3,9 | 2 933 |
| `strlen`, 200 caractères | 1 472 | 638 | ×2,3 | 638 |

### A.2 Image type

| Version | Cycles | Temps à 336 MHz | Gain |
|---|---:|---:|---:|
| Avant | 7 195 525 | 21,4 ms | – |
| Après | 1 693 989 | 5,0 ms | ×4,2 |
| Après, sans `pref 30` | 1 969 147 | 5,9 ms | ×3,7 |
| Après, avec `DISPLAY_DIRECT` | 1 228 274 | 3,7 ms | ×5,9 |
| Après, avec `DISPLAY_DIRECT`, sans `pref 30` | 1 361 423 | 4,1 ms | ×5,3 |

Le gain dépend de la vitesse supposée de la mémoire vive :

| Chargement et réécriture d'une ligne de cache | Avant | Après | Gain | Après, avec `DISPLAY_DIRECT` | Gain |
|---|---:|---:|---:|---:|---:|
| 25 et 20 cycles | 6 802 835 | 1 275 454 | ×5,3 | 958 100 | ×7,1 |
| 40 et 36 cycles (hypothèse retenue) | 7 195 525 | 1 693 989 | ×4,2 | 1 228 274 | ×5,9 |
| 60 et 50 cycles | 7 763 184 | 2 184 633 | ×3,6 | 1 555 678 | ×5,0 |
| 80 et 60 cycles | 8 328 238 | 2 630 332 | ×3,2 | 1 857 337 | ×4,5 |

Les fonctions qui pèsent le plus :

- avant : `gfx_tex_draw()` 68,7 %, `gfx_point_draw()` 13,1 %, `display_flip()` 8,4 %, `sprite_draw()` 6,8 %, `gfx_font_print()` 2,0 % ;
- après : `memcpy` 84,1 %, `sprite_draw()` 8,7 %, `gfx_font_print()` 3,0 %, `gfx_tex_draw()` 1,9 %, `gfx_rect_fill_draw()` 1,2 %.

### A.3 Son

| Décodage OGG | Cycles par échantillon stéréo | Part du processeur |
|---|---:|---:|
| Avant | 1 228 | 16,1 % |
| Après | 961 | 12,6 % |
| Après, compilé avec `-O2` | 959 | 12,6 % |
| Après, compilé avec GCC 12 et `-O2` | 891 | 11,7 % |
| Après, compilé avec GCC 12 et `-O3` | 880 | 11,6 % |

| Mixeur, pour un buffer de 43 ms | Avant | Après | Gain |
|---|---:|---:|---:|
| 1 voie stéréo | 67 928 | 11 903 | ×5,7 |
| 8 voies stéréo | 731 756 | 295 691 | ×2,5 |
| 8 voies mono | 722 591 | 354 588 | ×2,0 |
| 8 voies mono, en 8 bits à 22 050 Hz | refusé | 1 132 964 | – |

Le dernier cas prend 7,9 % du processeur : mieux vaut donc fournir des sons de 16 bits à 48 000 Hz.

Les fonctions qui pèsent le plus dans chaque décodeur :

| Décodeur | Avant | Après |
|---|---|---|
| MP3 | `synth_full` 44,1 %, `III_decode` 19,4 %, `dct32` 13,5 %, `III_imdct_l` 10,9 % | 31,6 %, 22,0 %, 17,8 % et 14,4 % |
| OGG | `mdct_backward` 45,3 %, `vorbis_book_decodevv_add` 11,2 %, fenêtrage 7,0 % | 33,8 %, 14,2 % et 9,4 % |

### A.4 Virgule fixe

| Fonction, pour 1 024 appels | Avant | Après | Gain |
|---|---:|---:|---:|
| `fix16_mul()` | 23 699 | 23 699 | aucun |
| `fix16_div()` | 197 242 | 126 728 | ×1,6 |
| `fix16_sin()`, nouveaux angles | 310 397 | 48 510 | ×6,4 |
| `fix16_sin()`, 32 angles répétés | 70 802 | 44 132 | ×1,6 |
| `fix16_sqrt()`, nouvelles valeurs | 1 007 154 | 262 789 | ×3,8 |
| `fix16_atan2()` | faux | 253 464 | – |
| `fix16_asin()` | faux | 503 850 | – |

### A.5 Compilateur et options, sur l'image type

| Compilateur et options | Avant | Après | Après, avec `DISPLAY_DIRECT` | `graphics.o` avant, en octets | `graphics.o` après, en octets |
|---|---:|---:|---:|---:|---:|
| GCC 4.1.2, `-O3` (réglage du SDK) | 7 195 485 | 1 687 980 | 1 222 256 | 12 080 | 14 224 |
| GCC 4.1.2, `-O3 -mtune=4kc` | 7 195 485 | 1 687 980 | 1 222 256 | 12 080 | 14 224 |
| GCC 4.1.2, `-O3 -funroll-loops` | 7 214 072 | 1 682 085 | 1 225 434 | 19 328 | 32 928 |
| GCC 4.1.2, `-O2` | 7 195 090 | 1 681 752 | 1 215 988 | 11 120 | 8 672 |
| GCC 4.1.2, `-Os` | 6 902 714 | 1 721 544 | 1 251 167 | 9 856 | 7 808 |
| GCC 12, `-O2` | 6 398 358 | 1 622 952 | 1 171 070 | 10 472 | 7 928 |
| GCC 12, `-O2 -mtune=4kc` | 6 393 652 | 1 633 174 | 1 181 293 | 10 392 | 7 864 |
| GCC 12, `-O3` | 6 618 893 | 1 628 092 | 1 176 222 | 14 456 | 10 776 |

La première ligne diffère un peu du tableau A.2, car les fonctions n'y sont pas aux mêmes adresses.

### A.6 SDL, `malloc` et `sprintf`

| Opération SDL | Avant | Après | Gain |
|---|---:|---:|---:|
| Copie opaque, 320×240 | 1 316 427 | 478 459 | ×2,8 |
| Copie opaque, 32×32 | 13 590 | 3 481 | ×3,9 |
| Copie avec couleur transparente, 32×32 | 12 759 | 12 747 | aucun |
| Remplissage, 200×100 | 95 640 | 95 640 | aucun |
| `SDL_UpdateRects()`, zone de 100×100 | 891 828 | 107 656 | ×8,3 |
| `SDL_Flip()`, avec `SDL_DOUBLEBUF` | 19 729 | 19 888 | aucun |
| `SDL_Flip()`, sans `SDL_DOUBLEBUF` | 19 729, mais l'écran scintille | 495 745 | – |

| Blocs déjà en mémoire | 0 | 100 | 1 000 | 5 000 |
|---|---:|---:|---:|---:|
| Une allocation et une libération, avant | 153 | 177 | 357 | 1 319 |
| Une allocation et une libération, après | 154 | 178 | 323 | 1 230 |

| Appel à `sprintf` | Avant | Après |
|---|---:|---:|
| `"%d"` | 5 910 | 5 015 |
| Ligne de score avec deux nombres | 11 417 | 10 425 |
| `"%.2f"` | 45 541 | 21 281 |

### A.7 Affichage et fichiers

| `display_flip()`, selon l'image | Avant | Après |
|---|---:|---:|
| 320×240, RGB565 | 605 502 | 472 485 |
| 320×240, RGB565, avec `DISPLAY_DIRECT` | – | 3 046 |
| 160×120 agrandie | 1 104 510 | 682 847 |
| 160×120 agrandie, avec filtre | 8 153 605 | 4 082 095 |
| 640×480 réduite, avec filtre | faux | 3 110 748 |
| Retournée (`DISPLAY_HFLIP`) | aucun affichage | 1 267 083 |
| Tournée (`DISPLAY_ROTATE`) | aucun affichage | 1 590 384 |
| Palette de 256 couleurs (CLUT8) | faux | 1 478 751 |
| RGBA5551 | non mesuré | 1 802 704 |
| RGB888 | faux | 2 130 359 |
| RGBA8888 | faux | 2 121 639 |

| Lecture de 4 000 octets | Avant | Après | Appels au firmware, avant | Appels au firmware, après |
|---|---:|---:|---:|---:|
| `fgetc()` | 586 476 | 181 688 | 8 001 | 17 |
| `fgets()` | 557 491 | 139 154 | 8 001 | 17 |
| `fread()` de 2 octets | 318 341 | 318 410 | 4 001 | 17 |
| `fread()` de 4 000 octets | 35 270 | 9 740 | 2 | 2 |

Ces durées ne comptent presque rien pour le firmware : sur console, c'est surtout le nombre d'appels qui compte (déduit).

## Annexe B. Refaire les mesures

Tout ce qui a servi aux mesures se trouve dans le dossier [`bench/`](bench/README.md) : le simulateur, les programmes de test et les résultats de référence. Avec Docker, une seule commande suffit :

```sh
bench/run.sh
```

Elle prépare les compilateurs, lance tous les tests avec le SDK d'origine, puis avec celui du dépôt, et compare les résultats à ceux de cette analyse. Il faut compter environ deux minutes, plus quelques minutes la première fois. Le [guide du banc](bench/README.md) présente les autres commandes : vérification avec QEMU, compilation de tout le SDK et de ses exemples, compilation avec GCC 12.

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
- **SDL :** seuls le pilote vidéo, l'horloge, le son et les copies d'images ont été examinés. Le pilote n'accepte que le mode 320×240 en 16 bits.

## Annexe D. Sources

**Processeur**

- [Manuel de programmation du JZ4740](https://github.com/Ingenic-community/datasheets/blob/main/JZ/4740/JZ4740_pm.pdf) : durée des instructions (section 2.3), DMA (4), horloges (5), RTC (6), compteurs (8), écran (11).
- [Fiche technique du JZ4740](https://github.com/Ingenic-community/datasheets/blob/main/JZ/4740/JZ4740_ds_20110720.pdf) : fréquence prévue de 360 MHz.
- [Manuel du cœur XBurst-1](https://github.com/Ingenic-community/datasheets/blob/main/Core/XBurst1_Core_PM.pdf), section 6.6.2 : instruction `pref 30`.
- [Note sur la mesure des performances](https://github.com/Ingenic-community/datasheets/blob/main/JZ/4750/internal/Pmon.pdf) : compteur de cycles du JZ4750 et réglage de `pref 30`.
- [Programmes d'exemple de la carte Pavo](https://github.com/Ingenic-community/datasheets/tree/main/JZ/4740/RD4740_Pavo) : µC/OS-II et Linux du constructeur.
- [Caractéristiques du JZ4740 dans le noyau Linux 3.2](https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/arch/mips/include/asm/mach-jz4740/cpu-feature-overrides.h?h=v3.2) : MIPS32 R1, instruction `pref`, absence du compteur de cycles habituel.
- [Gestion des pages dans le noyau OpenDingux](https://github.com/uli/opendingux-kernel/blob/jz-2.6.34/arch/mips/mm/page.c) : sur l'A320, `pref 30` (`Pref_PrepareForStore`) y sert déjà à effacer et à copier les pages.
- [Discussion NetBSD de 2002](https://mail-index.netbsd.org/port-mips/2002/10/01/0005.html) : `pref 30` n'a pas le même sens sur tous les processeurs MIPS.

**Console**

- [README du noyau OpenDingux pour l'A320](https://github.com/uli/opendingux-kernel/blob/jz-2.6.34/README-A320) : fréquence de 336 MHz au démarrage.
- [Discussion sur l'overclocking](https://pyra-handheld.com/boards/threads/new-improved-overclocker-application.49581) : rapport entre fréquence du processeur et fréquence de la mémoire.
- Dépôt d'origine du SDK, [issue 64](https://github.com/flatmush/dingoo-sdk/issues/64) (scintillement de SDL) et [issue 60](https://github.com/flatmush/dingoo-sdk/issues/60) (trigonométrie).

**Code et outils**

- [Toolchain GCC 4.1.2](https://storage.googleapis.com/google-code-archive-downloads/v2/code.google.com/dingoo-sdk/mipsel-4.1.2-nopic.tar.bz2), SHA-1 `c07fe5efcd7d3558ae4696148e4fed835b593f77`.
- [compiler-rt, version 3.9](https://github.com/llvm-mirror/compiler-rt/tree/release_39/lib/builtins) : routines flottantes.
- [libfixmath](https://github.com/PetteriAimonen/libfixmath) : `fix16_asin()`, `fix16_acos()`, `fix16_atan()` et `fix16_atan2()`.
- *Hacker's Delight*, de Henry S. Warren : division de `fix16_div()`.
