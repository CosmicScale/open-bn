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
#define PS2SDCTL_SET_OUTPUT _IO('V', 11)

#define PS2SD_SPDIF_DINTHRU 0xff
#define PS2SD_SPDIF_PCM 0x80

/* debug trace of the DSP writer, empty in the release build */
#define DSP_DPRINTF(args) do { } while (0)

/* Samples (16-bit stereo frames) of the fade of dspWriteBufferResetZero. */
#define FADEOUT_SAMPLES 4704
#define FADEIN_SAMPLES 128

/* Entries of the peak delay line: the meter shows the peak of the block written that many blocks ago. */
#define LEVEL_DELAY 10

/* The rows of the wave display, one per written block. */
#define WAVE_ROWS 10
#define WAVE_WIDTH 128

/* Points of the spectrum display. */
#define FFT_POINTS 256

typedef struct Level {
	/* 0x00 */ short l;
	/* 0x02 */ short r;
	/* 0x04 */ struct Level *next;
	/* 0x08 */ struct Level *prev;
} Level; /* size = 0x0C */

DSP dsp;

static int sInitVolumeValue = 0;
static int sDspWriteStartFlag = 0;
static int sDspWriteFlag = 0;
static int sDspEffectFlag = 0;
static int siRest = 0; /* bytes written before playback started */
static int nwavecount = 0;
static float *aData = NULL;
static float *aOUT_a_rl = NULL;
static float *aOUT_a_im = NULL;

static unsigned char waveBufLs[WAVE_ROWS][WAVE_WIDTH] __attribute__((aligned(64)));
static unsigned char waveBufRs[WAVE_ROWS][WAVE_WIDTH] __attribute__((aligned(64)));
static pthread_mutex_t dspMutex;
static pthread_cond_t dspWriteCond;
static pthread_cond_t dspReadCond;
static Level levels[LEVEL_DELAY];
static Level *plevelcurrent;

static void dspMakeFFTData(short *data, int size, int channel);

/* Bytes waiting in the buffer; the caller holds dspMutex. */
static inline int dspCount(DSP *d)
{
	return d->count;
}

/* Sets the S/PDIF output to pass the digital input through or to carry the PCM, unless the console settings turn it
 * off. Returns DSP.dinThru, or a negative error. */
static int SetSPDIF(int exiting)
{
	struct ps2_sysconf conf;
	int fd;
	int dinthru;
	int pcm;

	fd = open("/dev/ps2sysconf", O_RDWR);
	if (fd >= 0) {
		ioctl(fd, PS2SYSCONF_GETLINUXCONF, &conf);
		close(fd);
		if (conf.spdif == 0) {
			if (dsp.dinThru == 1 && (dsp.exitFlag == 0 || exiting == 1)) {
				dinthru = PS2SD_SPDIF_DINTHRU;
				if (ioctl(dsp.fd, PS2SDCTL_SET_SPDIFMODE, &dinthru) < 0)
					return -11;
			} else {
				pcm = PS2SD_SPDIF_PCM;
				if (ioctl(dsp.fd, PS2SDCTL_SET_SPDIFMODE, &pcm) < 0)
					return -12;
			}
		}
	}
	return dsp.dinThru;
}

static void dspMakePeakData(short *data, unsigned int size)
{
	int peak[2];
	int level;
	int i;
	Level *p;

	memset(peak, 0, sizeof(peak));
	for (size /= 4; size > 0; size--) {
		level = abs(*data++);
		if (peak[0] < level)
			peak[0] = level;
		level = abs(*data++);
		if (peak[1] < level)
			peak[1] = level;
	}
	p = plevelcurrent;
	for (i = 0; i < LEVEL_DELAY - 1; i++)
		p = p->prev;
	dsp.peakL = p->l;
	dsp.peakR = p->r;
	plevelcurrent->l = peak[0];
	plevelcurrent->r = peak[1];
	plevelcurrent = plevelcurrent->next;
}

/* Fills the next row of the wave display with 128 points of each channel, taken across the block. */
static void dspMakeWaveData(unsigned short *data, unsigned int size)
{
	unsigned int step;
	unsigned char *pl;
	unsigned char *pr;
	int i;

	step = size >> 9;
	pl = waveBufLs[nwavecount];
	pr = waveBufRs[nwavecount];
	for (i = 0; i < WAVE_WIDTH; i += 4) {
		pl[i + 3] = data[0] >> 8;
		pr[i + 3] = data[1] >> 8;
		data += step;
		pl[i + 2] = data[0] >> 8;
		pr[i + 2] = data[1] >> 8;
		data += step;
		pl[i + 1] = data[0] >> 8;
		pr[i + 1] = data[1] >> 8;
		data += step;
		pl[i] = data[0] >> 8;
		pr[i] = data[1] >> 8;
	}
	nwavecount++;
	dsp.waveL = waveBufLs[nwavecount % WAVE_ROWS];
	dsp.waveR = waveBufRs[nwavecount % WAVE_ROWS];
	if (nwavecount >= WAVE_ROWS)
		nwavecount = 0;
}

