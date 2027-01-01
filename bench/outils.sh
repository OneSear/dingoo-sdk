#!/bin/sh
# Essaie sur l'ordinateur les outils, le Makefile et le script d'installation d'un SDK. Appelé par le Makefile du banc.
# Usage : ./outils.sh <dossier du SDK> <dossier de travail>
sdk=$(cd "$1" && pwd)
rm -rf "$2" && mkdir -p "$2/mini/bin" && cd "$2" || exit 1
w=$(pwd)
export DINGOO_SDK="$w/mini" MAKEFLAGS=

# essaie <nom> <commande> : réussite, échec ou plantage
essaie() {
	printf '%s : ' "$1"; shift
	timeout 20 "$@" > sortie.txt 2>&1
	case $? in 0) echo réussi ;; 12[4-9] | 1[3-9]?) echo PLANTAGE ;; *) echo refusé ;; esac
}

echo "--- Makefile et install"
# Un petit SDK : les vrais outils, Makefile et install, mais des bibliothèques vides, dont une qui ne se compile pas
cp -R "$sdk/tools" "$sdk/Makefile" "$sdk/install" mini
bibliotheques=$(cd "$sdk/src" && find * -maxdepth 2 -name Makefile | sed 's,/Makefile$,,' | sort)
for b in $bibliotheques; do
	mkdir -p mini/src/$b && printf "all:\n\t@echo $b >> $w/compilees\nclean headers:\n" > mini/src/$b/Makefile
done
cp "$sdk/src/Doxyfile" mini/src
essaie "bibliothèques, toutes correctes" make -C mini install
echo "bibliothèques oubliées :" $(for b in $bibliotheques; do grep -qx $b compilees || echo $b; done)
printf 'all:\n\tfalse\nclean headers:\n' > mini/src/sml/Makefile
essaie "bibliothèques, avec une erreur dans sml" make -C mini install
essaie "install, avec une erreur dans sml" sh -c 'cd mini && bash ./install'
essaie "install, sans la variable DINGOO_SDK" sh -c 'cd mini && unset DINGOO_SDK && bash ./install'
essaie "install, sans le compilateur" sh -c 'cd mini && MIPSTOOLS=/absent bash ./install'
echo "make install_full : $(make -C mini -n install_full 2>&1 | grep -v directory | tail -n 1)"
printf '#!/bin/sh\necho "doxygen ${1##*/}"\n' > mini/bin/doxygen && chmod +x mini/bin/doxygen
echo "make documentation : $(PATH=$w/mini/bin:$PATH make -s -C mini documentation 2>&1 | head -n 1 | sed 's,.*/,,')"
for outil in elf2app bin2h tga2sprite gcda; do
	echo "make tools, $outil : $([ -x mini/tools/$outil/$outil ] && echo compilé || echo absent)"
done

