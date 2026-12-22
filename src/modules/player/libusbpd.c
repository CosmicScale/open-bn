/*
 * The portable devices on USB and the OpenMG glue of the player. The device is found in /proc/bus/usb/devices and
 * opened through the usbpd driver (/dev/usbpd, /dev/usbpd1 ...); only Net MD recorders are handled. The OpenMG core
 * (tc_*) does the conversions between PCM and ATRAC3 (MQT files), the check-out of a track to the device and the
 * check-in of the device tracks; the tracks checked out are kept in the table scei_jukebox_pd of the database.
 */

#include <fcntl.h>
#include <malloc.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include "modules/player/hdp_common.h"
#include "modules/player/libdatabase.h"
#include "modules/player/libusbpd.h"
#include "modules/player/MDGroup.h"
#include "modules/player/sonyusb.h"
#include "modules/player/tcore/tc_get_contents_info.h"
#include "modules/player/tcore/tc_import.h"
#include "modules/player/tcore/tc_pd.h"
#include "modules/player/tcore/tc_netmd_get_info.h"
#include "modules/player/tcore/tc_play.h"

/* pd_type.type when no device is open. */
#define PD_NONE -1

/* The Net MD recorders in /proc/bus/usb/devices that need their own handling (machinedepend). */
#define USB_VENDOR_SONY 0x054C
#define USB_VENDOR_KENWOOD 0x0B28
#define USB_PRODUCT_SONY_NETMD 0x0080
#define USB_PRODUCT_KENWOOD_NETMD 0x1004
#define PD_MACHINE_OTHER 0
#define PD_MACHINE_SONY 1
#define PD_MACHINE_KENWOOD 2

/* What the usbpd driver answers to SONYUSB_IOCTL_GET_DESCRIPTOR: the device descriptor, then the device number. */
#define USB_DT_DEVICE_SIZE 18

/* The flags of ScanPD. */
#define SCANPD_PROTECTED 2 /* accept a write-protected disc */
#define SCANPD_NO_NEXT 4   /* without a disc, fail with -4 instead of looking for the next device */

static char *tmphalftitle = NULL; /* the half-width title made by CheckoutToPDStart */
static int initflag = 0;          /* the OpenMG core is initialized */
static int loginflag = 0;         /* logged in to the Net MD */
static int pd_oldstatus = 0;      /* the last device had a disc */

static tc_import_context_t import_context;
static tc_mqt_context_t mqt_context;
static struct tc_play_context *play_context;
static tc_checkout_context_t checkout_context;
static tc_pd_t pd_type;
static int cfd;      /* the PCM file being converted */
static int PROCSIZE; /* the bytes converted in one step */
static unsigned char sdev_dat[512];
static char current_fname[1025]; /* the MQT file being converted or checked out */
static char current_urname[1025];
static int prevtracks; /* the tracks of the device before the check-out */
int machinedepend;     /* PD_MACHINE_*: the recorder needs its own handling */

static int sighandle_openmg(int sig)
{
	OpenMGFin();
	signal(sig, SIG_IGN);
	signal(sig, (void (*)(int))sighandle_openmg);
	return 0;
}

static int ThreadPriority(int policy)
{
	struct sched_param param;

	if (policy == SCHED_RR)
		param.sched_priority = 1;
	else
		param.sched_priority = 0;
	return pthread_setschedparam(pthread_self(), policy, &param);
}

int GetPDtype(void)
{
	return pd_type.type;
}

static int ClosePD(void)
{
	if (pd_type.fd >= 0) {
		if (pd_type.type == TC_PD_NETMD && machinedepend != PD_MACHINE_SONY) {
			NetMDExclusiveLogIn(pd_type.fd, 0);
			loginflag = 0;
		}
		close(pd_type.fd);
	}
	pd_type.fd = -1;
	pd_type.type = PD_NONE;
	return 0;
}

/*
 * Finds the index-th Net MD in /proc/bus/usb/devices and opens its usbpd device; flags are SCANPD_*.
 */
int ScanPD(int index, int flags)
{
	char line[1024];
	char devname[128];
	unsigned char info[208];
	int devnum;
	int vendor, product;
	int sony_vendor;
	int pd_devnum; /* the device number the driver gives after the device descriptor */
	int protect;
	FILE *fp;
	int found, count, discs, i, j;
	int err = 0;

	fp = fopen("/proc/bus/usb/devices", "rb");
	found = 0;
	count = 0;
	product = 0;
	if (pd_type.fd > 0) {
		close(pd_type.fd);
		pd_type.fd = -1;
		pd_type.type = PD_NONE;
	}
	sony_vendor = USB_VENDOR_SONY;
	if (fp == NULL)
		return -1;
	do {
		if (fgets(line, sizeof(line), fp) == NULL)
			break;
		if (err) {

			fclose(fp);
			return -1;
		}
		if (strncmp("T:", line, 2) == 0)
			sscanf(line + 46, "%3x Spd=", &devnum);
		else if (strncmp("P:", line, 2) == 0)
			sscanf(line, "P:  Vendor=%x ProdID=%x", &vendor, &product);
		else if (strncmp("S:  Product=Net MD", line, 18) == 0) {
			pd_type.type = TC_PD_NETMD;
			if (product == USB_PRODUCT_SONY_NETMD && vendor == sony_vendor)
				machinedepend = PD_MACHINE_SONY;
			else if (product == USB_PRODUCT_KENWOOD_NETMD && vendor == USB_VENDOR_KENWOOD)
				machinedepend = PD_MACHINE_KENWOOD;
			else
				machinedepend = PD_MACHINE_OTHER;
			if (count >= index)
				found = 1;
			else
				count++;
		}
	} while (!found);
	fclose(fp);
	if (pd_type.type == PD_NONE) {
		loginflag = 0;
		return -1;
	}
	/* the device number was read as hexadecimal */
	devnum = devnum / 16 * 10 + devnum % 16;
	if (pd_type.type != TC_PD_MSWM) {
		memcpy(devname, "/dev/usbpd", strlen("/dev/usbpd") + 1);
		for (i = index; i < SONYUSB_MAX_DEVICES; i++) {
			if (i != 0)
				sprintf(devname, "/dev/usbpd%d", i);
			pd_type.fd = open(devname, O_RDWR);
			if (pd_type.fd < 0)
				continue;
			ioctl(pd_type.fd, SONYUSB_IOCTL_GET_DESCRIPTOR, info);
			memcpy(&pd_devnum, info + USB_DT_DEVICE_SIZE, sizeof(pd_devnum));
			if (pd_devnum == devnum) {
				for (j = 0; j <= 25; j++)
					;
				if (pd_type.type != TC_PD_NETMD)
					break;
				discs = NetMDGetDiscCount(pd_type.fd);
				NetMDWriteProtected(pd_type.fd, &protect);
				if (protect == 1 && !(flags & SCANPD_PROTECTED))
					discs = 0;
				if (discs == 0) {
					pd_oldstatus = 0;
					if (loginflag) {
						NetMDExclusiveLogIn(pd_type.fd, 0);
						loginflag = 0;
					}
					if (flags & SCANPD_NO_NEXT)
						return -4;
					if (ScanPD(index + 1, flags) != 0)
						break;
					close(pd_type.fd);
					pd_type.fd = 0;
					return 0;
				}
				if (discs < 0) {
					if (pd_oldstatus == 0)
						return -1;
					if (pd_oldstatus != 1)
						break;
					return -8;
				}
				pd_oldstatus = 1;
				if (loginflag)
					break;
				if (NetMDPower(pd_type.fd, 1, 0) == 1)
					NetMDPower(pd_type.fd, 1, 1);
				NetMDExclusiveLogIn(pd_type.fd, 12);
				loginflag = 1;
				break;
			}
			close(pd_type.fd);
		}
	}
	return found ? 0 : -1;
}

