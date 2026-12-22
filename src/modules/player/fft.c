/* The fast Fourier transform behind the spectrum display of the level meter, in floating point (F_) and in
   12-bit fixed point (I_). A radix-2 decimation in frequency on 1 << FFT_EX points, with the output put back in
   order by bit reversal and scaled by 2 / MAX_DATA. */

#include <stdlib.h>
#include <math.h>

#include "fft.h"

#define I_ONE 4096 /* 1.0 in fixed point */
#define I_SHIFT 12

static int FFT_EX = 8;       /* log2 of the number of points */
static int MAX_DATA = 0x100; /* the number of points */
static float *aF_sin_tbl = NULL;
static float *aF_cos_tbl = NULL;
static int *aI_sin_tbl = NULL;
static int *aI_cos_tbl = NULL;

static void F_cstbl(int n, int inverse, float *sintbl, float *costbl);
static void I_cstbl(int n, int inverse, int *sintbl, int *costbl);
static void F_birv(float *a, int bits, int n);
static void I_birv(int *a, int bits, int n);
static int I_rcos(int x);
static int I_rsin(int x);

int F_FastFourierTransform(float *in, float *re, float *im)
{
	int i;
	int j;
	int k;
	int m;
	int n;
	int step;
	int w;
	float r2;
	float i2;
	float xr;
	float xi;
	float scale;

	if (aF_sin_tbl == NULL || aF_cos_tbl == NULL)
		return 0;
	for (i = 0; i < MAX_DATA; i++) {
		re[i] = in[i];
		im[i] = 0;
	}
	step = 1;
	n = MAX_DATA;
	for (i = 0; i < FFT_EX; i++) {
		n /= 2;
		m = 0;
		for (j = 0; j < step; j++) {
			w = 0;
			for (k = 0; k < n; k++) {
				xr = re[m + k];
				xi = im[m + k];
				r2 = re[m + k + n];
				i2 = im[m + k + n];
				re[m + k] = xr + r2;
				im[m + k] = xi + i2;
				xr -= r2;
				xi -= i2;
				re[m + k + n] = xr * aF_cos_tbl[w] - xi * aF_sin_tbl[w];
				im[m + k + n] = xr * aF_sin_tbl[w] + xi * aF_cos_tbl[w];
				w += step;
			}
			m += n * 2;
		}
		step *= 2;
	}
	F_birv(re, FFT_EX, MAX_DATA);
	F_birv(im, FFT_EX, MAX_DATA);
	scale = 2.0f / MAX_DATA;
	for (i = 0; i < MAX_DATA; i++) {
		re[i] *= scale;
		im[i] *= scale;
	}
	return 1;
}

int I_FastFourierTransform(short *in, int *re, int *im)
{
	int i;
	int j;
	int k;
	int m;
	int n;
	int step;
	int w;
	int r2;
	int i2;
	int xr;
	int xi;

	if (aI_sin_tbl == NULL || aI_cos_tbl == NULL)
		return 0;
	for (i = 0; i < MAX_DATA; i++) {
		re[i] = in[i];
		im[i] = 0;
	}
	step = 1;
	n = MAX_DATA;
	for (i = 0; i < FFT_EX; i++) {
		n >>= 1;
		m = 0;
		for (j = 0; j < step; j++) {
			w = 0;
			for (k = 0; k < n; k++) {
				xr = re[m + k];
				xi = im[m + k];
				r2 = re[m + k + n];
				i2 = im[m + k + n];
				re[m + k] = xr + r2;
				im[m + k] = xi + i2;
				xr -= r2;
				xi -= i2;
				re[m + k + n] = (xr * aI_cos_tbl[w] - xi * aI_sin_tbl[w]) >> I_SHIFT;
				im[m + k + n] = (xr * aI_sin_tbl[w] + xi * aI_cos_tbl[w]) >> I_SHIFT;
				w += step;
			}
			m += n * 2;
		}
		step *= 2;
	}
	I_birv(re, FFT_EX, MAX_DATA);
	I_birv(im, FFT_EX, MAX_DATA);
	for (i = 0; i < MAX_DATA; i++) {
		re[i] >>= FFT_EX - 1;
		im[i] >>= FFT_EX - 1;
	}
	return 1;
}

