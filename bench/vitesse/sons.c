/* essai_sons.app : des sons à juger à l'oreille. Chacun passe par une partie du SDK qui n'a servi que dans le simulateur, et l'écran
 * dit ce qu'il faut entendre. A : juste. B : faux. X : réécouter. START : quitter.
 * La même mélodie passe par chaque décodeur : ode.mod, ode.ogg et ode.mp3, à côté du programme, viennent de sons/fait.py. */
#include "rapport.h"
#include <math.h>
#include <sml/mtaudio.h>
#include <sml/sound.h>
#include <modplay/modplay_a320.h>
#include <mad/mad.h>
#include <SDL.h>
#include <SDL_mixer.h>
#include "adpcm.h"

static int good, bad;
static int pressed;        /* la touche qui répond : A, B, X ou S, ou 0 */
static const char* broken; /* ce que le programme a lui-même trouvé de faux */

/* ---- Attendre, en surveillant les touches ---- */
static bool answered(void) {
	static const struct {
		uint8_t key, letter;
	} keys[] = {{CONTROL_BUTTON_A, 'A'}, {CONTROL_BUTTON_B, 'B'}, {CONTROL_BUTTON_X, 'X'}, {CONTROL_BUTTON_START, 'S'}};
	int i;
	control_poll();
	if(_sys_judge_event(NULL) < 0)
		pressed = 'S';
	for(i = 0; i < 4 && !pressed; i++)
		if(control_check(keys[i].key).pressed && control_check(keys[i].key).changed)
			pressed = keys[i].letter;
	return pressed != 0;
}
static bool idle(uint32_t ms) { /* laisse passer ce temps, sauf si une touche répond avant */
	uint32_t since = clock_us();
	while(!answered() && clock_us() - since < ms * 1000)
		OSTimeDly(1);
	return pressed != 0;
}

/* ---- Notes ---- */
static int16_t sine[1024];
static void make_sine(void) {
	int i;
	for(i = 0; i < 1024; i++)
		sine[i] = (int16_t)(8000 * sin(i * 6.283185307 / 1024));
}
#define STEP(hz, rate) ((uint32_t)((hz) * 4294967296.0 / (rate))) /* pas de la phase, dont les 10 bits du haut choisissent le point */
/* Une note par mtaudio_stream_write(), un soixantième de seconde à la fois, comme un émulateur. sides : 1 gauche, 2 droite, 3 les deux */
static void note(uint32_t rate, int channels, double hz, uint32_t ms, int sides) {
	static int16_t block[2 * 1200];
	uint32_t total = rate / 1000 * ms, done = 0, phase = 0, step = STEP(hz, rate), fade = rate / 100;
	while(done < total && !answered()) {
		uint32_t i, n = rate / 60;
		for(i = 0; i < n; i++, done++, phase += step) {
			int v = sine[phase >> 22];
			if(done < fade)
				v = v * (int)done / (int)fade;
			else if(done + fade > total)
				v = done < total ? v * (int)(total - done) / (int)fade : 0;
			if(channels == 1)
				block[i] = v;
			else
				block[2 * i] = sides & 1 ? v : 0, block[2 * i + 1] = sides & 2 ? v : 0;
		}
		mtaudio_stream_write(block, n);
	}
}
static void rest(uint32_t rate, int channels, uint32_t ms) { note(rate, channels, 0, ms, 0); }

static void play_sides(void) {
	int i;
	if(!mtaudio_stream_init(48000, 2, 4)) {
		broken = "mtaudio_stream_init() refuse";
		return;
	}
	for(i = 1; i <= 3 && !pressed; i++) {
		note(48000, 2, 440, 900, i);
		rest(48000, 2, 200);
	}
	mtaudio_stream_term();
}
static void play_rates(void) {
	static const uint32_t rates[] = {48000, 32000, 32768, 65536};
	int i;
	for(i = 0; i < 4 && !pressed; i++) {
		if(!mtaudio_stream_init(rates[i], 1, 4)) {
			broken = "mtaudio_stream_init() refuse";
			return;
		}
		note(rates[i], 1, 440, 1000, 3);
		rest(rates[i], 1, 200);
		mtaudio_stream_term();
	}
}

