/*
Copyright (C) 1996-1997 Id Software, Inc.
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

void Menu_Main_Draw(void);
#ifdef MENU_COOPERATIVE
void Menu_Cooperative_Draw (void);
void Menu_CoopNetwork_Draw (void);
void Menu_CoopJoin_Draw (void);
#endif
void Menu_Pause_Draw(void);
void Menu_Main_Draw(void);
void Menu_StockMaps_Draw(void);
void Menu_Video_Draw(void);
void Menu_Credits_Draw(void);
void Menu_Bios_Draw(void);
void Menu_GameOptions_Draw(void);
void Menu_CustomMaps_Draw(void);
void Menu_Lobby_Draw(void);
void Menu_GameSettings_Draw (void);
void Menu_Configuration_Draw (void);
#ifndef DISABLE_ASSET_CACHE
void Menu_Storage_Draw(void);
#endif
void Menu_Video_Draw (void);
void Menu_Audio_Draw (void);
void Menu_Controls_Draw (void);
#ifdef PLATFORM_HAS_PRES_SENS_INPUTS
void Menu_Pressure_Draw(void);
#endif
#ifdef PLATFORM_SUPPORTS_GYRO
void Menu_Gyro_Draw (void);
#endif
void Menu_Bindings_Draw (void);
void Menu_Accessibility_Draw (void);

menu_t			current_menu;
menu_button_t	current_menu_buttons[MAX_MENU_BUTTONS];

// Menu time keeping
float 			menu_time;
image_t			menu_background;
float			menu_changetime;
float			menu_starttime;

// Constant menu images
image_t			menu_bk;
image_t			menu_social;
image_t			menu_badges;
image_t 		menu_portraits[3];

char*			game_build_date;

qboolean		m_recursiveDraw;

qboolean 		loading_init;

// Current menu state
int 			m_state;
// Previous menu state
int				m_previous_state;

//=============================================================================
/* Menu Subsystem */

void Menu_ResetMenuButtons (void)
{
	for (int i = 0; i < MAX_MENU_BUTTONS; i++) {
		current_menu_buttons[i] = (menu_button_t){ 
			.enabled = false,
			.index = -1,
			.name = "",
			.on_activate = NULL 
		};
	}

	current_menu = (menu_t) {
		.button = current_menu_buttons,
		.cursor = 0,
		.slider_pressed = 0
	};
}

char *loading_string;
void Menu_DrawInitLoadScreen (void)
{
	if (loading_init == true) {
		loading_string = "please wait...";

		Menu_DrawFill (0, 0, vid.width, vid.width, 0, 0, 0, 255);

		Menu_DrawString (0, STD_UI_HEIGHT/2, loading_string, 255, 255, 255, 255, vid.scale*2, 0);
	}
}

void Menu_SetVersionString (void)
{
#ifndef PLATFORM_GAMEFILES_IN_PAK
	// Snag the game version
	long length;
	FILE* f = fopen(va("%s/version.txt", com_gamedir), "rb");
	game_build_date = "version.txt not found.";

	if (f) {
		if (fseek (f, 0, SEEK_END) == 0 && (length = ftell (f)) >= 0 &&
		    fseek (f, 0, SEEK_SET) == 0) {
			char *version = malloc((size_t)length + 1);

			if (version) {
				size_t bytes_read = fread(version, 1, (size_t)length, f);
				version[bytes_read] = '\0';
				strip_newline(version);
				game_build_date = version;
			}
		}
		
		fclose (f);
	}
#else

	FILE *f = NULL;
	char version_text_path[32];
	int length = COM_FOpenFile("version.txt", &f);
	if (length != -1) {
		char line[32];
		game_build_date = malloc(sizeof(line));

		if (game_build_date) {
			while (fgets(line, sizeof(line), f) != NULL) {
				strip_newline (line);
				game_build_date = line;
			}
		}
		fclose(f);
	} else {
		game_build_date = "version.txt not found.";
	}

#endif
}

void Menu_Init (void)
{
	loading_string = malloc(16*(sizeof(char)));
	loading_init = true;

	Menu_InitUI();
	Menu_ResetMenuButtons();

	Menu_SetVersionString();

	// TODO - Achievements WIP
	//Menu_Achievements_Set();
	Menu_CustomMaps_MapFinder();
	Menu_InitStockMaps();

	menu_changetime = 0;
	loading_init = false;

	Cmd_AddCommand ("togglemenu", Menu_ToggleMenu_f);
}


