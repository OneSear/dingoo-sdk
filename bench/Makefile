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

# Sans cette ligne, make veut refaire des fichiers du SDK : « new » avec new.cpp, ou mikmod.info avec mikmod.texi, quand le
# second est le plus récent. Cela dépend de l'ordre dans lequel git clone écrit les fichiers.
.SUFFIXES:
.DELETE_ON_ERROR:
.SECONDARY:
.PHONY: test qemu sdk origine vitesse gcc12 clean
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
		libmikmod/dingoo libmad SDL $(if $(filter apres,$1),fgl pthread); do \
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
# Fichiers que les Makefiles du SDK compilent avec d'autres options
TUNE := -mtune=r4000
$(patsubst $(SDK_apres)/src/sml/%.c,$B/o/apres/%.o,$(wildcard $(SDK_apres)/src/sml/*.c)): OPTIONS := $(TUNE)
$B/o/apres/string.o: OPTIONS := -O3
$B/o/apres/fixmath.o: OPTIONS := -O3 -finline-functions

# $(call asm_rules,version)
define asm_rules
$B/o/$1/%.o: src/%.S
	@mkdir -p $$(@D)
	@$(CC412) $(ARCH) $(EXTRA) -c $$< -o $$@
$B/o/$1/%.o: $(SDK_$1)/src/libc/%.S Makefile | $(HEADERS_$1)
	@mkdir -p $$(@D)
	@$(CC412) $(ARCH) $(INC_$1) $(EXTRA) -c $$< -o $$@
$B/o/$1/%.o: $(SDK_$1)/src/sml/%.S Makefile | $(HEADERS_$1)
	@mkdir -p $$(@D)
	@$(CC412) $(ARCH) $(INC_$1) $(EXTRA) -c $$< -o $$@
$B/o/$1/media_%.o: src/media.S media/t.%
	@mkdir -p $$(@D)
	@$(CC412) $(ARCH) -DMEDIA='"media/t.$$*"' -c $$< -o $$@
endef
$(foreach v,$(VERSIONS),$(eval $(call asm_rules,$v)))
# Dans le SDK d'origine, tout est dans string.c, et il n'y a ni décodeur ADPCM ni boucles pour le MXU
$(foreach o,mips32_string adpcm mxu_loops mxu_convert blend display_create display_mxu sound_mxu scale scale_mxu,$B/o/avant/$o.o): Makefile
	@mkdir -p $(@D)
	@$(CC412) $(ARCH) -x assembler -c /dev/null -o $@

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
# Un résultat long à obtenir n'a son nom qu'une fois complet (.part jusque-là) : si la machine s'arrête d'un coup, le
# lancement suivant le refait.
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
	@timeout 600 $B/mipsim $4 $$< > $$@.part 2> $$(@:.out=.err) || echo "rc=$$$$?" >> $$(@:.out=.err)
	@mv $$@.part $$@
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
MEM   := string mips32_string
MXU   := mxu_usable mxu_loops mxu_convert blend display_mxu sound_mxu scale_mxu
LIBC  := $(MEM) uclibc_memcmp $(MXU)
DRAW  := graphics sprite display display_create scale fixmath stubs $(LIBC)
FRAME := start t_frame $(DRAW)
$(call test,string,start t_string $(LIBC))
$(call test,string_all,start t_string_all strings $(LIBC),-c,,apres)
$(call test,sizes,start t_sizes $(LIBC))
$(call test,gfx,start t_gfx $(DRAW))
$(call test,edges,start t_edges $(DRAW))
$(call test,effects,start t_effects $(DRAW),,,apres)
$(call test,display,start t_display display display_create scale stubs_nolcd $(LIBC),-n 9000000000)
$(call test,zones,start t_zones display display_create scale stubs_nolcd $(LIBC),-n 9000000000,,apres)
$(eval $(call variant_rules,apres,t_zones,src/t_display.c,-DZONES))
$(call variant,stubs_nolcd,src/stubs.c,-DNO_LCD)
$(call test,scale,start t_scale scale stubs $(LIBC),-n 6000000000,,apres)
# Le cache vidé au hasard : une interruption peut prendre la place de n'importe quelle ligne à n'importe quel moment
$(call test,string_cache,start t_string_all strings $(LIBC),-c -z 300,,apres)
$(call test,playstation,start t_playstation display display_create scale stubs_nolcd $(LIBC),-n 9000000000,,apres)
$(eval $(call variant_rules,apres,t_playstation,src/t_display.c,-DPSX))
$(call test,playstation_nomxu,start t_playstation display display_create scale stubs_nolcd $(LIBC),-n 9000000000 -x 1,,apres)
$(call test,display_cache,start t_cache display display_create scale stubs_nolcd $(LIBC),-n 9000000000 -z 300,,apres)
$(eval $(call variant_rules,apres,t_cache,src/t_display.c,-DZONES -DCACHE))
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
$(eval $(call variant_rules,apres,mips32_string_nopref30,$(SDK_apres)/src/libc/mips32_string.S,-DNO_PREF30))
$(eval $(call variant_rules,apres,graphics_nopref30,$(SDK_apres)/src/sml/graphics.c,$(TUNE) -DNO_PREF30))
$(call test,string_nopref30,start t_string $(call NOPREF,$(LIBC)),,,apres)
$(call test,gfx_nopref30,start t_gfx $(call NOPREF,$(DRAW)),,,apres)
$(call test,frame_nopref30,$(call NOPREF,$(FRAME)),,,apres)

# Avec des couleurs de 32 bits (option SML_COLOR_32BIT de la SML)
$(foreach o,src/t_gfx src/t_edges src/t_effects $(addprefix $(SDK_apres)/src/sml/,graphics sprite),$(eval \
	$(call variant_rules,apres,$(notdir $o)_32bit,$o.c,$(if $(findstring /sml/,$o),$(TUNE)) -DSML_COLOR_32BIT)))
$(call test,gfx_32bit,start t_gfx_32bit graphics_32bit sprite_32bit display display_create scale fixmath stubs $(LIBC),,,apres)
$(call test,edges_32bit,start t_edges_32bit graphics_32bit sprite_32bit display display_create scale fixmath stubs $(LIBC),,,apres)
$(call test,effects_32bit,start t_effects_32bit graphics_32bit sprite_32bit display display_create scale fixmath stubs $(LIBC),,,apres)

# Options propres à libm dans son Makefile
LIBM_OPT := -fno-strict-aliasing -D_IEEE_LIBM

# time.c sans le compteur du JZ4740, que QEMU n'a pas : l'horloge avance par pas de 10 ms, comme sur la Gemei A330
$(foreach v,$(VERSIONS),$(eval $(call variant_rules,$v,time_10ms,$(SDK_$v)/src/libc/time.c,-UMPU_JZ4740)))

# Son, virgule fixe, TGA, SDL, allocation, nombres flottants
$(call test,sound,start t_snd adpcm fixmath stubs $(LIBC))
$(call test,play,start t_play sound mtaudio adpcm stubs_noos $(LIBC))
$(call test,stream,start t_stream mtaudio_stream $(LIBC),,,apres)
$(call test,adpcm,start t_adpcm adpcm,,,apres)
$(call variant,stubs_noos,src/stubs.c,-DNO_OS)
$(call test,wav,start stdio_names t_wav wav adpcm stdio stubs $(LIBC))
$(call test,fixmath,start t_fix fixmath stubs $(LIBC))
$(call test,fixmath2,start t_fix2 fixmath stubs $(LIBC))
$(call test,trig,start t_trig fixmath $(MEM) stubs_strict,-n 100000000)
$(call test,tga,start stdio_names t_tga graphics sprite fixmath display display_create scale stdio stubs $(LIBC))
$(call test,stdio,start stdio_names t_stdio stdio stubs $(LIBC))
$(call test,resource,start stdio_names t_resource stdio ctype $(LIBC),,,apres)
$(call test,sdl,start t_sdl time stubs $(LIBC))
$(call test,sdlblit,start t_sdlblit time_10ms stubs $(LIBC))
$(call test,sdlrle,start t_sdlrle time_10ms stubs $(LIBC))
$(call test,sdlmix,start t_sdlmix time_10ms stubs $(LIBC))
$(call test,sdlgame,start t_sdlgame time_10ms stubs $(LIBC))
# La même image avec l'option SDL_RLEACCEL et un fond décalé d'un pixel
$(foreach v,$(VERSIONS),$(eval $(call variant_rules,$v,t_sdlgame_rle,src/t_sdlgame.c,-DRLE -DSHIFT=1 $$(OPTIONS))))
$(call test,sdlgame_rle,start t_sdlgame_rle time_10ms stubs $(LIBC))
$(call test,slcd,start t_slcd control timer time_10ms malloc snprintf stubs_strict $(LIBC))
$(call test,blend,start t_blend stubs $(LIBC),,,apres)
# Les instructions du MXU, puis les tests où le SDK s'en sert, comme s'il ne pouvait pas le faire
$(call test,mxu_codes,start t_mxu $(MEM),,,apres)
$(call test,blend_nomxu,start t_blend stubs $(LIBC),-x 1,,apres)
$(call test,sdlmix_nomxu,start t_sdlmix time_10ms stubs $(LIBC),-x 1,,apres)
$(call test,sound_nomxu,start t_snd adpcm fixmath stubs $(LIBC),-x 1,,apres)
$(call test,display_nomxu,start t_display display display_create scale stubs_nolcd $(LIBC),-n 9000000000 -x 1,,apres)
$(call test,zones_nomxu,start t_zones display display_create scale stubs_nolcd $(LIBC),-n 9000000000 -x 1,,apres)
$B/bin/apres/sdlmix_nomxu: $(LIBSDL_apres)
$(call test,misc,start t_misc malloc snprintf stubs_libc $(MEM))
$(call variant,stubs_libc,src/stubs.c,-DREAL_LIBC)
$(call test,printf,start t_printf malloc snprintf stubs_libc $(MEM))
$(call test,fprintf,start stdio_names t_fprintf stdio snprintf stubs $(LIBC))
$(call test,float,start t_float $(MEM))
$(call test,float2,start t_float2 $(MEM))

# Les calculs de float2 suivent-ils la norme IEEE 754 ?
TESTS += float_ieee
$B/out/float_ieee.txt: $B/ieee $(VERSIONS:%=$B/out/%/float2.out)
	@cd $B/out && ../ieee $(VERSIONS:%=%/float2.out) > $(@F)
	@echo "  float_ieee"

# Textes de sprintf(), comparés à ceux de la bibliothèque C de Linux
TESTS += printf_linux
$B/printf_host: src/t_printf.c src/bench.h
	@mkdir -p $(@D)
	@gcc -O2 -w -DHOST $< -o $@
$B/out/printf_linux.txt: $B/printf_host $(VERSIONS:%=$B/out/%/printf.out)
	@$B/printf_host > $B/out/printf_host.out
	@for v in $(VERSIONS); do \
		paste -d '\n' $B/out/printf_host.out $B/out/$$v/printf.out | awk -v v=$$v 'NR % 2 { s = $$0; next } \
			s != $$0 { n++ } END { print v " : " n + 0 " textes faux sur " NR / 2 }'; \
	done > $@
	@echo "  printf_linux"

# Fonctions de libm : durée dans le simulateur, puis précision sur l'ordinateur. Les cas spéciaux des fonctions double sont
# comparés à ceux des fonctions d'origine.
LIBM := d_atan d_explog d_fmod d_hypot d_round d_scale d_sqrt d_trig f_asin f_atan2 f_exp f_fmod f_log f_log2 f_pow f_round \
        f_scale f_sqrt f_trig
FLOATS   := sinf cosf tanf sqrtf atanf atan2f asinf acosf floorf ceilf fabsf expf logf log10f powf fmodf frexpf ldexpf modff
DOUBLES  := sin cos tan exp log log10 atan asin acos pow atan2 hypot sqrt floor ceil rint modf fmod ldexp scalbn
# Le même code sans l'assembleur (celui des autres processeurs), dont les fonctions s'appellent c_* : t_libm les compare.
LIBM_C := -U__mips__ $(foreach f,$(FLOATS) $(DOUBLES) _exp2f _inverse_root _log2_table _other_sinef,-D$f=c_$f)
$(foreach o,$(LIBM),$(eval $(call variant_rules,apres,libm_$o,$(SDK_apres)/src/libm/$o.c,$(LIBM_OPT))))
$(foreach o,$(LIBM),$(eval $(call variant_rules,apres,libmc_$o,$(SDK_apres)/src/libm/$o.c,$(LIBM_OPT) $(LIBM_C))))
$(eval $(call variant_rules,apres,libm_f_sine,$(SDK_apres)/src/libm/f_sine.S,))
$(call test,libm,start t_libm $(LIBM:%=libm_%) libm_f_sine $(LIBM:%=libmc_%) stubs $(LIBC),,,apres)
OLD_LIBM := $(foreach f,acos asin atan2 exp fmod hypot log log10 pow sqrt,e_$f w_$f) e_rem_pio2 k_cos k_rem_pio2 k_sin k_standard \
            k_tan s_atan s_ceil s_copysign s_cos s_fabs s_finite s_floor s_isnan s_ldexp s_lib_version s_matherr s_modf s_rint \
            s_scalbn s_sin s_tan
$B/host_libm.o: $(LIBM:%=$(SDK_apres)/src/libm/%.c) $(wildcard $(SDK_apres)/src/libm/*.h) Makefile
	@mkdir -p $B/o/host
	@for f in $(LIBM); do gcc -O2 -w -fno-builtin $(LIBM_OPT) $(foreach f,$(FLOATS) $(DOUBLES),-D$f=sdk_$f) \
		-c $(SDK_apres)/src/libm/$$f.c -o $B/o/host/$$f.o || exit 1; done
	@ld -r $(LIBM:%=$B/o/host/%.o) -o $@
$B/old_libm.o: Makefile | $(SDK_avant)
	@mkdir -p $B/o/old
	@for f in $(OLD_LIBM); do gcc -O2 -w -fno-builtin $(LIBM_OPT) $(foreach f,$(DOUBLES),-D$f=old_$f) -D__LITTLE_ENDIAN \
		-c $(SDK_avant)/src/libm/$$f.c -o $B/o/old/$$f.o || exit 1; done
	@ld -r $(OLD_LIBM:%=$B/o/old/%.o) -o $@
$B/floatall: floatall.c $B/host_libm.o
	@gcc -O2 -Wall -fopenmp $^ -lm -o $@
$B/doubleall: doubleall.c $B/host_libm.o $B/old_libm.o
	@gcc -O2 -Wall -fopenmp $^ -lquadmath -lm -o $@
TESTS += float_all double_all
$B/out/float_all.txt $B/out/double_all.txt: $B/out/%_all.txt: $B/%all
	@mkdir -p $(@D)
	@$< > $@.part && mv $@.part $@
	@echo "  $*_all"

# Virgule fixe sur toutes les valeurs, sans passer par le simulateur
define fixall_rules
$B/fixall_$1: fixall.c src/exact.h $(SDK_$1)/src/sml/fixmath.c $(SDK_$1)/src/sml/fixmath.h
	@mkdir -p $$(@D)
	@gcc -O2 -fopenmp $(if $(filter avant,$1),-DORIGINAL) -I$(SDK_$1)/src/sml $$< -o $$@ -lm
$B/out/$1/fix_all.out: $B/fixall_$1
	@mkdir -p $$(@D)
	@$$< > $$@.part; : > $$(@:.out=.err); mv $$@.part $$@
endef
$(foreach v,$(VERSIONS),$(eval $(call fixall_rules,$v)))
$(eval $(call result_rules,fix_all,$(VERSIONS)))

# Bugs
BUGS := display display_create scale fixmath malloc $(LIBC) stubs_bugs
$(call test,bugs,start t_bugs $(BUGS))
$(call test,bugs_sqrt,start t_bugs_neg $(BUGS),-n 60000000)
$(call variant,t_bugs_neg,src/t_bugs.c,-DNEG)
$(call variant,stubs_bugs,src/stubs.c,-DREAL_LIBC -DNO_LCD)
$(call test,bugs2,start stdio_names t_bugs2 display display_create scale graphics fixmath mtaudio malloc stdio $(LIBC) time sys_time \
	emc stubs_strict)
$(call test,bugs3,start t_bugs3 display display_create scale graphics sprite fixmath malloc $(LIBC) stubs_strict)
$(call test,bugs_mixer,start t_mixbug stubs $(LIBC),-n 300000000)
$(call test,clip,start t_clip graphics sprite display display_create scale fixmath stubs $(LIBC))
$(call test,exit,start t_exit malloc $(MEM) stubs_strict)
$(call test,malloc,start t_malloc malloc $(MEM) stubs_strict)
$(call test,malloc_add,start t_malloc2 malloc errno $(MEM),,,apres)
$(call test,time,start t_time sys_time stubs_strict)
$(call test,clock,start t_clock sys_time stubs_noos $(LIBC))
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
ASSERT_$1 := $(addprefix $B/o/$1/,start.o assert.o string.o mips32_string.o)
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
	test,opt_$1,start $(addprefix opt_$1/,t_frame graphics sprite display display_create scale fixmath string) stubs mips32_string uclibc_memcmp $(MXU),,$3)
define option_rules
$B/o/$1/$3/%.o: $2/%.c Makefile | $(HEADERS_$1)
	@mkdir -p $$(@D)
	@$4 $(INC_$1) $(EXTRA) -c $$< -o $$@
endef
# scale.c et display_create.c n'existent pas dans le SDK d'origine
$B/o/avant/opt_%/scale.o $B/o/avant/opt_%/display_create.o: Makefile
	@mkdir -p $(@D)
	@for o in scale display_create; do $(CC412) $(ARCH) -x assembler -c /dev/null -o $(@D)/$$o.o || exit; done
$(call option,O3_sdk,$(CC412) $(ARCH) -O3 -finline-functions -fno-builtin)
$(call option,O2,$(CC412) $(ARCH) -O2 -fno-builtin)
$(call option,Os,$(CC412) $(ARCH) -Os -fno-builtin)
$(call option,O2_r4000,$(CC412) $(ARCH) -O2 -fno-builtin $(TUNE))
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
tremor_avant := -DHAVE_ALLOCA_H
tremor_apres := -DHAVE_ALLOCA_H $(TUNE)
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

# Outils, Makefile et script d'installation, sur l'ordinateur
define outils_rules
$B/out/$1/outils.out: outils.sh Makefile $(shell find $(SDK_$1)/tools $(SDK_$1)/install $(SDK_$1)/Makefile -type f 2> /dev/null)
	@mkdir -p $$(@D) $B/log/$1
	@./outils.sh $(SDK_$1) $B/outils/$1 > $$@ 2> $B/log/$1/outils.txt; : > $$(@:.out=.err)
endef
$(foreach v,$(VERSIONS),$(eval $(call outils_rules,$v)))
$(eval $(call result_rules,outils,$(VERSIONS)))

# ---------------------------------------------------------------- Applications

# Tout le SDK, compilé avec son propre script, sur une copie
FULL := $(abspath $B/sdk_complet)
$(FULL)/.stamp: export DINGOO_SDK := $(FULL)
$(FULL)/.stamp: $(shell find $(SDK_apres) -type f ! -name '* *' ! -path '*/doc/*')
	@mkdir -p $B/log
	@rm -rf $(DINGOO_SDK) && cp -R $(SDK_apres) $(DINGOO_SDK)
	@cd $(DINGOO_SDK) && bash ./install > ../log/sdk.txt 2>&1 || { tail -n 30 ../log/sdk.txt; false; }
	@touch $@

# $(call run_app,nom,application,fichiers,options de mipsim) : lance une application avec firmware.c, qui la contient ainsi que
# les fichiers qu'elle peut lire. Sa dernière image va dans build/out/apps/. Ce programme est au-dessus des 32 Mo de la console :
# l'application peut se servir de toute la mémoire que le vrai firmware laisse libre.
FIRMWARE := $B/o/apres/start.o $B/o/apres/firmware.o
define run_app
	@mkdir -p $B/o/apps $B/bin/apps $B/out/apps
	@{ echo '.globl app, files'; echo '.section .data.files'; echo 'files:'; echo '.section .rodata'; \
		for f in $3; do \
			printf '1: .asciiz "%s"\n.align 5\n2: .incbin "%s"\n3: .byte 0\n' $${f##*/} $$f; \
			printf '.section .data.files\n.word 1b, 2b, 3b\n.section .rodata\n'; \
		done; \
		printf '.align 5\napp: .incbin "%s"\n' $2; \
		echo '.section .data.files'; echo '.word 0, 0, 0'; } > $B/o/apps/$1.S
	@$(CC412) $(ARCH) -c $B/o/apps/$1.S -o $B/o/apps/$1.o
	@$(LD412) --defsym _origin=0x02000000 $(LDFLAGS) --fatal-warnings -o $B/bin/apps/$1 $(FIRMWARE) $B/o/apps/$1.o
	@timeout 300 $B/mipsim -c $4 $B/bin/apps/$1 > $B/out/apps/$1.ppm 2> $@.part || echo "rc=$$?" >> $@.part
	@mv $@.part $@
