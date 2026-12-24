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
// r_hud.c -- heads-up display

#include "../nzportable_def.h"
#include "../menu/menu_defs.h"

#ifdef PSP_VFPU
#include <pspmath.h>
#endif

// HUD image defines
image_t sb_round[5];
image_t sb_round_num[10];
image_t sb_moneyback;
image_t sb_moneyback_condensed;
image_t instapic;
static image_t firesalepic;
static image_t bonfiresalepic;
static image_t deathmachinepic;
image_t x2pic;
image_t revivepic;
image_t revive_marker;
image_t jugpic;
image_t floppic;
image_t staminpic;
image_t doublepic;
image_t doublepic2;
image_t speedpic;
image_t deadpic;
image_t mulepic;
static image_t cherrypic;
image_t fragpic;
static image_t stickypic;
static image_t underbarrelpic;
image_t bettypic;
static image_t monkeypic;
image_t equipment_dpadpic;

image_t fx_blood_lu;
image_t fx_blood_ru;
image_t fx_blood_ld;
image_t fx_blood_rd;

// Button image defines
image_t b_rightface;
image_t b_leftface;
image_t b_bottomface;
image_t b_topface;
image_t b_left;
image_t b_right;
image_t b_up;
image_t b_down;
image_t b_lt;
image_t b_rt;
image_t b_zlt;
image_t b_zrt;
image_t b_start;
image_t b_select;
image_t b_home;
#ifdef PLATFORM_USES_GENERIC_GLYPHS
cvar_t cl_controllerglyphs       = { "cl_controllerglyphs", "xbox", true };
static image_t controller_glyphs = -1;
static char loaded_controller_glyphs[MAX_QPATH];
#endif

qboolean has_chaptertitle;
qboolean doubletap_has_damage_buff;
int current_gamemode;

static int hud_tally_until = 11;
static int hud_round_orientation;
static qboolean hud_round_skip_intro;

static void
HUD_Scoreboard_Down(void);
static void
HUD_Scoreboard_Up(void);
static void
HUD_Scoreboard_Toggle(void);

static qboolean scoreboard_held;
static qboolean scoreboard_toggled;

double HUD_Change_time;
double bettyprompt_time;
double nameprint_time;
double hud_maxammo_starttime;
double hud_maxammo_endtime;

int perk_order[HUD_MAX_PERKS];
int current_perk_order;
int perk_orientation;
int score_orientation;

double crosshair_spread_time;
float cur_spread;
float crosshair_offset_step;

char player_name[16];

extern cvar_t waypoint_mode;
extern cvar_t sv_gamemode;

int screenflash_color;
double screenflash_duration;
int screenflash_type;
double screenflash_worktime;
double screenflash_starttime;

int old_points;
int current_points;
int point_change_interval;
int point_change_interval_neg;
int alphabling = 0;
float round_center_x;
float round_center_y;

vec3_t round_color_target;

typedef struct {
    int      difference; // the difference of points
    int      player;     // who does this element belong to?
    float    travel_x;   // distance moved on the x axis
    float    travel_y;   // distance moved on the y axis
    double   start_time;
    qboolean occupied; // is this array being used/occupied?
} point_change_t;

#define MAX_POINT_ELEMENTS 64 // the maximum amount of point differential elements that can be spawned before
                              // we iterate back from 0
point_change_t point_change[MAX_POINT_ELEMENTS];
static int hud_last_points[MAX_SCOREBOARD];
static qboolean hud_last_points_valid[MAX_SCOREBOARD];
static int next_point_change;
static double hud_map_start_time;
static double hud_round_start_time;
static int hud_stopwatch_round;

extern cvar_t scr_centertime;
extern cvar_t scr_printspeed;
extern cvar_t cl_textopacity;
extern cvar_t cl_equipmenthud;
extern cvar_t cl_colorblind;
extern cvar_t cl_cinematic;
extern cvar_t cl_crosshairdot;
extern cvar_t cl_hitmarkers;
extern cvar_t cl_chat_enabled;
extern cvar_t scr_serverstopwatch;
extern cvar_t scr_playerdebuginfo;
extern cvar_t scr_playerdebuginfo_x;
extern cvar_t scr_playerdebuginfo_y;
extern cvar_t crosshair;
extern cvar_t cl_crosshair_debug;
extern qboolean crosshair_pulse_grenade;
extern qboolean croshhairmoving;

static image_t hud_sniper_scope;
static image_t hud_hitmarker;
static double hud_hitmarker_time;
static double hud_hitmarker_ignore_time;
static int hud_hitmarker_type;

#define HUD_CHAT_LINES        7
#define HUD_CHAT_SECONDS      7
#define HUD_CHAT_FADE_SECONDS 2

typedef struct {
    char     prefix[MAX_SCOREBOARDNAME + 10];
    char     message[CHAT_TEXT_SIZE];
    int      slot;
    double   received_at;
} hud_chat_message_t;

typedef struct {
    int      message_index;
    qboolean first;
    char     text[CHAT_TEXT_SIZE];
} hud_chat_row_t;

static hud_chat_message_t hud_chat[HUD_CHAT_LINES];
static int hud_chat_head;
static int hud_chat_count;

static hud_chat_row_t hud_chat_rows[HUD_CHAT_LINES];
static int hud_chat_row_count;
static int hud_chat_width;
static float hud_chat_scale;
static qboolean hud_chat_dirty;

static float
HUD_SmoothStep(float value)
{
    if (value < 0)
        value = 0;
    else if (value > 1)
        value = 1;
    return value * value * (3.0f - 2.0f * value);
}

static void
HUD_DrawTextBackground(int x, int y, int width, int a, float scale)
{
    int pad    = (int) (2 * scale);
    int height = (int) (8 * scale);
    int alpha  = (int) (cl_textopacity.value * a);

    if (alpha > 0)
        Draw_FillByColor(x - pad, y - pad, width + pad * 2,
          height + pad * 2, 0, 0, 0, alpha);
}

static void
HUD_DrawTextBackdrop(int x, int y, const char * text, int r, int g, int b, int a, float scale)
{
    HUD_DrawTextBackground(x, y, getTextWidth((char *) text, scale), a, scale);
    Draw_ColoredString(x, y, (char *) text, r, g, b, a, scale);
}

// Centerprints rise four base pixels while fading in and out.
static char hud_centerstring[1024];
static double hud_center_start;
static int hud_center_lines;
float scr_centertime_off;
float scr_usetime_off;

void
HUD_CenterPrint(char * str)
{
    char * scan;

    Q_strncpyz(hud_centerstring, str, sizeof(hud_centerstring));
    hud_center_start   = Sys_FloatTime();
    scr_centertime_off = scr_centertime.value + 0.5f;
    hud_center_lines   = 1;
    if (*str)
        Con_SilentPrintf("%s%s", str, str[strlen(str) - 1] == '\n' ? "" : "\n");
    for (scan = hud_centerstring; *scan; scan++)
        if (*scan == '\n')
            hud_center_lines++;
}

static void
HUD_DrawCenterPrint(void)
{
    const float transition = 0.25f;
    const float travel     = 4.0f;
    float elapsed = (float) (Sys_FloatTime() - hud_center_start);
    float hold    = scr_centertime.value < 0 ? 0 : scr_centertime.value;
    float alpha, offset, t;
    char * start;
    char line[41];
    int len, y;

    if (!hud_centerstring[0] || key_dest != key_game || elapsed >= hold + transition * 2)
        return;

    if (elapsed < transition) {
        t      = HUD_SmoothStep((float) elapsed / transition);
        alpha  = t;
        offset = travel * (1.0f - t);
    } else if (elapsed < transition + hold) {
        alpha  = 1;
        offset = 0;
    } else {
        t      = HUD_SmoothStep(((float) elapsed - transition - hold) / transition);
        alpha  = 1.0f - t;
        offset = -travel * t;
    }

    y = (hud_center_lines <= 4 ? (int) (vid.height * 0.35f) : 48 * vid.scale)
      + (int) (offset * vid.scale);
    start = hud_centerstring;
    do {
        for (len = 0; len < 40 && start[len] && start[len] != '\n'; len++) { }
        memcpy(line, start, len);
        line[len] = 0;
        HUD_DrawTextBackdrop((vid.width - getTextWidth(line, vid.scale)) / 2, y,
          line, 255, 255, 255, (int) (alpha * 255), vid.scale);
        y     += 10 * vid.scale;
        start += len;
        if (*start == '\n')
            start++;
    } while (*start);
} /* HUD_DrawCenterPrint */

void
HUD_SetPlayerNotice(int type, int duration, const char *name)
{
    const char *format;

    switch (type) {
        case PLAYERNOTICE_CLEAR_REVIVE:
            cl.revive_notice_until = 0;
            return;
        case PLAYERNOTICE_REVIVING:
            snprintf(cl.revive_notice, sizeof(cl.revive_notice), "Reviving %.31s", name);
            cl.revive_notice_until = cl.time + duration;
            return;
        case PLAYERNOTICE_BEING_REVIVED:
            snprintf(cl.revive_notice, sizeof(cl.revive_notice), "%.31s is reviving you", name);
            cl.revive_notice_until = cl.time + duration;
            return;
        case PLAYERNOTICE_DOWNED:
            format = "%.31s needs to be revived";
            break;
        case PLAYERNOTICE_GUNGAME_ADVANCE:
            format = "%.31s reached a new tier!";
            break;
        case PLAYERNOTICE_GUNGAME_WIN:
            format = "%.31s can Activate the Nuke!";
            break;
        default:
            return;
    }

    snprintf(cl.player_notice, sizeof(cl.player_notice), format, name);
    cl.player_notice_until = cl.time + duration;
}

static void
HUD_DrawPlayerNotice(void)
{
    char *text;
    int x;

    if (cl.revive_notice_until > cl.time)
        text = cl.revive_notice;
    else if (cl.player_notice_until > cl.time)
        text = cl.player_notice;
    else
        return;

    x = (vid.width - getTextWidth(text, vid.scale)) / 2;
    HUD_DrawTextBackdrop(x, vid.height / 2, text, 255, 255, 255, 255, vid.scale);
}

void
HUD_ClearChat(void)
{
    hud_chat_head  = 0;
    hud_chat_count = 0;
    hud_chat_dirty = true;
}

void
HUD_RegisterChat(int slot, qboolean team, const char *name, const char *message)
{
    hud_chat_message_t *entry;
    const char *prefix;
    int index;

    index = (hud_chat_head + hud_chat_count) % HUD_CHAT_LINES;
    if (hud_chat_count == HUD_CHAT_LINES)
        hud_chat_head = (hud_chat_head + 1) % HUD_CHAT_LINES;
    else
        hud_chat_count++;

    if (slot == 255)
        prefix = "<%s> ";
    else if (team)
        prefix = "(team) %s: ";
    else
        prefix = "%s: ";

    entry = &hud_chat[index];
    entry->slot = slot;
    snprintf(entry->prefix, sizeof(entry->prefix), prefix, name);
    snprintf(entry->message, sizeof(entry->message), "%s", message);
    entry->received_at = realtime;
    hud_chat_dirty = true;

    Con_SilentPrintf("%s%s\n", entry->prefix, entry->message);

    if (cl_chat_enabled.value)
        S_LocalSound("sounds/misc/talk2.wav");
}

static void
HUD_LayoutChat(int width)
{
    int i;

    hud_chat_row_count = 0;
    hud_chat_width = width;
    hud_chat_scale = vid.scale;
    hud_chat_dirty = false;

    for (i = hud_chat_count - 1; i >= 0 && hud_chat_row_count < HUD_CHAT_LINES; i--) {
        int index = (hud_chat_head + i) % HUD_CHAT_LINES;
        const char *text = hud_chat[index].message;
        qboolean first = true;

        do {
            hud_chat_row_t *row = &hud_chat_rows[hud_chat_row_count++];
            int available = width - 4 * vid.scale;
            int length = 0, space = 0;

            row->message_index = index;
            row->first = first;
            if (first)
                available -= getTextWidth(hud_chat[index].prefix, vid.scale);

            row->text[0] = 0;
            while (length < sizeof(row->text) - 1 && text[length]) {
                row->text[length] = text[length];
                row->text[length + 1] = 0;
                if (getTextWidth(row->text, vid.scale) > available)
                    break;
                if (text[length] == ' ')
                    space = length;
                length++;
            }
            if (text[length] && space)
                length = space;
            if (!length && *text)
                length = 1;
            row->text[length] = 0;
            text += length;
            while (*text == ' ')
                text++;
            first = false;
        } while (*text && hud_chat_row_count < HUD_CHAT_LINES);
    }
}

void
HUD_Chat(void)
{
    int x, y, width, row_height, count, i;

    if (!cl_chat_enabled.value || (key_dest != key_game && key_dest != key_message))
        return;

    while (hud_chat_count && realtime - hud_chat[hud_chat_head].received_at >= HUD_CHAT_SECONDS + HUD_CHAT_FADE_SECONDS) {
        hud_chat_head = (hud_chat_head + 1) % HUD_CHAT_LINES;
        hud_chat_count--;
        hud_chat_dirty = true;
    }
    if (!hud_chat_count)
        return;

    x = 5 * vid.scale;
    width = MIN(290 * vid.scale, vid.width - 10 * vid.scale);
    row_height = 8 * vid.scale;

    if (hud_chat_dirty || hud_chat_width != width || hud_chat_scale != vid.scale)
        HUD_LayoutChat(width);

    count = hud_chat_row_count;
    y = vid.height - count * row_height - 4 * vid.scale;

    for (i = 0; i < count; i++, y += row_height) {
        hud_chat_row_t *row = &hud_chat_rows[i];
        hud_chat_message_t *entry = &hud_chat[row->message_index];
        double age = realtime - entry->received_at;
        int text_x = x;
        float opacity = CLAMP(0.0, (HUD_CHAT_SECONDS + HUD_CHAT_FADE_SECONDS - age) / HUD_CHAT_FADE_SECONDS, 1.0);
        int top_pad = i == 0 ? 2 * vid.scale : 0;
        int bottom_pad = i == count - 1 ? 2 * vid.scale : 0;

        Draw_FillByColor(x - 2 * vid.scale, y - top_pad, width, row_height + top_pad + bottom_pad, 0, 0, 0, 166 * opacity);
        if (row->first) {
            int r = 255, g = 119, b = 102;

            if (entry->slot != 255)
                CL_PlayerColor(entry->slot, &r, &g, &b);
            Draw_ColoredString(x, y, entry->prefix, r, g, b, 255 * opacity, vid.scale);
            text_x += getTextWidth(entry->prefix, vid.scale);
        }
        Draw_ColoredString(text_x, y, row->text, 204, 204, 204, 255 * opacity, vid.scale);
    }
}

#define HUD_USEPRINT_COUNT  256
#define HUD_USEPRINT_LENGTH 256

static char hud_useprint_strings[HUD_USEPRINT_COUNT][HUD_USEPRINT_LENGTH];
static byte hud_useprint_colors[HUD_USEPRINT_COUNT][3];
static char hud_usestring[HUD_USEPRINT_LENGTH];
static char hud_usecost[64];
static double hud_use_until;
static int hud_use_button_x;
static qboolean hud_use_has_button;
static int hud_use_key;
static int hud_use_type;

static int
HUD_FindBoundKey(const char *command, const char **gesture)
{
    static const char *const gestures[] = {"Press", "Double-tap", "Hold"};
    size_t len = strlen(command);

    for (int key = 0; key < MAX_KEYS; key++) {
        if (!IN_KeyMatchesActiveDevice(key))
            continue;
        const char *bindings[] = {keybindings[key], dtbindings[key], holdbindings[key]};
        for (int i = 0; i < 3; ++i) {
            const char *binding = bindings[i];
            if (binding && !strncmp(binding, command, len) && strchr(" \t;\r\n", binding[len])) {
                if (gesture)
                    *gesture = gestures[i];
                return key;
            }
        }
    }
    return -1;
}

static int
HUD_GetBoundKey(const char *command)
{
    return HUD_FindBoundKey(command, NULL);
}

static const char *
HUD_UseKeyLabel(int key)
{
    static char label[32];
    int i;

    if (key < 0)
        return "UNBOUND";

    Q_strncpyz(label, Key_KeynumToString(key), sizeof(label));
    for (i = 0; label[i]; i++)
        label[i] = toupper((unsigned char) label[i]);
    return label;
}