/* ---- Bruitages ---- */
static int encode(ima* s, int want) { /* le code IMA ADPCM le plus proche */
	int step = ima_step[s->index], d = want - s->value, code = 0;
	if(d < 0)
		code = 8, d = -d;
	if(d >= step)
		code |= 4, d -= step;
	if(d >= step >> 1)
		code |= 2, d -= step >> 1;
	if(d >= step >> 2)
		code |= 1;
	ima_next(s, code);
	return code;
}
#define BLOCK 512 /* octets, pour 1017 échantillons */
static uint32_t compress_sound(uint8_t* out, const int16_t* pcm, uint32_t count) {
	uint32_t at = 0, size = 0, i;
	ima s = {0, 0};
	while(at < count) {
		s.value = pcm[at++];
		out[size] = s.value, out[size + 1] = s.value >> 8, out[size + 2] = s.index, out[size + 3] = 0;
		for(i = 4; i < BLOCK; i++) {
			int low = encode(&s, at < count ? pcm[at] : 0);
			at++;
			out[size + i] = low | encode(&s, at < count ? pcm[at] : 0) << 4;
			at++;
		}
		size += BLOCK;
	}
	return size;
}
#define EFFECT 11025 /* une demi-seconde à 22 050 Hz */
static void play_effects(void) {
	static int16_t plain[EFFECT];
	static uint8_t packed[(EFFECT / 1017 + 1) * BLOCK];
	sound_t a = {plain, EFFECT, 22050, 16, 1, 0}, b = {(int16_t*)packed, EFFECT, 22050, 4, 1, BLOCK};
	uint32_t i, phase = 0;
	for(i = 0; i < EFFECT; i++) { /* un sifflement qui descend et s'éteint */
		phase += STEP(1800, 22050) / EFFECT * (EFFECT - i) + STEP(150, 22050);
		plain[i] = (int32_t)sine[phase >> 22] * (int32_t)(EFFECT - i) / EFFECT;
	}
	compress_sound(packed, plain, EFFECT);
	if(!sound_init()) {
		broken = "sound_init() refuse";
		return;
	}
	for(i = 0; i < 2 && !pressed; i++) {
		if(!sound_play(a, false))
			broken = "sound_play() refuse le son de 16 bits";
		if(idle(900))
			break;
		if(!sound_play(b, false))
			broken = "sound_play() refuse l'ADPCM";
		idle(1300);
	}
	sound_term();
}
/* Huit notes, le même son à huit fréquences, qui entrent l'une après l'autre et restent ensemble, pendant que l'écran change */
static void play_eight(void) {
	static const uint16_t rates[8] = {5880, 7408, 8800, 11760, 14816, 17600, 23520, 29632}; /* do mi sol, trois fois */
	static int16_t wave[50];
	sound_t s = {wave, 50, 0, 16, 1, 0};
	uint32_t i, since, before = 0;
	for(i = 0; i < 50; i++)
		wave[i] = (sine[i * 1024 / 50] + sine[i * 3072 / 50 % 1024] / 3) / 4;
	if(!sound_init()) {
		broken = "sound_init() refuse";
		return;
	}
	if(sound_buffer_size_set(1024) != 1024)
		broken = "sound_buffer_size_set() refuse 1024";
	since = clock_us();
	for(i = 0; !answered() && clock_us() - since < 5000000;) {
		uint32_t t = (clock_us() - since) / 1000;
		if(i < 8 && t >= i * 250) {
			s.sample_rate = rates[i++];
			if(!sound_play(s, true))
				broken = "sound_play() refuse un des huit sons";
		}
		gfx_rect_fill_draw(before, 190, 24, 24, COLOR_BLACK);
		before = t / 8 % (WIDTH - 24);
		gfx_rect_fill_draw(before, 190, 24, 24, COLOR_YELLOW);
		display_flip(screen);
		OSTimeDly(1);
	}
	sound_stop(0);
	sound_term();
	sound_buffer_size_set(2048);
}

