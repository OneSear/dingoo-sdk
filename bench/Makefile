# Règles du banc de mesure, à lancer avec ./run.sh (voir README.md).
# Le SDK est seulement lu : tout ce qui est produit va dans build/.

SDK := ../dingoo_sdk
B   := build
OUT := $(abspath $B/sdk)

# Compilateurs : GCC 4.1.2 (toolchain officielle du SDK) et GCC 12 (paquet Debian)
CC412   := mipsel-linux-gcc
LD412   := mipsel-linux-ld
CC12    := mipsel-linux-gnu-gcc
LD12    := mipsel-linux-gnu-ld --no-warn-mismatch
LDFLAGS := -T bench.ld --warn-unresolved-symbols
LIBGCC  := $(MIPSTOOLS)/lib/gcc/mipsel-linux/4.1.2/libgcc.a

# Options des Makefiles du SDK. ARCH12 en est l'équivalent pour GCC 12, avec de quoi accepter ce vieux code.
INC    := -I$(OUT)/include -I$(SDK)/src/sml -I$(SDK)/src/libc -Isrc
ARCH   := -G0 -mips32 -mno-abicalls -fno-pic -fomit-frame-pointer -msoft-float -fno-exceptions -DMPU_JZ4740 $(INC)
ARCH12 := -std=gnu89 -G0 -march=mips32 -mabi=32 -mno-abicalls -fno-pic -fomit-frame-pointer -msoft-float \
          -fno-exceptions -fno-builtin -fno-tree-loop-distribute-patterns -fno-stack-protector -fcommon \
          -DMPU_JZ4740 $(INC)
SDKOPT := $(ARCH) -O3 -finline-functions -fno-builtin -D_DEBUG
EXTRA  := -w -MMD -MP

HEADERS := $(OUT)/include/.stamp
LIBSDL  := $(OUT)/lib/libSDL.a

vpath %.c src $(SDK)/src/sml $(SDK)/src/libc $(SDK)/src/jz4740

.DELETE_ON_ERROR:
.SECONDARY:
.PHONY: test qemu sdk gcc12 clean
test:

# ---------------------------------------------------------------- En-têtes et bibliothèques du SDK

# Chaque bibliothèque du SDK sait copier ses en-têtes dans $(DINGOO_SDK)/include
$(HEADERS): $(shell find $(SDK)/include $(SDK)/src -name '*.h')
	@echo "Compilation..."
	@rm -rf $(OUT)/include && mkdir -p $(OUT)/lib $B/log && cp -R $(SDK)/include $(OUT)/
	@for lib in jz4740 libc libstdc++ sml smlgui libm modplay zlib libpng freetype tremor \
		libmikmod/dingoo libmad SDL; do \
		$(MAKE) -s -C $(SDK)/src/$$lib DINGOO_SDK=$(OUT) headers || exit 1; \
	done
	@touch $@

$(LIBSDL): $(shell find $(SDK)/src/SDL -name '*.[chS]' -o -name Makefile) | $(HEADERS)
	@rm -rf $B/SDL && cp -R $(SDK)/src/SDL $B/SDL
	@$(MAKE) -C $B/SDL DINGOO_SDK=$(OUT) > $B/log/SDL.txt 2>&1 || { tail -n 30 $B/log/SDL.txt; false; }

