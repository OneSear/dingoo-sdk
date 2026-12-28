#!/bin/sh
# Compare les compteurs que donne le SDK (src/libc/gcov.c, puis tools/gcda) à ceux du libgcov de GCC. Appelé par le Makefile du
# banc : le programme de apps/cpp_profil/ est compilé pour Linux et lancé dans QEMU, avec l'un puis avec l'autre.
# Usage : ./profil.sh <dossier de travail> <SDK compilé> <g++> <options des compteurs>
set -eu
here=$(pwd) sdk=$2 cxx=$3 counters=$4
rm -rf "$1" && mkdir -p "$1/gcc" "$1/sdk" && cd "$1"
for f in main processeur ecran; do
	$cxx -static -O2 -w $counters -I"$here/src" -c "$here/apps/cpp_profil/$f.cpp" -o $f.o
done
$(echo "$cxx" | sed s,g++,gcc,) -static -O2 -w -c "$sdk/src/libc/gcov.c" -o gcov.o
$cxx -static main.o processeur.o ecran.o -lgcov -o gcc/programme
$cxx -static main.o processeur.o ecran.o gcov.o -o sdk/programme

# compare <nom> : les fichiers de gcc/ et ceux que gcda vient d'écrire
compare() {
	for f in main processeur ecran; do
		if cmp -s gcc/$f.gcda $f.gcda; then echo "$1, $f.gcda : identique"; else echo "$1, $f.gcda : DIFFÉRENT"; fi
	done
	rm -f ./*.gcda
}
# Le programme de GCC ajoute lui-même ses compteurs aux fichiers .gcda qu'il trouve
(cd gcc && qemu-mipsel ./programme 2> resultat.txt)
for f in main processeur ecran; do cp $f.gcda gcc; done
rm -f ./*.gcda
(cd sdk && qemu-mipsel ./programme 2> resultat.txt)
"$sdk/tools/gcda/gcda" sdk/GCOV00.DAT
[ "$(grep resultat gcc/resultat.txt)" = "$(grep resultat sdk/resultat.txt)" ]
compare "un lancement"

touch gcc/autre.txt sdk/autre.txt
cp gcc/*.gcda .
(cd gcc && qemu-mipsel ./programme 2> resultat.txt)
for f in main processeur ecran; do mv $f.gcda gcc; done
(cd sdk && qemu-mipsel ./programme 2> resultat.txt)
"$sdk/tools/gcda/gcda" sdk/GCOV00.DAT sdk/GCOV01.DAT
compare "deux lancements"
