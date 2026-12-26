/*
 * Copyright Patrick Powell 1995
 * This code is based on code written by Patrick Powell (papowell@astart.com)
 * It may be used for any purpose as long as this notice remains intact
 * on all source code distributions
 */

/**************************************************************
 * Original:
 * Patrick Powell Tue Apr 11 09:48:21 PDT 1995
 * A bombproof version of doprnt (dopr) included.
 * Sigh.  This sort of thing is always nasty do deal with.  Note that
 * the version here does not include floating point...
 *
 * snprintf() is used instead of sprintf() as it does limit checks
 * for string length.  This covers a nasty loophole.
 *
 * The other functions are there to prevent NULL pointers from
 * causing nast effects.
 *
 * More Recently:
 *  Brandon Long <blong@fiction.net> 9/15/96 for mutt 0.43
 *  This was ugly.  It is still ugly.  I opted out of floating point
 *  numbers, but the formatter understands just about everything
 *  from the normal C string format, at least as far as I can tell from
 *  the Solaris 2.5 printf(3S) man page.
 *
 *  Brandon Long <blong@fiction.net> 10/22/97 for mutt 0.87.1
 *    Ok, added some minimal floating point support, which means this
 *    probably requires libm on most operating systems.  Don't yet
 *    support the exponent (e,E) and sigfig (g,G).  Also, fmtint()
 *    was pretty badly broken, it just wasn't being exercised in ways
 *    which showed it, so that's been fixed.  Also, formated the code
 *    to mutt conventions, and removed dead code left over from the
 *    original.  Also, there is now a builtin-test, just compile with:
 *           gcc -DTEST_SNPRINTF -o snprintf snprintf.c -lm
 *    and run snprintf for results.
 * 
 *  Thomas Roessler <roessler@guug.de> 01/27/98 for mutt 0.89i
 *    The PGP code was using unsigned hexadecimal formats. 
 *    Unfortunately, unsigned formats simply didn't work.
 *
 *  Michael Elkins <me@cs.hmc.edu> 03/05/98 for mutt 0.90.8
 *    The original code assumed that both snprintf() and vsnprintf() were
 *    missing.  Some systems only have snprintf() but not vsnprintf(), so
 *    the code is now broken down under HAVE_SNPRINTF and HAVE_VSNPRINTF.
 *
 *  Andrew Tridgell (tridge@samba.org) Oct 1998
 *    fixed handling of %.0f
 *    added test for HAVE_LONG_DOUBLE
 *
 * tridge@samba.org, idra@samba.org, April 2001
 *    got rid of fcvt code (twas buggy and made testing harder)
 *    added C99 semantics
 *
 * date: 2002/12/19 19:56:31;  author: herb;  state: Exp;  lines: +2 -0
 * actually print args for %g and %e
 * 
 * date: 2002/06/03 13:37:52;  author: jmcd;  state: Exp;  lines: +8 -0
 * Since includes.h isn't included here, VA_COPY has to be defined here.  I don't
 * see any include file that is guaranteed to be here, so I'm defining it
 * locally.  Fixes AIX and Solaris builds.
 * 
 * date: 2002/06/03 03:07:24;  author: tridge;  state: Exp;  lines: +5 -13
 * put the ifdef for HAVE_VA_COPY in one place rather than in lots of
 * functions
 * 
 * date: 2002/05/17 14:51:22;  author: jmcd;  state: Exp;  lines: +21 -4
 * Fix usage of va_list passed as an arg.  Use __va_copy before using it
 * when it exists.
 * 
 * date: 2002/04/16 22:38:04;  author: idra;  state: Exp;  lines: +20 -14
 * Fix incorrect zpadlen handling in fmtfp.
 * Thanks to Ollie Oldham <ollie.oldham@metro-optix.com> for spotting it.
 * few mods to make it easier to compile the tests.
 * addedd the "Ollie" test to the floating point ones.
 *
 * Martin Pool (mbp@samba.org) April 2003
 *    Remove NO_CONFIG_H so that the test case can be built within a source
 *    tree with less trouble.
 *    Remove unnecessary SAFE_FREE() definition.
 *
 * Martin Pool (mbp@samba.org) May 2003
 *    Put in a prototype for dummy_snprintf() to quiet compiler warnings.
 *
 *    Move #endif to make sure VA_COPY, LDOUBLE, etc are defined even
 *    if the C library has some snprintf functions already.
 *
 * Darren Tucker (dtucker@zip.com.au) 2005
 *    Fix bug allowing read overruns of the source string with "%.*s"
 *    Usually harmless unless the read runs outside the process' allocation
 *    (eg if your malloc does guard pages) in which case it will segfault.
 *    From OpenSSH.  Also added test for same.
 *
 * Simo Sorce (idra@samba.org) Jan 2006
 * 
 *    Add support for position independent parameters 
 *    fix fmtstr now it conforms to sprintf wrt min.max
 *
 **************************************************************/

//#include "replace.h"
//#include "system/locale.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <sys/types.h>
#include <stdint.h>

#undef HAVE_SNPRINTF
#undef HAVE_VSNPRINTF
#undef HAVE_C99_VSNPRINTF
#undef HAVE_ASPRINTF
#undef HAVE_VASPRINTF
//#include <math.h>

