/*
Copyright (C) 1996-1997 Id Software, Inc.
Copyright (C) 2020 Asakura Reiko

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

#include "../../nzportable_def.h"
#include "errno.h"
#include "net_dgrm.h"
#include "net_adhoc.h"
#include "../../net_adhoc.h"
#include <vitasdk.h>
#include <psp2/message_dialog.h>
#include <psp2/netcheck_dialog.h>

#define DEBUG


uint8_t is_uma0 = 0;
int tex_cache = 0;

int antialiasing;
uint8_t netcheck_dialog_running;
uint8_t proto_idx;

static int adhoc_dialog_result;
static SceNetAdhocctlGroupName adhoc_group;

static int NET_VitaSelectDriver (int driver)
{
	int previous = net_driverlevel;

	Datagram_Shutdown ();
	proto_idx = driver;
	net_driverlevel = 1;
	Datagram_Init ();
	net_driverlevel = previous;

	return net_landrivers[driver].initialized ? 1 : -1;
}

static int NET_VitaAdhocError (const char *operation, int result)
{
	Con_Printf ("Ad-Hoc: %s failed (%08X).\n", operation, (unsigned int)result);
	NET_VitaSelectDriver (0);
	return -1;
}

int NET_SetAdhoc (qboolean adhoc, qboolean hosting)
{
	SceNetAdhocctlAdhocId identity;
	SceNetCheckDialogParam param;
	int result;

	(void)hosting;

	if (sv.active || cls.state == ca_connected || slistInProgress)
		return -1;
	if (netcheck_dialog_running)
		return 0;
	if (!adhoc)
	{
		adhoc_dialog_result = 0;
		return net_landrivers[0].initialized ? 1 : NET_VitaSelectDriver (0);
	}
	if (adhoc_dialog_result)
	{
		result = adhoc_dialog_result;
		adhoc_dialog_result = 0;
		return result;
	}
	if (net_landrivers[1].initialized && AdHoc_Healthy ())
		return 1;

	Datagram_Shutdown ();

	result = sceNetAdhocInit ();
	if (result < 0)
		return NET_VitaAdhocError ("sceNetAdhocInit", result);

	memset (&identity, 0, sizeof(identity));
	identity.type = SCE_NET_ADHOCCTL_ADHOCTYPE_PRODUCT_ID;
	memcpy (identity.data, NZP_ADHOC_PRODUCT, sizeof(identity.data));
	result = sceNetAdhocctlInit (&identity);
	if (result < 0)
	{
		sceNetAdhocTerm ();
		return NET_VitaAdhocError ("sceNetAdhocctlInit", result);
	}

	sceNetCheckDialogParamInit (&param);
	memset (&adhoc_group, 0, sizeof(adhoc_group));
	memcpy (adhoc_group.data, NZP_ADHOC_GROUP, sizeof(NZP_ADHOC_GROUP) - 1);
	memcpy (param.npCommunicationId.data, identity.data, sizeof(param.npCommunicationId.data));
	param.mode = SCE_NETCHECK_DIALOG_MODE_PSP_ADHOC_CONN;
	param.groupName = &adhoc_group;
	param.timeoutUs = 10000000;

	result = sceNetCheckDialogInit (&param);
	if (result < 0)
	{
		sceNetAdhocctlTerm ();
		sceNetAdhocTerm ();
		return NET_VitaAdhocError ("sceNetCheckDialogInit", result);
	}

	netcheck_dialog_running = 1;
	return 0;
}

static void NET_VitaPollAdhoc (void)
{
	SceNetCheckDialogResult result;
	int status;

	if (!netcheck_dialog_running || sceNetCheckDialogGetStatus () != SCE_COMMON_DIALOG_STATUS_FINISHED)
		return;

	memset (&result, 0, sizeof(result));
	status = sceNetCheckDialogGetResult (&result);
	sceNetCheckDialogTerm ();
	netcheck_dialog_running = 0;

	if (status >= 0)
		status = result.result;

	if (status == SCE_COMMON_DIALOG_RESULT_OK)
	{
		adhoc_dialog_result = NET_VitaSelectDriver (1);
		if (adhoc_dialog_result > 0)
			return;

		Con_Printf ("Ad-Hoc: could not open the control socket.\n");
	}
	else
		Con_Printf ("Ad-Hoc: system dialog ended with %08X.\n", (unsigned int)status);

	sceNetAdhocctlTerm ();
	sceNetAdhocTerm ();
	NET_VitaSelectDriver (0);
	adhoc_dialog_result = -1;
}

extern int gl_ssaa;
extern int m_state;

// Running a dedicated server?
qboolean isDedicated = false;

// Mods support
int max_mod_idx = -1;

int old_char;
extern int setup_cursor;
extern int lanConfig_cursor;
int isKeyboard;
extern cvar_t psvita_touchmode;
cvar_t vid_vsync = {"vid_vsync", "1", true};
extern int scr_width;
extern int scr_height;
int cfg_width;
int cfg_height;

uint64_t initialTime = 0;
int hostInitialized = 0;
static qboolean sys_vgl_initialized;
SceCtrlData pad, oldpad;
/*
===============================================================================

FILE IO

===============================================================================
*/