static image_t
HUD_KeyIcon(int key)
{
    #ifdef PLATFORM_USES_GENERIC_GLYPHS
    switch (key) {
        case K_BOTTOMFACE: case K_RIGHTFACE: case K_LEFTFACE: case K_TOPFACE:
        case K_DPAD_UP: case K_DPAD_DOWN: case K_DPAD_LEFT: case K_DPAD_RIGHT:
        case K_LTHUMB: case K_RTHUMB: case K_LTRIGGER: case K_RTRIGGER:
        case K_ZLTRIGGER: case K_ZRTRIGGER: case K_START: case K_SELECT: {
            char identifier[64];
            int loaded_index;
            tex_filebase(cl_controllerglyphs.string, identifier);
            loaded_index = Hyena_FindTexture(identifier);

            if (strcmp(loaded_controller_glyphs, cl_controllerglyphs.string)) {
                char old_identifier[64];
                int old_index = -1;
                if (loaded_controller_glyphs[0]) {
                    tex_filebase(loaded_controller_glyphs, old_identifier);
                    old_index = Hyena_FindTexture(old_identifier);
                }
                if (old_index >= 0) Hyena_DestroyTexture(old_index);
                controller_glyphs = -1;
                loaded_index      = Hyena_FindTexture(identifier);
                Q_strncpyz(loaded_controller_glyphs, cl_controllerglyphs.string,
                  sizeof(loaded_controller_glyphs));
            }

            if (loaded_index >= 0) {
                controller_glyphs = loaded_index;
            } else {
                controller_glyphs = Image_LoadImage(
                    va("gfx/controller_glyphs/%s", cl_controllerglyphs.string), IMAGE_TGA, 0, false, false);
            }
            return controller_glyphs;
        }
        default: return -1;
    }
    #else  /* ifdef PLATFORM_USES_GENERIC_GLYPHS */
    switch (key) {
        case K_UPARROW: return b_up;

        case K_DOWNARROW: return b_down;

        case K_LEFTARROW: return b_left;

        case K_RIGHTARROW: return b_right;

        case K_SELECT: return b_select;

        case K_RIGHTFACE: return b_rightface;

        case K_BOTTOMFACE: return b_bottomface;

        case K_TOPFACE: return b_topface;

        case K_LEFTFACE: return b_leftface;

        case K_LTRIGGER: return b_lt;

        case K_RTRIGGER: return b_rt;

        case K_ZLTRIGGER: return b_zlt;

        case K_ZRTRIGGER: return b_zrt;

        default: return -1;
    }
    #endif /* ifdef PLATFORM_USES_GENERIC_GLYPHS */
} /* HUD_KeyIcon */

#ifdef PLATFORM_USES_GENERIC_GLYPHS
static int
HUD_KeyGlyphIndex(int key)
{
    switch (key) {
        case K_BOTTOMFACE: return 0;

        case K_RIGHTFACE: return 1;

        case K_LEFTFACE: return 2;

        case K_TOPFACE: return 3;

        case K_DPAD_UP: return 4;

        case K_DPAD_DOWN: return 5;

        case K_DPAD_LEFT: return 6;

        case K_DPAD_RIGHT: return 7;

        case K_LTHUMB: return 8;

        case K_RTHUMB: return 9;

        case K_LTRIGGER: return 10;

        case K_RTRIGGER: return 11;

        case K_ZLTRIGGER: return 12;

        case K_ZRTRIGGER: return 13;

        case K_START: return 14;

        case K_SELECT: return 15;

        default: return -1;
    }
} /* HUD_KeyGlyphIndex */

#endif /* ifdef PLATFORM_USES_GENERIC_GLYPHS */

qboolean HUD_KeyHasIcon(int key){ return HUD_KeyIcon(key) >= 0; }

void
HUD_DrawKeyIcon(int x, int y, int key, int size, int alpha)
{
    image_t icon = HUD_KeyIcon(key);

    if (icon < 0) return;

    #ifdef PLATFORM_USES_GENERIC_GLYPHS
    {
        int tile = HUD_KeyGlyphIndex(key);
        if (tile < 0) return;

        Draw_SubPic(x, y, icon, (tile % 8) * 0.125f, (tile / 8) * 0.125f,
          0.125f, 0.125f, size / 256.0f, 255, 255, 255, alpha);
    }
    #else
    Draw_ColoredStretchPic(x, y, icon, size, size, 255, 255, 255, alpha);
    #endif
}

void
HUD_DrawCommandIcon(int x, int y, char * command, int size, int alpha)
{
    HUD_DrawKeyIcon(x, y, HUD_GetBoundKey(command), size, alpha);
}

int
GetButtonIcon(char * command)
{
    image_t icon = HUD_KeyIcon(HUD_GetBoundKey(command));

    return icon;
}

char *
GetUseButtonL(void)
{
    int key = HUD_GetBoundKey("+use");

    return HUD_KeyIcon(key) >= 0 ? "    " : (char *) HUD_UseKeyLabel(key);
}

char *
GetGrenadeButtonL(void)
{
    int key = HUD_GetBoundKey("+grenade");

    return HUD_KeyIcon(key) >= 0 ? "    " : (char *) HUD_UseKeyLabel(key);
}

void
HUD_RegisterUsePrint(int index, const char * text, int red, int green, int blue)
{
    if (index < 0 || index >= HUD_USEPRINT_COUNT)
        return;

    Q_strncpyz(hud_useprint_strings[index], (char *) text,
      sizeof(hud_useprint_strings[index]));
    hud_useprint_colors[index][0] = red;
    hud_useprint_colors[index][1] = green;
    hud_useprint_colors[index][2] = blue;
}

static void
HUD_ExpandUsePrint(const char * source, const char * button, const char * touch)
{
    char * out       = hud_usestring;
    size_t remaining = sizeof(hud_usestring);

    hud_use_has_button = false;
    hud_use_button_x   = 0;

    while (*source && remaining > 1) {
        const char * replacement = NULL;

        if (source[0] == '%' && (source[1] == 'b' || source[1] == 'g')) {
            replacement = button;
            if (!hud_use_has_button) {
                char prefix[HUD_USEPRINT_LENGTH];
                size_t prefix_length = out - hud_usestring;

                memcpy(prefix, hud_usestring, prefix_length);
                prefix[prefix_length] = 0;
                hud_use_button_x      = getTextWidth(prefix, vid.scale);
                hud_use_has_button    = true;
            }
        } else if (source[0] == '%' && source[1] == 's') {
            replacement = touch;
        }

        if (replacement) {
            qboolean empty = !*replacement;
            while (*replacement && remaining > 1) {
                *out++ = *replacement++;
                remaining--;
            }
            source += 2;
            if (empty && out > hud_usestring && out[-1] == ' ' && *source == ' ')
                source++;
        } else {
            *out++ = *source++;
            remaining--;
        }
    }
    *out = 0;
} /* HUD_ExpandUsePrint */

void
HUD_UsePrint(int index, int cost, const char *touch)
{
    const char * button;

    if (index < 0 || index >= HUD_USEPRINT_COUNT) {
        Con_Printf("Useprint index %i out of range\n", index);
        return;
    }

    hud_use_key = HUD_GetBoundKey(strstr(hud_useprint_strings[index], "%g") ? "+grenade" : "+use");
    button      = IN_GetActiveDevice() == IN_DEVICE_TOUCH ? "" :
      HUD_KeyHasIcon(hud_use_key) ? "  " : HUD_UseKeyLabel(hud_use_key);

    hud_usecost[0] = 0;
    HUD_ExpandUsePrint(hud_useprint_strings[index], button, touch);
    if (cost > 0)
        snprintf(hud_usecost, sizeof(hud_usecost), "[Cost: %i]", cost);
    hud_use_type    = index;
    hud_use_until   = Sys_FloatTime() + 0.1;
    scr_usetime_off = 0.1f;
} /* HUD_UsePrint */

/************************
*    HUD_Useprint       *
************************/

qboolean
HUD_HasUsePrompt(void)
{
    return hud_usestring[0] && Sys_FloatTime() < hud_use_until && key_dest == key_game && cl.stats[STAT_HEALTH] > 0;
}

static void
HUD_DrawUsePrint(void)
{
    int y, x;

    if (!HUD_HasUsePrompt()) {
        scr_usetime_off = 0;
        return;
    }
    scr_usetime_off = (float) (hud_use_until - Sys_FloatTime());
    y = vid.height - 74 * vid.scale;
    x = (vid.width - getTextWidth(hud_usestring, vid.scale)) / 2;
    HUD_DrawTextBackdrop(x, y, hud_usestring, hud_useprint_colors[hud_use_type][0],
      hud_useprint_colors[hud_use_type][1], hud_useprint_colors[hud_use_type][2], 255, vid.scale);
    if (IN_GetActiveDevice() != IN_DEVICE_TOUCH && hud_use_has_button && HUD_KeyHasIcon(hud_use_key))
        HUD_DrawKeyIcon(x + hud_use_button_x - 3 * vid.scale, y - 4 * vid.scale,
          hud_use_key, 16 * vid.scale, 255);
    else if (IN_GetActiveDevice() != IN_DEVICE_TOUCH && hud_use_has_button)
        Draw_ColoredString(x + hud_use_button_x, y, (char *) HUD_UseKeyLabel(hud_use_key),
          255, 255, 0, 255, vid.scale);
    if (hud_usecost[0])
        HUD_DrawTextBackdrop((vid.width - getTextWidth(hud_usecost, vid.scale)) / 2,
          y + 10 * vid.scale, hud_usecost, 255, 255, 255, 255, vid.scale);
    UNUSED(hud_use_button_x);
}

static void
HUD_DrawWaypointBinding(int x, int y, const char * command, const char * action)
{
    int key = HUD_GetBoundKey(command);
    qboolean has_icon  = HUD_KeyHasIcon(key);
    const char * label = HUD_UseKeyLabel(key);
    char text[128];
    int bind_x;

    if (key < 0 && !strncmp(command, "impulse ", 8)) {
        snprintf(text, sizeof(text), "%s (console: %s)", action, command);
        Draw_ColoredString(x, y, text, 255, 255, 255, 255, vid.scale);
        return;
    }

    if (has_icon)
        snprintf(text, sizeof(text), "Press    to %s", action);
    else
        snprintf(text, sizeof(text), "Press %s to %s", label, action);
    Draw_ColoredString(x, y, text, 255, 255, 255, 255, vid.scale);
    bind_x = x + getTextWidth("Press ", vid.scale);
    if (has_icon)
        HUD_DrawKeyIcon(bind_x, y - 3 * vid.scale, key, 13 * vid.scale, 255);
    else
        Draw_ColoredString(bind_x, y, (char *) label, 255, 255, 0, 255, vid.scale);
}

static void
HUD_Waypoint(void)
{
    int x     = 5 * vid.scale + UI_Offset();
    int y     = 5 * vid.scale;
    int width = 300 * vid.scale;
    int available_width = (int) vid.width - x * 2;

    if (width > available_width)
        width = available_width;
    Draw_FillByColor(x - 3 * vid.scale, y - 2 * vid.scale, width, 116 * vid.scale,
      0, 0, 0, cl_textopacity.value * 255);
    Draw_ColoredString(x, y, "WAYPOINT MODE", 255, 255, 255, 255, vid.scale);
    Draw_ColoredString(x, y + 10 * vid.scale, "Create/Tweak Zombie AI Paths", 255, 255, 0, 255, vid.scale);
    HUD_DrawWaypointBinding(x, y + 24 * vid.scale, "+attack", "Create a Waypoint");
    HUD_DrawWaypointBinding(x, y + 36 * vid.scale, "+use", "Select a Waypoint");
    HUD_DrawWaypointBinding(x, y + 48 * vid.scale, "+aim", "Link a Waypoint");
    HUD_DrawWaypointBinding(x, y + 60 * vid.scale, "+knife", "Remove a Waypoint");
    HUD_DrawWaypointBinding(x, y + 72 * vid.scale, "+switch", "Move selected Waypoint Here");
    HUD_DrawWaypointBinding(x, y + 84 * vid.scale, "+reload", "Create a Special Waypoint");
    HUD_DrawWaypointBinding(x, y + 96 * vid.scale, "impulse 102", "Load Waypoints");
    HUD_DrawWaypointBinding(x, y + 108 * vid.scale, "impulse 101", "Save Waypoints");
}

static image_t
HUD_LoadConfigImage(const char * path)
{
    char identifier[64];

    snprintf(identifier, sizeof(identifier), "%s", path);
    return Image_LoadImageWithIdentifier(identifier, identifier, IMAGE_TGA | IMAGE_PNG | IMAGE_JPG, 0, true, false);
}

#define HUD_INVENTORY_LAYERS 128

typedef struct {
    int entry, slot, flags, state, carrier;
    image_t icon, installed_icon;
    char category[48], title[48];
} hud_inventory_layer_t;

static hud_inventory_layer_t inventory_layers[HUD_INVENTORY_LAYERS];
static int inventory_count, inventory_popup;
static double inventory_popup_until;

void HUD_ParseInventory(void)
{
    int command = MSG_ReadByte();
    int index = MSG_ReadByte();
    if (index < 0 || index >= HUD_INVENTORY_LAYERS || command < INVENTORY_MSG_LAYOUT || command > INVENTORY_MSG_POPUP)
        Host_Error("Invalid inventory message");
    if (command == INVENTORY_MSG_POPUP) {
        inventory_popup = index;
        inventory_popup_until = cl.time + 3;
        return;
    }

    hud_inventory_layer_t *layer = &inventory_layers[index];
    if (command == INVENTORY_MSG_LAYOUT) {
        layer->entry = MSG_ReadByte();
        layer->slot = MSG_ReadByte();
        layer->flags = MSG_ReadByte();
        if (layer->entry < 0 || layer->entry >= HUD_INVENTORY_LAYERS || layer->slot < 0 || layer->slot >= 12)
            Host_Error("Invalid inventory layout");
        Q_strncpyz(layer->category, MSG_ReadString(), sizeof(layer->category));
        Q_strncpyz(layer->title, MSG_ReadString(), sizeof(layer->title));
        char *path = MSG_ReadString();
        layer->icon = (*path && !vid_headless) ? HUD_LoadConfigImage(path) : -1;
        path = MSG_ReadString();
        layer->installed_icon = (*path && !vid_headless) ? HUD_LoadConfigImage(path) : -1;
        if (index >= inventory_count)
            inventory_count = index + 1;
    }
    layer->state = MSG_ReadByte();
    layer->carrier = MSG_ReadShort();
}

static void HUD_InventoryIcon(hud_inventory_layer_t *layer, int x, int y)
{
    int scale = vid.scale;
    int color = layer->state ? 255 : 84;
    image_t icon = layer->state == INVENTORY_STATE_INSTALLED && layer->installed_icon >= 0 ? layer->installed_icon : layer->icon;
    if (!(layer->flags & INVENTORY_FLAG_OVERLAY))
        Draw_FillByColor(x, y, 16 * scale, 16 * scale, 18, 20, 23, 220);
    if (icon >= 0)
        Draw_ColoredStretchPic(x, y, icon, 16 * scale, 16 * scale, color, color, color, 255);
    if (layer->carrier || (layer->state == INVENTORY_STATE_INSTALLED && layer->installed_icon < 0))
        Draw_FillByColor(x, y + 15 * scale, 16 * scale, scale,
          layer->carrier == cl.viewentity ? 255 : 80, 215, 95, 255);
}

static void HUD_ScoreboardPanel(int x, int y, int width, int height)
{
    Draw_FillByColor(x, y, width, height, 0, 0, 0, 204);
    Draw_FillByColor(x - vid.scale, y - vid.scale,
      width + 2 * vid.scale, vid.scale, 160, 160, 160, 255);
    Draw_FillByColor(x - vid.scale, y + height,
      width + 2 * vid.scale, vid.scale, 160, 160, 160, 255);
    Draw_FillByColor(x - vid.scale, y, vid.scale,
      height, 160, 160, 160, 255);
    Draw_FillByColor(x + width, y, vid.scale,
      height, 160, 160, 160, 255);
}