#if defined(HAVE_SNPRINTF) && defined(HAVE_VSNPRINTF) && defined(HAVE_C99_VSNPRINTF)
/* only include stdio.h if we are not re-defining snprintf or vsnprintf */
#include <stdio.h>
 /* make the compiler happy with an empty file */
 void dummy_snprintf(void);
 void dummy_snprintf(void) {} 
#endif /* HAVE_SNPRINTF, etc */

/* yes this really must be a ||. Don't muck with this (tridge) */
#if !defined(HAVE_VSNPRINTF) || !defined(HAVE_C99_VSNPRINTF)

#ifdef HAVE_LONG_DOUBLE
#define LDOUBLE long double
#else
#define LDOUBLE double
#endif

#ifdef HAVE_LONG_LONG
#define LLONG long long
#else
#define LLONG long
#endif

#ifndef VA_COPY
#ifdef HAVE_VA_COPY
#define VA_COPY(dest, src) va_copy(dest, src)
#else
#ifdef HAVE___VA_COPY
#define VA_COPY(dest, src) __va_copy(dest, src)
#else
#define VA_COPY(dest, src) (dest) = (src)
#endif
#endif

/*
 * dopr(): poor man's version of doprintf
 *
 * Everything is written while the format is read, and no memory is allocated. Arguments that are given by position
 * ("%2$s") are first put in a table.
 */

/* format flags - Bits */
#define DP_F_MINUS 	(1 << 0)
#define DP_F_PLUS  	(1 << 1)
#define DP_F_SPACE 	(1 << 2)
#define DP_F_NUM   	(1 << 3)
#define DP_F_ZERO  	(1 << 4)
#define DP_F_UP    	(1 << 5)

/* What comes before a signed number */
#define DP_SIGN(negative, flags) \
	((negative) ? "-" : ((flags) & DP_F_PLUS) ? "+" : ((flags) & DP_F_SPACE) ? " " : "")

/* Conversion Flags */
#define DP_C_CHAR    1
#define DP_C_SHORT   2
#define DP_C_LONG    3
#define DP_C_LDOUBLE 4
#define DP_C_LLONG   5
#define DP_C_SIZET   6

#define DP_MAX_ARGS  32 /* for arguments given by position */

#define is_digit(c) ((unsigned int)(c) - '0' < 10)

/* Applications should stay small, and inlining these functions would not save much time */
#define DP_FUNCTION  static __attribute__((noinline))

/* What follows a '%' */
struct dp_spec {
	char type; /* one of "duoxfcsn%", or 0 at the end of the format */
	char cflags;
	int flags;
	int min; /* width */
	int max; /* precision, -1 if there is none */
	int num; /* position of the argument, 0 for the next one */
	int min_num; /* same thing for the width and the precision, -1 if they are not arguments */
	int max_num;
};

union dp_arg {
	LLONG value;
	LDOUBLE fvalue;
	const char *strvalue;
	void *pnum;
};

struct dp_args {
	va_list ap;
	union dp_arg table[DP_MAX_ARGS];
};

struct dp_out {
	char *buffer;
	size_t currlen;
	size_t maxlen;
};

struct dp_state {
	struct dp_out out;
	struct dp_args args;
	const char *base; /* the format */
	int pfirst; /* no argument yet */
	int pflag; /* they are given by position */
};

DP_FUNCTION void dopr_text(struct dp_out *out, const char *text, size_t len)
{
	size_t room = (out->currlen < out->maxlen) ? (out->maxlen - out->currlen) : 0;
	char *dest = out->buffer + out->currlen;

	out->currlen += len;
	if (len > room)
		len = room;
	if (len > 8)
		memcpy(dest, text, len);
	else
		for ( ; len; len--)
			*dest++ = *text++;
}

DP_FUNCTION void dopr_pad_more(struct dp_out *out, char c, int len)
{
	size_t currlen = out->currlen;

	out->currlen += len;
	for ( ; len > 0; len--, currlen++) {
		if (currlen < out->maxlen)
			out->buffer[currlen] = c;
	}
}

static inline void dopr_pad(struct dp_out *out, char c, int len)
{
	if (len > 0)
		dopr_pad_more(out, c, len);
}

static int dopr_number(const char **format)
{
	const char *p = *format;
	int num = 0;

	while (is_digit(*p))
		num = 10 * num + (*p++ - '0');
	*format = p;
	return num;
}

static const char *dopr_flags(const char *format, int *flags)
{
	for ( ; ; format++) {
		switch (*format) {
		case '-': *flags |= DP_F_MINUS; break;
		case '+': *flags |= DP_F_PLUS; break;
		case ' ': *flags |= DP_F_SPACE; break;
		case '#': *flags |= DP_F_NUM; break;
		case '0': *flags |= DP_F_ZERO; break;
		case 'I': break; /* internationalization not supported yet */
		default: return format;
		}
	}
}

/* Reads "*" or "*2$", returns NULL if something is wrong */
DP_FUNCTION const char *dopr_star(const char *format, int *num)
{
	format++;
	*num = 0;
	if (is_digit(*format)) {
		*num = dopr_number(&format);
		if (*format++ != '$' || *num == 0)
			return NULL;
	}
	return format;
}

