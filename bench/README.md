# Banc de mesure

Ce dossier permet de refaire les mesures et les essais de l'[analyse des performances](../ANALYSE_PERFORMANCES.md). Il suffit d'avoir Docker.

```sh
./run.sh              # tous les tests, exemples et petites applications compris, puis comparaison avec reference/
./run.sh gfx sound    # quelques tests seulement, avec leurs résultats
./run.sh qemu         # vérifie que QEMU calcule la même chose que le simulateur
./run.sh sdk          # compile tout le SDK, puis lance l'application de test de ses auteurs, les 21 exemples et les petites applications
./run.sh origine      # compile les exemples du SDK d'origine avec chacun des deux SDK, sans rien y changer, et les compare
./run.sh vitesse      # la même chose avec un programme de vitesse, et prépare les .app à lancer sur la console
./run.sh gcc12        # compile les bibliothèques C du SDK avec GCC 12 et affiche ce qui bloque
./run.sh clean        # vide build/
```

La première fois, le script prépare une image Docker d'environ 900 Mo, avec les deux compilateurs. Ensuite, tous les tests prennent une dizaine de minutes avec quatre cœurs.

La plupart des tests sont lancés deux fois : « avant », avec le SDK d'origine, puis « après », avec celui du dépôt. Chacun est compilé avec les options de ses propres Makefiles. Le script va chercher le SDK d'origine dans l'historique Git (commit `74c3184`).

Le SDK du dépôt est monté en lecture seule : les tests ne peuvent pas le modifier. Les résultats vont dans `build/out/`, que Git ignore.

## Lire les résultats

Les lignes `ROW` donnent les durées : `ROW|mesure|avant|après|rapport`. Elles sont en cycles ; à 336 MHz, une milliseconde en compte 336 000.

Les autres lignes donnent le résultat des vérifications. Quand il change d'un SDK à l'autre, il y a deux lignes, qui commencent par `avant :` et `apres :`.

Les petites applications n'ont pas de version « avant ». Chaque vérification y finit par `ok`, ou par `FAUX` suivi de la valeur obtenue. Le petit firmware ajoute ensuite trois lignes : les images, les sons et les fichiers, puis la mémoire, enfin `fin normale` ou le premier problème rencontré.

Sans modification du SDK, les résultats doivent être identiques à ceux de `reference/`. Après une modification, `./run.sh` affiche chaque ligne qui a changé. Un simple déplacement du code en mémoire peut faire varier une durée de quelques pour cent.

Seul `opt_O3_unroll` peut différer sans raison : avec `-funroll-loops`, GCC 4.1.2 ne produit pas toujours le même code. Il suffit alors de recompiler, après `./run.sh clean`.

Avec le SDK d'origine, les tests `bugs_sqrt`, `bugs_mixer` et `trig` finissent exprès sur `instruction budget exceeded` : ils montrent des boucles sans fin.

Pour adopter les nouveaux résultats comme références, après un `./run.sh` complet : `cp build/out/*.txt reference/`.

## Comparer les deux SDK

`./run.sh origine` et `./run.sh vitesse` opposent le SDK d'origine, compilé en entier lui aussi, et celui du dépôt sur des programmes complets. À deux, elles prennent quelques minutes avec quatre cœurs. `./run.sh` seul ne les lance pas. L'annexe A.9 de l'analyse présente leurs résultats.

- **`origine`** compile les 20 exemples du SDK d'origine avec leurs propres Makefiles, sans rien y changer. Elle donne pour chacun les cycles d'une image et ceux du lancement, la mémoire et la taille du `.app`. Les cycles sont ceux de l'application et du SDK : le firmware et les attentes n'y sont pas.
- **`vitesse`** compile `vitesse/main.c`, qui chronomètre trente opérations avec la seule horloge du système, celle dont dispose aussi une vraie console. Dans le simulateur, les essais sont raccourcis. Les versions complètes, à copier sur la console, sont `build/vitesse/vitesse_master.app` et `build/vitesse/vitesse_v2.app`.

