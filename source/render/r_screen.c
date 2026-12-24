/*
 * Copyright (C) 1996-1997 Id Software, Inc.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
 *
 */

// screen.c -- master for refresh, status bar, console, chat, notify, etc

#include "../nzportable_def.h"
#include "../menu/menu_defs.h"
#ifdef MENU_COOPERATIVE
#include "../coop_room.h"
#endif
#include "r_fov.h"
#include "r_alias_lerp.h"

/*
 *
 * background clear
 * rendering
 * turtle/net/ram icons
 * sbar
 * centerprint / slow centerprint
 * notify lines
 * intermission / finale overlay
 * loading plaque
 * console
 * menu
 *
 * required background clears
 * required update regions
 *
 *
 * syncronous draw mode or async
 * One off screen buffer, with updates either copied or xblited
 * Need to double buffer?
 *
 *
 * async draw will require the refresh area to be cleared, because it will be
 * xblited, but sync draw can just ignore it.
 *
 * sync
 * draw
 *
 * CenterPrint ()
 * SlowPrint ()
 * Screen_Update ();
 * Con_Printf ();
 *
 * net
 * turn off messages option
 *
 * the refresh is allways rendered, unless the console is full screen
 *
 *
 * console is:
 *  notify lines
 *  half
 *  full
 *
 *
 */


int glx, gly, glwidth, glheight;

// only the refresh window will be updated unless these variables are flagged
int scr_copytop;
int scr_copyeverything;

float scr_con_current;
float scr_conlines; // lines of console to display

float oldscreensize, oldfov;
float scr_render_fov = 90.0f;
float scr_render_viewmodel_fov = 70.0f;
static scr_zoom_t scr_zoom;

float SCR_GetViewmodelScale(void)
{
    if (!r_refdef.vrect.height)
        return SCR_ViewmodelScale(scr_render_fov, scr_render_viewmodel_fov, 16.0f / 9.0f);
    return SCR_ViewmodelScale(r_refdef.fov_x, scr_render_viewmodel_fov,
        (float)r_refdef.vrect.width / r_refdef.vrect.height);
}

float scr_alias_lerp_distance_squared = 160000.0f;

cvar_t scr_viewsize       = { "viewsize", "100", true };
cvar_t scr_fov            = { "fov", "90", true }; // 10 - 170
cvar_t scr_fov_viewmodel  = { "r_viewmodel_fov", "70", true };
#ifdef PLATFORM_USES_PROJECTION_WIDESCREEN
cvar_t vid_widescreen = { "vid_widescreen", "0", true };
#endif
cvar_t scr_conspeed       = { "scr_conspeed", "300" };
cvar_t scr_centertime     = { "scr_centertime", "5" };
cvar_t scr_showram        = { "showram", "1" };
cvar_t scr_showturtle     = { "showturtle", "0" };
cvar_t scr_showpause      = { "showpause", "1" };
cvar_t scr_printspeed     = { "scr_printspeed", "8" };
cvar_t scr_showfps        = { "show_fps", "0", true };
cvar_t scr_loadscreen     = { "scr_loadscreen", "1" };
cvar_t gl_triplebuffer    = { "gl_triplebuffer", "1", true };
cvar_t cl_crosshair_debug = { "cl_crosshair_debug", "0", true };
#ifdef __PSP__
cvar_t scr_coloredtext = { "scr_coloredtext", "1", true };
cvar_t scr_conheight   = { "scr_conheight", "0.5" };

#endif

extern cvar_t crosshair;

qboolean scr_initialized; // ready to draw

int hitmark;

int scr_fullupdate;

int ShowBlslogo;

int clearconsole;
int clearnotify;

int sb_lines;

viddef_t vid; // global video state

vrect_t scr_vrect;

qboolean scr_disabled_for_loading;
qboolean scr_drawloading;
float scr_disabled_time;

qboolean block_drawing;

void
SCR_ScreenShot_f(void);

/*
 * ===============================================================================
 *
 * CENTER PRINTING
 *
 * ===============================================================================
 */

float
CalcFov(float fov_x, float width, float height)
{
    float a;
    float x;

    if (fov_x < 1 || fov_x > 179)
        Sys_Error("Bad fov: %f", (double) fov_x);

    x = width / tanf(fov_x / 360.0f * (float) M_PI);

    a = atanf(height / x);

    a = a * 360.0f / (float) M_PI;

    return a;
}