void dspWriteBufferResetZero(int mode)
{
	short *l;
	short *r;
	int readPos;
	int n;
	int i;
	int volume;
	float gain;

	pthread_mutex_lock(&dspMutex);
	if (dsp.count > 0) {
		dsp.count = 0;
		if (sDspWriteStartFlag != 0 && sDspWriteFlag != 0)
			pthread_cond_wait(&dspWriteCond, &dspMutex);
	}
	pthread_mutex_unlock(&dspMutex);
	readPos = dsp.readPos;
	if (mode == DSP_RESET_FADEOUT) {
		l = (short *)&dsp.buffer[readPos];
		r = (short *)&dsp.buffer[readPos + 2];
		if (readPos < sizeof(dsp.buffer) - FADEOUT_SAMPLES * 4) {
			for (i = 0; i < FADEOUT_SAMPLES; i++) {
				gain = (float)(FADEOUT_SAMPLES - 1 - i) / (FADEOUT_SAMPLES - 1);
				*l = *l * gain;
				*r = *r * gain;
				l += 2;
				r += 2;
			}
			if (sDspWriteStartFlag != 0)
				write(dsp.fd, &dsp.buffer[readPos], FADEOUT_SAMPLES * 4);
		} else {
			n = (sizeof(dsp.buffer) - readPos) / 4;
			for (i = 0; i < n; i++) {
				gain = (float)(FADEOUT_SAMPLES - 1 - i) / (FADEOUT_SAMPLES - 1);
				*l = *l * gain;
				*r = *r * gain;
				l += 2;
				r += 2;
			}
			if (sDspWriteStartFlag != 0)
				write(dsp.fd, &dsp.buffer[readPos], n * 4);
			l = (short *)&dsp.buffer[0];
			r = (short *)&dsp.buffer[2];
			for (i = n; i < FADEOUT_SAMPLES; i++) {
				gain = (float)(FADEOUT_SAMPLES - 1 - i) / (FADEOUT_SAMPLES - 1);
				*l = *l * gain;
				*r = *r * gain;
				l += 2;
				r += 2;
			}
			if (sDspWriteStartFlag != 0)
				write(dsp.fd, dsp.buffer, (FADEOUT_SAMPLES - n) * 4);
		}
	} else if (mode == DSP_RESET_MUTE) {
		DSP_DPRINTF(("dspWriteBufferResetZero: mute\n"));
		volume = 0;
		bzero(dsp.buffer, sizeof(dsp.buffer));
		ioctl(dsp.fd, SOUND_MIXER_WRITE_PCM, &volume);
		ioctl(dsp.fd, SOUND_MIXER_WRITE_ALTPCM, &volume);
		write(dsp.fd, dsp.buffer, 0x8000);
		ioctl(dsp.fd, SOUND_MIXER_WRITE_PCM, &sInitVolumeValue);
		ioctl(dsp.fd, SOUND_MIXER_WRITE_ALTPCM, &sInitVolumeValue);
	} else if (mode == DSP_RESET_FADEIN) {
		l = (short *)&dsp.buffer[readPos];
		r = (short *)&dsp.buffer[readPos + 2];
		for (i = 0; i < FADEIN_SAMPLES; i++) {
			gain = (float)i / (FADEIN_SAMPLES - 1);
			*l = *l * gain;
			*r = *r * gain;
			l += 2;
			r += 2;
		}
	}
	if (mode != DSP_RESET_FADEIN) {
		bzero(dsp.buffer, sizeof(dsp.buffer));
		dsp.writePos = 0;
		siRest = 0;
	}
	pthread_mutex_lock(&dspMutex);
	dsp.readPos = 0;
	pthread_mutex_unlock(&dspMutex);
	dsp.peakL = 0;
	dsp.peakR = 0;
	sDspWriteStartFlag = 0;
	for (i = 0; i < LEVEL_DELAY; i++) {
		levels[i].l = levels[i].r = 0;
	}
	plevelcurrent = levels;
	bzero(waveBufLs, sizeof(waveBufLs));
	bzero(waveBufRs, sizeof(waveBufRs));
	nwavecount = 0;
}