static int HUD_Inventory(qboolean scoreboard, int x, int y, int width)
{
    if (!inventory_count)
        return y;
    int left = x, top = y, page = 0, scale = vid.scale;
    const int padding = 5 * scale, gap = 4 * scale;
    const int category_height = 14 * scale, entry_height = 34 * scale;
    const int row_height = category_height + entry_height + 2 * gap;
    int header_y = y;
    struct {
        int first, end, page, x, y, width;
    } groups[HUD_INVENTORY_LAYERS];
    int group_count = 0;

    for (int i = 0; i < inventory_count;) {
        int start = i, slots = 0;
        hud_inventory_layer_t *entry = &inventory_layers[start];
        while (i < inventory_count && inventory_layers[i].entry == entry->entry) {
            hud_inventory_layer_t *layer = &inventory_layers[i++];
            if (layer->state != INVENTORY_STATE_HIDDEN && layer->slot >= slots)
                slots = layer->slot + 1;
        }
        if (!slots || (!scoreboard && (entry->entry != inventory_popup || cl.time >= inventory_popup_until)))
            continue;
        int size = max((slots * 19 - 3) * scale, getTextWidth(entry->title, scale));
        if (scoreboard)
            size = max(size, getTextWidth(entry->category, scale));
        size += 2 * padding;
        size = min(size, width);
        if (x != left && x + size > left + width) {
            x = left;
            y += row_height;
            if (y > top + row_height) {
                page++;
                y = top;
            }
        }
        groups[group_count].first = start;
        groups[group_count].end = i;
        groups[group_count].page = page;
        groups[group_count].x = x;
        groups[group_count].y = y;
        groups[group_count].width = size;
        group_count++;
        x += size + gap;
    }

    int visible_page = (int)(cl.time / 3) % (page + 1);
    int offset = 0;
    if (scoreboard) {
        int height = row_height;
        for (int n = 0; n < group_count; n++)
            if (groups[n].page == visible_page && groups[n].y != top)
                height = 2 * row_height;
        header_y = max(header_y, height + gap);
        offset = header_y - top - height;
    }
    for (int n = 0; n < group_count; n++) {
        if (groups[n].page != visible_page)
            continue;
        hud_inventory_layer_t *entry = &inventory_layers[groups[n].first];
        x = groups[n].x;
        y = groups[n].y + offset;
        int size = groups[n].width;
        qboolean same_category = n > 0 && groups[n - 1].page == groups[n].page && groups[n - 1].y == groups[n].y &&
          !strcmp(inventory_layers[groups[n - 1].first].category, entry->category);
        if (scoreboard) {
            if (!same_category) {
                int last = n;
                while (last + 1 < group_count && groups[last + 1].page == visible_page && groups[last + 1].y == groups[n].y &&
                  !strcmp(inventory_layers[groups[last + 1].first].category, entry->category))
                    last++;
                HUD_ScoreboardPanel(x, y, groups[last].x + groups[last].width - x, category_height);
                Draw_ColoredString(x + padding, y + 3 * scale, entry->category, 195, 204, 210, 255, scale);
            }
            y += category_height + gap;
        }
        HUD_ScoreboardPanel(x, y, size, entry_height);
        Draw_ColoredString(x + padding, y + 3 * scale, entry->title, 255, 255, 255, 255, scale);
        for (int overlay = 0; overlay <= 1; overlay++) {
            for (int i = groups[n].first; i < groups[n].end; i++) {
                hud_inventory_layer_t *layer = &inventory_layers[i];
                if (layer->state != INVENTORY_STATE_HIDDEN && (layer->flags & INVENTORY_FLAG_OVERLAY) == overlay)
                    HUD_InventoryIcon(layer, x + padding + layer->slot * 19 * scale, y + 14 * scale);
            }
        }
    }

    if (!scoreboard) {
        x = left;
        for (int i = 0; i < inventory_count; i++) {
            hud_inventory_layer_t *layer = &inventory_layers[i];
            if (layer->state == INVENTORY_STATE_AVAILABLE && layer->carrier == cl.viewentity && (layer->flags & INVENTORY_FLAG_PINNED)) {
                HUD_InventoryIcon(layer, x, top + entry_height + gap);
                x += 17 * scale;
            }
        }
    }
    return header_y;
}

/*
 * ===============
 * HUD_Init
 * ===============
 */
void
HUD_Init(void)
{
    int i;

    has_chaptertitle = false;

    for (i = 0 ; i < 5 ; i++) {
        sb_round[i] = HUD_LoadConfigImage(va("gfx/hud/r%i", i + 1));
    }

    for (i = 0 ; i < 10 ; i++) {
        sb_round_num[i] = HUD_LoadConfigImage(va("gfx/hud/r_num%i", i));
    }

    sb_moneyback = HUD_LoadConfigImage("gfx/hud/moneyback");
    sb_moneyback_condensed = HUD_LoadConfigImage("gfx/hud/moneyback_condensed");
    instapic = HUD_LoadConfigImage("gfx/hud/in_kill");
    x2pic    = HUD_LoadConfigImage("gfx/hud/2x");
    firesalepic = HUD_LoadConfigImage("gfx/hud/default/powerups/fire_sale");
    bonfiresalepic = HUD_LoadConfigImage("gfx/hud/default/powerups/bonfire_sale");
    deathmachinepic = HUD_LoadConfigImage("gfx/hud/default/powerups/death_machine");

    revivepic        = HUD_LoadConfigImage("gfx/hud/revive");
    revive_marker    = HUD_LoadConfigImage("gfx/hud/revive_icon");
    jugpic           = HUD_LoadConfigImage("gfx/hud/jug");
    floppic          = HUD_LoadConfigImage("gfx/hud/flopper");
    staminpic        = HUD_LoadConfigImage("gfx/hud/stamin");
    doublepic        = HUD_LoadConfigImage("gfx/hud/double");
    doublepic2       = HUD_LoadConfigImage("gfx/hud/double2");
    speedpic         = HUD_LoadConfigImage("gfx/hud/speed");
    deadpic          = HUD_LoadConfigImage("gfx/hud/dead");
    mulepic          = HUD_LoadConfigImage("gfx/hud/mule");
    cherrypic        = HUD_LoadConfigImage("gfx/hud/default/perks/cherry");
    fragpic          = HUD_LoadConfigImage("gfx/hud/frag");
    underbarrelpic   = HUD_LoadConfigImage("gfx/hud/default/equipment/underbarrel");
    stickypic        = HUD_LoadConfigImage("gfx/hud/default/equipment/sticky");
    bettypic         = HUD_LoadConfigImage("gfx/hud/betty");
    monkeypic        = HUD_LoadConfigImage("gfx/hud/default/equipment/monkey");
    equipment_dpadpic = HUD_LoadConfigImage("gfx/hud/default/equipment/dpad");
    hud_sniper_scope = Image_LoadImage("gfx/hud/scope_nb", IMAGE_TGA, 0, true, false);
    hud_hitmarker    = Image_LoadImage("gfx/hud/hit_marker", IMAGE_TGA, 0, true, false);

    #ifdef PLATFORM_USES_GENERIC_GLYPHS
    Cvar_RegisterVariable(&cl_controllerglyphs);
    HUD_KeyIcon(K_BOTTOMFACE);
    #else
    const int icon_formats = IMAGE_TGA | IMAGE_PNG;
    b_rightface  = Image_LoadImage("gfx/butticons/rightface", icon_formats, 0, true, false);
    b_leftface   = Image_LoadImage("gfx/butticons/leftface", icon_formats, 0, true, false);
    b_bottomface = Image_LoadImage("gfx/butticons/bottomface", icon_formats, 0, true, false);
    b_topface    = Image_LoadImage("gfx/butticons/topface", icon_formats, 0, true, false);
    b_left       = Image_LoadImage("gfx/butticons/left", icon_formats, 0, true, false);
    b_right      = Image_LoadImage("gfx/butticons/right", icon_formats, 0, true, false);
    b_up         = Image_LoadImage("gfx/butticons/up", icon_formats, 0, true, false);
    b_down       = Image_LoadImage("gfx/butticons/down", icon_formats, 0, true, false);
    b_lt         = Image_LoadImage("gfx/butticons/lt", icon_formats, 0, true, false);
    b_rt         = Image_LoadImage("gfx/butticons/rt", icon_formats, 0, true, false);
    b_zlt        = Image_LoadImage("gfx/butticons/zlt", icon_formats, 0, true, false);
    b_zrt        = Image_LoadImage("gfx/butticons/zrt", icon_formats, 0, true, false);
    b_start      = Image_LoadImage("gfx/butticons/start", icon_formats, 0, true, false);
    b_select     = Image_LoadImage("gfx/butticons/select", icon_formats, 0, true, false);
    b_home       = Image_LoadImage("gfx/butticons/home", icon_formats, 0, true, false);
    #endif /* ifdef PLATFORM_USES_GENERIC_GLYPHS */

    fx_blood_lu = Image_LoadImage("gfx/hud/blood", IMAGE_TGA, 0, true, false);

    Cmd_AddCommand("+showscores", HUD_Scoreboard_Down);
    Cmd_AddCommand("-showscores", HUD_Scoreboard_Up);
    Cmd_AddCommand("togglescores", HUD_Scoreboard_Toggle);
} /* HUD_Init */

/*
 * ===============
 * HUD_NewMap
 * ===============
 */
void
HUD_Configure(int index, const char * value)
{
    image_t * picture = NULL;
    image_t loaded;

    if (strlen(value) >= 64) return;

    if (index == 0) {
        if (!strcmp(value, "cw")) {
            perk_orientation = HUD_PERK_ORI_CW;
        } else if (!strcmp(value, "waw")) {
            perk_orientation = HUD_PERK_ORI_WAW;
        } else if (!strcmp(value, "bo3")) {
            perk_orientation = HUD_PERK_ORI_BO3;
        } else {
            perk_orientation = HUD_PERK_ORI_DEFAULT;
        }
        return;
    }
    if (index == 32) {
        if (!strcmp(value, "right")) {
            score_orientation = HUD_SCORE_ORI_RIGHT;
        } else {
            score_orientation = HUD_SCORE_ORI_LEFT;
        }
        return;
    }
    if (index == 33) {
        hud_round_orientation = !strcmp(value, "top_right") ?
          HUD_ROUND_ORI_TOP_RIGHT : HUD_ROUND_ORI_BOTTOM_LEFT;
        return;
    }
    if (index == 34) {
        hud_round_skip_intro = atoi(value) != 0;
        return;
    }
    if (index == 1) {
        hud_tally_until = atoi(value);
        return;
    }
    switch (index) {
        case 2: picture = &revivepic;
            break;
        case 3: picture = &jugpic;
            break;
        case 4: picture = &speedpic;
            break;
        case 5: picture = &doublepic;
            break;
        case 6: picture = &doublepic2;
            break;
        case 7: picture = &staminpic;
            break;
        case 8: picture = &floppic;
            break;
        case 9: picture = &deadpic;
            break;
        case 10: picture = &mulepic;
            break;
        case 11: picture = &instapic;
            break;
        case 12: picture = &x2pic;
            break;
        case 13: picture = &sb_round[0];
            break;
        case 14: picture = &sb_round[1];
            break;
        case 15: picture = &sb_round[2];
            break;
        case 16: picture = &sb_round[3];
            break;
        case 17: picture = &sb_round[4];
            break;
        case 18: picture = &sb_round_num[0];
            break;
        case 19: picture = &sb_round_num[1];
            break;
        case 20: picture = &sb_round_num[2];
            break;
        case 21: picture = &sb_round_num[3];
            break;
        case 22: picture = &sb_round_num[4];
            break;
        case 23: picture = &sb_round_num[5];
            break;
        case 24: picture = &sb_round_num[6];
            break;
        case 25: picture = &sb_round_num[7];
            break;
        case 26: picture = &sb_round_num[8];
            break;
        case 27: picture = &sb_round_num[9];
            break;
        case 28: picture = &fragpic;
            break;
        case 29: picture = &bettypic;
            break;
        case 30: picture = &sb_moneyback;
            break;
        case 31: picture = &sb_moneyback_condensed;
            break;
        case 35: picture = &equipment_dpadpic;
            break;
        case 36: picture = &firesalepic;
            break;
        case 37: picture = &bonfiresalepic;
            break;
        case 38: picture = &monkeypic;
            break;
        case 39: picture = &stickypic;
            break;
        case 42: picture = &underbarrelpic;
            break;
        case 41: picture = &deathmachinepic;
            break;
        case 40: picture = &cherrypic;
            break;
        default: return;
    }
    if (!*value) {
        *picture = -1;
        return;
    }

    loaded = Image_LoadImageWithIdentifier((char *) value, (char *) value,
        IMAGE_TGA | IMAGE_PNG | IMAGE_JPG, 0, true, false);
    if (loaded < 0) {
        Con_Printf("Couldn't load configured HUD image %s\n", value);
        return;
    }
    *picture = loaded;
} /* HUD_Configure */

void
HUD_NewMap(void)
{
    inventory_count = 0;
    inventory_popup_until = 0;
    scoreboard_held = scoreboard_toggled = false;
    alphabling = 0;

    memset(point_change, 0, sizeof(point_change));
    memset(hud_last_points, 0, sizeof(hud_last_points));
    memset(hud_last_points_valid, 0, sizeof(hud_last_points_valid));
    next_point_change   = 0;
    hud_map_start_time  = hud_round_start_time = Sys_FloatTime();
    hud_stopwatch_round = cl.stats[STAT_ROUNDS];

    old_points                = 500;
    current_points            = 500;
    point_change_interval     = 0;
    point_change_interval_neg = 0;

    round_center_x = (vid.width - 11) / 2.0f;
    round_center_y = (vid.height - 48) / 2.0f;

    bettyprompt_time          = 0;
    nameprint_time            = 0;
    hud_hitmarker_time        = 0;
    hud_hitmarker_ignore_time = 0;
    hud_hitmarker_type        = HITMARK_NORMAL;

    hud_maxammo_starttime = 0;
    hud_maxammo_endtime   = 0;

    memset(perk_order, 0, sizeof(perk_order));
    cl.perks              = 0;
    perk_orientation      = 0;
    score_orientation     = 0;
    hud_round_orientation = HUD_ROUND_ORI_BOTTOM_LEFT;
    hud_round_skip_intro  = false;
    hud_tally_until       = 11;
    current_perk_order    = 0;
    crosshair_spread_time = 0;
    crosshair_offset_step = 0;
    cur_spread            = 0;

    round_color_target[0] = 107;
    round_color_target[1] = 1;
    round_color_target[2] = 0;
} /* HUD_NewMap */

/*
 * =============
 * HUD_itoa
 * =============
 */
int
HUD_itoa(int num, char * buf)
{
    char * str;
    int pow10;
    int dig;

    str = buf;

    if (num < 0) {
        *str++ = '-';
        num    = -num;
    }

    for (pow10 = 10 ; num >= pow10 ; pow10 *= 10);

    do{
        pow10 /= 10;
        dig    = num / pow10;
        *str++ = '0' + dig;
        num   -= dig * pow10;
    } while (pow10 != 1);

    *str = 0;

    return str - buf;
}

// =============================================================================

int pointsort[MAX_SCOREBOARD];

char scoreboardtext[MAX_SCOREBOARD][20];
int scoreboardtop[MAX_SCOREBOARD];
int scoreboardbottom[MAX_SCOREBOARD];
int scoreboardcount[MAX_SCOREBOARD];
int scoreboardlines;

/*
 * ===============
 * HUD_Sorpoints
 * ===============
 */
void
HUD_Sortpoints(void)
{
    int i, j, k;

    // sort by points
    scoreboardlines = 0;
    for (i = 0 ; i < cl.score_slots ; i++) {
        if (cl.scores[i].name[0]) {
            pointsort[scoreboardlines] = i;
            scoreboardlines++;
        }
    }

    for (i = 0 ; i < scoreboardlines ; i++)
        for (j = 0 ; j < scoreboardlines - 1 - i ; j++)
            if (cl.scores[pointsort[j]].points < cl.scores[pointsort[j + 1]].points) {
                k = pointsort[j];
                pointsort[j]     = pointsort[j + 1];
                pointsort[j + 1] = k;
            }
}

static void
HUD_Scoreboard_Down(void)
{
    if (key_dest == key_game)
        scoreboard_held = true;
}

static void
HUD_Scoreboard_Up(void)
{
    scoreboard_held = false;
}

static void
HUD_Scoreboard_Toggle(void)
{
    if (key_dest == key_game)
        scoreboard_toggled = !scoreboard_toggled;
}

/*******************
*    HUD Scores    *
*******************/
static const char *
HUD_GetPrettyMapName(void)
{
    static char bsp_name[MAX_QPATH];
    int i;

    if (map_loadname_pretty && map_loadname_pretty[0])
        return map_loadname_pretty;

    if (cl.worldmodel) {
        COM_FileBase(cl.worldmodel->name, bsp_name);
        for (i = 0; i < num_user_maps; i++) {
            if (custom_maps[i].occupied && custom_maps[i].map_name &&
              !strcmp(custom_maps[i].map_name, bsp_name) &&
              custom_maps[i].map_name_pretty && custom_maps[i].map_name_pretty[0])
                return custom_maps[i].map_name_pretty;
        }
    }
    if (cl.levelname[0])
        return cl.levelname;

    return bsp_name;
}

static void
HUD_FitScoreboardLabel(char *label, size_t size, const char *name, int width, float scale)
{
    size_t len;

    snprintf(label, size, "%s", name);
    for (len = strlen(label); len && getTextWidth(label, scale) > width; len--)
        label[len - 1] = 0;
}

