/*
 * CPlayControl: the command dispatcher of the player module, between the native playerExecCommand and the CD player
 * (cdp), the hard disk player (hdp), the ripper and the level meters (dsp).
 */

#ifndef PLAYCONTROL_H
#define PLAYCONTROL_H

#include <pthread.h>
#include "modules/player/cdp_common.h"
#include "modules/player/hdp_common.h"
#include "modules/player/libdatabase.h"

class CPlayControl {
public:
	CPlayControl();
	virtual ~CPlayControl();

	int InitInstance(int dspFd);
	int ExitInstance();
	int MainLoop();
	int GetCdvdstatFd();
	int GetDspFd();
	int ExecCommand(int argc, void **argv);

private:
	int RippingStart(int mode, char *path);
	void RippingGetStat(int *state, int *track, int *percent);
	void RippingCancel();
	int CdpCommand(int command, int arg);
	int HdpCommand(int command, int arg);
	int JukeboxCommand(int command, int arg);
	CDP_STATS *GetCdpCommAddr();
	CDRIP *GetCdripCommAddr();
	HDP_COMMON *GetHdpCommAddr();
	void GetLevelL(int mode, int *level);
	void GetLevelR(int mode, int *level);
	int SetLevelMeter(int mode, int level);

	int m_cdvdstatFd; /* /dev/ps2cdvdstat */
	int m_dspFd;
	int m_repeat; /* the preferences of /opt1/MusicCh/.pref, with gHdpCommon.quality */
	int m_shuffle;
	int m_ripAll; /* passed to CdRippingStart */
};

#endif
