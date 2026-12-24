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
	int ExecCommand(int argc, void **argv);

private:
	void UnitCommand(int unit, int command, int arg);
	int StartPlayers();
	int StartRipping();
	void SetPrefs(int quality, int repeat, int shuffle);
	void LoadPrefs();
	void SavePrefs();
	int CdpCommand(int command, int arg);
	int JukeboxCommand(int command, int arg);
	int GetMeter(int mode, int peak);

	int m_cdvdstatFd; /* /dev/ps2cdvdstat */
	int m_dspFd;
	int m_repeat; /* the preferences of /opt1/MusicCh/.pref, with gHdpCommon.quality */
	int m_shuffle;
};

#endif
