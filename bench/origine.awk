# Réunit ce qu'ont donné les mêmes exemples avec les deux SDK (règle « origine » du Makefile) : fichiers avant_X.txt et apres_X.txt.
# Pour chaque mesure : ROW|programme|avant|apres|rapport
function median(list, count,    i, j, x) {
	for(i = 2; i <= count; i++) {
		x = list[i]
		for(j = i - 1; j && list[j] > x; j--)
			list[j + 1] = list[j]
		list[j + 1] = x
	}
	return list[int(count / 2) + 1]
}
function show(title, value,    i, n) {
	print title
	for(i = 1; i <= programs; i++) {
		n = name[i]
		if(value["avant", n] && value["apres", n])
			print "ROW|" n "|" value["avant", n] "|" value["apres", n] "|" sprintf("%.2f", value["avant", n] / value["apres", n])
	}
}
FNR == 1 {
	n = split(FILENAME, part, "/")
	program = part[n]
	version = substr(program, 1, 5)
	program = substr(program, 7, length(program) - 10)
	if(version == "avant")
		name[++programs] = program
}
/^  memoire :/ {
	code[version, program] = $3
	heap[version, program] = $10
}
/^  application :/ { size[version, program] = $3 }
# Compteurs de cycles, sur 32 bits, au moment de chaque image
/^  temps :/ {
	count = 0
	for(i = 3; $i != "fin"; i++) {
		if(i == 3)
			start[version, program] = $i
		else
			list[++count] = $i - last + ($i < last ? 4294967296 : 0)
		last = $i
	}
	if(count)
		image[version, program] = median(list, count)
}
/^SIM ERROR/ { stopped = stopped "\n" program " ne va pas au bout, " version " : " $0 }
END {
	show("Cycles par image, mediane", image)
	show("Cycles du lancement a la premiere image", start)
	show("Octets de code et de variables", code)
	show("Octets reserves au plus par malloc()", heap)
	show("Octets du fichier .app ou .sim", size)
	if(stopped)
		print substr(stopped, 2)
}
