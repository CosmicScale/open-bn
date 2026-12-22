/*
 * The audio output of the players: a ring buffer of PCM that a thread writes to the sound device, with the peak
 * levels, the wave rows and the spectrum that the level meter draws from what is being played.
 */

#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/soundcard.h>
#include <asm/ps2/sysconf.h>
#include <asm/ps2/sound.h>
#include "dsp_write.h"
#include "fft.h"
#include "cdp_common.h"
#include "hdp_common.h"

/* The console settings of the Linux side, from /dev/ps2sysconf. */
#define PS2SYSCONF_GETLINUXCONF _IOR('s', 0, struct ps2_sysconf)

/* Requests of the PS2 sound driver that the kit's header does not have. */
#define PS2SDCTL_SET_SPDIFMODE _IOW('V', 3, int)
#define PS2SDCTL_CHANGE_THPRI _IO('V', 11) /* the real-time priority of the thread of the driver, 0 for none */

#define PS2SD_SPDIF_DINTHRU 0xff
#define PS2SD_SPDIF_PCM 0x80

/* Samples (16-bit stereo frames) of the fade of dspResetWithFade. */
#define FADEOUT_SAMPLES 4704
#define FADEIN_SAMPLES 128

/* Entries of the peak delay line: the meter shows the peak of the block written that many blocks ago. */
#define LEVEL_DELAY 10

#define SAMPLE_SIZE 4 /* bytes of a 16-bit stereo sample */
#define SAMPLE_RATE 44100
#define DEVICE_FRAGMENTS 0x8000c /* for SNDCTL_DSP_SETFRAGMENT: 8 fragments of 1 << 12 bytes */
#define DEVICE_VOLUME 128 /* of each channel */
#define WRITE_SIZE CD_FRAMESIZE_RAW /* what the writer thread gives the device at a time */

/* What dspMakeFFTData takes the spectrum of. */
#define FFT_LEFT 0
#define FFT_RIGHT 1
#define FFT_MIX 2

/* The rows of the wave display, one per written block. */
#define WAVE_ROWS 10

/* Points of the spectrum display. */
#define FFT_BITS 8
#define FFT_POINTS (1 << FFT_BITS)
#define FFT_SCALE (127.0f / 9.0f) /* from the decimal logarithm of the power to the points of the display */

/* The buffer level that starts the playback. */
#define START_LEVEL (DSP_BUFFER_SIZE / 4 * 3)

#define LOCK_WAIT 10000 /* us, before the writer thread tries again to take the mutex, */
#define LOCK_WAITS 4    /* and up to this many times as long after more tries */

/* The errors of dspInit and dspExit: the setting that the device refused. */
enum {
	DSP_ERR_RESET = -1,
	DSP_ERR_FORMAT = -2,
	DSP_ERR_CHANNELS = -3,
	DSP_ERR_SPEED = -4,
	DSP_ERR_INTMODE = -5,
	DSP_ERR_FRAGMENT = -6,
	DSP_ERR_VOLUME = -8,
	DSP_ERR_PCM_VOLUME = -9,
	DSP_ERR_ALTPCM_VOLUME = -10,
	DSP_ERR_THREAD_PRIORITY = -11,
};

/* The peaks of a block. */
typedef struct {
	short l;
	short r;
} LEVEL;

DSP dsp;

static int playing = 0;
static int writing = 0;
static int pendingBytes = 0; /* bytes written before playback started */
static int waveRow = 0;
static float *fftIn = NULL;
static float *fftRe = NULL;
static float *fftIm = NULL;

static unsigned char waveRowsL[WAVE_ROWS][DSP_WAVE_WIDTH] __attribute__((aligned(64)));
static unsigned char waveRowsR[WAVE_ROWS][DSP_WAVE_WIDTH] __attribute__((aligned(64)));
static pthread_mutex_t dspMutex;
static pthread_cond_t dspWriteCond;
static pthread_cond_t dspReadCond;
static LEVEL levels[LEVEL_DELAY]; /* the peaks of the last blocks, a ring */
static int levelPos = 0;          /* the oldest of them */