/* Reads what follows a '%', returns NULL if it is not supported */
static const char *dopr_spec(const char *format, struct dp_spec *spec)
{
	char type = *format;

	spec->cflags = 0;
	spec->flags = 0;
	spec->min = 0;
	spec->max = -1;
	spec->num = 0;
	spec->min_num = -1;
	spec->max_num = -1;

	/* Nothing to read before the letter, most of the time */
	if ((unsigned char)type <= '9' || type == 'I') {
		format = dopr_flags(format, &spec->flags);
		spec->min = dopr_number(&format);
		if (*format == '$') {
			spec->num = spec->min;
			if (spec->num == 0) /* what ?? */
				return NULL;
			format = dopr_flags(format + 1, &spec->flags);
			spec->min = dopr_number(&format);
		}
		if (*format == '*') {
			format = dopr_star(format, &spec->min_num);
			if (!format)
				return NULL;
		}
		if (*format == '.') {
			format++;
			if (*format == '*') {
				format = dopr_star(format, &spec->max_num);
				if (!format)
					return NULL;
			} else
				spec->max = dopr_number(&format);
		}
		type = *format;
	}

	if (type == 'h') {
		spec->cflags = DP_C_SHORT;
		type = *++format;
		if (type == 'h') {
			spec->cflags = DP_C_CHAR;
			type = *++format;
		}
	} else if (type == 'l') {
		spec->cflags = DP_C_LONG;
		type = *++format;
		if (type == 'l') {	/* It's a long long */
			spec->cflags = DP_C_LLONG;
			type = *++format;
		}
	} else if (type == 'L' || type == 'z') {
		spec->cflags = (type == 'L') ? DP_C_LDOUBLE : DP_C_SIZET;
		type = *++format;
	}

	switch (type) {
	case '\0': /* the end of the format */
		format--;
		break;
	case 'd':
	case 'u':
	case 'o':
	case 'x':
	case 'f':
	case 'c':
	case 's':
	case 'n':
	case '%':
		break;
	case 'i':
		type = 'd';
		break;
	case 'X':
		type = 'x';
		spec->flags |= DP_F_UP;
		break;
	case 'p':
		type = 'x';
		spec->cflags = DP_C_LONG;
		break;
	case 'A':
	case 'E':
	case 'G':
	case 'F':
	case 'a':
	case 'e':
	case 'g':
		/* hex and scientific notations not supported yet */
		type = 'f';
		break;
	default:
		/* Unknown, bail out*/
		return NULL;
	}
	spec->type = type;
	return format + 1;
}

/* Gets the next argument */
DP_FUNCTION void dopr_next(struct dp_args *args, union dp_arg *arg, int type, int cflags)
{
	switch (type) {
	case 'd':
	case 'c':
		if (cflags == DP_C_LLONG)
			arg->value = va_arg (args->ap, LLONG);
		else if (cflags == DP_C_LONG)
			arg->value = va_arg (args->ap, long int);
		else if (cflags == DP_C_SIZET)
			arg->value = va_arg (args->ap, ssize_t);
		else {
			int value = va_arg (args->ap, int);
			if (cflags == DP_C_SHORT)
				value = (short int)value;
			else if (cflags == DP_C_CHAR)
				value = (signed char)value;
			arg->value = value;
		}
		break;

	case 'u':
	case 'o':
	case 'x':
		if (cflags == DP_C_LLONG)
			arg->value = va_arg (args->ap, unsigned LLONG);
		else if (cflags == DP_C_LONG)
			arg->value = va_arg (args->ap, unsigned long int);
		else if (cflags == DP_C_SIZET)
			arg->value = va_arg (args->ap, size_t);
		else {
			unsigned int value = va_arg (args->ap, unsigned int);
			if (cflags == DP_C_SHORT)
				value = (unsigned short int)value;
			else if (cflags == DP_C_CHAR)
				value = (unsigned char)value;
			arg->value = value;
		}
		break;

	case 'f':
		if (cflags == DP_C_LDOUBLE)
			arg->fvalue = va_arg (args->ap, LDOUBLE);
		else
			arg->fvalue = va_arg (args->ap, double);
		break;

	case 's':
		arg->strvalue = va_arg (args->ap, char *);
		break;

	case 'n':
		arg->pnum = va_arg (args->ap, void *);
		break;
	}
}

/* Gets the argument at the given position, or the next one */
static void dopr_arg(struct dp_args *args, union dp_arg *arg, int num, int type, int cflags)
{
	if (num > 0)
		*arg = args->table[num - 1];
	else
		dopr_next(args, arg, type, cflags);
}