/*
 * =================
 * SCR_CalcRefdef
 *
 * Must be called whenever vid changes
 * Internal use only
 * =================
 */
static void
SCR_CalcRefdef(void)
{
    float size;
    int h;
    qboolean full = false;


    scr_fullupdate    = 0; // force a background redraw
    vid.recalc_refdef = 0;

    // ========================================

    // bound viewsize
    if (scr_viewsize.value < 30)
        Cvar_Set("viewsize", "30");
    if (scr_viewsize.value > 120)
        Cvar_Set("viewsize", "120");


    // bound field of view
    if (scr_fov.value < 10)
        Cvar_Set("fov", "10");
    if (scr_fov.value > 170)
        Cvar_Set("fov", "170");

    // intermission is always full screen
    if (cl.intermission)
        size = 120;
    else
        size = scr_viewsize.value;

    if (size >= 120)
        sb_lines = 0;  // no status bar at all
    else if (size >= 110)
        sb_lines = 24;  // no inventory
    else
        sb_lines = 24 + 16 + 8;

    if (scr_viewsize.value >= 100.0f) {
        full     = true;
        size     = 100.0;
        sb_lines = 0;
    } else
        size = scr_viewsize.value;
    if (cl.intermission) {
        full     = true;
        size     = 100;
        sb_lines = 0;
    }
    size /= 100.0f;

    h = vid.height - sb_lines;

    r_refdef.vrect.width = vid.width * size;
    if (r_refdef.vrect.width < 96) {
        size = 96.0 / r_refdef.vrect.width;
        r_refdef.vrect.width = 96; // min for icons
    }

    r_refdef.vrect.height = vid.height * size;
    if (r_refdef.vrect.height > vid.height - sb_lines)
        r_refdef.vrect.height = vid.height - sb_lines;
    if (r_refdef.vrect.height > vid.height)
        r_refdef.vrect.height = vid.height;
    r_refdef.vrect.x = (vid.width - r_refdef.vrect.width) / 2;
    if (full)
        r_refdef.vrect.y = 0;
    else
        r_refdef.vrect.y = (h - r_refdef.vrect.height) / 2;

    r_refdef.fov_x = scr_render_fov;
#ifdef PLATFORM_USES_PROJECTION_WIDESCREEN
    if (vid_widescreen.value)
        r_refdef.fov_x = atanf(tanf(scr_render_fov * (float)M_PI / 360.0f) *
            ((float)vid.width / glwidth)) * 360.0f / (float)M_PI;
#endif
    r_refdef.fov_y = CalcFov(r_refdef.fov_x, r_refdef.vrect.width, r_refdef.vrect.height);

    scr_vrect = r_refdef.vrect;
} /* SCR_CalcRefdef */

/*
 * =================
 * SCR_SizeUp_f
 *
 * Keybinding command
 * =================
 */
void
SCR_SizeUp_f(void)
{
    Cvar_SetValue("viewsize", scr_viewsize.value + 10);
    vid.recalc_refdef = 1;
}

/*
 * =================
 * SCR_SizeDown_f
 *
 * Keybinding command
 * =================
 */
void
SCR_SizeDown_f(void)
{
    Cvar_SetValue("viewsize", scr_viewsize.value - 10);
    vid.recalc_refdef = 1;
}

// ============================================================================

/*
 * ==================
 * SCR_Init
 * ==================
 */
void
SCR_Init(void)
{
    Cvar_RegisterVariable(&scr_fov);
    Cvar_RegisterVariable(&scr_fov_viewmodel);
#ifdef PLATFORM_USES_PROJECTION_WIDESCREEN
    Cvar_RegisterVariable(&vid_widescreen);
#endif
    Cvar_RegisterVariable(&scr_viewsize);
    Cvar_RegisterVariable(&scr_conspeed);
    Cvar_RegisterVariable(&scr_showram);
    Cvar_RegisterVariable(&scr_showturtle);
    Cvar_RegisterVariable(&scr_showpause);
    Cvar_RegisterVariable(&scr_centertime);
    Cvar_RegisterVariable(&scr_printspeed);
    Cvar_RegisterVariable(&scr_showfps);
    Cvar_RegisterVariable(&scr_loadscreen);
    Cvar_RegisterVariable(&cl_crosshair_debug);
    #ifdef __PSP__
    Cvar_RegisterVariable(&scr_coloredtext);
    Cvar_RegisterVariable(&scr_conheight);
    Cvar_RegisterVariable(&r_dithering);
    #endif

    Cvar_RegisterVariable(&gl_triplebuffer);

    //
    // register our commands
    //
#ifndef __PS2__
    Cmd_AddCommand("screenshot", SCR_ScreenShot_f);
#endif
    Cmd_AddCommand("sizeup", SCR_SizeUp_f);
    Cmd_AddCommand("sizedown", SCR_SizeDown_f);

    hitmark = Image_LoadImage("gfx/hud/hit_marker", IMAGE_TGA, 0, true, false);

    scr_initialized = true;
}