static void dspMakeFFTData(short *data, int channel);

/*
 * Sets the S/PDIF output to pass the digital input through, unless the player is exiting, or to carry the PCM. The
 * console settings can turn it off.
 */
static void SetSpdif(void)
{
	struct ps2_sysconf conf;
	int mode = dsp.dinThru && !dsp.exitFlag ? PS2SD_SPDIF_DINTHRU : PS2SD_SPDIF_PCM;
	int fd;

	fd = open("/dev/ps2sysconf", O_RDWR);
	if (fd < 0)
		return;
	ioctl(fd, PS2SYSCONF_GETLINUXCONF, &conf);
	close(fd);
	if (conf.spdif == 0)
		ioctl(dsp.fd, PS2SDCTL_SET_SPDIFMODE, &mode);
}

/* Takes the peaks of the block for the level meter, which shows the ones of LEVEL_DELAY - 1 blocks before. */
static void dspMakePeakData(const short *data, unsigned int size)
{
	int peakL = 0;
	int peakR = 0;
	int level;

	for (size /= SAMPLE_SIZE; size > 0; size--) {
		level = abs(*data++);
		if (peakL < level)
			peakL = level;
		level = abs(*data++);
		if (peakR < level)
			peakR = level;
	}
	levels[levelPos].l = peakL;
	levels[levelPos].r = peakR;
	levelPos = (levelPos + 1) % LEVEL_DELAY;
	dsp.peakL = levels[levelPos].l;
	dsp.peakR = levels[levelPos].r;
}

/*
 * Fills the next row of the wave display with points of each channel taken across the block, the high byte of a sample.
 * The scripts read the rows as packed cells, whose first point is in the high byte.
 */
static void dspMakeWaveData(const unsigned short *data, unsigned int size)
{
	unsigned int step = size / (DSP_WAVE_WIDTH * SAMPLE_SIZE);
	int i, point;

	for (i = 0; i < DSP_WAVE_WIDTH; i++) {
		point = i / 4 * 4 + 3 - i % 4;
		waveRowsL[waveRow][point] = data[0] >> 8;
		waveRowsR[waveRow][point] = data[1] >> 8;
		data += step;
	}
	waveRow = (waveRow + 1) % WAVE_ROWS;
	dsp.waveL = waveRowsL[waveRow];
	dsp.waveR = waveRowsR[waveRow];
}

/* Fades out the count samples at pos of the buffer, the first of them the sample number done of the fade. */
static void FadeOut(int pos, int count, int done)
{
	short *sample = (short *)&dsp.buffer[pos];
	float gain;
	int i;

	for (i = done; i < done + count; i++) {
		gain = (float)(FADEOUT_SAMPLES - 1 - i) / (FADEOUT_SAMPLES - 1);
		sample[0] *= gain;
		sample[1] *= gain;
		sample += 2;
	}
	if (playing)
		write(dsp.fd, &dsp.buffer[pos], count * SAMPLE_SIZE);
}

/* Fades in the samples at pos of the buffer. */
static void FadeIn(int pos)
{
	short *sample = (short *)&dsp.buffer[pos];
	float gain;
	int i;

	for (i = 0; i < FADEIN_SAMPLES; i++) {
		gain = (float)i / (FADEIN_SAMPLES - 1);
		sample[0] *= gain;
		sample[1] *= gain;
		sample += 2;
	}
}

/* Empties the displays. */
static void ClearDisplay(void)
{
	dsp.peakL = 0;
	dsp.peakR = 0;
	memset(levels, 0, sizeof(levels));
	levelPos = 0;
	bzero(waveRowsL, sizeof(waveRowsL));
	bzero(waveRowsR, sizeof(waveRowsR));
	waveRow = 0;
}

