// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Runs the radio's real firmware image on a computer: a CK803 processor with its cache, and as much of the HR_C7000 and the
// board as the scanner uses. What isn't there: the DMR and NXDN voice decoder (it is Baofeng's code, not in this project),
// GPS and USB. See README.md; run.py does all of it.
//
//   emu image.dis image.bin data.bin seconds [option ...] [Hz:samples.s16 ...]
//
// data.bin is the 16 MB data flash. A sample file is what the RF chip gives on its frequency: signed 16 bit, 8000 a second.
// trace=N      1 task, 2 tuning, 4 speaker, 8 unknown registers, 16 flash erases, 32 register writes, 64 RF chip reads
// key=T:NAME[:MS]  shot=T:FILE.ppm  a key pressed, the display kept, at T seconds
// monkey=SEED:FROM:PAUSE[:TO]       random keys
// cut=T  cutw=N,COUNT,SEED          the battery pulled out: at T, or inside about every Nth flash write
// rssi= bat= erase= miss= cache= gain= phase=   levels, battery (x 10 mV), an erase's us, the cache, the samples' level and start
// fade=FROM:TO the first file's signal strength is gone
// watch=NAME[+OFFSET],BYTES         a variable of the firmware (or a hex address), printed whenever it changes; up to 16 of them
// rnd=SEED     memory starts with random values   poke=T,ADDR,VALUE[,BYTES]   probe=1 the P25 follower's counters   guard=OFFSET
// SAVE=file in the environment keeps the data flash as it is at the end
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
typedef uint32_t u32;
typedef int32_t s32;
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint64_t u64;
enum {
	ILL,
	ABS,
	ADDC,
	ADD,
	ADDI,
	AND,
	ANDI,
	ANDN,
	ANDNI,
	ASR,
	ASRI,
	BCLRI,
	BEZ,
	BF,
	BHSZ,
	BHZ,
	BLSZ,
	BLZ,
	BMASKI,
	BNEZ,
	BR,
	BSETI,
	BSR,
	BT,
	BTSTI,
	CMPHS,
	CMPHSI,
	CMPLT,
	CMPLTI,
	CMPNE,
	CMPNEI,
	DECF,
	DIVS,
	DIVU,
	FF1,
	INCF,
	INCT,
	INS,
	IXW,
	JSR,
	LDB,
	LDBS,
	LDH,
	LDHS,
	LDW,
	LDM,
	LDRB,
	LDRH,
	LDRW,
	LRW,
	LSL,
	LSLI,
	LSR,
	LSRI,
	MFCR,
	MOV,
	MOVI,
	MOVIH,
	MTCR,
	MULSH,
	MULT,
	MVC,
	MVCV,
	NOR,
	OR,
	ORI,
	POP,
	PSRCLR,
	PSRSET,
	PUSH,
	REVB,
	ROTL,
	ROTLI,
	RTE,
	RTS,
	SEXT,
	SEXTB,
	SEXTH,
	STB,
	STH,
	STW,
	STM,
	STRB,
	STRH,
	STRW,
	SUBC,
	SUB,
	SUBI,
	SYNC,
	XOR,
	XORI,
	ZEXT,
	ZEXTB,
	ZEXTH,
	BKPT,
	JMP
};
static const char *nm[] = {
        "?",     "abs",   "addc",   "addu",  "addi",   "and",   "andi",   "andn",   "andni",  "asr",   "asri",  "bclri",
        "bez",   "bf",    "bhsz",   "bhz",   "blsz",   "blz",   "bmaski", "bnez",   "br",     "bseti", "bsr",   "bt",
        "btsti", "cmphs", "cmphsi", "cmplt", "cmplti", "cmpne", "cmpnei", "decf",   "divs",   "divu",  "ff1",   "incf",
        "inct",  "ins",   "ixw",    "jsr",   "ld.b",   "ld.bs", "ld.h",   "ld.hs",  "ld.w",   "ldm",   "ldr.b", "ldr.h",
        "ldr.w", "lrw",   "lsl",    "lsli",  "lsr",    "lsri",  "mfcr",   "mov",    "movi",   "movih", "mtcr",  "mulsh",
        "mult",  "mvc",   "mvcv",   "nor",   "or",     "ori",   "pop",    "psrclr", "psrset", "push",  "revb",  "rotl",
        "rotli", "rte",   "rts",    "sext",  "sextb",  "sexth", "st.b",   "st.h",   "st.w",   "stm",   "str.b", "str.h",
        "str.w", "subc",  "subu",   "subi",  "sync",   "xor",   "xori",   "zext",   "zextb",  "zexth", "bkpt",  "jmp"};