echo "--- elf2app"
export ASAN_OPTIONS=detect_leaks=0:abort_on_error=1
elf2app=$w/mini/tools/elf2app/elf2app
gcc -w -g -fsanitize=address mini/tools/elf2app/src/*.c -o "$elf2app"
cat > essai.S <<'E'
	.globl dl_main, lcd_get_frame, OSTimeDly
	.type dl_main, @function
	.type lcd_get_frame, @function
	.type OSTimeDly, @function
	.data
	.space 16
dl_main: .word 0
lcd_get_frame: .word 0
OSTimeDly: .word 0
	.lcomm zone, 4096
E
echo 'SECTIONS { . = 0x80A00000; .dingoo : { *(.data) } .bss : { *(.bss) } /DISCARD/ : { *(*) } }' > essai.ld
mipsel-linux-gcc -c essai.S -o essai.o && mipsel-linux-ld -T essai.ld essai.o -o essai.elf
# application <nom> <chemin> <commande> : l'application produite est-elle la même que la première ?
application() {
	nom=$1 app=$2; shift 2
	resultat=$(essaie "$nom" "$@")
	if [ ! -f "$app" ]; then echo "$resultat, pas d'application"
	elif cmp -s "$app" attendu.app; then echo "$resultat, même application"
	else echo "$resultat, application fausse"; fi
}
essaie "lancé par son chemin" "$elf2app" essai
mv essai.app attendu.app
application "trouvé dans PATH" essai.app env PATH="${elf2app%/*}:$PATH" elf2app essai
mkdir "mon jeu" && cp essai.elf "mon jeu"
application "dossier avec une espace dans son nom" "mon jeu/essai.app" "$elf2app" "mon jeu/essai"
long=$(printf 'essai_%0110d' 0) && cp essai.elf $long.elf
application "nom de 116 caractères" $long.app "$elf2app" $long
# Une fonction privée (static) du programme qui a le nom d'une fonction du firmware : l'application doit importer l'autre
printf '\t.data\n\t.type OSTimeDly, @function\nOSTimeDly:\n' > prive.S
mipsel-linux-gcc -c prive.S -o prive.o && mipsel-linux-ld -T essai.ld essai.o prive.o -o prive.elf
application "fonction privée du nom d'une fonction du firmware" prive.app "$elf2app" prive
cp essai.bin vieux.bin
application "fichier .elf absent, avec un ancien .bin" vieux.app "$elf2app" vieux
mv mini/tools/elf2app/import mini/tools/elf2app/import_ && rm -f essai.app
application "liste des fonctions du firmware absente" essai.app "$elf2app" essai
mv mini/tools/elf2app/import_ mini/tools/elf2app/import
# grande <nom> <adresse> <octets de variables> : une application qui commence à cette adresse, et ce que dit elf2app
grande() {
	sed "s/0x80A00000/$2/; s/\*(.bss)/*(.bss) . = . + $3;/" essai.ld > $1.ld
	mipsel-linux-ld -T $1.ld essai.o -o $1.elf
	essaie "$1, chargée en $2, avec $3 octets de variables de plus" "$elf2app" $1
	sed 's/^/  /' sortie.txt
	echo "  adresse écrite dans l'application :$(od -An -tx4 -j120 -N4 $1.app)"
}
grande basse 0x806C0000 0
grande grosse 0x80A00000 7000000
grande grosse_et_basse 0x806C0000 7000000
grande enorme 0x806C0000 10000000
# Avec l'option -g, l'application ne change pas, et le .elf garde de quoi retrouver la ligne d'une adresse de l'écran d'erreur
printf 'int lit(int* p) {\n\treturn *p;\n}\nint AppMain(void) {\n\treturn lit((int*)16);\n}\n' > ligne.c
rm -rf mini/lib && mkdir mini/lib && (cd mini && bash ./install > /dev/null 2>&1) # Le script install d'origine y écrit dingoo.xn
script=$(ls "$sdk/src/dingoo/dingoo.xn" mini/lib/dingoo.xn 2> /dev/null | head -n 1)
mipsel-linux-gcc -x c -c /dev/null -o dingoo.o
for g in -g0 -g; do
	mipsel-linux-gcc -G0 -mno-abicalls -fno-pic $g -c ligne.c -o ligne.o
	mipsel-linux-ld --script "$script" ligne.o essai.o -o ligne$g.elf && "$elf2app" ligne$g > sortie.txt 2>&1
done
echo "option -g : $(cmp -s ligne-g0.app ligne-g.app && echo même application || echo application différente)"
adresse=$(mipsel-linux-nm ligne-g.elf | awk '$3 == "lit" {print $1}')
echo "option -g, ligne d'une adresse : $(mipsel-linux-addr2line -e ligne-g.elf "ffffffff$adresse" | sed 's,.*/,,')"

echo "--- mipstools_fix"
gcc -w mini/tools/mipstools_fix/src/mipstools_fix.c -o mipstools_fix
MIPSTOOLS=/absent ./mipstools_fix g | head -n 1

