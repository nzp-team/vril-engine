/*
Copyright (C) 2026 NZ:P Team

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
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
*/
#include "../../nzportable_def.h"
#include "../../menu/menu_defs.h"
#include "sdl_local.h"

#include <errno.h>
#if defined(_WIN32)
#include <direct.h>
#endif
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#define MAX_HANDLES 32
#define DEFAULT_MEMORY_MB 128

static quakeparms_t parms;
static startup_arguments_t startup;
static double sdl_oldtime;

int mouse_dx;
int mouse_dy;

static FILE *sys_handles[MAX_HANDLES];
qboolean isDedicated;
qboolean sdl_running = true;

#ifdef __EMSCRIPTEN__
extern char chat_buffer[CHAT_TEXT_SIZE], key_lines[32][256];
extern int edit_line, key_linepos;
extern void Key_Message(int key);
extern void Key_Console(int key);

EM_JS(void, Web_ReportError, (const char *error), {
    Module.onVrilError?.(UTF8ToString(error));
});

EM_JS(void, Web_ReportQuit, (), {
    Module.onVrilQuit?.();
});

EM_JS(int, Web_TouchCancelled, (), {
    const cancelled = !!Module.touchCancelled;
    Module.touchCancelled = false;
    return cancelled;
});

EM_JS(void, Web_ReportTextInput, (int mode, const char *text, int limit), {
    Module.onVrilTextInput?.(mode, UTF8ToString(text), limit);
});

EM_JS(void, Web_ReadTextInput, (char *text, int size), {
    stringToUTF8(Module.textInput.value, text, size);
});

static void Web_UpdateTextInput(void)
{
	if (key_dest == key_message)
		Web_ReportTextInput(2, chat_buffer, sizeof(chat_buffer) - 1);
	else if (key_dest == key_console)
		Web_ReportTextInput(1, key_lines[edit_line] + 1, sizeof(key_lines[0]) - 2);
	else
		Web_ReportTextInput(0, "", 0);
}

EMSCRIPTEN_KEEPALIVE void Web_TextInputAction(int action)
{
	if (action == 0) {
		Sys_SendKeyEvents();
		Cbuf_Execute();
	} else if (key_dest == key_message || key_dest == key_console) {
		if (action == 1) {
			char text[256];
			int i, length = 0;

			Web_ReadTextInput(text, sizeof(text));
			for (i = 0; text[i]; ++i)
				if (text[i] >= 32 && text[i] <= 126)
					text[length++] = text[i];
			text[length] = 0;

			if (key_dest == key_message) {
				for (i = 0; i < sizeof(chat_buffer) - 1; ++i)
					Key_Message('\b');
				for (i = 0; text[i]; ++i)
					Key_Message(text[i]);
			} else {
				Q_strncpyz(key_lines[edit_line] + 1, text, sizeof(key_lines[0]) - 1);
				key_linepos = strlen(key_lines[edit_line]);
			}
		} else if (action == 2) {
			if (key_dest == key_message)
				Key_Message(K_ENTER);
			else
				Key_Console(K_ENTER);
		} else if (action == 3) {
			if (key_dest == key_message)
				Key_Message(K_ESCAPE);
			else
				Con_ToggleConsole_f();
		}
	}
	Web_UpdateTextInput();
}
#endif

static qboolean SDL_ArgumentsRequestHeadless(int argc, char **argv)
{
	int i;

	for (i = 1; i + 1 < argc; ++i)
		if (!strcmp(argv[i], "+vid_renderer") &&
			!Q_strcasecmp(argv[i + 1], "headless"))
			return true;
	return false;
}

static int Sys_FindHandle(void)
{
	int i;
	for (i = 1; i < MAX_HANDLES; ++i)
		if (!sys_handles[i]) return i;
	Sys_Error("out of handles");
	return -1;
}

static int Sys_FileLength(FILE *file)
{
	long position = ftell(file);
	long length;
	fseek(file, 0, SEEK_END);
	length = ftell(file);
	fseek(file, position, SEEK_SET);
	return (int)length;
}