typedef struct {
	u8 op, z, x, y, len, n;
	u32 imm;
} ins_t;
#define FB 0x03000000u
static ins_t *itf, *itr; // by halfword: flash, ram
static u8 ram[0x60000], fl[0x100000], buf[0x2000], ahb[0x8000], *nand;
static u32 R[16], PC, PSR, EPSR, EPC, VBR;
static int C;
static u64 cyc, nextev;
static int irqd = 1;
static u32 sys[0x1000];
static u32 mm[0x40000]; // misc storage
static u32 pmask[2] = {~0u, ~0u};
static double fades[64][2];
static int nfades;
static int faded(void);
static int opt_trace, opt_miss = 110, opt_csize = 8192;
static int opt_battery = 700, opt_rssi = 200;
static double now(void)
{
	return cyc / 168e6;
}
// ── The firmware's own names, for what is printed ──
static struct {
	u32 a;
	char n[60];
} *sy;
static int nsy;
static const char *sym(u32 a)
{
	int l = 0, h = nsy - 1;
	while (l < h) {
		int m = (l + h + 1) / 2;
		if (sy[m].a <= a)
			l = m;
		else
			h = m - 1;
	}
	return nsy ? sy[l].n : "?";
}
static u32 symaddr(const char *n)
{
	for (int i = 0; i < nsy; i++)
		if (!strcmp(sy[i].n, n))
			return sy[i].a;
	return 0;
}
// ── The cache: four ways, 16-byte lines. A miss reads the program flash and costs miss= cycles ──
static u32 ctag[4][4096];
static u8 clru[4096];
static u32 lastline;
static u64 miss, acc;
static u32 csets;
static inline void cache(u32 a)
{
	u32 l = a >> 4;
	if (l == lastline)
		return;
	lastline = l;
	acc++;
	u32 s = l & (csets - 1);
	for (int w = 0; w < 4; w++)
		if (ctag[w][s] == l) {
			return;
		}
	miss++;
	cyc += opt_miss;
	u8 w = clru[s]++ & 3;
	ctag[w][s] = l;
}
// ── The time each task takes ──
static u64 tcyc[16];
static u32 tcb[16];
static int ntcb;
static u32 a_cur;
static u64 tlast;
// ── The six timers ──
static struct {
	u32 load, ctrl;
	u64 start;
	int ist;
	u64 exp;
} T[7];
static void t_arm(int n)
{
	if (!(T[n].ctrl & 1)) {
		T[n].exp = ~0ull;
		return;
	}
	T[n].start = cyc;
	T[n].exp = cyc + 2ull * ((T[n].ctrl & 2) ? T[n].load + 1ull : T[n].load ? T[n].load : 1);
}
static u32 t_val(int n)
{
	if (!(T[n].ctrl & 1))
		return T[n].load;
	u64 e = (cyc - T[n].start) / 2;
	if (T[n].ctrl & 2) {
		u64 p = T[n].load + 1ull;
		return T[n].load - (u32)(e % p);
	}
	return T[n].load - (u32)e;
}
// ── The 16 MB data flash. Its writes and erases take their time, and a power cut in one leaves it half done ──
static struct {
	int sel;
	u32 n;
	u8 cmd;
	u32 ad;
	u8 out;
	u64 busy, done;
	u8 wel;
	u8 pg[256];
	u32 pn;
} F;
static u64 nrd, ner, npg;
static u64 f_erus = 45000;
static int f_what;
static int cutn, cutleft = 40;
static u64 cutat;
static u32 crs = 777;
static void cutdraw(u32 us)
{
	if (cutn && cutleft && !cutat && cyc > 168000000ull * 5) {
		crs = crs * 1103515245u + 12345u;
		if ((crs >> 9) % cutn == 0) {
			cutat = cyc + (u64)us * 168 * ((crs >> 17) % 100) / 100 + 1;
			cutleft--;
			nextev = 0;
		}
	}
}
static u32 f_a;
static u8 f_old[4096];
static u64 f_t0;
static u8 spi(u8 b)
{
	u8 r = 0xFF;
	u32 n = F.n++;
	if (n == 0) {
		F.cmd = b;
		F.ad = 0;
		F.pn = 0;
		return r;
	}
	switch (F.cmd) {
	case 0x9F: {
		static const u8 id[3] = {0xEF, 0x40, 0x18};
		r = n <= 3 ? id[n - 1] : 0;
		break;
	}
	case 0x05:
		r = (cyc < F.done ? 1 : 0) | (F.wel ? 2 : 0);
		break;
	case 0x35:
	case 0x15:
		r = 0;
		break;
	case 0x4B:
		r = n >= 5 ? (u8)(n * 37 + 1) : 0xFF;
		break;
	case 0x48:
		r = 0xFF;
		break;
	case 0x03:
		if (n <= 3)
			F.ad = F.ad << 8 | b;
		else {
			r = nand[(F.ad + n - 4) & 0xFFFFFF];
			nrd++;
		}
		break;
	case 0x02:
		if (n <= 3)
			F.ad = F.ad << 8 | b;
		else
			F.pg[F.pn++ & 255] = b;
		break;
	case 0x20:
		if (n <= 3)
			F.ad = F.ad << 8 | b;
		break;
	}
	return r;
}
static void spi_sel(int on)
{
	if (on == F.sel)
		return;
	F.sel = on;
	if (on) {
		F.n = 0;
		return;
	}
	if (F.cmd == 0x06 && F.n)
		F.wel = 1;
	else if (F.cmd == 0x02 && F.wel && F.pn) {
		f_what = 1;
		f_a = F.ad & 0xFFFF00;
		memcpy(f_old, nand + f_a, 256);
		f_t0 = cyc;
		for (u32 i = 0; i < F.pn && i < 256; i++) {
			u32 a = (F.ad & ~255u) | ((F.ad + i) & 255);
			nand[a & 0xFFFFFF] &= F.pg[i];
		}
		F.done = cyc + 168 * 700ull;
		cutdraw(700);
		F.wel = 0;
		npg++;
	} else if (F.cmd == 0x20 && F.wel) {
		f_what = 2;
		f_a = F.ad & 0xFFF000;
		memcpy(f_old, nand + f_a, 4096);
		f_t0 = cyc;
		memset(nand + (F.ad & 0xFFF000), 0xFF, 4096);
		F.done = cyc + 168 * f_erus;
		cutdraw(f_erus);
		F.wel = 0;
		ner++;
		if (opt_trace & 16)
			printf("%.4f erase %06x\n", now(), F.ad);
	}
	F.n = 0;
	F.cmd = 0;
}
// ── The pins, and behind them the RF chip on its three wires: what is tuned decides which file is heard ──
static u32 gd[3][32];
static u16 fd[128];
static struct {
	int cs, clk;
	u32 sh;
	int n;
	int rd;
	u16 out;
} B = {1, 0, 0, 0, 0, 0};
static u32 tuned;
static u64 tuned_at;
static int amp = -1;
typedef int16_t s16;
static struct {
	u32 hz;
	s16 *s;
	long n;
} S[16];
static int nS;
static double opt_gain = 1, opt_phase = 0;
static s16 smp0(u64 k);
static s16 smp(u64 k)
{
	double v = smp0(k) * opt_gain;
	return v > 32767 ? 32767 : v < -32768 ? -32768 : (s16)v;
}
static s16 smp0(u64 k)
{
	for (int i = 0; i < nS; i++)
		if (S[i].hz == tuned && cyc - tuned_at > 168 * 3000ull) {
			return S[i].s[k % (u64)S[i].n];
		}
	static u32 r = 1;
	s32 g = 0;
	for (int i = 0; i < 4; i++) {
		r = r * 1103515245u + 12345u;
		g += (s32)((r >> 16) & 0x3fff) - 8192;
	}
	return (s16)g;
}
static void fd_wr(int r, u16 v)
{
	if (opt_trace & 32)
		printf("%.4f fd %02x %04x\n", now(), r, v);
	fd[r] = v;
	if (r == 0x30 || r == 0x38 || r == 0x39) {
		u32 hz = ((u32)fd[0x39] << 16 | fd[0x38]) * 10u;
		if (r == 0x30 && (v & 0x8000) && hz != tuned) {
			tuned = hz;
			tuned_at = cyc;
			if (opt_trace & 2)
				printf("%.4f tune %u\n", now(), hz);
		}
	}
}
static int faded(void)
{
	double t = now();
	for (int i = 0; i < nfades; i++)
		if (t >= fades[i][0] && t < fades[i][1])
			return 1;
	return 0;
}
static u16 fd_rd(int r)
{
	if (opt_trace & 64)
		printf("%.4f fdrd %02x\n", now(), r);
	if (r == 0x67 || r == 0x65) {
		int h = 0;
		for (int i = 0; i < nS; i++)
			h |= S[i].hz == tuned && !(i == 0 && faded());
		return r == 0x67 ? (h ? opt_rssi : 60) : (h ? 10 : 90);
	}
	if (r == 0x0C)
		return 0x0200;
	return fd[r];
}
static void pins(void)
{
	u32 a = gd[0][0];
	int cs = a >> 0x18 & 1, ck = a >> 7 & 1, d = a >> 8 & 1;
	if (cs) {
		if (!B.cs && B.n == 24 && !B.rd)
			fd_wr(B.sh >> 16 & 0x7f, (u16)B.sh);
		B.cs = 1;
		B.clk = ck;
		B.n = 0;
		B.sh = 0;
		B.rd = 0;
	} else {
		B.cs = 0;
		if (ck && !B.clk) {
			if (!B.rd) {
				B.sh = B.sh << 1 | d;
				if (++B.n == 8 && (B.sh & 0x80)) {
					B.rd = 1;
					B.out = fd_rd(B.sh & 0x7f);
					B.n = 0;
				}
			} else
				B.n++;
		}
		B.clk = ck;
	}
	int am = gd[1][0] >> (0x35 - 32) & 1;
	if (am != amp) {
		amp = am;
		if (opt_trace & 4)
			printf("%.4f amp %d\n", now(), am);
	}
	spi_sel(!(a >> 0x12 & 1));
}
static int nE;
extern int MK;
static u32 keycols(void);
static u32 pin_in(int b)
{
	if (b == 0) {
		u32 v = 0xFFFFFFFFu & ~(1u << 0x10);
		int bit = B.rd && B.n >= 1 && B.n <= 16 ? B.out >> (16 - B.n) & 1 : 1;
		if (!bit)
			v &= ~(1u << 8);
		u32 dd = gd[0][1];
		return (v & ~dd) | (gd[0][0] & dd);
	}
	u32 in = 0xFFFFFFFFu;
	if (b == 1 && (nE || MK >= 0))
		in &= ~(keycols() << 17);
	return (in & ~gd[b][1]) | (gd[b][0] & gd[b][1]);
}
// ── The display: ST7789, 240 x 320, RGB565 ──
static u16 lcd[320][240];
static u8 lc, la[8];
static int ln;
static u16 lx0, lx1 = 239, ly0, ly1 = 319, lx, ly;
static u8 lhi;
static int lodd;
static void lcd_cmd(u8 c)
{
	lc = c;
	ln = 0;
	if (c == 0x2C) {
		lx = lx0;
		ly = ly0;
		lodd = 0;
	}
}
static void lcd_dat(u8 d)
{
	if (lc == 0x2C) {
		if (!lodd) {
			lhi = d;
			lodd = 1;
			return;
		}
		lodd = 0;
		if (lx < 240 && ly < 320)
			lcd[ly][lx] = lhi << 8 | d;
		if (++lx > lx1) {
			lx = lx0;
			if (++ly > ly1)
				ly = ly0;
		}
		return;
	}
	if (ln < 8)
		la[ln++] = d;
	if (ln == 4) {
		u16 a = la[0] << 8 | la[1], b = la[2] << 8 | la[3];
		if (lc == 0x2A)
			lx0 = a, lx1 = b;
		if (lc == 0x2B)
			ly0 = a, ly1 = b;
	}
}
static void shot(const char *fn)
{
	FILE *f = fopen(fn, "wb");
	fprintf(f, "P6 240 320 255\n");
	for (int y = 0; y < 320; y++)
		for (int x = 0; x < 240; x++) {
			u16 v = lcd[y][x];
			fputc((v >> 11) * 255 / 31, f);
			fputc((v >> 5 & 63) * 255 / 63, f);
			fputc((v & 31) * 255 / 31, f);
		}
	fclose(f);
}
// Keys and shots: key=time:name[:ms]  shot=time:file
static struct {
	double t;
	int k;
	double ms;
	char fn[100];
} E[400];
static const char *kn = "green,3,2,1,left,6,5,4,right,9,8,7,red,hash,0,star,up,down";
static int keyno(const char *s)
{
	char b[200];
	strcpy(b, kn);
	int i = 0;
	for (char *p = strtok(b, ","); p; p = strtok(0, ","), i++)
		if (!strcmp(p, s))
			return i;
	if (!strcmp(s, "sk1"))
		return 102;
	if (!strcmp(s, "sk2"))
		return 103;
	printf("no key %s\n", s);
	exit(1);
}
static void evopt(const char *s, int shotq)
{
	char b[200];
	strcpy(b, s);
	char *p = strchr(b, ':');
	*p++ = 0;
	E[nE].t = atof(b);
	char *q = strchr(p, ':');
	E[nE].ms = 120;
	if (q && !shotq) {
		*q = 0;
		E[nE].ms = atof(q + 1);
	}
	if (shotq) {
		E[nE].k = -1;
		strcpy(E[nE].fn, p);
	} else
		E[nE].k = keyno(p);
	nE++;
}
extern int MK;
static u32 keycols(void)
{
	u32 low = 0;
	double t = now();
	if (MK >= 0) {
		if (MK >= 100)
			low |= 1u << (MK - 100);
		else if (!(gd[2][0] >> (7 + MK / 4) & 1))
			low |= 1u << (MK % 4);
	}
	for (int i = 0; i < nE; i++)
		if (E[i].k >= 0 && t >= E[i].t && t < E[i].t + E[i].ms / 1000) {
			int k = E[i].k;
			if (k >= 100)
				low |= 1u << (k - 100);
			else if (!(gd[2][0] >> (7 + k / 4) & 1))
				low |= 1u << (k % 4);
		}
	return low;
}
static void shots(void)
{
	for (int i = 0; i < nE; i++)
		if (E[i].k == -1 && now() >= E[i].t) {
			shot(E[i].fn);
			E[i].k = -2;
		}
}
// ── The DMR chip's sample path: 8000 samples a second in blocks of 256, and the speaker's queue ──
static u32 slist, ipend;
static u64 rxnext = ~0ull, pcmnext = ~0ull;
static int half;
static u64 rxk;
static u64 pf_empty;
static u64 loudn, pushes;
static int lastloud;
static void rx_half(void)
{
	half ^= 1;
	u32 at = 0x30 + (half ? 0 : 512);
	extern u32 C7RX;
	for (int i = 0; i < 256; i++) {
		s16 v = smp(rxk + i);
		buf[(C7RX + at + 2 * i) & 0x1fff] = (u8)(v >> 8);
		buf[(C7RX + at + 2 * i + 1) & 0x1fff] = (u8)v;
	}
	rxk += 256;
	sys[0x56C / 4] = half ? 1 : 2;
	slist |= 1u << 14;
	irqd = 1;
}
u32 C7RX = 0x400;
static void ev(void)
{
	nextev = ~0ull;
	for (int n = 1; n < 7; n++) {
		if (T[n].exp <= cyc) {
			if (T[n].ctrl & 2) {
				while (T[n].exp <= cyc)
					T[n].exp += 2ull * (T[n].load + 1ull);
			} else
				T[n].exp += 1ull << 33;
			if (!(T[n].ctrl & 4)) {
				T[n].ist = 1;
				irqd = 1;
			}
		}
		if (T[n].exp < nextev)
			nextev = T[n].exp;
	}
	while (rxnext <= cyc) {
		if (nE)
			shots();
		if ((sys[0x100 / 4] & 0xff) == 0x80)
			rx_half();
		else {
			rxk += 256;
		}
		rxnext += 168000000ull / 8000 * 256;
	}
	if (rxnext < nextev)
		nextev = rxnext;
	while (pcmnext <= cyc) {
		if (sys[0x80 / 4] & 0x10) {
			ipend |= 1 << 4;
			irqd = 1;
		}
		pcmnext += 1680000;
	}
	if (pcmnext < nextev)
		nextev = pcmnext;
}
static u32 lines(int w)
{
	u32 a = 0, b = 0;
	for (int n = 1; n < 7; n++)
		if (T[n].ist)
			a |= 1u << n;
	if (slist & sys[0x39C / 4])
		a |= 1u << 29;
	if (ipend & (1 << 4))
		a |= 1u << 28;
	(void)b;
	return w ? 0 : a;
}
static u64 mmio_n;
static struct {
	u32 a;
	u32 n;
} unk[256];
static int nu;
static void note(u32 a)
{
	for (int i = 0; i < nu; i++)
		if (unk[i].a == a) {
			unk[i].n++;
			return;
		}
	if (nu < 256)
		unk[nu++] = (typeof(unk[0])){a, 1};
}
static u32 rdio(u32 a)
{
	cyc += 6;
	u32 o = a & 0xffff;
	if (a >= 0x14000000 && a < 0x14000078) {
		int n = o / 0x14 + 1;
		switch (o % 0x14) {
		case 0:
			return T[n].load;
		case 4:
			return t_val(n);
		case 8:
			return T[n].ctrl;
		case 12:
			T[n].ist = 0;
			irqd = 1;
			return 0;
		default:
			return T[n].ist;
		}
	}
	if ((a & 0xffff0000) == 0x11000000) {
		o &= 0xfff;
		switch (o) {
		case 4:
			return sys[1] | 0xC0000000u;
		case 0x80: {
			u32 q = pf_empty > cyc ? (u32)((pf_empty - cyc) / 21000) : 0;
			return (sys[o / 4] & 0x7fffffffu) | (q > 256 - 32 ? 0x80000000u : 0);
		}
		case 0x398:
			return slist & sys[0x39C / 4];
		}
		return sys[o / 4];
	}
	if ((a & 0xffff0000) == 0x14020000 || (a & 0xffff0000) == 0x14100000 || (a & 0xffff0000) == 0x14110000) {
		int b = (a >> 16) == 0x1402 ? 0 : (a >> 16) == 0x1410 ? 1 : 2;
		if (o == 0x50)
			return pin_in(b);
		if (o == 0x40)
			return 0;
		return gd[b][o / 4 & 31];
	}
	if ((a & 0xffff0000) == 0x140A0000) {
		if (o == 0x28)
			return cyc < F.busy ? 1 | 2 : 2 | 4;
		if (o == 0x60)
			return F.out;
		return 0;
	}
	if ((a & 0xffff0000) == 0x140D0000) {
		if (o == 0x0C)
			return 0xff;
		if (o >= 0x30 && o < 0x40)
			return (u32)opt_battery << 16 | opt_battery;
		return 0;
	}
	if (a >= 0x14030000 && a < 0x14060000) {
		if (o == 0x14)
			return 0x60;
		if (o == 0x7c)
			return 0x06;
		if (o == 8)
			return 1;
		if (o == 4 && 0)
			return 0;
		return mm[(a >> 2) & 0x3ffff];
	}
	if ((a & 0xffff0000) == 0x17000000) {
		switch (o) {
		case 8:
			return pmask[0];
		case 0x68:
			return pmask[1];
		case 0x44:
			return lines(0);
		case 0x48:
			return 0;
		}
		return 0;
	}
	if (a == 0x12000028)
		return mm[(a >> 2) & 0x3ffff] | 2;
	note(a);
	return mm[(a >> 2) & 0x3ffff];
}
static void wdt(u32 o, u32 v);
static void wrio(u32 a, u32 v)
{
	cyc += 4;
	u32 o = a & 0xffff;
	mmio_n++;
	if ((a & 0xffff0000) == 0x14010000) {
		wdt(o, v);
		return;
	}
	if (a >= 0x14000000 && a < 0x14000078) {
		int n = o / 0x14 + 1;
		switch (o % 0x14) {
		case 0:
			T[n].load = v;
			break;
		case 8: {
			int was = T[n].ctrl & 1;
			T[n].ctrl = v;
			if ((int)(v & 1) != was || !(v & 1))
				t_arm(n);
			nextev = 0;
		}
		}
		return;
	}
	if ((a & 0xffff0000) == 0x11000000) {
		o &= 0xfff;
		if (o == 0x3A0) {
			slist &= ~v;
			irqd = 1;
			return;
		}
		if (o == 0x3B0) {
			ipend &= ~v;
			irqd = 1;
			return;
		}
		if (opt_trace & 32 && (o == 0x80 || o == 0x84 || sys[o / 4] != v))
			printf("%.4f sys %03x %08x\n", now(), o, v);
		if (o == 0x39C)
			irqd = 1;
		sys[o / 4] = v;
		return;
	}
	if ((a & 0xffff0000) == 0x14020000 || (a & 0xffff0000) == 0x14100000 || (a & 0xffff0000) == 0x14110000) {
		int b = (a >> 16) == 0x1402 ? 0 : (a >> 16) == 0x1410 ? 1 : 2;
		{
			u32 ol = gd[b][o / 4 & 31] ^ v;
			if (b == 0)
				ol &= ~(1u << 7 | 1u << 8 | 1u << 0x18 | 1u << 0x12);
			if (b == 2)
				ol &= ~0x3f80u;
			if (ol && (opt_trace & 32))
				printf("%.4f gpio%c+%x %08x\n", now(), 65 + b, o, ol);
		}
		gd[b][o / 4 & 31] = v;
		if (o < 8)
			pins();
		return;
	}
	if ((a & 0xffff0000) == 0x12000000) {
		if (o == 0) {
			lcd_cmd(v);
			return;
		}
		if (o == 4) {
			lcd_dat(v);
			return;
		}
	}
	if ((a & 0xffff0000) == 0x140A0000) {
		if (o == 0x60) {
			F.out = spi((u8)v);
			F.busy = cyc + 64;
		}
		return;
	}
	if ((a & 0xffff0000) == 0x17000000) {
		if (o == 8)
			pmask[0] = v;
		if (o == 0x68)
			pmask[1] = v;
		irqd = 1;
		return;
	}
	mm[(a >> 2) & 0x3ffff] = v;
}
static u32 hist[64];
static unsigned hi;
static void die(const char *w, u32 a)
{
	for (unsigned i = hi - 24; i != hi; i++)
		printf("  %08x %s\n", hist[i & 63], sym(hist[i & 63]));
	printf("%.4f STOP %s %08x pc %08x %s lr %08x %s\n", now(), w, a, PC, sym(PC), R[15], sym(R[15]));
	for (int i = 0; i < 16; i++)
		printf("r%d=%08x ", i, R[i]);
	puts("");
	fflush(stdout);
	exit(1);
}
static inline u8 *map(u32 a)
{
	if (a - 0x10000u < 0x48000u)
		return ram + a - 0x10000u;
	if (a - FB < 0x100000u) {
		cache(a);
		return fl + a - FB;
	}
	if (a - 0x18000000u < 0x8000u) {
		cyc += 1;
		return ahb + a - 0x18000000u;
	}
	if (a - 0x16000000u < 0x2000u) {
		cyc += 2;
		return buf + a - 0x16000000u;
	}
	return NULL;
}
static inline u32 L(u32 a, int n)
{
	cyc += 1;
	if (a & (n - 1))
		die("misaligned load", a);
	u8 *p = map(a);
	if (p) {
		if (n == 4)
			return *(u32 *)p;
		if (n == 2)
			return *(u16 *)p;
		return *p;
	}
	if (a >= 0x11000000 && a < 0x20000000)
		return rdio(a & ~3u) >> (8 * (a & 3));
	if (a >= 0xE0000000)
		return 0;
	die("load", a);
	return 0;
}
static double sg0 = -1, sg1 = -1;
static void segend(void)
{
	if (sg0 >= 0)
		printf("snd %.3f %.3f\n", sg0, sg1);
	sg0 = -1;
}
static void loudp(u32 a, u32 v)
{
	if ((a & ~127u) >= 0x16000980u && a < 0x16000A00u) {
		pushes++;
		if (pf_empty < cyc)
			pf_empty = cyc;
		pf_empty += 21000 / 1;
		if ((v & 0xffff) != 0 && amp == 1) {
			double t = now();
			if (sg0 < 0 || t - sg1 > 0.045) {
				segend();
				sg0 = t;
			}
			sg1 = t;
			loudn++;
			if (!lastloud) {
				lastloud = 1;
				if (opt_trace & 4)
					printf("%.4f sound (amp %d)\n", now(), amp);
			}
		}
	}
}
static inline void W(u32 a, u32 v, int n)
{
	if (a & (n - 1))
		die("misaligned store", a);
	u8 *p;
	if (a - 0x10000u < 0x48000u)
		p = ram + a - 0x10000u;
	else if (a - 0x18000000u < 0x8000u)
		p = ahb + a - 0x18000000u;
	else if (a - 0x16000000u < 0x2000u) {
		p = buf + a - 0x16000000u;
		loudp(a, v);
	} else if (a >= 0x11000000 && a < 0x20000000) {
		wrio(a & ~3u, v);
		return;
	} else if (a >= 0xE0000000)
		return;
	else {
		die("store", a);
		return;
	}
	if (n == 4)
		*(u32 *)p = v;
	else if (n == 2)
		*(u16 *)p = (u16)v;
	else
		*p = (u8)v;
	if (a == a_cur) {
		tcyc[0] += 0;
	}
}
static int task_ix(void)
{
	u32 t = *(u32 *)(ram + a_cur - 0x10000);
	if (t - 0x10000u >= 0x47000u || (t & 3) || now() < 0.05)
		t = 0;
	for (int i = 0; i < ntcb; i++)
		if (tcb[i] == t)
			return i;
	if (ntcb < 16) {
		tcb[ntcb] = t;
		return ntcb++;
	}
	return 15;
}
static int npoke;
static u64 pokeat;
static u32 pokea, pokev;
static int poken = 2;

