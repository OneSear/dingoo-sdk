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

Ce qui freinait les applications n'était ni le compilateur ni ses options, mais le SDK lui-même : il copiait la mémoire octet par octet et dessinait pixel par pixel. Avec les corrections, une image de jeu type se dessine cinq fois plus vite, et les applications prennent un tiers de mémoire vive en moins.

Cette image est dessinée avec SML, la bibliothèque maison du SDK (affichage, sprites, son, manette). Elle réunit un fond plein écran, 30 sprites, 40 tuiles, 6 rectangles et 4 lignes de texte.

| Version | Temps processeur par image | Gain |
|---|---:|---:|
| SDK d'origine | 21,4 ms | – |
| SDK corrigé | 3,9 ms | ×5,5 |
| SDK corrigé, avec l'option `DISPLAY_DIRECT` | 2,8 ms | ×7,5 |

À 60 images par seconde, on dispose de 16,7 ms par image. Avant, le dessin seul dépassait cette durée. Il en occupe maintenant moins d'un quart. Avec SDL, une image comparable passe de 10,5 à 4,0 ms (voir [3.8](#38-accélérer-sdl)).

**Principale réserve : rien n'a encore tourné sur une vraie console.** Toutes les durées viennent d'un simulateur.

### Ce qui a été amélioré

| Partie | Amélioration | Gain mesuré |
|---|---|---|
| 3.1 | Copier et remplir la mémoire par mots de 32 bits | ×7,6 à ×9,4 en cache, ×3,7 pour copier une image entière |
| 3.2 | Dessiner par lignes entières | fond ×9,1, sprites ×11,2, tuiles ×13,9, texte ×4,0 |
| 3.3 | Remplacer l'émulation des nombres flottants | ×1,9 à ×7,9 selon l'opération |
| 3.4 | Lire les images TGA par paquets | 903 appels au firmware au lieu de 460 825 |
| 3.5 | Activer l'instruction `madd` dans libmad | décodage MP3 : −27 % |
| 3.6 | Afficher sans recopier l'image, en option | 1,1 ms de moins par image |
| 3.7 | Réécrire `fix16_sqrt()` et `fix16_sin()` | ×3,8 et ×6,4 |
| 3.8 | Accélérer les copies, les mélanges et le mixage de SDL | image de jeu ×2,6, ou ×4,6 avec l'option `SDL_RLEACCEL` |
| 3.9 | Retirer des applications ce qui ne leur sert pas | −33 % de mémoire vive sur l'ensemble des exemples, plus 150 Ko pour certains |
| 3.10 | Ajouter miroir, zoom, transparence et disques à SML, et ranger des fichiers dans le `.app` | nouvelles fonctions |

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
| `SDL_Flip()` sans `SDL_DOUBLEBUF` | L'image est recopiée, ce qui supprime le scintillement mais prend 1,2 ms. | Demander `SDL_DOUBLEBUF` pour garder l'échange immédiat, et redessiner alors tout l'écran à chaque image. |
| `strlen()`, `fread()` et `fwrite()` | Elles renvoient un `size_t`, comme le veut la norme C : la valeur n'est jamais négative. | Revoir les tests comme `fread(…) < 0` ou `strlen(texte) - 1 >= 0`. |
| `cpu_clock_set()` | Les fréquences au-delà de 500 MHz sont refusées : c'est la limite du processeur. | Vérifier la valeur renvoyée. |
| `cpm_pll_freq_set()` | Elle attend les valeurs du registre. | Rien si elles viennent de `cpm_pll_freq_calc()`. |
| Fonction audio donnée à SDL | Elle dispose de 64 Ko de pile au lieu de 128. Le décodage OGG en utilise 23. | Ne pas y déclarer de très grands tableaux locaux. |
| `g_pGameDecodeBuf` | SML ne définit plus cette variable, et le lancement ne réserve plus 150 Ko pour elle. | Si l'application s'en sert, y déclarer `void* g_pGameDecodeBuf;`. Tout se passe alors comme avant. |
| Makefile de l'application | L'éditeur de liens sait retirer les fonctions inutilisées. | Ajouter `--gc-sections` à `LD_OPTS`, comme dans les exemples. Sans cette option, tout fonctionne, mais l'application reste plus grosse. |

Six nouveautés sont facultatives :

