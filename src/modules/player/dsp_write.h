#ifndef DSP_WRITE_H
#define DSP_WRITE_H

#ifdef __cplusplus
extern "C" {
#endif

#define DSP_BUFFER_SIZE 0x24C00

/* The PCM ring buffer between the players and the sound device, and what the level meter shows of it. */
typedef struct {
	/* 0x00000 */ unsigned char buffer[DSP_BUFFER_SIZE]; /* 16-bit stereo samples */
	/* 0x24C00 */ int fd;                        /* the sound device */
	/* 0x24C04 */ int dinThru;                   /* digital input passed through to the S/PDIF output */
	/* 0x24C08 */ int exitFlag;                  /* stops the writer thread */
	/* 0x24C0C */ int transSize;                 /* bytes of the current write to the device */
	/* 0x24C10 */ int count;                     /* bytes waiting in the buffer */
	/* 0x24C14 */ int readPos;
	/* 0x24C18 */ int writePos;
	/* 0x24C1C */ int peakL;                     /* level meter, delayed by the device latency */
	/* 0x24C20 */ int peakR;
	/* 0x24C24 */ unsigned char *top;            /* the buffer itself */
	/* 0x24C28 */ unsigned char *waveL;          /* the rows of the wave or spectrum display */
	/* 0x24C2C */ unsigned char *waveR;
	/* 0x24C30 */ int displayMode;               /* DSP_DISPLAY_* bits */
} DSP; /* size = 0x24C34 */

/* What dspTransBuffer computes for the display, bits of DSP.displayMode. */
#define DSP_DISPLAY_PEAK 0x01
#define DSP_DISPLAY_WAVE 0x02
#define DSP_DISPLAY_FFT_LR 0x04
#define DSP_DISPLAY_FFT_MIX 0x08

/* How dspWriteBufferResetZero empties the buffer. */
#define DSP_RESET_MUTE 1     /* silence the device while it drains */
#define DSP_RESET_FADEOUT 2  /* fade out what is about to be played */
#define DSP_RESET_FADEIN 3   /* fade in what is about to be played, keep the buffer */

extern DSP dsp;

void dspWriteBufferResetZero(int mode);
void dspWriteBufferReset(void);
int dspGetFreeBuffer(void);
int dspWriteBuffer(unsigned char *data, int size);
int dspInit(int fd, int right, int left);
int dspExit(void);
int dspSetDinThru(int on);
int dspPointerDifference(void);
int dspGetBufferSize(void);
int dspGetDspWriteStartFlag(void);
int dspGetDspWriteFlag(void);
void dspCondSignal(void);
int dspSetDisplayMode(unsigned int mode);
int dspGetDisplayMode(void);

#ifdef __cplusplus
}
#endif

#endif