#define TCBNAME 52
static int rg(const char *s)
{
	while (*s == ' ')
		s++;
	return s[0] == 'r' ? atoi(s + 1) : -1;
}
static void load(const char *fn)
{
	itf = calloc(0x80000, sizeof(ins_t));
	itr = calloc(0x24000, sizeof(ins_t));
	sy = malloc(20000 * sizeof *sy);
	FILE *f = fopen(fn, "r");
	char l[512];
	while (fgets(l, sizeof l, f)) {
		u32 a;
		char n[200];
		if (l[0] != ' ' && sscanf(l, "%x <%190[^>]>:", &a, n) == 2) {
			char *d = strstr(n, ".lto_priv");
			(void)d;
			sy[nsy].a = a;
			snprintf(sy[nsy].n, 60, "%.59s", n);
			nsy++;
			continue;
		}
		if (l[0] != ' ')
			continue;
		char *t1 = strchr(l, '\t');
		if (!t1)
			continue;
		a = strtoul(l, 0, 16);
		char *hx = t1 + 1, *t2 = strchr(hx, '\t');
		if (!t2)
			continue;
		*t2 = 0;
		int len = strlen(hx);
		while (len && hx[len - 1] == ' ')
			len--;
		len /= 2;
		char *m = t2 + 1, *ops = strchr(m, '\t');
		if (ops)
			*ops++ = 0;
		else
			ops = "";
		char *e = m + strlen(m);
		while (e > m && (e[-1] == ' ' || e[-1] == '\n'))
			*--e = 0;
		char *cm = strstr(ops, "//");
		if (cm)
			*cm = 0;
		int op = 0;
		for (int i = 1; i < (int)(sizeof nm / sizeof *nm); i++)
			if (!strcmp(nm[i], m))
				op = i;
		ins_t I = {.op = op, .len = len};
		char o[4][64] = {{0}};
		int k = 0;
		{
			int d = 0, j = 0;
			for (char *c = ops; *c && *c != '\n'; c++) {
				if (*c == '(' || *c == '<')
					d++;
				if (*c == ')' || *c == '>')
					d--;
				if (*c == ',' && !d && op != PUSH && op != POP) {
					if (k < 3)
						k++;
					j = 0;
					continue;
				}
				if ((*c == ' ' || *c == '\t') && j == 0)
					continue;
				if (j < 63)
					o[k][j++] = *c;
			}
			k++;
			if (!o[0][0])
				k = 0;
		}
		u32 last = k ? strtoul(o[k - 1], 0, 0) : 0;
		I.z = I.x = I.y = 0;
		switch (op) {
		case 0:
			break;
		case RTE:
		case RTS:
		case SYNC:
		case BKPT:
			break;
		case BR:
		case BT:
		case BF:
		case BSR:
			I.imm = strtoul(o[0], 0, 16);
			break;
		case BEZ:
		case BNEZ:
		case BHSZ:
		case BHZ:
		case BLSZ:
		case BLZ:
			I.x = rg(o[0]);
			I.imm = strtoul(o[1], 0, 16);
			break;
		case JSR:
		case JMP:
			I.x = rg(o[0]);
			break;
		case MVC:
		case MVCV:
			I.z = rg(o[0]);
			break;
		case LRW:
			I.z = rg(o[0]);
			I.imm = strtoul(o[1], 0, 0);
			break;
		case MOVI:
		case MOVIH:
		case BMASKI:
			I.z = rg(o[0]);
			I.imm = last;
			break;
		case MFCR:
		case MTCR:
			I.z = rg(o[0]);
			I.imm = atoi(strchr(o[1], '<') + 1);
			break;
		case PSRCLR:
		case PSRSET:
			I.imm = (strstr(ops, "ie") ? 0x40 : 0) | (strstr(ops, "ee") ? 0x100 : 0);
			break;
		case CMPHSI:
		case CMPLTI:
		case CMPNEI:
		case BTSTI:
			I.x = rg(o[0]);
			I.imm = last;
			break;
		case CMPHS:
		case CMPLT:
		case CMPNE:
			I.x = rg(o[0]);
			I.y = rg(o[1]);
			break;
		case ABS:
		case FF1:
		case MOV:
		case REVB:
		case SEXTB:
		case SEXTH:
		case ZEXTB:
		case ZEXTH:
			I.z = rg(o[0]);
			I.x = rg(o[1]);
			if (k != 2)
				I.op = ILL;
			break;
		case INS:
		case SEXT:
		case ZEXT:
			I.z = rg(o[0]);
			I.x = rg(o[1]);
			I.imm = atoi(o[2]) << 8 | atoi(o[3]);
			break;
		case PUSH:
		case POP: {
			char *c = ops;
			while (*c) {
				if (*c == 'r') {
					int a1 = atoi(c + 1), b1 = a1;
					while (*++c >= '0' && *c <= '9')
						;
					if (*c == '-') {
						c++;
						b1 = atoi(c + 1);
						while (*++c >= '0' && *c <= '9')
							;
					}
					for (int i = a1; i <= b1; i++)
						I.imm |= 1u << i;
				} else
					c++;
			}
		} break;
		case LDM:
		case STM: {
			I.z = rg(o[0]);
			char *c = strchr(o[0], '-');
			I.y = rg(c + 1);
			I.x = rg(o[1] + 1);
		} break;
		case LDB:
		case LDBS:
		case LDH:
		case LDHS:
		case LDW:
		case STB:
		case STH:
		case STW:
			I.z = rg(o[0]);
			I.x = rg(o[1] + 1);
			I.imm = strtoul(strchr(o[1], ',') + 1, 0, 0);
			break;
		case LDRB:
		case LDRH:
		case LDRW:
		case STRB:
		case STRH:
		case STRW: {
			I.z = rg(o[0]);
			I.x = rg(o[1] + 1);
			char *c = strchr(o[1], ',') + 1;
			I.y = rg(c);
			I.imm = atoi(strstr(c, "<<") + 2);
		} break;
		default: {
			I.z = rg(o[0]);
			int im = o[k - 1][0] != 'r';
			if (k == 3) {
				I.x = rg(o[1]);
				if (im)
					I.imm = last;
				else
					I.y = rg(o[2]);
			} else if (im) {
				I.x = I.z;
				I.imm = last;
			} else {
				I.x = I.z;
				I.y = rg(o[1]);
			}
		}
		}
		if (a - 0x10000u < 0x48000u)
			itr[(a - 0x10000) >> 1] = I;
		else if (a - FB < 0x100000u)
			itf[(a - FB) >> 1] = I;
	}
	fclose(f);
}