void
HUD_EndScreen(void)
{
    scoreboard_t * score;
    char text[96];
    int i, player, column;
    int screen_width   = UI_Width();
    qboolean condensed = screen_width <= 320 * vid.scale + 0.5f;
    int panel_width    = (condensed ? 320 : 400) * vid.scale;
    int panel_x, label_x, label_width;
    int header_y      = 89 * vid.scale;
    int header_height = 10 * vid.scale;
    int header_gap    = 2 * vid.scale;
    int row_height    = 11 * vid.scale;
    float text_scale  = vid.scale;
    static const char * full_headers[]      = { "Score", "Kills", "Downs", "Revives", "Headshots" };
    static const char * condensed_headers[] = { "PTS", "K", "D", "R", "HS" };
    static const float condensed_offsets[]  = { -44.0f, 2.0f, 42.0f, 82.0f, 123.0f };
    static const float condensed_widths[]   = { 52.0f, 40.0f, 40.0f, 40.0f, 42.0f };
    static const float full_offsets[]       = { -87.0f, -31.0f, 25.0f, 81.0f, 137.0f };
    static const float full_widths[]        = { 56.0f, 56.0f, 56.0f, 56.0f, 56.0f };
    const char ** headers      = condensed ? condensed_headers : full_headers;
    const float * stat_offsets = condensed ? condensed_offsets : full_offsets;
    const float * stat_widths  = condensed ? condensed_widths : full_widths;
    const char * map_title     = HUD_GetPrettyMapName();

    if (panel_width > screen_width)
        panel_width = screen_width;
    panel_x = UI_Offset() + (screen_width - panel_width) / 2;
    label_x = panel_x + 3 * vid.scale;
    label_width = vid.width / 2 + (stat_offsets[0] - stat_widths[0] / 2) * vid.scale - label_x - 4 * vid.scale;

    if (cl.stats[STAT_GAMEOVER] == GAMEOVER_DEATH ||
        (!cl.stats[STAT_GAMEOVER] && !scoreboard_held && !scoreboard_toggled)) {
        int alpha = 255;
        if (cl.stats[STAT_GAMEOVER] == GAMEOVER_DEATH)
            alpha = (int)(255 * CLAMP(0.0, cl.time - cl.gameover_death_time, 1.0));
        HUD_DrawTextBackdrop((vid.width - getTextWidth("GAME OVER", 2 * vid.scale)) / 2,
          50 * vid.scale, "GAME OVER", 255, 255, 255, alpha, 2 * vid.scale);
        snprintf(text, sizeof(text), "You Survived %i Round%s", cl.stats[STAT_ROUNDS],
          cl.stats[STAT_ROUNDS] == 1 ? "" : "s");
        HUD_DrawTextBackdrop((vid.width - getTextWidth(text, 1.5f * vid.scale)) / 2,
          68 * vid.scale, text, 255, 255, 255, alpha, 1.5f * vid.scale);
    }

    if (cl.stats[STAT_GAMEOVER] == GAMEOVER_DEATH)
        return;

    HUD_Sortpoints();

    if (cl.stats[STAT_GAMEOVER] == GAMEOVER_CAMERAS || scoreboard_held || scoreboard_toggled)
        header_y = HUD_Inventory(true, panel_x, header_y, panel_width);

    // Scoreboard header
    HUD_ScoreboardPanel(panel_x, header_y, panel_width, header_height);
    HUD_FitScoreboardLabel(text, sizeof(text), map_title, label_width, text_scale);
    Draw_ColoredString(label_x, header_y + 2 * vid.scale, text, 255, 255, 255, 255, text_scale);
    for (column = 0; column < 5; column++) {
        int center = vid.width / 2 + stat_offsets[column] * vid.scale;
        Draw_ColoredString(center - getTextWidth((char *) headers[column], text_scale) / 2,
          header_y + 2 * vid.scale, (char *) headers[column], 255, 255, 255, 255, text_scale);
    }
    Draw_FillByColor(panel_x - vid.scale, header_y + header_height + header_gap - vid.scale,
      panel_width + 2 * vid.scale, vid.scale, 160, 160, 160, 255);

    for (i = 0; i < scoreboardlines && i < MAX_SQUAD_PLAYERS; i++) {
        int r, g, b;
        int row_y = header_y + header_height + header_gap + i * row_height;
        int values[5];
        player = pointsort[i];
        score  = &cl.scores[player];
        CL_PlayerColor(player, &r, &g, &b);

        // Fill
        Draw_FillByColor(panel_x, row_y, panel_width, row_height, 0, 0, 0, 204);
        for (column = 0; column < 5; column += 2) {
            int center = vid.width / 2 + stat_offsets[column] * vid.scale;
            Draw_FillByColor(center - stat_widths[column] * vid.scale / 2, row_y,
              stat_widths[column] * vid.scale, row_height, 160, 0, 0, 90);
        }
        Draw_FillByColor(panel_x - vid.scale, row_y + row_height,
          panel_width + 2 * vid.scale, vid.scale, 160, 160, 160, 255);
        Draw_FillByColor(panel_x - vid.scale, row_y, vid.scale,
          row_height, 160, 160, 160, 255);
        Draw_FillByColor(panel_x + panel_width, row_y, vid.scale,
          row_height, 160, 160, 160, 255);

        HUD_FitScoreboardLabel(text, sizeof(text), score->name, label_width, text_scale);
        Draw_ColoredString(label_x, row_y + 2 * vid.scale, text, r, g, b, 255, text_scale);
        values[0] = score->points;
        values[1] = score->kills;
        values[2] = score->downs;
        values[3] = score->revives;
        values[4] = score->headshots;
        for (column = 0; column < 5; column++) {
            int center = vid.width / 2 + stat_offsets[column] * vid.scale;
            snprintf(text, sizeof(text), "%i", values[column]);
            Draw_ColoredString(center - getTextWidth(text, text_scale) / 2,
              row_y + 2 * vid.scale, text, r, g, b, 255, text_scale);
        }

        // Ping
        {
            int bars   = score->ping < 100 ? 4 : score->ping < 200 ? 3 : score->ping < 300 ? 2 : 1;
            int ping_r = score->ping < 300 ? (score->ping < 200 ? 0 : 255) : 255;
            int ping_g = score->ping < 300 ? (score->ping < 200 ? 255 : 128) : 0;
            int ping_x = vid.width / 2 + (condensed ? 145 : 164.81f) * vid.scale;
            int bar;
            for (bar = 0; bar < bars; bar++)
                Draw_FillByColor(ping_x + bar * 2 * vid.scale,
                  row_y + row_height - (2 + bar * 2) * vid.scale, vid.scale,
                  (2 + bar * 2) * vid.scale, ping_r, ping_g, 0, 255);
            if (!condensed) {
                snprintf(text, sizeof(text), "%ims", score->ping);
                Draw_ColoredString(vid.width / 2 + 185.56f * vid.scale - getTextWidth(text, text_scale) / 2,
                  row_y + 2 * vid.scale, text, r, g, b, 255, text_scale);
            }
        }
    }

    snprintf(text, sizeof(text), "Nazi Zombies: Portable %s", game_build_date);
    Draw_ColoredString(2 * vid.scale, vid.height - 9 * vid.scale,
      text, 255, 255, 255, 255, vid.scale);
} /* HUD_EndScreen */

// =============================================================================

// =============================================================================//
// ===============================DRAW FUNCTIONS================================//
// =============================================================================//

/*******************
*    HUD_Points    *
*******************/


void
HUD_Parse_Point_Change(int points, int negative, int player, int unused_y)
{
    point_change_t * change = &point_change[next_point_change];
    float random_x = (float) rand() / (float) RAND_MAX;
    float random_y = (float) rand() / (float) RAND_MAX;

    UNUSED(unused_y);
    memset(change, 0, sizeof(*change));
    change->difference = negative ? -points : points;
    change->player     = player;
    change->travel_x   = (10.0f + random_x * 19.5f) * vid.scale;

    if (score_orientation == HUD_SCORE_ORI_RIGHT)
        change->travel_x *= -1;

    change->travel_y   = (-7.0f + random_y * 14.5f) * vid.scale;
    change->start_time = Sys_FloatTime();
    change->occupied   = true;
    next_point_change  = (next_point_change + 1) % MAX_POINT_ELEMENTS;
}

void
HUD_Points(void)
{
    int i, k, l;
    int x, y, f, xplus, r, g, b;
    scoreboard_t * s;

    // scores
    HUD_Sortpoints();

    // draw the text
    l = scoreboardlines;


    x = 6 * vid.scale + UI_Offset();

    if (score_orientation == HUD_SCORE_ORI_RIGHT) {
        x = vid.width - (6 * vid.scale) - (64 * vid.scale) - UI_Offset();
    }

    for (i = 0 ; i < l ; i++) {
        qboolean local;
        int background_x, score_width;

        k = pointsort[i];
        s = &cl.scores[k];
        if (!s->name[0])
            continue;
        y = vid.height - (72 * vid.scale) - (k * 18 * vid.scale);

        if (score_orientation == HUD_SCORE_ORI_LEFT && perk_orientation == HUD_PERK_ORI_WAW)
            y -= 20 * vid.scale;

        if (score_orientation == HUD_SCORE_ORI_LEFT && hud_round_orientation == HUD_ROUND_ORI_TOP_RIGHT)
            y = vid.height - (18 * vid.scale) - (k * 18 * vid.scale);

        // draw background

        f = s->points;

        local = k == cl.viewentity - 1;
        background_x = x - (local ? 0 : 7 * vid.scale);
        score_width = (local ? 64 : 48) * vid.scale;

        Draw_StretchPic(background_x, y, local ? sb_moneyback : sb_moneyback_condensed, 64 * vid.scale, 16 * vid.scale);
        xplus = getTextWidth(va("%i", f), vid.scale);
        CL_PlayerColor(k, &r, &g, &b);
        HUD_DrawTextBackdrop((score_width - xplus) / 2 + x, y + (4 * vid.scale), va("%i", f), r, g, b, 255, vid.scale);

        if (hud_last_points_valid[k] && hud_last_points[k] != f)
            HUD_Parse_Point_Change(abs(f - hud_last_points[k]), f < hud_last_points[k], k, 0);
        hud_last_points[k]       = f;
        hud_last_points_valid[k] = true;
    }
} /* HUD_Points */

/*
 * ==================
 * HUD_Point_Change
 *
 * ==================
 */
void
HUD_Point_Change(void)
{
    int i;
    double now = Sys_FloatTime();

    for (i = 0; i < MAX_POINT_ELEMENTS; i++) {
        point_change_t * change = &point_change[i];
        float elapsed, progress, alpha;
        int base_x, base_y, x, y;

        if (!change->occupied)
            continue;
        elapsed = (float) (now - change->start_time);
        if (elapsed >= 0.5f) {
            change->occupied = false;
            continue;
        }
        progress = elapsed / 0.5f;
        alpha    = elapsed < 0.25f ? 1.0f : 1.0f - ((elapsed - 0.25f) / 0.25f);
        base_x   = 70 * vid.scale + UI_Offset();

        if (score_orientation == HUD_SCORE_ORI_RIGHT) {
            base_x = vid.width - (70 * vid.scale) - UI_Offset() - (10 * vid.scale);
        }

        base_y = vid.height - (69 * vid.scale) - change->player * (18 * vid.scale);

        if (score_orientation == HUD_SCORE_ORI_LEFT && hud_round_orientation == HUD_ROUND_ORI_TOP_RIGHT)
            base_y = vid.height - (18 * vid.scale) - change->player * (18 * vid.scale);

        x = base_x + (int) (change->travel_x * progress);
        y = base_y + (int) (change->travel_y * progress);
        if (change->difference < 0)
            Draw_ColoredString(x, y, va("%i", change->difference), 255, 0, 0, alpha * 255, vid.scale);
        else
            Draw_ColoredString(x, y, va("+%i", change->difference), 255, 255, 0, alpha * 255, vid.scale);
    }
} /* HUD_Point_Change */

/*
 * ==================
 * HUD_Blood
 *
 * ==================
 */
void
HUD_Blood(void)
{
    float alpha;

    // blubswillrule:
    // this function scales linearly from health = 0 to health = 100
    // alpha = (100.0 - (float)cl.stats[STAT_HEALTH])/100*255;
    // but we want the picture to be fully visible at health = 20, so use this function instead
    alpha = (100.0f - ((1.25f * cl.stats[STAT_HEALTH]) - 25)) / 100 * 255;

    if (alpha <= 0.0f)
        return;

    #ifdef PSP_VFPU
    float modifier = (vfpu_sinf(cl.time * 10) * 20) - 20;// always negative
    #else
    float modifier = (sin(cl.time * 10) * 20) - 20;// always negative
    #endif // PSP_VFPU

    if (modifier < -35.0f)
        modifier = -35.0f;

    alpha += modifier;

    if (alpha < 0.0f)
        return;

    float color = 255.0f + modifier;

    Draw_ColoredStretchPic(0, 0, fx_blood_lu, vid.width, vid.height, color, color, color, alpha);
}

/*
 * ===============
 * HUD_GetWorldText
 * ===============
 */

void
HUD_GameModeText(int alpha)
{
    char * mode_title;
    char * subtitle;

    switch (current_gamemode) {
        case GAMEMODE_HARDCORE:
            mode_title = "HARDCORE";
            subtitle   = "";
            break;
        case GAMEMODE_GUNGAME:
            mode_title = "GUN GAME";
            subtitle   = "Cycle all Weapons to WIN!";
            break;
        case GAMEMODE_STICKSNSTONES:
            mode_title = "STICKS & STONES";
            subtitle   = "Ballistic Knife FTW!";
            break;
        case GAMEMODE_WILDWEST:
            mode_title = "WILD WEST";
            subtitle   = "It's a stand-off!";
            break;
        default:
            mode_title = "";
            subtitle   = "";
            break;
    }

    has_chaptertitle = true;
    Draw_ColoredString(6 * vid.scale, vid.height / 2.0f + (10 * vid.scale), mode_title, 255, 255, 255, alpha,
      vid.scale);
    Draw_ColoredString(6 * vid.scale, vid.height / 2.0f + (20 * vid.scale), subtitle, 255, 255, 255, alpha, vid.scale);
}

// modified from scatter's worldspawn parser
// FIXME - unoptimized, could probably save a bit of
// memory here in the future.
void
HUD_WorldText(int alpha)
{
    if (current_gamemode != 0) {
        HUD_GameModeText(alpha);
        return;
    }

    // for parser
    char key[128], value[4096];
    char * data;

    // first, parse worldspawn
    data = COM_Parse(cl.worldmodel->entities);

    if (!data)
        return;  // err

    if (com_token[0] != '{')
        return;  // err

    while (1) {
        data = COM_Parse(data);

        if (!data)
            return;  // err

        if (com_token[0] == '}')
            break;  // end of worldspawn

        if (com_token[0] == '_')
            strcpy(key, com_token + 1);
        else
            strcpy(key, com_token);

        while (key[strlen(key) - 1] == ' ') // remove trailing spaces
            key[strlen(key) - 1] = 0;

        data = COM_Parse(data);
        if (!data)
            return;  // err

        strcpy(value, com_token);

        if (!strcmp("chaptertitle", key)) { // search for chaptertitle key
            has_chaptertitle = true;
            Draw_ColoredString(6 * vid.scale, vid.height / 2.0f + (10 * vid.scale), value, 255, 255, 255, alpha,
              vid.scale);
        }
        if (!strcmp("location", key)) { // search for location key
            Draw_ColoredString(6 * vid.scale, vid.height / 2.0f + (20 * vid.scale), value, 255, 255, 255, alpha,
              vid.scale);
        }
        if (!strcmp("date", key)) { // search for date key
            Draw_ColoredString(6 * vid.scale, vid.height / 2.0f + (30 * vid.scale), value, 255, 255, 255, alpha,
              vid.scale);
        }
        if (!strcmp("person", key)) { // search for person key
            Draw_ColoredString(6 * vid.scale, vid.height / 2.0f + (40 * vid.scale), value, 255, 255, 255, alpha,
              vid.scale);
        }
    }
} /* HUD_WorldText */

/*
 * ===============
 * HUD_MaxAmmo
 * ===============
 */
static char hud_toast_text[1024];

void
HUD_PowerupToast(const char * text)
{
    snprintf(hud_toast_text, sizeof(hud_toast_text), "%s", text);
    hud_maxammo_starttime = cl.time;
    hud_maxammo_endtime   = cl.time + 2;
}

void
HUD_MaxAmmo(void)
{
    const char * maxammo_string = hud_toast_text;

    int start_y = 55 * vid.scale;
    int end_y   = 45 * vid.scale;
    int diff_y  = end_y - start_y;

    float text_alpha = 1.0f;

    int pos_y;

    double start_time, end_time;

    // For the first 0.5s, stay still while we fade in
    if (hud_maxammo_endtime > cl.time + 1.5) {
        start_time = hud_maxammo_starttime;
        end_time   = hud_maxammo_starttime + 0.5;

        text_alpha = (cl.time - start_time) / (end_time - start_time);
        pos_y      = start_y;
    }
    // For the remaining 1.5s, fade out while we fly upwards.
    else {
        start_time = hud_maxammo_starttime + 0.5;
        end_time   = hud_maxammo_endtime;

        float percent_time = (cl.time - start_time) / (end_time - start_time);

        pos_y      = start_y + diff_y * percent_time;
        text_alpha = 1 - percent_time;
    }

    HUD_DrawTextBackdrop((vid.width - getTextWidth((char *) maxammo_string, vid.scale)) / 2,
      pos_y, maxammo_string, 255, 255, 255, (int) (255 * text_alpha), vid.scale);
} /* HUD_MaxAmmo */

/*******************
*    HUD_Rounds    *
*******************/

static int
HUD_RoundCounterWidth(int round)
{
    if (round < hud_tally_until) {
        int marks = round / 5 + round % 5;
        int width = round / 5 * 60 + round % 5 * 11;
        if (marks > 1) width += (marks - 1) * 3;
        return width * vid.scale;
    }
    {
        char digits[12];
        int count;
        snprintf(digits, sizeof(digits), "%i", round);
        count = strlen(digits);
        return (32 + (count - 1) * 24) * vid.scale;
    }
}

static int
HUD_RoundCounterX(int round)
{
    if (hud_round_orientation == HUD_ROUND_ORI_TOP_RIGHT)
        return vid.width - UI_Offset() - 5 * vid.scale
               - HUD_RoundCounterWidth(round);

    return 5 * vid.scale + UI_Offset();
}

