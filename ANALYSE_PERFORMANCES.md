# Analyse des performances du SDK Dingoo A320

*Analyse et corrections du 24 au 27 décembre 2026.*

Ce document rassemble tout ce que l'analyse du SDK a révélé, des points majeurs aux simples détails : ses lenteurs, ses bugs et ce que la documentation du processeur nous apprend. Presque toutes les corrections proposées sont maintenant dans le SDK : les exceptions sont en [6.5](#65-limites-connues). Il reste à les essayer sur une console (voir la [partie 10](#10-ce-qui-reste-à-valider-sur-console)).

- **Avant** désigne le SDK d'origine : branche `master`, commit `74c3184`. Les numéros de ligne s'y rapportent.
- **Après** désigne toujours le SDK actuel : branche `v2`.
- Les chemins de fichiers partent de `dingoo_sdk/`.
- L'analyse s'est faite en trois passes. Dans les parties propres aux deux dernières, **Avant** désigne le SDK au début de la passe, numéros de ligne compris :

| Passe | Parties | « Avant » y désigne |
|---|---|---|
| Deuxième : chercher partout les défauts déjà rencontrés | [3.11](#311-accélérer-la-3d), [3.12](#312-accélérer-la-musique-et-les-effets-sonores), [3.13](#313-accélérer-les-images-et-les-textes) et [6.3](#63-trouvés-lors-de-la-deuxième-passe) | branche `v2`, commit `7760719` |
| Troisième : gagner le plus de vitesse possible | [3.14](#314-reprendre-tout-le-code-pour-la-vitesse) et [6.4](#64-trouvés-lors-de-la-troisième-passe) | branche `v2`, commit `0f2ece1` |

Les parties [3.15](#315-affiner-lhorloge-et-les-attentes) et [3.16](#316-garder-les-sons-compressés) ont suivi. Elles se comparent au SDK d'origine.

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

Ce qui freinait les applications n'était ni le compilateur ni ses options, mais le SDK lui-même : il copiait la mémoire octet par octet et dessinait pixel par pixel. Avec les corrections, une image de jeu type se dessine presque six fois plus vite, et les applications prennent deux fois moins de mémoire vive.

Cette image est dessinée avec SML, la bibliothèque maison du SDK (affichage, sprites, son, manette). Elle réunit un fond plein écran, 30 sprites, 40 tuiles, 6 rectangles et 4 lignes de texte.

| Version | Temps processeur par image | Gain |
|---|---:|---:|
| SDK d'origine | 21,4 ms | – |
| SDK corrigé | 3,6 ms | ×5,9 |
| SDK corrigé, avec l'option `DISPLAY_DIRECT` | 2,5 ms | ×8,5 |

À 60 images par seconde, on dispose de 16,7 ms par image. Avant, le dessin seul dépassait cette durée. Il en occupe maintenant moins d'un quart. Avec SDL, une image comparable passe de 10,5 à 3,3 ms (voir [3.8](#38-accélérer-sdl)).

**Principale réserve : rien n'a encore tourné sur une vraie console.** Toutes les durées viennent d'un simulateur.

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
| 3.8 | Accélérer les copies, les mélanges et le mixage de SDL | image de jeu ×3,1, ou ×5,7 avec l'option `SDL_RLEACCEL` |
| 3.9 | Retirer des applications ce qui ne leur sert pas | −52 % de mémoire vive sur l'ensemble des exemples, plus 150 Ko pour certains |
| 3.10 | Ajouter miroir, zoom, transparence et disques à SML, et ranger des fichiers dans le `.app` | nouvelles fonctions |
| 3.11 | Accélérer la 3D | ×2,1 à ×3,8, et 9 Mo de moins pour un modèle animé |
| 3.12 | Accélérer la musique et les effets sonores | musique MOD de 16 voies : 6 % du processeur au lieu de 96 % |
| 3.13 | Accélérer les images et les textes | PNG −41 à −43 %, agrandissement ×4,0 à ×5,0, textes ×1,5 à ×116 |
| 3.14 | Reprendre tout le code pour la vitesse | nouveaux gains partout : 3D −10 à −55 %, OGG −50 %, MP3 −40 %, décors −41 % |
| 3.15 | Affiner l'horloge et les attentes | erreur de 0,06 ms au lieu de 10 ms |
| 3.16 | Garder les sons compressés | quatre fois moins de mémoire vive et de place sur la carte |

L'analyse a aussi révélé plus de 180 bugs, presque tous corrigés (voir la [partie 6](#6-bugs)). Les plus gênants :

- **calculs :** `fix16_atan()`, `fix16_asin()`, `fix16_acos()` et `fix16_atan2()` donnaient des résultats faux ;
- **son :** un WAV stéréo s'arrêtait à la moitié et pouvait bloquer le mixeur pour de bon ;
- **SDL :** l'écran scintillait, une partie du dessin pouvait se perdre, et les jeux qui appellent `SDL_Init(SDL_INIT_EVERYTHING)` ne démarraient pas ;
- **3D :** plusieurs dessins courants faisaient planter l'application ou figeaient la console, et les lignes ne se dessinaient jamais ;
- **dessin :** `display_flip()`, `gfx_rect_draw()`, `gfx_line_draw()` et `gfx_tri_draw()` écrivaient parfois hors du framebuffer ;
- **fichiers :** `open()` effaçait un fichier existant ouvert en écriture seule ;
- **clavier à l'écran :** l'ouvrir changeait des variables du jeu, comme `font` ou `width` ;
- **pthread :** chaque thread écrasait la mémoire de l'application ;
- **mémoire :** `memalign()` pouvait renvoyer un pointeur invalide et, à la fermeture de chaque application, le SDK libérait 256 pointeurs jamais initialisés ;
- **vitesse du processeur :** `cpu_clock_set()` demandait l'arrêt du rafraîchissement de la mémoire vive et pouvait pousser la carte SD au-delà de sa limite (effets réels inconnus).

### Ce qui change pour les applications

Les bibliothèques du SDK sont statiques : il faut recompiler une application pour qu'elle profite des corrections. Le plus souvent, il n'y a rien d'autre à faire. Voici les exceptions.

**Toutes les applications**

| Sujet | Ce qui change | À faire |
|---|---|---|
| Compilation | Plusieurs en-têtes ont changé, et les Makefiles ne recompilent pas toujours ce qui en dépend. | Repartir de zéro : `make clean` avant `make`, pour le SDK comme pour l'application. |
| Makefile de l'application | L'éditeur de liens sait retirer les fonctions inutilisées. | Ajouter `--gc-sections` à `LD_OPTS`, comme dans les exemples. Sans cette option, tout fonctionne, mais l'application reste plus grosse. |
| Écriture de fichiers | Les petites écritures attendent dans un buffer de 512 octets. Si l'application plante, les dernières sont perdues. Une carte pleine n'est parfois signalée qu'à la fin. | Appeler `fflush()` après chaque ligne d'un journal. Vérifier la valeur renvoyée par `fclose()` ou `close()`. |
| `open()` avec `O_WRONLY` | Le contenu du fichier n'est plus effacé. | Ajouter `O_TRUNC` pour partir d'un fichier vide. |
| `strlen()`, `fread()` et `fwrite()` | Elles renvoient un `size_t`, comme le veut la norme C : la valeur n'est jamais négative. | Revoir les tests comme `fread(…) < 0` ou `strlen(texte) - 1 >= 0`. |
| `rand()` | La même graine donne une autre suite de nombres. | Rien, sauf si le jeu retrouve un niveau à partir de sa graine. |
| `puts()` | Elle ajoute le retour à la ligne, comme le veut la norme C. | Retirer celui qui était ajouté à la main. |
| `clock()`, `timer_delta()` et `timer_total()` | L'unité passe d'un millionième à un cent-millième de seconde. | Rien si l'application utilise `CLOCKS_PER_SEC` ou `timer_resolution`. Sinon, remplacer 1 000 000 par ces constantes. |
| Toutes les horloges | Elles avancent en continu, et non plus par pas de 10 ms (voir [3.15](#315-affiner-lhorloge-et-les-attentes)). | Rien, sauf si l'application comptait ces pas. |
| `cpu_clock_set()` | Les fréquences au-delà de 500 MHz sont refusées : c'est la limite du processeur. L'écran et la carte SD gardent à peu près leur vitesse. | Vérifier la valeur renvoyée. |
| `cpm_freq_set()` | Elle règle aussi les pixels de l'écran (`lpclk`) et la carte SD (`mscclk`). Avant, elle ignorait ces deux valeurs. | Y mettre 0 pour garder leur vitesse. |
| `cpm_pll_freq_set()` | Elle attend les valeurs du registre. | Rien si elles viennent de `cpm_pll_freq_calc()`. |
| `sin()`, `exp()`, `pow()` et les autres fonctions mathématiques en `double` | Elles sont plus justes : le dernier chiffre du résultat peut changer. | Rien. |
| Fin d'une application C++ | Les destructeurs passent après les fonctions données à `atexit()`. | Ne pas se servir, dans un destructeur, de ce qu'une de ces fonctions a déjà fermé. |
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
| `SDL_OpenAudio()` | Elle renvoie une erreur si la sortie audio ne s'ouvre pas. Elle agrandit les buffers de moins de 5 ms. | Vérifier la valeur renvoyée. |
| `SDL_LockAudio()` | Elle écarte toujours la fonction audio, mais plus une autre tâche de l'application. | Utiliser un sémaphore entre deux tâches. |
| Images PNG transparentes, `IMG_Load()` | Le bleu devient le premier octet de chaque pixel, ordre que SDL dessine 3 à 6 fois plus vite. | Rien si l'application passe par SDL. Si elle lit elle-même les pixels, suivre les masques de `format`. |
| Images de 32 bits transparentes, dessinées sans conversion | Leurs points opaques sont recopiés tels quels, et non plus mélangés : leur couleur peut changer d'un niveau. | Rien. |
| `IMG_Load()`, `SDL_LoadWAV()` et `Mix_LoadWAV()` | Elles refusent un PNG coupé et certains sons ADPCM abîmés. Avant, elles les complétaient avec un reste de mémoire, ou plantaient. | Vérifier la valeur renvoyée. |
| `Mix_SetPosition()` | Un angle négatif est à gauche. | Retirer le signe ajouté pour compenser. |
| `Mix_Playing()` et `Mix_ChannelFinished()` | Une voie arrêtée ne paraît plus jouer. La fin d'un son n'est annoncée qu'une fois. | Rien. |

**3D, musique et polices**

| Sujet | Ce qui change | À faire |
|---|---|---|
| Modèles 3D | `vert_data` vaut `NULL` pour un modèle lu dans un fichier : ses sommets restent compacts en mémoire. | Ne pas lire ce champ. |
| Images 3D | Quelques pixels diffèrent, car le tracé et les sinus sont plus justes. | Rien. |
| `fgl_disable(FGL_DEPTH_WRITE)` | Elle renvoie `false`. Avant, elle coupait aussi le test de profondeur. | Appeler `fgl_disable(FGL_DEPTH_TEST)` pour l'ancien effet. |
| Musiques MOD, S3M, XM et IT avec SDL_mixer | Le son change très légèrement (voir [3.12](#312-accélérer-la-musique-et-les-effets-sonores)). | Rien. |
| Musiques MOD, S3M et XM avec modplay | Une trentaine d'effets suivent maintenant les programmes d'origine. Les voies de bruitage sont rendues à chaque chargement. | Demander de nouveau ces voies après chaque chargement. |
| OGG d'une seule page (sons courts) | Ils s'arrêtent à la durée annoncée, 2 à 17 ms plus tôt. | Rien. |
| Polices variables | Elles gardent leur style par défaut : `FT_Set_Var_Design_Coordinates()` et ses voisines renvoient une erreur. | Fournir un fichier par style. |

Neuf nouveautés sont facultatives :

- l'affichage sans recopie, `DISPLAY_DIRECT` (voir [3.6](#36-afficher-sans-recopier-limage)) ;
- le miroir, le zoom, la transparence et les disques (voir [3.10](#310-ajouter-des-fonctions-du-sdk-officiel)) ;
- les fichiers rangés dans le `.app` (voir [3.10](#310-ajouter-des-fonctions-du-sdk-officiel)) ;
- les fonctions `float`, comme `sinf()` et `sqrtf()` (voir [3.3](#33-accélérer-les-nombres-flottants)) ;
- le réglage du délai du son, `sound_buffer_size_set()` (voir la [partie 4](#4-gains-secondaires)) ;
- les sons de 8, 24 ou 32 bits, ou d'une autre fréquence que 48 000 Hz ;
- les sons et les musiques compressés en IMA ADPCM (voir [3.16](#316-garder-les-sons-compressés)) ;
- le décodage MP3 directement en 16 bits, `mad_synth_frame_s16()` (voir [3.5](#35-activer-madd-dans-libmad)) ;
- les threads et les mutex de `pthread.h`. Cet en-tête explique comment ils se partagent le processeur et ce qui n'existe pas.

## 2. Méthode et fiabilité

### 2.1 Mesures

- Le code du SDK a été compilé avec la toolchain officielle (GCC 4.1.2) et les options de ses Makefiles.
- Il a ensuite tourné dans `mipsim`, un simulateur écrit pour cette analyse et conservé dans le dossier [`bench/`](bench/README.md). Celui-ci compte les cycles d'après le manuel du JZ4740 : durée des instructions, caches, prédiction de branchement.
- Chaque test est lancé deux fois : avec le SDK d'origine, puis avec le SDK corrigé.
- Les 115 programmes de test que QEMU peut lancer y donnent les mêmes résultats (pixels, sons, textes). Cela valide les calculs, pas les durées.
- Soixante-deux petites applications vérifient les corrections faites depuis la deuxième passe et mesurent leurs gains. Elles sont compilées comme de vraies applications, puis lancées par un petit programme qui joue le rôle du firmware. La plupart échouaient avant : résultat faux, plantage, blocage ou refus de compiler.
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

Les fonctions réécrites ont été comparées au résultat exact, ou à une version simple et lente écrite pour l'occasion. Il n'y a aucun écart, sauf les arrondis chiffrés en [3.3](#33-accélérer-les-nombres-flottants), [3.5](#35-activer-madd-dans-libmad), [3.7](#37-réécrire-fix16_sqrt-et-fix16_sin), [3.8](#38-accélérer-sdl), [3.12](#312-accélérer-la-musique-et-les-effets-sonores), [3.14](#314-reprendre-tout-le-code-pour-la-vitesse) et [6.5](#65-limites-connues) :

| Domaine | Essais |
|---|---|
| Mémoire et textes | environ 1 500 essais au hasard pour chacune des vingt fonctions, puis 78 592 sur les petites tailles et tous les alignements |
| Dessin | 1 800 dessins au hasard, puis 86 229 autour des bords exacts d'une petite image, et 34 560 pour les nouvelles fonctions |
| Affichage | 528 images : tous les formats, plusieurs tailles, tous les retournements et filtres |
| SDL | 14 sortes de copies d'images, toutes les conversions entre 14 formats, 5 formats vidéo, 200 dessins avec et sans RLE, 3 584 mélanges de sons |
| Son | 6 180 mixages et 12 sortes de sons joués |
| ADPCM | les 256 octets possibles pour chacun des 89 pas du décodeur (113 920 essais), 600 blocs lus en morceaux au hasard, deux vrais fichiers |
| Horloge | 800 000 lectures pendant que le compteur tourne, puis 6 216 où il avance juste après une instruction précise |
| Virgule fixe | plus de 200 millions de divisions, toutes les racines carrées possibles et 411 775 angles sur un tour |
| Nombres flottants | 60 528 calculs, comparés à la norme IEEE 754, jusqu'à 70 millions de valeurs pour chaque fonction `float` de libm et 13 millions pour chaque fonction `double` |
| MP3 et OGG | 9 sortes de trames MP3, 6 sortes de flux OGG et toutes les tailles de transformée |
| `sprintf()` | 18 734 textes, comparés à ceux de Linux |
| Fichiers et images | 12 000 opérations sur fichiers, 8 sortes d'images TGA et 236 fichiers rangés dans un `.app` |
| Dates | chaque jour de 1902 à 2037 |
| 3D | 100 dessins au hasard de chaque sorte, dans l'image et bien au-delà |
| Musique | 40 effets de MOD, S3M et XM, suivis tick par tick |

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

Enfin, la troisième passe a comparé chaque fonction réécrite à la version précédente, sur des données au hasard. Ces essais ne sont pas non plus dans `bench/` :

| Domaine | Essais |
|---|---|
| Nombres flottants | 282 millions de calculs |
| Virgule fixe | toutes les racines carrées et 600 millions d'autres calculs |
| Bibliothèque C | 4,8 millions d'opérations sur fichiers, 28 millions d'appels à `sprintf()`, 40 millions de textes lus et 400 000 tris |
| Copies d'images de SDL | 440 000 |
| Compression | 18 000 séries de données décompressées et 28 000 compressées |
| Images et textes | 14 000 images PNG, 8 700 autres fichiers d'images et 35 000 lignes de texte |
| OGG aux en-têtes abîmés au hasard | 7 200 fichiers |

### 2.2 Niveaux de preuve

| Mention | Signification |
|---|---|
| Mesuré | Nombre de cycles ou d'appels relevé dans le simulateur |
| Exécuté | Comportement constaté en faisant tourner le code du SDK |
| Lu | Constat tiré de la lecture du code ou de la documentation, sans exécution |
| Déduit | Conclusion logique qui reste à confirmer |

### 2.3 Limites

- **Mémoire vive.** Sa vitesse réelle est la plus grande inconnue. Le simulateur suppose 40 cycles pour charger une ligne de cache et 36 pour la réécrire. Selon l'hypothèse retenue, le gain sur l'image type va de ×3,9 à ×8,3, ou de ×5,6 à ×11,2 avec `DISPLAY_DIRECT`.
- **Instructions `pref 30` et `pref 4`.** Elles sont documentées pour ce processeur, mais leur effet n'a pas été mesuré sur console. Sans `pref 4`, l'image type prendrait 4,2 ms au lieu de 3,6, ou 2,9 au lieu de 2,5 avec `DISPLAY_DIRECT`. Sans les deux, elle prendrait 5,2 et 3,4 ms.
- **Image type.** Elle est artificielle. Le gain porte sur le dessin, pas sur la logique du jeu.
- **Audio.** Les décodeurs ont été mesurés sur deux secondes de son stéréo à 44,1 kHz.
- **Gemei A330.** Cette console, équipée d'un autre processeur (CC1800, de type ARM), partage une partie du code. Les neuf bibliothèques prévues pour elle se compilent (347 fichiers), et les fonctions mémoire ont été essayées en version ARM, sans erreur. L'assembleur de la troisième passe ne sert qu'au Dingoo : la Gemei garde une version en C de chaque fonction. Aucune durée n'a été mesurée pour son processeur.

## 3. Améliorations prioritaires

### 3.1 Copier et remplir la mémoire par mots

**Avant.** Au lancement de chaque application, `dl_patch()` remplace les fonctions `memcpy` et `memset` du firmware par celles du SDK (`src/libc/entry_point.c:141`). Or ces dernières traitaient un octet à la fois (`src/libc/string.c:261` et `:337`), ce qui coûte 4 à 6 cycles par octet. `memmove`, `memcmp` et `strlen` avaient le même défaut. SDL était touchée elle aussi, car `SDL_memcpy` n'est qu'un autre nom de `memcpy`.

**Correction.** `memcpy` et `memset` alignent la destination, puis traitent huit mots par tour de boucle. Si la source n'est pas alignée, les instructions `lwl` et `lwr` s'en chargent. `memmove`, `memcmp` et `strlen` travaillent aussi par mots. Depuis la troisième passe, ces fonctions et celles des textes (`strcpy`, `strcmp`, `strchr`…) sont écrites en assembleur, dans `src/libc/mips32_string.S`. `string.c` garde leur version en C pour les autres processeurs.

À partir de 512 octets, deux instructions évitent en plus d'attendre la mémoire vive :

- `pref 30` réserve chaque ligne de cache avant de l'écrire : le processeur ne lit plus en mémoire des données qu'il va écraser ;
- `pref 4`, dans `memcpy`, charge la suite de la source pendant que la copie continue.

**Gain mesuré**, en cycles :

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| `memcpy`, une image (153 600 octets) | 1 305 842 | 356 717 | ×3,7 |
| `memcpy`, 4 096 octets en cache | 24 688 | 2 868 | ×8,6 |
| `memset`, une image | 806 683 | 160 804 | ×5,0 |
| `memset`, 4 096 octets en cache | 16 457 | 1 538 | ×10,7 |
| Copie SDL opaque, 320×240 | 1 314 848 | 362 098 | ×3,6 |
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
| Fond 320×240 | `src/sml/graphics.c:785` | 3 236 108 | 357 702 | ×9,0 |
| Tuile 32×32 | `src/sml/graphics.c:785` | 38 969 | 3 981 | ×9,8 |
| Sprite 32×32, en forme de disque | `src/sml/sprite.c:258` | 45 032 | 4 398 | ×10,2 |
| Rectangle plein 100×50 | `src/sml/graphics.c:541` | 86 028 | 8 364 | ×10,3 |
| Contour de rectangle 100×50 | `src/sml/graphics.c:511` | 5 021 | 1 011 | ×5,0 |
| Triangle plein de 100×100 | `src/sml/graphics.c:771` | 21 090 | 12 255 | ×1,7 |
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

**Sortie en 16 bits.** `mad_synth_frame()` donne des valeurs de 32 bits, que l'application doit encore arrondir, borner et entrelacer. La nouvelle fonction `mad_synth_frame_s16()` écrit directement ce qu'attend la sortie audio : la synthèse d'une trame passe de 178 722 à 194 952 cycles, conversion comprise.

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

**Correction.** La racine carrée part d'une approximation, la précise en une étape (méthode de Newton), puis la corrige avec le reste exact. Le sinus vient d'une table de 1 025 valeurs (4 Ko), avec interpolation.

**Gain mesuré :**

| Fonction | Gain | Précision |
|---|---:|---|
| `fix16_sqrt()` | ×11,5 | résultat exact pour toutes les valeurs positives |
| `fix16_sin()`, nouveaux angles | ×6,3 | erreur maximale ramenée de 409 à 1 (en 1/65 536), de −π à π |
| `fix16_sin()`, angles déjà calculés | ×1,9 | idem |

### 3.8 Accélérer SDL

**Avant.** SDL copiait et mélangeait les pixels un par un (`src/SDL/src/video/SDL_blit_N.c:2158`, par exemple). Or une valeur lue en mémoire ne peut servir que quatre cycles plus tard : le processeur attendait à chaque pixel. L'option `SDL_RLEACCEL` pouvait même ralentir le dessin. Pour afficher un sprite tiré d'une planche, SDL parcourait toutes les lignes situées au-dessus (`src/SDL/src/video/SDL_RLEaccel.c:839`).

**Correction.** Les copies en 16 bits lisent plusieurs pixels d'avance, puis les écrivent sans branchement. Une image dont on ne dessine que de petites parties n'utilise plus le RLE. Le remplissage et le mixage ont été réécrits eux aussi. La troisième passe a étendu ce travail aux images de 8, 24 et 32 bits, aux conversions et à la vidéo (voir [3.14](#314-reprendre-tout-le-code-pour-la-vitesse)).

**Gain mesuré**, en cycles :

| Opération | Avant | Après | Gain |
|---|---:|---:|---:|
| Image de jeu | 3 516 018 | 1 117 250 | ×3,1 |
| Image de jeu avec `SDL_RLEACCEL`, fond décalé d'un pixel | 6 345 904 | 1 119 474 | ×5,7 |
| Sprite 32×32 transparent | 12 222 | 5 762 | ×2,1 |
| Sprite 32×32 translucide | 23 944 | 16 208 | ×1,5 |
| Sprite 32×32 transparent et translucide | 106 598 | 18 323 | ×5,8 |
| `SDL_MixAudio()`, 500 valeurs au volume maximal | 17 120 | 3 918 | ×4,4 |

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

**Gain mesuré** sur la mémoire occupée au chargement, en octets :

| Exemple | Avant | Après | Gain |
|---|---:|---:|---:|
| `sml_sprite_demo` | 85 596 | 48 996 | −43 % |
| `sml_audio_demo` | 192 020 | 49 348 | −74 % |
| `smlgui_keyboard` | 133 004 | 51 708 | −61 % |
| `sdl_hello_world` | 401 692 | 165 720 | −59 % |
| `SDLPong` | 1 210 088 | 768 472 | −37 % |
| `fgl_cube_demo` | 276 404 | 83 088 | −70 % |
| Ensemble des 20 exemples | 4 667 784 | 2 230 088 | −52 % |

Les 150 Ko du lancement s'ajoutaient à ces chiffres. Neuf exemples sur vingt les économisent : ceux qui utilisent `fgl` ou SDL, ceux qui n'affichent rien, et `zaxxon_hello_world`, qui écrit directement dans la mémoire de l'écran. Les autres en ont besoin pour dessiner, sauf avec `DISPLAY_DIRECT` (voir [3.6](#36-afficher-sans-recopier-limage)).

Les fichiers `.app` perdent 37 % au total. L'[annexe A.8](#a8-mémoire-occupée-par-les-exemples) donne le détail.

**Points de vigilance.**

- Une application qui a son propre Makefile doit ajouter `--gc-sections` à `LD_OPTS`.
- Cette option retire aussi les fonctions que seul le firmware appelle. Le script `src/dingoo/dingoo.xn` garde donc celles des fichiers `.sim` : `GetFileType()`, `GetDefaultPath()` et `GetModuleName()`.
- La fonction audio donnée à SDL planterait si elle utilisait plus de 64 Ko de pile. Le décodage OGG en prend 23. La taille se règle dans `src/SDL/src/audio/dingoo/dingoo_sound.h`.

### 3.10 Ajouter des fonctions du SDK officiel

**Avant.** Le SDK officiel de la console, S2DSDK, proposait des fonctions qui manquaient ici. Il ne contient aucune licence, seulement un copyright de China Chip : nous en avons donc repris les idées et le format des fichiers, mais pas le code.

**Dessin.** SML sait maintenant dessiner avec un miroir, une autre taille ou de la transparence. En cycles :

| Fonctions | Dessin mesuré | Image | Sprite en forme de disque |
|---|---|---:|---:|
| `gfx_tex_draw_flip()` et `sprite_draw_flip()` | Miroir, 32×32 | 4 740 | 4 934 |
| `gfx_tex_draw_scaled()` et `sprite_draw_scaled()` | Zoom, de 32×32 à 64×64 | 25 023 | 31 975 |
| `gfx_tex_draw_alpha()` et `sprite_draw_alpha()` | Transparence de 128 sur 255, 32×32 | 9 320 | 9 578 |
| Les mêmes | Autre transparence, 32×32 | 15 144 | 13 954 |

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

**Correction.** SDL_mixer utilise le mélangeur habituel de MikMod, avec interpolation. Le panoramique et la distance se calculent avec des entiers. `modplay`, l'autre lecteur de musiques du SDK, ne charge plus chaque fichier deux fois. Depuis la troisième passe, les boucles qui mélangent les voies sont en assembleur dans MikMod, `modplay`, SML et SDL.

**Gain mesuré**, pour une seconde de son stéréo à 44,1 kHz :

| Travail | Cycles, avant | Après | Part du processeur, avant | Après | Gain |
|---|---:|---:|---:|---:|---:|
| Morceau de 4 voies | 88 065 980 | 7 636 415 | 26,2 % | 2,3 % | ×11,6 |
| Morceau de 8 voies | 165 891 270 | 11 930 836 | 49,4 % | 3,6 % | ×13,9 |
| Morceau de 16 voies | 321 378 029 | 20 838 068 | 95,6 % | 6,2 % | ×15,4 |
| `test.mod`, le morceau de `modplay_demo` | 40 735 130 | 5 003 498 | 12,1 % | 1,5 % | ×8,2 |

Le mélange de 4 voies avec panoramique est dix fois plus rapide : 144 049 cycles pour 1 024 échantillons, au lieu de 1 491 040. Et `modplay` charge `test.mod` deux fois plus vite : 2 843 413 cycles au lieu de 6 526 854.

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
| Dessin d'un PNG transparent 32×32, sans conversion | 157 866 | 36 561 | ×4,3 |
| Dix lignes de texte, premier affichage | 7 763 004 | 5 055 155 | ×1,5 |
| Dix lignes de texte avec `TTF_SetFontStyle()` | 22 345 995 | 192 284 | ×116 |
| Dix lignes de texte avec des caractères après 255 | 6 050 377 | 119 686 | ×50,6 |
| `SDL_SoftStretch()`, de 160×120 à 320×240 | 1 398 911 | 283 077 | ×5,0 |
| `SDL_SoftStretch()`, de 256×224 à 320×240 | 1 553 822 | 387 511 | ×4,0 |
| `SDL_SoftStretch()`, de 320×200 à 320×240 | 1 643 013 | 376 879 | ×4,3 |
| `SDL_LoadBMP()`, 320×240 en 16 couleurs | 6 950 339 | 683 712 | ×10,2 |
| `SDL_LoadBMP()`, 320×240 en 2 couleurs | 3 584 816 | 458 147 | ×7,8 |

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
| SML | Décor en tuiles de 16×16, fixe | 729 869 | 428 657 | −41 % |
| SML | Le même, qui défile | 752 893 | 655 529 | −13 % |
| SML | Dix triangles de 100 pixels | 250 249 | 204 026 | −18 % |
| SDL | Décor en tuiles de 16×16, fixe | 814 513 | 476 613 | −41 % |
| SDL | Le même, qui défile | 849 148 | 711 186 | −16 % |
| SDL | 30 images transparentes 16×16 en 32 bits | 495 198 | 186 054 | −62 % |
| SDL | `SDL_DisplayFormat()`, image 320×240 en 24 bits | 5 268 925 | 811 064 | −85 % |
| SDL | Vidéo YV12 en plein écran | 2 388 459 | 1 307 154 | −45 % |
| Images | `IMG_Load()`, PNG 320×240 en 24 bits | 12 442 701 | 7 568 626 | −39 % |
| Images | `IMG_Load()`, PNG 320×240 en 256 couleurs | 3 397 543 | 2 195 826 | −35 % |
| Images | TGA 320×240, avec SML | 4 025 347 | 1 643 786 | −59 % |
| Textes | SDL_ttf, 20 lettres déjà vues | 38 403 | 24 949 | −35 % |
| Son | MP3 à 128 kbit/s, par trame | 791 208 | 471 410 | −40 % |
| Son | OGG, par échantillon stéréo | 958 | 478 | −50 % |
| Son | `modplay`, 4 voies, une seconde à 44,1 kHz | 4 170 471 | 2 642 064 | −37 % |
| Son | MikMod, 16 voies, une seconde à 44,1 kHz | 30 662 026 | 20 838 068 | −32 % |
| Son | Mixeur de SML, 8 sons de 8 bits à 22 050 Hz | 1 132 918 | 470 684 | −58 % |
| Bibliothèque C | `sprintf()` avec `"%d"` | 908 | 332 | −63 % |
| Bibliothèque C | `fgets()`, 4 000 octets | 158 772 | 44 530 | −72 % |
| Bibliothèque C | `qsort()`, 1 000 entiers | 551 852 | 398 926 | −28 % |
| Compression | `uncompress()`, 200 Ko | 4 010 952 | 2 616 996 | −35 % |
| Calculs | `sin()` et `sinf()` | 2 737 et 204 | 338 et 88 | −88 % et −57 % |

Le gain dépend de la taille des dessins. Avec SML, dessiner des rectangles de 10×10 ne va pas plus vite, mais ceux de 100×50 demandent 37 % de temps en moins.

**Exactitude.** Les images, les sons et les textes sont les mêmes au bit près, sauf trois choses : ce que les bugs de la partie [6.4](#64-trouvés-lors-de-la-troisième-passe) faussaient, les points opaques de certaines images transparentes de 32 bits, et le dernier chiffre des fonctions mathématiques. Dans les deux derniers cas, le résultat est plus juste.

**Points de vigilance.**

- Un petit dessin répété sans cesse au même endroit est plus lent qu'après la deuxième passe (voir [3.2](#32-dessiner-par-lignes)).
- 33 fichiers de FDLIBM ont quitté `src/libm/`, car les nouvelles fonctions les remplacent. Ils restent dans l'historique Git.
- Chaque police ouverte avec SDL_ttf prend 1,5 Ko de plus. Le chargement d'un PNG demande 1 Ko de pile de plus.
- Les applications, elles, ne sont pas compilées avec `-mtune=r4000`. Cette option aide le code qui lit beaucoup la mémoire, mais elle ralentit de 6 à 8 % celui qui multiplie beaucoup : il faut mesurer avant de l'adopter.

### 3.15 Affiner l'horloge et les attentes

**Avant.** Toutes les horloges du SDK avançaient par pas de 10 ms : `clock()`, `timer_delta()`, `timer_total()`, `gettimeofday()`, `GetTickCount()` et `SDL_GetTicks()`. Or, à 60 images par seconde, une image dure 16,7 ms. Un jeu qui mesure le temps écoulé trouvait donc tantôt 10 ms, tantôt 20 : ses mouvements étaient irréguliers, même quand il tenait la cadence. Quant à `SDL_Delay()`, elle pouvait rendre la main 10 ms trop tôt.

**Correction.** Le pas de 10 ms vient d'un compteur du processeur, qui repart de zéro chaque fois. Les horloges le lisent maintenant aussi (`_ticks_get()`, dans `src/libc/time.c`), pour savoir où en est le pas en cours. À la première lecture, le SDK le cherche parmi les huit compteurs, d'après leurs réglages. S'il ne le trouve pas, l'heure avance par pas de 10 ms, comme avant. `SDL_Delay()` consulte cette horloge et attend ce qui manque.

**Gain mesuré**, avec un compteur réglé comme dans les programmes du constructeur :

| Mesure | Avant | Après |
|---|---:|---:|
| Plus grande erreur de l'heure | 10 ms | 0,06 ms |
| Jeu à 60 images par seconde : écart moyen entre le début d'une image et le moment prévu | 4,3 ms | 0,03 ms |
| Erreur de `SDL_Delay()` | jusqu'à 10 ms de moins | de 1 ms de moins à 1,8 ms de plus |
| Un appel à `clock()` | 103 cycles | 217 cycles |
| Un appel à `gettimeofday()` | 140 cycles | 235 cycles |
| Un appel à `SDL_GetTicks()` | 1 612 cycles | 243 cycles |

**Exactitude.** L'horloge ne revient jamais en arrière, même si le compteur repart de zéro pendant sa lecture : cet instant a été placé après chacune des instructions de la fonction.

**Points de vigilance.**

- **À confirmer sur console :** on ne sait pas comment le firmware règle ce compteur. SDL compte depuis toujours 10,01 ms par pas, ce que donne justement le réglage des programmes du constructeur : c'est bon signe (déduit). Pour vérifier, afficher plusieurs fois `clock()` : si le résultat est toujours un multiple de 1 000, l'heure avance encore par pas de 10 ms.
- Sans ce compteur, `SDL_Delay()` peut encore rendre la main jusqu'à 10 ms trop tôt, comme avant.
- Une application qui lit l'heure prend 1,1 Ko de plus.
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
| Huit bruitages mono à 22 050 Hz, avec SML | 3,1 % du processeur | 3,9 % |
| Un son stéréo à 44,1 kHz, avec SML | 0,5 % | 1,0 % |
| Une musique stéréo à 44,1 kHz, avec SDL_mixer | 0,4 % | 1,0 % |

L'attente de la carte n'est pas comptée. Ce format convient surtout aux bruitages. Il peut aussi servir pour la musique quand le processeur manque : un OGG en prend 6,3 % et un MP3 5,4 %, mais leurs fichiers sont environ trois fois plus petits.

**Exactitude.** Les fichiers faits par ffmpeg et par SoX donnent exactement les mêmes valeurs que SoX. Avec un son de 16 bits qui contient ces valeurs, SML et SDL_mixer produisent le même résultat, à toutes les fréquences essayées. Un fichier coupé est joué jusqu'à la coupure.

**Points de vigilance.**

- La compression ajoute un léger bruit de fond : mieux vaut écouter le résultat avant de l'adopter.
- Le premier son ADPCM joué avec SML réserve 8 Ko jusqu'à `sound_term()`, et une musique de SDL_mixer 7 Ko.
- Le code du décodeur ajoute 2,9 Ko à toute application qui joue des sons avec SML, et 2,5 Ko avec SDL_mixer.
- Les bruitages de SDL_mixer (`Mix_LoadWAV()`) acceptaient déjà ce format, mais ils sont décodés au chargement : leur taille en mémoire ne change pas.
- L'ADPCM de Microsoft est un autre format, que `wav_load()` et les musiques de SDL_mixer refusent toujours.

## 4. Gains secondaires

Tous sont appliqués. Sauf mention contraire, les effets sont mesurés.

| Sujet | Avant | Après | Effet |
|---|---|---|---|
| Mixeur audio, `src/sml/sound.c:66` | Relisait ses variables globales à chaque valeur traitée | Les garde dans des variables locales | 8 voies stéréo : 2,0 % du processeur au lieu de 5,1 % |
| Décodage OGG (Tremor), `src/tremor/misc.h:53` | `MULT32` passait par une union de 64 bits | Deux instructions suffisent : `mult` et `mfhi`. La troisième passe a aussi réécrit les transformées et la lecture des codes | −61 %, son identique au bit près |
| `memmove`, `memcmp` et `strlen` | Octet par octet | Par mots | ×9,4, ×7,3 et ×2,8 |
| `fix16_div()` | Division en 64 bits | Instruction `divu` | ×3,0, avec un résultat arrondi au plus proche |
| `sprintf()` et sa famille, `src/libc/snprintf.c:238` | Plusieurs allocations par appel, nombres à virgule calculés en `double` | Une seule lecture du format, sans allocation, avec des entiers | `"%d"` : 332 cycles au lieu de 5 822 ; `"%.2f"` : 985 au lieu de 45 469 |
| `malloc()` et `free()`, `src/libc/malloc.c` | Recherche découpée en plusieurs fonctions, et une table de 4 Ko toujours réservée pour `memalign()` | Une seule boucle, et une table créée au premier besoin | jusqu'à ×1,6 |
| `SDL_GetTicks()` | Formule en `double` | En entiers | 243 cycles au lieu de 1 612, avec une horloge plus fine (voir [3.15](#315-affiner-lhorloge-et-les-attentes)) |
| `fgetc()` et `fgets()`, `src/libc/stdio.c:543` | Deux appels au firmware par caractère lu | Buffer de lecture de 512 octets | 17 appels au lieu de 8 001 pour lire 4 000 octets, ×4,9 et ×12,5 en temps processeur |
| Mise à jour d'une partie de l'écran avec SDL | Pixels recopiés un par un | Lignes entières | ×11,3 pour une zone de 100×100 |
| Étirement filtré, `src/sml/display.c:89` | Table de 64 Ko | Calcul sans table | ×4,0 |
| Tables de `src/sml/fixmath.c` | 96 Ko, soit six fois le cache de données du processeur | 4 Ko | Les autres données restent en cache plus longtemps (déduit) |
| Délai du son, `src/sml/sound.c:26` | Trois buffers de 43 ms : plus d'un dixième de seconde de retard possible | `sound_buffer_size_set()` peut les réduire à 21 ms | Meilleure réactivité, à essayer sur console |
| `dma_wait()`, `src/jz4740/dma.c:24` | Attendait par pas de 10 ms | Surveille d'abord le transfert pendant environ 2 ms | 1 ms au lieu de 10 pour un transfert de 1 ms |
| Enregistrement d'un TGA quand la mémoire est presque pleine | Écrivait par petits morceaux | Écrit par paquets | 42 appels au firmware au lieu de 6 013 |
| Écriture de fichiers, `src/libc/stdio.c` | Au moins un appel au firmware par écriture, même d'un seul octet | Buffer d'écriture de 512 octets | 10 appels au lieu de 4 098 pour 4 096 `fputc()`, et 33 au lieu de 1 002 pour 1 000 lignes de texte |
| `qsort()`, `src/libc/uclibc_qsort.c` | Échangeait les éléments octet par octet | Par mots | ×2,1 pour 1 000 entiers, ×2,6 pour 1 000 structures de 24 octets |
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
- **Numéros de voie.** Certaines fonctions de SDL_mixer ne vérifient pas le numéro reçu, comme dans la version d'origine.
- **Effets rares de `modplay`.** E3x, E41, Uxy et Lxx sont absents. X1x, X2x, 1xx, 2xx, Qxy et Rxy ne suivent pas exactement les programmes d'origine d'une ligne à l'autre.
- **Fichiers abîmés.** Un MP2 abîmé peut faire lire 4 Ko après son buffer, sans effet attendu.

**Bibliothèque C, C++ et threads**

- **Fonctions absentes.** `scanf()`, `fscanf()`, `freopen()`, `tmpfile()` et `system()` n'existent pas. En C++, `<iostream>` et `<sstream>` non plus.
- **`new` sans `<new>`.** Un fichier qui n'inclut pas cet en-tête lance encore le constructeur quand la mémoire manque. L'option `-fcheck-new` de GCC l'évite.
- **pthread.** Les conditions, les clés, les attributs et `pthread_once()` n'existent pas. L'en-tête le précise.
- **Deux tâches dans un même fichier.** Aucune ligne n'est perdue, mais l'ordre de deux lignes peut très rarement changer.
- **`sscanf()` sur la Gemei A330.** Cette console utilise une ancienne version aux nombreux défauts. Par exemple, `sscanf("abc", "%d")` renvoie 1.
- **zlib.** Après une erreur de données, `inflateMark()` peut donner une position différente de celle de la version d'origine. Rien dans le SDK n'utilise cette fonction.

**Outils et code inachevé**

- **`fgl_image`.** Les images compressées, les palettes de 16 couleurs ou moins et les changements de taille restent faux. Cette bibliothèque n'est pas installée.
- **`asm_disassemble()`** ignore encore quelques instructions, comme `lwl` ou `clz`.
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
| Instruction `pref` | Elle est documentée pour le cœur XBurst-1, celui du JZ4740. `pref 30` réserve une ligne de cache sans lire la mémoire. Les autres variantes, comme `pref 4`, chargent une ligne en avance sans bloquer le processeur. | Les copies s'en servent (voir [3.1](#31-copier-et-remplir-la-mémoire-par-mots)), et presque toutes les boucles d'image et de son depuis la troisième passe. |
| Vitesse de la mémoire vive | D'après les chronogrammes du manuel, lire ou écrire une ligne de cache prend 10 à 15 cycles de mémoire. Si la mémoire tourne au tiers de la fréquence du processeur, cela fait 30 à 45 cycles de ce dernier (déduit). | L'hypothèse du simulateur, 40 et 36 cycles, est donc réaliste. |
| Fréquence | Le processeur est prévu pour 360 MHz, mais la console démarre à 336 MHz. Son horloge interne ne doit pas dépasser 500 MHz. | `cpu_clock_set(360000000)` apporte 7 % sans dépasser la fréquence prévue. Au-delà de 500 MHz, la fonction refuse. |
| Horloges, mémoire et DMA | Les registres ont des limites et un mode d'emploi précis. | Une quinzaine de bugs corrigés (voir le tableau « Matériel » en [6.1](#61-confirmés-par-lexécution)) |
| Horloge temps réel (RTC) | Elle tient un compteur de secondes. | `time()` la lit. |
| Compteurs matériels (TCU) | Ils peuvent avancer 12 millions de fois par seconde. Dans les programmes du constructeur, le premier donne le rythme du système. | Toutes les horloges lisent celui du système (voir [3.15](#315-affiner-lhorloge-et-les-attentes)). |
| Mesure des cycles (PMON) | Un registre interne sait compter les cycles, les instructions et les défauts de cache. Il est documenté pour le JZ4750, un processeur voisin. | Rien encore. S'il existe sur le JZ4740, il permettrait des mesures très précises sur console. |

Le reste ne concerne pas le SDK : le guide des cartes et les notes d'application traitent de l'alimentation, des quartz et du codec audio. Aucun de ces documents ne décrit les instructions MXU du JZ4740.

## 9. Pistes restantes

Trois réglages feraient encore gagner du temps, mais chacun a une contrepartie. C'est un choix à faire :

| Réglage | Gain | Contrepartie |
|---|---|---|
| Lancer les applications à 360 MHz | 7 % de puissance en plus partout (calculé) | L'autonomie baisse sans doute un peu. C'est la fréquence prévue par le constructeur. |
| Garder le fichier de police entier en mémoire avec SDL_ttf | 18 % de temps en moins pour les 20 premières lettres | 58 Ko de mémoire vive pour la police de `SDLPong` |
| Ne plus contrôler les données des PNG (CRC) | 7 à 11 % de temps en moins | Un fichier abîmé pourrait s'afficher de travers au lieu d'être refusé |

Les autres pistes demandent plus de travail :

- **Instructions MXU.** Le processeur sait traiter plusieurs pixels ou échantillons à la fois (SIMD). Le SDK fournit un en-tête (`include/dingoo/jz_mxu.h`) et un script qui traduit ces instructions (`lib/mxu_as`), mais ne s'en sert nulle part. C'est la piste la plus prometteuse pour la transparence, le mixage et les filtres, car le code ordinaire n'a plus beaucoup de marge. Le simulateur ne connaît pas ces instructions.
- **DMA en arrière-plan.** Maintenant que `dma_copy()` fonctionne, les grosses copies pourraient se faire pendant que le processeur calcule autre chose.
- **Overclocking.** L'exemple `sml_overclock` propose 336, 360, 400 et 430 MHz. Au-delà de 360 MHz, le processeur sort de ses spécifications : ce choix joue sur la stabilité et l'autonomie, il doit donc revenir à l'utilisateur. La mémoire suit : avec ces quatre réglages, elle tourne au tiers de la fréquence du processeur, soit de 112 à 143 MHz.
- **3D : profondeur par blocs.** Retenir la profondeur maximale de chaque bloc de 16 pixels permettrait d'écarter d'un coup ceux qui sont cachés. Le modèle animé y gagnerait environ 20 % (estimé).
- **Images SDL à convertir.** SDL dessine maintenant vite les images qui ne sont pas au format de l'écran. Mais une image convertie avec `SDL_DisplayFormat()` reste deux fois plus rapide : 89 922 cycles au lieu de 186 054 pour 30 images de 16×16.
- **IPU.** Cette unité matérielle redimensionne les images, mais n'accepte que du YUV en entrée et ne peut pas agrandir plus de deux fois. Elle servirait à la vidéo, pas aux jeux.

## 10. Ce qui reste à valider sur console

Dans l'ordre conseillé :

| À essayer | Pourquoi | Ce qu'il faut voir |
|---|---|---|
| 1. Une application simple, recompilée | Le code de lancement est nouveau. Les fonctions mémoire et les instructions `pref 30` et `pref 4` servent partout, souvent en assembleur. | Image et son intacts. Sinon, voir les deux conseils sous ce tableau. |
| 2. `sml_resource_demo` | Ce SDK n'a jamais lu de fichiers rangés dans un `.app`. | Trois chars, un soleil et du texte, puis un son avec A. L'écran devient rouge si un fichier n'a pas pu être lu. |
| 3. `tga_viewer.sim` | Le firmware appelle lui-même trois de ses fonctions. | Une image TGA s'ouvre depuis le menu de la console |
| 4. `sml_overclock` | `cpu_clock_set()` règle désormais vraiment la mémoire vive, l'écran et la carte SD. Au pire, la console se fige jusqu'à son redémarrage (déduit). | Image stable, aucun blocage après plusieurs minutes à chaque fréquence, et fichiers toujours lisibles |
| 5. `DISPLAY_DIRECT` | On ignore si le firmware alterne deux buffers. | Aucun scintillement |
| 6. `sml_mixer_demo`, puis `sound_buffer_size_set(1024)` | Le mixeur a été réécrit, et un buffer court laisse moins de marge. | Son complet, sans craquement |
| 7. Une application SDL avec du son | La pile du son est deux fois plus petite. | Aucun plantage après plusieurs minutes |
| 8. `time()` | La lecture de l'horloge matérielle vient du manuel. | La même heure que dans le menu de la console |
| 9. `dma_copy()` | Rien dans le SDK ne s'en sert, surtout vers l'écran. | Copie juste, sans gêner le son |
| 10. Les quatre exemples 3D | La bibliothèque a été corrigée, et les triangles sont tracés en assembleur. | Mêmes objets qu'avant, sans pixel égaré sur les bords |
| 11. `modplay_demo`, puis des musiques MOD, OGG et MP3 | Les mélangeurs et les décodeurs ont été en grande partie réécrits. | Musique juste, sans craquement |
| 12. Écrire un fichier pendant qu'un son joue | Le buffer d'écriture coupe brièvement les interruptions, avec deux fonctions du système que ce SDK n'avait jamais appelées. | Fichier complet, aucun blocage |
| 13. Une application SDL en 160×120 avec `SDL_DOUBLEBUF`, qui appelle `SDL_Quit()` puis de nouveau `SDL_Init()` | La première passe coupait l'image, et la console se figeait au second `SDL_Init()`. | Image entière et centrée, aucun blocage |
| 14. `testthread` | Les threads ont été réécrits, et leurs piles sont données dans le bon sens. | Les tâches démarrent, s'arrêtent, et l'on peut quitter |
| 15. `SDLPong` | Il réunit une image PNG, une police et des bruitages, dont le code vient de changer. | Images, textes et sons corrects |
| 16. Afficher `clock()` à chaque image pendant une minute | L'horloge lit un compteur du processeur, sans savoir comment le firmware le règle. | Des valeurs qui ne reculent jamais et ne sont pas toutes des multiples de 1 000. Sinon, l'horloge avance encore par pas de 10 ms. |
| 17. Un bruitage et une musique en IMA ADPCM | Le décodeur est nouveau. | Même son qu'en 16 bits, sans craquement |

En cas de problème avec la première application :

- si elle ne démarre pas, y déclarer `void* g_pGameDecodeBuf;` et remettre l'ancien `lib/dingoo.o` (commit `74c3184`) avant de la recompiler ;
- si l'image ou le son sont abîmés, recompiler les bibliothèques sans `pref 30` ni `pref 4` et comparer. Le SDK entier a été essayé ainsi au simulateur : les images et les sons sont les mêmes. Dans `dingoo_sdk/`, avec `DINGOO_SDK` défini :

```sh
make install_extra_libs CC="mipsel-linux-gcc -DNO_PREF30 -DNO_PREF4" CPP="mipsel-linux-g++ -DNO_PREF30 -DNO_PREF4"
```

Une petite application pourrait enchaîner ces essais et afficher les durées. Elle reste à écrire. Si l'horloge avance encore par pas de 10 ms (essai 16), il faudra répéter chaque opération pendant plusieurs secondes, puis calculer une moyenne.

## Annexe A. Mesures détaillées

Sauf mention contraire, les valeurs sont en cycles.

### A.1 Fonctions mémoire

| Opération | Avant | Après | Gain | Après, sans `pref 30` |
|---|---:|---:|---:|---:|
| `memcpy`, 153 600 octets hors cache | 1 305 842 | 356 717 | ×3,7 | 593 970 |
| `memcpy`, 4 096 octets en cache | 24 688 | 2 868 | ×8,6 | 2 603 |
| `memcpy`, 640 octets en cache | 3 952 | 560 | ×7,1 | 511 |
| `memcpy`, 640 octets, source décalée de 2 | 3 911 | 776 | ×5,0 | 727 |
| `memcpy`, 32 octets | 304 | 189 | ×1,6 | 187 |
| `memcpy`, 8 octets | 163 | 128 | ×1,3 | 128 |
| `memset`, 153 600 octets hors cache | 806 683 | 160 804 | ×5,0 | 351 989 |
| `memset`, 4 096 octets en cache | 16 457 | 1 538 | ×10,7 | 1 403 |
| `memmove` vers l'arrière, 4 096 octets | 32 884 | 3 495 | ×9,4 | 3 495 |
| `memcmp`, 1 024 octets égaux | 11 374 | 1 563 | ×7,3 | 1 563 |
| `strlen`, 200 caractères | 1 472 | 517 | ×2,8 | 517 |

Sans `pref 30`, `memcpy` se passe aussi de `pref 4`.

### A.2 Image type

| Version | Cycles | Temps à 336 MHz | Gain |
|---|---:|---:|---:|
| Avant | 7 195 286 | 21,4 ms | – |
| Après | 1 215 712 | 3,6 ms | ×5,9 |
| Après, sans `pref 4` | 1 394 981 | 4,2 ms | ×5,2 |
| Après, sans `pref 30` ni `pref 4` | 1 745 037 | 5,2 ms | ×4,1 |
| Après, avec `DISPLAY_DIRECT` | 850 723 | 2,5 ms | ×8,5 |
| Après, avec `DISPLAY_DIRECT`, sans `pref 4` | 988 695 | 2,9 ms | ×7,3 |
| Après, avec `DISPLAY_DIRECT`, sans `pref 30` ni `pref 4` | 1 146 443 | 3,4 ms | ×6,3 |

Le gain dépend de la vitesse supposée de la mémoire vive :

| Chargement et réécriture d'une ligne de cache | Avant | Après | Gain | Après, avec `DISPLAY_DIRECT` | Gain |
|---|---:|---:|---:|---:|---:|
| 0 cycle (mémoire instantanée) | 6 156 311 | 557 156 | ×11,0 | 456 254 | ×13,5 |
| 25 et 20 cycles | 6 802 718 | 822 308 | ×8,3 | 606 139 | ×11,2 |
| 40 et 36 cycles (hypothèse retenue) | 7 195 286 | 1 215 712 | ×5,9 | 850 723 | ×8,5 |
| 60 et 50 cycles | 7 762 821 | 1 709 758 | ×4,5 | 1 181 518 | ×6,6 |
| 80 et 60 cycles | 8 327 767 | 2 153 027 | ×3,9 | 1 480 727 | ×5,6 |

Les fonctions qui pèsent le plus :

- avant : `gfx_tex_draw()` 68,7 %, `gfx_point_draw()` 13,1 %, `display_flip()` 8,4 %, `sprite_draw()` 6,8 %, `gfx_font_print()` 2,0 % ;
- après : `memcpy` 59,9 %, `gfx_tex_draw()` 19,8 %, `sprite_draw()` 14,5 %, `gfx_font_print()` 3,4 %, remplissage des rectangles 1,1 %.

### A.3 Son

| Décodage OGG | Cycles par échantillon stéréo | Part du processeur |
|---|---:|---:|
| Avant | 1 228 | 16,1 % |
| Après | 478 | 6,3 % |
| Après, compilé avec `-O3` | 475 | 6,2 % |
| Après, compilé avec GCC 12 et `-O2` | 475 | 6,2 % |
| Après, compilé avec GCC 12 et `-O3` | 472 | 6,2 % |

| Mixeur, pour un buffer de 43 ms | Avant | Après | Gain | Part du processeur, après |
|---|---:|---:|---:|---:|
| 1 voie stéréo | 67 917 | 11 493 | ×5,9 | 0,1 % |
| 8 voies stéréo | 731 398 | 283 685 | ×2,6 | 2,0 % |
| 8 voies mono | 722 343 | 279 638 | ×2,6 | 1,9 % |
| 8 voies mono, en 8 bits à 22 050 Hz | refusé | 470 684 | – | 3,3 % |
| 8 voies mono, en 16 bits à 22 050 Hz | refusé | 447 538 | – | 3,1 % |
| 8 voies stéréo, en 8 bits à 44 100 Hz | refusé | 640 028 | – | 4,4 % |
| 8 voies stéréo, en 16 bits à 44 100 Hz | refusé | 580 154 | – | 4,0 % |
| 1 voie mono, en ADPCM à 22 050 Hz | refusé | 75 546 | – | 0,5 % |
| 8 voies mono, en ADPCM à 22 050 Hz | refusé | 554 381 | – | 3,9 % |
| 1 voie stéréo, en ADPCM à 44 100 Hz | refusé | 148 537 | – | 1,0 % |

Les sons de 16 bits à 48 000 Hz restent donc les moins coûteux. Tous les autres sont convertis pendant le mixage.

| Musique WAV avec SDL_mixer, pour 1 000 échantillons | En 16 bits | En ADPCM |
|---|---:|---:|
| Mono, à 22 050 Hz | 16 378 | 39 079 |
| Stéréo, à 44 100 Hz | 28 804 | 76 713 |

Les fonctions qui pèsent le plus dans chaque décodeur :

| Décodeur | Avant | Après |
|---|---|---|
| MP3 | `synth_full` 44,1 %, `III_decode` 19,4 %, `dct32` 13,5 %, `III_imdct_l` 10,9 % | `synth_full` 30,2 %, `dct32` 14,7 %, `III_huffdecode` 11,5 %, `dctIV` 9,9 % |
| OGG | `mdct_backward` 45,3 %, `vorbis_book_decodevv_add` 11,2 %, fenêtrage 7,0 % | `mdct_backward_half` 33,3 %, `vorbis_book_decodevv_add` 12,4 %, `_overlap_16` 8,4 % |

### A.4 Virgule fixe

| Fonction, pour 1 024 appels | Avant | Après | Gain |
|---|---:|---:|---:|
| `fix16_mul()` | 23 699 | 23 700 | aucun |
| `fix16_div()` | 206 485 | 68 120 | ×3,0 |
| `fix16_sin()`, nouveaux angles | 304 275 | 48 511 | ×6,3 |
| `fix16_sin()`, 32 angles répétés | 70 802 | 37 995 | ×1,9 |
| `fix16_sqrt()`, nouvelles valeurs | 1 007 113 | 87 903 | ×11,5 |
| `fix16_atan2()` | faux | 185 410 | – |
| `fix16_asin()` | faux | 339 715 | – |

### A.5 Compilateur et options, sur l'image type

| Compilateur et options | Avant | Après | Après, avec `DISPLAY_DIRECT` | `graphics.o` avant, en octets | `graphics.o` après, en octets |
|---|---:|---:|---:|---:|---:|
| GCC 4.1.2, `-O2 -mtune=r4000` (réglage actuel du SDK) | 6 959 859 | 1 216 552 | 851 487 | 10 832 | 17 728 |
| GCC 4.1.2, `-O2` | 7 195 330 | 1 216 227 | 851 189 | 11 120 | 17 968 |
| GCC 4.1.2, `-O3` (réglage d'origine) | 7 195 246 | 1 214 988 | 849 943 | 12 080 | 24 480 |
| GCC 4.1.2, `-O3 -mtune=4kc` | 7 195 246 | 1 214 988 | 849 943 | 12 080 | 24 480 |
| GCC 4.1.2, `-O3 -funroll-loops` | 7 214 292 | 1 306 098 | 941 053 | 19 328 | 60 816 |
| GCC 4.1.2, `-Os` | 6 902 667 | 1 313 441 | 948 397 | 9 856 | 15 648 |
| GCC 12, `-O2` | 6 397 369 | 1 245 942 | 880 858 | 10 472 | 16 552 |
| GCC 12, `-O2 -mtune=4kc` | 6 392 647 | 1 246 748 | 881 585 | 10 392 | 16 472 |
| GCC 12, `-O3` | 6 619 832 | 1 223 895 | 858 781 | 14 456 | 23 064 |

Ces durées diffèrent un peu de celles du tableau A.2, car les fonctions ne sont pas aux mêmes adresses. Après, `graphics.o` contient aussi les nouvelles fonctions : l'éditeur de liens retire celles dont l'application ne se sert pas.

### A.6 SDL, `malloc` et `sprintf`

| Opération SDL | Avant | Après | Gain |
|---|---:|---:|---:|
| Copie opaque, 320×240 | 1 314 848 | 362 098 | ×3,6 |
| Remplissage, 200×100 | 95 777 | 43 563 | ×2,2 |
| `SDL_UpdateRects()`, zone de 100×100 | 891 831 | 79 477 | ×11,3 |
| `SDL_Flip()`, avec `SDL_DOUBLEBUF` | 19 766 | 20 101 | aucun |
| `SDL_Flip()`, sans `SDL_DOUBLEBUF` | 19 766, mais l'écran scintille | 384 772 | – |
| `SDL_MixAudio()`, 500 valeurs, volume maximal | 17 120 | 3 918 | ×4,4 |
| `SDL_MixAudio()`, 500 valeurs, volume de 90 sur 128 | 17 120 | 5 943 | ×2,9 |

| Copie d'un sprite de 32×32 avec SDL | Avant | Après | Gain |
|---|---:|---:|---:|
| 8 bits, opaque | 13 612 | 9 034 | ×1,5 |
| 8 bits, transparente | 15 205 | 9 654 | ×1,6 |
| 8 bits, translucide | 80 738 | 43 838 | ×1,8 |
| 8 bits, transparente et translucide | 68 412 | 36 933 | ×1,9 |
| 16 bits, opaque | 13 350 | 4 901 | ×2,7 |
| 16 bits, transparente | 12 222 | 5 762 | ×2,1 |
| 16 bits, transparente, RLE | 12 003 | 5 350 | ×2,2 |
| 16 bits, translucide | 23 944 | 16 208 | ×1,5 |
| 16 bits, transparente et translucide | 106 598 | 18 323 | ×5,8 |
| 16 bits, transparente et translucide, RLE | 21 400 | 14 179 | ×1,5 |
| 32 bits, opaque | 15 619 | 15 531 | aucun |
| 32 bits, transparente | 57 344 | 19 807 | ×2,9 |
| 32 bits, transparence propre à chaque pixel | 25 915 | 20 740 | ×1,2 |
| 32 bits, transparence propre à chaque pixel, RLE | 22 455 | 18 535 | ×1,2 |

| Image de jeu SDL | Avant | Après | Avant, avec `SDL_RLEACCEL` | Après, avec `SDL_RLEACCEL` |
|---|---:|---:|---:|---:|
| Fond de 320×240 | 1 312 517 | 358 459 | 1 312 399 | 358 918 |
| 40 tuiles 16×16 | 209 300 | 64 326 | 209 368 | 64 515 |
| 30 sprites 32×32 transparents | 543 992 | 288 036 | 2 775 261 | 288 573 |
| 10 sprites 32×32 transparents et translucides | 1 123 281 | 199 740 | 850 276 | 200 203 |
| 8 images 32×32 de 32 bits | 273 492 | 164 945 | 1 145 283 | 165 065 |
| 24 lettres 8×8 de 8 bits | 53 435 | 41 742 | 53 315 | 42 198 |
| Image complète | 3 516 018 | 1 117 250 | 6 345 904 | 1 119 474 |

Avec `SDL_RLEACCEL`, le fond est aussi décalé d'un pixel en mémoire : cela ne ralentit plus sa copie.

| Blocs déjà en mémoire | 0 | 100 | 1 000 | 5 000 |
|---|---:|---:|---:|---:|
| Une allocation et une libération, avant | 153 | 178 | 335 | 1 306 |
| Une allocation et une libération, après | 95 | 114 | 230 | 1 276 |

| Appel à `sprintf` | Avant | Après | Gain |
|---|---:|---:|---:|
| `"%d"` | 5 822 | 332 | ×17,5 |
| Ligne de score avec deux nombres | 11 410 | 623 | ×18,3 |
| `"%.2f"` | 45 469 | 985 | ×46,2 |

### A.7 Affichage et fichiers

| `display_flip()`, selon l'image | Avant | Après |
|---|---:|---:|
| 320×240, RGB565 | 605 502 | 367 033 |
| 320×240, RGB565, avec `DISPLAY_DIRECT` | – | 2 892 |
| 160×120 agrandie | 1 104 602 | 331 857 |
| 256×240 agrandie | 1 220 935 | 727 353 |
| 160×120 agrandie, avec filtre | 8 145 280 | 2 035 531 |
| 640×480 réduite, avec filtre | faux | 1 919 803 |
| Retournée (`DISPLAY_HFLIP`) | aucun affichage | 727 901 |
| Tournée (`DISPLAY_ROTATE`) | aucun affichage | 677 268 |
| Palette de 256 couleurs (CLUT8) | faux | 626 762 |
| Palette de 256 couleurs, 160×120 agrandie | faux | 472 253 |
| RGBA5551 | non mesuré | 749 123 |
| RGB888 | faux | 1 220 820 |
| RGBA8888 | faux | 1 106 309 |

| Lecture de 4 000 octets | Avant | Après | Appels au firmware, avant | Appels au firmware, après |
|---|---:|---:|---:|---:|
| `fgetc()` | 586 393 | 120 733 | 8 001 | 17 |
| `fgets()` | 557 185 | 44 530 | 8 001 | 17 |
| `fread()` de 2 octets | 318 378 | 106 550 | 4 001 | 17 |
| `fread()` de 4 000 octets | 35 267 | 7 947 | 2 | 2 |

Ces durées ne comptent presque rien pour le firmware : sur console, c'est surtout le nombre d'appels qui compte (déduit).

### A.8 Mémoire occupée par les exemples

Au chargement, en octets : code, données et variables. Ces valeurs viennent de `mipsel-linux-size`, lancé sur le fichier `.elf` de chaque exemple. La mémoire demandée par `malloc()` n'est pas comptée, pas même les 153 600 octets que le SDK d'origine réservait au lancement. SDL demande maintenant 68 Ko de cette façon quand le son est ouvert.

| Exemple | Mémoire vive, avant | Après | Gain | Fichier `.app`, avant | Après | Gain |
|---|---:|---:|---:|---:|---:|---:|
| `AstroLander` | 244 292 | 112 184 | −54 % | 121 552 | 91 552 | −25 % |
| `ListDirectory` | 82 556 | 44 032 | −47 % | 83 056 | 48 512 | −42 % |
| `MineSweeper` | 88 796 | 53 348 | −40 % | 89 520 | 58 048 | −35 % |
| `SDLPong` | 1 210 088 | 768 472 | −36 % | 1 063 952 | 762 880 | −28 % |
| `fgl_cube_demo` | 276 404 | 83 088 | −70 % | 178 752 | 87 808 | −51 % |
| `fgl_model_demo` | 277 236 | 87 536 | −68 % | 179 584 | 92 256 | −49 % |
| `fgl_sphere_demo` | 276 148 | 83 832 | −70 % | 178 496 | 88 480 | −50 % |
| `fgl_sprite_demo` | 274 804 | 81 264 | −70 % | 177 152 | 85 984 | −51 % |
| `modplay_demo` | 250 712 | 100 052 | −60 % | 142 816 | 94 464 | −34 % |
| `posix_readdir` | 69 572 | 28 100 | −60 % | 70 320 | 32 928 | −53 % |
| `printf_replacement` | 68 260 | 26 788 | −61 % | 69 264 | 31 872 | −54 % |
| `sdl_hello_world` | 401 692 | 165 720 | −59 % | 258 656 | 162 912 | −37 % |
| `sml_audio_demo` | 192 020 | 49 348 | −74 % | 94 416 | 54 048 | −43 % |
| `sml_mixer_demo` | 221 268 | 82 024 | −63 % | 98 736 | 61 600 | −38 % |
| `sml_overclock` | 93 804 | 54 444 | −42 % | 94 560 | 59 136 | −37 % |
| `sml_sprite_demo` | 85 596 | 48 996 | −43 % | 86 352 | 53 728 | −38 % |
| `smlgui_keyboard` | 133 004 | 51 708 | −61 % | 133 680 | 56 352 | −58 % |
| `testthread` | 161 020 | 120 820 | −25 % | 128 992 | 92 768 | −28 % |
| `tga_viewer_sim` | 130 876 | 94 640 | −28 % | 131 200 | 98 944 | −25 % |
| `zaxxon_hello_world` | 129 636 | 93 692 | −28 % | 130 768 | 98 848 | −24 % |
| Ensemble | 4 667 784 | 2 230 088 | −52 % | 3 511 824 | 2 213 120 | −37 % |

Pour `tga_viewer_sim`, il s'agit d'un fichier `.sim`. `sml_resource_demo` est un nouvel exemple : il n'a pas d'équivalent dans le SDK d'origine.

## Annexe B. Refaire les mesures

Tout ce qui a servi aux mesures se trouve dans le dossier [`bench/`](bench/README.md) : le simulateur, les programmes de test et les résultats de référence. Avec Docker, une seule commande suffit :

```sh
bench/run.sh
```

Elle prépare les compilateurs, lance tous les tests avec le SDK d'origine, puis avec celui du dépôt, et compare les résultats à ceux de cette analyse. Il faut compter environ trois minutes avec quatre cœurs, plus quelques minutes la première fois. Le [guide du banc](bench/README.md) présente les autres commandes : vérification avec QEMU, lancement des exemples du SDK, compilation avec GCC 12.

Les mesures des parties [3.11](#311-accélérer-la-3d) à [3.14](#314-reprendre-tout-le-code-pour-la-vitesse) viennent des petites applications de `bench/apps/`. Pour retrouver leurs valeurs d'avant, il faut les lancer avec le SDK du commit `7760719`, ou `0f2ece1` pour la partie 3.14. Celles des parties [3.15](#315-affiner-lhorloge-et-les-attentes) et [3.16](#316-garder-les-sons-compressés) viennent des tests `clock`, `sdl` et `sound`, et des applications `sdl_attente` et `adpcm_mixer`.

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

Tout le SDK a été relu, sauf :

- **PNG :** l'écriture des images et la lecture de leurs informations (`png.c`, `pngset.c`, `pngget.c` et `pngpread.c` de libpng) ;
- **MP3 :** les couches I et II (`layer12.c` de libmad), seulement essayées ;
- **polices :** les moteurs de FreeType ;
- **SDL :** les copies d'images de `SDL_RLEaccel.c` qui n'ont pas été accélérées ;
- **musiques :** les formats rares de MikMod, seulement essayés avec des fichiers coupés ou abîmés (sans fichiers abîmés pour 669, IMF, STX, ULT et UNI) ;
- **Gemei A330 :** les parties du code qui lui sont réservées.

Hors du SDK :

- **Firmware :** il est fourni sans ses sources.
- **SDK officiel (S2DSDK) :** examiné pour ce qu'il peut apporter au nôtre, pas pour ses performances. DingKit, un autre kit cité sur les forums, est resté introuvable.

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
