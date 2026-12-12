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

#include "../../../nzportable_def.h"
#include "../sdl_local.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#ifndef __EMSCRIPTEN__
#include "nzportable_icon.h"
#endif

SDL_Window *sdl_window;
SDL_GLContext sdl_gl_context;
int sdl_window_width = 1280;
int sdl_window_height = 720;
cvar_t vid_width = {"vid_width", "1280", true};
cvar_t vid_height = {"vid_height", "720", true};
cvar_t vid_fullscreen = {"vid_fullscreen", "0", true};
extern cvar_t r_vsync;

unsigned d_8to24table[256];
unsigned char d_15to8table[65536];
int texture_mode = GL_LINEAR;
double gldepthmin, gldepthmax;
qboolean isPermedia = true;
static float vid_gamma = 1.0f;
static int sdl_fullscreen = -1;
static int sdl_vsync = -1;

void
GL_Init(void)
{
#ifdef __EMSCRIPTEN__
    glClearDepthf(1.0f);
#else
    glClearDepth(1.0);
#endif
    glClearColor(16.0f / 255.0f, 32.0f / 255.0f, 64.0f / 255.0f, 1.0f);
    glCullFace(GL_FRONT);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glClear(GL_COLOR_BUFFER_BIT);
    Hyena_GLInit();
}

#ifdef __EMSCRIPTEN__
EM_JS(float, VID_WebSafeTop, (), {
    const inset = parseFloat(getComputedStyle(Module.canvas).getPropertyValue('--safe-top')) || 0;
    return inset / Math.max(1, Module.canvas.getBoundingClientRect().height);
});

EM_JS(void, VID_WebCanvasSize, (int * width, int * height), {
    const rect = Module.canvas.getBoundingClientRect();
    HEAP32[width >> 2] = Math.max(1, Math.floor(rect.width));
    HEAP32[height >> 2] = Math.max(1, Math.floor(rect.height));
});
#endif

void
VID_SDLResize(void)
{
    int width, height;

    if (!sdl_window)
        return;
    SDL_GL_GetDrawableSize(sdl_window, &width, &height);
    if (width < 1 || height < 1 || (width == (int)vid.width && height == (int)vid.height))
        return;
    Touch_Clear();
#ifdef __EMSCRIPTEN__
    Touch_SetSafeTop(VID_WebSafeTop());
#endif
    sdl_window_width = width;
    sdl_window_height = height;
    vid.width = vid.maxwarpwidth = width;
    vid.height = vid.maxwarpheight = height;
    vid.aspect = ((float)height / width) * (320.0f / 240.0f);
    vid.scale = fminf(width / 320.0f, height / (float)STD_UI_HEIGHT);
    if (vid.scale < 1)
        vid.scale = 1;
    vid.conwidth = width;
    vid.conheight = height;
    vid.recalc_refdef = true;
}

void
GL_BeginRendering(int * x, int * y, int * width, int * height)
{
#ifdef __EMSCRIPTEN__
    if (!COM_CheckParm("-fixedcanvas")) {
        int css_width, css_height, window_width, window_height;
        VID_WebCanvasSize(&css_width, &css_height);
        SDL_GetWindowSize(sdl_window, &window_width, &window_height);
        if (css_width != window_width || css_height != window_height)
            SDL_SetWindowSize(sdl_window, css_width, css_height);
    }
#endif
    VID_SDLResize();
    *x = *y = 0;
    SDL_GL_GetDrawableSize(sdl_window, width, height);
    sdl_window_width = *width;
    sdl_window_height = *height;
    Hyena_GLBeginScene(*width, *height);
}

