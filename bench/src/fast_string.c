/* Versions réécrites de memcpy, memmove, memset, memcmp et strlen (src/libc/string.c et uclibc_memcmp.c).
 * Avec USE_PREF30, les gros blocs utilisent l'instruction pref 30, à valider sur console. */
#include <stdint.h>
#include <stddef.h>
typedef uint32_t __attribute__((may_alias)) w32;
typedef struct {
	uint32_t v;
} __attribute__((packed, may_alias)) u32u; /* mot non aligné : lwl et lwr sur MIPS */
#ifdef USE_PREF30
#define PREP(p) asm volatile("pref 30, 0(%0)" : : "r"(p) : "memory")
#endif

static inline __attribute__((always_inline)) void copy_fwd(uint8_t* d, const uint8_t* s, size_t n, int prep) {
	if(n >= 12) {
		while((uintptr_t)d & 3) {
			*d++ = *s++;
			n--;
		}
		if(((uintptr_t)s & 3) == 0) {
			w32* dw = (w32*)d;
			const w32* sw = (const w32*)s;
#ifdef USE_PREF30
			if(prep && n >= 64) {
				while((uintptr_t)dw & 31) {
					*dw++ = *sw++;
					n -= 4;
				}
				for(; n >= 32; n -= 32, dw += 8, sw += 8) {
					uint32_t a, b, c, e, f, g, h, i;
					PREP(dw);
					a = sw[0];
					b = sw[1];
					c = sw[2];
					e = sw[3];
					f = sw[4];
					g = sw[5];
					h = sw[6];
					i = sw[7];
					dw[0] = a;
					dw[1] = b;
					dw[2] = c;
					dw[3] = e;
					dw[4] = f;
					dw[5] = g;
					dw[6] = h;
					dw[7] = i;
				}
			}
#endif
			for(; n >= 32; n -= 32, dw += 8, sw += 8) {
				uint32_t a = sw[0], b = sw[1], c = sw[2], e = sw[3], f = sw[4], g = sw[5], h = sw[6], i = sw[7];
				dw[0] = a;
				dw[1] = b;
				dw[2] = c;
				dw[3] = e;
				dw[4] = f;
				dw[5] = g;
				dw[6] = h;
				dw[7] = i;
			}
			for(; n >= 4; n -= 4)
				*dw++ = *sw++;
			d = (uint8_t*)dw;
			s = (const uint8_t*)sw;
		} else {
			w32* dw = (w32*)d;
			const u32u* sw = (const u32u*)s;
			for(; n >= 16; n -= 16, dw += 4, sw += 4) {
				uint32_t a = sw[0].v, b = sw[1].v, c = sw[2].v, e = sw[3].v;
				dw[0] = a;
				dw[1] = b;
				dw[2] = c;
				dw[3] = e;
			}
			for(; n >= 4; n -= 4)
				*dw++ = (sw++)->v;
			d = (uint8_t*)dw;
			s = (const uint8_t*)sw;
		}
	}
	while(n--)
		*d++ = *s++;
}

void* n_memcpy(void* dst, const void* src, size_t n) {
	if((dst == NULL) || (src == NULL))
		return NULL;
	copy_fwd(dst, src, n, 1);
	return dst;
}

void* n_memmove(void* dst, const void* src, size_t n) {
	uintptr_t gap = (uintptr_t)dst - (uintptr_t)src;
	if(gap >= n) { /* destination avant la source, ou zones disjointes : copie vers l'avant */
		copy_fwd(dst, src, n, ((uintptr_t)src - (uintptr_t)dst) >= 32 && gap >= 32);
		return dst;
	}
	{
		uint8_t* d = (uint8_t*)dst + n;
		const uint8_t* s = (const uint8_t*)src + n;
		if(n >= 12) {
			while((uintptr_t)d & 3) {
				*--d = *--s;
				n--;
			}
			if(((uintptr_t)s & 3) == 0) {
				w32* dw = (w32*)d;
				const w32* sw = (const w32*)s;
				for(; n >= 16; n -= 16) {
					uint32_t a, b, c, e;
					dw -= 4;
					sw -= 4;
					a = sw[3];
					b = sw[2];
					c = sw[1];
					e = sw[0];
					dw[3] = a;
					dw[2] = b;
					dw[1] = c;
					dw[0] = e;
				}
				for(; n >= 4; n -= 4)
					*--dw = *--sw;
				d = (uint8_t*)dw;
				s = (const uint8_t*)sw;
			} else {
				w32* dw = (w32*)d;
				const u32u* sw = (const u32u*)s;
				for(; n >= 4; n -= 4) {
					uint32_t a = (--sw)->v;
					*--dw = a;
				}
				d = (uint8_t*)dw;
				s = (const uint8_t*)sw;
			}
		}
		while(n--)
			*--d = *--s;
	}
	return dst;
}

void* n_memset(void* dst, int v, size_t n) {
	uint8_t* d = dst;
	if(dst == NULL)
		return NULL;
	if(n >= 12) {
		uint32_t w = (uint8_t)v;
		w32* dw;
		w |= w << 8;
		w |= w << 16;
		while((uintptr_t)d & 3) {
			*d++ = (uint8_t)v;
			n--;
		}
		dw = (w32*)d;
#ifdef USE_PREF30
		if(n >= 64) {
			while((uintptr_t)dw & 31) {
				*dw++ = w;
				n -= 4;
			}
			for(; n >= 32; n -= 32, dw += 8) {
				PREP(dw);
				dw[0] = w;
				dw[1] = w;
				dw[2] = w;
				dw[3] = w;
				dw[4] = w;
				dw[5] = w;
				dw[6] = w;
				dw[7] = w;
			}
		}
#endif
		for(; n >= 32; n -= 32, dw += 8) {
			dw[0] = w;
			dw[1] = w;
			dw[2] = w;
			dw[3] = w;
			dw[4] = w;
			dw[5] = w;
			dw[6] = w;
			dw[7] = w;
		}
		for(; n >= 4; n -= 4)
			*dw++ = w;
		d = (uint8_t*)dw;
	}
	while(n--)
		*d++ = (uint8_t)v;
	return dst;
}

int n_memcmp(const void* a, const void* b, size_t n) {
	const uint8_t* p = a;
	const uint8_t* q = b;
	if((((uintptr_t)p | (uintptr_t)q) & 3) == 0)
		while(n >= 4 && *(const w32*)p == *(const w32*)q) {
			p += 4;
			q += 4;
			n -= 4;
		}
	while(n--) {
		int r = (int)*p++ - (int)*q++;
		if(r)
			return r;
	}
	return 0;
}

size_t n_strlen(const char* s) {
	const char* p = s;
	while((uintptr_t)p & 3) {
		if(!*p)
			return p - s;
		p++;
	}
	for(;; p += 4) {
		uint32_t w = *(const w32*)p;
		if((w - 0x01010101u) & ~w & 0x80808080u)
			break;
	}
	while(*p)
		p++;
	return p - s;
}
