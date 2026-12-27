# Réunit les durées des deux programmes de vitesse/ (règle « vitesse » du Makefile) : ROW|essai|avant|apres|rapport
FNR == 1 { version = FILENAME ~ /avant_[0-9]*\.txt$/ ? "avant" : "apres" }
# « durée en centièmes de microseconde, tours, essai », 0 pour ceux que cette partie ne fait pas
/^[1-9][0-9]* [0-9]+ / {
	duration = $1 / 100
	sub(/^[0-9]+ [0-9]+ /, "")
	if(version == "avant") {
		old[$0] = duration
		name[++count] = $0
	} else
		new[$0] = duration
}
END {
	print "Microsecondes, a 336 MHz"
	for(i = 1; i <= count; i++) {
		n = name[i]
		printf "ROW|%s|%.1f|%.1f|%s\n", n, old[n], new[n], new[n] ? sprintf("%.2f", old[n] / new[n]) : "-"
	}
}