int Sys_FileOpenRead(char *path, int *handle)
{
	FILE *file = fopen(path, "rb");
	int index;
	if (!file) { *handle = -1; return -1; }
	index = Sys_FindHandle();
	sys_handles[index] = file;
	*handle = index;
	return Sys_FileLength(file);
}

int Sys_FileOpenWrite(char *path)
{
	FILE *file = fopen(path, "wb");
	int index;
	if (!file) Sys_Error("Error opening %s: %s", path, strerror(errno));
	index = Sys_FindHandle();
	sys_handles[index] = file;
	return index;
}

void Sys_FileClose(int handle) { fclose(sys_handles[handle]); sys_handles[handle] = NULL; }
void Sys_FileSeek(int handle, int position) { fseek(sys_handles[handle], position, SEEK_SET); }
int Sys_FileRead(int handle, void *dest, int count) { return (int)fread(dest, 1, count, sys_handles[handle]); }
int Sys_FileWrite(int handle, void *data, int count) { return (int)fwrite(data, 1, count, sys_handles[handle]); }
int Sys_FileTime(char *path) {

	#if defined(_WIN32)
	struct _stat st;
	return _stat(path, &st) == 0 ? (int)st.st_mtime : -1;
	#else
	struct stat st;
	return stat(path, &st) == 0 ? (int)st.st_mtime : -1;
	#endif
}
sys_directory_t *Sys_OpenDirectory(const char *path)
{
	return (sys_directory_t *)opendir(path);
}

int Sys_ReadDirectory(sys_directory_t *directory, char *name, size_t size)
{
	struct dirent *entry;
	while ((entry = readdir((DIR *)directory)) != NULL) {
		if (strlen(entry->d_name) < size) {
			Q_strlcpy(name, entry->d_name, size);
			return true;
		}
	}
	return false;
}

void Sys_CloseDirectory(sys_directory_t *directory)
{
	closedir((DIR *)directory);
}

void Sys_mkdir(char *path)
{ 
	#if defined(_WIN32)
	_mkdir(path);
	#else
	mkdir(path, 0777);
	#endif
}
void Sys_MakeCodeWriteable(unsigned long startaddr, unsigned long length) { (void)startaddr; (void)length; }

void Sys_PrintSystemInfo(void) { Con_Printf("Vril Engine SDL (%s)\n", SDL_GetPlatform()); }
void Sys_Printf(char *fmt, ...) { va_list args; va_start(args, fmt); vfprintf(stdout, fmt, args); va_end(args); }
void Sys_SystemError(char *error) {
	fprintf(stderr, "Vril Engine: %s\n", error);
#ifdef __EMSCRIPTEN__
	emscripten_cancel_main_loop();
	Web_ReportError(error);
#else
	if (SDL_WasInit(SDL_INIT_VIDEO)) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Vril Engine", error, sdl_window);
#endif
	SDL_Quit();
	exit(1);
}
void Sys_Quit(void) { sdl_running = false; }
double Sys_FloatTime(void) { static Uint64 start; Uint64 now = SDL_GetPerformanceCounter(); if (!start) start = now; return (double)(now - start) / SDL_GetPerformanceFrequency(); }
char *Sys_ConsoleInput(void) { return NULL; }
void Sys_Sleep(void) { SDL_Delay(1); }
void Sys_HighFPPrecision(void) {}
void Sys_LowFPPrecision(void) {}
void Sys_SetFPCW(void) {}
void Sys_DebugLog(char *file, char *fmt, ...) { (void)file; (void)fmt; }
void Sys_CaptureScreenshot(void)
{
	SDL_Surface *screenshot;
	unsigned char *pixels;
	int width = vid.width;
	int height = vid.height;
#ifdef __EMSCRIPTEN__
	int row_size = width * 4;

	SCR_UpdateScreen();
#else
	int row_size = width * 3;
#endif
	int y;

	pixels = malloc((size_t)row_size * height);
	if (!pixels) {
		Con_Printf("Could not allocate screenshot buffer.\n");
		return;
	}

#ifndef __EMSCRIPTEN__
	glReadBuffer(GL_BACK);
#endif
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
#ifdef __EMSCRIPTEN__
	glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	screenshot = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_RGBA32);