#define PLATFORM_PSVITA	0x00010000

#define MAX_HANDLES             10
FILE    *sys_handles[MAX_HANDLES];

int Sys_FindHandle(void)
{
	int i;

	for (i=1;i<MAX_HANDLES;i++)
		if (!sys_handles[i]) return i;
	Sys_Error("out of handles");
	return -1;
}

void Log(const char *format, ...) {
#ifdef DEBUG
	__gnuc_va_list arg;
	int done;
	va_start(arg, format);
	char msg[512];
	done = vsnprintf(msg, sizeof(msg) - 1, format, arg);
	va_end(arg);
	int i;
	strcat(msg, "\n");
	FILE* f = NULL;
	if (is_uma0) f = fopen("uma0:/data/nzp/log.txt", "a+");
	else f = fopen("ux0:/data/nzp/log.txt", "a+");
	if (f != NULL) {
		fwrite(msg, 1, strlen(msg), f);
		fclose(f);
	}
#endif
}

int Sys_FileLength(FILE *f)
{
	int             pos;
	int             end;

	pos = ftell(f);
	fseek(f, 0, SEEK_END);
	end = ftell(f);
	fseek(f, pos, SEEK_SET);

	return end;
}

int Sys_FileOpenRead(char *path, int *hndl)
{
	FILE    *f;
	int             i;

	i = Sys_FindHandle();

	f = fopen(path, "rb");
	if (!f)
	{
		*hndl = -1;
		return -1;
	}
	sys_handles[i] = f;
	*hndl = i;

	return Sys_FileLength(f);
}

int Sys_FileOpenWrite(char *path)
{
	FILE    *f;
	int             i;

	i = Sys_FindHandle();

	f = fopen(path, "wb");
	if (!f)
		Sys_Error("Error opening %s: %s", path, strerror(errno));
	sys_handles[i] = f;

	return i;
}

void Sys_FileClose(int handle)
{
	fclose(sys_handles[handle]);
	sys_handles[handle] = NULL;
}

void Sys_FileSeek(int handle, int position)
{
	fseek(sys_handles[handle], position, SEEK_SET);
}

int Sys_FileRead(int handle, void *dest, int count)
{
	return fread(dest, 1, count, sys_handles[handle]);
}

int Sys_FileWrite(int handle, void *data, int count)
{
	return fwrite(data, 1, count, sys_handles[handle]);
}

int     Sys_FileTime(char *path)
{
	FILE    *f;

	f = fopen(path, "rb");
	if (f)
	{
		fclose(f);
		return 1;
	}

	return -1;
}

void Sys_mkdir(char *path)
{
	sceIoMkdir(path, 0777);
}








/*
===============================================================================

SYSTEM IO

===============================================================================
*/

void Sys_MakeCodeWriteable(unsigned long startaddr, unsigned long length)
{
}