/* Reads the arguments of a format where they are given by position. All of them must be. */
DP_FUNCTION int dopr_table(struct dp_args *args, const char *format)
{
	struct {
		char type;
		char cflags;
	} table[DP_MAX_ARGS];
	struct dp_spec spec;
	int max_pos = 0;
	int i;

	memset(table, 0, sizeof(table));
	while ((format = strchr(format, '%')) != NULL) {
		format = dopr_spec(format + 1, &spec);
		if (!format)
			return 0;
		if (spec.type == '%' || spec.type == '\0')
			continue;
		for (i = 0; i < 3; i++) {
			int num = (i == 0) ? spec.num : (i == 1) ? spec.min_num : spec.max_num;
			char type = (i == 0) ? spec.type : 'd';

			if (num < 0)
				continue;
			if (num == 0 || num > DP_MAX_ARGS)
				return 0;
			if (table[num - 1].type == 0) {
				table[num - 1].type = type;
				table[num - 1].cflags = (i == 0) ? spec.cflags : 0;
			} else if (table[num - 1].type != type) {
				/* all the references to a parameter must be of the same type */
				return 0;
			}
			if (num > max_pos)
				max_pos = num;
		}
	}
	/* parameters that are not used are taken for integers */
	for (i = 0; i < max_pos; i++)
		dopr_next(args, &args->table[i], table[i].type ? table[i].type : 'd', table[i].cflags);
	return 1;
}

/* Writes the digits of a number before end, returns the first of them */
DP_FUNCTION char *dopr_digits(char *end, unsigned LLONG value, int type, int flags)
{
	uint32_t low;

	if (type != 'u') {
		const char *digits = (flags & DP_F_UP) ? "0123456789ABCDEF" : "0123456789abcdef";
		int shift = (type == 'x') ? 4 : 3;

		do {
			*--end = digits[(uint32_t)value & ((1 << shift) - 1)];
			value >>= shift;
		} while (value);
		return end;
	}

	/* A 64-bit division is slow: get nine digits from each of them */
	while (value >> 32) {
		unsigned LLONG high = value / 1000000000;
		char *start = end - 9;

		low = (uint32_t)(value - high * 1000000000);
		value = high;
		while (end > start) {
			*--end = '0' + low % 10;
			low /= 10;
		}
	}
	low = (uint32_t)value;
	do {
		*--end = '0' + low % 10;
		low /= 10;
	} while (low);
	return end;
}

/*
 * Writes what comes before the len characters of a number: spaces, sign (or prefix) and zeros. Returns the number of
 * spaces to write after it.
 */
DP_FUNCTION int dopr_sign(struct dp_out *out, const char *sign, int len, int min, int flags)
{
	int padlen = min - len;

	if (sign[0])
		padlen -= sign[1] ? 2 : 1;
	if (!(flags & (DP_F_MINUS | DP_F_ZERO)))
		dopr_pad(out, ' ', padlen);
	for ( ; *sign; sign++)
		dopr_pad(out, *sign, 1);
	if (flags & DP_F_MINUS)
		return padlen; /* Left Justify */
	if (flags & DP_F_ZERO)
		dopr_pad(out, '0', padlen);
	return 0;
}

DP_FUNCTION void fmtstr(struct dp_out *out, const char *value, int len, int min, int flags)
{
	if (!(flags & DP_F_MINUS))
		dopr_pad(out, ' ', min - len);
	dopr_text(out, value, len);
	if (flags & DP_F_MINUS)
		dopr_pad(out, ' ', min - len); /* Left Justify */
}

static void fmtint(struct dp_out *out, unsigned LLONG value, int type, int min, int max, int flags)
{
	char convert[24]; /* 22 octal digits for 64 bits */
	char *digits;
	const char *sign = "";
	int place, zpadlen, spadlen;

	if (type == 'd') {
		int negative = ((LLONG)value < 0);

		sign = DP_SIGN(negative, flags);
		if (negative)
			value = -value;
		type = 'u';
	} else if ((flags & DP_F_NUM) && type == 'x' && value != 0)
		sign = (flags & DP_F_UP) ? "0X" : "0x";

	digits = dopr_digits(convert + sizeof(convert), value, type, flags);
	place = convert + sizeof(convert) - digits;
	if (max == 0 && value == 0)
		place = 0; /* no digit at all */
	if ((flags & DP_F_NUM) && type == 'o' && max <= place && (value != 0 || place == 0))
		sign = "0";
	zpadlen = (max > place) ? (max - place) : 0;
	if (max >= 0)
		flags &= ~DP_F_ZERO;
	spadlen = dopr_sign(out, sign, zpadlen + place, min, flags);
	dopr_pad(out, '0', zpadlen);
	dopr_text(out, digits, place);
	dopr_pad(out, ' ', spadlen);
}