#else
	glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels);

#if SDL_BYTEORDER == SDL_BIG_ENDIAN
	screenshot = SDL_CreateRGBSurface(0, width, height, 24,
		0xff0000, 0x00ff00, 0x0000ff, 0);
#else
	screenshot = SDL_CreateRGBSurface(0, width, height, 24,
		0x0000ff, 0x00ff00, 0xff0000, 0);
#endif
#endif
	if (!screenshot) {
		Con_Printf("Could not create screenshot surface: %s\n", SDL_GetError());
		free(pixels);
		return;
	}

	for (y = 0; y < height; ++y)
		memcpy((byte *)screenshot->pixels + y * screenshot->pitch,
			pixels + (height - y - 1) * row_size, row_size);

#ifdef __EMSCRIPTEN__
	SDL_Surface *rgb = SDL_ConvertSurfaceFormat(screenshot, SDL_PIXELFORMAT_RGB24, 0);
	SDL_FreeSurface(screenshot);
	if (!rgb) {
		Con_Printf("Could not convert screenshot surface: %s\n", SDL_GetError());
		free(pixels);
		return;
	}
	screenshot = rgb;
#endif

	if (SDL_SaveBMP(screenshot, "capture.bmp") != 0)
		Con_Printf("Could not save capture.bmp: %s\n", SDL_GetError());

	SDL_FreeSurface(screenshot);
	free(pixels);
}

void Sys_DefaultConfig(void)
{
	Cbuf_AddText("bind MOUSE1 +attack\n");
	Cbuf_AddText("bind MOUSE2 +aim\n");
	Cbuf_AddText("bind w +forward\n");
	Cbuf_AddText("bind s +back\n");
	Cbuf_AddText("bind a +moveleft\n");
	Cbuf_AddText("bind d +moveright\n");
	Cbuf_AddText("bind SPACE +jump\n");
	Cbuf_AddText("bind MWHEELUP +switch\n");
	Cbuf_AddText("bind MWHEELDOWN +switch\n");
	Cbuf_AddText("bind ` toggleconsole\n");
}