void Sys_Quit(void)
{
	Host_Shutdown();
	sceKernelExitProcess(0);
}

void Sys_PrintSystemInfo(void)
{
	Con_Printf ("PSVita NZP v%4.1f (DOL: "__TIME__" "__DATE__")\n", (float)(VERSION));
}


void Sys_SystemError(char *error)
{
    char text[384], message[SCE_MSG_DIALOG_USER_MSG_SIZE];
    int page = 0;
    qboolean more;
    FILE *f = fopen(is_uma0 ? "uma0:/data/nzp/log.txt" : "ux0:/data/nzp/log.txt", "a");
    if (f)
    {
        fprintf(f, "%s\n", error);
        fclose(f);
    }

    if (!sys_vgl_initialized)
    {
        vglInitExtended(0x100000, 960, 544, 0x1000000, SCE_GXM_MULTISAMPLE_NONE);
        sys_vgl_initialized = true;
    }
    do
    {
        SceMsgDialogParam param;
        SceMsgDialogUserMessageParam user = {0};
        more = Sys_ErrorPage(error, page, 40, 7, text, sizeof(text));
        snprintf(message, sizeof(message), "Vril Engine Exception - page %d\n%s\nOK: %s",
            ++page, text, more ? "next page" : "quit");
        sceMsgDialogParamInit(&param);
        param.mode = SCE_MSG_DIALOG_MODE_USER_MSG;
        user.buttonType = SCE_MSG_DIALOG_BUTTON_TYPE_OK;
        user.msg = message;
        param.userMsgParam = &user;
        if (sceMsgDialogInit(&param) < 0)
            break; // The complete report is still available in log.txt.
        while (sceMsgDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED)
            vglSwapBuffers(GL_TRUE);
        sceMsgDialogTerm();
    } while (more);
    Sys_Quit();
}

void Sys_Printf(char *fmt, ...)
{
#ifdef DEBUG
	if (hostInitialized)
		return;

	va_list argptr;
	char buf[256];
	va_start(argptr, fmt);
	vsnprintf(buf, sizeof(buf), fmt, argptr);
	va_end(argptr);
	Log("%s", buf);
#endif

}

char *Sys_ConsoleInput(void)
{
	return NULL;
}

void Sys_Sleep(void)
{
}

#include <psp2/rtc.h>
double Sys_FloatTime(void)
{
    static SceRtcTick initial_tick = { 0 };
    static double tick_freq = 0.0;

    SceRtcTick current_tick;

    if (tick_freq == 0.0)
        tick_freq = (double)sceRtcGetTickResolution(); // ticks per second

    sceRtcGetCurrentTick(&current_tick);

    if (initial_tick.tick == 0)
        initial_tick = current_tick;

    return (double)(current_tick.tick - initial_tick.tick) / tick_freq;
}

void Sys_HighFPPrecision(void)
{
}

void Sys_LowFPPrecision(void)
{
}

/*
===============================================================================

KEYS & INPUTS

===============================================================================
*/
typedef struct
{
	int	    button;
	int		key;
} psvita_buttons;

#define MAX_PSVITA_KEYS 12
psvita_buttons KeyTable[MAX_PSVITA_KEYS] =
{
	{ SCE_CTRL_SELECT, K_SELECT },
	{ SCE_CTRL_START, K_START },

	{ SCE_CTRL_UP, K_UPARROW },
	{ SCE_CTRL_DOWN, K_DOWNARROW},
	{ SCE_CTRL_LEFT, K_LEFTARROW },
	{ SCE_CTRL_RIGHT, K_RIGHTARROW },
	{ SCE_CTRL_LTRIGGER, K_LTRIGGER },
	{ SCE_CTRL_RTRIGGER, K_RTRIGGER },

	{ SCE_CTRL_SQUARE, K_LEFTFACE },
	{ SCE_CTRL_TRIANGLE, K_TOPFACE },
	{ SCE_CTRL_CROSS, K_BOTTOMFACE },
	{ SCE_CTRL_CIRCLE, K_RIGHTFACE }
};