/* Interrupts the playback with a fade, DSP_RESET_*. */
void dspResetWithFade(int mode)
{
	int readPos;
	int count; /* the samples up to the end of the buffer */

	pthread_mutex_lock(&dspMutex);
	if (dsp.count > 0) {
		dsp.count = 0;
		if (playing && writing)
			pthread_cond_wait(&dspWriteCond, &dspMutex);
	}
	pthread_mutex_unlock(&dspMutex);
	readPos = dsp.readPos;
	if (mode == DSP_RESET_FADEIN) {
		FadeIn(readPos);
	} else {
		count = (sizeof(dsp.buffer) - readPos) / SAMPLE_SIZE;
		if (count > FADEOUT_SAMPLES) {
			FadeOut(readPos, FADEOUT_SAMPLES, 0);
		} else {
			FadeOut(readPos, count, 0);
			FadeOut(0, FADEOUT_SAMPLES - count, count);
		}
		bzero(dsp.buffer, sizeof(dsp.buffer));
		dsp.writePos = 0;
		pendingBytes = 0;
	}
	pthread_mutex_lock(&dspMutex);
	dsp.readPos = 0;
	pthread_mutex_unlock(&dspMutex);
	playing = 0;
	ClearDisplay();
}

/* Empties the buffer at once. */
void dspReset(void)
{
	pthread_mutex_lock(&dspMutex);
	dsp.count = 0;
	pthread_mutex_unlock(&dspMutex);
	bzero(dsp.buffer, sizeof(dsp.buffer));
	pthread_mutex_lock(&dspMutex);
	dsp.readPos = 0;
	dsp.writePos = 0;
	pthread_mutex_unlock(&dspMutex);
	playing = 0;
	pendingBytes = 0;
	ClearDisplay();
}

int dspGetFree(void)
{
	int count;

	pthread_mutex_lock(&dspMutex);
	count = dsp.count;
	pthread_mutex_unlock(&dspMutex);
	return sizeof(dsp.buffer) - count;
}

/* Writes the next block of the buffer to the device, feeding the displays first. Returns the bytes left. */
static int dspWriteBlock(void)
{
	unsigned char wrapped[WRITE_SIZE];
	unsigned char *block = &dsp.buffer[dsp.readPos];
	int first; /* the bytes of the block up to the end of the buffer */
	int written;

	if (dsp.count <= 0)
		return 0;
	dsp.blockSize = dsp.count > WRITE_SIZE ? WRITE_SIZE : dsp.count;
	if (dsp.displayMode & DSP_DISPLAY_PEAK)
		dspMakePeakData((short *)block, dsp.blockSize);
	if (dsp.displayMode & DSP_DISPLAY_WAVE)
		dspMakeWaveData((unsigned short *)block, dsp.blockSize);
	if (dsp.displayMode & DSP_DISPLAY_FFT_LR) {
		dspMakeFFTData((short *)block, FFT_LEFT);
		dspMakeFFTData((short *)block, FFT_RIGHT);
	}
	if (dsp.displayMode & DSP_DISPLAY_FFT_MIX)
		dspMakeFFTData((short *)block, FFT_MIX);
	first = sizeof(dsp.buffer) - dsp.readPos;
	if (first < dsp.blockSize) {
		memcpy(wrapped, block, first);
		memcpy(wrapped + first, dsp.buffer, dsp.blockSize - first);
		block = wrapped;
	}
	written = write(dsp.fd, block, dsp.blockSize);
	if (written > 0) {
		dsp.count -= written;
		dsp.readPos = (dsp.readPos + written) % sizeof(dsp.buffer);
	}
	return dsp.count;
}

/*
 * Queues size bytes of PCM; the playback starts once the buffer is filled up to START_LEVEL. Returns size, or 0 if they
 * do not fit.
 */