/* Loads the usbpd driver and initializes the OpenMG core, setting it up again when its data are missing or broken. */
int OpenMGInit(void)
{
	struct stat etc;
	struct stat lib;
	struct timeval tv;
	char name[128];
	char buf[512];
	int status;
	int ret = 0;
	int setup = 0;
	pid_t pid;
	int etcret, libret;
	FILE *fp, *src, *dst;
	size_t n;

	machinedepend = PD_MACHINE_OTHER;
	pid = fork();
	if (pid == 0)
		execl("/sbin/modprobe", "/sbin/modprobe", "usbpd", NULL);
	waitpid(pid, &status, 0);
	pd_type.fd = -1;
	pd_type.type = PD_NONE;
	etcret = stat("/opt1/MusicCh/openmg/etc", &etc);
	libret = stat("/opt1/MusicCh/openmg/lib", &lib);
	if (database_init() != 0 || !S_ISDIR(etc.st_mode) || etcret == -1 || !S_ISDIR(lib.st_mode) || libret == -1) {
		ret = tc_setup("/opt0/bn/openmg/ripping.tur");
		setup = 1;
		if (ret != 0)
			return ret;
		creat("/opt1/MusicCh/.init", 0666);
		sync();
	}
	loginflag = 0;
	if (!initflag) {
		ret = tc_init();
		if (ret != 0) {
			tc_fin();
			if (tc_restore() == TC_ERR_SYSTEM_DATA) {
				/* the system data are broken: start again from the initial ones */
				fp = fopen("/opt1/MusicCh/.init", "rb");
				if (fp != NULL) {
					gettimeofday(&tv, NULL);
					srandom(tv.tv_sec + tv.tv_usec);
					sprintf(name, "/opt1/MusicCh/openmg.%u", random());
					rename("/opt1/MusicCh/openmg", name);
					mkdir("/opt1/MusicCh/openmg", 0755);
					mkdir("/opt1/MusicCh/openmg/ocm", 0755);
					src = fopen("/opt0/bn/openmg/ocm/LG_init.ocm", "rb");
					dst = fopen("/opt1/MusicCh/openmg/ocm/LG_init.ocm", "wb");
					do {
						n = fread(buf, 1, sizeof(buf), src);
						fwrite(buf, 1, n, dst);
					} while (n == sizeof(buf));
					fclose(src);
					fclose(dst);
					ret = tc_setup("/opt0/bn/openmg/ripping.tur");
					if (ret != 0)
						return ret;
					fclose(fopen("/opt1/MusicCh/.init", "wb"));
					sync();
				} else {
					fclose(fp);
					return TC_ERR_SYSTEM_DATA;
				}
			}
			ret = tc_init();
		}
		if (setup) {
			tc_fin();
			tc_init();
		}
		initflag = 1;
	}
	bzero(current_fname, sizeof(current_fname));
	bzero(current_urname, sizeof(current_urname));
	sync();
	return ret;
}

int OpenMGFin(void)
{
	int ret = 0;

	if (initflag)
		ret = tc_fin();
	initflag = 0;
	ClosePD();
	database_close();
	if (tmphalftitle != NULL)
		free(tmphalftitle);
	tmphalftitle = NULL;
	return ret;
}

/* Finds the first ATRAC3 audio track of an MQT file. */
static int FindATRAC3Track(tc_mqt_context_t context, unsigned int *track)
{
	tc_mqt_track_info_t info;
	unsigned int ntracks;
	unsigned int i;

	tc_get_ntracks(context, &ntracks);
	for (i = 0; i < ntracks; i++) {
		tc_get_track_info(context, i, &info);
		if (info.media_data == TC_TRACK_MEDIA_DATA_AUDIO && info.codec == TC_TRACK_CODEC_AT3) {
			*track = i;
			break;
		}
	}
	return i == ntracks ? TC_ERR_MQT_TRACK_MEDIA_DATA_UNKNOWN : TC_OK;
}

/* Starts the check-out of the MQT file path to the Net MD; total gets the bytes to transfer. */
int CheckoutToPDStart(char *path, char *usageRule, PD_TRACK_NAME *name, PD_CHECKOUT_INFO *work, void *id,
    unsigned int *total)
{
	tc_right_status_t right;
	tc_at3_info_t audio;
	unsigned int track;
	int protect;
	int ret;
	int space;

	ret = tc_init_mqt_context(path, &mqt_context);
	if (ret != 0)
		return ret;
	ret = FindATRAC3Track(mqt_context, &track);
	if (ret != 0)
		goto fin_mqt;
	ret = tc_get_right_status_by_context(mqt_context, track, usageRule, &right);
	if (ret != 0)
		goto fin_mqt;
	ScanPD(0, SCANPD_PROTECTED);
	if (pd_type.fd < 0)
		return TC_ERR_DEVICE_IO;
	if (pd_type.type != TC_PD_NETMD) {
		ret = TC_ERR_DEVICE_IO;
		goto fin_mqt;
	}
	protect = 0;
	NetMDWriteProtected(pd_type.fd, &protect);
	if (protect != 0) {
		ret = -407;
		goto fin_mqt;
	}
	if (tmphalftitle != NULL)
		free(tmphalftitle);
	if (name->half_title == NULL && name->title != NULL) {
		tmphalftitle = malloc(strlen(name->title) + 1);
		bzero(tmphalftitle, strlen(name->title) + 1);
		if (tmphalftitle == NULL)
			return TC_ERR_OUT_OF_MEM;
		GetHalfString(tmphalftitle, name->title);
		name->half_title = tmphalftitle;
	}
	space = PDGetFreeArea(0);
	if (space < 0) {
		ret = TC_ERR_DEVICE_IO;
		goto fin_mqt;
	}
	if (pd_type.type == TC_PD_NETMD) {
		if (right.allow_checkout_netmd != 1)
			goto fin_mqt;
		prevtracks = NetMDFileCount(pd_type.fd);
	}
	if (right.checkout_remaining_times == 0) {
		ret = TC_ERR_RIGHT_CONDITION;
		goto fin_mqt;
	}
	*total = 0;
	if (pd_type.type == TC_PD_NETMD)
		NetMDExclusiveLogIn(pd_type.fd, 12);
	ret = tc_checkout_init_context(mqt_context, track, usageRule, &pd_type, name, &checkout_context, total);
	if (ret == TC_ERR_DEVICE_OUT_OF_SPACE)
		ret = *total > space ? TC_ERR_DEVICE_OUT_OF_SPACE : TC_ERR_DEVICE_IO;
	if (ret != 0)
		goto fin_mqt;
	if (*total > space)
		ret = TC_ERR_DEVICE_OUT_OF_SPACE;
	else {
		/* about the ATRAC3 frames (1024 samples, 23 ms) in 16 KB at each bit rate */
		int frames[8] = { 169, 119, 84, 59, 53, 42, 38, 31 };

		ret = tc_get_audio_info(mqt_context, track, &audio);
		if (ret != 0)
			goto fin_checkout;
		if (audio.bitrate > 8) { /* NOTE: bug: lets 8 through, past the end of frames */
			ret = TC_ERR_DEVICE_UNSUPPORTED_BITRATE;
			goto fin_checkout;
		}
		if ((*total >> 14) * frames[audio.bitrate] < 44) {
			/* shorter than about a second */
			ret = -405;
			goto fin_checkout;
		}
		if (path[0] != '/') {
			getcwd(current_fname, 1024);
			if (strlen(current_fname) >= 1024)
				goto fin_checkout;
			strcat(current_fname, "/");
			if (strlen(current_fname) - strlen(path) > 1024)
				goto fin_checkout;
			strcat(current_fname, path);
		} else
			strncpy(current_fname, path, 1024);
		strncpy(current_urname, usageRule, 1024);
		return 0;
	}
fin_checkout:
	tc_checkout_fin_context(checkout_context, work, id);
fin_mqt:
	tc_fin_mqt_context(mqt_context);
	return ret;
}

int CheckoutToPDProgress(PD_CHECKOUT_INFO *work, void *id, unsigned int *step)
{
	if (pd_type.fd < 0) {
		tc_fin_mqt_context(mqt_context);
		return TC_ERR_DEVICE_IO;
	}
	return tc_checkout_progress(checkout_context, step);
}

