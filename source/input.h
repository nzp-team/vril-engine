/*
Copyright (C) 1996-1997 Id Software, Inc.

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
// input.h -- external (non-keyboard) input devices

void IN_Init (void);

void IN_Shutdown (void);

void IN_Commands (void);
// oportunity for devices to stick commands on the script buffer

void IN_Move (usercmd_t *cmd);
qboolean IN_LookInverted(void);
// add additional movement on top of the keyboard move cmd

void IN_ClearPendingInput(void);

typedef enum {
	IN_DEVICE_KEYBOARD_MOUSE,
	IN_DEVICE_GAMEPAD,
	IN_DEVICE_TOUCH
} in_device_t;

qboolean IN_AutoSemiEnabled(void);
qboolean IN_ToggleADSEnabled(void);

void IN_SetActiveDevice(in_device_t device);
in_device_t IN_GetActiveDevice(void);
qboolean IN_KeyMatchesDevice(int key, in_device_t device);
qboolean IN_KeyMatchesActiveDevice(int key);
qboolean IN_PlatformHasMouse(void);
qboolean IN_PlatformHasGamepad(void);
void IN_SetMouseToRelative(bool relative);
void IN_PlatformClearPendingInput(void);
void IN_PlatformMouseMove(usercmd_t *cmd);

#ifdef PLATFORM_SUPPORTS_TOUCH
typedef enum {
	TOUCH_DOWN,
	TOUCH_MOVE,
	TOUCH_UP
} touch_event_t;

void Touch_Event(long long finger, touch_event_t event, float x, float y);
void Touch_Clear(void);
void Touch_SetSafeTop(float inset);
void Touch_Move(usercmd_t *cmd);
void Touch_Draw(void);
qboolean Touch_ADSFireInput(void);
#endif

typedef enum {
	IN_STICK_LEFT,
	IN_STICK_RIGHT
} in_analog_stick_id_t;

typedef struct {
	float x;
	float y;
} in_analog_stick_t;

// Platform input backends normalize both axes to [-1, 1], with positive Y up.
void IN_GetAnalogStick(in_analog_stick_id_t stick, in_analog_stick_t *value);
void IN_PlatformInit(void);
void IN_PlatformShutdown(void);
void IN_PlatformCommands(void);
void IN_PlatformMove(usercmd_t *cmd);

#ifdef PLATFORM_SUPPORTS_GYRO
// Radians per second: positive x tilts the view up; positive y turns left.
qboolean IN_PlatformGetGyro(float *x, float *y);
#endif

#ifdef PLATFORM_SUPPORTS_RUMBLE
void IN_StartRumble(int low_frequency, int high_frequency, int duration);
void IN_PlatformRumble(unsigned short low_frequency,
	unsigned short high_frequency, unsigned int duration);
#endif

#ifdef PLATFORM_SUPPORTS_LIGHTBAR
void IN_UpdateLightbar(void);
void IN_TriggerLightbarMuzzleFlash(int red, int green, int blue);
void IN_PlatformSetLightbar(byte red, byte green, byte blue);
#endif

#ifdef PLATFORM_KEYBOARD_SYSTEM
void IN_OpenOSKeyboard (void);
#endif

#if defined(PLATFORM_SDL) && !defined(__EMSCRIPTEN__)
void IN_BeginNameTextInput (void);
void IN_EndNameTextInput (void);
#endif