/* This only uses integers, since floating point numbers are slow */
static void fmtfp(struct dp_out *out, double fvalue, int min, int max, int flags)
{
	char convert[20 + 1 + 9];
	char *end = convert + sizeof(convert);
	char *point, *digits;
	union {
		double d;
		unsigned LLONG u;
	} bits;
	unsigned LLONG intpart, fracpart;
	uint32_t power = 1, decimals;
	int exponent, negative, spadlen, i;
	int zeros = 0;

	bits.d = fvalue;
	negative = ((LLONG)bits.u < 0) && (bits.u << 1);
	bits.u = bits.u << 1 >> 1;
	exponent = (int)(bits.u >> 52) - 1023;

	if (exponent == 1024) {
		flags &= ~DP_F_ZERO;
		spadlen = dopr_sign(out, DP_SIGN(negative, flags), 3, min, flags);
		dopr_text(out, (bits.u << 12) ? "nan" : "inf", 3);
		dopr_pad(out, ' ', spadlen);
		return;
	}

	/* 
	 * AIX manpage says the default is 0, but Solaris says the default
	 * is 6, and sprintf on AIX defaults to 6
	 */
	if (max < 0)
		max = 6;

	/* Sorry, we only support 9 digits past the decimal */
	if (max > 9)
		max = 9;

	/* Numbers that take more than 64 bits: only the first digits are known anyway */
	while (exponent >= 64) {
		bits.d *= 0.1;
		zeros++;
		exponent = (int)(bits.u >> 52) - 1023;
	}

	/* The fractional part takes 64 bits */
	fracpart = (bits.u << 12 >> 12) | ((unsigned LLONG)1 << 52);
	if (exponent >= 52) {
		intpart = fracpart << (exponent - 52);
		fracpart = 0;
	} else if (exponent >= 0) {
		intpart = fracpart >> (52 - exponent);
		fracpart <<= 12 + exponent;
	} else {
		intpart = 0;
		fracpart = (exponent >= -64) ? (fracpart << 11 >> (-1 - exponent)) : 0;
	}

	/* We "cheat" by converting the fractional part to integer by
	 * multiplying by a factor of 10
	 */
	for (i = 0; i < max; i++)
		power *= 10;
	fracpart = (unsigned LLONG)(uint32_t)(fracpart >> 32) * power +
		((unsigned LLONG)(uint32_t)fracpart * power >> 32);
	decimals = (uint32_t)(fracpart >> 32) + ((uint32_t)fracpart >> 31);
	if (decimals >= power) {
		decimals -= power;
		intpart++;
	}

	point = end;
	for (i = 0; i < max; i++) {
		*--point = '0' + decimals % 10;
		decimals /= 10;
	}
	if (max > 0 || (flags & DP_F_NUM))
		*--point = '.';
	digits = dopr_digits(point, intpart, 'u', 0);

	spadlen = dopr_sign(out, DP_SIGN(negative, flags), end - digits + zeros, min, flags);
	dopr_text(out, digits, point - digits);
	dopr_pad(out, '0', zeros);
	dopr_text(out, point, end - point);
	dopr_pad(out, ' ', spadlen);
}

/* Writes what a '%' asks for. Returns the rest of the format, or NULL if it is not supported */
DP_FUNCTION const char *dopr_conversion(struct dp_state *state, const char *format)
{
	struct dp_out *out = &state->out;
	struct dp_args *args = &state->args;
	struct dp_spec spec;
	union dp_arg arg;
	char character;
	int len;

	format = dopr_spec(format, &spec);
	if (!format)
		return NULL;
	if (spec.type == '%') {
		dopr_pad(out, '%', 1);
		return format;
	}
	if (spec.type == '\0')
		return format;

	if (state->pfirst) {
		state->pfirst = 0;
		state->pflag = (spec.num > 0);
		if (state->pflag && !dopr_table(args, state->base))
			return NULL;
	}
	if (state->pflag != (spec.num > 0) || (!state->pflag && (spec.min_num > 0 || spec.max_num > 0))) {
		/* parameters must be all positioned or none */
		return NULL;
	}

	if (spec.min_num >= 0) {
		dopr_arg(args, &arg, spec.min_num, 'd', 0);
		spec.min = (int)arg.value;
		if (spec.min < 0) {
			spec.min = -spec.min;
			spec.flags |= DP_F_MINUS;
		}
	}
	if (spec.max_num >= 0) {
		dopr_arg(args, &arg, spec.max_num, 'd', 0);
		spec.max = (int)arg.value;
		if (spec.max < 0)
			spec.max = -1;
	}
	dopr_arg(args, &arg, spec.num, spec.type, spec.cflags);

	switch (spec.type) {
	case 'f':
		fmtfp(out, arg.fvalue, spec.min, spec.max, spec.flags);
		break;

	case 'c':
		character = (char)arg.value;
		fmtstr(out, &character, 1, spec.min, spec.flags);
		break;

	case 's':
		if (!arg.strvalue)
			arg.strvalue = "(NULL)";
		if (spec.max < 0)
			len = strlen(arg.strvalue);
		else
			for (len = 0; len != spec.max && arg.strvalue[len]; len++);
		fmtstr(out, arg.strvalue, len, spec.min, spec.flags);
		break;

	case 'n':
		if (spec.cflags == DP_C_CHAR)
			*((char *)(arg.pnum)) = (char)out->currlen;
		else if (spec.cflags == DP_C_SHORT)
			*((short int *)(arg.pnum)) = (short int)out->currlen;
		else if (spec.cflags == DP_C_LONG)
			*((long int *)(arg.pnum)) = (long int)out->currlen;
		else if (spec.cflags == DP_C_LLONG)
			*((LLONG *)(arg.pnum)) = (LLONG)out->currlen;
		else if (spec.cflags == DP_C_SIZET)
			*((ssize_t *)(arg.pnum)) = (ssize_t)out->currlen;
		else
			*((int *)(arg.pnum)) = (int)out->currlen;
		break;

	default:
		fmtint(out, arg.value, spec.type, spec.min, spec.max, spec.flags);
		break;
	}
	return format;
}