void PSP2_KeyDown(int keys) {
	int i;
	for (i = 0; i < MAX_PSVITA_KEYS; i++) {
		if (keys & KeyTable[i].button) {
				Key_Event(KeyTable[i].key, true);
		}
	}
}

void PSP2_KeyUp(int keys, int oldkeys) {
	int i;
	for (i = 0; i < MAX_PSVITA_KEYS; i++) {
		if ((!(keys & KeyTable[i].button)) && (oldkeys & KeyTable[i].button)) {
			Key_Event(KeyTable[i].key, false);
		}
	}
}

void Sys_SendKeyEvents(void)
{
	sceCtrlPeekBufferPositive(0, &pad, 1);
	int kDown = pad.buttons;
	int kUp = oldpad.buttons;

	if (kDown)
		PSP2_KeyDown(kDown);
	if (kUp != kDown)
		PSP2_KeyUp(kDown, kUp);

	if (psvita_touchmode.value == 0)
	{
		// Touchscreen support for game status showing
		SceTouchData touch;
		sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1);
		Key_Event(K_TOUCH, touch.reportNum > 0 ? true : false);
	}
	oldpad = pad;
}

//=============================================================================
int _newlib_heap_size_user = 192 * 1024 * 1024;
char* mod_path = NULL;
char mp_path[32];

static uint16_t title[SCE_IME_DIALOG_MAX_TITLE_LENGTH];
static uint16_t initial_text[SCE_IME_DIALOG_MAX_TEXT_LENGTH];
static uint16_t input_text[SCE_IME_DIALOG_MAX_TEXT_LENGTH + 1];
char title_keyboard[256];

void ascii2utf(uint16_t* dst, char* src){
	if(!src || !dst)return;
	while(*src)*(dst++)=(*src++);
	*dst=0x00;
}

void utf2ascii(char* dst, uint16_t* src){
	if(!src || !dst)return;
	while(*src)*(dst++)=(*(src++))&0xFF;
	*dst=0x00;
}

void simulateKeyPress(char* text){
	
	//We first delete the current text
	int i;
	for (i=0;i<100;i++){
		Key_Event(K_DELETE, true);
		Key_Event(K_DELETE, false);
	}
	
	while (*text){
		Key_Event(*text, true);
		Key_Event(*text, false);
		text++;
	}
}

#define		MAXCMDLINE	256	// If changed, don't forget to change it in keys.c too!!
extern	char	key_lines[32][MAXCMDLINE];
extern	int		edit_line;

bool CheckForMod(char* dir)
{
	int dd = sceIoDopen(dir);
	SceIoDirent entry;
	int res;
	bool ret = false;

	while ((res = sceIoDread(dd, &entry)) > 0 && (!ret))
		if ( strstr(strtolower(entry.d_name),".pak") != NULL || !strcmp(strtolower(entry.d_name), "progs.dat") ) ret = true;	// Enable checks for progs.dat only mods
	
	sceIoDclose(dd);
	return ret;
}

