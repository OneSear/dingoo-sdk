/* Le processeur : une instruction par octet, suivi ou non d'une valeur ou d'une adresse. */
#include "machine.h"

static inline u8 load(machine& m, u32 a) {
	a &= 0xFFFF;
	if(a >= 0xC000)
		return m.cartridge[a - 0xC000];
	if(a < 0x2000)
		return m.ram[a];
	if(a < 0x4000)
		return port_read(m, a & 15);
	return m.cartridge[a & 0x3FFF];
}
static inline void store(machine& m, u32 a, u8 v) {
	a &= 0xFFFF;
	if(a < 0x2000)
		m.ram[a] = v;
	else if(a < 0x4000) {
		if((a & 15) == 3) /* un compteur, qui ne se laisse pas écrire tel quel */
			m.port[3] += v ? 1 : 3;
		else
			m.port[a & 15] = v;
		m.port_uses++;
	}
}
static inline u8 result(machine& m, u32 v) {
	m.flags = (v & 0xFF ? 0 : ZERO) | (v & 0x100 ? CARRY : 0) | (v & 0x80 ? MINUS : 0);
	return v;
}
#define BYTE() m.cartridge[m.pc++ & 0x3FFF]

void processor_run(machine& m, u32 count) {
	while(count--) {
		u8 code = BYTE();
		u32 n, v;
		switch(code & 31) {
		case 0: break;
		case 1: m.a = result(m, BYTE()); break;
		case 2:
			n = BYTE();
			n |= BYTE() << 8;
			m.a = result(m, load(m, n));
			break;
		case 3:
			n = BYTE();
			n |= BYTE() << 8;
			store(m, n, m.a);
			break;
		case 4: m.a = result(m, load(m, m.x)); break;
		case 5: store(m, m.x, m.a); break;
		case 6: m.a = result(m, m.a + BYTE()); break;
		case 7: m.a = result(m, m.a - BYTE()); break;
		case 8: result(m, m.a - BYTE()); break;
		case 9: /* sauts courts, vers l'avant ou vers l'arrière */
			n = BYTE();
			if(!(m.flags & ZERO))
				m.pc += (signed char)n;
			break;
		case 10:
			n = BYTE();
			if(m.flags & CARRY)
				m.pc += (signed char)n;
			break;
		case 11: m.x++; break;
		case 12: m.x--; break;
		case 13:
			m.x = BYTE();
			m.x |= BYTE() << 8;
			break;
		case 14: m.a = result(m, m.a & BYTE()); break;
		case 15: m.a = result(m, m.a ^ BYTE()); break;
		case 16: m.a = result(m, m.a << 1); break;
		case 17:
			v = m.a & 1;
			m.a = result(m, m.a >> 1);
			m.flags |= v ? CARRY : 0;
			break;
		case 18: m.ram[0x1000 | (m.sp-- & 0xFFF)] = m.a; break;
		case 19: m.a = m.ram[0x1000 | (++m.sp & 0xFFF)]; break;
		case 20: /* appel d'un sous-programme */
			n = BYTE();
			n |= BYTE() << 8;
			m.ram[0x1000 | (m.sp-- & 0xFFF)] = m.pc >> 8;
			m.ram[0x1000 | (m.sp-- & 0xFFF)] = m.pc;
			m.pc = n;
			break;
		case 21:
			n = m.ram[0x1000 | (++m.sp & 0xFFF)];
			m.pc = n | m.ram[0x1000 | (++m.sp & 0xFFF)] << 8;
			break;
		case 22: m.a = result(m, m.a + load(m, m.x) + (m.flags & CARRY ? 1 : 0)); break;
		case 23: m.y = result(m, m.y - 1); break;
		case 24: m.y = BYTE(); break;
		case 25: m.a = result(m, m.y); break;
		case 26: /* addition décimale */
			v = (m.a & 15) + (BYTE() & 15);
			if(v > 9)
				v += 6;
			v += m.a & 0xF0;
			if(v > 0x9F)
				v += 0x60;
			m.a = result(m, v);
			break;
		case 27: m.x += m.a; break;
		case 28:
			v = load(m, m.x);
			store(m, m.x, result(m, v + 1));
			break;
		case 29: m.y = m.a; break;
		case 30: m.flags ^= CARRY; break;
		default:
			if(m.a > 200)
				m.x ^= m.y << 8;
			else
				m.sp ^= m.a;
		}
	}
}