static int dopr(char *buffer, size_t maxlen, const char *format, va_list args_in)
{
	struct dp_state state;
	size_t currlen = 0;
	int ret = -1;
	char c;

	VA_COPY(state.args.ap, args_in);
	state.out.buffer = buffer;
	state.out.maxlen = maxlen;
	state.base = format;
	state.pfirst = 1;
	state.pflag = 0;

	while ((c = *format++) != '\0') {
		if (c != '%') {
			if (currlen < maxlen)
				buffer[currlen] = c;
			currlen++;
			continue;
		}

		/* The most common ones do not need everything that dopr_conversion() does: "%d", "%u", "%5d", "%05d", "%s" */
		if (!state.pflag) {
			const char *p = format;
			int width = 0;
			char pad = ' ';

			if (*p == '0')
				pad = *p++;
			if (is_digit(*p))
				width = *p++ - '0';
			c = *p++;
			if ((c == 'd' || c == 'u') && currlen + 20 <= maxlen) {
				uint32_t value = va_arg (state.args.ap, int);
				uint32_t power = 10;
				char *dest = buffer + currlen;
				int negative = (c == 'd' && (int32_t)value < 0);
				int len = 1;

				if (negative)
					value = -value;
				for ( ; len < 10 && value >= power; len++)
					power *= 10;
				width -= len + negative;
				if (negative && pad == '0')
					*dest++ = '-';
				for ( ; width > 0; width--)
					*dest++ = pad;
				if (negative && pad != '0')
					*dest++ = '-';
				dest += len;
				currlen = dest - buffer;
				while (value >= 10) {
					uint32_t next = value / 10;

					*--dest = '0' + (value - next * 10);
					value = next;
				}
				*--dest = '0' + value;
				state.pfirst = 0;
				format = p;
				continue;
			}
			if (c == 's' && p == format + 1) {
				const char *text = va_arg (state.args.ap, const char *);

				if (!text)
					text = "(NULL)";
				while ((c = *text++) != '\0') {
					if (currlen < maxlen)
						buffer[currlen] = c;
					currlen++;
				}
				state.pfirst = 0;
				format = p;
				continue;
			}
		}

		state.out.currlen = currlen;
		format = dopr_conversion(&state, format);
		currlen = state.out.currlen;
		if (!format)
			goto done;
	}
	ret = currlen;

done:
	va_end(state.args.ap);
	if (maxlen != 0)
		buffer[(currlen < maxlen) ? currlen : (maxlen - 1)] = '\0';
	return ret;
}

 int vsnprintf (char *str, size_t count, const char *fmt, va_list args)
{
	return dopr(str, count, fmt, args);
}

int vfprintf(FILE *stream, const char *format, va_list ap)
{
	char buf[256];
	char *s = buf;
	va_list ap2;
	int ret;

	VA_COPY(ap2, ap);
	ret = vsnprintf(buf, sizeof(buf), format, ap2);
	va_end(ap2);

	if (ret >= (int)sizeof(buf)) {
		s = (char *)malloc(ret + 1);
		if (!s) return -1;
		VA_COPY(ap2, ap);
		vsnprintf(s, ret + 1, format, ap2);
		va_end(ap2);
	}
	if (ret > 0)
		fwrite(s, 1, ret, stream);
	if (s != buf)
		free(s);
	return ret;
}

__attribute__((weak)) int vprintf(const char *format, va_list ap)
{
	return vfprintf(stdout, format, ap);
}

/* vsprintf() is a function of the firmware: stdio.h gives this name to this one. */
__attribute__((weak)) int _vsprintf(char *str, const char *format, va_list ap)
{
	return vsnprintf(str, 0x7fffffff, format, ap);
}

#endif

/* yes this really must be a ||. Don't muck with this (tridge)
 *
 * The logic for these two is that we need our own definition if the
 * OS *either* has no definition of *sprintf, or if it does have one
 * that doesn't work properly according to the autoconf test.
 */
#if !defined(HAVE_SNPRINTF) || !defined(HAVE_C99_VSNPRINTF)
 int snprintf(char *str,size_t count,const char *fmt,...)
{
	size_t ret;
	va_list ap;
    
	va_start(ap, fmt);
	ret = vsnprintf(str, count, fmt, ap);
	va_end(ap);
	return ret;
}
#endif

#ifdef MPU_JZ4740
int _sprintf(char *str,const char *fmt,...)
#else
int sprintf(char *str,const char *fmt,...)
#endif
{
	va_list ap;
	int ret;
    
	va_start(ap, fmt);
	ret = vsnprintf(str, 0x7fffffff, fmt, ap);
	va_end(ap);

	return ret;
}

#ifndef HAVE_C99_VSNPRINTF
int _printf(const char *fmt, ...)
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = vfprintf(stdout, fmt, ap);
	va_end(ap);

	return ret;
}
#endif

#ifndef HAVE_C99_VSNPRINTF
#ifdef MPU_JZ4740
int _fprintf(FILE *stream, const char *fmt, ...)
#else
int fprintf(FILE *stream, const char *fmt, ...)
#endif
{
	va_list ap;
	int ret;

	va_start(ap, fmt);
	ret = vfprintf(stream, fmt, ap);
	va_end(ap);

	return ret;
}
#endif

#endif 