void dspWriteBufferReset(void)
{
	pthread_mutex_lock(&dspMutex);
	dsp.count = 0;
	pthread_mutex_unlock(&dspMutex);
	bzero(dsp.buffer, sizeof(dsp.buffer));
	pthread_mutex_lock(&dspMutex);
	dsp.readPos = 0;
	dsp.writePos = 0;
	pthread_mutex_unlock(&dspMutex);
	dsp.peakL = 0;
	dsp.peakR = 0;
	bzero(waveBufLs, sizeof(waveBufLs));
	bzero(waveBufRs, sizeof(waveBufRs));
	nwavecount = 0;
	sDspWriteStartFlag = 0;
	siRest = 0;
}

int dspGetFreeBuffer(void)
{
	int count;

	pthread_mutex_lock(&dspMutex);
	count = dsp.count;
	pthread_mutex_unlock(&dspMutex);
	return sizeof(dsp.buffer) - count;
}

/* Writes the next block of the buffer to the device, feeding the displays first. Returns the bytes left. */
static int dspTransBuffer(void)
{
	unsigned char block[2352];
	unsigned int end;
	unsigned int first;
	int written;

	if (dsp.count <= 0)
		return 0;
	dsp.transSize = dsp.count > 2352 ? 2352 : dsp.count;
	if (dsp.displayMode & DSP_DISPLAY_PEAK)
		dspMakePeakData((short *)&dsp.buffer[dsp.readPos], dsp.transSize);
	if (dsp.displayMode & DSP_DISPLAY_WAVE)
		dspMakeWaveData((unsigned short *)&dsp.buffer[dsp.readPos], dsp.transSize);
	if (dsp.displayMode & DSP_DISPLAY_FFT_LR) {
		dspMakeFFTData((short *)&dsp.buffer[dsp.readPos], dsp.transSize, 0);
		dspMakeFFTData((short *)&dsp.buffer[dsp.readPos], dsp.transSize, 1);
	}
	if (dsp.displayMode & DSP_DISPLAY_FFT_MIX)
		dspMakeFFTData((short *)&dsp.buffer[dsp.readPos], dsp.transSize, 2);
	end = dsp.readPos + dsp.transSize;
	if (end > sizeof(dsp.buffer)) {
		first = sizeof(dsp.buffer) - dsp.readPos;
		memcpy(block, &dsp.buffer[dsp.readPos], first);
		memcpy(block + first, dsp.buffer, end - sizeof(dsp.buffer));
		written = write(dsp.fd, block, dsp.transSize);
		if (written != dsp.transSize) {
			if (written > 0) {
				dsp.count -= written;
				dsp.readPos = (dsp.readPos + written) % sizeof(dsp.buffer);
			}
			return dsp.count;
		}
	} else {
		written = write(dsp.fd, &dsp.buffer[dsp.readPos], dsp.transSize);
		if (written != dsp.transSize) {
			if (written > 0) {
				dsp.count -= written;
				dsp.readPos = (dsp.readPos + written) % sizeof(dsp.buffer);
			}
			return dsp.count;
		}
	}
	dsp.count -= dsp.transSize;
	dsp.readPos = (dsp.readPos + dsp.transSize) % sizeof(dsp.buffer);
	return dsp.count;
}

/* Queues size bytes of PCM; playback starts once the buffer is three quarters full. Returns the bytes queued, 0
 * if they do not fit. */
int dspWriteBuffer(unsigned char *data, int size)
{
	int readPos;
	int count;
	int writePos;
	unsigned int end;
	unsigned int wrapped;
	int space;

	if (size > 0) {
		pthread_mutex_lock(&dspMutex);
		readPos = dsp.readPos;
		count = dsp.count;
		pthread_mutex_unlock(&dspMutex);
		if (count + size > sizeof(dsp.buffer))
			return 0;
		writePos = dsp.writePos;
		end = writePos + size;
		if (end % sizeof(dsp.buffer) == readPos)
			return 0;
		wrapped = end % sizeof(dsp.buffer);
		if (end < sizeof(dsp.buffer)) {
			space = readPos - writePos;
			if (space > 0 && space < size && count != 0)
				return 0;
			memmove(&dsp.buffer[dsp.writePos], data, size);
			dsp.writePos += size;
		} else {
			space = (int)&dsp.buffer[readPos];
			space -= writePos; /* NOTE: bug: the address, not the offset */
			if (space > 0 && space < size && count != 0)
				return 0;
			memmove(&dsp.buffer[dsp.writePos], data, size - wrapped);
			memmove(dsp.buffer, data + (size - wrapped), wrapped);
			dsp.writePos = wrapped;
		}
		if (sDspWriteStartFlag == 0) {
			if (dsp.writePos >= sizeof(dsp.buffer) * 3 / 4) {
				pthread_mutex_lock(&dspMutex);
				dsp.count += siRest + size;
				pthread_cond_signal(&dspReadCond);
				pthread_mutex_unlock(&dspMutex);
				siRest = 0;
				sDspWriteStartFlag = 1;
			} else {
				siRest += size;
			}
		} else {
			pthread_mutex_lock(&dspMutex);
			dsp.count += size;
			pthread_mutex_unlock(&dspMutex);
		}
	}
	return size;
}