`./run.sh vitesse` prépare aussi treize programmes de contrôle pour la console, dans `build/vitesse/`. Ils affichent leur rapport et l'écrivent dans un fichier du même nom, en `.txt`. Une version plus courte des six premiers tourne dans le simulateur :

| Programme | Ce qu'il contrôle | Source | Référence |
|---|---|---|---|
| `essai_simd.app` | Les instructions SIMD du processeur. Il reprend le test `mxu_codes`, instruction par instruction, puis compare les images et les sons que font SML et SDL avec elles et sans elles | `vitesse/simd.c` | `simd.txt` |
| `essai_memoire.app` | La mémoire que `malloc()` prend avant et après l'application, et dans trois zones des variables du firmware : il ne doit rien y écrire. Il mesure ensuite ce que coûte la mémoire vive, avec et sans sa mise en veille, et un changement de page. Enfin, il montre pendant deux secondes l'image de l'écran depuis un autre endroit | `vitesse/memoire.c` | `memoire.txt` |
| `essai_grande.app` | La même chose, pour une application chargée plus bas en mémoire (`lib/dingoo-large.xn`) | `vitesse/memoire.c` | `grande.txt` |
| `essai_divers.app` | L'horloge, la carte, le DMA, les caches, la table des adresses, le débit du son et les tâches | `vitesse/divers.c` | `divers.txt` |
| `essai_frequence.app` | Les fréquences du processeur, de 336 à 432 MHz, avec une image, un son et des fichiers | `vitesse/frequence.c` | `frequence.txt` |
| `essai_endurance.app` | Toute la mémoire, relue sans cesse pendant que des sons jouent et que des images défilent | `vitesse/endurance.c` | `endurance.txt` |
| `essai_images.app` | Dix-sept images à juger à l'œil, puis les touches | `vitesse/images.c` | – |
| `essai_sons.app` | Quatorze sons et musiques à juger à l'oreille | `vitesse/sons.c` | – |
| `essai_polices.app` | Les polices des menus de la console : leur contenu, la durée de leur lecture, puis des textes dans neuf langues, à juger à l'œil | `vitesse/polices.c` | – |
| `essai_banc.app` | Soixante-quatre petites applications, tirées de `apps/` et réunies en une seule. Elle note chaque application avant de la lancer : si la console se fige, la relancer suffit pour passer à la suivante | `vitesse/banc.c` et `vitesse/banc.sh` | – |
| `essai_coupure.app` | Ce que la carte garde quand la console redémarre avant qu'un fichier soit fermé. À lancer deux fois | `vitesse/coupure.c` | – |
| `plante.app` et `plante_en_jeu.app` | L'écran d'erreur, au lancement puis pendant un jeu | `vitesse/plante.c` | – |

Les trois premiers savent voir une erreur (mesuré). Avec un simulateur où une instruction a été rendue fausse exprès, `essai_simd` donne son nom et les images qu'elle abîme. Avec un petit firmware qui écrit exprès une valeur dans cette mémoire, les deux autres donnent son adresse.

Une application de `apps/` peut entrer dans `essai_banc.app` si elle ne s'adresse au simulateur que par `src/bench.h` : ses appels y sont remplacés par ceux de `vitesse/banc.c`. Ce qui dépend du petit firmware s'y met sous `if(ALONE)`, faux dans ce programme. Entre deux applications, `clean()` remet comme au début ce qu'elles peuvent laisser derrière elles : fonctions du firmware détournées, son, fonctions données à SDL_mixer, image où l'on dessine, réglages de la 3D. La variable `BATCH` du `Makefile` donne leur liste.

La partie 10 de l'analyse dit comment se servir de tous ces programmes.

## Tests