// ============================================================================

/*
 * ==============
 * SCR_DrawFPS -- johnfitz
 * ==============
 */
void
SCR_DrawFPS(void)
{
    static double oldtime    = 0;
    static double lastfps    = 0;
    static int oldframecount = 0;
    double elapsed_time;
    float blend;
    int red, green, blue;
    int frames;

    elapsed_time = realtime - oldtime;
    frames       = r_framecount - oldframecount;

    if (elapsed_time < 0 || frames < 0) {
        oldtime       = realtime;
        oldframecount = r_framecount;
        return;
    }
    // update value every 3/4 second
    if (elapsed_time > 0.75) {
        lastfps       = frames / elapsed_time;
        oldtime       = realtime;
        oldframecount = r_framecount;
    }

    if (scr_showfps.value) {
        char st[16];

        if (lastfps <= 15) {
            red   = 255;
            green = blue = 0;
        } else if (lastfps < 30)   {
            blend = (lastfps - 15) / 15;
            red   = 255 * (1 - blend);
            green = 255 * blend;
            blue  = 0;
        } else if (lastfps < 60)   {
            blend = (lastfps - 30) / 30;
            red   = 0;
            green = 255 * (1 - blend);
            blue  = 255 * blend;
        } else   {
            red  = green = 0;
            blue = 255;
        }
        sprintf(st, "%4.0f fps", lastfps);
        Draw_ColoredString(vid.width - UI_Offset() - getTextWidth(st, vid.scale) - (4 * vid.scale),
          2 * vid.scale, st, red, green, blue, 255, vid.scale);
    }
} /* SCR_DrawFPS */

/*
 * ==================
 * SCR_SetUpToDrawConsole
 * ==================
 */
void
SCR_SetUpToDrawConsole(void)
{
    Con_CheckResize();

    if (scr_drawloading)
        return;  // never a console with loading plaque

    // decide on the height of the console
    if (!cl.worldmodel || cls.signon != SIGNONS) {// blubs here, undid it actually
        con_forcedup = true;
    } else   {
        con_forcedup = false;
    }

    if (con_forcedup) {
        scr_conlines    = vid.height; // full screen
        scr_con_current = scr_conlines;
    } else if (key_dest == key_console)
        scr_conlines = vid.height / 2.0f;  // half screen
    else
        scr_conlines = 0;  // none visible

    if (scr_conlines < scr_con_current) {
        scr_con_current -= scr_conspeed.value * (float) host_frametime;
        if (scr_conlines > scr_con_current)
            scr_con_current = scr_conlines;
    } else if (scr_conlines > scr_con_current)   {
        scr_con_current += scr_conspeed.value * (float) host_frametime;
        if (scr_conlines < scr_con_current)
            scr_con_current = scr_conlines;
    }

    if (clearnotify++ < vid.numpages) { } else
        con_notifylines = 0;
} /* SCR_SetUpToDrawConsole */

/*
 * ==================
 * SCR_DrawConsole
 * ==================
 */
void
SCR_DrawConsole(void)
{
    if (scr_con_current) {
        scr_copyeverything = 1;
        Con_DrawConsole(scr_con_current, true, vid.scale);
        clearconsole = 0;
    } else   {
        if (key_dest == key_game || key_dest == key_message)
            Con_DrawNotify();  // only draw notify in game
    }
}

/*
 * ==============================================================================
 *
 *                      SCREEN SHOTS
 *
 * ==============================================================================
 */

#ifndef __PSP__
#ifndef __PS2__
typedef struct _TargaHeader {
    unsigned char  id_length, colormap_type, image_type;
    unsigned short colormap_index, colormap_length;
    unsigned char  colormap_size;
    unsigned short x_origin, y_origin, width, height;
    unsigned char  pixel_size, attributes;
} TargaHeader;


/*
 * ==================
 * SCR_ScreenShot_f
 * ==================
 */
