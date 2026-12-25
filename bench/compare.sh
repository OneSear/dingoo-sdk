#!/bin/sh
# Compare les résultats des tests, dans build/out/, à ceux de référence et affiche les lignes qui ont changé.
# Usage : ./compare.sh <tests>
same=0
changed=
for name; do
	ref=reference/$name.txt
	if cmp -s "$ref" "build/out/$name.txt"; then
		same=$((same + 1))
	else
		changed="$changed $name"
		if [ -f "$ref" ]; then
			echo "$name : - référence, + nouvelle mesure"
			diff -U0 "$ref" "build/out/$name.txt" | sed -e '1,2d' -e '/^@@/d' -e 's/^/    /'
		else
			echo "$name : pas de référence"
		fi
	fi
done
echo "$same tests identiques à la référence."
if [ -n "$changed" ]; then
	echo "Tests différents :$changed"
	exit 1
fi