/* Ends the check-out; unless cancel, records the track in the table of the device tracks. */
int CheckoutToPDEnd(PD_CHECKOUT_INFO *work, PD_TRACK_NAME *name, void *id, int cancel)
{
	unsigned char info[64];
	char values[2304];
	char where[1152];
	int i = 0;
	int ret;

	if (pd_type.fd < 0)
		goto error;
	tc_checkout_get_checkout_info(checkout_context, info);
	ret = tc_checkout_fin_context(checkout_context, work, id);
	if (machinedepend == PD_MACHINE_KENWOOD && ret == TC_ERR_DEVICE_IO) {
		/* this recorder reports an error: wait for the new track */
		for (ret = 0; prevtracks + 1 != NetMDFileCount(pd_type.fd); i++) {
			usleep(100);
			if (i > 1000)
				goto error;
		}
		NetMDGetHashID(pd_type.fd, prevtracks + 1, work->hashid);
	}
	if (ret != 0)
		goto fin;
	if (cancel) {
		if (pd_type.type == TC_PD_NETMD) {
			for (i = 0; prevtracks != NetMDFileCount(pd_type.fd); i++) {
				usleep(100);
				if (i > 1000)
					break;
			}
		}
	} else {
		sprintf(values,
		    "%d, '%s', '%s', \n\t               "
		    "'%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x', "
		    "\n\t               '%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x', "
		    "\n\t               '%d', '%02x%02x%02x%02x%02x%02x%02x%02x'",
		    pd_type.type, current_fname, current_urname, work->contentid[0], work->contentid[1],
		    work->contentid[2], work->contentid[3], work->contentid[4], work->contentid[5], work->contentid[6],
		    work->contentid[7], work->contentid[8], work->contentid[9], work->contentid[10],
		    work->contentid[11], work->contentid[12], work->contentid[13], work->contentid[14],
		    work->contentid[15], work->contentid[16], work->contentid[17], work->contentid[18],
		    work->contentid[19], work->mgid[0], work->mgid[1], work->mgid[2], work->mgid[3], work->mgid[4],
		    work->mgid[5], work->mgid[6], work->mgid[7], work->mgid[8], work->mgid[9], work->mgid[10],
		    work->mgid[11], work->mgid[12], work->mgid[13], work->mgid[14], work->mgid[15], work->fileno,
		    work->hashid[0], work->hashid[1], work->hashid[2], work->hashid[3], work->hashid[4],
		    work->hashid[5], work->hashid[6], work->hashid[7]);
		database_method("scei_jukebox_pd", "INSERT", values,
		    "pdtype, contenturi, usageruleuri, contentid, mgid, fileno, hashid");
		sync();
		sprintf(where, "url = '%s'", current_fname);
		database_method("scei_jukebox", "UPDATE", "checkouttimes = checkouttimes + 1", where);
	}
	ret = tc_fin_mqt_context(mqt_context);
	bzero(current_fname, sizeof(current_fname));
	bzero(current_urname, sizeof(current_urname));
	goto end;
error:
	ret = TC_ERR_DEVICE_IO;
fin:
	tc_fin_mqt_context(mqt_context);
end:
	return ret;
}

/* Moves the tracks of the groups from index to count after a track was removed. */
static void NetMDEditGroupMain(int index, int count)
{
	int first, last;

	for (; index <= count; index++) {
		first = MDGroup_GetTrackNo(index, -1);
		last = MDGroup_GetTrackNo(index, -2);
		if (first == -1)
			continue;
		if (first == last) {
			MDGroup_AddTrack(index, first, -1);
			MDGroup_RemoveTrack(index, -2);
		} else {
			MDGroup_RemoveTrack(index, -2);
			MDGroup_AddTrack(index, first, -1);
		}
	}
}

/* Updates the groups of the disc title after the count tracks were removed from the disc. */
static int NetMDEditGroup(int count, PD_CHECKIN_TRACK *tracks, char *name, char *name2)
{
	char buf[1792];
	int ntracks, groups, track, single, first, last;
	int i, j;

	ntracks = NetMDFileCount(pd_type.fd);
	if (name == NULL) {
		NetMDGetDiscName(pd_type.fd, buf, 1);
		MDGroup_Init(buf, ntracks);
	} else
		MDGroup_Init(name, ntracks);
	if (name2 == NULL) {
		NetMDGetDiscName(pd_type.fd, buf, 0);
		MDGroup_LoadName2(buf);
	} else
		MDGroup_LoadName2(name2);
	groups = MDGroup_GetGroupCount();
	if (groups > 0) {
		for (i = 0; i < count; i++) {
			track = tracks[i].pd_track - i;
			single = 0;
			for (j = 1; j <= groups; j++) {
				first = MDGroup_GetTrackNo(j, -1);
				last = MDGroup_GetTrackNo(j, -2);
				if (track < first || last < track)
					continue;
				if (first == last)
					single = 1;
				else
					single = 0;
				break;
			}
			if (j != groups + 1) {
				MDGroup_RemoveTrack(j, -2);
				if (!single)
					j++;
				NetMDEditGroupMain(j, groups);
			} else {
				for (j = 1; j <= groups; j++) {
					if (track < MDGroup_GetTrackNo(j, -1)) {
						NetMDEditGroupMain(j, groups);
						break;
					}
				}
			}
		}
		NetMDSetDiscName(pd_type.fd, MDGroup_GetGroupDiscName(), 1, 0);
		NetMDSetDiscName(pd_type.fd, MDGroup_GetGroupDiscName2(), 0, 3);
	}
	MDGroup_Free();
	return 0;
}

/* Checks the count tracks of the Net MD in: each goes back to the MQT file it was checked out from. */
static int CheckinFromPDNetMD(int count, tc_mqt_context_t *contexts, PD_CHECKOUT_INFO *infos, int *tracks)
{
	char sql[1152];
	unsigned char hash[16];
	char name[1792];
	char name2[1792];
	struct stat st;
	unsigned int track;
	char **urls, **oids;
	int n;
	PD_CHECKIN_TRACK *list;
	int *filenos;
	int found = 0;
	int ret = TC_ERR_OUT_OF_MEM;
	int rows, fileno, i, j, k;

	list = malloc(count * sizeof(PD_CHECKIN_TRACK));
	urls = malloc(count * sizeof(char *));
	oids = malloc(count * sizeof(char *));
	filenos = malloc(count * sizeof(int));
	if (list == NULL || urls == NULL || oids == NULL)
		goto end;
	for (i = 0; i < count; i++) {
		urls[i] = NULL;
		if ((urls[i] = malloc(1025)) == NULL)
			goto end;
	}
	for (i = 0; i < count; i++) {
		oids[i] = NULL;
		if ((oids[i] = malloc(17)) == NULL)
			goto end;
	}
	if (filenos == NULL)
		goto end;
	for (i = 0; i < count; i++)
		filenos[i] = -1;
	NetMDExclusiveLogIn(pd_type.fd, 12);
	ret = TC_ERR_MQT_NOT_FOUND;
	for (found = 0, n = 0; n < count; n++) {
		ret = tc_netmd_get_hash(&pd_type, tracks[n], hash);
		if (ret == 0) {
			bzero(sql, sizeof(sql));
			sprintf(sql, "pdtype = %d AND hashid = '%02x%02x%02x%02x%02x%02x%02x%02x'", 0, hash[0], hash[1],
			    hash[2], hash[3], hash[4], hash[5], hash[6], hash[7]);
			rows =
			    database_method("scei_jukebox_pd", "SELECT", "oid, contenturi, usageruleuri, hashid", sql);
			if (rows <= 0)
				continue;
			for (j = 0; j < rows; j++) {
				bzero(sql, 1024);
				database_getvalue(sql, 1024, j, 1);
				database_getvalue(urls[found], 1024, j, 2);
				database_getvalue(oids[found], 16, j, 0);
				if (stat(sql, &st) != 0)
					continue;
				fileno = atoi(oids[found]);
				for (k = 0; k < found; k++)
					if (filenos[k] == fileno)
						break;
				if (k != found)
					continue;
				ret = tc_init_mqt_context(sql, &contexts[found]);
				if (ret != 0)
					goto end;
				ret = FindATRAC3Track(contexts[found], &track);
				if (ret != 0)
					goto end;
				memcpy(infos[found].hashid, hash, 8);
				list[found].info = &infos[found];
				list[found].mqt_context = contexts[found];
				list[found].track_no = track;
				list[found].url = urls[found];
				list[found].pd_track = tracks[n];
				filenos[found] = fileno;
				found++;
				break;
			}
		} else if (NetMDGetDiscCount(pd_type.fd) <= 0)
			goto free;
	}
	if (found == 0) {
		ret = TC_ERR_MQT_NOT_FOUND;
		goto end;
	}
	if (gHdpCommon.pdTrack == 1) {
		if (found < count)
			gHdpCommon.result = found << 8;
		else
			gHdpCommon.result = -1;
		while (gHdpCommon.pdTrack == 1)
			usleep(1000);
		if (gHdpCommon.pdTrack == -1)
			goto free;
	}
	NetMDGetDiscName(pd_type.fd, name, 1);
	NetMDGetDiscName(pd_type.fd, name2, 0);
	ret = tc_checkin(&pd_type, found, list);
	if (ret != 0)
		goto free;
	if (PDGetTracks(1) != 0)
		NetMDEditGroup(found, list, name, name2);
	database_method("scei_jukebox", "BEGIN", NULL, NULL);
	i = 0;
	if (i < found) {

		do {
			bzero(sql, sizeof(sql));
			sprintf(sql, "pdtype = %d AND hashid = '%02x%02x%02x%02x%02x%02x%02x%02x' AND oid = %s", 0,
			    infos[i].hashid[0], infos[i].hashid[1], infos[i].hashid[2], infos[i].hashid[3],
			    infos[i].hashid[4], infos[i].hashid[5], infos[i].hashid[6], infos[i].hashid[7], oids[i]);
			database_method("scei_jukebox_pd", "DELETE", NULL, sql);
		} while (++i < found);
	}
	database_method("scei_jukebox", "COMMIT", NULL, NULL);
	database_method("scei_jukebox", "VACUUM", NULL, NULL);
end:
free:
	for (i = 0; i < count; i++) {
		if (urls[i] != NULL)
			free(urls[i]);
		if (oids[i] != NULL)
			free(oids[i]);
	}
	for (i = 0; i < found - 1; i++)
		tc_fin_mqt_context(contexts[i]);
	if (list != NULL)
		free(list);
	if (urls != NULL)
		free(urls);
	if (oids != NULL)
		free(oids);
	if (filenos != NULL)
		free(filenos);
	return ret;
}