/* ---- Écrire un fichier pendant qu'une note joue ---- */
#define PART (64 * 1024)
static void play_while_writing(void) {
	static int16_t wave[100];
	sound_t s = {wave, 100, 44100, 16, 1, 0};
	uint32_t *part = malloc(PART), i, k, parts = 0, wrong = 0;
	FILE* f;
	for(i = 0; i < 100; i++)
		wave[i] = sine[i * 1024 / 100];
	if(!part || !sound_init()) {
		broken = "pas assez de memoire";
		free(part);
		return;
	}
	sound_play(s, true);
	idle(500);
	f = pressed ? NULL : fopen("essai_sons.tmp", "wb");
	for(k = 0; f && k < 4 * 1024 * 1024 / PART && !answered(); k++) {
		for(i = 0; i < PART / 4; i++)
			part[i] = (i + k * (PART / 4)) * 2654435761u;
		if(fwrite(part, 1, PART, f) != PART) {
			broken = "l'ecriture du fichier a echoue";
			break;
		}
		parts++;
	}
	if(f && fclose(f))
		broken = "la fermeture du fichier a echoue";
	f = parts ? fopen("essai_sons.tmp", "rb") : NULL;
	for(k = 0; f && k < parts && !pressed; k++) {
		if(fread(part, 1, PART, f) != PART)
			wrong++;
		for(i = 0; i < PART / 4; i++)
			wrong += part[i] != (i + k * (PART / 4)) * 2654435761u;
		answered();
	}
	if(f)
		fclose(f);
	remove("essai_sons.tmp");
	if(wrong)
		broken = "le fichier relu n'est pas celui qui a ete ecrit";
	idle(500);
	sound_term();
	free(part);
}

/* ---- SDL à 20 000 Hz, que la console n'a pas : elle doit en prendre 22 050, et le dire ---- */
static uint32_t sdl_phase;
static void SDLCALL sdl_sound(void* data, Uint8* stream, int size) {
	int i;
	for(i = 0; i < size / 2; i++, sdl_phase += STEP(440, 20000))
		((int16_t*)stream)[i] = sine[sdl_phase >> 22];
}
static void play_sdl_rate(void) {
	SDL_AudioSpec want, got;
	if(!mtaudio_stream_init(22050, 1, 4)) {
		broken = "mtaudio_stream_init() refuse";
		return;
	}
	note(22050, 1, 440, 1200, 3);
	rest(22050, 1, 200);
	mtaudio_stream_term();
	if(pressed)
		return;
	memset(&want, 0, sizeof want);
	want.freq = 20000;
	want.format = AUDIO_S16SYS;
	want.channels = 1;
	want.samples = 1024;
	want.callback = sdl_sound;
	if(SDL_Init(SDL_INIT_AUDIO) < 0 || SDL_OpenAudio(&want, &got) < 0)
		broken = "SDL_OpenAudio() refuse";
	else {
		if(got.freq != 22050)
			broken = "SDL n'a pas pris 22 050 Hz";
		SDL_PauseAudio(0);
		idle(1200);
		SDL_CloseAudio();
	}
	SDL_Quit();
}