#ifndef HAVE_VASPRINTF
 int vasprintf(char **ptr, const char *format, va_list ap)
{
	int ret;
	va_list ap2;

	VA_COPY(ap2, ap);
	ret = vsnprintf(NULL, 0, format, ap2);
	va_end(ap2);
	if (ret < 0) return ret;

	(*ptr) = (char *)malloc(ret+1);
	if (!*ptr) return -1;

	VA_COPY(ap2, ap);
	ret = vsnprintf(*ptr, ret+1, format, ap2);
	va_end(ap2);

	return ret;
}
#endif


#ifndef HAVE_ASPRINTF
 int asprintf(char **ptr, const char *format, ...)
{
	va_list ap;
	int ret;
	
	*ptr = NULL;
	va_start(ap, format);
	ret = vasprintf(ptr, format, ap);
	va_end(ap);

	return ret;
}
#endif

#ifdef TEST_SNPRINTF

 int sprintf(char *str,const char *fmt,...);
 int printf(const char *fmt,...);

 int main (void)
{
	char buf1[1024];
	char buf2[1024];
	char *buf3;
	char *fp_fmt[] = {
		"%1.1f",
		"%-1.5f",
		"%1.5f",
		"%123.9f",
		"%10.5f",
		"% 10.5f",
		"%+22.9f",
		"%+4.9f",
		"%01.3f",
		"%4f",
		"%3.1f",
		"%3.2f",
		"%.0f",
		"%f",
		"%-8.8f",
		"%-9.9f",
		NULL
	};
	double fp_nums[] = { 6442452944.1234, -1.5, 134.21, 91340.2, 341.1234, 203.9, 0.96, 0.996, 
			     0.9996, 1.996, 4.136, 5.030201, 0.00205,
			     /* END LIST */ 0};
	char *int_fmt[] = {
		"%-1.5d",
		"%1.5d",
		"%123.9d",
		"%5.5d",
		"%10.5d",
		"% 10.5d",
		"%+22.33d",
		"%01.3d",
		"%4d",
		"%d",
		NULL
	};
	long int_nums[] = { -1, 134, 91340, 341, 0203, 1234567890, 0};
	char *str_fmt[] = {
		"%10.5s",
		"%-10.5s",
		"%5.10s",
		"%-5.10s",
		"%10.1s",
		"%0.10s",
		"%10.0s",
		"%1.10s",
		"%s",
		"%.1s",
		"%.10s",
		"%10s",
		NULL
	};
	char *str_vals[] = {"hello", "a", "", "a longer string", NULL};
#ifdef HAVE_LONG_LONG
	char *ll_fmt[] = {
		"%llu",
		NULL
	};
	LLONG ll_nums[] = { 134, 91340, 341, 0203, 1234567890, 128006186140000000LL, 0};
#endif
	int x, y;
	int fail = 0;
	int num = 0;
	int l1, l2;
	char *ss_fmt[] = {
		"%zd",
		"%zu",
		NULL
	};
	size_t ss_nums[] = {134, 91340, 123456789, 0203, 1234567890, 0};

	printf ("Testing snprintf format codes against system sprintf...\n");

	for (x = 0; fp_fmt[x] ; x++) {
		for (y = 0; fp_nums[y] != 0 ; y++) {
			buf1[0] = buf2[0] = '\0';
			l1 = snprintf(buf1, sizeof(buf1), fp_fmt[x], fp_nums[y]);
			l2 = sprintf (buf2, fp_fmt[x], fp_nums[y]);
			buf1[1023] = buf2[1023] = '\0';
			if (strcmp (buf1, buf2) || (l1 != l2)) {
				printf("snprintf doesn't match Format: %s\n\tsnprintf(%d) = [%s]\n\t sprintf(%d) = [%s]\n", 
				       fp_fmt[x], l1, buf1, l2, buf2);
				fail++;
			}
			num++;
		}
	}

	for (x = 0; int_fmt[x] ; x++) {
		for (y = 0; int_nums[y] != 0 ; y++) {
			buf1[0] = buf2[0] = '\0';
			l1 = snprintf(buf1, sizeof(buf1), int_fmt[x], int_nums[y]);
			l2 = sprintf (buf2, int_fmt[x], int_nums[y]);
			buf1[1023] = buf2[1023] = '\0';
			if (strcmp (buf1, buf2) || (l1 != l2)) {
				printf("snprintf doesn't match Format: %s\n\tsnprintf(%d) = [%s]\n\t sprintf(%d) = [%s]\n", 
				       int_fmt[x], l1, buf1, l2, buf2);
				fail++;
			}
			num++;
		}
	}

	for (x = 0; str_fmt[x] ; x++) {
		for (y = 0; str_vals[y] != 0 ; y++) {
			buf1[0] = buf2[0] = '\0';
			l1 = snprintf(buf1, sizeof(buf1), str_fmt[x], str_vals[y]);
			l2 = sprintf (buf2, str_fmt[x], str_vals[y]);
			buf1[1023] = buf2[1023] = '\0';
			if (strcmp (buf1, buf2) || (l1 != l2)) {
				printf("snprintf doesn't match Format: %s\n\tsnprintf(%d) = [%s]\n\t sprintf(%d) = [%s]\n", 
				       str_fmt[x], l1, buf1, l2, buf2);
				fail++;
			}
			num++;
		}
	}

#ifdef HAVE_LONG_LONG
	for (x = 0; ll_fmt[x] ; x++) {
		for (y = 0; ll_nums[y] != 0 ; y++) {
			buf1[0] = buf2[0] = '\0';
			l1 = snprintf(buf1, sizeof(buf1), ll_fmt[x], ll_nums[y]);
			l2 = sprintf (buf2, ll_fmt[x], ll_nums[y]);
			buf1[1023] = buf2[1023] = '\0';
			if (strcmp (buf1, buf2) || (l1 != l2)) {
				printf("snprintf doesn't match Format: %s\n\tsnprintf(%d) = [%s]\n\t sprintf(%d) = [%s]\n", 
				       ll_fmt[x], l1, buf1, l2, buf2);
				fail++;
			}
			num++;
		}
	}
#endif

#define BUFSZ 2048

	buf1[0] = buf2[0] = '\0';
	if ((buf3 = malloc(BUFSZ)) == NULL) {
		fail++;
	} else {
		num++;
		memset(buf3, 'a', BUFSZ);
		snprintf(buf1, sizeof(buf1), "%.*s", 1, buf3);
		buf1[1023] = '\0';
		if (strcmp(buf1, "a") != 0) {
			printf("length limit buf1 '%s' expected 'a'\n", buf1);
			fail++;
		}
        }

	buf1[0] = buf2[0] = '\0';
	l1 = snprintf(buf1, sizeof(buf1), "%4$*1$d %2$s %3$*1$.*1$f", 3, "pos test", 12.3456, 9);
	l2 = sprintf(buf2, "%4$*1$d %2$s %3$*1$.*1$f", 3, "pos test", 12.3456, 9);
	buf1[1023] = buf2[1023] = '\0';
	if (strcmp(buf1, buf2) || (l1 != l2)) {
		printf("snprintf doesn't match Format: %s\n\tsnprintf(%d) = [%s]\n\t sprintf(%d) = [%s]\n",
				"%4$*1$d %2$s %3$*1$.*1$f", l1, buf1, l2, buf2);
		fail++;
	}

	buf1[0] = buf2[0] = '\0';
	l1 = snprintf(buf1, sizeof(buf1), "%4$*4$d %2$s %3$*4$.*4$f", 3, "pos test", 12.3456, 9);
	l2 = sprintf(buf2, "%4$*4$d %2$s %3$*4$.*4$f", 3, "pos test", 12.3456, 9);
	buf1[1023] = buf2[1023] = '\0';
	if (strcmp(buf1, buf2)) {
		printf("snprintf doesn't match Format: %s\n\tsnprintf(%d) = [%s]\n\t sprintf(%d) = [%s]\n",
				"%4$*1$d %2$s %3$*1$.*1$f", l1, buf1, l2, buf2);
		fail++;
	}

	for (x = 0; ss_fmt[x] ; x++) {
		for (y = 0; ss_nums[y] != 0 ; y++) {
			buf1[0] = buf2[0] = '\0';
			l1 = snprintf(buf1, sizeof(buf1), ss_fmt[x], ss_nums[y]);
			l2 = sprintf (buf2, ss_fmt[x], ss_nums[y]);
			buf1[1023] = buf2[1023] = '\0';
			if (strcmp (buf1, buf2) || (l1 != l2)) {
				printf("snprintf doesn't match Format: %s\n\tsnprintf(%d) = [%s]\n\t sprintf(%d) = [%s]\n", 
				       ss_fmt[x], l1, buf1, l2, buf2);
				fail++;
			}
			num++;
		}
	}
#if 0
	buf1[0] = buf2[0] = '\0';
	l1 = snprintf(buf1, sizeof(buf1), "%lld", (LLONG)1234567890);
	l2 = sprintf(buf2, "%lld", (LLONG)1234567890);
	buf1[1023] = buf2[1023] = '\0';
	if (strcmp(buf1, buf2)) {
		printf("snprintf doesn't match Format: %s\n\tsnprintf(%d) = [%s]\n\t sprintf(%d) = [%s]\n",
				"%lld", l1, buf1, l2, buf2);
		fail++;
	}

	buf1[0] = buf2[0] = '\0';
	l1 = snprintf(buf1, sizeof(buf1), "%Lf", (LDOUBLE)890.1234567890123);
	l2 = sprintf(buf2, "%Lf", (LDOUBLE)890.1234567890123);
	buf1[1023] = buf2[1023] = '\0';
	if (strcmp(buf1, buf2)) {
		printf("snprintf doesn't match Format: %s\n\tsnprintf(%d) = [%s]\n\t sprintf(%d) = [%s]\n",
				"%Lf", l1, buf1, l2, buf2);
		fail++;
	}
#endif
	printf ("%d tests failed out of %d.\n", fail, num);

	printf("seeing how many digits we support\n");
	{
		double v0 = 0.12345678901234567890123456789012345678901;
		for (x=0; x<100; x++) {
			double p = pow(10, x); 
			double r = v0*p;
			snprintf(buf1, sizeof(buf1), "%1.1f", r);
			sprintf(buf2,                "%1.1f", r);
			if (strcmp(buf1, buf2)) {
				printf("we seem to support %d digits\n", x-1);
				break;
			}
		}
	}

	return 0;
}
#endif /* TEST_SNPRINTF */