void
SCR_ScreenShot_f(void)
{
    byte * buffer;
    char pcxname[80];
    char checkname[MAX_OSPATH * 2];
    int i, pixels;
    qboolean captured;

    //
    // find a file name to save it to
    //
    strcpy(pcxname, "quake00.tga");

    for (i = 0 ; i <= 99 ; i++) {
        pcxname[5] = i / 10 + '0';
        pcxname[6] = i % 10 + '0';
        snprintf(checkname, MAX_OSPATH * 2, "%s/%s", com_gamedir, pcxname);
        if (Sys_FileTime(checkname) == -1)
            break;  // file doesn't exist
    }
    if (i == 100) {
        Con_Printf("SCR_ScreenShot_f: Couldn't create a PCX file\n");
        return;
    }


    pixels = glwidth * glheight;
    buffer = malloc(pixels * 4 + 18);
    if (!buffer)
        Sys_Error("SCR_ScreenShot_f: out of memory");
    memset(buffer, 0, 18);
    buffer[2]  = 2; // uncompressed type
    buffer[12] = glwidth & 255;
    buffer[13] = glwidth >> 8;
    buffer[14] = glheight & 255;
    buffer[15] = glheight >> 8;
    buffer[16] = 24; // pixel size

    Hyena_SelectReadBuffer(true);
    captured = Hyena_ReadPixels(glx, gly, glwidth, glheight, buffer + 18);
    Hyena_SelectReadBuffer(false);
    if (!captured) {
        free(buffer);
        Con_Printf("SCR_ScreenShot_f: Could not read the framebuffer\n");
        return;
    }

    // Compact RGBA to the TGA's BGR layout in place.
    for (i = 0; i < pixels; ++i) {
        byte red = buffer[18 + i * 4];
        byte green = buffer[18 + i * 4 + 1];
        byte blue = buffer[18 + i * 4 + 2];
        buffer[18 + i * 3] = blue;
        buffer[18 + i * 3 + 1] = green;
        buffer[18 + i * 3 + 2] = red;
    }
    COM_WriteFile(pcxname, buffer, pixels * 3 + 18);

    free(buffer);
    Con_Printf("Wrote %s\n", pcxname);
} /* SCR_ScreenShot_f */

#else
void SCR_ScreenShot_f(void)
{
    Con_Printf("Screenshots are not supported on PS2\n");
}
#endif /* ifndef __PS2__ */
#endif /* ifndef __PSP__ */


// =============================================================================


/*
 * ===============
 * SCR_BeginLoadingPlaque
 *
 * ================
 */
void
SCR_BeginLoadingPlaque(void)
{
    S_StopAllSounds(true);

    if (cls.state != ca_connected)
        return;

    if (cls.signon != SIGNONS)
        return;

    // redraw with no console and the loading plaque
    Con_ClearNotify();
    scr_con_current = 0;

    scr_drawloading = true;
    scr_fullupdate  = 0;
    SCR_UpdateScreen();
    scr_drawloading = false;

    scr_disabled_for_loading = true;
    scr_disabled_time        = realtime;
    scr_fullupdate = 0;
}

/*
 * ===============
 * SCR_EndLoadingPlaque
 *
 * ================
 */
void
SCR_EndLoadingPlaque(void)
{
    scr_disabled_for_loading = false;
    scr_fullupdate = 0;
    Con_ClearNotify();
}

// =============================================================================

char * scr_notifystring;
qboolean scr_drawdialog;

void
SCR_DrawNotifyString(void)
{
    char * start;
    char line[41];
    int l;
    int j;
    int x, y;

    start = scr_notifystring;

    y = vid.height * 0.35;

    do{
        // scan the width of the line
        for (l = 0 ; l < 40 ; l++)
            if (start[l] == '\n' || !start[l])
                break;
        memcpy(line, start, l);
        line[l] = '\0';
        x       = (vid.width - getTextWidth(line, vid.scale)) / 2;
        for (j = 0 ; j < l ; j++) {
            Draw_CharacterRGBA(x, y, start[j], 255, 255, 255, 255, vid.scale);
            if (start[j] == ' ')
                x += 4 * vid.scale;
            else if ((int) start[j] < 33 || (int) start[j] > 126)
                x += 8 * vid.scale;
            else
                x += (font_kerningamount[(int) (start[j] - 33)] + 1) * vid.scale;
        }

        y += 8 * vid.scale;

        while (*start && *start != '\n')
            start++;

        if (!*start)
            break;
        start++; // skip the \n
    } while (1);
} /* SCR_DrawNotifyString */