static int
HUD_RoundCounterY(void)
{
    if (hud_round_orientation == HUD_ROUND_ORI_TOP_RIGHT)
        return 4 * vid.scale;

    return vid.height - 48 * vid.scale - 4;
}

static void
HUD_DrawRoundCounter(int round, const vec3_t color, int alpha)
{
    int i, x = HUD_RoundCounterX(round);
    int y = HUD_RoundCounterY();

    if (round <= 0) return;

    if (round < hud_tally_until) {
        int groups    = round / 5;
        int remainder = round % 5;
        for (i = 0; i < groups; i++) {
            int group_x = x;
            int mark;
            for (mark = 0; mark < 4; mark++) {
                Draw_ColoredStretchPic(x, y, sb_round[mark], 11 * vid.scale, 48 * vid.scale,
                  color[0], color[1], color[2], alpha);
                x += 11 * vid.scale + 3;
            }
            Draw_ColoredStretchPic(group_x, y, sb_round[4], 60 * vid.scale, 48 * vid.scale,
              color[0], color[1], color[2], alpha);
            x = group_x + 60 * vid.scale + 3;
        }
        for (i = 0; i < remainder; i++) {
            Draw_ColoredStretchPic(x, y, sb_round[i], 11 * vid.scale, 48 * vid.scale,
              color[0], color[1], color[2], alpha);
            x += 11 * vid.scale + 3;
        }
        return;
    }
    {
        char digits[12];
        snprintf(digits, sizeof(digits), "%i", round);
        for (i = 0; digits[i]; i++) {
            int digit = digits[i] - '0';
            Draw_ColoredStretchPic(x, y, sb_round_num[digit], 32 * vid.scale, 48 * vid.scale,
              color[0], color[1], color[2], alpha);
            x += 24 * vid.scale;
        }
    }
} /* HUD_DrawRoundCounter */

static void
HUD_DrawRoundIntro(void)
{
    static int last_state;
    static float rcolor;
    static float ralpha;
    static float localpha;
    float frame_time = (float) host_frametime;
    int state        = cl.stats[STAT_ROUNDCHANGE];
    int title_alpha;
    vec3_t title_color;

    if (state != last_state) {
        last_state = state;
        if (state == 1) {
            rcolor   = 1;
            ralpha   = 1;
            localpha = 0;
        }
    }
    if (state != 1 && state != 2)
        return;

    title_alpha    = (int) (ralpha * 255);
    title_color[0] = CLAMP(0, round_color_target[0] * 1.5f, 255);
    title_color[1] = CLAMP(0, round_color_target[1] * 1.5f, 255);
    title_color[2] = CLAMP(0, round_color_target[2] * 1.5f, 255);
    Draw_ColoredStringCentered(85 * vid.scale, "Round", (int) (title_color[0] + (255 - title_color[0]) * rcolor),
      (int) (title_color[1] + (255 - title_color[1]) * rcolor),
      (int) (title_color[2] + (255 - title_color[2]) * rcolor), title_alpha, 2.0f * vid.scale);

    rcolor -= frame_time / 2.5f;
    if (rcolor < 0) {
        rcolor  = 0;
        ralpha -= frame_time / 2.5f;
        if (ralpha > 0) {
            localpha += frame_time * 0.4f;
            if (localpha > 1) localpha = 1;
        } else {
            ralpha    = 0;
            localpha -= frame_time * 0.4f;
            if (localpha < 0) localpha = 0;
        }
    }

    HUD_WorldText((int) (localpha * 255));
    if (!has_chaptertitle)
        Draw_ColoredString(6 * vid.scale + UI_Offset(), vid.height / 2 + 10 * vid.scale,
          "'Nazi Zombies'", 255, 255, 255, (int) (localpha * 255), vid.scale);
} /* HUD_DrawRoundIntro */

void
HUD_Rounds(void)
{
    static int last_state = -1;
    static float center_alpha;
    static float blinking;
    static double endroundchange;
    static vec3_t shifted_color;
    int state = cl.stats[STAT_ROUNDCHANGE];
    int displayed_round = cl.stats[STAT_ROUNDS];
    vec3_t color;
    int alpha = 255;
    int i;
    float frame_time       = (float) host_frametime;
    qboolean state_changed = state != last_state;

    if (state_changed) {
        last_state = state;
        if (state == 1) {
            center_alpha   = 0;
            round_center_x = vid.width / 2 - 6 * vid.scale;
            round_center_y = 102 * vid.scale;
        } else if (state == 3) {
            VectorCopy(round_color_target, shifted_color);
        } else if (state == 4) {
            endroundchange = 0;
            blinking       = 0;
        } else if (state == 7) {
            VectorSet(shifted_color, 255, 255, 255);
        }
    }

    if (!hud_round_skip_intro)
        HUD_DrawRoundIntro();
    VectorCopy(round_color_target, color);

    if (hud_round_skip_intro && displayed_round <= 0)
        displayed_round = 1;

    switch (state) {
        case 1: // this is the rounds icon at the middle of the screen
            if (hud_round_skip_intro) {
                HUD_DrawRoundCounter(displayed_round, color, 255);
                return;
            }
            center_alpha += frame_time * 500;
            if (center_alpha > 255) center_alpha = 255;
            Draw_ColoredStretchPic(round_center_x, round_center_y, hud_tally_until > 1 ? sb_round[0] : sb_round_num[1],
              (hud_tally_until > 1 ? 11 : 32) * vid.scale, 48 * vid.scale, color[0], color[1], color[2],
              (int) center_alpha);
            return;

        case 2: // this is the rounds icon moving from middle
            if (hud_round_skip_intro) {
                HUD_DrawRoundCounter(displayed_round, color, 255);
                return;
            }
            if (hud_round_orientation == HUD_ROUND_ORI_TOP_RIGHT) {
                round_center_x += (((229.0f / 108.0f) * 2 - 0.2f)
                  * (UI_Width() / (480.0f * vid.scale)) / 8)
                  * (frame_time * 250) * vid.scale;
                round_center_y -= ((2 * (vid.height / (272.0f * vid.scale))) / 8)
                  * (frame_time * 250) * vid.scale;
                if (round_center_x > HUD_RoundCounterX(cl.stats[STAT_ROUNDS]))
                    round_center_x = HUD_RoundCounterX(cl.stats[STAT_ROUNDS]);
                if (round_center_y < HUD_RoundCounterY())
                    round_center_y = HUD_RoundCounterY();
            } else {
                round_center_x -= (((229.0f / 108.0f) * 2 - 0.2f)
                  * (UI_Width() / (480.0f * vid.scale)) / 8)
                  * (frame_time * 250) * vid.scale;
                round_center_y += ((2 * (vid.height / (272.0f * vid.scale))) / 8)
                  * (frame_time * 250) * vid.scale;
                if (round_center_x < 3 * vid.scale + UI_Offset())
                    round_center_x = 3 * vid.scale + UI_Offset();
                if (round_center_y > vid.height - 1 - 48 * vid.scale)
                    round_center_y = vid.height - 1 - 48 * vid.scale;
            }
            Draw_ColoredStretchPic(round_center_x, round_center_y, hud_tally_until > 1 ? sb_round[0] : sb_round_num[1],
              (hud_tally_until > 1 ? 11 : 32) * vid.scale, 48 * vid.scale, color[0], color[1], color[2], 255);
            return;

        case 3: // shift to white
            for (i = 0; i < 3; i++) {
                shifted_color[i] += (255 - shifted_color[i]) * frame_time * (100.0f / 60.0f);
                if (shifted_color[i] > 255) shifted_color[i] = 255;
            }
            VectorCopy(shifted_color, color);
            break;
        case 4: // blink white
            VectorSet(color, 255, 255, 255);
            if (endroundchange > cl.time) {
                alpha = ((int) (realtime * 475) & 510) - 255;
                if (alpha < 0) alpha = -alpha;
                blinking = alpha;
            } else {
                if (blinking > 0) blinking -= 1;
                if (blinking < 0) blinking = 0;
                alpha = (int) blinking;
            }
            if (!endroundchange) {
                endroundchange = cl.time + 7.5;
                blinking       = 0;
                alpha = 0;
            }
            break;
        case 5: // blink white
            VectorSet(color, 255, 255, 255);
            if (blinking > 0)
                blinking -= 10;
            if (blinking < 0) blinking = 0;
            alpha = (int) blinking;
            break;
        case 6: // blink white while fading back
            VectorSet(color, 255, 255, 255);
            if (endroundchange) {
                endroundchange = 0;
                blinking       = 0;
            }
            blinking += (int) (host_frametime * 475);
            if (blinking > 255) blinking = 255;
            alpha = (int) blinking;
            break;
        case 7: // blink white while fading back
            for (i = 0; i < 3; i++) {
                shifted_color[i] -= (shifted_color[i] - round_color_target[i])
                  * frame_time * 1.5f;
                if (shifted_color[i] < round_color_target[i])
                    shifted_color[i] = round_color_target[i];
            }
            VectorCopy(shifted_color, color);
            break;
        default:
            break;
    }
    HUD_DrawRoundCounter(displayed_round, color, alpha);
} /* HUD_Rounds */

/*
 * ===============
 * HUD_Perks
 * ===============
 */
#define     P_JUG    1
#define     P_DOUBLE 2
#define     P_SPEED  4
#define     P_REVIVE 8
#define     P_FLOP   16
#define     P_STAMIN 32
#define     P_DEAD   64
#define     P_MULE   128
#define     P_CHERRY 256

void
HUD_DrawPerksDefault(void)
{
    int x, y, scale;

    scale = 22 * vid.scale;

    // Double-Tap 2.0 specialty icon
    int double_tap_icon;
    if (doubletap_has_damage_buff)
        double_tap_icon = doublepic2;
    else
        double_tap_icon = doublepic;

    for (int column = (HUD_MAX_PERKS - 1) / 4; column >= 0; column--) {
        x = UI_Offset() + (6 + column * 12) * vid.scale;
        y = 2 * vid.scale;

        for (int i = column * 4; i < (column + 1) * 4 && i < HUD_MAX_PERKS; i++) {
            if (perk_order[i] == P_JUG) { Draw_StretchPic(x, y, jugpic, scale, scale); }
            if (perk_order[i] == P_DOUBLE) { Draw_StretchPic(x, y, double_tap_icon, scale, scale); }
            if (perk_order[i] == P_SPEED) { Draw_StretchPic(x, y, speedpic, scale, scale); }
            if (perk_order[i] == P_REVIVE) { Draw_StretchPic(x, y, revivepic, scale, scale); }
            if (perk_order[i] == P_FLOP) { Draw_StretchPic(x, y, floppic, scale, scale); }
            if (perk_order[i] == P_STAMIN) { Draw_StretchPic(x, y, staminpic, scale, scale); }
            if (perk_order[i] == P_DEAD) { Draw_StretchPic(x, y, deadpic, scale, scale); }
            if (perk_order[i] == P_MULE) { Draw_StretchPic(x, y, mulepic, scale, scale); }
            if (perk_order[i] == P_CHERRY) { Draw_StretchPic(x, y, cherrypic, scale, scale); }
            y += scale;
        }
    }
} /* HUD_DrawPerksDefault */

void
HUD_DrawPerksCenter(void)
{
    int scale;
    int gap;
    int x, y;

    scale = 14 * vid.scale;
    gap   = 2 * vid.scale;

    // Double-Tap 2.0 specialty icon
    int double_tap_icon;
    if (doubletap_has_damage_buff)
        double_tap_icon = doublepic2;
    else
        double_tap_icon = doublepic;

    y = vid.height - scale - (2 * vid.scale);

    int num_perks = 0;
    for (int i = 0; i < HUD_MAX_PERKS; i++) {
        if (perk_order[i] != 0)
            num_perks++;
    }

    int total_width = (num_perks * (scale + gap)) - gap;
    x = (vid.width / 2) - (total_width / 2);

    for (int i = 0; i < HUD_MAX_PERKS; i++) {
        if (!perk_order[i])
            continue;

        if (perk_order[i] == P_JUG) { Draw_StretchPic(x, y, jugpic, scale, scale); }
        if (perk_order[i] == P_DOUBLE) { Draw_StretchPic(x, y, double_tap_icon, scale, scale); }
        if (perk_order[i] == P_SPEED) { Draw_StretchPic(x, y, speedpic, scale, scale); }
        if (perk_order[i] == P_REVIVE) { Draw_StretchPic(x, y, revivepic, scale, scale); }
        if (perk_order[i] == P_FLOP) { Draw_StretchPic(x, y, floppic, scale, scale); }
        if (perk_order[i] == P_STAMIN) { Draw_StretchPic(x, y, staminpic, scale, scale); }
        if (perk_order[i] == P_DEAD) { Draw_StretchPic(x, y, deadpic, scale, scale); }
        if (perk_order[i] == P_MULE) { Draw_StretchPic(x, y, mulepic, scale, scale); }
        if (perk_order[i] == P_CHERRY) { Draw_StretchPic(x, y, cherrypic, scale, scale); }
        x += scale + gap;
    }
} /* HUD_DrawPerksCenter */

void
HUD_DrawPerksAboveRound(void)
{
    int scale;
    int gap;
    int x, y;

    scale = 16 * vid.scale;
    gap   = 3 * vid.scale;

    // Double-Tap 2.0 specialty icon
    int double_tap_icon;
    if (doubletap_has_damage_buff)
        double_tap_icon = doublepic2;
    else
        double_tap_icon = doublepic;

    y = (vid.height - 48 * vid.scale - 4) - ((scale + gap));
    x = 5 * vid.scale + UI_Offset();

    for (int i = 0; i < HUD_MAX_PERKS; i++) {
        if (!perk_order[i])
            continue;

        if (perk_order[i] == P_JUG) { Draw_StretchPic(x, y, jugpic, scale, scale); }
        if (perk_order[i] == P_DOUBLE) { Draw_StretchPic(x, y, double_tap_icon, scale, scale); }
        if (perk_order[i] == P_SPEED) { Draw_StretchPic(x, y, speedpic, scale, scale); }
        if (perk_order[i] == P_REVIVE) { Draw_StretchPic(x, y, revivepic, scale, scale); }
        if (perk_order[i] == P_FLOP) { Draw_StretchPic(x, y, floppic, scale, scale); }
        if (perk_order[i] == P_STAMIN) { Draw_StretchPic(x, y, staminpic, scale, scale); }
        if (perk_order[i] == P_DEAD) { Draw_StretchPic(x, y, deadpic, scale, scale); }
        if (perk_order[i] == P_MULE) { Draw_StretchPic(x, y, mulepic, scale, scale); }
        if (perk_order[i] == P_CHERRY) { Draw_StretchPic(x, y, cherrypic, scale, scale); }
        x += scale + gap;
    }
} /* HUD_DrawPerksAboveRound */

void
HUD_DrawPerksRightOfRound(void)
{
    int scale;
    int gap;
    int x, y;

    scale = 16 * vid.scale;
    gap   = 3 * vid.scale;

    // Double-Tap 2.0 specialty icon
    int double_tap_icon;
    if (doubletap_has_damage_buff)
        double_tap_icon = doublepic2;
    else
        double_tap_icon = doublepic;

    y = vid.height - (vid.scale * 2) - (scale + gap);
    x = 70 * vid.scale + UI_Offset();

    if (hud_tally_until > 6 && hud_round_orientation == HUD_ROUND_ORI_BOTTOM_LEFT)
        x += 70 * vid.scale;

    for (int i = 0; i < HUD_MAX_PERKS; i++) {
        if (!perk_order[i])
            continue;

        if (perk_order[i] == P_JUG) { Draw_StretchPic(x, y, jugpic, scale, scale); }
        if (perk_order[i] == P_DOUBLE) { Draw_StretchPic(x, y, double_tap_icon, scale, scale); }
        if (perk_order[i] == P_SPEED) { Draw_StretchPic(x, y, speedpic, scale, scale); }
        if (perk_order[i] == P_REVIVE) { Draw_StretchPic(x, y, revivepic, scale, scale); }
        if (perk_order[i] == P_FLOP) { Draw_StretchPic(x, y, floppic, scale, scale); }
        if (perk_order[i] == P_STAMIN) { Draw_StretchPic(x, y, staminpic, scale, scale); }
        if (perk_order[i] == P_DEAD) { Draw_StretchPic(x, y, deadpic, scale, scale); }
        if (perk_order[i] == P_MULE) { Draw_StretchPic(x, y, mulepic, scale, scale); }
        if (perk_order[i] == P_CHERRY) { Draw_StretchPic(x, y, cherrypic, scale, scale); }
        x += scale + gap;
    }
} /* HUD_DrawPerksRightOfRound */

void
HUD_Perks(void)
{
    switch (perk_orientation) {
        case HUD_PERK_ORI_CW:
            HUD_DrawPerksCenter();
            break;
        case HUD_PERK_ORI_WAW:
            HUD_DrawPerksAboveRound();
            break;
        case HUD_PERK_ORI_BO3:
            HUD_DrawPerksRightOfRound();
            break;
        default:
            HUD_DrawPerksDefault();
            break;
    }
}

