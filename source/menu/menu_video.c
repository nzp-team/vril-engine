/*
Copyright (C) 2025-2026 NZ:P Team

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
#include "../nzportable_def.h"
#include "menu_defs.h"

//=============================================================================
/* VIDEO MENU */

char* fps_string;
char* particles_string;
char* retro_string;
char* dithering_string;
char* ui_aspect_string;
#ifdef PLATFORM_SUPPORTS_VIDEO_OPTIONS
char* fullscreen_string;
char* vsync_string;
extern cvar_t vid_fullscreen;
extern cvar_t r_vsync;
void VID_SetFullscreen(qboolean fullscreen);
void VID_SetVSync(qboolean vsync);
#endif

#ifdef PLATFORM_SUPPORTS_RESOLUTION_SCALE
extern cvar_t vid_render_scale;
#endif

#ifdef PLATFORM_USES_PROJECTION_WIDESCREEN
extern cvar_t vid_widescreen;

static void Menu_Video_ApplyScreenMode (void)
{
    Cvar_SetValue ("vid_widescreen", !vid_widescreen.value);
}
#endif

qboolean platform_supports_dithering;

extern cvar_t scr_showfps;
extern cvar_t cl_maxfps;
extern cvar_t scr_fov;
extern cvar_t v_brightness;
extern cvar_t r_runqmbparticles;
extern cvar_t r_retro;
extern cvar_t r_dithering;
extern cvar_t vid_ui_aspect;
#ifdef PLATFORM_SUPPORTS_OVERSCAN
extern cvar_t vid_overscan;
#endif

void Menu_Video_ApplyShowFPS (void)
{
    float current_showfps = scr_showfps.value;

    current_showfps += 1;
    if (current_showfps > 1) {
        current_showfps = 0;
    }

    Cvar_SetValue (scr_showfps.name, current_showfps);
}

void Menu_Video_ApplyParticles (void)
{
    float current_particles = r_runqmbparticles.value;

    current_particles += 1;
    if (current_particles > 1) {
        current_particles = 0;
    }

    Cvar_SetValue ("r_runqmbparticles", current_particles);
}

void Menu_Video_ApplyTextureFiltering (void)
{
    float current_filter = r_retro.value;

    current_filter += 1;
    if (current_filter > 1) {
        current_filter = 0;
    }

    Cvar_SetValue ("r_retro", current_filter);
}

void Menu_Video_ApplyDithering (void)
{
    float current_dithering = r_dithering.value;

    current_dithering += 1;
    if (current_dithering > 1) {
        current_dithering = 0;
    }

    Cvar_SetValue ("r_dithering", current_dithering);
}

void Menu_Video_ApplyUIAspect (void)
{
    Cvar_SetValue ("vid_ui_aspect", ((int)vid_ui_aspect.value + 1) % 3);
}

#ifdef PLATFORM_SUPPORTS_VIDEO_OPTIONS
void Menu_Video_ApplyFullscreen (void)
{
    VID_SetFullscreen(!vid_fullscreen.value);
}

void Menu_Video_ApplyVSync (void)
{
    VID_SetVSync(!r_vsync.value);
}
#endif

void Menu_Configuration_ApplySettings (void)
{
    Host_WriteConfiguration();
    Menu_SetSound(MENU_SND_ENTER);
}

/*
===============
Menu_Video_Set
===============
*/
void Menu_Video_Set (void)
{
#ifdef RENDERER_SUPPORTS_DITHERING
    platform_supports_dithering = true;
#else
    platform_supports_dithering = false;
#endif

    Menu_ResetMenuButtons();

    m_previous_state = m_state;
	m_state = m_video;
}

void Menu_Video_SetStrings (void)
{
    if ((int)scr_showfps.value == 1) {
        fps_string = "ENABLED";
    } else {
        fps_string = "DISABLED";
    }

    if ((int)r_runqmbparticles.value == 1) {
        particles_string = "ENABLED";
    } else {
        particles_string = "DISABLED";
    }

    if ((int)r_retro.value == 1) {
        retro_string = "NEAREST";
    } else {
        retro_string = "LINEAR";
    }

    if ((int)r_dithering.value == 1) {
        dithering_string = "ENABLED";
    } else {
        dithering_string = "DISABLED";
    }

    switch ((int)vid_ui_aspect.value) {
        case 1:
            ui_aspect_string = "4:3";
            break;
        case 2:
            ui_aspect_string = "16:9";
            break;
        default:
            ui_aspect_string = "NATIVE";
            break;
    }

#ifdef PLATFORM_SUPPORTS_VIDEO_OPTIONS
    fullscreen_string = vid_fullscreen.value ? "ENABLED" : "DISABLED";
    vsync_string = r_vsync.value ? "ENABLED" : "DISABLED";
#endif
}

