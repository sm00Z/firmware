// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The symbols of site.c as the samples the RF chip gives: C4FM, noise, echo and fading, the receiver's filter, the discriminator and the
// radio's sound path.
//
//   signal OUT.s16 ROLLOFF SNR ECHO ECHO_US OFFSET_HZ SEED FADE_HZ FILTER_HZ IN.sym
//
// From the environment: PULSE=ysf System Fusion's pulse and deviation in place of P25's; TONE=HZ a tone squelch's tone under it.
// ROLLOFF how dull the sound path is: 1 as measured on one radio, 0 flat. SNR in dB over 12.5 kHz. ECHO how strong the second path is.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <complex.h>
#define FS 48000.
#define N 10
#define H 200
static uint64_t st;
static double u(void)
{
	st ^= st << 13;
	st ^= st >> 7;
	st ^= st << 17;
	return (st >> 11) * 0x1p-53;
}
static double g(void)
{
	return sqrt(-2 * log(u() + 1e-300)) * cos(2 * M_PI * u());
}
static const double t[8] = {-711, 2291, -7732, 26366, -3784, 54, 342, -442};
static double eq(double f)
{
	complex double a = 0;
	for (int k = 0; k < 8; k++)
		a += t[k] / 16384 * cexp(-2 * I * M_PI * f * k / 8000);
	return cabs(a);
}
static double bwg;
static double clip(double x)
{
	return x < 0 ? 0 : x > 1 ? 1 : x;
}
static double ifr(double f)
{
	return clip((bwg + 1000 - f) / 1000);
}
static double pw;
static double pr(double f)
{
	return clip((3800 - f) / 500) * pow(eq(f < 3300 ? f : 3300) / eq(0), -pw);
}
static void fir(double *h, double (*r)(double))
{
	for (int i = -H; i <= H; i++) {
		double s = 0;
		for (double f = 5; f < 9000; f += 10)
			s += r(f) * cos(2 * M_PI * f * i / FS) * 2 * 10 / FS;
		h[i + H] = s * (.54 + .46 * cos(M_PI * i / H));
	}
}
int main(int c, char **v)
{
	if (c < 11)
		return 2;
	static unsigned char d[1 << 22];
	FILE *f = fopen(v[10], "rb");
	long n = fread(d, 1, 1 << 22, f);
	fclose(f);
	pw = atof(v[2]);
	double snr = atof(v[3]), ea = atof(v[4]), eu = atof(v[5]), fo = atof(v[6]);
	st = atoi(v[7]) * 7919 + 88172645463325252ull;
	double fade = atof(v[8]);
	bwg = atof(v[9]);
	long L = n * N + 400;
	double *w = calloc(L, 8);
	double p[161], ps = 0;
	const char *pulse = getenv("PULSE"), *under = getenv("TONE");
	const int ysf = pulse != NULL && !strcmp(pulse, "ysf");
	const double tone = under != NULL ? atof(under) : 0;
	for (int i = 0; i <= 160; i++) {
		p[i] = 0;
		if (ysf) {	// root raised cosine, roll-off 0.2
			for (double q = 2.5; q < 2880; q += 5)
				p[i] += (q < 1920 ? 1 : sqrt(.5 + .5 * cos(M_PI * (q - 1920) / 960))) * cos(2 * M_PI * q * (i - 80) / FS);
			ps += p[i];
			continue;
		}
		double T = (i - 80) / FS;
		for (double q = 2.5; q < 2880; q += 5) {
			double x = M_PI * q / 4800;
			p[i] += (q < 1920 ? 1 : .5 + .5 * cos(M_PI * (q - 1920) / 960)) * x / sin(x) *
			        cos(2 * M_PI * q * T);
		}
		ps += p[i];
	}
	double lv[5] = {600, 1800, -600, -1800, 0};
	for (int i = 0; ysf && i < 4; i++)
		lv[i] *= 1.5;
	for (long k = 0; k < n; k++)
		for (int i = 0; i <= 160; i++) {
			long a = 200 + k * N + i - 80;
			if (a >= 0 && a < L)
				w[a] += lv[d[k]] * p[i] * N / ps;
		}
	complex double *z = malloc(L * sizeof *z), *y = malloc(L * sizeof *y);
	double ph = 0;
	for (long i = 0; i < L; i++) {
		ph += 2 * M_PI * (w[i] + fo + (tone > 0 ? 500 * sin(2 * M_PI * tone * i / FS) : 0)) / FS;
		{
			long kk = (i - 200) / N;
			z[i] = (kk < 0 || kk >= n || d[kk] == 4) ? 0 : cexp(I * ph);
		}
	}
	double sn = sqrt(pow(10, -snr / 10) * FS / 12500 / 2), k = eu * FS / 1e6;
	int ki = k;
	double kg = k - ki;
	complex double r = g() + I * g();
	double al = 2 * M_PI * fade / FS;
	for (long i = 0; i < L; i++) {
		complex double x = z[i];
		if (ea > 0 && i > ki)
			x += ea * ((1 - kg) * z[i - ki] + kg * z[i - ki - 1]) * cexp(2 * I * M_PI * 2.3 * i / FS);
		if (fade > 0) {
			r = r * (1 - al) + sqrt(2 * al) * (g() + I * g());
			x *= r / 1.414;
		}
		y[i] = x + sn * (g() + I * g());
	}
	double h[2 * H + 1], q[2 * H + 1];
	fir(h, ifr);
	fir(q, pr);
	double *e = calloc(L, 8);
	complex double pv = 1;
	for (long i = H; i < L - H; i++) {
		complex double a = 0;
		for (int j = -H; j <= H; j++)
			a += h[j + H] * y[i - j];
		e[i] = carg(a * conj(pv)) * FS / 2 / M_PI;
		pv = a;
	}
	f = fopen(v[1], "wb");
	for (long i = H + atoi(v[7]) % 6; i < L - H; i += 6) {
		double a = 0;
		for (int j = -H; j <= H; j++)
			a += q[j + H] * e[i - j];
		a *= 2;
		short s = a > 32767 ? 32767 : a < -32768 ? -32768 : lrint(a);
		fwrite(&s, 2, 1, f);
	}
	fclose(f);
	return 0;
}
