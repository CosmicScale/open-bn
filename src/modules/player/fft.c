/*
 * The fast Fourier transform behind the spectrum display of the level meter, in floating point: a radix-2 decimation in
 * frequency on 1 << fftBits points, with the output put back in order by bit reversal and scaled by 2 / fftPoints.
 */

#include <stdlib.h>
#include <math.h>

#include "fft.h"

static int fftBits = 8; /* log2 of the number of points */
static int fftPoints = 1 << 8; /* the number of points */
static float *sinTable = NULL;
static float *cosTable = NULL;

static void MakeTwiddles(int n, float *sintbl, float *costbl);
static void BitReverse(float *a, int bits, int n);

void F_FastFourierTransform(float *in, float *re, float *im)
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

	if (sinTable == NULL || cosTable == NULL)
		return;
	for (i = 0; i < fftPoints; i++) {
		re[i] = in[i];
		im[i] = 0;
	}
	step = 1;
	n = fftPoints;
	for (i = 0; i < fftBits; i++) {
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
				re[m + k + n] = xr * cosTable[w] - xi * sinTable[w];
				im[m + k + n] = xr * sinTable[w] + xi * cosTable[w];
				w += step;
			}
			m += n * 2;
		}
		step *= 2;
	}
	BitReverse(re, fftBits, fftPoints);
	BitReverse(im, fftBits, fftPoints);
	scale = 2.0f / fftPoints;
	for (i = 0; i < fftPoints; i++) {
		re[i] *= scale;
		im[i] *= scale;
	}
}

void F_InitFastFourierTransform(int bits)
{
	int size = 1 << bits;

	if (sinTable != NULL && bits != fftBits)
		free(sinTable);
	if ((sinTable = malloc(size * sizeof(float))) == NULL)
		return;
	if (cosTable != NULL && bits != fftBits)
		free(cosTable);
	if ((cosTable = malloc(size * sizeof(float))) == NULL)
		return;
	fftBits = bits;
	fftPoints = 1 << bits;
	MakeTwiddles(fftPoints, sinTable, cosTable);
}

void F_ExitFastFourierTransform(void)
{
	if (sinTable != NULL)
		free(sinTable);
	sinTable = NULL;
	if (cosTable != NULL)
		free(cosTable);
	cosTable = NULL;
}

/* The twiddle factors: sin and cos of -2 pi i / n. */
static void MakeTwiddles(int n, float *sintbl, float *costbl)
{
	int i;
	float t;
	float x;

	t = -2 * M_PI / (float)n;
	for (i = 0; i < n; i++) {
		x = i * t;
		sintbl[i] = sin(x);
		costbl[i] = cos(x);
	}
}

/* Puts the n points of a back in order: the transform leaves point i at the bit reversal of i. */
static void BitReverse(float *a, int bits, int n)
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