// A division by zero is an exception on the radio: named here, once for each place, and it goes on with 0
static void divzero(u32 at)
{
	static u32 was[32];
	static int n;
	for (int i = 0; i < n; i++)
		if (was[i] == at)
			return;
	if (n < 32)
		was[n++] = at;
	printf("%.4f DIVISION BY ZERO at %x %s\n", now(), at, sym(at));
}
static u64 wexp = ~0ull, wld;
static int wen;
static u32 whi, wlo;
static int nrst;
static u64 cuts[64];
static int ncut;
static u32 mrs;
static double m0 = -1, mper = 0.35, mend = 1e9;
static u64 mnext = ~0ull;
static char mlog[16][40];
static int mln;
static u64 mrel;
static u32 rs = 12345;
static u32 rn(void)
{
	rs = rs * 1103515245u + 12345u;
	return rs >> 8;
}
static u32 a_commit;
// ── What a run can watch from the outside ──
#define RXRAM 0x4B0
#define TCBNAME 52
// probe=1: the P25 follower's counters whenever they change (found by the identity it heard: WACN 12345 / SYSID 123 or env PW, PS)
static int opt_probe;
static u64 prn;
static u8 *prv;
static u32 prl[10];
static u32 g32(u8 *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24;
}
static u32 g16(u8 *p)
{
	return p[0] | p[1] << 8;
}
static void probe_go(void)
{
	prn = cyc + 168000;
	if (!prv) {
		static int k;
		if (k++ % 50)
			return;
		u32 w = getenv("PW") ? strtoul(getenv("PW"), 0, 0) : 0x12345,
		    s = getenv("PS") ? strtoul(getenv("PS"), 0, 0) : 0x123;
		u8 *rg[2] = {ram, ahb};
		int rl[2] = {0x48000, 0x8000};
		for (int r = 0; r < 2; r++)
			for (int i = 12; i < rl[r] - 64; i += 4) {
				u8 *p = rg[r] + i;
				if (g32(p) == w && g16(p + 4) == s && p[6] != 255 && p[7] != 255 &&
				    g32(p + 8) > 100000000 && g32(p + 8) < 200000000) {
					prv = p;
					printf("%.4f follower view at %s+%x\n", now(), r ? "ahb" : "ram", i);
					r = 2;
					break;
				}
			}
		if (!prv)
			return;
	}
	u32 v[9] = {prv[-12],      g32(prv + 32), g32(prv + 36), g16(prv + 40), g16(prv + 42),
	            g16(prv + 46), g16(prv + 48), g16(prv + 18), g32(prv + 12)};
	if (memcmp(v, prl, sizeof v)) {
		memcpy(prl, v, sizeof v);
		printf("%.4f p25 st %u blk %u crc %u mfr %u mbt %u op %02x grants %u follows %u tg %u\n", now(), v[0],
		       v[1], v[2], v[3], v[4], prv[31], v[5], v[6], v[7]);
	}
}
// guard=<offset in the 0x18000000 memory>: how long that flag stays set, and in which functions the time goes
static u32 ggo;
static u64 ggs, ggt, ggn, ggm;
static struct {
	const char *n;
	u64 c;
} ggf[400];
static int nggf;
static u64 ggl;
static void guard_go(void)
{
	u8 v = ahb[ggo];
	if (v) {
		if (!ggs) {
			ggs = cyc;
			ggl = cyc;
		} else {
			const char *n = sym(PC);
			int i = 0;
			for (; i < nggf && ggf[i].n != n; i++)
				;
			if (i < 400) {
				ggf[i].n = n;
				if (i == nggf)
					nggf++;
				ggf[i].c += cyc - ggl;
			}
			ggl = cyc;
		}
	} else if (ggs) {
		u64 d = cyc - ggs;
		ggt += d;
		ggn++;
		if (d > ggm)
			ggm = d;
		ggs = 0;
	}
}
// watch=: looked at every quarter of a millisecond. The names are the image's own; the compiler's ends (".lto_priv.0") can be left off
#define WMAX 16
static struct {
	char n[80];
	u32 a;
	int l;
	u8 v[64];
	int seen;
} wv[WMAX];
static int nwv;
static u64 wnext;
static void watch_opt(const char *s)
{
	int l = 4;
	if (nwv == WMAX)
		return;
	sscanf(s, "%79[^,],%d", wv[nwv].n, &l);
	wv[nwv++].l = l < 1 ? 1 : l > 64 ? 64 : l;
}
static u8 *watch_at(u32 a)
{
	return a - 0x10000u < sizeof ram - 64 ? ram + a - 0x10000u : a - 0x18000000u < sizeof ahb - 64 ? ahb + a - 0x18000000u : NULL;
}
static void watch_init(void)
{
	for (int i = 0; i < nwv; i++) {
		char n[80];
		strcpy(n, wv[i].n);
		char *q = strchr(n, '+');
		u32 o = q ? strtoul(q + 1, 0, 0) : 0;
		if (q)
			*q = 0;
		size_t l = strlen(n);
		if (!strncmp(n, "0x", 2))
			wv[i].a = strtoul(n, 0, 16);
		for (int k = 0; k < nsy && !wv[i].a; k++)
			if (!strncmp(sy[k].n, n, l) && (!sy[k].n[l] || sy[k].n[l] == '.'))
				wv[i].a = sy[k].a;
		wv[i].a += o;
		if (!watch_at(wv[i].a))
			printf("watch %s: not in the image's memory\n", wv[i].n);
	}
}
static void watch_go(void)
{
	wnext = cyc + 42000;
	for (int i = 0; i < nwv; i++) {
		u8 *p = watch_at(wv[i].a);
		if (!p || (wv[i].seen && !memcmp(p, wv[i].v, wv[i].l)))
			continue;
		memcpy(wv[i].v, p, wv[i].l);
		wv[i].seen = 1;
		printf("%.4f watch %s", now(), wv[i].n);
		for (int k = 0; k < wv[i].l; k++)
			printf("%s%02x", k % 4 ? "" : " ", p[k]);
		printf("\n");
	}
}
#define PROBE()                                                                                                        \
	{                                                                                                              \
		if (opt_probe && cyc >= prn)                                                                           \
			probe_go();                                                                                    \
		if (ggo)                                                                                               \
			guard_go();                                                                                    \
		if (nwv && cyc >= wnext)                                                                               \
			watch_go();                                                                                    \
	}