static int SDL_KeyToQuake(SDL_Keycode key)
{
	switch (key) {
	case SDLK_UP: return K_UPARROW; case SDLK_DOWN: return K_DOWNARROW;
	case SDLK_LEFT: return K_LEFTARROW; case SDLK_RIGHT: return K_RIGHTARROW;
	case SDLK_ESCAPE: return K_ESCAPE; case SDLK_RETURN: case SDLK_KP_ENTER: return K_ENTER;
	case SDLK_TAB: return K_TAB; case SDLK_BACKSPACE: return '\b';
	case SDLK_DELETE: return K_DELETE;
	case SDLK_F1: return K_AUX1; case SDLK_F2: return K_AUX2; case SDLK_F3: return K_AUX3;
	case SDLK_F4: return K_AUX4; case SDLK_F5: return K_AUX5; case SDLK_F6: return K_AUX6;
	case SDLK_F7: return K_AUX7; case SDLK_F8: return K_AUX8; case SDLK_F9: return K_AUX9;
	case SDLK_F10: return K_AUX10; case SDLK_F11: return K_AUX11; case SDLK_F12: return K_AUX12;
	case SDLK_F13: return K_AUX13; case SDLK_F14: return K_AUX14; case SDLK_F15: return K_AUX15;
	case SDLK_F16: return K_AUX16; case SDLK_F17: return K_AUX17; case SDLK_F18: return K_AUX18;
	case SDLK_F19: return K_AUX19; case SDLK_F20: return K_AUX20; case SDLK_F21: return K_AUX21;
	case SDLK_F22: return K_AUX22; case SDLK_F23: return K_AUX23; case SDLK_F24: return K_AUX24;
	case SDLK_LSHIFT: case SDLK_RSHIFT: return K_SHIFT;
	case SDLK_LCTRL: case SDLK_RCTRL: return K_CTRL;
	case SDLK_LALT: case SDLK_RALT: return K_ALT;
	case SDLK_HOME: return K_HOME; case SDLK_END: return K_END;
	case SDLK_PAGEUP: return K_PGUP; case SDLK_PAGEDOWN: return K_PGDN;
	case SDLK_INSERT: return K_INSERT; case SDLK_PAUSE: return K_PAUSE;
	case SDLK_CAPSLOCK: return K_CAPSLOCK; case SDLK_NUMLOCKCLEAR: return K_NUMLOCK;
	case SDLK_SCROLLLOCK: return K_SCROLLLOCK; case SDLK_PRINTSCREEN: return K_PRINTSCREEN;
	case SDLK_KP_9: return K_KP_9; case SDLK_KP_PERIOD: return K_KP_PERIOD;
	case SDLK_KP_DIVIDE: return K_KP_DIVIDE; case SDLK_KP_MULTIPLY: return K_KP_MULTIPLY;
	case SDLK_KP_MINUS: return K_KP_MINUS; case SDLK_KP_PLUS: return K_KP_PLUS;
	case SDLK_KP_EQUALS: return K_KP_EQUALS;
	case SDLK_APPLICATION: return K_APPLICATION; case SDLK_POWER: return K_POWER;
	case SDLK_HELP: return K_HELP; case SDLK_MENU: return K_MENU; case SDLK_SELECT: return K_SELECT_KEY;
	case SDLK_STOP: return K_STOP; case SDLK_AGAIN: return K_AGAIN; case SDLK_UNDO: return K_UNDO;
	case SDLK_CUT: return K_CUT; case SDLK_COPY: return K_COPY; case SDLK_PASTE: return K_PASTE;
	case SDLK_FIND: return K_FIND; case SDLK_MUTE: return K_MUTE; case SDLK_VOLUMEUP: return K_VOLUMEUP;
	case SDLK_VOLUMEDOWN: return K_VOLUMEDOWN; case SDLK_SYSREQ: return K_SYSREQ; case SDLK_CLEAR: return K_CLEAR;
	case SDLK_SPACE: return K_SPACE;
	default:
		if (key >= 32 && key < 127) return (int)key;
		{
			SDL_Scancode scancode = SDL_GetScancodeFromKey(key);
			return scancode != SDL_SCANCODE_UNKNOWN ? K_SDL_SCANCODE_BASE + scancode : 0;
		}
	}
}

static int SDL_StringToKeynum(const char *name)
{
	SDL_Keycode key = SDL_GetKeyFromName(name);
	return key != SDLK_UNKNOWN ? SDL_KeyToQuake(key) : -1;
}

static const char *SDL_KeynumToString(int keynum)
{
	if (keynum < K_SDL_SCANCODE_BASE || keynum >= MAX_KEYS)
		return NULL;
	return SDL_GetScancodeName((SDL_Scancode)(keynum - K_SDL_SCANCODE_BASE));
}

static int SDL_MouseToQuake(Uint8 button)
{
	switch (button) { case SDL_BUTTON_LEFT: return K_MOUSE1; case SDL_BUTTON_RIGHT: return K_MOUSE2; case SDL_BUTTON_MIDDLE: return K_MOUSE3; case SDL_BUTTON_X1: return K_MOUSE4; case SDL_BUTTON_X2: return K_MOUSE5; default: return 0; }
}