- l'affichage sans recopie, `DISPLAY_DIRECT` (voir [3.6](#36-afficher-sans-recopier-limage)) ;
- le miroir, le zoom, la transparence et les disques (voir [3.10](#310-ajouter-des-fonctions-du-sdk-officiel)) ;
- les fichiers rangés dans le `.app` (voir [3.10](#310-ajouter-des-fonctions-du-sdk-officiel)) ;
- les fonctions `float`, comme `sinf()` et `sqrtf()` (voir [3.3](#33-accélérer-les-nombres-flottants)) ;
- le réglage du délai du son, `sound_buffer_size_set()` (voir la [partie 4](#4-gains-secondaires)) ;
- les sons de 8 bits ou d'une autre fréquence que 48 000 Hz.

## 2. Méthode et fiabilité

### 2.1 Mesures

- Le code du SDK a été compilé avec la toolchain officielle (GCC 4.1.2) et les options de ses Makefiles.
- Il a ensuite tourné dans `mipsim`, un simulateur écrit pour cette analyse et conservé dans le dossier [`bench/`](bench/README.md). Celui-ci compte les cycles d'après le manuel du JZ4740 : durée des instructions, caches, prédiction de branchement.
- Chaque test est lancé deux fois : avec le SDK d'origine, puis avec le SDK corrigé.
- Les 113 programmes de test donnent les mêmes résultats (pixels, sons, textes) dans QEMU. Cela valide les calculs, pas les durées.
- Les durées en millisecondes supposent un processeur à 336 MHz, sa fréquence au démarrage.
- L'application de test écrite par les auteurs du SDK réussit tous ses essais.
- Les 21 exemples du SDK, dont un nouveau, vont jusqu'au bout dans le simulateur, où un petit programme joue le rôle du firmware.
- Sur les 20 exemples d'origine, 16 donnent les mêmes images, les mêmes sons et les mêmes fichiers qu'avec le SDK d'origine. Trois autres diffèrent à cause de bugs corrigés : une courbe un peu plus juste et, pour `sml_mixer_demo`, un son stéréo complet. Le dernier, `sml_overclock`, n'a pas pu être comparé : sa version d'origine s'arrête dans le simulateur, qui n'imite pas les horloges.

Les fonctions réécrites ont été comparées au résultat exact, ou à une version simple et lente écrite pour l'occasion. Il n'y a aucun écart, sauf les arrondis chiffrés en [3.3](#33-accélérer-les-nombres-flottants), [3.5](#35-activer-madd-dans-libmad), [3.7](#37-réécrire-fix16_sqrt-et-fix16_sin), [3.8](#38-accélérer-sdl) et [6.3](#63-limites-connues) :

| Domaine | Essais |
|---|---|
| Mémoire | 1 500 essais au hasard pour chacune des quatre familles de fonctions, puis 78 592 sur les petites tailles et tous les alignements |
| Dessin | 1 800 dessins au hasard, puis 86 229 autour des bords exacts d'une petite image, et 34 560 pour les nouvelles fonctions |
| Affichage | 528 images : tous les formats, plusieurs tailles, tous les retournements et filtres |
| SDL | 14 sortes de copies d'images, 200 dessins avec et sans RLE, 3 584 mélanges de sons |
| Son | 120 mixages et 8 sortes de sons joués |
| Virgule fixe | plus de 200 millions de divisions, toutes les racines carrées possibles et 411 775 angles sur un tour |
| Nombres flottants | 60 528 calculs, comparés à la norme IEEE 754, et 70 millions de valeurs pour les fonctions `float` de libm |
| Textes | 18 734 textes de `sprintf()`, comparés à ceux de Linux |
| Fichiers et images | 12 000 opérations sur fichiers, 8 sortes d'images TGA et 236 fichiers rangés dans un `.app` |
| Dates | chaque jour de 1902 à 2037 |

### 2.2 Niveaux de preuve

| Mention | Signification |
|---|---|
| Mesuré | Nombre de cycles ou d'appels relevé dans le simulateur |
| Exécuté | Comportement constaté en faisant tourner le code du SDK |
| Lu | Constat tiré de la lecture du code ou de la documentation, sans exécution |
| Déduit | Conclusion logique qui reste à confirmer |

### 2.3 Limites

- **Mémoire vive.** Sa vitesse réelle est la plus grande inconnue. Le simulateur suppose 40 cycles pour charger une ligne de cache et 36 pour la réécrire. Selon l'hypothèse retenue, le gain sur l'image type va de ×3,6 à ×7,4, ou de ×5,2 à ×9,9 avec `DISPLAY_DIRECT`.
- **Instructions `pref 30` et `pref 4`.** Elles sont documentées pour ce processeur, mais leur effet n'a pas été mesuré sur console. Sans `pref 4`, l'image type prendrait 4,6 ms au lieu de 3,9, ou 3,2 au lieu de 2,8 avec `DISPLAY_DIRECT`. Sans les deux, elle prendrait 5,4 et 3,6 ms.
- **Image type.** Elle est artificielle. Le gain porte sur le dessin, pas sur la logique du jeu.
- **Audio.** Les décodeurs ont été mesurés sur deux secondes de son stéréo à 44,1 kHz.
- **Gemei A330.** Cette console, équipée d'un autre processeur (CC1800, de type ARM), partage une partie du code. Tout se compile pour elle, et les fonctions mémoire ont été essayées en version ARM, sans erreur. Mais aucune durée n'a été mesurée pour son processeur.

## 3. Améliorations prioritaires

### 3.1 Copier et remplir la mémoire par mots

**Avant.** Au lancement de chaque application, `dl_patch()` remplace les fonctions `memcpy` et `memset` du firmware par celles du SDK (`src/libc/entry_point.c:141`). Or ces dernières traitaient un octet à la fois (`src/libc/string.c:261` et `:337`), ce qui coûte 4 à 6 cycles par octet. `memmove`, `memcmp` et `strlen` avaient le même défaut. SDL était touchée elle aussi, car `SDL_memcpy` n'est qu'un autre nom de `memcpy`.

**Correction.** `memcpy` et `memset` alignent la destination, puis traitent huit mots par tour de boucle. Si la source n'est pas alignée, les instructions `lwl` et `lwr` s'en chargent. `memmove`, `memcmp` et `strlen` travaillent aussi par mots.

À partir de 512 octets, deux instructions évitent en plus d'attendre la mémoire vive :

- `pref 30` réserve chaque ligne de cache avant de l'écrire : le processeur ne lit plus en mémoire des données qu'il va écraser ;
- `pref 4`, dans `memcpy`, charge la suite de la source pendant que la copie continue.

**Gain mesuré**, en cycles :

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| `memcpy`, une image (153 600 octets) | 1 305 842 | 356 450 | ×3,7 |
| `memcpy`, 4 096 octets en cache | 24 688 | 3 257 | ×7,6 |
| `memset`, une image | 806 683 | 161 531 | ×5,0 |
| `memset`, 4 096 octets en cache | 16 457 | 1 794 | ×9,2 |
| Copie SDL opaque, 320×240 | 1 316 427 | 392 876 | ×3,4 |
| Copie SDL opaque, 32×32 | 13 590 | 3 103 | ×4,4 |

**Points de vigilance.**

- La copie doit toujours progresser vers l'avant : `memmove` en dépend quand les deux zones se chevauchent.
- `pref 30` efface le contenu de la ligne de cache. Le code ne l'utilise donc que pour des lignes entièrement réécrites, et jamais quand la source commence moins de 32 octets après la destination.
- `pref 4` ne doit jamais viser une adresse après la fin de la source : un transfert DMA est peut-être en train d'y écrire.
- D'autres processeurs MIPS donnent un autre sens à `pref 30`. Pour s'en passer, il suffit de compiler le SDK avec `-DNO_PREF30`. L'option `-DNO_PREF4` retire l'autre instruction.

### 3.2 Dessiner par lignes

**Avant.** Les fonctions de dessin recalculaient l'adresse et revérifiaient les bords de l'écran à chaque pixel. Les sprites ont beau être stockés par segments (RLE), `sprite_draw()` appelait `gfx_point_draw()` pour chacun de leurs pixels.

**Correction.** La zone à dessiner est découpée une seule fois, avant la boucle, puis le code copie ou remplit des lignes entières. Les plus courtes, celles des tuiles et des sprites, sont copiées sur place, sans appeler `memcpy`.

**Gain mesuré**, en cycles :

| Dessin | Emplacement | Avant | Après | Gain |
|---|---|---:|---:|---:|
| Fond 320×240 | `src/sml/graphics.c:785` | 3 236 068 | 357 333 | ×9,1 |
| Tuile 32×32 | `src/sml/graphics.c:785` | 38 969 | 2 798 | ×13,9 |
| Sprite 32×32, en forme de disque | `src/sml/sprite.c:258` | 45 032 | 4 017 | ×11,2 |
| Rectangle plein 100×50 | `src/sml/graphics.c:541` | 86 028 | 6 564 | ×13,1 |
| Contour de rectangle 100×50 | `src/sml/graphics.c:511` | 5 021 | 1 342 | ×3,7 |
| Triangle plein de 100×100 | `src/sml/graphics.c:771` | 21 290 | 11 474 | ×1,9 |
| Texte, 13 caractères 8×8 | `src/sml/graphics.c:894` | 33 751 | 8 471 | ×4,0 |
| Effacement de l'écran | `src/sml/graphics.c:64` | 354 873 | 161 687 | ×2,2 |

Sur l'image type, le processeur passe maintenant 61 % du temps à attendre la mémoire vive, contre 14 % avant. C'est donc elle, et non plus le calcul, qui limite la vitesse.

### 3.3 Accélérer les nombres flottants

**Avant.** Le processeur n'a pas d'unité de calcul flottant. Chaque opération sur un `float` ou un `double` appelle donc une routine logicielle (soft-float). Celles de GCC 4.1.2 sont génériques et lentes.

**Correction.** Celles de compiler-rt, issues de LLVM (double licence MIT et UIUC), les remplacent. Elles sont dans `src/libgcc/`, et le script `install` les place dans `lib/libgcc.a`. L'addition, la soustraction et la multiplication ont ensuite été réécrites en assembleur : pour elles, compiler-rt ne traite plus que les cas rares, comme les infinis. Les applications n'ont rien à changer.

**Gain mesuré**, en cycles par opération :

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| `float` : multiplication | 231 | 48 | ×4,8 |
| `float` : addition | 240 | 64 | ×3,8 |
| `float` : division | 484 | 159 | ×3,0 |
| `float` : comparaison | 145 | 33 | ×4,4 |
| Conversion de `float` en `int` | 74 | 38 | ×1,9 |
| Conversion de `int` en `float` | 214 | 27 | ×7,9 |
| `double` : multiplication | 418 | 78 | ×5,4 |
| `double` : addition | 325 | 78 | ×4,2 |

**Exactitude.** Les 60 528 calculs comparés à la norme IEEE 754 comprennent les valeurs extrêmes : zéros signés, infinis, NaN, nombres minuscules.

- Tous les résultats sont justes. Les multiplications de GCC 4.1.2 se trompaient parfois sur le dernier bit des résultats minuscules, sous 10⁻³⁸ environ en `float` et 10⁻³⁰⁸ en `double`.
- La division de compiler-rt renvoyait 0 pour ces mêmes résultats. Ce défaut est corrigé dans la copie du SDK.
- Une seule différence demeure : la conversion en `int` de NaN ou d'un nombre trop grand. Le C ne définit pas ce cas, et la valeur obtenue peut changer.

**Fonctions `float`.** La bibliothèque mathématique du SDK ne savait calculer qu'en `double`. Elle propose maintenant `sinf()`, `cosf()`, `tanf()`, `asinf()`, `acosf()`, `atanf()`, `atan2f()`, `sqrtf()`, `floorf()`, `ceilf()` et `fabsf()`. Toutes calculent surtout avec des entiers. En cycles :

| Calcul | En `double` | En `float` | Gain |
|---|---:|---:|---:|
| Sinus | 2 818 | 208 | ×13,5 |
| Racine carrée | 1 075 | 126 | ×8,5 |
| `atan2()` et `atan2f()` | 3 133 | 370 | ×8,5 |
| Longueur d'un vecteur | 1 232 | 278 | ×4,4 |

Leur erreur ne dépasse pas deux unités sur le dernier bit. `expf()`, `logf()`, `log10f()`, `powf()` et `fmodf()` existent aussi, mais elles appellent la version `double` : elles ne sont pas plus rapides.

La virgule fixe garde l'avantage dans les boucles critiques : un appel à `fix16_mul()` coûte environ 23 cycles, contre 48 pour une multiplication `float`.

### 3.4 Lire les images TGA par paquets

**Avant.** Le chargement d'une image lisait chaque pixel avec trois appels à `fread()` d'un octet (`src/sml/graphics.c:102`). Chacun en déclenchait deux vers le firmware, car `fread()` n'avait pas de buffer (`src/libc/stdio.c:297`). Une image de 320×240 en demandait ainsi 460 825.

**Correction.** L'en-tête est lu d'un seul coup, puis l'image par paquets de 128 pixels. Les fichiers compressés, de 16 bits et de 32 bits sont maintenant acceptés.

**Gain mesuré.** On passe à 903 appels, et le temps processeur descend de 99,7 à 12,0 ms (×8,3). Le coût réel du firmware et de la carte mémoire s'y ajoute : le simulateur ne le connaît pas.

Le dépôt contient un précédent. Le commit `88bcc55` a regroupé les écritures lors de l'enregistrement d'un TGA. D'après son message, l'opération est passée d'une minute à environ cinq secondes sur la Gemei A330.

### 3.5 Activer `madd` dans libmad

**Avant.** Le décodeur MP3 enchaînait une multiplication et une addition là où le processeur sait faire les deux en une instruction, `madd`. Le code existait, mais l'option qui l'active manquait dans `src/libmad/Makefile:15`.

**Correction.** L'option `-DHAVE_MADD_ASM` a été ajoutée à `MAD_OPTS`.

**Gain mesuré**, sur un MP3 à 128 kbit/s :

| Réglage | Cycles par trame | Part du processeur | Écart maximal sur le son |
|---|---:|---:|---:|
| Avant | 1 210 975 | 13,8 % | – |
| Après | 885 337 | 10,1 % | 1 sur 32 767 |
| Après, compilé avec `-O3` | 896 473 | 10,2 % | 1 sur 32 767 |
| Après, avec `-DOPT_SPEED` au lieu de `-DOPT_ACCURACY` | 739 366 | 8,4 % | 2 sur 32 767 |

Ces écarts sont inaudibles. Les deux dernières lignes sont des variantes que le SDK n'utilise pas.

**Portée.** Seules les applications qui appellent libmad directement en profitent. SDL_mixer est compilé sans le MP3 (`src/SDL/Makefile:50`), et aucun exemple du SDK n'utilise libmad.

### 3.6 Afficher sans recopier l'image

**Avant.** À chaque affichage, `display_flip()` recopiait les 153 600 octets de l'image dans le framebuffer (`src/sml/display.c:377`). Cette recopie prenait 1,8 ms, soit 10,8 % du processeur à 60 images par seconde.

**Correction.** La recopie reste le réglage normal, mais ne prend plus que 1,1 ms. L'option `DISPLAY_DIRECT` la supprime : l'application dessine directement dans la mémoire de l'écran, et `display_flip()` ne coûte plus que 2 892 cycles, soit moins de 0,01 ms. Elle économise aussi les 150 Ko de cette image.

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
| `fix16_sin()`, angles déjà calculés | ×1,9 | idem |

### 3.8 Accélérer SDL

**Avant.** SDL copiait et mélangeait les pixels un par un (`src/SDL/src/video/SDL_blit_N.c:2158`, par exemple). Or une valeur lue en mémoire ne peut servir que quatre cycles plus tard : le processeur attendait à chaque pixel. L'option `SDL_RLEACCEL` pouvait même ralentir le dessin. Pour afficher un sprite tiré d'une planche, SDL parcourait toutes les lignes situées au-dessus (`src/SDL/src/video/SDL_RLEaccel.c:839`).

**Correction.** Les copies en 16 bits lisent plusieurs pixels d'avance, puis les écrivent sans branchement. Une image dont on ne dessine que de petites parties n'utilise plus le RLE. Le remplissage et le mixage ont été réécrits eux aussi.

**Gain mesuré**, en cycles :

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| Image de jeu | 3 515 901 | 1 347 265 | ×2,6 |
| Image de jeu avec `SDL_RLEACCEL`, fond décalé d'un pixel | 6 343 685 | 1 378 931 | ×4,6 |
| Sprite 32×32 transparent | 12 222 | 5 094 | ×2,4 |
| Sprite 32×32 translucide | 23 944 | 15 323 | ×1,6 |
| Sprite 32×32 transparent et translucide | 106 595 | 18 732 | ×5,7 |
| `SDL_MixAudio()`, 500 valeurs au volume maximal | 17 120 | 4 509 | ×3,8 |

L'image de jeu réunit un fond plein écran, 40 tuiles, 30 sprites transparents, 10 sprites translucides, 8 images de 32 bits et 24 lettres.

**Exactitude.** Les sons mélangés sont identiques. Les pixels aussi, sauf dans deux cas où l'arrondi change :

- les images de 32 bits en RLE, qui restent aussi précises ;
- les sprites à la fois transparents et translucides, qui le sont un peu moins : l'écart avec le mélange exact peut atteindre 2,4 niveaux de couleur au lieu de 0,9, comme pour les autres mélanges en 16 bits de SDL. En échange, ils ont les mêmes couleurs avec et sans RLE.

### 3.9 Réduire la mémoire vive occupée

**Avant.** La console n'a que 32 Mo de mémoire vive. Pourtant, une application embarquait un fichier entier du SDK dès qu'elle utilisait une de ses fonctions. L'option `-O3` grossissait aussi le code, le plus souvent sans l'accélérer. SDL réservait 128 Ko pour la pile du son, et `src/sml/fixmath.c` 96 Ko pour ses tables. Enfin, le lancement de chaque application réservait 150 Ko pour une image de l'écran, même si elle ne s'en servait pas. Le code qui s'en charge, `lib/dingoo.o`, était fourni sans ses sources.

**Correction.** Chaque fonction a maintenant sa propre section (`-ffunction-sections -fdata-sections`), et l'éditeur de liens retire celles qui ne servent pas (`--gc-sections`). Tout est compilé avec `-O2`, sauf `memcpy` et ses voisines, le mixeur et la virgule fixe, qui restent en `-O3`. La pile du son de SDL prend 64 Ko, et les tables 4 Ko. Le code de lancement a été réécrit dans `src/dingoo/`. Il passe de 9 552 à 1 840 octets et ne réserve plus rien : `display_create()` demande elle-même la mémoire de l'image, si elle en a besoin.

**Gain mesuré** sur la mémoire occupée au chargement, en octets :

| Exemple | Avant | Après | Gain |
|---|---:|---:|---:|
| `sml_sprite_demo` | 85 596 | 46 348 | −46 % |
| `sml_audio_demo` | 192 020 | 48 572 | −75 % |
| `sdl_hello_world` | 401 692 | 255 352 | −36 % |
| `SDLPong` | 1 210 088 | 896 908 | −26 % |
| `fgl_cube_demo` | 276 404 | 246 748 | −11 % |
| Ensemble des 20 exemples | 4 667 784 | 3 106 356 | −33 % |

Les 150 Ko du lancement s'ajoutaient à ces chiffres. Neuf exemples sur vingt les économisent : ceux qui utilisent `fgl` ou SDL, ceux qui n'affichent rien, et `zaxxon_hello_world`, qui écrit directement dans la mémoire de l'écran. Les autres en ont besoin pour dessiner, sauf avec `DISPLAY_DIRECT` (voir [3.6](#36-afficher-sans-recopier-limage)).

Les fichiers `.app` perdent 30 % au total. L'[annexe A.8](#a8-mémoire-occupée-par-les-exemples) donne le détail. Les exemples qui utilisent la bibliothèque 3D `fgl` gagnent peu, car elle ne peut pas être recompilée.

**Points de vigilance.**

- Une application qui a son propre Makefile doit ajouter `--gc-sections` à `LD_OPTS`.
- Cette option retire aussi les fonctions que seul le firmware appelle. Le script `src/dingoo/dingoo.xn` garde donc celles des fichiers `.sim` : `GetFileType()`, `GetDefaultPath()` et `GetModuleName()`.
- La fonction audio donnée à SDL planterait si elle utilisait plus de 64 Ko de pile. Le décodage OGG en prend 23. La taille se règle dans `src/SDL/src/audio/dingoo/dingoo_sound.h`.

### 3.10 Ajouter des fonctions du SDK officiel

**Avant.** Le SDK officiel de la console, S2DSDK, proposait des fonctions qui manquaient ici. Il ne contient aucune licence, seulement un copyright de China Chip : nous en avons donc repris les idées et le format des fichiers, mais pas le code.

**Dessin.** SML sait maintenant dessiner avec un miroir, une autre taille ou de la transparence. En cycles :

| Fonctions | Dessin mesuré | Image | Sprite en forme de disque |
|---|---|---:|---:|
| `gfx_tex_draw_flip()` et `sprite_draw_flip()` | Miroir, 32×32 | 4 356 | 7 159 |
| `gfx_tex_draw_scaled()` et `sprite_draw_scaled()` | Zoom, de 32×32 à 64×64 | 24 104 | 41 192 |
| `gfx_tex_draw_alpha()` et `sprite_draw_alpha()` | Transparence de 128 sur 255, 32×32 | 8 989 | 11 435 |
| Les mêmes | Autre transparence, 32×32 | 17 373 | 16 787 |

`gfx_rect_fill_draw_alpha()` assombrit tout l'écran en 1,5 ms avec une transparence de 128, et en 3,0 ms avec une autre. `gfx_circle_draw()` et `gfx_circle_fill_draw()` tracent des cercles et des disques.

**Fichiers dans le `.app`.** `elf2app` y range les fichiers indiqués après le nom de l'application. Un jeu peut ainsi tenir en un seul fichier :

```sh
elf2app mon_jeu font.tga sprite.tga bounce.wav
```

L'application les ouvre ensuite avec le préfixe `res:` :

```c
gfx_font* tempFont = gfx_font_load("res:font.tga", COLOR_BLACK);
```

Tout ce qui passe par `fopen()` accepte ce préfixe, y compris SDL. `SDLPong`, modifié pour l'essai, donne les mêmes images et le même son quand son image, sa police et son bruitage sont dans le `.app`. L'exemple `sml_resource_demo` montre l'ensemble, et `doc/CCDL_APP_Format.txt` décrit le format.

**Exactitude.** Les nouvelles fonctions de dessin ont été comparées point par point à un modèle simple. Quant à `elf2app`, il range les 236 fichiers d'une application officielle exactement comme elle.

**Points de vigilance.**

- Un fichier ouvert reste entier en mémoire vive jusqu'à `fclose()`. Un son WAV occupe donc deux fois sa taille pendant son chargement, et `SDLPong` a besoin de 112 Ko de plus.
- Ces fichiers ne peuvent pas être modifiés. Leur nom est rangé sans dossier et en minuscules : `elf2app` refuse deux fichiers du même nom.
- Leur lecture dépend de fonctions du firmware, comme `dl_res_open()`. Les applications officielles s'en servent, mais ce SDK ne les a encore jamais appelées sur une console.

## 4. Gains secondaires

Tous sont appliqués. Sauf mention contraire, les effets sont mesurés.

| Sujet | Avant | Après | Effet |
|---|---|---|---|
| Mixeur audio, `src/sml/sound.c:66` | Relisait ses variables globales à chaque valeur traitée | Les garde dans des variables locales | 8 voies stéréo : 2,1 % du processeur au lieu de 5,1 % |
| Décodage OGG (Tremor), `src/tremor/misc.h:53` | `MULT32` passait par une union de 64 bits | Deux instructions suffisent : `mult` et `mfhi` | −22 % avec les nouvelles fonctions mémoire, son identique au bit près |
| `memmove`, `memcmp` et `strlen` | Octet par octet | Par mots | ×9,4, ×3,8 et ×2,1 |
| `fix16_div()` | Division en 64 bits | Instruction `divu` | ×1,6, résultats identiques |
| `sprintf()` et sa famille, `src/libc/snprintf.c:238` | Plusieurs allocations par appel, nombres à virgule calculés en `double` | Une seule lecture du format, sans allocation, avec des entiers | `"%d"` : 902 cycles au lieu de 5 910 ; `"%.2f"` : 1 094 au lieu de 45 541 |
| `malloc()` et `free()`, `src/libc/malloc.c` | Recherche découpée en plusieurs fonctions, et une table de 4 Ko toujours réservée pour `memalign()` | Une seule boucle, et une table créée au premier besoin | ×1,2 à ×1,4 |
| `SDL_GetTicks()` | Formule en `double` | En entiers | 132 cycles au lieu de 1 612 |
| `fgetc()` et `fgets()`, `src/libc/stdio.c:543` | Deux appels au firmware par caractère lu | Buffer de lecture de 512 octets | 17 appels au lieu de 8 001 pour lire 4 000 octets, ×3,2 et ×3,5 en temps processeur |
| Mise à jour d'une partie de l'écran avec SDL | Pixels recopiés un par un | Lignes entières | ×7,8 pour une zone de 100×100 |
| Étirement filtré, `src/sml/display.c:89` | Table de 64 Ko | Calcul sans table | ×2,0 |
| Tables de `src/sml/fixmath.c` | 96 Ko, soit six fois le cache de données du processeur | 4 Ko | Les autres données restent en cache plus longtemps (déduit) |
| Délai du son, `src/sml/sound.c:26` | Trois buffers de 43 ms : plus d'un dixième de seconde de retard possible | `sound_buffer_size_set()` peut les réduire à 21 ms | Meilleure réactivité, à essayer sur console |
| `dma_wait()`, `src/jz4740/dma.c:24` | Attendait par pas de 10 ms | Surveille d'abord le transfert pendant environ 2 ms | 1 ms au lieu de 10 pour un transfert de 1 ms |
| Enregistrement d'un TGA quand la mémoire est presque pleine | Écrivait par petits morceaux | Écrit par paquets | 42 appels au firmware au lieu de 6 013 |

## 5. Ce qui ne sert à rien

Ces pistes semblaient prometteuses, mais les mesures les ont écartées. Sauf mention contraire, elles ont été refaites avec le SDK corrigé :

| Piste | Résultat |
|---|---|
| `-O3` au lieu de `-O2` | même vitesse, et `graphics.o` 43 % plus gros. Le SDK est donc passé à `-O2` (voir [3.9](#39-réduire-la-mémoire-vive-occupée)). |
| `-Os` | 2 % plus lent, mais `graphics.o` 17 % plus petit |
| `-mtune=4kc` | identique |
| `-funroll-loops` | 5 % plus lent, et `graphics.o` 2,4 fois plus gros |
| Intégrer `fix16_mul()` à l'appelant (inlining) | ×1,09 seulement, mesuré avec le SDK d'origine |
| Retirer `-D_DEBUG` | aucun effet, car rien dans le SDK n'en dépend (lu) |

**Changer de compilateur** ne rapporte plus rien sur l'image type : GCC 12 y est 2 % plus lent. Il gagne encore 7 % sur le décodage OGG et 10 % sur le décodage MP3. Les bibliothèques C du SDK se compilent désormais avec lui sans erreur (vérifié avec `bench/run.sh gcc12`). Il faut garder `-fno-builtin`, déjà présente dans les Makefiles : sans elle, GCC 12 remplace la boucle de `memset` par un appel à `memset`, qui s'appelle alors elle-même sans fin.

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
| `sprintf()` et sa famille, `src/libc/snprintf.c:796` et `:949` | 4 830 textes faux sur 18 734. `%6.0f` n'écrivait que 5 caractères, `%llu` perdait le premier chiffre d'un nombre de 20 chiffres, `%#x` oubliait `0x`, `%hd` et `%hhd` ne ramenaient pas la valeur à 16 ou 8 bits, et `%5c` ignorait la largeur. | Cas oubliés |
| `vfprintf()`, `src/libc/snprintf.c:1193` | Renvoyait 1 au lieu du nombre de caractères. Au-delà de 4 095 caractères, elle écrivait dans le fichier ce qui suit son buffer en mémoire. | Longueur non vérifiée |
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
- **`elf2app`** ne signalait pas une écriture incomplète, par exemple sur un disque plein (`tools/elf2app/src/app.c:328`).
- **`strlen()`, `fread()` et `fwrite()`** étaient déclarées avec le type de retour `int` au lieu de `size_t`.
- **Des échecs d'allocation** passaient inaperçus, par exemple dans `timer_create()` et dans les tables de couleurs de `display_create()`.

### 6.3 Limites connues

- **Petits angles.** `fix16_asin()` et `fix16_atan()` sous-estiment les petites valeurs, jusqu'à 21 % : la première donne 0,090 pour 0,1, au lieu de 0,100. C'est l'approximation de libfixmath.
- **Attente du pilote SDL.** Avant chaque affichage, il attend la fin du transfert précédent sans rendre la main. Le système ne sait attendre que par pas de 10 ms, plus que la durée du transfert (déduit).
- **`SDL_DOUBLEBUF` et câble TV.** Si l'on branche le câble pendant le jeu, le téléviseur peut afficher le mauvais des deux buffers (déduit).
- **`SDL_Delay()`** ne peut pas attendre plus de 655 secondes environ.
- **Formats de `sprintf()`.** `%e`, `%g` et `%a` s'écrivent comme `%f`. Quant à `%.0f`, il arrondit 0,5 à 1, alors que Linux choisit le chiffre pair.
- **Dates.** `localtime()` et `mktime()` ignorent les fuseaux horaires : l'heure est celle réglée sur la console.
- **`GUI_Unlock()`.** Cette fonction du firmware est inutilisable, car `elf2app` la cherche sous le nom `GUI_Unloc` (`tools/elf2app/import:127`). Rien dans le SDK ne l'appelle, et son vrai nom reste à vérifier : le SDK officiel ne la mentionne pas.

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
| Instruction `pref` | Elle est documentée pour le cœur XBurst-1, celui du JZ4740. `pref 30` réserve une ligne de cache sans lire la mémoire. Les autres variantes, comme `pref 4`, chargent une ligne en avance sans bloquer le processeur. | `memcpy` et `memset` s'en servent (voir [3.1](#31-copier-et-remplir-la-mémoire-par-mots)). |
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
- **Autres copies de SDL.** Celles qui partent d'images de 8 bits translucides ou de 32 bits transparentes n'ont pas été accélérées. Mieux vaut convertir ces images au format de l'écran avec `SDL_DisplayFormat()`.
- **Retrait de `-fno-builtin`.** GCC pourrait alors remplacer les petits appels à `memcpy` ou `strlen` par quelques instructions. Avec un GCC récent, il faudrait garder l'option pour `src/libc/` (voir la [partie 5](#5-ce-qui-ne-sert-à-rien)).
- **IPU.** Cette unité matérielle redimensionne les images, mais n'accepte que du YUV en entrée et ne peut pas agrandir plus de deux fois. Elle servirait à la vidéo, pas aux jeux.

## 10. Ce qui reste à valider sur console

Dans l'ordre conseillé :

| À essayer | Pourquoi | Ce qu'il faut voir |
|---|---|---|
| 1. Une application simple, recompilée | Le code de lancement est nouveau. Les fonctions mémoire et les instructions `pref 30` et `pref 4` servent partout. | Image et son intacts. Sinon, voir les deux conseils sous ce tableau. |
| 2. `sml_resource_demo` | Ce SDK n'a jamais lu de fichiers rangés dans un `.app`. | Trois chars, un soleil et du texte, puis un son avec A. L'écran devient rouge si un fichier n'a pas pu être lu. |
| 3. `tga_viewer.sim` | Le firmware appelle lui-même trois de ses fonctions. | Une image TGA s'ouvre depuis le menu de la console |
| 4. `sml_overclock` | `cpu_clock_set()` règle désormais vraiment la mémoire vive. Au pire, la console se fige jusqu'à son redémarrage (déduit). | Aucun blocage après plusieurs minutes à chaque fréquence |
| 5. `DISPLAY_DIRECT` | On ignore si le firmware alterne deux buffers. | Aucun scintillement |
| 6. `sml_mixer_demo`, puis `sound_buffer_size_set(1024)` | Le mixeur a été réécrit, et un buffer court laisse moins de marge. | Son complet, sans craquement |
| 7. Une application SDL avec du son | La pile du son est deux fois plus petite. | Aucun plantage après plusieurs minutes |
| 8. `time()` | La lecture de l'horloge matérielle vient du manuel. | La même heure que dans le menu de la console |
| 9. `dma_copy()` | Rien dans le SDK ne s'en sert, surtout vers l'écran. | Copie juste, sans gêner le son |

En cas de problème avec la première application :

- si elle ne démarre pas, y déclarer `void* g_pGameDecodeBuf;` et remettre l'ancien `lib/dingoo.o` (commit `74c3184`) avant de la recompiler ;
- si l'image ou le son sont abîmés, recompiler le SDK avec `-DNO_PREF30 -DNO_PREF4` et comparer.

Une petite application pourrait enchaîner ces essais et afficher les durées. Elle reste à écrire. Comme l'horloge avance par pas de 10 ms, il faut répéter chaque opération pendant plusieurs secondes, puis calculer une moyenne.

## Annexe A. Mesures détaillées

Sauf mention contraire, les valeurs sont en cycles.

### A.1 Fonctions mémoire

| Opération | Avant | Après | Gain | Après, sans `pref 30` |
|---|---:|---:|---:|---:|
| `memcpy`, 153 600 octets hors cache | 1 305 842 | 356 450 | ×3,7 | 603 917 |
| `memcpy`, 4 096 octets en cache | 24 688 | 3 257 | ×7,6 | 2 991 |
| `memcpy`, 640 octets en cache | 3 952 | 625 | ×6,3 | 578 |
| `memcpy`, 640 octets, source décalée de 2 | 3 911 | 885 | ×4,4 | 786 |
| `memcpy`, 32 octets | 304 | 195 | ×1,6 | 194 |
| `memcpy`, 8 octets | 163 | 140 | ×1,2 | 137 |
| `memset`, 153 600 octets hors cache | 806 683 | 161 531 | ×5,0 | 353 133 |
| `memset`, 4 096 octets en cache | 16 457 | 1 794 | ×9,2 | 1 669 |
| `memmove` vers l'arrière, 4 096 octets | 32 884 | 3 497 | ×9,4 | 3 500 |
| `memcmp`, 1 024 octets égaux | 11 374 | 2 973 | ×3,8 | 2 973 |
| `strlen`, 200 caractères | 1 472 | 715 | ×2,1 | 715 |

Sans `pref 30`, `memcpy` se passe aussi de `pref 4`.

### A.2 Image type

| Version | Cycles | Temps à 336 MHz | Gain |
|---|---:|---:|---:|
| Avant | 7 195 525 | 21,4 ms | – |
| Après | 1 319 928 | 3,9 ms | ×5,5 |
| Après, sans `pref 4` | 1 535 873 | 4,6 ms | ×4,7 |
| Après, sans `pref 30` ni `pref 4` | 1 810 128 | 5,4 ms | ×4,0 |
| Après, avec `DISPLAY_DIRECT` | 954 772 | 2,8 ms | ×7,5 |
| Après, avec `DISPLAY_DIRECT`, sans `pref 4` | 1 065 301 | 3,2 ms | ×6,8 |
| Après, avec `DISPLAY_DIRECT`, sans `pref 30` ni `pref 4` | 1 202 246 | 3,6 ms | ×6,0 |

Le gain dépend de la vitesse supposée de la mémoire vive :

| Chargement et réécriture d'une ligne de cache | Avant | Après | Gain | Après, avec `DISPLAY_DIRECT` | Gain |
|---|---:|---:|---:|---:|---:|
| 0 cycle (mémoire instantanée) | 6 156 311 | 519 998 | ×11,8 | 404 699 | ×15,2 |
| 25 et 20 cycles | 6 802 835 | 920 044 | ×7,4 | 689 468 | ×9,9 |
| 40 et 36 cycles (hypothèse retenue) | 7 195 525 | 1 319 928 | ×5,5 | 954 772 | ×7,5 |
| 60 et 50 cycles | 7 763 184 | 1 827 893 | ×4,2 | 1 299 411 | ×6,0 |
| 80 et 60 cycles | 8 328 238 | 2 287 544 | ×3,6 | 1 614 922 | ×5,2 |

Les fonctions qui pèsent le plus :

- avant : `gfx_tex_draw()` 68,7 %, `gfx_point_draw()` 13,1 %, `display_flip()` 8,4 %, `sprite_draw()` 6,8 %, `gfx_font_print()` 2,0 % ;
- après : `memcpy` 55,2 %, `gfx_tex_draw()` 23,1 %, `sprite_draw()` 15,6 %, `gfx_font_print()` 3,5 %, remplissage des rectangles 1,4 %.

### A.3 Son

| Décodage OGG | Cycles par échantillon stéréo | Part du processeur |
|---|---:|---:|
| Avant | 1 228 | 16,1 % |
| Après | 959 | 12,6 % |
| Après, compilé avec `-O3` | 961 | 12,6 % |
| Après, compilé avec GCC 12 et `-O2` | 891 | 11,7 % |
| Après, compilé avec GCC 12 et `-O3` | 880 | 11,6 % |

| Mixeur, pour un buffer de 43 ms | Avant | Après | Gain |
|---|---:|---:|---:|
| 1 voie stéréo | 67 928 | 10 402 | ×6,5 |
| 8 voies stéréo | 731 756 | 294 559 | ×2,5 |
| 8 voies mono | 722 591 | 354 588 | ×2,0 |
| 8 voies mono, en 8 bits à 22 050 Hz | refusé | 1 132 964 | – |

Le dernier cas prend 7,9 % du processeur : mieux vaut donc fournir des sons de 16 bits à 48 000 Hz.

Les fonctions qui pèsent le plus dans chaque décodeur :

| Décodeur | Avant | Après |
|---|---|---|
| MP3 | `synth_full` 44,1 %, `III_decode` 19,4 %, `dct32` 13,5 %, `III_imdct_l` 10,9 % | `synth_full` 32,3 %, `dct32` 17,7 %, `III_imdct_l` 13,5 %, `mad_layer_III` 11,3 % |
| OGG | `mdct_backward` 45,3 %, `vorbis_book_decodevv_add` 11,2 %, fenêtrage 7,0 % | 33,7 %, 13,6 % et 9,4 % |

### A.4 Virgule fixe

| Fonction, pour 1 024 appels | Avant | Après | Gain |
|---|---:|---:|---:|
| `fix16_mul()` | 23 699 | 23 700 | aucun |
| `fix16_div()` | 197 242 | 126 769 | ×1,6 |
| `fix16_sin()`, nouveaux angles | 310 397 | 48 513 | ×6,4 |
| `fix16_sin()`, 32 angles répétés | 70 802 | 37 995 | ×1,9 |
| `fix16_sqrt()`, nouvelles valeurs | 1 007 154 | 267 859 | ×3,8 |
| `fix16_atan2()` | faux | 247 490 | – |
| `fix16_asin()` | faux | 510 075 | – |

### A.5 Compilateur et options, sur l'image type

| Compilateur et options | Avant | Après | Après, avec `DISPLAY_DIRECT` | `graphics.o` avant, en octets | `graphics.o` après, en octets |
|---|---:|---:|---:|---:|---:|
| GCC 4.1.2, `-O2` (réglage actuel du SDK) | 7 195 090 | 1 319 314 | 954 315 | 11 120 | 14 100 |
| GCC 4.1.2, `-O3` (réglage d'origine) | 7 195 485 | 1 319 857 | 954 889 | 12 080 | 20 156 |
| GCC 4.1.2, `-O3 -mtune=4kc` | 7 195 485 | 1 319 857 | 954 889 | 12 080 | 20 156 |
| GCC 4.1.2, `-O3 -funroll-loops` | 7 214 072 | 1 391 385 | 1 026 063 | 19 328 | 48 860 |
| GCC 4.1.2, `-Os` | 6 902 714 | 1 350 457 | 985 337 | 9 856 | 11 760 |
| GCC 12, `-O2` | 6 398 358 | 1 343 319 | 978 360 | 10 472 | 12 632 |
| GCC 12, `-O2 -mtune=4kc` | 6 393 652 | 1 343 063 | 978 083 | 10 392 | 12 536 |
| GCC 12, `-O3` | 6 618 893 | 1 326 893 | 961 913 | 14 456 | 20 328 |

Ces durées diffèrent un peu de celles du tableau A.2, car les fonctions ne sont pas aux mêmes adresses. Après, `graphics.o` contient aussi les nouvelles fonctions : l'éditeur de liens retire celles dont l'application ne se sert pas.

### A.6 SDL, `malloc` et `sprintf`

| Opération SDL | Avant | Après | Gain |
|---|---:|---:|---:|
| Copie opaque, 320×240 | 1 316 427 | 392 876 | ×3,4 |
| Remplissage, 200×100 | 95 640 | 91 964 | aucun |
| `SDL_UpdateRects()`, zone de 100×100 | 891 828 | 114 569 | ×7,8 |
| `SDL_Flip()`, avec `SDL_DOUBLEBUF` | 19 729 | 20 198 | aucun |
| `SDL_Flip()`, sans `SDL_DOUBLEBUF` | 19 729, mais l'écran scintille | 416 333 | – |
| `SDL_MixAudio()`, 500 valeurs, volume maximal | 17 120 | 4 509 | ×3,8 |
| `SDL_MixAudio()`, 500 valeurs, volume de 90 sur 128 | 17 120 | 7 131 | ×2,4 |

| Copie d'un sprite de 32×32 avec SDL | Avant | Après | Gain |
|---|---:|---:|---:|
| 8 bits, opaque | 13 615 | 6 970 | ×2,0 |
| 8 bits, transparente | 15 208 | 8 794 | ×1,7 |
| 8 bits, translucide | 80 738 | 80 748 | aucun |
| 8 bits, transparente et translucide | 68 412 | 68 255 | aucun |
| 16 bits, opaque | 13 353 | 3 778 | ×3,5 |
| 16 bits, transparente | 12 222 | 5 094 | ×2,4 |
| 16 bits, transparente, RLE | 12 003 | 4 583 | ×2,6 |
| 16 bits, translucide | 23 944 | 15 323 | ×1,6 |
| 16 bits, transparente et translucide | 106 595 | 18 732 | ×5,7 |
| 16 bits, transparente et translucide, RLE | 21 397 | 13 627 | ×1,6 |
| 32 bits, opaque | 15 619 | 12 389 | ×1,3 |
| 32 bits, transparente | 57 341 | 57 323 | aucun |
| 32 bits, transparence propre à chaque pixel | 25 918 | 19 559 | ×1,3 |
| 32 bits, transparence propre à chaque pixel, RLE | 22 455 | 18 930 | ×1,2 |

| Image de jeu SDL | Avant | Après | Avant, avec `SDL_RLEACCEL` | Après, avec `SDL_RLEACCEL` |
|---|---:|---:|---:|---:|
| Fond de 320×240 | 1 312 564 | 378 821 | 1 312 416 | 408 914 |
| 40 tuiles 16×16 | 209 206 | 111 442 | 209 266 | 111 376 |
| 30 sprites 32×32 transparents | 544 051 | 345 486 | 2 772 749 | 345 964 |
| 10 sprites 32×32 transparents et translucides | 1 123 281 | 252 420 | 848 462 | 252 619 |
| 8 images 32×32 de 32 bits | 273 542 | 212 134 | 1 147 571 | 212 374 |
| 24 lettres 8×8 de 8 bits | 53 256 | 46 960 | 53 219 | 47 682 |
| Image complète | 3 515 901 | 1 347 265 | 6 343 685 | 1 378 931 |

Avec `SDL_RLEACCEL`, le fond est aussi décalé d'un pixel en mémoire.

| Blocs déjà en mémoire | 0 | 100 | 1 000 | 5 000 |
|---|---:|---:|---:|---:|
| Une allocation et une libération, avant | 153 | 177 | 357 | 1 319 |
| Une allocation et une libération, après | 132 | 140 | 263 | 1 146 |

| Appel à `sprintf` | Avant | Après | Gain |
|---|---:|---:|---:|
| `"%d"` | 5 910 | 902 | ×6,6 |
| Ligne de score avec deux nombres | 11 417 | 1 827 | ×6,2 |
| `"%.2f"` | 45 541 | 1 094 | ×41,6 |

### A.7 Affichage et fichiers

| `display_flip()`, selon l'image | Avant | Après |
|---|---:|---:|
| 320×240, RGB565 | 605 502 | 366 768 |
| 320×240, RGB565, avec `DISPLAY_DIRECT` | – | 2 892 |
| 160×120 agrandie | 1 104 510 | 685 574 |
| 160×120 agrandie, avec filtre | 8 153 605 | 4 081 910 |
| 640×480 réduite, avec filtre | faux | 3 110 750 |
| Retournée (`DISPLAY_HFLIP`) | aucun affichage | 1 267 578 |
| Tournée (`DISPLAY_ROTATE`) | aucun affichage | 1 586 905 |
| Palette de 256 couleurs (CLUT8) | faux | 1 479 559 |
| RGBA5551 | non mesuré | 1 803 431 |
| RGB888 | faux | 2 131 109 |
| RGBA8888 | faux | 2 120 761 |

| Lecture de 4 000 octets | Avant | Après | Appels au firmware, avant | Appels au firmware, après |
|---|---:|---:|---:|---:|
| `fgetc()` | 586 476 | 181 056 | 8 001 | 17 |
| `fgets()` | 557 491 | 158 382 | 8 001 | 17 |
| `fread()` de 2 octets | 318 341 | 257 855 | 4 001 | 17 |
| `fread()` de 4 000 octets | 35 270 | 7 379 | 2 | 2 |

Ces durées ne comptent presque rien pour le firmware : sur console, c'est surtout le nombre d'appels qui compte (déduit).

### A.8 Mémoire occupée par les exemples

Au chargement, en octets : code, données et variables. Ces valeurs viennent de `mipsel-linux-size`, lancé sur le fichier `.elf` de chaque exemple. La mémoire demandée par `malloc()` n'est pas comptée, pas même les 153 600 octets que le SDK d'origine réservait au lancement.

| Exemple | Mémoire vive, avant | Après | Gain | Fichier `.app`, avant | Après | Gain |
|---|---:|---:|---:|---:|---:|---:|
| `AstroLander` | 244 292 | 104 924 | −57 % | 121 552 | 75 888 | −38 % |
| `ListDirectory` | 82 556 | 42 272 | −49 % | 83 056 | 39 360 | −53 % |
| `MineSweeper` | 88 796 | 51 476 | −42 % | 89 520 | 48 784 | −46 % |
| `SDLPong` | 1 210 088 | 896 908 | −26 % | 1 063 952 | 821 968 | −23 % |
| `fgl_cube_demo` | 276 404 | 246 748 | −11 % | 178 752 | 145 696 | −18 % |
| `fgl_model_demo` | 277 236 | 247 612 | −11 % | 179 584 | 146 560 | −18 % |
| `fgl_sphere_demo` | 276 148 | 246 508 | −11 % | 178 496 | 145 456 | −19 % |
| `fgl_sprite_demo` | 274 804 | 245 180 | −11 % | 177 152 | 144 128 | −19 % |
| `modplay_demo` | 250 712 | 97 372 | −61 % | 142 816 | 84 400 | −41 % |
| `posix_readdir` | 69 572 | 26 612 | −62 % | 70 320 | 31 696 | −55 % |
| `printf_replacement` | 68 260 | 25 140 | −63 % | 69 264 | 30 480 | −56 % |
| `sdl_hello_world` | 401 692 | 255 352 | −36 % | 258 656 | 183 168 | −29 % |
| `sml_audio_demo` | 192 020 | 48 572 | −75 % | 94 416 | 45 888 | −51 % |
| `sml_mixer_demo` | 221 268 | 78 156 | −65 % | 98 736 | 49 328 | −50 % |
| `sml_overclock` | 93 804 | 52 284 | −44 % | 94 560 | 49 600 | −48 % |
| `sml_sprite_demo` | 85 596 | 46 348 | −46 % | 86 352 | 43 696 | −49 % |
| `smlgui_keyboard` | 133 004 | 93 844 | −29 % | 133 680 | 91 104 | −32 % |
| `testthread` | 161 020 | 118 288 | −27 % | 128 992 | 82 848 | −36 % |
| `tga_viewer_sim` | 130 876 | 91 112 | −30 % | 131 200 | 88 032 | −33 % |
| `zaxxon_hello_world` | 129 636 | 91 648 | −29 % | 130 768 | 96 992 | −26 % |
| Ensemble | 4 667 784 | 3 106 356 | −33 % | 3 511 824 | 2 445 072 | −30 % |

Pour `tga_viewer_sim`, il s'agit d'un fichier `.sim`. `sml_resource_demo` est un nouvel exemple : il n'a pas d'équivalent dans le SDK d'origine.

## Annexe B. Refaire les mesures

Tout ce qui a servi aux mesures se trouve dans le dossier [`bench/`](bench/README.md) : le simulateur, les programmes de test et les résultats de référence. Avec Docker, une seule commande suffit :

```sh
bench/run.sh
```

Elle prépare les compilateurs, lance tous les tests avec le SDK d'origine, puis avec celui du dépôt, et compare les résultats à ceux de cette analyse. Il faut compter environ deux minutes, plus quelques minutes la première fois. Le [guide du banc](bench/README.md) présente les autres commandes : vérification avec QEMU, compilation de tout le SDK et lancement de ses exemples, compilation avec GCC 12.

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
| Chargement en avance par `pref 4` | une ligne à la fois, sans bloquer le processeur (hypothèse) |

## Annexe C. Ce qui n'a pas été analysé

- **Compilées, mais non étudiées :** SDL_mixer, SDL_image, SDL_ttf, libmikmod, modplay, zlib, libpng, freetype, libstdc++, smlgui et les fonctions `double` de libm.
- **Ni compilées ni étudiées :** pthread et fgl_image, absentes du Makefile principal.
- **Sans code source :** le firmware et la bibliothèque 3D `fgl` (`lib/libfgl.a`). On sait seulement que cette dernière réserve 96 Ko de caches et ne peut pas être recompilée.
- **SDK officiel (S2DSDK) :** examiné pour ce qu'il peut apporter au nôtre, pas pour ses performances. DingKit, un autre kit cité sur les forums, est resté introuvable.
- **SDL :** seuls le pilote vidéo, l'horloge, le son, les remplissages et les copies d'images ont été examinés. Le pilote n'accepte que le mode 320×240 en 16 bits.

## Annexe D. Sources

**Processeur**

- [Manuel de programmation du JZ4740](https://github.com/Ingenic-community/datasheets/blob/main/JZ/4740/JZ4740_pm.pdf) : durée des instructions (section 2.3), DMA (4), horloges (5), RTC (6), compteurs (8), écran (11).
- [Fiche technique du JZ4740](https://github.com/Ingenic-community/datasheets/blob/main/JZ/4740/JZ4740_ds_20110720.pdf) : fréquence prévue de 360 MHz.
- [Manuel du cœur XBurst-1](https://github.com/Ingenic-community/datasheets/blob/main/Core/XBurst1_Core_PM.pdf), sections 6.4 et 6.6.2 : instruction `pref`.
- [Note sur la mesure des performances](https://github.com/Ingenic-community/datasheets/blob/main/JZ/4750/internal/Pmon.pdf) : compteur de cycles du JZ4750 et réglage de `pref 30`.
- [Programmes d'exemple de la carte Pavo](https://github.com/Ingenic-community/datasheets/tree/main/JZ/4740/RD4740_Pavo) : µC/OS-II et Linux du constructeur.
- [Caractéristiques du JZ4740 dans le noyau Linux 3.2](https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/arch/mips/include/asm/mach-jz4740/cpu-feature-overrides.h?h=v3.2) : MIPS32 R1, instruction `pref`, absence du compteur de cycles habituel.
- [Gestion des pages dans le noyau OpenDingux](https://github.com/uli/opendingux-kernel/blob/jz-2.6.34/arch/mips/mm/page.c) : sur l'A320, `pref 30` (`Pref_PrepareForStore`) et `pref 4` (`Pref_LoadStreamed`) y servent déjà à effacer et à copier les pages.
- [Discussion NetBSD de 2002](https://mail-index.netbsd.org/port-mips/2002/10/01/0005.html) : `pref 30` n'a pas le même sens sur tous les processeurs MIPS.

**Console**

- [README du noyau OpenDingux pour l'A320](https://github.com/uli/opendingux-kernel/blob/jz-2.6.34/README-A320) : fréquence de 336 MHz au démarrage.
- [Discussion sur l'overclocking](https://pyra-handheld.com/boards/threads/new-improved-overclocker-application.49581) : rapport entre fréquence du processeur et fréquence de la mémoire.
- [Copie du SDK officiel S2DSDK](https://github.com/minexew/soft3d-re/tree/8f2783b4d51e8ad4bc975d6c6b5ea7b05446859b/Other/S2DSDK) : lancement d'une application, fichiers rangés dans le `.app` et fonctions de dessin.
- Dépôt d'origine du SDK, [issue 64](https://github.com/flatmush/dingoo-sdk/issues/64) (scintillement de SDL) et [issue 60](https://github.com/flatmush/dingoo-sdk/issues/60) (trigonométrie).

**Code et outils**

- [Toolchain GCC 4.1.2](https://storage.googleapis.com/google-code-archive-downloads/v2/code.google.com/dingoo-sdk/mipsel-4.1.2-nopic.tar.bz2), SHA-1 `c07fe5efcd7d3558ae4696148e4fed835b593f77`.
- [compiler-rt, version 3.9](https://github.com/llvm-mirror/compiler-rt/tree/release_39/lib/builtins) : routines flottantes.
- [libfixmath](https://github.com/PetteriAimonen/libfixmath) : `fix16_asin()`, `fix16_acos()`, `fix16_atan()` et `fix16_atan2()`.
- *Hacker's Delight*, de Henry S. Warren : division de `fix16_div()`.