/*
===============
Menu_Video_Draw
===============
*/
void Menu_Video_Draw (void)
{
    int video_items = 0;
    int option_order = 8;

	// Background
	Menu_DrawCustomBackground (true);

	// Header
	Menu_DrawTitle ("VIDEO OPTIONS", MENU_COLOR_WHITE);
    // Map panel makes the background darker
    Menu_DrawMapPanel();
    // Set value strings
    Menu_Video_SetStrings();

    // Show FPS
    Menu_DrawButton (1, video_items++, "SHOW FPS", "Toggles display of FPS Values.", Menu_Video_ApplyShowFPS); ;
    Menu_DrawOptionButton (1, fps_string);

    // Max FPS
    Menu_DrawButton (2, video_items++, "MAX FPS", "0 disables the FPS limit; VSync can still limit frame rate.", NULL);
#ifdef PLATFORM_SUPPORTS_HIGH_FRAMERATES
    Menu_DrawOptionSlider (2, video_items-1, 0, 500, cl_maxfps, "cl_maxfps", false, true, 5.0f);
#else
    Menu_DrawOptionSlider (2, video_items-1, 0, 60, cl_maxfps, "cl_maxfps", false, true, 5.0f);
#endif

    // Field of View
    Menu_DrawButton (3, video_items++, "FIELD OF VIEW", "Change Camera Field of View", NULL);
    Menu_DrawOptionSlider (3, video_items-1, 60, 160, scr_fov, "fov", false, true, 10.0f);

    // Brightness
    Menu_DrawButton (4, video_items++, "BRIGHTNESS", "Adjust screen brightness.", NULL);
    Menu_DrawOptionSlider (4, video_items-1, 0, 1, v_brightness, "brightness", false, false, 0.1f);


    Menu_DrawButton (5, video_items++, "UI ASPECT RATIO", "Set the width used by menus and HUD.", Menu_Video_ApplyUIAspect);
    Menu_DrawOptionButton (5, ui_aspect_string);

    // Particles 
    Menu_DrawButton (6, video_items++, "PARTICLES", "Trade Particle Effects for Performance.", Menu_Video_ApplyParticles);
    Menu_DrawOptionButton (6, particles_string);

    // Retro (texture filtering)
    Menu_DrawButton (7, video_items++, "TEXTURE FILTERING", "Choose 3D Environment Filtering Mode.", Menu_Video_ApplyTextureFiltering);
    Menu_DrawOptionButton (7, retro_string);

#ifdef PLATFORM_USES_PROJECTION_WIDESCREEN
    Menu_DrawButton (option_order, video_items++, "SCREEN MODE", "Change display proportions.", Menu_Video_ApplyScreenMode);
    Menu_DrawOptionButton (option_order++, vid_widescreen.value ? "WIDESCREEN" : "FULL SCREEN");
#endif
#ifdef PLATFORM_SUPPORTS_OVERSCAN
    Menu_DrawButton (option_order, video_items++, "SCREEN INSET", "Move screen edges inward to fit your TV.", NULL);
    Menu_DrawOptionSlider (option_order++, video_items-1, 0, 10, vid_overscan, "vid_overscan", false, true, 1.0f);
#endif

    // Dithering 
    if (platform_supports_dithering) {
        Menu_DrawButton (option_order, video_items++, "DITHERING", "Toggle Decrease in Color Banding", Menu_Video_ApplyDithering);
        Menu_DrawOptionButton (option_order++, dithering_string);
    }

#ifdef PLATFORM_SUPPORTS_RESOLUTION_SCALE
    Menu_DrawButton (option_order, video_items++, "RESOLUTION SCALE", "Scale 3D Rendering Resolution.", NULL);
    Menu_DrawOptionSlider (option_order++, video_items-1, VID_RENDER_SCALE_MIN, VID_RENDER_SCALE_MAX, vid_render_scale, "vid_render_scale", false, true, 1.0f);
#endif

#ifdef PLATFORM_SUPPORTS_VIDEO_OPTIONS
    Menu_DrawButton (option_order, video_items++, "FULLSCREEN", "Toggle desktop fullscreen mode.", Menu_Video_ApplyFullscreen);
    Menu_DrawOptionButton (option_order++, fullscreen_string);

    Menu_DrawButton (option_order, video_items++, "VSYNC", "Synchronize frames to the display refresh rate.", Menu_Video_ApplyVSync);
    Menu_DrawOptionButton (option_order++, vsync_string);
#endif

    Menu_DrawDivider(-2.5);
	Menu_DrawButton(-2, video_items++, "APPLY", "Save & Apply Settings.", Menu_Configuration_ApplySettings);
	Menu_DrawButton(-1, video_items, "BACK", "Return to Main Menu.", Menu_Configuration_Set);
}