static int SDL_ControllerToQuake(SDL_GameControllerButton button)
{
	switch (button) {
	case SDL_CONTROLLER_BUTTON_A: return K_BOTTOMFACE;
	case SDL_CONTROLLER_BUTTON_B: return K_RIGHTFACE;
	case SDL_CONTROLLER_BUTTON_X: return K_LEFTFACE;
	case SDL_CONTROLLER_BUTTON_Y: return K_TOPFACE;
	case SDL_CONTROLLER_BUTTON_BACK: return K_SELECT;
	case SDL_CONTROLLER_BUTTON_START: return K_START;
	case SDL_CONTROLLER_BUTTON_LEFTSTICK: return K_LTHUMB;
	case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return K_RTHUMB;
	case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return K_LTRIGGER;
	case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return K_RTRIGGER;
	case SDL_CONTROLLER_BUTTON_DPAD_UP: return K_DPAD_UP;
	case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return K_DPAD_DOWN;
	case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return K_DPAD_LEFT;
	case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return K_DPAD_RIGHT;
	default: return 0;
	}
}

static void SDL_MenuCoordinates(int window_x, int window_y, int *drawable_x, int *drawable_y)
{
	int window_width, window_height;
	SDL_GetWindowSize(sdl_window, &window_width, &window_height);
	*drawable_x = window_width > 0 ? window_x * (int)vid.width / window_width : window_x;
	*drawable_y = window_height > 0 ? window_y * (int)vid.height / window_height : window_y;
}

#ifdef MENU_COOPERATIVE
static qboolean sdl_name_text_input;

void IN_BeginNameTextInput (void)
{
	if (SDL_HasScreenKeyboardSupport ()) {
		sdl_name_text_input = true;
		SDL_StartTextInput ();
	}
}

void IN_EndNameTextInput (void)
{
	if (sdl_name_text_input) {
		sdl_name_text_input = false;
		SDL_StopTextInput ();
	}
}
#endif

