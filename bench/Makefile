# Règles du banc de mesure, à lancer avec ./run.sh (voir README.md).
# Chaque test est compilé et lancé deux fois : avec le SDK d'origine (avant), puis avec celui du dépôt (apres).
# Les deux SDK sont seulement lus : tout ce qui est produit va dans build/.

B         := build
VERSIONS  := avant apres
SDK_avant := $B/original/dingoo_sdk
SDK_apres := ../dingoo_sdk

# Compilateurs : GCC 4.1.2 (toolchain officielle du SDK) et GCC 12 (paquet Debian)
CC412   := mipsel-linux-gcc
LD412   := mipsel-linux-ld
CC12    := mipsel-linux-gnu-gcc
LD12    := mipsel-linux-gnu-ld --no-warn-mismatch
LDFLAGS := -T bench.ld --warn-unresolved-symbols

# Options des Makefiles du SDK, d'origine puis actuelles. ARCH12 en est l'équivalent pour GCC 12, avec de quoi accepter ce
# vieux code.
ARCH   := -G0 -mips32 -mno-abicalls -fno-pic -fomit-frame-pointer -msoft-float -fno-exceptions -DMPU_JZ4740
ARCH12 := -std=gnu89 -G0 -march=mips32 -mabi=32 -mno-abicalls -fno-pic -fomit-frame-pointer -msoft-float \
          -fno-exceptions -fno-builtin -fno-tree-loop-distribute-patterns -fno-stack-protector -fcommon -DMPU_JZ4740
OPT_avant := -O3 -finline-functions
OPT_apres := -O2
SDKOPT = $(ARCH) $(OPT_$1) -fno-builtin -D_DEBUG -DHAVE_LONG_LONG
EXTRA  := -w -MMD -MP

.DELETE_ON_ERROR:
.SECONDARY:
.PHONY: test qemu sdk gcc12 clean
test:

# ---------------------------------------------------------------- Les deux SDK

# $(call sdk_rules,version) : en-têtes et bibliothèques
define sdk_rules
OUT_$1     := $(abspath $B/sdk/$1)
HEADERS_$1 := $B/sdk/$1/include/.stamp
LIBSDL_$1  := $B/sdk/$1/lib/libSDL.a
INC_$1     := -I$(abspath $B/sdk/$1)/include -I$(SDK_$1)/src/sml -I$(SDK_$1)/src/libc -Isrc \
	$(if $(filter avant,$1),-DORIGINAL)
SOURCES_$1 := src $(addprefix $(SDK_$1)/src/,sml libc jz4740)

# Chaque bibliothèque du SDK sait copier ses en-têtes dans $(DINGOO_SDK)/include
$$(HEADERS_$1): $(shell find $(SDK_$1)/include $(SDK_$1)/src -name '*.h' 2> /dev/null)
	@rm -rf $$(@D) && mkdir -p $$(OUT_$1)/lib $B/log/$1 && cp -R $(SDK_$1)/include $$(OUT_$1)/
	@for lib in jz4740 libc libstdc++ sml smlgui libm modplay zlib libpng freetype tremor \
		libmikmod/dingoo libmad SDL; do \
		$$(MAKE) -s -C $(SDK_$1)/src/$$$$lib DINGOO_SDK=$$(OUT_$1) headers || exit 1; \
	done
	@touch $$@
# Les objets qui dépendent de ces copies attendent qu'elles soient à jour
$$(OUT_$1)/include/%: $$(HEADERS_$1) ;

$$(LIBSDL_$1): $(shell find $(SDK_$1)/src/SDL -name '*.[chS]' -o -name Makefile 2> /dev/null) | $$(HEADERS_$1)
	@rm -rf $B/sdk/$1/SDL && cp -R $(SDK_$1)/src/SDL $B/sdk/$1/SDL
	@$$(MAKE) -C $B/sdk/$1/SDL DINGOO_SDK=$$(OUT_$1) > $B/log/$1/SDL.txt 2>&1 \
		|| { tail -n 30 $B/log/$1/SDL.txt; false; }
endef
$(foreach v,$(VERSIONS),$(eval $(call sdk_rules,$v)))

