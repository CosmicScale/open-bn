#ifndef FFT_H
#define FFT_H

void F_FastFourierTransform(float *in, float *re, float *im);
void F_InitFastFourierTransform(int bits);
void F_ExitFastFourierTransform(void);

#endif
