/*
 * The portable devices on USB and the OpenMG glue of the player. The device is found in /proc/bus/usb/devices and
 * opened through the usbpd driver (/dev/usbpd, /dev/usbpd1 ...); only Net MD recorders are handled. The OpenMG core
 * (tc_*) does the conversions between PCM and ATRAC3 (MQT files), the check-out of a track to the device and the
 * check-in of the device tracks; the tracks checked out are kept in the table scei_jukebox_pd of the database.
 */

#include <fcntl.h>
#include <malloc.h>
#include <pthread.h>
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
#include "modules/player/write_log.h"
#include "modules/player/sjis.h"
#include "modules/player/sonyusb.h"
#include "modules/player/tcore/tc_get_contents_info.h"
#include "modules/player/tcore/tc_import.h"
#include "modules/player/tcore/tc_pd.h"
#include "modules/player/tcore/tc_netmd_get_info.h"
#include "modules/player/tcore/tc_play.h"

/* pd_type.type when no device is open. */
#define PD_NONE -1

/* The Net MD recorders in /proc/bus/usb/devices that need their own handling (pdMachine). */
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
#define SCANPD_NO_NEXT 4   /* without a disc, fail with PD_NO_DISC instead of looking for the next device */

/* The column of the device number in the "T:" lines of /proc/bus/usb/devices. */
#define USB_DEVNUM_COLUMN 46

/* The priority of NetMDExclusiveLogIn that takes the recorder; 0 releases it. */
#define NETMD_LOGIN 12
#define NETMD_LOGOUT 0

/* The character set of the full-width disc title: Shift-JIS. */
#define NETMD_CHARSET_SJIS 3

/* The Kenwood recorders answer this number of tracks without a disc. */
#define KENWOOD_NO_DISC 0xff

#define FRAMES_PER_SECOND 44 /* ATRAC3 frames, about */
#define BLOCK_SIZE (16 * 1024) /* of an MQT file */
#define CACHE_LINE 64

/* How many times to read the number of tracks after a change, and the wait between two, in microseconds. */
#define COUNT_TRIES 1000
#define COUNT_WAIT 100

#define MD_TITLE_SIZE 1792 /* the buffer NetMDGetDiscName fills */
#define NETMD_HASH_LEN 8

/* With HDP_PD_WAIT, a check-in puts in the result the number of tracks found, shifted by this. */
#define CHECKIN_FOUND_SHIFT 8

#define PATH_LEN 1024
#define OID_LEN 16

/* Where the OpenMG core has its data. */
#define OPENMG_DIR "/opt1/MusicCh/openmg"
#define OPENMG_INIT_FILE "/opt1/MusicCh/.init" /* the core has been set up */

/* A PCM file is converted in steps of pcmStep bytes, the first with this much more. */
#define PCM_FIRST_STEP_EXTRA 4096

static char *halfTitle = NULL; /* the half-width title made by CheckoutToPDStart */
static int coreInitialized = 0;          /* the OpenMG core is initialized */
static int loggedIn = 0;         /* logged in to the Net MD */
static int hadDisc = 0;      /* the last device had a disc */

static tc_import_context_t import_context;
static tc_mqt_context_t mqt_context;
static tc_mqt_context_t play_mqt_context; /* the MQT file being decoded, */
static struct tc_play_context *play_context; /* and its decoder: NULL when no file is */
static tc_checkout_context_t checkout_context;
static tc_pd_t pd_type;
static int pcmFd;      /* the PCM file being converted */
static unsigned char *pcm_buf = NULL; /* the PCM data of a step */
static int pcmStep; /* the bytes converted in one step */
static char mqtFile[PATH_LEN + 1]; /* the MQT file being checked out */
static char usageRuleFile[PATH_LEN + 1];
static int tracksBefore; /* the tracks of the device before the check-out */
static int pdMachine;     /* PD_MACHINE_*: the recorder needs its own handling */

static int PDGetFreeArea(int scan);
static void GetHalfString(char *dst, char *src);

static int ThreadPriority(int policy)
{
	struct sched_param param;

	if (policy == SCHED_RR)
		param.sched_priority = 1;
	else
		param.sched_priority = 0;
	return pthread_setschedparam(pthread_self(), policy, &param);
}

static int ClosePD(void)
{
	if (pd_type.fd >= 0) {
		if (pd_type.type == TC_PD_NETMD && pdMachine != PD_MACHINE_SONY) {
			NetMDExclusiveLogIn(pd_type.fd, NETMD_LOGOUT);
			loggedIn = 0;
		}
		close(pd_type.fd);
	}
	pd_type.fd = -1;
	pd_type.type = PD_NONE;
	return 0;
}

/* Waits for the disc of the Net MD to hold count tracks. Returns 0, or -1 when it never does. */
static int WaitTrackCount(int count)
{
	int tries;

	for (tries = COUNT_TRIES; NetMDFileCount(pd_type.fd) != count; tries--) {
		if (tries == 0)
			return -1;
		usleep(COUNT_WAIT);
	}
	return 0;
}

/*
 * Looks in /proc/bus/usb/devices for the Net MD number index, from 0. Returns its device number and sets pd_type.type
 * and pdMachine, or returns -1.
 */