/* ---- La mélodie, par chaque décodeur ---- */
#define ODE 7680 /* ms */
static MODFILE mod;
static int16_t mod_sound[512];
static void mod_next(void) {
	mod.mixingbuf = (void*)mod_sound;
	mod.mixingbuflen = sizeof mod_sound;
	MODFILE_Player(&mod);
	mtaudio_buffer_set(mod_sound, sizeof mod_sound, 1, 30, 22050);
}
static void play_modplay(void) {
	modplay_init(&mod);
	if(modplay_loadmod("ode.mod", &mod)) {
		mtaudio_buffer_set(NULL, 0, 1, 30, 22050);
		if(mtaudio_init(mod_next, 22050)) {
			idle(ODE);
			mtaudio_term();
		} else
			broken = "mtaudio_init() refuse";
	} else
		broken = "ode.mod manque a cote du programme";
	modplay_term(&mod);
}
static void play_mixer(const char* name, int loops, uint32_t ms) {
	Mix_Music* music;
	uint32_t since;
	if(SDL_Init(SDL_INIT_AUDIO) < 0 || Mix_OpenAudio(44100, AUDIO_S16SYS, 2, 2048) < 0) {
		broken = "Mix_OpenAudio() refuse";
		SDL_Quit();
		return;
	}
	music = Mix_LoadMUS(name);
	if(!music || Mix_PlayMusic(music, loops) < 0)
		broken = "la musique manque a cote du programme, ou elle est refusee";
	else {
		since = clock_us();
		while(Mix_PlayingMusic() && clock_us() - since < ms * 1000)
			if(idle(20))
				break;
	}
	Mix_HaltMusic();
	if(music)
		Mix_FreeMusic(music);
	Mix_CloseAudio();
	SDL_Quit();
}
static void play_mikmod(void) { play_mixer("ode.mod", 1, ODE); }
static void play_ogg(void) { play_mixer("ode.ogg", 1, ODE + 1000); }

static int scale(mad_fixed_t v) { /* 16 bits, arrondi et borné */
	v = (v + (1 << (MAD_F_FRACBITS - 16))) >> (MAD_F_FRACBITS - 15);
	return v > 32767 ? 32767 : v < -32768 ? -32768 : v;
}
static void play_mp3(void) {
	static struct mad_stream stream;
	static struct mad_frame frame;
	static struct mad_synth synth;
	static uint8_t file[8192 + MAD_BUFFER_GUARD];
	static int16_t pcm[2 * 1152];
	FILE* f = fopen("ode.mp3", "rb");
	size_t kept = 0, got = 1;
	bool open = false;
	if(!f) {
		broken = "ode.mp3 manque a cote du programme";
		return;
	}
	mad_stream_init(&stream);
	mad_frame_init(&frame);
	mad_synth_init(&synth);
	while(got && !answered()) {
		got = fread(file + kept, 1, 8192 - kept, f);
		if(!got)
			memset(file + kept, 0, MAD_BUFFER_GUARD);
		mad_stream_buffer(&stream, file, kept + (got ? got : MAD_BUFFER_GUARD));
		for(;;) {
			if(!mad_frame_decode(&frame, &stream)) {
				int i, n, channels;
				mad_synth_frame(&synth, &frame);
				n = synth.pcm.length, channels = synth.pcm.channels;
				if(!open && !(open = mtaudio_stream_init(synth.pcm.samplerate, channels, 8))) {
					broken = "mtaudio_stream_init() refuse";
					got = 0;
					break;
				}
				for(i = 0; i < n; i++) {
					pcm[i * channels] = scale(synth.pcm.samples[0][i]);
					if(channels == 2)
						pcm[i * 2 + 1] = scale(synth.pcm.samples[1][i]);
				}
				mtaudio_stream_write(pcm, n);
			} else if(!MAD_RECOVERABLE(stream.error))
				break;
			if(answered())
				break;
		}
		if(!got)
			break; /* fin du fichier : next_frame peut pointer dans les zeros ajoutés */
		kept = stream.next_frame ? file + kept + got - stream.next_frame : 0;
		memmove(file, stream.next_frame, kept);
	}
	mad_synth_finish(&synth);
	mad_frame_finish(&frame);
	mad_stream_finish(&stream);
	fclose(f);
	if(open) {
		if(!pressed)
			idle(250); /* ce qui reste à jouer */
		mtaudio_stream_term();
	}
}