/*
 * ===============
 * HUD_Powerups
 * ===============
 */
void
HUD_Powerups(void)
{
    image_t icons[5];
    int count = 0;
    int i, y = vid.height - (29 * vid.scale);
    float size = 26 * vid.scale;
    float spacing = 30 * vid.scale;

    if (perk_orientation == HUD_PERK_ORI_CW || perk_orientation == HUD_PERK_ORI_BO3)
        y -= (10 * vid.scale);

    if (cl.stats[STAT_POWERUP_ICONS] & PU_ICON_DOUBLEPOINTS)
        icons[count++] = x2pic;
    if (cl.stats[STAT_POWERUP_ICONS] & PU_ICON_INSTAKILL)
        icons[count++] = instapic;
    if ((cl.stats[STAT_POWERUP_ICONS] & PU_ICON_FIRESALE) && firesalepic >= 0)
        icons[count++] = firesalepic;
    if ((cl.stats[STAT_POWERUP_ICONS] & PU_ICON_BONFIRESALE) && bonfiresalepic >= 0)
        icons[count++] = bonfiresalepic;
    if ((cl.stats[STAT_POWERUP_ICONS] & PU_ICON_DEATHMACHINE) && deathmachinepic >= 0)
        icons[count++] = deathmachinepic;

    float x = (vid.width - size - (count - 1) * spacing) / 2;
    for (i = 0; i < count; i++)
        Draw_StretchPic(x + i * spacing, y, icons[i], size, size);
}

/*
 * ===============
 * HUD_ProgressBar
 * ===============
 */
void
HUD_ProgressBar(void)
{
    if (!cl.progress_bar) return;

    int scale = vid.scale;
    int width = 100 * scale;
    int x = (vid.width - width) / 2;
    int y = vid.height * 0.75;
    int percent = min(cl.progress_bar - 1, 100);
    Draw_FillByColor(x - scale, y - scale, width + 2 * scale, 5 * scale, 0, 0, 0, 100);
    Draw_FillByColor(x, y, width * percent / 100, 3 * scale, 255, 255, 255, 180);
    Draw_ColoredStringCentered(y + 8 * scale, cl.progress_label, 255, 255, 255, 255, scale);
}

/*******************
*    HUD_Ammo      *
*******************/

//
// HUD_GetAlphaForWeaponObjects()
// Used for objects on the ammo-corner, where
// they linger for X seconds and then fade after.
//
static int
HUD_GetAlphaForWeaponObjects(void)
{
    double remaining = HUD_Change_time - Sys_FloatTime();

    if (remaining <= 0)
        return 0;

    if (remaining > 1)
        return 255;

    return (int) (remaining * 255);
}

int
GetLowAmmo(int weapon, int type)
{
    switch (weapon) {
        case W_COLT: if (type) return 2; else return 16;

        case W_KAR: if (type) return 1; else return 10;

        case W_KAR_SCOPE: if (type) return 1; else return 10;

        case W_M1A1: if (type) return 4; else return 24;

        case W_SAWNOFF: if (type) return 1; else return 12;

        case W_DB: if (type) return 1; else return 12;

        case W_THOMPSON: if (type) return 6; else return 40;

        case W_BAR: if (type) return 6; else return 28;

        default: return 0;
    }
}

int
IsDualWeapon(int weapon)
{
    switch (weapon) {
        case W_BIATCH:
        case W_SNUFF:
            return 1;

        default:
            return 0;
    }

    return 0;
}

#define HUD_EQUIPMENT_BOTTOM_OFFSET 42

void
HUD_Ammo(void)
{
    char mag[32], reserve[32], full[64];
    int x, y, alpha, mag_r, reserve_r;

    alpha = HUD_GetAlphaForWeaponObjects();
    if (!alpha || cl.stats[STAT_CURRENTMAG] < 0) return;

    y         = vid.height - (HUD_EQUIPMENT_BOTTOM_OFFSET - 4) * vid.scale;
    mag_r     = GetLowAmmo(cl.stats[STAT_ACTIVEWEAPON], 1) >= cl.stats[STAT_CURRENTMAG] ? 215 : 255;
    reserve_r = GetLowAmmo(cl.stats[STAT_ACTIVEWEAPON], 0) >= cl.stats[STAT_AMMO] ? 215 : 255;
    if (IsDualWeapon(cl.stats[STAT_ACTIVEWEAPON])) {
        snprintf(full, sizeof(full), "%i %i/%i", cl.stats[STAT_CURRENTMAG2], cl.stats[STAT_CURRENTMAG],
          cl.stats[STAT_AMMO]);
        x = vid.width - UI_Offset() - 50 * vid.scale - getTextWidth(full, vid.scale);
        HUD_DrawTextBackdrop(x, y, full, 255, 255, 255, alpha, vid.scale);
        return;
    }
    snprintf(mag, sizeof(mag), "%i", cl.stats[STAT_CURRENTMAG]);
    snprintf(reserve, sizeof(reserve), "/%i", cl.stats[STAT_AMMO]);
    snprintf(full, sizeof(full), "%s%s", mag, reserve);
    x = vid.width - UI_Offset() - 50 * vid.scale - getTextWidth(full, vid.scale);
    HUD_DrawTextBackdrop(x, y, mag, mag_r, mag_r == 215 ? 0 : 255, mag_r == 215 ? 0 : 255, alpha, vid.scale);
    HUD_DrawTextBackdrop(x + getTextWidth(mag, vid.scale), y, reserve,
      reserve_r, reserve_r == 215 ? 0 : 255, reserve_r == 215 ? 0 : 255, alpha, vid.scale);
}

//
// HUD_AmmoString()
// Draws the "LOW AMMO", "Reload", etc. text
//

void
HUD_AmmoString(void)
{
    static float pulse = 1;
    static int pulse_down;
    const char * message = NULL;
    int r = 255, g = 255, b = 255;

    if (cl.stats[STAT_CURRENTMAG] < 0) return;
    if (GetLowAmmo(cl.stats[STAT_ACTIVEWEAPON], 1) >= cl.stats[STAT_CURRENTMAG]) {
        if (cl.stats[STAT_CURRENTMAG] <= 0 && cl.stats[STAT_AMMO] <= 0) {
            message = "NO AMMO";
            r       = 215;
            g       = b = 0;
        } else if (cl.stats[STAT_AMMO] <= 0) {
            message = "LOW AMMO";
            r       = 219;
            g       = 203;
            b       = 19;
        } else {
            message = "Reload";
        }
    }
    if (!message) { pulse = 1; pulse_down = 1; return; }
    // Blink the text and draw it.
    pulse += (pulse_down ? -1 : 1) * (float) host_frametime;
    if (pulse <= 0.5f) { pulse = 0.5f; pulse_down = 0; }
    if (pulse >= 1) { pulse = 1; pulse_down = 1; }
    HUD_DrawTextBackdrop((vid.width - getTextWidth((char *) message, vid.scale)) / 2,
      vid.height - 88 * vid.scale, message, r, g, b, pulse * 255, vid.scale);
}

/*******************
*    HUD_Grenades  *
*******************/
static void HUD_EquipmentHalo(int x, int y, int icon_size, qboolean available, int alpha);

void
HUD_DrawEquipmentBlood(int x, int y, int alpha)
{
    if (equipment_dpadpic >= 0)
        Draw_ColoredStretchPic(x - 24 * vid.scale, y - 24 * vid.scale, equipment_dpadpic,
          48 * vid.scale, 48 * vid.scale, 255, 255, 255, alpha);
}

static const char *HUD_EquipmentName(int slot)
{
    int item = CL_EquipmentItem(slot);
    if (item < 1 || item > MAX_EQUIPMENT_TYPES)
        return "";
    return cl.equipment_names[item - 1];
}

static image_t HUD_EquipmentPicture(int slot)
{
    switch (CL_EquipmentItem(slot)) {
        case EQUIPMENT_FRAG: return fragpic;
        case EQUIPMENT_UNDERBARREL: return underbarrelpic;
        case EQUIPMENT_STICKY: return stickypic;
        case EQUIPMENT_BETTY: return bettypic;
        case EQUIPMENT_MONKEY: return monkeypic;
        default: return -1;
    }
}

void
HUD_DrawEquipmentItem(int x, int y, int size, int slot, int alpha)
{
    int count = CL_EquipmentCount(slot);
    image_t picture = HUD_EquipmentPicture(slot);
    int tint = count ? 255 : 0;

    HUD_EquipmentHalo(x, y, size, count > 0, alpha);
    if (picture >= 0)
        Draw_ColoredStretchPic(x - size / 2, y - size / 2, picture,
          size, size, 255, 255, 255, alpha);
    if (CL_EquipmentOwned(slot))
        Draw_ColoredString(x + size / 2 - 5 * vid.scale, y + size / 2 - 4 * vid.scale,
          va("%d", count), 255, tint, tint, alpha, vid.scale);
}

static void HUD_DrawGrenadeIcons(int right, int y, image_t picture, int count, int alpha)
{
    static const int grenade_opacity[] = {100, 75, 50, 25};
    int max_icons = sizeof(grenade_opacity) / sizeof(grenade_opacity[0]);
    float scale = vid.scale;
    int size = 14 * scale;

    count = CLAMP(0, count, max_icons);
    for (int i = 0; i < count; i++) {
        int x = right - (13 + (count - 1 - i) * 16) * scale;
        int icon_alpha = alpha * grenade_opacity[i] / 100;
        HUD_EquipmentHalo(x, y, size, true, icon_alpha);
        Draw_ColoredStretchPic(x - size / 2, y - size / 2, picture,
          size, size, 255, 255, 255, icon_alpha);
    }
}

static void
HUD_Grenades(void)
{
    if (IN_GetActiveDevice() == IN_DEVICE_TOUCH)
        return;
    int alpha = HUD_GetAlphaForWeaponObjects();
    if (!alpha)
        return;

    float scale = vid.scale;
    int right = vid.width - UI_Offset();
    int cx = right - 27 * scale;
    int cy = vid.height - HUD_EQUIPMENT_BOTTOM_OFFSET * scale;
    HUD_DrawEquipmentBlood(cx, cy, alpha);

    int state = cl.stats[STAT_EQUIPMENT];
    if ((state & EQUIPMENT_SUPPORTED) && cl_equipmenthud.value != 0) {
        int slot = CL_EquipmentSelectedSlot();
        HUD_DrawEquipmentItem(cx, cy, 22 * scale, slot, alpha);
        if (cl.equipment_name_until > Sys_FloatTime()) {
            const char *name = HUD_EquipmentName(slot);
            HUD_DrawTextBackdrop(cx + 24 * scale - getTextWidth((char *)name, scale),
              cy - 30 * scale, name, 255, 255, 255, alpha, scale);
        }
        return;
    }

    Draw_FillByColor(cx - 6 * scale, cy - scale, 13 * scale, 3 * scale,
      235, 235, 225, alpha * 2 / 3);
    Draw_FillByColor(cx - scale, cy - 6 * scale, 3 * scale, 13 * scale,
      235, 235, 225, alpha * 2 / 3);
    if (CL_EquipmentOwned(CL_EquipmentFind(EQUIPMENT_UNDERBARREL)))
        HUD_DrawEquipmentItem(cx - 14 * scale, cy, 14 * scale, CL_EquipmentFind(EQUIPMENT_UNDERBARREL), alpha);
    if (CL_EquipmentOwned(CL_EquipmentFind(EQUIPMENT_BETTY)))
        HUD_DrawEquipmentItem(cx + 14 * scale, cy, 14 * scale, CL_EquipmentFind(EQUIPMENT_BETTY), alpha);
    int y = vid.height - 12 * scale;
    if (monkeypic >= 0)
        HUD_DrawGrenadeIcons(right - 64 * scale, y, monkeypic, CL_EquipmentCount(CL_EquipmentFind(EQUIPMENT_MONKEY)), alpha);
    image_t primarypic = CL_EquipmentFind(EQUIPMENT_STICKY) >= 0 ? stickypic : fragpic;
    HUD_DrawGrenadeIcons(right, y, primarypic, cl.stats[STAT_PRIGRENADES], alpha);
}

static const char *HUD_EquipmentKeyLabel(int key)
{
    if (key == K_LEFTARROW || key == K_DPAD_LEFT) return "LEFTARROW";
    if (key == K_RIGHTARROW || key == K_DPAD_RIGHT) return "RIGHTARROW";
    if (key == K_MOUSE1) return "LMOUSE";
    return HUD_UseKeyLabel(key);
}

static int HUD_EquipmentKeyWidth(int key)
{
    if (HUD_KeyIcon(key) >= 0)
        return 14 * vid.scale;
    return getTextWidth((char *)HUD_EquipmentKeyLabel(key), vid.scale) + 4 * vid.scale;
}

static int HUD_EquipmentLegend(int x, int y, int key, const char *action)
{
    int width = HUD_EquipmentKeyWidth(key);
    if (HUD_KeyIcon(key) >= 0)
        HUD_DrawKeyIcon(x, y - 2 * vid.scale, key, 12 * vid.scale, 255);
    else
        Draw_ColoredString(x, y, (char *)HUD_EquipmentKeyLabel(key), 255, 255, 0, 255, vid.scale);
    if (*action)
        Draw_ColoredString(x + width, y, (char *)action, 255, 255, 255, 255, vid.scale);
    return width + (*action ? getTextWidth((char *)action, vid.scale) + 8 * vid.scale : 0);
}

static void HUD_EquipmentUseHint(int y, const char *binding, const char *action)
{
    if (IN_GetActiveDevice() == IN_DEVICE_TOUCH) {
        char *hint = !strcmp(binding, "equipment") ? "Tap equipment icon to choose" : "Hold E to use equipment";
        HUD_DrawTextBackdrop((vid.width - getTextWidth(hint, vid.scale)) / 2,
          y, hint, 255, 255, 255, 255, vid.scale);
        return;
    }
    const char *prefix;
    int key = HUD_FindBoundKey(binding, &prefix);

    if (key >= 0) {
        int prefix_width = getTextWidth((char *)prefix, vid.scale) + 6 * vid.scale;
        int width = prefix_width + HUD_EquipmentKeyWidth(key) +
          getTextWidth((char *)action, vid.scale);
        int x = (vid.width - width) / 2;
        HUD_DrawTextBackground(x, y, width, 255, vid.scale);
        Draw_ColoredString(x, y, (char *)prefix, 255, 255, 255, 255, vid.scale);
        HUD_EquipmentLegend(x + prefix_width, y, key, action);
    }
}

static void HUD_EquipmentOutline(int x, int y, int width, int height, int red, int green, int blue)
{
    int line = vid.scale;
    Draw_FillByColor(x, y, width, line, red, green, blue, 255);
    Draw_FillByColor(x, y + height - line, width, line, red, green, blue, 255);
    Draw_FillByColor(x, y + line, line, height - 2 * line, red, green, blue, 255);
    Draw_FillByColor(x + width - line, y + line, line, height - 2 * line, red, green, blue, 255);
}

static void HUD_EquipmentHalo(int x, int y, int icon_size, qboolean available, int alpha)
{
    // Layer soft-edged discs so the black silhouettes read on a dark panel.
    static const int half_width[] = {5, 8, 10, 11, 12, 13, 13, 12, 11, 10, 8, 5};
    float scale = icon_size / 22.0f;
    int opacity = (available ? 46 : 24) * alpha / 255;
    for (int row = 0; row < 12; row++) {
        int top = (int) floorf((row * 2 - 12) * scale);
        int bottom = (int) floorf((row * 2 - 10) * scale);
        for (int inset = 0; inset <= 4; inset += 2) {
            if (row < inset || row >= 12 - inset)
                continue;
            int width = (half_width[row] - inset) * scale;
            Draw_FillByColor(x - width, y + top, 2 * width, bottom - top,
              255, 255, 255, opacity);
        }
    }
}

static void HUD_EquipmentLayout(int *x, int *y, int *width, int *height, int *cell_width, int *cell_height)
{
    qboolean touch = IN_GetActiveDevice() == IN_DEVICE_TOUCH;
    float scale = vid.scale;
    int columns = min(CL_EquipmentSlots(), EQUIPMENT_GRID_COLUMNS);
    int rows = (CL_EquipmentSlots() + EQUIPMENT_GRID_COLUMNS - 1) / EQUIPMENT_GRID_COLUMNS;
    *cell_width = (touch ? 44 : 32) * scale;
    *cell_height = (touch ? 40 : 28) * scale;
    *width = columns * *cell_width + 8 * scale;
    *height = rows * *cell_height + 6 * scale;
    *x = (vid.width - *width) / 2;
    *y = vid.height - 44 * scale - *height;
}

int
HUD_EquipmentTouchSlot(int px, int py)
{
    int x, y, width, height, cell_width, cell_height;
    HUD_EquipmentLayout(&x, &y, &width, &height, &cell_width, &cell_height);
    px -= x + (int)(4 * vid.scale);
    py -= y + (int)(3 * vid.scale);
    int columns = min(CL_EquipmentSlots(), EQUIPMENT_GRID_COLUMNS);
    if (px < 0 || py < 0 || px >= columns * cell_width || py >= height - 6 * vid.scale)
        return -1;
    int slot = py / cell_height * EQUIPMENT_GRID_COLUMNS + px / cell_width;
    return slot < CL_EquipmentSlots() ? slot : -1;
}