| Tests | Contenu | Parties de l'analyse |
|---|---|---|
| `string`, `string_nopref30` | Fonctions mémoire | 3.1, 3.17 et A.1 |
| `string_all`, `string_cache` | Fonctions de mémoire et de texte, comparées à des versions simples sur des données au hasard, puis grandes copies | 2.1, 3.1, 3.14 et 3.30 |
| `sizes` | Fonctions mémoire : petites tailles et alignements | 2.1 et 3.1 |
| `gfx`, `gfx_nopref30`, `gfx_32bit` | Fonctions de dessin | 3.2 |
| `edges`, `edges_32bit`, `clip`, `bugs3` | Fonctions de dessin : bords exacts de l'image et débordements | 2.1 et 6.1 |
| `effects`, `effects_32bit` | Miroir, zoom, transparence, cercles et disques | 3.10 |
| `display` | `display_flip()` : formats, tailles, retournements et filtres, puis des images d'émulateurs. Chaque image est donnée entière, puis par paquets de lignes | 3.19, 3.22, 3.26, 4, 6.1 et A.7 |
| `zones`, `display_cache` | La même chose avec `DISPLAY_SIZE()` : une image qui n'occupe qu'une partie de l'écran. Puis les images de 8 bits lissées, dont la palette change en cours de route, et les images tournées. `zones` donne aussi la durée de chaque taille d'image des émulateurs | 3.22 et 3.26 |
| `playstation` | Les images de la PlayStation et de l'arcade, de 256 à 640 points de large, dans tous les formats d'au moins 8 bits par point : tous les points, puis les durées | 3.22 et 6.10 |
| `scale` | Agrandissements et réductions de `sml/scale.h` : images de 160 à 640 points de large, d'un coup, par paquets de lignes et ligne par ligne, puis de grandes images qui gardent leur largeur et toutes les autres largeurs | 3.22, 3.26, 3.30 et 6.10 |
| `mxu_codes` | Les instructions SIMD de `dingoo/mxu.h`, une par une, sur des valeurs au hasard | 2.1 et 3.19 |
| `blend` | Transparence de `dingoo/fastblit.h` : tous les niveaux et toutes les longueurs de ligne | 2.1 et 3.19 |
| `frame`, `frame_*` | Image type, profil, effet de la vitesse de la mémoire | 3.2 et A.2 |
| `opt_*` | Image type avec d'autres options de compilation (`opt_O2_r4000` est le réglage du SDK) ou GCC 12 | 5 et A.5 |
| `float`, `float2`, `float_ieee` | Nombres flottants, comparés à la norme IEEE 754 | 3.3 |
| `libm` | Fonctions mathématiques : durée | 3.3 et 3.14 |
| `float_all`, `double_all` | Fonctions mathématiques : précision, sur 70 millions de valeurs `float` et 13 millions de valeurs `double` | 2.1 et 3.3 |
| `tga`, `stdio` | Images TGA et lecture de fichiers | 3.4, 4 et 6.1 |
| `resource` | Fichiers rangés dans l'application | 3.10 |
| `mad`, `mad_*`, `ogg`, `ogg_*` | Décodage MP3 et OGG | 3.5, 3.14, 4, 6.1 et A.3 |
| `fixmath`, `fixmath2`, `trig` | Virgule fixe | 3.7, 6.1 et A.4 |
| `fix_all` | Virgule fixe : toutes les racines carrées possibles, tous les angles d'un tour | 2.1 et 3.7 |
| `sound`, `play`, `wav`, `adpcm`, `bugs_mixer` | Mixeur, sortie audio, fichiers WAV et sons ADPCM | 3.14, 3.16, 3.19, 4, 6.1 et A.3 |
| `stream` | Son en flux : quatorze fréquences, comparées à une conversion exacte, et chaque état de la file d'attente | 3.21 |
| `sdl`, `slcd` | SDL : copies, remplissage, horloge et pilote vidéo | 3.1, 3.15, 4, 6.1 et A.6 |
| `sdlblit`, `sdlrle`, `sdlmix` | SDL : pixels de chaque sorte de copie, surfaces RLE et mélange des sons, comparés au résultat exact | 3.8, 3.19 et A.6 |
| `sdlgame`, `sdlgame_rle` | Image de jeu dessinée avec SDL, sans et avec l'option `SDL_RLEACCEL` | 3.8 et A.6 |
| `printf`, `printf_linux`, `fprintf` | Textes de `sprintf`, comparés à ceux de Linux, et longs textes de `fprintf` | 6.1 |
| `misc`, `malloc` | `malloc` et `sprintf` | 4, 6.1 et A.6 |
| `malloc_add` | `malloc()` avec une deuxième zone de mémoire : 12 000 opérations au hasard, puis 6 000 petits blocs | 3.20 |
| `time` | Heure, date et durées | 6.1 et 6.6 |
| `clock` | Horloge plus fine : le compteur que lance le SDK, lu pendant qu'il tourne, puis arrêté ou repris par l'application, et les attentes | 3.15 |
| `hw` | Fréquences du processeur, de la mémoire, des pixels et de la carte SD, retour au réglage du firmware, et DMA | 3.17, 6.1, 6.6 et 8 |
| `bugs`, `bugs2`, `bugs_sqrt`, `assert`, `exit`, `old_memcpy` | Autres bugs | 6.1 et 7 |
| `outils` | `elf2app`, `gcda`, `tga2sprite`, `mipstools_fix`, ce que l'option `-g` laisse dans le `.elf`, le Makefile et le script `install` | 3.24, 3.25, 3.33, 6.3, 6.9 et 6.10 |
| `profil` | Profil d'un programme : les fichiers que donnent le SDK et son outil `gcda`, comparés octet par octet à ceux de GCC sous Linux | 3.25 |
| `apps` | Les 21 exemples du SDK, du lancement à la fin | 2.1 et 3.9 |
| Un dossier de `apps/`, `deux_decale`, `sdl_attente_repli`, `mxu_perdu`, `sml_flux_interrompu`, `fgl_profondeur_trace`, `libc_memoire_large`, `libc_memoire_ailleurs`, `libc_memoire_livre`, `cpp_profil_rapide`, `cpp_profil_appris` et les noms qui finissent par `_gcc12` | Une petite application (voir ci-dessous) | 3.11 à 3.31, 6.3, 6.4 et 6.6 à 6.13 |