static void probe_opt(const char *s)
{
	(void)s;
}
static void probe_init(void)
{
	watch_init();
}
static void probe_end(void)
{
	if (!ggo)
		return;
	printf("guard held %lu times, mean %.0f us, longest %.0f us, %.1f %% of the time\n", ggn, ggt / 168. / ggn,
	       ggm / 168., 100. * ggt / cyc);
	for (int k = 0; k < 12; k++) {
		int m = -1;
		for (int i = 0; i < nggf; i++)
			if (ggf[i].c && (m < 0 || ggf[i].c > ggf[m].c))
				m = i;
		if (m < 0)
			break;
		printf("   %5.1f %% %s\n", 100. * ggf[m].c / ggt, ggf[m].n);
		ggf[m].c = 0;
	}
}

int MK = -1;
static void BS(void);
static u32 a_rst, a_hang;
static void bt(const char *w)
{
	u32 t = *(u32 *)(ram + a_cur - 0x10000);
	printf("%.4f %s: task %.12s irq %u lr %s epc %s\n", now(), w, (char *)ram + t - 0x10000 + TCBNAME,
	       PSR >> 16 & 255, sym(R[15]), sym(EPC));
	for (int k = 0; k < ntcb; k++) {
		u32 q = tcb[k];
		if (!q || q - 0x10000u > 0x47000u)
			continue;
		u32 sp = *(u32 *)(ram + q - 0x10000);
		printf("   %-8.8s:", (char *)ram + q - 0x10000 + TCBNAME);
		int n = 0;
		for (int i = 0; i < 400 && n < 14; i++) {
			if (sp + 4 * i - 0x10000u >= 0x47ff0u)
				break;
			u32 v = *(u32 *)(ram + sp - 0x10000 + 4 * i);
			if (v >= 0x300C000u && v < 0x30F0000u && !(v & 1)) {
				printf(" %s", sym(v));
				n++;
			}
		}
		puts("");
	}
}
static void reset_cpu(int power, const char *w)
{
	nrst++;
	printf("%.4f RESTART %s, at %s\n", now(), w, sym(PC));
	if (mln)
		for (int i = mln > 12 ? mln - 12 : 0; i < mln; i++)
			printf("   key %s\n", mlog[i & 15]);
	if (power) {
		if (cyc < F.done && f_what) {
			double p = (double)(cyc - f_t0) / (F.done - f_t0);
			if (f_what == 1) {
				for (int i = 0; i < 256; i++)
					for (int b = 0; b < 8; b++)
						if ((f_old[i] >> b & 1) && !(nand[f_a + i] >> b & 1) &&
						    (rn() % 1000) > p * 1000)
							nand[f_a + i] |= 1 << b;
			} else
				for (int i = 0; i < 4096; i++)
					for (int b = 0; b < 8; b++)
						if (!(f_old[i] >> b & 1) && (rn() % 1000) > p * 1000)
							nand[f_a + i] &= ~(1 << b);
			printf("   cut inside a flash %s at %06x (%.0f %%)\n", f_what == 1 ? "write" : "erase", f_a,
			       100 * p);
		}
		for (u32 k = 0; k < sizeof ram; k++)
			ram[k] = rn();
		for (u32 k = 0; k < sizeof ahb; k++)
			ahb[k] = rn();
		for (u32 k = 0; k < sizeof buf; k++)
			buf[k] = rn();
		wen = 0;
		wexp = ~0ull;
		MK = -1;
	} else {
		wen = 0;
		wexp = ~0ull;
	}
	memset(R, 0, sizeof R);
	PSR = 0x80000100;
	VBR = 0;
	C = 0;
	EPSR = EPC = 0;
	PC = 0x0300C000;
	memset(T, 0, sizeof T);
	for (int i = 1; i < 7; i++)
		T[i].exp = ~0ull;
	memset(sys, 0, sizeof sys);
	memset(mm, 0, sizeof mm);
	memset(gd, 0, sizeof gd);
	gd[0][0] = 1u << 0x18 | 1u << 0x12;
	pmask[0] = pmask[1] = ~0u;
	slist = ipend = 0;
	memset(ctag, 0xff, sizeof ctag);
	lastline = ~0u;
	memset(&F, 0, sizeof F);
	f_what = 0;
	pf_empty = 0;
	irqd = 1;
	nextev = 0;
	ntcb = 0;
	BS();
}
static void wdt(u32 o, u32 v)
{
	if (o == 4)
		whi = v & 7;
	else if (o == 8)
		wlo = v;
	else if (o == 0x10 || o == 0x14) {
		if (o == 0x10)
			wen = v & 1;
		if (wen) {
			u64 ld = (u64)whi << 32 | wlo;
			wld = ld;
			wexp = cyc + (u64)(((1ull << 35) - ld) * 7.0);
		} else
			wexp = ~0ull;
	}
	nextev = 0;
}
static void monkey(void)
{
	if (MK >= 0 && cyc >= mrel)
		MK = -1;
	if (cyc >= mnext && now() < mend) {
		static const int w[] = {0, 0, 0, 0, 0, 17, 17, 17, 17, 16, 16, 16, 12, 12,  12, 4,
		                        8, 3, 2, 1, 7, 6,  5,  11, 10, 9,  14, 13, 15, 102, 103};
		mrs = mrs * 1103515245u + 12345u;
		u32 r = mrs >> 8;
		int k = w[r % (sizeof w / sizeof *w)];
		u32 q = (r >> 12) % 100;
		int ms = q < 8 ? 1300 : q < 30 ? 60 : 110;
		MK = k;
		mrel = cyc + 168000ull * ms;
		mnext = mrel + (u64)(mper * 168e6 * (0.3 + (r >> 5) % 100 / 70.));
		char nmb[200];
		strcpy(nmb, kn);
		const char *n = k == 102 ? "sk1" : k == 103 ? "sk2" : 0;
		if (!n) {
			int i = 0;
			for (char *p = strtok(nmb, ","); p; p = strtok(0, ","), i++)
				if (i == k)
					n = p;
		}
		snprintf(mlog[mln++ & 15], 40, "%.3f %s%s", now(), n, ms > 1000 ? " long" : "");
	}
}
static u64 blast, bsince, mrep;
static void stacks(void);
static void every(void)
{
	if (cyc >= mrep) {
		mrep = cyc + 168000000ull * 300;
		printf("== %.0f s\n", now());
		stacks();
	}
}
static int busylim = 300;
static void stacks(void)
{
	u32 a = symaddr("xMinimumEverFreeBytesRemaining");
	if (!a) {
		for (int i = 0; i < nsy; i++)
			if (!strncmp(sy[i].n, "xMinimumEverFree", 16))
				a = sy[i].a;
	}
	if (a)
		printf("heap lowest %u\n", *(u32 *)(ram + a - 0x10000));
	for (int i = 0; i < ntcb; i++)
		if (tcb[i]) {
			u32 st = *(u32 *)(ram + tcb[i] - 0x10000 + 48);
			if (st - 0x10000u < 0x48000u) {
				u32 n = 0;
				while (st + n < 0x58000 && ram[st + n - 0x10000] == 0xA5)
					n++;
				printf("stack %-10.12s never used %u\n", (char *)ram + tcb[i] - 0x10000 + TCBNAME, n);
			}
		}
}
static void BS(void)
{
	bsince = 0;
}
int main(int ac, char **av)
{
	setvbuf(stdout, 0, _IOLBF, 0);
	nand = malloc(1 << 24);
	memset(fl, 0xff, sizeof fl);
	load(av[1]);
	FILE *f = fopen(av[2], "rb");
	if (!fread(fl + 0xC000, 1, 0xF4000 - 0xC000, f))
		return 1;
	fclose(f);
	memset(nand, 0xff, 1 << 24);
	f = fopen(av[3], "rb");
	if (!fread(nand, 1, 1 << 24, f))
		return 1;
	fclose(f);
	double secs = atof(av[4]);
	for (int i = 5; i < ac; i++) {
		char *c = strchr(av[i], ':');
		if (!strncmp(av[i], "key=", 4)) {
			evopt(av[i] + 4, 0);
			continue;
		}
		if (!strncmp(av[i], "shot=", 5)) {
			evopt(av[i] + 5, 1);
			continue;
		}
		if (c && !strchr(av[i], '=')) {
			S[nS].hz = (u32)strtoul(av[i], 0, 10);
			FILE *g = fopen(c + 1, "rb");
			if (!g) {
				puts("no sig");
				return 1;
			}
			fseek(g, 0, 2);
			S[nS].n = ftell(g) / 2;
			rewind(g);
			S[nS].s = malloc(S[nS].n * 2);
			if ((long)fread(S[nS].s, 2, S[nS].n, g) != S[nS].n)
				return 1;
			fclose(g);
			nS++;
		} else if (!strncmp(av[i], "trace=", 6))
			opt_trace = atoi(av[i] + 6);
		else if (!strncmp(av[i], "miss=", 5))
			opt_miss = atoi(av[i] + 5);
		else if (!strncmp(av[i], "cache=", 6))
			opt_csize = atoi(av[i] + 6);
		else if (!strncmp(av[i], "bat=", 4))
			opt_battery = atoi(av[i] + 4);
		else if (!strncmp(av[i], "fade=", 5)) {
			sscanf(av[i] + 5, "%lf:%lf", &fades[nfades][0], &fades[nfades][1]);
			nfades++;
		} else if (!strncmp(av[i], "rssi=", 5))
			opt_rssi = atoi(av[i] + 5);
		else if (!strncmp(av[i], "erase=", 6))
			f_erus = atoi(av[i] + 6);
		else if (!strncmp(av[i], "key=", 4))
			evopt(av[i] + 4, 0);
		else if (!strncmp(av[i], "shot=", 5))
			evopt(av[i] + 5, 1);
		else if (!strncmp(av[i], "poke=", 5)) {
			double t;
			sscanf(av[i] + 5, "%lf,%x,%x,%d", &t, &pokea, &pokev, &poken);
			pokeat = (u64)(t * 168e6);
			npoke = 1;
		} else if (!strncmp(av[i], "cutw=", 5)) {
			int a = 8, b = 40, c = 1;
			sscanf(av[i] + 5, "%d,%d,%d", &a, &b, &c);
			cutn = a;
			cutleft = b;
			crs = c * 7919 + 13;
		} else if (!strncmp(av[i], "cut=", 4)) {
			cuts[ncut++] = (u64)(atof(av[i] + 4) * 168e6);
		} else if (!strncmp(av[i], "monkey=", 7)) {
			double p = 0.35, s0 = 4, e = 1e9;
			int sd = 1;
			sscanf(av[i] + 7, "%d:%lf:%lf:%lf", &sd, &s0, &p, &e);
			mrs = sd * 2654435761u;
			m0 = s0;
			mper = p;
			mend = e;
			mnext = (u64)(s0 * 168e6);
		} else if (!strncmp(av[i], "phase=", 6))
			opt_phase = atof(av[i] + 6);
		else if (!strncmp(av[i], "guard=", 6))
			ggo = strtoul(av[i] + 6, 0, 0);
		else if (!strncmp(av[i], "probe=", 6))
			opt_probe = atoi(av[i] + 6);
		else if (!strncmp(av[i], "watch=", 6))
			watch_opt(av[i] + 6);
		else if (!strncmp(av[i], "gain=", 5))
			opt_gain = atof(av[i] + 5);
		else if (!strncmp(av[i], "rnd=", 4)) {
			u32 r = atoi(av[i] + 4) * 2654435761u;
			for (u32 k = 0; k < sizeof ram; k++) {
				r = r * 1103515245u + 12345u;
				ram[k] = r >> 24;
			}
			for (u32 k = 0; k < sizeof ahb; k++) {
				r = r * 1103515245u + 12345u;
				ahb[k] = r >> 24;
			}
		} else
			probe_opt(av[i]);
	}
	csets = opt_csize / 64;
	memset(ctag, 0xff, sizeof ctag);
	C7RX = RXRAM;
	rxnext = 168000000ull / 8000 * 256 + (u64)(opt_phase * 168000);
	pcmnext = 1680000;
	a_cur = symaddr("pxCurrentTCB");
	a_commit = symaddr("crash_commit");
	a_rst = symaddr("hrc_restart");
	a_hang = symaddr("hal_crash_hang");
	for (int i = 1; i < 7; i++)
		T[i].exp = ~0ull;
	gd[0][0] = 1u << 0x18 | 1u << 0x12;
	probe_init();
	PC = 0x0300C000;
	PSR = 0x80000100;
	u64 end = (u64)(secs * 168e6);
	u64 icount = 0;
	while (cyc < end) {
		if (npoke && cyc >= pokeat) {
			W(pokea, pokev, poken);
			printf("poke %08x=%x\n", pokea, pokev);
			npoke = 0;
		}
		if (cyc >= nextev) {
			ev();
			if (wexp < nextev)
				nextev = wexp;
			if (m0 >= 0) {
				monkey();
				u64 q = cyc + 840000;
				if (q < nextev)
					nextev = q;
			}
			if (cyc >= wexp) {
				int soft = (wld > (1ull << 35) - 24000000ull);
				reset_cpu(0, soft ? "by itself (reboot)" : "BY THE WATCHDOG");
			}
			if (cutat) {
				if (cyc >= cutat) {
					cutat = 0;
					reset_cpu(1, "power cut");
				} else if (cutat < nextev)
					nextev = cutat;
			}
			for (int i = 0; i < ncut; i++)
				if (cuts[i]) {
					if (cyc >= cuts[i]) {
						cuts[i] = 0;
						reset_cpu(1, "power cut");
					} else if (cuts[i] < nextev)
						nextev = cuts[i];
				}
		}
		if (irqd && (PSR & 0x40)) {
			u32 p = lines(0) & ~pmask[0];
			if (p) {
				int s = __builtin_ctz(p);
				EPSR = PSR | (C ? 1 : 0);
				if (!C)
					EPSR &= ~1u;
				EPC = PC;
				PSR = (PSR & ~0x00ff0140u) | (u32)(32 + s) << 16;
				PC = *(u32 *)(ram + VBR + 4 * (32 + s) - 0x10000);
				cyc += 12;
			} else
				irqd = 0;
		}
		ins_t *I;
		if (PC - 0x10000u < 0x48000u)
			I = &itr[(PC - 0x10000) >> 1];
		else if (PC - FB < 0x100000u) {
			cache(PC);
			I = &itf[(PC - FB) >> 1];
		} else {
			die("jump", PC);
			return 1;
		}
		if (PC == a_commit && a_commit)
			printf("%.4f CRASH RECORDED task %.12s from %s\n", now(),
			       (char *)ram + *(u32 *)(ram + a_cur - 0x10000) - 0x10000 + TCBNAME, sym(R[15]));
		if (PC == a_rst && a_rst)
			bt("restart");
		if (PC == a_hang && a_hang)
			bt("hang");
		PROBE();
		hist[hi++ & 63] = PC;
		u32 pc = PC;
		PC += I->len;
		cyc++;
		icount++;
		u32 z = I->z, x = I->x, y = I->y, imm = I->imm;
#define TK(a)                                                                                                          \
	do {                                                                                                           \
		PC = (a);                                                                                              \
		cyc += 2;                                                                                              \
	} while (0)
		switch (I->op) {
		case ABS:
			R[z] = (s32)R[x] < 0 ? -R[x] : R[x];
			break;
		case ADDC: {
			u64 t = (u64)R[x] + R[y] + C;
			R[z] = (u32)t;
			C = t >> 32;
		} break;
		case SUBC: {
			u64 t = (u64)R[x] + (u32)~R[y] + C;
			R[z] = (u32)t;
			C = t >> 32;
		} break;
		case ADD:
			R[z] = R[x] + R[y];
			break;
		case ADDI:
			R[z] = R[x] + imm;
			break;
		case SUB:
			R[z] = R[x] - R[y];
			break;
		case SUBI:
			R[z] = R[x] - imm;
			break;
		case AND:
			R[z] = R[x] & R[y];
			break;
		case ANDI:
			R[z] = R[x] & imm;
			break;
		case ANDN:
			R[z] = R[x] & ~R[y];
			break;
		case ANDNI:
			R[z] = R[x] & ~imm;
			break;
		case OR:
			R[z] = R[x] | R[y];
			break;
		case ORI:
			R[z] = R[x] | imm;
			break;
		case XOR:
			R[z] = R[x] ^ R[y];
			break;
		case XORI:
			R[z] = R[x] ^ imm;
			break;
		case NOR:
			R[z] = ~(R[x] | R[y]);
			break;
		case ASR: {
			u32 s = R[y] & 63;
			R[z] = (u32)((s32)R[x] >> (s > 31 ? 31 : s));
		} break;
		case LSR: {
			u32 s = R[y] & 63;
			R[z] = s > 31 ? 0 : R[x] >> s;
		} break;
		case LSL: {
			u32 s = R[y] & 63;
			R[z] = s > 31 ? 0 : R[x] << s;
		} break;
		case ASRI:
			R[z] = (u32)((s32)R[x] >> imm);
			break;
		case LSRI:
			R[z] = R[x] >> imm;
			break;
		case LSLI:
			R[z] = R[x] << imm;
			break;
		case ROTL: {
			u32 s = R[y] & 31;
			R[z] = s ? R[x] << s | R[x] >> (32 - s) : R[x];
		} break;
		case ROTLI:
			R[z] = imm ? R[x] << imm | R[x] >> (32 - imm) : R[x];
			break;
		case BCLRI:
			R[z] = R[x] & ~(1u << imm);
			break;
		case BSETI:
			R[z] = R[x] | 1u << imm;
			break;
		case BTSTI:
			C = R[x] >> imm & 1;
			break;
		case BMASKI:
			R[z] = imm == 0 || imm == 32 ? ~0u : (1u << imm) - 1;
			break;
		case BEZ:
			if (!R[x])
				TK(imm);
			break;
		case BNEZ:
			if (R[x])
				TK(imm);
			break;
		case BF:
			if (!C)
				TK(imm);
			break;
		case BT:
			if (C)
				TK(imm);
			break;
		case BHSZ:
			if ((s32)R[x] >= 0)
				TK(imm);
			break;
		case BHZ:
			if ((s32)R[x] > 0)
				TK(imm);
			break;
		case BLSZ:
			if ((s32)R[x] <= 0)
				TK(imm);
			break;
		case BLZ:
			if ((s32)R[x] < 0)
				TK(imm);
			break;
		case BR:
			TK(imm);
			break;
		case BSR:
			R[15] = PC;
			TK(imm);
			break;
		case JSR: {
			u32 t = R[x];
			R[15] = PC;
			TK(t & ~1u);
		} break;
		case JMP:
			TK(R[x] & ~1u);
			break;
		case RTS:
			TK(R[15] & ~1u);
			break;
		case CMPHS:
			C = R[x] >= R[y];
			break;
		case CMPHSI:
			C = R[x] >= imm;
			break;
		case CMPLT:
			C = (s32)R[x] < (s32)R[y];
			break;
		case CMPLTI:
			C = (s32)R[x] < (s32)imm;
			break;
		case CMPNE:
			C = R[x] != R[y];
			break;
		case CMPNEI:
			C = R[x] != imm;
			break;
		case DECF:
			if (!C)
				R[z] = R[x] - imm;
			break;
		case INCF:
			if (!C)
				R[z] = R[x] + imm;
			break;
		case INCT:
			if (C)
				R[z] = R[x] + imm;
			break;
		case DIVU:
			cyc += 17;
			if (!R[y])
				divzero(pc);
			R[z] = R[y] ? R[x] / R[y] : 0;
			break;
		case DIVS:
			cyc += 17;
			if (!R[y])
				divzero(pc);
			R[z] = R[y] == 0 ? 0 : R[y] == ~0u ? -R[x] : (u32)((s32)R[x] / (s32)R[y]);
			break;
		case FF1:
			R[z] = R[x] ? __builtin_clz(R[x]) : 32;
			break;
		case INS: {
			u32 w = x & 0, m;
			(void)w;
			int hi = imm >> 8, lo = imm & 255;
			m = (hi - lo == 31 ? ~0u : ((1u << (hi - lo + 1)) - 1)) << lo;
			R[z] = (R[z] & ~m) | ((R[x] << lo) & m);
		} break;
		case ZEXT: {
			int hi = imm >> 8, lo = imm & 255;
			R[z] = R[x] << (31 - hi) >> (31 - hi + lo);
		} break;
		case SEXT: {
			int hi = imm >> 8, lo = imm & 255;
			R[z] = (u32)((s32)(R[x] << (31 - hi)) >> (31 - hi + lo));
		} break;
		case IXW:
			R[z] = R[x] + (R[y] << 2);
			break;
		case LDB:
			R[z] = (u8)L(R[x] + imm, 1);
			break;
		case LDBS:
			R[z] = (u32)(s32)(int8_t)L(R[x] + imm, 1);
			break;
		case LDH:
			R[z] = (u16)L(R[x] + imm, 2);
			break;
		case LDHS:
			R[z] = (u32)(s32)(s16)L(R[x] + imm, 2);
			break;
		case LDW:
			R[z] = L(R[x] + imm, 4);
			break;
		case LDRB:
			R[z] = (u8)L(R[x] + (R[y] << imm), 1);
			break;
		case LDRH:
			R[z] = (u16)L(R[x] + (R[y] << imm), 2);
			break;
		case LDRW:
			R[z] = L(R[x] + (R[y] << imm), 4);
			break;
		case STB:
			W(R[x] + imm, R[z], 1);
			break;
		case STH:
			W(R[x] + imm, R[z], 2);
			break;
		case STW:
			W(R[x] + imm, R[z], 4);
			break;
		case STRB:
			W(R[x] + (R[y] << imm), R[z], 1);
			break;
		case STRH:
			W(R[x] + (R[y] << imm), R[z], 2);
			break;
		case STRW:
			W(R[x] + (R[y] << imm), R[z], 4);
			break;
		case LDM: {
			u32 a = R[x];
			for (u32 i = z; i <= y; i++, a += 4)
				R[i] = L(a, 4);
		} break;
		case STM: {
			u32 a = R[x];
			for (u32 i = z; i <= y; i++, a += 4) {
				cyc++;
				W(a, R[i], 4);
			}
		} break;
		case PUSH: {
			int n = __builtin_popcount(imm);
			u32 a = R[14] - 4 * n;
			R[14] = a;
			for (int i = 0; i < 16; i++)
				if (imm >> i & 1) {
					W(a, R[i], 4);
					cyc++;
					a += 4;
				}
		} break;
		case POP: {
			u32 a = R[14];
			for (int i = 0; i < 16; i++)
				if (imm >> i & 1) {
					R[i] = L(a, 4);
					a += 4;
				}
			R[14] = a;
			TK(R[15] & ~1u);
		} break;
		case LRW:
			cyc += 1;
			R[z] = imm;
			break;
		case MOV:
			R[z] = R[x];
			break;
		case MOVI:
			R[z] = imm;
			break;
		case MOVIH:
			R[z] = imm << 16;
			break;
		case MULT:
			cyc += 2;
			R[z] = R[x] * R[y];
			break;
		case MULSH:
			R[z] = (u32)((s32)(s16)R[x] * (s32)(s16)R[y]);
			break;
		case MVC:
			R[z] = C;
			break;
		case MVCV:
			R[z] = !C;
			break;
		case REVB:
			R[z] = __builtin_bswap32(R[x]);
			break;
		case SEXTB:
			R[z] = (u32)(s32)(int8_t)R[x];
			break;
		case SEXTH:
			R[z] = (u32)(s32)(s16)R[x];
			break;
		case ZEXTB:
			R[z] = (u8)R[x];
			break;
		case ZEXTH:
			R[z] = (u16)R[x];
			break;
		case MFCR:
			R[z] = imm == 0 ? (PSR & ~1u) | C : imm == 1 ? VBR : imm == 2 ? EPSR : imm == 4 ? EPC : 0;
			break;
		case MTCR:
			if (imm == 0) {
				PSR = R[z];
				C = PSR & 1;
				irqd = 1;
			} else if (imm == 1)
				VBR = R[z];
			else if (imm == 2)
				EPSR = R[z];
			else if (imm == 4)
				EPC = R[z];
			break;
		case PSRCLR:
			PSR &= ~imm;
			break;
		case PSRSET:
			PSR |= imm;
			irqd = 1;
			break;
		case RTE:
			PSR = EPSR;
			C = PSR & 1;
			PC = EPC;
			irqd = 1;
			cyc += 8;
			break;
		case SYNC:
			break;
		default:
			PC = pc;
			die("instruction", *(u32 *)(pc >= FB ? fl + pc - FB : ram + pc - 0x10000));
		}
		if (a_cur && cyc - blast > 84000) {
			if (now() > 10)
				every();
			static char wh[400];
			static u32 ph = 0;
			blast = cyc;
			u32 t = *(u32 *)(ram + a_cur - 0x10000);
			if (t - 0x10000u < 0x47000u && now() > 3) {
				int idle = !strncmp((char *)ram + t - 0x10000 + TCBNAME, "IDLE", 4);
				if (idle || !bsince) {
					if (bsince && cyc - bsince > 168000ull * busylim) {
						printf("%.4f BUSY %4u ms last key %s |%s\n", now(),
						       (unsigned)((cyc - bsince) / 168000),
						       mln ? mlog[(mln - 1) & 15] : "-", wh);
					}
					bsince = cyc;
					ph = 0;
				} else if (!ph && cyc - bsince > 168000ull * busylim * 3 / 4) {
					ph = 1;
					int n = snprintf(wh, 60, " %.8s: %s", (char *)ram + t - 0x10000 + TCBNAME,
					                 sym(PC)),
					    m = 0;
					for (int i = 0; i < 500 && m < 16 && n < 360; i++) {
						u32 a1 = R[14] + 4 * i;
						if (a1 - 0x10000u >= 0x47ff0u)
							break;
						u32 v = *(u32 *)(ram + a1 - 0x10000);
						if (v >= 0x300C000u && v < 0x30F0000u && !(v & 1)) {
							const char *q = sym(v);
							if (strncmp(q, "put_u", 5) && strncmp(q, "b_default", 9)) {
								char z[26];
								snprintf(z, 26, "%s", q);
								char *d = strchr(z, '.');
								if (d)
									*d = 0;
								n += snprintf(wh + n, 30, "<%s", z);
								m++;
							}
						}
					}
				}
			}
		}
		if (a_cur && cyc - tlast > 16800) {
			int t = task_ix();
			if ((PSR >> 16 & 0xff) == 0)
				tcyc[t] += cyc - tlast;
			tlast = cyc;
		}
	}
	segend();
	printf("end %.2f s, %llu M instr, IPC %.2f, cache misses %llu of %llu, flash bytes read %llu erases %llu pages "
	       "%llu, pushes %llu\n",
	       now(), (unsigned long long)icount / 1000000, (double)icount / cyc, (unsigned long long)miss,
	       (unsigned long long)acc, (unsigned long long)nrd, (unsigned long long)ner, (unsigned long long)npg,
	       (unsigned long long)pushes);
	for (int i = 0; i < ntcb; i++)
		if (tcyc[i] > 0)
			printf("task %-10.12s %5.1f%%\n", tcb[i] ? (char *)ram + tcb[i] - 0x10000 + TCBNAME : "-",
			       100. * tcyc[i] / cyc);
	stacks();
	printf("restarts %d\n", nrst);
	if (opt_trace & 8)
		for (int i = 0; i < nu; i++)
			printf("io %08x x%u\n", unk[i].a, unk[i].n);
	probe_end();
	if (getenv("SAVE")) {
		FILE *g = fopen(getenv("SAVE"), "wb");
		fwrite(nand, 1, 1 << 24, g);
		fclose(g);
	}
	return 0;
}
