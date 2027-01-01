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
#include "sdl_local.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
EM_JS(int, Web_StartedWithTouch, (), { return !!Module.touchInput; });
EM_JS(void, Web_SetRelativeMouseMode, (int relative), {
    Module.pointerLockWanted = !!relative;
    if (!relative && document.pointerLockElement === Module.canvas)
        document.exitPointerLock();
});

#endif

extern int mouse_dx;
extern int mouse_dy;

qboolean IN_PlatformHasMouse(void) { return true; }
qboolean IN_PlatformHasGamepad(void) { return true; }

void IN_SetMouseToRelative(bool relative)
{
#ifdef __EMSCRIPTEN__
	static int previous_relative = -1;

	if (previous_relative != relative) {
		Web_SetRelativeMouseMode(relative);
		previous_relative = relative;
	}
#else
	if (relative)
		SDL_SetRelativeMouseMode(SDL_TRUE);
	else
		SDL_SetRelativeMouseMode(SDL_FALSE);
#endif
}

void IN_PlatformClearPendingInput(void)
{
	mouse_dx = 0;
	mouse_dy = 0;
}

void IN_PlatformMouseMove(usercmd_t *cmd)
{
	(void)cmd;

	if (mouse_dx || mouse_dy) {
		float pitch_direction = IN_LookInverted() ? -1.0f : 1.0f;
		cl.viewangles[YAW] -= mouse_dx * sensitivity.value * 0.022f;
		cl.viewangles[PITCH] += mouse_dy * sensitivity.value * 0.022f * pitch_direction;
		if (cl.viewangles[PITCH] > 80) cl.viewangles[PITCH] = 80;
		if (cl.viewangles[PITCH] < -70) cl.viewangles[PITCH] = -70;
		mouse_dx = mouse_dy = 0;
	}
}

#define MAX_SDL_CONTROLLERS 4
static SDL_GameController *sdl_controllers[MAX_SDL_CONTROLLERS];
static SDL_GameController *sdl_controller;

void IN_PlatformSetLightbar(byte red, byte green, byte blue)
{
	if (sdl_controller && SDL_GameControllerHasLED(sdl_controller))
		SDL_GameControllerSetLED(sdl_controller, red, green, blue);
}

qboolean IN_PlatformGetGyro(float *x, float *y)
{
	float data[3];
	*x = *y = 0.0f;
	if (!sdl_controller || !SDL_GameControllerHasSensor(sdl_controller, SDL_SENSOR_GYRO))
		return false;
	if (SDL_GameControllerGetSensorData(sdl_controller, SDL_SENSOR_GYRO, data, 3) != 0)
		return false;
	*x = data[0];
	*y = data[1];
	return true;
}

void IN_PlatformRumble(unsigned short low_frequency, unsigned short high_frequency, unsigned int duration)
{
	if (sdl_controller)
		SDL_GameControllerRumble(sdl_controller, low_frequency, high_frequency, duration);
}

static void IN_SDLOpenController(int device_index)
{
	int i;
	SDL_GameController *controller;

	if (!SDL_IsGameController(device_index)) return;
	controller = SDL_GameControllerOpen(device_index);
	if (!controller) return;
	for (i = 0; i < MAX_SDL_CONTROLLERS; ++i) {
		if (sdl_controllers[i] == controller) {
			SDL_GameControllerClose(controller);
			return;
		}
	}
	for (i = 0; i < MAX_SDL_CONTROLLERS; ++i) {
		if (!sdl_controllers[i]) {
			sdl_controllers[i] = controller;
			if (SDL_GameControllerHasSensor(controller, SDL_SENSOR_GYRO))
				SDL_GameControllerSetSensorEnabled(controller, SDL_SENSOR_GYRO, SDL_TRUE);
			if (!sdl_controller) sdl_controller = controller;
			return;
		}
	}
	SDL_GameControllerClose(controller);
}

void IN_PlatformInit(void)
{
	int i;
	Cvar_SetValue("in_anub_mode", 1);
	for (i = 0; i < SDL_NumJoysticks(); ++i)
		IN_SDLOpenController(i);
#ifdef __EMSCRIPTEN__
	if (Web_StartedWithTouch())
		IN_SetActiveDevice(IN_DEVICE_TOUCH);
	else if (sdl_controller)
		IN_SetActiveDevice(IN_DEVICE_GAMEPAD);
#endif
}

void IN_PlatformShutdown(void)
{
	int i;
	for (i = 0; i < MAX_SDL_CONTROLLERS; ++i) {
		if (sdl_controllers[i]) SDL_GameControllerClose(sdl_controllers[i]);
		sdl_controllers[i] = NULL;
	}
	sdl_controller = NULL;
}

void IN_PlatformCommands(void) {}
void IN_PlatformMove(usercmd_t *cmd) { (void)cmd; }

void IN_GetAnalogStick(in_analog_stick_id_t stick, in_analog_stick_t *value)
{
	SDL_GameControllerAxis xaxis = stick == IN_STICK_LEFT ? SDL_CONTROLLER_AXIS_LEFTX : SDL_CONTROLLER_AXIS_RIGHTX;
	SDL_GameControllerAxis yaxis = stick == IN_STICK_LEFT ? SDL_CONTROLLER_AXIS_LEFTY : SDL_CONTROLLER_AXIS_RIGHTY;
	value->x = value->y = 0.0f;
	if (!sdl_controller) return;
	value->x = SDL_GameControllerGetAxis(sdl_controller, xaxis) / 32767.0f;
	value->y = -SDL_GameControllerGetAxis(sdl_controller, yaxis) / 32767.0f;
}

void IN_SDLControllerAdded(int device_index)
{
	IN_SDLOpenController(device_index);
}

void IN_SDLControllerActivated(SDL_JoystickID instance_id)
{
	int i;
	for (i = 0; i < MAX_SDL_CONTROLLERS; ++i) {
		if (sdl_controllers[i] &&
			SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(sdl_controllers[i])) == instance_id) {
			sdl_controller = sdl_controllers[i];
			return;
		}
	}
}

void IN_SDLControllerRemoved(SDL_JoystickID instance_id)
{
	int i;
	for (i = 0; i < MAX_SDL_CONTROLLERS; ++i) {
		if (sdl_controllers[i] &&
			SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(sdl_controllers[i])) == instance_id) {
			if (sdl_controller == sdl_controllers[i]) sdl_controller = NULL;
			SDL_GameControllerClose(sdl_controllers[i]);
			sdl_controllers[i] = NULL;
			break;
		}
	}
	if (!sdl_controller)
		for (i = 0; i < MAX_SDL_CONTROLLERS; ++i)
			if (sdl_controllers[i]) { sdl_controller = sdl_controllers[i]; break; }
}