/* Un fichier WAV d'une voie à 22 050 Hz, en 16 bits ou en IMA ADPCM */
static bool write_wav(const char* name, const int16_t* pcm, uint32_t count, bool packed) {
	struct {
		char riff[4];
		uint32_t size;
		char wave[4], fmt[4];
		uint32_t fmt_size;
		uint16_t format, channels;
		uint32_t rate, bytes;
		uint16_t align, bits, extra, samples;
		char fact[4];
		uint32_t fact_size, count;
		char data[4];
		uint32_t data_size;
	} __attribute__((packed)) h = {"RIFF", 0, "WAVE", "fmt ", 20, 1, 1, 22050, 44100, 2, 16, 2, 1, "fact", 4, count, "data", 2 * count};
	const void* data = pcm;
	uint8_t* room = NULL;
	FILE* f;
	bool done = false;
	if(packed) {
		data = room = malloc((count / 1017 + 1) * BLOCK);
		if(!room)
			return false;
		h.data_size = compress_sound(room, pcm, count);
		h.format = 0x11, h.bytes = 22050 * BLOCK / 1017, h.align = BLOCK, h.bits = 4, h.samples = 1017;
	}
	h.size = sizeof h - 8 + h.data_size;
	f = fopen(name, "wb");
	if(f) {
		done = fwrite(&h, 1, sizeof h, f) == sizeof h && fwrite(data, 1, h.data_size, f) == h.data_size;
		done = !fclose(f) && done;
	}
	free(room);
	return done;
}
/* La mélodie, calculée par modplay, puis rangée dans un fichier WAV */
static void play_wav(bool packed) {
	uint32_t count = 22050 * (ODE / 10) / 100, done;
	int16_t* pcm = malloc(count * 2 + sizeof mod_sound);
	modplay_init(&mod);
	if(!pcm || !modplay_loadmod("ode.mod", &mod))
		broken = pcm ? "ode.mod manque a cote du programme" : "pas assez de memoire";
	else {
		for(done = 0; done < count; done += sizeof mod_sound / 2) {
			mod.mixingbuf = (void*)(pcm + done);
			mod.mixingbuflen = sizeof mod_sound;
			MODFILE_Player(&mod);
		}
		if(!write_wav("essai_sons.wav", pcm, count, packed))
			broken = "l'ecriture de essai_sons.wav a echoue";
	}
	modplay_term(&mod);
	free(pcm);
	if(!broken)
		play_mixer("essai_sons.wav", 1, ODE + 1000);
	remove("essai_sons.wav");
}
static void play_wav_16(void) { play_wav(false); }
static void play_wav_adpcm(void) { play_wav(true); }

/* ---- Un accord de deux secondes, qui se répète : chaque note y fait un nombre entier de périodes ---- */
static void play_loop_wav(void) {
	static const uint16_t notes[4] = {262, 330, 392, 523};
	int16_t* pcm = calloc(44100, 2);
	uint32_t i, k, phase;
	if(!pcm) {
		broken = "pas assez de memoire";
		return;
	}
	for(k = 0; k < 4; k++)
		for(i = phase = 0; i < 44100; i++, phase += STEP(notes[k], 22050))
			pcm[i] += sine[phase >> 22] / 3;
	if(write_wav("essai_sons.wav", pcm, 44100, false))
		play_mixer("essai_sons.wav", -1, 9000);
	else
		broken = "l'ecriture de essai_sons.wav a echoue";
	remove("essai_sons.wav");
	free(pcm);
}
static void play_loop_ogg(void) { play_mixer("boucle.ogg", -1, 9000); }