/* Checks the count tracks of the device in; tracks holds their numbers on the device, from 1. */
int CheckinFromPD(int count, char **titles, int *tracks)
{
	tc_mqt_context_t *contexts;
	PD_CHECKOUT_INFO *infos;
	int protect;
	int ret;

	ScanPD(0, SCANPD_PROTECTED);
	if (pd_type.fd < 0)
		return TC_ERR_DEVICE_IO;
	contexts = malloc(count * sizeof(tc_mqt_context_t));
	if (contexts == NULL)
		return TC_ERR_OUT_OF_MEM;
	infos = malloc(count * sizeof(PD_CHECKOUT_INFO));
	if (infos == NULL) {
		free(contexts);
		return TC_ERR_OUT_OF_MEM;
	}
	if (pd_type.type == TC_PD_NETMD) {
		protect = 0;
		NetMDWriteProtected(pd_type.fd, &protect);
		if (protect != 0)
			return -407;
		ret = CheckinFromPDNetMD(count, contexts, infos, tracks);
	} else
		ret = TC_ERR_DEVICE_IO;
	free(contexts);
	free(infos);
	return ret;
}

/* Starts the conversion of the PCM file src to the MQT file dst; total gets its size in bytes. */
int PcmToMQTStart(char *src, char *dst, int mode, int stereo, unsigned int *total, unsigned int *done)
{
	/* the bytes converted in one step at each bitrate */
	static int PROCSIZEV[] = { 0xa9000, 0x77000, 0x54000, 0x3b000, 0x35000, 0x2a000, 0x26000, 0x1f000 };
	int size;
	int ret;

	cfd = open(src, O_RDONLY);
	if (cfd < 0)
		return TC_ERR_MQT_NOT_FOUND;
	size = lseek(cfd, 0, SEEK_END);
	*total = size;
	lseek(cfd, 0, SEEK_SET);
	ret = tc_import_init_context(mode, stereo, &import_context);
	if (ret != 0)
		return ret;
	ret = tc_import_start_track(import_context, dst, "/opt0/bn/openmg/ripping.tur", size);
	if (ret != 0)
		goto end;
	PROCSIZE = PROCSIZEV[mode];
	*done = 0;
	if (dst[0] != '/') {
		getcwd(current_fname, 1024);
		if (strlen(current_fname) >= 1024)
			goto end;
		strcat(current_fname, "/");
		if (strlen(current_fname) - strlen(dst) > 1024)
			goto end;
		strcat(current_fname, dst);
	} else
		strncpy(current_fname, dst, 1024);
	return 0;
end:
	return ret;
}

static unsigned char *pcm_buf = NULL;

/* Converts the next step of the PCM file. */
int PcmToMQTProgress(unsigned int *total, unsigned int *done)
{
	int size, n, last, ret;

	if (*done == 0)
		size = PROCSIZE + 4096;
	else
		size = PROCSIZE;
	if (pcm_buf == NULL) {
		pcm_buf = memalign(64, PROCSIZE + 4096);
		if (pcm_buf == NULL)
			return TC_ERR_OUT_OF_MEM;
	}
	n = read(cfd, pcm_buf, size);
	last = n != size;
	if (gHdpCommon.compressing == 0)
		ThreadPriority(SCHED_RR);
	ret = tc_import_progress(import_context, pcm_buf, n);
	ThreadPriority(SCHED_OTHER);
	if (ret != 0) {
		tc_import_fin_context(import_context);
		return ret;
	}
	*done += n;
	if (last)
		*done = *total;
	return 0;
}

int PcmToMQTEnd(int cancel)
{
	int ret;

	close(cfd);
	cfd = -1;
	if (pcm_buf != NULL)
		free(pcm_buf);
	pcm_buf = NULL;
	if (!cancel) {
		ret = tc_import_end_track(import_context);
		if (ret != 0)
			goto error;
	}
	tc_import_fin_context(import_context);
	bzero(current_fname, sizeof(current_fname));
	return 0;
error:
	tc_import_fin_context(import_context);
	return ret;
}

/* Opens the MQT file path to decode it; blockSize gets the size of the buffer of MQTtoPCMProgress, -1 on error. */
int MQTtoPCMStart(char *path, char *keyPath, int *blockSize)
{
	tc_mqt_track_info_t info;
	unsigned int ntracks;
	unsigned int i;
	unsigned int track = 0;
	int ret;

	if (strncmp(current_fname, path, 1024) == 0)
		MQTtoPCMEnd();
	ret = tc_init_mqt_context(path, &mqt_context);
	if (ret != 0)
		return ret;
	tc_get_ntracks(mqt_context, &ntracks);
	for (i = 0; i < ntracks; i++) {
		tc_get_track_info(mqt_context, i, &info);
		if (info.media_data == TC_TRACK_MEDIA_DATA_AUDIO && info.codec == TC_TRACK_CODEC_AT3) {
			track = i;
			break;
		}
	}
	if (i != ntracks) {
		*blockSize = info.min_buf_size;
		ThreadPriority(SCHED_RR);
		ret = tc_play_init_context(mqt_context, track, keyPath, &play_context);
		ThreadPriority(SCHED_OTHER);
		if (ret == 0)
			return 0;
	} else
		*blockSize = -1;
	tc_fin_mqt_context(mqt_context);
	return ret;
}

/* Decodes the next block into buf (size: its size, then the bytes decoded), after seeking to ms if seek. */
int MQTtoPCMProgress(int seek, int ms, unsigned char *buf, unsigned int *size)
{
	unsigned int len;
	int ret;

	if (seek) {
		ret = tc_seek(play_context, ms);
		if (ret != 0)
			goto error;
	}
	len = *size;
	ThreadPriority(SCHED_RR);
	ret = tc_play_progress(play_context, buf, &len);
	ThreadPriority(SCHED_OTHER);
	if (ret == 0) {
		*size = len;
		return 0;
	}
error:
	tc_play_fin_context(play_context);
	tc_fin_mqt_context(mqt_context);
	return ret;
}