static void *dspWriteThread(void *arg)
{
	int wait;
	int rest;

	wait = 1;
	while (dsp.exitFlag == 0) {
		if (pthread_mutex_trylock(&dspMutex) == 0) {
			wait = 1;
			if (dspCount(&dsp) > 0) {
				rest = dspTransBuffer();
				sDspWriteFlag = 1;
				hdpWriteCondWait(sizeof(dsp.buffer) - rest);
			} else {
				pthread_mutex_unlock(&dspMutex);
				hdpStatusCondWait();
				pthread_mutex_lock(&dspMutex);
				pthread_cond_signal(&dspWriteCond);
				sDspWriteFlag = 0;
				pthread_cond_wait(&dspReadCond, &dspMutex);
			}
			cdpStatusCondWait();
			pthread_mutex_unlock(&dspMutex);
		} else {
			usleep(wait * 10000);
			wait++;
			if (wait >= 5)
				wait = 1;
		}
	}
	return NULL;
}

static pthread_t dspThread = -1;

/* Computes the spectrum of the block for the display: channel 0 left, 1 right, 2 both mixed. */
static void dspMakeFFTData(short *data, int size, int channel)
{
	int i;
	int n = FFT_POINTS;
	float power;

	if (aData == NULL || aOUT_a_rl == NULL || aOUT_a_im == NULL)
		return;
	if (channel != 1)
		data += channel;
	for (i = 0; i < n; i++) {
		if (channel != 2)
			aData[i] = data[0];
		else
			aData[i] = (data[0] + data[1]) * 0.5f;
		data += 2;
	}
	F_FastFourierTransform(aData, aOUT_a_rl, aOUT_a_im);
	for (i = 0; i < n / 2; i++) {
		power = aOUT_a_rl[i] * aOUT_a_rl[i] + aOUT_a_im[i] * aOUT_a_im[i];
		if (power != 0.0f)
			aData[i] = log10f(power) * (127.0f / 9.0f);
		else
			aData[i] = 0;
		waveBufLs[0][i] = (int)aData[i];
	}
	if (channel == 2) {
		dsp.waveL = waveBufLs[0];
		dsp.waveR = waveBufLs[0];
	} else if (channel == 0) {
		dsp.waveL = waveBufLs[0];
	} else {
		dsp.waveR = waveBufLs[0];
	}
}