Le suffixe `_nopref30` désigne le SDK compilé sans les instructions `pref 30` et `pref 4`, `_nopref4` un simulateur qui ignore `pref 4`, et `_32bit` la SML compilée avec des couleurs de 32 bits. `_nomxu` désigne le même programme, lancé comme si le firmware n'avait pas mis en marche les instructions SIMD du processeur (option `-x 1` du simulateur). Ses calculs doivent donner les mêmes images et les mêmes sons. Le son de `mix_voies` change pourtant : le SDK n'essaie alors pas ces instructions, et l'application commence 10 ms plus tôt.

Le suffixe `_cache` désigne un test pendant lequel le simulateur vide le cache de données à des moments quelconques (option `-z`), comme le ferait une interruption. Il ne donne aucune durée, mais ses résultats doivent rester justes. Pour essayer ainsi un autre test, il suffit d'ajouter cette option à sa ligne du `Makefile`.

Avec l'option `-b`, le simulateur compte aussi le temps que prend chaque changement de page de la mémoire vive, d'après les réglages lus dans le programme de démarrage de la console. Seule l'application `sml_bancs` l'emploie : ses durées ne se comparent donc pas à celles des autres tests.

## Petites applications

Chaque dossier de `apps/` est un test à part entière. Son nom suffit pour le lancer : `./run.sh sdl_son mod_effets`. Le début du nom dit ce qu'il vérifie :