int MQTtoPCMEnd(void)
{
	tc_play_fin_context(play_context);
	bzero(current_fname, sizeof(current_fname));
	return 0;
}

int PDAllDelete(void)
{
	int protect;
	int ret;

	ScanPD(0, SCANPD_PROTECTED);
	if (pd_type.fd < 0)
		return -1;
	bzero(sdev_dat, sizeof(sdev_dat));
	ret = 0;
	if (pd_type.type == TC_PD_NETMD) {
		NetMDWriteProtected(pd_type.fd, &protect);
		if (protect != 0)
			ret = -2;
		else {
			NetMDAllDelete(pd_type.fd);
			NetMDFileCount(pd_type.fd);
		}
	}
	return ret;
}

int PDDeleteTrack(int track)
{
	PD_CHECKIN_TRACK deleted;
	char name[1792];
	char name2[1792];
	int protect;
	int ret;

	ScanPD(0, SCANPD_PROTECTED);
	if (pd_type.fd < 0)
		return -1;
	bzero(sdev_dat, sizeof(sdev_dat));
	ret = 0;
	if (pd_type.type == TC_PD_NETMD) {
		NetMDWriteProtected(pd_type.fd, &protect);
		if (protect != 0)
			ret = -2;
		else {
			NetMDGetDiscName(pd_type.fd, name, 1);
			NetMDGetDiscName(pd_type.fd, name2, 0);
			NetMDDeleteFile(pd_type.fd, track);
			NetMDFileCount(pd_type.fd);
			deleted.pd_track = track;
			NetMDEditGroup(1, &deleted, name, name2);
		}
	}
	return ret;
}

/* The number of tracks on the device: -1 without a device, -8 without a disc. */
int PDGetTracks(int scan)
{
	int ret;
	int tracks = -1;

	if (scan) {
		ret = ScanPD(0, SCANPD_PROTECTED | SCANPD_NO_NEXT);
		if (ret < 0)
			return ret;
	}
	if (pd_type.fd < 0)
		return -1;
	bzero(sdev_dat, sizeof(sdev_dat));
	if (pd_type.type == TC_PD_NETMD) {
		tracks = NetMDFileCount(pd_type.fd);
		if (machinedepend == PD_MACHINE_KENWOOD && tracks == 0xff)
			tracks = -8;
		if (tracks < 0)
			tracks = -8;
	}
	return tracks;
}

/* Whether the disc of the device is write-protected. */
int PDGetMediaStatus(int scan)
{
	int ret = 0;
	int protect;

	if (scan) {
		ret = ScanPD(0, SCANPD_PROTECTED | SCANPD_NO_NEXT);
		if (ret < 0)
			return ret;
	}
	if (pd_type.fd < 0)
		return -1;
	if (pd_type.type == TC_PD_NETMD) {
		NetMDWriteProtected(pd_type.fd, &protect);
		ret = protect;
	}
	return ret;
}

int MQTGetRightInfo(char *path, char *usageRule, tc_right_status_t *right)
{
	unsigned int track;
	int ret;

	ret = tc_init_mqt_context(path, &mqt_context);
	if (ret != 0)
		return ret;
	ret = FindATRAC3Track(mqt_context, &track);
	if (ret == 0)
		ret = tc_get_right_status_by_context(mqt_context, track, usageRule, right);
	tc_fin_mqt_context(mqt_context);
	return ret;
}

int MQTGetATRAC3Info(char *path, tc_audio_info_t *info)
{
	unsigned int track;
	int ret;

	ret = tc_init_mqt_context(path, &mqt_context);
	if (ret != 0)
		return ret;
	ret = FindATRAC3Track(mqt_context, &track);
	if (ret == 0)
		ret = tc_get_audio_info(mqt_context, track, (tc_at3_info_t *)info);
	tc_fin_mqt_context(mqt_context);
	return ret;
}

int MQTGetRequireBufferSize(char *path)
{
	tc_mqt_track_info_t info;
	unsigned int ntracks;
	unsigned int i;
	int ret;

	ret = tc_init_mqt_context(path, &mqt_context);
	if (ret != 0)
		return ret;
	tc_get_ntracks(mqt_context, &ntracks);
	for (i = 0; i < ntracks; i++) {
		tc_get_track_info(mqt_context, i, &info);
		if (info.media_data == TC_TRACK_MEDIA_DATA_AUDIO && info.codec == TC_TRACK_CODEC_AT3)
			break;
	}
	tc_fin_mqt_context(mqt_context);
	if (i == ntracks)
		return -1;
	return info.min_buf_size;
}

int PDGetTrackName(char *name, int *track, int kind, int scan)
{
	char buf[512]; /* used only by the name lookup of the other device types, not built in */
	int ret = 1;
	int no = *track;

	if (name == NULL)
		return TC_ERR_OUT_OF_MEM;
	if (scan)
		ScanPD(0, SCANPD_PROTECTED);
	if (pd_type.fd < 0)
		return -1;
	name[0] = '\0';
	if (pd_type.type == TC_PD_NETMD)
		ret = NetMDGetMusicTitle(pd_type.fd, no + 1, name, !kind);
	if (strlen(name) == 0)
		strcpy(name, "-");
	return ret;
}

int PDGetArtistName(char *name, int *track, int kind, int scan)
{
	char buf[512]; /* as in PDGetTrackName: the artist lookup that used it is not built in */

	if (name == NULL)
		return TC_ERR_OUT_OF_MEM;
	if (scan)
		ScanPD(0, SCANPD_PROTECTED);
	if (pd_type.fd < 0)
		return -1;
	name[0] = '\0';
	if (strlen(name) == 0)
		strcpy(name, "-");
	return 1;
}

int PDGetType(int scan)
{
	if (scan)
		ScanPD(0, SCANPD_PROTECTED);
	if (pd_type.fd < 0)
		return -1;
	return pd_type.type;
}

/* The free space of the disc. */
int PDGetFreeArea(int scan)
{
	int ret = 0;

	if (scan)
		ScanPD(0, SCANPD_PROTECTED);
	if (pd_type.fd < 0)
		return -1;
	if (pd_type.type == TC_PD_NETMD)
		ret = NetMDFileSpace(pd_type.fd, 1);
	return ret;
}

int PDGetTrackInfo(PD_TRACK_INFO *info, int *track, int scan)
{
	NETMD_ATTR attr;
	int ret = 1;
	int no = *track;

	if (scan)
		ScanPD(0, SCANPD_PROTECTED);
	if (pd_type.fd < 0)
		return -1;
	if (pd_type.type == TC_PD_NETMD) {
		ret = NetMDGetMusicAttribution(pd_type.fd, no + 1, &attr);
		if (ret == 1) {
			strcpy(info->codec, attr.codec);
			info->channels = attr.channels;
			info->bitrate = attr.bitrate;
			info->groups = attr.groups;
			info->length = attr.length;
		}
	}
	return ret;
}

/* The first and the second byte of a Shift-JIS double-byte character. */
#define SJIS_IS_LEAD(c) (((c) >= 0x81 && (c) <= 0x9f) || ((c) >= 0xe0 && (c) <= 0xfc))
#define SJIS_IS_TRAIL(c) (((c) >= 0x40 && (c) <= 0x7e) || ((c) >= 0x80 && (c) <= 0xfc))

/* Whether the two bytes at str are a Shift-JIS character. */
static int IS2BYTE(unsigned char *str)
{
	if (SJIS_IS_LEAD(str[0]) && SJIS_IS_TRAIL(str[1]))
		return 1;
	return 0;
}

/* Whether c is the first byte of a Shift-JIS character. */
static int _ismbblead(unsigned char c)
{
	if (SJIS_IS_LEAD(c))
		return 1;
	return 0;
}