int dspQueuePcm(unsigned char *data, int size)
{
	int readPos, count;
	int first; /* the bytes that go before the end of the buffer */
	int space;

	if (size <= 0)
		return size;
	pthread_mutex_lock(&dspMutex);
	readPos = dsp.readPos;
	count = dsp.count;
	pthread_mutex_unlock(&dspMutex);
	space = readPos - dsp.writePos;
	if (count + size > (int)sizeof(dsp.buffer) || (dsp.writePos + size) % (int)sizeof(dsp.buffer) == readPos
	    || (count != 0 && space > 0 && space < size))
		return 0;
	first = sizeof(dsp.buffer) - dsp.writePos;
	if (first > size)
		first = size;
	memmove(&dsp.buffer[dsp.writePos], data, first);
	memmove(dsp.buffer, data + first, size - first);
	dsp.writePos = (dsp.writePos + size) % sizeof(dsp.buffer);
	if (!playing && dsp.writePos < START_LEVEL) {
		pendingBytes += size;
		return size;
	}
	pthread_mutex_lock(&dspMutex);
	dsp.count += pendingBytes + size;
	if (!playing)
		pthread_cond_signal(&dspReadCond);
	pthread_mutex_unlock(&dspMutex);
	pendingBytes = 0;
	playing = 1;
	return size;
}

static void *dspWriteThread(void *arg)
{
	int waits = 0;
	int rest;

	while (!dsp.exitFlag) {
		if (pthread_mutex_trylock(&dspMutex) != 0) {
			waits = waits % LOCK_WAITS + 1;
			usleep(waits * LOCK_WAIT);
			continue;
		}
		waits = 0;
		if (dsp.count > 0) {
			rest = dspWriteBlock();
			writing = 1;
			hdpWakeForRoom(sizeof(dsp.buffer) - rest);
		} else {
			pthread_mutex_unlock(&dspMutex);
			hdpWakePlayThread();
			pthread_mutex_lock(&dspMutex);
			pthread_cond_signal(&dspWriteCond);
			writing = 0;
			if (dsp.count == 0 && !dsp.exitFlag)
				pthread_cond_wait(&dspReadCond, &dspMutex);
		}
		cdpWakePlayThread();
		pthread_mutex_unlock(&dspMutex);
	}
	return NULL;
}

static pthread_t dspThread = -1;

/* Computes the spectrum of the block for the display: channel is FFT_*. */
static void dspMakeFFTData(short *data, int channel)
{
	unsigned char *row = channel == FFT_RIGHT ? waveRowsR[0] : waveRowsL[0];
	float power;
	int i;

	if (fftIn == NULL)
		return;
	if (channel == FFT_RIGHT)
		data++;
	for (i = 0; i < FFT_POINTS; i++) {
		fftIn[i] = channel == FFT_MIX ? (data[0] + data[1]) * 0.5f : data[0];
		data += 2;
	}
	F_FastFourierTransform(fftIn, fftRe, fftIm);
	for (i = 0; i < FFT_POINTS / 2; i++) {
		power = fftRe[i] * fftRe[i] + fftIm[i] * fftIm[i];
		row[i] = power != 0.0f ? (int)(log10f(power) * FFT_SCALE) : 0;
	}
	if (channel != FFT_RIGHT)
		dsp.waveL = row;
	if (channel != FFT_LEFT)
		dsp.waveR = row;
}

/* Allocates the buffers of the spectrum. Without memory fftIn stays NULL, and there is no spectrum. */
static void AllocFft(void)
{
	fftIn = malloc(3 * FFT_POINTS * sizeof(float));
	if (fftIn != NULL) {
		fftRe = fftIn + FFT_POINTS;
		fftIm = fftRe + FFT_POINTS;
	}
	F_InitFastFourierTransform(FFT_BITS);
}