void Sys_SendKeyEvents(void)
{
	SDL_Event event;
	static qboolean trigger_down[2];
#ifdef __EMSCRIPTEN__
	static qboolean web_pause_key;
	qboolean touch_cancelled = Web_TouchCancelled();
	if (touch_cancelled)
		Touch_Clear();
#endif
	if (!SDL_WasInit(SDL_INIT_EVENTS))
		return;
	while (SDL_PollEvent(&event)) {
		int key;
		switch (event.type) {
		case SDL_QUIT: sdl_running = false; break;
#ifdef MENU_COOPERATIVE
		case SDL_TEXTINPUT:
			if (sdl_name_text_input)
				Menu_CoopNameText (event.text.text);
			break;
#endif
		case SDL_KEYDOWN: case SDL_KEYUP:
#ifdef MENU_COOPERATIVE
			if (sdl_name_text_input && event.key.keysym.sym >= SDLK_SPACE && event.key.keysym.sym < SDLK_DELETE)
				break;
#endif
			if (event.type == SDL_KEYDOWN) {
				IN_SetActiveDevice(IN_DEVICE_KEYBOARD_MOUSE);
				Menu_SetInputDevice(IN_DEVICE_KEYBOARD_MOUSE);
			}
			if (event.type == SDL_KEYDOWN && !event.key.repeat &&
				event.key.keysym.sym == SDLK_BACKQUOTE && key_dest == key_menu) {
				Con_ToggleConsole_f();
				break;
			}
			key = SDL_KeyToQuake(event.key.keysym.sym);
#ifdef __EMSCRIPTEN__

			if (key == 'p' && !event.key.repeat) {
				if (event.type == SDL_KEYDOWN)
					web_pause_key = !in_bind && (key_dest == key_game || key_dest == key_menu_pause) &&
						keybindings['p'] && !strcmp(keybindings['p'], "togglemenu");
				if (web_pause_key)
					key = K_ESCAPE;
				if (event.type == SDL_KEYUP)
					web_pause_key = false;
			}
#endif
			if (key && !event.key.repeat)
				Key_Event(key, event.type == SDL_KEYDOWN);
			break;
		case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP:
			if (event.button.which == SDL_TOUCH_MOUSEID)
				break;
			if (event.type == SDL_MOUSEBUTTONDOWN) {
				IN_SetActiveDevice(IN_DEVICE_KEYBOARD_MOUSE);
				Menu_SetInputDevice(IN_DEVICE_KEYBOARD_MOUSE);
			}
			key = SDL_MouseToQuake(event.button.button);
			if (key && !in_bind && (key_dest == key_menu || key_dest == key_menu_pause)) {
				int x, y;
				qboolean slider_handled = false;
				SDL_MenuCoordinates(event.button.x, event.button.y, &x, &y);
				Menu_MouseMove(x, y);
				if (key == K_MOUSE1)
					slider_handled = Menu_MouseButton(x, y, event.type == SDL_MOUSEBUTTONDOWN);
				if (event.type == SDL_MOUSEBUTTONDOWN && key == K_MOUSE1 && !slider_handled) Menu_ButtonPress();
			} else if (key) Key_Event(key, event.type == SDL_MOUSEBUTTONDOWN);
			break;
		case SDL_MOUSEMOTION:
			if (event.motion.which == SDL_TOUCH_MOUSEID)
				break;
			if (event.motion.xrel || event.motion.yrel) {
				IN_SetActiveDevice(IN_DEVICE_KEYBOARD_MOUSE);
				Menu_SetInputDevice(IN_DEVICE_KEYBOARD_MOUSE);
			}
			if (key_dest == key_menu || key_dest == key_menu_pause) {
				int x, y;
				SDL_MenuCoordinates(event.motion.x, event.motion.y, &x, &y);
				Menu_MouseMove(x, y);
			}
			else {
				mouse_dx += event.motion.xrel;
				mouse_dy += event.motion.yrel;
			}
			break;
		case SDL_MOUSEWHEEL:
			if (event.wheel.which == SDL_TOUCH_MOUSEID)
				break;
			IN_SetActiveDevice(IN_DEVICE_KEYBOARD_MOUSE);
			Menu_SetInputDevice(IN_DEVICE_KEYBOARD_MOUSE);
			if (in_bind || (key_dest != key_menu && key_dest != key_menu_pause)) {
				key = event.wheel.y > 0 ? K_MWHEELUP : event.wheel.y < 0 ? K_MWHEELDOWN : 0;
				if (key) {
					Key_Event(key, true);
					Key_Event(key, false);
				}
			} else {
				if (event.wheel.y > 0) Menu_IncreaseCursor();
				if (event.wheel.y < 0) Menu_DecreaseCursor();
			}
			break;
		case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP:
#ifdef __EMSCRIPTEN__
			if (touch_cancelled)
				break;
#endif
			if (event.tfinger.touchId != SDL_MOUSE_TOUCHID)
				Touch_Event(event.tfinger.fingerId,
					event.type == SDL_FINGERDOWN ? TOUCH_DOWN : event.type == SDL_FINGERUP ? TOUCH_UP : TOUCH_MOVE,
					event.tfinger.x, event.tfinger.y);
			break;
		case SDL_CONTROLLERBUTTONDOWN: case SDL_CONTROLLERBUTTONUP:
			IN_SDLControllerActivated(event.cbutton.which);
			if (event.type == SDL_CONTROLLERBUTTONDOWN) {
				IN_SetActiveDevice(IN_DEVICE_GAMEPAD);
				Menu_SetInputDevice(IN_DEVICE_GAMEPAD);
			}
			key = SDL_ControllerToQuake(event.cbutton.button);
			if (key)
				Key_Event(key, event.type == SDL_CONTROLLERBUTTONDOWN);
			break;
		case SDL_CONTROLLERAXISMOTION:
			IN_SDLControllerActivated(event.caxis.which);
			if (event.caxis.value > 8192 || event.caxis.value < -8192) {
				IN_SetActiveDevice(IN_DEVICE_GAMEPAD);
				Menu_SetInputDevice(IN_DEVICE_GAMEPAD);
			}
			if (event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ||
				event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
				int trigger = event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? 0 : 1;
				qboolean down = event.caxis.value > 16384;
				if (down != trigger_down[trigger]) {
					trigger_down[trigger] = down;
					Key_Event(trigger ? K_ZRTRIGGER : K_ZLTRIGGER, down);
				}
			}
			break;
		case SDL_CONTROLLERDEVICEADDED: IN_SDLControllerAdded(event.cdevice.which); break;
		case SDL_CONTROLLERDEVICEREMOVED: IN_SDLControllerRemoved(event.cdevice.which); break;
		case SDL_WINDOWEVENT:
			if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST || event.window.event == SDL_WINDOWEVENT_HIDDEN)
				IN_ClearPendingInput();
			if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || event.window.event == SDL_WINDOWEVENT_RESIZED)
				VID_SDLResize();
			break;
		}
	}