#ifndef sceKernelChangeThreadVfpException
int sceKernelChangeThreadVfpException(SceUInt32 clear, SceUInt32 set);
#endif
int quake_main (unsigned int argc, void* argv){
	// cl_entities = malloc(sizeof(entity_t) * MAX_EDICTS);
	// cl_temp_entities = malloc(sizeof(entity_t) * MAX_TEMP_ENTITIES);
	// cl_efrags = malloc(sizeof(efrag_t) * MAX_EFRAGS);

	// Checking for uma0 support
	FILE *f = fopen("uma0:/data/nzp/nzp/pak0.pak", "rb");
	if (f) {
		fclose(f);
		is_uma0 = 1;
	}
	
	// Initializing stuffs
	scePowerSetArmClockFrequency(444);
	scePowerSetBusClockFrequency(222);
	scePowerSetGpuClockFrequency(222);
	scePowerSetGpuXbarClockFrequency(166);
	sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
	sceSysmoduleLoadModule(SCE_SYSMODULE_PSPNET_ADHOC);
	sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
	sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, 1);
	sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, 1);
	sceAppUtilInit(&(SceAppUtilInitParam){}, &(SceAppUtilBootParam){});
	SceCommonDialogConfigParam cmnDlgCfgParam;
	sceCommonDialogConfigParamInit(&cmnDlgCfgParam);
	sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, (int *)&cmnDlgCfgParam.language);
	sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, (int *)&cmnDlgCfgParam.enterButtonAssign);
	sceCommonDialogSetConfigParam(&cmnDlgCfgParam);

	const float tickRate = 1.0f / sceRtcGetTickResolution();
	static quakeparms_t    parms;
	
	cfg_width = scr_width;
	cfg_height = scr_height;
	
	// Initializing vitaGL
	//vglUseTripleBuffering(GL_FALSE);
	// The fixed-function renderer uses glBegin/glEnd, which requires a
	// non-zero vitaGL legacy/immediate-mode pool.
	vglInitExtended(0x100000, 960, 544, 0x1000000, SCE_GXM_MULTISAMPLE_4X);
    sys_vgl_initialized = true;

	gl_ssaa = 1;
	
	// Official mission packs support
	SceAppUtilAppEventParam eventParam;
	memset(&eventParam, 0, sizeof(SceAppUtilAppEventParam));
	sceAppUtilReceiveAppEvent(&eventParam);
	if (eventParam.type == 0x05) {
		char *int_argv[16];
		int_argv[0] = int_argv[2] = "";
		char buffer[2048];
		memset(buffer, 0, 2048);
		sceAppUtilAppEventParseLiveArea(&eventParam, buffer);
		if (strstr(buffer, "custom") != NULL) {
			memset(input_text, 0, (SCE_IME_DIALOG_MAX_TEXT_LENGTH + 1) << 1);
			memset(initial_text, 0, (SCE_IME_DIALOG_MAX_TEXT_LENGTH) << 1);
			sprintf(title_keyboard, "Insert args list");
			ascii2utf(title, title_keyboard);
			SceImeDialogParam param;
			sceImeDialogParamInit(&param);
			param.supportedLanguages = 0x0001FFFF;
			param.languagesForced = SCE_TRUE;
			param.type = SCE_IME_TYPE_BASIC_LATIN;
			param.title = title;
			param.maxTextLength = SCE_IME_DIALOG_MAX_TEXT_LENGTH;
			param.initialText = initial_text;
			param.inputTextBuffer = input_text;
			sceImeDialogInit(&param);
			while (sceImeDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED) {
				vglSwapBuffers(GL_TRUE);
			}
			SceCommonDialogStatus status = sceImeDialogGetStatus();
			SceImeDialogResult result;
			memset(&result, 0, sizeof(SceImeDialogResult));
			sceImeDialogGetResult(&result);
			if (result.button == SCE_IME_DIALOG_BUTTON_ENTER)
			{
				utf2ascii(title_keyboard, input_text);
				if (strlen(title_keyboard) > 1) {
					int int_argc = 2;
					int_argv[1] = title_keyboard;
					char *ptr = title_keyboard;
					for (;;) {
						char *space = strstr(ptr, " ");
						if (space == NULL) break;
						*space = 0;
						int_argv[int_argc++] = ptr = space + 1;
					}
					int_argv[int_argc++] = "";
					COM_InitArgv(int_argc, int_argv);
				} else COM_InitArgv(argc, argv);
			} else COM_InitArgv(argc, argv);
			sceImeDialogTerm();
		} else {
			int_argv[1] = buffer;
			COM_InitArgv(3, int_argv);
			sprintf(mp_path, "%s", &buffer[1]);
			mod_path = mp_path;
		}
	} else COM_InitArgv(argc, argv);
	
	if (is_uma0) parms.basedir = "uma0:/data/nzp/";
	else parms.basedir = "ux0:/data/nzp/";
	
	// Initializing empty ModList
	//mods = NULL;
	int i = 0;
	int max_idx = -1;
	
	// Scanning main folder in search of mods
	// int dd = sceIoDopen(parms.basedir);
	// SceIoDirent entry;
	// int res;
	// while (sceIoDread(dd, &entry) > 0){
	// 	if (SCE_S_ISDIR(entry.d_stat.st_mode)){
	// 		if (CheckForMod(va("%s/%s", parms.basedir, entry.d_name))){
	// 			mods = addMod(entry.d_name, mods);
	// 			max_mod_idx++;
	// 		}
	// 	}
	// }
	// sceIoDclose(dd);
	
	// Bat files support
	if (COM_CheckParm("-bat"))
	{
		char *int_argv[16];
		int_argv[0] = "";
		int t = COM_CheckParm("-bat") + 1;
		if (t < com_argc) {
			char fname[128];
			sprintf(fname, "%s/%s.bat", parms.basedir, com_argv[t]);
			SceUID fd = sceIoOpen(fname, SCE_O_RDONLY, 0777);
			if (fd >= 0) {
				int size = sceIoLseek32(fd, 0, SCE_SEEK_END);
				char bat_args[2048];
				sceIoLseek32(fd, 0, SCE_SEEK_SET);
				sceIoRead(fd, bat_args, size);
				sceIoClose(fd);
				bat_args[size] = 0;
				int int_argc = 2;
				char *ptr = strstr(bat_args, "quake") + 6;
				int_argv[1] = ptr;
				for (;;) {
					char *space = strstr(ptr, " ");
					if (space == NULL) break;
					*space = 0;
					int_argv[int_argc++] = ptr = space + 1;
				}
				int_argv[int_argc++] = "";
				COM_InitArgv(int_argc, int_argv);
			}
		}
	}
	
	// Texture cache
	if (COM_CheckParm("-no_tex_cache"))
		tex_cache = 0;
	
	if (COM_CheckParm("-mem"))
	{
		int t = COM_CheckParm("-mem") + 1;
		if (t < com_argc)
			parms.memsize = atoi(com_argv[t]) * 1024 * 1024;
	} else
		parms.memsize = 64 * 1024 * 1024;
	
	parms.membase = malloc(parms.memsize);

	parms.argc = com_argc;
	parms.argv = com_argv;

	Host_Init(&parms);
	hostInitialized = 1;
	
	// Setting PSN Account if it's his first time
	if (!strcmp(cl_name.string, "player"))
	{
		char nickname[32];
		sceAppUtilSystemParamGetString(SCE_SYSTEM_PARAM_ID_USERNAME, nickname, SCE_SYSTEM_PARAM_USERNAME_MAXSIZE);

		static char cmd[256];
		sprintf(cmd, "_cl_name \"%s\"\n", nickname);
		Cbuf_AddText(cmd);
	}

	Cbuf_AddText("exec config.cfg\n");

	vglWaitVblankStart(vid_vsync.value);
	int old_vsync = vid_vsync.value;
	
	SceRtcTick lastTick;
	sceRtcGetCurrentTick(&lastTick);
	
	// Disabling all FPU exceptions traps on main thread
	sceKernelChangeThreadVfpException(0x0800009FU, 0x0);

	while (1)
	{
		// Changing V-Sync setting in realtime
		if (old_vsync != vid_vsync.value) {
			vglWaitVblankStart(vid_vsync.value);
			old_vsync = vid_vsync.value;
		}
		
		// Prevent screen power-off
		sceKernelPowerTick(0);

		NET_VitaPollAdhoc ();

		// OSK manage for Console / Input
		if (key_dest == key_console)
		{
			if (old_char != 0) Key_Event(old_char, false);
			SceCtrlData tmp_pad;
			static SceCtrlData oldpad;
			sceCtrlPeekBufferPositive(0, &tmp_pad, 1);
			if (isKeyboard)
			{
				SceCommonDialogStatus status = sceImeDialogGetStatus();
				if (status == 2) {
					SceImeDialogResult result;
					memset(&result, 0, sizeof(SceImeDialogResult));
					sceImeDialogGetResult(&result);

					if (result.button == SCE_IME_DIALOG_BUTTON_ENTER)
					{
						if (key_dest == key_console)
						{
							utf2ascii(title_keyboard, input_text);
							strcpy(key_lines[edit_line] + 1, title_keyboard);
							Key_SendText(key_lines[edit_line] + 1);
						} else {
							utf2ascii(title_keyboard, input_text);
							simulateKeyPress(title_keyboard);
						}
					}

					sceImeDialogTerm();
					isKeyboard = false;
				}
			}
			else {
				if ((tmp_pad.buttons & SCE_CTRL_SELECT) && (!(oldpad.buttons & SCE_CTRL_SELECT)))
				{
					if (key_dest == key_console)
					{
						memset(input_text, 0, (SCE_IME_DIALOG_MAX_TEXT_LENGTH + 1) << 1);
						memset(initial_text, 0, (SCE_IME_DIALOG_MAX_TEXT_LENGTH) << 1);
						if (key_dest == key_console) {
							sprintf(title_keyboard, "Insert Quake command");
						}
						ascii2utf(title, title_keyboard);
						isKeyboard = true;
						SceImeDialogParam param;
						sceImeDialogParamInit(&param);
						param.supportedLanguages = 0x0001FFFF;
						param.languagesForced = SCE_TRUE;
						param.type = SCE_IME_TYPE_BASIC_LATIN;
						param.title = title;
						param.maxTextLength = SCE_IME_DIALOG_MAX_TEXT_LENGTH;
						if (key_dest == key_console)
						{
							ascii2utf(initial_text, key_lines[edit_line] + 1);
							ascii2utf(input_text, key_lines[edit_line] + 1);
						}
						param.initialText = initial_text;
						param.inputTextBuffer = input_text;
						sceImeDialogInit(&param);
					}
				}
			}
			oldpad = tmp_pad;
		}

		// Get current frame
		SceRtcTick tick;
		sceRtcGetCurrentTick(&tick);
		const unsigned int deltaTick = tick.tick - lastTick.tick;
		const float   deltaSecond = deltaTick * tickRate;

		// Show frame
		Host_Frame(deltaSecond);
		lastTick.tick = tick.tick;

	}

	return 0;
}