int F_InitFastFourierTransform(int bits)
{
	int size = 1 << bits;

	if (aF_sin_tbl != NULL && bits != FFT_EX)
		free(aF_sin_tbl);
	if ((aF_sin_tbl = malloc(size * sizeof(float))) == NULL)
		return 0;
	if (aF_cos_tbl != NULL && bits != FFT_EX)
		free(aF_cos_tbl);
	if ((aF_cos_tbl = malloc(size * sizeof(float))) == NULL)
		return 0;
	FFT_EX = bits;
	MAX_DATA = 1 << bits;
	F_cstbl(MAX_DATA, 1, aF_sin_tbl, aF_cos_tbl);
	return 1;
}

int F_ExitFastFourierTransform(void)
{
	if (aF_sin_tbl != NULL)
		free(aF_sin_tbl);
	aF_sin_tbl = NULL;
	if (aF_cos_tbl != NULL)
		free(aF_cos_tbl);
	aF_cos_tbl = NULL;
	return 1;
}

int I_InitFastFourierTransform(int bits)
{
	int size = 1 << bits;

	if (aI_sin_tbl != NULL && bits != FFT_EX)
		free(aI_sin_tbl);
	if ((aI_sin_tbl = malloc(size * sizeof(int))) == NULL)
		return 0;
	if (aI_cos_tbl != NULL && bits != FFT_EX)
		free(aI_cos_tbl);
	if ((aI_cos_tbl = malloc(size * sizeof(int))) == NULL)
		return 0;
	FFT_EX = bits;
	MAX_DATA = 1 << bits;
	I_cstbl(MAX_DATA, 1, aI_sin_tbl, aI_cos_tbl);
	return 1;
}

int I_ExitFastFourierTransform(void)
{
	if (aI_sin_tbl != NULL)
		free(aI_sin_tbl);
	aI_sin_tbl = NULL;
	if (aI_cos_tbl != NULL)
		free(aI_cos_tbl);
	aI_cos_tbl = NULL;
	return 1;
}

/* The twiddle factors: sin and cos of -2 pi i / n (+2 pi i / n for the inverse transform). */
static void F_cstbl(int n, int inverse, float *sintbl, float *costbl)
{
	int i;
	float t;
	float x;

	t = -2 * M_PI / (float)n;
	if (inverse < 0)
		t = -t;
	for (i = 0; i < n; i++) {
		x = i * t;
		sintbl[i] = sin(x);
		costbl[i] = cos(x);
	}
}

static void I_cstbl(int n, int inverse, int *sintbl, int *costbl)
{
	int i;
	int t;
	int x;

	t = inverse < 0 ? I_ONE : -I_ONE;
	for (i = 0; i < n; i++) {
		x = i * t / n;
		sintbl[i] = I_rsin(x);
		costbl[i] = I_rcos(x);
	}
}

/* Puts the n points of a back in order: the transform leaves point i at the bit reversal of i. */
static void F_birv(float *a, int bits, int n)
{
	int i;
	int j;
	int k;
	int r;
	float b[n];

	for (i = 0; i < n; i++) {
		k = i;
		r = k & 1;
		for (j = 1; j != bits; j++) {
			r <<= 1;
			k >>= 1;
			r |= k & 1;
		}
		b[i] = a[r];
	}
	for (i = 0; i < n; i++)
		a[i] = b[i];
}

static void I_birv(int *a, int bits, int n)
{
	int i;
	int j;
	int k;
	int r;
	int b[n];

	for (i = 0; i < n; i++) {
		k = i;
		r = k & 1;
		for (j = 1; j != bits; j++) {
			r <<= 1;
			k >>= 1;
			r |= k & 1;
		}
		b[i] = a[r];
	}
	for (i = 0; i < n; i++)
		a[i] = b[i];
}

/* cos and sin of the angle x, in units of a full turn / I_ONE, in fixed point. */
static int I_rcos(int x)
{
	return cos(2.0f * x * M_PI / I_ONE) * I_ONE;
}

static int I_rsin(int x)
{
	return sin(2.0f * x * M_PI / I_ONE) * I_ONE;
}

/* The square root in fixed point. */
static int I_csqrt(int x)
{
	return sqrt(x / (float)I_ONE) * I_ONE;
}
