/* inffast.c -- fast decoding
 * Copyright (C) 1995-2008, 2010 Mark Adler
 * For conditions of distribution and use, see copyright notice in zlib.h
 */

#include "zutil.h"
#include "inftrees.h"
#include "inflate.h"
#include "inffast.h"

#ifndef ASMINF

/* Allow machine dependent optimization for post-increment or pre-increment.
   Based on testing to date,
   Pre-increment preferred for:
   - PowerPC G3 (Adler)
   - MIPS R5000 (Randers-Pehrson)
   Post-increment preferred for:
   - none
   No measurable difference:
   - Pentium III (Anderson)
   - M68060 (Nikl)
 */
#ifdef POSTINC
#  define OFF 0
#  define PUP(a) *(a)++
#else
#  define OFF 1
#  define PUP(a) *++(a)
#endif

/* Four bytes, at any address */
typedef struct { unsigned v; } __attribute__((packed, may_alias)) word4;
#define WORD(a) (((word4 *)(a))->v)

/* Copy len bytes, len > 0, and return the end of the copy.  The two areas may
   overlap if they start at least four bytes apart. */
static __inline__ unsigned char *copy_words(out, from, len)
unsigned char *out;
unsigned char *from;
unsigned len;
{
    unsigned char *end = out + len;

    if (len >= 4) {
        unsigned char *tail = from + len - 4;
        while (out < end - 4) {
            WORD(out) = WORD(from);
            out += 4;
            from += 4;
        }
        WORD(end - 4) = WORD(tail);     /* may write some bytes again */
    }
    else {
        unsigned char a = from[0], b = from[len >> 1], c = from[len - 1];
        out[0] = a;
        out[len >> 1] = b;
        out[len - 1] = c;
    }
    return end;
}

/*
   Decode literal, length, and distance codes and write out the resulting
   literal and match bytes until either not enough input or output is
   available, an end-of-block is encountered, or a data error is encountered.
   When large enough input and output buffers are supplied to inflate(), for
   example, a 16K input buffer and a 64K output buffer, more than 95% of the
   inflate execution time is spent in this routine.

   Entry assumptions:

        state->mode == LEN
        strm->avail_in >= 6
        strm->avail_out > 0
        start >= strm->avail_out
        state->bits < 8

   On return, state->mode is one of:

        LEN -- ran out of output space or enough available input
        MATCH -- a match left to the caller: not enough output space, or a
                 distance too close to the size of the window
        TYPE -- reached end of block code, inflate() to interpret next block
        BAD -- error in block data

   Notes:

    - The maximum input bits used by a length/distance pair is 15 bits for the
      length code, 5 bits for the length extra, 15 bits for the distance code,
      and 13 bits for the distance extra.  This totals 48 bits, or six bytes.
      Therefore if strm->avail_in >= 6, then there is enough input to avoid
      checking for available input while decoding.

    - A length/distance pair can output up to 258 bytes.  inflate_fast() does
      not write a match that does not fit: it stores it in the state.  This
      lets a caller that asks for a few bytes at a time, such as libpng with
      its rows, get all of them from here.
 */