echo "--- tga2sprite"
source=mini/tools/tga2sprite/src/tga2sprite.c
corrige="-include stdint.h -fgnu89-inline" # Ce qui manque au source d'origine pour se compiler
gcc -w $source -o tga2sprite 2> /dev/null || gcc -w $corrige $source -o tga2sprite
gcc -w -g -fsanitize=address $corrige $source -o tga2sprite_controle
octets() { for o; do printf "\\$(printf %o $o)"; done; }
# image <nom> <type> <bits par pixel> <longueur du commentaire> <pixels> : 4 x 2 pixels, la ligne du bas en premier
image() {
	nom=$1 type=$2 bits=$3 commentaire=$4; shift 4
	{ octets $commentaire 0 $type 0 0 0 0 0 0 0 0 0 4 0 2 0 $bits 0; head -c $commentaire /dev/zero; octets "$@"; } > $nom.tga
}
R="0 0 255" V="0 255 0" B="255 0 0" W="255 255 255" T="255 0 255"
image 24_bits 2 24 0 $R $V $B $W $T $T $T $R
image 24_bits_avec_commentaire 2 24 5 $R $V $B $W $T $T $T $R
image 24_bits_compressés 10 24 0 3 $R $V $B $W 130 $T 0 $R
image 32_bits 2 32 0 $R 1 $V 2 $B 3 $W 4 $T 5 $T 6 $T 7 $R 8
image 16_bits 2 16 0 0 124 224 3 31 0 255 127 31 124 31 124 31 124 0 124
image 8_bits 1 8 0 1 2 3 4 5 6 7 8
image coupée 2 24 0 $R $V
for nom in 24_bits 24_bits_avec_commentaire 24_bits_compressés 32_bits 16_bits 8_bits coupée; do
	essaie "$nom" ./tga2sprite $nom.spt $nom.tga
	[ ! -f $nom.spt ] || if cmp -s $nom.spt 24_bits.spt; then echo "  $nom : même sprite"; else echo "  $nom : sprite faux"; fi
done
echo "sprite : $(od -An -v -tx2 -j 8 24_bits.spt | tr -s ' \n' ' ')"
essaie "deux images, accès à la mémoire contrôlés" ./tga2sprite_controle deux.spt 24_bits.tga 24_bits.tga

[ -d mini/tools/gcda ] || exit 0
echo "--- gcda"
gcc -w -g -fsanitize=address,undefined mini/tools/gcda/src/gcda.c -o gcda
mots() { for o; do octets $((o & 255)) $((o >> 8 & 255)) $((o >> 16 & 255)) $((o >> 24 & 255)); done; }
# releve <fichier> <compilation> <compteurs, en mots de 32 bits> : ce qu'écrit une application qui a un seul source, a.c, avec
# deux fonctions : deux compteurs dans la première, un seul, resté à 0, dans la seconde
releve() {
	fichier=$1 compilation=$2; shift 2
	{
		mots 8; printf 'a.gcda\0\0'; printf 'adcg*22B'; mots $compilation 77 0xA1000000 8 1 $1
		mots 0x01000000 12 1 11 12 0x01A10000 16 "$@" 0x01000000 12 2 21 22 0x01A10000 -8 0
	} > $fichier
}
releve un.dat 5 7 0 3 0
releve deux.dat 5 0xFFFFFFFF 0 100 2
releve autre.dat 6 7 0 3 0
head -c 90 un.dat > coupe.dat
montre() { [ -f a.gcda ] && od -An -v -tx4 -w16 a.gcda; rm -f a.gcda; }
essaie "un relevé" ./gcda un.dat; montre
essaie "deux relevés, additionnés" ./gcda un.dat deux.dat; montre
essaie "relevé d'une autre compilation" ./gcda un.dat autre.dat; montre
essaie "relevé coupé" ./gcda un.dat coupe.dat; montre
essaie "autre chose qu'un relevé" ./gcda essai.elf; montre
essaie "relevé absent" ./gcda rien.dat; montre
essaie "aucun relevé" ./gcda; montre
