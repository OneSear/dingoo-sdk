#!/bin/sh
# Prépare les petites applications de apps/ pour essai_banc.app, qui les contient toutes : voir sa règle dans le Makefile.
#   banc.sh objet <nom> <dossier>            compile l'application en un seul objet, <dossier>/<nom>.o
#   banc.sh script <dingoo.xn> <taille> <noms>...   écrit le script du linker
set -e
case $1 in
objet)
	name=$2
	parts=
	mkdir -p "$3/$name"
	for source in apps/"$name"/*.c apps/"$name"/*.cpp apps/"$name"/*.S; do
		[ -f "$source" ] || continue
		object=$3/$name/$(basename "$source").o
		options=
		case $source in *.cpp) options='-fno-rtti -fno-threadsafe-statics' ;; esac
		$CC $options -c "$source" -o "$object"
		parts="$parts $object"
	done
	$LD -r $parts -o "$3/$name/whole.o"
	mipsel-linux-objcopy --redefine-sym main=banc_"$name" "$3/$name/whole.o"
	mipsel-linux-objcopy --keep-global-symbol=banc_"$name" --rename-section .bss=.batch."$name" "$3/$name/whole.o" "$3/$name.o"
	;;
script)
	input=$2
	size=$3
	shift 3
	awk -v size="$size" -v names="$*" '
		index($0, "KEEP(dingoo.o (.text))") {
			print "        batch_jumps = .;\n" $0 "\n        batch_jumps_end = .;"
			next
		}
		{ print }
		index($0, "*(.jit*)") {
			print "        . = ALIGN(32);\n        batch_memory = .;\n        . += " size ";\n        batch_memory_end = .;"
		}
		$1 == "_end" {
			n = split(names, name, " ")
			for(i = 1; i <= n; i++) {
				s = ".batch." name[i]
				print "    " s " batch_memory (NOLOAD) : AT(batch_memory + " i " * " size ") { *(" s ") }"
				print "    ASSERT(SIZEOF(" s ") <= " size ", \"" s ": BATCH_MEMORY\")"
			}
		}' "$input"
	;;
esac
