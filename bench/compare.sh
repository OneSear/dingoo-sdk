#!/bin/sh
# Compare build/out/ aux résultats de référence et affiche les lignes qui ont changé.
same=0
changed=
for ref in reference/*.txt; do
	name=$(basename "$ref" .txt)
	if cmp -s "$ref" "build/out/$name.txt"; then
		same=$((same + 1))
	else
		changed="$changed $name"
		echo "$name : - référence, + nouvelle mesure"
		diff -U0 "$ref" "build/out/$name.txt" | sed -e '1,2d' -e '/^@@/d' -e 's/^/    /'
	fi
done
echo "$same tests identiques à la référence."
if [ -n "$changed" ]; then
	echo "Tests différents :$changed"
	exit 1
fi