/* The mappings of LCMapString, named as in Windows. */
#define LCMAP_KATAKANA 1  /* hiragana to katakana */
#define LCMAP_HALFWIDTH 4 /* full-width to half-width */
#define LCMAP_HIRAGANA 10 /* katakana to hiragana */

/* The two bytes of the Shift-JIS character c, and whether p points to it. */
#define SJIS_LEAD(c) ((c) >> 8)
#define SJIS_TRAIL(c) ((c) & 0xff)
#define SJIS_IS(p, c) ((p)[0] == SJIS_LEAD(c) && (p)[1] == SJIS_TRAIL(c))

/* Full-width characters (JIS X 0208) in Shift-JIS. */
#define SJIS_IDEOGRAPHIC_SPACE 0x8140
#define SJIS_IDEOGRAPHIC_COMMA 0x8141
#define SJIS_IDEOGRAPHIC_FULL_STOP 0x8142
#define SJIS_COMMA 0x8143
#define SJIS_FULL_STOP 0x8144
#define SJIS_MIDDLE_DOT 0x8145
#define SJIS_COLON 0x8146
#define SJIS_SEMICOLON 0x8147
#define SJIS_QUESTION_MARK 0x8148
#define SJIS_EXCLAMATION_MARK 0x8149
#define SJIS_DAKUTEN 0x814a
#define SJIS_HANDAKUTEN 0x814b
#define SJIS_ACUTE_ACCENT 0x814c
#define SJIS_GRAVE_ACCENT 0x814d
#define SJIS_CIRCUMFLEX_ACCENT 0x814f
#define SJIS_OVERLINE 0x8150
#define SJIS_LOW_LINE 0x8151
#define SJIS_PROLONGED_SOUND_MARK 0x815b
#define SJIS_SOLIDUS 0x815e
#define SJIS_REVERSE_SOLIDUS 0x815f
#define SJIS_WAVE_DASH 0x8160
#define SJIS_VERTICAL_LINE 0x8162
#define SJIS_LEFT_SINGLE_QUOTATION_MARK 0x8165
#define SJIS_RIGHT_SINGLE_QUOTATION_MARK 0x8166
#define SJIS_LEFT_DOUBLE_QUOTATION_MARK 0x8167
#define SJIS_RIGHT_DOUBLE_QUOTATION_MARK 0x8168
#define SJIS_LEFT_PARENTHESIS 0x8169
#define SJIS_RIGHT_PARENTHESIS 0x816a
#define SJIS_LEFT_SQUARE_BRACKET 0x816d
#define SJIS_RIGHT_SQUARE_BRACKET 0x816e
#define SJIS_LEFT_CURLY_BRACKET 0x816f
#define SJIS_RIGHT_CURLY_BRACKET 0x8170
#define SJIS_LEFT_CORNER_BRACKET 0x8175
#define SJIS_RIGHT_CORNER_BRACKET 0x8176
#define SJIS_PLUS_SIGN 0x817b
#define SJIS_MINUS_SIGN 0x817c
#define SJIS_EQUALS_SIGN 0x8181
#define SJIS_LESS_THAN_SIGN 0x8183
#define SJIS_GREATER_THAN_SIGN 0x8184
#define SJIS_YEN_SIGN 0x818f
#define SJIS_DOLLAR_SIGN 0x8190
#define SJIS_PERCENT_SIGN 0x8193
#define SJIS_NUMBER_SIGN 0x8194
#define SJIS_AMPERSAND 0x8195
#define SJIS_ASTERISK 0x8196
#define SJIS_COMMERCIAL_AT 0x8197
#define SJIS_DIGIT_ZERO 0x824f
#define SJIS_DIGIT_NINE 0x8258
#define SJIS_CAPITAL_A 0x8260
#define SJIS_CAPITAL_Z 0x8279
#define SJIS_SMALL_A 0x8281
#define SJIS_SMALL_Z 0x829a
#define SJIS_HIRAGANA_SMALL_A 0x829f
#define SJIS_HIRAGANA_MI 0x82dd
#define SJIS_HIRAGANA_MU 0x82de
#define SJIS_HIRAGANA_N 0x82f1
#define SJIS_KATAKANA_SMALL_A 0x8340
#define SJIS_KATAKANA_MI 0x837e
#define SJIS_KATAKANA_MU 0x8380
#define SJIS_KATAKANA_SMALL_WA 0x838e
#define SJIS_KATAKANA_WI 0x8390
#define SJIS_KATAKANA_WE 0x8391
#define SJIS_KATAKANA_N 0x8393
#define SJIS_KATAKANA_VU 0x8394

/* Half-width katakana (JIS X 0201): the single bytes 0xa1-0xdf of Shift-JIS. */
#define HANKAKU_IDEOGRAPHIC_FULL_STOP 0xa1
#define HANKAKU_LEFT_CORNER_BRACKET 0xa2
#define HANKAKU_RIGHT_CORNER_BRACKET 0xa3
#define HANKAKU_IDEOGRAPHIC_COMMA 0xa4
#define HANKAKU_MIDDLE_DOT 0xa5
#define HANKAKU_WO 0xa6
#define HANKAKU_SMALL_A 0xa7
#define HANKAKU_SMALL_YA 0xac
#define HANKAKU_SMALL_TU 0xaf
#define HANKAKU_PROLONGED_SOUND_MARK 0xb0
#define HANKAKU_A 0xb1
#define HANKAKU_U 0xb3
#define HANKAKU_KA 0xb6
#define HANKAKU_TU 0xc2
#define HANKAKU_NA 0xc5
#define HANKAKU_HA 0xca
#define HANKAKU_MA 0xcf
#define HANKAKU_MU 0xd1
#define HANKAKU_YA 0xd4
#define HANKAKU_RA 0xd7
#define HANKAKU_WA 0xdc
#define HANKAKU_N 0xdd
#define HANKAKU_DAKUTEN 0xde
#define HANKAKU_HANDAKUTEN 0xdf