void
VID_SetFullscreen(qboolean fullscreen)
{
    if (!sdl_window)
        return;
    if (SDL_SetWindowFullscreen(sdl_window, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0) {
        Con_Printf("Could not change fullscreen mode: %s\n", SDL_GetError());
        return;
    }
    Cvar_SetValue("vid_fullscreen", fullscreen ? 1 : 0);
    sdl_fullscreen = fullscreen ? 1 : 0;
    VID_SDLResize();
}

void
VID_SetVSync(qboolean vsync)
{
    if (!sdl_gl_context)
        return;
#ifdef __EMSCRIPTEN__
    Cvar_SetValue("r_vsync", 1);
    sdl_vsync = 1;
    return;
#endif
    if (SDL_GL_SetSwapInterval(vsync ? 1 : 0) != 0) {
        Con_Printf("Could not change VSync: %s\n", SDL_GetError());
        return;
    }
    Cvar_SetValue("r_vsync", vsync ? 1 : 0);
    sdl_vsync = vsync ? 1 : 0;
}

void GL_EndRendering(void)
{
	int fullscreen = vid_fullscreen.value != 0.0f;
	int vsync = r_vsync.value != 0.0f;
	Draw_Flush();
	if (fullscreen != sdl_fullscreen)
		VID_SetFullscreen(fullscreen);
	if (vsync != sdl_vsync)
		VID_SetVSync(vsync);
	SDL_GL_SwapWindow(sdl_window);
}

void VID_SetPalette(unsigned char *palette)
{
	unsigned i;
	for (i = 0; i < 256; ++i)
		d_8to24table[i] = (255u << 24) | palette[i * 3] | (palette[i * 3 + 1] << 8) | (palette[i * 3 + 2] << 16);
	d_8to24table[255] &= 0x00ffffff;
}

void VID_ShiftPalette(unsigned char *palette) { (void)palette; }

static void Check_Gamma(unsigned char *pal)
{
	unsigned char adjusted[768];
	int i, parameter = COM_CheckParm("-gamma");
	vid_gamma = parameter && parameter + 1 < com_argc ? Q_atof(com_argv[parameter + 1]) : 0.7f;
	for (i = 0; i < 768; ++i) {
		float value = powf((pal[i] + 1) / 256.0f, vid_gamma) * 255.0f + 0.5f;
		adjusted[i] = (unsigned char)(value < 0 ? 0 : value > 255 ? 255 : value);
	}
	memcpy(pal, adjusted, sizeof(adjusted));
}

void
VID_Init(unsigned char * palette)
{
    int parameter;
    Cvar_RegisterVariable(&vid_width);
    Cvar_RegisterVariable(&vid_height);
    Cvar_RegisterVariable(&vid_fullscreen);
    Cvar_RegisterVariable(&vid_render_scale);
    sdl_window_width = (int) vid_width.value;
    sdl_window_height = (int) vid_height.value;
    parameter = COM_CheckParm("-width");
    if (!parameter)
        parameter = COM_CheckParm("+vid_width");
    if (parameter && parameter + 1 < com_argc)
        sdl_window_width = Q_atoi(com_argv[parameter + 1]);
    parameter = COM_CheckParm("-height");
    if (!parameter)
        parameter = COM_CheckParm("+vid_height");
    if (parameter && parameter + 1 < com_argc)
        sdl_window_height = Q_atoi(com_argv[parameter + 1]);
#ifdef __EMSCRIPTEN__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    sdl_window = SDL_CreateWindow("Nazi Zombies: Portable", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  sdl_window_width, sdl_window_height,
                                  SDL_WINDOW_OPENGL |
#ifdef __EMSCRIPTEN__
                                      (COM_CheckParm("-fixedcanvas") ? 0 : SDL_WINDOW_ALLOW_HIGHDPI) |
#else
                                      SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI |
#endif
                                      (vid_fullscreen.value ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (!sdl_window)
        Sys_Error("SDL_CreateWindow: %s", SDL_GetError());
#ifndef __EMSCRIPTEN__
    {
        SDL_Surface * icon = SDL_CreateRGBSurfaceWithFormatFrom((void *) nzportable_icon_rgba, 128, 128, 32, 128 * 4,
                                                                SDL_PIXELFORMAT_RGBA32);
        if (icon) {
            SDL_SetWindowIcon(sdl_window, icon);
            SDL_FreeSurface(icon);
        } else
            Con_Printf("Could not set window icon: %s", SDL_GetError());
    }
#endif
    sdl_gl_context = SDL_GL_CreateContext(sdl_window);
    if (!sdl_gl_context)
        Sys_Error("SDL_GL_CreateContext: %s", SDL_GetError());
    sdl_fullscreen = !!vid_fullscreen.value;
#ifndef __EMSCRIPTEN__
    if (SDL_GL_SetSwapInterval(r_vsync.value ? 1 : 0) != 0)
        Con_Printf("Could not set VSync: %s\n", SDL_GetError());
#else
    Cvar_SetValue("r_vsync", 1);
#endif
    sdl_vsync = !!r_vsync.value;
    SDL_GL_GetDrawableSize(sdl_window, &sdl_window_width, &sdl_window_height);

    vid.maxwarpwidth = vid.width = sdl_window_width;
    vid.maxwarpheight = vid.height = sdl_window_height;
    vid.colormap = host_colormap;
    vid.fullbright = 256 - LittleLong(*((int *) vid.colormap + 2048));
    vid.conwidth = 640;
    vid.conheight = 480;
    vid.aspect = ((float) vid.height / vid.width) * (320.0f / 240.0f);
    vid.scale = fminf(vid.width / 320.0f, vid.height / (float)STD_UI_HEIGHT);
    if (vid.scale < 1)
        vid.scale = 1;
    vid.numpages = 2;
    GL_Init();
    Check_Gamma(palette);
    VID_SetPalette(palette);
    Con_SafePrintf("SDL OpenGL video mode %dx%d initialized.\n", sdl_window_width, sdl_window_height);
}

void
VID_Shutdown(void)
{
    if (sdl_gl_context)
        Hyena_GLShutdown();
    if (sdl_gl_context)
        SDL_GL_DeleteContext(sdl_gl_context);
    if (sdl_window)
        SDL_DestroyWindow(sdl_window);
    sdl_gl_context = NULL;
    sdl_window = NULL;
}
