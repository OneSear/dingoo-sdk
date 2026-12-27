/* MP3 dont une trame, de débit libre, est plus grande que la mémoire de libmad (la prochaine trame reconnue est trop loin, par exemple
 * dans un fichier abîmé) : elle doit être sautée avec une erreur, et le reste se jouer. Le même fichier est ensuite lu avec l'interface
 * simple, mad_decoder_run(), puis les fonctions qui comptent les durées sont essayées. */
#include "bench.h"
#include <mad/mad.h>
#include <stdio.h>
#include <string.h>

#define BIG 3960
static u8 file[8 * 72 + BIG + MAD_BUFFER_GUARD];
/* Fonctions que mad_decoder_run() appelle */
static struct { u32 inputs, headers, frames, errors, samples; mad_timer_t length; } got;
static enum mad_flow input(void* data, struct mad_stream* stream) {
	if(got.inputs++) return MAD_FLOW_STOP;
	mad_stream_buffer(stream, file, sizeof(file));
	return MAD_FLOW_CONTINUE;
}
static enum mad_flow header(void* data, struct mad_header const* h) { got.headers++; return MAD_FLOW_CONTINUE; }
static enum mad_flow output(void* data, struct mad_header const* h, struct mad_pcm* pcm) {
	got.frames++;
	got.samples += pcm->length;
	mad_timer_add(&got.length, h->duration);
	return MAD_FLOW_CONTINUE;
}
static enum mad_flow error(void* data, struct mad_stream* stream, struct mad_frame* frame) {
	got.errors += stream->error == MAD_ERROR_BADDATAPTR && mad_stream_errorstr(stream)[0] != 0;
	return MAD_FLOW_CONTINUE;
}
static void check(const char* what, const char* got, const char* expected) {
	int same = strcmp(got, expected) == 0;
	out(2, what), out(2, same ? " : ok" : " : FAUX (obtenu ");
	if(!same) out(2, got), out(2, ", attendu "), out(2, expected), out(2, ")");
	out(2, "\n");
}
static void simple(void) {
	struct mad_decoder decoder;
	mad_timer_t t, u;
	char text[100];
	int i, result;
	mad_decoder_init(&decoder, NULL, input, header, NULL, output, error, NULL);
	result = mad_decoder_run(&decoder, MAD_DECODER_MODE_SYNC);
	sprintf(text, "%d : %d lectures, %d en-tetes, %d trames, %d erreurs, %d echantillons, %ld ms", result, (int)got.inputs, (int)got.headers,
		(int)got.frames, (int)got.errors, (int)got.samples, mad_timer_count(got.length, MAD_UNITS_MILLISECONDS));
	check("mad_decoder_run()", text, "0 : 2 lectures, 9 en-tetes, 8 trames, 1 erreurs, 4608 echantillons, 576 ms");
	check("mad_decoder_finish()", mad_decoder_finish(&decoder) ? "erreur" : "0", "0");

	mad_timer_set(&t, 3661, 1, 2); /* 1 h 1 min 1,5 s */
	mad_timer_string(t, text, "%lu:%02u:%02u.%03u", MAD_UNITS_HOURS, MAD_UNITS_MILLISECONDS, 0);
	check("mad_timer_string(), heures", text, "1:01:01.500");
	mad_timer_string(t, text, "%lu:%02u", MAD_UNITS_MINUTES, 0, 0);
	check("mad_timer_string(), minutes", text, "61:01");
	mad_timer_string(t, text, "%lu.%02u", MAD_UNITS_SECONDS, MAD_UNITS_CENTISECONDS, 0);
	check("mad_timer_string(), secondes", text, "3661.50");
	u = t;
	mad_timer_negate(&u);
	sprintf(text, "%ld %ld %ld %d %d", mad_timer_count(t, MAD_UNITS_MILLISECONDS), mad_timer_count(t, MAD_UNITS_44100_HZ), mad_timer_count(u, MAD_UNITS_SECONDS),
		mad_timer_compare(t, u), mad_timer_compare(mad_timer_abs(u), t));
	check("mad_timer_count(), negate(), abs(), compare()", text, "3661500 161472150 -3662 1 0");
	mad_timer_reset(&u);
	mad_timer_set(&t, 0, 1152, 44100);
	for(i = 0; i < 38281; i++) mad_timer_add(&u, t); /* un MP3 de mille secondes */
	mad_timer_multiply(&t, 38281);
	sprintf(text, "%ld %ld %d", mad_timer_count(u, MAD_UNITS_MILLISECONDS), mad_timer_count(t, MAD_UNITS_44100_HZ), mad_timer_compare(t, u));
	check("mad_timer_add() 38 281 fois, mad_timer_multiply()", text, "999993 44099712 0");
}
int main(void) {
	static struct mad_stream stream;
	static struct mad_frame frame;
	static struct mad_synth synth;
	u32 played = 0, errors = 0, i, n = 0;
	/* MPEG 2.5, couche III, 8 kHz, un canal : des trames de 72 octets de silence, la deuxième de BIG octets */
	for(i = 0; i < 9; i++) {
		u8* p = file + n;
		p[0] = 0xFF, p[1] = 0xE3, p[2] = i == 1 ? 0x08 : 0x18, p[3] = 0xC0;
		p[4] = i == 1 ? 20 : 0; /* octets de cette trame rangés dans la précédente */
		n += i == 1 ? BIG : 72;
	}
	mad_stream_init(&stream);
	mad_frame_init(&frame);
	mad_synth_init(&synth);
	mad_stream_buffer(&stream, file, 8 * 72 + BIG + MAD_BUFFER_GUARD);
	/* Arrêt du programme par abort() avant la correction */
	out(2, "MP3 avec une trame trop grande : ");
	for(i = 0; i < 100; i++) {
		if(mad_frame_decode(&frame, &stream) == 0) {
			mad_synth_frame(&synth, &frame);
			played += synth.pcm.length == 576;
		} else if(stream.error == MAD_ERROR_BUFLEN)
			break;
		else
			errors += stream.error == MAD_ERROR_BADDATAPTR;
	}
	if(played == 8 && errors == 1)
		out(2, "8 trames jouees, 1 erreur  ok\n");
	else
		out(2, "FAUX (obtenu "), outu(2, played, 0), out(2, " trames et "), outu(2, errors, 0), out(2, " erreurs, attendu 8 et 1)\n");
	mad_synth_finish(&synth);
	mad_frame_finish(&frame);
	mad_stream_finish(&stream);
	simple();
	return 0;
}
