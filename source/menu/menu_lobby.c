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
#ifdef MENU_COOPERATIVE
#include "../coop_room.h"
#include "../net_adhoc.h"
#endif

//=============================================================================
/* LOBBY MENU */

int             support_gamesettings;

float           menu_lobby_countdown = 0;
float           menu_lobby_last;

char*			gamemode;
char*			difficulty;
char			startround[8];
char*			magic;
char*			headshotonly;
char*			fastrounds;
char			hordesize[8];

char *Menu_GameModeName (int mode)
{
    static char *names[] = {"CLASSIC", "GRIEF", "GUN GAME", "HARDCORE", "WILD WEST", "STICKS & STONES", "FEVER"};

    if (mode < 0 || mode >= (int)(sizeof(names) / sizeof(names[0])))
        return "Unknown";
    return names[mode];
}

char *Menu_DifficultyName (int difficulty)
{
    static char *names[] = {"NORMAL", "EASY", "HARD", "NIGHTMARE"};

    if (difficulty < 0 || difficulty >= (int)(sizeof(names) / sizeof(names[0])))
        return "Unknown";
    return names[difficulty];
}

void Menu_Lobby_SetStrings (void)
{
    int round_value;
#ifdef MENU_COOPERATIVE
    char bot_count[8];
    const char *values[COOP_SETTING_COUNT];
#endif

    gamemode = Menu_GameModeName (sv_gamemode.value);
    difficulty = Menu_DifficultyName (sv_difficulty.value);

    round_value = (int)sv_startround.value;
    if (round_value == 0)
        round_value = 1;
    snprintf (startround, sizeof(startround), "%i", round_value);

    if ((int)sv_magic.value == 1) { 
        magic = "ENABLED";
    } else {
        magic = "DISABLED";
    }
    
    if ((int)sv_headshotonly.value == 1) {
        headshotonly = "ENABLED";
    } else {
        headshotonly = "DISABLED";
    }

    if ((int)sv_fastrounds.value == 1) {
        fastrounds = "ENABLED";
    } else {
        fastrounds = "DISABLED";
    }

    snprintf (hordesize, sizeof(hordesize), "%i", (int)sv_maxai.value);

#ifdef MENU_COOPERATIVE
    if (!menu_is_solo) {
        snprintf (bot_count, sizeof(bot_count), "%i", CLAMP(0, (int)sv_botcount.value, MAX_SQUAD_PLAYERS - 1));
        values[COOP_SETTING_MODE] = gamemode;
        values[COOP_SETTING_DIFFICULTY] = difficulty;
        values[COOP_SETTING_START_ROUND] = startround;
        values[COOP_SETTING_MAGIC] = magic;
        values[COOP_SETTING_HEADSHOTS] = headshotonly;
        values[COOP_SETTING_HORDE_SIZE] = hordesize;
        values[COOP_SETTING_FAST_ROUNDS] = fastrounds;
        values[COOP_SETTING_BOTS] = bot_count;
        NET_RoomSetSettings (values);
    }
#endif
}

void Menu_Lobby_StopCountdown (void)
{
    Menu_ResetMenuButtons();
    menu_lobby_countdown = 0;
    menu_lobby_last = 0;
#ifdef MENU_COOPERATIVE
    if (!menu_is_solo)
        NET_RoomCancelCountdown ();
#endif
}

void Menu_Lobby_CountdownSound (float remaining)
{
    int seconds = (int)ceilf(remaining);

    if (seconds > 0 && seconds != menu_lobby_last)
        Menu_SetSound (MENU_SND_BEEP);
    menu_lobby_last = seconds;
}

void Menu_Lobby_SetCountdown (void)
{
    Menu_ResetMenuButtons();
    Menu_SetSound(MENU_SND_ENTER);

#ifdef MENU_COOPERATIVE
    if (!menu_is_solo) {
        NET_RoomStart ();
        return;
    }
#endif

    if (menu_lobby_countdown == 0) {
        menu_lobby_countdown = Sys_FloatTime() + 6;
        menu_lobby_last = 0;
    } else {
        Menu_Lobby_StopCountdown();
    } 
}

static qboolean lobby_changing_map;