/*
 * ==================
 * SCR_ModalMessage
 *
 * Displays a text string in the center of the screen and waits for a Y or N
 * keypress.
 * ==================
 */
int
SCR_ModalMessage(char * text)
{
    if (cls.state == ca_dedicated)
        return true;

    scr_notifystring = text;

    // draw a fresh screen
    scr_fullupdate = 0;
    scr_drawdialog = true;
    SCR_UpdateScreen();
    scr_drawdialog = false;

    S_ClearBuffer(); // so dma doesn't loop current sound

    do{
        key_count = -1; // wait for a key down and up
        Sys_SendKeyEvents();
    } while (key_lastpress != 'y' && key_lastpress != 'n' && key_lastpress != K_ESCAPE);

    scr_fullupdate = 0;
    SCR_UpdateScreen();

    return key_lastpress == 'y';
}

// =============================================================================

/*
 * ===============
 * SCR_BringDownConsole
 *
 * Brings the console down and fades the palettes back to normal
 * ================
 */
void
SCR_BringDownConsole(void)
{
    int i;


    for (i = 0 ; i < 20 && scr_conlines != scr_con_current ; i++)
        SCR_UpdateScreen();

    cl.cshifts[0].percent = 0; // no area contents palette on next frame
    VID_SetPalette(host_basepal);
}

/*
 * ==================
 * SCR_UpdateScreen
 *
 * This is called every frame, and can also be called explicitly to flush
 * text to the screen.
 *
 * WARNING: be very careful calling this from elsewhere, because the refresh
 * needs almost the entire 256k of stack space!
 * ==================
 */

int
GetWeaponZoomAmount(void)
{
    switch (cl.stats[STAT_ACTIVEWEAPON]) {
        case W_COLT:
            return 10;

            break;
        case W_SPRING:
        case W_PULVERIZER:
        case W_KAR:
        case W_ARMAGEDDON:
            return 25;

            break;
        case W_KAR_SCOPE:
        case W_HEADCRACKER:
            return 47;

            break;
        case W_THOMPSON:
        case W_GIBS:
            return 10;

            break;
        case W_TRENCH:
        case W_GUT:
            return 10;

            break;
        case W_357:
        case W_KILLU:
            return 5;

            break;
        case W_MG:
        case W_BARRACUDA:
            return 15;

            break;
        case W_DB:
        case W_BORE:
        case W_SAWNOFF:
            return 10;

            break;
        case W_M1A1:
        case W_WIDDER:
            return 20;

            break;
        case W_M16:
        case W_SKULL:
        case W_BAR:
        case W_WIDOW:
            return 30;

            break;
        case W_FG:
        case W_IMPELLER:
            return 30;

            break;
        case W_GEWEHR:
        case W_COMPRESSOR:
            return 25;

            break;
        case W_PPSH:
        case W_REAPER:
            return 10;

            break;
        case W_MP40:
        case W_AFTERBURNER:
            return 10;

            break;
        case W_MP5:
        case W_KOLLIDER:
            return 10;

            break;
        case W_STG:
        case W_SPATZ:
            return 20;

            break;
        case W_M1:
        case W_M1000:
            return 25;

            break;
        case W_BROWNING:
        case W_ACCELERATOR:
            return 15;

            break;
        case W_PTRS:
        case W_PENETRATOR:
            return 50;

            break;
        case W_TYPE:
        case W_SAMURAI:
            return 10;

            break;
        case W_RAY:
        case W_PORTER:
            return 5;

            break;
        default:
            return 5;

            break;
    }
} /* GetWeaponZoomAmount */