int main(int argc, char **argv) {
	// We need a bigger stack to run Quake, so we create a new thread with a proper stack size
#ifdef ENABLE_RAZOR_CAPTURE
	sceSysmoduleLoadModule(SCE_SYSMODULE_RAZOR_CAPTURE);
#endif
	SceUID main_thread = sceKernelCreateThread("Quake", quake_main, 0x40, 0x800000, 0, 0, NULL);
	if (main_thread >= 0){
		sceKernelStartThread(main_thread, 0, NULL);
	}
	return sceKernelExitDeleteThread(0);
}

void Sys_CaptureScreenshot(void)
{
	Sys_Error("Sys_CaptureScreenshot: Not implemented!");
}

struct sys_directory_s { SceUID handle; };

sys_directory_t *Sys_OpenDirectory(const char *path)
{
	SceUID handle = sceIoDopen(path);
	sys_directory_t *directory;
	if (handle < 0)
		return NULL;
	directory = malloc(sizeof(*directory));
	if (!directory) {
		sceIoDclose(handle);
		return NULL;
	}
	directory->handle = handle;
	return directory;
}

int Sys_ReadDirectory(sys_directory_t *directory, char *name, size_t size)
{
	SceIoDirent entry;
	memset(&entry, 0, sizeof(entry));
	while (sceIoDread(directory->handle, &entry) > 0) {
		if (strlen(entry.d_name) < size) {
			Q_strlcpy(name, entry.d_name, size);
			return true;
		}
		memset(&entry, 0, sizeof(entry));
	}
	return false;
}

void Sys_CloseDirectory(sys_directory_t *directory)
{
	sceIoDclose(directory->handle);
	free(directory);
}
