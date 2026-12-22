/*
 * The player module (/opt0/bn/modules/player.so, installed by the language pack): one variadic Small native,
 * playerExecCommand, that hands a player command and its arguments to CPlayControl.
 */

#include <stdio.h>
#include "amx.h"
#include "ime/conkbd.h"
#include "app/jobinit2.h"
#include "natives/sndextension.h"
#include "modules/player/PlayControl.h"

static int playerInitFlag = 0;
static CPlayControl *s_playControl;

extern "C" void Init()
{
	int ret;

	if (playerInitFlag)
		return;
	gHdpCommon.omgState = 0;
	s_playControl = new CPlayControl;
	if (s_playControl != NULL) {
		ret = s_playControl->InitInstance(g_dspFd);
		if (ret != 0) {
			printf("InitModule failed: %d\n", ret);
			return;
		}
	}
	myUsbKeyboard_Init(gBindKeytableDisableLnRn);
	playerInitFlag = 1;
}

extern "C" void Exit()
{
	if (!playerInitFlag)
		return;
	if (s_playControl->ExitInstance() != 0) {
		printf("ExitModule failed\n");
		return;
	}
	delete s_playControl;
	myUsbKeyboard_Init(gBindKeytableDefault);
	playerInitFlag = 0;
}

/* playerExecCommand(command, ...): the arguments go to the command by address. */
static cell AMX_NATIVE_CALL playerExecCommand(AMX *amx, cell *params)
{
	void *argv[32];
	cell *addr;
	int argc, i;

	if (!playerInitFlag)
		return 1;
	argc = params[0] / sizeof(cell);
	for (i = 0; i < argc; i++) {
		amx_GetAddr(amx, params[i + 1], &addr);
		argv[i] = addr;
	}
	return s_playControl->ExecCommand(argc, argv);
}

AMX_NATIVE_INFO FuncTable[] = {
	{ "playerExecCommand", playerExecCommand },
	{ 0, 0 },
};
