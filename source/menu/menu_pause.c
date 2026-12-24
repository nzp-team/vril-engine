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
/* PAUSE MENU */

// Waypoint saving in pause screen
extern cvar_t 	waypoint_mode;
int 			menu_paus_submenu;

enum {
	PAUSE_MENU_NONE,
	PAUSE_MENU_RESTART,
	PAUSE_MENU_EXIT
};

void Menu_Resume (void)
{
	if (!cl.paused)
		Music_Resume ();

	key_dest = key_game;
	m_state = m_none;
	m_previous_state = m_state;
}

void Menu_Configuration (void)
{
	Menu_Configuration_Set ();
	key_dest = key_menu_pause;
}

static void Menu_Pause_ConfirmRestart (void)
{
	menu_paus_submenu = PAUSE_MENU_RESTART;
	Menu_ResetMenuButtons ();
}

static void Menu_Pause_ConfirmExit (void)
{
	menu_paus_submenu = PAUSE_MENU_EXIT;
	Menu_ResetMenuButtons ();
}

static void Menu_Pause_Yes (void)
{
	if (menu_paus_submenu == PAUSE_MENU_RESTART)
	{
		Menu_Resume ();
		SV_RestartServer ();
	}
	else if (sv.active)
	{
		Menu_Resume ();
		Cbuf_AddText ("gameover\n");
	}
	else
		Menu_ExitMap ();

	menu_paus_submenu = PAUSE_MENU_NONE;
}

static void Menu_Pause_No (void)
{
	Menu_Pause_Set ();
}

/*
===============
Menu_Pause_Set
===============
*/
void Menu_Pause_Set (void)
{
	Menu_ResetMenuButtons ();
	if (sv.active && (svs.maxclients == 1 || cl.pause_allowed))
	{
		S_StopAllSounds (true);
		Music_Pause ();
	}
	Menu_SetSound(MENU_SND_ENTER);

	menu_paus_submenu = PAUSE_MENU_NONE;
	loadingScreen = 0;
	loadscreeninit = false;
	key_dest = key_menu_pause;
	m_state = m_pause;
	m_previous_state = m_state;
}

/*
===============
Menu_Pause_Draw
===============
*/
void Menu_Pause_Draw (void)
{
	int row = 1;
	int button = 0;
	qboolean paused = cl.paused || (sv.active && (svs.maxclients == 1 || cl.pause_allowed));

	Menu_DrawCustomBackground (true);
	Menu_DrawTitle (paused ? "PAUSED" : "GAME MENU", MENU_COLOR_WHITE);

	if (menu_paus_submenu == PAUSE_MENU_NONE)
	{
		Menu_DrawButton (row++, button++, "RESUME CARNAGE", "Return to Game.", Menu_Resume);
		if (sv.active)
			Menu_DrawButton (row++, button++, "RESTART LEVEL", "Tough luck? Give things another go.", Menu_Pause_ConfirmRestart);
		Menu_DrawButton (row++, button++, "OPTIONS", "Tweak Game related Options.", Menu_Configuration);
		Menu_DrawButton (row, button, sv.active ? "END GAME" : "LEAVE GAME", sv.active ? "End the current match." : "Return to Main Menu.", Menu_Pause_ConfirmExit);
	}
	else
	{
		Menu_DrawGreyButton (row++, "RESUME CARNAGE");
		if (sv.active)
			Menu_DrawGreyButton (row++, "RESTART LEVEL");
		Menu_DrawGreyButton (row++, "OPTIONS");
		Menu_DrawGreyButton (row, sv.active ? "END GAME" : "LEAVE GAME");

		if (menu_paus_submenu == PAUSE_MENU_RESTART)
			Menu_DrawSubMenu ("Are you sure you want to restart?", "You will lose any progress that you have made.");
		else
			Menu_DrawSubMenu ("Are you sure you want to quit?", "You will lose any progress that you have made.");

		Menu_DrawButton (7, 0, "GET ME OUTTA HERE!", "", Menu_Pause_Yes);
		Menu_DrawButton (8, 1, "I WILL PERSEVERE", "", Menu_Pause_No);
	}
}