static const struct {
	const char *name, *what[4];
	void (*play)(void);
} sounds[] = {
    {"Les deux cotes",
     {"Une note a gauche, la meme a droite,", "puis des deux cotes.", "(avec un casque, ou les haut-parleurs)"},
     play_sides},
    {"Quatre frequences", {"Quatre fois la meme note, a la meme", "hauteur, sans craquement."}, play_rates},
    {"Bruitage ADPCM",
     {"Un bruitage, puis le meme en ADPCM.", "Deux fois de suite. Les deux doivent", "se ressembler, sans craquement."},
     play_effects},
    {"Huit sons a la fois",
     {"Huit notes qui entrent une par une et", "restent ensemble, pendant qu'un carre", "jaune avance. Aucun craquement."},
     play_eight},
    {"Un fichier pendant un son",
     {"Une note continue, pendant que le", "programme ecrit puis relit 4 Mo sur la", "carte. Elle ne doit jamais s'arreter."},
     play_while_writing},
    {"SDL a 20000 Hz",
     {"Deux notes. La seconde doit etre un peu", "plus aigue que la premiere, et non", "beaucoup plus grave."},
     play_sdl_rate},
    {"Melodie MOD (modplay)", {"L'Hymne a la joie, en entier, sans", "craquement ni fausse note."}, play_modplay},
    {"Melodie MOD (MikMod)", {"La meme melodie, a la meme vitesse."}, play_mikmod},
    {"Melodie OGG", {"La meme melodie."}, play_ogg},
    {"Melodie MP3", {"La meme melodie."}, play_mp3},
    {"Melodie WAV", {"La meme melodie, un peu plus sourde.", "Le programme prepare d'abord le fichier."}, play_wav_16},
    {"Melodie WAV ADPCM", {"La meme melodie, avec peut-etre un", "leger souffle."}, play_wav_adpcm},
    {"Boucle WAV", {"Un accord qui dure 9 secondes, sans", "blanc ni claquement toutes les 2 s."}, play_loop_wav},
    {"Boucle OGG", {"Le meme accord, pareil."}, play_loop_ogg},
};
#define SOUNDS ((int)(sizeof sounds / sizeof *sounds))

static void explain(int n, const char* state) {
	char line[64];
	int i;
	gfx_render_target_clear(COLOR_BLACK);
	snprintf(line, sizeof line, "Son %d sur %d : %s", n + 1, SOUNDS, sounds[n].name);
	gfx_font_print(8, 20, font, line);
	gfx_rect_fill_draw(8, 34, 304, 1, COLOR_WHITE);
	for(i = 0; i < 4 && sounds[n].what[i]; i++)
		gfx_font_print(8, 50 + 14 * i, font, (char*)sounds[n].what[i]);
	gfx_font_print(8, 120, font, "A : c'est ce que j'entends");
	gfx_font_print(8, 134, font, "B : non");
	gfx_font_print(8, 148, font, "X : reecouter");
	gfx_font_print(8, 222, font, (char*)state);
	display_flip(screen);
}

int main(void) {
	int i;
	if(!report_begin())
		return EXIT_FAILURE;
	make_sine();
	say("Les sons du SDK, juges a l'oreille");
	for(i = 0; i < SOUNDS; i++) {
		const char* failure = NULL;
		doing(sounds[i].name);
		do {
			pressed = 0;
			broken = NULL;
			explain(i, "...");
			sounds[i].play();
			if(broken)
				failure = broken;
#ifdef ANSWER /* au simulateur, personne n'écoute */
			pressed = pressed ? pressed : ANSWER;
#endif
			if(!pressed) {
				explain(i, broken ? broken : "Termine. A, B ou X ?");
				while(!idle(1000));
			}
			while(control_check(pressed == 'X' ? CONTROL_BUTTON_X : CONTROL_BUTTON_A).pressed && _sys_judge_event(NULL) >= 0)
				OSTimeDly(1), control_poll();
		} while(pressed == 'X');
		if(pressed == 'S')
			break;
		if(pressed == 'A' && !failure)
			good++;
		else
			bad++;
		say("%s %s%s%s", pressed == 'A' && !failure ? "ok  " : "FAUX", sounds[i].name, failure ? " : " : "", failure ? failure : "");
	}
	say("%d justes, %d FAUX", good, bad);
	while(stopped() && _sys_judge_event(NULL) >= 0)
		OSTimeDly(1);
	report_end();
	return EXIT_SUCCESS;
}