/* The Shift-JIS part of LCMapString of Windows: maps src (srclen bytes, -1: up to the end) into dst. */
static void LCMapString(int locale, int flags, char *src, int srclen, char *dst, int dstlen)
{
	unsigned char *p, *q;
	int len, i;

	if (srclen == -1)
		len = strlen(src);
	else
		len = srclen;
	if (dstlen != -1)
		bzero(dst, dstlen);
	p = (unsigned char *)src;
	q = (unsigned char *)dst;
	if (flags == LCMAP_KATAKANA) {
		for (i = 0; i < len && i <= dstlen; i++, p++, q++) {
			if (p[0] == SJIS_LEAD(SJIS_HIRAGANA_SMALL_A) && p[1] >= SJIS_TRAIL(SJIS_HIRAGANA_SMALL_A)
			    && p[1] <= SJIS_TRAIL(SJIS_HIRAGANA_MI)) {
				unsigned short c =
				    ((p[0] << 8) | p[1]) + (SJIS_KATAKANA_SMALL_A - SJIS_HIRAGANA_SMALL_A);

				p++;
				q[0] = c >> 8;
				q[1] = c;
				q++;
			} else if (p[0] == SJIS_LEAD(SJIS_HIRAGANA_MU) && p[1] >= SJIS_TRAIL(SJIS_HIRAGANA_MU)
			    && p[1] <= SJIS_TRAIL(SJIS_HIRAGANA_N)) {
				/* the katakana skip 0x837f after mi */
				unsigned short c = ((p[0] << 8) | p[1]) + (SJIS_KATAKANA_MU - SJIS_HIRAGANA_MU);

				p++;
				q[0] = c >> 8;
				q[1] = c;
				q++;
			} else
				*q = *p;
		}
	} else if (flags == LCMAP_HIRAGANA) {
		for (i = 0; i < len && i <= dstlen; i++, p++, q++) {
			if (p[0] == SJIS_LEAD(SJIS_KATAKANA_SMALL_A) && p[1] >= SJIS_TRAIL(SJIS_KATAKANA_SMALL_A)
			    && p[1] <= SJIS_TRAIL(SJIS_KATAKANA_MI)) {
				unsigned short c =
				    ((p[0] << 8) | p[1]) - (SJIS_KATAKANA_SMALL_A - SJIS_HIRAGANA_SMALL_A);

				p++;
				q[0] = c >> 8;
				q[1] = c;
				q++;
			} else if (p[0] == SJIS_LEAD(SJIS_KATAKANA_MU) && p[1] >= SJIS_TRAIL(SJIS_KATAKANA_MU)
			    && p[1] <= SJIS_TRAIL(SJIS_KATAKANA_N)) {
				unsigned short c = ((p[0] << 8) | p[1]) - (SJIS_KATAKANA_MU - SJIS_HIRAGANA_MU);

				p++;
				q[0] = c >> 8;
				q[1] = c;
				q++;
			} else
				*q = *p;
		}
	} else if (flags == LCMAP_HALFWIDTH) {
		/* full-width to half-width: katakana, punctuation, digits and letters; q advances by what is written */
		for (i = 0; i < len && i <= dstlen; i++, p++) {
			if (p[0] == SJIS_LEAD(SJIS_KATAKANA_SMALL_A)
			    && !(p[1] >= SJIS_TRAIL(SJIS_KATAKANA_WI) && p[1] <= SJIS_TRAIL(SJIS_KATAKANA_WE))
			    && p[1] != SJIS_TRAIL(SJIS_KATAKANA_SMALL_WA)
			    && (p[1] >= SJIS_TRAIL(SJIS_KATAKANA_SMALL_A) && p[1] <= SJIS_TRAIL(SJIS_KATAKANA_N))) {
				/*
				 * a katakana but wi, we and small wa, which have no half-width form, told by its trail byte: the
				 * half-width katakana, a voiced one followed by its dakuten or handakuten
				 */
				p++;
				i++;
				if (*p == 0x40 || *p == 0x42 || *p == 0x44 || *p == 0x46 || *p == 0x48) {
					/* small a, i, u, e, o */
					*q++ = (*p - 0x40) / 2 + HANKAKU_SMALL_A;
				} else if (*p == 0x62) {
					/* small tu */
					*q++ = HANKAKU_SMALL_TU;
				} else if (*p == 0x83 || *p == 0x85 || *p == 0x87) {
					/* small ya, yu, yo */
					*q++ = (*p - 0x83) / 2 + HANKAKU_SMALL_YA;
				} else if (*p == 0x41 || *p == 0x43 || *p == 0x45 || *p == 0x47 || *p == 0x49) {
					/* a, i, u, e, o */
					*q++ = (*p - 0x41) / 2 + HANKAKU_A;
				} else if (*p == 0x4a || *p == 0x4c || *p == 0x4e || *p == 0x50 || *p == 0x52
				    || *p == 0x54 || *p == 0x56 || *p == 0x58 || *p == 0x5a || *p == 0x5c || *p == 0x5e
				    || *p == 0x60) {
					/* ka to chi */
					*q++ = (*p - 0x4a) / 2 + HANKAKU_KA;
				} else if (*p == 0x63 || *p == 0x65 || *p == 0x67) {
					/* tu, te, to */
					*q++ = (*p - 0x63) / 2 + HANKAKU_TU;
				} else if (*p >= 0x69 && *p <= 0x6d) {
					/* na to no */
					*q++ = *p - 0x69 + HANKAKU_NA;
				} else if (*p == 0x6e || *p == 0x71 || *p == 0x74 || *p == 0x77 || *p == 0x7a) {
					/* ha, hi, hu, he, ho */
					*q++ = (*p - 0x6e) / 3 + HANKAKU_HA;
				} else if (*p >= 0x7d && *p <= 0x7e) {
					/* ma, mi */
					*q++ = *p - 0x7d + HANKAKU_MA;
				} else if (*p >= 0x80 && *p <= 0x82) {
					/* mu, me, mo */
					*q++ = *p - 0x80 + HANKAKU_MU;
				} else if (*p == 0x84 || *p == 0x86 || *p == 0x88) {
					/* ya, yu, yo */
					*q++ = (*p - 0x84) / 2 + HANKAKU_YA;
				} else if (*p >= 0x89 && *p <= 0x8d) {
					/* ra to ro */
					*q++ = *p - 0x89 + HANKAKU_RA;
				} else if (*p == 0x8f) {
					/* wa */
					*q++ = HANKAKU_WA;
				} else if (*p == 0x92) {
					/* wo */
					*q++ = HANKAKU_WO;
				} else if (*p == 0x93) {
					/* n */
					*q++ = HANKAKU_N;
				} else if (*p == 0x4b || *p == 0x4d || *p == 0x4f || *p == 0x51 || *p == 0x53
				    || *p == 0x55 || *p == 0x57 || *p == 0x59 || *p == 0x5b || *p == 0x5d || *p == 0x5f
				    || *p == 0x61) {
					/* ga to di */
					*q++ = (*p - 0x4b) / 2 + HANKAKU_KA;
					*q++ = HANKAKU_DAKUTEN;
				} else if (*p == 0x64 || *p == 0x66 || *p == 0x68) {
					/* du, de, do */
					*q++ = (*p - 0x64) / 2 + HANKAKU_TU;
					*q++ = HANKAKU_DAKUTEN;
				} else if (*p == 0x6f || *p == 0x72 || *p == 0x75 || *p == 0x78 || *p == 0x7b) {
					/* ba, bi, bu, be, bo */
					*q++ = (*p - 0x6f) / 3 + HANKAKU_HA;
					*q++ = HANKAKU_DAKUTEN;
				} else if (*p == 0x70 || *p == 0x73 || *p == 0x76 || *p == 0x79 || *p == 0x7c) {
					/* pa, pi, pu, pe, po */
					*q++ = (*p - 0x70) / 3 + HANKAKU_HA;
					*q++ = HANKAKU_HANDAKUTEN;
				}
			} else if (SJIS_IS(p, SJIS_KATAKANA_VU)) {
				*q++ = HANKAKU_U;
				p++;
				i++;
				*q++ = HANKAKU_DAKUTEN;
			} else if (SJIS_IS(p, SJIS_IDEOGRAPHIC_SPACE)) {
				p++;
				i++;
				*q++ = ' ';
			} else if (SJIS_IS(p, SJIS_IDEOGRAPHIC_COMMA)) {
				p++;
				i++;
				*q++ = HANKAKU_IDEOGRAPHIC_COMMA;
			} else if (SJIS_IS(p, SJIS_IDEOGRAPHIC_FULL_STOP)) {
				p++;
				i++;
				*q++ = HANKAKU_IDEOGRAPHIC_FULL_STOP;
			} else if (SJIS_IS(p, SJIS_COMMA)) {
				p++;
				i++;
				*q++ = ',';
			} else if (SJIS_IS(p, SJIS_FULL_STOP)) {
				p++;
				i++;
				*q++ = '.';
			} else if (SJIS_IS(p, SJIS_MIDDLE_DOT)) {
				p++;
				i++;
				*q++ = HANKAKU_MIDDLE_DOT;
			} else if (SJIS_IS(p, SJIS_COLON)) {
				p++;
				i++;
				*q++ = ':';
			} else if (SJIS_IS(p, SJIS_SEMICOLON)) {
				p++;
				i++;
				*q++ = ';';
			} else if (SJIS_IS(p, SJIS_QUESTION_MARK)) {
				p++;
				i++;
				*q++ = '?';
			} else if (SJIS_IS(p, SJIS_EXCLAMATION_MARK)) {
				p++;
				i++;
				*q++ = '!';
			} else if (SJIS_IS(p, SJIS_DAKUTEN)) {
				p++;
				i++;
				*q++ = HANKAKU_DAKUTEN;
			} else if (SJIS_IS(p, SJIS_HANDAKUTEN)) {
				p++;
				i++;
				*q++ = HANKAKU_HANDAKUTEN;
			} else if (SJIS_IS(p, SJIS_ACUTE_ACCENT)) {
				p++;
				i++;
				*q++ = '\'';
			} else if (SJIS_IS(p, SJIS_GRAVE_ACCENT)) {
				p++;
				i++;
				*q++ = '`';
			} else if (SJIS_IS(p, SJIS_CIRCUMFLEX_ACCENT)) {
				p++;
				i++;
				*q++ = '^';
			} else if (SJIS_IS(p, SJIS_OVERLINE)) {
				p++;
				i++;
				*q++ = '~';
			} else if (SJIS_IS(p, SJIS_LOW_LINE)) {
				p++;
				i++;
				*q++ = '_';
			} else if (SJIS_IS(p, SJIS_PROLONGED_SOUND_MARK)) {
				p++;
				i++;
				*q++ = HANKAKU_PROLONGED_SOUND_MARK;
			} else if (SJIS_IS(p, SJIS_SOLIDUS)) {
				p++;
				i++;
				*q++ = '/';
			} else if (SJIS_IS(p, SJIS_REVERSE_SOLIDUS)) {
				p++;
				i++;
				*q++ = '\\';
			} else if (SJIS_IS(p, SJIS_WAVE_DASH)) {
				p++;
				i++;
				*q++ = '~';
			} else if (SJIS_IS(p, SJIS_VERTICAL_LINE)) {
				p++;
				i++;
				*q++ = '|';
			} else if (SJIS_IS(p, SJIS_LEFT_SINGLE_QUOTATION_MARK)) {
				p++;
				i++;
				*q++ = '`';
			} else if (SJIS_IS(p, SJIS_RIGHT_SINGLE_QUOTATION_MARK)) {
				p++;
				i++;
				*q++ = '\'';
			} else if (SJIS_IS(p, SJIS_LEFT_DOUBLE_QUOTATION_MARK)) {
				p++;
				i++;
				*q++ = '"';
			} else if (SJIS_IS(p, SJIS_RIGHT_DOUBLE_QUOTATION_MARK)) {
				p++;
				i++;
				*q++ = '"';
			} else if (SJIS_IS(p, SJIS_LEFT_PARENTHESIS)) {
				p++;
				i++;
				*q++ = '(';
			} else if (SJIS_IS(p, SJIS_RIGHT_PARENTHESIS)) {
				p++;
				i++;
				*q++ = ')';
			} else if (SJIS_IS(p, SJIS_LEFT_SQUARE_BRACKET)) {
				p++;
				i++;
				*q++ = '[';
			} else if (SJIS_IS(p, SJIS_RIGHT_SQUARE_BRACKET)) {
				p++;
				i++;
				*q++ = ']';
			} else if (SJIS_IS(p, SJIS_LEFT_CURLY_BRACKET)) {
				p++;
				i++;
				*q++ = '{';
			} else if (SJIS_IS(p, SJIS_RIGHT_CURLY_BRACKET)) {
				p++;
				i++;
				*q++ = '~'; /* NOTE: bug: the full-width closing brace becomes a tilde */
			} else if (SJIS_IS(p, SJIS_LEFT_CORNER_BRACKET)) {
				p++;
				i++;
				*q++ = HANKAKU_LEFT_CORNER_BRACKET;
			} else if (SJIS_IS(p, SJIS_RIGHT_CORNER_BRACKET)) {
				p++;
				i++;
				*q++ = HANKAKU_RIGHT_CORNER_BRACKET;
			} else if (SJIS_IS(p, SJIS_PLUS_SIGN)) {
				p++;
				i++;
				*q++ = '+';
			} else if (SJIS_IS(p, SJIS_MINUS_SIGN)) {
				p++;
				i++;
				*q++ = '-';
			} else if (SJIS_IS(p, SJIS_EQUALS_SIGN)) {
				p++;
				i++;
				*q++ = '=';
			} else if (SJIS_IS(p, SJIS_LESS_THAN_SIGN)) {
				p++;
				i++;
				*q++ = '<';
			} else if (SJIS_IS(p, SJIS_GREATER_THAN_SIGN)) {
				p++;
				i++;
				*q++ = '>';
			} else if (SJIS_IS(p, SJIS_YEN_SIGN)) {
				p++;
				i++;
				*q++ = '\\';
			} else if (SJIS_IS(p, SJIS_DOLLAR_SIGN)) {
				p++;
				i++;
				*q++ = '$';
			} else if (SJIS_IS(p, SJIS_PERCENT_SIGN)) {
				p++;
				i++;
				*q++ = '%';
			} else if (SJIS_IS(p, SJIS_NUMBER_SIGN)) {
				p++;
				i++;
				*q++ = '#';
			} else if (SJIS_IS(p, SJIS_AMPERSAND)) {
				p++;
				i++;
				*q++ = '&';
			} else if (SJIS_IS(p, SJIS_ASTERISK)) {
				p++;
				i++;
				*q++ = '*';
			} else if (SJIS_IS(p, SJIS_COMMERCIAL_AT)) {
				p++;
				i++;
				*q++ = '@';
			} else if (p[0] == SJIS_LEAD(SJIS_DIGIT_ZERO)
			    && (p[1] >= SJIS_TRAIL(SJIS_DIGIT_ZERO) && p[1] <= SJIS_TRAIL(SJIS_DIGIT_NINE))) {
				/* digits */
				p++;
				i++;
				*q++ = *p - (SJIS_TRAIL(SJIS_DIGIT_ZERO) - '0');
			} else if (p[0] == SJIS_LEAD(SJIS_CAPITAL_A)
			    && (p[1] >= SJIS_TRAIL(SJIS_CAPITAL_A) && p[1] <= SJIS_TRAIL(SJIS_CAPITAL_Z))) {
				/* capital letters */
				p++;
				i++;
				*q++ = *p - (SJIS_TRAIL(SJIS_CAPITAL_A) - 'A');
			} else if (p[0] == SJIS_LEAD(SJIS_SMALL_A)
			    && (p[1] >= SJIS_TRAIL(SJIS_SMALL_A) && p[1] <= SJIS_TRAIL(SJIS_SMALL_Z))) {
				/* small letters */
				p++;
				i++;
				*q++ = *p - (SJIS_TRAIL(SJIS_SMALL_A) - 'a');
			} else
				*q++ = *p;
		}
	}
}