#ifdef __EMSCRIPTEN__
	Web_UpdateTextInput();
	IN_SetMouseToRelative(key_dest == key_game && IN_GetActiveDevice() == IN_DEVICE_KEYBOARD_MOUSE);
#else
	SDL_SetRelativeMouseMode((key_dest == key_game && IN_GetActiveDevice() != IN_DEVICE_TOUCH &&
		SDL_GetKeyboardFocus() == sdl_window) ? SDL_TRUE : SDL_FALSE);
#endif
}

static void SDL_ShutdownEngine(void)
{
	if (host_initialized)
		Host_Shutdown();
	free(parms.membase);
	Startup_FreeArguments(&startup);
	SDL_Quit();
}

static void SDL_EngineFrame(void)
{
	double now = Sys_FloatTime();
	if (sdl_running) {
		Host_Frame(now - sdl_oldtime);
		music_update();
		sdl_oldtime = now;
	}
#ifdef __EMSCRIPTEN__
	if (!sdl_running) {
		emscripten_cancel_main_loop();
		SDL_ShutdownEngine();
		Web_ReportQuit();
	}
#endif
}

int main(int argc, char **argv)
{
	const char *base_directory;
	char startup_error[256];
	size_t heap_size;
	qboolean headless_test;
	memset(&parms, 0, sizeof(parms));
	if (!Startup_LoadArguments(&startup, argc, argv, "setup.ini",
		startup_error, sizeof(startup_error))) {
		fprintf(stderr, "Startup: %s\n", startup_error);
		return 1;
	}
	if (!Startup_GetBaseDirectory(&startup, ".", &base_directory,
		startup_error, sizeof(startup_error))) {
		fprintf(stderr, "Startup: %s\n", startup_error);
		Startup_FreeArguments(&startup);
		return 1;
	}
	headless_test = TestHandler_ArgumentsAllowHeadless(startup.argc, startup.argv) ||
		SDL_ArgumentsRequestHeadless(startup.argc, startup.argv);
	if (SDL_Init(headless_test ? SDL_INIT_TIMER :
		(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER)) != 0) {
		fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
		Startup_FreeArguments(&startup);
		return 1;
	}
	Key_SetPlatformKeyConversion(SDL_StringToKeynum, SDL_KeynumToString);
	parms.membase = Startup_AllocateHeap(&startup, DEFAULT_MEMORY_MB * 1024 * 1024,
		&heap_size, startup_error, sizeof(startup_error));
	if (!parms.membase) {
		fprintf(stderr, "Startup: %s\n", startup_error);
		Startup_FreeArguments(&startup);
		SDL_Quit();
		return 1;
	}
	parms.memsize = (int)heap_size;
	parms.basedir = (char *)base_directory;
	COM_InitArgv(startup.argc, startup.argv);
	parms.argc = com_argc;
	parms.argv = com_argv;
	Host_Init(&parms);
	sdl_oldtime = Sys_FloatTime();
#ifdef __EMSCRIPTEN__
	emscripten_set_main_loop(SDL_EngineFrame, 0, 1);
#else
	while (sdl_running)
		SDL_EngineFrame();
	SDL_ShutdownEngine();
#endif
	return 0;
}