qboolean
HUD_EquipmentTouchIcon(int x, int y)
{
    return cl.stats[STAT_HEALTH] > 0 && (cl.stats[STAT_EQUIPMENT] & EQUIPMENT_SUPPORTED) &&
      fabsf(x - ((float)vid.width - 27 * vid.scale)) <= 18 * vid.scale &&
      fabsf(y - ((float)vid.height - HUD_EQUIPMENT_BOTTOM_OFFSET * vid.scale)) <= 18 * vid.scale;
}

static void HUD_Equipment(void)
{
    int state = cl.stats[STAT_EQUIPMENT];
    int icon_size = 22 * vid.scale;
    if (!(state & EQUIPMENT_SUPPORTED))
        return;

    if (!cl.equipment_open)
        return;

    float scale = vid.scale;
    int x, y, width, height, cell_width, cell_height;
    int padding_x = 4 * scale;
    int padding_y = 3 * scale;
    int bottom = vid.height - 44 * scale;
    HUD_EquipmentLayout(&x, &y, &width, &height, &cell_width, &cell_height);
    Draw_FillByColor(x, y, width, height, 12, 12, 12, 225);
    HUD_EquipmentOutline(x, y, width, height, 255, 255, 255);

    for (int i = 0; i < CL_EquipmentSlots(); i++) {
        int tile_x = x + padding_x + (i % EQUIPMENT_GRID_COLUMNS) * cell_width;
        int tile_y = y + padding_y + (i / EQUIPMENT_GRID_COLUMNS) * cell_height;
        int amount = CL_EquipmentCount(i);
        qboolean available = amount > 0;
        image_t picture = HUD_EquipmentPicture(i);
        int tint = available ? 255 : 145;

        int inset_x = (cell_width - 32 * scale) / 2;
        int inset_y = (cell_height - 28 * scale) / 2;
        HUD_EquipmentHalo(tile_x + inset_x + 16 * scale, tile_y + inset_y + 13 * scale, icon_size, available, 255);
        if (picture >= 0)
            Draw_ColoredStretchPic(tile_x + inset_x + 5 * scale, tile_y + inset_y + 2 * scale,
              picture, icon_size, icon_size, 255, 255, 255, 255);
        Draw_ColoredString(tile_x + inset_x + 29 * scale - getTextWidth(va("%d", amount), scale), tile_y + inset_y + 16 * scale,
          va("%d", amount), tint, tint, tint, 255, scale);
        if (cl.equipment_highlight == i)
            HUD_EquipmentOutline(tile_x + scale, tile_y + scale,
              cell_width - 2 * scale, cell_height - 2 * scale, 255, 55, 55);
    }

    int slot = cl.equipment_highlight;
    const char *name = HUD_EquipmentName(slot);
    if (!CL_EquipmentCanSelect(slot))
        name = va("%s (unavailable)", name);
    HUD_DrawTextBackdrop((vid.width - getTextWidth((char *)name, scale)) / 2,
      bottom + 6 * scale, name, 255, 255, 255, 255, scale);

    if (IN_GetActiveDevice() == IN_DEVICE_TOUCH) {
        char *hint = "Tap to select; tap outside to cancel";
        HUD_DrawTextBackdrop((vid.width - getTextWidth(hint, scale)) / 2,
          bottom + 20 * scale, hint, 255, 255, 255, 255, scale);
        return;
    }

    int left = K_LEFTARROW;
    int right = K_RIGHTARROW;
#ifdef PLATFORM_USES_GENERIC_GLYPHS
    if (IN_GetActiveDevice() != IN_DEVICE_KEYBOARD_MOUSE) {
        left = K_DPAD_LEFT;
        right = K_DPAD_RIGHT;
    }
#endif
    int fire = HUD_GetBoundKey("+attack");
    int legend_width = HUD_EquipmentKeyWidth(left) + HUD_EquipmentKeyWidth(right) +
      getTextWidth("Select", scale) + 8 * scale + HUD_EquipmentKeyWidth(fire) +
      getTextWidth("Confirm", scale);
    int legend_x = (vid.width - legend_width) / 2;
    int legend_y = bottom + 20 * scale;
    HUD_DrawTextBackground(legend_x, legend_y, legend_width, 255, scale);
    legend_x += HUD_EquipmentLegend(legend_x, legend_y, left, "");
    legend_x += HUD_EquipmentLegend(legend_x, legend_y, right, "Select");
    HUD_EquipmentLegend(legend_x, legend_y, fire, "Confirm");
}

/*******************
*    HUD Weapons   *
*******************/
void
HUD_Weapon(void)
{
    static char last_weapon_name[sizeof(cl.weapon_name)];
    static double weapon_name_time;
    char str[sizeof(cl.weapon_name)];
    double remaining;
    int alpha;
    int x;
    int y = vid.height - (HUD_EQUIPMENT_BOTTOM_OFFSET + 12) * vid.scale;

    snprintf(str, sizeof(str), "%s", cl.weapon_name);
    if (strcmp(str, last_weapon_name)) {
        Q_strncpyz(last_weapon_name, str, sizeof(last_weapon_name));
        weapon_name_time = Sys_FloatTime() + 3;
    }
    remaining = weapon_name_time - Sys_FloatTime();
    if (remaining <= 0)
        return;

    alpha = remaining > 2 ? 255 : (int) (remaining * 255 / 2);

    x = (vid.width - UI_Offset() - (50 * vid.scale)) - getTextWidth(str, vid.scale);
    HUD_DrawTextBackdrop(x, y, str, 255, 255, 255, alpha, vid.scale);
}

/*
 * ===============
 * HUD_BettyPrompt
 * ===============
 */
void
HUD_BettyPrompt(void)
{
    if (cl.stats[STAT_EQUIPMENT] & EQUIPMENT_SUPPORTED) {
        if (!cl.equipment_open) {
            qboolean picker = (cl_equipmenthud.value != 0 || IN_GetActiveDevice() == IN_DEVICE_TOUCH);
            const char *name = HUD_EquipmentName(CL_EquipmentFind(EQUIPMENT_BETTY));
            HUD_EquipmentUseHint(60 * vid.scale, picker ? "equipment" : "impulse 33",
              picker ? "to choose equipment" : va("to use %s", *name ? name : "equipment"));
        }
        return;
    }
    const char *name = HUD_EquipmentName(CL_EquipmentFind(EQUIPMENT_BETTY));
    if (!*name)
        return;

    char str[64];
    char str2[96];
    int x;

    Q_strncpyz(str, va("Double-tap  %s  then press  %s", GetUseButtonL(), GetGrenadeButtonL()), sizeof(str));
    Q_strncpyz(str2, va("to place %s", name), sizeof(str2));
    x = (vid.width - getTextWidth(str, vid.scale)) / 2;

    Draw_ColoredStringCentered(60 * vid.scale, str, 255, 255, 255, 255, vid.scale);
    Draw_ColoredStringCentered(72 * vid.scale, str2, 255, 255, 255, 255, vid.scale);
    if (GetButtonIcon("+use") >= 0)
        HUD_DrawCommandIcon(x + getTextWidth("Double-tap  ", vid.scale) - 4 * vid.scale,
          60 * vid.scale, "+use", 12 * vid.scale, 255);
    if (GetButtonIcon("+grenade") >= 0)
        HUD_DrawCommandIcon(x + getTextWidth("Double-tap     then press   ", vid.scale) - 4 * vid.scale,
          60 * vid.scale, "+grenade", 12 * vid.scale, 255);
}

/*
 * ===============
 * HUD_PlayerName
 * ===============
 */
static void
HUD_PlayerName(int slot, int x, int y)
{
    scoreboard_t *score = &cl.scores[slot];
    int r, g, b, width;

    width = getTextWidth(score->name, vid.scale);
    CL_PlayerColor(slot, &r, &g, &b);
    HUD_DrawTextBackdrop(x - width / 2, y, score->name, r, g, b, 255, vid.scale);
}

static void
HUD_Revive(const scoreboard_t *score, int x, int y)
{
    int green, blue, size = 24 * vid.scale;
    float elapsed;

    if (!(score->playerstate & PLAYERSTATE_DOWNED) || revive_marker <= 0)
        return;
    if (score->playerstate & PLAYERSTATE_REVIVING) {
        green = blue = 255;
    } else {
        // Pause the bleed-out tint while the player is being revived.
        elapsed = score->revive_wait + (float)fmax(0, cl.time - score->revive_state_time);
        green = (int)(255 * (1 - fminf(elapsed / 30, 1)));
        blue = 0;
    }
    Draw_ColoredStretchPic(x - size / 2, y - size, revive_marker, size, size, 255, green, blue, 255);
}

static void
HUD_PlayerMarkers(void)
{
    vec3_t forward, right, up;
    float horizontal, vertical;
    int i;
    if (!cl.scores || !cl.worldmodel || !r_refdef.vrect.width || !r_refdef.vrect.height)
        return;
    AngleVectors(r_refdef.viewangles, forward, right, up);
    horizontal = tanf(r_refdef.fov_x * (float)M_PI / 360);
    vertical = tanf(r_refdef.fov_y * (float)M_PI / 360);
    for (i = 0; i < cl.score_slots; i++) {
        scoreboard_t *score = &cl.scores[i];
        entity_t *ent;
        vec3_t head, delta;
        float depth, px, py;
        int x, y;
        if (!score->name[0] || (score->playerstate & PLAYERSTATE_SPECTATOR) || i + 1 == cl.viewentity || score->marker_until <= realtime)
            continue;
        ent = &cl_entities[i + 1];
        if (ent->model && ent->msgtime == cl.mtime[0]) {
            VectorCopy(ent->origin, head);
        } else {
            VectorCopy(score->marker_origin, head);
        }
        head[2] += score->marker_height;
        VectorSubtract(head, r_refdef.vieworg, delta);
        depth = DotProduct(delta, forward);
        if (depth <= 0)
            continue;
        px = DotProduct(delta, right) / (depth * horizontal);
        py = DotProduct(delta, up) / (depth * vertical);
        if (fabsf(px) > 1.0f || fabsf(py) > 1.0f)
            continue;
        x = r_refdef.vrect.x + r_refdef.vrect.width * (1 + px) / 2;
        y = r_refdef.vrect.y + r_refdef.vrect.height * (1 - py) / 2;
        HUD_Revive(score, x, y);
        HUD_PlayerName(i, x, y);
    }
}

static void
HUD_Spectator(void)
{
    int slot = cl.viewentity - 1;
    int scale = vid.scale;
    int x, y, width, left_width, right_width;
    char *name;
    int aim = K_MOUSE2, fire = K_MOUSE1;
    int r, g, b;
    char prefix[] = "Spectating ";
    char prev[] = " Previous    Next ";
    char left[32], right[32];

    if (slot < 0 || slot >= cl.score_slots || !cl.scores)
        return;

    y = vid.height - 46 * scale;
    if (IN_GetActiveDevice() == IN_DEVICE_TOUCH)
        y = vid.height - 58 * vid.scale - 24 * scale;

    name = cl.scores[slot].name;
    width = getTextWidth(prefix, scale) + getTextWidth(name, scale);
    x = (vid.width - width) / 2;
    CL_PlayerColor(slot, &r, &g, &b);
    HUD_DrawTextBackground(x, y, width, 255, scale);
    Draw_ColoredString(x, y, prefix, 255, 255, 255, 255, scale);
    Draw_ColoredString(x + getTextWidth(prefix, scale), y, name, r, g, b, 255, scale);

    y += 13 * scale;
    if (IN_GetActiveDevice() == IN_DEVICE_TOUCH) {
        char hint[] = "Tap Use for next player";
        HUD_DrawTextBackdrop((vid.width - getTextWidth(hint, scale)) / 2, y, hint, 255, 220, 0, 255, scale);
        return;
    }
    if (IN_GetActiveDevice() == IN_DEVICE_GAMEPAD) {
        aim = HUD_GetBoundKey("+aim") == K_LTRIGGER ? K_LTRIGGER : K_ZLTRIGGER;
        fire = HUD_GetBoundKey("+attack") == K_RTRIGGER ? K_RTRIGGER : K_ZRTRIGGER;
    }

    snprintf(left, sizeof(left), "%s", HUD_UseKeyLabel(aim));
    snprintf(right, sizeof(right), "%s", HUD_UseKeyLabel(fire));

    left_width = HUD_KeyHasIcon(aim) ? 12 * scale : getTextWidth(left, scale);
    right_width = HUD_KeyHasIcon(fire) ? 12 * scale : getTextWidth(right, scale);
    width = left_width + getTextWidth(prev, scale) + right_width;
    x = (vid.width - width) / 2;
    HUD_DrawTextBackground(x, y, width, 255, scale);
    if (HUD_KeyHasIcon(aim))
        HUD_DrawKeyIcon(x, y - 2 * scale, aim, 12 * scale, 255);
    else
        Draw_ColoredString(x, y, left, 255, 220, 0, 255, scale);
    Draw_ColoredString(x + left_width, y, prev, 255, 255, 255, 255, scale);
    x += width - right_width;
    if (HUD_KeyHasIcon(fire))
        HUD_DrawKeyIcon(x, y - 2 * scale, fire, 12 * scale, 255);
    else
        Draw_ColoredString(x, y, right, 255, 220, 0, 255, scale);
}

static void
HUD_LocalPlayerName(void)
{
    int alpha = 255;

    if (nameprint_time - cl.time < 1)
        alpha = (int) ((nameprint_time - cl.time) * 255);

    Draw_ColoredString(70 * vid.scale, vid.height - (70 * vid.scale), player_name, 255, 255, 255, alpha, vid.scale);
}

/*
 * ===============
 * HUD_Screenflash
 * ===============
 */

//
// invert float takes in float value between 0 and 1, inverts position
// eg: 0.1 returns 0.9, 0.34 returns 0.66
float
invertfloat(float input)
{
    if (input < 0)
        return 0;  // adjust to lower boundary
    else if (input > 1)
        return 1;  // adjust to upper boundary
    else
        return (1 - input);
}

void
HUD_Screenflash(void)
{
    // Screenflash can get in the way of debugging.
    if (sys_testmode.value > 0) {
        return;
    }

    int r, g, b, a;
    float flash_alpha;

    double percentage_complete = screenflash_worktime / (screenflash_duration - screenflash_starttime);

    // Fade Out
    if (screenflash_type == SCREENFLASH_FADE_OUT) {
        flash_alpha = invertfloat((float) percentage_complete);
    }
    // Fade In
    else if (screenflash_type == SCREENFLASH_FADE_IN) {
        flash_alpha = (float) percentage_complete;
    }
    // Fade In + Fade Out
    else {
        // Fade In
        if (percentage_complete < 0.5) {
            flash_alpha = (float) percentage_complete * 2;
        }
        // Fade Out
        else {
            flash_alpha = invertfloat((float) percentage_complete) * 2;
        }
    }

    // Obtain the flash color
    switch (screenflash_color) {
        case SCREENFLASH_COLOR_BLACK: r = 0;
            g = 0;
            b = 0;
            a = (int) (flash_alpha * 255);
            break;
        case SCREENFLASH_COLOR_WHITE: r = 255;
            g = 255;
            b = 255;
            a = (int) (flash_alpha * 255);
            break;
        default: r = 255;
            g      = 0;
            b      = 0;
            a      = 255;
            break;
    }

    if (!cl.paused)
        screenflash_worktime += (double)host_frametime;
    Draw_FillByColor(0, 0, vid.width, vid.height, r, g, b, a);
} /* HUD_Screenflash */

/*******************
*   HUD Crosshair  *
*******************/

void
HUD_Hitmark(int type)
{
    if (type == HITMARK_DEATH) {
        hud_hitmarker_type        = HITMARK_DEATH;
        hud_hitmarker_time        = cl.time + 0.2;
        hud_hitmarker_ignore_time = cl.time + 0.2;
    } else if (hud_hitmarker_ignore_time <= cl.time) {
        hud_hitmarker_type = HITMARK_NORMAL;
        hud_hitmarker_time = cl.time + 0.3;
    }
}

static void
HUD_DrawHitmark(void)
{
    float remaining;
    float alpha;
    int color;
    int size;

    if (!cl_hitmarkers.value || hud_hitmarker_time <= cl.time)
        return;

    remaining = (float) (hud_hitmarker_time - cl.time);
    if (hud_hitmarker_type == HITMARK_DEATH) {
        alpha = remaining * 5.0f;
        color = 191;
    } else {
        alpha = remaining * 3.3f;
        color = 255;
    }
    if (alpha > 1)
        alpha = 1;

    size = 16 * vid.scale;
    Draw_ColoredStretchPic((vid.width - size) / 2, (vid.height - size) / 2,
      hud_hitmarker, size, size, color, hud_hitmarker_type == HITMARK_DEATH ? 0 : color,
      hud_hitmarker_type == HITMARK_DEATH ? 0 : color, (int) (alpha * 255));
}

