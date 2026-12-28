/* L'écran : 32×30 motifs de 8×8 points de 4 bits, puis 64 objets, dont les points 0 laissent voir le fond. */
#include "machine.h"

static void line(u8* to, u32 left, u32 right, u32 colour, bool mirror, bool opaque) {
	int i;
	for(i = 0; i < 8; i++) {
		u32 k = mirror ? i : 7 - i, v = (k & 4 ? left >> 4 * (k & 3) : right >> 4 * (k & 3)) & 15;
		if(v)
			to[i] = colour | v;
		else if(opaque)
			to[i] = 0;
	}
}

void screen_draw(machine& m) {
	int i, x, y;
	for(y = 0; y < 240; y++) {
		const u8* map = m.ram + 2 * 32 * (y >> 3);
		for(x = 0; x < 32; x++) {
			const u8* tile = m.cartridge + ((map[2 * x] & 0x7F) << 5) + 4 * (y & 7);
			u32 kind = map[2 * x + 1];
			u32 v = tile[0] | tile[1] << 8 | tile[2] << 16 | (u32)tile[3] << 24;
			if(!v) {
				u8* to = m.screen[y] + 8 * x;
				for(i = 0; i < 8; i++)
					to[i] = 0;
			} else
				line(m.screen[y] + 8 * x, v >> 16, v & 0xFFFF, kind & 0xF0, kind & 1, true);
		}
	}
	for(i = 0; i < 64; i++) {
		const u8* object = m.ram + 0x800 + 4 * i;
		u32 colour = port_read(m, i & 15) & 0xF0;
		int top = object[1];
		if(object[3] & 2)
			continue;
		for(y = 0; y < 8; y++) {
			const u8* tile = m.cartridge + ((object[2] & 0x7F) << 5) + 4 * y;
			if(top + y >= 240 || object[0] > 248)
				continue;
			line(m.screen[top + y] + object[0], tile[3] << 8 | tile[2], tile[1] << 8 | tile[0], colour, object[3] & 1, false);
		}
	}
}
