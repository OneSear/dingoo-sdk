# Réunit les résultats d'un test avec les deux SDK : awk -f merge.awk avant apres
# Durées : « ROW|mesure|cycles » devient « ROW|mesure|avant|apres|rapport ».
# Autres lignes : affichées une seule fois si elles sont les mêmes des deux côtés, l'une sous l'autre si seul leur
# résultat change.
function label(line) {
	sub(/ : .*|=.*| -> .*|,.*/, "", line)
	gsub(/[0-9 ]+/, "", line)
	return line
}
BEGIN { FS = "|" }
$1 == "ROW" && FILENAME == ARGV[1] { old[$2] = $3; name[++rows] = $2; next }
$1 == "ROW" { new[$2] = $3; if(!($2 in old)) name[++rows] = $2; next }
FILENAME == ARGV[1] { before[++b] = $0; next }
{ after[++a] = $0 }
END {
	i = j = 1
	while(i <= b || j <= a) {
		if(i <= b && j <= a && before[i] == after[j]) {
			print after[j++]
			i++
			continue
		}
		# prochaine ligne d'« apres » qui porte sur la même chose que celle d'« avant »
		for(k = j; k <= a && (i > b || label(after[k]) != label(before[i])); k++);
		if(i <= b && (k == j || k > a))
			print "avant : " before[i++]
		if(j <= a && (k <= a || i > b))
			print "apres : " after[j++]
	}
	for(i = 1; i <= rows; i++) {
		n = name[i]
		x = n in old ? old[n] : "-"
		y = n in new ? new[n] : "-"
		print "ROW|" n "|" x "|" y "|" (x > 0 && y > 0 ? sprintf("%.2f", x / y) : "-")
	}
}