static int FindNetMD(int index)
{
	char line[1024];
	int devnum = 0;
	int vendor = 0, product = 0;
	FILE *fp;

	fp = fopen("/proc/bus/usb/devices", "rb");
	if (fp == NULL)
		return -1;
	while (fgets(line, sizeof(line), fp) != NULL) {
		if (strncmp("T:", line, 2) == 0)
			sscanf(line + USB_DEVNUM_COLUMN, "%3d", &devnum);
		else if (strncmp("P:", line, 2) == 0)
			sscanf(line, "P:  Vendor=%x ProdID=%x", &vendor, &product);
		else if (strncmp("S:  Product=Net MD", line, strlen("S:  Product=Net MD")) == 0 && index-- == 0) {
			fclose(fp);
			pd_type.type = TC_PD_NETMD;
			if (vendor == USB_VENDOR_SONY && product == USB_PRODUCT_SONY_NETMD)
				pdMachine = PD_MACHINE_SONY;
			else if (vendor == USB_VENDOR_KENWOOD && product == USB_PRODUCT_KENWOOD_NETMD)
				pdMachine = PD_MACHINE_KENWOOD;
			else
				pdMachine = PD_MACHINE_OTHER;
			return devnum;
		}
	}
	fclose(fp);
	return -1;
}

/* Opens the usbpd device, from the number first on, of the USB device devnum in pd_type.fd. Returns 0, or -1. */
static int OpenUsbpd(int first, int devnum)
{
	char name[128];
	unsigned char info[208];
	int number; /* the device number the driver gives after the device descriptor */
	int i;

	for (i = first; i < SONYUSB_MAX_DEVICES; i++) {
		if (i == 0)
			strcpy(name, "/dev/usbpd");
		else
			sprintf(name, "/dev/usbpd%d", i);
		pd_type.fd = open(name, O_RDWR);
		if (pd_type.fd < 0)
			continue;
		ioctl(pd_type.fd, SONYUSB_IOCTL_GET_DESCRIPTOR, info);
		memcpy(&number, info + USB_DT_DEVICE_SIZE, sizeof(number));
		if (number == devnum)
			return 0;
		close(pd_type.fd);
		pd_type.fd = -1;
	}
	return -1;
}

/*
 * Finds a Net MD with a disc, from the number index on, and opens it in pd_type; flags are SCANPD_*. Returns 0, or -1,
 * PD_NO_DISC or PD_CONNECTING.
 */
static int ScanPD(int index, int flags)
{
	int devnum, discs;
	int protect = 0;

	if (pd_type.fd > 0)
		close(pd_type.fd);
	pd_type.fd = -1;
	pd_type.type = PD_NONE;
	devnum = FindNetMD(index);
	if (devnum < 0) {
		loggedIn = 0;
		return -1;
	}
	if (OpenUsbpd(index, devnum) != 0)
		return -1;
	discs = NetMDGetDiscCount(pd_type.fd);
	NetMDWriteProtected(pd_type.fd, &protect);
	if (protect == 1 && !(flags & SCANPD_PROTECTED))
		discs = 0;
	if (discs < 0)
		return hadDisc ? PD_CONNECTING : -1;
	if (discs == 0) {
		hadDisc = 0;
		if (loggedIn) {
			NetMDExclusiveLogIn(pd_type.fd, NETMD_LOGOUT);
			loggedIn = 0;
		}
		if (flags & SCANPD_NO_NEXT)
			return PD_NO_DISC;
		return ScanPD(index + 1, flags);
	}
	hadDisc = 1;
	if (!loggedIn) {
		if (NetMDPower(pd_type.fd, 1, 0) == 1)
			NetMDPower(pd_type.fd, 1, 1);
		NetMDExclusiveLogIn(pd_type.fd, NETMD_LOGIN);
		loggedIn = 1;
	}
	return 0;
}

/* Copies the file src to dst. */
static void CopyFile(const char *src, const char *dst)
{
	char buf[512];
	FILE *in = fopen(src, "rb");
	FILE *out = fopen(dst, "wb");
	size_t n;

	if (in != NULL && out != NULL) {
		while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
			fwrite(buf, 1, n, out);
	}
	if (in != NULL)
		fclose(in);
	if (out != NULL)
		fclose(out);
}

/* Sets up the data of the OpenMG core. */
static int SetUpCore(void)
{
	int ret = tc_setup(RIPPING_USAGE_RULE);

	if (ret == TC_OK) {
		close(creat(OPENMG_INIT_FILE, 0666));
		sync();
	}
	return ret;
}

/*
 * Repairs the data of the OpenMG core after a failed tc_init. When they cannot be restored, the folder is put aside
 * under another name and a new one is set up from the initial data.
 */
static int RepairCore(void)
{
	struct timeval tv;
	char name[128];

	if (tc_restore() != TC_ERR_SYSTEM_DATA)
		return TC_OK;
	if (access(OPENMG_INIT_FILE, R_OK) != 0)
		return TC_ERR_SYSTEM_DATA;
	gettimeofday(&tv, NULL);
	srandom(tv.tv_sec + tv.tv_usec);
	sprintf(name, OPENMG_DIR ".%u", (unsigned int)random());
	rename(OPENMG_DIR, name);
	mkdir(OPENMG_DIR, 0755);
	mkdir(OPENMG_DIR "/ocm", 0755);
	CopyFile("/opt0/bn/openmg/ocm/LG_init.ocm", OPENMG_DIR "/ocm/LG_init.ocm");
	return SetUpCore();
}