/* Makes str half-width: kana keeps the kana, ascii stops at the first double-byte character. */
static int Conv2Half(char *str, int kana, int ascii)
{
	int size, len, i, j;
	char *buf, *out;

	size = strlen(str) * 2 + 1;
	buf = malloc(size);
	out = malloc(size);
	if (kana) {
		LCMapString(0, LCMAP_KATAKANA, str, -1, buf, size);
		strcpy(str, buf);
	} else {
		LCMapString(0, LCMAP_HIRAGANA, str, -1, buf, size);
		strcpy(str, buf);
	}
	LCMapString(0, LCMAP_HALFWIDTH, str, -1, buf, size);
	j = 0;
	len = strlen(buf);
	for (i = 0; i < len; i++) {
		if (_ismbblead(buf[i])) {
			if (ascii) {
				out[0] = '\0';
				break;
			}
			i++;
			continue;
		}
		if (kana || ((unsigned char)buf[i] >= ' ' && (unsigned char)buf[i] < 0x80))
			out[j++] = buf[i];
	}
	out[j] = '\0';
	strcpy(str, out);
	free(buf);
	free(out);
	return 1;
}

/* Copies src to dst in half-width characters, with a space for each character the Net MD cannot show. */
void GetHalfString(char *dst, char *src)
{
	unsigned char *buf;
	int len, i;

	strcpy(dst, src);
	Conv2Half(dst, 1, 1);
	len = strlen(dst);
	buf = malloc(len + 1);
	strcpy((char *)buf, dst);
	for (i = 0; i < len; i++) {
		if (buf[i] < ' ')
			buf[i] = ' ';
		else if (buf[i] < '[')
			continue;
		else if (buf[i] < '_')
			buf[i] = ' ';
		else if (buf[i] < '{')
			continue;
		else if (buf[i] < HANKAKU_WO)
			buf[i] = ' ';
		else if (buf[i] < HANKAKU_PROLONGED_SOUND_MARK)
			continue;
		else if (buf[i] <= HANKAKU_PROLONGED_SOUND_MARK)
			buf[i] = '-';
		else if (buf[i] <= HANKAKU_HANDAKUTEN)
			continue;
		else
			buf[i] = ' ';
	}
	strcpy(dst, (char *)buf);
	free(buf);
}