static void
SCR_DrawBrightness(void)
{
    float brightness = bound(0.0f, v_brightness.value, 1.0f);
    float amount = fabsf(brightness - 0.5f) * 2.0f;
    if (brightness > 0.5f)
        amount *= 0.25f;
    byte color = brightness > 0.5f ? 255 : 0;
    byte alpha = (byte)(amount * 255.0f + 0.5f);
    hyena_colored_vertex_t vertices[4] = {0};
    static const unsigned short indices[6] = {0, 1, 2, 0, 2, 3};

    if (!alpha)
        return;

    vertices[1].xyz[0] = vertices[2].xyz[0] = vid.width;
    vertices[2].xyz[1] = vertices[3].xyz[1] = vid.height;
    for (int i = 0; i < 4; ++i) {
        vertices[i].color[0] = vertices[i].color[1] = vertices[i].color[2] = color;
        vertices[i].color[3] = alpha;
    }

    Hyena_Set2D();
    Hyena_FogDisable();
    Hyena_DisableCapability(HYE_ALPHA_TEST);
    Hyena_DisableCapability(HYE_TEXTURE_2D);
    Hyena_EnableCapability(HYE_BLEND);
    Hyena_SetBlendFunction(HYE_SRC_ALPHA, brightness > 0.5f ? HYE_ONE : HYE_ONE_MINUS_SRC_ALPHA);
    Hyena_DrawIndexedTriangles(vertices, 4, indices, 6, false);
    Hyena_SetBlendFunction(HYE_SRC_ALPHA, HYE_ONE_MINUS_SRC_ALPHA);
    Hyena_DisableCapability(HYE_BLEND);
    Hyena_EnableCapability(HYE_TEXTURE_2D);
    Hyena_EnableCapability(HYE_ALPHA_TEST);
    Hyena_SetColor(1, 1, 1, 1);
}

void
SCR_UpdateScreen(void)
{
    static int zoom_view;
    float zoom_step;

    if (block_drawing)
        return;

    vid.numpages = 2 + gl_triplebuffer.value;

    scr_copytop        = 0;
    scr_copyeverything = 0;

    if (scr_disabled_for_loading && !LoadingScreen_IsActive()) {
        if ((float) realtime - scr_disabled_time > 60) {
            scr_disabled_for_loading = false;
            Con_Printf("load failed.\n");
        } else
            return;
    }

    if (!scr_initialized || !con_initialized)
        return;  // not initialized yet


    GL_BeginRendering(&glx, &gly, &glwidth, &glheight);
    //
    // determine size of refresh window
    //

    zoom_step = zoom_view != cl.viewentity ? 1.0f : (float)host_frametime;
    zoom_view = cl.viewentity;
    SCR_UpdateZoom(&scr_zoom, scr_fov.value, scr_fov_viewmodel.value, cl.stats[STAT_ZOOM], GetWeaponZoomAmount(), zoom_step, cls.state == ca_connected && cl.stats[STAT_HEALTH] > 0 && !cl.intermission);
    scr_render_fov = SCR_BoundFov(SCR_BoundFov(scr_fov.value) - scr_zoom.world_zoom);
    scr_render_viewmodel_fov = scr_fov_viewmodel.value == 0.0f ? 0.0f :
        SCR_BoundFov(SCR_BoundFov(scr_fov_viewmodel.value) - scr_zoom.viewmodel_zoom);

    scr_alias_lerp_distance_squared = R_AliasLerpDistanceSquared(
        vid.height, SCR_BoundFov(scr_fov.value), scr_render_fov);

    if (oldfov != scr_render_fov) {
        oldfov = scr_render_fov;
        vid.recalc_refdef = true;
    }

    if (oldscreensize != scr_viewsize.value) {
        oldscreensize     = scr_viewsize.value;
        vid.recalc_refdef = true;
    }

    if (vid.recalc_refdef)
        SCR_CalcRefdef();

    //
    // do 3D refresh drawing, and then update the screen
    //
#ifdef MENU_COOPERATIVE
    if (NET_RoomInLobby() && key_dest == key_menu) {
        Draw_Set2D();
        Menu_Draw();
        Draw_Flush();
        V_UpdatePalette();
        SCR_DrawBrightness();
        GL_EndRendering();
        return;
    }
#endif

    if (!LoadingScreen_IsWaiting() && !cl.match_loading) {
        SCR_SetUpToDrawConsole();
        V_RenderView();
    }

    Draw_Set2D();

    if (!LoadingScreen_IsWaiting() && !cl.match_loading) {
        // muff - to show FPS on screen
        SCR_DrawFPS();
        HUD_Draw();
        HUD_Chat();
        SCR_DrawConsole();
        Menu_Draw();
#ifdef PLATFORM_SUPPORTS_TOUCH
        Touch_Draw();
#endif
    }

    if (scr_loadscreen.value || cl.match_loading) {
        Menu_DrawLoadScreen();
    }

    Draw_LoadingFill();

    // Flush 2D draws before changing the palette or CLUT.
    Draw_Flush();
    V_UpdatePalette();
    SCR_DrawBrightness();

    GL_EndRendering();
} /* SCR_UpdateScreen */