static int IsDirectory(const char *path)
{
	struct stat st;

	return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

/* Loads the usbpd driver, opens the database and initializes the OpenMG core, setting it up when its data are missing. */
int OpenMGInit(void)
{
	int ret = TC_OK;
	int setup = 0;
	pid_t pid;

	pdMachine = PD_MACHINE_OTHER;
	pid = fork();
	if (pid == 0)
		execl("/sbin/modprobe", "/sbin/modprobe", "usbpd", NULL);
	waitpid(pid, NULL, 0);
	pd_type.fd = -1;
	pd_type.type = PD_NONE;
	if (database_init() != 0 || !IsDirectory(OPENMG_DIR "/etc") || !IsDirectory(OPENMG_DIR "/lib")) {
		ret = SetUpCore();
		if (ret != TC_OK)
			return ret;
		setup = 1;
	}
	loggedIn = 0;
	if (!coreInitialized) {
		ret = tc_init();
		if (ret != TC_OK) {
			tc_fin();
			ret = RepairCore();
			if (ret != TC_OK)
				return ret;
			ret = tc_init();
		}
		if (setup) {
			tc_fin();
			tc_init();
		}
		coreInitialized = 1;
	}
	bzero(mqtFile, sizeof(mqtFile));
	bzero(usageRuleFile, sizeof(usageRuleFile));
	sync();
	return ret;
}

int OpenMGFin(void)
{
	int ret = 0;

	if (coreInitialized)
		ret = tc_fin();
	coreInitialized = 0;
	ClosePD();
	database_close();
	if (halfTitle != NULL)
		free(halfTitle);
	halfTitle = NULL;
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

/* Checks that the track of total bytes can go to the disc, which has space bytes free. */
static int CheckTransfer(unsigned int track, unsigned int total, unsigned int space)
{
	/* about the ATRAC3 frames (1024 samples, 23 ms) in 16 KB at each bit rate */
	static const int frames[8] = { 169, 119, 84, 59, 53, 42, 38, 31 };
	tc_at3_info_t audio;
	int ret;

	if (total > space)
		return TC_ERR_DEVICE_OUT_OF_SPACE;
	ret = tc_get_audio_info(mqt_context, track, &audio);
	if (ret != TC_OK)
		return ret;
	if (audio.bitrate >= sizeof(frames) / sizeof(frames[0]))
		return TC_ERR_DEVICE_UNSUPPORTED_BITRATE;
	if (total / BLOCK_SIZE * frames[audio.bitrate] < FRAMES_PER_SECOND)
		return PD_ERR_TOO_SHORT;
	return TC_OK;
}

/* Starts the check-out of the MQT file open in mqt_context; the arguments are those of CheckoutToPDStart. */
static int StartCheckout(char *usageRule, PD_TRACK_NAME *name, PD_CHECKOUT_INFO *work, void *id, unsigned int *total)
{
	tc_right_status_t right;
	unsigned int track;
	int protect = 0;
	int ret, space;

	ret = FindATRAC3Track(mqt_context, &track);
	if (ret != TC_OK)
		return ret;
	ret = tc_get_right_status_by_context(mqt_context, track, usageRule, &right);
	if (ret != TC_OK)
		return ret;
	ScanPD(0, SCANPD_PROTECTED);
	if (pd_type.fd < 0 || pd_type.type != TC_PD_NETMD)
		return TC_ERR_DEVICE_IO;
	NetMDWriteProtected(pd_type.fd, &protect);
	if (protect != 0)
		return PD_ERR_WRITE_PROTECTED;
	if (halfTitle != NULL)
		free(halfTitle);
	halfTitle = NULL;
	if (name->half_title == NULL && name->title != NULL) {
		halfTitle = malloc(strlen(name->title) + 1);
		if (halfTitle == NULL)
			return TC_ERR_OUT_OF_MEM;
		GetHalfString(halfTitle, name->title);
		name->half_title = halfTitle;
	}
	space = PDGetFreeArea(0);
	if (space < 0)
		return TC_ERR_DEVICE_IO;
	if (right.allow_checkout_netmd != 1 || right.checkout_remaining_times == 0)
		return TC_ERR_RIGHT_CONDITION;
	tracksBefore = NetMDFileCount(pd_type.fd);
	*total = 0;
	NetMDExclusiveLogIn(pd_type.fd, NETMD_LOGIN);
	ret = tc_checkout_init_context(mqt_context, track, usageRule, &pd_type, name, &checkout_context, total);
	if (ret == TC_ERR_DEVICE_OUT_OF_SPACE && *total <= space)
		ret = TC_ERR_DEVICE_IO;
	if (ret != TC_OK)
		return ret;
	ret = CheckTransfer(track, *total, space);
	if (ret != TC_OK)
		tc_checkout_fin_context(checkout_context, work, id);
	return ret;
}

/* Starts the check-out of the MQT file path to the Net MD; total gets the bytes to transfer. */
int CheckoutToPDStart(char *path, char *usageRule, PD_TRACK_NAME *name, PD_CHECKOUT_INFO *work, void *id,
    unsigned int *total)
{
	int ret;

	ret = tc_init_mqt_context(path, &mqt_context);
	if (ret != TC_OK)
		return ret;
	ret = StartCheckout(usageRule, name, work, id, total);
	if (ret != TC_OK) {
		tc_fin_mqt_context(mqt_context);
		return ret;
	}
	strncpy(mqtFile, path, PATH_LEN);
	strncpy(usageRuleFile, usageRule, PATH_LEN);
	return TC_OK;
}

int CheckoutToPDProgress(unsigned int *step)
{
	if (pd_type.fd < 0) {
		tc_fin_mqt_context(mqt_context);
		return TC_ERR_DEVICE_IO;
	}
	return tc_checkout_progress(checkout_context, step);
}

/* Records the track checked out in the table of the device tracks, and counts its check-out. */
static void RecordCheckout(const PD_CHECKOUT_INFO *work)
{
	char contentid[2 * sizeof(work->contentid) + 1];
	char mgid[2 * sizeof(work->mgid) + 1];
	char hashid[2 * sizeof(work->hashid) + 1];
	char values[2304];
	char where[1152];

	hex_enc(work->contentid, sizeof(work->contentid), contentid);
	hex_enc(work->mgid, sizeof(work->mgid), mgid);
	hex_enc(work->hashid, sizeof(work->hashid), hashid);
	sprintf(values, "%d, '%s', '%s', '%s', '%s', '%d', '%s'", pd_type.type, mqtFile, usageRuleFile, contentid, mgid,
	    work->fileno, hashid);
	database_method("scei_jukebox_pd", "INSERT", values,
	    "pdtype, contenturi, usageruleuri, contentid, mgid, fileno, hashid");
	sync();
	sprintf(where, "url = '%s'", mqtFile);
	database_method("scei_jukebox", "UPDATE", "checkouttimes = checkouttimes + 1", where);
}

/* Ends the check-out; unless cancel, records the track in the database. */
int CheckoutToPDEnd(PD_CHECKOUT_INFO *work, void *id, int cancel)
{
	int ret = TC_ERR_DEVICE_IO;

	if (pd_type.fd >= 0) {
		ret = tc_checkout_fin_context(checkout_context, work, id);
		if (pdMachine == PD_MACHINE_KENWOOD && ret == TC_ERR_DEVICE_IO
		    && WaitTrackCount(tracksBefore + 1) == 0) {
			/* this recorder reports an error even when it has the new track */
			NetMDGetHashID(pd_type.fd, tracksBefore + 1, work->hashid);
			ret = TC_OK;
		}
	}
	if (ret != TC_OK) {
		tc_fin_mqt_context(mqt_context);
		return ret;
	}
	if (cancel)
		WaitTrackCount(tracksBefore);
	else
		RecordCheckout(work);
	bzero(mqtFile, sizeof(mqtFile));
	bzero(usageRuleFile, sizeof(usageRuleFile));
	return tc_fin_mqt_context(mqt_context);
}

/* Moves the tracks of the groups from index to count after a track was removed. */
static void NetMDEditGroupMain(int index, int count)
{
	int first, last;

	for (; index <= count; index++) {
		first = MDGroup_GetTrackNo(index, MD_FIRST_TRACK);
		last = MDGroup_GetTrackNo(index, MD_LAST_TRACK);
		if (first == MD_NO_TRACK)
			continue;
		if (first == last) {
			MDGroup_AddTrack(index, first, MD_FIRST_TRACK);
			MDGroup_RemoveTrack(index, MD_LAST_TRACK);
		} else {
			MDGroup_RemoveTrack(index, MD_LAST_TRACK);
			MDGroup_AddTrack(index, first, MD_FIRST_TRACK);
		}
	}
}

/* Updates the groups of the disc title after the count tracks were removed from the disc. */
static int NetMDEditGroup(int count, PD_CHECKIN_TRACK *tracks, char *name, char *name2)
{
	int ntracks, groups, track, single, first, last;
	int i, j;

	ntracks = NetMDFileCount(pd_type.fd);
	MDGroup_Init(name, ntracks);
	MDGroup_LoadName2(name2);
	groups = MDGroup_GetGroupCount();
	if (groups > 0) {
		for (i = 0; i < count; i++) {
			track = tracks[i].pd_track - i;
			single = 0;
			for (j = 1; j <= groups; j++) {
				first = MDGroup_GetTrackNo(j, MD_FIRST_TRACK);
				last = MDGroup_GetTrackNo(j, MD_LAST_TRACK);
				if (track < first || last < track)
					continue;
				if (first == last)
					single = 1;
				else
					single = 0;
				break;
			}
			if (j != groups + 1) {
				MDGroup_RemoveTrack(j, MD_LAST_TRACK);
				if (!single)
					j++;
				NetMDEditGroupMain(j, groups);
			} else {
				for (j = 1; j <= groups; j++) {
					if (track < MDGroup_GetTrackNo(j, MD_FIRST_TRACK)) {
						NetMDEditGroupMain(j, groups);
						break;
					}
				}
			}
		}
		NetMDSetDiscName(pd_type.fd, MDGroup_GetGroupDiscName(), 1, 0);
		NetMDSetDiscName(pd_type.fd, MDGroup_GetGroupDiscName2(), 0, NETMD_CHARSET_SJIS);
	}
	MDGroup_Free();
	return 0;
}

/* A track of the device found in the database, to check in. */
typedef struct {
	PD_CHECKOUT_INFO info;
	tc_mqt_context_t context;        /* the MQT file it was checked out from */
	char usageRule[PATH_LEN + 1];
	char oid[OID_LEN + 1];           /* its row in scei_jukebox_pd */
} CHECKIN;

/* Puts in where the condition of the rows of scei_jukebox_pd with the hash hashid. */
static void WhereHash(char *where, const unsigned char *hashid)
{
	char hex[2 * NETMD_HASH_LEN + 1];

	hex_enc(hashid, NETMD_HASH_LEN, hex);
	sprintf(where, "pdtype = %d AND hashid = '%s'", TC_PD_NETMD, hex);
}

/* Whether the row oid is that of one of the count tracks of found. */
static int IsFound(const char *oid, const CHECKIN *found, int count)
{
	int i;

	for (i = 0; i < count; i++) {
		if (strcmp(found[i].oid, oid) == 0)
			return 1;
	}
	return 0;
}

/*
 * Fills checkin and track, from the first free entry count, with the track number number of the device, when the
 * database knows the MQT file it was checked out from and that is still there. Returns the entries filled, 0 or 1, or
 * a tc_result_t when the file cannot be read.
 */
static int FindCheckin(int number, const unsigned char *hash, CHECKIN *checkin, PD_CHECKIN_TRACK *track, int count)
{
	CHECKIN *c = &checkin[count];
	char path[PATH_LEN + 1];
	char where[64];
	struct stat st;
	int rows, i, ret;

	WhereHash(where, hash);
	rows = database_method("scei_jukebox_pd", "SELECT", "oid, contenturi, usageruleuri", where);
	for (i = 0; i < rows; i++) {
		database_getvalue(c->oid, sizeof(c->oid), i, 0);
		database_getvalue(path, sizeof(path), i, 1);
		database_getvalue(c->usageRule, sizeof(c->usageRule), i, 2);
		if (stat(path, &st) != 0 || IsFound(c->oid, checkin, count))
			continue;
		ret = tc_init_mqt_context(path, &c->context);
		if (ret != TC_OK)
			return ret;
		ret = FindATRAC3Track(c->context, &track[count].track_no);
		if (ret != TC_OK) {
			tc_fin_mqt_context(c->context);
			return ret;
		}
		memcpy(c->info.hashid, hash, NETMD_HASH_LEN);
		track[count].info = &c->info;
		track[count].mqt_context = c->context;
		track[count].url = c->usageRule;
		track[count].pd_track = number;
		return 1;
	}
	return 0;
}

/* Waits for the front end to confirm the check-in of found of the count tracks. Returns 0 to go on, or -1. */
static int ConfirmCheckin(int found, int count)
{
	if (gHdpCommon.pdBusy == HDP_PD_WAIT) {
		gHdpCommon.result = found < count ? found << CHECKIN_FOUND_SHIFT : HDP_RESULT_FAILED;
		while (gHdpCommon.pdBusy == HDP_PD_WAIT)
			usleep(1000);
		if (gHdpCommon.pdBusy == HDP_PD_GIVE_UP)
			return -1;
	}
	return 0;
}

/*
 * Checks in the count tracks of the Net MD whose numbers are in tracks: each goes back to the MQT file it was checked
 * out from. checkin and list have count entries, and found gets how many of them are used.
 */
static int CheckinTracks(int count, int *tracks, CHECKIN *checkin, PD_CHECKIN_TRACK *list, int *found)
{
	unsigned char hash[16];
	char name[MD_TITLE_SIZE];
	char name2[MD_TITLE_SIZE];
	char where[96];
	int i, ret;

	NetMDExclusiveLogIn(pd_type.fd, NETMD_LOGIN);
	for (i = 0; i < count; i++) {
		ret = tc_netmd_get_hash(&pd_type, tracks[i], hash);
		if (ret != TC_OK) {
			if (NetMDGetDiscCount(pd_type.fd) <= 0)
				return ret;
			continue;
		}
		ret = FindCheckin(tracks[i], hash, checkin, list, *found);
		if (ret < 0)
			return ret;
		*found += ret;
	}
	if (*found == 0)
		return TC_ERR_MQT_NOT_FOUND;
	if (ConfirmCheckin(*found, count) != 0)
		return TC_OK;
	NetMDGetDiscName(pd_type.fd, name, 1);
	NetMDGetDiscName(pd_type.fd, name2, 0);
	ret = tc_checkin(&pd_type, *found, list);
	if (ret != TC_OK)
		return ret;
	if (PDGetTracks(1) != 0)
		NetMDEditGroup(*found, list, name, name2);
	database_method("scei_jukebox", "BEGIN", NULL, NULL);
	for (i = 0; i < *found; i++) {
		WhereHash(where, checkin[i].info.hashid);
		sprintf(where + strlen(where), " AND oid = %s", checkin[i].oid);
		database_method("scei_jukebox_pd", "DELETE", NULL, where);
	}
	database_method("scei_jukebox", "COMMIT", NULL, NULL);
	return TC_OK;
}

/* Checks in the count tracks of the device whose numbers, from 1, are in tracks. */
int CheckinFromPD(int count, int *tracks)
{
	CHECKIN *checkin;
	PD_CHECKIN_TRACK *list;
	int protect = 0;
	int found = 0;
	int i, ret;

	ScanPD(0, SCANPD_PROTECTED);
	if (pd_type.fd < 0 || pd_type.type != TC_PD_NETMD)
		return TC_ERR_DEVICE_IO;
	NetMDWriteProtected(pd_type.fd, &protect);
	if (protect != 0)
		return PD_ERR_WRITE_PROTECTED;
	checkin = calloc(count, sizeof(CHECKIN));
	list = calloc(count, sizeof(PD_CHECKIN_TRACK));
	if (checkin != NULL && list != NULL)
		ret = CheckinTracks(count, tracks, checkin, list, &found);
	else
		ret = TC_ERR_OUT_OF_MEM;
	for (i = 0; i < found; i++)
		tc_fin_mqt_context(checkin[i].context);
	free(checkin);
	free(list);
	return ret;
}

/*
 * Starts the conversion of the PCM file src to the MQT file dst in the codec mode mode; total gets the bytes to
 * convert.
 */
int PcmToMQTStart(char *src, char *dst, int mode, int stereo, unsigned int *total, unsigned int *done)
{
	/* the bytes converted in one step in each codec mode */
	static const int steps[] = { 0xa9000, 0x77000, 0x54000, 0x3b000, 0x35000, 0x2a000, 0x26000, 0x1f000 };
	int ret;

	pcmFd = open(src, O_RDONLY);
	if (pcmFd < 0)
		return TC_ERR_MQT_NOT_FOUND;
	*total = lseek(pcmFd, 0, SEEK_END);
	*done = 0;
	lseek(pcmFd, 0, SEEK_SET);
	ret = tc_import_init_context(mode, stereo, &import_context);
	if (ret == TC_OK) {
		ret = tc_import_start_track(import_context, dst, RIPPING_USAGE_RULE, *total);
		if (ret != TC_OK)
			tc_import_fin_context(import_context);
	}
	if (ret != TC_OK) {
		close(pcmFd);
		return ret;
	}
	pcmStep = steps[mode];
	return TC_OK;
}

/* Converts the next step of the PCM file; on an error it ends the conversion. */
int PcmToMQTProgress(unsigned int *total, unsigned int *done)
{
	int size = *done == 0 ? pcmStep + PCM_FIRST_STEP_EXTRA : pcmStep;
	int n, ret;

	if (pcm_buf == NULL) {
		pcm_buf = memalign(CACHE_LINE, pcmStep + PCM_FIRST_STEP_EXTRA);
		if (pcm_buf == NULL) {
			PcmToMQTEnd(1);
			return TC_ERR_OUT_OF_MEM;
		}
	}
	n = read(pcmFd, pcm_buf, size);
	if (n < 0) {
		PcmToMQTEnd(1);
		return TC_ERR_MQT_IO;
	}
	if (gHdpCommon.compressing == 0)
		ThreadPriority(SCHED_RR);
	ret = tc_import_progress(import_context, pcm_buf, n);
	ThreadPriority(SCHED_OTHER);
	if (ret != TC_OK) {
		PcmToMQTEnd(1);
		return ret;
	}
	*done += n;
	if (n != size)
		*done = *total;
	return TC_OK;
}

int PcmToMQTEnd(int cancel)
{
	int ret = TC_OK;

	close(pcmFd);
	pcmFd = -1;
	if (pcm_buf != NULL)
		free(pcm_buf);
	pcm_buf = NULL;
	if (!cancel)
		ret = tc_import_end_track(import_context);
	tc_import_fin_context(import_context);
	return ret;
}

/* Opens the MQT file path to decode it; blockSize gets the size of the buffer of MQTtoPCMProgress, -1 on error. */
int MQTtoPCMStart(char *path, char *usageRule, int *blockSize)
{
	tc_mqt_track_info_t info;
	unsigned int track;
	int ret;

	*blockSize = -1;
	MQTtoPCMEnd();
	ret = tc_init_mqt_context(path, &play_mqt_context);
	if (ret != TC_OK)
		return ret;
	ret = FindATRAC3Track(play_mqt_context, &track);
	if (ret == TC_OK) {
		ThreadPriority(SCHED_RR);
		ret = tc_play_init_context(play_mqt_context, track, usageRule, &play_context);
		ThreadPriority(SCHED_OTHER);
	}
	if (ret != TC_OK) {
		play_context = NULL;
		tc_fin_mqt_context(play_mqt_context);
		return ret;
	}
	tc_get_track_info(play_mqt_context, track, &info);
	*blockSize = info.min_buf_size;
	return TC_OK;
}

/*
 * Decodes the next block into buf (size: its size, then the bytes decoded), after moving to ms if seek. On an error it
 * closes the file.
 */
int MQTtoPCMProgress(int seek, int ms, unsigned char *buf, unsigned int *size)
{
	int ret = TC_OK;

	if (seek)
		ret = tc_seek(play_context, ms);
	if (ret == TC_OK) {
		ThreadPriority(SCHED_RR);
		ret = tc_play_progress(play_context, buf, size);
		ThreadPriority(SCHED_OTHER);
	}
	if (ret != TC_OK)
		MQTtoPCMEnd();
	return ret;
}

int MQTtoPCMEnd(void)
{
	if (play_context != NULL) {
		tc_play_fin_context(play_context);
		tc_fin_mqt_context(play_mqt_context);
		play_context = NULL;
	}
	return 0;
}

int PDAllDelete(void)
{
	int protect;
	int ret;

	ScanPD(0, SCANPD_PROTECTED);
	if (pd_type.fd < 0)
		return -1;
	ret = 0;
	if (pd_type.type == TC_PD_NETMD) {
		NetMDWriteProtected(pd_type.fd, &protect);
		if (protect != 0)
			ret = PD_ERR_WRITE_PROTECTED;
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
	char name[MD_TITLE_SIZE];
	char name2[MD_TITLE_SIZE];
	int protect;
	int ret;

	ScanPD(0, SCANPD_PROTECTED);
	if (pd_type.fd < 0)
		return -1;
	ret = 0;
	if (pd_type.type == TC_PD_NETMD) {
		NetMDWriteProtected(pd_type.fd, &protect);
		if (protect != 0)
			ret = PD_ERR_WRITE_PROTECTED;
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

/* The number of tracks on the device: -1 without a device, PD_NO_DISC or PD_CONNECTING. */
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
	if (pd_type.type == TC_PD_NETMD) {
		tracks = NetMDFileCount(pd_type.fd);
		if (pdMachine == PD_MACHINE_KENWOOD && tracks == KENWOOD_NO_DISC)
			tracks = PD_CONNECTING;
		if (tracks < 0)
			tracks = PD_CONNECTING;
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

int PDGetTrackName(char *name, int *track, int kind, int scan)
{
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
	if (name == NULL)
		return TC_ERR_OUT_OF_MEM;
	if (scan)
		ScanPD(0, SCANPD_PROTECTED);
	if (pd_type.fd < 0)
		return -1;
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
static int PDGetFreeArea(int scan)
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

/* The punctuation of the full-width characters with its half-width form. */
static const struct {
	unsigned short full;
	unsigned char half;
} sHalfWidth[] = {
	{ SJIS_IDEOGRAPHIC_SPACE, ' ' },
	{ SJIS_IDEOGRAPHIC_COMMA, HANKAKU_IDEOGRAPHIC_COMMA },
	{ SJIS_IDEOGRAPHIC_FULL_STOP, HANKAKU_IDEOGRAPHIC_FULL_STOP },
	{ SJIS_COMMA, ',' },
	{ SJIS_FULL_STOP, '.' },
	{ SJIS_MIDDLE_DOT, HANKAKU_MIDDLE_DOT },
	{ SJIS_COLON, ':' },
	{ SJIS_SEMICOLON, ';' },
	{ SJIS_QUESTION_MARK, '?' },
	{ SJIS_EXCLAMATION_MARK, '!' },
	{ SJIS_DAKUTEN, HANKAKU_DAKUTEN },
	{ SJIS_HANDAKUTEN, HANKAKU_HANDAKUTEN },
	{ SJIS_ACUTE_ACCENT, '\'' },
	{ SJIS_GRAVE_ACCENT, '`' },
	{ SJIS_CIRCUMFLEX_ACCENT, '^' },
	{ SJIS_OVERLINE, '~' },
	{ SJIS_LOW_LINE, '_' },
	{ SJIS_PROLONGED_SOUND_MARK, HANKAKU_PROLONGED_SOUND_MARK },
	{ SJIS_SOLIDUS, '/' },
	{ SJIS_REVERSE_SOLIDUS, '\\' },
	{ SJIS_WAVE_DASH, '~' },
	{ SJIS_VERTICAL_LINE, '|' },
	{ SJIS_LEFT_SINGLE_QUOTATION_MARK, '`' },
	{ SJIS_RIGHT_SINGLE_QUOTATION_MARK, '\'' },
	{ SJIS_LEFT_DOUBLE_QUOTATION_MARK, '"' },
	{ SJIS_RIGHT_DOUBLE_QUOTATION_MARK, '"' },
	{ SJIS_LEFT_PARENTHESIS, '(' },
	{ SJIS_RIGHT_PARENTHESIS, ')' },
	{ SJIS_LEFT_SQUARE_BRACKET, '[' },
	{ SJIS_RIGHT_SQUARE_BRACKET, ']' },
	{ SJIS_LEFT_CURLY_BRACKET, '{' },
	{ SJIS_RIGHT_CURLY_BRACKET, '}' },
	{ SJIS_LEFT_CORNER_BRACKET, HANKAKU_LEFT_CORNER_BRACKET },
	{ SJIS_RIGHT_CORNER_BRACKET, HANKAKU_RIGHT_CORNER_BRACKET },
	{ SJIS_PLUS_SIGN, '+' },
	{ SJIS_MINUS_SIGN, '-' },
	{ SJIS_EQUALS_SIGN, '=' },
	{ SJIS_LESS_THAN_SIGN, '<' },
	{ SJIS_GREATER_THAN_SIGN, '>' },
	{ SJIS_YEN_SIGN, '\\' },
	{ SJIS_DOLLAR_SIGN, '$' },
	{ SJIS_PERCENT_SIGN, '%' },
	{ SJIS_NUMBER_SIGN, '#' },
	{ SJIS_AMPERSAND, '&' },
	{ SJIS_ASTERISK, '*' },
	{ SJIS_COMMERCIAL_AT, '@' },
};

/*
 * The half-width form of each full-width katakana, from SJIS_KATAKANA_SMALL_A to SJIS_KATAKANA_VU: the character and the
 * sound mark that follows it, if any. half is 0 for those without a half-width form.
 */
static const struct {
	unsigned char half;
	unsigned char mark;
} sHalfKatakana[] = {
	/* a i u e o, small and full size */
	{ 0xa7, 0 },
	{ 0xb1, 0 },
	{ 0xa8, 0 },
	{ 0xb2, 0 },
	{ 0xa9, 0 },
	{ 0xb3, 0 },
	{ 0xaa, 0 },
	{ 0xb4, 0 },
	{ 0xab, 0 },
	{ 0xb5, 0 },
	/* ka ga ki gi ku gu ke ge ko go */
	{ 0xb6, 0 },
	{ 0xb6, HANKAKU_DAKUTEN },
	{ 0xb7, 0 },
	{ 0xb7, HANKAKU_DAKUTEN },
	{ 0xb8, 0 },
	{ 0xb8, HANKAKU_DAKUTEN },
	{ 0xb9, 0 },
	{ 0xb9, HANKAKU_DAKUTEN },
	{ 0xba, 0 },
	{ 0xba, HANKAKU_DAKUTEN },
	/* sa za shi ji su zu se ze so zo */
	{ 0xbb, 0 },
	{ 0xbb, HANKAKU_DAKUTEN },
	{ 0xbc, 0 },
	{ 0xbc, HANKAKU_DAKUTEN },
	{ 0xbd, 0 },
	{ 0xbd, HANKAKU_DAKUTEN },
	{ 0xbe, 0 },
	{ 0xbe, HANKAKU_DAKUTEN },
	{ 0xbf, 0 },
	{ 0xbf, HANKAKU_DAKUTEN },
	/* ta da chi di, small tu, tu du te de to do */
	{ 0xc0, 0 },
	{ 0xc0, HANKAKU_DAKUTEN },
	{ 0xc1, 0 },
	{ 0xc1, HANKAKU_DAKUTEN },
	{ 0xaf, 0 },
	{ 0xc2, 0 },
	{ 0xc2, HANKAKU_DAKUTEN },
	{ 0xc3, 0 },
	{ 0xc3, HANKAKU_DAKUTEN },
	{ 0xc4, 0 },
	{ 0xc4, HANKAKU_DAKUTEN },
	/* na ni nu ne no */
	{ 0xc5, 0 },
	{ 0xc6, 0 },
	{ 0xc7, 0 },
	{ 0xc8, 0 },
	{ 0xc9, 0 },
	/* ha ba pa, hi bi pi, hu bu pu, he be pe, ho bo po */
	{ 0xca, 0 },
	{ 0xca, HANKAKU_DAKUTEN },
	{ 0xca, HANKAKU_HANDAKUTEN },
	{ 0xcb, 0 },
	{ 0xcb, HANKAKU_DAKUTEN },
	{ 0xcb, HANKAKU_HANDAKUTEN },
	{ 0xcc, 0 },
	{ 0xcc, HANKAKU_DAKUTEN },
	{ 0xcc, HANKAKU_HANDAKUTEN },
	{ 0xcd, 0 },
	{ 0xcd, HANKAKU_DAKUTEN },
	{ 0xcd, HANKAKU_HANDAKUTEN },
	{ 0xce, 0 },
	{ 0xce, HANKAKU_DAKUTEN },
	{ 0xce, HANKAKU_HANDAKUTEN },
	/* ma mi, no character, mu me mo */
	{ 0xcf, 0 },
	{ 0xd0, 0 },
	{ 0, 0 },
	{ 0xd1, 0 },
	{ 0xd2, 0 },
	{ 0xd3, 0 },
	/* ya yu yo, small and full size */
	{ 0xac, 0 },
	{ 0xd4, 0 },
	{ 0xad, 0 },
	{ 0xd5, 0 },
	{ 0xae, 0 },
	{ 0xd6, 0 },
	/* ra ri ru re ro */
	{ 0xd7, 0 },
	{ 0xd8, 0 },
	{ 0xd9, 0 },
	{ 0xda, 0 },
	{ 0xdb, 0 },
	/* small wa, wa wi we wo n vu */
	{ 0, 0 },
	{ 0xdc, 0 },
	{ 0, 0 },
	{ 0, 0 },
	{ 0xa6, 0 },
	{ 0xdd, 0 },
	{ 0xb3, HANKAKU_DAKUTEN },
};

/* Copies src to dst with the hiragana changed to katakana. */
static void HiraganaToKatakana(const char *src, char *dst)
{
	unsigned char *p = (unsigned char *)src;
	unsigned char *q = (unsigned char *)dst;

	for (; *p != '\0'; p++, q++) {
		unsigned short c = (p[0] << 8) | p[1];

		if (c >= SJIS_HIRAGANA_SMALL_A && c <= SJIS_HIRAGANA_MI)
			c += SJIS_KATAKANA_SMALL_A - SJIS_HIRAGANA_SMALL_A;
		else if (c >= SJIS_HIRAGANA_MU && c <= SJIS_HIRAGANA_N)
			c += SJIS_KATAKANA_MU - SJIS_HIRAGANA_MU; /* the katakana skip 0x837f after mi */
		else {
			*q = *p;
			continue;
		}
		p++;
		*q++ = c >> 8;
		*q = c;
	}
	*q = '\0';
}

/* Copies src to dst with the full-width katakana, punctuation, digits and letters in half-width. */
static void FullToHalfWidth(const char *src, char *dst)
{
	unsigned char *p = (unsigned char *)src;
	unsigned char *q = (unsigned char *)dst;
	unsigned int k;

	for (; *p != '\0'; p++) {
		if (p[0] == SJIS_LEAD(SJIS_KATAKANA_SMALL_A) && p[1] >= SJIS_TRAIL(SJIS_KATAKANA_SMALL_A)
		    && p[1] <= SJIS_TRAIL(SJIS_KATAKANA_VU)
		    && sHalfKatakana[p[1] - SJIS_TRAIL(SJIS_KATAKANA_SMALL_A)].half != 0) {
			p++;
			k = *p - SJIS_TRAIL(SJIS_KATAKANA_SMALL_A);
			*q++ = sHalfKatakana[k].half;
			if (sHalfKatakana[k].mark != 0)
				*q++ = sHalfKatakana[k].mark;
		} else if (p[0] == SJIS_LEAD(SJIS_DIGIT_ZERO)
		    && (p[1] >= SJIS_TRAIL(SJIS_DIGIT_ZERO) && p[1] <= SJIS_TRAIL(SJIS_DIGIT_NINE))) {
			/* digits */
			p++;
			*q++ = *p - (SJIS_TRAIL(SJIS_DIGIT_ZERO) - '0');
		} else if (p[0] == SJIS_LEAD(SJIS_CAPITAL_A)
		    && (p[1] >= SJIS_TRAIL(SJIS_CAPITAL_A) && p[1] <= SJIS_TRAIL(SJIS_CAPITAL_Z))) {
			/* capital letters */
			p++;
			*q++ = *p - (SJIS_TRAIL(SJIS_CAPITAL_A) - 'A');
		} else if (p[0] == SJIS_LEAD(SJIS_SMALL_A)
		    && (p[1] >= SJIS_TRAIL(SJIS_SMALL_A) && p[1] <= SJIS_TRAIL(SJIS_SMALL_Z))) {
			/* small letters */
			p++;
			*q++ = *p - (SJIS_TRAIL(SJIS_SMALL_A) - 'a');
		} else {
			for (k = 0; k < sizeof(sHalfWidth) / sizeof(sHalfWidth[0]); k++) {
				if (SJIS_IS(p, sHalfWidth[k].full))
					break;
			}
			if (k < sizeof(sHalfWidth) / sizeof(sHalfWidth[0])) {
				p++;
				*q++ = sHalfWidth[k].half;
			} else {
				*q++ = *p;
			}
		}
	}
	*q = '\0';
}

/* Makes str half-width; it becomes empty when one of its characters has no half-width form. */
static void Conv2Half(char *str)
{
	char *buf = malloc(strlen(str) * 2 + 1);
	int i;

	HiraganaToKatakana(str, buf);
	strcpy(str, buf);
	FullToHalfWidth(str, buf);
	for (i = 0; buf[i] != '\0'; i++) {
		if (SJIS_IS_LEAD((unsigned char)buf[i])) {
			buf[0] = '\0';
			break;
		}
	}
	strcpy(str, buf);
	free(buf);
}

/* Copies src to dst in half-width characters, with a space for each character the Net MD cannot show. */
static void GetHalfString(char *dst, char *src)
{
	unsigned char *buf;
	int len, i;

	strcpy(dst, src);
	Conv2Half(dst);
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