void ZLIB_INTERNAL inflate_fast(strm, start)
z_streamp strm;
unsigned start;         /* inflate()'s starting value for strm->avail_out */
{
    struct inflate_state FAR *state;
    unsigned char FAR *in;      /* local strm->next_in */
    unsigned char FAR *last;    /* while in < last, enough input available */
    unsigned char FAR *out;     /* local strm->next_out */
    unsigned char FAR *beg;     /* inflate()'s initial strm->next_out */
    unsigned char FAR *end;     /* while out < end, enough space available */
#ifdef INFLATE_STRICT
    unsigned dmax;              /* maximum distance from zlib header */
#endif
    unsigned wsize;             /* window size or zero if not using window */
    unsigned whave;             /* valid bytes in the window */
    unsigned wnext;             /* window write index */
    unsigned char FAR *window;  /* allocated sliding window, if wsize != 0 */
    unsigned long hold;         /* local strm->hold */
    unsigned bits;              /* local strm->bits */
    code const FAR *lcode;      /* local strm->lencode */
    code const FAR *dcode;      /* local strm->distcode */
    unsigned lmask;             /* mask for first level of length codes */
    unsigned dmask;             /* mask for first level of distance codes */
    code here;                  /* retrieved table entry */
    unsigned op;                /* code bits, operation, extra bits, or */
                                /*  window position, window bytes to copy */
    unsigned len;               /* match length, unused bytes */
    unsigned dist;              /* match distance */
    unsigned char FAR *from;    /* where to copy match from */
    unsigned char FAR *mark;    /* in and bits before the length code, */
    unsigned mbits;             /*  for inflateMark() */

    /* copy state to local variables */
    state = (struct inflate_state FAR *)strm->state;
    in = strm->next_in - OFF;
    last = in + (strm->avail_in - 5);
    out = strm->next_out - OFF;
    beg = out - (start - strm->avail_out);
    end = out + strm->avail_out;
#ifdef INFLATE_STRICT
    dmax = state->dmax;
#endif
    wsize = state->wsize;
    whave = state->whave;
    wnext = state->wnext;
    window = state->window;
    hold = state->hold;
    bits = state->bits;
    lcode = state->lencode;
    dcode = state->distcode;
    lmask = (1U << state->lenbits) - 1;
    dmask = (1U << state->distbits) - 1;

    /* decode literals and length/distances until end-of-block or not enough
       input data or output space */
    do {
        if (bits < 15) {
            hold += (unsigned long)(PUP(in)) << bits;
            bits += 8;
            hold += (unsigned long)(PUP(in)) << bits;
            bits += 8;
        }
        here = lcode[hold & lmask];
        op = (unsigned)(here.bits);
        hold >>= op;
        bits -= op;
      dropped:
        op = (unsigned)(here.op);
        if (op == 0) {                          /* literal */
            Tracevv((stderr, here.val >= 0x20 && here.val < 0x7f ?
                    "inflate:         literal '%c'\n" :
                    "inflate:         literal 0x%02x\n", here.val));
            PUP(out) = (unsigned char)(here.val);
        }
        else if (op & 16) {                     /* length base */
            len = (unsigned)(here.val);
            mark = in;
            mbits = bits + (unsigned)(here.bits);
            op &= 15;                           /* number of extra bits */
            if (op) {
                if (bits < op) {
                    hold += (unsigned long)(PUP(in)) << bits;
                    bits += 8;
                }
                len += (unsigned)hold & ((1U << op) - 1);
                hold >>= op;
                bits -= op;
            }
            Tracevv((stderr, "inflate:         length %u\n", len));
            if (bits < 15) {
                hold += (unsigned long)(PUP(in)) << bits;
                bits += 8;
                hold += (unsigned long)(PUP(in)) << bits;
                bits += 8;
            }
            here = dcode[hold & dmask];
          dodist:
            op = (unsigned)(here.bits);
            hold >>= op;
            bits -= op;
            op = (unsigned)(here.op);
            if (op & 16) {                      /* distance base */
                dist = (unsigned)(here.val);
                op &= 15;                       /* number of extra bits */
                if (bits < op) {
                    hold += (unsigned long)(PUP(in)) << bits;
                    bits += 8;
                    if (bits < op) {
                        hold += (unsigned long)(PUP(in)) << bits;
                        bits += 8;
                    }
                }
                dist += (unsigned)hold & ((1U << op) - 1);
#ifdef INFLATE_STRICT
                if (dist > dmax) {
                    strm->msg = (char *)"invalid distance too far back";
                    state->mode = BAD;
                    break;
                }
#endif
                hold >>= op;
                bits -= op;
                Tracevv((stderr, "inflate:         distance %u\n", dist));
                if (len > (unsigned)(end - out)) {
                  leave:
                    /* no room for the whole match: the caller copies it */
                    state->length = state->was = len;
                    state->back = mbits + ((in - mark) << 3) - bits;
                    state->offset = dist;
                    state->mode = MATCH;
                    break;
                }
                op = (unsigned)(out - beg);     /* max distance in output */
                if (dist > op) {                /* see if copy from window */
                    op = dist - op;             /* distance back in window */
                    if (op > whave) {
                        if (state->sane) {
                            strm->msg =
                                (char *)"invalid distance too far back";
                            state->mode = BAD;
                            break;
                        }
#ifdef INFLATE_ALLOW_INVALID_DISTANCE_TOOFAR_ARRR
                        if (len <= op - whave) {
                            do {
                                PUP(out) = 0;
                            } while (--len);
                            continue;
                        }
                        len -= op - whave;
                        do {
                            PUP(out) = 0;
                        } while (--op > whave);
                        if (op == 0) {
                            from = out - dist;
                            do {
                                PUP(out) = PUP(from);
                            } while (--len);
                            continue;
                        }
#endif
                    }
                    from = window;
                    if (wnext == 0) {           /* very common case */
                        /* inflateBack() writes in its window, from would be too
                           close after out */
                        if (dist > wsize - 4)
                            goto leave;
                        from += wsize - op;
                    }
                    else if (wnext < op) {      /* wrap around window */
                        from += wsize + wnext - op;
                        op -= wnext;
                        if (op < len) {         /* some from end of window */
                            len -= op;
                            out = copy_words(out + OFF, from, op) - OFF;
                            from = window;
                            op = wnext;         /* some from start of window */
                        }
                    }
                    else                        /* contiguous in window */
                        from += wnext - op;
                    if (op < len) {             /* rest from output */
                        len -= op;
                        out = copy_words(out + OFF, from, op) - OFF;
                    }
                    else {
                        out = copy_words(out + OFF, from, len) - OFF;
                        continue;
                    }
                }
                if (dist >= 4)
                    out = copy_words(out + OFF, out + OFF - dist, len) - OFF;
                else if (dist == 1 && len >= 8) {
                    op = out[OFF - 1] * 0x01010101U;    /* same byte again */
                    from = out + len;
                    for (; out < from - 4; out += 4)
                        WORD(out + OFF) = op;
                    out = from;
                    WORD(out + OFF - 4) = op;
                }
                else {
                    from = out - dist;
                    do {
                        PUP(out) = PUP(from);
                    } while (--len);
                }
            }
            else if ((op & 64) == 0) {          /* 2nd level distance code */
                here = dcode[here.val + (hold & ((1U << op) - 1))];
                goto dodist;
            }
            else {
                strm->msg = (char *)"invalid distance code";
                state->mode = BAD;
                break;
            }
        }
        else if ((op & 64) == 0) {              /* 2nd level length code */
            here = lcode[here.val + (hold & ((1U << op) - 1))];
            op = (unsigned)(here.bits);
            hold >>= op;
            bits -= op;
            here.bits += state->lenbits;        /* length of the whole code */
            goto dropped;
        }
        else if (op & 32) {                     /* end-of-block */
            Tracevv((stderr, "inflate:         end of block\n"));
            state->mode = TYPE;
            break;
        }
        else {
            strm->msg = (char *)"invalid literal/length code";
            state->mode = BAD;
            break;
        }
    } while (in < last && out < end);

    /* return unused bytes (on entry, bits < 8, so in won't go too far back) */
    len = bits >> 3;
    in -= len;
    bits -= len << 3;
    hold &= (1U << bits) - 1;

    /* update state and return */
    strm->next_in = in + OFF;
    strm->next_out = out + OFF;
    strm->avail_in = (unsigned)(in < last ? 5 + (last - in) : 5 - (in - last));
    strm->avail_out = (unsigned)(end - out);
    state->hold = hold;
    state->bits = bits;
    return;
}

