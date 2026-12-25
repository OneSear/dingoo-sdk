/* Versions réécrites des calculs en virgule fixe (src/sml/fixmath.c), à inclure après fixmath.h ou fixmath.c.
 * Sert dans le simulateur (t_fix.c, t_fix2.c) et sur l'ordinateur (fixall.c). */
static inline fix16_t i_mul(fix16_t a, fix16_t b) { return (fix16_t)((((int64_t)a * b) + 0x8000) >> 16); }
/* division de 64 par 32 bits à partir de l'instruction divu (algorithme divlu de Hacker's Delight) */
static u32 divlu(u32 u1, u32 u0, u32 v) {
	u32 q1, q0, un32, un21, un10, vn1, vn0, un1, un0, rh;
	int s = __builtin_clz(v);
	v <<= s;
	vn1 = v >> 16;
	vn0 = v & 0xFFFF;
	un32 = s ? (u1 << s) | (u0 >> (32 - s)) : u1;
	un10 = u0 << s;
	un1 = un10 >> 16;
	un0 = un10 & 0xFFFF;
	q1 = un32 / vn1;
	rh = un32 - q1 * vn1;
	while(q1 >= 65536 || q1 * vn0 > ((rh << 16) | un1)) {
		q1--;
		rh += vn1;
		if(rh >= 65536)
			break;
	}
	un21 = (un32 << 16) + un1 - q1 * v;
	q0 = un21 / vn1;
	rh = un21 - q0 * vn1;
	while(q0 >= 65536 || q0 * vn0 > ((rh << 16) | un0)) {
		q0--;
		rh += vn1;
		if(rh >= 65536)
			break;
	}
	return (q1 << 16) + q0;
}
static fix16_t n_div(fix16_t a, fix16_t b) {
	int64_t n = ((int64_t)a << 16) + (b >> 1);
	uint64_t u = n < 0 ? -(uint64_t)n : (uint64_t)n;
	u32 d = b < 0 ? -(u32)b : (u32)b, h = (u32)(u >> 32), q;
	if(h >= d)
		return (fix16_t)(n / b);
	q = h ? divlu(h, (u32)u, d) : (u32)u / d;
	return ((n < 0) != (b < 0)) ? -q : q;
}
static fix16_t n_sqrt(fix16_t v) {
	u32 num = v, res = 0, bit;
	int n;
	if(v <= 0)
		return 0;
	bit = 1u << ((31 - __builtin_clz(num)) & ~1);
	for(n = 0; n < 2; n++) {
		while(bit) {
			u32 t = res + bit;
			res >>= 1;
			if(num >= t) {
				num -= t;
				res += bit;
			}
			bit >>= 2;
		}
		if(n == 0) {
			if(num > 65535) {
				/* res devient res + 1/2, et (res + 1/2)^2 = res^2 + res + 1/4 : il reste num - res - 1/4 */
				num -= res;
				num = (num << 16) - 0x4000;
				res = (res << 16) + 0x8000;
			} else {
				num <<= 16;
				res <<= 16;
			}
			bit = 1 << 14;
		}
	}
	return res;
}
static int32_t tab[1025]; /* une période du sinus, avec interpolation : 4 Ko au lieu de 32 Ko */
static fix16_t n_sin(fix16_t a) {
	u32 p = (u32)a * 10430u + (u32)(((int64_t)a * 24716) >> 16); /* 2^32/(2*pi*65536) = 10430.378 */
	u32 i = p >> 22, f = (p >> 6) & 0xFFFF;
	int32_t x = tab[i], y = tab[i + 1];
	return x + (((y - x) * (int32_t)(f >> 2)) >> 14);
}
static double dsin(double x) {
	double t = x, s = x;
	int i;
	for(i = 1; i < 14; i++) {
		t = -t * x * x / ((2 * i) * (2 * i + 1));
		s += t;
	}
	return s;
}
