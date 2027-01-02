# Analyse des performances du SDK Dingoo A320

*Analyse et corrections du 24 décembre 2026 au 2 janvier 2027.*

Ce document rassemble tout ce que l'analyse du SDK a révélé, des points majeurs aux simples détails : ses lenteurs, ses bugs et ce que la documentation du processeur nous apprend. Presque toutes les corrections proposées sont maintenant dans le SDK : les exceptions sont en [6.5](#65-limites-connues). Il reste à les essayer sur une console (voir la [partie 10](#10-ce-qui-reste-à-valider-sur-console)).

- **Avant** désigne le SDK d'origine : branche `master`, commit `74c3184`. Les numéros de ligne s'y rapportent.
- **Après** désigne toujours le SDK actuel : branche `v2`.
- Les chemins de fichiers partent de `dingoo_sdk/`.
- L'analyse s'est faite en seize passes. Dans les parties propres aux quinze dernières, **Avant** désigne le SDK au début de la passe, numéros de ligne compris :

| Passe | Parties | « Avant » y désigne |
|---|---|---|
| Deuxième : chercher partout les défauts déjà rencontrés | [3.11](#311-accélérer-la-3d), [3.12](#312-accélérer-la-musique-et-les-effets-sonores), [3.13](#313-accélérer-les-images-et-les-textes) et [6.3](#63-trouvés-lors-de-la-deuxième-passe) | branche `v2`, commit `7760719` |
| Troisième : gagner le plus de vitesse possible | [3.14](#314-reprendre-tout-le-code-pour-la-vitesse) et [6.4](#64-trouvés-lors-de-la-troisième-passe) | branche `v2`, commit `0f2ece1` |
| Quatrième : donner aux émulateurs toute la puissance de la console, d'après le firmware officiel | [3.17](#317-servir-les-émulateurs) et [6.6](#66-trouvés-en-lisant-le-firmware-officiel) | branche `v2`, commit `9f7f8d7` |
| Cinquième : essayer ce qui ne l'avait jamais été, et ne garder que les gains prouvés par une mesure | [3.18](#318-chasser-les-derniers-gains) et [6.7](#67-trouvés-lors-de-la-cinquième-passe) | branche `v2`, commit `4302109` |
| Sixième : chercher ce que l'assembleur peut encore apporter | [3.19](#319-employer-les-instructions-simd) | branche `v2`, commit `eb20b80` |
| Septième : vérifier, console par console, que les émulateurs trouvent dans le SDK ce qu'il leur faut | [3.20](#320-employer-toute-la-mémoire) à [3.23](#323-bilan-console-par-console) et [6.8](#68-trouvés-lors-de-la-septième-passe) | branche `v2`, commit `4227dfe` |
| Huitième : chercher encore de la mémoire et du temps, en comparant ce SDK aux autres | [3.24](#324-trouver-encore-de-la-mémoire) à [3.27](#327-ce-que-font-les-autres-sdk) et [6.9](#69-trouvés-lors-de-la-huitième-passe) | branche `v2`, commit `ceead14` |
| Neuvième : essayer un émulateur de PlayStation, et reprendre ce qui restait ouvert | [3.28](#328-essayer-la-playstation) et [6.10](#610-trouvés-lors-de-la-neuvième-passe), puis la fin de [3.22](#322-afficher-les-images-de-toutes-les-consoles) et de [3.24](#324-trouver-encore-de-la-mémoire) | branche `v2`, commit `c1cd3f0` |
| Dixième : essayer le dernier GCC, et reprendre les corrections des dernières versions des bibliothèques | [6.11](#611-trouvés-lors-de-la-dixième-passe) et la fin de la [partie 5](#5-ce-qui-ne-sert-à-rien) | branche `v2`, commit `062a47d` |
| Onzième : chercher les options de GCC qui accélèrent le plus les émulateurs | [3.29](#329-choisir-les-options-du-compilateur), les mesures de [3.25](#325-laisser-le-compilateur-apprendre-des-jeux), [6.12](#612-trouvé-lors-de-la-onzième-passe) et la fin de la [partie 5](#5-ce-qui-ne-sert-à-rien) | branche `v2`, commit `1f837a6` |
| Douzième : lire les firmwares en entier, et en tirer ce qui ménage la mémoire vive | [3.30](#330-ménager-la-mémoire-vive) et la fin de la [partie 5](#5-ce-qui-ne-sert-à-rien) | branche `v2`, commit `608cfce` |
| Treizième : chercher les plantages, la mémoire perdue et les derniers cycles, avec des outils jamais employés | [3.31](#331-chercher-où-partent-les-derniers-cycles), [6.13](#613-trouvés-lors-de-la-treizième-passe) et la fin de la [partie 5](#5-ce-qui-ne-sert-à-rien) | branche `v2`, commit `f2d5a08` |
| Quatorzième : essayer le code qu'aucun essai n'atteignait, et alléger les applications | [3.32](#332-alléger-les-applications), [6.14](#614-trouvés-lors-de-la-quatorzième-passe) et la fin de la [partie 5](#5-ce-qui-ne-sert-à-rien) | branche `v2`, commit `870ec6f` |
| Quinzième : montrer les erreurs des applications, et mettre SDL à jour | [3.33](#333-montrer-les-erreurs), [3.34](#334-passer-à-sdl-1215) et la fin de la [partie 5](#5-ce-qui-ne-sert-à-rien) | branche `v2`, commit `addd8d0` |
| Seizième : écrire avec les polices de la console, et étudier une bibliothèque de dessin pour SDL | [3.35](#335-écrire-avec-les-polices-de-la-console), [6.15](#615-trouvé-lors-de-la-seizième-passe) et la fin de la [partie 5](#5-ce-qui-ne-sert-à-rien) | branche `v2`, commit `6b0ef8a` |

Les parties [3.15](#315-affiner-lhorloge-et-les-attentes) et [3.16](#316-garder-les-sons-compressés) se comparent au SDK d'origine. La première a été reprise lors de la quatrième passe.

## Sommaire

1. [L'essentiel](#1-lessentiel)
2. [Méthode et fiabilité](#2-méthode-et-fiabilité)
3. [Améliorations prioritaires](#3-améliorations-prioritaires)
4. [Gains secondaires](#4-gains-secondaires)
5. [Ce qui ne sert à rien](#5-ce-qui-ne-sert-à-rien)
6. [Bugs](#6-bugs)
7. [Pourquoi `memcpy` est resté lent](#7-pourquoi-memcpy-est-resté-lent)
8. [Ce que dit la documentation du JZ4740](#8-ce-que-dit-la-documentation-du-jz4740)
9. [Pistes restantes](#9-pistes-restantes)
10. [Ce qui reste à valider sur console](#10-ce-qui-reste-à-valider-sur-console)
11. [Annexe A. Mesures détaillées](#annexe-a-mesures-détaillées)
12. [Annexe B. Refaire les mesures](#annexe-b-refaire-les-mesures)
13. [Annexe C. Ce qui n'a pas été analysé](#annexe-c-ce-qui-na-pas-été-analysé)
14. [Annexe D. Sources](#annexe-d-sources)

## 1. L'essentiel

Ce qui freinait les applications n'était ni le compilateur ni ses options, mais le SDK lui-même : il copiait la mémoire octet par octet et dessinait pixel par pixel. Avec les corrections, une image de jeu type se dessine presque six fois plus vite, et les exemples du SDK prennent presque moitié moins de mémoire vive.

Cette image est dessinée avec SML, la bibliothèque maison du SDK (affichage, sprites, son, manette). Elle réunit un fond plein écran, 30 sprites, 40 tuiles, 6 rectangles et 4 lignes de texte.

| Version | Temps processeur par image | Gain |
|---|---:|---:|
| SDK d'origine | 21,4 ms | – |
| SDK corrigé | 3,6 ms | ×5,9 |
| SDK corrigé, avec l'option `DISPLAY_DIRECT` | 2,5 ms | ×8,5 |

À 60 images par seconde, on dispose de 16,7 ms par image. Avant, le dessin seul dépassait cette durée. Il en occupe maintenant moins d'un quart. Avec SDL, une image comparable passe de 10,5 à 3,3 ms (voir [3.8](#38-accélérer-sdl)).

Un programme entier ne fait pas que dessiner : le gain y est plus petit. Voici les mêmes programmes, sans une ligne de changée, compilés avec chacun des deux SDK :

| Programme | SDK d'origine | SDK corrigé | Gain |
|---|---:|---:|---:|
| `SDLPong`, une image | 7,7 ms | 2,5 ms | ×3,1 |
| Modèle 3D animé, une image | 23,7 ms | 9,7 ms | ×2,4 |
| `AstroLander`, une image | 5,2 ms | 2,1 ms | ×2,4 |
| Les 13 exemples qui animent une image | 2,9 à 23,7 ms | 1,1 à 9,7 ms | ×1,8 à ×3,1 |
| Modèle 3D animé, du lancement à la première image | 279 ms | 15,9 ms | ×17,6 |
| Cœur d'émulateur SNES, niveau en mode 7 | 33 images/s | 39 images/s | ×1,17 |
| Le même, avec les réglages conseillés en [3.17](#317-servir-les-émulateurs) | 33 images/s | 45 images/s | ×1,37 |

L'[annexe A.9](#a9-les-mêmes-programmes-avec-les-deux-sdk) donne le détail.

La quatrième passe vise les émulateurs (SNES, Mega Drive, PlayStation). Le firmware officiel a été lu, ce qui a révélé une vingtaine de défauts invisibles au simulateur, et montré ce que la console permet : le SDK y gagne le réglage de la fréquence, le vidage de cache par zone, une horloge fine qui marche vraiment, et de quoi placer la mémoire émulée aux adresses voulues (voir [3.17](#317-servir-les-émulateurs)).

La cinquième passe a essayé ce qui ne l'avait jamais été : les fonctions qu'aucun test n'appelait, des fichiers abîmés au hasard, et les bibliothèques face à leurs dernières versions officielles. Elle a corrigé une centaine de défauts. Côté vitesse, elle n'a gardé que ce qu'une mesure prouvait : `malloc()` ne ralentit plus avec le nombre de blocs, un texte de SDL qui change à chaque image prend un tiers de temps en moins, et une image transparente de 16 bits se dessine au moins quatre fois plus vite (voir [3.18](#318-chasser-les-derniers-gains)). Elle a aussi trouvé le meilleur réglage du compilateur pour un émulateur : `-G256` (voir [3.17](#317-servir-les-émulateurs)).

La sixième passe a cherché ce que l'assembleur pouvait encore apporter. En code ordinaire, presque rien : les boucles qui comptent y étaient déjà passées. Mais ce processeur a aussi des instructions qui traitent deux ou quatre valeurs à la fois (SIMD), que GCC ne sait pas employer. Le SDK s'en sert maintenant pour les images, la vidéo, la transparence et les sons. Une image de 256 couleurs, comme en produisent beaucoup d'émulateurs, s'agrandit ainsi 2,7 fois plus vite, et huit sons stéréo se mélangent 1,63 à 1,83 fois plus vite (voir [3.19](#319-employer-les-instructions-simd)).

La septième passe a vérifié que les émulateurs trouvent dans le SDK tout ce qu'il leur faut. Neuf cœurs d'émulateurs, au code source public, ont été compilés avec lui, puis lancés dans le simulateur : NES, SNES, Game Boy, Game Boy Color, GBA, Master System, Game Gear, Mega Drive, 32X, Neo Geo Pocket, Neo Geo et arcade. Leurs images et leurs sons sont ceux des mêmes cœurs sur PC. Trois manques comptaient, et sont comblés : 3 à 5 Mo de mémoire que rien n'employait, un son de n'importe quelle fréquence qui donne sa vitesse à l'émulateur, et des images lissées deux à quatre fois plus vite pour toutes ces consoles.

Au simulateur et à 336 MHz, toutes tournent à pleine vitesse, sauf trois. La SNES y arrive en sautant des images dans les scènes chargées. Le 32X et la Neo Geo restent trop lents, et c'est le cœur qui prend ce temps, pas le SDK (voir [3.23](#323-bilan-console-par-console)).

La huitième passe a cherché ce que l'on pouvait encore donner aux émulateurs, en comparant ce SDK aux autres. Elle a trouvé quatre choses :

- 3,25 Mo de mémoire que personne n'employait (voir [3.24](#324-trouver-encore-de-la-mémoire)) ;
- une façon de compiler un émulateur d'après ce que font ses jeux : le cœur prend jusqu'à 18 % de temps en moins, sans toucher à ses sources (voir [3.25](#325-laisser-le-compilateur-apprendre-des-jeux)) ;
- un lissage qui part de la palette : un cœur qui donne au SDK ses points de 256 couleurs, sans les convertir lui-même, rend encore 5 à 17 % du processeur ;
- des écrans verticaux d'arcade montrés debout et lissés, 2,5 à 4,1 fois plus vite (voir [3.26](#326-donner-au-sdk-les-points-de-256-couleurs-et-montrer-les-écrans-verticaux) pour ces deux derniers points).

La neuvième passe a ajouté une console, la PlayStation, et repris ce qui restait ouvert :

- un émulateur de PlayStation entier, compilé avec le SDK, tourne dans le simulateur : ses images et ses sons sont ceux qu'il donne sous Linux (voir [3.28](#328-essayer-la-playstation)) ;
- les images de la PlayStation s'affichent dans leur propre format de couleurs et à toutes leurs largeurs, 1,75 à 4,2 fois plus vite (voir [3.22](#322-afficher-les-images-de-toutes-les-consoles)) ;
- cinq autres largeurs, dont celle de la Neo Geo, se lissent en plein écran 3,4 à 4,2 fois plus vite (voir [3.22](#322-afficher-les-images-de-toutes-les-consoles)) ;
- `malloc()` trouve encore 1,14 Mo : le firmware les garde pour ses livres, sa musique et ses vidéos, et ne s'en sert pas pendant un jeu (voir [3.24](#324-trouver-encore-de-la-mémoire)).

La dixième passe a cherché ce qu'apporteraient un compilateur et des bibliothèques plus récents :

- GCC 16.2, le dernier, ne fait pas mieux que GCC 12 pour les cœurs compilés d'après leurs jeux (voir la [partie 5](#5-ce-qui-ne-sert-à-rien)) ;
- les dernières versions de MikMod, de libpng et de zlib corrigent des défauts que le SDK avait encore. Ils y sont maintenant corrigés aussi, avec quelques autres révélés par les essais. Dans ces essais, un fichier abîmé, une carte pleine ou un manque de mémoire ne fait plus lire ou écrire ces bibliothèques hors de leur mémoire (voir [6.11](#611-trouvés-lors-de-la-dixième-passe)).

La onzième passe a cherché les options de GCC qui accélèrent le plus un émulateur. Plus de 200 réglages ont été essayés. Le meilleur mélange fait gagner 8 % de temps en moyenne aux neuf cœurs, sans toucher à leurs sources, et 12 % si le compilateur apprend aussi de leurs jeux : 23 % pour la Game Boy, 19 % pour la Neo Geo Pocket, 19 % pour la Master System et 16 % pour la NES, mais 2 % seulement pour la Mega Drive (voir [3.29](#329-choisir-les-options-du-compilateur)).

La douzième passe a lu les firmwares plus à fond, jusqu'au programme qui règle la mémoire vive à l'allumage. Celle-ci perd du temps chaque fois qu'une copie va et vient entre deux de ses pages, ce que fait presque toujours l'affichage d'une image. Les grandes copies partent donc maintenant par paquets. D'après ces réglages, l'affichage d'une image RGB565 de 320 points de large prend 17 à 26 % de temps en moins (voir [3.30](#330-ménager-la-mémoire-vive)).

La treizième passe a cherché ce qui se passe quand tout ne va pas bien : mémoire épuisée, carte retirée ou abîmée. Chaque demande faite au firmware a été refusée à son tour. Avec MikMod, Tremor, FreeType et SDL_image, 1 501 essais finissaient par un plantage, et 300 perdaient de la mémoire. Aucun ne le fait plus, en 189 500 essais. Cette passe a aussi corrigé une erreur que nous avions introduite, un son mono joué deux fois trop vite par `mtaudio_init()` (voir [6.13](#613-trouvés-lors-de-la-treizième-passe)).

Côté vitesse, elle a compté les cycles perdus, instruction par instruction, dans le SDK et dans dix émulateurs. Il ne reste rien de gros à reprendre dans le SDK. Seuls deux points y ont gagné : un OGG commence 17 % plus tôt, et une musique WAV à volume réduit prend jusqu'à 12 % de temps en moins (voir [3.31](#331-chercher-où-partent-les-derniers-cycles)).

La quatorzième passe a essayé le code qu'aucun essai n'atteignait : la moitié de MikMod, plus d'un quart de SDL. SDL perdait des événements quand la tâche du son en envoyait. MikMod ne jouait pas comme les programmes d'origine : sur 558 petits morceaux, un par effet, 191 sonnaient juste, et 536 maintenant (voir [6.14](#614-trouvés-lors-de-la-quatorzième-passe)).

Elle a ensuite pesé tout ce que le SDK met dans une application. Les exemples du SDK y perdent 29 % de mémoire vive, et un seul a changé de code : trois lignes dans `SDLPong`. Une application peut aussi laisser de côté les décodeurs dont elle ne se sert pas : 84 à 138 Ko de moins pour chacun (voir [3.32](#332-alléger-les-applications)).

La quinzième passe rend les erreurs visibles. Une application qui lisait à une mauvaise adresse ou divisait par zéro figeait la console sans un mot. Elle affiche maintenant ce qui s'est passé, l'adresse de l'erreur et les appels qui y ont mené, et peut l'écrire sur la carte (voir [3.33](#333-montrer-les-erreurs)). SDL passe aussi à la version 1.2.15, la dernière de la série 1.2 (voir [3.34](#334-passer-à-sdl-1215)). SDL 2 et SDL 3 ont été mesurées, mais elles demandent trop à cette console (voir la [partie 5](#5-ce-qui-ne-sert-à-rien)).

La seizième passe part de deux archives : une bibliothèque de dessin pour SDL, et les polices de la console. La première n'apporte rien d'utile. Mais la seconde a mené à une découverte : une application peut lire elle-même les polices des menus. SML sait maintenant écrire avec elles, dans la plupart des langues, sans que l'application emporte une police. C'est aussi presque deux fois plus rapide qu'avec une image TGA aux lettres de même taille (voir [3.35](#335-écrire-avec-les-polices-de-la-console)).

**Principale réserve : rien n'a encore tourné sur une vraie console.** Toutes les durées viennent d'un simulateur. Quinze programmes sont prêts pour les vérifier sur la console, et pour contrôler tout le reste (voir la [partie 10](#10-ce-qui-reste-à-valider-sur-console)).

### Ce qui a été amélioré

| Partie | Amélioration | Gain mesuré |
|---|---|---|
| 3.1 | Copier et remplir la mémoire par mots de 32 bits | ×8,6 à ×10,7 en cache, ×3,7 pour copier une image entière |
| 3.2 | Dessiner par lignes entières | fond ×9,0, sprites ×10,2, tuiles ×9,8, texte ×3,7 |
| 3.3 | Remplacer l'émulation des nombres flottants et les fonctions mathématiques | opérations ×3,5 à ×9,7, `sin()` ×41, `pow()` ×63 |
| 3.4 | Lire les images TGA par paquets | 124 appels au firmware au lieu de 460 825 |
| 3.5 | Activer l'instruction `madd` dans libmad, puis réécrire ses boucles | décodage MP3 : −61 % |
| 3.6 | Afficher sans recopier l'image, en option | 1,1 ms de moins par image |
| 3.7 | Réécrire `fix16_sqrt()` et `fix16_sin()` | ×11,5 et ×6,3 |
| 3.8 | Accélérer les copies, les mélanges et le mixage de SDL | image de jeu ×3,2, ou ×5,7 avec l'option `SDL_RLEACCEL` |
| 3.9 | Retirer des applications ce qui ne leur sert pas | −48 % de mémoire vive sur l'ensemble des exemples avec la 3.32, plus 150 Ko pour certains |
| 3.10 | Ajouter miroir, zoom, transparence et disques à SML, et ranger des fichiers dans le `.app` | nouvelles fonctions |
| 3.11 | Accélérer la 3D | ×2,1 à ×3,8, et 9 Mo de moins pour un modèle animé |
| 3.12 | Accélérer la musique et les effets sonores | musique MOD de 16 voies : 6 % du processeur au lieu de 96 % |
| 3.13 | Accélérer les images et les textes | PNG −41 à −43 %, agrandissement ×4,0 à ×5,0, textes ×1,4 à ×131 |
| 3.14 | Reprendre tout le code pour la vitesse | nouveaux gains partout : 3D −10 à −55 %, OGG −50 %, MP3 −40 %, décors −41 % |
| 3.15 | Affiner l'horloge et les attentes | erreur de 0,03 ms au lieu de 10 ms |
| 3.16 | Garder les sons compressés | quatre fois moins de mémoire vive et de place sur la carte |
| 3.17 | Servir les émulateurs | cache vidé par zone 16 fois plus vite, image de 256 points agrandie 2 à 7 fois plus vite, `memset()` −35 à −54 % sur leurs blocs |
| 3.18 | Chasser les derniers gains | `malloc()` et `free()` 80 fois plus vite avec 1 000 blocs, textes de SDL −24 à −48 %, images transparentes de 16 bits ×4 à ×8, musique WAV −27 à −73 % |
| 3.19 | Employer les instructions SIMD du processeur | images à palette ×1,23 à ×8,3, vidéo YV12 ×2,1, sons ×1,13 à ×1,83 |
| 3.20 | Employer la mémoire que rien n'occupait | 3 à 5 Mo de plus pour la plupart des émulateurs |
| 3.21 | Jouer un son de n'importe quelle fréquence, et régler sur lui la vitesse d'un émulateur | nouvelles fonctions, pour 0,12 % du processeur |
| 3.22 | Afficher les images de toutes les consoles, lissées et à la taille voulue | ×1,9 à ×4,1, puis ×3,1 à ×4,2 pour les largeurs ajoutées par la neuvième passe ; 3 à 5 % du processeur en moins pour la Mega Drive |
| 3.24 | Trouver encore de la mémoire | 4,4 Mo de plus pour `malloc()`, ou des applications de 9,25 Mo au lieu de 6 |
| 3.25 | Compiler un émulateur d'après ses jeux | cœurs d'émulateurs : jusqu'à 18 % de temps en moins, 6 % en moyenne |
| 3.26 | Donner au SDK les points de 256 couleurs, et montrer les écrans verticaux | 5 à 17 % du processeur en moins pour les cœurs à palette, écrans verticaux ×2,5 à ×4,1 |
| 3.28 | Essayer la PlayStation | un émulateur entier tourne, à 22 à 39 images par seconde dans quatre scènes d'essai |
| 3.29 | Choisir les options du compilateur | cœurs d'émulateurs : 8 % de temps en moins en moyenne, 12 % avec l'apprentissage de la 3.25, et jusqu'à 26 % |
| 3.30 | Ménager la mémoire vive | grandes copies : 18 à 27 % de temps en moins, images RGB565 de 320 points : 17 à 26 % (calculé d'après les réglages lus) |
| 3.31 | Chercher où partent les derniers cycles | début d'un OGG −17 %, musique WAV à volume réduit jusqu'à −12 %, pile du son de SDL : 4,5 Ko utilisés au lieu de 12,2 |
| 3.32 | Alléger les applications | −29 % de mémoire vive sur l'ensemble des exemples, puis 84 à 138 Ko pour chaque décodeur laissé de côté |
| 3.33 | Montrer les erreurs des applications | nouvel écran, pour 5,5 Ko par application et aucun temps pendant le jeu |
| 3.35 | Écrire avec les polices de la console | du polonais au chinois, sans police à emporter, pour 11 à 16 Ko de mémoire vive ; texte ×1,9 face à une image TGA aux lettres de même taille |

L'analyse a aussi révélé plus de 400 bugs, presque tous corrigés (voir la [partie 6](#6-bugs)). Les plus gênants :

- **calculs :** `fix16_atan()`, `fix16_asin()`, `fix16_acos()` et `fix16_atan2()` donnaient des résultats faux ;
- **son :** un WAV stéréo s'arrêtait à la moitié et pouvait bloquer le mixeur pour de bon ;
- **SDL :** l'écran scintillait, une partie du dessin pouvait se perdre, et les jeux qui appellent `SDL_Init(SDL_INIT_EVERYTHING)` ne démarraient pas ;
- **musiques MOD, S3M, XM et IT :** beaucoup d'effets n'étaient pas ceux des programmes d'origine, et les voies d'un IT étaient mal placées ;
- **3D :** plusieurs dessins courants faisaient planter l'application ou figeaient la console, et les lignes ne se dessinaient jamais ;
- **dessin :** `display_flip()`, `gfx_rect_draw()`, `gfx_line_draw()` et `gfx_tri_draw()` écrivaient parfois hors du framebuffer ;
- **fichiers :** `open()` effaçait un fichier existant ouvert en écriture seule, et `rename()` refusait d'en remplacer un, ce que font beaucoup de sauvegardes ;
- **images :** les points opaques des images de 16 bits transparentes laissaient voir le fond, et la plupart des icônes de Windows étaient refusées ou brouillées ;
- **fichiers abîmés :** une police, une musique ou une image endommagée pouvait planter l'application ou figer la console ;
- **mémoire épuisée :** MikMod, Tremor, FreeType et une vingtaine de fonctions de SDL, de SML et de la libc plantaient ou perdaient de la mémoire ;
- **carte abîmée :** `fread()` et `ferror()` prenaient une lecture ratée pour la fin du fichier, et les images et les sons chargés ainsi contenaient du noir ou du bruit ;
- **clavier à l'écran :** l'ouvrir changeait des variables du jeu, comme `font` ou `width` ;
- **pthread :** chaque thread écrasait la mémoire de l'application, puis démarrait avec une pile décalée de 4 octets ;
- **horloge :** `time()` avançait cent fois trop vite, et l'horloge fine cherchait un compteur que la console n'a pas ;
- **mémoire :** `memalign()` pouvait renvoyer un pointeur invalide, `SDL_UpdateRects()` écrivait dans la mémoire de `malloc()` si un rectangle dépassait de l'écran et, à la fermeture de chaque application, le SDK libérait 256 pointeurs jamais initialisés ;
- **vitesse du processeur :** `cpu_clock_set()` demandait l'arrêt du rafraîchissement de la mémoire vive et pouvait pousser la carte SD au-delà de sa limite (effets réels inconnus).

### Ce qui change pour les applications

Les bibliothèques du SDK sont statiques : il faut recompiler une application pour qu'elle profite des corrections. Le plus souvent, il n'y a rien d'autre à faire. Voici les exceptions.

**Toutes les applications**

| Sujet | Ce qui change | À faire |
|---|---|---|
| Compilation | Plusieurs en-têtes ont changé, et les Makefiles ne recompilent pas toujours ce qui en dépend. | Repartir de zéro : `make clean` avant `make`, pour le SDK comme pour l'application. |
| Makefile de l'application | L'éditeur de liens sait retirer les fonctions inutilisées. | Ajouter `--gc-sections` à `LD_OPTS`, comme dans les exemples. Sans cette option, tout fonctionne, mais l'application reste plus grosse, parfois même de 30 à 36 Ko de plus qu'avec le SDK d'origine (voir [A.9](#a9-les-mêmes-programmes-avec-les-deux-sdk)). |
| Erreurs : pointeur nul, division par zéro, saut à une mauvaise adresse… | L'application s'arrête sur un écran qui dit ce qui s'est passé et où (voir [3.33](#333-montrer-les-erreurs)). Avant, la console restait figée sur la dernière image. | Rien. Pour se passer de cet écran et reprendre ses 5,5 Ko, écrire `#define APP_WITHOUT_ERROR_SCREEN` avant d'inclure `dingoo/entry.h`, dans un seul fichier. |
| Option `-g` du compilateur | Le `.elf` garde de quoi retrouver la ligne du programme à partir d'une adresse. Avant, l'éditeur de liens le jetait. Le `.app` ne change pas. | Rien. |
| Écriture de fichiers | Les petites écritures attendent dans un buffer de 512 octets, puis dans la mémoire du firmware jusqu'à `fclose()`. Si l'application plante, les dernières sont perdues. Une carte pleine n'est parfois signalée qu'à la fin. | Pour un journal, appeler `fsync(fileno(fichier))` après chaque ligne, ou écrire dans `stderr` après `freopen()` (voir [3.17](#317-servir-les-émulateurs)). Vérifier la valeur renvoyée par `fclose()` ou `close()`. |
| `fflush()` | Elle donne les octets au firmware, mais ne lui fait plus écrire tous ses disques à chaque appel. | Appeler `fsync()` quand les données doivent être sur la carte tout de suite. |
| `fopen()` avec `"w+"` | Le fichier est vraiment vidé. Avant, la fin de l'ancien contenu restait. | Rien. |
| `fopen()` d'un fichier de `z:` | Ce lecteur caché contient ce qu'il faut à la console pour démarrer. La fonction refuse maintenant d'y écrire, et la lecture y est juste (voir [6.15](#615-trouvé-lors-de-la-seizième-passe)). | Rien. |
| `rename()` | Elle remplace le fichier qui porte déjà le nouveau nom. Avant, elle échouait. | Rien. Il n'est plus nécessaire d'effacer l'ancien fichier d'abord. |
| `dup()` | Elle donne un second descripteur du même fichier. Avant, elle échouait. | Rien. |
| Chemins de plus de 260 caractères | Les fonctions de fichiers les refusent. Avant, le firmware les coupait en silence et pouvait effacer un autre fichier. | Rien. |
| `errno` | Il dit pourquoi une fonction de fichiers a échoué. | Rien. |
| `ferror()`, `read()`, `mmap()` et `fseek()` | Les trois premières signalent une carte abîmée, et la dernière une carte retirée. Avant, une lecture ratée passait pour la fin du fichier. | Quand `fread()` rend moins que demandé, appeler `ferror()` pour savoir si le fichier est vraiment fini. |
| `malloc()` | Les blocs de 252 octets ou moins viennent de pages que le SDK découpe, à partir du 33e (voir [3.18](#318-chasser-les-derniers-gains)). Après chacun, 4 octets seulement ne servent à rien, au lieu de 16. | Si une application plante depuis cette version, chercher une écriture au-delà de la fin d'un petit bloc. |
| Mémoire autour de l'application | Quand le firmware n'a plus de mémoire à donner, `malloc()` en prend entre la fin de l'application et l'image de l'écran (voir [3.20](#320-employer-toute-la-mémoire)), puis entre 0x806C0000 et le début de l'application. À la fin, elle en prend aussi dans trois zones du firmware qui ne servent pas pendant un jeu (voir [3.24](#324-trouver-encore-de-la-mémoire)). | Rien, sauf si l'application écrivait elle-même dans ces zones. |
| `sscanf()` | C'est celle du SDK, et non plus celle du firmware : elle comprend aussi `%[`, `%n`, `%p`, `%lld` et `%hhd`. | Rien. Une application qui l'appelle grossit de 11 Ko. |
| `time()` | Elle compte les secondes depuis l'allumage : la console n'a pas de calendrier. | Ne pas en tirer une date. |
| `open()` avec `O_WRONLY` | Le contenu du fichier n'est plus effacé. | Ajouter `O_TRUNC` pour partir d'un fichier vide. |
| `strlen()`, `fread()` et `fwrite()` | Elles renvoient un `size_t`, comme le veut la norme C : la valeur n'est jamais négative. | Revoir les tests comme `fread(…) < 0` ou `strlen(texte) - 1 >= 0`. |
| `rand()` | La même graine donne une autre suite de nombres. | Rien, sauf si le jeu retrouve un niveau à partir de sa graine. |
| `puts()` | Elle ajoute le retour à la ligne, comme le veut la norme C. | Retirer celui qui était ajouté à la main. |
| `clock()`, `timer_delta()` et `timer_total()` | L'unité passe d'un millionième à un cent-millième de seconde. | Rien si l'application utilise `CLOCKS_PER_SEC` ou `timer_resolution`. Sinon, remplacer 1 000 000 par ces constantes. |
| Toutes les horloges | Elles avancent en continu, et non plus par pas de 10 ms (voir [3.15](#315-affiner-lhorloge-et-les-attentes)). | Rien, sauf si l'application comptait ces pas. |
| `cpu_clock_set()` | Les fréquences au-delà de 500 MHz sont refusées : c'est la limite du processeur. L'écran et la carte SD gardent à peu près leur vitesse. La mémoire reçoit ce que le firmware lui donne, le tiers de la fréquence du processeur, et la console retrouve ses réglages quand l'application se termine. | Vérifier la valeur renvoyée. Ne plus rétablir soi-même la fréquence à la sortie. |
| `OSTaskCreate()` | Rien, mais l'adresse à lui donner n'est pas celle que le SDK utilisait (voir [6.6](#66-trouvés-en-lisant-le-firmware-officiel)). | Créer les tâches avec `os_task_create()`, ou calculer cette adresse avec `OS_STK_TOP()`. |
| `_sys_judge_event()` et `waveout_open()` | Rien, mais elles demandent 22 Ko de pile quand la batterie est faible (lu dans le firmware). | Ne les appeler que depuis la tâche principale, jamais depuis un thread ni une fonction audio. Le SDK s'en charge pour ses propres appels. |
| `<stdbool.h>` | Il ne définit plus `TRUE`, `FALSE` ni `bool_t`, qui gênaient les sources d'autres programmes. | Les définir dans l'application si elle s'en sert. |
| `pcm_ioctl()` | Les noms des commandes 5 et suivantes ont changé : ceux d'avant n'étaient pas ceux de ce firmware. | Voir `include/dingoo/audio.h`. |
| `cpm_freq_set()` | Elle règle aussi les pixels de l'écran (`lpclk`) et la carte SD (`mscclk`). Avant, elle ignorait ces deux valeurs. | Y mettre 0 pour garder leur vitesse. |
| `cpm_pll_freq_set()` | Elle attend les valeurs du registre. | Rien si elles viennent de `cpm_pll_freq_calc()`. |
| `sin()`, `exp()`, `pow()` et les autres fonctions mathématiques en `double` | Elles sont plus justes : le dernier chiffre du résultat peut changer. | Rien. |
| Fin d'une application C++ | Les destructeurs passent après les fonctions données à `atexit()`. | Ne pas se servir, dans un destructeur, de ce qu'une de ces fonctions a déjà fermé. |
| Registres `xr1` à `xr15` des instructions SIMD | Les fonctions du SDK s'en servent (voir [3.19](#319-employer-les-instructions-simd)). | Rien, sauf si l'application écrit elle-même ces instructions : n'y garder aucune valeur pendant un appel à une fonction. |
| Première image, premier son | Le premier appel à une fonction qui peut employer ces instructions prend 10 ms de plus : le SDK vérifie, avec une petite tâche, que le firmware les permet. | Rien. Pour choisir ce moment, appeler `mxu_usable()` au démarrage (`dingoo/mxu.h`). |
| `g_pGameDecodeBuf` | SML ne définit plus cette variable, et le lancement ne réserve plus 150 Ko pour elle. | Si l'application s'en sert, y déclarer `void* g_pGameDecodeBuf;`. Tout se passe alors comme avant. |

**SML et clavier à l'écran**

| Fonction | Ce qui change | À faire |
|---|---|---|
| `sound_volume_set()` | Le volume va vraiment de 0 à 100. Avant, il ne changeait plus au-delà de 30. | Passer 100, et non 30, pour le volume maximal. |
| `sound_play()` | Pour un son stéréo, `sample_count` compte des paires gauche-droite, comme dans `wav_load()`. | Ne plus doubler cette valeur, sinon le mixeur lit après la fin du son. |
| `wav_load()` | Elle accepte les WAV en IMA ADPCM, et les garde compressés (voir [3.16](#316-garder-les-sons-compressés)). | Rien si le son passe par `sound_play()`. Si l'application lit elle-même les valeurs, vérifier que `sample_bits` ne vaut pas 4. |
| `wav_load()`, `gfx_tex_load_tga()`, `sprite_load()` et `fgl_texture_load_tga()` | Elles renvoient `NULL` si la carte n'a pas pu être lue, ou si un sprite est abîmé. Avant, la suite devenait du noir ou du bruit. | Vérifier la valeur renvoyée. |
| `gfx_init()` | Elle refuse un écran dont les pixels n'ont pas la taille attendue. `gfx_render_target->width` contient l'écart entre deux lignes, qui peut dépasser la largeur visible. | Vérifier la valeur renvoyée. |
| `gfx_tex_save_tga()` et `sprite_save()` | Elles renvoient `false` si la carte est pleine. | Prévenir le joueur. |
| `control_lock()` | La durée se donne dans l'unité de `timer_resolution`, un cent-millième de seconde. | Rien si l'application utilise cette constante. |
| `display_flip()` d'une image de 160, 224, 240, 256, 288, 304, 320, 336, 352, 368, 384, 448, 512 ou 640 points de large, avec `DISPLAY_STRETCH` et `DISPLAY_FILTER_LINEAR` | De 120 à 480 lignes, le filtre n'est plus le même : chaque point mélange deux voisins de sa ligne au plus, par quarts, et une ligne ajoutée est la moyenne de ses deux voisines (voir [3.22](#322-afficher-les-images-de-toutes-les-consoles)). Les couleurs changent donc un peu, et celles d'une image de 8 bits peuvent être plus sombres d'un niveau (voir [3.26](#326-donner-au-sdk-les-points-de-256-couleurs-et-montrer-les-écrans-verticaux)). Sans filtre, l'image est la même qu'avant. | Rien. |
| `display_create()` sans `DISPLAY_STRETCH`, `DISPLAY_SIZE()` ni `DISPLAY_LINES` | Les boucles rapides de `sml/scale.h`, 42 Ko, ne sont plus dans l'application (voir [3.32](#332-alléger-les-applications)). | Rien. Si l'application demande l'un de ces réglages après la création, écrire une fois `(display_create)(…)`, avec le nom entre parenthèses. Sinon, l'image reste juste mais prend deux à cinq fois plus de temps. |
| `fix16_div()`, `fix16_asin()`, `fix16_atan()` et `fix16_tan()` | Le résultat peut changer d'une unité (1/65 536). | Rien. |
| `fract32_create(n, d)` | Elle donne vraiment n / d. Avant, elle donnait n / (d − 1). | Revoir les réglages choisis à l'essai. Dans `AstroLander`, par exemple, la friction agit enfin. |

**SDL et ses extensions**

| Fonction | Ce qui change | À faire |
|---|---|---|
| `SDL_Linked_Version()` et `SDL_VERSION()` | Elles donnent 1.2.15 au lieu de 1.2.14 (voir [3.34](#334-passer-à-sdl-1215)). | Rien. |
| `SDL_Flip()` sans `SDL_DOUBLEBUF` | L'image est recopiée, ce qui supprime le scintillement mais prend 1,1 ms. | Demander `SDL_DOUBLEBUF` pour garder l'échange immédiat, et redessiner alors tout l'écran à chaque image. |
| `SDL_UpdateRects()` | Elle coupe les rectangles qui dépassent de l'écran. Avant, ils écrivaient dans la mémoire voisine. | Rien. |
| `SDL_ShowCursor()` | La flèche de la souris est cachée au démarrage. | L'afficher si besoin avec `SDL_ShowCursor(SDL_ENABLE)`. |
| `SDL_Delay()` | Elle attend vraiment la durée demandée. Avant, elle pouvait rendre la main jusqu'à 10 ms trop tôt. | Revoir les attentes réglées à l'essai : avec les mêmes durées, un jeu peut tourner un peu moins vite. |
| `SDL_SetTimer()` et `SDL_AddTimer()` | Leurs fonctions sont enfin appelées, mais seulement par `SDL_Delay()` et par la lecture des événements. | Passer par l'une ou l'autre à chaque image. |
| Fonction audio donnée à SDL | Elle dispose de 64 Ko de pile au lieu de 128. SDL_mixer en utilise 4,5 au plus. | Ne pas y déclarer de très grands tableaux locaux. |
| `SDL_OpenAudio()` | Elle renvoie une erreur si la sortie audio ne s'ouvre pas. Elle agrandit les buffers de moins de 5 ms. Elle prend la plus proche des neuf fréquences de la console. | Vérifier la valeur renvoyée. Lire la fréquence obtenue si l'application n'en demande pas une des neuf (voir [3.17](#317-servir-les-émulateurs)). |
| `SDL_LockAudio()` | Elle écarte toujours la fonction audio, mais plus une autre tâche de l'application. | Utiliser un sémaphore entre deux tâches. |
| Images PNG transparentes, `IMG_Load()` | Le bleu devient le premier octet de chaque pixel, ordre que SDL dessine 3 à 6 fois plus vite. | Rien si l'application passe par SDL. Si elle lit elle-même les pixels, suivre les masques de `format`. |
| Images de 32 bits transparentes, dessinées sans conversion | Leurs points opaques sont recopiés tels quels, et non plus mélangés : leur couleur peut changer d'un niveau. | Rien. |
| Images de 16 bits transparentes (ARGB 4444, ARGB 1555 et leurs variantes) | Leurs points opaques le sont vraiment. Avant, 6 % du fond se voyait à travers en 4444, et la moitié en 1555. | Rien. |
| `IMG_Load()`, `SDL_LoadWAV()` et `Mix_LoadWAV()` | Elles refusent un PNG coupé et certains sons ADPCM abîmés. Avant, elles les complétaient avec un reste de mémoire, ou plantaient. | Vérifier la valeur renvoyée. |
| `SDL_RWclose()` et `SDL_SaveBMP()` | Elles renvoient −1 si la fin du fichier n'a pas pu être écrite. | Vérifier la valeur renvoyée. |
| Musiques MOD, S3M, XM et IT, `Mix_LoadMUS()` | Elle les refuse avant `Mix_OpenAudio()`. Avant, elle les chargeait avec des réglages encore vides. Une musique gardée après `Mix_CloseAudio()` reste muette quand le son est rouvert. Avant, elle pouvait jouer les sons d'une autre. | Appeler d'abord `Mix_OpenAudio()`, et recharger ces musiques si on le rappelle plus tard. |
| `Mix_FadeInMusic()` et `Mix_FadeInMusicPos()` | Pour la musique déjà en cours, le fondu de début a vraiment lieu. Si cette musique finit par un fondu, la fonction l'attend, comme pour une autre. | Rien. |
| `Mix_SetMusicCMD()` | Elle renvoie une erreur : aucun autre programme ne peut jouer la musique sur la console. | Rien. |
| `Mix_SetPosition()` | Un angle négatif est à gauche. | Retirer le signe ajouté pour compenser. |
| `Mix_Playing()` et `Mix_ChannelFinished()` | Une voie arrêtée ne paraît plus jouer. La fin d'un son n'est annoncée qu'une fois. | Rien. |
| `Mix_LoadMUS_RW()` | Elle ne ferme plus le `SDL_RWops` reçu quand la musique est un OGG, comme pour les autres formats. | Le fermer après `Mix_FreeMusic()`, ou charger la musique avec `Mix_LoadMUSType_RW()`, qui sait le faire. |
| Polices à chasse fixe qui ont aussi des caractères larges (chinois, japonais) | Chaque caractère a sa propre largeur. Avant, les lettres étaient deux fois trop écartées. | Rien. |

**3D, musique, polices et compression**

| Sujet | Ce qui change | À faire |
|---|---|---|
| Modèles 3D | `vert_data` vaut `NULL` pour un modèle lu dans un fichier : ses sommets restent compacts en mémoire. | Ne pas lire ce champ. |
| Images 3D | Quelques pixels diffèrent, car le tracé et les sinus sont plus justes. | Rien. |
| `fgl_disable(FGL_DEPTH_WRITE)` | Elle renvoie `false`. Avant, elle coupait aussi le test de profondeur. | Appeler `fgl_disable(FGL_DEPTH_TEST)` pour l'ancien effet. |
| `fgl_viewport()` et `fgl_ortho_2d()` | Les points tombent sur le bon pixel. Avant, tout était décalé d'un pixel vers la gauche et vers le haut. | Retirer le décalage ajouté pour compenser. |
| Musiques MOD, S3M, XM et IT avec SDL_mixer | Elles suivent maintenant les programmes d'origine : la hauteur, le volume ou la place de certaines notes change (voir [6.14](#614-trouvés-lors-de-la-quatorzième-passe)). | Réécouter celles qui avaient été réglées à l'oreille. |
| Musiques MOD, S3M et XM avec modplay | Une trentaine d'effets suivent maintenant les programmes d'origine. Les voies de bruitage sont rendues à chaque chargement. | Demander de nouveau ces voies après chaque chargement. |
| OGG d'une seule page (sons courts) | Ils s'arrêtent à la durée annoncée, 2 à 17 ms plus tôt. | Rien. |
| `ov_open_buffer()` | Chaque OGG lu en mémoire a sa propre place de lecture. Les variables `oggMemoryFile` et `vorbisCallbacks` n'existent plus. | Appeler `ov_clear()` à la fin, qui rend aussi ce que cette fonction réserve. |
| Polices variables | Elles gardent leur style par défaut : `FT_Set_Var_Design_Coordinates()` et ses voisines renvoient une erreur. | Fournir un fichier par style. |
| `gzclose()` d'un `.gz` coupé | Elle renvoie `Z_BUF_ERROR`. La lecture donne d'abord tout ce que contient le fichier. | Vérifier la valeur renvoyée. |
| `png_set_PLTE()` | Une palette plus longue que ne le permet le nombre de bits par point est coupée à la lecture, et refusée à l'écriture. | Rien. |

Ces nouveautés sont facultatives :

- l'affichage sans recopie, `DISPLAY_DIRECT` (voir [3.6](#36-afficher-sans-recopier-limage)) ;
- le miroir, le zoom, la transparence et les disques (voir [3.10](#310-ajouter-des-fonctions-du-sdk-officiel)) ;
- les fichiers rangés dans le `.app` (voir [3.10](#310-ajouter-des-fonctions-du-sdk-officiel)) ;
- les fonctions `float`, comme `sinf()` et `sqrtf()` (voir [3.3](#33-accélérer-les-nombres-flottants)) ;
- le réglage du délai du son, `sound_buffer_size_set()` (voir la [partie 4](#4-gains-secondaires)) ;
- les sons de 8, 24 ou 32 bits, ou d'une autre fréquence que 48 000 Hz ;
- les sons et les musiques compressés en IMA ADPCM (voir [3.16](#316-garder-les-sons-compressés)) ;
- le décodage MP3 directement en 16 bits, `mad_synth_frame_s16()` (voir [3.5](#35-activer-madd-dans-libmad)) ;
- les threads et les mutex de `pthread.h`. Cet en-tête explique comment ils se partagent le processeur et ce qui n'existe pas ;
- pour les émulateurs : le vidage de cache par zone, la pile privée, les touches lues sur les broches, la mémoire placée à une adresse choisie, et le reste de [3.17](#317-servir-les-émulateurs) ;
- pour eux aussi : le son en flux (voir [3.21](#321-jouer-un-son-de-nimporte-quelle-fréquence)), la taille de l'image à l'écran, l'affichage par paquets de lignes, les boucles de `sml/scale.h` et les images dans le format de la PlayStation, `DISPLAY_FORMAT_ABGR1555` (voir [3.22](#322-afficher-les-images-de-toutes-les-consoles)) ;
- `malloc_add()` (voir [3.20](#320-employer-toute-la-mémoire)), `fscanf()`, `scanf()`, `mmap()` et `<wchar.h>` (voir [3.23](#323-bilan-console-par-console)) ;
- les instructions SIMD, pour écrire ses propres boucles : `dingoo/mxu.h` (voir [3.19](#319-employer-les-instructions-simd)) ;
- les applications de 9,25 Mo, liées avec `lib/dingoo-large.xn` (voir [3.24](#324-trouver-encore-de-la-mémoire)), et la compilation d'après un profil (voir [3.25](#325-laisser-le-compilateur-apprendre-des-jeux)) ;
- les textes écrits avec les polices de la console, `sml/sysfont.h` (voir [3.35](#335-écrire-avec-les-polices-de-la-console)) ;
- neuf réglages pour laisser de côté ce dont l'application ne se sert pas : musiques MOD ou OGG, images PNG, moteurs de polices… (voir [3.32](#332-alléger-les-applications)) ou l'écran d'erreur (voir [3.33](#333-montrer-les-erreurs)).

## 2. Méthode et fiabilité

### 2.1 Mesures

- Le code du SDK a été compilé avec la toolchain officielle (GCC 4.1.2) et les options de ses Makefiles.
- Il a ensuite tourné dans `mipsim`, un simulateur écrit pour cette analyse et conservé dans le dossier [`bench/`](bench/README.md). Celui-ci compte les cycles d'après le manuel du JZ4740 : durée des instructions, caches, prédiction de branchement.
- Chaque test est lancé deux fois : avec le SDK d'origine, puis avec le SDK corrigé.
- Les 129 programmes de test que QEMU peut lancer y donnent les mêmes résultats (pixels, sons, textes). Cela valide les calculs, pas les durées.
- Cent six petites applications vérifient les corrections faites depuis la deuxième passe et mesurent leurs gains. Elles sont compilées comme de vraies applications, puis lancées par un petit programme qui joue le rôle du firmware. La plupart échouaient avant : résultat faux, plantage, blocage ou refus de compiler.
- Les durées en millisecondes supposent un processeur à 336 MHz, sa fréquence au démarrage.
- L'application de test écrite par les auteurs du SDK réussit tous ses essais.
- Les 21 exemples du SDK, dont un nouveau, vont jusqu'au bout avec le même petit firmware. Voici comment les 20 exemples d'origine se comparent à ce qu'ils donnaient avec le SDK d'origine :

| Exemples | Images, sons et fichiers |
|---|---|
| Huit exemples | identiques |
| `SDLPong`, `smlgui_keyboard` et `testthread` | même son et même dernière image, mais les autres ne tombent pas toujours au même moment, car l'horloge est plus fine |
| Les quatre exemples 3D | quelques pixels différents, car le tracé et les sinus sont plus justes |
| `AstroLander` | friction différente : elle n'agissait pas |
| `MineSweeper` | mines placées ailleurs, car `rand()` a changé |
| `sml_audio_demo` | courbe un peu plus juste, son identique |
| `modplay_demo` | courbe un peu plus juste, effets de la musique corrigés |
| `sml_mixer_demo` | courbe un peu plus juste, son stéréo complet |

Les exemples d'origine ont aussi été compilés sans aucun changement avec les deux SDK, ainsi qu'un cœur d'émulateur et un programme de vitesse écrit pour la console. L'[annexe A.9](#a9-les-mêmes-programmes-avec-les-deux-sdk) compare leurs durées et leur mémoire.

Les fonctions réécrites ont été comparées au résultat exact, ou à une version simple et lente écrite pour l'occasion. Il n'y a aucun écart, sauf les arrondis chiffrés en [3.3](#33-accélérer-les-nombres-flottants), [3.5](#35-activer-madd-dans-libmad), [3.7](#37-réécrire-fix16_sqrt-et-fix16_sin), [3.8](#38-accélérer-sdl), [3.12](#312-accélérer-la-musique-et-les-effets-sonores), [3.14](#314-reprendre-tout-le-code-pour-la-vitesse) et [6.5](#65-limites-connues) :

| Domaine | Essais |
|---|---|
| Mémoire et textes | environ 1 500 essais au hasard pour chacune des vingt fonctions, puis 78 592 sur les petites tailles et tous les alignements, et 400 copies de 7 à 41 Ko |
| `malloc()` | 40 000 appels au hasard, 12 000 autres dans la mémoire ajoutée par `malloc_add()`, et deux tâches qui prennent et rendent des blocs en même temps |
| Dessin | 1 800 dessins au hasard, puis 86 229 autour des bords exacts d'une petite image, et 34 560 pour les nouvelles fonctions |
| Affichage | 576 images : tous les formats, plusieurs tailles, tous les retournements et filtres. Puis 576 autres à une taille choisie. Chacune est donnée entière, puis par paquets de lignes. S'y ajoutent 110 images de la PlayStation et de l'arcade, sept tailles d'images d'émulateurs dans douze formats, 800 agrandissements ou réductions par `sml/scale.h`, 128 grandes images qui gardent leur largeur, et une image pour chacune des 714 largeurs que ses fonctions acceptent |
| SDL | 14 sortes de copies d'images, toutes les conversions entre 16 formats, 271 913 points de grandes images, 1 200 images copiées sur elles-mêmes, 5 formats vidéo, 2 600 dessins avec et sans RLE, 3 584 mélanges et 9 216 conversions de sons |
| Son | 6 180 mixages, 12 sortes de sons joués, et 14 fréquences pour le son en flux |
| ADPCM | les 256 octets possibles pour chacun des 89 pas du décodeur (113 920 essais), 600 blocs lus en morceaux au hasard, deux vrais fichiers |
| Horloge | 300 000 lectures pendant que le compteur tourne, 4 776 où il avance juste après une instruction précise, 120 silences de 1 à 3 600 s et 280 attentes de 0 à 3 s |
| Virgule fixe | plus de 200 millions de divisions, toutes les racines carrées possibles et 411 775 angles sur un tour |
| Nombres flottants | 60 528 calculs, comparés à la norme IEEE 754, jusqu'à 70 millions de valeurs pour chaque fonction `float` de libm et 13 millions pour chaque fonction `double` |
| MP3 et OGG | 9 sortes de trames MP3, 6 sortes de flux OGG et toutes les tailles de transformée |
| `sprintf()` | 18 734 textes, comparés à ceux de Linux |
| Fichiers et images | 12 000 opérations sur fichiers, 8 sortes d'images TGA et 236 fichiers rangés dans un `.app` |
| Dates | chaque jour de 1902 à 2037 |
| 3D | 100 dessins au hasard de chaque sorte, dans l'image et bien au-delà, et 4 000 découpes aux bords de l'image |
| Musique | 73 essais d'effets de MOD, S3M et XM avec modplay, et 101 de MOD, S3M, XM, IT, GDM et ULT avec MikMod, suivis tick par tick |
| Instructions SIMD | les 58 instructions dans toutes leurs variantes, comparées à ce que donne QEMU 8.2.2, et 3 300 lignes de points mélangées à tous les niveaux |

D'autres essais ont tourné sur un PC, avec le même code et un contrôle de tous les accès à la mémoire. Ils ne sont pas dans `bench/` :

| Domaine | Essais |
|---|---|
| Bibliothèque C, comparée à celle de Linux | 6 000 suites d'opérations sur fichiers, 300 000 chemins, 300 000 dates et 200 000 tris |
| Deux tâches dans le même fichier | 237 748 écritures interrompues à un instant quelconque |
| `sqrt()` | 262 millions de valeurs |
| Images | les 42 images de PngSuite, 960 fichiers BMP et 3 000 agrandissements |
| Textes de SDL_ttf | 2 016 cas |
| Fichiers abîmés au hasard | 155 000 musiques pour modplay, 59 000 pour MikMod, 8 000 MP3, 1 200 OGG et 1 360 polices |
| Désassembleur `asm_disassemble()` | 10 394 instructions, comparées à `objdump` |

La troisième passe a comparé chaque fonction réécrite à la version précédente, sur des données au hasard. Ces essais ne sont pas non plus dans `bench/` :

| Domaine | Essais |
|---|---|
| Nombres flottants | 282 millions de calculs |
| Virgule fixe | toutes les racines carrées et 600 millions d'autres calculs |
| Bibliothèque C | 4,8 millions d'opérations sur fichiers, 28 millions d'appels à `sprintf()`, 40 millions de textes lus et 400 000 tris |
| Copies d'images de SDL | 440 000 |
| Compression | 18 000 séries de données décompressées et 28 000 compressées |
| Images et textes | 14 000 images PNG, 8 700 autres fichiers d'images et 35 000 lignes de texte |
| OGG aux en-têtes abîmés au hasard | 7 200 fichiers |

La cinquième passe a cherché les défauts de deux façons, toujours sur un PC. Elle a d'abord donné à chaque lecteur des fichiers abîmés au hasard, en gardant ceux qui menaient à une partie du code encore jamais atteinte :

| Lecteur | Fichiers essayés à la fin, sans aucun défaut |
|---|---:|
| Musiques de modplay | 786 853 |
| Musiques de MikMod | 72 894 |
| Sons et musiques de SDL_mixer | 49 580 |
| Images de SDL_image | 93 609 |

Pour les polices de FreeType, 569 fichiers faisaient planter la bibliothèque en 100 secondes d'essais. Après les corrections, il n'y en a plus aucun en 500 secondes.

Elle a ensuite comparé les bibliothèques à leurs versions officielles les plus récentes, avec les mêmes appels au hasard :

| Bibliothèque | Comparée à | Essais |
|---|---|---|
| zlib | zlib 1.3.1 | 2 200 suites d'appels et 800 fichiers `.gz` |
| Tremor (OGG) | Tremor de 2018 et décodage complet | 3 000 fichiers et 260 000 déplacements dans la musique |
| MikMod | OpenMPT, pour l'ordre des lignes jouées | 900 morceaux XM et 600 MOD |
| `strtoll()` et `strtoull()` | la bibliothèque C de Linux | 3 000 000 textes, dans toutes les bases |
| SDL, SDL_image, SDL_mixer, SDL_ttf, libpng et FreeType | leurs dernières versions et les correctifs de sécurité de Debian et d'Ubuntu | relecture, puis un essai pour presque chaque correction reprise |

La sixième passe a comparé chaque boucle nouvelle à la version en C, au bit près : 2 640 images de `display_flip()` et 500 images vidéo au hasard, neuf formats de SDL dans quatorze tailles, et 76 800 points pour chaque conversion. Ces essais ont tourné dans le simulateur, mais ils ne sont pas dans `bench/`. Ceux qui y sont passent deux fois : avec les instructions SIMD, puis sans elles.

La septième passe a comparé neuf émulateurs entiers à leur version pour PC, image par image et son par son, sur 14 570 images (voir [3.23](#323-bilan-console-par-console)). La huitième les a compilés d'après leurs jeux, puis en a modifié quatre pour qu'ils donnent leurs points de 8 bits au SDK. La neuvième a comparé un émulateur de PlayStation à sa version pour Linux, sur 800 images (voir [3.28](#328-essayer-la-playstation)), et relancé les neuf autres avec le SDK final : leurs 14 870 images et leurs sons sont toujours ceux du PC. La onzième a recompilé les neuf cœurs avec les deux réglages de la [3.29](#329-choisir-les-options-du-compilateur) : leurs 15 170 images et leurs sons n'ont pas changé non plus. Les quatorzième et quinzième en ont relancé cinq avec le SDK final : leurs 3 820 images et leurs sons sont toujours ceux du PC. Ni ces émulateurs ni leurs jeux ne sont dans `bench/`.

La dixième passe a de nouveau comparé trois bibliothèques à leurs dernières versions officielles. Ces essais se font sur un PC, avec un compilateur qui signale chaque accès hors de la mémoire réservée :

| Bibliothèque | Essais | Avant | Après |
|---|---|---|---|
| zlib : compression, décompression et fonctions rares, comparées à zlib 1.4 | 32 800 suites d'appels au hasard | résultats différents | aucune différence |
| zlib : lecture et écriture de fichiers `.gz`, comparées à zlib 1.4 | 9 600 fichiers | résultats différents | aucune différence |
| zlib : écriture sur une carte qui se remplit, puis se libère | 6 000 fichiers, 17 255 écritures refusées | arrêt dès la première série : lecture d'une mémoire déjà libérée | tous les fichiers sont justes |
| libpng : chaque demande de mémoire refusée à son tour, à l'écriture et à la lecture | 504 séries | 192 arrêtées par un accès interdit, mémoire perdue dans 136 autres | aucun défaut |
| libpng : réduction de palettes, comparée à libpng 1.6.59 | 12 000 palettes au hasard | écriture hors de la mémoire après quelques dizaines | mêmes palettes et mêmes images |
| MikMod : fichiers abîmés au hasard | 200 séries de 500 fichiers | 67 séries arrêtées par un accès interdit ou une boucle sans fin | aucune, ni sur 480 000 autres fichiers |

La treizième passe a refusé chaque demande à son tour, sur un PC et dans le simulateur, et suivi 135 programmes du banc avec un contrôle de chaque accès à la mémoire. La [6.13](#613-trouvés-lors-de-la-treizième-passe) donne le nombre d'essais et leurs résultats.

La quatorzième passe a comparé MikMod à OpenMPT, des conversions de sons et des copies d'images à un calcul écrit à part, et relu 13 394 fichiers. La [6.14](#614-trouvés-lors-de-la-quatorzième-passe) en donne les résultats.

La quinzième passe a provoqué 34 erreurs, dans le simulateur puis dans QEMU, et vérifié la liste des appels sur 949 200 arrêts (voir [3.33](#333-montrer-les-erreurs)).

La seizième passe a comparé 1 200 textes au hasard à un modèle, point par point, puis 16 058 points dessinés avec les vraies polices à ce que contiennent leurs fichiers (voir [3.35](#335-écrire-avec-les-polices-de-la-console)). Le nouveau calcul des cercles donne les mêmes lignes que l'ancien pour tous les rayons, de 0 à 32 767.

### 2.2 Niveaux de preuve

| Mention | Signification |
|---|---|
| Mesuré | Nombre de cycles ou d'appels relevé dans le simulateur |
| Exécuté | Comportement constaté en faisant tourner le code du SDK |
| Lu | Constat tiré de la lecture du code ou de la documentation, sans exécution |
| Déduit | Conclusion logique qui reste à confirmer |

### 2.3 Limites

- **Mémoire vive.** Sa vitesse réelle est la plus grande inconnue. Le simulateur suppose 40 cycles pour charger une ligne de cache et 36 pour la réécrire. Selon l'hypothèse retenue, le gain sur l'image type va de ×3,9 à ×8,3, ou de ×5,6 à ×11,2 avec `DISPLAY_DIRECT`. L'essai de vitesse de la [partie 10](#10-ce-qui-reste-à-valider-sur-console) mesurera la vraie valeur. Ces prix sont aussi les mêmes pour toutes les adresses, ce qui n'est pas le cas de la vraie mémoire : seule l'option `-b` du simulateur en tient compte, et seule la [3.30](#330-ménager-la-mémoire-vive) l'emploie.
- **Instructions `pref 30` et `pref 4`.** Elles sont documentées pour ce processeur, mais leur effet n'a pas été mesuré sur console. Sans `pref 4`, l'image type prendrait 4,5 ms au lieu de 3,6, ou 3,1 au lieu de 2,5 avec `DISPLAY_DIRECT`. Sans les deux, elle prendrait 5,2 et 3,4 ms.
- **Instructions SIMD.** Le manuel du JZ4740 donne la durée de la plupart, mais pas de `Q8MUL` ni de `Q8MAC`, que le SDK emploie : le simulateur les compte comme les autres multiplications. Rien n'a été mesuré sur console.
- **Image type.** Elle est artificielle. Le gain porte sur le dessin, pas sur la logique du jeu.
- **Audio.** Les décodeurs ont été mesurés sur deux secondes de son stéréo à 44,1 kHz.
- **Petit firmware du banc.** Depuis la quatrième passe, il suit le vrai sur ce qui compte pour les durées : il vide le cache de données à chaque image et à chaque morceau de son, et son `malloc()` parcourt la liste des blocs à chaque appel (voir [6.6](#66-trouvés-en-lisant-le-firmware-officiel)). Les colonnes « Après » des applications ont été mesurées de nouveau avec lui. Les colonnes « Avant » des parties 3.11 à 3.14 datent de l'ancien, plus indulgent : les gains de ces lignes sont donc un peu sous-estimés, surtout pour la musique et les textes.
- **Émulateurs.** Ils ont été essayés avec des jeux amateurs et des démonstrations, souvent plus simples que les jeux du commerce.
- **Gemei A330.** Cette console, équipée d'un autre processeur (CC1800, de type ARM), partage une partie du code. Les neuf bibliothèques prévues pour elle se compilent (362 fichiers), et les fonctions mémoire ont été essayées en version ARM, sans erreur. L'assembleur de la troisième passe ne sert qu'au Dingoo : la Gemei garde une version en C de chaque fonction. Aucune durée n'a été mesurée pour son processeur.

## 3. Améliorations prioritaires

### 3.1 Copier et remplir la mémoire par mots

**Avant.** Au lancement de chaque application, `dl_patch()` détourne vers les fonctions du SDK les appels de l'application à `memcpy` et `memset` (`src/libc/entry_point.c:141`). Celles du firmware copiaient déjà par mots, avec `pref` (lu dans le firmware). Or celles du SDK traitaient un octet à la fois (`src/libc/string.c:261` et `:337`), ce qui coûte 4 à 6 cycles par octet. `memmove`, `memcmp` et `strlen` avaient le même défaut. SDL était touchée elle aussi, car `SDL_memcpy` n'est qu'un autre nom de `memcpy`.

**Correction.** `memcpy` et `memset` alignent la destination, puis traitent huit mots par tour de boucle. Si la source n'est pas alignée, les instructions `lwl` et `lwr` s'en chargent. `memmove`, `memcmp` et `strlen` travaillent aussi par mots. Depuis la troisième passe, ces fonctions et celles des textes (`strcpy`, `strcmp`, `strchr`…) sont écrites en assembleur, dans `src/libc/mips32_string.S`. `string.c` garde leur version en C pour les autres processeurs.

À partir de 512 octets, deux instructions évitent en plus d'attendre la mémoire vive :

- `pref 30` réserve chaque ligne de cache avant de l'écrire : le processeur ne lit plus en mémoire des données qu'il va écraser ;
- `pref 4`, dans `memcpy`, charge la suite de la source pendant que la copie continue.

À partir de 8 Ko, les lignes sont réservées huit par huit, pour ménager la mémoire vive (voir [3.30](#330-ménager-la-mémoire-vive)).

**Gain mesuré**, en cycles :

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| `memcpy`, une image (153 600 octets) | 1 305 842 | 356 941 | ×3,7 |
| `memcpy`, 4 096 octets en cache | 24 694 | 2 871 | ×8,6 |
| `memset`, une image | 806 643 | 160 750 | ×5,0 |
| `memset`, 4 096 octets en cache | 16 457 | 1 538 | ×10,7 |
| Copie SDL opaque, 320×240 | 1 314 995 | 362 472 | ×3,6 |
| Copie SDL opaque, 32×32 | 13 395 | 4 153 | ×3,2 |

**Points de vigilance.**

- La copie doit toujours progresser vers l'avant : `memmove` en dépend quand les deux zones se chevauchent.
- `pref 30` efface le contenu de la ligne de cache. Le code ne l'utilise donc que pour des lignes entièrement réécrites, et jamais quand la source commence moins de 32 octets après la destination, ou moins de 256 quand elles sont réservées par huit.
- `pref 4` ne doit jamais viser une adresse après la fin de la source : un transfert DMA est peut-être en train d'y écrire.
- D'autres processeurs MIPS donnent un autre sens à `pref 30`. Pour s'en passer, il suffit de compiler le SDK avec `-DNO_PREF30`. L'option `-DNO_PREF4` retire l'autre instruction.

### 3.2 Dessiner par lignes

**Avant.** Les fonctions de dessin recalculaient l'adresse et revérifiaient les bords de l'écran à chaque pixel. Les sprites ont beau être stockés par segments (RLE), `sprite_draw()` appelait `gfx_point_draw()` pour chacun de leurs pixels.

**Correction.** La zone à dessiner est découpée une seule fois, avant la boucle, puis le code copie ou remplit des lignes entières. Les plus courtes, celles des tuiles et des sprites, sont copiées sur place, sans appeler `memcpy`.

**Gain mesuré**, en cycles :

| Dessin | Emplacement | Avant | Après | Gain |
|---|---|---:|---:|---:|
| Fond 320×240 | `src/sml/graphics.c:785` | 3 236 068 | 357 850 | ×9,0 |
| Tuile 32×32 | `src/sml/graphics.c:785` | 38 969 | 3 981 | ×9,8 |
| Sprite 32×32, en forme de disque | `src/sml/sprite.c:258` | 45 032 | 4 398 | ×10,2 |
| Rectangle plein 100×50 | `src/sml/graphics.c:541` | 86 028 | 8 364 | ×10,3 |
| Contour de rectangle 100×50 | `src/sml/graphics.c:511` | 5 021 | 1 011 | ×5,0 |
| Triangle plein de 100×100 | `src/sml/graphics.c:771` | 21 290 | 12 258 | ×1,7 |
| Texte, 13 caractères 8×8 | `src/sml/graphics.c:894` | 33 751 | 9 089 | ×3,7 |
| Effacement de l'écran | `src/sml/graphics.c:64` | 354 873 | 161 686 | ×2,2 |

Ces petits dessins sont répétés au même endroit : l'écran est donc déjà en cache. Dans un jeu, il ne l'est presque jamais, car il est neuf fois plus grand que le cache. Depuis la troisième passe, le code est réglé pour ce second cas. La tuile de ce tableau y a perdu (2 798 cycles après la deuxième passe), mais un décor entier y a gagné 41 % (voir [3.14](#314-reprendre-tout-le-code-pour-la-vitesse)).

Sur l'image type, le processeur passe maintenant 54 % du temps à attendre la mémoire vive, contre 14 % avant. C'est donc elle, et non plus le calcul, qui limite la vitesse.

### 3.3 Accélérer les nombres flottants

**Avant.** Le processeur n'a pas d'unité de calcul flottant. Chaque opération sur un `float` ou un `double` appelle donc une routine logicielle (soft-float). Celles de GCC 4.1.2 sont génériques et lentes.

**Correction.** Des routines en assembleur les remplacent, dans `src/libgcc/`. Celles de compiler-rt, issues de LLVM (double licence MIT et UIUC), ne traitent plus que les cas rares, comme les infinis. Les applications n'ont rien à changer.

**Gain mesuré**, en cycles par opération :

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| `float` : multiplication | 231 | 34 | ×6,8 |
| `float` : addition | 240 | 50 | ×4,8 |
| `float` : division | 484 | 63 | ×7,7 |
| `float` : comparaison | 145 | 21 | ×6,9 |
| Conversion de `float` en `int` | 74 | 21 | ×3,5 |
| Conversion de `int` en `float` | 214 | 22 | ×9,7 |
| `double` : multiplication | 418 | 66 | ×6,3 |
| `double` : addition | 325 | 62 | ×5,2 |

Les divisions d'entiers de 64 bits, elles aussi logicielles, sont maintenant deux fois plus rapides.

**Exactitude.** Les 60 528 calculs comparés à la norme IEEE 754 comprennent les valeurs extrêmes : zéros signés, infinis, NaN, nombres minuscules.

- Tous les résultats sont justes. Les multiplications de GCC 4.1.2 se trompaient parfois sur le dernier bit des résultats minuscules, sous 10⁻³⁸ environ en `float` et 10⁻³⁰⁸ en `double`.
- La division de compiler-rt renvoyait 0 pour ces mêmes résultats. Ce défaut est corrigé dans la copie du SDK.
- Une seule différence demeure : la conversion en `int` de NaN ou d'un nombre trop grand. Le C ne définit pas ce cas, et la valeur obtenue peut changer.

**Fonctions mathématiques.** Celles du SDK venaient de FDLIBM, la bibliothèque de Sun, et enchaînaient des dizaines d'opérations sur des `double`. Elles ont été réécrites : toutes calculent maintenant avec des entiers. Chacune existe aussi en `float` (`sinf()`, `powf()`…), ce qui suffit le plus souvent à un jeu. En cycles :

| Fonction | `double`, avant | `double`, après | Gain | `float`, nouvelle |
|---|---:|---:|---:|---:|
| `sin()` et `sinf()` | 13 809 | 338 | ×40,9 | 88 |
| `tan()` et `tanf()` | 22 919 | 601 | ×38,1 | 190 |
| `atan2()` et `atan2f()` | 15 332 | 517 | ×29,7 | 146 |
| `sqrt()` et `sqrtf()` | 985 | 133 | ×7,4 | 66 |
| `exp()` et `expf()` | 12 039 | 264 | ×45,6 | 125 |
| `log()` et `logf()` | 12 879 | 362 | ×35,6 | 126 |
| `pow()` et `powf()` | 43 439 | 692 | ×62,8 | 239 |
| `floor()` et `floorf()` | 472 | 26 | ×18,2 | 28 |

Le résultat est à 0,55 unité près sur le dernier bit, au pire ; l'arrondi parfait donne 0,5. `sqrt()`, `floor()`, `ceil()`, `rint()`, `modf()`, `fmod()` et `ldexp()` sont toujours exactes.

La virgule fixe garde un petit avantage dans les boucles critiques : un appel à `fix16_mul()` coûte environ 23 cycles, contre 34 pour une multiplication `float`.

### 3.4 Lire les images TGA par paquets

**Avant.** Le chargement d'une image lisait chaque pixel avec trois appels à `fread()` d'un octet (`src/sml/graphics.c:102`). Chacun en déclenchait deux vers le firmware, car `fread()` n'avait pas de buffer (`src/libc/stdio.c:297`). Une image de 320×240 en demandait ainsi 460 825.

**Correction.** L'en-tête est lu d'un seul coup, puis l'image par paquets de 4 Ko. Les fichiers compressés, de 16 bits et de 32 bits sont maintenant acceptés.

**Gain mesuré.** On passe à 124 appels, et le temps processeur descend de 94,3 à 4,9 ms (×19,3). Le coût réel du firmware et de la carte mémoire s'y ajoute : le simulateur ne le connaît pas.

Le dépôt contient un précédent. Le commit `88bcc55` a regroupé les écritures lors de l'enregistrement d'un TGA. D'après son message, l'opération est passée d'une minute à environ cinq secondes sur la Gemei A330.

### 3.5 Activer `madd` dans libmad

**Avant.** Le décodeur MP3 enchaînait une multiplication et une addition là où le processeur sait faire les deux en une instruction, `madd`. Le code existait, mais l'option qui l'active manquait dans `src/libmad/Makefile:15`.

**Correction.** L'option `-DHAVE_MADD_ASM` a été ajoutée à `MAD_OPTS`. Les deux passes suivantes ont réécrit les parties les plus longues : la synthèse et ses transformées, en partie en assembleur, et la lecture des valeurs compressées (codes de Huffman).

**Gain mesuré**, sur un MP3 à 128 kbit/s :

| Réglage | Cycles par trame | Part du processeur | Écart maximal sur le son |
|---|---:|---:|---:|
| Avant | 1 211 264 | 13,8 % | – |
| Après | 471 410 | 5,4 % | 1 sur 32 767 |
| Après, compilé avec `-O3` | 468 797 | 5,3 % | 1 sur 32 767 |
| Après, avec `-DOPT_SPEED` au lieu de `-DOPT_ACCURACY` | 559 842 | 6,4 % | 2 sur 32 767 |

Ces écarts sont inaudibles. Les deux dernières lignes sont des variantes que le SDK n'utilise pas : `-DOPT_SPEED`, prévue pour aller plus vite, est maintenant plus lente.

**Sortie en 16 bits.** `mad_synth_frame()` donne des valeurs de 32 bits, que l'application doit encore arrondir, borner et entrelacer. La nouvelle fonction `mad_synth_frame_s16()` écrit directement ce qu'attend la sortie audio : la synthèse d'une trame passe de 178 426 à 193 808 cycles, conversion comprise.

**Portée.** Seules les applications qui appellent libmad directement en profitent. SDL_mixer est compilé sans le MP3 (`src/SDL/Makefile:50`), et aucun exemple du SDK n'utilise libmad.

### 3.6 Afficher sans recopier l'image

**Avant.** À chaque affichage, `display_flip()` recopiait les 153 600 octets de l'image dans le framebuffer (`src/sml/display.c:377`). Cette recopie prenait 1,8 ms, soit 10,8 % du processeur à 60 images par seconde.

**Correction.** La recopie reste le réglage normal, mais ne prend plus que 1,1 ms. L'option `DISPLAY_DIRECT` la supprime : l'application dessine directement dans la mémoire de l'écran, et `display_flip()` ne coûte plus que 2 936 cycles, soit moins de 0,01 ms. Elle économise aussi les 150 Ko de cette image.

```c
display* tempDisplay = display_create(320, 240, 0, (DISPLAY_FORMAT_RGB565 | DISPLAY_DIRECT), NULL, NULL);
```

**Points de vigilance.**

- Le firmware n'a qu'une image, toujours à la même adresse (lu dans le firmware) : l'application dessine dans celle que l'écran reçoit. `gfx_render_target_swap()` et `display_flip()` continuent de donner cette adresse.
- L'envoi d'une image à l'écran prend 5 à 10 ms, en arrière-plan, et rien ne signale que l'écran commence une nouvelle image. Ce qui est dessiné pendant l'envoi peut donc apparaître à moitié : c'est vrai aussi sans cette option, mais la recopie est brève, alors qu'un dessin dure. Un jeu qui efface tout l'écran avant de le redessiner peut scintiller. C'est pourquoi ce mode reste facultatif.
- Il n'accepte que le format RGB565 en 320×240, sans retournement ni buffer fourni par l'application.

### 3.7 Réécrire `fix16_sqrt()` et `fix16_sin()`

**Avant.** `fix16_sqrt()` calculait en 64 bits sur un processeur 32 bits (`src/sml/fixmath.c:220`). `fix16_sin()` déroulait toute une série de calculs dès que l'angle n'était pas dans son cache (`src/sml/fixmath.c:113`).

**Correction.** La racine carrée part d'une approximation, la précise en une étape (méthode de Newton), puis la corrige avec le reste exact. Le sinus vient d'une table de 1 025 valeurs (4 Ko), avec interpolation.

**Gain mesuré :**

| Fonction | Gain | Précision |
|---|---:|---|
| `fix16_sqrt()` | ×11,5 | résultat exact pour toutes les valeurs positives |
| `fix16_sin()`, nouveaux angles | ×6,3 | erreur maximale ramenée de 409 à 1 (en 1/65 536), de −π à π |
| `fix16_sin()`, angles déjà calculés | ×1,9 | idem |

### 3.8 Accélérer SDL

**Avant.** SDL copiait et mélangeait les pixels un par un (`src/SDL/src/video/SDL_blit_N.c:2158`, par exemple). Or une valeur lue en mémoire ne peut servir que quatre cycles plus tard : le processeur attendait à chaque pixel. L'option `SDL_RLEACCEL` pouvait même ralentir le dessin. Pour afficher un sprite tiré d'une planche, SDL parcourait toutes les lignes situées au-dessus (`src/SDL/src/video/SDL_RLEaccel.c:839`).

**Correction.** Les copies en 16 bits lisent plusieurs pixels d'avance, puis les écrivent sans branchement. Une image dont on ne dessine que de petites parties n'utilise plus le RLE. Le remplissage et le mixage ont été réécrits eux aussi. La troisième passe a étendu ce travail aux images de 8, 24 et 32 bits, aux conversions et à la vidéo (voir [3.14](#314-reprendre-tout-le-code-pour-la-vitesse)). La sixième a confié la vidéo, la transparence et les conversions vers le format de l'écran aux instructions SIMD du processeur (voir [3.19](#319-employer-les-instructions-simd)).

**Gain mesuré**, en cycles :

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| Image de jeu | 3 516 290 | 1 112 078 | ×3,2 |
| Image de jeu avec `SDL_RLEACCEL`, fond décalé d'un pixel | 6 334 009 | 1 113 914 | ×5,7 |
| Sprite 32×32 transparent | 12 222 | 5 742 | ×2,1 |
| Sprite 32×32 translucide | 23 941 | 16 094 | ×1,5 |
| Sprite 32×32 transparent et translucide | 106 598 | 18 442 | ×5,8 |
| `SDL_MixAudio()`, 500 valeurs au volume maximal | 17 120 | 3 063 | ×5,6 |

L'image de jeu réunit un fond plein écran, 40 tuiles, 30 sprites transparents, 10 sprites translucides, 8 images de 32 bits et 24 lettres.

**Exactitude.** Les sons mélangés sont identiques. Les pixels aussi, sauf dans deux cas où l'arrondi change :

- les images de 32 bits en RLE, qui restent aussi précises ;
- les sprites à la fois transparents et translucides, qui le sont un peu moins : l'écart avec le mélange exact peut atteindre 2,4 niveaux de couleur au lieu de 0,9, comme pour les autres mélanges en 16 bits de SDL. En échange, ils ont les mêmes couleurs avec et sans RLE.

### 3.9 Réduire la mémoire vive occupée

**Avant.** La console n'a que 32 Mo de mémoire vive. Pourtant, une application embarquait un fichier entier du SDK dès qu'elle utilisait une de ses fonctions. L'option `-O3` grossissait aussi le code, le plus souvent sans l'accélérer. SDL réservait 128 Ko pour la pile du son, et `src/sml/fixmath.c` 96 Ko pour ses tables. Enfin, le lancement de chaque application réservait 150 Ko pour une image de l'écran, même si elle ne s'en servait pas. Le code qui s'en charge, `lib/dingoo.o`, était fourni sans ses sources.

**Correction.** Chaque fonction a maintenant sa propre section (`-ffunction-sections -fdata-sections`), et l'éditeur de liens retire celles qui ne servent pas (`--gc-sections`). Tout est compilé avec `-O2`, sauf la virgule fixe et `string.c`, qui restent en `-O3`. La pile du son de SDL prend 64 Ko, et les tables 4 Ko. Le code de lancement a été réécrit dans `src/dingoo/`. Il passe de 9 552 à 1 840 octets et ne réserve plus rien : `display_create()` demande elle-même la mémoire de l'image, si elle en a besoin.

La deuxième passe a retiré ce que les bibliothèques réservaient sans s'en servir :

| Application | Ce qui a été retiré ou allégé | Mémoire en moins |
|---|---|---:|
| 3D | Anciennes tables de virgule fixe (96 Ko), et code deux fois plus petit | 161 Ko |
| SDL sans son | Piles du son, réservées maintenant à l'ouverture de la sortie audio | 68 Ko |
| SDL_mixer sans musique MOD | MikMod, qui démarre maintenant avec le premier morceau | 66 Ko |
| SDL_mixer avec une musique MOD | La même chose, plus les buffers de l'écho, qui ne servait jamais | 185 Ko |
| SDL_ttf ou FreeType | Modules des polices PostScript, réglages des polices variables | 47 Ko |
| Clavier à l'écran | Police rangée sur 1 bit par pixel au lieu de 24 | 43 Ko |

La troisième passe visait la vitesse, mais elle a aussi allégé quelques bibliothèques :

| Application | Ce qui a été retiré ou allégé | Mémoire en moins |
|---|---|---:|
| SDL | Boucles déroulées quatre fois, tables de conversion inutiles | 23 Ko |
| SDL avec du son | Buffer que la console n'utilise pas | 2 à 16 Ko |
| SDL_mixer avec une musique MOD | Buffer de mélange, qui commence petit et ne grandit qu'au besoin | 24 Ko |
| Musique OGG en stéréo | Tables de décodage plus compactes | 21 Ko |

Le code plus rapide prend en revanche un peu de place : les fichiers `.app` ont grossi de 3 % pendant cette passe.
La cinquième passe en a ajouté autant, surtout pour `malloc()` et les fichiers (voir [3.18](#318-chasser-les-derniers-gains)), la sixième 7 à 10 Ko à chaque application qui affiche (voir [3.19](#319-employer-les-instructions-simd)), la septième 10 Ko à celles qui affichent avec SML (voir [3.22](#322-afficher-les-images-de-toutes-les-consoles)), la huitième 18 Ko de plus aux mêmes (voir [3.26](#326-donner-au-sdk-les-points-de-256-couleurs-et-montrer-les-écrans-verticaux)), et la neuvième encore 17 Ko (voir [3.22](#322-afficher-les-images-de-toutes-les-consoles)).

La quatorzième a retiré la plupart de ces boucles des applications qui n'étirent pas leurs images, et allégé presque toutes les bibliothèques (voir [3.32](#332-alléger-les-applications)). La quinzième ajoute 5,5 Ko à chaque application pour l'écran d'erreur (voir [3.33](#333-montrer-les-erreurs)). Plus aucun exemple ne prend donc davantage de mémoire qu'à l'origine. De plus, `malloc()` leur trouve environ 10 Mo de plus (voir [3.20](#320-employer-toute-la-mémoire) et [3.24](#324-trouver-encore-de-la-mémoire)).

**Gain mesuré** sur la mémoire occupée au chargement, en octets :

| Exemple | Avant | Après | Gain |
|---|---:|---:|---:|
| `sml_sprite_demo` | 85 596 | 77 704 | −9 % |
| `sml_audio_demo` | 192 020 | 76 616 | −60 % |
| `smlgui_keyboard` | 133 004 | 79 136 | −41 % |
| `sdl_hello_world` | 401 692 | 179 824 | −55 % |
| `SDLPong` | 1 210 088 | 510 488 | −58 % |
| `fgl_cube_demo` | 276 404 | 109 716 | −60 % |
| Ensemble des 20 exemples | 4 667 784 | 2 442 436 | −48 % |

Les 150 Ko du lancement s'ajoutaient à ces chiffres. Neuf exemples sur vingt les économisent : ceux qui utilisent `fgl` ou SDL, ceux qui n'affichent rien, et `zaxxon_hello_world`, qui écrit directement dans la mémoire de l'écran. Les autres en ont besoin pour dessiner, sauf avec `DISPLAY_DIRECT` (voir [3.6](#36-afficher-sans-recopier-limage)).

Les fichiers `.app` perdent 31 % au total. L'[annexe A.8](#a8-mémoire-occupée-par-les-exemples) donne le détail.

**Points de vigilance.**

- Une application qui a son propre Makefile doit ajouter `--gc-sections` à `LD_OPTS`.
- Cette option retire aussi les fonctions que seul le firmware appelle. Le script `src/dingoo/dingoo.xn` garde donc celles des fichiers `.sim` : `GetFileType()`, `GetDefaultPath()` et `GetModuleName()`.
- La fonction audio donnée à SDL planterait si elle utilisait plus de 64 Ko de pile. SDL_mixer en prend 4,5 au plus (mesuré, voir [3.31](#331-chercher-où-partent-les-derniers-cycles)). La taille se règle dans `src/SDL/src/audio/dingoo/dingoo_sound.h`.

### 3.10 Ajouter des fonctions du SDK officiel

**Avant.** Le SDK officiel de la console, S2DSDK, proposait des fonctions qui manquaient ici. Il ne contient aucune licence, seulement un copyright de China Chip : nous en avons donc repris les idées et le format des fichiers, mais pas le code.

**Dessin.** SML sait maintenant dessiner avec un miroir, une autre taille ou de la transparence. En cycles :

| Fonctions | Dessin mesuré | Image | Sprite en forme de disque |
|---|---|---:|---:|
| `gfx_tex_draw_flip()` et `sprite_draw_flip()` | Miroir, 32×32 | 4 741 | 4 934 |
| `gfx_tex_draw_scaled()` et `sprite_draw_scaled()` | Zoom, de 32×32 à 64×64 | 25 500 | 32 095 |
| `gfx_tex_draw_alpha()` et `sprite_draw_alpha()` | Transparence de 128 sur 255, 32×32 | 9 266 | 9 578 |
| Les mêmes | Autre transparence, 32×32 | 12 748 | 14 091 |

`gfx_rect_fill_draw_alpha()` assombrit tout l'écran en 1,2 ms avec une transparence de 128, et en 1,9 ms avec une autre. `gfx_circle_draw()` et `gfx_circle_fill_draw()` tracent des cercles et des disques.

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

### 3.11 Accélérer la 3D

**Avant.** La bibliothèque 3D, `fgl`, était fournie sans ses sources. Chaque dessin demandait de la mémoire à `malloc()` et recopiait deux fois le tableau des sommets. La couleur de chaque pixel était calculée en entier, même quand il était caché par un autre triangle. Enfin, la bibliothèque contenait une vieille copie de la virgule fixe de SML : 96 Ko de tables, et des arcs faux.

**Correction.** Le code source a été retrouvé dans l'archive de Google Code (voir l'[annexe D](#annexe-d-sources)) : c'est un projet du même auteur que le SDK. Il est maintenant dans `src/fgl/`, corrigé puis accéléré :

- les sommets sont traités un par un, sans demander de mémoire ;
- la profondeur d'un pixel est vérifiée avant de calculer sa couleur ;
- les surfaces d'une seule couleur sont écrites par deux pixels ;
- pour un sprite, la position dans la texture n'est calculée que pour la première ligne ;
- la virgule fixe est celle de SML ;
- depuis la troisième passe, les triangles avec texture et profondeur sont tracés en assembleur (`src/fgl/render_mips.S`), huit pixels à la fois.

**Gain mesuré** sur les quatre exemples, tout compris :

| Exemple | Avant | Après | Gain |
|---|---:|---:|---:|
| `fgl_cube_demo` | 13,0 ms par image | 5,0 ms | ×2,6 |
| `fgl_model_demo` | 78,7 ms | 20,5 ms | ×3,8 |
| `fgl_sphere_demo` | 15,7 ms | 7,6 ms | ×2,1 |
| `fgl_sprite_demo` | 7,4 ms | 2,9 ms | ×2,6 |

Chaque application prend aussi 161 Ko de moins. Un modèle animé en prend encore bien moins : chacun de ses sommets tient sur 4 octets par image d'animation, au lieu de 24 octets pour chaque coin de triangle. `fgl_model_demo` réserve ainsi 0,7 Mo au lieu de 9,7.

**Exactitude.** Les triangles, les lignes et les sprites ont été comparés pixel par pixel à un calcul simple et exact. Les images des exemples diffèrent de celles d'origine par quelques pixels, tous dus à une correction (voir [6.3](#63-trouvés-lors-de-la-deuxième-passe)).

**Points de vigilance.**

- `vert_data` vaut `NULL` pour un modèle lu dans un fichier. Un modèle construit par l'application le garde.
- Le dossier `src/fgl/` a sa propre licence : LGPL avec exception de liaison. Une application peut utiliser la bibliothèque sous la licence de son choix.

### 3.12 Accélérer la musique et les effets sonores

**Avant.** Pour les musiques MOD, S3M, XM et IT, SDL_mixer demandait à MikMod son mélangeur de haute qualité (`src/SDL/SDL_mixer/music_mod.c:109`). Celui-ci calcule en 64 bits et produit quatre fois plus de valeurs qu'il n'en faut, puis en fait la moyenne. Un morceau de 16 voies occupait ainsi presque tout le processeur. Le panoramique et la distance multipliaient chaque valeur par des `float` (`src/SDL/SDL_mixer/effect_position.c:754`).

**Correction.** SDL_mixer utilise le mélangeur habituel de MikMod, avec interpolation. Le panoramique et la distance se calculent avec des entiers. `modplay`, l'autre lecteur de musiques du SDK, ne charge plus chaque fichier deux fois. Depuis la troisième passe, les boucles qui mélangent les voies sont en assembleur dans MikMod, `modplay`, SML et SDL. Depuis la sixième, celles de MikMod, de SML et de SDL emploient les instructions SIMD du processeur (voir [3.19](#319-employer-les-instructions-simd)).

**Gain mesuré**, pour une seconde de son stéréo à 44,1 kHz :

| Travail | Cycles, avant | Après | Part du processeur, avant | Après | Gain |
|---|---:|---:|---:|---:|---:|
| Morceau de 4 voies | 88 065 980 | 7 577 299 | 26,2 % | 2,2 % | ×11,6 |
| Morceau de 8 voies | 165 891 270 | 10 770 236 | 49,4 % | 3,2 % | ×15,4 |
| Morceau de 16 voies | 321 378 029 | 18 851 673 | 95,6 % | 5,6 % | ×17,0 |
| `test.mod`, le morceau de `modplay_demo` | 40 735 130 | 5 465 950 | 12,1 % | 1,6 % | ×7,5 |

Le mélange de 4 voies avec panoramique est onze fois plus rapide : 131 484 cycles pour 1 024 échantillons, au lieu de 1 491 040. Et `modplay` charge `test.mod` deux fois plus vite : 2 758 554 cycles au lieu de 6 526 854.

**Exactitude.** Le son des musiques change un peu : l'écart reste sous 1 dB jusqu'à 7 kHz, et sous 4 dB au-delà. Celui du panoramique diffère d'une unité au plus sur 65 536.

**Point de vigilance.** Pour retrouver l'ancien mélangeur, il suffit de remplacer `DMODE_INTERP` par `DMODE_HQMIXER` dans `music_mod.c`. Mais il ignore toujours les boucles très courtes.

### 3.13 Accélérer les images et les textes

**Avant.** Le même défaut que dans SML revenait ailleurs : zlib, libpng et `SDL_SoftStretch()` traitaient un octet ou un pixel à la fois. `SDL_LoadBMP()` lisait octet par octet les images de 2 ou 16 couleurs. SDL_ttf, de son côté, redessinait tous ses caractères à chaque appel à `TTF_SetFontStyle()`, et à chaque affichage pour ceux qui viennent après le code 255, comme « œ » ou « € ».

**Correction.** Ces fonctions travaillent par mots ou par blocs. SDL_ttf garde tous les caractères en mémoire, et ne les oublie que si leur style change vraiment. Les images PNG transparentes sont chargées dans l'ordre que SDL sait dessiner vite.

**Gain mesuré**, en cycles :

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| PNG 128×96, sans filtre | 4 076 736 | 2 331 482 | ×1,7 |
| PNG 128×96, filtre Paeth | 6 601 870 | 3 782 717 | ×1,7 |
| PNG 128×96, filtres variés | 4 373 238 | 2 572 794 | ×1,7 |
| Dessin d'un PNG transparent 32×32, sans conversion | 157 866 | 36 585 | ×4,3 |
| Dix lignes de texte, premier affichage | 7 763 004 | 5 408 565 | ×1,4 |
| Dix lignes de texte avec `TTF_SetFontStyle()` | 22 345 995 | 171 108 | ×130,6 |
| Dix lignes de texte avec des caractères après 255 | 6 050 377 | 116 200 | ×52,1 |
| `SDL_SoftStretch()`, de 160×120 à 320×240 | 1 398 911 | 282 809 | ×4,9 |
| `SDL_SoftStretch()`, de 256×224 à 320×240 | 1 553 822 | 388 166 | ×4,0 |
| `SDL_SoftStretch()`, de 320×200 à 320×240 | 1 643 013 | 377 424 | ×4,4 |
| `SDL_LoadBMP()`, 320×240 en 16 couleurs | 6 950 339 | 689 601 | ×10,1 |
| `SDL_LoadBMP()`, 320×240 en 2 couleurs | 3 584 816 | 460 884 | ×7,8 |

La décompression de zlib seule prend 38 à 51 % de temps en moins, selon la taille des morceaux demandés.

**Exactitude.** Les octets décompressés, les images et les textes sont identiques.

**Points de vigilance.**

- Le bleu devient le premier octet des images PNG transparentes. Une application qui lit elle-même leurs pixels doit suivre les masques de `format`.
- Une police qui sert à des caractères après 255 prend 21 Ko de plus.

### 3.14 Reprendre tout le code pour la vitesse

**Avant.** Les deux premières passes avaient supprimé les plus grosses lenteurs. Beaucoup de code n'avait encore jamais été regardé sous cet angle, et ce qui l'avait été pouvait faire mieux.

**Correction.** La troisième passe a mesuré toutes les bibliothèques, fonction par fonction, puis réécrit ce qui pesait le plus. Les mêmes idées reviennent partout :

- **Ne pas attendre les valeurs.** Ce que le processeur lit en mémoire ou multiplie n'est utilisable que quatre cycles plus tard. Les boucles les plus longues sont donc écrites en assembleur et traitent plusieurs pixels, octets ou échantillons à la fois, ce que GCC 4.1.2 ne sait pas faire seul.
- **Attendre moins la mémoire vive.** Un dessin réserve les lignes de cache qu'il va recouvrir entièrement (`pref 30`), et demande la suite de l'image à l'avance (`pref 4`). Les images de 4 Ko et plus commencent au début d'une ligne de cache : sinon, les dessiner prenait 13 à 97 % de temps en plus.
- **Ne calculer qu'une fois.** Des tables remplacent ce qui était recalculé à chaque pixel, à chaque lettre ou à chaque note.
- **Mieux compiler.** GCC 4.1.2 ne connaît pas le JZ4740. De tous les processeurs qu'il connaît, le R4000 est celui qui lui ressemble le plus : neuf bibliothèques sont donc compilées avec `-mtune=r4000`, et gagnent 1 à 8 %.

**Gain mesuré**, en cycles sauf mention contraire :

| Domaine | Travail | Avant | Après | Gain |
|---|---|---:|---:|---:|
| 3D | `fgl_model_demo`, par image | 45,4 ms | 20,5 ms | −55 % |
| 3D | `fgl_cube_demo`, par image | 6,6 ms | 5,0 ms | −24 % |
| 3D | `fgl_sprite_demo`, par image | 3,2 ms | 2,9 ms | −10 % |
| SML | Décor en tuiles de 16×16, fixe | 729 869 | 428 972 | −41 % |
| SML | Le même, qui défile | 752 893 | 655 946 | −13 % |
| SML | Dix triangles de 100 pixels | 250 249 | 204 026 | −18 % |
| SDL | Décor en tuiles de 16×16, fixe | 814 513 | 480 665 | −41 % |
| SDL | Le même, qui défile | 849 148 | 714 571 | −16 % |
| SDL | 30 images transparentes 16×16 en 32 bits | 495 198 | 184 499 | −63 % |
| SDL | `SDL_DisplayFormat()`, image 320×240 en 24 bits | 5 268 925 | 503 921 | −90 % |
| SDL | Vidéo YV12 en plein écran | 2 388 459 | 623 199 | −74 % |
| Images | `IMG_Load()`, PNG 320×240 en 24 bits | 12 442 701 | 7 568 626 | −39 % |
| Images | `IMG_Load()`, PNG 320×240 en 256 couleurs | 3 397 543 | 2 195 826 | −35 % |
| Images | TGA 320×240, avec SML | 4 025 347 | 1 648 226 | −59 % |
| Textes | SDL_ttf, 20 lettres déjà vues | 38 403 | 24 949 | −35 % |
| Son | MP3 à 128 kbit/s, par trame | 791 208 | 471 410 | −40 % |
| Son | OGG, par échantillon stéréo | 958 | 477 | −50 % |
| Son | `modplay`, 4 voies, une seconde à 44,1 kHz | 4 170 471 | 2 657 983 | −36 % |
| Son | MikMod, 16 voies, une seconde à 44,1 kHz | 30 662 026 | 18 851 673 | −39 % |
| Son | Mixeur de SML, 8 sons de 8 bits à 22 050 Hz | 1 132 918 | 470 494 | −58 % |
| Bibliothèque C | `sprintf()` avec `"%d"` | 908 | 332 | −63 % |
| Bibliothèque C | `fgets()`, 4 000 octets | 158 772 | 43 133 | −73 % |
| Bibliothèque C | `qsort()`, 1 000 entiers | 551 852 | 398 887 | −28 % |
| Compression | `uncompress()`, 200 Ko | 4 010 952 | 2 616 996 | −35 % |
| Calculs | `sin()` et `sinf()` | 2 737 et 204 | 338 et 88 | −88 % et −57 % |

Le gain dépend de la taille des dessins. Avec SML, dessiner des rectangles de 10×10 ne va pas plus vite, mais ceux de 100×50 demandent 37 % de temps en moins.

Celui du tri dépend de la place du code en mémoire. Le même `qsort()` a pris 398 926 cycles (−28 %) jusqu'à la quatrième passe : elle a déplacé de 28 octets la fonction de comparaison du test par rapport au tri, et le simulateur prédit alors moins bien leurs sauts.

**Exactitude.** Les images, les sons et les textes sont les mêmes au bit près, sauf trois choses : ce que les bugs de la partie [6.4](#64-trouvés-lors-de-la-troisième-passe) faussaient, les points opaques de certaines images transparentes de 32 bits, et le dernier chiffre des fonctions mathématiques. Dans les deux derniers cas, le résultat est plus juste.

**Points de vigilance.**

- Un petit dessin répété sans cesse au même endroit est plus lent qu'après la deuxième passe (voir [3.2](#32-dessiner-par-lignes)).
- 33 fichiers de FDLIBM ont quitté `src/libm/`, car les nouvelles fonctions les remplacent. Ils restent dans l'historique Git.
- Chaque police ouverte avec SDL_ttf prend 1,5 Ko de plus. Le chargement d'un PNG demande 1 Ko de pile de plus.
- Les applications, elles, ne sont pas compilées avec `-mtune=r4000`. Cette option aide le code qui lit beaucoup la mémoire, mais elle ralentit de 6 à 8 % celui qui multiplie beaucoup : il faut mesurer avant de l'adopter.

### 3.15 Affiner l'horloge et les attentes

**Avant.** Toutes les horloges du SDK avançaient par pas de 10 ms : `clock()`, `timer_delta()`, `timer_total()`, `gettimeofday()`, `GetTickCount()` et `SDL_GetTicks()`. Or, à 60 images par seconde, une image dure 16,7 ms. Un jeu qui mesure le temps écoulé trouvait donc tantôt 10 ms, tantôt 20 : ses mouvements étaient irréguliers, même quand il tenait la cadence. Ces horloges comptaient en plus 10 ms par pas, alors qu'un pas en dure 10,01 : elles retardaient d'un millième. Quant à `SDL_Delay()`, elle pouvait rendre la main 10 ms trop tôt.

**Première correction, sans effet sur la console.** Les horloges devaient lire le compteur du processeur qui produit ces pas. La lecture du firmware a montré qu'il n'existe pas : les pas viennent de l'horloge temps réel, qui en donne un toutes les 328 périodes de son quartz de 32 768 Hz, et rien ne dit où en est le pas en cours. Le SDK cherchait ce compteur, ne le trouvait pas, et gardait le pas de 10 ms.

**Correction.** Le SDK lance lui-même un compteur dont le firmware ne se sert pas : le canal 5 du TCU, sur le quartz de 12 MHz divisé par 256, interruptions coupées. Il avance de 46 875 pas par seconde, quelle que soit la fréquence du processeur (`_ticks_get()`, dans `src/libc/time.c`). Ses 16 bits repartent de zéro toutes les 1,4 s : les pas du système disent combien de tours il a faits entre deux lectures. `usleep()`, `sleep()` et `SDL_Delay()` dorment pendant les pas entiers, puis attendent le reste en lisant cette horloge.

**Gain mesuré**, avec le petit firmware du banc, qui donne l'heure exacte :

| Mesure | Avant | Après |
|---|---:|---:|
| Plus grande variation de l'heure | 10 ms | 0,03 ms |
| Jeu à 60 images par seconde pendant 50 s : écart moyen entre le début d'une image et le moment prévu | 28,8 ms | 0,09 ms |
| Durée en trop de `SDL_Delay()` | jusqu'à 10 ms de moins | de 0,006 à 0,057 ms |
| Durée en trop de `usleep()`, qui n'existait pas | – | de 0,004 à 0,056 ms |
| Un appel à `clock()` | 103 cycles | 317 cycles |
| Un appel à `gettimeofday()` | 140 cycles | 289 cycles |
| Un appel à `SDL_GetTicks()` | 1 753 cycles | 264 cycles |

**Exactitude.** L'horloge ne revient jamais en arrière. Un pas du compteur a été placé après chacune des instructions de la fonction, près de son retour à zéro comme près d'un pas du système : 4 776 essais, aucune heure fausse. Elle reste juste après 990 s sans aucune lecture, même si les deux quartz diffèrent de 200 millionièmes. Au-delà d'un quart d'heure sans lecture, elle se fie aux pas du système.

**Points de vigilance.**

- **À confirmer sur console :** le canal 5 est libre dans les versions 1.20 et 1.22 du firmware (lu), et ses registres sont ceux du manuel. Pour vérifier, afficher plusieurs fois `clock()` : si le résultat est toujours un multiple de 1 000, l'heure avance encore par pas de 10 ms.
- Si le compteur ne démarre pas, ou s'arrête, l'heure continue avec les pas du système, sans revenir en arrière. Les attentes durent alors jusqu'à 11 ms de trop, jamais moins que demandé.
- Une application qui se sert elle-même du canal 5 du TCU fausse l'horloge.
- `time()` donne les secondes écoulées depuis l'allumage : la console n'a pas de calendrier, et le firmware emploie le compteur de son horloge temps réel pour compter les pas.
- La Gemei A330 garde le pas de 10 ms.

### 3.16 Garder les sons compressés

**Avant.** Un son restait en mémoire vive tel qu'il est joué, avec 2 octets par valeur : 172 Ko pour une seconde en stéréo à 44,1 kHz. `wav_load()` et les musiques de SDL_mixer refusaient tous les WAV compressés.

**Correction.** Le SDK lit maintenant l'IMA ADPCM, un format public et courant où chaque valeur tient sur 4 bits au lieu de 16. Avec SML, `wav_load()` garde le son compressé en mémoire, et `sound_play()` le décode par petits morceaux pendant qu'il joue. Avec SDL_mixer, une musique WAV de ce format est lue et décodée bloc par bloc depuis la carte. Le décodeur (`src/sml/adpcm.c`) est en assembleur, et l'application peut s'en servir directement avec `sml/adpcm.h`.

ffmpeg et SoX savent convertir un son. L'une de ces deux commandes suffit :

```sh
ffmpeg -i bruit.wav -c:a adpcm_ima_wav bruit_adpcm.wav
sox bruit.wav -e ima-adpcm bruit_adpcm.wav
```

**Gain mesuré :**

| Son | 16 bits | IMA ADPCM |
|---|---:|---:|
| Taille d'une seconde en mono à 22 050 Hz | 43 Ko | 11 Ko |
| Taille d'une seconde en stéréo à 44,1 kHz | 172 Ko | 44 Ko |
| Huit bruitages mono à 22 050 Hz, avec SML | 2,6 % du processeur | 3,4 % |
| Un son stéréo à 44,1 kHz, avec SML | 0,3 % | 0,8 % |
| Une musique stéréo à 44,1 kHz, avec SDL_mixer | 0,4 % | 1,0 % |

L'attente de la carte n'est pas comptée. Ce format convient surtout aux bruitages. Il peut aussi servir pour la musique quand le processeur manque : un OGG en prend 6,3 % et un MP3 5,4 %, mais leurs fichiers sont environ trois fois plus petits.

**Exactitude.** Les fichiers faits par ffmpeg et par SoX donnent exactement les mêmes valeurs que SoX. Avec un son de 16 bits qui contient ces valeurs, SML et SDL_mixer produisent le même résultat, à toutes les fréquences essayées. Un fichier coupé est joué jusqu'à la coupure.

**Points de vigilance.**

- La compression ajoute un léger bruit de fond : mieux vaut écouter le résultat avant de l'adopter.
- Le premier son ADPCM joué avec SML réserve 8 Ko jusqu'à `sound_term()`, et une musique de SDL_mixer 7 Ko.
- Le code du décodeur ajoute 2,9 Ko à toute application qui joue des sons avec SML, et 2,5 Ko avec SDL_mixer.
- Les bruitages de SDL_mixer (`Mix_LoadWAV()`) acceptaient déjà ce format, mais ils sont décodés au chargement : leur taille en mémoire ne change pas.
- L'ADPCM de Microsoft est un autre format, que `wav_load()` et les musiques de SDL_mixer refusent toujours.

### 3.17 Servir les émulateurs

Un émulateur de SNES, de Mega Drive ou de PlayStation demande à la console tout ce qu'elle a. Pour savoir ce qu'elle permet vraiment, le firmware officiel a été désassemblé et lu (versions 1.20 et 1.22), et trois cœurs d'émulateurs ont été confrontés au SDK : Snes9x 2002, qui tourne dans le simulateur, PicoDrive et PCSX4ALL, compilés avec ses en-têtes pour relever ce qui leur manque. La septième passe en a ensuite fait tourner neuf (voir [3.23](#323-bilan-console-par-console)), et la neuvième PCSX4ALL lui-même (voir [3.28](#328-essayer-la-playstation)). Aucun de ces programmes n'est dans le SDK.

#### Ce que fait le firmware

| Sujet | Fait (lu dans le firmware 1.20, identique en 1.22) | Conséquence |
|---|---|---|
| Rythme du système | Les pas viennent de l'horloge temps réel, à 99,9 par seconde. Aucun compteur du processeur ne les produit. | L'horloge fine a dû être refaite (voir [3.15](#315-affiner-lhorloge-et-les-attentes)). |
| Charge de fond | L'application tourne dans la tâche principale du firmware. Aucune tâche plus prioritaire ne se réveille : il ne reste que l'interruption des pas. | 0,35 à 2 % du processeur (estimé). Rien à gagner en arrêtant des tâches. |
| Affichage | `_lcd_set_frame()` ne recopie rien : elle fait envoyer à l'écran l'unique image, dont l'adresse est dans une variable (voir [3.30](#330-ménager-la-mémoire-vive)). Rien ne signale le début d'une image. | `DISPLAY_DIRECT` est le chemin le moins cher. On ne peut pas éviter tout déchirement de l'image. |
| Son | Deux buffers seulement. `waveout_write()` endort l'application quand ils sont pris. Neuf fréquences existent ; toute autre est jouée à 8 000 Hz, sans erreur. | Un appel par image suffit, et il cadence l'émulateur. |
| Touches | `_kbd_get_status()` donne un état que le firmware relit 20 ms après le premier appui, puis toutes les 20 ms. | Jusqu'à 20 ms de retard, évitables en lisant les broches. |
| Caches | Les deux fonctions du firmware parcourent tout le cache. Le firmware les appelle lui-même à chaque image envoyée et à chaque buffer de son. | Sans effet mesurable pour un émulateur, mais lourd pour un recompilateur, qui vide le cache après chaque bloc traduit. |
| Fréquence | La fonction du firmware accepte de 25 à 420 MHz, toujours avec la mémoire au tiers. Le menu tourne à 336 MHz, le lecteur vidéo à 360, la musique à 252. Le lanceur d'applications n'y touche pas. | Un émulateur règle lui-même sa fréquence. Si de la musique jouait à son lancement, la console est restée à 252 MHz. |
| Registre `gp` | Le firmware ne s'en sert jamais. | L'application peut y mettre l'adresse de ses petites variables. |
| TLB, la table qui traduit les adresses | Le firmware ne s'en sert pas. | L'application peut placer de la mémoire à l'adresse de son choix. |
| Instructions MXU | L'unité est en marche, et ses 16 registres sont sauvés à chaque interruption et à chaque changement de tâche. | Le SDK s'en sert (voir [3.19](#319-employer-les-instructions-simd)). |
| Mémoire | L'application est chargée à l'adresse 0x80A00000 et dispose de 6 Mo, sans aucun contrôle. Les 3,25 Mo qui la précèdent ne servent à rien. `malloc()` puise dans 16 Mo, que le firmware entame lui-même. La pile fait 64 Ko. | Voir « Mémoire » plus bas. |

#### Où passe le temps d'un émulateur

Cycles par image du cœur SNES sur quatre scènes, selon la façon de le compiler. Ces mesures ont été refaites avec le SDK de la cinquième passe. Les images et le son sont identiques avec tous les réglages :

| Réglage de l'application | Écran de sélection | Niveau en mode 7 | Démo de perspective | Musique seule |
|---|---:|---:|---:|---:|
| GCC 4.1.2, `-O2` (exemples du SDK) | 6 648 835 | 7 967 513 | 4 319 967 | 2 360 340 |
| GCC 4.1.2, `-O2 -mtune=r4000` | −2,1 % | −4,1 % | −3,4 % | −7,1 % |
| GCC 4.1.2, `-O2 -mtune=r4000 -G8` | −1,3 % | −5,3 % | −3,2 % | −9,6 % |
| GCC 4.1.2, `-O2 -mtune=r4000 -G256` | −3,7 % | −7,2 % | −6,6 % | −13,1 % |
| GCC 12, `-O2 -mtune=r4000` | −4,5 % | −13,4 % | −11,5 % | −2,7 % |
| GCC 12, `-O2 -mtune=r4000 -G256` | −5,8 % | −14,0 % | −13,8 % | −10,7 % |

- **`-G256` est le réglage à prendre** : il ajoute 1,6 à 6,5 % au gain de `-mtune=r4000` avec GCC 4.1.2, 0,7 à 8,1 % avec GCC 12, et retire 29 à 62 Ko à l'application. Le bas de cette partie dit comment l'employer. `-G8`, conseillé jusque-là, ne sert presque à rien ; `-G4096` gagne encore 1 à 2 % sur les deux premières scènes, mais perd sur la dernière.
- Le SDK lui-même ne pèse presque rien dans ce profil, sauf `memset()` : 2,5 à 3,9 % des cycles. Le cœur remet à zéro 448 blocs de 256 ou 512 octets par image, jamais en cache.
- Le cœur passe 15 % de son temps à attendre la mémoire. Pousser seulement le processeur rapporte donc presque autant que tout pousser.
- `-O3`, `-mno-check-zero-division`, `-fno-strict-aliasing` et l'optimisation à l'édition de liens ne changent rien. `-Os` ralentit de 3 à 13 %.
- À 336 MHz, le cœur seul donne 42 à 51 images par seconde sur les deux premières scènes avec les options des exemples, et 49 à 54 avec les meilleures. La SNES en demande 60 : la fréquence compte autant que le code. À 420 MHz, ces 49 à 54 images deviennent 61 à 67 (calculé).

Ce qu'ajoute la sortie de l'image et du son, sans le travail du firmware, sur la première scène (6 531 509 cycles par image pour le cœur seul) :

| Façon de montrer une image de 256×224 | Cycles par image | Part en plus |
|---|---:|---:|
| Le cœur dessine directement dans l'écran, avec `DISPLAY_DIRECT` | 710 | 0,0 % |
| `DISPLAY_DIRECT`, et une copie ligne par ligne | 307 372 | 4,7 % |
| `DISPLAY_STRETCH`, agrandie en 320×240 | 328 303 | 5,0 % |
| La même chose avec `DISPLAY_FILTER_LINEAR` | 406 765 | 6,2 % |
| Image du cœur donnée à `display_create()`, centrée | 428 540 | 6,6 % |
| Copie dans le buffer de `display_create()`, puis `display_flip()` | 663 861 | 10,2 % |

| Façon de jouer le son | Cycles par image | Part en plus |
|---|---:|---:|
| `waveout_write()` à chaque image | non mesurable | 0,0 % |
| `mtaudio` | 8 345 | 0,1 % |
| Son en flux, à l'une des neuf fréquences (voir [3.21](#321-jouer-un-son-de-nimporte-quelle-fréquence)) | environ 6 700 | 0,1 % |
| Mélangeur de SML, de 32 040 à 48 000 Hz | 38 508 | 0,6 % |

| Réglage (processeur / mémoire) | Puissance | Statut |
|---|---|---|
| 336 / 112 MHz | – | Réglage du menu de la console |
| 360 / 120 MHz | +7 % | Employé par le lecteur vidéo du constructeur |
| 396 / 132 MHz | +18 % | Accepté par la fonction du firmware |
| 420 / 140 MHz | +25 % | Maximum que cette fonction accepte |
| 432 / 108 MHz | environ +25 % (estimé) | Seul le processeur est poussé : la mémoire reste sous sa fréquence d'origine |

#### Ce que le SDK apporte

**Fréquence.** `cpu_clock_set()` donne maintenant à la mémoire ce que le firmware lui donne : le tiers de la fréquence du processeur. `cpu_clock_set_bus(432000000, 112000000)` fixe en plus une limite à la mémoire et aux bus, qui restent ici à 108 MHz. La console retrouve ses réglages quand l'application se termine, ou avec `cpu_clock_reset()` (`src/jz4740/cpu.h`).

**Vidage de cache par zone.** `cacheflush()`, de `<sys/cachectl.h>`, ignorait la zone demandée : elle appelait les deux fonctions du firmware, qui parcourent les 512 lignes de chaque cache et vident celui des données. Avec `ICACHE` seul, que PCSX4ALL emploie, elle ne réécrivait même pas les données en mémoire : le processeur pouvait exécuter l'ancien code. Elle parcourt maintenant les seules lignes de la zone, avec les instructions qu'emploie l'émulateur du constructeur. Au-delà de 64 Ko, parcourir tout le cache est plus court : elle repasse alors par les fonctions du firmware. `_flush_cache()` est le nom qu'appelle GCC pour `__builtin___clear_cache()`. `dingoo/cache.h` donne les deux fonctions dont elle se sert : `__icache_invalidate_range()`, pour du code qui vient d'être écrit, et `__dcache_writeback_range()`, qui réécrit des données en mémoire sans les retirer du cache.

| Rendre exécutable un bloc de code de 256 octets | Cycles | Puis relire 8 Ko de données |
|---|---:|---:|
| Les deux fonctions du firmware | 8 141 | 12 720 |
| `cacheflush()` sur la zone | 499 | 2 320 |

**`memset()`.** Le chemin qui réserve les lignes de cache au lieu de les lire en mémoire ne commençait qu'au-delà de 512 octets, et un bloc de 512 octets le manquait de 8 octets. Il commence maintenant à 160 octets.

| `memset()` | Avant | Après |
|---|---:|---:|
| 256 octets hors du cache | 523 cycles | 338 cycles |
| 512 octets hors du cache | 926 cycles | 432 cycles |
| 256 octets déjà en cache | 243 cycles | 258 cycles |

**Image de 256 points de large.** C'est la largeur des images de la SNES et de la Mega Drive en mode réduit. `display_flip()` les agrandit à 320 points par un chemin dédié, et `scale_256_nearest()` et `scale_256_linear()` (`sml/scale.h`) font de même pour un programme qui écrit lui-même dans l'écran, ou qui dessine avec SDL. Cinq points en sortent pour quatre lus. Le filtre mélange chaque couleur de deux points voisins dans les proportions un quart, une moitié ou trois quarts. `DISPLAY_KEEP_HEIGHT` n'étire que la largeur : les 224 lignes d'une image de SNES restent nettes, entre deux bandes noires.

| `display_flip()` d'une image de 256×224, hors envoi à l'écran | Avant | Après |
|---|---:|---:|
| `DISPLAY_STRETCH` | 692 141 cycles | 342 311 cycles |
| `DISPLAY_STRETCH` et `DISPLAY_FILTER_LINEAR` | 3 037 261 cycles | 414 409 cycles |
| `scale_256_nearest()` seule, vers 320×224 | – | 304 255 cycles |
| `scale_256_linear()` seule, vers 320×224 | – | 361 782 cycles |

Les valeurs d'avant sont celles du chemin général, tel qu'il était alors. `display_flip()` le suit encore pour une image retournée. Depuis la sixième passe, le chemin dédié sert à tous les formats, et plus seulement à RGB565. À 336 MHz, l'image filtrée prenait 9,0 ms, plus de la moitié d'une image à 60 images par seconde. Elle en prend 1,2. La septième passe a donné la même vitesse aux images des autres consoles (voir [3.22](#322-afficher-les-images-de-toutes-les-consoles)).

**Pile.** `main()` tourne sur la pile de la tâche du firmware : 64 Ko, avec des tables du système juste dessous, qu'un débordement abîme sans prévenir. Une application qui écrit `APP_STACK_SIZE(512 * 1024);` hors de toute fonction (`dingoo/entry.h`) tourne sur une pile de cette taille, prise dans la mémoire du firmware à son lancement. PCSX4ALL met 128 Ko sur la pile dans une seule de ses fonctions.

**Mémoire libre.** Le firmware n'a pas de fonction qui la donne. `malloc_largest()` renvoie la taille du plus grand bloc que `malloc()` peut fournir, et `malloc_available()` le total : elles demandent des blocs au firmware et les lui rendent aussitôt. Un émulateur s'en sert pour choisir la taille de ses grands tableaux.

**Touches.** `_kbd_read_now()` lit les broches du processeur et renvoie les mêmes bits que le firmware (`dingoo/keyboard.h`). `control_direct(true)` fait de même pour `control_poll()`, et SDL lit les broches si la variable `DINGOO_DIRECT_KEYS` est posée avant `SDL_Init()`. Dans le banc, un appui est vu 20 à 22 ms plus tôt.

**Mémoire à une adresse choisie.** `tlb_map()`, de `jz4740/tlb.h`, fait apparaître un bloc de mémoire à une adresse inférieure à 0x80000000, par pages de 4 Ko à 16 Mo, autant de fois qu'on veut. PCSX4ALL veut la mémoire de la PlayStation à une adresse fixe, suivie de ses trois copies : sans cela, chaque accès du code traduit coûte 14 instructions au lieu de 5 à 10, et les scènes 3D de l'essai prennent 7 à 10 % de temps en plus (voir [3.28](#328-essayer-la-playstation)). La table a 32 entrées de deux pages et rien ne la remplit à la demande : chaque page y reste.

**Petites variables par `gp`.** Compilée avec `-G256` au lieu de `-G0`, une application atteint ses variables de 256 octets ou moins en une instruction au lieu de deux. Le script de l'éditeur de liens les regroupe, et le code de lancement charge le registre. Le firmware lance chaque tâche avec sa propre valeur dans `gp` : `os_task_create()` y met celle de l'application, et les threads de `pthread`, de SML et de SDL passent par elle. Avec GCC 4.1.2, il faut aussi l'option `-specs=$(DINGOO_SDK)/lib/small-data.specs`, sans laquelle `-G` n'a aucun effet. Au-delà de 8 octets, l'éditeur de liens doit recevoir la même valeur, `-G 256` : sinon, il s'arrête dès que l'application est grande. `doc/small-data.txt` donne les détails et les limites.

**Sortie de `printf()`.** La console n'affiche rien de `stdout` ni de `stderr`. `freopen("journal.txt", "w", stdout)` les envoie dans un fichier. Chaque écriture dans `stderr` va alors tout de suite sur la carte, pour que le dernier message y soit même si l'application se fige. `perror()` n'est plus vide.

**Fichiers.** Un fichier ouvert en lecture seule l'est avec la lettre `f` du firmware, qui lui fait retenir la place de chaque morceau du fichier : reculer dans une image de CD ne relit plus toute la chaîne depuis le début. `fsync()` écrit sur la carte ce qui attend en mémoire, et `fileno()` donne un numéro aux fichiers de `fopen()`, pour `fstat()` et `fsync()`.

**Son.** `waveout_nearest_rate()` donne la plus proche des neuf fréquences : `SDL_OpenAudio()` et `mtaudio` s'en servent. `mtaudio` n'attend plus le pas suivant du système quand ses buffers durent moins de 20 ms.

**Bibliothèque C.** Ce que les trois cœurs réclamaient existe : `strcasecmp()` et `strncasecmp()` en vraies fonctions, `fstat()`, `fsync()`, `access()`, `fseeko()`, `ftello()`, `off_t`, `ctime_r()`, `round()`, `roundf()`, `usleep()`, `sleep()`, `<sys/ioctl.h>` et les fonctions `__sync` de GCC. `<stdbool.h>` ne définit plus `TRUE`, `FALSE` ni `bool_t`.

**GCC 12.** Une application peut être compilée avec un GCC récent et liée aux bibliothèques du SDK, qui restent celles de GCC 4.1.2 : `doc/gcc12.txt` dit quoi changer dans un Makefile. Le SDK fournit les fonctions que ce compilateur appelle de lui-même, et garde les sections où il range ses constructeurs. Le C++ marche aussi, depuis la septième passe : le même document donne ses options. La bibliothèque standard du SDK, STLport, s'arrête au C++ de 1998.

#### Conseils pour écrire un émulateur

- **Fréquence.** La régler au démarrage, avec `cpu_clock_set()` ou `cpu_clock_set_bus()`.
- **Compilation.** GCC 12, `-G256` et les options de la [3.29](#329-choisir-les-options-du-compilateur). Puis compiler de nouveau d'après ce que font les jeux (voir [3.25](#325-laisser-le-compilateur-apprendre-des-jeux)).
- **Image.** La [3.23](#323-bilan-console-par-console) donne un réglage pour chaque console. Le plus rapide reste de dessiner dans l'écran, avec `DISPLAY_DIRECT`. Si le cœur produit des numéros de couleur, avec une seule palette pour toute l'image, les donner tels quels à `display_create()` (`DISPLAY_FORMAT_CLUT8`) : les convertir ne coûte plus rien (voir [3.19](#319-employer-les-instructions-simd)). Appeler `_lcd_set_frame()` une seule fois par image : un second appel avant la fin de l'envoi fait attendre le processeur.
- **Son.** Le plus simple est le son en flux, qui donne aussi sa vitesse à l'émulateur (voir [3.21](#321-jouer-un-son-de-nimporte-quelle-fréquence)). Sans lui, ouvrir la sortie une seule fois, en 16 bits, à l'une des neuf fréquences : 8 000, 11 025, 12 000, 16 000, 22 050, 24 000, 32 000, 44 100 ou 48 000 Hz. L'ouverture prend 0,3 s et la fermeture 0,2 s : ne pas les faire dans la boucle de jeu. Après `waveout_close()`, cette fermeture n'a lieu que 6 s plus tard, depuis une interruption : une application qui tourne encore s'arrête alors 0,2 s, sauf si elle a rouvert la sortie entre-temps. `doc/dingoo_functions.txt` décrit chaque fonction du firmware. Donner à `waveout_write()` les échantillons d'une image à chaque image : elle endort l'émulateur quand il va trop vite.
- **Événements du firmware.** Appeler `_sys_judge_event()` une fois par image, comme l'émulateur du constructeur : c'est là que le firmware éteint la console, signale la batterie faible ou voit une carte arriver. Tenir X pendant 0,9 s lui fait renvoyer −2 : SDL quitte alors l'application, sauf avec `SDL_putenv("DINGOO_IGNORE_OS_EVENTS=1")`. L'extinction automatique reste armée, 11 minutes sans touche par défaut.
- **Tâches.** Les créer avec `os_task_create()`. Ne jamais autoriser une interruption que le firmware ne connaît pas : il redémarre la console.
- **Adresses.** Ne jamais donner au firmware une adresse placée par `tlb_map()`.

#### Mémoire

| Zone | Taille | Remarque |
|---|---|---|
| Code, données et variables de l'application | 6 Mo au plus, ou 9,25 (voir [3.24](#324-trouver-encore-de-la-mémoire)) | Aucun contrôle au lancement : au-delà, l'application écrase l'image de l'écran, puis la mémoire de `malloc()`. `elf2app` prévient. |
| Entre l'application et l'écran | ce qu'il reste de ces 6 Mo | `malloc()` s'en sert quand le firmware n'a plus rien à donner (voir [3.20](#320-employer-toute-la-mémoire)). |
| Avant l'application | 3,25 Mo | `malloc()` s'en sert ensuite (voir [3.24](#324-trouver-encore-de-la-mémoire)). |
| Dans les variables du firmware | 1,14 Mo | Trois zones qui ne servent pas pendant un jeu : `malloc()` les prend en dernier (voir [3.24](#324-trouver-encore-de-la-mémoire)). |
| Mémoire de `malloc()` | 16 Mo, dont 12,5 à 15 libres (estimé) | Partagée avec le firmware. Les blocs sont alignés sur 4 octets, et chaque appel parcourt la liste des blocs. |
| Pile | 64 Ko, ou la taille choisie | Voir `APP_STACK_SIZE()`. |

- **PCSX4ALL** réserve 12 Mo d'un bloc pour son cache de traduction : il faut le ramener à 3 Mo environ, ce qui a suffi à l'essai de la [3.28](#328-essayer-la-playstation), ou le prendre avec `malloc()`.
- **PicoDrive** tient pour la Mega Drive (2,5 Mo, plus le jeu) et le Mega-CD. Le 32X tient aussi, depuis que `malloc()` emploie toute la mémoire (voir [3.20](#320-employer-toute-la-mémoire)).
- **Snes9x 2002** réserve 15,9 Mo dans sa version libretro, dont 8 Mo d'images et 6 pour le jeu. Il tient de la même façon.

**Points de vigilance.**

- **Rien de tout cela n'a tourné sur une console.** La fréquence, le vidage de cache, les touches, le compteur de l'horloge et la table des adresses écrivent dans des registres du processeur d'après son manuel et d'après le firmware : voir la [partie 10](#10-ce-qui-reste-à-valider-sur-console).
- Les deux scènes de jeu sont des démonstrations qui chargent surtout l'affichage.
- Pour le compilateur, deux adresses différentes sont deux mémoires différentes. Si la même mémoire apparaît à plusieurs adresses écrites dans le programme, il peut lire l'une avant d'écrire l'autre.
- Avec `-G256`, l'éditeur de liens s'arrête si les petites variables dépassent 64 Ko, ou si celle d'une bibliothèque est hors de portée de `gp`. Il nomme la variable : il faut alors baisser la valeur, ou compiler le fichier qui s'en sert avec `-G0`. Depuis la septième passe, les en-têtes de la bibliothèque C et de SML disent où sont leurs variables. Restent celles de MikMod, de libmad, de la 3D et de `jz4740`.

### 3.18 Chasser les derniers gains

La cinquième passe a repris tout le SDK avec une règle : une modification n'est gardée que si une mesure prouve le gain, à résultat identique. Tous les « Avant » de cette partie viennent donc du SDK déjà accéléré par les quatre premières passes, essayé avec les mêmes programmes. Les pistes qui n'ont rien donné sont dans la [partie 5](#5-ce-qui-ne-sert-à-rien).

#### `malloc()` et `free()`

**Avant.** Le firmware parcourt la liste de tous ses blocs à chaque `malloc()` et à chaque `free()`. Plus une application a de blocs, plus chaque appel est long. Il ajoute aussi 24 octets à chaque bloc.

**Correction.** Les 32 premiers petits blocs d'une application viennent toujours du firmware. Ensuite, le SDK découpe lui-même ceux de 252 octets ou moins dans des pages de 1 Ko, chacune réservée à une taille (`src/libc/malloc.c`). Une page vide sert de nouveau à n'importe quelle taille.

**Gain mesuré**, en cycles :

| Prendre et rendre un bloc de 40 octets | Avant | Après | Gain |
|---|---:|---:|---:|
| Sans autre bloc | 579 | 406 | ×1,43 |
| Avec 100 autres blocs | 2 598 | 253 | ×10,3 |
| Avec 1 000 autres blocs | 20 841 | 253 | ×82,4 |
| Avec 4 000 autres blocs | 164 490 | 253 | ×650 |
| Remplacer 1 000 fois un objet parmi 200, au hasard | 4 201 940 | 335 192 | ×12,5 |

| Mémoire prise par un bloc de | 8 octets | 16 octets | 40 octets | 120 octets | 250 octets |
|---|---:|---:|---:|---:|---:|
| Avant | 51 | 51 | 78 | 133 | 293 |
| Après | 14 | 25 | 59 | 139 | 317 |

Les textes de SDL en profitent, car chaque image de texte demande plusieurs petits blocs :

| Opération de SDL_ttf | Avant | Après | Gain |
|---|---:|---:|---:|
| Dix lignes, premier affichage | 5 567 082 | 5 408 565 | −3 % |
| Dix lignes, affichages suivants | 270 444 | 177 636 | −34 % |
| Dix lignes avec `TTF_SetFontStyle()` | 267 212 | 171 108 | −36 % |
| Dix lignes avec des caractères après 255 | 223 323 | 116 200 | −48 % |
| Dix lignes d'une police avec crénage | 495 095 | 376 882 | −24 % |
| Une ligne de 20 lettres, `TTF_RenderText_Solid()` | 30 381 | 20 461 | −33 % |
| Une ligne de 20 lettres, `TTF_RenderText_Shaded()` | 36 960 | 23 761 | −36 % |
| Une ligne de 20 lettres, `TTF_RenderText_Blended()` | 46 601 | 35 702 | −23 % |

#### Images

**Images transparentes de 16 bits.** Une image en ARGB 4444 ou 1555 prend deux fois moins de mémoire qu'en 32 bits, mais SDL la dessinait point par point avec sa boucle la plus générale, et laissait voir le fond à travers ses points opaques. Elle a maintenant sa propre boucle vers l'écran :

| Dessin vers l'écran | ARGB 4444, avant | Après | ARGB 1555, avant | Après | En 32 bits, pour comparer |
|---|---:|---:|---:|---:|---:|
| 320×240, points au hasard | 8 654 599 | 1 874 560 | 7 598 995 | 1 165 685 | 1 735 532 |
| 32×32, points au hasard | 112 896 | 26 758 | 98 587 | 16 934 | 24 249 |
| Disque de 64×64 | 504 636 | 68 671 | 493 959 | 61 754 | 65 179 |
| Disque de 16×16 | 34 087 | 8 090 | 30 275 | 5 569 | 6 707 |

**Conseil.** Convertir les images PNG transparentes en ARGB 4444 avec `SDL_ConvertSurface()` divise leur mémoire par deux. Leur dessin ne prend que 5 à 21 % de temps en plus. En ARGB 1555, où un point est opaque ou invisible, il en prend 5 à 33 % de moins.

**Défilement.** Copier une surface sur elle-même vers le bas ou vers la droite se faisait octet par octet :

| Surface de 320×240 en 16 bits, déplacée de | Avant | Après | Gain |
|---|---:|---:|---:|
| 8 lignes vers le bas | 1 217 729 | 348 457 | ×3,5 |
| 8 points vers la droite | 1 227 930 | 350 832 | ×3,5 |
| 1 ligne vers le bas et 1 point vers la droite | 1 246 885 | 356 590 | ×3,5 |

Vers le haut ou vers la gauche, rien ne change : 346 395 et 348 985 cycles.

#### Sons et musiques

`Mix_LoadWAV()` d'un son de 32 Ko, avec une sortie stéréo de 16 bits à 22 050 Hz :

| Son dans le fichier | Avant | Après | Gain | Mémoire gardée, avant | Après |
|---|---:|---:|---:|---:|---:|
| 22 kHz, stéréo, 16 bits | 179 308 | 95 801 | −47 % | 32 Ko | 32 Ko |
| 44 kHz, stéréo, 16 bits | 314 413 | 216 301 | −31 % | 32 Ko | 16 Ko |
| 44 kHz, mono, 16 bits | 712 582 | 260 862 | −63 % | 64 Ko | 32 Ko |
| 11 kHz, mono, 8 bits | 2 307 674 | 1 883 663 | −18 % | 256 Ko | 256 Ko |

Une fréquence trop haute est maintenant réduite d'abord : les filtres suivants ont moins de travail. Le son est converti là où il a été chargé, et la place en trop est rendue.

| Musique WAV avec SDL_mixer, 1 000 échantillons | Avant | Après | Gain |
|---|---:|---:|---:|
| 16 bits, mono, 22 kHz | 16 393 | 5 175 | −68 % |
| 16 bits, stéréo, 44 kHz | 28 761 | 7 706 | −73 % |
| IMA ADPCM, mono | 40 340 | 28 346 | −30 % |
| IMA ADPCM, stéréo | 76 527 | 56 194 | −27 % |

| Chargement ou retour en arrière | Avant | Après | Gain |
|---|---:|---:|---:|
| IT de 20 motifs, avec MikMod | 4 630 229 | 2 687 042 | −42 % |
| XM de 60 instruments, avec MikMod | 3 284 372 | 1 759 591 | −46 % |
| `test.mod`, avec MikMod | 7 833 913 | 7 541 059 | −4 % |
| `test.mod`, avec modplay | 2 878 776 | 2 758 554 | −4 % |
| OGG, ouverture | 1 738 641 | 1 594 138 | −8 % |
| OGG, retour au début | 272 564 | 103 785 | −62 % |
| OGG, déplacement au hasard | 1 083 133 | 1 046 527 | −3 % |

- Pour le XM, le nombre de lectures passe de 12 328 à 5 427, ce qui compte plus encore sur la carte SD.
- Une musique OGG qui recommence relit 5 Ko de la carte au lieu de 14.
- modplay garde `test.mod` dans 53 068 octets au lieu de 130 660, sans compter ses sons.

#### Le reste

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| `gzgetc()`, 100 000 octets | 5 778 425 | 3 605 924 | −38 % |
| Icône de Windows de 32×32 en 256 couleurs, chargement | 221 959 | 78 288 | −65 % |
| Icône de Windows de 32×32 en 32 bits, chargement | 80 729 | 41 632 | −48 % |
| `SDL_PollEvent()`, sans événement | 8 398 | 7 036 | −16 % |
| `control_poll()` | 2 862 | 2 479 | −13 % |
| `uint32_log2()`, 1 024 appels | 37 510 | 12 388 | −67 % |

**Prix.** Une application prend 2,8 à 6,7 Ko de plus, dont 2,7 pour `malloc()` : c'est 3 % sur l'ensemble des exemples. S'y ajoutent jusqu'à 15 Ko de mémoire réservée d'avance, selon ses blocs. Ouvrir une police prend 5 000 à 6 000 cycles de plus, soit 0,02 ms. Convertir une image d'ARGB 4444 en 32 bits prend 15 % de plus, au chargement.

**Point de vigilance.** Après un petit bloc, il ne reste plus que 4 octets inutilisés, contre 16 avec le firmware. Une application qui écrit un peu trop loin sans dommage visible pourrait donc abîmer le bloc suivant.

### 3.19 Employer les instructions SIMD

La sixième passe est partie d'une question : que peut-on encore gagner en écrivant des parties du SDK en assembleur ? Comme dans la cinquième, seul ce qu'une mesure prouve a été gardé. Les « Avant » de cette partie viennent donc du SDK de la cinquième passe, essayé avec les mêmes programmes.

**En code ordinaire, presque rien.** Les boucles qui comptent sont en assembleur depuis la troisième passe. Dans les 21 exemples, les attentes qu'un meilleur ordre des instructions pourrait supprimer ne prennent que 1 à 9 % du temps passé dans le SDK. L'attente de la mémoire en prend 15 à 55 %, et l'assembleur n'y change rien.

**Avec les instructions SIMD, bien plus.** Le JZ4740 a une unité de calcul à part, le MXU. Chacun de ses registres contient deux valeurs de 16 bits ou quatre de 8 bits, qu'une seule instruction additionne ou multiplie toutes. GCC ne sait pas l'employer, et le SDK ne s'en servait nulle part.

**Correction.** `dingoo/mxu.h` donne une macro pour chacune des 58 instructions, à écrire dans un fichier `.S` ou dans un `asm` en C. SML, SDL, SDL_mixer et MikMod ont maintenant des boucles qui s'en servent partout où il faut calculer sur des points ou sur des sons. Copier ou remplir n'y gagnerait rien : ces boucles vont déjà aussi vite que la mémoire.

**Gain mesuré**, en cycles :

| `display_flip()`, selon l'image | Avant | Après | Gain |
|---|---:|---:|---:|
| Palette de 256 couleurs, 320×240 | 628 270 | 366 151 | ×1,72 |
| Palette, 256×224 agrandie (SNES, Mega Drive) | 848 249 | 326 988 | ×2,6 |
| La même, avec filtre | 3 230 811 | 387 084 | ×8,3 |
| Palette, 160×144 agrandie (Game Boy, Game Gear) | 510 911 | 248 475 | ×2,1 |
| Palette, 240×160 agrandie (GBA) | 660 808 | 539 059 | ×1,23 |
| RGBA5551, 320×240 | 745 472 | 390 017 | ×1,91 |
| RGBA5551, 256×224 agrandie | 1 241 180 | 510 438 | ×2,4 |
| RGB888, 320×240 | 1 220 533 | 512 581 | ×2,4 |
| RGBA8888, 320×240 | 1 106 118 | 572 778 | ×1,93 |
| RGB565, 512×240 réduite, avec filtre | 3 677 104 | 606 061 | ×6,1 |

Les images de 256 points de large doivent une partie de leur gain à une meilleure méthode, qui sert aussi sans ces instructions : chaque ligne est d'abord convertie, puis agrandie par la boucle écrite pour RGB565 (voir [3.17](#317-servir-les-émulateurs)). Sans elles, l'image à palette de 256×224 prend 726 078 cycles, ou 663 808 avec le filtre, et celle en RGBA5551 en prend 791 837. Les autres lignes du tableau, sauf la dernière, doivent tout leur gain aux nouvelles boucles. Les images lissées aux largeurs courantes, de 160 à 640 points, ne passent plus par elles : la septième passe et la neuvième leur en ont donné de plus rapides, en C ordinaire (voir [3.22](#322-afficher-les-images-de-toutes-les-consoles)), d'où le gain de la dernière ligne. La huitième a refait celles à palette avec ces instructions, d'où le ×8,4 du tableau (voir [3.26](#326-donner-au-sdk-les-points-de-256-couleurs-et-montrer-les-écrans-verticaux)).

Une image RGB565 sans filtre ne demande aucun calcul, et garde à peu près sa durée. Seule celle de 240×160 y gagne beaucoup : 369 935 cycles au lieu de 549 985. C'est du code ordinaire, en C, qui recopie maintenant ses points deux par deux. Un cœur d'émulateur qui sort du RGB565 n'y gagne donc rien, comme celui de l'annexe [A.9](#a9-les-mêmes-programmes-avec-les-deux-sdk) (mesuré). En 256×224 agrandie, une image à palette est même la plus rapide de toutes : 326 988 cycles, contre 342 971 en RGB565, car elle prend deux fois moins de mémoire.

| SDL : 320×240 vers le format de l'écran | Avant | Après | Gain |
|---|---:|---:|---:|
| Image de 24 bits | 810 865 | 512 282 | ×1,58 |
| Image de 32 bits | 836 319 | 571 990 | ×1,46 |
| Image de 8 bits, à palette | 542 484 | 348 495 | ×1,56 |
| Image RGB 555 | 672 243 | 375 183 | ×1,79 |
| Image BGR 555, l'ordre de la SNES et de la PlayStation | 1 365 598 | 377 195 | ×3,6 |
| Vidéo YV12 ou IYUV | 1 297 913 | 623 199 | ×2,1 |

| Transparence | Avant | Après | Gain |
|---|---:|---:|---:|
| `gfx_tex_draw_alpha()`, un quart, 320×240 | 1 167 357 | 704 016 | ×1,66 |
| `gfx_tex_draw_alpha()`, un quart, 32×32 | 15 144 | 12 748 | ×1,19 |
| Panneau translucide de 200×60 avec SDL | 169 412 | 137 345 | ×1,23 |

| Sons | Avant | Après | Gain |
|---|---:|---:|---:|
| SML, 8 voies stéréo à 48 000 Hz | 283 692 | 174 211 | ×1,63 |
| SML, 8 voies stéréo à 44 100 Hz | 580 151 | 316 901 | ×1,83 |
| SML, 8 voies mono à 22 050 Hz | 447 585 | 366 009 | ×1,22 |
| SML, 8 voies mono à 22 050 Hz, en ADPCM | 554 813 | 490 278 | ×1,13 |
| `SDL_MixAudio()`, 500 valeurs, volume maximal | 3 915 | 3 063 | ×1,28 |
| `SDL_MixAudio()`, 500 valeurs, volume de 90 sur 128 | 5 943 | 3 391 | ×1,75 |
| SDL_mixer, 4 voies, 1 024 échantillons | 73 050 | 50 833 | ×1,44 |
| MikMod, morceau de 16 voies, une seconde | 21 110 770 | 18 851 673 | ×1,12 |
| MikMod, morceau de 4 voies, une seconde | 8 126 339 | 7 577 299 | ×1,07 |

Pour SML, ces durées sont celles d'un buffer de 43 ms.

**L'ordre des lectures compte autant que les instructions.** Une partie de ce gain vient de là. Le simulateur suppose que `pref 4` charge une seule ligne à la fois : une deuxième demande faite trop tôt bloque le processeur jusqu'à la fin de la première. Les nouvelles boucles réservent donc d'abord la ligne à écrire (`pref 30`), puis demandent celles à lire, loin les unes des autres. `dingoo/mxu.h` donne cette règle.

**Si le firmware ne les permet pas.** Un programme ne peut employer ces instructions que si le firmware met l'unité en marche, et s'il garde ses registres pour chaque tâche. Les dix versions lues du firmware le font, toutes avec le même code. `mxu_usable()` le vérifie quand même une fois, au cas où une autre ferait autrement : une petite tâche change ces registres pendant que l'application tourne. Si la réponse est non, le SDK garde ses boucles ordinaires, et rien ne casse. Les images de 256 points de large et celles de 240×160 en RGB565 y gagnent encore ; les autres durent autant qu'avant, à 3 % près (mesuré). La Gemei A330 les garde toujours, tout comme un SDK compilé avec `-DNO_MXU`.

**Exactitude.** Avec ou sans ces instructions, les images et les sons sont les mêmes, au bit près. Une seule chose a changé par rapport à la cinquième passe : le filtre des images de 256 points de large (voir [3.17](#317-servir-les-émulateurs)) sert maintenant à tous les formats, alors qu'il était réservé à RGB565. Leurs couleurs lissées diffèrent donc un peu. La septième passe l'a ensuite étendu à d'autres largeurs.

**Prix.** Une application qui affiche avec SML grossit de 8 Ko, ou de 10 Ko si elle joue aussi des sons, et de 3 Ko encore si elle dessine en transparence. Une application SDL grossit de 7 à 9 Ko (voir [A.8](#a8-mémoire-occupée-par-les-exemples)). Elle reçoit les boucles de tous les formats, même si elle n'en emploie qu'un : `display_flip()` ne le découvre qu'à l'exécution. Depuis la quatorzième passe, celles qui étirent l'image ne sont plus que dans les applications qui s'en servent (voir [3.32](#332-alléger-les-applications)). Une application qui n'affiche rien ne change pas. Compiler les bibliothèques avec `-DNO_MXU` rend 7 à 11 Ko selon l'exemple (mesuré).

**Points de vigilance.**

- **À confirmer sur console.** Ce processeur a bien toutes les instructions employées par le SDK : leur manuel le dit (voir la [partie 8](#8-ce-que-dit-la-documentation-du-jz4740)), et les lecteurs vidéo du constructeur s'en servent, dans le firmware 1.20 (lu). Leurs durées, elles, viennent du manuel du processeur et du simulateur. Un programme est prêt pour tout vérifier en une minute environ (voir la [partie 10](#10-ce-qui-reste-à-valider-sur-console)).
- La vérification prend 10 ms, une seule fois : le plus souvent à la création de l'affichage ou à l'ouverture du son. Une application peut choisir ce moment en appelant elle-même `mxu_usable()`.
- Il vaut mieux que cet appel vienne de `main()`. La vérification demande une tâche plus prioritaire que celle qui la lance : faite par une tâche de priorité 5 ou moins, elle échoue, et toute l'application se passe alors de ces instructions.
- Aucune fonction ne garde les registres `xr1` à `xr15` : une application qui écrit elle-même ces instructions n'y laisse rien pendant un appel.

### 3.20 Employer toute la mémoire

La septième passe part d'une question : le SDK a-t-il tout ce qu'il faut pour les émulateurs de NES, SNES, Game Boy, Game Boy Color, GBA, Master System, Game Gear, Mega Drive, 32X, Neo Geo Pocket, Neo Geo et arcade ? Pour y répondre, un cœur d'émulateur au code source public a été compilé avec lui pour chaque console, puis lancé dans le simulateur. Cette partie et les deux suivantes décrivent les trois manques qui comptaient. La [3.23](#323-bilan-console-par-console) donne le bilan, console par console. Dans ces quatre parties, « Avant » désigne le SDK de la sixième passe.

**Avant.** Une application dispose de 6 Mo pour son code et ses variables. `malloc()` puise dans les 16 Mo qui suivent, que le firmware entame lui-même : il en reste 12,5 à 15 (estimé). Ce que l'application n'occupait pas dans ses 6 Mo ne servait à rien.

**Correction.** Quand le firmware n'a plus de mémoire à donner, `malloc()` en prend entre la fin de l'application et l'image de l'écran (`src/libc/malloc.c`). L'application n'a rien à changer. `realloc()`, `memalign()`, `malloc_largest()` et `malloc_available()` en tiennent compte. `malloc_add()` ajoute une autre zone, pour un programme qui sait que rien d'autre ne s'en sert.

**Gain mesuré** avec les émulateurs essayés :

| Application | Code et variables, en octets | Mémoire en plus pour `malloc()` |
|---|---:|---:|
| gnuboy : Game Boy et Game Boy Color | 842 556 | 5,2 Mo |
| SMS Plus GX : Master System et Game Gear | 1 135 860 | 4,9 Mo |
| Snes9x 2002 : SNES | 1 305 800 | 4,8 Mo |
| QuickNES : NES | 1 634 724 | 4,4 Mo |
| PicoDrive : Mega Drive et 32X | 2 459 048 | 3,7 Mo |
| FB Alpha 2012 : Neo Geo | 2 628 032 | 3,5 Mo |
| MAME 2000 : carte de Pac-Man seule | 3 420 716 | 2,7 Mo |
| gpSP : GBA | 5 321 468 | 0,9 Mo |
| RACE : Neo Geo Pocket | 5 797 884 | 0,5 Mo |

Les deux derniers rangent leurs grands tableaux dans leurs variables, et remplissent donc presque les 6 Mo. Les deux passes suivantes ont trouvé 4,4 Mo de plus pour chacun (voir [3.24](#324-trouver-encore-de-la-mémoire)).

- **32X.** Avec un jeu de 4 Mo, PicoDrive réserve 14,7 Mo. La console en laisse 12,5 à 15 : un tel jeu pouvait ne pas se lancer. Il tient maintenant dans les deux cas, avec 1,5 à 4 Mo de reste (calculé). Dans le simulateur, des jeux de 256 Ko, 1, 2 et 4 Mo se chargent et donnent les mêmes images.
- **SNES.** Snes9x 2002 réserve 15,9 Mo, dont 8 Mo d'images et 6 pour le jeu : plus que le firmware n'en donne. Il tient maintenant sans être modifié.

**Prix.** 1,8 Ko par application. `malloc()` et `free()` gardent leur vitesse : 394 cycles au lieu de 401 pour un premier bloc, et 253 au lieu de 262 pour les petits blocs suivants.

**Conseil.** Demander les grands tableaux à `malloc()` plutôt que de les déclarer en variables. Ce dont un jeu n'a pas besoin reste libre, et l'application ne risque pas de dépasser ses 6 Mo.

**Points de vigilance.**

- Pendant qu'une application tourne, rien dans le firmware ne se sert de cette zone. C'est lu dans dix de ses versions, et reste à confirmer sur console (essai 34 de la [partie 10](#10-ce-qui-reste-à-valider-sur-console)). Il y laisse seulement une table de 32 octets à son démarrage, que le SDK remet en place quand l'application se termine.
- Si l'image de l'écran n'est pas là où ces versions la placent, `malloc()` ne touche pas à cette zone.

### 3.21 Jouer un son de n'importe quelle fréquence

**Avant.** La console joue neuf fréquences, et toute autre à 8 000 Hz. Or les cœurs ont les leurs : 65 536 Hz pour gpSP, 32 040 pour Snes9x, 31 602 pour la Neo Geo. Le firmware n'a que deux buffers d'avance : une image un peu trop longue laisse un trou dans le son. Chaque émulateur devait donc convertir ses échantillons, attendre le bon moment et deviner quand il prend du retard.

**Correction.** `sml/mtaudio.h` offre maintenant un son en flux, fait pour un programme qui calcule le sien au fur et à mesure :

```c
mtaudio_stream_init(32768, 2, 4); /* fréquence, voies, blocs gardés d'avance */
while(running) {
	draw = mtaudio_stream_left() >= 2 || late == 3; /* en retard : ne pas dessiner, trois fois de suite au plus */
	late = draw ? 0 : late + 1;
	run_frame(draw); /* le son d'une image, et l'image elle-même si draw est vrai */
	if(draw)
		display_flip(screen);
	mtaudio_stream_write(samples, count); /* attend tant que l'émulateur est en avance */
}
```

- **`mtaudio_stream_write()`** prend le son d'une image, quel que soit le nombre d'échantillons, et le convertit si la console ne connaît pas sa fréquence. Elle attend ensuite que le son avance : c'est elle qui donne sa vitesse à l'émulateur, sans autre horloge.
- **`mtaudio_stream_left()`** donne le nombre de blocs en attente. À moins de deux, l'émulateur est en retard : il vaut mieux ne pas dessiner cette image.
- **`mtaudio_stream_rate()`** et **`mtaudio_stream_volume()`** changent la fréquence et le volume en cours de route.

**Coût mesuré**, en cycles pour le son d'une image (1/60 s) :

| Son du cœur | Joué à | Mono | Stéréo |
|---|---:|---:|---:|
| 32 000 Hz | 32 000 Hz | 1 112 | 2 345 |
| 32 768 Hz | 32 000 Hz | 10 653 | 15 139 |
| 65 536 Hz | 48 000 Hz | 16 547 | 30 204 |

Dans un émulateur entier, à l'une des neuf fréquences, tout le code du SDK qui sert au son prend 6 700 cycles par image, soit 0,12 % du processeur. S'y ajoute la copie que fait le firmware, environ 25 000 cycles (estimé).

**Régularité.** Voici 600 images jouées avec la boucle ci-dessus, dans le simulateur :

| Durée d'une image | Images dessinées | Trous dans le son |
|---|---:|---:|
| 14 ms, et 30 ms une fois sur 20 | 597 | 0 |
| 15 ms, et 45 ms une fois sur 50 | 596 | 0 |
| 17,5 ms | 531 | 0 |
| 21 ms, dont 12 pour dessiner | 379 | 0 |
| 24 ms, dont 12 pour dessiner, et 36 ms une fois sur 10 | 171 | 0 |

Au-delà, l'émulateur ralentit. À 30 ms par image, dont 16 pour dessiner, il n'atteint que 85 % de sa vitesse.

**Conseils.**

- Demander au cœur la plus basse des neuf fréquences qui convienne, et une seule voie si la console d'origine était en mono. Le firmware a presque deux fois moins de travail en mono (lu). gpSP sait aussi donner 32 768 Hz au lieu de 65 536 : il y gagne 77 500 cycles par image, soit 1,4 % du processeur (mesuré).
- Donner la vraie fréquence du cœur. gnuboy produit 32 264 Hz quand on lui en demande 32 000 : sans cette précaution, le jeu irait 0,8 % trop lentement.
- Faire un seul appel par image, avec tout son son.
- Garder quatre blocs d'avance. Le son d'une image s'entend alors cinq images plus tard au plus.

**Prix.** 2,9 Ko pour une application qui s'en sert, et rien pour les autres.

### 3.22 Afficher les images de toutes les consoles

**Avant.** Depuis la quatrième passe, une image de 256 points de large avait une boucle rapide (voir [3.17](#317-servir-les-émulateurs)). Celles des autres consoles passaient par le filtre général : lissées, elles prenaient 0,8 à 2,1 millions de cycles, soit 14 à 38 % du temps d'une image. De plus, une image agrandie remplissait toujours l'écran, même si cela la déformait.

**Correction.** `src/sml/scale.c` contient une boucle pour chaque largeur :

| Largeur de l'image | Consoles | Largeur à l'écran |
|---|---|---|
| 160 points | Game Boy, Game Boy Color, Game Gear, Neo Geo Pocket | 240 ou 320 |
| 224 points | Arcade, écran vertical | 192 |
| 240 points | GBA, NES sans ses bords, arcade | 320, ou 192 pour un écran vertical |
| 256 points | NES, SNES, Master System, Mega Drive en mode réduit, PlayStation | 320 |
| 288, 336, 352 et 448 points | Arcade | 320 |
| 304 points | Neo Geo | 320 |
| 320 points | Mega Drive, 32X, PlayStation | 320 |
| 368, 512 et 640 points | PlayStation | 320 |
| 384 points | Arcade, PlayStation | 320 |

Les écrans verticaux datent de la huitième passe (voir [3.26](#326-donner-au-sdk-les-points-de-256-couleurs-et-montrer-les-écrans-verticaux)), et les largeurs de 288, 304, 336, 352, 368, 448, 512 et 640 points de la neuvième.

`display_flip()` choisit la bonne d'elle-même. `scale_linear()`, de `sml/scale.h`, donne les mêmes à un programme qui écrit dans l'écran ou qui dessine avec SDL. Une image qui garde sa largeur est rapide aussi, quelle que soit cette largeur.

**Gain mesuré** sur `display_flip()`, en cycles, pour une image lissée en plein écran :

| Image | RGB565, avant | Après | Gain | Palette, avant | Après | Gain |
|---|---:|---:|---:|---:|---:|---:|
| 160×144 : Game Boy, Game Gear | 1 206 646 | 400 333 | ×3,0 | 1 311 379 | 344 640 | ×3,8 |
| 160×152 : Neo Geo Pocket | 1 242 139 | 393 936 | ×3,2 | 1 355 979 | 340 289 | ×4,0 |
| 240×160 : GBA | 1 336 907 | 431 740 | ×3,1 | 1 459 181 | 384 343 | ×3,8 |
| 240×224 : NES sans ses bords | 1 664 359 | 402 261 | ×4,1 | 1 862 450 | 359 370 | ×5,2 |
| 256×192 : Master System | 425 822 | 427 162 | ×1,00 | 626 849 | 360 405 | ×1,74 |
| 256×224 : SNES | 411 579 | 412 389 | ×1,00 | 663 946 | 355 727 | ×1,87 |
| 320×200 | 783 902 | 401 064 | ×1,95 | 1 052 341 | 411 844 | ×2,6 |
| 320×224 : Mega Drive, 32X | 783 978 | 391 295 | ×2,0 | 1 083 487 | 407 042 | ×2,7 |
| 384×224 : arcade | 1 831 030 | 551 472 | ×3,3 | 2 149 150 | 442 256 | ×4,9 |

Les images de 256 points avaient déjà leur boucle : en RGB565, elles gardent leur durée. Celles à palette doivent une partie de leur gain à la huitième passe (voir [3.26](#326-donner-au-sdk-les-points-de-256-couleurs-et-montrer-les-écrans-verticaux)). Sans filtre, les autres durées ne changent pas.

Le filtre est celui des images de 256 points : chaque point de l'écran mélange deux points voisins au plus, dans des proportions fixes. Les couleurs lissées diffèrent donc un peu de celles d'avant.

**Les largeurs de la neuvième passe** passaient jusque-là par le filtre général. « Avant » désigne ici le SDK de la huitième, et l'image est en RGB565 :

| Image lissée en plein écran | Avant | Après | Gain |
|---|---:|---:|---:|
| 288×224 : arcade | 1 766 613 | 420 698 | ×4,2 |
| 304×224 : Neo Geo | 1 747 064 | 482 878 | ×3,6 |
| 336×240 : arcade | 1 680 763 | 468 261 | ×3,6 |
| 352×240 : arcade | 1 709 913 | 499 697 | ×3,4 |
| 368×240 : PlayStation | 1 756 566 | 431 416 | ×4,1 |
| 448×224 : arcade | 1 907 658 | 554 464 | ×3,4 |
| 512×240 : PlayStation | 1 953 228 | 605 168 | ×3,2 |
| 640×240 : PlayStation | 2 115 449 | 684 436 | ×3,1 |
| 640×480 | 1 921 351 | 1 790 451 | ×1,07 |

Une image à palette y gagne aussi : 671 106 cycles au lieu de 2 011 260 en 288×224 (×3,0), et 761 278 au lieu de 2 017 703 en 304×224 (×2,7).

**Une image plus large que l'écran va plus vite avec le filtre que sans lui.** En 512×240, elle prend 605 168 cycles lissée, et 816 541 sinon : sans filtre, une boucle générale choisit les points un par un. Pour ces images, `DISPLAY_FILTER_LINEAR` est donc toujours le bon choix.

**Images de la PlayStation.** Sa mémoire vidéo range les couleurs sur 15 bits, le rouge dans les bits de poids faible. SML ne connaissait pas cet ordre : l'émulateur devait d'abord convertir toute l'image. `DISPLAY_FORMAT_ABGR1555` lit les points là où ils sont, les convertit avec les instructions SIMD et les lisse, une ligne après l'autre. « Avant » compte ici une conversion en C ordinaire, puis `display_flip()` :

| Image de 240 lignes, BGR 555 | Avant | Après | Gain |
|---|---:|---:|---:|
| 256 points, lissée | 1 192 519 | 685 055 | ×1,74 |
| 320 points | 1 340 463 | 395 223 | ×3,4 |
| 368 points, lissée | 2 875 262 | 736 302 | ×3,9 |
| 384 points, lissée | 1 711 220 | 879 180 | ×1,95 |
| 512 points, lissée | 3 577 382 | 958 698 | ×3,7 |
| 640 points, lissée | 4 169 891 | 987 130 | ×4,2 |

Sans les instructions SIMD, ces images prennent 758 894 à 1 389 066 cycles : c'est toujours moins qu'avant. Les vidéos de la PlayStation, en 24 bits, ont des lignes de 2 048 octets, un nombre que trois ne divise pas. Il faut donc les donner ligne par ligne à `display_lines()`, avec `DISPLAY_FORMAT_RGB888` : 904 837 cycles en 320×240.

**Taille à l'écran.** `DISPLAY_SIZE(largeur, hauteur)` agrandit l'image dans une partie de l'écran seulement. Elle garde ainsi sa forme. Le noir autour n'est dessiné qu'une fois, et non à chaque image.

| Image | Plein écran | Taille choisie | Durée |
|---|---:|---|---:|
| 160×144 | 400 333 | `DISPLAY_SIZE(240, 216)` | 333 840 |
| 160×152 | 393 936 | `DISPLAY_SIZE(240, 228)` | 349 457 |
| 240×160 | 431 740 | `DISPLAY_SIZE(320, 213)` | 381 945 |
| 288×224 | 420 698 | `DISPLAY_SIZE(288, 240)` | 351 228 |
| 304×224 : Neo Geo | 482 878 | `DISPLAY_SIZE(304, 240)` | 405 402 |

Étirer à tout l'écran une image de 288 ou de 304 points prend un cinquième de temps en plus que de lui garder sa largeur, soit 1,3 à 1,5 % du processeur.

**Par paquets de lignes.** Avec `DISPLAY_LINES`, l'émulateur ne garde plus l'image entière. Il donne quelques lignes à `display_lines()` dès qu'il les a dessinées :

```c
screen = display_create(320, 224, 0, DISPLAY_FORMAT_RGB565 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR | DISPLAY_LINES, NULL, NULL);
...
for(y = 0; y < 224; y++) {
	draw_line(y, &lines[(y % 8) * 320]);
	if(y % 8 == 7)
		display_lines(screen, y - 7, 8, lines);
}
display_flip(screen);
```

Ces lignes sont encore en cache, alors qu'une image entière doit aller en mémoire puis en revenir. L'émulateur y gagne aussi la mémoire de l'image, 45 à 150 Ko.

| Avec de vrais émulateurs, cycles par image | Image entière | Par 4 lignes | Par 8 lignes |
|---|---:|---:|---:|
| Mega Drive, quatre jeux (PicoDrive) | environ 396 000 | 121 745 à 219 176 | 135 460 à 245 696 |
| Game Boy Color (gnuboy) | 345 621 | – | 286 692 |

Ces durées datent de la septième passe, où les cœurs donnaient des images RGB565. La Mega Drive y gagne 2,7 à 4,9 % du processeur, et le 32X en profitera de même (déduit). Le GBA et la Master System n'y gagnent aucun temps, seulement de la mémoire.

**Couleurs changées en cours d'image.** Beaucoup de jeux changent la palette pendant que l'écran s'affiche. `display_palette_update()` prévient `display_lines()` : les lignes suivantes prennent les nouvelles couleurs.

**Exactitude.** Chaque image a été comparée à un modèle simple et lent : 576 images à une taille choisie, entières puis par paquets, 110 images de la PlayStation et de l'arcade, 800 agrandissements ou réductions par `scale.h`, et une image pour chacune des 714 largeurs que ses fonctions acceptent. Il n'y a aucune différence.

**Prix.** Une application qui affiche avec SML prend 10,0 à 10,6 Ko de plus, puis encore 17,5 Ko avec la huitième passe et 15 avec la neuvième : `display_flip()` doit connaître toutes les largeurs et tous les formats. Depuis la quatorzième, une application qui n'étire pas ses images ne prend plus ces boucles (voir [3.32](#332-alléger-les-applications)). Parmi toutes ces boucles, 12 Ko ne servent que si le firmware refuse les instructions SIMD (voir la [partie 9](#9-pistes-restantes)). En échange, une image lissée de cette façon ne demande plus les 14 Ko de tables du filtre général.

**Points de vigilance.**

- L'écran n'a qu'une image en mémoire, que le firmware met 5 à 10 ms à envoyer. Un émulateur qui attend le moment de l'image suivante doit le faire après `display_flip()`, avant de dessiner les premières lignes. Avec la boucle de la [3.21](#321-jouer-un-son-de-nimporte-quelle-fréquence), c'est le cas.
- Un programme qui écrit lui-même dans l'écran doit effacer le noir autour de l'image, puisqu'il n'est plus redessiné.

### 3.23 Bilan, console par console

**Méthode.** Neuf cœurs, au code source public, ont été compilés avec GCC 12 et ce SDK, sans toucher à leur code de calcul, puis lancés dans le simulateur. Ils ont joué à 21 jeux amateurs et à trois démonstrations. Quatre petits programmes ont été écrits pour le reste : Neo Geo, 32X, carte de Pac-Man et processeur de la SNES occupé sans arrêt. Faute de jeu amateur de Game Gear, deux jeux de Master System ont été lancés dans son mode.

La huitième passe a recompilé ces cœurs d'après leurs jeux (voir [3.25](#325-laisser-le-compilateur-apprendre-des-jeux)). Ceux de NES, Game Boy, Master System et Mega Drive donnent en plus leurs points de 8 bits au SDK (voir [3.26](#326-donner-au-sdk-les-points-de-256-couleurs-et-montrer-les-écrans-verticaux)). La onzième a refait tout cela avec les options de la [3.29](#329-choisir-les-options-du-compilateur).

Les 15 170 images et leurs sons sont ceux des mêmes cœurs sur PC. Pour le 32X, dont le recompilateur est propre au processeur, la comparaison se fait avec le même cœur sous Linux pour MIPS. L'[annexe D](#annexe-d-sources) donne les sources. Rien de tout cela n'est dans le dépôt.

**Résultat**, à 336 MHz et 60 images par seconde :

| Console | Cœur | Processeur occupé, septième passe | Huitième passe | Onzième passe | En temps réel, dans le simulateur |
|---|---|---:|---:|---:|---|
| NES | QuickNES | 25 à 27 % | 15 à 16 % | 15 à 16 % | pleine vitesse, toutes les images dessinées |
| Game Boy, Game Boy Color | gnuboy | 28 à 69 % | 19 à 63 % | 18 à 55 % | pleine vitesse, toutes les images dessinées |
| Arcade : carte de Pac-Man | MAME 2000 | 30 % | 24 % | 24 % | pleine vitesse, toutes les images dessinées |
| Master System, Game Gear | SMS Plus GX | 41 à 46 % | 29 à 33 % | 28 à 32 % | pleine vitesse, toutes les images dessinées |
| Neo Geo Pocket, Neo Geo Pocket Color | RACE | 53 à 56 % | 48 à 52 % | 44 à 47 % | pleine vitesse, toutes les images dessinées |
| GBA | gpSP | 44 à 68 % | 40 à 60 % | 41 à 59 % | pleine vitesse, toutes les images dessinées |
| Mega Drive | PicoDrive | 68 à 102 % | 55 à 88 % | 54 à 85 % | pleine vitesse, toutes les images dessinées ; avant, 171 sur 179 dans le jeu le plus lourd |
| SNES | Snes9x 2002 | 45 à 130 % | 45 à 130 % | 43 à 129 % | pleine vitesse ; 87 à 102 images dessinées sur 119 dans les scènes lourdes |
| 32X, ses deux processeurs occupés sans arrêt | PicoDrive | 167 % | 163 % | 162 % | 38 images par seconde |
| Neo Geo, écran chargé de sprites | FB Alpha 2012 | 178 % | 166 % | 168 % | 35 images par seconde |

- « Processeur occupé » compte le cœur, une image lissée et le son, copie du firmware comprise (estimée). Pour la Mega Drive et le 32X, l'image est donnée par paquets de lignes. Pour Pac-Man, dont l'écran est vertical, elle est tournée et n'est pas lissée ; debout et lissée, le total serait de 26 %. C'est une moyenne : une image isolée peut durer davantage, ce que rattrape l'avance du son.
- « Pleine vitesse » veut dire sans aucun trou dans le son. Lors de la onzième passe, la scène la plus lourde de chaque console a été relancée ainsi, et toutes celles de la Mega Drive et de la SNES. La boucle est celle de la [3.21](#321-jouer-un-son-de-nimporte-quelle-fréquence), ou le saut d'images du cœur pour la SNES.
- Sans dessiner ses images, le 32X atteint 60 images par seconde. La Neo Geo plafonne à 51 : son émulation seule prend 6,7 millions de cycles, pour un budget de 5,6.

**Ce n'est plus le SDK qui limite les trois derniers.** L'image et le son n'y prennent que 8 % du processeur. Le tableau suivant donne la part des autres fonctions du SDK dans le temps du cœur, en cours de jeu, sur 20 à 30 images de chaque scène. Il date de la septième passe :

| Cœur | Part du SDK | Ce que le cœur lui demande |
|---|---:|---|
| PicoDrive, 32X compris | 0 à 0,2 % | |
| gnuboy, QuickNES | 0 à 1,0 % | |
| gpSP | 0,1 à 2,4 % | Comparer les registres pour trouver les boucles d'attente (`memcmp()`) |
| Snes9x 2002 | 2,6 à 6,9 % | Effacer ses images de travail (`memset()`) |
| RACE, SMS Plus GX | 4,3 à 6,0 % | Calculs à virgule |
| FB Alpha 2012 | 8,2 % | Calculs à virgule |
| MAME 2000 | 29 % | Recopier tout le décor avant de dessiner les sprites (`memcpy()`) |

`memset()` et `memcpy()` vont ici à la vitesse de la mémoire. Le gain est donc dans les cœurs : remplacer les calculs à virgule par des entiers, et ne recopier du décor que ce que les sprites couvraient (déduit). Pour les trois consoles trop lentes, il reste deux autres leviers :

- **la fréquence.** À 420 MHz, avec `cpu_clock_set()`, tout va 25 % plus vite, mais le processeur n'est prévu que pour 360 (voir la [partie 8](#8-ce-que-dit-la-documentation-du-jz4740)). Toutes images dessinées, les scènes lourdes de la SNES passeraient de 46 et 53 images par seconde à 58 et 66, le 32X de 38 à 47 et la Neo Geo de 35 à 44 (calculé) ;
- **le cœur.** Pour la Neo Geo, il faudrait un cœur dont le processeur 68000 est écrit en assembleur MIPS ou recompilé (déduit). Celui de FB Alpha est en C.

La PlayStation, essayée lors de la neuvième passe, a sa propre partie (voir [3.28](#328-essayer-la-playstation)).

**Réglages conseillés** pour `display_create()`, avec `DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR` sauf pour une image tournée. Un cœur qui dessine avec une palette (NES, Game Boy, Master System, Game Gear, Mega Drive et beaucoup de cartes d'arcade) y gagne à donner ses points de 8 bits, avec `DISPLAY_FORMAT_CLUT8` :

| Console | Image | Réglage |
|---|---|---|
| Game Boy, Game Boy Color, Game Gear | 160×144 | `DISPLAY_SIZE(240, 216)`, ou plein écran |
| Neo Geo Pocket, Neo Geo Pocket Color | 160×152 | `DISPLAY_SIZE(240, 228)` |
| GBA | 240×160 | `DISPLAY_SIZE(320, 213)` |
| NES, SNES, Master System | 240 ou 256 points de large | plein écran |
| Mega Drive, 32X | 320×224 | plein écran, `DISPLAY_LINES` et des paquets de 4 à 8 lignes |
| Neo Geo | 304×224 | plein écran, ou `DISPLAY_SIZE(304, 240)` |
| Arcade | 288×224 | plein écran, ou `DISPLAY_SIZE(288, 240)` |
| Arcade | 336, 352, 384 ou 448 points de large | plein écran |
| Arcade, écran vertical montré debout | 224×288 | `DISPLAY_SIZE(192, 240)` |
| Arcade, écran vertical montré tourné, entier | 224×288 | `DISPLAY_ROTATE` et `DISPLAY_SIZE(288, 224)`, sans filtre |
| PlayStation | 256 à 640 points de large | plein écran et `DISPLAY_FORMAT_ABGR1555`, avec un écart de 1 024 points entre deux lignes, celui de sa mémoire vidéo |
| PlayStation, vidéo en 24 bits | 320 ou 640 points de large | `DISPLAY_FORMAT_RGB888` et `DISPLAY_LINES`, une ligne à la fois |

**Mémoire.** La console laisse 12,5 à 15 Mo à `malloc()` (estimé), ce que l'application n'occupe pas dans ses 6 Mo (voir [3.20](#320-employer-toute-la-mémoire)), les 3,25 Mo qui la précèdent, et 1,14 Mo du firmware (voir [3.24](#324-trouver-encore-de-la-mémoire)) :

| Cœur, compilé sans profil | Code et variables | Réservé par `malloc()`, au plus |
|---|---:|---:|
| gnuboy | 0,8 Mo | 0,1 à 0,4 Mo |
| SMS Plus GX | 1,1 Mo | 1,4 à 1,7 Mo |
| Snes9x 2002 | 1,2 Mo | 15,9 Mo |
| QuickNES | 1,6 Mo | 0,5 à 1,0 Mo |
| PicoDrive, Mega Drive | 2,3 Mo | 1,9 à 8,0 Mo |
| PicoDrive, 32X | 2,3 Mo | 11,2 à 14,7 Mo |
| FB Alpha 2012, Neo Geo | 2,5 Mo | 10,0 Mo, avec un petit programme |
| MAME 2000, carte de Pac-Man seule | 3,3 Mo | 1,2 Mo |
| gpSP | 5,1 Mo | 9,7 à 10,7 Mo |
| RACE | 5,5 Mo | 0,1 Mo |

- **MAME 2000 entier tient depuis la huitième passe** dans une application de 9,25 Mo (voir [3.24](#324-trouver-encore-de-la-mémoire)). Avant, il fallait le répartir en quatre, chacune avec une partie des jeux.
- **FB Alpha garde tout le jeu en mémoire**, et beaucoup de jeux de Neo Geo dépassent à eux seuls ce que la console a. Il faudrait lire leurs images sur la carte au fur et à mesure.

**Ce qui manquait pour compiler ces cœurs**, et que le SDK a maintenant :

- `fscanf()`, `vfscanf()`, `scanf()` et `vscanf()` ;
- `mmap()`, `munmap()`, `mremap()`, `mprotect()` et `msync()` (`sys/mman.h`) : la mémoire vient de `malloc()`, et un fichier est lu d'un coup ;
- `<wchar.h>`, tous les types de fichiers de `<dirent.h>` et de `<sys/stat.h>` ;
- la section `.jit`, où gpSP range le code qu'il traduit ;
- des en-têtes qui permettent `-G256` partout, et le C++ avec GCC 12 (voir [6.8](#68-trouvés-lors-de-la-septième-passe)).

**Points de vigilance.**

- **Ce sont des durées de simulateur.** Aucun de ces émulateurs n'a tourné sur une console (essai 37 de la [partie 10](#10-ce-qui-reste-à-valider-sur-console)).
- Les jeux du commerce sont souvent plus lourds que ces jeux amateurs. Pour la SNES, les cartouches à processeur Super FX ou SA-1 seront trop lentes (estimé).
- De FB Alpha, seule la partie Neo Geo a été essayée.
- Les licences de PicoDrive, Snes9x 2002, FB Alpha et MAME 2000 interdisent tout usage commercial. Les cinq autres cœurs sont sous licence GPL 2 (lu). Le SDK, lui, n'en contient rien.
- `<zlib.h>` et `<png.h>` sont dans leurs propres dossiers : un cœur qui les demande sous ce nom se compile avec `-I$(DINGOO_SDK)/include/zlib` ou `-I$(DINGOO_SDK)/include/png`. Et `sound_init()` est aussi le nom d'une fonction de RACE : il faut renommer la sienne pour employer en plus le mélangeur de SML.
- Quelques réglages comptent : `gpsp_sound_rate` à 32 768 Hz pour gpSP, `snes9x2002_frameskip` en automatique, `-DNO_UNALIGNED_MEM` pour FB Alpha. MAME 2000 et FB Alpha ont été compilés avec `-G0`, et gpSP avec `-G8`.

### 3.24 Trouver encore de la mémoire

La huitième passe repose la question de la septième : que peut-on encore donner aux émulateurs ? Pour y répondre, le SDK a été comparé à d'autres : le SDK officiel, la chaîne de compilation et le noyau d'OpenDingux, les programmes du constructeur du processeur, et dix versions du firmware. Cette partie et les trois suivantes disent ce qui en est sorti. « Avant » y désigne le SDK de la septième passe.

**Ce que fait le firmware.** Ses variables finissent entre 0x806B7D50 et 0x806BBEA0, selon la version. Il n'emploie rien entre cette adresse et 0x80A00000, où il charge les applications : 3,25 Mo n'ont jamais servi à personne. Son chargeur copie une application à l'adresse écrite dans le fichier `.app`, sans la contrôler. C'est lu dans dix versions : 1.01, 1.02, 1.03, 1.1, 1.20, 1.22, TD-1, TD-2, TD-3 et une 1.2 brésilienne.

**Correction.** Cette mémoire sert de deux façons :

1. **`malloc()` en prend** quand le firmware n'a plus rien à donner et que la zone qui suit l'application est pleine (`src/libc/malloc.c`). L'application n'a rien à changer.
2. **Une application peut y commencer.** Liée avec `lib/dingoo-large.xn` au lieu de `lib/dingoo.xn`, elle est chargée en 0x806C0000 et dispose de 9,25 Mo pour son code et ses variables, au lieu de 6. `elf2app` lit cette adresse dans le programme, et prévient si l'application est trop grosse.

**Gain mesuré** par l'application `libc_memoire`, qui demande des blocs de 1 Mo jusqu'à ce qu'il n'y en ait plus :

| D'où viennent les blocs | Avant | Après | Après, avec `dingoo-large.xn` |
|---|---:|---:|---:|
| Mémoire du firmware | 14 | 14 | 14 |
| Après l'application | 5 | 5 | 9 |
| Avant l'application | – | 3 | – |
| **Total** | **19** | **22** | **23** |

Tous les émulateurs essayés y gagnent ces 3,25 Mo, puis 1,14 Mo avec la neuvième passe (voir plus bas). Ils comptent surtout pour les deux plus gros. En plus de ce que donne le firmware, il reste 4,2 Mo à gpSP au lieu de 0,9, et 3,7 Mo à RACE au lieu de 0,5 (calculé).

**MAME 2000 entier tient maintenant dans une seule application**, alors qu'il en fallait quatre. Tout ce qui est propre à chaque jeu (pilotes, image, son) est compilé pour prendre peu de place (`-Os`), comme les menus et trois processeurs rares (ADSP-2100, TMS32010 et R3000). Les autres processeurs et les fonctions communes le sont pour la vitesse (`-O2`). Il occupe 9 682 640 octets, sur 9 699 328 permis. La carte de Pac-Man y demande 1 020 998 cycles par image, au lieu de 1 011 181 dans une application faite pour elle seule (+1,0 %). Ses 600 images et leurs sons sont ceux du PC. Les autres jeux n'ont pas été lancés.

**Dans les variables du firmware.** La neuvième passe a cherché ce que le firmware garde pour lui sans s'en servir pendant un jeu. Trois zones conviennent, dans les dix versions lues :

| Ce que le firmware y met | Taille |
|---|---:|
| La lecture d'un livre à voix haute | 656 Ko |
| L'écho du lecteur de musique | 320 Ko |
| Les images du lecteur de vidéos | 192 Ko |

`malloc()` les prend en dernier, quand il ne reste rien ailleurs, et seulement à trois conditions : l'image de l'écran est à sa place habituelle, deux instructions du firmware donnent bien l'adresse de la zone, et tout y est encore à zéro, donc rien ne s'en est servi depuis l'allumage. Quand l'application se termine, il les remet à zéro. `libc_memoire` y trouve trois blocs de plus, de 640, 310 et 185 Ko, et `essai_memoire.app` dispose de 25 568 Ko au lieu de 24 421.

**Prix.** Environ 300 octets de code, puis 1 Ko avec la neuvième passe. `malloc()` et `free()` gardent leur vitesse, à 3 % près. Reconnaître les trois zones prend 6,6 ms, une seule fois, quand le reste de la mémoire est épuisé ou au premier appel à `malloc_available()`.

**Points de vigilance.**

- **Rien de cela n'a tourné sur une console.** Deux programmes sont prêts pour le vérifier, `essai_memoire.app` et `essai_grande.app` (voir la [partie 10](#10-ce-qui-reste-à-valider-sur-console)).
- `malloc()` ne touche à cette zone que si la pile du firmware et l'image de l'écran sont là où ces dix versions les placent. Avec une version inconnue, l'application perd ce gain, sans autre effet.
- Les deux façons ne s'ajoutent pas : une application chargée plus bas n'a plus rien devant elle. Elle profite tout de même des trois zones du firmware.
- Une zone qui a servi depuis l'allumage n'est plus à zéro. `malloc()` la laisse alors de côté jusqu'au prochain démarrage de la console (exécuté).

### 3.25 Laisser le compilateur apprendre des jeux

**Avant.** Un émulateur passe son temps dans quelques chemins d'un très gros programme, que le compilateur ne peut pas deviner. GCC sait les compter pendant que le programme tourne, puis le recompiler d'après ces comptes, qu'on appelle un profil : le chemin courant est mis en ligne droite, ses valeurs restent dans les registres, et le reste est rangé à part. Mais il compte pour cela sur Linux, où le programme écrit un fichier à côté de chaque source.

**Correction.** Le SDK s'en passe :

- `src/libc/gcov.c`, dans la bibliothèque C, recueille les comptes et les écrit dans un seul fichier, `GCOV00.DAT`, quand l'application se termine ;
- `tools/gcda` en tire, sur le PC, les fichiers que GCC attend.

`doc/gcc12.txt` donne la marche à suivre, en quatre étapes. Les sources ne changent pas.

**Gain mesuré**, en cycles par image du cœur, sans l'affichage ni le son. Tous sont compilés avec GCC 12, `-O2` et `-mtune=r4000`. Chacun a appris sur un ou deux jeux, et a été mesuré aussi sur d'autres. L'[annexe A.10](#a10-cœurs-compilés-daprès-leurs-jeux) donne le détail :

| Cœur | Jeux appris | Autres jeux |
|---|---:|---:|
| SMS Plus GX : Master System et Game Gear | −15 à −17 % | −17 à −18 % |
| gpSP : GBA | −11 à −12 % | −11 à −13 % |
| gnuboy : Game Boy et Game Boy Color | −5 à −9 % | −1 à −12 % |
| RACE : Neo Geo Pocket | −10 % | −7 % |
| QuickNES : NES | −1 à −2 % | −2 % |
| FB Alpha 2012 : Neo Geo | −5 % | – |
| Snes9x 2002 : SNES | −4 à +2 % | 0 à +7 % |
| MAME 2000 : carte de Pac-Man | −5 % | – |
| PicoDrive : Mega Drive | +1 % | 0 % |
| PicoDrive : 32X | – | −3 % |

La onzième passe a trouvé de meilleures options de compilation, qui s'ajoutent à cet apprentissage : le gain moyen passe de 6 à 12 % (voir [3.29](#329-choisir-les-options-du-compilateur)). `doc/gcc12.txt` donne les deux.

Les jeux jamais appris y gagnent presque autant que les autres. La Mega Drive n'y gagne rien. Avec ces options-ci, deux démos de SNES perdent 2 et 7 % : l'une attend dans une boucle vide, moins bien rangée qu'avant, et l'autre passe par du code jamais appris, que GCC a dupliqué. Les options de la 3.29 corrigent ces deux pertes.

MAME 2000 grossit tant avec ses compteurs qu'il ne tient plus dans 6 Mo. Il faut lier cette version-là avec `lib/dingoo-large.xn` (voir [3.24](#324-trouver-encore-de-la-mémoire)).

**Prix.** Les fichiers `.app` grossissent de 7 à 22 %. La version qui compte est plus lente et 1,4 à 2,4 fois plus grosse, mais elle ne sert qu'à apprendre. Une application compilée sans ces options ne grossit pas.

**Contrôles.**

- Les fichiers que donne `gcda` sont identiques, octet pour octet, à ceux que GCC écrit lui-même sous Linux, après un puis deux lancements, avec GCC 12, 13 et 14 (test `profil`). GCC 16.2 les accepte aussi : cinq cœurs ont été compilés ainsi lors de la dixième passe.
- Avec le profil et l'ancien réglage du chargement en avance, 30 scènes des neuf cœurs, soit 15 170 images et leurs sons, sont identiques à celles du PC. Avec le profil seul, 21 scènes ont été contrôlées, soit 9 770 images : elles le sont aussi. Celles du 32X ont été comparées au même cœur sous Linux pour MIPS. La [3.29](#329-choisir-les-options-du-compilateur) donne les contrôles des nouvelles options.

**Ce qui limite ensuite ces cœurs.** Le simulateur a été relancé avec des caches qui ne coûtent rien, pour voir ce que chacun perd à attendre la mémoire :

| Cœur, avec son profil et les options de la 3.29 | Attente du code | Attente des données |
|---|---:|---:|
| QuickNES | 2 à 3 % | 29 à 33 % |
| gpSP | 5 à 13 % | 8 à 18 % |
| FB Alpha 2012 | 1 % au plus | 11 % |
| Snes9x 2002 | 0 à 2 % | 7 à 15 % |
| PicoDrive | 1 à 4 % | 6 à 12 % |
| SMS Plus GX | 2 à 3 % | 5 à 10 % |
| gnuboy, RACE | 0 à 4 % | 1 à 5 % |

La vitesse réelle de la mémoire compte donc beaucoup, et le simulateur ne fait que la supposer. C'est ce que mesure `essai_memoire.app`.

**Points de vigilance.**

- Un jeu qui emprunte des chemins jamais appris ne perd presque rien avec `-fprofile-partial-training`. Sans cette option, une scène de SNES a pris 10,6 % de temps en plus.
- Il faut recommencer l'apprentissage quand les sources changent.

### 3.26 Donner au SDK les points de 256 couleurs, et montrer les écrans verticaux

**Avant.** Beaucoup de consoles dessinent avec une palette : un point n'y est qu'un numéro de couleur, sur 8 bits. Presque tous les cœurs remplacent ces numéros par des couleurs RGB565, un point après l'autre, avant de donner l'image. Dans celui de NES, c'est la moitié du travail. Le SDK sait le faire bien plus vite, avec les instructions SIMD, mais il ne lissait l'image qu'ensuite : elle coûtait plus cher que la même en RGB565.

Les jeux d'arcade à l'écran vertical, eux, passaient par le filtre général, trois fois plus lent que les boucles de la [3.22](#322-afficher-les-images-de-toutes-les-consoles).

**Correction.**

1. **Le lissage part de la palette** (`src/sml/scale_mxu.S`). Des tables gardent la moitié, le quart et les trois quarts de chaque couleur. Un point de l'écran n'est plus que la somme de deux valeurs lues, et deux lignes se font à la fois.
2. **Une image verticale se montre debout**, réduite à 192×240 points, avec une boucle pour chaque largeur : `DISPLAY_SIZE(192, 240)`.
3. **Une image tournée** (`DISPLAY_ROTATE`) emploie aussi les instructions SIMD.

**Gain mesuré** sur `display_flip()`, en cycles :

| Image de 256 couleurs, lissée | Avant | Après | Gain |
|---|---:|---:|---:|
| 160×144 en plein écran : Game Boy, Game Gear | 521 512 | 344 640 | ×1,51 |
| La même, sur 240×216 | 428 036 | 280 438 | ×1,53 |
| 240×160 sur 320×213 : arcade | 532 627 | 333 886 | ×1,60 |
| 240×224 : NES sans ses bords | 608 175 | 359 370 | ×1,69 |
| 256×192 : Master System | 643 318 | 360 405 | ×1,78 |
| 256×224 : Mega Drive en mode réduit | 659 034 | 355 727 | ×1,85 |
| 320×224 : Mega Drive | 408 656 | 407 042 | ×1,00 |
| 384×224 : arcade | 887 830 | 442 256 | ×2,0 |
| Par 8 lignes, 160×144 sur 240×216 | 436 284 | 278 766 | ×1,57 |
| Par 8 lignes, 240×224 | 618 669 | 327 123 | ×1,89 |
| Par 8 lignes, 256×192 | 652 684 | 360 679 | ×1,81 |
| Par 8 lignes, 320×224 | 356 469 | 352 703 | ×1,01 |

| Écran vertical | RGB565, avant | Après | Gain | Palette, avant | Après | Gain |
|---|---:|---:|---:|---:|---:|---:|
| 224×288 debout, sur 192×240 | 1 309 917 | 469 468 | ×2,8 | 1 578 647 | 381 034 | ×4,1 |
| 240×320 debout, sur 192×240 | 1 436 933 | 572 450 | ×2,5 | 1 754 753 | 454 749 | ×3,9 |
| 224×288 tournée | 628 449 | 372 586 | ×1,69 | 558 072 | 331 782 | ×1,68 |

« Par 8 lignes » désigne l'envoi par paquets avec `display_lines()`. Les images RGB565 lissées y gagnent aussi un peu, 1 à 8 % : les lignes moyennes se calculent plus vite.

**Dans un émulateur.** Le cœur garde ses points de 8 bits, et donne au SDK sa palette en RGB565 :

```c
static uint16_t colors[256]; /* la palette de la console */
screen = display_create(320, 224, 0, DISPLAY_FORMAT_CLUT8 | DISPLAY_STRETCH | DISPLAY_FILTER_LINEAR | DISPLAY_LINES, NULL, colors);
...
display_lines(screen, y, 8, lines); /* huit lignes que le cœur vient de dessiner */
...
display_lines(screen, y, count, lines); /* une couleur va changer : donner d'abord les lignes déjà dessinées */
colors[number] = color;
display_palette_update(screen);
```

Quatre cœurs ont été essayés ainsi, avec les seize scènes de la [3.23](#323-bilan-console-par-console) qui les emploient, 600 images chacune :

| Console | Cœur | Cycles par image en moins | Part du processeur |
|---|---|---:|---:|
| Game Boy, Game Boy Color | gnuboy | 202 759 à 317 723 | 3,6 à 5,7 % |
| NES | QuickNES | 578 005 à 578 861 | 10,3 % |
| Master System, Game Gear | SMS Plus GX | 516 043 à 718 579 | 9,2 à 12,8 % |
| Mega Drive | PicoDrive | 931 074 à 980 840 | 16,6 à 17,5 % |
| La même, par rapport à l'envoi par lignes en RGB565 | PicoDrive | 716 775 à 770 370 | 12,8 à 13,7 % |

Pour la NES et la Mega Drive, le gain vient surtout du cœur, qui ne convertit plus rien. Pour la Game Boy, il vient de l'affichage, qui reçoit des lignes encore en cache et n'a plus à les relire en mémoire.

Il suffit de peu de changements. PicoDrive n'en demande aucun : son interface donne déjà ces points. SMS Plus GX, QuickNES et gnuboy demandent moins de dix lignes chacun, en deux à quatre endroits d'un seul fichier. S'y ajoutent 70 lignes, communes aux quatre, qui rangent les lignes par paquets et appellent le SDK.

**Exactitude.** L'image de l'écran est la même que lorsque le cœur fait les couleurs, à un niveau de rouge, de vert ou de bleu près : la moitié de chaque couleur est arrondie à part. Pour la NES et la Mega Drive, dont l'image n'emploie pas ces moitiés, les 4 800 images sont identiques. `bench/` compare aussi 96 images de 8 bits lissées et 48 images tournées à un modèle simple et lent, points d'à côté compris : il n'y a aucune différence.

**Un essai de plus : vider le cache au hasard.** Ces boucles réservent des lignes de cache pour ne pas les lire en mémoire (`pref 30`). Si une interruption prend une de ces lignes au mauvais moment, la réserver de nouveau efface des points déjà écrits. Le simulateur ne le montrait jamais, puisque rien n'y interrompt un test. Il sait maintenant vider le cache à un moment quelconque (`mipsim -z`). Cet essai a trouvé la faute dans les premières versions de ces boucles, corrigées depuis. Les 208 programmes du banc ont ensuite été relancés ainsi : le reste du SDK n'en a aucune.

**Prix.** Une application qui affiche avec SML grossit de 17,5 Ko : `display_flip()` ne découvre qu'à l'exécution la taille et le format de l'image, et doit donc connaître toutes ces boucles. Une application SDL, ou qui n'affiche rien, ne change pas. Depuis la quatorzième passe, une application qui n'étire pas ses images non plus (voir [3.32](#332-alléger-les-applications)). Une image de 8 bits lissée demande 1,5 à 4,5 Ko pour ses tables, une seule fois pour toute l'application.

**Points de vigilance.**

- Des bits d'un point peuvent servir à autre chose qu'à la couleur, comme une priorité : 3 pour SMS Plus GX, 2 pour PicoDrive. La palette répète alors ses couleurs pour chacune de leurs valeurs.
- Une couleur changée en cours d'image coûte 750 cycles, ou 1 200 à 1 900 si l'image est lissée, et 60 à 130 de plus par couleur. Les jeux essayés le font 1,6 fois par image au plus.

**Avec les options de la 3.29.** Ces cœurs ont aussi été compilés d'après leurs jeux, avec les options de la [3.29](#329-choisir-les-options-du-compilateur). Leurs images n'ont pas changé, et le cœur prend 14 à 24 % de temps en moins pour la Game Boy, 7 à 10 % pour la Master System, 6 à 8 % pour la NES et 3 à 4 % pour la Mega Drive. Sauf pour la Mega Drive, c'est moins que pour les cœurs qui convertissent eux-mêmes leurs couleurs, car cette boucle profitait beaucoup de ces options. Le tableau de la [3.23](#323-bilan-console-par-console) donne ce que l'on obtient avec les deux.

### 3.27 Ce que font les autres SDK

| Source | Ce qu'elle fait | Ce que cela change pour nous |
|---|---|---|
| SDK officiel (S2DSDK) | Il compile avec `-O` et `-G 0`, et charge ses jeux en 0x80A00000. | Rien. Le nôtre compile avec `-O2`, permet `-G256` et sait charger plus bas. |
| Émulateurs d'époque, dans l'archive d'un firmware brésilien | Ils sont chargés en 0x80A00000, eux aussi. Ceux de GBA, de NES et de SNES se donnent leur propre pile, à la fin de cette zone, et emploient les instructions SIMD. Un seul de la série change la fréquence du processeur. | Ces instructions et une pile privée ont donc servi sur de vraies consoles (déduit). Voir [3.17](#317-servir-les-émulateurs) et [3.19](#319-employer-les-instructions-simd). |
| [Chaîne de compilation d'OpenDingux](https://github.com/mthuurne/opendingux-buildroot) | GCC 4.7.2, réglé pour un autre processeur MIPS (74K), sans correctif pour celui de l'A320. | Son réglage est 2 % plus lent que `-mtune=r4000` sur trois cœurs. Rien à reprendre. |
| Mémoire d'OpenDingux | Elle est compressée quand elle manque (zram). | Propre à Linux, où le noyau et les applications se partagent les 32 Mo. Ici, une application en a déjà au moins 23 (estimé). |
| Programmes et manuels du constructeur (Ingenic) | Ils décrivent les modes du cache et les réglages de la mémoire vive. | Des pistes, que seule une console peut trancher (voir la [partie 9](#9-pistes-restantes)). |

DingKit, cité sur les forums, reste introuvable.

### 3.28 Essayer la PlayStation

La PlayStation manquait aux essais de la septième passe. La neuvième a compilé PCSX4ALL, un émulateur déjà porté sur des consoles proches de celle-ci, et l'a lancé dans le simulateur. Il traduit le code du jeu en instructions du processeur pendant que le jeu tourne (recompilateur).

**Méthode.** L'émulateur a été compilé avec GCC 12 et ce SDK, avec deux changements : il réserve 3 Mo au lieu de 12 pour le code traduit, et une fonction, `mmssdd()`, ne lit plus de nombre de 32 bits à une adresse quelconque, ce que ce processeur refuse. Aucun fichier de Sony n'a servi : l'émulateur remplace lui-même le programme interne de la console (BIOS). Deux petits programmes de PlayStation ont été écrits pour l'occasion. Le premier montre 256 dalles texturées, 40 objets éclairés, des ombres transparentes et du texte, à 30 images par seconde et dans trois largeurs. Le second montre deux décors qui défilent et 160 sprites de 32×32, à 60 images par seconde.

**Résultat.** Les 800 images, 200 par scène, et leurs sons sont ceux du même émulateur sous Linux pour MIPS. À 336 MHz, la vitesse est celle du calcul, avec l'image et le son :

| Scène | Cycles par image, cœur seul | Sans `tlb_map()` | Images par seconde, sur 60 (calculé) |
|---|---:|---:|---:|
| 3D, 256 points de large | 8 353 100 | 9 152 109 | 39 |
| 3D, 320 points de large | 8 995 171 | 9 795 502 | 37 |
| 3D, 512 points de large | 10 944 377 | 11 757 372 | 29 |
| 2D, 320 points de large | 14 681 543 | 15 226 910 | 22 |

- **C'est l'émulateur qui prend ce temps, pas le SDK.** L'image et le son ne font que 2 à 4 % du total. Dans la scène 2D, dessiner les décors et les sprites en prend 64 %.
- **`tlb_map()` sert vraiment** (voir [3.17](#317-servir-les-émulateurs)). Sans elle, les trois scènes 3D prennent 7 à 10 % de temps en plus. L'écart de la scène 2D ne prouve rien : la seule place du code en mémoire en change autant la durée (mesuré).
- **La mémoire suffit.** L'émulateur emploie 15,7 Mo, dont 4,7 pour lui et ses variables, sur 23 à 25 disponibles (estimé).
- **Les sauvegardes marchent.** Une partie enregistrée puis reprise donne les mêmes images, dans les trois scènes essayées. Écrire le fichier prend 1,3 s et le relire 0,24 s, sans compter la carte.
- **Les disques aussi**, sous forme de fichiers `.cue` et `.bin`, ou compressés (`.cbn`).
- **Apprendre des jeux ne lui sert à rien.** Compilé d'après son profil (voir [3.25](#325-laisser-le-compilateur-apprendre-des-jeux)), il va de 1,3 % plus vite à 2,4 % plus lentement. Les options de la [3.29](#329-choisir-les-options-du-compilateur), sans apprentissage, lui font gagner 1 à 2 % de temps sur ces quatre scènes (onzième passe), avec les mêmes images et les mêmes sons.

**Ce que cet essai a apporté au SDK.** Le format de couleurs de la PlayStation et ses largeurs (voir [3.22](#322-afficher-les-images-de-toutes-les-consoles)), `dup()`, et la correction d'`elf2app` (voir [6.10](#610-trouvés-lors-de-la-neuvième-passe)).

**Points de vigilance.**

- Aucun vrai jeu n'a été essayé, et rien n'a tourné sur une console. Un jeu du commerce peut demander plus que ces quatre scènes.
- À 420 MHz, avec `cpu_clock_set()`, ces scènes passeraient à 28 à 48 images par seconde (calculé). La pleine vitesse demande donc de sauter des images, ce que l'émulateur sait faire (lu).
- PCSX4ALL est sous licence GPL 2 ou plus (lu). Le SDK n'en contient rien.

### 3.29 Choisir les options du compilateur

**Avant.** `doc/gcc12.txt` conseillait `-O2 -mtune=r4000 -G256`, puis l'apprentissage de la [3.25](#325-laisser-le-compilateur-apprendre-des-jeux). GCC 12 a pourtant plusieurs centaines d'options et de réglages, dont peu avaient été essayés sur un émulateur.

**Méthode.** Plus de 200 réglages ont été essayés, un par un puis ensemble, sur cinq à neuf cœurs. Chaque version a joué aux mêmes jeux, dont au moins la moitié n'avaient pas servi à l'apprentissage. Les caches brouillent ces mesures : lier les mêmes fichiers dans un autre ordre change la durée d'une scène de 1,7 % en moyenne, et de 17 % au pire. Les gains de chaque cœur sont donc des moyennes de trois ordres tirés au hasard, et de six pour gpSP, le cœur le plus sensible. L'effet de chaque réglage, lui, vient d'un seul ordre : il est donné aussi sans le temps passé à attendre la mémoire, qui est le seul à en dépendre.

**Réglage retenu.** `doc/gcc12.txt` le donne et l'explique :

```
-O2 -mtune=xlr -mbranch-likely -frename-registers -fsched-pressure --param max-inline-insns-auto=60
-fprefetch-loop-arrays --param l1-cache-line-size=32 --param l1-cache-size=16
--param prefetch-latency=300 --param simultaneous-prefetches=8
```

Tant que le compilateur n'apprend pas des jeux, il faut y ajouter `-finline-functions -funroll-loops -ftree-vectorize -fvect-cost-model=dynamic`. L'apprentissage met de lui-même les trois premières en marche. Il demande à la place `--param hot-bb-count-fraction=100000 --param tracer-min-branch-probability=80`.

**Gain mesuré**, en cycles par image du cœur, face à `-O2 -mtune=r4000`. C'est la moyenne des jeux essayés, que l'[annexe A.10](#a10-cœurs-compilés-daprès-leurs-jeux) détaille :

| Cœur | Options seules | Apprentissage seul | Les deux |
|---|---:|---:|---:|
| gnuboy : Game Boy et Game Boy Color | −12 % | −7 % | −23 % |
| RACE : Neo Geo Pocket | −7 % | −9 % | −19 % |
| SMS Plus GX : Master System et Game Gear | −18 % | −17 % | −19 % |
| QuickNES : NES | −16 % | −2 % | −16 % |
| gpSP : GBA | −11 % | −12 % | −14 % |
| MAME 2000 : carte de Pac-Man | −2 % | −5 % | −7 % |
| FB Alpha 2012 : Neo Geo | −4 % | −5 % | −6 % |
| PicoDrive : 32X | −2 % | −3 % | −3 % |
| PicoDrive : Mega Drive | −1 % | +1 % | −2 % |
| Snes9x 2002 : SNES | −3 % | +1 % | −1 % |
| **Moyenne des neuf cœurs** | **−8 %** | **−6 %** | **−12 %** |

Les options seules font donc un peu mieux que l'apprentissage seul, et ne demandent qu'une compilation. Pour la SNES et la Mega Drive, elles suffisent presque : l'apprentissage n'y ajoute rien de net.

**Ce que fait chaque réglage.** La dernière colonne donne le temps que l'on perd en l'enlevant du mélange, apprentissage compris. C'est la moyenne de cinq cœurs (Game Boy, NES, Master System, Neo Geo Pocket et SNES) sur 13 scènes, dont dix jamais apprises. Entre parenthèses, la même perte sans l'attente de la mémoire :

| Réglage | Ce qu'il fait | Perte sans lui |
|---|---|---:|
| `--param max-inline-insns-auto=60` | GCC recopie une petite fonction là où elle est appelée. Ce réglage quadruple la taille permise : les fonctions qui lisent et écrivent la mémoire de la console émulée étaient juste trop grosses. | +5,5 % (+4,1 %) |
| `-fprefetch-loop-arrays` et ses quatre réglages | Les boucles demandent la mémoire d'avance, comme le fait déjà `memcpy()`. | +3,7 % (−0,3 %) |
| `--param hot-bb-count-fraction=100000` | GCC ne soigne que le code assez souvent exécuté pendant l'apprentissage. Ce réglage abaisse dix fois le seuil. | +0,9 % (+0,5 %) |
| `-mtune=xlr` au lieu de `r4000` | Il décide de l'ordre des instructions. GCC ne connaît pas le processeur de la console : c'est avec ce modèle que le code attend le moins ses propres résultats. | +0,5 % (+0,8 %) |
| `--param tracer-min-branch-probability=80` | GCC duplique le chemin qu'il croit le plus courant. Ce réglage l'en empêche quand il ne fait que le deviner, faute de l'avoir appris. | +0,5 % (+0,4 %) |
| `-frename-registers` | Il répartit mieux les valeurs entre les registres, et supprime des attentes. | +0,4 % (+0,5 %) |
| `-fsched-pressure` | Il évite de déplacer une instruction quand cela obligerait à ranger un registre en mémoire. | +0,4 % (+0,3 %) |
| `-mbranch-likely` | Il rend une sorte de branchement que le modèle `xlr` évite, et que la console exécute bien. | +0,3 % (+0,3 %) |

Les deux premiers font donc presque tout le gain, le second surtout pour la NES, qui perdrait 15 % sans lui. Les autres n'apportent que 0,3 à 0,9 % chacun, mais tous dans le même sens, avec ou sans l'attente de la mémoire.

**Ce que les mesures ont appris.**

- **L'ancien réglage du chargement en avance dépendait du hasard.** Il supposait une mémoire qui répond en 40 cycles, comme celle du simulateur, et les boucles demandaient leurs données trop tard. Selon la place des tableaux en mémoire, le cœur de NES gagnait 10 % ou perdait 4 %. En demandant la mémoire bien plus tôt (`prefetch-latency=300`), il gagne 11 à 14 % aux huit places essayées.
- **Tout déclarer « souvent exécuté » est un piège.** Sans limite de seuil, la Master System perdait 9 à 13 % : GCC recopiait une fonction du démarrage, puis ne savait plus si deux tableaux se recouvraient, et la boucle qui convertit les couleurs ne traitait plus deux points à la fois.
- **Le hasard du rangement pèse autant qu'une option.** Avec les mêmes options, une scène de GBA et une de SNES ont pris 17 % de temps en plus dans un ordre des fichiers que dans un autre. Dans la première, le code se gênait lui-même dans le cache d'instructions. Dans la seconde, des variables très utilisées tombaient au même endroit du cache de données, et se chassaient l'une l'autre.
- **Un jeu que le compilateur n'a jamais vu gagne autant que les autres.** Sur six cœurs, chaque jeu a aussi été mesuré après un apprentissage sur tous les autres, sauf lui. Le gain moyen y est de 15 %, comme avec les deux jeux habituels, dont il faisait parfois partie. Pour un jeu jamais appris, apprendre sur plus de jeux n'aide nettement que le cœur de GBA (−6 %).
- **Après ces options, `-flto` ne sert plus.** Compiler tous les fichiers d'un coup change la durée de +0,2 % en moyenne.

**Prix.** Les fichiers `.app` grossissent de 10 à 35 % avec les options seules, et de 11 à 36 % avec l'apprentissage.

**Contrôles.**

- Avec chacun des deux réglages, 30 scènes des neuf cœurs, soit 15 170 images et leurs sons, sont identiques à celles du PC. Celles du 32X ont été comparées au même cœur sous Linux pour MIPS.
- Le banc compile un très petit émulateur avec ces options, sans puis avec apprentissage (`cpp_profil_rapide` et `cpp_profil_appris`). Il donne le même résultat, et son écran se dessine 2,4 à 2,6 fois plus vite.

**Points de vigilance.**

- **Ces réglages ont été choisis au simulateur**, qui suppose une mémoire répondant en 40 cycles. Avec 25, 60 ou 90 cycles, le gain moyen de cinq cœurs reste entre 13 et 15 %, apprentissage compris : il ne dépend donc guère de cette hypothèse. Le chargement en avance, lui, demande que la console exécute l'instruction `pref` comme le dit le manuel.
- Une différence de 2 % sur un seul jeu ne prouve rien, pour les raisons données plus haut. Il faut comparer plusieurs jeux, et lier les fichiers dans plusieurs ordres.
- **Chaque cœur garde ses préférences.** Sans `--param tracer-min-branch-probability=80`, FB Alpha gagne encore 1,5 %, et gpSP perd 2,1 %. Les derniers pour cent se cherchent donc cœur par cœur.
- Les réglages valent pour GCC 12. Une autre version a d'autres valeurs par défaut, et n'a pas été essayée avec eux.

### 3.30 Ménager la mémoire vive

La douzième passe a lu les firmwares plus à fond : la version 1.22, décompilée en entier, la 1.20-pof, une version modifiée de la 1.20, et le programme de démarrage que contient l'outil de réparation de la console. « Avant » désigne ici le SDK au début de cette passe.

**Ce que dit le programme de démarrage.** C'est lui qui règle la mémoire vive quand la console s'allume (lu) :

| Réglage | Valeur | Durée pour le processeur |
|---|---|---:|
| Fréquence | 112 MHz, pour 336 au processeur | – |
| Largeur | 32 bits | – |
| Bancs | quatre, de 8 Mo chacun | – |
| Ouvrir une page de 2 Ko | 3 cycles de la mémoire | 9 cycles |
| En fermer une autre avant | 3 cycles de plus | 18 cycles en tout |

Chaque banc ne garde ouverte que la dernière page employée. Lire ou écrire une ligne de cache prend donc plus de temps quand l'accès précédent, dans le même banc, visait une autre page. Voici ce que contiennent ces bancs :

| Banc | Début | Contenu |
|---|---|---|
| 0 | 0x80000000 | le firmware |
| 1 | 0x80800000 | l'application |
| 2 | 0x81000000 | l'image de l'écran, puis le début de la mémoire de `malloc()` |
| 3 | 0x81800000 | la fin de la mémoire de `malloc()` |

L'image que dessine une application vient de `malloc()` : elle est presque toujours dans le même banc que celle de l'écran. Or, pendant une copie, chaque ligne réservée dans le cache en chasse une autre, déjà écrite, qui doit partir en mémoire. La copie allait donc sans cesse d'une page à l'autre : une ligne lue ici, une ligne écrite là.

**Correction.** Les lignes partent maintenant par paquets :

- `memcpy()` et `memmove()`, à partir de 8 Ko, réservent huit lignes d'un coup avant d'en copier huit : celles que cela chasse partent ensemble (`src/libc/mips32_string.S`) ;
- `display_flip()` copie en un seul appel une image de 320 points dont les lignes se suivent ;
- les boucles de `src/sml/scale.c` réservent d'avance toute la ligne de l'écran, quand l'image garde sa largeur et compte au moins 8 192 points.

`gfx_tex_draw()` et SDL passent par `memcpy()` pour une image entière : ils en profitent aussi.

**Gain mesuré** par l'application `sml_bancs`, avec l'option `-b` du simulateur, qui compte ces changements de page :

| Opération, dans un même banc | Avant | Après | Écart |
|---|---:|---:|---:|
| `memcpy()` de 16 Ko | 39 257 | 32 035 | −18 % |
| `memcpy()` de 64 Ko | 212 063 | 157 194 | −26 % |
| `memcpy()` de 144 Ko | 500 106 | 366 109 | −27 % |
| `gfx_tex_draw()`, décor de 320×240 | 523 172 | 383 485 | −27 % |
| `SDL_BlitSurface()`, image de 320×240 | 523 503 | 383 950 | −27 % |
| `display_flip()`, 320×240, RGB565 | 561 754 | 417 255 | −26 % |
| `display_flip()`, 320×224, RGB565 | 542 430 | 404 138 | −25 % |
| `display_flip()`, 320×224, RGB565, lissée | 556 784 | 459 981 | −17 % |
| `display_flip()`, 256×224, RGB565, lissée | 511 115 | 509 660 | −0,4 % |
| `display_flip()`, 320×224, palette, lissée | 463 697 | 465 726 | 0,0 % |

- D'un banc à l'autre, rien ne change : 346 750 cycles au lieu de 346 746 pour 144 Ko.
- Avec le prix fixe qu'emploient toutes les autres mesures de ce document, `display_flip()` varie de −0,6 à +1,6 %, et une copie de 8 Ko ou moins perd 13 cycles au plus.
- Avec de vrais cœurs, l'affichage de la Mega Drive y gagne 1,45 % du processeur. Celui de la SNES, de la Master System et de la Neo Geo Pocket ne change pas : leurs images n'ont pas 320 points de large, ou viennent d'une palette.

**L'image de l'écran peut changer de place.** Le firmware garde son adresse dans une seule variable, relue à chaque envoi. C'est vrai dans les dix versions lues et dans la 1.20-pof, et le code de `lcd_get_frame()` dit où est cette variable. Rien n'oblige donc cette image à rester dans le banc de `malloc()`. Les 384 Ko réservés à la sortie télé, par exemple, sont dans celui du firmware. Voici ce que cela donnerait en plus :

| `display_flip()` | À sa place | Dans le banc du firmware | Écart |
|---|---:|---:|---:|
| 320×240, RGB565 | 417 255 | 398 107 | −5 % |
| 320×240, `DISPLAY_FORMAT_ABGR1555` | 561 620 | 421 452 | −25 % |
| 256×224, RGB565, étirée | 492 795 | 391 748 | −21 % |
| 256×224, RGB565, lissée | 509 660 | 444 983 | −13 % |
| 240×160, RGB565, lissée | 514 927 | 473 694 | −8 % |
| 256×224, palette, lissée | 431 858 | 411 635 | −5 % |
| 160×144, palette, lissée | 394 036 | 383 393 | −3 % |

Avec les deux changements, les vrais cœurs gagneraient 2,4 % du processeur pour la Mega Drive, 1,1 % pour la SNES, 0,85 % pour la Master System et 0,4 % pour la Neo Geo Pocket. **Le SDK ne le fait pas encore**, car il faut écrire dans une variable du firmware, puis la remettre en quittant. `essai_memoire.app` l'essaie d'abord sur la console, pendant deux secondes (voir la [partie 10](#10-ce-qui-reste-à-valider-sur-console)).

**Ce que ces firmwares apprennent d'autre :**

| Sujet | Fait (lu) | Ce que cela change pour nous |
|---|---|---|
| Version 1.20-pof, de novembre 2009 | Six fichiers sur 1 224 diffèrent de la 1.20 : des textes, deux animations et des réglages par défaut. Aucune instruction ne change. | Rien : ce qui vaut pour la 1.20 vaut pour elle. |
| Version 1.22 | 26 fonctions sont nouvelles ou différentes depuis la 1.20 : chargement des modules, contrôle de la console, mémoire flash, menus. L'écran, le son, les horloges, les tâches, la mémoire, les touches et la carte SD n'ont pas changé. | Rien : les deux se comportent de la même façon pour une application. |
| Neo Geo du constructeur | Cet émulateur ne garde en mémoire qu'une partie du jeu, par blocs de 64 Ko. Il lit les autres sur la carte pendant la partie, quand ils servent. | Cette façon de faire a donc déjà servi sur de vraies consoles (voir la [partie 9](#9-pistes-restantes)). |
| Mise en veille de la mémoire vive | Le programme de démarrage la laisse arrêtée. | C'est bien le firmware seul qui la met en marche (voir la [partie 9](#9-pistes-restantes)). |

**Exactitude.** 200 copies et 200 déplacements de 7 à 41 Ko, à toutes les adresses, donnent le bon résultat, y compris quand le cache est vidé à des moments quelconques (`string_all` et `string_cache`). 128 grandes images qui gardent leur largeur ne changent rien autour d'elles (`scale`). Les 17 images de `sml_bancs` sont les mêmes aux deux places de l'écran.

**Prix.** Environ 350 octets de code dans chaque application, et 640 si elle affiche avec SML.

**Points de vigilance.**

- **Rien de cela n'a tourné sur une console.** Le prix d'un changement de page est calculé d'après les réglages du programme de démarrage, et une console jamais réparée en a peut-être un autre. `essai_memoire.app` affiche les réglages réels, et mesure ce prix pour de vrai.
- Changer de page ne coûte que pour ce qui passe par la mémoire vive. Le calcul d'un émulateur, dont les données restent surtout dans le cache, n'y gagne rien.
- Une copie dont la source commence moins de 256 octets après la destination garde l'ancienne façon de faire. Réserver huit lignes d'avance effacerait la suite de la source.
- Si le son vide le cache au milieu d'un paquet, les lignes réservées partent en mémoire encore vides, puis reçoivent leurs points. Cela ne peut se voir que si l'image d'avant est encore en route vers l'écran : au pire 320 points noirs, une seule fois, au lieu de 16 avant (déduit).
- Si la console ignorait `pref 4`, une grande copie prendrait 6 à 15 % de temps en moins qu'avant, d'après ces réglages. Mais elle en prendrait 8 à 20 % de plus si changer de page ne coûtait rien.

### 3.31 Chercher où partent les derniers cycles

La treizième passe a compté, instruction par instruction, les cycles que le processeur passe à attendre. « Avant » désigne ici le SDK au début de cette passe.

**Dans les émulateurs.** Ce processeur exécute au mieux une instruction par cycle. Voici ce qu'il en est pour le calcul des dix cœurs, compilés avec les réglages de la [3.29](#329-choisir-les-options-du-compilateur). L'affichage et le son, confiés au SDK, ne sont pas comptés :

| Cœur | Cycles par instruction | Attente d'une valeur lue en cache | Attente de la mémoire | Sauts mal prévus | Attente du code | Multiplications | Fonctions du SDK |
|---|---:|---:|---:|---:|---:|---:|---:|
| FB Alpha : Neo Geo | 1,48 | 12 % | 15 % | 5 % | 1 % | 0 % | 9 % |
| gnuboy : Game Boy | 1,61 | 25 % | 7 % | 5 % | 1 % | 0 % | 1 % |
| gpSP : GBA | 1,46 | 13 % | 8 % | 4 % | 3 % | 3 % | 11 % |
| MAME 2000 : arcade | 1,94 | 12 % | 29 % | 4 % | 4 % | 0 % | 31 % |
| PCSX4ALL : PlayStation | 1,54 | 10 % | 19 % | 2 % | 2 % | 3 % | 3 % |
| PicoDrive : Mega Drive et 32X | 1,62 | 24 % | 7 % | 5 % | 2 % | 1 % | 1 % |
| QuickNES : NES | 1,73 | 4 % | 33 % | 2 % | 3 % | 0 % | 3 % |
| RACE : Neo Geo Pocket | 1,36 | 15 % | 6 % | 5 % | 0 % | 0 % | 6 % |
| SMS Plus GX : Master System et Game Gear | 1,47 | 12 % | 10 % | 3 % | 6 % | 2 % | 7 % |
| Snes9x 2002 : SNES | 1,66 | 19 % | 13 % | 7 % | 0 % | 0 % | 16 % |

- Les deux premières attentes ont des causes différentes. Une valeur lue dans le cache n'est prête que trois cycles plus tard : si l'instruction suivante s'en sert, elle attend. Une valeur absente du cache coûte bien plus, car il faut aller la chercher en mémoire vive.
- Les fonctions du SDK prennent 9 % du temps au plus, sauf dans trois cœurs. `memcpy()` prend 30 % de MAME 2000, qui recopie toute son image, et `memset()` 13 % de Snes9x : toutes deux attendent la mémoire plus des deux tiers du temps. `memcmp()` prend 10 % de gpSP, mais seulement au chargement du jeu, pour trouver comment il sauvegarde.
- **Il n'y a donc plus rien de gros à reprendre dans le SDK.** Le reste du temps est dans les cœurs. Leurs options de compilation comptent plus que tout le reste (voir [3.29](#329-choisir-les-options-du-compilateur)).

**Dans le SDK.** Les 105 applications mesurées du banc prennent 28,7 milliards de cycles. Les boucles qui comptent, décodage OGG et MP3, son, 3D, mélanges, prennent 1,2 à 1,7 cycle par instruction. L'attente de la mémoire en fait 29 %, celle des valeurs lues en cache 6 %, les multiplications 4 %, les sauts 3 % et l'attente du code 2 %.

**Ce qui a été accéléré ou allégé :**

| Mesure | Avant | Après | Écart |
|---|---:|---:|---:|
| Du début d'un fichier OGG au premier son | 7,29 millions de cycles (21,7 ms) | 6,06 (18,0 ms) | −17 % |
| Mémoire réservée pour un OGG | 128 299 octets | 117 196 | −8,7 % |
| Musique WAV à volume réduit, buffer de 32 768 octets | 406 477 cycles | 357 595 | −12 % |
| La même, 16 384 octets | 207 821 | 184 671 | −11 % |
| La même, 8 192 octets | 105 396 | 98 209 | −7 % |

- **Musique WAV à volume réduit.** SDL_mixer lisait d'un coup tout le buffer demandé, puis le mélangeait. Il procède maintenant par morceaux de 4 Ko, qui restent dans le cache et ne prennent presque plus de pile (`src/SDL/SDL_mixer/wavestream.c`). Rien ne change à plein volume, ni pour un buffer de 4 Ko ou moins.
- **OGG.** Tremor retournait deux fois de suite les bits de chaque code, ce qui revenait à ne rien faire, et cherchait des codes plus longs que ceux du livre (`src/tremor/sharedbook.c`). Seul le premier décodage d'un fichier en profite.

**Les piles.** Celle de chaque tâche a été mesurée, puis comparée au pire cas calculé d'après le code :

| Tâche | Pile réservée | Utilisée au plus |
|---|---:|---:|
| Son de SDL, avec SDL_mixer | 64 Ko | 4,5 Ko, au lieu de 12,2 Ko avant cette passe |
| Son de SML | 4 Ko | 1,2 Ko |
| Thread de `pthread.h` | 16 Ko | 0,1 Ko, plus ce que prend sa fonction |
| Décodage OGG, dans la fonction `main()` | 64 Ko | 2,3 Ko |

Deux fonctions du firmware en demandent bien plus, 22 Ko, quand la batterie est faible : `waveout_open()` et `_sys_judge_event()`. La première avait donc de quoi écraser la mémoire de l'application (voir [6.13](#613-trouvés-lors-de-la-treizième-passe)). N'appeler la seconde que depuis `main()`.

**Le code trop touffu.** La complexité cyclomatique compte les chemins possibles dans une fonction. Sur tout le SDK, trois fonctions écrites pour lui se détachaient et ont été découpées, sans changer leur vitesse (de −1,5 à +0,8 %) :

| Fonction | Avant | Après, pour la plus complexe des nouvelles |
|---|---:|---:|
| `display_flip()` | 83 | 27 |
| `display_create()` | 66 | 35 |
| `wav_load()` | 33 | 15 |

Les autres valeurs élevées viennent de grands `switch`, comme `asm_disassemble()` (104) ou `sscanf()` (77), simples à lire, et des boucles choisies d'avance pour chaque cas, qui font justement la vitesse.

### 3.32 Alléger les applications

La quatorzième passe a pesé, symbole par symbole, tout ce que le SDK met dans une application : code, tables et variables. « Avant » désigne ici le SDK au début de cette passe, et « Après » le SDK d'aujourd'hui, avec les 5,5 Ko de l'écran d'erreur ajouté depuis (voir [3.33](#333-montrer-les-erreurs)).

**Ce que toutes les applications gagnent.** Il suffit de recompiler :

| Application | Avant | Après | Écart |
|---|---:|---:|---:|
| Petit programme avec SML (`sml_sprite_demo`, un exemple du SDK) | 114 464 | 77 704 | −32 % |
| Son avec SDL seule (`sdl_son`, comme les suivantes dans le banc) | 425 072 | 362 508 | −15 % |
| MP3 avec libmad (`mad_vitesse`) | 172 064 | 147 080 | −15 % |
| Musique MOD avec SDL_mixer (`mod_mikmod`) | 536 504 | 469 436 | −13 % |
| Musiques WAV, OGG et MOD avec SDL_mixer (`mix_musique`) | 617 752 | 550 620 | −11 % |
| Images de tous les formats (`img_formats`) | 404 164 | 371 300 | −8 % |
| OGG avec Tremor (`ogg_abime`) | 290 888 | 270 256 | −7 % |
| Textes avec SDL_ttf (`ttf_texte`) | 359 724 | 344 664 | −4 % |

Ces octets viennent de là :

| Bibliothèque | Ce qui a été retiré ou allégé | Mémoire en moins |
|---|---|---:|
| SML | Boucles de `sml/scale.h`, absentes des applications qui n'étirent pas leurs images (voir plus bas) | 42 Ko |
| libmad | Table de 8 207 valeurs ramenée à 256 : les plus grandes, rares, se calculent à partir des autres (`src/libmad/layer3.c`) | 30,9 Ko |
| Tremor | Fenêtres des blocs de 4 096 et 8 192 échantillons : les rares fichiers qui s'en servent les calculent à l'ouverture, en 1,1 ou 1,9 ms (`src/tremor/window.c`) | 24,5 Ko |
| SDL_mixer | Effets de panoramique et de distance en 8 bits ou à quatre et six voies, que la console ne joue pas | 19,3 Ko, et 64 Ko de `malloc()` s'ils servaient |
| SDL_image et libpng | Calculs de gamma et de fond, liés seulement si l'application les demande | 15 Ko |
| SDL | Noms des touches rangés dans une table, conversions de sons réécrites, code pour des threads qui n'existent pas ici | 17 Ko |
| SDL, FreeType, MikMod, libpng et Tremor | Code qui ne compte pas pour la vitesse, compilé pour prendre moins de place | 1 à 17 Ko par bibliothèque |

Le son et les images ne changent pas, au bit près. En échange, décoder un MP3 prend 0,4 à 1,9 % de temps en plus, et un OGG environ 1 %.

**Les images de SML qui ne sont pas étirées.** Les boucles de `sml/scale.h` étirent et lissent les images des émulateurs. Comme `display_create()` ne connaît ses réglages que pendant l'exécution, elle les mettait dans toutes les applications. Le plus souvent, ces réglages sont pourtant écrits en toutes lettres dans l'appel. L'en-tête `sml/display.h` les regarde donc dès la compilation : sans `DISPLAY_STRETCH`, `DISPLAY_SIZE()` ni `DISPLAY_LINES`, l'application se passe de ces boucles. Quinze des vingt exemples du SDK y gagnent 42 Ko sans qu'une ligne ait changé, et leurs images restent les mêmes.

Il reste un cas à connaître : une application qui ajoute l'un de ces réglages après la création. Son image est juste, mais `display_flip()` prend deux à cinq fois plus de temps. Il suffit alors d'écrire une fois `(display_create)(…)`, avec le nom entre parenthèses, pour retrouver les boucles.

**Ce qu'une application peut laisser de côté.** SDL_mixer choisit un décodeur pendant que le jeu tourne, d'après le fichier. Il les embarquait donc tous. Une ligne écrite avant l'en-tête, dans un seul fichier de l'application, retire maintenant ceux qui ne servent pas :

| Ligne | En-tête | Ce que l'application perd | Mémoire en moins |
|---|---|---|---:|
| `#define MIX_WITHOUT_MOD` | `SDL_mixer.h` | Musiques MOD, S3M, XM et IT | 138 Ko |
| `#define MIX_WITHOUT_OGG` | `SDL_mixer.h` | Musiques et sons OGG | 84 Ko |
| `#define IMG_WITHOUT_PNG` | `SDL_image.h` | Images PNG | 87 Ko |
| `#define SDL_WITHOUT_RLE` | `SDL.h` | `SDL_RLEACCEL`, qui n'a alors plus d'effet | 19 Ko |
| `#define TTF_WITHOUT_BYTECODE` | `SDL_ttf.h` | Quelques vieilles polices chinoises, comme MingLiU. Les autres gardent les mêmes lettres. | 20 Ko |
| `#define TTF_WITHOUT_AUTOHINT` | `SDL_ttf.h` | Le placement automatique des lettres sur les pixels. Les instructions de la police s'en chargent : lettres un peu différentes, le plus souvent plus nettes. | 24 Ko, et 30 % de temps en moins par lettre nouvelle |
| Sa propre fonction `MikMod_RegisterAllLoaders()` | `mikmod.h` | Les formats de modules qu'elle ne cite pas | jusqu'à 75 Ko |
| `#define MIKMOD_WITHOUT_HQMIXER` | `mikmod.h` | Le mélangeur de qualité de MikMod, que SDL_mixer n'emploie pas | 8 Ko |

Un petit jeu SDL qui a du son, des images et du texte passe ainsi de 684 604 à 304 672 octets avec les six premières. `SDLPong`, qui joue un OGG et n'emploie pas `SDL_RLEACCEL`, en montre trois : il ne prend plus que 510 488 octets, au lieu de 794 912. Cinq applications du banc vérifient que ce qui est écarté est bien absent, et que le reste marche comme avant.

Avec les deux options de SDL_ttf ensemble, une lettre nouvelle prend moitié moins de temps, mais rien ne la place plus sur les pixels : elle est un peu floue.

**Compiler plus petit ce qui ne compte pas.** L'option `-Os` de GCC préfère la taille à la vitesse. Chaque fichier de ces bibliothèques a été mesuré des deux façons, et seuls ceux dont la lenteur ne se voit pas l'ont reçue : lire l'en-tête d'un fichier, ouvrir l'écran, régler un instrument. Un module MOD se charge ainsi en 3,6 % de temps en plus, et dix lignes de texte nouveau s'affichent en 2,7 % de plus. Toutes les boucles de dessin et de son restent en `-O2` : en `-Os`, certaines copies d'images prendraient deux fois plus de temps.

**Les musiques WAV à convertir.** Quand une musique n'a pas la fréquence ou le nombre de voies de la sortie, SDL_mixer réservait de quoi convertir tout un buffer du son d'un coup. Avec un buffer de 4 096 échantillons, jouer en mono à 11 025 Hz un fichier stéréo de 44 100 Hz demandait ainsi 64 Ko. Elle convertit maintenant par morceaux de 4 Ko au plus, qui restent dans le cache. C'est aussi plus rapide :

| 1 000 échantillons produits | Avant | Après | Gain |
|---|---:|---:|---:|
| 16 bits, de 22 050 Hz en mono à 44 100 Hz en stéréo | 29 323 | 17 637 | −40 % |
| 16 bits, de 44 100 Hz en stéréo à 22 050 Hz en mono | 54 305 | 36 239 | −33 % |
| IMA ADPCM, de 22 050 Hz en mono à 44 100 Hz en stéréo | 42 518 | 32 152 | −24 % |
| IMA ADPCM, de 44 100 Hz en stéréo à 22 050 Hz en mono | 144 582 | 126 264 | −13 % |

**La durée selon la taille.** Doubler ce qu'on demande à une fonction devrait au plus doubler sa durée. Cette passe l'a vérifié sur une trentaine de fonctions de la libc, de SDL et de SDL_ttf. Trois font exception :

| Fonction | Taille 1 | Taille 2 | Taille 4 | À faire |
|---|---:|---:|---:|---|
| `realloc()`, pas à pas : 250, 500, puis 1 000 agrandissements de 256 octets | 59 ms | 232 ms | 917 ms | Doubler la taille à chaque fois : le firmware recopie tout le bloc à chaque appel. |
| `malloc()` de grands blocs : 200, 400, puis 800 | 2,8 ms | 8,6 ms | 29 ms | En demander peu et de grands. Le firmware parcourt la liste de tous les blocs. Ceux de 252 octets ou moins n'ont pas ce défaut (voir [3.18](#318-chasser-les-derniers-gains)). |
| `strstr()`, dans le pire cas : un texte et un mot presque identiques partout | 3,7 ms | 14,6 ms | 58 ms | Rien : une recherche ordinaire garde la même vitesse par lettre. |

**Le code trop touffu.** La complexité cyclomatique (voir [3.31](#331-chercher-où-partent-les-derniers-cycles)) a surtout baissé là où du code inutile est parti :

| Bibliothèque (fichiers touchés) | Lignes de leurs fonctions, sans les commentaires | Complexité de ces fonctions | Les plus complexes, avant et après |
|---|---:|---:|---|
| SDL_mixer | 4 314 → 2 605 | 1 103 → 665 | `Mix_LoadMUSType_RW()` 36 → 16, `music_internal_playing()` 30 → 1, `Mix_FreeMusic()` 27 → 7 |
| SDL | 8 384 → 7 088 | 1 779 → 1 605 | `SDL_OpenAudio()` 39 → 33, `SDL_BuildAudioCVT()` 29 → 20 |
| SDL_image | 425 → 248 | 98 → 70 | – |
| MikMod | 8 044 → 7 492 | 2 695 → 2 656 | `DoS3MEffectQ()` 24 → 9, `DoPTEffect7()` 14 → 1, `VC1_PlayStop()` 17 → 1 |
| libpng | 3 204 → 3 217 | 675 → 677 | `png_init_read_transformations()` 79 → 65 et 16 |

Dans SDL_mixer, chaque lecteur de musique (WAV, MOD, OGG) se décrit maintenant par une table de fonctions, au lieu d'un `switch` par opération. Dans MikMod, les deux mélangeurs font de même, et leur écho n'est plus écrit deux fois.

### 3.33 Montrer les erreurs

Quand une application lit par un pointeur nul, divise par zéro ou saute à une mauvaise adresse, le processeur appelle le firmware. Celui-ci tourne alors en boucle sans rien afficher (lu) : la dernière image reste à l'écran, et rien ne dit où chercher.

Toute application recompilée montre maintenant cet écran, sans une ligne de code en plus. Ici, un jeu a lu par un pointeur nul (image du simulateur, sans tous les registres) :

```
GAME.APP stopped on an error

Read at 00000000
There is no memory there: a null pointer?

At 80A007F0: 8C820000, in the application
Called from 80A00830 80A00880 80A00C98 80A00688

at 00000000  t0 02080000  s0 00000000  t8 00000008
...
pc 80A007F0  t7 80A056A0  s7 02006D20  lo 00000010

cause 00800008  status 10000403  address 00000000

A: write this in A:\GAME\crash.txt
Other keys: restart the console
```

`At` donne l'adresse de l'instruction fautive, et `Called from` les appels qui y ont mené, le dernier d'abord. Si l'application a été compilée avec `-g`, `mipsel-linux-addr2line` en tire la fonction et la ligne du programme : `dingoo_sdk/doc/dingoo_coding.htm` donne la commande. Le bouton A écrit le même texte dans `crash.txt`, à côté de l'application, avec le début de la pile.

**Ce que cet écran coûte :**

| | |
|---|---|
| Taille de l'application | 5,4 à 5,6 Ko, que `APP_WITHOUT_ERROR_SCREEN` retire |
| Temps | aucun pendant le jeu : ce code ne tourne qu'après une erreur |
| Mémoire | 15 Ko à partir de 0x80000400, que le firmware n'emploie dans aucune des dix versions lues. `malloc()` n'y perd rien. |

**Comment il marche.** À chaque erreur, le processeur saute en 0x80000000 ou en 0x80000180. L'application y met son propre saut au démarrage, et rend celui du firmware en se fermant. Les interruptions passent ailleurs, en 0x80000200 : elle n'y touche pas. Si ces sauts ne sont pas ceux des dix versions lues, elle n'y touche pas non plus, et tout se passe comme avant.

L'écran a sa propre pile et ses propres lettres. Il s'affiche donc même quand la pile de l'application est abîmée, ou quand l'erreur arrive dans une interruption ou dans une fonction du firmware. Comme la mémoire peut être abîmée elle aussi, l'application ne reprend jamais : la console redémarre, grâce au chien de garde du processeur. Celui-ci la redémarre aussi, au bout de dix secondes, si l'écriture de `crash.txt` se bloque.

**La liste des appels.** Un programme MIPS n'en garde aucune trace. Le SDK la retrouve en lisant les instructions du programme : au début de chaque fonction, elles disent combien de pile elle prend, et où elle range son adresse de retour. Pour vérifier ces listes, le simulateur a noté chaque appel pendant que les programmes tournaient, puis les a comparées à des moments quelconques :

| Programmes | Arrêts | Listes exactes | Incomplètes | Fausses |
|---|---:|---:|---:|---:|
| 64 programmes du banc (GCC 4.1.2) | 804 249 | 99,7 % | 0,2 % | 2 |
| 4 cœurs d'émulateurs (GCC 12, options conseillées) | 144 972 | 99,7 % | 0,3 % | 0 |

Une liste incomplète saute presque toujours une fonction qui a fini son travail et passe la main à une autre. Si la pile est abîmée, l'écran affiche `Perhaps from` au lieu de `Called from` : ces adresses sont alors tirées de ce qui reste de la pile.

**Comment il a été essayé.** Le simulateur sait maintenant provoquer de vraies erreurs, avec les registres et les adresses que donne le manuel du processeur. Une application du banc en commet 34, une par lancement : 21 sortes d'erreurs, puis 13 circonstances, comme une autre tâche, une interruption, une carte pleine ou une seconde erreur pendant l'écriture du fichier. Chaque écran est relu lettre par lettre : les 250 contrôles sont justes.

QEMU a ensuite joué les mêmes 34 erreurs, avec un petit noyau écrit pour l'occasion et deux processeurs, dont un de la famille de celui de la console. Il donne les mêmes écrans. Cette comparaison a aussi montré que trois des essais du banc ne prouvaient rien : ils sont corrigés. Le petit noyau n'est pas dans `bench/`.

`abort()` et un `assert()` faux ferment toujours l'application, comme avant.

### 3.34 Passer à SDL 1.2.15

SDL annonçait la version 1.2.14. Elle avait pourtant déjà reçu presque toutes les corrections de la 1.2.15, la dernière de la série 1.2. Les dernières y sont maintenant :

| Fichier | Correction |
|---|---|
| `joystick/SDL_joystick.c` | Les mouvements d'un axe ou d'un bouton qui n'existe pas sont ignorés. `SDL_Quit()` ferme les manettes encore ouvertes, mais ce morceau reste en dehors des applications : il y prendrait jusqu'à 1 Ko, et la console n'a pas de manette. |
| `video/SDL_video.c` | `SDL_DisplayFormatAlpha()` reconnaît un écran de 32 bits de plus. |
| `video/SDL_bmp.c` | Une variable a toujours une valeur quand un BMP est refusé. |
| `events/SDL_resize.c` | Un changement de taille de la fenêtre est annoncé même si l'écran a déjà cette taille. |

Aucune ne se voit sur la console : il n'y a ni manette ni fenêtre, et l'écran est en 16 bits. Les images et les sons des essais du banc ne changent pas. Comme le code n'est plus à la même place en mémoire, les durées bougent un peu, dans les deux sens : 96 % de moins de 1 %, et les autres de 5,4 % au plus. Le reste de la 1.2.15 concerne d'autres systèmes et d'autres processeurs.

SDL_mixer, SDL_image et SDL_ttf gardent leur numéro : leurs corrections utiles ont été reprises lors des cinquième et dixième passes.

### 3.35 Écrire avec les polices de la console

Pour écrire un texte, une application devait apporter sa police : une image TGA pour SML, un fichier TrueType pour SDL_ttf. Celle des exemples du SDK ne connaît que les langues d'Europe de l'Ouest : un nom de jeu en polonais, en russe ou en japonais y est illisible.

Or la console a déjà ce qu'il faut : les polices de ses menus, 22 fichiers en 16 et en 20 points. Ils couvrent les langues d'Europe, le russe, le grec, le turc, l'arabe, le japonais, le coréen et le chinois. SML sait maintenant s'en servir, avec `sml/sysfont.h` :

```c
sysfont* font = sysfont_open(0, 16);
if(font != NULL)
	sysfont_print(4, 20, font, name, COLOR_WHITE);
```

Le 0 demande l'alphabet de la langue choisie dans les réglages de la console. C'est aussi celui des noms de fichiers : ceux que donne `readdir()` s'affichent donc comme dans le menu.

| Pour écrire en 16 points environ | Cycles par caractère | Mémoire vive, code compris |
|---|---:|---:|
| `sysfont_print()`, lettres latines | 497 | 11 Ko |
| `sysfont_print()`, caractères japonais déjà lus une fois | 1 112 | 16 Ko |
| `gfx_font_print()`, avec les mêmes lettres dans une image TGA | 938 | 64 Ko pour l'image seule |
| SDL_ttf, avec la police de `SDLPong` en 12 points | 2 120 | 236 Ko |

Ces durées ont été prises au simulateur avec les vraies polices. Celles-ci ne sont pas dans le dépôt, car leur licence est inconnue. Une application les lit là où elles sont, et ne doit pas les emporter.

**Comment ça marche.**

- Ces fichiers sont dans `z:`, un lecteur caché où le firmware range ce qu'il lui faut pour démarrer. Seul `fsys_fopen()` le connaît, et il a ses propres règles : `dingoo_sdk/doc/dingoo_functions.txt` les décrit. Les versions TD-1 à TD-3 ont leurs polices dans `a:\system\font\` : le SDK cherche aux deux endroits.
- Les alphabets de 256 lettres au plus sont lus d'un coup : 6,5 Ko en 16 points, 13 Ko en 20.
- Les fichiers du japonais, du coréen et du chinois pèsent 385 Ko à 1,4 Mo. Ils restent sur la console, et chaque caractère n'est lu que la première fois. Les 255 derniers restent en mémoire, à peu près de quoi remplir un écran : 12 Ko en 16 points, 22 Ko en 20.
- Le firmware ne dit pas quel alphabet il emploie. Le SDK lui fait donc convertir deux octets, dont le résultat change avec l'alphabet.
- Le texte est toujours écrit de gauche à droite, lettre par lettre. En arabe, les lettres ne sont donc ni dans le bon sens ni liées.
- Chaque ligne d'une lettre est une suite de bits. L'instruction `clz` du processeur passe d'un point allumé au suivant : un texte prend 25 à 31 % de temps en moins qu'en regardant chaque point.

**Comment c'est essayé.** Le petit firmware du banc a maintenant un lecteur `z:`, avec des polices inventées. L'essai connaît ainsi chaque point : il compare 1 200 textes au hasard à un modèle, dans dix alphabets et deux tailles, puis compte les lectures et refuse tour à tour la mémoire, les fichiers et la carte. Pour savoir ce que vaut cet essai, vingt-six fautes ont été glissées exprès dans le code, une à la fois : il les voit toutes. Hors du banc, un million de textes au hasard ont été écrits sur un PC qui contrôle chaque accès à la mémoire, sans une seule erreur. Et les trois pages que montre `essai_polices.app` ont été refaites par un autre programme, d'après les vrais fichiers : leurs 16 058 points sont les mêmes.

Il reste à l'essayer sur une console : `essai_polices.app` est fait pour cela (essai 44 de la [partie 10](#10-ce-qui-reste-à-valider-sur-console)). Il dira aussi combien de temps prend la lecture d'un caractère chinois, que le simulateur ne sait pas. Si la console n'a pas ces polices, `sysfont_open()` renvoie `NULL` : garder un autre moyen d'écrire.

**Dans une application SDL.** L'écran de SDL est une image comme une autre pour SML, qui peut y écrire et y dessiner. `dingoo_sdk/doc/dingoo_coding.htm` montre comment, et le banc vérifie que les points sont les mêmes.

## 4. Gains secondaires

Tous sont appliqués. Sauf mention contraire, les effets sont mesurés.

| Sujet | Avant | Après | Effet |
|---|---|---|---|
| Mixeur audio, `src/sml/sound.c:66` | Relisait ses variables globales à chaque valeur traitée | Les garde dans des variables locales | 8 voies stéréo : 1,2 % du processeur au lieu de 5,1 % (voir aussi [3.19](#319-employer-les-instructions-simd)) |
| Décodage OGG (Tremor), `src/tremor/misc.h:53` | `MULT32` passait par une union de 64 bits | Deux instructions suffisent : `mult` et `mfhi`. La troisième passe a aussi réécrit les transformées et la lecture des codes | −61 %, son identique au bit près |
| `memmove`, `memcmp` et `strlen` | Octet par octet | Par mots | ×9,4, ×7,3 et ×2,8 |
| `fix16_div()` | Division en 64 bits | Instruction `divu` | ×2,9, avec un résultat arrondi au plus proche |
| `sprintf()` et sa famille, `src/libc/snprintf.c:238` | Plusieurs allocations par appel, nombres à virgule calculés en `double` | Une seule lecture du format, sans allocation, avec des entiers | `"%d"` : 332 cycles au lieu de 5 822 ; `"%.2f"` : 985 au lieu de 45 469 |
| `malloc()` et `free()`, `src/libc/malloc.c` | Chaque appel parcourait la liste de tous les blocs du firmware, et une table de 4 Ko était toujours réservée pour `memalign()` | Petits blocs découpés par le SDK, et une table créée au premier besoin | ×1,4 à ×650, selon le nombre de blocs (voir [3.18](#318-chasser-les-derniers-gains)) |
| `SDL_GetTicks()` | Formule en `double` | En entiers | 264 cycles au lieu de 1 753, avec une horloge plus fine (voir [3.15](#315-affiner-lhorloge-et-les-attentes)) |
| `fgetc()` et `fgets()`, `src/libc/stdio.c:543` | Deux appels au firmware par caractère lu | Buffer de lecture de 512 octets | 17 appels au lieu de 8 001 pour lire 4 000 octets, ×4,9 et ×12,7 en temps processeur |
| Mise à jour d'une partie de l'écran avec SDL | Pixels recopiés un par un | Lignes entières | ×11,2 pour une zone de 100×100 |
| Étirement filtré, `src/sml/display.c:89` | Table de 64 Ko | Calcul sans table | ×4,0 |
| Tables de `src/sml/fixmath.c` | 96 Ko, soit six fois le cache de données du processeur | 4 Ko | Les autres données restent en cache plus longtemps (déduit) |
| Délai du son, `src/sml/sound.c:26` | Trois buffers de 43 ms : plus d'un dixième de seconde de retard possible | `sound_buffer_size_set()` peut les réduire à 21 ms | Meilleure réactivité, à essayer sur console |
| `dma_wait()`, `src/jz4740/dma.c:24` | Attendait par pas de 10 ms | Surveille d'abord le transfert pendant environ 2 ms | 1 ms au lieu de 10 pour un transfert de 1 ms |
| Enregistrement d'un TGA quand la mémoire est presque pleine | Écrivait par petits morceaux | Écrit par paquets | 42 appels au firmware au lieu de 6 013 |
| Écriture de fichiers, `src/libc/stdio.c` | Au moins un appel au firmware par écriture, même d'un seul octet | Buffer d'écriture de 512 octets | 10 appels au lieu de 4 098 pour 4 096 `fputc()`, et 33 au lieu de 1 002 pour 1 000 lignes de texte |
| `qsort()`, `src/libc/uclibc_qsort.c` | Échangeait les éléments octet par octet | Par mots | ×1,8 à ×2,1 pour 1 000 entiers, selon la place du code en mémoire, et ×2,6 pour 1 000 structures de 24 octets |
| Clavier à l'écran, `src/smlgui/vrtkey.c` | Préparait une police de 24 bits par pixel | 1 bit par pixel | `vrtkey_init()` : ×2,9 |
| `gfx_circle_draw()`, `src/sml/graphics.c` | Calculait les bouts de chaque ligne et les coupait au bord de l'image | Un huitième du cercle donne les sept autres, quand le cercle entier est dans l'image | ×2,4 à ×2,5 dans une image en mémoire vive, ×12 si elle est dans le cache, et exactement les mêmes points |

La dernière ligne date de la seizième passe, et les trois précédentes de la deuxième.

## 5. Ce qui ne sert à rien

Ces pistes semblaient prometteuses, mais les mesures les ont écartées. Sauf mention contraire, elles datent de la troisième passe :

| Piste | Résultat |
|---|---|
| `-O3` au lieu de `-O2` | même vitesse, et `graphics.o` 36 % plus gros. Le SDK est donc passé à `-O2` (voir [3.9](#39-réduire-la-mémoire-vive-occupée)). |
| `-Os` | 8 % plus lent, pour un `graphics.o` 13 % plus petit |
| `-mtune=4kc` | identique |
| `-funroll-loops` | 7 % plus lent, et `graphics.o` 3,4 fois plus gros |
| `-mbranch-likely`, `-mtune=vr5500` et une douzaine d'autres options | aucun effet, ou un gain ici et une perte là. Seule `-mtune=r4000` a été retenue (voir [3.14](#314-reprendre-tout-le-code-pour-la-vitesse)). |
| Une boucle réservée aux tuiles de 8×8 | 8 à 10 % plus rapide pour ces tuiles, mais 1 à 2 % plus lent pour les autres |
| Écrire en assembleur la recherche de `deflate()` (`longest_match()`) | 3 à 5 % de temps en moins seulement, car elle attend surtout la mémoire |
| Recopier l'image à l'écran plus tard, par DMA et en arrière-plan | écarté sans mesure : une application qui écrit elle-même dans l'image la modifierait pendant la copie |
| Intégrer `fix16_mul()` à l'appelant (inlining) | ×1,09 seulement (mesuré avec le SDK d'origine) |
| Retirer `-D_DEBUG` | aucun effet, car rien dans le SDK n'en dépend (lu) |
| Retirer `-fno-builtin`, pour laisser GCC remplacer les petits appels à `memcpy` ou `strlen` | jusqu'à 39 % plus lent avec GCC 4.1.2 (mesuré lors de la première passe) |
| Employer `pref 30` dès 128 octets au lieu de 512 | 20 à 36 % de temps en moins sur les grandes tuiles hors du cache, mais 10 à 30 % en plus sur les données déjà en cache (mesuré lors de la première passe) |

La cinquième passe a mesuré puis rejeté celles-ci :

| Piste | Résultat |
|---|---|
| 3D : écarter d'un coup les blocs de 16 pixels cachés | Presque rien quand le modèle est à une distance normale, car ses triangles sont plus étroits qu'un bloc. Au plus 20 % quand la caméra le touche, avec des trous possibles si l'application efface elle-même la profondeur. |
| Ranger côte à côte les fonctions les plus appelées du cœur SNES | De −1,0 à +1,3 %. L'attente du code ne prend que 0,4 à 1,7 % du temps. |
| `-mno-extern-sdata` avec GCC 12 | Elle évite des erreurs de l'éditeur de liens, mais annule le gain de `-G256`. |
| `qsort()` par tri rapide | 1 000 éléments au hasard : 27 à 42 % de temps en moins. Mais 300 éléments presque triés, le cas courant d'un jeu : 22 à 38 % en plus. |
| `malloc()` : réserver les pages par quatre au lieu de huit | 3 à 4 Ko de moins pour les petits programmes, mais 4 à 6 Ko de plus pour les musiques, et 3,6 % de temps en plus |
| `malloc()` : aligner les petits blocs sur 32 octets | Textes 4 à 5 % plus lents, et 92 octets au lieu de 59 pour un bloc de 40 |
| CRC de zlib 1.2.12, qui lit plusieurs mots à la fois | Plus lent sur ce processeur : 409 612 cycles au lieu de 345 200 pour 60 000 octets |
| Une boucle plus courte pour les images ARGB 4444 | 488 octets de moins, mais 14 à 23 % plus lente |
| `getc()` en macro | Inutile : `getc()` ne prend que 30 cycles par octet, appels au firmware compris |
| Lecture des PNG | Tout le temps passe dans la décompression, déjà accélérée. |
| Fonctions mathématiques en `double`, `strtod()` en entiers, `fix16_tan()` avec un seul calcul d'angle | Aucun gain |

La sixième passe a mesuré ou calculé, puis rejeté celles-ci :

| Piste | Résultat |
|---|---|
| Agrandir une image avec SDL (`SDL_SoftStretch()`) en réservant chaque ligne de cache juste avant de l'écrire | De −1 à −8 % sur certaines tailles, mais jusqu'à +20 % sur d'autres |
| La même chose dans les boucles en C de la vidéo | +21 % en taille réelle |
| Appeler une boucle SIMD au milieu d'une boucle en C | Les petites images de SDL y perdaient 7 à 44 % : GCC 4.1.2 garde alors moins de valeurs dans les registres. Chaque boucle SIMD a donc sa propre fonction. |
| Instructions SIMD pour agrandir une image RGB565 sans filtre, ou avec le filtre des images de 256 points | 1 % au plus : ces boucles attendent surtout la mémoire (calculé) |
| Instructions SIMD pour le dernier filtre du MP3 | 0,45 % du processeur au plus (calculé) |
| Instructions SIMD pour `modplay`, pour la mise en 16 bits de son mélange et de celui de MikMod, et pour les images dont chaque point a sa transparence | Pas de gain prévisible (calculé) |

La septième passe a mesuré ou calculé, puis rejeté celles-ci :

| Piste | Résultat |
|---|---|
| Agrandir une image entière par un appel de fonction pour chaque ligne | 170 cycles perdus par ligne, environ un dixième de la durée. Les boucles traitent donc toute l'image en un appel. |
| Instructions SIMD pour les nouvelles boucles qui lissent les images | Pas de gain prévisible : elles attendent surtout la mémoire (calculé) |
| Rendre à la mémoire les lignes de l'écran après chaque paquet de lignes affiché | 100 000 à 115 000 cycles de plus par image |
| Affichage par paquets de lignes, sur GBA et Master System | Aucun gain de temps : le processeur calcule déjà pendant que la mémoire lit l'image |
| Instructions SIMD pour changer la fréquence du son | 0,1 à 0,17 % du processeur au plus (estimé) |
| Envoyer le son par notre propre DMA, sans le firmware | Environ 0,5 % du processeur (estimé), au prix de se passer de ses contrôles : trop risqué sans console |
| Lire plus vite un gros jeu sur la carte | Inutile : à partir de 512 octets, `fread()` écrit déjà droit à destination. |

La huitième passe a mesuré, puis rejeté celles-ci, sur les cœurs d'émulateurs :

| Piste | Résultat |
|---|---|
| Régler GCC 12 pour un autre processeur que `r4000` (`-mtune`, 18 essayés sur trois cœurs) | Aucun n'est meilleur en moyenne. Celui d'OpenDingux est 2 % plus lent. Depuis, la onzième passe a trouvé mieux : `xlr`, à condition d'y ajouter `-mbranch-likely` (voir [3.29](#329-choisir-les-options-du-compilateur)). |
| GCC 13.3 ou 14.2 au lieu de GCC 12 | De −2 à +4 % selon le cœur, sans gain d'ensemble. Les images et les sons restent les mêmes. |
| Ranger côte à côte les fonctions les plus appelées, d'après le profil | −4 % pour la Master System, mais de −1 à +2 % pour les autres |
| Compiler tous les fichiers d'un coup (`-flto`) | Seul, de −3 à +4 %. Après le profil, plus aucun gain. |
| Compiler tout MAME 2000 avec `-Os` | 417 Ko de moins, mais 25 % plus lent |
| Apprendre aussi les valeurs les plus fréquentes (`-fprofile-values`) | Pas de gain, et une instruction que ce processeur n'a pas |

La neuvième passe a mesuré ou étudié, puis rejeté celles-ci :

| Piste | Résultat |
|---|---|
| Compiler l'émulateur PlayStation d'après son profil, comme les autres cœurs | De −1,3 à +2,4 % selon la scène |
| Lire la ligne suivante d'une image PlayStation pendant la conversion de la précédente | 4 à 5 % plus lent |
| Instructions SIMD pour réduire une image de 16 bits | Elles ne savent pas lire un point seul (lu). Les boucles en C traitent donc deux points à la fois. |
| Ne charger les boucles d'affichage que si l'application s'en sert | Une application qui change les réglages d'une image après l'avoir créée ne l'afficherait plus, sans aucun message. La quatorzième passe a levé ce défaut : voir [3.32](#332-alléger-les-applications). |
| Emprunter au firmware d'autres zones que celles de la [3.24](#324-trouver-encore-de-la-mémoire) | Trop risqué. Une interruption peut appeler l'enregistreur (80 Ko), et le joueur peut passer sur le téléviseur pendant le jeu (384 Ko). Les autres servent au son ou aux menus (lu). |

La dixième passe a mesuré ou étudié, puis rejeté celles-ci :

| Piste | Résultat |
|---|---|
| GCC 16.2 au lieu de GCC 12, pour les cœurs d'émulateurs | 2,3 % de temps en moins sans profil, mais 0,9 % de plus avec le profil conseillé en [3.25](#325-laisser-le-compilateur-apprendre-des-jeux) (détail ci-dessous) |
| Remplacer les bibliothèques du SDK par leurs dernières versions | Elles perdraient ce que ces dix passes leur ont fait gagner en vitesse et en mémoire. Seules leurs corrections ont été reprises (voir [6.11](#611-trouvés-lors-de-la-dixième-passe)). |

Voici le détail pour GCC 16.2. C'est l'écart avec GCC 12.2, en cycles par image du cœur, avec le même SDK et les mêmes jeux :

| Cœur | Sans profil | Avec le profil conseillé |
|---|---:|---:|
| gnuboy : Game Boy et Game Boy Color | −8,2 % | −2,0 % |
| RACE : Neo Geo Pocket | −4,1 % | +1,1 % |
| MAME 2000 : carte de Pac-Man | −2,6 % | – |
| PicoDrive : Mega Drive | −2,3 % | −1,2 % |
| QuickNES : NES | −0,6 % | – |
| SMS Plus GX : Master System et Game Gear | −0,4 % | +9,5 % |
| Snes9x 2002 : SNES | −0,1 % | −3,0 % |
| gpSP : GBA | +0,2 % | – |
| Moyenne | −2,3 % | +0,9 % |

Les images et les sons restent ceux du PC, sur 14 scènes. Pour les cinq cœurs essayés des deux façons, passer à GCC 16.2 fait gagner 3,0 %, et garder GCC 12 avec un profil 6,8 %. De plus, il faut compiler soi-même GCC 16.2 pour ce processeur : Ubuntu ne fournit que GCC 11 à 14, et plus rien depuis sa version 25.10. `doc/gcc12.txt` donne les options à changer.

**Changer de compilateur pour le SDK** ne rapporte plus rien. GCC 12 est 2 % plus lent sur l'image type, et donne les mêmes durées, à 1 % près, pour le décodage OGG et MP3 : les boucles qui comptent sont en assembleur. Les bibliothèques C du SDK se compilent désormais avec lui sans erreur (vérifié avec `bench/run.sh gcc12`). Il faut garder `-fno-builtin`, déjà présente dans les Makefiles : sans elle, GCC 12 remplace la boucle de `memset` par un appel à `memset`, qui s'appelle alors elle-même sans fin.

**À l'inverse, plusieurs parties étaient déjà bien écrites** et n'ont pas eu besoin d'être accélérées :

- les lignes horizontales et verticales sont tracées efficacement ;
- le pilote de SDL envoie l'image à l'écran par DMA, pendant que l'application continue ;
- `wav_load()` lit les données audio en un seul appel ;
- `gfx_tex_save_tga()` prépare le fichier en mémoire avant de l'écrire.

La onzième passe a mesuré, puis rejeté celles-ci, sur les cœurs d'émulateurs. Les écarts sont des moyennes de cinq à huit cœurs :

| Piste | Résultat |
|---|---|
| Une centaine d'autres options et réglages de GCC 12, ajoutés un par un à l'apprentissage | Aucun ne gagne plus de 1,1 %, et la plupart rien. Une dizaine font perdre 1 à 4 % : il ne faut retirer ni l'ordonnancement (`-fno-schedule-insns`), ni le traitement par lots (`-fno-tree-vectorize`), ni le rangement du code (`-fno-reorder-blocks`). |
| `-O3` au lieu de `-O2` | Sans apprentissage, −3,2 %, contre −9,9 % avec les options retenues. Avec elles et l'apprentissage, 2,8 % plus lent. |
| `-fbuiltin`, pour que GCC remplace lui-même `memcpy()` et les fonctions de ce genre | −1,1 %, dû à une seule boucle du cœur de SNES. PicoDrive ne se compile plus. |
| Simplifier les calculs à virgule (`-ffast-math`, puis `-fsingle-precision-constant`), sur les quatre cœurs qui en font | De −0,7 à +0,6 % : rien de net. La seconde option change en plus le son de la Neo Geo. |
| Décrire à GCC le processeur de la console, par un greffon écrit pour l'essai | De 0 à −1,4 % selon ses réglages : pas mieux que `-mtune=xlr`, qui n'en demande pas |
| Recopier des fonctions encore plus grosses (`max-inline-insns-auto` de 100 à 400) | Même vitesse, et du code plus gros |
| Compiler tous les fichiers d'un coup (`-flto`), avec les options retenues | +0,2 % : aucun gain |
| Compiler ainsi les bibliothèques du SDK | Rien à gagner : leurs boucles les plus longues sont déjà en assembleur. Avec GCC 4.1.2, seize autres réglages font gagner 0,6 % au plus au décodage MP3 et OGG, et quatre changent de −0,7 à +1,9 % en moyenne la durée des essais des autres bibliothèques, compilés eux aussi avec ces réglages. Avec GCC 12, sans puis avec les options retenues, 314 durées baissent de 1 % en moyenne. Mais les petits sprites prennent 12 à 17 % de temps en plus, et ces options rendent les bibliothèques 77 % plus grosses. |
| Ranger les fonctions dans l'application, pour qu'elles se gênent moins dans le cache | De −0,1 à +0,1 % en moyenne, pour trois façons de le faire : les plus utilisées ensemble, de la plus à la moins utilisée, ou chacune près de celle qui l'appelle. Dans ces essais, l'attente du code ne prenait que 1,6 % du temps. |
| Ranger aussi les variables, pour la même raison | Inutile à essayer : avec un cache de données presque sans conflits (32 voies au lieu de 4), les cœurs n'iraient que 0,4 % plus vite en moyenne. Lier les fichiers dans trois à six ordres et garder le plus rapide fait gagner 0,5 % en moyenne, et 1,5 à 2,8 % pour gpSP. |
| Mettre à part les morceaux de fonctions jamais exécutés (`-freorder-blocks-and-partition`) | Presque rien n'est séparé : `-fprofile-partial-training`, qui protège les jeux jamais appris, l'empêche. |

La douzième passe a mesuré, puis rejeté celles-ci, pour ménager la mémoire vive (voir [3.30](#330-ménager-la-mémoire-vive)) :

| Piste | Résultat |
|---|---|
| Demander aussi la source par paquets de huit lignes | Jusqu'à 55 % plus lent pour les copies moyennes : le processeur attend alors les lectures au lieu de travailler pendant qu'elles se font. |
| Réserver les lignes de l'écran par quatre au lieu de huit | 86 à 104 cycles par ligne au lieu de 82 |
| Réserver par paquets dès 512 octets | 6,5 % plus lent pour une image de 160×120 agrandie : ses données sont encore dans le cache. |
| Réserver toute la ligne de l'écran quand il y a un calcul à faire (lissage, palette, couleurs de 15 bits) | 1 à 2 % de temps en moins si l'on compte les changements de page, mais 10 à 15 % de plus sinon |
| Mettre les variables d'un émulateur dans un autre banc, n'envoyer qu'une partie de l'image à l'écran, ou ne vider le cache qu'une fois par image | Moins de 0,35 % du processeur |

La treizième passe a écarté celles-ci (voir [3.31](#331-chercher-où-partent-les-derniers-cycles)) :

| Piste | Résultat |
|---|---|
| Accélérer encore `memcpy()` et `memset()` | Dans les émulateurs qui s'en servent le plus, elles passent 69 à 76 % de leur temps à attendre la mémoire vive : leur calcul n'y est presque pour rien. |
| Accélérer `memcmp()` | Elle prend 10 % de gpSP, mais seulement pendant le chargement du jeu. |
| Calculer en SIMD la somme de contrôle des PNG (Adler-32) | Environ 0,8 ms de moins pour charger une image plein écran (calculé), et rien pour les jeux en `.zip`, dont la somme est un CRC-32. |
| Réduire la pile du son de SDL, de 64 à 32 Ko | SDL_mixer n'en utilise que 4,5 Ko. Mais une application peut donner sa propre fonction audio, et la dépasser bloquerait la console. |

La quatorzième passe a mesuré, puis rejeté ces façons de gagner encore de la mémoire (voir [3.32](#332-alléger-les-applications)) :

| Piste | Résultat |
|---|---|
| Compiler en `-Os` les copies d'images de SDL | 14 Ko de moins, mais jusqu'à deux fois plus de temps pour certaines |
| Compiler en `-Os` la lecture des BMP | Un BMP compressé demande 28 à 42 % de temps en plus. |
| Compiler en `-Os` les fichiers de la libc | `fputc()` prend 53 % de temps en plus. |

La quinzième passe a compilé SDL 2.32.10 et SDL 3.4.2 pour la console, puis leur a fait jouer le même petit jeu qu'à SDL 1.2. L'image finale est la même au point près, sauf avec le `SDL_Renderer` de SDL 3, où 112 points diffèrent un peu :

| Mesure | SDL 1.2 du SDK | SDL 2 | SDL 3 |
|---|---:|---:|---:|
| Dessin d'une image, avec des surfaces | 914 933 | 1 236 393 | 1 242 134 |
| La même chose, avec les images transparentes en RLE | 914 341 | 1 055 395 | 1 064 914 |
| La même chose, avec `SDL_Renderer` | – | 1 750 246 | 1 233 788 |
| Une seconde de son à convertir, de 22 050 Hz en mono à 44 100 Hz en stéréo | 769 884 | 259 912 363 | 153 229 589 |
| Mélange de deux sons, 1 024 échantillons | 38 338 | 53 792 | 56 099 |
| Taille du programme, en octets | 162 324 | 586 764 | 826 880 |

Elles dessinent 15 à 91 % plus lentement, et convertir le son d'un jeu prendrait 46 à 77 % du processeur au lieu de 0,2 % : elles le calculent avec des nombres à virgule, que ce processeur ne sait pas traiter. Leurs principales nouveautés n'y serviraient pas non plus : la console n'a ni carte graphique, ni fenêtres, ni écran tactile. Le SDK garde donc SDL 1.2.

La seizième passe a étudié SDL_draw 1.2.13, une bibliothèque qui dessine des traits, des cercles et des ellipses dans une image de SDL. Son code source a été compilé avec ce SDK, puis comparé à SML sur les mêmes formes :

| Cycles par forme | SDL_draw | SML |
|---|---:|---:|
| Trait | 5 977 | 6 201 |
| Ligne horizontale | 748 | 415 |
| Ligne verticale | 6 010 | 5 912 |
| Rectangle vide | 9 352 | 9 101 |
| Cercle | 6 611 | 6 457 |
| Disque | 18 210 | 13 648 |

Elle n'est donc pas plus rapide, et elle est dangereuse : elle ne coupe rien au bord de l'image. Un cercle qui dépasse s'écrit dans la mémoire voisine, où peuvent se trouver les données du jeu. Elle plante aussi sur une image compressée avec `SDL_RLEACCEL`, et se trompe de taille de point quand l'image n'est pas au format de l'écran. Une application SDL a mieux : les fonctions de SML dessinent aussi dans son écran (voir [3.35](#335-écrire-avec-les-polices-de-la-console)). Il n'y manque que les ellipses et les rectangles arrondis.

## 6. Bugs

Tous ces bugs sont corrigés, sauf les limites citées en [6.5](#65-limites-connues).

### 6.1 Confirmés par l'exécution

Les bugs de cette partie et de la suivante viennent presque tous de la première passe. Chacun a été constaté avec le SDK d'origine, puis vérifié avec le SDK corrigé.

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
| `cpu_clock_set()`, `cpu.c:78` | La carte SD pouvait passer à 28 MHz, selon un réglage du firmware, alors qu'elle est prévue pour 25 au plus. Les pixels de l'écran suivaient la fréquence du processeur : 28 % trop vite à 430 MHz, 40 % trop lentement à 200 MHz. Une autre tâche pouvait aussi se servir de la carte pendant le changement. | Vitesse visée trop élevée, diviseur des pixels oublié |
| Registres d'horloge et de mémoire, `cpm.h` et `emc.h` | Lus et écrits par morceaux, alors que le manuel impose des accès entiers. C'est sans doute pourquoi ils semblaient refuser les écritures (déduit). | Structures déclarées `__packed__` |
| `cpm_freq_set()`, `cpm.c:59` | Renvoyait toujours `false`, et changeait le diviseur de l'écran sans arrêter son horloge. | Dernière ligne de la fonction, étape oubliée |
| `cpm_freq_get()`, `cpm.c:43` et `:48` | Fréquences fausses pour les pixels de l'écran et pour la carte SD. | Diviseur lu sur 9 bits au lieu de 11, `+ 1` oublié |
| `GPIO_PXFLGC()`, `include/dingoo/jz4740.h:866` | Cette macro donnait une adresse qui n'existe pas : impossible d'effacer les signaux d'interruption des broches. | 0x84 écrit au lieu de 0x14 |
| `JZ_EXTAL`, `include/dingoo/jz4740.h:3257` | Les fréquences calculées avec les macros de ce fichier étaient fausses. | Quartz de 3,7 MHz, alors que celui de la console est à 12 MHz |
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
- **`GetTickCount()`** donnait un résultat faux après 43 secondes (`include/dingoo/time.h:14`).
- **`setbuf()`** était une fonction vide (`src/libc/stdio.c:188`).
- **`elf2app`** ne signalait pas une écriture incomplète, par exemple sur un disque plein (`tools/elf2app/src/app.c:328`).
- **`strlen()`, `fread()` et `fwrite()`** étaient déclarées avec le type de retour `int` au lieu de `size_t`.
- **Des échecs d'allocation** passaient inaperçus, par exemple dans `timer_create()` et dans les tables de couleurs de `display_create()`.

### 6.3 Trouvés lors de la deuxième passe

La deuxième passe a cherché, dans tout le SDK, les sortes de défauts que la première avait révélées. Presque tous ceux qui suivent ont été constatés par l'exécution, et la plupart ont maintenant leur test dans `bench/apps/`. Les autres portent la mention « lu ».

Trois venaient des corrections de la première passe. Ils sont marqués d'un astérisque (*).

**3D** (`lib/libfgl.a`, fournie sans ses sources)

| Fonction | Problème |
|---|---|
| `fgl_draw_array()`, triangles d'une seule couleur | Sans texture ni profondeur, l'application plantait dès qu'un bord tombait sur une colonne impaire. |
| `fgl_draw_array()`, sprites | Un sprite de moins d'un pixel de haut faisait planter l'application. Un sprite qui dépassait en haut écrivait 320 pixels avant le début de l'image. |
| `fgl_draw_array()`, lignes et points | Les lignes n'étaient jamais dessinées, et celles qui sortaient de l'écran en haut ou en bas figeaient la console. Les points ne l'étaient pas non plus (lu), et `FGL_LINE_STRIP` refermait toujours le tracé (lu). |
| `fgl_draw_array()`, bords de l'écran | Un triangle qui dépassait à gauche laissait un pixel de trop par ligne, de l'autre côté de l'écran. Sans `FGL_CLIP`, des triangles entiers disparaissaient. |
| `fgl_texture_bind()` | Avec `NULL`, l'application plantait. Une texture supprimée pendant qu'elle servait était encore lue (lu). |
| Modèles MD2 | Le contenu du fichier n'était jamais vérifié, le dessin demandait 48 Ko de pile, et un modèle sans image provoquait une boucle sans fin (lu). |
| `fgl_fix16_asin()`, `fgl_fix16_acos()`, `fgl_fix16_atan()`, `fgl_fix16_atan2()` et `fgl_fix16_sqrt()` | Elles avaient les bugs de l'ancienne virgule fixe de SML (voir [6.1](#61-confirmés-par-lexécution)). |
| `fgl_color_set_3f()` et `fgl_color_get_3f()` | La première donnait toujours du blanc, la seconde arrondissait mal. |
| `fgl_disable(FGL_DEPTH_WRITE)` | Elle coupait aussi le test de profondeur. |
| `fgl_viewport()` et `fgl_texture_mipmap()` | La première ignorait la position demandée, la seconde ne remplissait jamais les textures réduites (lu). |

**SDL** (`src/SDL/`)

| Fonction | Problème |
|---|---|
| `SDL_Flip()`, `src/video/slcd/SDL_slcd_video.c:471` | (*) Avec `SDL_DOUBLEBUF` et un mode plus petit que l'écran, l'image était coupée. En 160×120, on n'en voyait qu'un quart. |
| `SDL_Init()`, `src/video/slcd/SDL_slcd_video.c:286` | Après `SDL_Quit()`, la console se figeait si la première session avait affiché une image plus petite que l'écran. |
| `SDL_SetVideoMode()`, `src/video/slcd/SDL_slcd_video.c:218` | L'image du mode précédent restait visible autour d'un mode plus petit. |
| `SDL_Init(SDL_INIT_EVERYTHING)`, `include/SDL_config.h:103` | Elle échouait : les jeux qui l'appellent ne démarraient pas. |
| `SDL_LockAudio()`, `src/audio/dingoo/SDL_dingooaudio.c:96` | Appelée deux fois de suite, ce que fait SDL_mixer, elle attendait 10 secondes. Ensuite, le son n'était plus protégé. |
| `SDL_OpenAudio()`, `src/audio/dingoo/dingoo_sound.c:51` | Si la sortie audio ne s'ouvrait pas, elle ne renvoyait aucune erreur, et `SDL_CloseAudio()` attendait sans fin. |
| Sortie audio, `src/audio/dingoo/SDL_dingooaudio.c:120` et `dingoo_sound.c:145` | Bruit permanent dans les formats que SDL doit convertir (8 bits, 4 ou 6 voies). Avec des buffers très courts, des blocs étaient joués deux fois. |
| `SDL_BuildAudioCVT()`, `src/audio/SDL_audiocvt.c:1470` | Avec un fichier WAV abîmé, une fréquence de 0 Hz bloquait l'application et une fréquence de 40 Hz la faisait planter. |
| `SDL_LoadWAV()`, `src/audio/SDL_wave.c:440` | Elle refusait les fichiers coupés et ceux qui contiennent d'autres blocs que le son : 7 des 12 fichiers essayés. |
| `SDL_LoadBMP()`, `src/video/SDL_bmp.c:220` | Couleurs fausses quand l'en-tête est long, comme dans les fichiers à palette d'ImageMagick. |
| `SDL_SetTimer()` et `SDL_AddTimer()`, `src/timer/dingoo/SDL_systimer.c:79` | Elles n'appelaient jamais la fonction donnée. |
| `SDL_GetVideoInfo()`, `src/video/slcd/SDL_slcd_video.c:144` | Elle annonçait un écran de 0×0 avant le premier mode. |
| `SDL_FillRect()`, `src/video/SDL_surface.c:623` | Elle remplissait hors d'une zone de découpe vide. |
| Souris et clavier, `src/video/SDL_cursor.c:68` et `slcd/SDL_slcd_events.c:113` | En 8 et 32 bits, une flèche de souris s'affichait en haut à gauche de l'écran. Les valeurs `unicode` des touches étaient fausses. |
| `Uint64`, `SDL_SwapBE64()` et `SDL_strlcpy()`, `include/SDL_config.h` | Le premier ne permettait aucun calcul, la deuxième ne faisait rien, et la troisième ne se compilait pas en C++. |

**SDL_mixer, SDL_ttf et SDL_image** (`src/SDL/`)

| Fonction | Problème |
|---|---|
| Fondus, `SDL_mixer/mixer.c:290` | Un fondu de 0 ms faisait planter l'application. |
| Volume après un fondu, `SDL_mixer/mixer.c:825`, `:895` et `:1010` | Le volume d'une voie pouvait rester bas, ou se perdre quand un son minuté finissait pendant son fondu. |
| `Mix_FadeInMusic()` et `Mix_FadeOutMusic()`, `SDL_mixer/music.c:758` | La musique devenait muette si le fondu était plus court qu'un buffer. Pendant un fondu de fin, une musique répétée repassait un instant à plein volume à chaque reprise. |
| `Mix_FreeMusic()` et `Mix_PlayMusic()`, `SDL_mixer/music.c:558` et `:763` | Attente sans fin quand la musique en cours était en pause au milieu d'un fondu de fin. |
| `Mix_Playing()` et `Mix_ChannelFinished()`, `SDL_mixer/mixer.c:283` et `:964` | Une voie arrêtée paraissait jouer encore. La fin d'un son très court et répété n'était jamais annoncée. |
| `Mix_GroupChannel()`, `Mix_Volume()` et `Mix_SetDistance()`, `SDL_mixer/mixer.c:1178`, `:928` et `effect_position.c:754` | La première écrivait après le tableau des voies, la deuxième divisait par zéro s'il n'y avait aucune voie, la troisième écrivait 2 octets après le buffer en mono. |
| `Mix_SetPosition()`, `SDL_mixer/effect_position.c:1549` | Un angle négatif s'entendait du mauvais côté. |
| Musiques WAV, `SDL_mixer/wavestream.c:177` | Un fichier coupé donnait un bruit fort et sans fin. Un fichier sans données bloquait `Mix_LoadMUS()`. Les blocs qu'ajoutent Pro Tools, Reaper ou Logic faisaient refuser le fichier et libérer deux fois la même mémoire. |
| `Mix_SetMusicPosition()`, `SDL_mixer/dynamic_ogg.h:42` et `music_ogg.c:230` | Elle n'avait aucun effet sur un OGG. Une musique relancée commençait par un bout de l'ancienne position. |
| Fichiers jamais refermés, `SDL_mixer/wavestream.c:123`, `music_mod.c:146`, `mixer.c:586`, `music.c:397` et `load_aiff.c:239` | Après seize musiques WAV ou MOD, plus aucun fichier ne s'ouvrait dans le simulateur. La limite de la console est inconnue. |
| `TTF_RenderGlyph_Solid()` et ses voisines, `SDL_ttf/SDL_ttf.c:1261`, `:1530` et `:1774` | En style souligné, elles écrivaient hors de l'image pour les caractères bas, comme « - » ou « _ ». |
| `IMG_Load()`, `SDL_image/IMG_bmp.c:328`, `:341` et `IMG_png.c:374` | Un BMP de 32 bits ordinaire était invisible. Les BMP à masques et les PNG gris avec une couleur transparente avaient des couleurs fausses. |

**Musiques MOD, S3M, XM, IT et MED** (`src/libmikmod/` et `src/modplay/`)

| Fonction | Problème |
|---|---|
| Second morceau, `libmikmod/playercode/mloader.c:496` | Le charger pendant que le premier jouait coupait des notes et perdait des voies. |
| Fichiers coupés, `libmikmod/loaders/load_it.c:231`, `load_gdm.c`, `load_med.c:334` et `load_dsm.c:286` | Un fichier IT ou GDM figeait la console, un MED écrivait hors de ses tables, un DSM lisait hors des siennes. |
| Fichiers abîmés, `libmikmod/loaders/load_gdm.c:197`, `load_mtm.c:160`, `load_amf.c:538`, `load_it.c:348`, `load_med.c:530` et `playercode/mplayer.c:2526` | Des valeurs impossibles (voies, positions, longueurs) faisaient lire ou écrire MikMod hors de ses tables, ou le bloquaient. Onze formats étaient touchés, dont IT, XM, MED et MOD. |
| Morceaux MED, `libmikmod/loaders/load_med.c:362` et `:414` | Quand un motif avait moins de voies qu'un autre, ses notes sortaient sur la mauvaise voie et à la mauvaise ligne. |
| Commentaires des FAR, MTM et ULT, `libmikmod/playercode/mloader.c:123` | Ils étaient lus après la fin de leur bloc. |
| Lecture, `libmikmod/playercode/virtch2.c:636` et `mplayer.c:1452` | Les instruments à boucle très courte étaient muets, et deux effets de volume des XM se répétaient à tort. |
| `MikMod_RegisterAllDrivers()` | Une application qui l'appelait échouait à l'édition de liens. |
| `modplay_init()` et la lecture, `modplay/modplay.c:336`, `effects.c:484` et `:768` | Un fichier absent, l'effet E90 ou l'effet 9xx sur une voie vide faisaient planter l'application. Un S3M au tempo inférieur à 32 la bloquait. |
| Chargement, `modplay/s3m.c`, `xm.c:55` et `mod.c:314` | Un fichier coupé ou abîmé était lu hors du buffer. Une seule note inhabituelle faisait refuser tout un MOD. |
| Effets de `modplay` | Une trentaine d'effets étaient faux : volume sans note, glissements, trémolo, sauts, reprise du morceau. |
| `MODFILE_TriggerSFX()`, `src/modplay/` | Les bruitages ne s'entendaient pas. |
| `modplay_loadxm_from_buffer()`, `modplay/modplay_a320.c:61` | Elle ne libérait jamais rien : environ 26 Ko perdus par chargement. |

**SML, clavier à l'écran et matériel**

| Fonction | Problème |
|---|---|
| Variables du clavier, `src/smlgui/vrtkey.c:12` | Environ 25 variables étaient partagées avec l'application (`font`, `width`, `height`, `state`…). Ouvrir le clavier changeait celles du jeu, sans avertissement. |
| `vrtkey_open()`, `src/smlgui/vrtkey.c:216` et `:355` | Le texte pouvait dépasser la longueur maximale et écraser la mémoire du jeu. Un texte long sortait de son cadre. |
| `gfx_init()`, `src/sml/graphics.c:277` | Elle acceptait un écran de 8 bits par pixel, puis écrivait deux fois trop loin. Elle ignorait l'écart entre deux lignes. |
| `gfx_tex_save_tga()` et `sprite_save()`, `src/sml/graphics.c:435` et `sprite.c:191` | Sur une carte pleine, elles annonçaient une réussite alors que le fichier était coupé. |
| `gfx_line_draw()` et `gfx_tri_fill_draw()`, `src/sml/graphics.c:534` et `:813` | Tracé faux au-delà de 32 767 pixels de large. |
| `sound_play()`, `src/sml/sound.c:334` | Sans `sound_init()`, ou si celle-ci avait échoué, elle attendait sans fin. |
| `mtaudio_pause()`, `src/sml/mtaudio.c:27` | La pause survivait à la fermeture du son : à la réouverture, tout restait muet. |
| `wav_load()`, `src/sml/wav.c:99` | Elle acceptait les WAV de 24 bits, qui n'étaient ensuite jamais joués. Ils le sont maintenant. |
| `fix16_div()` et `fix16_sadd()`, `src/sml/fixmath.c:188` et `:123` | La première arrondissait mal quand les signes diffèrent. La seconde donnait 0 pour deux fois la plus petite valeur. |
| `fract32_create()`, `src/sml/fixmath.c:352` | `fract32_create(1, 2)` valait 1 au lieu de 1/2. La friction d'`AstroLander` n'agissait donc pas. |
| `control_lock()`, `src/sml/control.h:77` | (*) Son unité avait changé sans que la documentation le dise. |
| `dma_wait()`, `src/jz4740/dma.c:149` | Elle attendait un pas de 10 ms de trop. |
| `asm_disassemble()`, `src/jz4740/asm.c` | Décalages, sauts et instructions système faux. |
| En-têtes `audio.h`, `cache.h` et `jz4740.h`, `include/dingoo/` | Les deux premiers annonçaient 36 fonctions qui n'existent nulle part. Dans le troisième, 47 macros de registres ne se compilaient pas ou visaient les mauvais bits. |
| En-tête `fastmem.h`, `include/dingoo/fastmem.h:96` | (*) Inclus directement dans un fichier C++, il ne se compilait pas. |
| `fgl_image`, `src/fgl_image/` | Cette bibliothèque, qui n'est pas installée, écrivait hors de l'image. Son en-tête la dit maintenant inachevée. |

**Bibliothèque C, C++ et threads** (`src/libc/`, `src/libstdc++/` et `src/pthread/`)

| Fonction | Problème |
|---|---|
| `open()`, `libc/fcntl.c:24` | Avec `O_WRONLY` ou `O_EXCL`, elle effaçait le fichier existant. |
| `open()`, `libc/fcntl.c:82` | Au neuvième fichier ouvert, elle écrivait dans un bloc de mémoire déjà libéré. |
| `fdopen()` et `fclose()`, `libc/stdio.c:211` et `:237` | Chaque `open()` suivi de `fdopen()` et de `fclose()` perdait une place, et menait au bug précédent. |
| `open()`, `libc/fcntl.c:62` | Appelée au même instant par deux tâches, elle pouvait leur donner le même numéro. |
| Chemins, `libc/stdio.c:87` et `libc/stdlib.c:350` | `../image.png` devenait un chemin mal formé. `stat("a:")`, `chdir("a:")` et `realpath("a:")` lisaient après la fin du texte. |
| `closedir()`, `libc/dirent.c:89` | Elle laissait la recherche ouverte quand tout le dossier avait été lu. |
| `exit()` et `assert()`, `libc/entry_point.c:169` | Dans un constructeur C++, elles faisaient planter l'application. Dans une fonction `atexit()`, elles provoquaient une boucle sans fin. |
| Ordre de fin, `libc/entry_point.c:178` | Les destructeurs C++ passaient avant les fonctions `atexit()`, et `init_priority` était suivi à l'envers. |
| `raise()` et `longjmp()`, `libc/signal.c:23` et `libc/setjmp.c:43` | Sans fonction associée au signal, la première faisait planter l'application. `longjmp(env, 0)` repartait comme au premier passage. |
| `rand()`, `libc/stdlib.c:11` | `rand() & 1` alternait exactement entre 0 et 1, et `rand() % 4` se répétait tous les quatre tirages. |
| `atof()`, `libc/stdlib.c:158` | `atof("1e3")` donnait 1. |
| `limits.h` et `stdint.h`, `libc/` | `INT_MIN` devenait positif dans certains calculs, et `UINT8_C(200)` était négatif. |
| `puts()`, `fputc()`, `fmemopen()`, `write()`, `isprint()`, `strncpy()`, `strtol()`, `strtod()` et `rint()` | Résultats faux dans des cas précis. |
| `new`, `libstdc++/new.cpp:4` | Quand la mémoire manquait, le constructeur était quand même lancé, à l'adresse 0. |
| En-têtes C++, `include/stlport/` | `std::strlen()`, `std::sqrt()` ou `new(std::nothrow)` ne se compilaient pas. |
| `ungetc()` et 22 autres fonctions du C | Elles n'existaient pas, même si certaines étaient annoncées. |
| `pthread_create()`, `pthread/pthread.c:91` | La pile était donnée à l'envers : chaque thread écrasait la mémoire de l'application. Il n'y avait pas non plus de mutex. |

**Images, compression, MP3 et OGG**

| Fonction | Problème |
|---|---|
| `deflateInit2()`, `src/zlib/deflate.c:820` | Au niveau 0 avec `Z_RLE`, la compression écrivait hors de sa mémoire et perdait les données. |
| `inflateBack()`, `src/zlib/infback.c:569` | Elle acceptait certaines données abîmées, et recopiait alors un reste de mémoire. |
| `mad_frame_decode()`, `src/libmad/layer3.c:2632` | Une trame trop grande, possible dans un MP3 abîmé, arrêtait l'application. |
| `ov_raw_seek()` et `ov_time_tell()`, `src/tremor/vorbisfile.c:1321` | Avec un fichier fait de plusieurs OGG mis bout à bout, la première utilisait de la mémoire libérée et la seconde donnait un temps faux. Un premier morceau très court n'était pas joué. |
| `ov_pcm_seek()`, `src/tremor/vorbisfile.c:1557` | Elle pouvait ne jamais se terminer quand un paquet s'étend sur plusieurs pages. |
| `ov_open_callbacks()`, `src/tremor/vorbisfile.c:900` | Elle faisait planter l'application si une page d'en-tête manquait. |

**Outils, compilation et exemples**

| Où | Problème |
|---|---|
| `tools/elf2app/src/elf2app.c` | Lancé par le `PATH`, il créait sans message une application où aucune fonction du système ne marchait. |
| `tools/elf2app/src/elf.c:126` | La mémoire annoncée au système était trop petite, de 16 octets au plus, si une variable était alignée sur 32 octets. |
| `tools/tga2sprite/` | Dépassement de mémoire sur un PC en 64 bits dès la deuxième image. Les TGA de 16 ou 32 bits et les TGA compressés étaient lus de travers, sans message. |
| `tools/mipstools_fix/` | La lettre de lecteur était ignorée. |
| `Makefile` | Une bibliothèque qui ne se compilait pas n'arrêtait pas `make`. `make install_full` et `make documentation` ne faisaient rien, et `make install` gardait l'ancienne `libgcc`. |
| `samples/testthread/main.c` | Quitter sans avoir lancé de tâche provoquait une attente sans fin. |
| `samples/AstroLander/` | L'explosion du vaisseau n'était jamais visible, et chaque lancement ajoutait un score. |
| `samples/tga_viewer_sim/` | Le message d'erreur restait affiché, et « suivante » après « précédente » se trompait d'image. |
| `samples/SDLPong/` et exemples de son | Leurs boucles d'attente ne rendaient jamais la main au système. |

### 6.4 Trouvés lors de la troisième passe

Cette passe cherchait de la vitesse. Réécrire une fonction oblige à la comparer à l'ancienne sur des milliers de cas, et ces comparaisons ont révélé d'autres bugs. Tous ont été constatés par l'exécution, sauf mention « lu ». Presque tous étaient déjà dans les bibliothèques d'origine.

**SDL et ses modules** (`src/SDL/`)

| Fonction | Problème |
|---|---|
| Copie d'une image de 32 bits vers une surface de 8 bits, `src/video/SDL_blit_N.c:872` | Avec la palette standard de 256 couleurs, chaque ligne prenait la couleur de son premier point. |
| Transparence vers une surface qui a elle-même un canal alpha, `src/video/SDL_blit_1.c:363`, `SDL_blit_0.c:343` et `SDL_blit_A.c:2665` | Les points dessinés y devenaient transparents : images de 1 ou 8 bits avec `SDL_SetAlpha()`, ou images ARGB sur une surface ARGB 1555. |
| Mélange vers une surface de 32 bits, `src/video/SDL_blit_A.c:2793` | Son canal alpha pouvait changer d'un niveau. |
| Images de 1 bit, `src/video/SDL_blit_0.c:466` | Avec une couleur transparente et `SDL_SetAlpha()`, elles n'étaient jamais dessinées. |
| `SDL_DisplayYUVOverlay()`, `src/video/SDL_yuv_sw.c:364` à `:926` | Vidéo agrandie deux fois : formats YUY2, UYVY et YVYU faux sur un écran plus large qu'elle, et plantage à une position impaire. Une largeur impaire donnait aussi une image fausse, et une vidéo étirée en 24 bits pouvait être décalée à chaque ligne. |
| `SDL_LoadWAV()`, `src/audio/SDL_wave.c:117` et `:301` | Un son ADPCM abîmé faisait lire ou écrire hors des buffers. |
| `Mix_LoadWAV_RW()`, `SDL_mixer/mixer.c:531` | Un AIFF de 3 voies écrivait jusqu'à 4 octets après le buffer. |
| `IMG_Load()`, `SDL_image/IMG_png.c:302` | Un PNG coupé était complété par un reste de mémoire, ou lu pendant très longtemps. Il est maintenant refusé. |
| `TTF_RenderUTF8_Solid()`, `SDL_ttf/SDL_ttf.c:1084` | Mauvais caractères après `TTF_ByteSwappedUNICODE(1)`. |
| `TTF_RenderUNICODE_Solid()` et ses voisines, `SDL_ttf/SDL_ttf.c:1109`, `:1358` et `:1619` | Avec un fort crénage, une lettre pouvait commencer avant l'image et écrire juste avant ses pixels. |

**Musiques et sons**

| Fonction | Problème |
|---|---|
| Boucles jouées à l'envers, `src/libmikmod/playercode/virtch.c:638` | La note s'arrêtait si un tick finissait juste au début de la boucle. |
| `DMODE_HQMIXER`, `src/libmikmod/playercode/virtch2.c:553` | Une note bien plus aiguë que la longueur de sa boucle était lue après la fin du son. |
| Modules coupés, `src/libmikmod/playercode/sloader.c:225` | La fin manquante d'un son était remplacée par du bruit. |
| `MODFILE_SetFormat()`, `src/modplay/modplay.c:512` | Baisser la fréquence pendant la lecture faisait écrire avant le buffer. |
| Fichiers OGG aux en-têtes abîmés, `src/tremor/info.c:215`, `codebook.c:28`, `floor0.c:136` et `res012.c` | Sur 7 200 fichiers abîmés au hasard, 205 plantaient et 44 bloquaient l'application. Il n'en reste aucun. |
| Paquets OGG abîmés, `src/tremor/synthesis.c:27` | Un paquet vide ou faux pouvait faire lire l'adresse 0, diviser par zéro ou lire hors des tables. |
| `ov_open_callbacks()`, `src/tremor/vorbisfile.c:478` | Un fichier fait de plusieurs morceaux dont l'un est abîmé perdait la mémoire des morceaux déjà lus : 63 Ko pour trois morceaux. |
| `ov_read()`, `src/tremor/vorbisfile.c:1827` | Avec une taille négative, elle reculait jusqu'avant le début du buffer. |
| Courbe d'un seul coefficient, `src/tremor/floor0.c:136` | Ce réglage, permis mais très rare, donnait un son faux. |

**Compression** (`src/zlib/`)

| Fonction | Problème |
|---|---|
| `deflate()` avec `Z_FIXED`, `deflate.c:300` | C'est un défaut connu, le [CVE-2018-25032](https://nvd.nist.gov/vuln/detail/CVE-2018-25032) : certaines données étaient mal compressées, et de la mémoire pouvait être écrasée. |
| `deflateParams()`, `deflate.c:412` et `:1463` | Changer de réglage avec un buffer de sortie presque plein perdait des données. Passer au niveau 0 écrivait jusqu'à 2 octets hors de la mémoire. |
| `deflate()` avec `Z_RLE`, `deflate.c:1742` | Elle lisait un octet après sa fenêtre. |
| `inflateBack()`, `infback.c:575` | Elle acceptait encore certaines données abîmées, et recopiait alors un reste de mémoire. |

### 6.5 Limites connues

**Calculs, textes et dates**

- **Petits angles.** `fix16_asin()` et `fix16_atan()` sous-estiment les petites valeurs, jusqu'à 21 % : la première donne 0,090 pour 0,1, au lieu de 0,100. C'est l'approximation de libfixmath.
- **Formats de `sprintf()`.** `%e`, `%g` et `%a` s'écrivent comme `%f`. Quant à `%.0f`, il arrondit 0,5 à 1, alors que Linux choisit le chiffre pair.
- **Dates.** `localtime()` et `mktime()` ignorent les fuseaux horaires : l'heure est celle réglée sur la console.
- **Un peu plus lent qu'avant.** `rand()` prend 34 cycles au lieu de 23, et `fract32_create()` 58 au lieu de 46. C'est le prix d'un résultat juste.

**Affichage et son**

- **Attente du pilote SDL.** Avant chaque affichage, il attend la fin du transfert précédent sans rendre la main. Le système ne sait attendre que par pas de 10 ms, plus que la durée du transfert (déduit).
- **`SDL_DOUBLEBUF` et câble TV.** Si l'on branche le câble pendant le jeu, le téléviseur peut afficher le mauvais des deux buffers (déduit).
- **WAV « extensibles »** (code 0xFFFE). `wav_load()` et les musiques de SDL_mixer les refusent. Ils sont fréquents en 24 bits.
- **`sound_stop(0)`** arrête tous les sons, musique comprise. Or `sound_play()` renvoie 0 quand seize sons jouent déjà : il faut vérifier ce numéro avant de le donner à `sound_stop()`. L'exemple `AstroLander` compte sur ce fonctionnement, maintenant décrit dans l'en-tête.
- **Images de 1 bit.** Une copie qui commence ailleurs qu'à la première colonne est fausse, comme dans la SDL officielle.
- **Musiques de SDL_mixer.** Seuls les WAV, AIFF, OGG et modules (MOD, S3M, XM, IT…) sont compilés, pas les MP3 ni les MIDI. `Mix_SetMusicPosition()` et `Mix_RewindMusic()` renvoient une erreur pour un WAV, comme dans la version officielle.
- **Effets rares de `modplay`.** E3x, Lxx, X1x et X2x sont absents. Un glissement vers le grave n'a pas de limite, E6x et EEx se gênent sur une même ligne, et Qxy ne compte pas tout à fait comme les programmes d'origine.
- **Fichiers abîmés.** Un MP2 abîmé peut faire lire 4 Ko après son buffer, sans effet attendu.

**Bibliothèque C, C++ et threads**

- **Fonctions absentes.** `tmpfile()` et `system()` n'existent pas. En C++, `<iostream>` et `<sstream>` non plus.
- **`new` sans `<new>`.** Un fichier qui n'inclut pas cet en-tête lance encore le constructeur quand la mémoire manque. L'option `-fcheck-new` de GCC l'évite.
- **pthread.** Les conditions, les clés, les attributs et `pthread_once()` n'existent pas. L'en-tête le précise.
- **Deux tâches dans un même fichier.** Aucune ligne n'est perdue, mais l'ordre de deux lignes peut très rarement changer.
- **zlib.** Après une erreur de données, `inflateMark()` peut donner une position différente de celle de la version d'origine. Rien dans le SDK n'utilise cette fonction. Celles que zlib a reçues depuis la version 1.2.5, comme `gzfread()` ou `uncompress2()`, n'existent pas.

**Outils et code inachevé**

- **`fgl_image`.** Les images compressées, les palettes de 16 couleurs ou moins et les changements de taille restent faux. Cette bibliothèque n'est pas installée.
- **`asm_disassemble()`** ignore encore quelques instructions, comme `lwl` ou `clz`.
- **Mémoire fragmentée.** La bibliothèque note l'adresse des blocs de plus de 252 octets dans des tables de 1 Ko qu'elle demande elle aussi au firmware, et découpe les petits dans des pages. Une de ces tables, ou des pages encore en partie occupées, peuvent se trouver entre deux grands blocs libres, qui ne se rejoignent alors plus.

### 6.6 Trouvés en lisant le firmware officiel

Le petit firmware du banc était plus accommodant que le vrai : ces défauts passaient tous les essais. Il a été refait d'après la lecture du firmware (voir l'[annexe B](#annexe-b-refaire-les-mesures)), et chacun a maintenant son essai. Tous sont corrigés, sauf mention contraire. Aucun n'a été observé sur une console.

| Fonction | Problème | Effet sur la console |
|---|---|---|
| Horloge fine, `src/libc/time.c:23` | Elle cherchait un compteur qui n'existe pas. | `clock()`, `SDL_GetTicks()` et `SDL_Delay()` avançaient encore par pas de 10 ms (voir [3.15](#315-affiner-lhorloge-et-les-attentes)). |
| `time()`, `src/libc/time.c:107` | Elle lisait un compteur dont le firmware se sert pour compter les pas. | Elle partait de zéro à l'allumage et avançait cent fois trop vite. |
| Pile des threads : `src/sml/sound.c:619`, `src/sml/mtaudio.c:78`, `src/SDL/src/audio/dingoo/dingoo_sound.c:35` et `src/pthread/pthread.c:173` | La tâche démarre 4 octets au-dessus de l'adresse donnée à `OSTaskCreate()`. Le SDK donnait un multiple de 8. | Un `double` ou un `long long` passé à `printf()` depuis un thread était lu de travers. |
| `cacheflush(…, ICACHE)`, `src/libc/sys/cachectl.h` | Elle ne réécrivait pas le cache de données en mémoire. | Un recompilateur pouvait exécuter du code périmé. |
| `fopen()` avec `"w+"`, `src/libc/stdio.c:274` | Le firmware ne vide pas le fichier avec ce mode. | La fin de l'ancien contenu restait après une sauvegarde plus courte. |
| `fopen()`, `stat()` et `opendir()` | Le firmware renvoie −1, et non `NULL`, quand la mémoire lui manque. Il recopie le chemin dans 260 caractères et le mode dans 10, sans contrôle. | Plantage, ou débordement dans la mémoire du firmware. |
| `remove()`, `include/dingoo/fsys.h:30` | Elle passait par une conversion que le firmware ne sait faire que dans cinq de ses tâches. | Elle échouait depuis n'importe quel thread. |
| `stat()`, `src/libc/stdio.c` | Elle fermait une recherche que le firmware n'avait pas ouverte quand le chemin n'existait pas. | Le firmware recevait ce que la pile contenait. |
| `fflush()`, `src/libc/stdio.c:639` | Elle faisait écrire tous les disques au firmware, qui ne sait pas le faire pour un seul fichier. | Très lent pour un journal. |
| `fileno()` d'un fichier de `fopen()` | Elle renvoyait −1. | `fstat(fileno(f))`, courant dans les programmes portés, échouait. |
| `SDL_OpenAudio()`, `src/SDL/src/audio/dingoo/SDL_dingooaudio.c:219` | Elle transmettait telle quelle la fréquence demandée. | Hors des neuf fréquences de la console, le son sortait à 8 000 Hz. |
| `mtaudio`, `src/sml/mtaudio.c:38` | Il regardait toutes les 10 ms si un buffer était libre. | Des buffers de moins de 10 ms étaient joués avec des trous. |
| `mtaudio_buffer_set()` avant `mtaudio_init()`, `src/sml/mtaudio.c:118` | La sortie du son était ouverte deux fois. | 0,3 s perdue, et une sortie jamais refermée. |
| `cpu_clock_set()`, `src/jz4740/cpu.c:47` | Jusqu'à 333 MHz, la mémoire recevait la moitié de la fréquence du processeur. | 165 MHz pour la mémoire à 330 MHz, là où le firmware ne lui donne jamais plus de 140. |
| Commandes de `pcm_ioctl()`, `include/dingoo/audio.h:21` | À partir de 5, leurs numéros n'étaient pas ceux de ce firmware. | La commande 5 règle un gain et peut couper le casque. Le SDK ne s'en servait pas. |
| `GUI_Unlock()`, `tools/elf2app/import:127` | Elle était cherchée sous le nom `GUI_Unloc`. | L'application se figeait si elle l'appelait. |
| `strncasecmp()` | Celle du firmware, que les applications appelaient, compare mal. | Résultats faux. Le SDK a maintenant la sienne. |
| `<stdbool.h>`, `src/libc/stdbool.h:20` | Il définissait `TRUE`, `FALSE` et `bool_t`. | Conflits avec les sources des émulateurs. |
| Makefiles des exemples | Ils donnaient `-nodefaultlibs` à l'éditeur de liens. | L'ancien la lisait comme `-n` ; un récent la refuse. |
| `printf()`, `stderr` et `perror()`, `src/libc/stdio.c:602` | Ils n'écrivaient nulle part. | Aucune trace pendant la mise au point d'un portage. |
| `memset()`, `src/libc/mips32_string.S:397` | Un bloc de 512 octets manquait de peu le chemin rapide. | Voir [3.17](#317-servir-les-émulateurs). |
| Constructeurs d'une application compilée avec GCC 12, `src/dingoo/dingoo.xn` | Le script de l'éditeur de liens jetait la section où ce compilateur les range. | Une fonction marquée `constructor` n'était jamais appelée, sans avertissement. |

Deux limites restent, signalées dans les en-têtes : `lcd_get_cframe()` renvoie `NULL` tant que la sortie TV n'a pas servi, et `LcdGetDisMode()` est vide.

### 6.7 Trouvés lors de la cinquième passe

Cette passe a essayé les fonctions qu'aucun test n'appelait, donné des fichiers abîmés aux lecteurs et comparé les bibliothèques à leurs versions officielles (voir [2.1](#21-mesures)). Les défauts ont été constatés par l'exécution, sauf mention « lu » et une partie des corrections reprises de FreeType. Lancés avec le SDK du début de la passe, les essais d'aujourd'hui trouvent des résultats faux dans vingt applications, et onze s'arrêtent avant la fin, bloquées ou plantées. Avec le SDK actuel, tous réussissent.

**Fichiers et bibliothèque C** (`src/libc/`)

| Fonction | Problème |
|---|---|
| `rename()`, `stdio.c:793` | Elle échouait si le nouveau nom était déjà pris, car le firmware refuse. Une sauvegarde écrite à côté puis renommée ne marchait donc que la première fois. |
| `remove()` et `mkdir()`, `stdio.c:784` et `:1026` | Le firmware coupait un chemin de plus de 260 caractères : un autre fichier pouvait être effacé. |
| `stat()` et `chdir()`, `stdio.c:1045` et `unistd.c:107` | Un chemin trop long écrasait la pile. |
| `opendir()` et `chdir()`, `dirent.c:35` et `unistd.c:107` | Elles acceptaient un dossier absent, et `opendir()` un simple fichier. |
| `freopen()`, `stdio.c:383` | Rouvrir le même fichier pour le relire donnait un fichier vide. |
| `fseek()`, `stdio.c:502` | Un déplacement avant le début réussissait, et menait à la fin du fichier. |
| `errno` | La plupart des fonctions de fichiers ne disaient pas pourquoi elles échouaient. |
| `fcntl(…, F_SETFL)`, `fcntl.c:102` | Elle ne lisait pas la valeur reçue. |
| `getcwd(NULL, 0)`, `unistd.c:71` | Elle était refusée. |
| `realpath(chemin, NULL)`, `stdlib.c:308` | Pour un chemin complet, elle renvoyait le texte reçu, et non un bloc à libérer. |
| `setlocale()`, `locale.c:20` | Elle renvoyait `NULL`, même pour demander le nom de la langue. |
| `calloc()`, `malloc.c:184` | Une taille de plus de 4 Go donnait un bloc trop petit. |
| `sscanf()` | Les applications appelaient celle du firmware, qui refuse `%[`, `%n`, `%p`, `%lld`, `%hhd` et `%Lf`. Celle du SDK, `sscanf.c:143`, ne servait à personne et avait ses propres défauts. |
| `logb()`, `src/libm/s_logb.c:23` | Elle donnait −1 022 pour tous les nombres les plus petits (dénormalisés). |

**3D** (`src/fgl/`)

| Fonction | Problème |
|---|---|
| `fgl_viewport()`, `fgl_transform.c:171` | Avec `fgl_ortho_2d()`, tout était dessiné un pixel trop à gauche et trop haut : 638 pixels faux pour une diagonale de 320 points. |
| `fgl_ortho()`, `fgl_transform.c:123` | La profondeur était fausse. |

**SDL** (`src/SDL/src/`)

| Fonction | Problème |
|---|---|
| Images de 16 bits transparentes, `video/SDL_blit_A.c:2620` | Leurs points opaques étaient mélangés au fond, à 6 % en ARGB 4444 et à moitié en ARGB 1555. SDL 1.2.15 a le même défaut. |
| Conversion de ces images en 32 bits, `video/SDL_blit_N.c:1415` | Leurs points opaques ne l'étaient plus. |
| Images transparentes sur un écran de 8 bits, `video/SDL_blit_A.c:107` | Les points invisibles changeaient quand même la couleur de l'écran, et les points opaques avaient une couleur voisine de la bonne. |
| `SDL_GetRGB()` et `SDL_GetRGBA()`, `video/SDL_pixels.c:429` et `:395` | Valeurs fausses pour les couleurs de moins de 4 bits ou de plus de 8. Un point opaque en ARGB 1555 donnait 128 au lieu de 255. |
| Points au-delà de la dernière couleur de la palette, `video/SDL_pixels.c` | Ils prenaient la couleur que donnait la mémoire voisine. |
| `SDL_LoadBMP()` et `IMG_LoadBMP_RW()`, `video/SDL_bmp.c:86` et `SDL_image/IMG_bmp.c:235` | Elles acceptaient 2 ou 12 bits par point, qu'elles ne savent pas lire. |
| `SDL_CreateRGBSurface()`, `video/SDL_surface.c:176` | Elle acceptait une taille négative. |
| `SDL_sscanf()`, `stdlib/SDL_string.c:732` | 35 lectures fausses sur les 47 essayées. |
| `SDL_strtod()` et `SDL_strtoll()`, `stdlib/SDL_string.c:653` et `:607` | La première ignorait l'exposant, et la seconde s'arrêtait à un espace au début. |
| `SDL_ltoa()` et `SDL_lltoa()`, `stdlib/SDL_string.c:457` et `:555` | Le plus petit nombre s'écrivait « - ». |
| `SDL_iconv()`, `stdlib/SDL_iconv.c:207` | Elle refusait le russe, le thaï et beaucoup d'autres écritures, et lisait des nombres de 16 et 32 bits à des adresses impaires, ce qui fige la console. |

**Images** (SDL_image et `src/libpng/`)

| Fonction | Problème |
|---|---|
| `IMG_Load()` d'une icône de Windows, `SDL_image/IMG_bmp.c:567` | Les icônes de 2 ou 16 couleurs étaient refusées ou brouillées, celles de 24 bits refusées, et celles de 32 bits perdaient leurs bords lisses. |
| La même, au milieu d'un autre fichier | L'image était cherchée depuis le début de ce fichier. |
| La même, avec plus de 256 couleurs | Écriture après la palette, sur la pile (CVE-2017-14442). |
| `png_set_rgb_to_gray()` avec une palette transparente, `pngrtran.c:1165` | Chaque ligne était plus longue que ce qu'annonce `png_get_rowbytes()` : 23 octets écrits après le buffer, avec une image normale (CVE-2011-2690). |
| `png_set_expand()` et `png_set_shift()` ensemble, `pngrtran.c` | Couleurs décalées deux fois et transparence perdue. |
| `png_set_text()`, `pngset.c:635` | Après `png_free_data()` ou un manque de mémoire, elle écrivait à une adresse proche de 0 (CVE-2016-10087 et CVE-2011-3048). |
| Palette trop longue, `pngset.c:435` et `pngrutil.c:492` | Elle était acceptée au-delà de ce que permet le nombre de bits par point (CVE-2015-8126). |
| Date avec un mois 0, `pngset.c:800` | La conversion en texte lisait avant la liste des mois (CVE-2015-7981). |
| Bloc `hIST` de longueur impaire, `pngrutil.c:1506` | L'image devenait illisible. |
| Bloc `sCAL` trop court, `pngrutil.c:1781` | Lecture après sa fin (CVE-2011-2692). |
| Titre fait d'espaces, `pngwutil.c:1224` | Écriture avant le buffer (CVE-2015-8540). |
| Texte compressé, `pngrutil.c:304` | Sa taille pouvait dépasser 32 bits (CVE-2011-3026, lu). |
| Messages d'erreur, `pngerror.c:157` | 64 octets étaient recopiés, même d'un message plus court. |

**Textes** (SDL_ttf et `src/freetype2/`)

| Fonction | Problème |
|---|---|
| `TTF_RenderGlyph_Solid()`, `SDL_ttf.c:1347` | Image trop large : 16 points au lieu de 7. |
| `TTF_RenderGlyph_Solid()`, `_Shaded()` et `_Blended()` en souligné, `:1347`, `:1554` et `:1753` | Le trait passait sur la lettre. |
| Texte UTF-8 coupé au milieu d'un caractère, `:775` | Lecture après la fin du texte. |
| Polices de symboles et anciennes polices de Mac, `:246` | Leurs caractères n'étaient pas trouvés. |
| Lettres plus basses que la police ne l'annonce, `:428` | Le bas était coupé. |
| Police abîmée de hauteur nulle, `:246` | Division par zéro : la console se fige. |
| Polices à chasse fixe, FreeType | Chaque caractère prenait la largeur du plus large. |
| Lettres en images de 2 ou 4 bits par point, FreeType | Elles étaient lues comme si elles n'avaient que 1 bit. |
| Polices abîmées, FreeType | 569 fichiers faisaient planter la bibliothèque en 100 secondes d'essais : lettres faites d'elles-mêmes, tables trop courtes ou absentes, mémoire déjà rendue. Les corrections officielles de dix-huit failles (CVE-2010-2520 à CVE-2014-9669) ont été reprises. |

**Sons et musiques** (`src/SDL/SDL_mixer/`)

| Fonction | Problème |
|---|---|
| Voie qui n'existe pas, `mixer.c:814` et ses voisines | Avec 8 voies, `Mix_PlayChannel(8)` écrivait après la fin du tableau. |
| `Mix_Resume()` sans pause, `mixer.c:1163` | Elle repoussait la fin du son. |
| `Mix_Pause()` deux fois de suite, `mixer.c:1144` | Un son lancé pour une durée donnée s'arrêtait trop tôt. |
| Pause pendant un fondu, `mixer.c:1163` | Le volume sautait à la reprise. |
| `Mix_FadeOutChannel()` et `Mix_ExpireChannel()` pendant une pause, `mixer.c:1022` et `:869` | Le temps passé en pause faussait la durée demandée. |
| Son lancé avec un fondu par la fonction de fin, `mixer.c:888` | Il restait muet. |
| `Mix_QuickLoad_WAV()`, `mixer.c:656` | Un bloc de taille impaire la faisait sortir du fichier. |
| `Mix_AllocateChannels()`, `mixer.c:479` | Sans assez de mémoire, elle perdait les voies en cours. |
| `Mix_LoadMUS()`, `music.c:381` | Elle ouvrait le fichier deux fois, et se fiait à son nom : un OGG nommé `.wav` était refusé. |
| `Mix_LoadMUS_RW()`, `music.c:1217` | Elle fermait la source de l'application quand c'était un OGG. |
| Musique en boucle, `music.c:211` | Jusqu'à un buffer de silence à chaque tour. |
| `Mix_PlayingMusic()`, `music.c:1151` | Elle pouvait renvoyer 0 entre deux tours. |
| Musique devenue illisible (carte retirée) | Un WAV continuait sans fin. |
| `Mix_FadeInMusicPos()` avant `Mix_OpenAudio()`, `music.c:742` | Division par zéro : la console se fige. |
| Fichiers VOC, `load_voc.c:119` et `:328` | Un marqueur faisait refuser le fichier, et un bloc vide ou un silence de 16 bits faisait perdre la suite. Un fichier coupé finissait par des octets quelconques, et un bloc 8 en mono causait une division par zéro. |

**OGG** (`src/tremor/`)

| Fonction | Problème |
|---|---|
| `ov_pcm_seek()` et `ov_pcm_seek_page()`, `vorbisfile.c:1571` et `:1391` | Après un déplacement à la fin du fichier, ou raté, la suivante menait ailleurs que la position annoncée. Le dernier Tremor a le même défaut. |
| `ov_open_buffer()`, `vorbisbuffer.c:102` | Deux OGG ouverts en mémoire se gênaient : 43 lectures justes sur 120. La fin des données était aussi placée un octet trop loin. |
| `ivorbisbuffer.h` | Il définissait deux variables : deux fichiers qui l'incluent ne pouvaient pas être liés avec GCC 10 ou plus récent. |
| Courbe de plus de 63 points, `floor1.c:71` | Un en-tête abîmé faisait écrire après la table. |
| Valeurs d'une courbe, `floor1.c:359` | Elles pouvaient sortir de leur table. |
| `ov_bitrate()`, `vorbisfile.c:1088` | Un fichier de durée nulle causait une division par zéro. |
| `ov_bitrate_instant()`, `vorbisfile.c:1128` | Le débit était arrondi : 88 200 bits par seconde au lieu de 126 114. |

**Musiques avec modplay** (`src/modplay/`)

| Sujet | Problème |
|---|---|
| Trémolo d'une note faible, `effects.c:426` | Le volume montait au maximum au lieu de tomber à 0. |
| Vibrato, `effects.c:291` | Une unité trop bas à la descente, et à l'envers avec la forme d'onde de E41. |
| XM : 1xx et 2xx, `effects.c:200` | Ils partageaient la même valeur mémorisée. |
| XM : Hxy, `effects.c:1103` | Avec deux chiffres, le volume global baissait au lieu de monter. |
| XM : E5x, `effects.c:679` | Sans effet avec les périodes linéaires. |
| S3M : Uxy | Ce vibrato fin n'était pas joué. |
| Note retardée (EDx et SDx), `effects.c:894` | Son volume s'appliquait tout de suite. |
| Sortie de 16 bits sans signe, `mixer.c` | Deux fois trop forte. |
| Sons de 16 bits en stéréo, `mixer.c:356` | L'enveloppe du panoramique était ignorée. |
| Fin d'un son de 8 bits en stéréo, `mixer.c:318` | Une valeur était lue après lui. |
| `MODFILE_GetEffect()`, `modplay_core.c:367` | Elle donnait 65 535 pour une case vide. |
| S3M : noms des instruments, `s3m.c` | Ils étaient perdus. |

**Musiques avec MikMod** (`src/libmikmod/`)

| Sujet | Problème |
|---|---|
| XM, `loaders/load_xm.c:661` | Refusés quand leur dernier son est vide ou leur en-tête court. |
| XM, boucle E6x, `playercode/mplayer.c:899` | Le motif suivant ne commençait pas à la ligne que choisit FastTracker 2. Sur 900 morceaux d'essai, 844 suivent maintenant OpenMPT, au lieu de 280. |
| S3M, `loaders/load_s3m.c:253` | Refusés quand ils finissent par un motif, et sons de plus de 64 000 octets coupés. |
| AMF 1.0, FAR et ULT, `loaders/load_amf.c:333`, `load_far.c:176` et `load_ult.c:127` | Fin de boucle fausse, lignes du texte perdues, et fichier refusé à cause de son texte. |
| UNI de plus de 63 sons, `loaders/load_uni.c:501` | Les sons étaient mélangés. |
| IT, `loaders/load_it.c:447` | Un motif de plus de 200 lignes écrivait hors de la mémoire. |
| Note très grave relancée | Elle devenait très aiguë. |
| Fichiers IT, IMF, STX, ULT, UNI, AMF, DSM et OKT abîmés | Écriture hors de la mémoire, division par zéro, blocage ou mémoire perdue. |

**Compression** (`src/zlib/`)

| Fonction | Problème |
|---|---|
| `inflate()`, `inftrees.c:32` | Elle refusait des données justes, dont les codes remplissent exactement une table. |
| `inflateGetHeader()`, `inflate.c:736` | Un `.gz` pouvait faire écrire après le buffer du champ « extra » (CVE-2022-37434). |
| `inflateInit2()`, `inflate.c:130` | Avec 0, 16 ou 32 comme taille de fenêtre, un bon fichier était refusé. |
| `inflateSync()`, `inflate.c:1365` | Elle perdait les bits déjà lus, et pouvait alors manquer la suite des données. |
| `deflate()`, `deflate.c:593` | Une vidange ne finissait jamais avec 7 à 10 octets de sortie : `gzflush()`, après `gzbuffer()` avec une très petite taille, pouvait remplir la carte. |
| `gzeof()`, `gzlib.c:423` | Vraie dès le dernier octet lu, et non après une lecture au-delà de la fin. |
| `gzungetc()`, `gzread.c:482` | Juste après `gzopen()`, elle écrivait à une adresse quelconque. |
| `gzgets()`, `gzread.c:539` | Elle s'arrêtait à une partie vide au milieu du fichier. |
| Lecture d'un `.gz` coupé, `gzread.c` | Une erreur, au lieu de ce que contient le fichier. |
| `gzclose()` après un manque de mémoire, `gzwrite.c:15` | Elle libérait ce qui n'avait jamais été réservé, et 8 Ko étaient perdus à chaque essai. |
| `gzseek()` avant la première écriture, `gzwrite.c:143` | Les zéros étaient écrits dans un buffer qui n'existait pas encore. |
| `gzoffset()` et `gzflush(…, Z_FINISH)`, `gzlib.c:413` et `gzwrite.c:426` | La première donnait 0 en ajout, et la seconde ajoutait une partie vide. |

### 6.8 Trouvés lors de la septième passe

Le petit firmware du banc place maintenant l'image de l'écran au même endroit que le vrai : au début de la mémoire de `malloc()`, qui la suit aussitôt. Le premier défaut s'est alors vu tout de suite.

| Fonction | Problème |
|---|---|
| `SDL_UpdateRects()`, `src/SDL/src/video/SDL_video.c:1027` | Un rectangle qui dépassait de l'écran écrivait à côté, dans la mémoire de `malloc()`. Une vidéo coupée par le bord suffisait. |
| Application compilée avec `-G256` | L'éditeur de liens la refusait dès qu'elle lisait `errno`, `signgam`, `gfx_render_target` ou `fix16_pi`. |
| En-têtes de la bibliothèque standard du C++ | Ils demandaient `features.h`, un fichier de la toolchain et non du SDK : avec GCC 12, c'était celui de Linux. |

### 6.9 Trouvés lors de la huitième passe

| Où | Problème |
|---|---|
| En-têtes de la bibliothèque standard du C++, `include/stlport/stl/config/_system.h` | Ils refusaient toute application compilée sans l'option `-D_DINGOO`, dont aucun guide ne parlait. Ils s'en passent maintenant. |
| `elf2app` | Il ne regardait ni l'adresse ni la taille d'une application. Trop grosse, elle écrasait l'image de l'écran, puis la mémoire de `malloc()`, sans aucun message. Il prévient maintenant. |

### 6.10 Trouvés lors de la neuvième passe

| Où | Problème |
|---|---|
| Images de 256 couleurs de 160 points de large, lissées, `src/sml/scale_mxu.S` | Le dernier point de chaque ligne se mélangeait au premier de la ligne suivante, quand rien ne sépare les lignes en mémoire. Ce défaut datait de la huitième passe et ne touchait que les instructions SIMD. |
| `elf2app` | Quand une fonction `static` de l'application portait le nom d'une fonction du firmware, il prenait la première pour la seconde. Le firmware écrivait alors l'adresse de sa fonction au mauvais endroit, et l'appel ne menait nulle part (déduit). C'est l'émulateur PlayStation qui l'a révélé. |
| `dup()` | Elle échouait toujours. Des programmes s'en servent pourtant, par exemple pour confier un fichier ouvert à zlib. |

### 6.11 Trouvés lors de la dixième passe

La cinquième passe avait comparé les bibliothèques aux versions d'Ubuntu. Celle-ci a repris l'examen avec les dernières versions officielles : MikMod 3.3.17, libpng 1.6.59, zlib 1.4, FreeType 2.15.0, libmad 0.16.5, Tremor et la SDL 1.2. Les trois premières corrigent des défauts que le SDK avait encore. Les essais écrits pour reprendre ces corrections en ont révélé d'autres. L'un d'eux, marqué d'une étoile, est encore dans MikMod 3.3.17.

Ces corrections ne coûtent pas de temps : dans le banc, les durées de ces trois bibliothèques baissent de 0,1 à 0,2 % en moyenne.

**Musiques avec MikMod** (`src/libmikmod/`)

| Sujet | Problème |
|---|---|
| IMF « à périodes linéaires », `loaders/load_imf.c:421` * | Toutes les notes étaient jouées à 46 545 ou à 2 065 012 Hz, bien au-dessus de leur vraie hauteur. |
| Instruments de ces mêmes fichiers, `load_imf.c:705` | La hauteur n'était corrigée que pour une seule note de chaque instrument. |
| Trop de motifs : DSM, OKT, S3M, IT, IMF, XM et MED | Le nombre de pistes débordait au-delà de 65 535 : MikMod réservait trop peu de mémoire, puis lisait à côté. Ces fichiers sont maintenant refusés. |
| UNI, `loaders/load_uni.c:319` | Une enveloppe de plus de 32 points écrivait hors de sa place. |
| WAV, `playercode/mwav.c:109` | Un fichier qui annonce zéro canal arrêtait le programme par une division par zéro. |
| Fréquence impossible, `playercode/mlutil.c:99` | Le chargement ne finissait jamais. |
| Son de moins de 16 échantillons joué en aller-retour, `playercode/virtch_common.c:403` | MikMod lisait avant son début. |
| UNI abîmés, `playercode/mplayer.c:303` et `2596` | Un accord ou un numéro de son impossible faisait lire hors des tables. |

**Images PNG** (`src/libpng/`)

| Fonction | Problème |
|---|---|
| `png_set_quantize()`, `pngrtran.c:178` et `373` | Elle écrivait hors de sa mémoire avec certaines palettes (CVE-2026-25646), et un point hors de la palette faisait lire après la table (CVE-2025-64505). Sa mémoire n'était jamais rendue. |
| `png_set_PLTE()`, `png_set_tRNS()`, `png_set_hIST()`, `png_set_text()`, `png_set_sPLT()` et `png_set_unknown_chunks()`, `pngset.c` | Rendre à libpng un tableau qu'elle avait elle-même donné lui faisait lire une mémoire déjà libérée (CVE-2026-33416 et CVE-2026-34757). |
| `png_set_sPLT()` et `png_set_pCAL()`, sans assez de mémoire | La première libérait ensuite une adresse quelconque, la seconde perdait de la mémoire. |
| `png_set_shift()`, `pngwtran.c:273` | Avec une profondeur de 0 bit, l'écriture ne finissait jamais. |
| Textes, profils de couleurs et palettes proposées, `pngrutil.c` | Si la mémoire manquait pour l'un d'eux, l'image entière était refusée. Ces données facultatives sont maintenant sautées. |
| Lecture au fil de l'arrivée des données, `pngpread.c:1610` | La mémoire de chaque texte iTXt était perdue. |
| `png_write_zTXt()` et `png_write_pCAL()`, `pngwutil.c:1330` | Avec un nom fait seulement d'espaces, elles libéraient deux fois le même bloc, et la seconde écrivait un fichier abîmé. |

**Compression** (`src/zlib/`)

| Fonction | Problème |
|---|---|
| Écriture d'un `.gz` sur une carte pleine, `gzwrite.c:224` | zlib gardait l'adresse des données de l'application, et pouvait les relire, ou écrire à leur suite, une fois leur mémoire rendue. Après `gzclearerr()`, le fichier était faux. |
| `gzread()`, `gzgetc()` et `gzgets()` sur un `.gz` abîmé, `gzread.c` et `gzlib.c:511` | Ce qui avait été décompressé avant l'erreur était perdu : 1 525 octets rendus au lieu de 57 815, pour 60 fichiers d'essai. |
| `.gz` coupé juste à la fin d'une lecture, `gzread.c` | Aucune erreur ne le signalait : 24 coupures sur 193 passaient inaperçues avec un buffer de 16 octets, contre 4 avec zlib 1.4. |
| `gzseek()`, `gzlib.c:314` | Refusé, il changeait quand même la position. |
| `inflateReset()` après `inflateInit2()` avec une taille de fenêtre de 0, `inflate.c:103` | Un second fichier à plus grande fenêtre était refusé. Après `inflateSync()`, la décompression écrivait hors de sa mémoire. |
| `inflateSync()`, `inflate.c:1403` | La somme de contrôle de la fin était ensuite refusée. |
| `inflatePrime()`, `inflate.c:1020` | Après 32 bits donnés d'avance, `inflate()` pouvait rendre une adresse placée avant le début des données. |
| `inflateCopy()` et `deflateCopy()`, sans assez de mémoire | La copie ratée partageait la mémoire de l'original : la refermer la libérait deux fois. |
| `deflateSetDictionary()` après des données, `deflate.c:333` | Elle lisait hors de ses tables, et le résultat était faux. Elle est maintenant refusée, comme le dit `zlib.h`. |
| `deflatePrime()` appelée deux fois, `deflate.c:416` | Les premiers bits étaient perdus. |
| `deflateReset()` après `deflateSetHeader()`, `deflate.c:391` | L'en-tête d'un `.gz` (nom, commentaire) servait encore au fichier suivant. |
| `inflate()` qui demande un dictionnaire, `inflate.c:818` | `total_in` ne comptait pas les octets de l'en-tête. |

Quatre cas plus rares sont aussi corrigés dans zlib : `deflateBound()` appelée après la fin d'un `.gz`, `deflate()` sans en-tête quand la sortie est juste assez grande, `inflateSetDictionary()` appelée deux fois, et `gzopen()` avec un nom nul.

Trois nouvelles applications du banc, `mod_limites`, `png_limites` et `zlib_limites`, vérifient ces corrections (voir l'[annexe B](#annexe-b-refaire-les-mesures)).

### 6.12 Trouvé lors de la onzième passe

| Fonction | Problème |
|---|---|
| `_fgl_render_triangle()`, `src/fgl/render.c:221` | Elle se servait d'un pointeur vers un tableau d'une structure pour atteindre les trois suivants, ce que le langage C interdit. GCC peut alors faire un calcul avant celui dont il dépend. |

Les images étaient justes avec les options du SDK. L'erreur s'est vue en ajoutant `-ftracer` à GCC 4.1.2 : l'image devenait fausse dès le premier triangle. La correction ne change pas la vitesse, et `fgl_profondeur_trace` refait cet essai dans le banc.

Pour chercher d'autres erreurs cachées de cette sorte, toutes les bibliothèques du SDK ont ensuite été compilées avec GCC 12, sans puis avec les options de la [3.29](#329-choisir-les-options-du-compilateur). Les 89 petites applications du banc et les exemples ont donné les mêmes résultats, aux durées et aux tailles près.

### 6.13 Trouvés lors de la treizième passe

Les passes précédentes avaient relu le code et essayé des fichiers abîmés. Celle-ci a cherché ce qui se passe quand quelque chose est refusé à l'application, avec des outils encore jamais employés sur le SDK :

- **Chaque demande refusée à son tour.** Mémoire, fichier, tâche, sémaphore, sortie audio ou lecture : la première est refusée, puis la deuxième, et ainsi de suite. Sur la console, une seule demande refusée et mal traitée suffit à tout bloquer, puisque lire à l'adresse 0 l'arrête. Il y a eu 189 500 essais sur PC, avec 13 209 fichiers d'images, de sons, de musiques et de polices, et 5 500 au simulateur.
- **Un contrôle de la mémoire dans le simulateur.** Il signale toute lecture ou écriture hors d'un bloc, dans un bloc déjà rendu ou sous la pile, et tout choix fait d'après une valeur jamais écrite. Il a suivi 135 programmes du banc du début à la fin, **sans trouver une seule écriture au mauvais endroit, ni un seul bloc de mémoire perdu par le SDK**.
- **La pile de chaque tâche** (voir [3.31](#331-chercher-où-partent-les-derniers-cycles)), et l'analyse de tout le code par clang, après celles de GCC et de cppcheck.

**Le défaut le plus gênant venait de nous.** Depuis la quatrième passe, un son mono joué par `mtaudio_init()` allait deux fois trop vite, une octave trop haut. L'exemple `modplay_demo` le montrait, mais la référence du banc avait été mise à jour sans que l'erreur soit vue.

**Défauts qui ne demandent aucun refus**

| Où | Problème |
|---|---|
| Son mono, `src/sml/mtaudio.c:97` | La tâche du son donnait son format trop tôt pour que la sortie, déjà ouverte en stéréo, en tienne compte. |
| `mtaudio_buffer_set()`, `mtaudio.c:142` | Changer de fréquence ou de nombre de voies rouvre la sortie depuis la tâche du son, qui n'a que 4 Ko de pile. Le firmware en demande 22 Ko quand la batterie est faible, et aurait alors écrasé la mémoire voisine (déduit). |
| Musique WAV à volume réduit, `src/SDL/SDL_mixer/wavestream.c:330` | Tout le buffer demandé passait par la pile de la tâche du son : l'application s'arrêtait avec un buffer de 32 768 octets. |
| Musique OGG abîmée, `SDL_mixer/music_ogg.c:117` et `src/tremor/vorbisfile.c:143` | Certaines erreurs se répétaient sans fin dans la tâche du son, qui bloquait la console. |
| Son OGG abîmé, `SDL_mixer/load_ogg.c:134` | Ce qui suivait la partie abîmée était remplacé par du bruit. |
| `Mix_HaltChannel()` et ses voisines, après `Mix_CloseAudio()`, `SDL_mixer/mixer.c:1119` | Elles lisaient à l'adresse 0. |
| `Mix_AllocateChannels()` avant `Mix_OpenAudio()`, `mixer.c:480` | La mémoire des voies était perdue. |
| Module chargé avant `Mix_OpenAudio()`, `SDL_mixer/music_mod.c` | MikMod n'avait pas encore ses réglages. Le chargement est maintenant refusé. |
| Effets de SDL_mixer sans son ouvert, `effect_position.c:1474` et `effect_stereoreverse.c:88` | Ils choisissaient leur calcul d'après des variables jamais écrites. |
| `MikMod_RegisterLoader()` et `MikMod_RegisterDriver()`, `src/libmikmod/playercode/` | Inscrire deux fois le même chargeur ou le même pilote provoquait une boucle sans fin. |
| `SDL_WM_SetCaption()`, `src/SDL/src/video/SDL_video.c:1732` | Le titre donné par `SDL_WM_GetCaption()` était libéré avant d'être copié. |
| `SDL_JoystickOpened()` et `SDL_JoystickUpdate()`, `SDL_joystick.c:182` et `538` | Elles lisaient à l'adresse 0 si les boutons n'étaient pas ouverts. |
| `SDL_ReadLE16()` et ses cinq voisines, `SDL_rwops.c:600` | À la fin d'un fichier, elles rendaient une valeur quelconque. Elles rendent maintenant 0. |
| Copie entre deux images de 256 couleurs, `SDL_pixels.c:455` | Deux palettes identiques passaient pour différentes si leur quatrième octet, qui ne sert pas, différait. La copie était alors plus lente. |
| `fmemopen()`, `src/libc/stdio.c:904` | Le mode `w` ne vidait pas le fichier, le mode `a` n'écrivait pas à la fin, et tout le buffer comptait comme du contenu. |
| `sprite_load()`, `src/sml/sprite.c:120` | Les morceaux d'un fichier abîmé pouvaient se dessiner n'importe où en mémoire. |
| `gfx_tex_allocate()`, `src/sml/graphics.c:357` | La taille annoncée par un fichier abîmé pouvait déborder et donner un bloc trop petit. |
| `png_destroy_write_struct()`, `src/libpng/pngwrite.c:905` | Elle lisait à l'adresse 0 si l'image n'avait pas été créée. |

**Quand la mémoire, une tâche ou le son est refusé**

| Bibliothèque | Avant | Après |
|---|---|---|
| MikMod | 679 plantages et 232 fuites en 17 241 essais | aucun |
| Tremor | 780 plantages en 8 333 essais | aucun |
| SDL_ttf et FreeType | 34 plantages et 68 fuites | aucun |
| SDL_image | 8 plantages en 1 310 essais | aucun |

Une soixantaine de demandes n'étaient jamais vérifiées dans Tremor. Les autres corrections touchent :

- **libc :** `atexit()` garde ses 32 premières fonctions sans rien demander.
- **libpng :** `png_create_write_struct()` terminait l'application (`pngwrite.c:1164`).
- **SDL :** le curseur était libéré deux fois (`SDL_cursor.c:242`). `SDL_SetGammaRamp()`, `SDL_DisplayFormatAlpha()` et `SDL_LockSurface()` d'une image compressée lisaient à l'adresse 0. `SDL_RWFromFile()` laissait son fichier ouvert (`SDL_rwops.c:483`).
- **SDL_image :** la palette d'une image TGA (`IMG_tga.c:315`).
- **SML :** `control_init()` ne demande plus rien (`control.c:32`). `mtaudio_buffer_set()` continuait avec une sortie que le firmware n'avait pas pu rouvrir.
- **Exemples :** `MineSweeper` sans son minuteur, `sml_sprite_demo`, `sdl_hello_world`, `testthread`, les démonstrations 3D et quelques autres.

**Quand la carte est abîmée ou retirée**

Quand la carte est retirée, le firmware le dit : `fsys_ferror()` répond 1, et tout déplacement est refusé. Mais il ne signale pas une lecture qui échoue parce que la carte est abîmée : il rend seulement moins d'octets que demandé.

| Fonction | Problème |
|---|---|
| `fread()`, `ferror()` et `read()`, `src/libc/stdio.c:144` | Carte abîmée : une lecture ratée passait pour la fin du fichier. `ferror()` la signale maintenant, et `read()` rend −1. |
| `mmap()`, `src/libc/sys_mman.c:57` | Carte abîmée : elle donnait des zéros à la place du fichier. |
| `fseek()`, `stdio.c:588` | Carte retirée : elle répondait « réussi ». |
| `wav_load()`, `src/sml/wav.c:85` | Aucune lecture n'était vérifiée : ce qui manquait devenait du bruit. |
| Images TGA, `src/sml/graphics.c:433`, `src/fgl/fgl_texture.c:89` et `src/SDL/SDL_image/IMG_tga.c:405` | Le chargement réussissait, avec du noir à la place de ce qui n'avait pas pu être lu. Un fichier simplement coupé est toujours accepté. |
| `SDL_RWclose()` et `SDL_SaveBMP()`, `SDL_rwops.c:357` | Elles répondaient « réussi » même si la fin du fichier n'avait pas pu être écrite. |
| Exemple `AstroLander`, `ship.c:282` | Il lisait à l'adresse 0 sans son fichier de son. |

Cinq nouvelles applications du banc, `pannes_libc`, `pannes_sml`, `pannes_sdl`, `pannes_son` et `pannes_modules`, refusent ainsi chaque demande à son tour et retirent la carte à différents moments, soit 1 351 refus à chaque passage. Elles vérifient aussi qu'aucune fonction ne dit avoir réussi avec des données fausses. Toutes les cinq échouent avec le SDK du début de cette passe.

### 6.14 Trouvés lors de la quatorzième passe

Les passes précédentes avaient laissé du code que rien n'exécutait jamais. Une carte des instructions parcourues par tout le banc l'a montré : 24 % seulement de FreeType, 50 % de MikMod, 52 % de libpng et 71 % de SDL. C'est là que cette passe a cherché, de quatre façons :

- **Une comparaison de MikMod avec OpenMPT,** qui imite de près les programmes d'origine : ProTracker, FastTracker 2, Scream Tracker 3 et Impulse Tracker. Les deux jouent 558 petits morceaux, un par règle ou par effet. La hauteur, le volume et la place du son sont comparés cinquante fois par seconde.
- **Des essais au hasard,** comparés à un calcul écrit à part : conversions de sons, copies d'images, curseur, remplissages.
- **Une interruption après chaque instruction,** pour voir ce qui arrive quand la tâche du son coupe une fonction n'importe où.
- **Un contrôle des calculs sur PC :** débordement d'un entier, décalage trop grand, accès hors d'un tableau. 13 394 musiques, sons et images, abîmés au hasard pour la plupart, y ont été relus : aucun n'a fait planter une bibliothèque, ni lire ou écrire hors de sa mémoire.

**SDL** (`src/SDL/src/`)

| Où | Problème |
|---|---|
| File des événements, `events/SDL_events.c:265` à `420` | Quand la tâche du son appelait `SDL_PushEvent()` pendant que le jeu lisait un événement, certains se perdaient, arrivaient deux fois ou mélangeaient leurs valeurs. L'essai en comptait 50. |
| `SDL_ConvertAudio()`, `audio/SDL_audiocvt.c:438` et `615` | Passer un son de 8 bits de deux à quatre ou six voies écrivait avant le début du buffer. |
| Le même fichier, `:139` à `1284` | Cinq conversions étaient fausses ou oubliées : de quatre à deux voies, de quatre à six, de six à quatre, les voies arrière d'un son non signé, et de 16 à 8 bits signés. Une conversion en plus de dix étapes écrivait après la liste. |
| `SDL_OpenAudio()` sans taille de buffer, `audio/SDL_audio.c:468` | Au-dessus de 712 999 Hz, une fréquence qu'un fichier abîmé peut demander, la taille choisie valait 0 et l'ouverture ne finissait jamais. À 96 000 Hz, le buffer était deux fois trop long. |
| Images à canal alpha avec `SDL_RLEACCEL`, `video/SDL_RLEaccel.c:1355` | Dessinées sur une image qui a elle aussi un canal alpha, elles l'effaçaient. |
| Transparence à moitié sur une image de 15 bits, `SDL_RLEaccel.c:551` et `SDL_blit_A.c:2471` | Le bit qui ne sert pas entrait dans le rouge. |
| `SDL_SetCursor()`, `video/SDL_cursor.c:225` | Changer de curseur pendant qu'il est caché effaçait un coin de l'image. |
| `SDL_ResetMouse()`, `events/SDL_mouse.c:65` | Les boutons étaient comptés à partir de 0 au lieu de 1 : le huitième n'était jamais relâché. |
| `SDL_RWseek()` sur un fichier en mémoire, `file/SDL_rwops.c:371` | Un déplacement énorme, demandé par un fichier abîmé, ramenait au début au lieu d'aller à la fin. |

**SDL_mixer** (`src/SDL/SDL_mixer/`)

| Où | Problème |
|---|---|
| Musique WAV répétée, `wavestream.c:294` à `338` | Quand la sortie n'a pas la fréquence ou le nombre de voies du fichier, la reprise pouvait commencer sur un octet impair : un bruit à pleine puissance, jusqu'à la fin du buffer. Avec un buffer de 1 837 échantillons, par exemple, ce bruit revenait tout au long de la musique. Sur vingt musiques d'essai, seize sonnaient faux. Elles reprennent maintenant à l'échantillon près, sans trou. |
| `Mix_FadeInMusic()` et `Mix_FadeInMusicPos()`, `music.c:782` | Demandé pour la musique déjà en cours, le fondu de début n'avait pas lieu. Si elle finissait par un fondu, elle repartait sans l'attendre. Une durée négative la rendait muette. |
| Musique OGG dans un format que SDL ne sait pas convertir, `music_ogg.c:159` | Elle était jouée quand même, avec les réglages d'une autre conversion. Elle s'arrête maintenant. |
| Sons de six voies, `mixer.c:653`, `load_ogg.c:146` et `SDL_wave.c:344` | Leur longueur était arrondie comme si une valeur de chaque voie occupait une puissance de deux, ce qui pouvait mélanger les voies. |
| `Mix_SetMusicCMD()`, `music.c:1212` | Elle acceptait de confier la musique à un autre programme, ce qui n'existe pas sur la console. Elle répond maintenant par une erreur. |

**SDL_ttf** (`src/SDL/SDL_ttf/SDL_ttf.c:769`)

`TTF_Quit()` rend une grande partie de la mémoire des polices encore ouvertes. Appeler ensuite `TTF_CloseFont()` la relisait : le programme s'arrêtait si elle avait resservi entre-temps. Un PC laisse souvent passer cette erreur, la console non. `TTF_CloseFont()` ne rend plus que ce qui reste.

**Musiques MOD, S3M, XM et IT** (MikMod, `src/libmikmod/`)

Au début de cette passe, 191 des 558 morceaux sonnaient comme avec OpenMPT. Il y en a maintenant 536, avec les mêmes tolérances : 0,4 % sur la hauteur, 5 % sur le volume, et un écart isolé d'un cinquantième de seconde. Parmi les 22 autres, douze viennent de trois choix de MikMod, gardés faute de preuve : la position 8 des places, le réglage S2x des IT, et la mémoire de l'effet A des XM. Restent quatre glissements d'XM de plusieurs octaves au-delà des notes permises, deux trémolos très forts, deux glissements par demi-tons d'IT, et deux essais de l'effet T des XM, qui coupe le son par moments : arrêté pendant une coupure, il laisse le son coupé dans OpenMPT, alors que MikMod le remet.

| Sujet | Problème |
|---|---|
| Hauteur des notes, `playercode/virtch.c:68` | La position dans un son n'avait que 11 bits après la virgule. Trois octaves sous la note normale, tout sonnait 1 % trop bas. Elle en a maintenant 15. |
| XM qui suivent les périodes de l'Amiga, `playercode/mplayer.c:183` et `295` | L'accord fin prenait les mauvais bits, et le dernier demi-ton lisait après la fin de la table. |
| Seize accords fins des MOD, `playercode/mloader.c:54` | Ils étaient faux de 0,5 % au plus. |
| Place des voies des IT, `loaders/load_it.c:507` | Celle qu'indique le fichier était ignorée. Les voies étaient réparties d'office, à demi à gauche et à demi à droite. |
| Hasard, `mplayer.c:232` | Le nombre tiré valait toujours 0. Les vibratos « au hasard » et les variations de volume des instruments IT ne s'entendaient pas. |
| Enveloppes, `mplayer.c:340` à `480` | Leur premier point était sauté, les boucles des IT s'arrêtaient un point trop tôt, et le fondu commençait trop tôt. L'effet L des XM comptait les points au lieu du temps. Les enveloppes de hauteur n'avançaient que par demi-pas. |
| Notes sans instrument et instruments sans note des XM, `mplayer.c` | FastTracker 2 a ses propres règles, que MikMod ignorait : une note seule garde le volume et les enveloppes de la précédente. |
| Colonne de volume, `loaders/load_xm.c:210`, `load_it.c:289` et `mplayer.c:2050` | Ses effets changeaient la mémoire des effets ordinaires, et l'inverse. Ceux des IT qui glissent de hauteur allaient quatre fois trop lentement. |
| Glissements, vibrato, trémolo, relances et volume global, `mplayer.c:588` à `2050` | Chaque programme a ses règles, et MikMod les mélangeait. Le volume global d'un IT était ainsi doublé, et le glissement par demi-tons (effets E3x et S1x) n'avait pas lieu. |
| Saut vers un autre motif, `mplayer.c:872` | La ligne d'arrivée était limitée d'après le mauvais motif. Une ligne trop grande ne ramenait pas à la première. |
| S3M mono, `loaders/load_s3m.c:416` | Les voies étaient quand même réparties à gauche et à droite. |
| Musique gardée pendant qu'on ferme puis rouvre le son, `playercode/virtch_common.c:311` et `356` | Les sons d'une musique chargée ensuite recevaient les mêmes numéros. L'ancienne jouait donc ceux de la nouvelle, et la libérer rendait la nouvelle muette. L'ancienne se tait maintenant : il faut la recharger. |
| GDM, `loaders/load_gdm.c:245` à `498` | Dix effets étaient mal traduits : les glissements fins ne bougeaient pas, et le réglage de place n'était jamais reconnu. Toutes les voies placées à droite passaient à gauche. |
| ULT, `loaders/load_ult.c:189` à `295` | L'accord fin était ignoré, ou multipliait la hauteur par vingt. La longueur de certains sons était fausse. Un son placé à droite ne l'était pas tout à fait assez. |
| MED abîmé, `mplayer.c:2117` | Un tempo nul arrêtait le programme par une division par zéro. |

Un essai du banc garde 101 de ces morceaux et n'admet, lui, aucun écart isolé. Sept étaient justes au début de cette passe, et aucun IT, à cause de la place des voies. Tous le sont maintenant.

**Musiques OGG** (Tremor, `src/tremor/sharedbook.c:267`)

Ce code a été écrit pour un ARM, où décaler un nombre de 32 bits ou plus donne 0. Un MIPS ne regarde que les cinq derniers bits : décaler de 32 n'y change rien. Un décalage pouvait donc rendre une valeur énorme au lieu de 0. Aucun des fichiers essayés n'y arrive, mais il est maintenant limité à 31.

**Exemples** (`unloadGame()`, `samples/SDLPong/game.cpp:71`)

`SDLPong` oubliait de libérer un de ses textes. C'était sans conséquence, car le SDK rend toute la mémoire à la fermeture, mais un exemple doit montrer comment faire. Les vingt autres libèrent tout ce qu'ils demandent.

Quatre nouvelles applications du banc vérifient ces corrections, et onze autres ont été complétées (voir le [guide du banc](bench/README.md)).

### 6.15 Trouvé lors de la seizième passe

**Fichiers du lecteur caché `z:`** (`_file_read()`, `_fseek()`, `ferror()` et `clearerr()`, `src/libc/stdio.c`)

`fopen()` peut ouvrir un fichier de ce lecteur, mais la suite était fausse. Le firmware garde 24 octets pour un tel fichier, et 88 pour les autres. Or `fsys_feof()`, `fsys_ferror()` et `fsys_clearerr()` les traitent tous de la même façon (lu) : elles lisent après la fin des 24 octets, et la dernière peut y écrire. `fread()` pouvait donc signaler une carte abîmée sans raison, et `clearerr()` abîmer un autre bloc de mémoire.

Il y a un autre piège (lu) : une place comptée depuis la fin d'un tel fichier peut tomber dehors, et `fsys_fread()` copierait alors sans fin.

Le SDK n'appelle plus ces trois fonctions pour les fichiers de `z:`, et compare leur position à leur taille. `fseek()` refuse donc d'aller avant leur début, et il n'y a plus rien à lire après leur fin. `fopen()` refuse aussi de les ouvrir en écriture, avec l'erreur `EROFS` : la console pourrait ne plus démarrer. `stat()` et `opendir()` n'y voient rien, car le firmware n'y connaît que l'ouverture d'un fichier. Dix-huit contrôles du banc le vérifient.

## 7. Pourquoi `memcpy` est resté lent

Le `memcpy` du firmware n'était pas lent : il copie par mots, et réserve les lignes de cache avec `pref 30` (lu dans le firmware). C'est le SDK qui détournait vers sa propre version, octet par octet, les appels des applications. Ses auteurs en avaient écrit une version rapide dès avril 2010, puis l'ont désactivée faute de comprendre pourquoi elle provoquait des erreurs. Voici le déroulement, d'après l'historique du dépôt :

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
| Instruction `pref` | Elle est documentée pour le cœur XBurst-1, celui du JZ4740. `pref 30` réserve une ligne de cache sans lire la mémoire. Les autres variantes, comme `pref 4`, chargent une ligne en avance sans bloquer le processeur. | Les copies s'en servent (voir [3.1](#31-copier-et-remplir-la-mémoire-par-mots)), et presque toutes les boucles d'image et de son depuis la troisième passe. |
| Vitesse de la mémoire vive | D'après les chronogrammes du manuel, lire ou écrire une ligne de cache prend 10 à 15 cycles de mémoire. Elle tourne au tiers de la fréquence du processeur (lu) : cela fait 30 à 45 cycles de ce dernier (déduit). | L'hypothèse du simulateur, 40 et 36 cycles, est donc réaliste. Mais changer de page coûte 9 à 18 cycles de plus (voir [3.30](#330-ménager-la-mémoire-vive)). |
| Fréquence | Le processeur est prévu pour 360 MHz, mais la console démarre à 336 MHz. Son horloge interne ne doit pas dépasser 500 MHz. | `cpu_clock_set(360000000)` apporte 7 % sans dépasser la fréquence prévue. Au-delà de 500 MHz, la fonction refuse. |
| Horloges, mémoire et DMA | Les registres ont des limites et un mode d'emploi précis. | Une quinzaine de bugs corrigés (voir le tableau « Matériel » en [6.1](#61-confirmés-par-lexécution)) |
| Horloge temps réel (RTC) | Elle tient un compteur de secondes. | `time()` la lit. |
| Compteurs matériels (TCU) | Ils peuvent avancer 12 millions de fois par seconde. Dans les programmes du constructeur, le premier donne le rythme du système. | Toutes les horloges lisent celui du système (voir [3.15](#315-affiner-lhorloge-et-les-attentes)). |
| Mesure des cycles (PMON) | Un registre interne sait compter les cycles, les instructions et les défauts de cache. Il est documenté pour le JZ4750, un processeur voisin. | Rien encore. S'il existe sur le JZ4740, il permettrait des mesures très précises sur console. |
| Modes du cache | Une page de mémoire peut être écrite à travers le cache, sans cache, ou sans cache et par groupes. | Rien encore : voir la [partie 9](#9-pistes-restantes). |
| Mise en veille de la mémoire vive | Un réglage l'endort entre deux accès. Sur batterie, le firmware le met en marche dès qu'une application attend, et ne l'arrête plus (lu). | Rien encore : voir la [partie 9](#9-pistes-restantes). |
| Instructions MXU | Leur manuel dit ce que fait chacune, et lesquelles existent sur le JZ4740 : 58. Les 56 autres sont réservées à des processeurs plus récents. Il ne donne aucune durée. | `dingoo/mxu.h` a exactement ces 58 instructions, et le simulateur calcule comme le manuel. |

Le reste ne concerne pas le SDK : le guide des cartes et les notes d'application traitent de l'alimentation, des quartz et du codec audio.

**Le manuel des instructions MXU.** Il est maintenant avec les autres, dans `dingoo_sdk/doc/jz4740/`. Il a été lu en dernier, après la onzième passe : jusque-là, il avait fallu tirer d'ailleurs ce que fait chaque instruction (voir l'[annexe D](#annexe-d-sources)). Il n'apporte aucun gain, car le SDK les connaissait déjà toutes. Mais il lève des doutes :

- **Les résultats sont les bons.** Les formules des 48 instructions de calcul ont été recopiées dans un programme à part, puis comparées au simulateur sur 19 millions de tirages au hasard : aucune différence. Les dix autres lisent, écrivent ou copient un registre : elles ont été comparées à la lecture.
- **La vérification est sans risque.** Lire le réglage de l'unité est permis même quand elle est arrêtée. C'est ce que fait `mxu_usable()` pour commencer.
- **L'essai sur console pouvait se tromper.** `D32ADD` peut laisser ses retenues dans deux bits de ce réglage, et `essai_simd.app` pouvait y voir à tort une instruction fausse. Il ignore maintenant ces deux bits. En revanche, une instruction vraiment fausse change désormais sa conclusion, ce qui n'était pas le cas.

## 9. Pistes restantes

Trois réglages feraient encore gagner du temps, mais chacun a une contrepartie. C'est un choix à faire :

| Réglage | Gain | Contrepartie |
|---|---|---|
| Lancer les applications à 360 MHz | 7 % de puissance en plus partout (calculé) | L'autonomie baisse sans doute un peu. C'est la fréquence que le firmware prend lui-même pour lire les vidéos ; son menu tourne à 336 MHz (lu dans le firmware). |
| Garder le fichier de police entier en mémoire avec SDL_ttf | 18 % de temps en moins pour les 20 premières lettres | 58 Ko de mémoire vive pour la police de `SDLPong` |
| Ne plus contrôler les données des PNG (CRC) | 7 à 11 % de temps en moins | Un fichier abîmé pourrait s'afficher de travers au lieu d'être refusé |

Six autres dépendent de la vraie mémoire vive, que le simulateur imite trop simplement pour les départager. `essai_memoire.app` donne de quoi trancher (voir la [partie 10](#10-ce-qui-reste-à-valider-sur-console)) :

- **Déplacer l'image de l'écran** dans un autre banc de la mémoire vive. L'affichage prendrait 3 à 25 % de temps en moins, soit 0,4 à 1,1 % du processeur pour un émulateur (voir [3.30](#330-ménager-la-mémoire-vive)). Deux images montrées à tour de rôle éviteraient même la recopie, soit 1,1 ms par image, sans que le dessin se voie en cours de route (déduit).
- **Mise en veille de la mémoire vive.** Chaque accès y paie peut-être un réveil. Si c'est le cas, le SDK peut l'arrêter après chaque attente.
- **Délais de la mémoire vive.** Le programme de démarrage compte 3 cycles pour ouvrir une page, et 3 pour en fermer une (lu). Descendre à 2 reprendrait un tiers du temps perdu à changer de page. Mais une mémoire trop pressée se trompe sans prévenir : c'est déconseillé.
- **Écrire l'image de l'écran sans passer par le cache.** Le processeur sait grouper ces écritures. Si elles sont aussi rapides, le cœur garderait ses propres données en cache.
- **Envoi de l'image par paquets de 32 octets.** Le firmware l'envoie par paquets de 16 (lu). Le programme mesure ce que cet envoi coûte au processeur : s'il coûte peu, il n'y a rien à gagner.
- **Chargement en avance.** Les réglages de la [3.29](#329-choisir-les-options-du-compilateur) ont été choisis avec une mémoire qui répond en 40 cycles, puis essayés de 25 à 90.

Les dernières demandent plus de travail :

- **Boucles de secours de l'affichage.** Elles remplacent les instructions SIMD si le firmware ne les permet pas, et occupent 12 Ko dans chaque application SML qui étire ses images. Les dix versions lues les permettent toutes. Une fois ces instructions vérifiées sur console avec `essai_simd.app`, les boucles de secours pourront donc disparaître.
- **Cœurs plus rapides pour la SNES, le 32X, la Neo Geo et la PlayStation.** Le SDK n'y peut plus grand-chose : c'est leur propre code qu'il faudrait réécrire ou recompiler (voir [3.23](#323-bilan-console-par-console) et [3.28](#328-essayer-la-playstation)).
- **Gros jeux de Neo Geo.** Un cœur pourrait ne garder en mémoire que les morceaux du jeu qui servent, et lire les autres sur la carte. L'émulateur du constructeur fait ainsi, par blocs de 64 Ko (lu). La table des adresses du processeur permet de le faire sans ralentir les accès (déduit, voir [3.17](#317-servir-les-émulateurs)).
- **DMA en arrière-plan.** Maintenant que `dma_copy()` fonctionne, les grosses copies pourraient se faire pendant que le processeur calcule autre chose.
- **Overclocking.** L'exemple `sml_overclock` propose 336, 360, 400 et 430 MHz. Au-delà de 360 MHz, le processeur sort de ses spécifications : ce choix joue sur la stabilité et l'autonomie, il doit donc revenir à l'utilisateur. La mémoire suit : avec ces quatre réglages, elle tourne au tiers de la fréquence du processeur, soit de 112 à 143 MHz. La fonction du firmware accepte jusqu'à 420 MHz. `cpu_clock_set_bus()` permet de ne pousser que le processeur (voir [3.17](#317-servir-les-émulateurs)).
- **Images SDL à convertir.** SDL dessine maintenant vite les images qui ne sont pas au format de l'écran. Mais une image convertie avec `SDL_DisplayFormat()` reste deux fois plus rapide : 90 398 cycles au lieu de 184 499 pour 30 images de 16×16.
- **IPU.** Cette unité matérielle redimensionne les images, mais n'accepte que du YUV en entrée et ne peut pas agrandir plus de deux fois. Elle servirait à la vidéo, pas aux jeux.

## 10. Ce qui reste à valider sur console

**Pour commencer, l'essai de vitesse.** `bench/run.sh vitesse` compile le même programme avec les deux SDK et le range dans `bench/build/vitesse/` :

1. Copier `vitesse_master.app` et `vitesse_v2.app` dans le même dossier de la console, sans changer leurs noms.
2. Lancer `vitesse_master`, attendre « Fini », puis quitter avec START.
3. Faire de même avec `vitesse_v2`. Il affiche ses durées, celles du premier programme et le gain. Haut et bas font défiler la liste.

Chacun chronomètre trente opérations, pendant une seconde environ chacune, et écrit ses durées à côté de lui, dans `vitesse_master.txt` ou `vitesse_v2.txt`. Il ne change pas la fréquence du processeur. Celui de `v2` lance l'horloge fine du SDK, comme toute application qui lit les touches avec SML (essai 16).

Les deux premières lignes sont des témoins, qui n'emploient rien du SDK : leurs durées doivent être les mêmes dans les deux programmes. Tout le reste est à comparer au dernier tableau de l'[annexe A.9](#a9-les-mêmes-programmes-avec-les-deux-sdk). Si le témoin du processeur s'en écarte, la console ne tourne pas à 336 MHz. Si c'est celui de la mémoire, elle n'a pas la vitesse que suppose le simulateur.

**Ensuite, le contrôle des instructions SIMD.** `bench/run.sh vitesse` range aussi `essai_simd.app` dans `bench/build/vitesse/`. Le copier sur la console, le lancer, et attendre « Fini ». Il dure une minute environ et montre :

1. si le firmware permet ces instructions. Sinon, il s'arrête là : le SDK s'en passe alors tout seul ;
2. combien d'entre elles font ce que croit le simulateur. Il faut 58 sur 58 ;
3. la durée de quinze opérations sans elles, puis avec elles. Chaque ligne doit commencer par « ok » : l'image ou le son est alors le même des deux façons. Au simulateur, les gains vont de ×1,3 à ×3,7. Sur la console, l'envoi à l'écran, dont la durée est donnée à part, s'ajoute aux huit premières lignes et à la vidéo ;
4. la part du processeur que prennent 16 sons, puis le nombre d'images justes pendant qu'ils jouent. Il faut qu'elles le soient toutes, et que l'accord s'entende sans craquement.

Tout est aussi écrit dans `essai_simd.txt`, à côté du programme. Si la console se fige, la dernière ligne de ce fichier dit sur quel essai.

**Puis la mémoire.** `essai_memoire.app` et `essai_grande.app` sont dans le même dossier. Le second est chargé plus bas en mémoire, comme une application de 9,25 Mo. Les lancer l'un après l'autre, **sur batterie et sans câble USB**, puis attendre « Fini ». Chacun dure environ une minute et montre :

1. si la mémoire que le SDK emploie en plus est vraiment libre, y compris les trois zones prises aux variables du firmware (voir [3.24](#324-trouver-encore-de-la-mémoire)) : le programme la remplit, fait travailler le firmware, puis la relit. Il faut « Cette memoire est bien libre » ;
2. les réglages laissés par le firmware : horloges, mémoire vive, mise en veille ;
3. ce que coûte la mémoire vive, en cycles pour 32 octets ;
4. ce que coûte un changement de page, puis si l'image de l'écran peut changer de place (voir [3.30](#330-ménager-la-mémoire-vive)). Une phrase s'affiche alors pendant deux secondes depuis ce nouvel endroit, et le programme remet tout en ordre. Si le code du firmware n'est pas celui qu'il attend, il ne touche à rien.

Voici ce que donne le simulateur, qui suppose 40 cycles pour lire une ligne de cache et 36 pour la réécrire. La dernière colonne ajoute les changements de page, d'après les réglages lus dans le programme de démarrage (option `-b`) :

| Pour une ligne de 32 octets, en cycles | Dans le cache | Hors du cache | Avec les changements de page |
|---|---:|---:|---:|
| Lire un mot | 4,1 | 44,1 | 44,6 |
| Lire huit mots | 10,9 | 51,1 | 51,8 |
| Écrire un mot | 4,1 | 76,1 | 112,4 |
| Écrire huit mots | 39,1 | 78,9 | 112,4 |
| La réserver (`pref 30`), puis écrire huit mots | 40,0 | 40,0 | 40,4 |
| Calculer, puis la lire | 68,2 | 108,0 | 109,1 |
| La demander (`pref 0`), calculer, puis la lire | – | 69,1 | 69,1 |
| Copier dans un même banc, une ligne à la fois | – | 76,1 | 112,4 |
| La même copie, par paquets de huit lignes | – | 76,1 | 81,8 |
| Copier d'un banc à l'autre | – | 76,1 | 77,6 |
| `memcpy()` vers l'image de l'écran, à sa place | – | 75,7 | 81,7 |
| `memcpy()` vers l'image de l'écran, dans le banc du firmware | – | 75,7 | 77,2 |

Si les deux copies dans un même banc prennent le même temps, changer de page ne coûte rien et la [3.30](#330-ménager-la-mémoire-vive) n'apporte rien. Si l'écart est de 30 cycles, ses gains sont ceux annoncés. Le réglage de la mémoire, sur la ligne « Horloges », doit être `059a3211`, ou `059e3211` si la mise en veille est en marche (déduit).

Un écart avec ces valeurs dit si les gains annoncés seront plus grands ou plus petits : plus la mémoire est lente, plus les corrections du SDK comptent. Tout est aussi écrit dans `essai_memoire.txt` et `essai_grande.txt`.

**Enfin, les autres contrôles.** `bench/run.sh vitesse` range dans le même dossier dix autres programmes, qui font presque tous les essais du tableau suivant :

| Programme | Ce qu'il fait | Essais |
|---|---|---|
| `essai_divers.app` | Il contrôle tout seul l'horloge, la carte, le DMA, les caches, la table des adresses, le débit du son et les tâches | 8, 9, 12, 14, 16, 19, 21, 22, 24 à 26, 28 à 30 et 35 |
| `essai_banc.app` | Il enchaîne soixante-quatre petites applications du banc et leurs contrôles. S'il se fige, le relancer : il passe celle qui l'a arrêté | Toutes les bibliothèques |
| `essai_endurance.app` | Pendant cinq minutes, il relit sans cesse toute la mémoire, prend et rend de petits blocs et affiche des images, d'abord avec le son de SML, puis avec celui de SDL | 7, 23, 29, 33 et 34 |
| `essai_images.app` | Il montre dix-sept images, dit ce qu'il faut voir et note la réponse, puis demande chaque touche | 5, 13, 20, 27, 32, 36 et 40 à 42 |
| `essai_sons.app` | Il fait de même avec quatorze sons et musiques | 6, 11, 12, 17, 26 et 31 |
| `essai_frequence.app` | Il fait tourner le processeur de 336 à 432 MHz, et demande avant chaque étape au-delà de 360 | 4 et 18 |
| `essai_coupure.app` | Il écrit des lignes de trois façons, puis redémarre la console sans avoir fermé ses fichiers. Relancé, il compte celles que la carte a gardées | 25 |
| `essai_polices.app` | Il compare les polices de la console à celles des firmwares lus, chronomètre leur lecture, puis montre des textes dans neuf langues et les noms des fichiers de son dossier | 44 |
| `plante.app` et `plante_en_jeu.app` | Ils plantent exprès, le second pendant qu'un son joue | 43 |

Chacun écrit son rapport à côté de lui, dans un fichier `.txt`, sauf les deux derniers, dont l'écran d'erreur écrit `crash.txt`. `essai_sons`, `essai_endurance` et `essai_banc` lisent des fichiers, que la même commande copie à côté d'eux. `essai_memoire.app` et `essai_grande.app` font déjà une partie des essais 28 et 34, et l'essai 39. Les exemples du SDK font les essais 1 à 3, 6, 10, 11, 14 et 15.

Restent à faire à la main un émulateur entier (essai 37) et le profil (essai 38).

Tous les essais, dans l'ordre conseillé :

| À essayer | Pourquoi | Ce qu'il faut voir |
|---|---|---|
| 1. Une application simple, recompilée | Le code de lancement est nouveau. Les fonctions mémoire et les instructions `pref 30` et `pref 4` servent partout, souvent en assembleur. | Image et son intacts. Sinon, voir les deux conseils sous ce tableau. |
| 2. `sml_resource_demo` | Ce SDK n'a jamais lu de fichiers rangés dans un `.app`. | Trois chars, un soleil et du texte, puis un son avec A. L'écran devient rouge si un fichier n'a pas pu être lu. |
| 3. `tga_viewer.sim` | Le firmware appelle lui-même trois de ses fonctions. | Une image TGA s'ouvre depuis le menu de la console |
| 4. `sml_overclock` | `cpu_clock_set()` règle désormais vraiment la mémoire vive, l'écran et la carte SD. Au pire, la console se fige jusqu'à son redémarrage (déduit). | Image stable, aucun blocage après plusieurs minutes à chaque fréquence, et fichiers toujours lisibles |
| 5. `DISPLAY_DIRECT` | Le firmware n'a qu'une image, envoyée à l'écran en 5 à 10 ms : le dessin se fait dans celle que l'écran reçoit. | Pas de scintillement gênant pour un jeu qui redessine tout l'écran |
| 6. `sml_mixer_demo`, puis `sound_buffer_size_set(1024)` | Le mixeur a été réécrit, et un buffer court laisse moins de marge. | Son complet, sans craquement |
| 7. Une application SDL avec du son | La pile du son est deux fois plus petite. | Aucun plantage après plusieurs minutes |
| 8. `time()` | Elle compte les secondes depuis l'allumage, d'après l'horloge fine. | Une valeur qui augmente de 60 en une minute |
| 9. `dma_copy()` | Rien dans le SDK ne s'en sert, surtout vers l'écran. | Copie juste, sans gêner le son |
| 10. Les quatre exemples 3D | La bibliothèque a été corrigée, et les triangles sont tracés en assembleur. | Mêmes objets qu'avant, sans pixel égaré sur les bords |
| 11. `modplay_demo`, puis des musiques MOD, OGG et MP3 | Les mélangeurs et les décodeurs ont été en grande partie réécrits. | Musique juste, sans craquement |
| 12. Écrire un fichier pendant qu'un son joue | Le buffer d'écriture coupe brièvement les interruptions, avec deux fonctions du système que ce SDK n'avait jamais appelées. | Fichier complet, aucun blocage |
| 13. Une application SDL en 160×120 avec `SDL_DOUBLEBUF`, qui appelle `SDL_Quit()` puis de nouveau `SDL_Init()` | La première passe coupait l'image, et la console se figeait au second `SDL_Init()`. | Image entière et centrée, aucun blocage |
| 14. `testthread`, puis un `printf("%f")` dans un thread | Les threads ont été réécrits, et leur pile est alignée comme le firmware l'attend. | Les tâches démarrent, s'arrêtent, et l'on peut quitter. Le nombre s'écrit juste. |
| 15. `SDLPong` | Il réunit une image PNG, une police et des bruitages, dont le code vient de changer. | Images, textes et sons corrects |
| 16. Afficher `clock()` à chaque image pendant une minute | L'horloge lance un compteur du processeur que le firmware laisse libre. | Des valeurs qui ne reculent jamais et ne sont pas toutes des multiples de 1 000. Sinon, l'horloge avance encore par pas de 10 ms. La console ne doit pas redémarrer. |
| 17. Un bruitage et une musique en IMA ADPCM | Le décodeur est nouveau. | Même son qu'en 16 bits, sans craquement |
| 18. `cpu_clock_set()` à 360, 396 et 420 MHz, puis `cpu_clock_set_bus(432000000, 112000000)` | C'est le plus gros gain pour un émulateur. La console doit retrouver 336 MHz à la sortie. | Image et son stables pendant plusieurs minutes, fichiers lisibles, menu normal au retour |
| 19. `cacheflush()` sur un petit bloc de code écrit par l'application | Les instructions sont celles de l'émulateur du constructeur, mais le SDK ne les a jamais exécutées. | Le nouveau code s'exécute, mille fois de suite |
| 20. `control_direct(true)` | Les broches des touches viennent de la lecture du firmware. | Chaque touche répond, et aucune autre |
| 21. `tlb_map()` | La table des adresses est écrite d'après le manuel du processeur. | Les mêmes valeurs par les deux adresses, sans blocage. Au pire, la console se fige jusqu'à son redémarrage. |
| 22. `APP_STACK_SIZE()` avec un grand tableau local | Le lancement change de pile. | L'application démarre et se termine normalement |
| 23. Une application compilée avec `-G256` | Le registre `gp` est chargé au lancement et dans chaque tâche. | Même comportement qu'avec `-G0`, son compris |
| 24. `fopen()` en `"r"`, puis `fseek()` en arrière dans un grand fichier | Le mode `"rbf"` du firmware n'a jamais servi dans ce SDK. | Lecture juste, et recul immédiat |
| 25. `freopen()` de `stderr`, puis couper la console pendant que l'application tourne | Chaque message doit être sur la carte. | Le fichier contient tout ce qui a été écrit |
| 26. `SDL_OpenAudio()` à 20 000 Hz | Elle doit prendre 22 050 Hz. | Un son un peu plus aigu, et non deux fois trop grave |
| 27. Une image de 256×224 avec `DISPLAY_STRETCH`, avec et sans `DISPLAY_FILTER_LINEAR` | Le chemin est nouveau. | Image entière, nette puis lissée, sans point égaré |
| 28. Mesurer la durée de `_lcd_set_frame()`, la mémoire libre au lancement et le temps pris par chaque pas du système | Ces trois valeurs sont estimées : 4,8 ou 9,6 ms, 12,5 à 15 Mo, 0,35 à 2 % du processeur. | Les valeurs réelles. `essai_memoire.app` donne déjà les deux premières. |
| 29. Une application qui prend et rend des milliers de petits blocs pendant plusieurs minutes, avec du son | `malloc()` découpe maintenant lui-même les petits blocs. | Aucun plantage, et `malloc_available()` revient à sa valeur, moins 16 à 45 Ko que `malloc()` garde pour les prochains petits blocs (mesuré) |
| 30. Écrire un fichier, puis lui donner avec `rename()` le nom d'un fichier qui existe, plusieurs fois | Le SDK met l'ancien fichier de côté, renomme le nouveau, puis efface l'ancien. | Le nouveau contenu à chaque fois, et aucun fichier dont le nom finit par `~0` |
| 31. Une musique WAV, puis un OGG, en boucle avec SDL_mixer | Le retour au début a été réécrit. | Aucun blanc entre deux tours |
| 32. Une image PNG transparente convertie en ARGB 4444 | Sa boucle de dessin est nouvelle. | Image entière, bords lisses, et rien du fond à travers les points opaques |
| 33. Un jeu ou un émulateur qui affiche une image à palette, agrandie, avec et sans filtre, pendant que plusieurs sons jouent | `essai_simd.app` ne dure qu'une minute environ. | Une image et des sons justes pendant plusieurs minutes |
| 34. Un programme qui prend toute la mémoire avec `malloc()`, l'écrit, puis la relit sans cesse pendant qu'un son joue | `malloc()` emploie deux zones que le firmware laisse libres, et trois autres qui lui servent à lire un livre à voix haute, une musique avec écho ou une vidéo. C'est ce que dit sa lecture. `essai_memoire.app` les contrôle pendant 40 secondes seulement. | Aucune valeur changée après plusieurs minutes. Puis un retour normal au menu, où un livre, une musique et une vidéo s'ouvrent encore. |
| 35. `mtaudio_stream_write()` à 32 000, 32 768 et 65 536 Hz | Elle compte sur un réveil dès la fin de chaque buffer de son. | Un son continu, sans craquement, à la bonne hauteur, et 60 images par seconde |
| 36. Une image de 160×144 avec `DISPLAY_SIZE(240, 216)`, puis une de 320×224 avec `DISPLAY_LINES`, par paquets de 8 lignes | Les lignes s'écrivent dans l'image que l'écran vient de recevoir. | Image entière, bords noirs, et pas de déchirure gênante |
| 37. Un émulateur entier, par exemple QuickNES ou gnuboy | Tous les chiffres de la [3.23](#323-bilan-console-par-console) viennent du simulateur. | La vitesse et la part de processeur annoncées |
| 38. Un émulateur compilé avec `-fprofile-generate` (voir `doc/gcc12.txt`) | L'écriture des comptes n'a servi qu'au simulateur. | Un fichier `GCOV00.DAT` à côté de l'application quand on la quitte, que `gcda` accepte |
| 39. Une application de plus de 6 Mo, liée avec `lib/dingoo-large.xn` | Le firmware n'a sans doute jamais chargé une application à cette adresse. | Elle démarre, et la console retourne normalement au menu |
| 40. Une image de 256 couleurs de 256×224, lissée, dont la palette change à chaque image, puis une de 224×288 avec `DISPLAY_SIZE(192, 240)` | Les boucles et les tables de la [3.26](#326-donner-au-sdk-les-points-de-256-couleurs-et-montrer-les-écrans-verticaux) sont nouvelles. | Images entières, couleurs justes, sans point égaré |
| 41. Une image PlayStation (`DISPLAY_FORMAT_ABGR1555`) de 512×240, puis des images de 304×224 et de 368×240, toutes lissées | Ce format et ces largeurs sont nouveaux (voir [3.22](#322-afficher-les-images-de-toutes-les-consoles)). | Images entières, sans point égaré, où le rouge et le bleu ne sont pas échangés |
| 42. Une image RGB565 de 320×240, puis une de 320×224 lissée, par `display_flip()` | Leurs lignes partent maintenant par paquets (voir [3.30](#330-ménager-la-mémoire-vive)). | Images entières, sans point égaré, et moins de temps qu'avec le SDK du commit `608cfce` |
| 43. Une application qui lit l'adresse 0, puis une autre qui divise par zéro | L'écran d'erreur (voir [3.33](#333-montrer-les-erreurs)) n'a tourné que dans le simulateur et dans QEMU. | Le texte s'affiche, A écrit `crash.txt`, et une autre touche redémarre la console |
| 44. Écrire avec `sysfont_print()` dans chaque langue, puis les noms des fichiers d'un dossier | Ces polices ont été lues dans les firmwares, jamais sur une console (voir [3.35](#335-écrire-avec-les-polices-de-la-console)). | 22 polices connues dans `z:` ou dans `a:`, des textes lisibles, et la durée de lecture d'un caractère chinois |

En cas de problème avec la première application :

- si elle ne démarre pas, y déclarer `void* g_pGameDecodeBuf;` et remettre l'ancien `lib/dingoo.o` (commit `74c3184`) avant de la recompiler ;
- si l'image ou le son sont abîmés, recompiler les bibliothèques sans les instructions SIMD, puis sans `pref 30` ni `pref 4`, et comparer. Le SDK entier a été essayé des deux façons au simulateur : les images et les sons sont les mêmes. Dans `dingoo_sdk/`, avec `DINGOO_SDK` défini, une ligne pour chaque essai :

```sh
make install_extra_libs CC="mipsel-linux-gcc -DNO_MXU" CPP="mipsel-linux-g++ -DNO_MXU"
make install_extra_libs CC="mipsel-linux-gcc -DNO_PREF30 -DNO_PREF4" CPP="mipsel-linux-g++ -DNO_PREF30 -DNO_PREF4"
```

## Annexe A. Mesures détaillées

Sauf mention contraire, les valeurs sont en cycles.

### A.1 Fonctions mémoire

| Opération | Avant | Après | Gain | Après, sans `pref 30` |
|---|---:|---:|---:|---:|
| `memcpy`, 153 600 octets hors cache | 1 305 842 | 356 941 | ×3,7 | 593 970 |
| `memcpy`, 4 096 octets en cache | 24 694 | 2 871 | ×8,6 | 2 603 |
| `memcpy`, 640 octets en cache | 3 958 | 563 | ×7,0 | 511 |
| `memcpy`, 640 octets, source décalée de 2 | 3 917 | 773 | ×5,1 | 727 |
| `memcpy`, 32 octets | 304 | 189 | ×1,6 | 187 |
| `memcpy`, 8 octets | 163 | 128 | ×1,3 | 128 |
| `memset`, 153 600 octets hors cache | 806 643 | 160 750 | ×5,0 | 351 990 |
| `memset`, 4 096 octets en cache | 16 457 | 1 538 | ×10,7 | 1 403 |
| `memmove` vers l'arrière, 4 096 octets | 32 884 | 3 458 | ×9,5 | 3 458 |
| `memcmp`, 1 024 octets égaux | 11 334 | 1 563 | ×7,3 | 1 563 |
| `strlen`, 200 caractères | 1 472 | 517 | ×2,8 | 517 |

Sans `pref 30`, `memcpy` se passe aussi de `pref 4`.

### A.2 Image type

| Version | Cycles | Temps à 336 MHz | Gain |
|---|---:|---:|---:|
| Avant | 7 195 533 | 21,4 ms | – |
| Après | 1 217 980 | 3,6 ms | ×5,9 |
| Après, sans `pref 4` | 1 502 333 | 4,5 ms | ×4,8 |
| Après, sans `pref 30` ni `pref 4` | 1 746 842 | 5,2 ms | ×4,1 |
| Après, avec `DISPLAY_DIRECT` | 851 012 | 2,5 ms | ×8,5 |
| Après, avec `DISPLAY_DIRECT`, sans `pref 4` | 1 041 684 | 3,1 ms | ×6,9 |
| Après, avec `DISPLAY_DIRECT`, sans `pref 30` ni `pref 4` | 1 146 387 | 3,4 ms | ×6,3 |

Le gain dépend de la vitesse supposée de la mémoire vive :

| Chargement et réécriture d'une ligne de cache | Avant | Après | Gain | Après, avec `DISPLAY_DIRECT` | Gain |
|---|---:|---:|---:|---:|---:|
| 0 cycle (mémoire instantanée) | 6 156 311 | 564 692 | ×10,9 | 459 883 | ×13,4 |
| 25 et 20 cycles | 6 802 839 | 824 238 | ×8,3 | 606 711 | ×11,2 |
| 40 et 36 cycles (hypothèse retenue) | 7 195 533 | 1 217 980 | ×5,9 | 851 012 | ×8,5 |
| 60 et 50 cycles | 7 763 192 | 1 712 620 | ×4,5 | 1 181 574 | ×6,6 |
| 80 et 60 cycles | 8 328 246 | 2 156 814 | ×3,9 | 1 480 898 | ×5,6 |

Les fonctions qui pèsent le plus :

- avant : `gfx_tex_draw()` 68,7 %, `gfx_point_draw()` 13,1 %, `display_flip()` 8,4 %, `sprite_draw()` 6,8 %, `gfx_font_print()` 2,0 % ;
- après : `memcpy` 59,9 %, `gfx_tex_draw()` 19,8 %, `sprite_draw()` 14,5 %, `gfx_font_print()` 3,4 %, remplissage des rectangles 1,1 %.

### A.3 Son

| Décodage OGG | Cycles par échantillon stéréo | Part du processeur |
|---|---:|---:|
| Avant | 1 228 | 16,1 % |
| Après | 477 | 6,3 % |
| Après, compilé avec `-O3` | 468 | 6,1 % |
| Après, compilé avec GCC 12 et `-O2` | 478 | 6,3 % |
| Après, compilé avec GCC 12 et `-O3` | 470 | 6,2 % |

| Mixeur, pour un buffer de 43 ms | Avant | Après | Gain | Part du processeur, après |
|---|---:|---:|---:|---:|
| 1 voie stéréo | 67 917 | 11 646 | ×5,8 | 0,1 % |
| 8 voies stéréo | 731 554 | 174 211 | ×4,2 | 1,2 % |
| 8 voies mono | 722 461 | 279 781 | ×2,6 | 2,0 % |
| 8 voies mono, en 8 bits à 22 050 Hz | refusé | 470 494 | – | 3,3 % |
| 8 voies mono, en 16 bits à 22 050 Hz | refusé | 366 009 | – | 2,6 % |
| 8 voies stéréo, en 8 bits à 44 100 Hz | refusé | 639 764 | – | 4,5 % |
| 8 voies stéréo, en 16 bits à 44 100 Hz | refusé | 316 901 | – | 2,2 % |
| 1 voie mono, en ADPCM à 22 050 Hz | refusé | 68 635 | – | 0,5 % |
| 8 voies mono, en ADPCM à 22 050 Hz | refusé | 490 278 | – | 3,4 % |
| 1 voie stéréo, en ADPCM à 44 100 Hz | refusé | 120 775 | – | 0,8 % |

Les sons de 16 bits à 48 000 Hz restent donc les moins coûteux. Tous les autres sont convertis pendant le mixage.

| Musique WAV avec SDL_mixer, pour 1 000 échantillons | En 16 bits | En ADPCM |
|---|---:|---:|
| Mono, à 22 050 Hz | 5 175 | 28 346 |
| Stéréo, à 44 100 Hz | 7 706 | 56 194 |

Les fonctions qui pèsent le plus dans chaque décodeur :

| Décodeur | Avant | Après |
|---|---|---|
| MP3 | `synth_full` 44,1 %, `III_decode` 19,4 %, `dct32` 13,5 %, `III_imdct_l` 10,9 % | `synth_full` 30,2 %, `dct32` 14,7 %, `III_huffdecode` 11,4 %, `dctIV` 9,9 % |
| OGG | `mdct_backward` 45,3 %, `vorbis_book_decodevv_add` 11,2 %, fenêtrage 7,0 % | `mdct_backward_half` 33,4 %, `vorbis_book_decodevv_add` 12,4 %, `_overlap_16` 7,7 % |

### A.4 Virgule fixe

| Fonction, pour 1 024 appels | Avant | Après | Gain |
|---|---:|---:|---:|
| `fix16_mul()` | 23 699 | 23 700 | aucun |
| `fix16_div()` | 194 439 | 68 120 | ×2,9 |
| `fix16_sin()`, nouveaux angles | 304 275 | 48 515 | ×6,3 |
| `fix16_sin()`, 32 angles répétés | 70 802 | 37 995 | ×1,9 |
| `fix16_sqrt()`, nouvelles valeurs | 1 007 113 | 87 902 | ×11,5 |
| `fix16_atan2()` | faux | 185 410 | – |
| `fix16_asin()` | faux | 339 677 | – |

### A.5 Compilateur et options, sur l'image type

| Compilateur et options | Avant | Après | Après, avec `DISPLAY_DIRECT` | `graphics.o` avant, en octets | `graphics.o` après, en octets |
|---|---:|---:|---:|---:|---:|
| GCC 4.1.2, `-O2 -mtune=r4000` (réglage actuel du SDK) | 6 960 091 | 1 218 489 | 851 561 | 10 832 | 18 112 |
| GCC 4.1.2, `-O2` | 7 195 090 | 1 218 290 | 851 261 | 11 120 | 18 352 |
| GCC 4.1.2, `-O3` (réglage d'origine) | 7 195 493 | 1 216 918 | 850 201 | 12 080 | 24 848 |
| GCC 4.1.2, `-O3 -mtune=4kc` | 7 195 493 | 1 216 918 | 850 201 | 12 080 | 24 848 |
| GCC 4.1.2, `-O3 -funroll-loops` | 7 214 072 | 1 309 267 | 942 387 | 19 328 | 57 392 |
| GCC 4.1.2, `-Os` | 6 902 714 | 1 315 817 | 948 668 | 9 856 | 16 064 |
| GCC 12, `-O2` | 6 398 358 | 1 246 117 | 879 098 | 10 472 | 16 888 |
| GCC 12, `-O2 -mtune=4kc` | 6 393 652 | 1 248 767 | 881 707 | 10 392 | 16 792 |
| GCC 12, `-O3` | 6 618 893 | 1 225 725 | 859 077 | 14 456 | 23 560 |

Ces durées diffèrent un peu de celles du tableau A.2, car les fonctions ne sont pas aux mêmes adresses. Après, `graphics.o` contient aussi les nouvelles fonctions : l'éditeur de liens retire celles dont l'application ne se sert pas.

### A.6 SDL et `sprintf`

| Opération SDL | Avant | Après | Gain |
|---|---:|---:|---:|
| Copie opaque, 320×240 | 1 314 995 | 362 472 | ×3,6 |
| Remplissage, 200×100 | 95 784 | 43 440 | ×2,2 |
| `SDL_UpdateRects()`, zone de 100×100 | 891 831 | 79 321 | ×11,2 |
| `SDL_Flip()`, avec `SDL_DOUBLEBUF` | 19 757 | 20 047 | aucun |
| `SDL_Flip()`, sans `SDL_DOUBLEBUF` | 19 726, mais l'écran scintille | 384 755 | – |
| `SDL_MixAudio()`, 500 valeurs, volume maximal | 17 120 | 3 063 | ×5,6 |
| `SDL_MixAudio()`, 500 valeurs, volume de 90 sur 128 | 17 120 | 3 391 | ×5,0 |

| Copie d'un sprite de 32×32 avec SDL | Avant | Après | Gain |
|---|---:|---:|---:|
| 8 bits, opaque | 13 615 | 9 047 | ×1,5 |
| 8 bits, transparente | 15 208 | 9 662 | ×1,6 |
| 8 bits, translucide | 80 738 | 43 835 | ×1,8 |
| 8 bits, transparente et translucide | 68 409 | 36 930 | ×1,9 |
| 16 bits, opaque | 13 359 | 4 886 | ×2,7 |
| 16 bits, transparente | 12 222 | 5 742 | ×2,1 |
| 16 bits, transparente, RLE | 12 012 | 5 371 | ×2,2 |
| 16 bits, translucide | 23 941 | 16 094 | ×1,5 |
| 16 bits, transparente et translucide | 106 598 | 18 442 | ×5,8 |
| 16 bits, transparente et translucide, RLE | 21 400 | 14 571 | ×1,5 |
| 32 bits, opaque | 15 622 | 12 603 | ×1,24 |
| 32 bits, transparente | 57 341 | 19 788 | ×2,9 |
| 32 bits, transparence propre à chaque pixel | 25 918 | 20 752 | ×1,2 |
| 32 bits, transparence propre à chaque pixel, RLE | 22 458 | 18 541 | ×1,2 |

| Image de jeu SDL | Avant | Après | Avant, avec `SDL_RLEACCEL` | Après, avec `SDL_RLEACCEL` |
|---|---:|---:|---:|---:|
| Fond de 320×240 | 1 312 475 | 358 220 | 1 312 355 | 358 718 |
| 40 tuiles 16×16 | 209 516 | 64 265 | 209 508 | 64 200 |
| 30 sprites 32×32 transparents | 544 038 | 288 146 | 2 766 619 | 288 270 |
| 10 sprites 32×32 transparents et translucides | 1 123 335 | 194 462 | 846 320 | 195 015 |
| 8 images 32×32 de 32 bits | 273 520 | 165 116 | 1 145 852 | 165 209 |
| 24 lettres 8×8 de 8 bits | 53 406 | 41 866 | 53 353 | 42 500 |
| Image complète | 3 516 290 | 1 112 078 | 6 334 009 | 1 113 914 |

Avec `SDL_RLEACCEL`, le fond est aussi décalé d'un pixel en mémoire : cela ne ralentit plus sa copie.

| Appel à `sprintf` | Avant | Après | Gain |
|---|---:|---:|---:|
| `"%d"` | 5 822 | 332 | ×17,5 |
| Ligne de score avec deux nombres | 11 410 | 623 | ×18,3 |
| `"%.2f"` | 45 469 | 985 | ×46,2 |

### A.7 Affichage et fichiers

| `display_flip()`, selon l'image | Avant | Après |
|---|---:|---:|
| 320×240, RGB565 | 605 502 | 369 135 |
| 320×240, RGB565, avec `DISPLAY_DIRECT` | – | 2 936 |
| 160×120 agrandie | 1 104 602 | 312 907 |
| 256×240 agrandie | 1 220 935 | 338 611 |
| 160×120 agrandie, avec filtre | 8 145 280 | 414 929 |
| 640×480 réduite, avec filtre | faux | 1 789 931 |
| Retournée (`DISPLAY_HFLIP`) | aucun affichage | 706 333 |
| Tournée (`DISPLAY_ROTATE`) | aucun affichage | 374 672 |
| Palette de 256 couleurs (CLUT8) | faux | 366 151 |
| Palette de 256 couleurs, 160×120 agrandie | faux | 243 133 |
| RGBA5551 | non mesuré | 390 017 |
| RGB888 | faux | 512 581 |
| RGBA8888 | faux | 572 778 |

Les parties [3.19](#319-employer-les-instructions-simd) et [3.22](#322-afficher-les-images-de-toutes-les-consoles) donnent les durées des images d'émulateurs, dans plusieurs tailles et plusieurs formats.

| Lecture de 4 000 octets | Avant | Après | Appels au firmware, avant | Appels au firmware, après |
|---|---:|---:|---:|---:|
| `fgetc()` | 610 390 | 121 355 | 8 001 | 17 |
| `fgets()` | 556 294 | 43 133 | 8 001 | 17 |
| `fread()` de 2 octets | 318 296 | 107 111 | 4 001 | 17 |
| `fread()` de 4 000 octets | 35 265 | 8 214 | 2 | 2 |

Ces durées ne comptent presque rien pour le firmware : sur console, c'est surtout le nombre d'appels qui compte (déduit).

### A.8 Mémoire occupée par les exemples

Au chargement, en octets : code, données et variables. Ces valeurs viennent de `mipsel-linux-size`, lancé sur le fichier `.elf` de chaque exemple. La mémoire demandée par `malloc()` n'est pas comptée, pas même les 153 600 octets que le SDK d'origine réservait au lancement. SDL demande maintenant 68 Ko de cette façon quand le son est ouvert.

| Exemple | Mémoire vive, avant | Après | Gain | Fichier `.app`, avant | Après | Gain |
|---|---:|---:|---:|---:|---:|---:|
| `AstroLander` | 244 292 | 143 036 | −41 % | 121 552 | 121 392 | 0 % |
| `ListDirectory` | 82 556 | 71 396 | −14 % | 83 056 | 74 864 | −10 % |
| `MineSweeper` | 88 796 | 80 808 | −9 % | 89 520 | 84 496 | −6 % |
| `SDLPong` | 1 210 088 | 510 488 | −58 % | 1 063 952 | 508 656 | −52 % |
| `fgl_cube_demo` | 276 404 | 109 716 | −60 % | 178 752 | 113 424 | −37 % |
| `fgl_model_demo` | 277 236 | 114 228 | −59 % | 179 584 | 117 936 | −34 % |
| `fgl_sphere_demo` | 276 148 | 111 388 | −60 % | 178 496 | 115 024 | −36 % |
| `fgl_sprite_demo` | 274 804 | 107 892 | −61 % | 177 152 | 111 600 | −37 % |
| `modplay_demo` | 250 712 | 126 368 | −50 % | 142 816 | 119 504 | −16 % |
| `posix_readdir` | 69 572 | 42 804 | −38 % | 70 320 | 46 768 | −33 % |
| `printf_replacement` | 68 260 | 41 012 | −40 % | 69 264 | 45 232 | −35 % |
| `sdl_hello_world` | 401 692 | 179 824 | −55 % | 258 656 | 178 448 | −31 % |
| `sml_audio_demo` | 192 020 | 76 616 | −60 % | 94 416 | 80 304 | −15 % |
| `sml_mixer_demo` | 221 268 | 111 148 | −50 % | 98 736 | 89 712 | −9 % |
| `sml_overclock` | 93 804 | 82 752 | −12 % | 94 560 | 86 416 | −9 % |
| `sml_sprite_demo` | 85 596 | 77 704 | −9 % | 86 352 | 81 424 | −6 % |
| `smlgui_keyboard` | 133 004 | 79 136 | −41 % | 133 680 | 82 768 | −38 % |
| `testthread` | 161 020 | 147 512 | −8 % | 128 992 | 118 448 | −8 % |
| `tga_viewer_sim` | 130 876 | 122 036 | −7 % | 131 200 | 125 328 | −4 % |
| `zaxxon_hello_world` | 129 636 | 106 572 | −18 % | 130 768 | 110 864 | −15 % |
| Ensemble | 4 667 784 | 2 442 436 | −48 % | 3 511 824 | 2 412 608 | −31 % |

Pour `tga_viewer_sim`, il s'agit d'un fichier `.sim`. `sml_resource_demo` est un nouvel exemple : il n'a pas d'équivalent dans le SDK d'origine.

La quatrième passe a ajouté 5 à 7 Ko aux quinze exemples qui affichent avec SML, surtout pour l'agrandisseur des images de 256 points (4,8 Ko), et moins de 2 Ko aux cinq autres.

La cinquième passe a ajouté 2,8 à 6,7 Ko à chaque exemple : 2,7 Ko pour `malloc()`, le reste pour les fonctions de fichiers et la SDL.

La sixième passe a ajouté 8 Ko aux exemples qui affichent avec SML, 10 Ko à `AstroLander` et à `sml_mixer_demo`, qui jouent aussi des sons avec elle, et 7 à 9 Ko aux deux exemples SDL. Les trois autres n'ont pas changé. C'est le prix des boucles SIMD (voir [3.19](#319-employer-les-instructions-simd)).

La septième passe a ajouté 10,0 à 10,6 Ko aux quinze exemples qui affichent avec SML, surtout pour les boucles qui lissent les images des émulateurs (voir [3.22](#322-afficher-les-images-de-toutes-les-consoles)). Elle a ajouté 2,7 Ko aux deux exemples SDL et 1,8 Ko aux trois autres, presque tout pour `malloc()`.

La huitième passe a ajouté 17,8 Ko aux quinze exemples qui affichent avec SML, presque tout pour les boucles qui lissent les images de 8 bits et les écrans verticaux (voir [3.26](#326-donner-au-sdk-les-points-de-256-couleurs-et-montrer-les-écrans-verticaux)), et 0,3 Ko aux cinq autres.

La neuvième passe a ajouté 17 Ko aux quinze exemples qui affichent avec SML, presque tout pour les largeurs de la PlayStation et de l'arcade (voir [3.22](#322-afficher-les-images-de-toutes-les-consoles)), et 1,0 à 1,4 Ko aux cinq autres, pour `malloc()` et les fonctions de fichiers.

La dixième passe n'a changé que `SDLPong`, le seul qui lise une image PNG : 0,8 Ko de plus. Une application qui joue des modules avec MikMod prend 0,4 Ko de plus, et une qui lit ou écrit des fichiers `.gz` 0,9 Ko.

La quatorzième passe a retiré 42 Ko aux quinze exemples qui affichent avec SML, car aucun n'étire ses images, 11 Ko à `sdl_hello_world` et 284 Ko à `SDLPong`, dont 178 grâce aux trois lignes ajoutées à son code (voir [3.32](#332-alléger-les-applications)). Les trois autres n'ont pas changé.

La quinzième passe a ajouté 5,4 à 5,6 Ko à chaque exemple, pour l'écran d'erreur (voir [3.33](#333-montrer-les-erreurs)). La seizième en a ajouté 160 à 256 octets, pour lire sans danger les fichiers du lecteur `z:` (voir [6.15](#615-trouvé-lors-de-la-seizième-passe)).

Plus aucun exemple ne prend donc davantage de mémoire qu'avec le SDK d'origine, et aucun fichier `.app` n'est plus gros. De plus, `malloc()` leur trouve environ 10 Mo de plus (voir [3.20](#320-employer-toute-la-mémoire) et [3.24](#324-trouver-encore-de-la-mémoire)). Une application qui étire ses images avec SML emporte toujours les boucles d'affichage écrites depuis la quatrième passe : environ 57 Ko, dont 12 Ko qui ne servent que si le firmware ne permet pas les instructions SIMD.

### A.9 Les mêmes programmes avec les deux SDK

Chaque programme est compilé deux fois, sans changer une ligne : avec le SDK d'origine (branche `master`), puis avec le SDK corrigé (branche `v2`). Tout l'écart vient donc du SDK.

#### Exemples du SDK d'origine

Ils gardent leurs propres Makefiles. `bench/run.sh origine` refait ces mesures. Les cycles sont ceux du programme et du SDK, sans le firmware, la carte ni les attentes. « Une image » est la médiane de toute la partie.

| Exemple | Une image, avant | Après | Gain | Du lancement à la première image, avant | Après | Gain |
|---|---:|---:|---:|---:|---:|---:|
| `AstroLander` | 1 761 286 | 720 705 | ×2,4 | 1 679 527 | 811 112 | ×2,1 |
| `ListDirectory` | 4 852 097 | 698 528 | ×6,9 | 1 379 732 | 737 596 | ×1,87 |
| `MineSweeper` | 1 178 725 | 629 323 | ×1,87 | 1 378 997 | 736 668 | ×1,87 |
| `SDLPong` | 2 598 416 | 833 219 | ×3,1 | 25 318 364 | 9 990 316 | ×2,5 |
| `fgl_cube_demo` | 3 642 849 | 1 476 527 | ×2,5 | 5 962 703 | 1 697 114 | ×3,5 |
| `fgl_model_demo` | 7 975 042 | 3 266 157 | ×2,4 | 93 618 590 | 5 326 999 | ×17,6 |
| `fgl_sphere_demo` | 5 176 773 | 2 478 940 | ×2,1 | 39 722 409 | 8 228 481 | ×4,8 |
| `fgl_sprite_demo` | 2 818 057 | 970 144 | ×2,9 | 5 454 824 | 1 486 813 | ×3,7 |
| `modplay_demo` | – | – | – | 10 009 480 | 2 169 968 | ×4,6 |
| `sdl_hello_world` | 1 117 736 | 375 848 | ×3,0 | 4 896 825 | 1 315 063 | ×3,7 |
| `sml_audio_demo` | – | – | – | 1 828 869 | 852 151 | ×2,1 |
| `sml_mixer_demo` | – | – | – | 1 896 659 | 927 562 | ×2,0 |
| `sml_overclock` | 1 235 846 | 614 316 | ×2,0 | 1 378 533 | 736 806 | ×1,87 |
| `sml_sprite_demo` | 1 098 464 | 569 109 | ×1,93 | 1 378 679 | 737 198 | ×1,87 |
| `smlgui_keyboard` | 960 714 | 539 057 | ×1,78 | 1 378 991 | 736 775 | ×1,87 |
| `testthread` | 1 051 557 | 560 111 | ×1,88 | 1 455 129 | 818 442 | ×1,78 |
| `tga_viewer_sim` | 1 389 537 | 604 268 | ×2,3 | 1 379 753 | 737 472 | ×1,87 |
| `zaxxon_hello_world` | – | – | – | 430 262 | 419 421 | ×1,03 |

Un tiret désigne un exemple qui n'affiche qu'une image. `ListDirectory` n'en affiche que deux. Il manque `posix_readdir` et `printf_replacement`, qui n'affichent rien.

**Mémoire.** Pour les 20 exemples ensemble, en octets, code, données et variables :

| Compilation | Mémoire vive | Fichiers `.app` |
|---|---:|---:|
| SDK d'origine | 4 667 784 | 3 511 824 |
| SDK corrigé, sans rien changer | 3 466 564 | 3 430 784 |
| SDK corrigé, avec `--gc-sections` ajouté à `LD_OPTS` | 2 631 348 | 2 599 232 |

Sans cette option, l'éditeur de liens garde des fonctions que l'exemple n'appelle pas. Six exemples prennent alors 30 à 36 Ko de mémoire de plus qu'avec le SDK d'origine (`ListDirectory`, `MineSweeper`, `sml_overclock`, `sml_sprite_demo`, `testthread` et `tga_viewer_sim`), et onze fichiers grossissent de 3 à 40 Ko. Les quatorze autres exemples prennent 0,2 à 400 Ko de mémoire de moins.

Avec elle, les 20 exemples donnent les mêmes images et les mêmes sons, et aucun ne prend plus de mémoire qu'avec le SDK d'origine : ils en gagnent 6 à 505 Ko. Un seul prend plus de place sur la carte, `AstroLander`, pour 2,5 Ko. Elle suffit presque à égaler les exemples de la branche `v2` (voir [A.8](#a8-mémoire-occupée-par-les-exemples)), sauf `SDLPong`, dont le code laisse en plus de côté ce qui ne lui sert pas.

À la mémoire du programme s'ajoute celle que demande `malloc()`. Au plus fort de la partie, `fgl_model_demo` en réservait 10 293 882 octets avec le SDK d'origine, et en réserve 743 914 avec le SDK corrigé. `SDLPong` passe de 967 091 à 681 365.

#### Cœur d'émulateur SNES

C'est celui de la partie [3.17](#317-servir-les-émulateurs), compilé avec GCC 4.1.2. Chaque case donne les cycles du cœur, puis ceux de l'affichage, pour une image. La dernière colonne donne les images par seconde à 336 MHz avec les trois réglages, sans le travail du firmware (calculé).

| Scène | SDK d'origine, `-O2` | SDK corrigé, `-O2` | SDK corrigé, `-O2 -mtune=r4000 -G256` et `DISPLAY_DIRECT` | Images par seconde |
|---|---:|---:|---:|---:|
| Écran de sélection | 7 101 345 + 1 637 717 | 6 644 754 + 663 897 | 6 401 997 + 1 540 | 38 → 46 → 52 |
| Niveau en mode 7 | 8 457 093 + 1 642 104 | 7 971 466 + 672 730 | 7 389 682 + 1 556 | 33 → 39 → 45 |
| Démo de perspective | 5 018 488 + 1 666 916 | 4 318 327 + 674 049 | 4 015 654 + 1 430 | 50 → 67 → 84 |
| Musique seule | 2 847 570 + 1 616 469 | 2 347 190 + 677 269 | 2 037 485 + 1 337 | 75 → 111 → 165 |

Tel quel, le SDK d'origine ne suffit pas à ce cœur : `bsearch()` et `sqrtf()` y manquent. Une fois ces fonctions ajoutées, les 140 images du niveau en mode 7 sont fausses, car son `memset()` ne fait rien quand la valeur dépasse 255 (voir [6.1](#61-confirmés-par-lexécution)). Les mesures ont donc été faites avec un `memset()` juste, écrit octet par octet comme celui d'origine. Avec lui, les deux SDK donnent les images et le son que ce cœur donne sur un PC. Ce cœur sort des images RGB565 : les instructions SIMD de la sixième passe ne changent pas sa vitesse (mesuré).

#### Programme de vitesse

C'est celui à lancer sur la console (voir la [partie 10](#10-ce-qui-reste-à-valider-sur-console)). Voici ce qu'il affiche dans le simulateur, en microsecondes. `bench/run.sh vitesse` refait ces mesures.

| Opération | SDK d'origine | SDK corrigé | Gain |
|---|---:|---:|---:|
| Témoin : 100 000 instructions | 298,4 | 298,4 | – |
| Témoin : 64 Ko lus en mémoire vive | 254,4 | 254,1 | – |
| `display_flip()` | 2 043 | 1 065 | ×1,92 |
| Écran d'une seule couleur | 1 082 | 512,0 | ×2,1 |
| Décor de 320×240 | 9 581 | 1 082 | ×8,9 |
| 100 sprites de 32×32 | 11 456 | 1 655 | ×6,9 |
| 10 textes | 1 400 | 348,2 | ×4,0 |
| 100 rectangles | 7 452 | 1 944 | ×3,8 |
| 100 lignes | 1 854 | 1 641 | ×1,13 |
| 50 triangles | 3 095 | 2 249 | ×1,38 |
| Une image de jeu en 2D | 17 017 | 3 003 | ×5,7 |
| Une image d'une sphère en 3D | 15 015 | 6 840 | ×2,2 |
| 1 000 `malloc()` et `free()` | 42 242 | 13 881 | ×3,0 |
| `memcpy()` de 64 Ko | 1 663 | 464,5 | ×3,6 |
| `memset()` de 64 Ko | 1 021 | 217,1 | ×4,7 |
| 100 petits `memcpy()` | 50,4 | 24,7 | ×2,0 |
| 20 `sprintf()` | 4 573 | 76,3 | ×60 |
| 768 calculs en `float` | 531,0 | 89,6 | ×5,9 |
| 256 divisions en `float` | 370,1 | 49,6 | ×7,5 |
| 16 `sin()` et `sqrt()` | 647,9 | 26,4 | ×25 |
| 2 s de MP3 | 280 280 | 109 109 | ×2,6 |
| 2 s d'OGG | 340 340 | 128 128 | ×2,7 |
| Image PNG de 320×240 | 18 101 | 5 977 | ×3,0 |
| Image TGA de 320×240 | 94 094 | 4 838 | ×19,4 |
| SDL : voile transparent de 128×128 | 1 378 | 526,8 | ×2,6 |
| SDL : halo de 128×128, transparence par point | 2 022 | 1 610 | ×1,26 |
| SDL : un texte | 456,0 | 110,8 | ×4,1 |
| SDL : 4 sons mélangés | 889,8 | 157,5 | ×5,6 |
| Lire un fichier de 256 Ko | 6 807 | 6 652 | ×1,02 |
| Lire 1 000 fois 16 octets | 1 100 | 645,8 | ×1,70 |

Le simulateur ne compte pas le temps que mettent la carte et le vrai firmware : les deux dernières lignes seront plus longues sur la console. La ligne des 100 petits `memcpy()` va de 23 à 27 µs selon la seule place du code en mémoire (mesuré).

### A.10 Cœurs compilés d'après leurs jeux

Cycles par image du cœur, sans l'affichage ni le son, en pleine partie. « Appris » désigne un jeu qui a servi à compter les chemins (voir [3.25](#325-laisser-le-compilateur-apprendre-des-jeux)), et les options sont celles de la [3.29](#329-choisir-les-options-du-compilateur) :

| Cœur | Jeu | `-O2 -mtune=r4000` | Options de la 3.29 | Apprentissage | Les deux |
|---|---|---:|---:|---:|---:|
| SMS Plus GX | Astro Force (appris) | 2 121 436 | 1 738 325 | 1 765 913 | 1 726 863 |
| SMS Plus GX | Silver Valley, en mode Game Gear (appris) | 2 047 256 | 1 740 187 | 1 738 886 | 1 704 941 |
| SMS Plus GX | Waimanu | 2 052 614 | 1 647 393 | 1 683 926 | 1 629 390 |
| SMS Plus GX | Waimanu, en mode Game Gear | 1 803 033 | 1 465 218 | 1 494 599 | 1 447 321 |
| gpSP | Anguna (appris) | 3 075 188 | 2 730 090 | 2 731 566 | 2 607 157 |
| gpSP | Goodboy Advance (appris) | 2 623 152 | 2 505 439 | 2 319 038 | 2 398 172 |
| gpSP | Holy Hell | 3 303 170 | 2 778 901 | 2 887 218 | 2 682 857 |
| gpSP | Another World | 1 980 584 | 1 769 788 | 1 758 148 | 1 694 851 |
| gnuboy | Blastah (appris) | 3 378 303 | 2 990 135 | 3 204 501 | 2 485 863 |
| gnuboy | Geometrix (appris) | 1 643 574 | 1 430 324 | 1 498 305 | 1 267 170 |
| gnuboy | µCity | 1 110 322 | 911 132 | 973 429 | 858 334 |
| gnuboy | Initial D | 3 346 561 | 3 185 490 | 3 318 586 | 2 744 116 |
| RACE | Q*bert (appris) | 2 546 872 | 2 369 218 | 2 281 198 | 2 047 602 |
| RACE | Last Resort | 2 971 306 | 2 785 959 | 2 758 371 | 2 412 905 |
| QuickNES | Nova the Squirrel (appris) | 1 060 633 | 902 219 | 1 037 153 | 889 508 |
| QuickNES | Roulette (appris) | 883 049 | 735 213 | 870 409 | 735 451 |
| QuickNES | Nomolos | 955 549 | 802 337 | 936 861 | 797 847 |
| QuickNES | Owlia | 1 078 315 | 914 136 | 1 060 753 | 909 264 |
| FB Alpha 2012 | programme écrit pour l'essai, écran chargé de sprites (appris) | 9 582 798 | 9 247 168 | 9 099 505 | 8 991 208 |
| Snes9x 2002 | démo « Axel F » (appris) | 2 134 451 | 2 081 075 | 2 173 825 | 2 046 409 |
| Snes9x 2002 | écran de sélection (appris) | 6 264 088 | 5 980 271 | 6 037 066 | 5 948 156 |
| Snes9x 2002 | démo de perspective | 3 736 406 | 3 612 345 | 3 996 803 | 3 651 528 |
| Snes9x 2002 | niveau en mode 7 | 6 841 757 | 6 699 949 | 6 898 209 | 6 830 891 |
| Snes9x 2002 | programme écrit pour l'essai, processeur occupé | 2 180 555 | 2 159 397 | 2 181 135 | 2 300 878 |
| MAME 2000 | programme écrit pour l'essai (appris) | 1 003 820 | 984 687 | 952 282 | 938 526 |
| PicoDrive | Cave Story (appris) | 3 720 936 | 3 679 533 | 3 750 396 | 3 617 350 |
| PicoDrive | Papi Commando Remix (appris) | 3 769 730 | 3 696 922 | 3 811 271 | 3 687 448 |
| PicoDrive | Old Towers | 3 877 276 | 3 862 374 | 3 888 415 | 3 817 637 |
| PicoDrive | TGU II | 5 409 980 | 5 294 621 | 5 428 971 | 5 296 581 |
| PicoDrive | 32X, programme écrit pour l'essai | 9 005 598 | 8 805 076 | 8 748 660 | 8 765 212 |

Place des applications sur la carte, en octets :

| Cœur | `-O2 -mtune=r4000` | Options de la 3.29 | Apprentissage | Les deux |
|---|---:|---:|---:|---:|
| SMS Plus GX | 271 440 | 312 368 | 291 248 | 307 248 |
| gpSP | 1 121 456 | 1 453 424 | 1 261 872 | 1 357 168 |
| gnuboy | 243 152 | 309 264 | 275 824 | 293 008 |
| RACE | 302 928 | 345 296 | 328 112 | 336 208 |
| QuickNES | 1 176 688 | 1 385 488 | 1 257 776 | 1 404 528 |
| FB Alpha 2012 | 1 727 856 | 1 905 968 | 1 892 016 | 1 949 264 |
| Snes9x 2002 | 650 992 | 802 192 | 708 560 | 757 776 |
| MAME 2000 | 2 509 872 | 2 978 512 | 2 898 256 | 3 045 968 |
| PicoDrive | 1 177 840 | 1 588 112 | 1 439 248 | 1 602 896 |

Ces mesures datent de la onzième passe, et remplacent celles de la huitième. Les cycles sont des moyennes de trois ordres des fichiers à l'édition de liens, tirés au hasard, et de six pour gpSP.

## Annexe B. Refaire les mesures

Tout ce qui a servi aux mesures se trouve dans le dossier [`bench/`](bench/README.md) : le simulateur, les programmes de test et les résultats de référence. Avec Docker, une seule commande suffit :

```sh
bench/run.sh
```

Elle prépare les compilateurs, lance tous les tests avec le SDK d'origine, puis avec celui du dépôt, et compare les résultats à ceux de cette analyse. Il faut compter une dizaine de minutes avec quatre cœurs, et quelques-unes de plus la première fois. Le [guide du banc](bench/README.md) présente les autres commandes : vérification avec QEMU, lancement des exemples du SDK, comparaison des mêmes programmes avec les deux SDK, compilation avec GCC 12.

Les mesures des parties [3.11](#311-accélérer-la-3d) à [3.14](#314-reprendre-tout-le-code-pour-la-vitesse) viennent des petites applications de `bench/apps/`. Pour retrouver leurs valeurs d'avant, il faut les lancer avec le SDK du commit `7760719`, ou `0f2ece1` pour la partie 3.14. Celles des parties [3.15](#315-affiner-lhorloge-et-les-attentes) et [3.16](#316-garder-les-sons-compressés) viennent des tests `clock`, `sdl` et `sound`, et des applications `sdl_attente` et `adpcm_mixer`.

Celles de la partie [3.18](#318-chasser-les-derniers-gains) viennent des applications `libc_petits_blocs`, `ttf_texte`, `sdl_formats`, `mix_fichiers`, `adpcm_mixer`, `mod_it`, `mod_formats`, `mod_fichiers`, `mod_mikmod`, `ogg_deplace`, `ogg_vitesse`, `zlib_gz`, `img_formats`, `sdl_divers`, `sml_touches` et `sml_calcul`. Leurs valeurs d'avant ont été mesurées avec ces mêmes applications, liées au SDK du commit `4302109`.

Celles de la partie [3.19](#319-employer-les-instructions-simd) viennent des tests `display`, `gfx`, `sound` et `sdlmix`, et des applications `sdl_formats`, `sdl_video`, `deux_vitesse`, `mix_voies` et `mod_mikmod`. Leurs valeurs d'avant ont été mesurées de la même façon, avec le SDK du commit `eb20b80`. Un test dont le nom finit par `_nomxu` est le même, lancé avec l'option `-x 1` du simulateur : il se comporte alors comme une console dont le firmware n'a pas mis l'unité MXU en marche. `mxu_codes` contrôle les instructions une par une, et `mxu` ce que répond `mxu_usable()`.

Celles des parties [3.20](#320-employer-toute-la-mémoire) à [3.22](#322-afficher-les-images-de-toutes-les-consoles) viennent des tests `malloc_add`, `stream`, `scale`, `zones` et `display`, et des applications `libc_memoire`, `sml_flux`, `sml_256` et `sdl_divers`. Leurs valeurs d'avant ont été mesurées de la même façon, avec le SDK du commit `4227dfe`. `sml_flux_interrompu` est `sml_flux`, que d'autres tâches interrompent à tout moment. `libc_portage` essaie les fonctions ajoutées pour compiler les émulateurs, et les applications dont le nom finit par `_gcc12` sont compilées avec GCC 12. Les mesures d'émulateurs entiers, elles, demandent les cœurs et les jeux cités dans l'[annexe D](#annexe-d-sources) : elles ne sont pas dans `bench/`.

Celles de la partie [3.24](#324-trouver-encore-de-la-mémoire) viennent de l'application `libc_memoire`. `libc_memoire_large` est la même, chargée plus bas en mémoire, et `libc_memoire_ailleurs` la lance avec un firmware dont la pile est à une autre adresse. `libc_memoire_livre` la lance après la lecture d'un livre : une des trois zones du firmware a déjà servi, et le SDK doit la laisser. Leurs valeurs d'avant ont été mesurées avec le SDK du commit `ceead14`, et avec celui du commit `c1cd3f0` pour ces trois zones. Pour la partie [3.25](#325-laisser-le-compilateur-apprendre-des-jeux), `cpp_profil` est un petit émulateur en C et en C++ : `cpp_profil_gcc12` et `cpp_profil_appris` sont le même, compilé avec GCC 12, puis d'après un profil. Le test `profil` compare les fichiers de `gcda` à ceux de GCC, et lance pour cela le même programme sous Linux. Pour la partie [3.26](#326-donner-au-sdk-les-points-de-256-couleurs-et-montrer-les-écrans-verticaux), les images viennent du test `zones`, lancé aussi avec le SDK du commit `ceead14`. `string_cache` reprend le test `string_all`, et `display_cache` le test `zones`, avec un cache de données vidé au hasard (option `-z` du simulateur).

Pour la neuvième passe, les nouvelles largeurs et les images PlayStation de la [3.22](#322-afficher-les-images-de-toutes-les-consoles) viennent des tests `scale` et `playstation`. Leurs valeurs d'avant ont été mesurées avec les mêmes images et le SDK du commit `c1cd3f0`. Les applications `libc_manques` et `zlib_gz` essaient `dup()`, et le test `outils` la correction d'`elf2app`. L'essai de la [3.28](#328-essayer-la-playstation) demande l'émulateur cité dans l'[annexe D](#annexe-d-sources) et deux programmes écrits pour l'occasion : il n'est pas dans `bench/`.

Pour la dixième passe, `mod_limites`, `png_limites` et `zlib_limites` vérifient les corrections de la [6.11](#611-trouvés-lors-de-la-dixième-passe). Avec le SDK du commit `062a47d`, la première s'arrête sur une adresse invalide pendant les essais de morceaux qui ont trop de motifs. La deuxième trouve trois valeurs fausses, puis s'arrête de même. La troisième en trouve 44 sur 111. Leurs valeurs attendues viennent de libpng 1.6.59 et de zlib 1.4. Les comparaisons sur PC et les mesures de GCC 16.2 ne sont pas dans `bench/`.

Pour la onzième passe, `cpp_profil_rapide` et `cpp_profil_appris` compilent un très petit émulateur avec les options de la [3.29](#329-choisir-les-options-du-compilateur), sans puis avec apprentissage. `fgl_profondeur_trace` vérifie la correction de la [6.12](#612-trouvé-lors-de-la-onzième-passe) : avec le SDK du commit `1f837a6`, elle annonce trois images fausses. Les mesures des neuf cœurs demandent, comme avant, les cœurs et les jeux de l'[annexe D](#annexe-d-sources).

Pour la douzième passe, les durées de la [3.30](#330-ménager-la-mémoire-vive) viennent de l'application `sml_bancs`, lancée avec l'option `-b` du simulateur. Leurs valeurs d'avant ont été mesurées avec cette même application, liée au SDK du commit `608cfce`. Les tests `string_all`, `string_cache` et `scale` contrôlent les grandes copies et les grandes images.

Pour la treizième passe, `pannes_libc`, `pannes_sml`, `pannes_sdl`, `pannes_son` et `pannes_modules` refusent chaque demande à son tour. `bench/src/pannes.h` explique comment. Avec le SDK du commit `f2d5a08`, les quatre premières annoncent des résultats faux ou de la mémoire perdue, et toutes sauf `pannes_sml` s'arrêtent avant la fin, sur une adresse invalide ou une boucle sans fin. `libc_fichiers`, `sml_son` et `adpcm_mixer` vérifient `fmemopen()`, le son mono et la musique WAV à volume réduit. Les essais sur PC, le compte des cycles perdus et le contrôle de la mémoire ne sont pas dans `bench/` : ils demandent des fichiers trouvés ailleurs, les cœurs d'émulateurs ou un simulateur modifié.

Pour la quatorzième passe, `mod_trackers` joue 101 des 558 morceaux de la [6.14](#614-trouvés-lors-de-la-quatorzième-passe), et `mod_hasard` des effets tirés au hasard. Avec le SDK du commit `870ec6f`, la première annonce 94 morceaux faux, et la seconde s'arrête sur une division par zéro. `sdl_deux_taches`, `sdl_rle`, `sdl_conversions`, `sdl_divers`, `mix_fichiers` et `mix_musique` vérifient les corrections de SDL et de SDL_mixer : chacune annonce alors de 2 à 36 résultats faux. `sdl_son`, qui ouvre aussi le son à 1 MHz, n'y finit pas. `sdl_sans`, `mod_choix`, `ttf_sans_bytecode`, `ttf_sans_autohint` et `sml_sans` vérifient ce que les applications laissent de côté (voir [3.32](#332-alléger-les-applications)). La comparaison avec OpenMPT et la lecture des fichiers abîmés ne sont pas dans `bench/`.

Depuis la quatrième passe, le petit firmware qui lance les applications (`bench/src/firmware.c`) suit le firmware officiel, lu dans ses versions 1.20 et 1.22 : pas du système de 10,01 ms, tâches lancées avec la pile et le registre `gp` que le vrai leur donne, touches relues toutes les 20 ms, neuf fréquences de son et deux buffers, modes d'ouverture des fichiers, mémoire de 15 Mo où `malloc()` parcourt la liste des blocs, image de l'écran juste avant elle depuis la septième passe, mémoire libre avant l'application depuis la huitième, trois zones de ses variables à zéro depuis la neuvième, image de l'écran que l'on peut déplacer depuis la douzième, cache de données vidé à chaque image et à chaque morceau de son. Le simulateur garde ce que le cache d'instructions a lu, et traduit les adresses inférieures à 0x80000000 comme le processeur. Les mesures de [3.15](#315-affiner-lhorloge-et-les-attentes) et de [3.17](#317-servir-les-émulateurs) viennent des tests `clock`, `string` et `hw`, et des applications `sdl_attente`, `libc_code`, `sml_256`, `sml_touches`, `sml_tlb`, `libc_pile`, `libc_gp` et `libc_gp_256`.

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
| Changement de page dans un banc de la mémoire vive | rien, ou avec l'option `-b` 9 cycles pour ouvrir une page, et 18 s'il faut d'abord en fermer une autre (calculé d'après les réglages lus) |
| Rafraîchissement de la mémoire vive | rien, ou avec l'option `-b` 36 cycles, tous les 5 952, qui ferment aussi toutes les pages (calculé) |
| Chargement en avance par `pref 4` | une ligne à la fois, sans bloquer le processeur (hypothèse) |
| Réservation par `pref 30` | attend la mémoire si la ligne remplacée doit être réécrite (hypothèse) |
| Instructions MXU | résultat disponible après 1 cycle, 2 pour une lecture ou un minimum, 3 pour un produit et 4 vers un registre ordinaire |

## Annexe C. Ce qui n'a pas été analysé

Tout le SDK a été relu, sauf :

- **MP3 :** les couches I et II (`layer12.c` de libmad), seulement essayées ;
- **polices :** les moteurs de FreeType, comparés aux corrections officielles et essayés avec des fichiers abîmés, mais pas relus ligne par ligne ;
- **Gemei A330 :** les parties du code qui lui sont réservées.

D'autres parties ont été relues, mais peu essayées :

- **PNG :** l'écriture des images et la lecture au fil de l'arrivée des données (`pngpread.c`), essayées avec de petites images seulement ;
- **musiques :** les formats rares de MikMod, faute de vrais morceaux. Ils ont été essayés avec des fichiers fabriqués, puis abîmés au hasard.

Hors du SDK :

- **Firmware :** il est fourni sans ses sources. Ses versions 1.20 et 1.22 ont été désassemblées et lues pour la quatrième passe : démarrage des applications, tâches, horloges, écran, touches, son, fichiers, mémoire et fréquences. La 1.22 a été décompilée en entier pour la douzième, et la 1.20-pof comparée à la 1.20. Huit autres versions n'ont été lues que pour la mémoire, le lancement des applications, les registres des instructions MXU, l'image de l'écran et les polices. Du programme de démarrage, seuls les réglages des horloges et de la mémoire vive ont été lus. Des émulateurs du constructeur, celui de GBA l'a été pour le démarrage, le son et le vidage de cache, et celui de Neo Geo pour la lecture des gros jeux.
- **Émulateurs :** dix cœurs ont tourné, avec un à quatre jeux par console. Il n'y a eu aucun vrai jeu pour la PlayStation, le 32X, la Neo Geo et l'arcade, seulement des programmes écrits pour l'essai. De FB Alpha, seule la partie Neo Geo a été compilée. De MAME 2000, tous les jeux l'ont été, mais seule la carte de Pac-Man a tourné. L'essai des compilateurs et des profils n'a porté que sur ces cœurs.
- **SDK officiel (S2DSDK) :** examiné pour ce qu'il peut apporter au nôtre, pas pour ses performances. DingKit, un autre kit cité sur les forums, est resté introuvable.

## Annexe D. Sources

**Processeur**

- [Manuel de programmation du JZ4740](https://github.com/Ingenic-community/datasheets/blob/main/JZ/4740/JZ4740_pm.pdf) : durée des instructions (section 2.3), mise en veille de la mémoire vive (3.6.7), DMA (4), horloges (5), RTC (6), compteurs (8), écran (11).
- [Fiche technique du JZ4740](https://github.com/Ingenic-community/datasheets/blob/main/JZ/4740/JZ4740_ds_20110720.pdf) : fréquence prévue de 360 MHz.
- [Manuel du cœur XBurst-1](https://github.com/Ingenic-community/datasheets/blob/main/Core/XBurst1_Core_PM.pdf), sections 6.4 et 6.6.2 : instruction `pref` ; sections 5.2 et 6.2 : modes du cache.
- Instructions MXU : [*SIMD/DSP Instruction Set*](dingoo_sdk/doc/jz4740/mxu_jz47xx.pdf), d'Ingenic, révision 1.0 (avril 2006), complétée en octobre 2007, dit ce que fait chacune et lesquelles existent sur le JZ4740. Leur durée vient de la section 2.3 du manuel de programmation du JZ4740. Leur liste venait d'abord de l'en-tête du constructeur, déjà dans ce SDK (`include/dingoo/jz_mxu.h`), et leurs résultats avaient été vérifiés avec QEMU 8.2.2, dont [`mxu_translate.c`](https://gitlab.com/qemu-project/qemu/-/blob/v8.2.2/target/mips/tcg/mxu_translate.c) cite un manuel plus récent : *XBurst Instruction Set Architecture, MIPS eXtension/enhanced Unit Programming Manual*, 2 juin 2017. Aucun code n'en a été repris.
- [Note sur la mesure des performances](https://github.com/Ingenic-community/datasheets/blob/main/JZ/4750/internal/Pmon.pdf) : compteur de cycles du JZ4750 et réglage de `pref 30`.
- [Programmes d'exemple de la carte Pavo](https://github.com/Ingenic-community/datasheets/tree/main/JZ/4740/RD4740_Pavo) : µC/OS-II et Linux du constructeur.
- [Caractéristiques du JZ4740 dans le noyau Linux 3.2](https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/plain/arch/mips/include/asm/mach-jz4740/cpu-feature-overrides.h?h=v3.2) : MIPS32 R1, instruction `pref`, absence du compteur de cycles habituel.
- [Gestion des pages dans le noyau OpenDingux](https://github.com/uli/opendingux-kernel/blob/jz-2.6.34/arch/mips/mm/page.c) : sur l'A320, `pref 30` (`Pref_PrepareForStore`) et `pref 4` (`Pref_LoadStreamed`) y servent déjà à effacer et à copier les pages.
- [Discussion NetBSD de 2002](https://mail-index.netbsd.org/port-mips/2002/10/01/0005.html) : `pref 30` n'a pas le même sens sur tous les processeurs MIPS.

**Console**

- [README du noyau OpenDingux pour l'A320](https://github.com/uli/opendingux-kernel/blob/jz-2.6.34/README-A320) : fréquence de 336 MHz au démarrage.
- [Pilote de la carte SD du noyau OpenDingux](https://github.com/mthuurne/opendingux-kernel/blob/jz-3.0/drivers/mmc/host/jz4740_mmc.c) : 24 MHz au plus sur l'A320.
- [Discussion sur l'overclocking](https://pyra-handheld.com/boards/threads/new-improved-overclocker-application.49581) : rapport entre fréquence du processeur et fréquence de la mémoire.
- [Copie du SDK officiel S2DSDK](https://github.com/minexew/soft3d-re/tree/8f2783b4d51e8ad4bc975d6c6b5ea7b05446859b/Other/S2DSDK) : lancement d'une application, fichiers rangés dans le `.app` et fonctions de dessin.
- [Firmwares de l'A320](https://dl.openhandhelds.org/cgi-bin/dingoo.cgi?0,0,0,0,42), dans l'archive d'OpenHandhelds : les dix versions lues lors des huitième et neuvième passes, puis, lors de la douzième, les émulateurs du constructeur, la 1.20-pof et le programme de démarrage, qui sont dans l'[outil de réparation](https://dl.openhandhelds.org/cgi-bin/dingoo.cgi?0,0,0,0,42,110). Seuls des faits en ont été tirés, aucun code.
- [Chaîne de compilation d'OpenDingux](https://github.com/mthuurne/opendingux-buildroot), commit `bfdb08d`.
- Dépôt d'origine du SDK, [issue 64](https://github.com/flatmush/dingoo-sdk/issues/64) (scintillement de SDL) et [issue 60](https://github.com/flatmush/dingoo-sdk/issues/60) (trigonométrie).

**Code et outils**

- [Toolchain GCC 4.1.2](https://storage.googleapis.com/google-code-archive-downloads/v2/code.google.com/dingoo-sdk/mipsel-4.1.2-nopic.tar.bz2), SHA-1 `c07fe5efcd7d3558ae4696148e4fed835b593f77`.
- [compiler-rt, version 3.9](https://github.com/llvm-mirror/compiler-rt/tree/release_39/lib/builtins) : routines flottantes.
- [libfixmath](https://github.com/PetteriAimonen/libfixmath) : `fix16_asin()`, `fix16_acos()`, `fix16_atan()` et `fix16_atan2()`.
- *Hacker's Delight*, de Henry S. Warren : division de `fix16_div()`.
- Format IMA ADPCM : recommandation de l'Interactive Multimedia Association (1992). Le décodeur a été contrôlé avec celui de SoX 14.4.2.
- [Code source de la bibliothèque 3D `fgl`](https://storage.googleapis.com/google-code-archive-source/v2/code.google.com/fgl/source-archive.zip), révision 17, dans l'archive de Google Code (projet `code.google.com/p/fgl`).
- Versions officielles comparées lors de la cinquième passe, prises dans les archives d'Ubuntu avec les correctifs de Debian et d'Ubuntu : SDL 1.2.15, SDL_image 1.2.12, SDL_mixer 1.2.12, SDL_ttf 2.0.11, zlib 1.3.1, libpng 1.2.44 à 1.2.54, FreeType 2.4.12, libmikmod 3.3.11.1, Tremor (libvorbisidec 1.2.1) et libopenmpt 0.8.10.
- Versions officielles comparées lors de la dixième passe : libmikmod 3.3.17, libpng 1.6.59, [zlib 1.4](https://github.com/madler/zlib), FreeType 2.15.0, libmad 0.16.5, Tremor (2018), SDL 1.2.15, SDL_image 1.2.12, SDL_mixer 1.2.12 et SDL_ttf 2.0.11.
- [Ghidra 11.4.2](https://github.com/NationalSecurityAgency/ghidra), le décompilateur qui a servi à lire les firmwares lors de la douzième passe.
- clang 18.1.3 (analyse du code et valeurs jamais écrites, avec MemorySanitizer), GCC 13.3 (AddressSanitizer) et [lizard 1.26.3](https://github.com/terryyin/lizard) (complexité du code), pour les treizième et quatorzième passes.
- [libopenmpt 0.8.10](https://lib.openmpt.org/libopenmpt/), la bibliothèque d'OpenMPT, pour comparer les effets de MikMod lors de la quatorzième passe. Aucun code n'en a été repris.
- GCC 16.2, compilé depuis ses sources officielles pour la mesure de la [partie 5](#5-ce-qui-ne-sert-à-rien).
- SDL 2.32.10 et SDL 3.4.2, prises dans les archives d'Ubuntu, pour les mesures de la quinzième passe, et QEMU 8.2.2 pour l'écran d'erreur.
- [SDL_draw 1.2.13](https://sourceforge.net/projects/sdl-draw/files/SDL_draw/1.2.13/), pour les mesures de la seizième passe. Aucun code n'en a été repris.

**Émulateurs essayés**

Ces cœurs et ces jeux ont servi aux mesures depuis la septième passe. Aucun n'a été repris dans le SDK.

- [QuickNES](https://github.com/libretro/quicknes_core), [gnuboy](https://github.com/rofl0r/gnuboy), [SMS Plus GX](https://github.com/libretro/smsplus-gx), [RACE](https://github.com/libretro/race), [gpSP](https://github.com/libretro/gpsp), [PicoDrive](https://github.com/notaz/picodrive), [Snes9x 2002](https://github.com/libretro/snes9x2002), [FB Alpha 2012, partie Neo Geo](https://github.com/libretro/fbalpha2012_neogeo) et [MAME 2000](https://github.com/libretro/mame2000-libretro), dans leur dernière version au 28 décembre 2026.
- [PCSX4ALL](https://github.com/jbd1986/pcsx4all), commit `41fd9b9`, pour la PlayStation. Les deux programmes lancés avec lui ont été écrits pour l'occasion.
- Jeux amateurs du projet Retrobrews, pour [NES](https://github.com/retrobrews/nes-games), [Game Boy](https://github.com/retrobrews/gbc-games), [GBA](https://github.com/retrobrews/gba-games), [Master System](https://github.com/retrobrews/sms-games) et [Mega Drive](https://github.com/retrobrews/md-games).
- [Q*bert](https://github.com/underscore42/ngpc-qbert) et [Last Resort](https://github.com/underscore42/ngpc-last-resort) pour Neo Geo Pocket Color, et [programmes d'essai de Peter Lemon](https://github.com/PeterLemon/snes) pour SNES.
- [ngdevkit](https://github.com/dciabrin/ngdevkit) : programme de démarrage libre de la Neo Geo, à la place de celui de SNK.