endef
# $(call shown,dossiers) : leurs fichiers, sans les sources ni ce que donne la compilation
shown = $$(find $1 -type f | grep -vE '\.(c|cpp|h|S|o|elf|bin|app|sim|opendingux|stamp)$$|/Makefile$$' | sort)

# Les exemples du SDK. Deux n'ont pas de fichiers à montrer : ceux de VIEWED les remplacent.
SAMPLES := $(notdir $(patsubst %/Makefile,%,$(wildcard $(SDK_apres)/samples/*/Makefile)))
VIEWED  := $(addprefix $(SDK_apres)/,test/testimg.tga samples/sml_sprite_demo/sprite0.tga)
TESTS   += apps
$(FULL)/samples/%/.stamp: $(FULL)/.stamp
	@$(MAKE) -C $(@D) DINGOO_SDK=$(FULL) > $B/log/sample_$*.txt 2>&1 || { tail -n 30 $B/log/sample_$*.txt; false; }
	@touch $@
$B/out/apps/%.txt: $(FULL)/samples/%/.stamp $(FIRMWARE) $B/mipsim
	$(call run_app,$*,$(FULL)/samples/$*/*.[as][pi][pm],$(if $(filter \
		tga_viewer_sim posix_readdir,$*),$(VIEWED)) $(call shown,$(FULL)/samples/$*))
$B/out/apps.txt: $(SAMPLES:%=$B/out/apps/%.txt)
	@cd $B/out/apps && for f in $(SAMPLES); do echo "$$f :"; cat $$f.txt; done > ../$(@F)
	@echo "  apps"

# Petites applications de test : une par dossier de apps/, avec les options des exemples du SDK et toutes ses bibliothèques
APPS     := $(notdir $(wildcard apps/*))
APP_OPT  := $(ARCH) -O2 -fno-builtin -ffunction-sections -fdata-sections -w -Isrc \
            $(addprefix -I$(FULL)/include,/ /SDL /mikmod /png /zlib /freetype2 /stlport)
APP_LIBS := $(addprefix -l,SDL tremor mikmod freetype png z modplay mad smlgui fgl pthread m sml c jz4740 gcc stdc++)
TESTS    += $(APPS)
# Fichiers montrés, en plus de ceux du dossier, aux applications dont le nom commence par adpcm_, mod_, ogg_, pannes_ ou ttf_
SHOWN_adpcm := media/ffmpeg.wav media/sox.wav
SHOWN_mod := $(SDK_apres)/samples/modplay_demo/test.mod
SHOWN_ogg := media/t.ogg
SHOWN_ttf := $(SDK_apres)/samples/SDLPong/Share-TechMono.ttf
SHOWN_pannes := $(wildcard media/*.wav media/t.*) $(addprefix $(SDK_apres)/samples/,modplay_demo/test.mod SDLPong/bounce.wav \
	SDLPong/Share-TechMono.ttf sml_sprite_demo/font.tga sml_sprite_demo/sprite0.tga fgl_model_demo/model.md2 fgl_model_demo/skin.tga)
# Options de mipsim
SIM_sdl_double  := -l
SIM_sdl_relance := -l
SIM_sml_bancs   := -b

# libc_gp et libc_gp_256 : petites variables par le registre gp, avec le fichier de réglages que le compilateur de la chaîne
# demande pour cela, et la même taille donnée à l'éditeur de liens au-delà de 8 octets
APP_OPT_libc_gp     := -G8 -specs=$(FULL)/lib/small-data.specs
APP_OPT_libc_gp_256 := -G256 -specs=$(FULL)/lib/small-data.specs
APP_LD_libc_gp_256  := -G 256
$B/apps/libc_gp_256/main.c.o: apps/libc_gp/main.c
$B/apps/ttf_sans_autohint/main.c.o: apps/ttf_sans_bytecode/main.c
# libc_memoire_large : comme libc_memoire, à l'adresse des applications de plus de 6 Mo
APP_SCRIPT_libc_memoire_large := dingoo-large
$B/apps/libc_memoire_large/main.c.o: apps/libc_memoire/main.c
APP_LD_sml_flux     := --wrap=waveout_write
APP_LD_zlib_limites := --wrap=write
APP_LD_sml_police   := --wrap=fsys_fopen --wrap=fsys_fread --wrap=__to_unicode_le
# pannes_* : les demandes de toutes les bibliothèques passent par src/pannes.h, qui les refuse une à une
$(foreach a,$(filter pannes_%,$(APPS)),$(eval APP_LD_$a := $(addprefix --wrap=,_malloc _realloc calloc memalign OSSemCreate \
	OSSemDel OSTaskCreate waveout_open waveout_close fsys_fopen fsys_fclose fsys_fread fsys_fwrite fsys_fseek fsys_ftell fsys_feof \
	fsys_ferror)))
$B/apps/%.c.o: apps/%.c $(FULL)/.stamp $(wildcard src/*.h) Makefile
	@mkdir -p $(@D)
	@$(CC412) $(if $(APP_OPT_$(*D)),$(filter-out -G0,$(APP_OPT)) $(APP_OPT_$(*D)),$(APP_OPT)) -c $< -o $@
$B/apps/%.cpp.o: apps/%.cpp $(FULL)/.stamp $(wildcard src/*.h) Makefile
	@mkdir -p $(@D)
	@$(CC412) $(APP_OPT) -fno-rtti -fno-threadsafe-statics -c $< -o $@
$B/apps/%.S.o: apps/%.S $(FULL)/.stamp Makefile
	@mkdir -p $(@D)
	@$(CC412) $(APP_OPT) -c $< -o $@
# $(call app_rules,nom,fichiers montrés en plus,options de mipsim)
define app_rules
$B/apps/$1/$1.app: $(patsubst %,$B/%.o,$(wildcard apps/$1/*.c apps/$1/*.cpp apps/$1/*.S))
	@$(LD412) $$^ $(APP_LD_$1) --gc-sections --script $(FULL)/lib/$(or $(APP_SCRIPT_$1),dingoo).xn -L$(FULL)/lib \
		$(APP_LIBS) $(APP_LIBS) -o $$(@:.app=.elf)
	@cd $$(@D) && $(FULL)/tools/elf2app/elf2app $1
$B/out/$1.txt: $B/apps/$1/$1.app $(wildcard apps/$1/*) $2 $(FIRMWARE) $B/mipsim
	$$(call run_app,$1,$$<,$2 $$(call shown,apps/$1),$3)
	@echo "  $1"
endef
$(foreach a,$(filter-out exemple_%,$(APPS)),$(eval $(call \
	app_rules,$a,$(SHOWN_$(firstword $(subst _, ,$a))),$(SIM_$a))))
# plantages : l'application plantage se trompe d'une façon différente à chaque lancement
TESTS += plantages
CRASHES := $(shell seq 34)
$B/out/plantages.txt: $B/out/plantage.txt
	@for n in $(CRASHES); do \
		timeout 300 $B/mipsim -c -k $$n $B/bin/apps/plantage > $B/out/apps/plantage_$$n.ppm || echo "  rc=$$?" >&2; done 2> $@.part
	@mv $@.part $@
	@echo "  plantages"
# plantage avec un firmware inconnu, dont les sauts ne sont pas ceux des versions lues : l'écran d'erreur ne doit pas y toucher
TESTS += plantage_inconnu
$(eval $(call variant_rules,apres,firmware_inconnu,src/firmware.c,-DVECTOR=0x03400009))
$B/out/plantage_inconnu.txt: FIRMWARE := $B/o/apres/start.o $B/o/apres/firmware_inconnu.o
$B/out/plantage_inconnu.txt: $B/apps/plantage/plantage.app $B/o/apres/start.o $B/o/apres/firmware_inconnu.o $B/mipsim
	$(call run_app,plantage_inconnu,$<,$(call shown,apps/plantage),)
	@echo "  plantage_inconnu"
# exemple_<nom> : l'exemple du SDK, avec d'autres fichiers et d'autres touches
define sample_rules
$B/out/exemple_$1.txt: $(FULL)/samples/$1/.stamp $(wildcard apps/exemple_$1/*) $(FIRMWARE) $B/mipsim
	$$(call run_app,exemple_$1,$(FULL)/samples/$1/*.[as][pi][pm],$$(call shown,$(FULL)/samples/$1 apps/exemple_$1))
	@echo "  exemple_$1"
endef
$(foreach s,$(patsubst exemple_%,%,$(filter exemple_%,$(APPS))),$(eval $(call sample_rules,$s)))
# deux_vitesse avec un firmware dont les blocs de mémoire ne commencent pas sur une ligne du cache
TESTS += deux_decale
$(eval $(call variant_rules,apres,firmware_decale,src/firmware.c,-DSHIFT=8))
$B/out/deux_decale.txt: FIRMWARE := $B/o/apres/start.o $B/o/apres/firmware_decale.o
$B/out/deux_decale.txt: $B/apps/deux_vitesse/deux_vitesse.app $B/o/apres/start.o $B/o/apres/firmware_decale.o $B/mipsim
	$(call run_app,deux_decale,$<,$(call shown,apps/deux_vitesse),)
	@echo "  deux_decale"

# libc_memoire avec un firmware inconnu, dont la pile est juste avant l'application : malloc() ne doit rien prendre là
TESTS += libc_memoire_ailleurs
$(eval $(call variant_rules,apres,firmware_ailleurs,src/firmware.c,-DSTACK_TOP=0x80A00000))
$B/out/libc_memoire_ailleurs.txt: FIRMWARE := $B/o/apres/start.o $B/o/apres/firmware_ailleurs.o
$B/out/libc_memoire_ailleurs.txt: $B/apps/libc_memoire/libc_memoire.app $B/o/apres/start.o $B/o/apres/firmware_ailleurs.o \
		$B/mipsim
	$(call run_app,libc_memoire_ailleurs,$<,,)
	@echo "  libc_memoire_ailleurs"

# libc_memoire avec un firmware dont le lecteur de livres a déjà servi : malloc() ne doit pas prendre la mémoire de sa lecture à voix haute
TESTS += libc_memoire_livre
$(eval $(call variant_rules,apres,firmware_livre,src/firmware.c,-DBOOK=0x600DB00C))
$B/out/libc_memoire_livre.txt: FIRMWARE := $B/o/apres/start.o $B/o/apres/firmware_livre.o
$B/out/libc_memoire_livre.txt: $B/apps/libc_memoire/libc_memoire.app $B/o/apres/start.o $B/o/apres/firmware_livre.o $B/mipsim
	$(call run_app,libc_memoire_livre,$<,,)
	@echo "  libc_memoire_livre"

# sdl_attente avec un firmware où le SDK ne trouve pas le compteur qui fait les ticks
TESTS += sdl_attente_repli
$(eval $(call variant_rules,apres,firmware_repli,src/firmware.c,-DNO_TIMER))
$B/out/sdl_attente_repli.txt: FIRMWARE := $B/o/apres/start.o $B/o/apres/firmware_repli.o
$B/out/sdl_attente_repli.txt: $B/apps/sdl_attente/sdl_attente.app $B/o/apres/start.o $B/o/apres/firmware_repli.o $B/mipsim
	$(call run_app,sdl_attente_repli,$<,,)
	@echo "  sdl_attente_repli"

# sml_flux avec un firmware dont les interruptions arrivent n'importe quand
TESTS += sml_flux_interrompu
$(eval $(call variant_rules,apres,firmware_interrompt,src/firmware.c,-DPREEMPT))
$B/out/sml_flux_interrompu.txt: FIRMWARE := $B/o/apres/start.o $B/o/apres/firmware_interrompt.o
$B/out/sml_flux_interrompu.txt: $B/apps/sml_flux/sml_flux.app $B/o/apres/start.o $B/o/apres/firmware_interrompt.o $B/mipsim
	$(call run_app,sml_flux_interrompu,$<,,)
	@echo "  sml_flux_interrompu"

# fgl_profondeur, avec le dessin des triangles compilé autrement : -ftracer montre les pointeurs qui sortent de leur tableau
TESTS += fgl_profondeur_trace
$B/apps/fgl_profondeur_trace/render.o: $(SDK_apres)/src/fgl/render.c $(FULL)/.stamp Makefile
	@mkdir -p $(@D)
	@$(CC412) $(APP_OPT) -mtune=r4000 -ftracer $(addprefix -I$(SDK_apres)/src,/ /fgl/include) -c $< -o $@
$B/apps/fgl_profondeur_trace/fgl_profondeur_trace.app: $B/apps/fgl_profondeur/main.c.o $B/apps/fgl_profondeur_trace/render.o
	@$(LD412) $^ --gc-sections --script $(FULL)/lib/dingoo.xn -L$(FULL)/lib $(APP_LIBS) $(APP_LIBS) -o $(@:.app=.elf)
	@cd $(@D) && $(FULL)/tools/elf2app/elf2app fgl_profondeur_trace
$B/out/fgl_profondeur_trace.txt: $B/apps/fgl_profondeur_trace/fgl_profondeur_trace.app $(FIRMWARE) $B/mipsim
	$(call run_app,fgl_profondeur_trace,$<,,)
	@echo "  fgl_profondeur_trace"

# Avec un firmware qui n'a pas mis le MXU en marche : le SDK doit donner les mêmes images et les mêmes sons sans lui
define nomxu_rules
$B/out/$1_nomxu.txt: $B/apps/$1/$1.app $(wildcard apps/$1/*) $(FIRMWARE) $B/mipsim
	$$(call run_app,$1_nomxu,$$<,$(SHOWN_$(firstword $(subst _, ,$1))) $$(call shown,apps/$1),-x 1)
	@echo "  $1_nomxu"
endef
NOMXU := mxu sdl_formats sdl_video mix_voies mod_mikmod sml_son
$(foreach a,$(NOMXU),$(eval $(call nomxu_rules,$a)))
# mxu avec un firmware qui ne garde pas les registres du MXU quand il passe d'une tâche à l'autre
$B/out/mxu_perdu.txt: $B/apps/mxu/mxu.app $(FIRMWARE) $B/mipsim
	$(call run_app,mxu_perdu,$<,,-x 2)
	@echo "  mxu_perdu"
VARIED := plantages plantage_inconnu deux_decale libc_memoire_ailleurs libc_memoire_livre sdl_attente_repli sml_flux_interrompu \
	fgl_profondeur_trace $(NOMXU:%=%_nomxu) mxu_perdu
TESTS  += $(NOMXU:%=%_nomxu) mxu_perdu

# ---------------------------------------------------------------- Les mêmes programmes, avec chacun des deux SDK

# Le SDK d'origine, compilé en entier de la même façon que $(FULL)
WHOLE_avant := $(abspath $B/sdk_origine)
WHOLE_apres := $(FULL)
$(WHOLE_avant)/.stamp: export DINGOO_SDK := $(WHOLE_avant)
$(WHOLE_avant)/.stamp:
	@mkdir -p $B/log
	@rm -rf $(DINGOO_SDK) && cp -R $(SDK_avant) $(DINGOO_SDK)
	@cd $(DINGOO_SDK) && bash ./install > ../log/sdk_origine.txt 2>&1 || { tail -n 30 ../log/sdk_origine.txt; false; }
	@touch $@

# origine : les exemples du SDK d'origine, avec leurs propres Makefiles. Le firmware note le temps passé dans l'application à chaque
# image. Lire l'heure y prend une milliseconde : une application qui attend en la relisant semblerait travailler, sinon.
OLD_SAMPLES := $(notdir $(patsubst %/Makefile,%,$(wildcard $(SDK_avant)/samples/*/Makefile)))
TIMED       := $B/o/apres/start.o $B/o/apres/firmware_temps.o
$(eval $(call variant_rules,apres,firmware_temps,src/firmware.c,-DTIMES -DREADING=1000))
define origin_rules
$B/origine/$1/.stamp: $(WHOLE_$1)/.stamp
	@rm -rf $$(@D) && mkdir -p $B/origine && cp -R $(SDK_avant)/samples $$(@D)
	@touch $$@
$B/origine/$1/%/.stamp: $B/origine/$1/.stamp
	@$$(MAKE) -C $$(@D) DINGOO_SDK=$(WHOLE_$1) > $B/log/origine_$1_$$*.txt 2>&1 \
		|| { tail -n 30 $B/log/origine_$1_$$*.txt; false; }
	@touch $$@
$B/out/origine/$1_%.txt: FIRMWARE := $(TIMED)
$B/out/origine/$1_%.txt: $B/origine/$1/%/.stamp $(TIMED) $B/mipsim
	@mkdir -p $$(@D)
	$$(call run_app,origine_$1_$$*,$B/origine/$1/$$*/*.[as][pi][pm],$$(if $$(filter \
		tga_viewer_sim posix_readdir,$$*),$(VIEWED)) $$(call shown,$B/origine/$1/$$*),)
	@stat -c '  application : %s octets' $B/origine/$1/$$*/*.[as][pi][pm] >> $$@
endef
$(foreach v,$(VERSIONS),$(eval $(call origin_rules,$v)))
$B/out/origine.txt: $(foreach s,$(OLD_SAMPLES),$(VERSIONS:%=$B/out/origine/%_$s.txt)) origine.awk
	@awk -f origine.awk $(filter %.txt,$^) > $@
	@echo "  origine"

# vitesse : le programme de vitesse/, qui chronomètre une trentaine d'opérations avec l'horloge de la console. build/vitesse/
# reçoit les deux .app à lancer sur une vraie console. Dans le simulateur, les essais sont plus courts et répartis en trois parties,
# avec une horloge dix fois plus fine.
NAME_avant  := master
NAME_apres  := v2
SPEED_PARTS := 0-12 12-21 21-30
SPEED_SIM   := -DSTEPS=200 -DSTEP_TIME=100100
SPEED_FILES := $(addprefix $(SDK_avant)/samples/,sml_sprite_demo SDLPong) media
SPEED_LIBS  := $(addprefix -l,SDL tremor mad mikmod freetype png z m fgl sml c jz4740 gcc)
CLOCKED     := $B/o/apres/start.o $B/o/apres/firmware_reel.o
$(eval $(call variant_rules,apres,firmware_reel,src/firmware.c,-DREAL_TIME -DREADING=1 -DTICK=1001u))
# $(call speed_rules,version,autre version,dossier,options)
define speed_rules
$3/vitesse_$(NAME_$1).app: $(wildcard vitesse/*) media/t.mp3 media/t.ogg $(WHOLE_$1)/.stamp Makefile
	@mkdir -p $$(@D)
	@$(CC412) $(ARCH) -std=gnu99 -O2 -fno-builtin -ffunction-sections -fdata-sections -w -I$(WHOLE_$1)/include \
		-I$(WHOLE_$1)/include/SDL -DVERSION='"$(NAME_$1)"' -DOTHER_VERSION='"$(NAME_$2)"' $4 -c vitesse/main.c -o $3/$1.o
	@$(CC412) $(ARCH) $(SPEED_FILES:%=-Wa,-I%) -c vitesse/donnees.S -o $3/$1_donnees.o
	@$(LD412) $3/$1.o $3/$1_donnees.o $(if $(filter apres,$1),--gc-sections) --script $(WHOLE_$1)/lib/dingoo.xn \
		-L$(WHOLE_$1)/lib $(SPEED_LIBS) -o $$(@:.app=.elf)
	@cd $$(@D) && $(WHOLE_$1)/tools/elf2app/elf2app vitesse_$(NAME_$1)
endef
# $(call speed_part,version,autre version,premier essai,dernier essai)
define speed_part
$(call speed_rules,$1,$2,$B/vitesse/$3,$(SPEED_SIM) -DFIRST=$3 -DLAST=$4)
$B/out/vitesse/$1_$3.txt: FIRMWARE := $(CLOCKED)
$B/out/vitesse/$1_$3.txt: $B/vitesse/$3/vitesse_$(NAME_$1).app $(CLOCKED) $B/mipsim
	@mkdir -p $$(@D)
	$$(call run_app,vitesse_$1_$3,$$<,$$< vitesse/touches.txt,)
endef
$(eval $(call speed_rules,avant,apres,$B/vitesse,))
$(eval $(call speed_rules,apres,avant,$B/vitesse,))
$(foreach p,$(SPEED_PARTS),$(eval $(call speed_part,avant,apres,$(firstword $(subst -, ,$p)),$(lastword $(subst -, ,$p)))))
$(foreach p,$(SPEED_PARTS),$(eval $(call speed_part,apres,avant,$(firstword $(subst -, ,$p)),$(lastword $(subst -, ,$p)))))
$B/out/vitesse.txt: $(foreach p,$(SPEED_PARTS),$(VERSIONS:%=$B/out/vitesse/%_$(firstword $(subst -, ,$p)).txt)) vitesse.awk
	@awk -f vitesse.awk $(filter %.txt,$^) > $@
	@echo "  vitesse"
# Les contrôles à faire sur la console, plus courts, eux aussi, dans le simulateur : les instructions SIMD du processeur
# (essai_simd.app), la mémoire que le SDK emploie en plus de celle du firmware, par une application chargée à l'adresse
# habituelle (essai_memoire.app), puis juste après le firmware (essai_grande.app), ce que seule la console peut montrer
# (essai_divers.app), les fréquences du processeur (essai_frequence.app) et un long moment de travail (essai_endurance.app).
# essai_images.app, essai_polices.app et essai_sons.app se jugent à l'œil et à l'oreille, et essai_coupure.app redémarre la console :
# ils ne passent pas au simulateur ici.
TRIALS  := simd memoire grande divers frequence endurance
JUDGED  := images polices sons coupure
FAULTS  := plante plante_en_jeu
TRIAL_SOURCE_grande        := memoire
TRIAL_SOURCE_plante_en_jeu := plante
TRIAL_XN_grande            := dingoo-large.xn
TRIAL_CC_endurance         := -G256 -specs=$(WHOLE_apres)/lib/small-data.specs
TRIAL_CC_plante_en_jeu     := -DPLAYING
TRIAL_LD_divers            := --wrap=waveout_open --wrap=waveout_write
TRIAL_LD_frequence         := $(TRIAL_LD_divers)
TRIAL_LD_endurance         := $(TRIAL_LD_divers) -G 256
# Les versions courtes, pour le simulateur
TRIAL_SHORT_divers         := -DSECONDS=2 -DFILE_KB=512 -DSHARE=200 -DFRAMES=60 -DBLOCKS=20000
TRIAL_SHORT_frequence      := -DSECONDS=2 -DANSWER=65
TRIAL_SHORT_endurance      := -DSECONDS=4
TRIAL_SHORT                := -DREPEATS=2 -DIMAGES=2 -DSPARE=100 -DSECONDS=2 -DTURNS=1
# Les options du simulateur : l'écran allumé, que l'application a le droit de regarder, et le contrôleur DMA
TRIAL_SIM_divers           := -l -n 90000000000
TRIAL_SIM_frequence        := $(TRIAL_SIM_divers)
TRIAL_SIM_endurance        := $(TRIAL_SIM_divers)
# Les fichiers à mettre à côté
TRIAL_FILES_endurance      := vitesse/sons/ode.ogg
TRIAL_FILES_sons           := $(wildcard vitesse/sons/*.mod vitesse/sons/*.ogg vitesse/sons/*.mp3)
TRIAL_LIBS_simd    := $(SPEED_LIBS)
TRIAL_LIBS_memoire := $(SPEED_LIBS)
TRIAL_LIBS_grande  := $(SPEED_LIBS)
TRIAL_LIBS := $(addprefix -l,SDL tremor mad mikmod freetype png z pthread modplay m fgl sml c jz4740 gcc m c)
# $(call trial_rules,nom,source,dossier,options)
define trial_rules
$3/$1.app: vitesse/$2.c vitesse/rapport.h vitesse/controle.h src/adpcm.h src/t_mxu.c src/bench.h src/ecran.h reference/mxu_codes.txt \
		$(WHOLE_apres)/.stamp Makefile
	@mkdir -p $$(@D)
	@$(CC412) $(ARCH) -std=gnu99 -O2 -fno-builtin -ffunction-sections -fdata-sections -w -I$(WHOLE_apres)/include \
		-I$(WHOLE_apres)/include/SDL -I$(WHOLE_apres)/include/zlib -Isrc $(SPEED_FILES:%=-Wa,-I%) -Wa,-Ireference \
		-DREPORT='"$1.txt"' $(TRIAL_CC_$(1:essai_%=%)) $4 -c vitesse/$2.c -o $3/$1.o
	@$(LD412) $3/$1.o $(TRIAL_LD_$(1:essai_%=%)) --gc-sections --script $(WHOLE_apres)/lib/$(or $(TRIAL_XN_$(1:essai_%=%)),dingoo.xn) \
		-L$(WHOLE_apres)/lib $(or $(TRIAL_LIBS_$(1:essai_%=%)),$(TRIAL_LIBS)) -o $$(@:.app=.elf)
	@cd $$(@D) && $(WHOLE_apres)/tools/elf2app/elf2app $1
endef
trial_source = $(or $(TRIAL_SOURCE_$1),$1)
$(foreach t,$(TRIALS) $(JUDGED),$(eval $(call trial_rules,essai_$t,$(call trial_source,$t),$B/vitesse,)))
$(foreach t,$(FAULTS),$(eval $(call trial_rules,$t,$(call trial_source,$t),$B/vitesse,)))
$(foreach t,$(TRIALS),$(eval $(call trial_rules,essai_$t,$(call trial_source,$t),$B/vitesse/court,$(or $(TRIAL_SHORT_$t),$(TRIAL_SHORT)))))
# Les trois derniers jouent des sons qui ne doivent pas s'arrêter : il leur faut la vraie horloge, un pas toutes les 10,01 ms
TRIAL_FIRMWARE := $B/o/apres/start.o $B/o/apres/firmware_horloge.o
$(eval $(call variant_rules,apres,firmware_horloge,src/firmware.c,-DREAL_TIME -DREADING=1))
$(TRIALS:%=$B/out/%.txt): FIRMWARE := $(CLOCKED)
$(patsubst %,$B/out/%.txt,divers frequence endurance): FIRMWARE := $(TRIAL_FIRMWARE)
$B/vitesse/court/touches.txt: Makefile
	@mkdir -p $(@D)
	@printf '60000S\n99999F\n' > $@
$(TRIALS:%=$B/out/%.txt): $B/out/%.txt: $B/vitesse/court/essai_%.app $B/vitesse/court/touches.txt $(CLOCKED) $(TRIAL_FIRMWARE) $B/mipsim
	$(call run_app,$*,$<,$(<D)/touches.txt $(TRIAL_FILES_$*),$(TRIAL_SIM_$*))
	@sed -i '/^  fichier cree/d' $@
	@echo "  $*"

# essai_banc.app : les petites applications de apps/, l'une après l'autre, sur la console et sans simulateur (voir vitesse/banc.c).
# Elles sont compilées avec -DCONSOLE. Chacune devient un seul objet, où il ne reste de visible que sa fonction main(), appelée
# banc_<nom>, et dont les variables sans valeur initiale vont dans la partie .batch.<nom>. Le script du linker met toutes ces
# parties au même endroit, à la fin de .bss : il y en a 15 Mo en tout, et 1 Mo au plus dans chacune.
# Restent de côté : ce qui attend des touches (clavier_texte, sml_touches, exemple_*), ce qui demande quelque chose au simulateur
# (libc_code, *_deux_taches, mxu, sdl_attente, sdl_double, sdl_relance, sml_jz4740), ce qui a ses propres options pour GCC ou pour
# le linker (*_gcc12, *_sans*, libc_gp*, libc_memoire*, libc_pile, pannes_*, sml_flux, sml_police, zlib_limites), les erreurs provoquées
# (plantage), ce qui change le code de l'application (sdl_son_refus), ce qui contrôle surtout la compilation (cpp_*,
# libc_manques, sml_entetes), ce qui n'est qu'une mesure, déjà faite par vitesse_v2.app (deux_vitesse), et mod_choix, qui contrôle
# ce que l'éditeur de liens garde de MikMod : il garderait ici ce que demandent les autres.
BATCH := $(filter-out clavier_texte sml_touches exemple_% libc_code libc_deux_taches sdl_deux_taches mxu sdl_attente sdl_double \
	sdl_relance sml_jz4740 %_gcc12 plantage_sans sdl_sans sml_sans ttf_sans_autohint ttf_sans_bytecode libc_gp libc_gp_256 \
	libc_memoire libc_memoire_large libc_pile pannes_% sml_flux sml_police zlib_limites plantage sdl_son_refus cpp_% libc_manques \
	sml_entetes deux_vitesse mod_choix,$(APPS))
# Ceux qui laissent une bibliothèque dans un état quelconque passent en dernier
BATCH := $(filter-out mod_hasard fgl_hasard fgl_plantages,$(BATCH)) mod_hasard fgl_plantages fgl_hasard
BATCH_DIR    := $B/vitesse/banc
BATCH_MEMORY := 0x100000
$(BATCH:%=$(BATCH_DIR)/%.o): $(BATCH_DIR)/%.o: $(FULL)/.stamp $(wildcard src/*.h) vitesse/banc.sh Makefile
	@mkdir -p $(@D)
	@CC='$(CC412) $(filter-out -fdata-sections,$(APP_OPT)) -fno-common -DCONSOLE' LD=$(LD412) sh vitesse/banc.sh objet $* $(@D)
$(foreach a,$(BATCH),$(eval $(BATCH_DIR)/$a.o: $(wildcard apps/$a/*)))
$(BATCH_DIR)/banc.xn: $(FULL)/.stamp vitesse/banc.sh Makefile
	@mkdir -p $(@D)
	@sh vitesse/banc.sh script $(FULL)/lib/dingoo.xn $(BATCH_MEMORY) $(BATCH) > $@
$B/vitesse/essai_banc.app: vitesse/banc.c vitesse/rapport.h $(BATCH:%=$(BATCH_DIR)/%.o) $(BATCH_DIR)/banc.xn
	@$(CC412) $(ARCH) -std=gnu99 -O2 -fno-builtin -ffunction-sections -fdata-sections -w -I$(FULL)/include -I$(FULL)/include/SDL \
		$(SPEED_FILES:%=-Wa,-I%) -DREPORT='"essai_banc.txt"' -DDETAIL='"essai_banc_detail.txt"' \
		-DBATCH='$(foreach a,$(BATCH),TEST($a))' -c vitesse/banc.c -o $(BATCH_DIR)/main.o
	@$(LD412) $(BATCH_DIR)/main.o $(BATCH:%=$(BATCH_DIR)/%.o) --gc-sections --no-check-sections --script $(BATCH_DIR)/banc.xn \
		-L$(FULL)/lib $(APP_LIBS) $(APP_LIBS) -o $(@:.app=.elf)
	@cd $(@D) && $(FULL)/tools/elf2app/elf2app essai_banc

# Les fichiers que lisent essai_banc, essai_sons et essai_endurance : ils doivent être à côté d'eux sur la console aussi
BESIDE := $(TRIAL_FILES_sons) $(addprefix media/,ffmpeg.wav sox.wav t.ogg t.mp3) $(wildcard apps/mix_fichiers/*.wav \
	apps/mix_musique/*.ogg apps/mod_mikmod/coupe.* apps/ogg_vitesse/*.ogg) \
	$(addprefix $(SDK_apres)/samples/,modplay_demo/test.mod SDLPong/bounce.wav SDLPong/Share-TechMono.ttf)
$B/vitesse/fichiers.stamp: $(BESIDE) Makefile
	@mkdir -p $(@D)
	@cp $(BESIDE) $(@D) && touch $@

# ---------------------------------------------------------------- Commandes

test: $(TESTS:%=$B/out/%.txt)
	@./compare.sh $(TESTS)

# ./run.sh <nom> : lance un seul test et affiche son résultat
.PHONY: $(TESTS)
$(TESTS): %: $B/out/%.txt
	@cat $<

# QEMU exécute les mêmes programmes : les résultats des calculs doivent être identiques.
# Tests exclus : ceux qui n'écrivent rien sur stdout, qui touchent au matériel, qui ne se terminent pas ou qui se
# passent du simulateur, et les instructions du MXU, que ce QEMU ne connaît pas.
QEMU_EXCLUDED := %misc %bugs2 %time %clock %hw %/sdl avant/bugs_sqrt avant/bugs_mixer avant/trig avant/ogg_stream \
                 apres/mxu_codes
QEMU_TESTS    := $(filter-out $(QEMU_EXCLUDED),$(BINARIES))
qemu: $(QEMU_TESTS:%=$B/qemu/%.ok)
	@echo "$(words $^) programmes donnent les mêmes résultats dans QEMU."
$B/qemu/%.ok: $B/bin/% $B/out/%.out
	@mkdir -p $(@D)
	@timeout 600 qemu-mipsel $< > $B/qemu/$*.out 2> /dev/null; cmp $B/out/$*.out $B/qemu/$*.out
	@touch $@

# Tout ce qui se sert du SDK compilé en entier : l'application de test de ses auteurs (dingoo_sdk/test), avec les bibliothèques
# entières, puis les exemples et les petites applications de test.
sdk: $B/app $B/mipsim $(patsubst %,$B/out/%.txt,apps $(APPS) $(VARIED))
	@echo "SDK compilé. Son application de test :"
	@$B/mipsim $B/app
	@./compare.sh apps $(APPS) $(VARIED)
TESTAPP := t_app.c 'stubs.c -DREAL_LIBC -DWHOLE_LIBC -DNO_LCD' start.S stdio_names.S \
           'media.S -DMEDIA="$(abspath $(SDK_apres))/test/testimg.tga"'
$B/app: $(FULL)/.stamp $(addprefix src/,t_app.c stubs.c bench.h fsys.h start.S stdio_names.S media.S) Makefile
	@mkdir -p $B/o/app
	@$(MAKE) -C $(FULL)/test DINGOO_SDK=$(FULL) CC='$(CC412) -w -Dmain=app_main' main.o > $B/log/app.txt 2>&1
	@for f in $(TESTAPP); do \
		name=$${f%% *}; $(CC412) $(call SDKOPT,apres) -w -I$(FULL)/include -Isrc -c src/$$f -o $B/o/app/$${name%.*}.o || exit 1; \
	done
	@$(LD412) $(LDFLAGS) $(foreach f,printf fprintf sprintf abort,--defsym $f=_$f) -o $@ $B/o/app/*.o \
		$(FULL)/test/main.o -L$(FULL)/lib --start-group -lsml -lc -lm -lgcc --end-group 2>> $B/log/app.txt

# Les deux SDK face à face. ./run.sh seul n'y passe pas : il faut aussi compiler tout le SDK d'origine.
vitesse: $(foreach v,$(VERSIONS),$B/vitesse/vitesse_$(NAME_$v).app) $(patsubst %,$B/vitesse/essai_%.app,$(TRIALS) $(JUDGED) banc) \
	$(FAULTS:%=$B/vitesse/%.app) $B/vitesse/fichiers.stamp $(TRIALS:%=$B/out/%.txt)
origine vitesse: %: $B/out/%.txt
	@cat $B/out/$@.txt $(if $(filter vitesse,$@),$(TRIALS:%=$B/out/%.txt))
	@./compare.sh $@ $(if $(filter vitesse,$@),$(TRIALS))

# Compile les bibliothèques C du SDK avec GCC 12, sur une copie, avec les seules options de leurs Makefiles.
# Les en-têtes que le SDK ne fournit pas, comme pwd.h, viennent de la toolchain officielle, comme d'habitude.
CLIBS := jz4740 libc sml smlgui fgl libm modplay zlib libpng freetype tremor libmikmod/dingoo libmad pthread SDL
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
		$(CC12) $(ARCH) $(INC_apres) -U__mips__ -O3 $$o -w -S -o - $(SDK_apres)/src/libc/string.c \
			| awk -v o=$$o -F: '/^[a-z_]+:/ { f = $$1 } /\tmemset$$/ { n = n " " f "()" } \
				END { print "  " o " :" (n ? n : " aucune") }'; \
	done

clean:
	@rm -rf $B/*

-include $(shell find $B/o -name '*.d' 2> /dev/null)

# ---------------------------------------------------------------- Ajouts pour les émulateurs
# Tout ce bloc a été ajouté d'un seul tenant : rien d'autre ne change plus haut pour lui.

# strcasecmp() et strncasecmp() sont de vraies fonctions, dans strings.c, et non plus des macros de <strings.h>. SDL les
# appelle : les programmes de test qui s'en servent prennent donc cet objet en plus, après les leurs.
$(patsubst %,$B/bin/apres/%,$(SDL_TESTS) slcd): $B/o/apres/strings.o

# cpp_manques : dans statiques.cpp, g++ 4.1.2 appelle de lui-même __cxa_atexit() et __cxa_guard_*(), comme un g++ récent le
# fait partout. Il faut pour cela -fuse-cxa-atexit, et ne pas donner -fno-threadsafe-statics.
$B/apps/cpp_manques/statiques.cpp.o: apps/cpp_manques/statiques.cpp $(FULL)/.stamp Makefile
	@mkdir -p $(@D)
	@$(CC412) $(APP_OPT) -fno-rtti -fuse-cxa-atexit -c $< -o $@
$B/apps/cpp_manques/statiques.cpp.o $B/apps/cpp_manques/main.cpp.o: apps/cpp_manques/etapes.h

# <nom>_gcc12 : les mêmes petites applications, compilées avec GCC 12 et liées par son ld aux bibliothèques du SDK, qui restent
# celles de GCC 4.1.2. Les réglages sont ceux de dingoo_sdk/doc/gcc12.txt. GCC 12 appelle alors de lui-même les fonctions
# ajoutées à libgcc, et range autrement l'adresse des constructeurs. Le résultat doit être celui de GCC 4.1.2.
GCC12     := libc_manques libc_portage cpp_std cpp_demarrage cpp_exit cpp_manques cpp_profil
GCC12_OPT := $(filter-out -I$(FULL)/include/stlport,$(APP_OPT)) -fno-stack-protector
GCC12_CPP := -nostdinc++ -I$(FULL)/include/stlport -fno-rtti -fno-exceptions
$B/gcc12/apps/%.c.o: apps/%.c $(FULL)/.stamp $(wildcard src/*.h) Makefile
	@mkdir -p $(@D)
	@$(CC12) $(GCC12_OPT) -c $< -o $@
$B/gcc12/apps/%.S.o: apps/%.S $(FULL)/.stamp Makefile
	@mkdir -p $(@D)
	@$(CC12) $(GCC12_OPT) -c $< -o $@
$B/gcc12/apps/%.cpp.o: apps/%.cpp $(FULL)/.stamp $(wildcard src/*.h apps/cpp_manques/*.h) Makefile
	@mkdir -p $(@D)
	@$(CC12:gcc=g++) $(GCC12_OPT) $(GCC12_CPP) $(if $(filter %statiques.cpp,$<),-fuse-cxa-atexit,-fno-threadsafe-statics) \
		-c $< -o $@
define gcc12_rules
$B/apps/$1_gcc12/$1_gcc12.app: $(patsubst %,$B/gcc12/%.o,$(wildcard apps/$1/*.c apps/$1/*.cpp apps/$1/*.S))
	@mkdir -p $$(@D)
	@mipsel-linux-gnu-ld --no-warn-rwx-segments $$^ --gc-sections --script $(FULL)/lib/dingoo.xn -L$(FULL)/lib \
		$(APP_LIBS) $(APP_LIBS) -o $$(@:.app=.elf)
	@cd $$(@D) && $(FULL)/tools/elf2app/elf2app $1_gcc12
$B/out/$1_gcc12.txt: $B/apps/$1_gcc12/$1_gcc12.app $(wildcard apps/$1/*) $(FIRMWARE) $B/mipsim
	$$(call run_app,$1_gcc12,$$<,$$(call shown,apps/$1),)
	@echo "  $1_gcc12"
.PHONY: $1_gcc12
$1_gcc12: $B/out/$1_gcc12.txt
	@cat $$<
endef
$(foreach a,$(GCC12),$(eval $(call gcc12_rules,$a)))
# ./run.sh et ./run.sh sdk les lancent, puis les comparent à leurs références avec les autres petites applications
test sdk: $(GCC12:%=$B/out/%_gcc12.txt)
APPS += $(GCC12:%=%_gcc12)

# cpp_profil_rapide : cpp_profil, compilée par GCC 12 avec les réglages pour la vitesse de dingoo_sdk/doc/gcc12.txt
GCC12_FAST  := -mtune=xlr -mbranch-likely -frename-registers -fsched-pressure --param max-inline-insns-auto=60 \
	-fprefetch-loop-arrays --param l1-cache-line-size=32 --param l1-cache-size=16 --param prefetch-latency=300 \
	--param simultaneous-prefetches=8
GCC12_ALONE := -finline-functions -funroll-loops -ftree-vectorize -fvect-cost-model=dynamic
$B/apps/cpp_profil_rapide/cpp_profil_rapide.app: $(wildcard apps/cpp_profil/*) $(FULL)/.stamp Makefile
	@mkdir -p $(@D)
	@for f in $(PROFIL); do $(PROFIL_CXX) $(GCC12_ALONE) -c apps/cpp_profil/$$f.cpp -o $(@D)/$$f.o || exit 1; done
	@$(PROFIL_LINK) $(PROFIL:%=$(@D)/%.o) $(APP_LIBS) $(APP_LIBS) -o $(@:.app=.elf)
	@cd $(@D) && $(FULL)/tools/elf2app/elf2app cpp_profil_rapide
$B/out/cpp_profil_rapide.txt: $B/apps/cpp_profil_rapide/cpp_profil_rapide.app $(FIRMWARE) $B/mipsim
	$(call run_app,cpp_profil_rapide,$<,,)
	@echo "  cpp_profil_rapide"

# cpp_profil_appris : la même, compilée d'après un profil d'exécution, avec les mêmes réglages
#  - $B/profil/compte/ : avec des compteurs. Elle fait tourner une autre cartouche, puis écrit GCOV00.DAT, que le petit firmware
#    fait suivre à son image de 320×240 points ; gcda en tire les fichiers .gcda.
#  - $B/profil/appris/ : la même application, compilée d'après ces fichiers.
PROFIL      := main processeur ecran
PROFIL_CXX  := $(CC12:gcc=g++) $(GCC12_OPT) $(GCC12_FAST) $(GCC12_CPP) -fno-threadsafe-statics
PROFIL_MAKE := -fprofile-generate -fno-profile-values
PROFIL_USE  := -fprofile-use -fprofile-correction -fprofile-partial-training -Wno-missing-profile -Werror=coverage-mismatch \
	--param hot-bb-count-fraction=100000 --param tracer-min-branch-probability=80
PROFIL_LINK := mipsel-linux-gnu-ld --no-warn-rwx-segments --gc-sections --script $(FULL)/lib/dingoo.xn -L$(FULL)/lib
$(eval $(call variant_rules,apres,firmware_fichiers,src/firmware.c,-DKEEP_FILES -DCARD_SIZE=0x100000))
$B/profil/compte/cpp_profil.app: $(PROFIL:%=apps/cpp_profil/%.cpp) apps/cpp_profil/machine.h $(FULL)/.stamp Makefile
	@mkdir -p $(@D)
	@for f in $(PROFIL); do $(PROFIL_CXX) $(PROFIL_MAKE) -c apps/cpp_profil/$$f.cpp -o $(@D)/$$f.o || exit 1; done
	@$(PROFIL_LINK) $(PROFIL:%=$(@D)/%.o) $(APP_LIBS) $(APP_LIBS) -o $(@:.app=.elf)
	@cd $(@D) && $(FULL)/tools/elf2app/elf2app cpp_profil
$B/profil/compte/GCOV00.DAT: FIRMWARE := $B/o/apres/start.o $B/o/apres/firmware_fichiers.o
$B/profil/compte/GCOV00.DAT: $B/profil/compte/cpp_profil.app $B/o/apres/start.o $B/o/apres/firmware_fichiers.o $B/mipsim
	@echo > $(@D)/autre.txt
	$(call run_app,cpp_profil_compte,$<,$(@D)/autre.txt,)
	@tail -c +230416 $B/out/apps/cpp_profil_compte.ppm | tail -n +2 > $@.tmp && test -s $@.tmp && mv $@.tmp $@
$B/profil/appris/cpp_profil_appris.app: $B/profil/compte/GCOV00.DAT
	@mkdir -p $(@D) && rm -f $B/profil/compte/*.gcda
	@$(FULL)/tools/gcda/gcda $< > $B/log/gcda.txt && mv $B/profil/compte/*.gcda $(@D)
	@for f in $(PROFIL); do $(PROFIL_CXX) $(PROFIL_USE) -c apps/cpp_profil/$$f.cpp -o $(@D)/$$f.o || exit 1; done
	@$(PROFIL_LINK) $(PROFIL:%=$(@D)/%.o) $(APP_LIBS) $(APP_LIBS) -o $(@:.app=.elf)
	@cd $(@D) && $(FULL)/tools/elf2app/elf2app cpp_profil_appris
$B/out/cpp_profil_appris.txt: $B/profil/appris/cpp_profil_appris.app $(FIRMWARE) $B/mipsim
	$(call run_app,cpp_profil_appris,$<,,)
	@echo "  cpp_profil_appris"

# profil : le même programme sous Linux, dans QEMU. Les fichiers .gcda faits par le SDK (gcov.c, puis gcda) doivent être ceux du
# libgcov de GCC, octet par octet, après un lancement comme après deux, dont le second avec l'autre cartouche.
$B/out/profil.txt: profil.sh $(PROFIL:%=apps/cpp_profil/%.cpp) apps/cpp_profil/machine.h $(FULL)/.stamp Makefile
	@mkdir -p $(@D) $B/log && ./profil.sh $B/profil/linux $(FULL) "$(CC12:gcc=g++)" "$(PROFIL_MAKE)" > $@ 2> $B/log/profil.txt \
		|| { cat $@ $B/log/profil.txt; false; }
	@echo "  profil"
.PHONY: cpp_profil_rapide cpp_profil_appris profil
cpp_profil_rapide cpp_profil_appris profil: %: $B/out/%.txt
	@cat $<
test sdk: $B/out/cpp_profil_rapide.txt $B/out/cpp_profil_appris.txt $B/out/profil.txt
APPS += cpp_profil_rapide cpp_profil_appris profil