/* Sets up the sound device: 16-bit stereo at 44.1 kHz. Returns 0, or DSP_ERR_*. */
static int SetUpDevice(void)
{
	int format = AFMT_S16_LE;
	int channels = 2;
	int speed = SAMPLE_RATE;
	int intmode = PS2SD_INTMODE_NORMAL;
	int fragment = DEVICE_FRAGMENTS;
	int volume = DEVICE_VOLUME << 8 | DEVICE_VOLUME;

	if (ioctl(dsp.fd, SNDCTL_DSP_RESET, 0) < 0)
		return DSP_ERR_RESET;
	if (ioctl(dsp.fd, SNDCTL_DSP_SETFMT, &format) < 0)
		return DSP_ERR_FORMAT;
	if (ioctl(dsp.fd, SNDCTL_DSP_CHANNELS, &channels) < 0)
		return DSP_ERR_CHANNELS;
	if (ioctl(dsp.fd, SNDCTL_DSP_SPEED, &speed) < 0)
		return DSP_ERR_SPEED;
	if (ioctl(dsp.fd, PS2SDCTL_SET_INTMODE, &intmode) < 0)
		return DSP_ERR_INTMODE;
	if (ioctl(dsp.fd, SNDCTL_DSP_SETFRAGMENT, &fragment) < 0)
		return DSP_ERR_FRAGMENT;
	if (ioctl(dsp.fd, SOUND_MIXER_WRITE_VOLUME, &volume) < 0)
		return DSP_ERR_VOLUME;
	if (ioctl(dsp.fd, SOUND_MIXER_WRITE_PCM, &volume) < 0)
		return DSP_ERR_PCM_VOLUME;
	if (ioctl(dsp.fd, SOUND_MIXER_WRITE_ALTPCM, &volume) < 0)
		return DSP_ERR_ALTPCM_VOLUME;
	if (ioctl(dsp.fd, PS2SDCTL_CHANGE_THPRI, 1) < 0)
		return DSP_ERR_THREAD_PRIORITY;
	return 0;
}

/* Sets up the sound device fd and starts the writer thread. Returns 0 on success. */
int dspInit(int fd)
{
	struct sched_param param;
	pthread_attr_t attr;
	int ret;

	dsp.exitFlag = 0;
	dsp.fd = fd;
	ret = SetUpDevice();
	if (ret != 0)
		return ret;
	SetSpdif();
	ClearDisplay();
	dsp.waveL = waveRowsL[0];
	dsp.waveR = waveRowsR[0];
	dsp.displayMode = DSP_DISPLAY_WAVE;
	pthread_mutex_init(&dspMutex, NULL);
	pthread_cond_init(&dspWriteCond, NULL);
	pthread_cond_init(&dspReadCond, NULL);
	AllocFft();
	pthread_attr_init(&attr);
	param.sched_priority = 1;
	pthread_attr_setschedparam(&attr, &param);
	return pthread_create(&dspThread, &attr, dspWriteThread, NULL);
}

/* Stops the writer thread. */
int dspExit(void)
{
	if (ioctl(dsp.fd, PS2SDCTL_CHANGE_THPRI, 0) < 0)
		return DSP_ERR_THREAD_PRIORITY;
	dsp.exitFlag = 1;
	SetSpdif();
	dspWakeWriter();
	pthread_join(dspThread, NULL);
	F_ExitFastFourierTransform();
	free(fftIn);
	fftIn = NULL;
	pthread_cond_destroy(&dspWriteCond);
	pthread_cond_destroy(&dspReadCond);
	pthread_mutex_destroy(&dspMutex);
	return 0;
}

int dspSetDinThru(int on)
{
	dsp.dinThru = on != 0;
	SetSpdif();
	return 0;
}

/* Returns the bytes between the read and the write position once the playback has started. */
int dspGetQueued(void)
{
	int queued;

	if (!playing)
		return 0;
	pthread_mutex_lock(&dspMutex);
	queued = dsp.writePos - dsp.readPos;
	pthread_mutex_unlock(&dspMutex);
	return queued > 0 ? queued : queued + DSP_BUFFER_SIZE;
}

int dspGetBufferSize(void)
{
	return sizeof(dsp.buffer);
}

int dspIsPlaying(void)
{
	return playing;
}

void dspWakeWriter(void)
{
	pthread_mutex_lock(&dspMutex);
	pthread_cond_signal(&dspReadCond);
	pthread_mutex_unlock(&dspMutex);
}

/* Sets what is computed for the display, DSP_DISPLAY_* bits. */
int dspSetDisplayMode(unsigned int mode)
{
	dsp.displayMode = mode <= DSP_DISPLAY_ALL ? mode : DSP_DISPLAY_PEAK;
	return dsp.displayMode;
}

int dspGetDisplayMode(void)
{
	return dsp.displayMode;
}