static qboolean
HUD_DrawSniperScope(void)
{
    int side_x;

    if (cl.stats[STAT_ZOOM] != 2)
        return false;

    side_x = (vid.width - vid.height) / 2;
    if (side_x > 0) {
        Draw_FillByColor(0, 0, side_x, vid.height, 0, 0, 0, 255);
        Draw_FillByColor(side_x + vid.height, 0, side_x, vid.height, 0, 0, 0, 255);
    }
    Draw_StretchPic(side_x, 0, hud_sniper_scope, vid.height, vid.height);
    return true;
}

static int
HUD_CrosshairSpread(int spread)
{
    spread = (int) (spread * 0.68f) + 6;
    if (cl.perks & 64)
        spread = (int) (spread * 0.65f);
    return spread;
}

static int
HUD_CrosshairWeapon(void)
{
    switch (cl.stats[STAT_ACTIVEWEAPON]) {
        case W_COLT:
        case W_BIATCH:
        case W_357:
        case W_KILLU: return HUD_CrosshairSpread(22);

        case W_PTRS:
        case W_PENETRATOR:
        case W_KAR_SCOPE:
        case W_HEADCRACKER:
        case W_KAR:
        case W_ARMAGEDDON:
        case W_SPRING:
        case W_PULVERIZER: return HUD_CrosshairSpread(65);

        case W_M16:
        case W_SKULL: return HUD_CrosshairSpread(20);

        case W_MP40:
        case W_AFTERBURNER:
        case W_STG:
        case W_SPATZ:
        case W_THOMPSON:
        case W_GIBS:
        case W_BAR:
        case W_WIDOW:
        case W_PPSH:
        case W_REAPER:
        case W_RAY:
        case W_PORTER:
        case W_RAYMK2:
        case W_PORTERMK2:
        case W_TYPE:
        case W_SAMURAI:
        case W_FG:
        case W_IMPELLER:
        case W_MP5:
        case W_KOLLIDER: return HUD_CrosshairSpread(10);

        case W_BROWNING:
        case W_ACCELERATOR:
        case W_DEATH:
        case W_MG:
        case W_BARRACUDA: return HUD_CrosshairSpread(30);

        case W_SAWNOFF:
        case W_SNUFF: return HUD_CrosshairSpread(50);

        case W_TRENCH:
        case W_GUT:
        case W_DB:
        case W_BORE: return HUD_CrosshairSpread(35);

        case W_GEWEHR:
        case W_COMPRESSOR:
        case W_M1:
        case W_M1000:
        case W_M1A1:
        case W_WIDDER: return HUD_CrosshairSpread(5);

        default: return HUD_CrosshairSpread(0);
    }
} /* HUD_CrosshairWeapon */

static int
HUD_CrosshairMaxSpread(void)
{
    switch (cl.stats[STAT_ACTIVEWEAPON]) {
        case W_COLT:
        case W_BIATCH:
        case W_M16:
        case W_SKULL:
        case W_STG:
        case W_SPATZ:
        case W_MP40:
        case W_AFTERBURNER:
        case W_THOMPSON:
        case W_GIBS:
        case W_BAR:
        case W_WIDOW:
        case W_357:
        case W_KILLU:
        case W_BROWNING:
        case W_ACCELERATOR:
        case W_FG:
        case W_IMPELLER:
        case W_MP5:
        case W_KOLLIDER:
        case W_DEATH:
        case W_MG:
        case W_BARRACUDA:
        case W_PPSH:
        case W_REAPER:
        case W_RAY:
        case W_PORTER:
        case W_RAYMK2:
        case W_PORTERMK2:
        case W_TYPE:
        case W_SAMURAI: return HUD_CrosshairSpread(48);

        case W_PTRS:
        case W_PENETRATOR:
        case W_KAR_SCOPE:
        case W_HEADCRACKER:
        case W_KAR:
        case W_ARMAGEDDON:
        case W_SPRING:
        case W_PULVERIZER: return HUD_CrosshairSpread(75);

        case W_SAWNOFF:
        case W_SNUFF: return HUD_CrosshairSpread(50);

        case W_DB:
        case W_BORE:
        case W_TRENCH:
        case W_GUT:
        case W_GEWEHR:
        case W_COMPRESSOR:
        case W_M1:
        case W_M1000:
        case W_M1A1:
        case W_WIDDER: return HUD_CrosshairSpread(35);

        default: return HUD_CrosshairSpread(0);
    }
} /* HUD_CrosshairMaxSpread */

static void
HUD_Crosshair(void)
{
    static int last_weapon = -1;
    static float opacity   = 255;
    int weapon = cl.stats[STAT_ACTIVEWEAPON];
    qboolean facing = cl.stats[STAT_FACINGENEMY];
    int color = facing ? 0 : 255;
    int spread, pixel_spread, maxspread, thickness, length;
    int cx = vid.width / 2;
    int cy = vid.height / 2;
    qboolean moving = croshhairmoving || fabsf(cl.velocity[0]) > 1 || fabsf(cl.velocity[1]) > 1;

    if (HUD_DrawSniperScope())
        return;

    if (cl.stats[STAT_HEALTH] <= 20 || cl.stats[STAT_ZOOM] == 1 || !crosshair.value)
        return;

    // Reset crosshair state when swapping weapons.
    if (weapon != last_weapon) {
        last_weapon = weapon;
        cur_spread  = 0;
        crosshair_offset_step = HUD_CrosshairWeapon();
    }
    if (cl_crosshair_debug.value) {
        Draw_FillByColor(cx, 0, 1, vid.height, 255, 0, 0, 128);
        Draw_FillByColor(0, cy, vid.width, 1, 0, 255, 0, 128);
    }
    if (crosshair_spread_time > cl.time && crosshair_spread_time) {
        cur_spread += 10;
    } else {
        cur_spread -= 4;
        if (cur_spread < 0) cur_spread = 0;
    }
    if (moving) {
        opacity -= (float) host_frametime * 255.0f;
        if (opacity < 128) opacity = 128;
    } else {
        opacity += (float) host_frametime * 255.0f;
        if (opacity > 255) opacity = 255;
    }

    thickness = vid.scale >= 1 ? (int) vid.scale : 1;
    length    = (int) (3 * vid.scale);
    if (length < 3) length = 3;
    // Standard crosshair (+)
    if ((int) crosshair.value == 1 || (int) crosshair.value == 4) {
        if ((int) crosshair.value == 4 && crosshair_pulse_grenade) {
            crosshair_offset_step = 0;
            cur_spread = 2;
        }
        crosshair_pulse_grenade = false;
        maxspread = HUD_CrosshairMaxSpread();
        spread    = ((int) crosshair.value == 4 ? 12 : HUD_CrosshairWeapon()) + (int) cur_spread;
        if (moving && (int) crosshair.value == 1 && spread < maxspread)
            spread += (maxspread - spread) * 0.5f;
        if ((int) crosshair.value == 1 && spread > maxspread) spread = maxspread;
        if (cl.viewheight == 8) spread *= 0.80f;
        else if (cl.viewheight == -10) spread *= 0.65f;
        crosshair_offset_step += (spread - crosshair_offset_step) * ((int) crosshair.value == 4 ? 0.05f : 0.5f);
        spread       = (int) crosshair_offset_step;
        pixel_spread = (int) (spread * vid.scale);
        if (cl_crosshairdot.value && (int) crosshair.value == 1) {
            int dot = vid.scale >= 1 ? (int) vid.scale : 1;
            Draw_FillByColor(cx - dot / 2, cy - dot / 2, dot, dot, 255, color, color, opacity);
        }
        Draw_FillByColor(cx - thickness / 2, cy - pixel_spread - length, thickness, length, 255, color, color, opacity);
        Draw_FillByColor(cx - thickness / 2, cy + pixel_spread, thickness, length, 255, color, color, opacity);
        Draw_FillByColor(cx - pixel_spread - length, cy - thickness / 2, length, thickness, 255, color, color, opacity);
        Draw_FillByColor(cx + pixel_spread, cy - thickness / 2, length, thickness, 255, color, color, opacity);
    } else if ((int) crosshair.value == 2) {
        Draw_CharacterRGBA(cx - 4 * vid.scale, cy - 4 * vid.scale, 'O', 255, color, color, opacity, vid.scale);
    } else if ((int) crosshair.value == 3) {
        int dot = 4 * vid.scale;
        Draw_FillByColor(cx - dot / 2, cy - dot / 2, dot, dot, 255, color, color, opacity);
    }
} /* HUD_Crosshair */

/*
 * ===============
 * HUD_GunGame
 * ===============
 */
void
HUD_GunGame(void)
{
    char weapon_id[sizeof(cl.weapon_name) + 24];
    char point_info[64];

    Draw_FillByColor(60 * vid.scale, 2 * vid.scale, vid.width - (120 * vid.scale), 28 * vid.scale, 0, 0, 0, 100);

    if (cl.stats[STAT_GUNGAME_IDX] >= 100) {
        sprintf(weapon_id, "You've passed all weapons!");
        sprintf(point_info, "The Winner can choose to End the Game");
    } else {
        snprintf(weapon_id, sizeof(weapon_id), "%s [%d/32]", cl.weapon_name, cl.stats[STAT_GUNGAME_IDX] + 1);
        sprintf(point_info, "[%d] Score until next Weapon", cl.stats[STAT_GUNGAME_SCOREGOAL]);
    }


    Draw_ColoredString(vid.width / 2 - getTextWidth(weapon_id, vid.scale) / 2, 6 * vid.scale, weapon_id, 255, 255, 255,
      255, vid.scale);
    Draw_ColoredString(vid.width / 2 - getTextWidth(point_info, vid.scale) / 2, 18 * vid.scale, point_info, 255, 255, 0,
      255, vid.scale);
}

static void
HUD_FormatStopwatch(double seconds, char * buffer, size_t size)
{
    int hours, minutes;

    if (seconds < 0) seconds = 0;
    hours   = (int) (seconds / 3600.0);
    minutes = ((int) seconds / 60) % 60;
    snprintf(buffer, size, "%02d:%02d:%04.1f", hours, minutes, fmod(seconds, 60.0));
}

static void
HUD_Stopwatches(void)
{
    char text[32];
    int x;
    double now = Sys_FloatTime();

    if (hud_stopwatch_round != cl.stats[STAT_ROUNDS]) {
        hud_stopwatch_round  = cl.stats[STAT_ROUNDS];
        hud_round_start_time = now;
    }
    if (scr_serverstopwatch.value < 1)
        return;

    HUD_FormatStopwatch(now - hud_map_start_time, text, sizeof(text));
    x = vid.width - UI_Offset() - getTextWidth(text, vid.scale) - 2 * vid.scale;
    HUD_DrawTextBackdrop(x, 2 * vid.scale, text, 255, 165, 0, 255, vid.scale);
    if (scr_serverstopwatch.value >= 2) {
        HUD_FormatStopwatch(now - hud_round_start_time, text, sizeof(text));
        x = vid.width - UI_Offset() - getTextWidth(text, vid.scale) - 2 * vid.scale;
        HUD_DrawTextBackdrop(x, 13 * vid.scale, text, 255, 255, 255, 255, vid.scale);
    }
}

static void
HUD_PlayerDebugInfo(void)
{
    char text[96];
    int x, y;
    float speed;

    if (scr_playerdebuginfo.value < 1)
        return;

    x     = scr_playerdebuginfo_x.value * vid.scale + UI_Offset();
    y     = scr_playerdebuginfo_y.value * vid.scale;
    speed = sqrtf(cl.velocity[0] * cl.velocity[0] + cl.velocity[1] * cl.velocity[1] + cl.velocity[2] * cl.velocity[2]);
    Draw_FillByColor(x - 4 * vid.scale, y - 4 * vid.scale, 150 * vid.scale,
      (scr_playerdebuginfo.value >= 2 ? 45 : 14) * vid.scale, 0, 0, 0, 191);
    snprintf(text, sizeof(text), "Speed: %.1f qu/s", (double) speed);
    Draw_ColoredString(x, y, text, 255, 255, 255, 255, vid.scale);
    if (scr_playerdebuginfo.value >= 2) {
        snprintf(text, sizeof(text), "Angles: %.1f %.1f %.1f", (double) r_refdef.viewangles[0],
          (double) r_refdef.viewangles[1], (double) r_refdef.viewangles[2]);
        Draw_ColoredString(x, y + 12 * vid.scale, text, 255, 255, 255, 255, vid.scale);
        snprintf(text, sizeof(text), "Origin: %.1f %.1f %.1f", (double) r_refdef.vieworg[0],
          (double) r_refdef.vieworg[1], (double) r_refdef.vieworg[2]);
        Draw_ColoredString(x, y + 24 * vid.scale, text, 255, 255, 255, 255, vid.scale);
    }
}

/*
 * ===============
 * HUD_Draw
 * ===============
 */
void
HUD_Draw(void)
{
    if (scr_con_current == vid.height)
        return;  // console is full screen

    if (key_dest == key_menu_pause) {
        // Make sure we still draw the screen flash.
        if (screenflash_duration > cl.time)
            HUD_Screenflash();
        return;
    }

    scr_copyeverything = 1;
    HUD_DrawCenterPrint();


    if (waypoint_mode.value) {
        HUD_Waypoint();
        HUD_PlayerDebugInfo();
        return;
    }

    if (!cl.stats[STAT_GAMEOVER] && cl_cinematic.value) {
        if (screenflash_duration > cl.time)
            HUD_Screenflash();
        return;
    }

    // We shouldn't draw anything during the game intro fade.
    if (!cl.stats[STAT_GAMEOVER] && screenflash_color == SCREENFLASH_COLOR_BLACK && screenflash_duration > cl.time) {
        HUD_Screenflash();
        return;
    }

    if (cl.stats[STAT_GAMEOVER] || cl.stats[STAT_HEALTH] <= 0 || scoreboard_held || scoreboard_toggled) {
        HUD_EndScreen();

        // Make sure we still draw the screen flash.
        if (screenflash_duration > cl.time)
            HUD_Screenflash();

        return;
    }

    HUD_DrawPlayerNotice();
    HUD_Inventory(false, UI_Offset() + 6 * vid.scale, 8 * vid.scale, UI_Width() - 12 * vid.scale);
    if (cl.viewentity == cl.playerentity)
        HUD_DrawHitmark();

    if (sv_gamemode.value == 3) {
        if (cl.viewentity != cl.playerentity)
            HUD_Spectator();
        HUD_Equipment();
        HUD_Blood();
        HUD_Points();
        HUD_Point_Change();

        if (screenflash_duration > cl.time)
            HUD_Screenflash();

        return;
    }

    int launcher = CL_EquipmentFind(EQUIPMENT_UNDERBARREL);
    if (cl.underbarrel_hint_until > Sys_FloatTime() && launcher >= 0 && !cl.equipment_open) {
        const char *name = HUD_EquipmentName(launcher);
        if (IN_GetActiveDevice() == IN_DEVICE_TOUCH || (cl_equipmenthud.value != 0 && HUD_GetBoundKey("equipment") >= 0)) {
            HUD_EquipmentUseHint(60 * vid.scale, "equipment", va("and select %s", name));
            HUD_EquipmentUseHint(72 * vid.scale, "+grenade", "to draw it");
        } else {
            HUD_EquipmentUseHint(60 * vid.scale, "impulse 34", va("to draw %s", name));
        }
    } else if (bettyprompt_time > cl.time) {
        HUD_BettyPrompt();
    }

    HUD_PlayerMarkers();
    if (cl.viewentity == cl.playerentity && nameprint_time > cl.time)
        HUD_LocalPlayerName();

    HUD_Blood();
    HUD_Crosshair();
    if (cl.viewentity != cl.playerentity)
        HUD_Spectator();
    if (cl.stats[STAT_ZOOM] == 2) {
        HUD_Equipment();
        if (screenflash_duration > cl.time)
            HUD_Screenflash();
        return;
    }
    HUD_Rounds();
    HUD_Perks();
    HUD_Powerups();
    HUD_ProgressBar();
    if (!cl.equipment_open && cl.viewentity == cl.playerentity)
        HUD_DrawUsePrint();
    if (sys_testmode.value <= 0 &&
      (HUD_Change_time > Sys_FloatTime() || GetLowAmmo(cl.stats[STAT_ACTIVEWEAPON],
      1) >= cl.stats[STAT_CURRENTMAG] || GetLowAmmo(cl.stats[STAT_ACTIVEWEAPON], 0) >= cl.stats[STAT_AMMO]) &&
      cl.stats[STAT_HEALTH] >= 20)
    { // these elements are only drawn when relevant for few seconds
        HUD_Ammo();
        HUD_Grenades();
        HUD_Weapon();
        HUD_AmmoString();
    }
    HUD_Points();
    HUD_Point_Change();
    if (hud_maxammo_endtime > cl.time)
        HUD_MaxAmmo();

    switch (current_gamemode) {
        case GAMEMODE_GUNGAME: HUD_GunGame();
        default: break;
    }
    HUD_Equipment();
    HUD_Stopwatches();
    HUD_PlayerDebugInfo();

    // This should always come last!
    if (screenflash_duration > cl.time)
        HUD_Screenflash();
} /* HUD_Draw */
