#ifndef DSP_WRITE_H
#define DSP_WRITE_H

#ifdef __cplusplus
extern "C" {
#endif

#define DSP_BUFFER_SIZE 0x24C00

/* The PCM ring buffer between the players and the sound device, and what the level meter shows of it. */
typedef struct {
	unsigned char buffer[DSP_BUFFER_SIZE]; /* 16-bit stereo samples */
	int fd;                        /* the sound device */
	int dinThru;                   /* digital input passed through to the S/PDIF output */
	int exitFlag;                  /* stops the writer thread */
	int blockSize;                 /* bytes of the current write to the device */
	int count;                     /* bytes waiting in the buffer */
	int readPos;
	int writePos;
	int peakL;                     /* level meter, delayed by the device latency */
	int peakR;
	unsigned char *waveL;          /* the rows of the wave or spectrum display */
	unsigned char *waveR;
	int displayMode;               /* DSP_DISPLAY_* bits */
} DSP;

/* The points of a row of the wave or spectrum display. */
#define DSP_WAVE_WIDTH 128

/* What dspWriteBlock computes for the display, bits of DSP.displayMode. */
#define DSP_DISPLAY_PEAK 0x01
#define DSP_DISPLAY_WAVE 0x02
#define DSP_DISPLAY_FFT_LR 0x04
#define DSP_DISPLAY_FFT_MIX 0x08
#define DSP_DISPLAY_ALL 0x0F

/* What dspResetWithFade does with the sound that is about to be played. */
#define DSP_RESET_FADEOUT 1 /* fades it out, and empties the buffer */
#define DSP_RESET_FADEIN 2  /* fades it in, and keeps the buffer */

extern DSP dsp;

void dspResetWithFade(int mode);
void dspReset(void);
int dspGetFree(void);
int dspQueuePcm(unsigned char *data, int size);
int dspInit(int fd);
int dspExit(void);
int dspSetDinThru(int on);
int dspGetQueued(void);
int dspGetBufferSize(void);
int dspIsPlaying(void);
void dspWakeWriter(void);
int dspSetDisplayMode(unsigned int mode);
int dspGetDisplayMode(void);

#ifdef __cplusplus
}
#endif

#endif