# libgcc.a de la toolchain, puis celle où le SDK a remplacé les routines flottantes
LIBGCC_avant := $(MIPSTOOLS)/lib/gcc/mipsel-linux/4.1.2/libgcc.a
LIBGCC_apres := $(OUT_apres)/lib/libgcc.a
$(LIBGCC_apres): $(wildcard $(SDK_apres)/src/libgcc/*) | $(HEADERS_apres)
	@rm -rf $B/sdk/apres/libgcc && cp -R $(SDK_apres)/src/libgcc $B/sdk/apres/libgcc
	@$(MAKE) -C $B/sdk/apres/libgcc DINGOO_SDK=$(OUT_apres) > $B/log/apres/libgcc.txt 2>&1 \
		|| { tail -n 30 $B/log/apres/libgcc.txt; false; }

# ---------------------------------------------------------------- Objets

# $(call object_rules,version,dossier des sources)
define object_rules
$B/o/$1/%.o: $2/%.c Makefile | $(HEADERS_$1)
	@mkdir -p $$(@D)
	@$(CC412) $(call SDKOPT,$1) $(INC_$1) $$(OPTIONS) $(EXTRA) -c $$< -o $$@
endef
$(foreach v,$(VERSIONS),$(foreach d,$(SOURCES_$v),$(eval $(call object_rules,$v,$d))))
# Fichiers que les Makefiles du SDK compilent avec d'autres options. t_snd.c contient sound.c.
$B/o/apres/string.o: OPTIONS := -O3
$(patsubst %,$B/o/apres/%.o,sound t_snd fixmath): OPTIONS := -O3 -finline-functions

# $(call asm_rules,version)
define asm_rules
$B/o/$1/%.o: src/%.S
	@mkdir -p $$(@D)
	@$(CC412) $(ARCH) $(EXTRA) -c $$< -o $$@
$B/o/$1/media_%.o: src/media.S media/t.%
	@mkdir -p $$(@D)
	@$(CC412) $(ARCH) -DMEDIA='"media/t.$$*"' -c $$< -o $$@
endef
$(foreach v,$(VERSIONS),$(eval $(call asm_rules,$v)))

# $(call variant,objet,source,options) : programme de test compilé une seconde fois avec d'autres options
variant = $(foreach v,$(VERSIONS),$(eval $(call variant_rules,$v,$1,$2,$3)))
define variant_rules
$B/o/$1/$2.o: $3 Makefile | $(HEADERS_$1)
	@mkdir -p $$(@D)
	@$(CC412) $(call SDKOPT,$1) $(INC_$1) $4 $(EXTRA) -c $$< -o $$@
endef

# $(call sdl_rules,version) : programmes qui utilisent SDL
SDL_TESTS := sdl sdlblit sdlrle sdlmix sdlgame sdlgame_rle
define sdl_rules
$(patsubst %,$B/o/$1/t_%.o,$(SDL_TESTS) slcd): $(LIBSDL_$1)
$(SDL_TESTS:%=$B/o/$1/t_%.o): OPTIONS := -I$(OUT_$1)/include/SDL
$B/o/$1/t_slcd.o: OPTIONS := -DNDEBUG -I$(OUT_$1)/include/SDL -I$(SDK_$1)/src/SDL/src/video/slcd \
	-I$(SDK_$1)/samples/sdl_hello_world
$(patsubst %,$B/bin/$1/%,$(SDL_TESTS) slcd): $(LIBSDL_$1)
endef
$(foreach v,$(VERSIONS),$(eval $(call sdl_rules,$v)))

# Outils qui tournent directement sur l'ordinateur
$B/mipsim: mipsim.c
	@mkdir -p $(@D)
	@gcc -O2 -Wall -fno-strict-aliasing $< -o $@
$B/pcmdiff $B/ieee: $B/%: %.c src/float_ops.h
	@mkdir -p $(@D)
	@gcc -O2 -Wall $< -o $@

# ---------------------------------------------------------------- Tests

# $(call test,nom,objets[,options de mipsim[,éditeur de liens[,versions]]])
# L'ordre des objets fixe les adresses, donc les conflits de cache : le changer modifie un peu les durées.
test = $(foreach v,$(or $5,$(VERSIONS)),$(eval $(call run_rules,$v,$1,$2,$3,$4)))$(eval \
	$(call result_rules,$1,$(or $5,$(VERSIONS))))
define run_rules
BINARIES += $1/$2
$B/bin/$1/$2: $(patsubst %,$B/o/$1/%.o,$3) $(LIBGCC_$1) bench.ld Makefile
	@mkdir -p $$(@D) $B/log/$1
	@$(or $5,$(LD412)) $(LDFLAGS) -o $$@ $$(filter %.o,$$^) --start-group $$(filter %.a,$$^) --end-group \
		2> $B/log/$1/$2.txt || { cat $B/log/$1/$2.txt; false; }
$B/out/$1/$2.out: $B/bin/$1/$2 $B/mipsim Makefile
	@mkdir -p $$(@D)
	@timeout 600 $B/mipsim $4 $$< > $$@ 2> $$(@:.out=.err) || echo "rc=$$$$?" >> $$(@:.out=.err)
endef

# $(call result_rules,nom,versions) : réunit les résultats d'un test, sauf la sortie 1 si elle n'est pas du texte
BINARY := mad% ogg% float2 printf
define result_rules
TESTS += $1
$B/out/$1.txt: $(2:%=$B/out/%/$1.out) merge.awk
	@{ $(if $(filter $(BINARY),$1),,$(call merge,$1.out,$2);) $(call merge,$1.err,$2); } > $$@
	@echo "  $1"
endef
merge = $(if $(filter %profile.err,$1),for v in $2; do echo "$$$$v"; cat $B/out/$$$$v/$1; done,$(if \
	$(word 2,$2),awk -f merge.awk,cat) $(2:%=$B/out/%/$1))

# Fonctions mémoire, dessin, image type
LIBC  := string uclibc_memcmp
DRAW  := graphics sprite display fixmath stubs $(LIBC)
FRAME := start t_frame $(DRAW)
$(call test,string,start t_string $(LIBC))
$(call test,sizes,start t_sizes $(LIBC))
$(call test,gfx,start t_gfx $(DRAW))
$(call test,edges,start t_edges $(DRAW))
$(call test,effects,start t_effects $(DRAW),,,apres)
$(call test,display,start t_display display stubs_nolcd $(LIBC),-n 4000000000)
$(call variant,stubs_nolcd,src/stubs.c,-DNO_LCD)
$(call test,frame,$(FRAME))
$(call test,frame_profile,start t_profile $(DRAW),-p)
$(call variant,t_profile,src/t_frame.c,-DPROFILE)
# La même image type avec une mémoire vive plus rapide, puis plus lente
$(call test,frame_mem0,$(FRAME),-f 0 -w 0)
$(call test,frame_mem25,$(FRAME),-f 25 -w 20)
$(call test,frame_mem60,$(FRAME),-f 60 -w 50)
$(call test,frame_mem80,$(FRAME),-f 80 -w 60)
# Sans l'instruction pref 4
$(call test,frame_nopref4,$(FRAME),-d,,apres)

# Sans l'instruction pref 30
NOPREF = $(patsubst graphics,graphics_nopref30,$(1:string=string_nopref30))
$(eval $(call variant_rules,apres,string_nopref30,$(SDK_apres)/src/libc/string.c,-O3 -DNO_PREF30))
$(eval $(call variant_rules,apres,graphics_nopref30,$(SDK_apres)/src/sml/graphics.c,-DNO_PREF30))
$(call test,string_nopref30,start t_string $(call NOPREF,$(LIBC)),,,apres)
$(call test,gfx_nopref30,start t_gfx $(call NOPREF,$(DRAW)),,,apres)
$(call test,frame_nopref30,$(call NOPREF,$(FRAME)),,,apres)

# Avec des couleurs de 32 bits (option SML_COLOR_32BIT de la SML)
$(foreach o,src/t_gfx src/t_edges src/t_effects $(addprefix $(SDK_apres)/src/sml/,graphics sprite),$(eval \
	$(call variant_rules,apres,$(notdir $o)_32bit,$o.c,-DSML_COLOR_32BIT)))
$(call test,gfx_32bit,start t_gfx_32bit graphics_32bit sprite_32bit display fixmath stubs $(LIBC),,,apres)
$(call test,edges_32bit,start t_edges_32bit graphics_32bit sprite_32bit display fixmath stubs $(LIBC),,,apres)
$(call test,effects_32bit,start t_effects_32bit graphics_32bit sprite_32bit display fixmath stubs $(LIBC),,,apres)

# Options propres à libm dans son Makefile
LIBM_OPT := -fno-strict-aliasing -D_IEEE_LIBM

# Son, virgule fixe, TGA, SDL, allocation, nombres flottants
$(call test,sound,start t_snd fixmath stubs $(LIBC))
$(call test,play,start t_play sound mtaudio stubs_noos $(LIBC))
$(call variant,stubs_noos,src/stubs.c,-DNO_OS)
$(call test,wav,start stdio_names t_wav wav stdio stubs $(LIBC))
$(call test,fixmath,start t_fix fixmath stubs $(LIBC))
$(call test,fixmath2,start t_fix2 fixmath stubs $(LIBC))
$(call test,trig,start t_trig fixmath string stubs_strict,-n 100000000)
$(call test,tga,start stdio_names t_tga graphics sprite fixmath display stdio stubs $(LIBC))
$(call test,stdio,start stdio_names t_stdio stdio stubs $(LIBC))
$(call test,resource,start stdio_names t_resource stdio ctype $(LIBC),,,apres)
$(call test,sdl,start t_sdl stubs $(LIBC))
$(call test,sdlblit,start t_sdlblit stubs $(LIBC))
$(call test,sdlrle,start t_sdlrle stubs $(LIBC))
$(call test,sdlmix,start t_sdlmix stubs $(LIBC))
$(call test,sdlgame,start t_sdlgame stubs $(LIBC))
# La même image avec l'option SDL_RLEACCEL et un fond décalé d'un pixel
$(foreach v,$(VERSIONS),$(eval $(call variant_rules,$v,t_sdlgame_rle,src/t_sdlgame.c,-DRLE -DSHIFT=1 $$(OPTIONS))))
$(call test,sdlgame_rle,start t_sdlgame_rle stubs $(LIBC))
$(call test,slcd,start t_slcd control timer time malloc snprintf stubs_strict $(LIBC))
$(call test,misc,start t_misc malloc snprintf stubs_libc string)
$(call variant,stubs_libc,src/stubs.c,-DREAL_LIBC)
$(call test,printf,start t_printf malloc snprintf stubs_libc string)
$(call test,fprintf,start stdio_names t_fprintf stdio snprintf stubs $(LIBC))
$(call test,float,start t_float string)
$(call test,float2,start t_float2 string)

# Les calculs de float2 suivent-ils la norme IEEE 754 ?
TESTS += float_ieee
$B/out/float_ieee.txt: $B/ieee $(VERSIONS:%=$B/out/%/float2.out)
	@cd $B/out && ../ieee $(VERSIONS:%=%/float2.out) > $(@F)
	@echo "  float_ieee"

# Textes de sprintf(), comparés à ceux de la bibliothèque C de Linux
TESTS += printf_linux
$B/printf_host: src/t_printf.c
	@mkdir -p $(@D)
	@gcc -O2 -w -DHOST $< -o $@
$B/out/printf_linux.txt: $B/printf_host $(VERSIONS:%=$B/out/%/printf.out)
	@$B/printf_host > $B/out/printf_host.out
	@for v in $(VERSIONS); do \
		paste -d '\n' $B/out/printf_host.out $B/out/$$v/printf.out | awk -v v=$$v 'NR % 2 { s = $$0; next } \
			s != $$0 { n++ } END { print v " : " n + 0 " textes faux sur " NR / 2 }'; \
	done > $@
	@echo "  printf_linux"

# Fonctions float de libm : durée dans le simulateur, puis précision sur l'ordinateur
LIBM := e_atan2 e_rem_pio2 e_sqrt f_asin f_atan2 f_round f_sqrt f_trig k_cos k_rem_pio2 k_sin k_standard s_atan \
        s_copysign s_fabs s_finite s_floor s_isnan s_lib_version s_matherr s_rint s_scalbn s_sin w_atan2 w_sqrt
$(foreach o,$(LIBM),$(eval $(call variant_rules,apres,libm_$o,$(SDK_apres)/src/libm/$o.c,$(LIBM_OPT))))
$(call test,libm,start t_libm $(LIBM:%=libm_%) stubs $(LIBC),,,apres)
FLOATS := sinf cosf tanf sqrtf atanf atan2f asinf acosf floorf ceilf fabsf expf logf log10f powf fmodf
TESTS  += float_all
$B/floatall: floatall.c $(wildcard $(SDK_apres)/src/libm/f_*) $(SDK_apres)/src/libm/math.h Makefile
	@mkdir -p $B/o/host
	@for f in $(SDK_apres)/src/libm/f_*.c; do \
		gcc -O2 -w -fno-builtin -fno-strict-aliasing $(foreach f,$(FLOATS),-D$f=sdk_$f) -c $$f \
			-o $B/o/host/$$(basename $$f .c).o || exit 1; \
	done
	@gcc -O2 -Wall -fopenmp $< $B/o/host/f_*.o -lm -o $@
$B/out/float_all.txt: $B/floatall
	@mkdir -p $(@D)
	@$< > $@
	@echo "  float_all"

# Virgule fixe sur toutes les valeurs, sans passer par le simulateur
define fixall_rules
$B/fixall_$1: fixall.c $(SDK_$1)/src/sml/fixmath.c $(SDK_$1)/src/sml/fixmath.h
	@mkdir -p $$(@D)
	@gcc -O2 -fopenmp $(if $(filter avant,$1),-DORIGINAL) -I$(SDK_$1)/src/sml $$< -o $$@ -lm
$B/out/$1/fix_all.out: $B/fixall_$1
	@mkdir -p $$(@D)
	@$$< > $$@; : > $$(@:.out=.err)
endef
$(foreach v,$(VERSIONS),$(eval $(call fixall_rules,$v)))
$(eval $(call result_rules,fix_all,$(VERSIONS)))

# Bugs
BUGS := display fixmath malloc uclibc_memcmp string stubs_bugs
$(call test,bugs,start t_bugs $(BUGS))
$(call test,bugs_sqrt,start t_bugs_neg $(BUGS),-n 60000000)
$(call variant,t_bugs_neg,src/t_bugs.c,-DNEG)
$(call variant,stubs_bugs,src/stubs.c,-DREAL_LIBC -DNO_LCD)
$(call test,bugs2,start stdio_names t_bugs2 display graphics fixmath mtaudio malloc stdio string sys_time \
	uclibc_memcmp emc stubs_strict)
$(call test,bugs3,start t_bugs3 display graphics sprite fixmath malloc time $(LIBC) stubs_strict)
$(call test,bugs_mixer,start t_mixbug stubs $(LIBC),-n 300000000)
$(call test,clip,start t_clip graphics sprite display fixmath stubs $(LIBC))
$(call test,exit,start t_exit malloc string stubs_strict)
$(call test,malloc,start t_malloc malloc string stubs_strict)
$(call test,time,start t_time time sys_time stubs_strict)
$(call test,hw,start t_hw cpm cpu emc dma stubs_nodelay $(LIBC),-c)
$(call variant,stubs_nodelay,src/stubs.c,-DNO_OS)

# Anciennes copies rapides, désactivées dans le SDK d'origine : le code en commentaire dans string.c et memcpy.c
$(call test,old_memcpy,start t_old memcpy string,,,avant)
$B/o/avant/t_old.o: OPTIONS := -I$B
$B/o/avant/t_old.o: $B/old_memcpy.inc
$B/old_memcpy.inc: $(SDK_avant)/src/libc/string.c
	@sed -e '279,314!d' -e 's,/\*if,if,' -e 's,\*/{,,' $< > $@

# assert() dans une application : édition de liens sans NDEBUG, puis avec
$(call variant,t_assert_ndebug,src/t_assert.c,-DNDEBUG)
define assert_rules
ASSERT_$1 := $(addprefix $B/o/$1/,start.o assert.o string.o)
$B/out/$1/assert.out: $B/o/$1/t_assert.o $B/o/$1/t_assert_ndebug.o $$(ASSERT_$1) bench.ld
	@mkdir -p $$(@D) $B/bin/$1 $B/log/$1
	@for t in t_assert t_assert_ndebug; do \
		if $(LD412) -T bench.ld -o $B/bin/$1/$$$$t $B/o/$1/$$$$t.o $$(ASSERT_$1) $(LIBGCC_$1) \
				2> $B/log/$1/$$$$t.txt; then \
			echo "$$$$t : edition de liens reussie"; \
		else \
			echo "$$$$t : edition de liens impossible," \
				$$$$(grep -o 'undefined reference.*' $B/log/$1/$$$$t.txt | sort -u); \
		fi; \
	done > $$@; : > $$(@:.out=.err)
endef
$(foreach v,$(VERSIONS),$(eval $(call assert_rules,$v)))
$(eval $(call result_rules,assert,$(VERSIONS)))

# $(call option,nom,compilateur et options,éditeur de liens) : image type compilée avec d'autres options
option = $(foreach v,$(VERSIONS),$(foreach d,$(SOURCES_$v),$(eval $(call option_rules,$v,$d,opt_$1,$2))))$(call \
	test,opt_$1,start $(addprefix opt_$1/,t_frame graphics sprite display fixmath string) stubs uclibc_memcmp,,$3)
define option_rules
$B/o/$1/$3/%.o: $2/%.c Makefile | $(HEADERS_$1)
	@mkdir -p $$(@D)
	@$4 $(INC_$1) $(EXTRA) -c $$< -o $$@
endef
$(call option,O3_sdk,$(CC412) $(ARCH) -O3 -finline-functions -fno-builtin)
$(call option,O2,$(CC412) $(ARCH) -O2 -fno-builtin)
$(call option,Os,$(CC412) $(ARCH) -Os -fno-builtin)
$(call option,O3_4kc,$(CC412) $(ARCH) -O3 -finline-functions -fno-builtin -mtune=4kc)
$(call option,O3_unroll,$(CC412) $(ARCH) -O3 -fno-builtin -funroll-loops)
$(call option,gcc12_O2,$(CC12) $(ARCH12) -O2,$(LD12))
$(call option,gcc12_O3,$(CC12) $(ARCH12) -O3,$(LD12))
$(call option,gcc12_O2_4kc,$(CC12) $(ARCH12) -O2 -mtune=4kc,$(LD12))

# Taille du code de graphics.c selon ces options
OPTIONS_TESTED := $(filter opt_%,$(TESTS))
TESTS += opt_size
$B/out/opt_size.txt: $(foreach v,$(VERSIONS),$(OPTIONS_TESTED:%=$B/bin/$v/%))
	@for t in $(OPTIONS_TESTED); do \
		echo "graphics.o, $$t :" $$(for v in $(VERSIONS); do \
			mipsel-linux-size $B/o/$$v/$$t/graphics.o | awk 'NR == 2 { print $$1 }'; done) octets; \
	done > $@
	@echo "  opt_size"

# $(call codec,nom,bibliothèque,objets,fichier audio,compilateur et options[,éditeur de liens[,versions[,options de mipsim]]])
codec = $(foreach v,$(or $7,$(VERSIONS)),$(foreach d,src $(SDK_$v)/src/$2,$(eval \
	$(call codec_rules,$v,$1,$2,$5,$d))))$(call \
	test,$1,start $(addprefix $1/,$3) $4 stubs $(LIBC) uclibc_qsort,$8,$6,$7)
define codec_rules
$B/o/$1/$2/%.o: $5/%.c Makefile $(SDK_$1)/src/$3/Makefile | $(HEADERS_$1)
	@mkdir -p $$(@D)
	@$(subst @OPT@,$(OPT_$1),$4) \
		$(filter-out $(if $(findstring OPT_SPEED,$4),-DOPT_ACCURACY),$($3_$1)) -I$(SDK_$1)/src/$3 $(INC_$1) \
		$(EXTRA) -c $$< -o $$@
endef
# @OPT@ devient les options de chaque SDK
CODEC := $(CC412) $(ARCH) -fno-builtin -D_DEBUG
# Options de décodage, lues dans les Makefiles de libmad et de Tremor
$(foreach v,$(VERSIONS),$(eval libmad_$v := $(shell sed -n 's/\r//; s/^MAD_OPTS *= *//p' $(SDK_$v)/src/libmad/Makefile)))
$(foreach v,$(VERSIONS),$(eval tremor_$v := -DHAVE_ALLOCA_H))
MAD := bit fixed frame huffman layer12 layer3 stream synth t_mad timer
OGG := bitwise block codebook floor0 floor1 framing info mapping0 mdct registry res012 sharedbook synthesis \
       t_ogg vorbisbuffer vorbisfile window
$(call codec,mad,libmad,$(MAD),media_mp3,$(CODEC) @OPT@)
$(call codec,mad_O3,libmad,$(MAD),media_mp3,$(CODEC) -O3 -finline-functions,,apres)
$(call codec,mad_speed,libmad,$(MAD),media_mp3,$(CODEC) @OPT@ -DOPT_SPEED,,apres)
$(call codec,mad_gcc12_O2,libmad,$(MAD),media_mp3,$(CC12) $(ARCH12) -O2,$(LD12),apres)
$(call codec,mad_profile,libmad,$(MAD),media_mp3,$(CODEC) @OPT@,,,-p)
$(call codec,ogg,tremor,$(OGG),media_ogg,$(CODEC) @OPT@)
$(call codec,ogg_O3,tremor,$(OGG),media_ogg,$(CODEC) -O3 -finline-functions,,apres)
$(call codec,ogg_gcc12_O2,tremor,$(OGG),media_ogg,$(CC12) $(ARCH12) -O2,$(LD12),apres)
$(call codec,ogg_gcc12_O3,tremor,$(OGG),media_ogg,$(CC12) $(ARCH12) -O3,$(LD12),apres)
$(call codec,ogg_profile,tremor,$(OGG),media_ogg,$(CODEC) @OPT@,,,-p)
# Source qui ne permet pas de revenir en arrière
$(call codec,ogg_stream,tremor,$(OGG),media_ogg,$(CODEC) @OPT@ -DSTREAM)

# Écarts entre les sons décodés
TESTS += mad_diff
MAD_SOUNDS := avant/mad.out $(addprefix apres/,mad.out mad_O3.out mad_speed.out mad_gcc12_O2.out)
$B/out/mad_diff.txt: $B/pcmdiff $(MAD_SOUNDS:%=$B/out/%)
	@cd $B/out && ../pcmdiff $(MAD_SOUNDS) > $(@F)
	@echo "  mad_diff"

# ---------------------------------------------------------------- Commandes

test: $(TESTS:%=$B/out/%.txt)
	@./compare.sh $(TESTS)

# ./run.sh <nom> : lance un seul test et affiche son résultat
.PHONY: $(TESTS)
$(TESTS): %: $B/out/%.txt
	@cat $<

# QEMU exécute les mêmes programmes : les résultats des calculs doivent être identiques.
# Tests exclus : ceux qui n'écrivent rien sur stdout, qui touchent au matériel, qui ne se terminent pas ou qui se
# passent du simulateur.
QEMU_EXCLUDED := %misc %bugs2 %time %hw avant/bugs_sqrt avant/bugs_mixer avant/trig avant/ogg_stream
QEMU_TESTS    := $(filter-out $(QEMU_EXCLUDED),$(BINARIES))
qemu: $(QEMU_TESTS:%=$B/qemu/%.ok)
	@echo "$(words $^) programmes donnent les mêmes résultats dans QEMU."
$B/qemu/%.ok: $B/bin/% $B/out/%.out
	@mkdir -p $(@D)
	@timeout 600 qemu-mipsel $< > $B/qemu/$*.out 2> /dev/null; cmp $B/out/$*.out $B/qemu/$*.out
	@touch $@

# Compile tout le SDK avec son propre script, sur une copie, puis chaque exemple. Lance ensuite dans le simulateur
# l'application de test des auteurs du SDK (dingoo_sdk/test), avec les bibliothèques entières, puis les exemples.
SAMPLES := $(notdir $(patsubst %/Makefile,%,$(wildcard $(SDK_apres)/samples/*/Makefile)))
TESTAPP := t_app.c 'stubs.c -DREAL_LIBC -DWHOLE_LIBC -DNO_LCD' start.S stdio_names.S \
           'media.S -DMEDIA="$(abspath $(SDK_apres))/test/testimg.tga"'
.PHONY: $(SAMPLES:%=sample_%) $(SAMPLES:%=run_%)
sdk: export DINGOO_SDK := $(abspath $B/sdk_complet)
sdk: $B/mipsim
	@rm -rf $(DINGOO_SDK) && cp -R $(SDK_apres) $(DINGOO_SDK)
	@mkdir -p $B/log $B/o/app
	@cd $(DINGOO_SDK) && bash ./install > ../log/sdk.txt 2>&1
	@$(MAKE) $(SAMPLES:%=sample_%)
	@echo "SDK compilé, avec ses $(words $(SAMPLES)) exemples. Application de test :"
	@$(MAKE) -C $(DINGOO_SDK)/test CC='$(CC412) -w -Dmain=app_main' main.o > $B/log/app.txt 2>&1
	@for f in $(TESTAPP); do \
		name=$${f%% *}; $(CC412) $(call SDKOPT,apres) -w -I$(DINGOO_SDK)/include -Isrc -c src/$$f -o $B/o/app/$${name%.*}.o || exit 1; \
	done
	@$(LD412) $(LDFLAGS) $(foreach f,printf fprintf sprintf abort,--defsym $f=_$f) -o $B/app $B/o/app/*.o \
		$(DINGOO_SDK)/test/main.o -L$(DINGOO_SDK)/lib --start-group -lsml -lc -lm -lgcc --end-group 2>> $B/log/app.txt
	@$B/mipsim $B/app
	@$(MAKE) $(SAMPLES:%=run_%)
	@cd $B/out/apps && for f in $(SAMPLES); do echo "$$f :"; cat $$f.txt; done > ../apps.txt
	@./compare.sh apps
$(SAMPLES:%=sample_%): sample_%:
	@$(MAKE) -C $(DINGOO_SDK)/samples/$* > $B/log/$@.txt 2>&1 || { tail -n 30 $B/log/$@.txt; false; }

# Lance un exemple avec firmware.c, qui contient l'application et les autres fichiers de son dossier. Deux exemples n'ont pas
# de fichiers à montrer : ceux de VIEWED les remplacent.
VIEWED := $(addprefix $(abspath $(SDK_apres))/,test/testimg.tga samples/sml_sprite_demo/sprite0.tga)
$(SAMPLES:%=run_%): run_%: $B/o/apres/start.o $B/o/apres/firmware.o | $B/mipsim
	@mkdir -p $B/o/apps $B/bin/apps $B/out/apps
	@{ echo '.globl app, files'; echo '.section .data.files'; echo 'files:'; echo '.section .rodata'; \
		for f in $(if $(filter tga_viewer_sim posix_readdir,$*),$(VIEWED)) $$(find $(DINGOO_SDK)/samples/$* -type f | \
				grep -vE '\.(c|cpp|h|o|elf|bin|app|sim|opendingux)$$|/Makefile$$' | sort); do \
			printf '1: .asciiz "%s"\n.align 5\n2: .incbin "%s"\n3: .byte 0\n' $${f##*/} $$f; \
			printf '.section .data.files\n.word 1b, 2b, 3b\n.section .rodata\n'; \
		done; \
		printf '.align 5\napp: .incbin "%s"\n' $(DINGOO_SDK)/samples/$*/*.[as][pi][pm]; \
		echo '.section .data.files'; echo '.word 0, 0, 0'; } > $B/o/apps/$*.S
	@$(CC412) $(ARCH) -c $B/o/apps/$*.S -o $B/o/apps/$*.o
	@$(LD412) $(LDFLAGS) --fatal-warnings -o $B/bin/apps/$* $^ $B/o/apps/$*.o
	@timeout 300 $B/mipsim -c $B/bin/apps/$* > $B/out/apps/$*.ppm 2> $B/out/apps/$*.txt || true

# Compile les bibliothèques C du SDK avec GCC 12, sur une copie, avec les seules options de leurs Makefiles.
# Les en-têtes que le SDK ne fournit pas, comme pwd.h, viennent de la toolchain officielle, comme d'habitude.
CLIBS := jz4740 libc sml smlgui libm modplay zlib libpng freetype tremor libmikmod/dingoo libmad SDL
gcc12: export DINGOO_SDK := $(abspath $B/sdk_gcc12)
gcc12: $(HEADERS_apres)
	@rm -rf $(DINGOO_SDK) && mkdir -p $(DINGOO_SDK)/bin $(DINGOO_SDK)/lib $B/log
	@cp -R $(SDK_apres)/src $(OUT_apres)/include $(DINGOO_SDK) && find $(DINGOO_SDK)/src -name '*.o' -delete
	@printf '#!/bin/sh\nexec $(CC12) -w -isystem $(MIPSTOOLS)/mipsel-linux/include "$$@"\n' \
		> $(DINGOO_SDK)/bin/mipsel-linux-gcc
	@chmod +x $(DINGOO_SDK)/bin/mipsel-linux-gcc
	@for lib in $(CLIBS); do \
		PATH=$(DINGOO_SDK)/bin:$$PATH $(MAKE) -k -C $(DINGOO_SDK)/src/$$lib; \
	done > $B/log/gcc12.txt 2>&1; true
	@echo "$$(find $(DINGOO_SDK)/src -name '*.o' | wc -l) fichiers C compilés," \
		"$$(grep -cE '[0-9]: (fatal )?error: ' $B/log/gcc12.txt) erreur(s)"
	@grep -oE '[^ /]*:[0-9]*:[0-9]*: (fatal )?error: .*' $B/log/gcc12.txt | sort | uniq -c
	@echo "Boucles de string.c remplacées par un appel à memset :"
	@for o in -fno-builtin -fbuiltin; do \
		$(CC12) $(ARCH) $(INC_apres) -O3 $$o -w -S -o - $(SDK_apres)/src/libc/string.c \
			| awk -v o=$$o -F: '/^[a-z_]+:/ { f = $$1 } /\tmemset$$/ { n = n " " f "()" } \
				END { print "  " o " :" (n ? n : " aucune") }'; \
	done

clean:
	@rm -rf $B/*

-include $(shell find $B/o -name '*.d' 2> /dev/null)