/*
   inflate_fast() speedups that turned out slower (on a PowerPC G3 750CXe):
   - Using bit fields for code structure
   - Different op definition to avoid & for extra bits (do & for table bits)
   - Three separate decoding do-loops for direct, window, and wnext == 0
   - Special case for distance > 1 copies to do overlapped load and store copy
   - Explicit branch predictions (based on measured branch probabilities)
   - Deferring match copy and interspersed it with decoding subsequent codes
   - Swapping literal/length else
   - Swapping window/direct else
   - Larger unrolled copy loops (three is about right)
   - Moving len -= 3 statement into middle of loop
 */

#else /* ASMINF */

/* The offsets written in inffast_mips.S */
#define OFFSET(name, type, field, offset) \
    typedef char name[offsetof(type, field) == offset ? 1 : -1]
OFFSET(next_in, z_stream, next_in, 0);
OFFSET(avail_in, z_stream, avail_in, 4);
OFFSET(next_out, z_stream, next_out, 12);
OFFSET(avail_out, z_stream, avail_out, 16);
OFFSET(state, z_stream, state, 28);
OFFSET(wsize, struct inflate_state, wsize, 40);
OFFSET(whave, struct inflate_state, whave, 44);
OFFSET(wnext, struct inflate_state, wnext, 48);
OFFSET(window, struct inflate_state, window, 52);
OFFSET(hold, struct inflate_state, hold, 56);
OFFSET(bits, struct inflate_state, bits, 60);
OFFSET(length, struct inflate_state, length, 64);
OFFSET(offset, struct inflate_state, offset, 68);
OFFSET(lencode, struct inflate_state, lencode, 76);
OFFSET(distcode, struct inflate_state, distcode, 80);
OFFSET(lenbits, struct inflate_state, lenbits, 84);
OFFSET(distbits, struct inflate_state, distbits, 88);
OFFSET(back, struct inflate_state, back, 7108);
OFFSET(was, struct inflate_state, was, 7112);

int ZLIB_INTERNAL inflate_fast_mips OF((z_streamp strm, unsigned start,
                                        unsigned length));

void ZLIB_INTERNAL inflate_fast(strm, start)
z_streamp strm;
unsigned start;         /* inflate()'s starting value for strm->avail_out */
{
    struct inflate_state FAR *state = (struct inflate_state FAR *)strm->state;

    switch (inflate_fast_mips(strm, start,
                              state->mode == MATCH ? state->length : 0)) {
    case 0:
        state->mode = LEN;
        break;
    case 1:
        state->mode = TYPE;
        break;
    case 2:
        state->mode = MATCH;
        break;
    case 3:
        strm->msg = (char *)"invalid literal/length code";
        state->mode = BAD;
        break;
    case 4:
        strm->msg = (char *)"invalid distance code";
        state->mode = BAD;
        break;
    case 5:
        strm->msg = (char *)"invalid distance too far back";
        state->mode = BAD;
        break;
    case 6:
        state->mode = LIT;
    }
}

#endif /* !ASMINF */