| Début du nom | Contenu |
|---|---|
| `fgl_` | 3D : dessins au hasard comparés à un calcul exact, textures, modèles, durées. `fgl_profondeur_trace` compile autrement le dessin des triangles, avec `-ftracer` : les images doivent rester justes |
| `deux_` | Dessin 2D sur des images de jeu, avec SDL puis SML : `deux_vitesse` les compare à un modèle et les chronomètre. `deux_decale` est la même application, avec un firmware dont les blocs de mémoire commencent au milieu d'une ligne de cache |
| `sdl_` | SDL : petits modes, conversions de formats, vidéo YUV, son, fichiers WAV et BMP, minuteries. `sdl_conversions` compare 9 216 conversions de sons à un modèle, `sdl_rle` des copies d'images au hasard avec et sans `SDL_RLEACCEL`, et `sdl_autres` appelle ce que les autres laissent de côté : textes, encodages, événements filtrés. `sdl_deux_taches` interrompt la file des événements à n'importe quelle instruction, comme la tâche du son. `sdl_sans` se passe des décodeurs MOD, OGG et PNG : ils ne doivent pas être dans le programme. `sdl_attente` compare les attentes et les horloges à l'heure exacte ; `sdl_attente_repli` est la même application, avec un firmware où le compteur que lance le SDK n'avance pas |
| `adpcm_` | Sons ADPCM faits par ffmpeg et par SoX, joués par SML et par SDL_mixer, et comparés aux mêmes sons en 16 bits. `adpcm_mixer` les joue aussi à demi-volume, avec trois tailles de buffer, et chronomètre les musiques à convertir |
| `mix_`, `ttf_`, `img_` | SDL_mixer, SDL_ttf et SDL_image. `mix_musique` répète aussi vingt courtes musiques WAV, et contrôle chaque échantillon. `mix_vitesse` chronomètre aussi modplay et les conversions de sons de SDL. `ttf_texte` fabrique des polices inhabituelles ou abîmées, et `img_formats` des BMP, des PNG et des icônes de Windows. `ttf_sans_bytecode` et `ttf_sans_autohint` sont la même application, qui laisse de côté l'une des deux façons d'aligner les lettres |
| `mod_` | Musiques MOD, S3M, XM, IT et MED, avec modplay et MikMod. `mod_formats` et `mod_it` fabriquent les cas particuliers et les formats rares (AMF, FAR, ULT, STX, OKT, DSM), puis des fichiers abîmés. `mod_limites` fabrique des fichiers qui dépassent ce que MikMod peut compter. `mod_trackers` joue 101 petits morceaux, un par effet, et compare la hauteur, le volume et la place du son à ceux d'OpenMPT, cinquante fois par seconde. `mod_hasard` joue des morceaux construits au hasard, et `mod_choix` ne garde que les chargeurs MOD et XM |
| `mp3_`, `mad_vitesse`, `ogg_` | Fichiers MP3 et OGG abîmés ou inhabituels, et durée de chaque étape du décodage. `ogg_deplace` compare le son après chaque déplacement à celui d'une lecture complète |
| `png_`, `zlib_`, `freetype_` | Images PNG, compression et polices, avec des durées. `png_rares`, `zlib_rares` et `zlib_gz` appellent les fonctions peu courantes, y compris quand la mémoire manque. `png_limites` et `zlib_limites` vérifient les corrections des dernières versions officielles : mauvais usages, fichiers abîmés, carte pleine |
| `sml_`, `clavier_` | SML, registres du processeur, en-têtes et clavier à l'écran. `sml_256` chronomètre l'agrandissement des images de 256 points de large, `sml_bancs` les copies et l'affichage quand la source et la destination sont dans le même banc de la mémoire vive ou dans deux bancs différents, `sml_touches` lit les touches sur les broches du processeur, et `sml_tlb` place de la mémoire à des adresses choisies. `sml_sans` n'étire pas ses images : les boucles qui étirent ne doivent pas être dans le programme. `sml_flux` joue un son en flux comme le ferait un émulateur, avec des images trop longues. `sml_flux_interrompu` est la même application, avec un firmware qui interrompt les tâches à des moments quelconques. `sml_police` écrit avec les polices de la console, inventées ici, et compare chaque point à un modèle |
| `libc_`, `libm_`, `cpp_`, `pthread_` | Bibliothèque C, fonctions mathématiques, C++ et threads. `libc_petits_blocs` chronomètre `malloc()` avec 0 à 4 000 autres blocs. `libc_code` réécrit du code et vide les caches pour cette zone seulement, `libc_pile` choisit la taille de sa pile, `libc_gp` atteint ses petites variables par le registre `gp` (`libc_gp_256` aussi, avec `-G256`), et `libc_manques` et `cpp_manques` appellent les fonctions qu'attend un programme porté. `libc_portage` essaie celles qu'il a fallu ajouter pour compiler des émulateurs : `fscanf()`, `mmap()`, `<wchar.h>`… `libc_memoire` prend toute la mémoire, y compris celle qui suit et celle qui précède l'application, puis trois zones des variables du firmware. `libc_memoire_large` est la même, chargée plus bas en mémoire, `libc_memoire_ailleurs` la même, avec un firmware qui n'est pas rangé comme ceux que le SDK connaît, et `libc_memoire_livre` la même, après la lecture d'un livre : le SDK doit alors laisser une des trois zones |
| `pannes_` | Ce qui arrive quand la console refuse quelque chose : mémoire, fichier, tâche, sémaphore, sortie audio, lecture ou écriture. Chaque demande est refusée à son tour, puis la carte est retirée à différents moments, soit 1 351 refus en tout. L'application ne doit ni planter, ni perdre de mémoire, ni dire qu'elle a réussi avec des données fausses. Elle doit aussi remarcher dès que plus rien n'est refusé |
| `cpp_profil` | Un très petit émulateur, pour essayer la compilation des émulateurs avec GCC 12. `cpp_profil_rapide` est la même application, avec les réglages pour la vitesse de `dingoo_sdk/doc/gcc12.txt`. `cpp_profil_appris` y ajoute les comptes qu'elle a elle-même écrits en faisant tourner une autre cartouche |
| Un nom suivi de `_gcc12` | La même application, compilée avec GCC 12 : `libc_manques`, `libc_portage`, `cpp_std`, `cpp_demarrage`, `cpp_exit`, `cpp_manques` et `cpp_profil` |
| `plantage` | L'écran d'erreur du SDK. `plantage` finit normalement, et vérifie que l'application remplace les sauts du firmware, puis les rend. `plantages` relance la même application 34 fois, avec une autre erreur à chaque fois : 21 sortes d'erreurs, puis 13 circonstances (autre tâche, interruption, fonction du firmware, carte pleine, seconde erreur pendant l'écriture du fichier…). Le petit firmware lit l'écran lettre par lettre, et le compare à ce que l'application attendait : texte, adresses, registres et appels. `plantage_sans` laisse l'écran d'erreur de côté : il ne doit pas être dans le programme. `plantage_inconnu` est la même application que `plantage`, avec un firmware dont les sauts sont différents : elle ne doit pas y toucher |
| `mxu` | Ce que répond `mxu_usable()`, en combien de temps, et quand elle ne peut pas essayer les instructions SIMD. `mxu_perdu` est la même application, avec un firmware qui ne garde pas leurs registres pour chaque tâche |
| `exemple_` | Un exemple du SDK, rejoué avec d'autres touches ou d'autres fichiers |

Pour en ajouter une, il suffit de créer un dossier avec un `main.c` ou un `main.cpp`. Elle est compilée comme une vraie application, avec toutes les bibliothèques du SDK. Les autres fichiers du dossier lui sont accessibles, comme s'ils étaient sur la carte de la console.

Un fichier `touches.txt` choisit les touches de la partie. Chacune de ses lignes contient un moment, en pas de 10 ms, puis les touches appuyées pendant 10 pas :

| Caractère | Touche |
|---|---|
| `A`, `B`, `X`, `Y`, `L`, `R` | les boutons du même nom |
| `^`, `v`, `<`, `>` | les directions |
| `S` | START |
| `Q` | START et SELECT ensemble |
| `F` | aucune : le système demande à l'application de se fermer |

Le fichier peut contenir 32 touches au plus. Sans `F`, le système demande la fermeture au bout de 8 secondes.

## Ce que le petit firmware reprend du vrai

Le petit firmware suit le firmware officiel de l'A320, lu dans ses versions 1.20 et 1.22, et dans huit autres pour la mémoire, le lancement des applications, les registres des instructions MXU, l'image de l'écran et les polices. Une application qui ne marche qu'avec un firmware plus tolérant échoue donc ici aussi.

| Sujet | Comportement repris |
|---|---|
| Temps | Un pas du système dure 328 périodes du quartz de 32 768 Hz, soit 10,01 ms. Aucun compteur du TCU ne tourne tant que l'application n'en lance pas un |
| Tâches | La pile d'une tâche commence 4 octets au-dessus de l'adresse reçue, et le registre `gp` contient une valeur sans rapport avec l'application. Les registres des instructions SIMD sont gardés pour chaque tâche |
| Mémoire | 15 Mo. `malloc()` et `free()` parcourent la liste des blocs depuis le début, et un bloc rendu est réutilisé par le premier appel auquel il suffit. `realloc()` prend toujours un nouveau bloc. L'image de l'écran est juste avant le premier. Entre l'application et elle, il n'y a rien, sauf une table de 32 octets que l'application doit rendre intacte. Il n'y a rien non plus de 0x806C0000 à l'application, qui est chargée à l'adresse écrite dans son fichier. Trois zones de ses variables, qui servent aux livres, à l'écho de la musique et aux vidéos, sont à zéro. L'application peut les prendre, mais doit les rendre à zéro |
| Registres d'horloge | Ceux que laisse le vrai firmware : 336 MHz pour le processeur, 112 pour la mémoire |
| Caches | Le cache de données est vidé à chaque image et à chaque morceau de son. Le simulateur garde ce que le cache d'instructions a lu : du code réécrit n'est vu qu'après un vidage |
| Erreurs | Le même saut trois fois, en 0x80000000, 0x80000180 et 0x80000200, et rien d'autre avant 0x80004000 : l'application doit rendre le tout intact. Le firmware s'arrête à la première erreur qu'il reçoit. Le chien de garde du processeur redémarre la console |
| Écran | Un seul buffer, envoyé par DMA : l'image part telle qu'elle est en mémoire vive. Son adresse est dans une variable, relue à chaque envoi. Les 384 Ko de la sortie télé sont à zéro |
| Touches | Lues toutes les 20 ms, la première fois 20 ms après l'appui. Les broches du processeur, elles, changent tout de suite |
| Son | Neuf fréquences, deux buffers, et une écriture qui attend qu'un buffer se libère |
| Fichiers | Les modes d'ouverture du firmware, et −1 au lieu de `NULL` quand la mémoire manque. Un chemin de plus de 260 caractères ou un mode de 10 caractères ou plus sont signalés : le vrai firmware y écrase sa mémoire. `fsys_rename()` refuse un nom déjà pris, et la taille d'un fichier n'arrive dans son dossier qu'à la fermeture |
| Lecteur caché `z:` | Il ne contient que les 22 polices des menus, inventées mais de la même taille que les vraies. Seul `fsys_fopen()` le connaît, et `fsys_fread()` y compte en octets. Une place comptée depuis la fin d'un fichier peut tomber dehors, comme sur la console. Y lire alors, ouvrir un de ces fichiers en écriture, ou leur appliquer `fsys_feof()`, `fsys_ferror()` ou `fsys_clearerr()`, est signalé |

Il ne reprend ni la carte SD ni l'USB. Le temps n'y avance que dans ses propres fonctions, sauf avec `./run.sh vitesse`, où il suit les cycles du processeur. Il n'interrompt une tâche que si elle tourne très longtemps sans l'appeler, sauf pour `sml_flux_interrompu`, où il le fait n'importe quand. Rien de tout cela n'a tourné sur une console : la partie 10 de l'[analyse](../ANALYSE_PERFORMANCES.md) donne les essais à y faire.

## Contenu du dossier

- `mipsim.c` : le simulateur. Ses options et ses hypothèses sont décrites au début du fichier.
- `apps/` : les petites applications.
- `src/` : les programmes de test (`t_*.c`) et ce qui remplace le firmware (`stubs*.c`, `fsys.h`).
- `src/firmware.c` : un petit firmware, qui lance les vrais fichiers `.app` et `.sim` des exemples et des petites applications. Il joue toujours la même partie, vérifie que la mémoire est rendue à la fin et résume les images et les sons. Pour révéler les oublis d'initialisation, la mémoire libre est remplie de valeurs quelconques, une seule fois, avant le lancement : ce remplissage ne compte donc pas dans les durées. La dernière image de chaque exemple va dans `build/out/apps/`, au format PPM. La partie suivante dit en quoi il suit le firmware de la console.
- `src/bench.h` : de quoi écrire un test. `BENCH_NOW` y donne l'heure exacte du petit firmware, en microsecondes, pour juger les horloges du SDK.
- `src/mxu_usable.c` : la réponse du simulateur à la place de celle du SDK, pour les tests qui tournent sans firmware.
- `src/model.h`, `src/modele_scale.h`, `src/edges.h` et `src/exact.h` : des versions simples et lentes des fonctions du SDK, qui servent de modèle, et de quoi les comparer.
- `src/memoire.h` : la mémoire qu'une petite application a réservée, pour vérifier que rien n'est perdu.
- `src/interruption.h` : deux tâches, dont l'une interrompt l'autre après un nombre d'instructions choisi.
- `src/pannes.h` : de quoi refuser une demande choisie. Il se place entre l'application et le firmware grâce à l'option `--wrap` de l'éditeur de liens, donnée par la variable `APP_LD_<nom>` du `Makefile`. Le petit firmware n'annonce pas les fichiers créés dont le nom commence par `muet`, qui servent à ces essais.
- `src/erreur.h` : pour le petit firmware, les sauts du vrai et la lecture de l'écran d'erreur. `src/sauts.h` dit à une application si ces sauts sont ceux du firmware ou ceux du SDK. L'option `-k` du simulateur choisit l'erreur de `plantages` : `build/mipsim -c -k 3 build/bin/apps/plantage > image.ppm`.
- `src/polices.h` : les polices du lecteur `z:`. Chaque point y est calculé : le petit firmware et les essais les connaissent donc, sans que le dépôt contienne celles du fabricant.
- `src/ecran.h` : de quoi trouver la variable où le firmware garde l'adresse de l'image de l'écran, puis la changer.
- `src/fgl_essai.h`, `src/mod_essai.h` et `src/adpcm.h` : la même chose pour la 3D, de quoi écrire de petits morceaux de musique, et un décodeur ADPCM écrit comme la norme le décrit.
- `vitesse/` : les programmes pour la console. `main.c` est l'essai de vitesse, qui ne se sert que de ce que les deux SDK ont en commun, `simd.c` le contrôle des instructions SIMD et `memoire.c` celui de la mémoire. Les autres sont décrits plus haut. `rapport.h` écrit leur rapport, à l'écran et dans un fichier, et `controle.h` ajoute les contrôles et l'écoute du son. `sons/fait.py` a fait les quatre musiques de `sons/`.
- `outils.sh` et `profil.sh` : les essais des outils du SDK et du profil, qui tournent sur l'ordinateur.
- `merge.awk`, `origine.awk`, `vitesse.awk` et `compare.sh` : ils réunissent les résultats des deux SDK, puis les comparent aux références.
- `pcmdiff.c`, `ieee.c`, `fixall.c`, `floatall.c` et `doubleall.c` : des outils qui vérifient les sons, les nombres flottants, la virgule fixe et les fonctions `float` et `double` de libm. Ils tournent directement sur l'ordinateur, sans le simulateur.
- `media/` : deux secondes de son synthétique, sans droits d'auteur, en MP3 et en OGG, et leur début en ADPCM (`ffmpeg.wav` et `sox.wav`).
- `reference/` : les résultats de l'analyse.

## Pour conserver le banc longtemps

La toolchain officielle (44 Mo) n'est pas dans le dépôt : elle est téléchargée depuis l'archive de Google Code, puis contrôlée. Les autres outils viennent de Debian 12. Les résultats de référence, eux, ont été obtenus avec les mêmes paquets pris dans Ubuntu 23.04, faute d'accès aux serveurs de Debian. La version de GCC est la même, 12.2.0, et les réglages qu'Ubuntu lui ajoute ne changent aucun résultat. Pour ne pas dépendre de ces sites, on peut garder une copie de l'image avec `docker save dingoo-bench -o dingoo-bench.tar`.