# Copies de Tremor avec un correctif de patches/ (les sources du SDK ont des fins de ligne Windows)
$B/tremor_%/.stamp: patches/tremor_%.patch $(wildcard $(SDK)/src/tremor/*.[ch])
	@rm -rf $(@D) && mkdir -p $(@D) && cp $(SDK)/src/tremor/*.[ch] $(@D) && sed -i 's/\r$$//' $(@D)/*.[ch]
	@patch -s -l -N -r - -d $(@D) < $< || echo "$< ne s'applique plus : code du SDK gardé tel quel."
	@touch $@

$B/mipsim: mipsim.c
	@mkdir -p $(@D)
	@gcc -O2 -Wall -fno-strict-aliasing $< -o $@

$B/pcmdiff: pcmdiff.c
	@mkdir -p $(@D)
	@gcc -O2 -Wall $< -o $@

$B/ieee: ieee.c src/float_ops.h
	@mkdir -p $(@D)
	@gcc -O2 -Wall $< -o $@

$B/fixall: fixall.c src/fast_fix.h $(SDK)/src/sml/fixmath.c $(SDK)/src/sml/fixmath.h
	@mkdir -p $(@D)
	@gcc -O2 -fopenmp -I$(SDK)/src/sml $< -o $@ -lm

# ---------------------------------------------------------------- Objets

$B/o/%.o: %.c | $(HEADERS)
	@mkdir -p $(@D)
	@$(CC412) $(SDKOPT) $(EXTRA) -c $< -o $@

$B/o/%.o: src/%.S
	@mkdir -p $(@D)
	@$(CC412) $(ARCH) $(EXTRA) -c $< -o $@

# Routines flottantes de compiler-rt
$B/o/crt/%.o: crt/%.c
	@mkdir -p $(@D)
	@$(CC412) $(filter-out -I%,$(ARCH)) -std=gnu99 -O2 -D_YUGA_LITTLE_ENDIAN=1 -D_YUGA_BIG_ENDIAN=0 -Icrt \
		$(EXTRA) -c $< -o $@

# $(call variant,objet,source,options) : fichier compilé une seconde fois avec d'autres options
define variant
$B/o/$1.o: $2 | $(HEADERS)
	@mkdir -p $$(@D)
	@$(CC412) $(SDKOPT) $3 $(EXTRA) -c $$< -o $$@
endef
$(eval $(call variant,start_fast,src/start.S,-DFAST_STRING))
$(eval $(call variant,media_mp3,src/media.S,-DMEDIA='"media/t.mp3"'))
$(eval $(call variant,media_ogg,src/media.S,-DMEDIA='"media/t.ogg"'))
$(eval $(call variant,fast_string_pref30,src/fast_string.c,-DUSE_PREF30))
$(eval $(call variant,stubs_libc,src/stubs.c,-DREAL_LIBC))
$(eval $(call variant,stubs_bugs,src/stubs.c,-DREAL_LIBC -DNO_LCD))
$(eval $(call variant,t_frame,src/t_gfx.c,-DFLIP_COPY))
$(eval $(call variant,t_profile,src/t_gfx.c,-DFLIP_COPY -DPROFILE_ONLY))
$(eval $(call variant,t_bugs_neg,src/t_bugs.c,-DNEG))
$(eval $(call variant,t_mixbug_fast,src/t_mixbug.c,-DFAST))
$(eval $(call variant,t_assert_ndebug,src/t_assert.c,-DNDEBUG))
$(eval $(call variant,t_sdl,src/t_sdl.c,-I$(OUT)/include/SDL))
$(eval $(call variant,t_slcd,src/t_slcd.c,-DNDEBUG -I$(OUT)/include/SDL -I$(SDK)/src/SDL/src/video/slcd \
	-I$(SDK)/samples/sdl_hello_world))
$B/o/media_mp3.o: media/t.mp3
$B/o/media_ogg.o: media/t.ogg
$B/o/t_sdl.o $B/o/t_slcd.o: $(LIBSDL)

# ---------------------------------------------------------------- Tests

# $(call test,nom,objets[,options de mipsim[,éditeur de liens]])
# L'ordre des objets fixe les adresses, donc les conflits de cache : le changer modifie un peu les durées.
define test
TESTS += $1
$B/bin/$1: $(patsubst %,$B/o/%.o,$2) $($1_LIBS) bench.ld
	@mkdir -p $$(@D) $B/log
	@$(or $4,$(LD412)) $(LDFLAGS) -o $$@ $$(filter %.o %.a,$$^) $(LIBGCC) 2> $B/log/$1.txt \
		|| { cat $B/log/$1.txt; false; }
$B/out/$1.txt: $B/bin/$1 $B/mipsim
	@mkdir -p $$(@D)
	@timeout 600 $B/mipsim $3 $$< > $B/out/$1.out 2> $B/out/$1.err; echo "rc=$$$$?" >> $B/out/$1.err
	@cat $(if $(filter mad_% ogg_% float2%,$1),,$B/out/$1.out) $B/out/$1.err > $$@
	$(if $(filter opt_%,$1),@mipsel-linux-size $B/o/$1/graphics.o \
		| awk 'NR == 2 { print "graphics.o : " $$$$1 " octets" }' >> $$@)
	@echo "  $1"
endef

# Fonctions mémoire, dessin, image type
LIBC := string uclibc_memcmp
DRAW      := graphics sprite display fixmath fast_gfx stubs $(LIBC)
$(eval $(call test,string,start t_string $(LIBC) fast_string))
$(eval $(call test,string_pref30,start t_string $(LIBC) fast_string_pref30))
$(eval $(call test,gfx,start t_gfx $(DRAW) fast_string))
$(eval $(call test,gfx_pref30,start t_gfx $(DRAW) fast_string_pref30))
$(eval $(call test,frame,start t_frame $(DRAW) fast_string))
$(eval $(call test,frame_pref30,start t_frame $(DRAW) fast_string_pref30))
$(eval $(call test,frame_profile,start t_profile $(DRAW) fast_string,-p))
# La même image type avec une mémoire vive plus rapide, puis plus lente
$(eval $(call test,frame_mem25,start t_frame $(DRAW) fast_string,-f 25 -w 20))
$(eval $(call test,frame_mem60,start t_frame $(DRAW) fast_string,-f 60 -w 50))
$(eval $(call test,frame_mem80,start t_frame $(DRAW) fast_string,-f 80 -w 60))

# Son, virgule fixe, TGA, SDL, allocation, nombres flottants
$(eval $(call test,sound,start t_snd fixmath stubs $(LIBC) fast_string))
$(eval $(call test,fixmath,start t_fix fixmath stubs $(LIBC) fast_string))
$(eval $(call test,tga,start stdio_names t_tga graphics fixmath display stdio stubs $(LIBC) fast_string))
sdl_LIBS      := $(LIBSDL)
sdl_fast_LIBS := $(LIBSDL)
$(eval $(call test,sdl,start t_sdl stubs $(LIBC)))
$(eval $(call test,sdl_fast,start_fast t_sdl stubs fast_string uclibc_memcmp))
slcd_LIBS     := $(LIBSDL)
$(eval $(call test,slcd,start t_slcd control timer time malloc snprintf stubs_strict $(LIBC)))
$(eval $(call test,misc,start t_misc malloc snprintf stubs_libc string))
CRT := $(patsubst %.c,%,$(sort $(wildcard crt/*.c)))
$(eval $(call test,float,start t_float string))
$(eval $(call test,float_crt,start t_float string $(CRT)))

# Fonctions réécrites et routines flottantes dans les cas extrêmes
$(eval $(call test,sizes,start t_sizes $(LIBC) fast_string))
$(eval $(call test,sizes_pref30,start t_sizes $(LIBC) fast_string_pref30))
$(eval $(call test,edges,start t_edges $(DRAW) fast_string))
$(eval $(call test,edges_pref30,start t_edges $(DRAW) fast_string_pref30))
$(eval $(call test,fixmath2,start t_fix2 fixmath stubs $(LIBC)))
$(eval $(call test,float2,start t_float2 string))
$(eval $(call test,float2_crt,start t_float2 string $(CRT)))

# Les calculs de float2 et de float2_crt suivent-ils la norme IEEE 754 ?
TESTS += float_ieee
$B/out/float_ieee.txt: $B/ieee $B/out/float2.txt $B/out/float2_crt.txt
	@cd $B/out && ../ieee float2.out float2_crt.out > $(@F)
	@echo "  float_ieee"

# Virgule fixe sur toutes les valeurs, sans passer par le simulateur
TESTS += fix_all
$B/out/fix_all.txt: $B/fixall
	@mkdir -p $(@D)
	@$< > $@
	@echo "  fix_all"

# Bugs
BUGS := display fixmath malloc uclibc_memcmp string stubs_bugs
$(eval $(call test,bugs,start t_bugs $(BUGS)))
$(eval $(call test,bugs_sqrt,start t_bugs_neg $(BUGS),-n 60000000))
$(eval $(call test,bugs2,start stdio_names t_bugs2 display graphics fixmath sound wav mtaudio malloc stdio string \
	sys_time uclibc_memcmp emc stubs_strict))
$(eval $(call test,bugs3,start t_bugs3 display graphics sprite fixmath malloc time $(LIBC) stubs_strict))
$(eval $(call test,bugs_mixer,start t_mixbug stubs $(LIBC) fast_string,-n 300000000))
$(eval $(call test,bugs_mixer_fast,start t_mixbug_fast stubs $(LIBC) fast_string,-n 300000000))
$(eval $(call test,trig,start t_trig fixmath string stubs_strict))
$(eval $(call test,clip,start t_clip graphics sprite display fixmath stubs $(LIBC)))
$(eval $(call test,exit,start t_exit malloc string stubs_strict))
$(eval $(call test,old_memcpy,start t_old memcpy string))

# assert() dans une application : édition de liens sans NDEBUG, puis avec
TESTS  += assert
ASSERT := $B/o/start.o $B/o/assert.o $B/o/string.o
$B/out/assert.txt: $B/o/t_assert.o $B/o/t_assert_ndebug.o $(ASSERT) bench.ld
	@mkdir -p $(@D) $B/bin $B/log
	@for t in t_assert t_assert_ndebug; do \
		if $(LD412) -T bench.ld -o $B/bin/$$t $B/o/$$t.o $(ASSERT) $(LIBGCC) 2> $B/log/$$t.txt; then \
			echo "$$t : edition de liens reussie"; \
		else \
			echo "$$t : edition de liens impossible"; grep -o 'undefined reference.*' $B/log/$$t.txt | sort -u; \
		fi; \
	done > $@
	@echo "  assert"

# $(call option,nom,compilateur et options,éditeur de liens) : dessin compilé avec d'autres options
define option
$B/o/opt_$1/%.o: %.c | $(HEADERS)
	@mkdir -p $$(@D)
	@$2 $(EXTRA) -c $$< -o $$@
$(call test,opt_$1,start $(addprefix opt_$1/,display fast_gfx fast_string fixmath graphics sprite string t_gfx) \
	stubs uclibc_memcmp,,$3)
endef
$(eval $(call option,O3_sdk,$(CC412) $(ARCH) -O3 -finline-functions -fno-builtin))
$(eval $(call option,O2,$(CC412) $(ARCH) -O2 -fno-builtin))
$(eval $(call option,Os,$(CC412) $(ARCH) -Os -fno-builtin))
$(eval $(call option,O3_4kc,$(CC412) $(ARCH) -O3 -finline-functions -fno-builtin -mtune=4kc))
$(eval $(call option,O2_4kc,$(CC412) $(ARCH) -O2 -fno-builtin -mtune=4kc))
$(eval $(call option,O3_unroll,$(CC412) $(ARCH) -O3 -fno-builtin -funroll-loops))
$(eval $(call option,gcc12_O2,$(CC12) $(ARCH12) -O2,$(LD12)))
$(eval $(call option,gcc12_O3,$(CC12) $(ARCH12) -O3,$(LD12)))
$(eval $(call option,gcc12_O2_4kc,$(CC12) $(ARCH12) -O2 -mtune=4kc,$(LD12)))

# $(call codec,nom,dossier du décodeur,objets,fichier audio,compilateur et options[,éditeur de liens])
MAD := bit fixed frame huffman layer12 layer3 stream synth t_mad timer
OGG := bitwise block codebook floor0 floor1 framing info mapping0 mdct registry res012 sharedbook synthesis \
       t_ogg vorbisbuffer vorbisfile window
define codec
$B/o/$1/%.o: $(if $(filter $B/%,$2),$2/.stamp,$2/%.c) | $(HEADERS)
	@mkdir -p $$(@D)
	@$5 -I$2 $(EXTRA) -c $2/$$*.c -o $$@
$B/o/$1/t_%.o: src/t_%.c $(if $(filter $B/%,$2),$2/.stamp) | $(HEADERS)
	@mkdir -p $$(@D)
	@$5 -I$2 $(EXTRA) -c $$< -o $$@
$(call test,$1,start $(addprefix $1/,$3) $4 stubs $(LIBC) uclibc_qsort,$(if $(filter %_sdk,$1),-p),$6)
endef
CODEC    := $(CC412) $(ARCH) -finline-functions -fno-builtin
ACCURATE := -DFPM_MIPS -DOPT_ACCURACY
TREMOR   := -D_DEBUG -DHAVE_ALLOCA_H
LIBMAD   := $(SDK)/src/libmad
LIBOGG   := $(SDK)/src/tremor
$(eval $(call codec,mad_sdk,$(LIBMAD),$(MAD),media_mp3,$(CODEC) -O3 $(ACCURATE)))
$(eval $(call codec,mad_madd,$(LIBMAD),$(MAD),media_mp3,$(CODEC) -O3 $(ACCURATE) -DHAVE_MADD_ASM))
$(eval $(call codec,mad_madd_O2,$(LIBMAD),$(MAD),media_mp3,$(CODEC) -O2 $(ACCURATE) -DHAVE_MADD_ASM))
$(eval $(call codec,mad_speed,$(LIBMAD),$(MAD),media_mp3,$(CODEC) -O3 -DFPM_MIPS -DOPT_SPEED -DHAVE_MADD_ASM))
$(eval $(call codec,ogg_sdk,$(LIBOGG),$(OGG),media_ogg,$(CODEC) -O3 $(TREMOR)))
$(eval $(call codec,ogg_asm,$B/tremor_asm,$(OGG),media_ogg,$(CODEC) -O3 $(TREMOR)))
$(eval $(call codec,ogg_asm_O2,$B/tremor_asm,$(OGG),media_ogg,$(CODEC) -O2 $(TREMOR)))
$(eval $(call codec,ogg_gcc12_O2,$(LIBOGG),$(OGG),media_ogg,$(CC12) $(ARCH12) -DHAVE_ALLOCA_H -O2,$(LD12)))
$(eval $(call codec,ogg_gcc12_O3,$(LIBOGG),$(OGG),media_ogg,$(CC12) $(ARCH12) -DHAVE_ALLOCA_H -O3,$(LD12)))
# Source qui ne permet pas de revenir en arrière : Tremor du SDK, puis Tremor corrigé
$(eval $(call codec,ogg_stream,$(LIBOGG),$(OGG),media_ogg,$(CODEC) -O3 $(TREMOR) -DSTREAM))
$(eval $(call codec,ogg_stream_fixed,$B/tremor_stream,$(OGG),media_ogg,$(CODEC) -O3 $(TREMOR) -DSTREAM))

# Écarts entre le son des différents réglages de libmad
TESTS += mad_diff
MAD_SOUNDS := mad_sdk mad_madd mad_madd_O2 mad_speed
$B/out/mad_diff.txt: $B/pcmdiff $(MAD_SOUNDS:%=$B/out/%.txt)
	@cd $B/out && ../pcmdiff $(MAD_SOUNDS:%=%.out) > $(@F)
	@echo "  mad_diff"

# ---------------------------------------------------------------- Commandes

test: $(TESTS:%=$B/out/%.txt)
	@./compare.sh

# ./run.sh <nom> : lance un seul test et affiche son résultat
.PHONY: $(TESTS)
$(TESTS): %: $B/out/%.txt
	@cat $<

# QEMU exécute les mêmes programmes : les résultats des calculs doivent être identiques.
# Tests exclus : ceux qui n'écrivent rien sur stdout, qui touchent au matériel, qui ne se terminent pas ou qui se
# passent du simulateur.
QEMU_TESTS := $(filter-out misc bugs2 bugs_sqrt ogg_stream mad_diff float_ieee fix_all assert,$(TESTS))
qemu: $(QEMU_TESTS:%=$B/qemu/%.ok)
	@echo "$(words $^) programmes donnent les mêmes résultats dans QEMU."
$B/qemu/%.ok: $B/bin/% $B/out/%.txt
	@mkdir -p $(@D)
	@timeout 600 qemu-mipsel $< > $B/qemu/$*.out 2> /dev/null; cmp $B/out/$*.out $B/qemu/$*.out
	@touch $@

# Compile tout le SDK avec son propre script, sur une copie, puis un exemple
sdk: export DINGOO_SDK := $(abspath $B/sdk_complet)
sdk:
	@rm -rf $(DINGOO_SDK) && cp -R $(SDK) $(DINGOO_SDK)
	@cd $(DINGOO_SDK) && bash ./install > ../log_sdk.txt 2>&1 && $(MAKE) -C samples/sml_sprite_demo >> ../log_sdk.txt 2>&1 \
		|| { tail -n 30 ../log_sdk.txt; false; }
	@ls -l $(DINGOO_SDK)/samples/sml_sprite_demo/*.app

# Compile les bibliothèques C du SDK avec GCC 12, sur une copie, avec les seules options de leurs Makefiles.
# Les en-têtes que le SDK ne fournit pas, comme pwd.h, viennent de la toolchain officielle, comme d'habitude.
CLIBS := jz4740 libc sml smlgui libm modplay zlib libpng freetype tremor libmikmod/dingoo libmad SDL
gcc12: export DINGOO_SDK := $(abspath $B/sdk_gcc12)
gcc12: $(HEADERS)
	@rm -rf $(DINGOO_SDK) && mkdir -p $(DINGOO_SDK)/bin $(DINGOO_SDK)/lib $B/log
	@cp -R $(SDK)/src $(OUT)/include $(DINGOO_SDK) && find $(DINGOO_SDK)/src -name '*.o' -delete
	@printf '#!/bin/sh\nexec $(CC12) -w -isystem $(MIPSTOOLS)/mipsel-linux/include "$$@"\n' \
		> $(DINGOO_SDK)/bin/mipsel-linux-gcc
	@chmod +x $(DINGOO_SDK)/bin/mipsel-linux-gcc
	@for lib in $(CLIBS); do \
		PATH=$(DINGOO_SDK)/bin:$$PATH $(MAKE) -k -C $(DINGOO_SDK)/src/$$lib; \
	done > $B/log/gcc12.txt 2>&1; true
	@echo "$$(find $(DINGOO_SDK)/src -name '*.o' | wc -l) fichiers C compilés, erreurs :"
	@grep -oE '[^ /]*:[0-9]*:[0-9]*: (fatal )?error: .*' $B/log/gcc12.txt | sort | uniq -c
	@echo "Boucles de string.c remplacées par un appel à memset :"
	@for o in -fno-builtin -fbuiltin; do \
		$(CC12) $(ARCH) -O3 $$o -w -S -o - $(SDK)/src/libc/string.c \
			| awk -v o=$$o -F: '/^[a-z_]+:/ { f = $$1 } /\tmemset$$/ { n = n " " f "()" } \
				END { print "  " o " :" (n ? n : " aucune") }'; \
	done

clean:
	@rm -rf $B/*

-include $(shell find $B/o -name '*.d' 2> /dev/null)
