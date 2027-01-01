/*
 * Copyright (C) 2026 NZ:P Team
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
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#include "../nzportable_def.h"
#include "../menu/menu_defs.h"

#ifdef PLATFORM_SUPPORTS_TOUCH

typedef struct {
    qboolean  active;
    long long id;
    float     x, y, origin_x, origin_y;
} touch_finger_t;

enum {
    TOUCH_CHAT, TOUCH_PAUSE, TOUCH_SCORES, TOUCH_TOP_BUTTONS
};

enum {
    TOUCH_FIRE, TOUCH_ADS, TOUCH_RELOAD, TOUCH_STANCE, TOUCH_JUMP, TOUCH_MELEE,
    TOUCH_SWAP, TOUCH_EQUIPMENT, TOUCH_CONTROLS
};

static const struct {
    const char * glyph;
    float x, y, radius;
    char * down, * up;
} controls[TOUCH_CONTROLS] = {
    { "fire", 0, 0, 28, "+aim -3\n+attack -3\n", "-attack -3\n-aim -3\n" },
    { "ads", -26, -45, 14, "+aim -4\n", "-aim -4\n" },
    { "reload", -52, 0, 14, "+reload -5\n", "-reload -5\n" },
    { "stance", 96, -106, 14, "", "" },
    { "jump", 80, -146, 14, "+jump -6\n", "-jump -6\n" },
    { "melee", 52, 0, 14, "+knife -7\n", "-knife -7\n" },
    { "weapon_swap", 26, -45, 14, "+switch -8\n", "-switch -8\n" },
    { "equipment", -26, 45, 14, "+grenade -9\n", "-grenade -9\n" },
};

static touch_finger_t stick, camera, menu_finger, use_finger, equipment_finger;
static touch_finger_t top_fingers[TOUCH_TOP_BUTTONS];
static touch_finger_t control_fingers[TOUCH_CONTROLS];
static int equipment_slot = -1;
static float look_x, look_y;
static float safe_top;
static int menu_button = -1;
static qboolean sprinting;
static qboolean auto_running, stance_held;
static double stance_started;
static int stance_action;
static qboolean use_held, fire_pressed;

qboolean
Touch_ADSFireInput(void)
{
    qboolean active = control_fingers[TOUCH_FIRE].active || fire_pressed;

    fire_pressed = false;
    return active;
}

static void
Touch_ReleaseControl(int control)
{
    if (!control_fingers[control].active)
        return;

    Cbuf_AddText(controls[control].up);
    memset(&control_fingers[control], 0, sizeof(control_fingers[control]));
}

static void
Touch_ControlPosition(int control, float * x, float * y)
{
    if (control == TOUCH_STANCE || control == TOUCH_JUMP) {
        *x = controls[control].x * vid.scale;
        *y = vid.height + controls[control].y * vid.scale;
    } else {
        *x = vid.width + (controls[control].x - 70) * vid.scale;
        *y = vid.height + (controls[control].y - 112) * vid.scale;
    }
}

static qboolean
Touch_InControl(int control, float x, float y)
{
    float cx, cy, radius = (controls[control].radius + 3) * vid.scale;

    Touch_ControlPosition(control, &cx, &cy);
    x = x * vid.width - cx;
    y = y * vid.height - cy;
    return x * x + y * y <= radius * radius;
}

static void
Touch_RunPosition(float * x, float * y)
{
    *x = stick.origin_x * vid.width;
    *y = max(safe_top * vid.height + 22 * vid.scale,
        stick.origin_y * vid.height - 96 * vid.scale);
}

static qboolean
Touch_InRunTarget(float x, float y)
{
    float cx, cy, radius = 21 * vid.scale;

    if ((stick.origin_y - y) * vid.height < 70 * vid.scale)
        return false;

    Touch_RunPosition(&cx, &cy);
    x = x * vid.width - cx;
    y = y * vid.height - cy;
    return x * x + y * y <= radius * radius;
}

static void
Touch_SetUse(qboolean active)
{
    if (active == use_held)
        return;

    use_held = active;

    Cbuf_AddText(active ? "+use -2\n" : "-use -2\n");
}

static void
Touch_SetSprint(qboolean active)
{
    if (active == sprinting)
        return;

    sprinting = active;
    Cbuf_AddText(active ? "impulse 23\n" : "impulse 24\n");
}

void
Touch_Clear(void)
{
    int i;

    for (i = 0; i < TOUCH_CONTROLS; ++i)
        Touch_ReleaseControl(i);
    auto_running  = false;
    stance_action = 0;
    Touch_SetSprint(false);
    Touch_SetUse(false);
    memset(&equipment_finger, 0, sizeof(equipment_finger));
    equipment_slot = -1;
    memset(&stick, 0, sizeof(stick));
    memset(&camera, 0, sizeof(camera));
    memset(&menu_finger, 0, sizeof(menu_finger));
    memset(top_fingers, 0, sizeof(top_fingers));
    memset(&use_finger, 0, sizeof(use_finger));
    look_x      = look_y = 0;
    menu_button = -1;
    Menu_MouseButton(0, 0, false);
}

void
Touch_SetSafeTop(float inset)
{
    safe_top = CLAMP(0, inset, 1);
}

static qboolean
Touch_InTopButton(int button, float x, float y)
{
    float top = safe_top * vid.height;

    return fabsf(x * vid.width - (vid.width * 0.5f + (button - TOUCH_PAUSE) * 36 * vid.scale)) <= 16 * vid.scale &&
           y * vid.height >= top && y * vid.height < top + 24 * vid.scale;
}

static qboolean
Touch_InUseButton(float x, float y)
{
    float center_y = vid.height - 42 * vid.scale;

    return cl.stats[STAT_HEALTH] > 0 &&
           fabsf(x * vid.width - vid.width * 0.5f) <= 44 * vid.scale &&
           fabsf(y * vid.height - center_y) <= 16 * vid.scale;
}

static qboolean
Touch_ButtonContains(menu_button_t * button, int x, int y)
{
    return button->enabled &&
           ((x >= button->x && x < button->x + button->width &&
           y >= button->y && y < button->y + button->height) ||
           (button->is_slider && x >= button->slider_x && x <= button->slider_x + button->slider_width &&
           y >= button->slider_y && y < button->slider_y + button->slider_height));
}

static void
Touch_Menu(long long id, touch_event_t event, float x, float y)
{
    int px = x * vid.width, py = y * vid.height;

    if (event == TOUCH_DOWN && !menu_finger.active) {
        menu_finger.active = true;
        menu_finger.id     = id;
        Menu_MouseMove(px, py);
        menu_button = current_menu.cursor;
        if (menu_button < 0 || menu_button >= MAX_MENU_BUTTONS ||
          !Touch_ButtonContains(&current_menu.button[menu_button], px, py))
            menu_button = -1;
        else
            Menu_MouseButton(px, py, true);
    }
    if (!menu_finger.active || menu_finger.id != id)
        return;

    if (event == TOUCH_MOVE)
        Menu_MouseMove(px, py);
    if (event == TOUCH_UP) {
        qboolean slider = Menu_MouseButton(px, py, false);
        int button      = menu_button;
        menu_finger.active = false;
        menu_button        = -1;
        if (!slider && button >= 0 && current_menu.cursor == button &&
          Touch_ButtonContains(&current_menu.button[button], px, py))
            Menu_ButtonPress();
    }
}

static qboolean
Touch_TopButtonEvent(long long id, touch_event_t event, float x, float y)
{
    touch_finger_t * finger;
    int i;

    for (i = 0; i < TOUCH_TOP_BUTTONS; ++i) {
        finger = &top_fingers[i];
        if (event == TOUCH_DOWN && Touch_InTopButton(i, x, y) && !finger->active) {
            finger->active = true;
            finger->id     = id;
        }
        if (finger->active && finger->id == id) {
            if (event == TOUCH_UP) {
                qboolean activate = Touch_InTopButton(i, x, y);
                finger->active = false;
                if (activate) {
                    if (i == TOUCH_SCORES)
                        Cbuf_AddText("togglescores\n");
                    else {
                        Touch_Clear();
                        if (i == TOUCH_PAUSE)
                            Menu_Pause_Set();
                        else
                            Cbuf_AddText("messagemode\n");
                    }
                }
            }
            return true;
        }
    }

    return false;
}

static qboolean
Touch_EquipmentEvent(long long id, touch_event_t event, float x, float y)
{
    if (cl.equipment_open || equipment_finger.active) {
        int slot = HUD_EquipmentTouchSlot(x * vid.width, y * vid.height);
        if (event == TOUCH_DOWN && !equipment_finger.active) {
            equipment_finger.active = true;
            equipment_finger.id     = id;
            equipment_slot = slot;
        }
        if (equipment_finger.active && equipment_finger.id == id) {
            if (slot >= 0)
                cl.equipment_highlight = slot;
            if (event == TOUCH_UP) {
                equipment_finger.active = false;
                if (slot < 0 && equipment_slot == -1)
                    cl.equipment_open = false;
                else if (slot == equipment_slot)
                    CL_EquipmentSelect(slot);
            }
        }
        return true;
    }
    if (event == TOUCH_DOWN && HUD_EquipmentTouchIcon(x * vid.width, y * vid.height)) {
        Touch_Clear();
        CL_EquipmentToggle();

        equipment_finger.active = true;
        equipment_finger.id     = id;
        equipment_slot = -2;
        return true;
    }

    return false;
}

static qboolean
Touch_UseEvent(long long id, touch_event_t event, float x, float y)
{
    if (event == TOUCH_DOWN && Touch_InUseButton(x, y) && !use_finger.active) {
        use_finger.active = true;
        use_finger.id     = id;
        Touch_SetUse(true);
    }
    if (use_finger.active && use_finger.id == id) {
        if (event == TOUCH_UP) {
            use_finger.active = false;
            Touch_SetUse(false);
        } else if (!Touch_InUseButton(x, y))
            Touch_SetUse(false);
        return true;
    }

    return false;
}

static qboolean
Touch_ControlEvent(long long id, touch_event_t event, float x, float y)
{
    touch_finger_t * finger;
    int i;

    for (i = 0; i < TOUCH_CONTROLS; ++i) {
        finger = &control_fingers[i];
        if (event == TOUCH_DOWN && cl.stats[STAT_HEALTH] > 0 && Touch_InControl(i, x, y)) {
            if (finger->active || (i == TOUCH_EQUIPMENT && !CL_EquipmentCanSelect(CL_EquipmentSelectedSlot())))
                return true;

            finger->active = true;
            finger->id     = id;
            finger->x      = x;
            finger->y      = y;
            if (i == TOUCH_FIRE)
                fire_pressed = true;
            if (i == TOUCH_STANCE) {
                stance_started = Sys_FloatTime();
                stance_held    = false;
            }
            if (i == TOUCH_FIRE || i == TOUCH_ADS || i == TOUCH_EQUIPMENT)
                auto_running = false;
            Cbuf_AddText(controls[i].down);
        }
        if (finger->active && finger->id == id) {
            if (event == TOUCH_UP) {
                if (Touch_InControl(i, x, y)) {
                    if (i == TOUCH_STANCE && !stance_held)
                        stance_action = Sys_FloatTime() - stance_started >= HOLD_BIND_TIME ? 32 : 31;
                }
                Touch_ReleaseControl(i);
            } else if (i == TOUCH_FIRE) {
                look_x   += x - finger->x;
                look_y   += y - finger->y;
                finger->x = x;
                finger->y = y;
            } else if (!Touch_InControl(i, x, y))
                Touch_ReleaseControl(i);
            return true;
        }
    }

    return false;
}

void
Touch_Event(long long id, touch_event_t event, float x, float y)
{
    touch_finger_t * finger;

    if (event != TOUCH_DOWN && IN_GetActiveDevice() != IN_DEVICE_TOUCH)
        return;
    IN_SetActiveDevice(IN_DEVICE_TOUCH);
    Menu_SetInputDevice(IN_DEVICE_TOUCH);
    if (key_dest == key_message || key_dest == key_console) {
        if (event == TOUCH_UP) {
            Touch_Clear();
            if (key_dest == key_console)
                Con_ToggleConsole_f();
            else {
                Key_Event(K_ESCAPE, true);
                Key_Event(K_ESCAPE, false);
            }
        }
        return;
    }
    if (LoadingScreen_IsWaiting()) {
        Touch_Clear();
        if (event == TOUCH_DOWN) {
            LoadingScreen_Key(K_ENTER, true);
            LoadingScreen_Key(K_ENTER, false);
        }
        return;
    }
    if (key_dest == key_menu || key_dest == key_menu_pause) {
        Touch_Menu(id, event, x, y);
        return;
    }
    if (key_dest != key_game || cl.paused || cls.signon != SIGNONS)
        return;

    if (Touch_TopButtonEvent(id, event, x, y))
        return;

    if (cl.viewentity != cl.playerentity) {
        if (event == TOUCH_DOWN && Touch_InUseButton(x, y))
            cl.spectator_buttons |= 1;
        return;
    }

    if (Touch_EquipmentEvent(id, event, x, y) || Touch_UseEvent(id, event, x, y) || Touch_ControlEvent(id, event, x, y))
        return;

    finger = stick.active && stick.id == id ? &stick :
      camera.active && camera.id == id ? &camera : NULL;
    if (event == TOUCH_DOWN && !finger) {
        finger = x < 0.5f ? &stick : &camera;
        if (finger->active)
            return;

        if (finger == &stick)
            auto_running = false;
        finger->active   = true;
        finger->id       = id;
        finger->origin_x = finger->x = x;
        finger->origin_y = finger->y = y;
    }
    if (!finger)
        return;

    if (event == TOUCH_UP) {
        if (finger == &stick) {
            auto_running = cl.stats[STAT_HEALTH] > 0 && Touch_InRunTarget(x, y);
            if (!auto_running)
                Touch_SetSprint(false);
        }
        finger->active = false;
        return;
    }
    if (finger == &camera) {
        look_x += x - finger->x;
        look_y += y - finger->y;
    }
    finger->x = x;
    finger->y = y;
}

static void
Touch_Stick(float * x, float * y)
{
    float radius = 36 * vid.scale;
    float length;

    *x     = stick.active ? (stick.x - stick.origin_x) * vid.width / radius : 0;
    *y     = stick.active ? (stick.origin_y - stick.y) * vid.height / radius : 0;
    length = sqrtf(*x * *x + *y * *y);
    if (length > 1) {
        *x /= length;
        *y /= length;
    }
}

void
Touch_Move(usercmd_t * cmd)
{
    float x, y, zoom = cl.stats[STAT_ZOOM] == 2 ? 0.25f : cl.stats[STAT_ZOOM] == 1 ? 0.5f : 1;
    float yaw = cl.viewangles[YAW] * (M_PI / 180);
    float forward_velocity = cl.velocity[0] * cosf(yaw) + cl.velocity[1] * sinf(yaw);

    if (control_fingers[TOUCH_STANCE].active && !stance_held &&
      Sys_FloatTime() - stance_started >= HOLD_BIND_TIME)
    {
        stance_action = 32;
        stance_held   = true;
    }
    if (cl.stats[STAT_HEALTH] <= 0 || cl.stats[STAT_ZOOM] == 1 || cl.stats[STAT_ZOOM] == 2 || cl.equipment_open)
        auto_running = false;
    Touch_Stick(&x, &y);
    if (auto_running) {
        x = 0;
        y = 1;
    }

    Touch_SetSprint((stick.active || auto_running) && x * x + y * y >= (sprinting ? 0.81f : 0.9025f) &&
      y > 0 && forward_velocity > 1 && cl.stats[STAT_ZOOM] != 1 && cl.stats[STAT_ZOOM] != 2);
    cmd->sidemove    = x * cl_sidespeed;
    cmd->forwardmove = y * (y >= 0 ? cl_forwardspeed : cl_backspeed);
    if (stance_action) {
        Cbuf_AddText(stance_action == 32 ? "impulse 32\n" : "impulse 31\n");
        stance_action = 0;
        auto_running  = false;
    }
    if (look_x || look_y) {
        float speed = sensitivity.value * zoom * 0.1f / vid.scale;
        cl.viewangles[YAW]   -= look_x * vid.width * speed;
        cl.viewangles[PITCH] += look_y * vid.height * speed * (IN_LookInverted() ? -1 : 1);
        cl.viewangles[PITCH]  = CLAMP(-70, cl.viewangles[PITCH], 80);
        look_x = look_y = 0;
    }
}

static void
Touch_DrawDisc(float x, float y, float radius, byte shade, byte alpha)
{
    hyena_colored_vertex_t vertices[33] = { 0 };
    unsigned short indices[96];
    int i;

    for (i = 0; i < 33; ++i) {
        float angle = (i - 1) * (2 * M_PI / 32);
        vertices[i].xyz[0]   = x + (i ? cosf(angle) * radius : 0);
        vertices[i].xyz[1]   = y + (i ? sinf(angle) * radius : 0);
        vertices[i].color[0] = vertices[i].color[1] = vertices[i].color[2] = shade;
        vertices[i].color[3] = alpha;
    }
    for (i = 0; i < 32; ++i) {
        indices[i * 3]     = 0;
        indices[i * 3 + 1] = i + 1;
        indices[i * 3 + 2] = (i + 1) % 32 + 1;
    }
    Hyena_DrawIndexedTriangles(vertices, 33, indices, 96, false);
}

static void
Touch_DrawGlyph(const char * name, float x, float y, float size, qboolean active, int alpha)
{
    char path[MAX_QPATH], identifier[64];
    image_t glyph;

    snprintf(path, sizeof(path), "gfx/touch_glyphs/%s", name);
    snprintf(identifier, sizeof(identifier), "touch_%s", name);
    glyph = Image_LoadImageWithIdentifier(path, identifier, IMAGE_PNG, HYE_FILTER_NEAREST, true, false);
    Draw_ColoredStretchPic(x - size / 2, y - size / 2, glyph, size, size,
      255, 255, active ? 0 : 255, alpha);
}

static void
Touch_DrawStick(void)
{
    float x, y, run_x, run_y;
    float radius = 36 * vid.scale;
    qboolean run_target;

    if (!stick.active)
        return;

    Touch_Stick(&x, &y);
    Draw_Flush();
    Hyena_DisableCapability(HYE_ALPHA_TEST);
    Hyena_EnableCapability(HYE_BLEND);
    Hyena_SetBlendFunction(HYE_SRC_ALPHA, HYE_ONE_MINUS_SRC_ALPHA);
    run_target = Touch_InRunTarget(stick.x, stick.y);
    Touch_RunPosition(&run_x, &run_y);
    Touch_DrawDisc(run_x, run_y, 18 * vid.scale, 0, run_target ? 180 : 110);
    Touch_DrawDisc(stick.origin_x * vid.width, stick.origin_y * vid.height, radius, 255, 45);
    Touch_DrawDisc(stick.origin_x * vid.width + x * radius, stick.origin_y * vid.height - y * radius, 16 * vid.scale,
      255, 130);
    Hyena_DisableCapability(HYE_BLEND);
    Hyena_EnableCapability(HYE_ALPHA_TEST);
    Touch_DrawGlyph("sprint", run_x, run_y, 26 * vid.scale, run_target, run_target ? 255 : 215);
}

void
Touch_Draw(void)
{
    float x, y;
    int i;

    if (key_dest != key_game || cl.paused || cls.signon != SIGNONS) {
        qboolean active = stick.active || camera.active || use_finger.active || equipment_finger.active || auto_running;
        for (i = 0; i < TOUCH_TOP_BUTTONS; ++i)
            active |= top_fingers[i].active;
        for (i = 0; i < TOUCH_CONTROLS; ++i)
            active |= control_fingers[i].active;
        if (active)
            Touch_Clear();
        return;
    }
    if (IN_GetActiveDevice() != IN_DEVICE_TOUCH)
        return;

    for (i = 0; i < TOUCH_TOP_BUTTONS; ++i) {
        int cx  = vid.width / 2 + (i - TOUCH_PAUSE) * 36 * vid.scale;
        int top = safe_top * vid.height + 3 * vid.scale;
        Draw_FillByColor(cx - 10 * vid.scale, top, 20 * vid.scale, 16 * vid.scale,
          0, 0, 0, top_fingers[i].active ? 160 : 95);
        if (i == TOUCH_PAUSE) {
            Draw_FillByColor(cx - 4 * vid.scale, top + 4 * vid.scale, 2 * vid.scale, 8 * vid.scale, 255, 255, 255, 210);
            Draw_FillByColor(cx + 2 * vid.scale, top + 4 * vid.scale, 2 * vid.scale, 8 * vid.scale, 255, 255, 255, 210);
        } else {
            Touch_DrawGlyph(i == TOUCH_CHAT ? "chat" : "score", cx, top + 8 * vid.scale,
              14 * vid.scale, top_fingers[i].active, 210);
        }
    }
    if (cl.equipment_open)
        return;

    if (cl.stats[STAT_HEALTH] <= 0) {
        auto_running = false;
        Touch_SetUse(false);
        for (i = 0; i < TOUCH_CONTROLS; ++i)
            Touch_ReleaseControl(i);
    } else {
        qboolean contextual = cl.viewentity != cl.playerentity || HUD_HasUsePrompt();
        int width  = (contextual || use_held ? 80 : 70) * vid.scale;
        int height = (contextual || use_held ? 24 : 20) * vid.scale;
        int cx = vid.width / 2, cy = vid.height - 42 * vid.scale;
        int alpha = use_held ? 255 : contextual ? 230 : 125;
        Draw_FillByColor(cx - width / 2, cy - height / 2, width, height, 0, 0, 0,
          use_held ? 165 : contextual ? 125 : 70);
        Touch_DrawGlyph("interact", cx, cy, 20 * vid.scale, use_held, alpha);

        if (cl.viewentity != cl.playerentity)
            return;
    }
    if (cl.stats[STAT_HEALTH] > 0) {
        Draw_Flush();
        Hyena_DisableCapability(HYE_ALPHA_TEST);
        Hyena_EnableCapability(HYE_BLEND);
        Hyena_SetBlendFunction(HYE_SRC_ALPHA, HYE_ONE_MINUS_SRC_ALPHA);
        for (i = 0; i < TOUCH_CONTROLS; ++i) {
            Touch_ControlPosition(i, &x, &y);
            Touch_DrawDisc(x, y, controls[i].radius * vid.scale, 0, control_fingers[i].active ? 180 : 110);
        }
        if (cl.stats[STAT_EQUIPMENT] & EQUIPMENT_SUPPORTED)
            Touch_DrawDisc(vid.width - 27 * vid.scale, vid.height - 42 * vid.scale, 18 * vid.scale, 0, 110);
        Hyena_DisableCapability(HYE_BLEND);
        Hyena_EnableCapability(HYE_ALPHA_TEST);
        for (i = 0; i < TOUCH_CONTROLS; ++i) {
            qboolean active = control_fingers[i].active ||
              (i == TOUCH_ADS && (cl.stats[STAT_ZOOM] == 1 || cl.stats[STAT_ZOOM] == 2));
            Touch_ControlPosition(i, &x, &y);
            Touch_DrawGlyph(controls[i].glyph, x, y, (i == TOUCH_FIRE ? 40 : 20) * vid.scale,
              active, active ? 255 : 215);
        }
        if (cl.stats[STAT_EQUIPMENT] & EQUIPMENT_SUPPORTED) {
            int cx = vid.width - 27 * vid.scale;
            int cy = vid.height - 42 * vid.scale;
            HUD_DrawEquipmentBlood(cx, cy, 215);
            HUD_DrawEquipmentItem(cx, cy, 28 * vid.scale, CL_EquipmentSelectedSlot(), 215);
        }
    }
    Touch_DrawStick();
}


#endif /* ifdef PLATFORM_SUPPORTS_TOUCH */