qboolean Menu_LobbyReturnFromMaps (void)
{
    if (!lobby_changing_map)
        return false;

    Menu_Lobby_Set ();
    return true;
}

static void Menu_Lobby_ChangeMap (void)
{
    Menu_Lobby_StopCountdown();
    lobby_changing_map = true;
#ifdef MENU_COOPERATIVE
    if (!menu_is_solo && !NET_RoomInLobby ())
        NET_RoomSetMap ("");
#endif

    if (Menu_IsStockMap(current_selected_bsp)) {
        Menu_StockMaps_Set();
    } else {
        Menu_CustomMaps_Set();
    }
}

void Menu_Lobby_SetBack (void)
{
    Menu_Lobby_StopCountdown();
#ifdef MENU_COOPERATIVE
    if (!menu_is_solo) {
        if (cls.state == ca_connected)
            CL_Disconnect_f ();
        Menu_CoopNetwork_Set ();
        return;
    }
#endif
    Menu_Main_Set ();
}

void Menu_Lobby_Set (void)
{
    lobby_changing_map = false;
    Menu_ResetMenuButtons();

    Menu_Lobby_SetStrings();
#ifdef MENU_COOPERATIVE
    if (!menu_is_solo)
        NET_RoomSetMap (current_selected_bsp);
#endif

    support_gamesettings = Menu_UserMapSupportsGameSettings(current_selected_bsp);

    key_dest = key_menu;
    if (m_state == m_stockmaps || m_state == m_custommaps) {
        m_previous_state = m_state;
    }
	m_state = m_lobby;
}

void Menu_SoloReturnToLobby (const char *map)
{
    static char lobby_map[MAX_QPATH];

    Q_strlcpy (lobby_map, map, sizeof(lobby_map));
    CL_Disconnect_f ();
    menu_is_solo = true;
    current_selected_bsp = lobby_map;
    Menu_Lobby_StopCountdown ();
    Menu_Lobby_Set ();
}

void Menu_Lobby_Draw (void)
{
    float lobby_delta = menu_lobby_countdown ? menu_lobby_countdown - (float)Sys_FloatTime() : 0;

#ifdef MENU_COOPERATIVE
    if (!menu_is_solo)
        lobby_delta = NET_RoomCountdown ();
#endif

    // Background
	Menu_DrawCustomBackground (true);
    // Title
    Menu_DrawTitle("PRE-GAME", MENU_COLOR_WHITE);
    // Map panel makes the background darker
    Menu_DrawMapPanel();

    if (lobby_delta <= 0) {
#ifdef MENU_COOPERATIVE
        char *error = NET_RoomError ();
        Menu_DrawButton (1, 0, "START GAME", error ? error : "Face the Horde!", Menu_Lobby_SetCountdown);
#else
        Menu_DrawButton (1, 0, "START GAME", "Face the Horde!", Menu_Lobby_SetCountdown);
#endif
    } else {
        Menu_DrawButton (1, 0, "CANCEL", "..Take it back!", Menu_Lobby_StopCountdown);
    }

    if (lobby_delta > 0) {
        Menu_DrawGreyButton (2, "CHANGE MAP");
        Menu_DrawGreyButton (3, "GAME SETTINGS");
    } else {
        Menu_DrawButton (2, 1, "CHANGE MAP", "Choose a different map.", Menu_Lobby_ChangeMap);
        if (support_gamesettings)
            Menu_DrawButton (3, 2, "GAME SETTINGS", "Adjust Gameplay Options.", Menu_GameSettings_Set);
        else
            Menu_DrawGreyButton (3, "GAME SETTINGS");
    }

    Menu_DrawButton (4, 3, "BACK", "Leave the lobby.", Menu_Lobby_SetBack);

    Menu_DrawLobbyInfo (current_selected_bsp, gamemode, difficulty, startround, magic, headshotonly, fastrounds, hordesize, lobby_delta);

    Menu_Lobby_CountdownSound (lobby_delta);
    if (menu_is_solo && lobby_delta <= 0 && menu_lobby_countdown != 0) {
        // Start a match!
        Menu_LoadMap(current_selected_bsp);
        Menu_Lobby_StopCountdown();
    }
}
