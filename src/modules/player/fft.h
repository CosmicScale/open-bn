#ifndef FFT_H
#define FFT_H

int F_FastFourierTransform(float *in, float *re, float *im);
int I_FastFourierTransform(short *in, int *re, int *im);
int F_InitFastFourierTransform(int bits);
int F_ExitFastFourierTransform(void);
int I_InitFastFourierTransform(int bits);
int I_ExitFastFourierTransform(void);

#endif
