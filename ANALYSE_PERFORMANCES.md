# Analyse des performances du SDK Dingoo A320

*Analyse et corrections du 24 au 28 décembre 2026.*

Ce document rassemble tout ce que l'analyse du SDK a révélé, des points majeurs aux simples détails : ses lenteurs, ses bugs et ce que la documentation du processeur nous apprend. Presque toutes les corrections proposées sont maintenant dans le SDK : les exceptions sont en [6.5](#65-limites-connues). Il reste à les essayer sur une console (voir la [partie 10](#10-ce-qui-reste-à-valider-sur-console)).

- **Avant** désigne le SDK d'origine : branche `master`, commit `74c3184`. Les numéros de ligne s'y rapportent.
- **Après** désigne toujours le SDK actuel : branche `v2`.
- Les chemins de fichiers partent de `dingoo_sdk/`.
- L'analyse s'est faite en six passes. Dans les parties propres aux cinq dernières, **Avant** désigne le SDK au début de la passe, numéros de ligne compris :

| Passe | Parties | « Avant » y désigne |
|---|---|---|
| Deuxième : chercher partout les défauts déjà rencontrés | [3.11](#311-accélérer-la-3d), [3.12](#312-accélérer-la-musique-et-les-effets-sonores), [3.13](#313-accélérer-les-images-et-les-textes) et [6.3](#63-trouvés-lors-de-la-deuxième-passe) | branche `v2`, commit `7760719` |
| Troisième : gagner le plus de vitesse possible | [3.14](#314-reprendre-tout-le-code-pour-la-vitesse) et [6.4](#64-trouvés-lors-de-la-troisième-passe) | branche `v2`, commit `0f2ece1` |
| Quatrième : donner aux émulateurs toute la puissance de la console, d'après le firmware officiel | [3.17](#317-servir-les-émulateurs) et [6.6](#66-trouvés-en-lisant-le-firmware-officiel) | branche `v2`, commit `9f7f8d7` |
| Cinquième : essayer ce qui ne l'avait jamais été, et ne garder que les gains prouvés par une mesure | [3.18](#318-chasser-les-derniers-gains) et [6.7](#67-trouvés-lors-de-la-cinquième-passe) | branche `v2`, commit `4302109` |
| Sixième : chercher ce que l'assembleur peut encore apporter | [3.19](#319-employer-les-instructions-simd) | branche `v2`, commit `eb20b80` |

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

Ce qui freinait les applications n'était ni le compilateur ni ses options, mais le SDK lui-même : il copiait la mémoire octet par octet et dessinait pixel par pixel. Avec les corrections, une image de jeu type se dessine presque six fois plus vite, et les applications prennent presque deux fois moins de mémoire vive.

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
| `AstroLander`, une image | 5,2 ms | 2,1 ms | ×2,5 |
| Les 12 exemples qui animent une image | 2,9 à 23,7 ms | 1,1 à 9,7 ms | ×1,8 à ×3,1 |
| Modèle 3D animé, du lancement à la première image | 279 ms | 15,7 ms | ×17,7 |
| Cœur d'émulateur SNES, niveau en mode 7 | 33 images/s | 39 images/s | ×1,17 |
| Le même, avec les réglages conseillés en [3.17](#317-servir-les-émulateurs) | 33 images/s | 45 images/s | ×1,37 |

L'[annexe A.9](#a9-les-mêmes-programmes-avec-les-deux-sdk) donne le détail.

La quatrième passe vise les émulateurs (SNES, Mega Drive, PlayStation). Le firmware officiel a été lu, ce qui a révélé une vingtaine de défauts invisibles au simulateur, et montré ce que la console permet : le SDK y gagne le réglage de la fréquence, le vidage de cache par zone, une horloge fine qui marche vraiment, et de quoi placer la mémoire émulée aux adresses voulues (voir [3.17](#317-servir-les-émulateurs)).

La cinquième passe a essayé ce qui ne l'avait jamais été : les fonctions qu'aucun test n'appelait, des fichiers abîmés au hasard, et les bibliothèques face à leurs dernières versions officielles. Elle a corrigé une centaine de défauts. Côté vitesse, elle n'a gardé que ce qu'une mesure prouvait : `malloc()` ne ralentit plus avec le nombre de blocs, un texte de SDL qui change à chaque image prend un tiers de temps en moins, et une image transparente de 16 bits se dessine au moins quatre fois plus vite (voir [3.18](#318-chasser-les-derniers-gains)). Elle a aussi trouvé le meilleur réglage du compilateur pour un émulateur : `-G256` (voir [3.17](#317-servir-les-émulateurs)).

La sixième passe a cherché ce que l'assembleur pouvait encore apporter. En code ordinaire, presque rien : les boucles qui comptent y étaient déjà passées. Mais ce processeur a aussi des instructions qui traitent deux ou quatre valeurs à la fois (SIMD), que GCC ne sait pas employer. Le SDK s'en sert maintenant pour les images, la vidéo, la transparence et les sons. Une image de 256 couleurs, comme en produisent beaucoup d'émulateurs, s'agrandit ainsi 2,7 fois plus vite, et huit sons stéréo se mélangent 1,63 à 1,83 fois plus vite (voir [3.19](#319-employer-les-instructions-simd)).

**Principale réserve : rien n'a encore tourné sur une vraie console.** Toutes les durées viennent d'un simulateur. Un essai de vitesse et un contrôle des instructions SIMD sont prêts pour les vérifier : il suffit de lancer trois programmes sur la console (voir la [partie 10](#10-ce-qui-reste-à-valider-sur-console)).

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
| 3.9 | Retirer des applications ce qui ne leur sert pas | −46 % de mémoire vive sur l'ensemble des exemples, plus 150 Ko pour certains |
| 3.10 | Ajouter miroir, zoom, transparence et disques à SML, et ranger des fichiers dans le `.app` | nouvelles fonctions |
| 3.11 | Accélérer la 3D | ×2,1 à ×3,8, et 9 Mo de moins pour un modèle animé |
| 3.12 | Accélérer la musique et les effets sonores | musique MOD de 16 voies : 6 % du processeur au lieu de 96 % |
| 3.13 | Accélérer les images et les textes | PNG −41 à −43 %, agrandissement ×4,0 à ×4,9, textes ×1,5 à ×123 |
| 3.14 | Reprendre tout le code pour la vitesse | nouveaux gains partout : 3D −10 à −55 %, OGG −50 %, MP3 −40 %, décors −41 % |
| 3.15 | Affiner l'horloge et les attentes | erreur de 0,03 ms au lieu de 10 ms |
| 3.16 | Garder les sons compressés | quatre fois moins de mémoire vive et de place sur la carte |
| 3.17 | Servir les émulateurs | cache vidé par zone 20 fois plus vite, image de 256 points agrandie 2 à 7 fois plus vite, `memset()` −35 à −54 % sur leurs blocs |
| 3.18 | Chasser les derniers gains | `malloc()` et `free()` 80 fois plus vite avec 1 000 blocs, textes de SDL −22 à −47 %, images transparentes de 16 bits ×4 à ×8, musique WAV −27 à −72 % |
| 3.19 | Employer les instructions SIMD du processeur | images à palette ×1,24 à ×4,9, images lissées ×1,90 à ×2,4, vidéo YV12 ×2,1, sons ×1,13 à ×1,83 |

L'analyse a aussi révélé plus de 300 bugs, presque tous corrigés (voir la [partie 6](#6-bugs)). Les plus gênants :

- **calculs :** `fix16_atan()`, `fix16_asin()`, `fix16_acos()` et `fix16_atan2()` donnaient des résultats faux ;
- **son :** un WAV stéréo s'arrêtait à la moitié et pouvait bloquer le mixeur pour de bon ;
- **SDL :** l'écran scintillait, une partie du dessin pouvait se perdre, et les jeux qui appellent `SDL_Init(SDL_INIT_EVERYTHING)` ne démarraient pas ;
- **3D :** plusieurs dessins courants faisaient planter l'application ou figeaient la console, et les lignes ne se dessinaient jamais ;
- **dessin :** `display_flip()`, `gfx_rect_draw()`, `gfx_line_draw()` et `gfx_tri_draw()` écrivaient parfois hors du framebuffer ;
- **fichiers :** `open()` effaçait un fichier existant ouvert en écriture seule, et `rename()` refusait d'en remplacer un, ce que font beaucoup de sauvegardes ;
- **images :** les points opaques des images de 16 bits transparentes laissaient voir le fond, et la plupart des icônes de Windows étaient refusées ou brouillées ;
- **fichiers abîmés :** une police, une musique ou une image endommagée pouvait planter l'application ou figer la console ;
- **clavier à l'écran :** l'ouvrir changeait des variables du jeu, comme `font` ou `width` ;
- **pthread :** chaque thread écrasait la mémoire de l'application, puis démarrait avec une pile décalée de 4 octets ;
- **horloge :** `time()` avançait cent fois trop vite, et l'horloge fine cherchait un compteur que la console n'a pas ;
- **mémoire :** `memalign()` pouvait renvoyer un pointeur invalide et, à la fermeture de chaque application, le SDK libérait 256 pointeurs jamais initialisés ;
- **vitesse du processeur :** `cpu_clock_set()` demandait l'arrêt du rafraîchissement de la mémoire vive et pouvait pousser la carte SD au-delà de sa limite (effets réels inconnus).

### Ce qui change pour les applications

Les bibliothèques du SDK sont statiques : il faut recompiler une application pour qu'elle profite des corrections. Le plus souvent, il n'y a rien d'autre à faire. Voici les exceptions.

**Toutes les applications**

| Sujet | Ce qui change | À faire |
|---|---|---|
| Compilation | Plusieurs en-têtes ont changé, et les Makefiles ne recompilent pas toujours ce qui en dépend. | Repartir de zéro : `make clean` avant `make`, pour le SDK comme pour l'application. |
| Makefile de l'application | L'éditeur de liens sait retirer les fonctions inutilisées. | Ajouter `--gc-sections` à `LD_OPTS`, comme dans les exemples. Sans cette option, tout fonctionne, mais l'application reste plus grosse, parfois même de 16 à 28 Ko de plus qu'avec le SDK d'origine (voir [A.9](#a9-les-mêmes-programmes-avec-les-deux-sdk)). |
| Écriture de fichiers | Les petites écritures attendent dans un buffer de 512 octets, puis dans la mémoire du firmware jusqu'à `fclose()`. Si l'application plante, les dernières sont perdues. Une carte pleine n'est parfois signalée qu'à la fin. | Pour un journal, appeler `fsync(fileno(fichier))` après chaque ligne, ou écrire dans `stderr` après `freopen()` (voir [3.17](#317-servir-les-émulateurs)). Vérifier la valeur renvoyée par `fclose()` ou `close()`. |
| `fflush()` | Elle donne les octets au firmware, mais ne lui fait plus écrire tous ses disques à chaque appel. | Appeler `fsync()` quand les données doivent être sur la carte tout de suite. |
| `fopen()` avec `"w+"` | Le fichier est vraiment vidé. Avant, la fin de l'ancien contenu restait. | Rien. |
| `rename()` | Elle remplace le fichier qui porte déjà le nouveau nom. Avant, elle échouait. | Rien. Il n'est plus nécessaire d'effacer l'ancien fichier d'abord. |
| Chemins de plus de 260 caractères | Les fonctions de fichiers les refusent. Avant, le firmware les coupait en silence et pouvait effacer un autre fichier. | Rien. |
| `errno` | Il dit pourquoi une fonction de fichiers a échoué. | Rien. |
| `malloc()` | Les blocs de 252 octets ou moins viennent de pages que le SDK découpe, à partir du 33e (voir [3.18](#318-chasser-les-derniers-gains)). Après chacun, 4 octets seulement ne servent à rien, au lieu de 16. | Si une application plante depuis cette version, chercher une écriture au-delà de la fin d'un petit bloc. |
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
| `gfx_init()` | Elle refuse un écran dont les pixels n'ont pas la taille attendue. `gfx_render_target->width` contient l'écart entre deux lignes, qui peut dépasser la largeur visible. | Vérifier la valeur renvoyée. |
| `gfx_tex_save_tga()` et `sprite_save()` | Elles renvoient `false` si la carte est pleine. | Prévenir le joueur. |
| `control_lock()` | La durée se donne dans l'unité de `timer_resolution`, un cent-millième de seconde. | Rien si l'application utilise cette constante. |
| `display_flip()` d'une image de 256 points de large, avec `DISPLAY_STRETCH` et `DISPLAY_FILTER_LINEAR` | De 120 à 240 lignes, le filtre n'est plus le même : chaque point mélange deux voisins de sa ligne par quarts, et une ligne ajoutée est la moyenne de ses deux voisines (voir [3.17](#317-servir-les-émulateurs)). Les couleurs changent donc un peu. Depuis la sixième passe, cela vaut pour tous les formats, et plus seulement pour RGB565. Sans filtre, l'image est la même qu'avant. | Rien. |
| `fix16_div()`, `fix16_asin()`, `fix16_atan()` et `fix16_tan()` | Le résultat peut changer d'une unité (1/65 536). | Rien. |
| `fract32_create(n, d)` | Elle donne vraiment n / d. Avant, elle donnait n / (d − 1). | Revoir les réglages choisis à l'essai. Dans `AstroLander`, par exemple, la friction agit enfin. |

**SDL et ses extensions**

| Fonction | Ce qui change | À faire |
|---|---|---|
| `SDL_Flip()` sans `SDL_DOUBLEBUF` | L'image est recopiée, ce qui supprime le scintillement mais prend 1,1 ms. | Demander `SDL_DOUBLEBUF` pour garder l'échange immédiat, et redessiner alors tout l'écran à chaque image. |
| `SDL_ShowCursor()` | La flèche de la souris est cachée au démarrage. | L'afficher si besoin avec `SDL_ShowCursor(SDL_ENABLE)`. |
| `SDL_Delay()` | Elle attend vraiment la durée demandée. Avant, elle pouvait rendre la main jusqu'à 10 ms trop tôt. | Revoir les attentes réglées à l'essai : avec les mêmes durées, un jeu peut tourner un peu moins vite. |
| `SDL_SetTimer()` et `SDL_AddTimer()` | Leurs fonctions sont enfin appelées, mais seulement par `SDL_Delay()` et par la lecture des événements. | Passer par l'une ou l'autre à chaque image. |
| Fonction audio donnée à SDL | Elle dispose de 64 Ko de pile au lieu de 128. Le décodage OGG en utilise 23. | Ne pas y déclarer de très grands tableaux locaux. |
| `SDL_OpenAudio()` | Elle renvoie une erreur si la sortie audio ne s'ouvre pas. Elle agrandit les buffers de moins de 5 ms. Elle prend la plus proche des neuf fréquences de la console. | Vérifier la valeur renvoyée. Lire la fréquence obtenue si l'application n'en demande pas une des neuf (voir [3.17](#317-servir-les-émulateurs)). |
| `SDL_LockAudio()` | Elle écarte toujours la fonction audio, mais plus une autre tâche de l'application. | Utiliser un sémaphore entre deux tâches. |
| Images PNG transparentes, `IMG_Load()` | Le bleu devient le premier octet de chaque pixel, ordre que SDL dessine 3 à 6 fois plus vite. | Rien si l'application passe par SDL. Si elle lit elle-même les pixels, suivre les masques de `format`. |
| Images de 32 bits transparentes, dessinées sans conversion | Leurs points opaques sont recopiés tels quels, et non plus mélangés : leur couleur peut changer d'un niveau. | Rien. |
| Images de 16 bits transparentes (ARGB 4444, ARGB 1555 et leurs variantes) | Leurs points opaques le sont vraiment. Avant, 6 % du fond se voyait à travers en 4444, et la moitié en 1555. | Rien. |
| `IMG_Load()`, `SDL_LoadWAV()` et `Mix_LoadWAV()` | Elles refusent un PNG coupé et certains sons ADPCM abîmés. Avant, elles les complétaient avec un reste de mémoire, ou plantaient. | Vérifier la valeur renvoyée. |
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
| Musiques MOD, S3M, XM et IT avec SDL_mixer | Le son change très légèrement (voir [3.12](#312-accélérer-la-musique-et-les-effets-sonores)). | Rien. |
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
- pour les émulateurs : le vidage de cache par zone, la pile privée, les touches lues sur les broches, la mémoire placée à une adresse choisie, l'agrandisseur de 256 à 320 points et le reste de [3.17](#317-servir-les-émulateurs) ;
- les instructions SIMD, pour écrire ses propres boucles : `dingoo/mxu.h` (voir [3.19](#319-employer-les-instructions-simd)).

## 2. Méthode et fiabilité

### 2.1 Mesures

- Le code du SDK a été compilé avec la toolchain officielle (GCC 4.1.2) et les options de ses Makefiles.
- Il a ensuite tourné dans `mipsim`, un simulateur écrit pour cette analyse et conservé dans le dossier [`bench/`](bench/README.md). Celui-ci compte les cycles d'après le manuel du JZ4740 : durée des instructions, caches, prédiction de branchement.
- Chaque test est lancé deux fois : avec le SDK d'origine, puis avec le SDK corrigé.
- Les 120 programmes de test que QEMU peut lancer y donnent les mêmes résultats (pixels, sons, textes). Cela valide les calculs, pas les durées.
- Quatre-vingt-une petites applications vérifient les corrections faites depuis la deuxième passe et mesurent leurs gains. Elles sont compilées comme de vraies applications, puis lancées par un petit programme qui joue le rôle du firmware. La plupart échouaient avant : résultat faux, plantage, blocage ou refus de compiler.
- Les durées en millisecondes supposent un processeur à 336 MHz, sa fréquence au démarrage.
- L'application de test écrite par les auteurs du SDK réussit tous ses essais.
- Les 21 exemples du SDK, dont un nouveau, vont jusqu'au bout avec le même petit firmware. Voici comment les 20 exemples d'origine se comparent à ce qu'ils donnaient avec le SDK d'origine :

| Exemples | Images, sons et fichiers |
|---|---|
| Sept exemples | identiques |
| `SDLPong`, `smlgui_keyboard` et `testthread` | même son et même dernière image, mais les autres ne tombent pas toujours au même moment, car l'horloge est plus fine |
| Les quatre exemples 3D | quelques pixels différents, car le tracé et les sinus sont plus justes |
| `AstroLander` | friction différente : elle n'agissait pas |
| `MineSweeper` | mines placées ailleurs, car `rand()` a changé |
| `sml_audio_demo` | courbe un peu plus juste, son identique |
| `modplay_demo` | courbe un peu plus juste, effets de la musique corrigés |
| `sml_mixer_demo` | courbe un peu plus juste, son stéréo complet |
| `sml_overclock` | pas de comparaison possible : la version d'origine s'arrête dans le simulateur, qui n'imite pas les horloges |

Les exemples d'origine ont aussi été compilés sans aucun changement avec les deux SDK, ainsi qu'un cœur d'émulateur et un programme de vitesse écrit pour la console. L'[annexe A.9](#a9-les-mêmes-programmes-avec-les-deux-sdk) compare leurs durées et leur mémoire.

Les fonctions réécrites ont été comparées au résultat exact, ou à une version simple et lente écrite pour l'occasion. Il n'y a aucun écart, sauf les arrondis chiffrés en [3.3](#33-accélérer-les-nombres-flottants), [3.5](#35-activer-madd-dans-libmad), [3.7](#37-réécrire-fix16_sqrt-et-fix16_sin), [3.8](#38-accélérer-sdl), [3.12](#312-accélérer-la-musique-et-les-effets-sonores), [3.14](#314-reprendre-tout-le-code-pour-la-vitesse) et [6.5](#65-limites-connues) :

| Domaine | Essais |
|---|---|
| Mémoire et textes | environ 1 500 essais au hasard pour chacune des vingt fonctions, puis 78 592 sur les petites tailles et tous les alignements |
| `malloc()` | 40 000 appels au hasard, et deux tâches qui prennent et rendent des blocs en même temps |
| Dessin | 1 800 dessins au hasard, puis 86 229 autour des bords exacts d'une petite image, et 34 560 pour les nouvelles fonctions |
| Affichage | 528 images : tous les formats, plusieurs tailles, tous les retournements et filtres. Puis sept tailles d'images d'émulateurs dans onze formats |
| SDL | 14 sortes de copies d'images, toutes les conversions entre 16 formats, 271 913 points de grandes images, 1 200 images copiées sur elles-mêmes, 5 formats vidéo, 200 dessins avec et sans RLE, 3 584 mélanges et 4 608 conversions de sons |
| Son | 6 180 mixages et 12 sortes de sons joués |
| ADPCM | les 256 octets possibles pour chacun des 89 pas du décodeur (113 920 essais), 600 blocs lus en morceaux au hasard, deux vrais fichiers |
| Horloge | 300 000 lectures pendant que le compteur tourne, 4 776 où il avance juste après une instruction précise, 120 silences de 1 à 3 600 s et 280 attentes de 0 à 3 s |
| Virgule fixe | plus de 200 millions de divisions, toutes les racines carrées possibles et 411 775 angles sur un tour |
| Nombres flottants | 60 528 calculs, comparés à la norme IEEE 754, jusqu'à 70 millions de valeurs pour chaque fonction `float` de libm et 13 millions pour chaque fonction `double` |
| MP3 et OGG | 9 sortes de trames MP3, 6 sortes de flux OGG et toutes les tailles de transformée |
| `sprintf()` | 18 734 textes, comparés à ceux de Linux |
| Fichiers et images | 12 000 opérations sur fichiers, 8 sortes d'images TGA et 236 fichiers rangés dans un `.app` |
| Dates | chaque jour de 1902 à 2037 |
| 3D | 100 dessins au hasard de chaque sorte, dans l'image et bien au-delà, et 4 000 découpes aux bords de l'image |
| Musique | 73 essais d'effets de MOD, S3M et XM, suivis tick par tick |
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

### 2.2 Niveaux de preuve

| Mention | Signification |
|---|---|
| Mesuré | Nombre de cycles ou d'appels relevé dans le simulateur |
| Exécuté | Comportement constaté en faisant tourner le code du SDK |
| Lu | Constat tiré de la lecture du code ou de la documentation, sans exécution |
| Déduit | Conclusion logique qui reste à confirmer |

### 2.3 Limites

- **Mémoire vive.** Sa vitesse réelle est la plus grande inconnue. Le simulateur suppose 40 cycles pour charger une ligne de cache et 36 pour la réécrire. Selon l'hypothèse retenue, le gain sur l'image type va de ×3,9 à ×8,3, ou de ×5,6 à ×11,2 avec `DISPLAY_DIRECT`. L'essai de vitesse de la [partie 10](#10-ce-qui-reste-à-valider-sur-console) mesurera la vraie valeur.
- **Instructions `pref 30` et `pref 4`.** Elles sont documentées pour ce processeur, mais leur effet n'a pas été mesuré sur console. Sans `pref 4`, l'image type prendrait 4,2 ms au lieu de 3,6, ou 2,9 au lieu de 2,5 avec `DISPLAY_DIRECT`. Sans les deux, elle prendrait 5,2 et 3,4 ms.
- **Instructions SIMD.** Le manuel du JZ4740 donne la durée de la plupart, mais pas de `Q8MUL` ni de `Q8MAC`, que le SDK emploie : le simulateur les compte comme les autres multiplications. Rien n'a été mesuré sur console.
- **Image type.** Elle est artificielle. Le gain porte sur le dessin, pas sur la logique du jeu.
- **Audio.** Les décodeurs ont été mesurés sur deux secondes de son stéréo à 44,1 kHz.
- **Petit firmware du banc.** Depuis la quatrième passe, il suit le vrai sur ce qui compte pour les durées : il vide le cache de données à chaque image et à chaque morceau de son, et son `malloc()` parcourt la liste des blocs à chaque appel (voir [6.6](#66-trouvés-en-lisant-le-firmware-officiel)). Les colonnes « Après » des applications ont été mesurées de nouveau avec lui. Les colonnes « Avant » des parties 3.11 à 3.14 datent de l'ancien, plus indulgent : les gains de ces lignes sont donc un peu sous-estimés, surtout pour la musique et les textes.
- **Gemei A330.** Cette console, équipée d'un autre processeur (CC1800, de type ARM), partage une partie du code. Les neuf bibliothèques prévues pour elle se compilent (356 fichiers), et les fonctions mémoire ont été essayées en version ARM, sans erreur. L'assembleur de la troisième passe ne sert qu'au Dingoo : la Gemei garde une version en C de chaque fonction. Aucune durée n'a été mesurée pour son processeur.

## 3. Améliorations prioritaires

### 3.1 Copier et remplir la mémoire par mots

**Avant.** Au lancement de chaque application, `dl_patch()` détourne vers les fonctions du SDK les appels de l'application à `memcpy` et `memset` (`src/libc/entry_point.c:141`). Celles du firmware copiaient déjà par mots, avec `pref` (lu dans le firmware). Or celles du SDK traitaient un octet à la fois (`src/libc/string.c:261` et `:337`), ce qui coûte 4 à 6 cycles par octet. `memmove`, `memcmp` et `strlen` avaient le même défaut. SDL était touchée elle aussi, car `SDL_memcpy` n'est qu'un autre nom de `memcpy`.

**Correction.** `memcpy` et `memset` alignent la destination, puis traitent huit mots par tour de boucle. Si la source n'est pas alignée, les instructions `lwl` et `lwr` s'en chargent. `memmove`, `memcmp` et `strlen` travaillent aussi par mots. Depuis la troisième passe, ces fonctions et celles des textes (`strcpy`, `strcmp`, `strchr`…) sont écrites en assembleur, dans `src/libc/mips32_string.S`. `string.c` garde leur version en C pour les autres processeurs.

À partir de 512 octets, deux instructions évitent en plus d'attendre la mémoire vive :

- `pref 30` réserve chaque ligne de cache avant de l'écrire : le processeur ne lit plus en mémoire des données qu'il va écraser ;
- `pref 4`, dans `memcpy`, charge la suite de la source pendant que la copie continue.

**Gain mesuré**, en cycles :

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| `memcpy`, une image (153 600 octets) | 1 305 842 | 356 717 | ×3,7 |
| `memcpy`, 4 096 octets en cache | 24 694 | 2 868 | ×8,6 |
| `memset`, une image | 806 643 | 160 801 | ×5,0 |
| `memset`, 4 096 octets en cache | 16 457 | 1 538 | ×10,7 |
| Copie SDL opaque, 320×240 | 1 314 995 | 362 282 | ×3,6 |
| Copie SDL opaque, 32×32 | 13 395 | 4 132 | ×3,2 |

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
| Fond 320×240 | `src/sml/graphics.c:785` | 3 236 068 | 357 703 | ×9,0 |
| Tuile 32×32 | `src/sml/graphics.c:785` | 38 969 | 3 981 | ×9,8 |
| Sprite 32×32, en forme de disque | `src/sml/sprite.c:258` | 45 032 | 4 398 | ×10,2 |
| Rectangle plein 100×50 | `src/sml/graphics.c:541` | 86 028 | 8 364 | ×10,3 |
| Contour de rectangle 100×50 | `src/sml/graphics.c:511` | 5 021 | 1 011 | ×5,0 |
| Triangle plein de 100×100 | `src/sml/graphics.c:771` | 21 290 | 12 255 | ×1,7 |
| Texte, 13 caractères 8×8 | `src/sml/graphics.c:894` | 33 751 | 9 086 | ×3,7 |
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

**Sortie en 16 bits.** `mad_synth_frame()` donne des valeurs de 32 bits, que l'application doit encore arrondir, borner et entrelacer. La nouvelle fonction `mad_synth_frame_s16()` écrit directement ce qu'attend la sortie audio : la synthèse d'une trame passe de 178 565 à 194 029 cycles, conversion comprise.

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
| Image de jeu | 3 516 290 | 1 114 057 | ×3,2 |
| Image de jeu avec `SDL_RLEACCEL`, fond décalé d'un pixel | 6 334 009 | 1 115 247 | ×5,7 |
| Sprite 32×32 transparent | 12 222 | 5 746 | ×2,1 |
| Sprite 32×32 translucide | 23 941 | 16 187 | ×1,5 |
| Sprite 32×32 transparent et translucide | 106 598 | 18 442 | ×5,8 |
| `SDL_MixAudio()`, 500 valeurs au volume maximal | 17 120 | 3 060 | ×5,6 |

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
La cinquième passe en a ajouté autant, surtout pour `malloc()` et les fichiers (voir [3.18](#318-chasser-les-derniers-gains)), et la sixième 7 à 10 Ko à chaque application qui affiche (voir [3.19](#319-employer-les-instructions-simd)). Le tableau suivant en tient compte.

**Gain mesuré** sur la mémoire occupée au chargement, en octets :

| Exemple | Avant | Après | Gain |
|---|---:|---:|---:|
| `sml_sprite_demo` | 85 596 | 66 592 | −22 % |
| `sml_audio_demo` | 192 020 | 67 136 | −65 % |
| `smlgui_keyboard` | 133 004 | 68 984 | −48 % |
| `sdl_hello_world` | 401 692 | 180 444 | −55 % |
| `SDLPong` | 1 210 088 | 785 796 | −35 % |
| `fgl_cube_demo` | 276 404 | 100 300 | −64 % |
| Ensemble des 20 exemples | 4 667 784 | 2 539 272 | −46 % |

Les 150 Ko du lancement s'ajoutaient à ces chiffres. Neuf exemples sur vingt les économisent : ceux qui utilisent `fgl` ou SDL, ceux qui n'affichent rien, et `zaxxon_hello_world`, qui écrit directement dans la mémoire de l'écran. Les autres en ont besoin pour dessiner, sauf avec `DISPLAY_DIRECT` (voir [3.6](#36-afficher-sans-recopier-limage)).

Les fichiers `.app` perdent 29 % au total. L'[annexe A.8](#a8-mémoire-occupée-par-les-exemples) donne le détail.

**Points de vigilance.**

- Une application qui a son propre Makefile doit ajouter `--gc-sections` à `LD_OPTS`.
- Cette option retire aussi les fonctions que seul le firmware appelle. Le script `src/dingoo/dingoo.xn` garde donc celles des fichiers `.sim` : `GetFileType()`, `GetDefaultPath()` et `GetModuleName()`.
- La fonction audio donnée à SDL planterait si elle utilisait plus de 64 Ko de pile. Le décodage OGG en prend 23. La taille se règle dans `src/SDL/src/audio/dingoo/dingoo_sound.h`.

### 3.10 Ajouter des fonctions du SDK officiel

**Avant.** Le SDK officiel de la console, S2DSDK, proposait des fonctions qui manquaient ici. Il ne contient aucune licence, seulement un copyright de China Chip : nous en avons donc repris les idées et le format des fichiers, mais pas le code.

**Dessin.** SML sait maintenant dessiner avec un miroir, une autre taille ou de la transparence. En cycles :

| Fonctions | Dessin mesuré | Image | Sprite en forme de disque |
|---|---|---:|---:|
| `gfx_tex_draw_flip()` et `sprite_draw_flip()` | Miroir, 32×32 | 4 746 | 4 934 |
| `gfx_tex_draw_scaled()` et `sprite_draw_scaled()` | Zoom, de 32×32 à 64×64 | 25 020 | 32 015 |
| `gfx_tex_draw_alpha()` et `sprite_draw_alpha()` | Transparence de 128 sur 255, 32×32 | 9 266 | 9 578 |
| Les mêmes | Autre transparence, 32×32 | 12 553 | 14 091 |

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
| Morceau de 4 voies | 88 065 980 | 7 644 993 | 26,2 % | 2,3 % | ×11,5 |
| Morceau de 8 voies | 165 891 270 | 10 839 589 | 49,4 % | 3,2 % | ×15,3 |
| Morceau de 16 voies | 321 378 029 | 19 050 076 | 95,6 % | 5,7 % | ×16,9 |
| `test.mod`, le morceau de `modplay_demo` | 40 735 130 | 5 442 187 | 12,1 % | 1,6 % | ×7,5 |

Le mélange de 4 voies avec panoramique est onze fois plus rapide : 131 302 cycles pour 1 024 échantillons, au lieu de 1 491 040. Et `modplay` charge `test.mod` deux fois plus vite : 2 763 579 cycles au lieu de 6 526 854.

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
| Dessin d'un PNG transparent 32×32, sans conversion | 157 866 | 36 623 | ×4,3 |
| Dix lignes de texte, premier affichage | 7 763 004 | 5 247 622 | ×1,5 |
| Dix lignes de texte avec `TTF_SetFontStyle()` | 22 345 995 | 182 082 | ×122,7 |
| Dix lignes de texte avec des caractères après 255 | 6 050 377 | 118 537 | ×51,0 |
| `SDL_SoftStretch()`, de 160×120 à 320×240 | 1 398 911 | 283 372 | ×4,9 |
| `SDL_SoftStretch()`, de 256×224 à 320×240 | 1 553 822 | 388 091 | ×4,0 |
| `SDL_SoftStretch()`, de 320×200 à 320×240 | 1 643 013 | 377 675 | ×4,4 |
| `SDL_LoadBMP()`, 320×240 en 16 couleurs | 6 950 339 | 686 533 | ×10,1 |
| `SDL_LoadBMP()`, 320×240 en 2 couleurs | 3 584 816 | 461 444 | ×7,8 |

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
| SML | Décor en tuiles de 16×16, fixe | 729 869 | 431 581 | −41 % |
| SML | Le même, qui défile | 752 893 | 656 860 | −13 % |
| SML | Dix triangles de 100 pixels | 250 249 | 204 026 | −18 % |
| SDL | Décor en tuiles de 16×16, fixe | 814 513 | 478 041 | −41 % |
| SDL | Le même, qui défile | 849 148 | 712 117 | −16 % |
| SDL | 30 images transparentes 16×16 en 32 bits | 495 198 | 185 606 | −63 % |
| SDL | `SDL_DisplayFormat()`, image 320×240 en 24 bits | 5 268 925 | 504 609 | −90 % |
| SDL | Vidéo YV12 en plein écran | 2 388 459 | 623 659 | −74 % |
| Images | `IMG_Load()`, PNG 320×240 en 24 bits | 12 442 701 | 7 568 626 | −39 % |
| Images | `IMG_Load()`, PNG 320×240 en 256 couleurs | 3 397 543 | 2 195 826 | −35 % |
| Images | TGA 320×240, avec SML | 4 025 347 | 1 657 872 | −59 % |
| Textes | SDL_ttf, 20 lettres déjà vues | 38 403 | 24 949 | −35 % |
| Son | MP3 à 128 kbit/s, par trame | 791 208 | 471 410 | −40 % |
| Son | OGG, par échantillon stéréo | 958 | 477 | −50 % |
| Son | `modplay`, 4 voies, une seconde à 44,1 kHz | 4 170 471 | 2 664 592 | −36 % |
| Son | MikMod, 16 voies, une seconde à 44,1 kHz | 30 662 026 | 19 050 076 | −38 % |
| Son | Mixeur de SML, 8 sons de 8 bits à 22 050 Hz | 1 132 918 | 470 494 | −58 % |
| Bibliothèque C | `sprintf()` avec `"%d"` | 908 | 332 | −63 % |
| Bibliothèque C | `fgets()`, 4 000 octets | 158 772 | 44 510 | −72 % |
| Bibliothèque C | `qsort()`, 1 000 entiers | 551 852 | 398 921 | −28 % |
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

Un émulateur de SNES, de Mega Drive ou de PlayStation demande à la console tout ce qu'elle a. Pour savoir ce qu'elle permet vraiment, le firmware officiel a été désassemblé et lu (versions 1.20 et 1.22), et trois cœurs d'émulateurs ont été confrontés au SDK : Snes9x 2002, qui tourne dans le simulateur, PicoDrive et PCSX4ALL, compilés avec ses en-têtes pour relever ce qui leur manque. Aucun de ces programmes n'est dans le SDK.

#### Ce que fait le firmware

| Sujet | Fait (lu dans le firmware 1.20, identique en 1.22) | Conséquence |
|---|---|---|
| Rythme du système | Les pas viennent de l'horloge temps réel, à 99,9 par seconde. Aucun compteur du processeur ne les produit. | L'horloge fine a dû être refaite (voir [3.15](#315-affiner-lhorloge-et-les-attentes)). |
| Charge de fond | L'application tourne dans la tâche principale du firmware. Aucune tâche plus prioritaire ne se réveille : il ne reste que l'interruption des pas. | 0,35 à 2 % du processeur (estimé). Rien à gagner en arrêtant des tâches. |
| Affichage | `_lcd_set_frame()` ne recopie rien : elle fait envoyer à l'écran l'unique image, toujours à la même adresse. Rien ne signale le début d'une image. | `DISPLAY_DIRECT` est le chemin le moins cher. On ne peut pas éviter tout déchirement de l'image. |
| Son | Deux buffers seulement. `waveout_write()` endort l'application quand ils sont pris. Neuf fréquences existent ; toute autre est jouée à 8 000 Hz, sans erreur. | Un appel par image suffit, et il cadence l'émulateur. |
| Touches | `_kbd_get_status()` donne un état que le firmware relit 20 ms après le premier appui, puis toutes les 20 ms. | Jusqu'à 20 ms de retard, évitables en lisant les broches. |
| Caches | Les deux fonctions du firmware parcourent tout le cache. Le firmware les appelle lui-même à chaque image envoyée et à chaque buffer de son. | Sans effet mesurable pour un émulateur, mais lourd pour un recompilateur, qui vide le cache après chaque bloc traduit. |
| Fréquence | La fonction du firmware accepte de 25 à 420 MHz, toujours avec la mémoire au tiers. Le menu tourne à 336 MHz, le lecteur vidéo à 360, la musique à 252. Le lanceur d'applications n'y touche pas. | Un émulateur règle lui-même sa fréquence. Si de la musique jouait à son lancement, la console est restée à 252 MHz. |
| Registre `gp` | Le firmware ne s'en sert jamais. | L'application peut y mettre l'adresse de ses petites variables. |
| TLB, la table qui traduit les adresses | Le firmware ne s'en sert pas. | L'application peut placer de la mémoire à l'adresse de son choix. |
| Instructions MXU | L'unité est en marche, et ses 16 registres sont sauvés à chaque interruption et à chaque changement de tâche. | Le SDK s'en sert (voir [3.19](#319-employer-les-instructions-simd)). |
| Mémoire | L'application est chargée à l'adresse 0x80A00000 et dispose de 6 Mo, sans aucun contrôle. `malloc()` puise dans 16 Mo, que le firmware entame lui-même. La pile fait 64 Ko. | Voir « Mémoire » plus bas. |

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
| Les deux fonctions du firmware | 8 132 | 12 717 |
| `cacheflush()` sur la zone | 405 | 2 320 |

**`memset()`.** Le chemin qui réserve les lignes de cache au lieu de les lire en mémoire ne commençait qu'au-delà de 512 octets, et un bloc de 512 octets le manquait de 8 octets. Il commence maintenant à 160 octets.

| `memset()` | Avant | Après |
|---|---:|---:|
| 256 octets hors du cache | 523 cycles | 341 cycles |
| 512 octets hors du cache | 926 cycles | 426 cycles |
| 256 octets déjà en cache | 243 cycles | 258 cycles |

**Image de 256 points de large.** C'est la largeur des images de la SNES et de la Mega Drive en mode réduit. `display_flip()` les agrandit à 320 points par un chemin dédié, et `scale_256_nearest()` et `scale_256_linear()` (`sml/scale.h`) font de même pour un programme qui écrit lui-même dans l'écran, ou qui dessine avec SDL. Cinq points en sortent pour quatre lus. Le filtre mélange chaque couleur de deux points voisins dans les proportions un quart, une moitié ou trois quarts. `DISPLAY_KEEP_HEIGHT` n'étire que la largeur : les 224 lignes d'une image de SNES restent nettes, entre deux bandes noires.

| `display_flip()` d'une image de 256×224, hors envoi à l'écran | Avant | Après |
|---|---:|---:|
| `DISPLAY_STRETCH` | 692 141 cycles | 334 504 cycles |
| `DISPLAY_STRETCH` et `DISPLAY_FILTER_LINEAR` | 3 037 261 cycles | 411 485 cycles |
| `scale_256_nearest()` seule, vers 320×224 | – | 303 945 cycles |
| `scale_256_linear()` seule, vers 320×224 | – | 363 574 cycles |

Les valeurs d'avant sont celles du chemin général, tel qu'il était alors. `display_flip()` le suit encore pour une image retournée. Depuis la sixième passe, le chemin dédié sert à tous les formats, et plus seulement à RGB565. À 336 MHz, l'image filtrée prenait 9,1 ms, plus de la moitié d'une image à 60 images par seconde. Elle en prend 1,2.

**Pile.** `main()` tourne sur la pile de la tâche du firmware : 64 Ko, avec des tables du système juste dessous, qu'un débordement abîme sans prévenir. Une application qui écrit `APP_STACK_SIZE(512 * 1024);` hors de toute fonction (`dingoo/entry.h`) tourne sur une pile de cette taille, prise dans la mémoire du firmware à son lancement. PCSX4ALL met 128 Ko sur la pile dans une seule de ses fonctions.

**Mémoire libre.** Le firmware n'a pas de fonction qui la donne. `malloc_largest()` renvoie la taille du plus grand bloc que `malloc()` peut fournir, et `malloc_available()` le total : elles demandent des blocs au firmware et les lui rendent aussitôt. Un émulateur s'en sert pour choisir la taille de ses grands tableaux.

**Touches.** `_kbd_read_now()` lit les broches du processeur et renvoie les mêmes bits que le firmware (`dingoo/keyboard.h`). `control_direct(true)` fait de même pour `control_poll()`, et SDL lit les broches si la variable `DINGOO_DIRECT_KEYS` est posée avant `SDL_Init()`. Dans le banc, un appui est vu 20 à 22 ms plus tôt.

**Mémoire à une adresse choisie.** `tlb_map()`, de `jz4740/tlb.h`, fait apparaître un bloc de mémoire à une adresse inférieure à 0x80000000, par pages de 4 Ko à 16 Mo, autant de fois qu'on veut. PCSX4ALL veut la mémoire de la PlayStation à une adresse fixe, suivie de ses trois copies : sans cela, chaque accès du code traduit coûte 14 instructions au lieu de 5 à 10. La table a 32 entrées de deux pages et rien ne la remplit à la demande : chaque page y reste.

**Petites variables par `gp`.** Compilée avec `-G256` au lieu de `-G0`, une application atteint ses variables de 256 octets ou moins en une instruction au lieu de deux. Le script de l'éditeur de liens les regroupe, et le code de lancement charge le registre. Le firmware lance chaque tâche avec sa propre valeur dans `gp` : `os_task_create()` y met celle de l'application, et les threads de `pthread`, de SML et de SDL passent par elle. Avec GCC 4.1.2, il faut aussi l'option `-specs=$(DINGOO_SDK)/lib/small-data.specs`, sans laquelle `-G` n'a aucun effet. Au-delà de 8 octets, l'éditeur de liens doit recevoir la même valeur, `-G 256` : sinon, il s'arrête dès que l'application est grande. `doc/small-data.txt` donne les détails et les limites.

**Sortie de `printf()`.** La console n'affiche rien de `stdout` ni de `stderr`. `freopen("journal.txt", "w", stdout)` les envoie dans un fichier. Chaque écriture dans `stderr` va alors tout de suite sur la carte, pour que le dernier message y soit même si l'application se fige. `perror()` n'est plus vide.

**Fichiers.** Un fichier ouvert en lecture seule l'est avec la lettre `f` du firmware, qui lui fait retenir la place de chaque morceau du fichier : reculer dans une image de CD ne relit plus toute la chaîne depuis le début. `fsync()` écrit sur la carte ce qui attend en mémoire, et `fileno()` donne un numéro aux fichiers de `fopen()`, pour `fstat()` et `fsync()`.

**Son.** `waveout_nearest_rate()` donne la plus proche des neuf fréquences : `SDL_OpenAudio()` et `mtaudio` s'en servent. `mtaudio` n'attend plus le pas suivant du système quand ses buffers durent moins de 20 ms.

**Bibliothèque C.** Ce que les trois cœurs réclamaient existe : `strcasecmp()` et `strncasecmp()` en vraies fonctions, `fstat()`, `fsync()`, `access()`, `fseeko()`, `ftello()`, `off_t`, `ctime_r()`, `round()`, `roundf()`, `usleep()`, `sleep()`, `<sys/ioctl.h>` et les fonctions `__sync` de GCC. `<stdbool.h>` ne définit plus `TRUE`, `FALSE` ni `bool_t`.

**GCC 12.** Une application peut être compilée avec un GCC récent et liée aux bibliothèques du SDK, qui restent celles de GCC 4.1.2 : `doc/gcc12.txt` dit quoi changer dans un Makefile. Le SDK fournit les fonctions que ce compilateur appelle de lui-même, et garde les sections où il range ses constructeurs. Le C++ n'a pas été essayé avec lui.

#### Conseils pour écrire un émulateur

- **Fréquence.** La régler au démarrage, avec `cpu_clock_set()` ou `cpu_clock_set_bus()`.
- **Compilation.** `-O2 -mtune=r4000 -G256`, avec GCC 12 si le programme est en C.
- **Image.** Dessiner dans l'écran avec `DISPLAY_DIRECT`, ou y agrandir l'image avec `sml/scale.h`. Si le cœur produit des numéros de couleur, avec une seule palette pour toute l'image, les donner tels quels à `display_create()` (`DISPLAY_FORMAT_CLUT8`) : les convertir ne coûte plus rien (voir [3.19](#319-employer-les-instructions-simd)). Appeler `_lcd_set_frame()` une seule fois par image : un second appel avant la fin de l'envoi fait attendre le processeur.
- **Son.** Ouvrir la sortie une seule fois, en 16 bits, à l'une des neuf fréquences : 8 000, 11 025, 12 000, 16 000, 22 050, 24 000, 32 000, 44 100 ou 48 000 Hz. L'ouverture prend 0,3 s et la fermeture 0,2 s : ne pas les faire dans la boucle de jeu. Après `waveout_close()`, cette fermeture n'a lieu que 6 s plus tard, depuis une interruption : une application qui tourne encore s'arrête alors 0,2 s, sauf si elle a rouvert la sortie entre-temps. `doc/dingoo_functions.txt` décrit chaque fonction du firmware. Donner à `waveout_write()` les échantillons d'une image à chaque image : elle endort l'émulateur quand il va trop vite.
- **Événements du firmware.** Appeler `_sys_judge_event()` une fois par image, comme l'émulateur du constructeur : c'est là que le firmware éteint la console, signale la batterie faible ou voit une carte arriver. Tenir X pendant 0,9 s lui fait renvoyer −2 : SDL quitte alors l'application, sauf avec `SDL_putenv("DINGOO_IGNORE_OS_EVENTS=1")`. L'extinction automatique reste armée, 11 minutes sans touche par défaut.
- **Tâches.** Les créer avec `os_task_create()`. Ne jamais autoriser une interruption que le firmware ne connaît pas : il redémarre la console.
- **Adresses.** Ne jamais donner au firmware une adresse placée par `tlb_map()`.

#### Mémoire

| Zone | Taille | Remarque |
|---|---|---|
| Code, données et variables de l'application | 6 Mo au plus | Aucun contrôle : au-delà, l'application écrase l'image de l'écran, puis la mémoire de `malloc()`. |
| Mémoire de `malloc()` | 16 Mo, dont 12,5 à 15 libres (estimé) | Partagée avec le firmware. Les blocs sont alignés sur 4 octets, et chaque appel parcourt la liste des blocs. |
| Pile | 64 Ko, ou la taille choisie | Voir `APP_STACK_SIZE()`. |

- **PCSX4ALL** réserve 12 Mo d'un bloc pour son cache de traduction : il faut le ramener à environ 3,5 Mo, ou le prendre avec `malloc()`.
- **PicoDrive** tient pour la Mega Drive (2,5 Mo, plus le jeu) et le Mega-CD. Le 32X ne tient pas : 14,8 Mo.
- **Snes9x 2002** demande 16,7 Mo dans sa version libretro, dont 8 Mo d'images, plus que la console n'en a : il faut les réduire. Les mesures ci-dessus ont été faites avec plus de mémoire.

**Points de vigilance.**

- **Rien de tout cela n'a tourné sur une console.** La fréquence, le vidage de cache, les touches, le compteur de l'horloge et la table des adresses écrivent dans des registres du processeur d'après son manuel et d'après le firmware : voir la [partie 10](#10-ce-qui-reste-à-valider-sur-console).
- Les deux scènes de jeu sont des démonstrations qui chargent surtout l'affichage.
- Pour le compilateur, deux adresses différentes sont deux mémoires différentes. Si la même mémoire apparaît à plusieurs adresses écrites dans le programme, il peut lire l'une avant d'écrire l'autre.
- Avec `-G256`, l'éditeur de liens s'arrête si les petites variables dépassent 64 Ko, ou, avec GCC 4.1.2, si celle d'une bibliothèque est hors de portée de `gp`. Il nomme la variable : il faut alors baisser la valeur, ou compiler le fichier qui s'en sert avec `-G0`.

### 3.18 Chasser les derniers gains

La cinquième passe a repris tout le SDK avec une règle : une modification n'est gardée que si une mesure prouve le gain, à résultat identique. Tous les « Avant » de cette partie viennent donc du SDK déjà accéléré par les quatre premières passes, essayé avec les mêmes programmes. Les pistes qui n'ont rien donné sont dans la [partie 5](#5-ce-qui-ne-sert-à-rien).

#### `malloc()` et `free()`

**Avant.** Le firmware parcourt la liste de tous ses blocs à chaque `malloc()` et à chaque `free()`. Plus une application a de blocs, plus chaque appel est long. Il ajoute aussi 24 octets à chaque bloc.

**Correction.** Les 32 premiers petits blocs d'une application viennent toujours du firmware. Ensuite, le SDK découpe lui-même ceux de 252 octets ou moins dans des pages de 1 Ko, chacune réservée à une taille (`src/libc/malloc.c`). Une page vide sert de nouveau à n'importe quelle taille.

**Gain mesuré**, en cycles :

| Prendre et rendre un bloc de 40 octets | Avant | Après | Gain |
|---|---:|---:|---:|
| Sans autre bloc | 579 | 401 | ×1,44 |
| Avec 100 autres blocs | 2 598 | 262 | ×9,9 |
| Avec 1 000 autres blocs | 20 841 | 262 | ×79,5 |
| Avec 4 000 autres blocs | 164 490 | 262 | ×627,8 |
| Remplacer 1 000 fois un objet parmi 200, au hasard | 4 201 940 | 334 583 | ×12,6 |

| Mémoire prise par un bloc de | 8 octets | 16 octets | 40 octets | 120 octets | 250 octets |
|---|---:|---:|---:|---:|---:|
| Avant | 51 | 51 | 78 | 133 | 293 |
| Après | 14 | 25 | 59 | 139 | 317 |

Les textes de SDL en profitent, car chaque image de texte demande plusieurs petits blocs :

| Opération de SDL_ttf | Avant | Après | Gain |
|---|---:|---:|---:|
| Dix lignes, premier affichage | 5 567 082 | 5 247 622 | −6 % |
| Dix lignes, affichages suivants | 270 444 | 186 434 | −31 % |
| Dix lignes avec `TTF_SetFontStyle()` | 267 212 | 182 082 | −32 % |
| Dix lignes avec des caractères après 255 | 223 323 | 118 537 | −47 % |
| Dix lignes d'une police avec crénage | 495 095 | 388 584 | −22 % |
| Une ligne de 20 lettres, `TTF_RenderText_Solid()` | 30 381 | 21 157 | −30 % |
| Une ligne de 20 lettres, `TTF_RenderText_Shaded()` | 36 960 | 24 399 | −34 % |
| Une ligne de 20 lettres, `TTF_RenderText_Blended()` | 46 601 | 35 560 | −24 % |

#### Images

**Images transparentes de 16 bits.** Une image en ARGB 4444 ou 1555 prend deux fois moins de mémoire qu'en 32 bits, mais SDL la dessinait point par point avec sa boucle la plus générale, et laissait voir le fond à travers ses points opaques. Elle a maintenant sa propre boucle vers l'écran :

| Dessin vers l'écran | ARGB 4444, avant | Après | ARGB 1555, avant | Après | En 32 bits, pour comparer |
|---|---:|---:|---:|---:|---:|
| 320×240, points au hasard | 8 654 599 | 1 874 647 | 7 598 995 | 1 165 972 | 1 735 626 |
| 32×32, points au hasard | 112 896 | 27 114 | 98 587 | 17 250 | 24 531 |
| Disque de 64×64 | 504 636 | 68 543 | 493 959 | 61 931 | 65 487 |
| Disque de 16×16 | 34 087 | 8 217 | 30 275 | 5 891 | 6 740 |

**Conseil.** Convertir les images PNG transparentes en ARGB 4444 avec `SDL_ConvertSurface()` divise leur mémoire par deux. Leur dessin ne prend que 5 à 22 % de temps en plus. En ARGB 1555, où un point est opaque ou invisible, il en prend 5 à 33 % de moins.

**Défilement.** Copier une surface sur elle-même vers le bas ou vers la droite se faisait octet par octet :

| Surface de 320×240 en 16 bits, déplacée de | Avant | Après | Gain |
|---|---:|---:|---:|
| 8 lignes vers le bas | 1 217 729 | 347 879 | ×3,5 |
| 8 points vers la droite | 1 227 930 | 349 528 | ×3,5 |
| 1 ligne vers le bas et 1 point vers la droite | 1 246 885 | 357 557 | ×3,5 |

Vers le haut ou vers la gauche, rien ne change : 346 981 et 350 450 cycles.

#### Sons et musiques

`Mix_LoadWAV()` d'un son de 32 Ko, avec une sortie stéréo de 16 bits à 22 050 Hz :

| Son dans le fichier | Avant | Après | Gain | Mémoire gardée, avant | Après |
|---|---:|---:|---:|---:|---:|
| 22 kHz, stéréo, 16 bits | 179 308 | 95 340 | −47 % | 32 Ko | 32 Ko |
| 44 kHz, stéréo, 16 bits | 314 413 | 216 061 | −31 % | 32 Ko | 16 Ko |
| 44 kHz, mono, 16 bits | 712 582 | 260 580 | −63 % | 64 Ko | 32 Ko |
| 11 kHz, mono, 8 bits | 2 307 674 | 1 881 854 | −18 % | 256 Ko | 256 Ko |

Une fréquence trop haute est maintenant réduite d'abord : les filtres suivants ont moins de travail. Le son est converti là où il a été chargé, et la place en trop est rendue.

| Musique WAV avec SDL_mixer, 1 000 échantillons | Avant | Après | Gain |
|---|---:|---:|---:|
| 16 bits, mono, 22 kHz | 16 393 | 5 479 | −67 % |
| 16 bits, stéréo, 44 kHz | 28 761 | 7 972 | −72 % |
| IMA ADPCM, mono | 39 044 | 28 192 | −28 % |
| IMA ADPCM, stéréo | 76 527 | 55 759 | −27 % |

| Chargement ou retour en arrière | Avant | Après | Gain |
|---|---:|---:|---:|
| IT de 20 motifs, avec MikMod | 4 630 229 | 2 666 088 | −42 % |
| XM de 60 instruments, avec MikMod | 3 284 372 | 1 667 448 | −49 % |
| `test.mod`, avec MikMod | 7 833 913 | 7 516 372 | −4 % |
| `test.mod`, avec modplay | 2 878 776 | 2 763 579 | −4 % |
| OGG, ouverture | 1 738 641 | 1 582 206 | −9 % |
| OGG, retour au début | 272 564 | 108 060 | −60 % |
| OGG, déplacement au hasard | 1 083 133 | 1 046 192 | −3 % |

- Pour le XM, le nombre de lectures passe de 12 328 à 5 427, ce qui compte plus encore sur la carte SD.
- Une musique OGG qui recommence relit 5 Ko de la carte au lieu de 14.
- modplay garde `test.mod` dans 53 068 octets au lieu de 130 660, sans compter ses sons.

#### Le reste

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| `gzgetc()`, 100 000 octets | 5 778 425 | 3 601 514 | −38 % |
| Icône de Windows de 32×32 en 256 couleurs, chargement | 221 959 | 78 411 | −65 % |
| Icône de Windows de 32×32 en 32 bits, chargement | 80 729 | 41 670 | −48 % |
| `SDL_PollEvent()`, sans événement | 8 398 | 6 658 | −21 % |
| `control_poll()` | 2 862 | 2 401 | −16 % |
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
| Palette de 256 couleurs, 320×240 | 628 270 | 363 639 | ×1,73 |
| Palette, 256×224 agrandie (SNES, Mega Drive) | 848 249 | 312 637 | ×2,7 |
| La même, avec filtre | 3 230 811 | 664 041 | ×4,9 |
| Palette, 160×144 agrandie (Game Boy, Game Gear) | 510 911 | 246 476 | ×2,1 |
| Palette, 240×160 agrandie (GBA) | 660 808 | 534 656 | ×1,24 |
| RGBA5551, 320×240 | 745 472 | 390 234 | ×1,91 |
| RGBA5551, 256×224 agrandie | 1 241 180 | 511 982 | ×2,4 |
| RGB888, 320×240 | 1 220 533 | 511 371 | ×2,4 |
| RGBA8888, 320×240 | 1 106 118 | 573 208 | ×1,93 |
| RGB565, 160×144 agrandie, avec filtre | 2 215 467 | 1 168 495 | ×1,90 |
| RGB565, 320×224 agrandie, avec filtre | 1 888 606 | 783 469 | ×2,4 |
| RGB565, 512×240 réduite, avec filtre | 3 677 104 | 1 890 603 | ×1,94 |

Les images de 256 points de large doivent une partie de leur gain à une meilleure méthode, qui sert aussi sans ces instructions : chaque ligne est d'abord convertie, puis agrandie par la boucle écrite pour RGB565 (voir [3.17](#317-servir-les-émulateurs)). Sans elles, l'image à palette de 256×224 prend 694 724 cycles, ou 875 764 avec le filtre, et celle en RGBA5551 en prend 782 078. Les autres lignes du tableau doivent tout leur gain aux nouvelles boucles.

Une image RGB565 sans filtre ne demande aucun calcul, et garde à peu près sa durée. Seule celle de 240×160 y gagne beaucoup : 371 733 cycles au lieu de 549 985. C'est du code ordinaire, en C, qui recopie maintenant ses points deux par deux. Un cœur d'émulateur qui sort du RGB565 n'y gagne donc rien, comme celui de l'annexe [A.9](#a9-les-mêmes-programmes-avec-les-deux-sdk) (mesuré). En 256×224 agrandie, une image à palette est même la plus rapide de toutes : 312 637 cycles, contre 335 339 en RGB565, car elle prend deux fois moins de mémoire.

| SDL : 320×240 vers le format de l'écran | Avant | Après | Gain |
|---|---:|---:|---:|
| Image de 24 bits | 810 865 | 512 186 | ×1,58 |
| Image de 32 bits | 836 319 | 572 131 | ×1,46 |
| Image de 8 bits, à palette | 542 484 | 364 703 | ×1,49 |
| Image RGB 555 | 672 243 | 375 279 | ×1,79 |
| Image BGR 555, l'ordre de la SNES et de la PlayStation | 1 365 598 | 375 935 | ×3,6 |
| Vidéo YV12 ou IYUV | 1 297 913 | 623 659 | ×2,1 |

| Transparence | Avant | Après | Gain |
|---|---:|---:|---:|
| `gfx_tex_draw_alpha()`, un quart, 320×240 | 1 167 357 | 702 580 | ×1,66 |
| `gfx_tex_draw_alpha()`, un quart, 32×32 | 15 144 | 12 553 | ×1,21 |
| Panneau translucide de 200×60 avec SDL | 169 412 | 137 735 | ×1,23 |

| Sons | Avant | Après | Gain |
|---|---:|---:|---:|
| SML, 8 voies stéréo à 48 000 Hz | 283 692 | 174 127 | ×1,63 |
| SML, 8 voies stéréo à 44 100 Hz | 580 151 | 316 621 | ×1,83 |
| SML, 8 voies mono à 22 050 Hz | 447 585 | 365 994 | ×1,22 |
| SML, 8 voies mono à 22 050 Hz, en ADPCM | 554 813 | 490 261 | ×1,13 |
| `SDL_MixAudio()`, 500 valeurs, volume maximal | 3 915 | 3 060 | ×1,28 |
| `SDL_MixAudio()`, 500 valeurs, volume de 90 sur 128 | 5 943 | 3 385 | ×1,76 |
| SDL_mixer, 4 voies, 1 024 échantillons | 73 050 | 50 520 | ×1,45 |
| MikMod, morceau de 16 voies, une seconde | 21 110 770 | 19 050 076 | ×1,11 |
| MikMod, morceau de 4 voies, une seconde | 8 126 339 | 7 644 993 | ×1,06 |

Pour SML, ces durées sont celles d'un buffer de 43 ms.

**L'ordre des lectures compte autant que les instructions.** Une partie de ce gain vient de là. Le simulateur suppose que `pref 4` charge une seule ligne à la fois : une deuxième demande faite trop tôt bloque le processeur jusqu'à la fin de la première. Les nouvelles boucles réservent donc d'abord la ligne à écrire (`pref 30`), puis demandent celles à lire, loin les unes des autres. `dingoo/mxu.h` donne cette règle.

**Si le firmware ne les permet pas.** Un programme ne peut employer ces instructions que si le firmware met l'unité en marche, et s'il garde ses registres pour chaque tâche. Les versions 1.20 et 1.22 le font (lu). Pour les autres, `mxu_usable()` le vérifie une fois, avec une petite tâche qui change ces registres pendant que l'application tourne. Si la réponse est non, le SDK garde ses boucles ordinaires, et rien ne casse. Les images de 256 points de large et celles de 240×160 en RGB565 y gagnent encore ; les autres durent autant qu'avant, à 3 % près (mesuré). La Gemei A330 les garde toujours, tout comme un SDK compilé avec `-DNO_MXU`.

**Exactitude.** Avec ou sans ces instructions, les images et les sons sont les mêmes, au bit près. Une seule chose a changé par rapport à la cinquième passe : le filtre des images de 256 points de large (voir [3.17](#317-servir-les-émulateurs)) sert maintenant à tous les formats, alors qu'il était réservé à RGB565. Leurs couleurs lissées diffèrent donc un peu.

**Prix.** Une application qui affiche avec SML grossit de 8 Ko, ou de 10 Ko si elle joue aussi des sons, et de 3 Ko encore si elle dessine en transparence. Une application SDL grossit de 7 à 9 Ko (voir [A.8](#a8-mémoire-occupée-par-les-exemples)). Elle reçoit les boucles de tous les formats, même si elle n'en emploie qu'un : `display_flip()` ne le découvre qu'à l'exécution. Une application qui n'affiche rien ne change pas. Compiler les bibliothèques avec `-DNO_MXU` rend 7 à 11 Ko selon l'exemple (mesuré).

**Points de vigilance.**

- **À confirmer sur console.** Toutes les instructions employées par le SDK le sont aussi par les lecteurs vidéo du constructeur, dans le firmware 1.20 (lu) : ce processeur les a donc. Leurs durées, elles, viennent du manuel et du simulateur. Un programme est prêt pour tout vérifier en une minute environ (voir la [partie 10](#10-ce-qui-reste-à-valider-sur-console)).
- La vérification prend 10 ms, une seule fois : le plus souvent à la création de l'affichage ou à l'ouverture du son. Une application peut choisir ce moment en appelant elle-même `mxu_usable()`.
- Il vaut mieux que cet appel vienne de `main()`. La vérification demande une tâche plus prioritaire que celle qui la lance : faite par une tâche de priorité 5 ou moins, elle échoue, et toute l'application se passe alors de ces instructions.
- Aucune fonction ne garde les registres `xr1` à `xr15` : une application qui écrit elle-même ces instructions n'y laisse rien pendant un appel.

## 4. Gains secondaires

Tous sont appliqués. Sauf mention contraire, les effets sont mesurés.

| Sujet | Avant | Après | Effet |
|---|---|---|---|
| Mixeur audio, `src/sml/sound.c:66` | Relisait ses variables globales à chaque valeur traitée | Les garde dans des variables locales | 8 voies stéréo : 1,2 % du processeur au lieu de 5,1 % (voir aussi [3.19](#319-employer-les-instructions-simd)) |
| Décodage OGG (Tremor), `src/tremor/misc.h:53` | `MULT32` passait par une union de 64 bits | Deux instructions suffisent : `mult` et `mfhi`. La troisième passe a aussi réécrit les transformées et la lecture des codes | −61 %, son identique au bit près |
| `memmove`, `memcmp` et `strlen` | Octet par octet | Par mots | ×9,4, ×7,3 et ×2,8 |
| `fix16_div()` | Division en 64 bits | Instruction `divu` | ×2,9, avec un résultat arrondi au plus proche |
| `sprintf()` et sa famille, `src/libc/snprintf.c:238` | Plusieurs allocations par appel, nombres à virgule calculés en `double` | Une seule lecture du format, sans allocation, avec des entiers | `"%d"` : 332 cycles au lieu de 5 822 ; `"%.2f"` : 985 au lieu de 45 469 |
| `malloc()` et `free()`, `src/libc/malloc.c` | Chaque appel parcourait la liste de tous les blocs du firmware, et une table de 4 Ko était toujours réservée pour `memalign()` | Petits blocs découpés par le SDK, et une table créée au premier besoin | ×1,5 à ×628, selon le nombre de blocs (voir [3.18](#318-chasser-les-derniers-gains)) |
| `SDL_GetTicks()` | Formule en `double` | En entiers | 264 cycles au lieu de 1 753, avec une horloge plus fine (voir [3.15](#315-affiner-lhorloge-et-les-attentes)) |
| `fgetc()` et `fgets()`, `src/libc/stdio.c:543` | Deux appels au firmware par caractère lu | Buffer de lecture de 512 octets | 17 appels au lieu de 8 001 pour lire 4 000 octets, ×4,9 et ×12,5 en temps processeur |
| Mise à jour d'une partie de l'écran avec SDL | Pixels recopiés un par un | Lignes entières | ×11,3 pour une zone de 100×100 |
| Étirement filtré, `src/sml/display.c:89` | Table de 64 Ko | Calcul sans table | ×4,0 |
| Tables de `src/sml/fixmath.c` | 96 Ko, soit six fois le cache de données du processeur | 4 Ko | Les autres données restent en cache plus longtemps (déduit) |
| Délai du son, `src/sml/sound.c:26` | Trois buffers de 43 ms : plus d'un dixième de seconde de retard possible | `sound_buffer_size_set()` peut les réduire à 21 ms | Meilleure réactivité, à essayer sur console |
| `dma_wait()`, `src/jz4740/dma.c:24` | Attendait par pas de 10 ms | Surveille d'abord le transfert pendant environ 2 ms | 1 ms au lieu de 10 pour un transfert de 1 ms |
| Enregistrement d'un TGA quand la mémoire est presque pleine | Écrivait par petits morceaux | Écrit par paquets | 42 appels au firmware au lieu de 6 013 |
| Écriture de fichiers, `src/libc/stdio.c` | Au moins un appel au firmware par écriture, même d'un seul octet | Buffer d'écriture de 512 octets | 10 appels au lieu de 4 098 pour 4 096 `fputc()`, et 33 au lieu de 1 002 pour 1 000 lignes de texte |
| `qsort()`, `src/libc/uclibc_qsort.c` | Échangeait les éléments octet par octet | Par mots | ×1,8 à ×2,1 pour 1 000 entiers, selon la place du code en mémoire, et ×2,6 pour 1 000 structures de 24 octets |
| Clavier à l'écran, `src/smlgui/vrtkey.c` | Préparait une police de 24 bits par pixel | 1 bit par pixel | `vrtkey_init()` : ×2,9 |

Les trois dernières lignes datent de la deuxième passe.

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

**Changer de compilateur** ne rapporte plus rien. GCC 12 est 2 % plus lent sur l'image type, et donne les mêmes durées, à 1 % près, pour le décodage OGG et MP3 : les boucles qui comptent sont en assembleur. Les bibliothèques C du SDK se compilent désormais avec lui sans erreur (vérifié avec `bench/run.sh gcc12`). Il faut garder `-fno-builtin`, déjà présente dans les Makefiles : sans elle, GCC 12 remplace la boucle de `memset` par un appel à `memset`, qui s'appelle alors elle-même sans fin.

**À l'inverse, plusieurs parties étaient déjà bien écrites** et n'ont pas eu besoin d'être accélérées :

- les lignes horizontales et verticales sont tracées efficacement ;
- le pilote de SDL envoie l'image à l'écran par DMA, pendant que l'application continue ;
- `wav_load()` lit les données audio en un seul appel ;
- `gfx_tex_save_tga()` prépare le fichier en mémoire avant de l'écrire.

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
- **RLE et surfaces ARGB 1555.** Avec `SDL_RLEACCEL`, une image qui a son propre canal alpha efface celui d'une surface de ce format (lu).
- **WAV « extensibles »** (code 0xFFFE). `wav_load()` et les musiques de SDL_mixer les refusent. Ils sont fréquents en 24 bits.
- **`sound_stop(0)`** arrête tous les sons, musique comprise. Or `sound_play()` renvoie 0 quand seize sons jouent déjà : il faut vérifier ce numéro avant de le donner à `sound_stop()`. L'exemple `AstroLander` compte sur ce fonctionnement, maintenant décrit dans l'en-tête.
- **Images de 1 bit.** Une copie qui commence ailleurs qu'à la première colonne est fausse, comme dans la SDL officielle.
- **Musiques de SDL_mixer.** Seuls les WAV, AIFF, OGG et modules (MOD, S3M, XM, IT…) sont compilés, pas les MP3 ni les MIDI. `Mix_SetMusicPosition()` et `Mix_RewindMusic()` renvoient une erreur pour un WAV, comme dans la version officielle.
- **Effets rares de `modplay`.** E3x, Lxx, X1x et X2x sont absents. Un glissement vers le grave n'a pas de limite, E6x et EEx se gênent sur une même ligne, et Qxy ne compte pas tout à fait comme les programmes d'origine.
- **Fichiers abîmés.** Un MP2 abîmé peut faire lire 4 Ko après son buffer, sans effet attendu.

**Bibliothèque C, C++ et threads**

- **Fonctions absentes.** `scanf()`, `fscanf()`, `tmpfile()` et `system()` n'existent pas, et `dup()` échoue toujours. En C++, `<iostream>` et `<sstream>` non plus.
- **`new` sans `<new>`.** Un fichier qui n'inclut pas cet en-tête lance encore le constructeur quand la mémoire manque. L'option `-fcheck-new` de GCC l'évite.
- **pthread.** Les conditions, les clés, les attributs et `pthread_once()` n'existent pas. L'en-tête le précise.
- **Deux tâches dans un même fichier.** Aucune ligne n'est perdue, mais l'ordre de deux lignes peut très rarement changer.
- **zlib.** Après une erreur de données, `inflateMark()` peut donner une position différente de celle de la version d'origine. Après `inflateSync()`, la somme de contrôle de la fin est refusée. Rien dans le SDK n'utilise ces fonctions.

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
| Vitesse de la mémoire vive | D'après les chronogrammes du manuel, lire ou écrire une ligne de cache prend 10 à 15 cycles de mémoire. Si la mémoire tourne au tiers de la fréquence du processeur, cela fait 30 à 45 cycles de ce dernier (déduit). | L'hypothèse du simulateur, 40 et 36 cycles, est donc réaliste. |
| Fréquence | Le processeur est prévu pour 360 MHz, mais la console démarre à 336 MHz. Son horloge interne ne doit pas dépasser 500 MHz. | `cpu_clock_set(360000000)` apporte 7 % sans dépasser la fréquence prévue. Au-delà de 500 MHz, la fonction refuse. |
| Horloges, mémoire et DMA | Les registres ont des limites et un mode d'emploi précis. | Une quinzaine de bugs corrigés (voir le tableau « Matériel » en [6.1](#61-confirmés-par-lexécution)) |
| Horloge temps réel (RTC) | Elle tient un compteur de secondes. | `time()` la lit. |
| Compteurs matériels (TCU) | Ils peuvent avancer 12 millions de fois par seconde. Dans les programmes du constructeur, le premier donne le rythme du système. | Toutes les horloges lisent celui du système (voir [3.15](#315-affiner-lhorloge-et-les-attentes)). |
| Mesure des cycles (PMON) | Un registre interne sait compter les cycles, les instructions et les défauts de cache. Il est documenté pour le JZ4750, un processeur voisin. | Rien encore. S'il existe sur le JZ4740, il permettrait des mesures très précises sur console. |

Le reste ne concerne pas le SDK : le guide des cartes et les notes d'application traitent de l'alimentation, des quartz et du codec audio. Le manuel donne la durée de la plupart des instructions MXU, mais aucun de ces documents ne dit ce que fait chacune. Il a fallu le tirer d'ailleurs (voir l'[annexe D](#annexe-d-sources)).

## 9. Pistes restantes

Trois réglages feraient encore gagner du temps, mais chacun a une contrepartie. C'est un choix à faire :

| Réglage | Gain | Contrepartie |
|---|---|---|
| Lancer les applications à 360 MHz | 7 % de puissance en plus partout (calculé) | L'autonomie baisse sans doute un peu. C'est la fréquence que le firmware prend lui-même pour lire les vidéos ; son menu tourne à 336 MHz (lu dans le firmware). |
| Garder le fichier de police entier en mémoire avec SDL_ttf | 18 % de temps en moins pour les 20 premières lettres | 58 Ko de mémoire vive pour la police de `SDLPong` |
| Ne plus contrôler les données des PNG (CRC) | 7 à 11 % de temps en moins | Un fichier abîmé pourrait s'afficher de travers au lieu d'être refusé |

Les autres pistes demandent plus de travail :

- **Filtre rapide pour les consoles portables.** Une image de 256 points de large a son propre filtre : 411 829 cycles en RGB565. Celles de 160 points (Game Boy, Game Gear) et de 240 points (GBA) passent par le filtre général : 1 168 495 cycles en 160×144. Un filtre fait pour elles irait plus vite, mais leurs couleurs lissées changeraient un peu.
- **Format BGR 555 dans SML.** C'est celui de la SNES et de la PlayStation. SDL le convertit maintenant avec les instructions SIMD, mais `display_create()` ne le connaît pas.
- **Une palette par ligne.** Beaucoup de jeux changent de couleurs pendant que l'image s'affiche. `display_flip()` n'accepte qu'une palette par image.
- **DMA en arrière-plan.** Maintenant que `dma_copy()` fonctionne, les grosses copies pourraient se faire pendant que le processeur calcule autre chose.
- **Overclocking.** L'exemple `sml_overclock` propose 336, 360, 400 et 430 MHz. Au-delà de 360 MHz, le processeur sort de ses spécifications : ce choix joue sur la stabilité et l'autonomie, il doit donc revenir à l'utilisateur. La mémoire suit : avec ces quatre réglages, elle tourne au tiers de la fréquence du processeur, soit de 112 à 143 MHz. La fonction du firmware accepte jusqu'à 420 MHz. `cpu_clock_set_bus()` permet de ne pousser que le processeur (voir [3.17](#317-servir-les-émulateurs)).
- **Images SDL à convertir.** SDL dessine maintenant vite les images qui ne sont pas au format de l'écran. Mais une image convertie avec `SDL_DisplayFormat()` reste deux fois plus rapide : 89 921 cycles au lieu de 185 606 pour 30 images de 16×16.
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

Les autres essais, dans l'ordre conseillé :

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
| 28. Mesurer la durée de `_lcd_set_frame()`, la mémoire libre au lancement et le temps pris par chaque pas du système | Ces trois valeurs sont estimées : 4,8 ou 9,6 ms, 12,5 à 15 Mo, 0,35 à 2 % du processeur. | Les valeurs réelles |
| 29. Une application qui prend et rend des milliers de petits blocs pendant plusieurs minutes, avec du son | `malloc()` découpe maintenant lui-même les petits blocs. | Aucun plantage, et `malloc_available()` revient à la même valeur |
| 30. Écrire un fichier, puis lui donner avec `rename()` le nom d'un fichier qui existe, plusieurs fois | Le SDK met l'ancien fichier de côté, renomme le nouveau, puis efface l'ancien. | Le nouveau contenu à chaque fois, et aucun fichier dont le nom finit par `~0` |
| 31. Une musique WAV, puis un OGG, en boucle avec SDL_mixer | Le retour au début a été réécrit. | Aucun blanc entre deux tours |
| 32. Une image PNG transparente convertie en ARGB 4444 | Sa boucle de dessin est nouvelle. | Image entière, bords lisses, et rien du fond à travers les points opaques |
| 33. Un jeu ou un émulateur qui affiche une image à palette, agrandie, avec et sans filtre, pendant que plusieurs sons jouent | `essai_simd.app` ne dure qu'une minute environ. | Une image et des sons justes pendant plusieurs minutes |

En cas de problème avec la première application :

- si elle ne démarre pas, y déclarer `void* g_pGameDecodeBuf;` et remettre l'ancien `lib/dingoo.o` (commit `74c3184`) avant de la recompiler ;
- si l'image ou le son sont abîmés, recompiler les bibliothèques sans les instructions SIMD, puis sans `pref 30` ni `pref 4`, et comparer. Le SDK entier a été essayé des deux façons au simulateur : les images et les sons sont les mêmes. Dans `dingoo_sdk/`, avec `DINGOO_SDK` défini, une ligne pour chaque essai :

```sh
make install_extra_libs CC="mipsel-linux-gcc -DNO_MXU" CPP="mipsel-linux-g++ -DNO_MXU"
make install_extra_libs CC="mipsel-linux-gcc -DNO_PREF30 -DNO_PREF4" CPP="mipsel-linux-g++ -DNO_PREF30 -DNO_PREF4"
```

Une petite application pourrait enchaîner ces autres essais, comme le font déjà les deux premiers. Elle reste à écrire. Avec `freopen()`, elle peut écrire ses résultats dans un fichier.

## Annexe A. Mesures détaillées

Sauf mention contraire, les valeurs sont en cycles.

### A.1 Fonctions mémoire

| Opération | Avant | Après | Gain | Après, sans `pref 30` |
|---|---:|---:|---:|---:|
| `memcpy`, 153 600 octets hors cache | 1 305 842 | 356 717 | ×3,7 | 593 970 |
| `memcpy`, 4 096 octets en cache | 24 694 | 2 868 | ×8,6 | 2 603 |
| `memcpy`, 640 octets en cache | 3 958 | 560 | ×7,1 | 511 |
| `memcpy`, 640 octets, source décalée de 2 | 3 917 | 776 | ×5,0 | 727 |
| `memcpy`, 32 octets | 304 | 189 | ×1,6 | 187 |
| `memcpy`, 8 octets | 163 | 128 | ×1,3 | 128 |
| `memset`, 153 600 octets hors cache | 806 643 | 160 801 | ×5,0 | 351 990 |
| `memset`, 4 096 octets en cache | 16 457 | 1 538 | ×10,7 | 1 403 |
| `memmove` vers l'arrière, 4 096 octets | 32 884 | 3 458 | ×9,5 | 3 458 |
| `memcmp`, 1 024 octets égaux | 11 334 | 1 563 | ×7,3 | 1 563 |
| `strlen`, 200 caractères | 1 472 | 517 | ×2,8 | 517 |

Sans `pref 30`, `memcpy` se passe aussi de `pref 4`.

### A.2 Image type

| Version | Cycles | Temps à 336 MHz | Gain |
|---|---:|---:|---:|
| Avant | 7 195 533 | 21,4 ms | – |
| Après | 1 216 159 | 3,6 ms | ×5,9 |
| Après, sans `pref 4` | 1 395 499 | 4,2 ms | ×5,2 |
| Après, sans `pref 30` ni `pref 4` | 1 745 303 | 5,2 ms | ×4,1 |
| Après, avec `DISPLAY_DIRECT` | 850 663 | 2,5 ms | ×8,5 |
| Après, avec `DISPLAY_DIRECT`, sans `pref 4` | 988 661 | 2,9 ms | ×7,3 |
| Après, avec `DISPLAY_DIRECT`, sans `pref 30` ni `pref 4` | 1 146 309 | 3,4 ms | ×6,3 |

Le gain dépend de la vitesse supposée de la mémoire vive :

| Chargement et réécriture d'une ligne de cache | Avant | Après | Gain | Après, avec `DISPLAY_DIRECT` | Gain |
|---|---:|---:|---:|---:|---:|
| 0 cycle (mémoire instantanée) | 6 156 311 | 557 218 | ×11,0 | 456 258 | ×13,5 |
| 25 et 20 cycles | 6 802 839 | 822 669 | ×8,3 | 606 174 | ×11,2 |
| 40 et 36 cycles (hypothèse retenue) | 7 195 533 | 1 216 159 | ×5,9 | 850 663 | ×8,5 |
| 60 et 50 cycles | 7 763 192 | 1 710 340 | ×4,5 | 1 181 382 | ×6,6 |
| 80 et 60 cycles | 8 328 246 | 2 153 785 | ×3,9 | 1 480 557 | ×5,6 |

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
| Après, compilé avec GCC 12 et `-O3` | 471 | 6,2 % |

| Mixeur, pour un buffer de 43 ms | Avant | Après | Gain | Part du processeur, après |
|---|---:|---:|---:|---:|
| 1 voie stéréo | 67 917 | 11 551 | ×5,9 | 0,1 % |
| 8 voies stéréo | 731 554 | 174 127 | ×4,2 | 1,2 % |
| 8 voies mono | 722 461 | 279 741 | ×2,6 | 2,0 % |
| 8 voies mono, en 8 bits à 22 050 Hz | refusé | 470 494 | – | 3,3 % |
| 8 voies mono, en 16 bits à 22 050 Hz | refusé | 365 994 | – | 2,6 % |
| 8 voies stéréo, en 8 bits à 44 100 Hz | refusé | 639 764 | – | 4,5 % |
| 8 voies stéréo, en 16 bits à 44 100 Hz | refusé | 316 621 | – | 2,2 % |
| 1 voie mono, en ADPCM à 22 050 Hz | refusé | 68 593 | – | 0,5 % |
| 8 voies mono, en ADPCM à 22 050 Hz | refusé | 490 261 | – | 3,4 % |
| 1 voie stéréo, en ADPCM à 44 100 Hz | refusé | 120 671 | – | 0,8 % |

Les sons de 16 bits à 48 000 Hz restent donc les moins coûteux. Tous les autres sont convertis pendant le mixage.

| Musique WAV avec SDL_mixer, pour 1 000 échantillons | En 16 bits | En ADPCM |
|---|---:|---:|
| Mono, à 22 050 Hz | 5 479 | 28 192 |
| Stéréo, à 44 100 Hz | 7 972 | 55 759 |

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
| GCC 4.1.2, `-O2 -mtune=r4000` (réglage actuel du SDK) | 6 960 091 | 1 216 754 | 851 292 | 10 832 | 17 712 |
| GCC 4.1.2, `-O2` | 7 195 090 | 1 216 259 | 850 853 | 11 120 | 17 952 |
| GCC 4.1.2, `-O3` (réglage d'origine) | 7 195 493 | 1 215 357 | 849 882 | 12 080 | 24 464 |
| GCC 4.1.2, `-O3 -mtune=4kc` | 7 195 493 | 1 215 357 | 849 882 | 12 080 | 24 464 |
| GCC 4.1.2, `-O3 -funroll-loops` | 7 214 072 | 1 307 561 | 942 062 | 19 328 | 60 880 |
| GCC 4.1.2, `-Os` | 6 902 714 | 1 312 896 | 947 470 | 9 856 | 15 664 |
| GCC 12, `-O2` | 6 398 358 | 1 245 998 | 880 556 | 10 472 | 16 616 |
| GCC 12, `-O2 -mtune=4kc` | 6 393 652 | 1 247 454 | 882 009 | 10 392 | 16 536 |
| GCC 12, `-O3` | 6 618 893 | 1 224 610 | 859 092 | 14 456 | 23 080 |

Ces durées diffèrent un peu de celles du tableau A.2, car les fonctions ne sont pas aux mêmes adresses. Après, `graphics.o` contient aussi les nouvelles fonctions : l'éditeur de liens retire celles dont l'application ne se sert pas.

### A.6 SDL et `sprintf`

| Opération SDL | Avant | Après | Gain |
|---|---:|---:|---:|
| Copie opaque, 320×240 | 1 314 995 | 362 282 | ×3,6 |
| Remplissage, 200×100 | 95 784 | 43 275 | ×2,2 |
| `SDL_UpdateRects()`, zone de 100×100 | 891 831 | 79 493 | ×11,2 |
| `SDL_Flip()`, avec `SDL_DOUBLEBUF` | 19 757 | 20 113 | aucun |
| `SDL_Flip()`, sans `SDL_DOUBLEBUF` | 19 726, mais l'écran scintille | 384 765 | – |
| `SDL_MixAudio()`, 500 valeurs, volume maximal | 17 120 | 3 060 | ×5,6 |
| `SDL_MixAudio()`, 500 valeurs, volume de 90 sur 128 | 17 120 | 3 385 | ×5,1 |

| Copie d'un sprite de 32×32 avec SDL | Avant | Après | Gain |
|---|---:|---:|---:|
| 8 bits, opaque | 13 615 | 9 053 | ×1,5 |
| 8 bits, transparente | 15 208 | 9 663 | ×1,6 |
| 8 bits, translucide | 80 738 | 43 835 | ×1,8 |
| 8 bits, transparente et translucide | 68 409 | 36 933 | ×1,9 |
| 16 bits, opaque | 13 359 | 4 901 | ×2,7 |
| 16 bits, transparente | 12 222 | 5 746 | ×2,1 |
| 16 bits, transparente, RLE | 12 012 | 5 380 | ×2,2 |
| 16 bits, translucide | 23 941 | 16 187 | ×1,5 |
| 16 bits, transparente et translucide | 106 598 | 18 442 | ×5,8 |
| 16 bits, transparente et translucide, RLE | 21 400 | 14 690 | ×1,5 |
| 32 bits, opaque | 15 622 | 12 603 | ×1,24 |
| 32 bits, transparente | 57 341 | 19 803 | ×2,9 |
| 32 bits, transparence propre à chaque pixel | 25 918 | 20 737 | ×1,2 |
| 32 bits, transparence propre à chaque pixel, RLE | 22 458 | 18 549 | ×1,2 |

| Image de jeu SDL | Avant | Après | Avant, avec `SDL_RLEACCEL` | Après, avec `SDL_RLEACCEL` |
|---|---:|---:|---:|---:|
| Fond de 320×240 | 1 312 475 | 358 223 | 1 312 355 | 358 138 |
| 40 tuiles 16×16 | 209 516 | 64 478 | 209 508 | 64 703 |
| 30 sprites 32×32 transparents | 544 038 | 288 092 | 2 766 619 | 288 556 |
| 10 sprites 32×32 transparents et translucides | 1 123 335 | 194 177 | 846 320 | 194 366 |
| 8 images 32×32 de 32 bits | 273 520 | 165 247 | 1 145 852 | 165 340 |
| 24 lettres 8×8 de 8 bits | 53 406 | 43 837 | 53 353 | 44 141 |
| Image complète | 3 516 290 | 1 114 057 | 6 334 009 | 1 115 247 |

Avec `SDL_RLEACCEL`, le fond est aussi décalé d'un pixel en mémoire : cela ne ralentit plus sa copie.

| Appel à `sprintf` | Avant | Après | Gain |
|---|---:|---:|---:|
| `"%d"` | 5 822 | 332 | ×17,5 |
| Ligne de score avec deux nombres | 11 410 | 623 | ×18,3 |
| `"%.2f"` | 45 469 | 985 | ×46,2 |

### A.7 Affichage et fichiers

| `display_flip()`, selon l'image | Avant | Après |
|---|---:|---:|
| 320×240, RGB565 | 605 502 | 367 485 |
| 320×240, RGB565, avec `DISPLAY_DIRECT` | – | 2 936 |
| 160×120 agrandie | 1 104 602 | 315 679 |
| 256×240 agrandie | 1 220 935 | 336 749 |
| 160×120 agrandie, avec filtre | 8 145 280 | 1 066 421 |
| 640×480 réduite, avec filtre | faux | 1 919 867 |
| Retournée (`DISPLAY_HFLIP`) | aucun affichage | 707 741 |
| Tournée (`DISPLAY_ROTATE`) | aucun affichage | 682 600 |
| Palette de 256 couleurs (CLUT8) | faux | 363 639 |
| Palette de 256 couleurs, 160×120 agrandie | faux | 242 855 |
| RGBA5551 | non mesuré | 390 234 |
| RGB888 | faux | 511 371 |
| RGBA8888 | faux | 573 208 |

La partie [3.19](#319-employer-les-instructions-simd) donne les durées des images d'émulateurs : 256×224, 240×160 et 160×144, dans plusieurs formats.

| Lecture de 4 000 octets | Avant | Après | Appels au firmware, avant | Appels au firmware, après |
|---|---:|---:|---:|---:|
| `fgetc()` | 586 393 | 120 827 | 8 001 | 17 |
| `fgets()` | 557 185 | 44 510 | 8 001 | 17 |
| `fread()` de 2 octets | 318 378 | 106 665 | 4 001 | 17 |
| `fread()` de 4 000 octets | 35 267 | 7 945 | 2 | 2 |

Ces durées ne comptent presque rien pour le firmware : sur console, c'est surtout le nombre d'appels qui compte (déduit).

### A.8 Mémoire occupée par les exemples

Au chargement, en octets : code, données et variables. Ces valeurs viennent de `mipsel-linux-size`, lancé sur le fichier `.elf` de chaque exemple. La mémoire demandée par `malloc()` n'est pas comptée, pas même les 153 600 octets que le SDK d'origine réservait au lancement. SDL demande maintenant 68 Ko de cette façon quand le son est ouvert.

| Exemple | Mémoire vive, avant | Après | Gain | Fichier `.app`, avant | Après | Gain |
|---|---:|---:|---:|---:|---:|---:|
| `AstroLander` | 244 292 | 131 828 | −46 % | 121 552 | 110 448 | −9 % |
| `ListDirectory` | 82 556 | 61 308 | −26 % | 83 056 | 65 040 | −22 % |
| `MineSweeper` | 88 796 | 70 624 | −20 % | 89 520 | 74 576 | −17 % |
| `SDLPong` | 1 210 088 | 785 796 | −35 % | 1 063 952 | 779 504 | −27 % |
| `fgl_cube_demo` | 276 404 | 100 300 | −64 % | 178 752 | 104 272 | −42 % |
| `fgl_model_demo` | 277 236 | 104 748 | −62 % | 179 584 | 108 720 | −39 % |
| `fgl_sphere_demo` | 276 148 | 101 396 | −63 % | 178 496 | 105 296 | −41 % |
| `fgl_sprite_demo` | 274 804 | 98 476 | −64 % | 177 152 | 102 448 | −42 % |
| `modplay_demo` | 250 712 | 116 984 | −53 % | 142 816 | 110 384 | −23 % |
| `posix_readdir` | 69 572 | 32 576 | −53 % | 70 320 | 36 720 | −48 % |
| `printf_replacement` | 68 260 | 30 752 | −55 % | 69 264 | 35 152 | −49 % |
| `sdl_hello_world` | 401 692 | 180 444 | −55 % | 258 656 | 176 944 | −32 % |
| `sml_audio_demo` | 192 020 | 67 136 | −65 % | 94 416 | 71 088 | −25 % |
| `sml_mixer_demo` | 221 268 | 101 700 | −54 % | 98 736 | 80 528 | −18 % |
| `sml_overclock` | 93 804 | 73 368 | −22 % | 94 560 | 77 296 | −18 % |
| `sml_sprite_demo` | 85 596 | 66 592 | −22 % | 86 352 | 70 576 | −18 % |
| `smlgui_keyboard` | 133 004 | 68 984 | −48 % | 133 680 | 72 880 | −45 % |
| `testthread` | 161 020 | 137 456 | −15 % | 128 992 | 108 656 | −16 % |
| `tga_viewer_sim` | 130 876 | 111 916 | −14 % | 131 200 | 115 472 | −12 % |
| `zaxxon_hello_world` | 129 636 | 96 888 | −25 % | 130 768 | 101 360 | −22 % |
| Ensemble | 4 667 784 | 2 539 272 | −46 % | 3 511 824 | 2 507 360 | −29 % |

Pour `tga_viewer_sim`, il s'agit d'un fichier `.sim`. `sml_resource_demo` est un nouvel exemple : il n'a pas d'équivalent dans le SDK d'origine.

La quatrième passe a ajouté 5 à 7 Ko aux quinze exemples qui affichent avec SML, surtout pour l'agrandisseur des images de 256 points (4,8 Ko), et moins de 2 Ko aux cinq autres.

La cinquième passe a ajouté 2,8 à 6,7 Ko à chaque exemple : 2,7 Ko pour `malloc()`, le reste pour les fonctions de fichiers et la SDL.

La sixième passe a ajouté 8 Ko aux exemples qui affichent avec SML, 10 Ko à `AstroLander` et à `sml_mixer_demo`, qui jouent aussi des sons avec elle, et 7 à 9 Ko aux deux exemples SDL. Les trois autres n'ont pas changé. C'est le prix des boucles SIMD (voir [3.19](#319-employer-les-instructions-simd)).

### A.9 Les mêmes programmes avec les deux SDK

Chaque programme est compilé deux fois, sans changer une ligne : avec le SDK d'origine (branche `master`), puis avec le SDK corrigé (branche `v2`). Tout l'écart vient donc du SDK.

#### Exemples du SDK d'origine

Ils gardent leurs propres Makefiles. `bench/run.sh origine` refait ces mesures. Les cycles sont ceux du programme et du SDK, sans le firmware, la carte ni les attentes. « Une image » est la médiane de toute la partie.

| Exemple | Une image, avant | Après | Gain | Du lancement à la première image, avant | Après | Gain |
|---|---:|---:|---:|---:|---:|---:|
| `AstroLander` | 1 761 521 | 718 480 | ×2,5 | 1 679 244 | 810 205 | ×2,1 |
| `ListDirectory` | 4 941 252 | 694 910 | ×7,1 | 1 379 601 | 734 342 | ×1,88 |
| `MineSweeper` | 1 184 287 | 625 716 | ×1,89 | 1 378 910 | 733 548 | ×1,88 |
| `SDLPong` | 2 598 273 | 832 648 | ×3,1 | 25 246 261 | 9 762 733 | ×2,6 |
| `fgl_cube_demo` | 3 641 548 | 1 472 282 | ×2,5 | 5 717 276 | 1 689 308 | ×3,4 |
| `fgl_model_demo` | 7 952 705 | 3 255 436 | ×2,4 | 93 792 971 | 5 287 964 | ×17,7 |
| `fgl_sphere_demo` | 5 186 232 | 2 475 923 | ×2,1 | 35 800 753 | 8 204 090 | ×4,4 |
| `fgl_sprite_demo` | 2 817 131 | 968 935 | ×2,9 | 5 355 294 | 1 478 289 | ×3,6 |
| `modplay_demo` | – | – | – | 9 996 274 | 2 163 335 | ×4,6 |
| `sdl_hello_world` | 1 118 388 | 375 293 | ×3,0 | 4 891 664 | 1 331 641 | ×3,7 |
| `sml_audio_demo` | – | – | – | 1 827 881 | 848 886 | ×2,2 |
| `sml_mixer_demo` | – | – | – | 1 895 875 | 929 155 | ×2,0 |
| `sml_sprite_demo` | 1 097 243 | 565 204 | ×1,94 | 1 378 529 | 732 931 | ×1,88 |
| `smlgui_keyboard` | 960 796 | 538 197 | ×1,79 | 1 378 919 | 733 383 | ×1,88 |
| `testthread` | 1 050 293 | 557 276 | ×1,88 | 1 455 017 | 814 946 | ×1,79 |
| `tga_viewer_sim` | 1 387 991 | 602 958 | ×2,3 | 1 379 567 | 734 528 | ×1,88 |
| `zaxxon_hello_world` | – | – | – | 430 368 | 417 851 | ×1,03 |

Un tiret désigne un exemple qui n'affiche qu'une image. `ListDirectory` n'en affiche que deux. Il manque `posix_readdir` et `printf_replacement`, qui n'affichent rien, et `sml_overclock`, dont la version d'origine s'arrête dans le simulateur.

**Mémoire.** Pour les 20 exemples ensemble, en octets, code, données et variables :

| Compilation | Mémoire vive | Fichiers `.app` |
|---|---:|---:|
| SDK d'origine | 4 667 784 | 3 511 824 |
| SDK corrigé, sans rien changer | 3 358 772 | 3 321 056 |
| SDK corrigé, avec `--gc-sections` ajouté à `LD_OPTS` | 2 546 684 | 2 514 464 |

Sans cette option, l'éditeur de liens garde des fonctions que l'exemple n'appelle pas : six exemples prennent alors 19 à 25 Ko de mémoire de plus qu'avec le SDK d'origine (`ListDirectory`, `MineSweeper`, `sml_overclock`, `sml_sprite_demo`, `testthread` et `tga_viewer_sim`), et dix fichiers grossissent de 16 à 28 Ko. Avec elle, tous diminuent, et les 20 exemples donnent les mêmes images et les mêmes sons. Elle suffit presque à égaler les exemples de la branche `v2` (voir [A.8](#a8-mémoire-occupée-par-les-exemples)).

À la mémoire du programme s'ajoute celle que demande `malloc()`. Au plus fort de la partie, `fgl_model_demo` en réservait 10 293 882 octets avec le SDK d'origine, et en réserve 744 950 avec le SDK corrigé. `SDLPong` passe de 966 063 à 681 317.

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
| Témoin : 64 Ko lus en mémoire vive | 254,1 | 254,1 | – |
| `display_flip()` | 2 043 | 1 059 | ×1,93 |
| Écran d'une seule couleur | 1 082 | 512,0 | ×2,1 |
| Décor de 320×240 | 9 581 | 1 088 | ×8,8 |
| 100 sprites de 32×32 | 11 456 | 1 654 | ×6,9 |
| 10 textes | 1 400 | 348,8 | ×4,0 |
| 100 rectangles | 7 452 | 1 944 | ×3,8 |
| 100 lignes | 1 863 | 1 641 | ×1,14 |
| 50 triangles | 3 080 | 2 247 | ×1,37 |
| Une image de jeu en 2D | 17 017 | 3 003 | ×5,7 |
| Une image d'une sphère en 3D | 15 015 | 6 874 | ×2,2 |
| 1 000 `malloc()` et `free()` | 42 442 | 13 814 | ×3,1 |
| `memcpy()` de 64 Ko | 1 668 | 464,5 | ×3,6 |
| `memset()` de 64 Ko | 1 021 | 217,1 | ×4,7 |
| 100 petits `memcpy()` | 50,0 | 27,1 | ×1,85 |
| 20 `sprintf()` | 4 573 | 76,7 | ×60 |
| 768 calculs en `float` | 531,0 | 89,6 | ×5,9 |
| 256 divisions en `float` | 370,1 | 49,6 | ×7,5 |
| 16 `sin()` et `sqrt()` | 643,7 | 26,2 | ×25 |
| 2 s de MP3 | 280 280 | 109 610 | ×2,6 |
| 2 s d'OGG | 340 340 | 129 129 | ×2,6 |
| Image PNG de 320×240 | 18 101 | 5 947 | ×3,0 |
| Image TGA de 320×240 | 94 094 | 4 838 | ×19,4 |
| SDL : voile transparent de 128×128 | 1 378 | 525,5 | ×2,6 |
| SDL : halo de 128×128, transparence par point | 2 022 | 1 610 | ×1,26 |
| SDL : un texte | 464,5 | 112,9 | ×4,1 |
| SDL : 4 sons mélangés | 889,8 | 157,3 | ×5,7 |
| Lire un fichier de 256 Ko | 6 807 | 6 652 | ×1,02 |
| Lire 1 000 fois 16 octets | 976,6 | 665,1 | ×1,47 |

Le simulateur ne compte pas le temps que mettent la carte et le vrai firmware : les deux dernières lignes seront plus longues sur la console. La ligne des 100 petits `memcpy()` va de 23 à 27 µs selon la seule place du code en mémoire (mesuré).

## Annexe B. Refaire les mesures

Tout ce qui a servi aux mesures se trouve dans le dossier [`bench/`](bench/README.md) : le simulateur, les programmes de test et les résultats de référence. Avec Docker, une seule commande suffit :

```sh
bench/run.sh
```

Elle prépare les compilateurs, lance tous les tests avec le SDK d'origine, puis avec celui du dépôt, et compare les résultats à ceux de cette analyse. Il faut compter environ cinq minutes avec quatre cœurs, plus quelques minutes la première fois. Le [guide du banc](bench/README.md) présente les autres commandes : vérification avec QEMU, lancement des exemples du SDK, comparaison des mêmes programmes avec les deux SDK, compilation avec GCC 12.

Les mesures des parties [3.11](#311-accélérer-la-3d) à [3.14](#314-reprendre-tout-le-code-pour-la-vitesse) viennent des petites applications de `bench/apps/`. Pour retrouver leurs valeurs d'avant, il faut les lancer avec le SDK du commit `7760719`, ou `0f2ece1` pour la partie 3.14. Celles des parties [3.15](#315-affiner-lhorloge-et-les-attentes) et [3.16](#316-garder-les-sons-compressés) viennent des tests `clock`, `sdl` et `sound`, et des applications `sdl_attente` et `adpcm_mixer`.

Celles de la partie [3.18](#318-chasser-les-derniers-gains) viennent des applications `libc_petits_blocs`, `ttf_texte`, `sdl_formats`, `mix_fichiers`, `adpcm_mixer`, `mod_it`, `mod_formats`, `mod_fichiers`, `mod_mikmod`, `ogg_deplace`, `ogg_vitesse`, `zlib_gz`, `img_formats`, `sdl_divers`, `sml_touches` et `sml_calcul`. Leurs valeurs d'avant ont été mesurées avec ces mêmes applications, liées au SDK du commit `4302109`.

Celles de la partie [3.19](#319-employer-les-instructions-simd) viennent des tests `display`, `gfx`, `sound` et `sdlmix`, et des applications `sdl_formats`, `sdl_video`, `deux_vitesse`, `mix_voies` et `mod_mikmod`. Leurs valeurs d'avant ont été mesurées de la même façon, avec le SDK du commit `eb20b80`. Un test dont le nom finit par `_nomxu` est le même, lancé avec l'option `-x 1` du simulateur : il se comporte alors comme une console dont le firmware n'a pas mis l'unité MXU en marche. `mxu_codes` contrôle les instructions une par une, et `mxu` ce que répond `mxu_usable()`.

Depuis la quatrième passe, le petit firmware qui lance les applications (`bench/src/firmware.c`) suit le firmware officiel, lu dans ses versions 1.20 et 1.22 : pas du système de 10,01 ms, tâches lancées avec la pile et le registre `gp` que le vrai leur donne, touches relues toutes les 20 ms, neuf fréquences de son et deux buffers, modes d'ouverture des fichiers, mémoire de 15 Mo où `malloc()` parcourt la liste des blocs, cache de données vidé à chaque image et à chaque morceau de son. Le simulateur garde ce que le cache d'instructions a lu, et traduit les adresses inférieures à 0x80000000 comme le processeur. Les mesures de [3.15](#315-affiner-lhorloge-et-les-attentes) et de [3.17](#317-servir-les-émulateurs) viennent des tests `clock`, `string` et `hw`, et des applications `sdl_attente`, `libc_code`, `sml_256`, `sml_touches`, `sml_tlb`, `libc_pile`, `libc_gp` et `libc_gp_256`.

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
| Réservation par `pref 30` | attend la mémoire si la ligne remplacée doit être réécrite (hypothèse) |
| Instructions MXU | résultat disponible après 1 cycle, 2 pour une lecture ou un minimum, 3 pour un produit et 4 vers un registre ordinaire |

## Annexe C. Ce qui n'a pas été analysé

Tout le SDK a été relu, sauf :

- **MP3 :** les couches I et II (`layer12.c` de libmad), seulement essayées ;
- **polices :** les moteurs de FreeType, comparés aux corrections officielles et essayés avec des fichiers abîmés, mais pas relus ligne par ligne ;
- **SDL :** les copies d'images de `SDL_RLEaccel.c` qui n'ont pas été accélérées ;
- **Gemei A330 :** les parties du code qui lui sont réservées.

D'autres parties ont été relues, mais peu essayées :

- **PNG :** l'écriture des images et la lecture au fil de l'arrivée des données (`pngpread.c`) ;
- **musiques :** les formats rares de MikMod, faute de vrais morceaux. Ils ont été essayés avec des fichiers fabriqués, puis abîmés au hasard.

Hors du SDK :

- **Firmware :** il est fourni sans ses sources. Ses versions 1.20 et 1.22 ont été désassemblées et lues pour la quatrième passe : démarrage des applications, tâches, horloges, écran, touches, son, fichiers, mémoire et fréquences. Ce que le chargeur règle avant lui (délais de la mémoire vive, largeur de son bus) reste inconnu, de même que l'émulateur GBA du constructeur, dont seuls le démarrage, le son et le vidage de cache ont été lus.
- **SDK officiel (S2DSDK) :** examiné pour ce qu'il peut apporter au nôtre, pas pour ses performances. DingKit, un autre kit cité sur les forums, est resté introuvable.

## Annexe D. Sources

**Processeur**

- [Manuel de programmation du JZ4740](https://github.com/Ingenic-community/datasheets/blob/main/JZ/4740/JZ4740_pm.pdf) : durée des instructions (section 2.3), DMA (4), horloges (5), RTC (6), compteurs (8), écran (11).
- [Fiche technique du JZ4740](https://github.com/Ingenic-community/datasheets/blob/main/JZ/4740/JZ4740_ds_20110720.pdf) : fréquence prévue de 360 MHz.
- [Manuel du cœur XBurst-1](https://github.com/Ingenic-community/datasheets/blob/main/Core/XBurst1_Core_PM.pdf), sections 6.4 et 6.6.2 : instruction `pref`.
- Instructions MXU : leur durée vient de la section 2.3 du manuel de programmation du JZ4740, et leur liste de l'en-tête du constructeur, déjà dans ce SDK (`include/dingoo/jz_mxu.h`). Ce que fait chacune a été vérifié avec QEMU 8.2.2, dont [`mxu_translate.c`](https://gitlab.com/qemu-project/qemu/-/blob/v8.2.2/target/mips/tcg/mxu_translate.c) cite le manuel du constructeur : *XBurst Instruction Set Architecture, MIPS eXtension/enhanced Unit Programming Manual*, 2 juin 2017. Aucun code n'en a été repris.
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
- Dépôt d'origine du SDK, [issue 64](https://github.com/flatmush/dingoo-sdk/issues/64) (scintillement de SDL) et [issue 60](https://github.com/flatmush/dingoo-sdk/issues/60) (trigonométrie).

**Code et outils**

- [Toolchain GCC 4.1.2](https://storage.googleapis.com/google-code-archive-downloads/v2/code.google.com/dingoo-sdk/mipsel-4.1.2-nopic.tar.bz2), SHA-1 `c07fe5efcd7d3558ae4696148e4fed835b593f77`.
- [compiler-rt, version 3.9](https://github.com/llvm-mirror/compiler-rt/tree/release_39/lib/builtins) : routines flottantes.
- [libfixmath](https://github.com/PetteriAimonen/libfixmath) : `fix16_asin()`, `fix16_acos()`, `fix16_atan()` et `fix16_atan2()`.
- *Hacker's Delight*, de Henry S. Warren : division de `fix16_div()`.
- Format IMA ADPCM : recommandation de l'Interactive Multimedia Association (1992). Le décodeur a été contrôlé avec celui de SoX 14.4.2.
- [Code source de la bibliothèque 3D `fgl`](https://storage.googleapis.com/google-code-archive-source/v2/code.google.com/fgl/source-archive.zip), révision 17, dans l'archive de Google Code (projet `code.google.com/p/fgl`).
- Versions officielles comparées lors de la cinquième passe, prises dans les archives d'Ubuntu avec les correctifs de Debian et d'Ubuntu : SDL 1.2.15, SDL_image 1.2.12, SDL_mixer 1.2.12, SDL_ttf 2.0.11, zlib 1.3.1, libpng 1.2.44 à 1.2.54, FreeType 2.4.12, libmikmod 3.3.11.1, Tremor (libvorbisidec 1.2.1) et libopenmpt 0.8.10.