void Menu_Draw (void)
{
	if (loading_init == true) {
		Menu_DrawInitLoadScreen();
	}

	if (m_state == m_none || (key_dest != key_menu && key_dest != key_menu_pause)) {
		return;
	}

	if (key_dest == key_menu && !Menu_PreparePics ())
	{
		scr_copyeverything = 1;
		scr_fullupdate = 0;
		Draw_FillByColor (0, 0, vid.width, vid.height, 0, 0, 0, 255);
		return;
	}
	
	if (!m_recursiveDraw)
	{
		scr_copyeverything = 1;

		if (scr_con_current)
		{
			Draw_ConsoleBackground (vid.height);
			VID_UnlockBuffer ();
			S_ExtraUpdate ();
			VID_LockBuffer ();
		} else {
			Draw_FadeScreen ();
		}

		scr_fullupdate = 0;
	} else {
		m_recursiveDraw = false;
	}

	if (key_dest == key_menu) {
		menu_time = Sys_FloatTime ();

		// Menu Background Changing
		// no reason to run this in pause menu or in-game
		if (menu_time > menu_changetime) {
			menu_background = Menu_PickBackground();
			menu_changetime = menu_time + 7;
			menu_starttime = menu_time;
		}
	}

	switch (m_state)
	{
	case m_none:
		break;

	case m_pause:
		Menu_Pause_Draw();
		break;

	case m_main:
		Menu_Main_Draw ();
		break;

#ifdef MENU_COOPERATIVE
	case m_cooperative:
		Menu_Cooperative_Draw ();
		break;

	case m_adhoc:
		Menu_CoopNetwork_Draw ();
		break;

	case m_coop_join:
		Menu_CoopJoin_Draw ();
		break;

	case m_coop_wait:
		Menu_CoopWait_Draw ();
		break;
#endif

	case m_stockmaps:
		Menu_StockMaps_Draw ();
		break;

	case m_custommaps:
		Menu_CustomMaps_Draw ();
		return;

	case m_lobby:
		Menu_Lobby_Draw ();
		break;

	case m_gamesettings:
		Menu_GameSettings_Draw ();
		break;

	case m_configuration:
		Menu_Configuration_Draw ();
		break;

	case m_video:
		Menu_Video_Draw ();
		break;

	case m_audio:
		Menu_Audio_Draw ();
		break;

	case m_controls:
		Menu_Controls_Draw ();
		break;

#ifdef PLATFORM_SUPPORTS_GYRO
	case m_gyro:
		Menu_Gyro_Draw ();
		break;
#endif

#ifdef PLATFORM_HAS_PRES_SENS_INPUTS
	case m_pressure:
		Menu_Pressure_Draw();
		break;
#endif

	case m_bindings:
		Menu_Bindings_Draw ();
		break;

#ifndef DISABLE_ASSET_CACHE
	case m_storage:
		Menu_Storage_Draw();
		break;
#endif

	case m_accessibility:
		Menu_Accessibility_Draw ();
		break;

	case m_credits:
		Menu_Credits_Draw ();
		break;

	case m_bios:
		Menu_Bios_Draw ();
		break;

	default:
		Con_Printf("Cannot identify menu for case %d\n", m_state);
	}

	VID_UnlockBuffer ();
	S_ExtraUpdate ();
	VID_LockBuffer ();
}

/*
================
Menu_ToggleMenu_f
================
*/
void Menu_ToggleMenu_f (void)
{
	if (LoadingScreen_IsActive () && !menu_is_solo && key_dest == key_game)
		return;

	if (key_dest == key_menu_pause)
	{
		Menu_KeyInput (K_ESCAPE);
		return;
	}

	if (key_dest == key_menu) {
		if ((m_state == m_stockmaps || m_state == m_custommaps) && Menu_LobbyReturnFromMaps ())
			return;
#ifdef MENU_COOPERATIVE
		if (Menu_CoopBack ())
			return;
#endif
		if (m_state != m_main && m_state != m_pause) {
			Menu_Main_Set ();
			return;
		}
		key_dest = key_game;
		m_state = m_none;
		return;
	}
	if (key_dest == key_console) {
		Con_ToggleConsole_f ();
	} else if (cls.state == ca_connected && !cls.demoplayback) {
		Menu_Pause_Set();
	} else {
		Menu_Main_Set ();
	}
}