/* Sets up the sound device (16-bit stereo at 44.1 kHz) and starts the writer thread. */
int dspInit(int fd, int right, int left)
{
	pthread_attr_t attr;
	int format;
	int channels;
	int speed;
	int intmode;
	int fragment;
	int volume;
	struct sched_param param;
	int i;

	speed = 44100;
	format = AFMT_S16_LE;
	channels = 2;
	dsp.exitFlag = 0;
	dsp.fd = fd;
	dsp.top = dsp.buffer;
	if (ioctl(fd, SNDCTL_DSP_RESET, 0) < 0)
		return -1;
	if (ioctl(dsp.fd, SNDCTL_DSP_SETFMT, &format) < 0)
		return -2;
	if (ioctl(dsp.fd, SNDCTL_DSP_CHANNELS, &channels) < 0)
		return -3;
	if (ioctl(dsp.fd, SNDCTL_DSP_SPEED, &speed) < 0)
		return -4;
	intmode = PS2SD_INTMODE_NORMAL;
	if (ioctl(dsp.fd, PS2SDCTL_SET_INTMODE, &intmode) < 0)
		return -5;
	fragment = 0x8000c; /* 8 fragments of 4 KB */
	if (ioctl(dsp.fd, SNDCTL_DSP_SETFRAGMENT, &fragment) < 0)
		return -6;
	volume = (right << 8) | left;
	sInitVolumeValue = volume;
	if (ioctl(dsp.fd, SOUND_MIXER_WRITE_VOLUME, &volume) < 0)
		return -8;
	if (ioctl(dsp.fd, SOUND_MIXER_WRITE_PCM, &volume) < 0)
		return -9;
	if (ioctl(dsp.fd, SOUND_MIXER_WRITE_ALTPCM, &volume) < 0)
		return -10;
	if (ioctl(dsp.fd, PS2SDCTL_SET_OUTPUT, 1) < 0)
		return -11;
	SetSPDIF(0);
	for (i = 0; i < LEVEL_DELAY; i++) {
		levels[i].l = levels[i].r = 0;
		if (i == 0) {
			levels[0].next = &levels[1];
			levels[0].prev = &levels[LEVEL_DELAY - 1];
		} else if (i == LEVEL_DELAY - 1) {
			levels[LEVEL_DELAY - 1].next = &levels[0];
			levels[LEVEL_DELAY - 1].prev = &levels[LEVEL_DELAY - 2];
		} else {
			levels[i].next = &levels[i + 1];
			levels[i].prev = &levels[i - 1];
		}
	}
	plevelcurrent = levels;
	dsp.waveL = waveBufRs[0];
	dsp.waveR = waveBufRs[0];
	dsp.displayMode = DSP_DISPLAY_WAVE;
	nwavecount = 0;
	pthread_mutex_init(&dspMutex, NULL);
	pthread_cond_init(&dspWriteCond, NULL);
	pthread_cond_init(&dspReadCond, NULL);
	aData = malloc(FFT_POINTS * sizeof(float));
	aOUT_a_rl = malloc(FFT_POINTS * sizeof(float));
	aOUT_a_im = malloc(FFT_POINTS * sizeof(float));
	if (aData == NULL || aOUT_a_rl == NULL || aOUT_a_im == NULL) {
		if (aData != NULL)
			free(aData);
		if (aOUT_a_rl != NULL)
			free(aOUT_a_rl);
		if (aOUT_a_im != NULL)
			free(aOUT_a_im);
		aData = NULL;
		aOUT_a_rl = NULL;
		aOUT_a_im = NULL;
	}
	F_InitFastFourierTransform(8);
	pthread_attr_init(&attr);
	param.sched_priority = 1;
	pthread_attr_setschedparam(&attr, &param);
	return pthread_create(&dspThread, &attr, dspWriteThread, NULL);
}

int dspExit(void)
{
	void *result;

	if (ioctl(dsp.fd, PS2SDCTL_SET_OUTPUT, 0) < 0)
		return -2;
	dsp.exitFlag = 1;
	SetSPDIF(0);
	sDspEffectFlag = 1;
	pthread_mutex_lock(&dspMutex);
	pthread_cond_signal(&dspReadCond);
	pthread_mutex_unlock(&dspMutex);
	F_ExitFastFourierTransform();
	if (aData != NULL)
		free(aData);
	if (aOUT_a_rl != NULL)
		free(aOUT_a_rl);
	if (aOUT_a_im != NULL)
		free(aOUT_a_im);
	aData = NULL;
	aOUT_a_rl = NULL;
	aOUT_a_im = NULL;
	pthread_join(dspThread, &result);
	pthread_cond_destroy(&dspWriteCond);
	pthread_cond_destroy(&dspReadCond);
	pthread_mutex_destroy(&dspMutex);
	return (int)result;
}

int dspSetDinThru(int on)
{
	dsp.dinThru = on != 0;
	SetSPDIF(1);
	return 0;
}

/* Returns the bytes between the read and the write position once playback has started. */
int dspPointerDifference(void)
{
	int readPos;
	int writePos;
	int behind;

	pthread_mutex_lock(&dspMutex);
	readPos = dsp.readPos;
	writePos = dsp.writePos;
	pthread_mutex_unlock(&dspMutex);
	if (sDspWriteStartFlag == 1) {
		if (readPos < writePos)
			return writePos - readPos;
		else {
			behind = readPos - DSP_BUFFER_SIZE; /* the read position one lap back */
			return writePos - behind;
		}
	}
	return 0;
}

int dspGetBufferSize(void)
{
	return sizeof(dsp.buffer);
}

int dspGetDspWriteStartFlag(void)
{
	return sDspWriteStartFlag;
}

int dspGetDspWriteFlag(void)
{
	int flag;

	pthread_mutex_lock(&dspMutex);
	flag = sDspWriteFlag;
	pthread_mutex_unlock(&dspMutex);
	return flag;
}

void dspCondSignal(void)
{
	pthread_mutex_lock(&dspMutex);
	pthread_cond_signal(&dspReadCond);
	pthread_mutex_unlock(&dspMutex);
}

int dspSetDisplayMode(unsigned int mode)
{
	if (mode < 16)
		dsp.displayMode = mode;
	else
		dsp.displayMode = DSP_DISPLAY_PEAK;
	return dsp.displayMode;
}

int dspGetDisplayMode(void)
{
	return dsp.displayMode;
}
