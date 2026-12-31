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
#include "../net_adhoc.h"
#ifdef MENU_COOPERATIVE
#include "../coop_room.h"
#endif

//=============================================================================
/* MAIN MENU */
qboolean in_submenu;

void Menu_Solo(void) { menu_is_solo = true; Menu_StockMaps_Set(); }
void Menu_Quit(void) { key_dest = key_console; Host_Quit_f(); }
void Menu_EnterSubMenu(void) { Menu_ResetMenuButtons(); in_submenu = true; }
void Menu_ExitSubMenu(void) { in_submenu = false; Menu_ResetMenuButtons(); }

/*
===============
Menu_Main_Set
===============
*/
void Menu_Main_Set (void)
{
	loadingScreen = 0;
	loadscreeninit = false;

	Menu_ResetMenuButtons();
	Menu_SetSound(MENU_SND_ENTER);
	if (key_dest != key_menu) {
		Cbuf_AddText("cd playstring tensioned_by_the_damned 1\n");
	}

	key_dest = key_menu;
	m_previous_state = 0;
	m_state = m_main;
	loadingScreen = 0;
}

#ifdef MENU_COOPERATIVE
#ifdef PLATFORM_KEYBOARD_OSK
void Con_OSK_f (char *input, char *output, int outlen);
void Con_SetOSKActive (qboolean active);
void Con_DrawOSK (void);
#endif

static char coop_name[MAX_SCOREBOARDNAME];
static qboolean coop_edit_name;
static size_t coop_name_cursor;
static qboolean coop_adhoc;
enum { COOP_ROOMS_PER_PAGE = 3 };

static int coop_room_offset;
static char *coop_network_error;
static enum
{
	COOP_NETWORK_IDLE,
	COOP_NETWORK_HOST,
	COOP_NETWORK_BROWSE,
	COOP_NETWORK_REFRESH
} coop_network_pending;

static void Menu_CoopState (int state)
{
	Menu_ResetMenuButtons ();
	key_dest = key_menu;
	m_state = state;
}

static void Menu_Cooperative_Set (void)
{
#ifdef NET_ASYNC_INFRASTRUCTURE
	UDP_CancelInfrastructure ();
#endif
	coop_network_pending = COOP_NETWORK_IDLE;
	Menu_CoopState (m_cooperative);
}

static void Menu_CoopFinishName (void)
{
#ifdef PLATFORM_SDL
	IN_EndNameTextInput ();
#endif
	coop_edit_name = false;
}

static void Menu_CoopSaveName (void)
{
	size_t start, end, i;

	for (i = 0; coop_name[i]; i++)
	{
		if ((unsigned char)coop_name[i] < ' ' || coop_name[i] == 127 || coop_name[i] == '"' || coop_name[i] == ';')
			coop_name[i] = ' ';
	}

	for (start = 0; coop_name[start] == ' '; start++)
		;
	for (end = i; end > start && coop_name[end - 1] == ' '; end--)
		;
	coop_name[end] = 0;

	if (end > start)
		Cvar_Set ("_cl_name", coop_name + start);
	Menu_CoopFinishName ();
}

static void Menu_CoopEditName (void)
{
	if (coop_edit_name)
	{
#ifdef PLATFORM_SDL
		if (IN_GetActiveDevice () == IN_DEVICE_TOUCH)
			IN_BeginNameTextInput ();
#endif
		return;
	}

	Q_strncpyz (coop_name, cl_name.string, sizeof(coop_name));
	coop_name_cursor = strlen (coop_name);
	coop_edit_name = true;

#ifdef PLATFORM_KEYBOARD_OSK
	Con_OSK_f (coop_name, coop_name, sizeof(coop_name) - 1);
	Con_SetOSKActive (true);
#elif defined(PLATFORM_SDL)
	if (IN_GetActiveDevice () == IN_DEVICE_TOUCH)
		IN_BeginNameTextInput ();
#endif
}

#ifdef PLATFORM_KEYBOARD_OSK
void Menu_CoopNameOSKClosed (qboolean accepted)
{
	if (m_state != m_cooperative || !coop_edit_name)
		return;

	if (accepted)
		Menu_CoopSaveName ();
	else
		Menu_CoopFinishName ();
}
#endif

#ifdef PLATFORM_SDL
void Menu_CoopNameText (const char *text)
{
	while (*text)
	{
		if ((unsigned char)*text >= ' ' && (unsigned char)*text < 127)
			Menu_CoopNameKey (*text);
		text++;
	}
}
#endif

qboolean Menu_CoopNameKey (int key)
{
	size_t length;

	if (m_state != m_cooperative || !coop_edit_name)
		return false;

	length = strlen (coop_name);

	if (key == K_ENTER || key == MENU_KEY_CONFIRM)
		Menu_CoopSaveName ();
	else if (key == K_ESCAPE || key == MENU_KEY_BACK)
		Menu_CoopFinishName ();
	else if (key == K_UPARROW || key == K_DOWNARROW || key == K_DPAD_UP || key == K_DPAD_DOWN)
	{
		Menu_CoopSaveName ();
		return false;
	}
	else if (key == K_HOME)
		coop_name_cursor = 0;
	else if (key == K_END)
		coop_name_cursor = length;
	else if (key == K_LEFTARROW && coop_name_cursor > 0)
		coop_name_cursor--;
	else if (key == K_RIGHTARROW && coop_name_cursor < length)
		coop_name_cursor++;
	else if ((key == 8 || key == 127) && coop_name_cursor > 0)
	{
		memmove (coop_name + coop_name_cursor - 1, coop_name + coop_name_cursor, length - coop_name_cursor + 1);
		coop_name_cursor--;
	}
	else if (key == K_DELETE && coop_name_cursor < length)
		memmove (coop_name + coop_name_cursor, coop_name + coop_name_cursor + 1, length - coop_name_cursor);
	else
	{
		if (key == K_SPACE)
			key = ' ';
		if (key >= ' ' && key < 127 && key != '"' && key != ';' && length < sizeof(coop_name) - 1)
		{
			memmove (coop_name + coop_name_cursor + 1, coop_name + coop_name_cursor, length - coop_name_cursor + 1);
			coop_name[coop_name_cursor++] = key;
		}
	}

	return true;
}

static void Menu_CoopDrawName (void)
{
	const int x = 159, y = 42;
	int width = MIN(196, (int)(UI_Width() / vid.scale) - x - 12);
	size_t start = 0, caret;
	char name[MAX_SCOREBOARDNAME];
	char visible[MAX_SCOREBOARDNAME];
	char prefix[MAX_SCOREBOARDNAME];
	int caret_x;

	if (width < 18)
		return;

	Q_strncpyz (name, coop_edit_name ? coop_name : cl_name.string, sizeof(name));
	caret = coop_edit_name ? coop_name_cursor : strlen (name);
	memcpy (prefix, name, caret);
	prefix[caret] = 0;
	while (prefix[start] && getTextWidth (prefix + start, vid.scale) > UI_W(width - 12))
		start++;

	snprintf (visible, sizeof(visible), "%s", name + start);
	while (visible[0] && getTextWidth (visible, vid.scale) > UI_W(width - 10))
		visible[strlen (visible) - 1] = 0;

	UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
	Menu_DrawFill (x, y, width, 14, 65, 65, 65, 255);
	Menu_DrawFill (x + 1, y + 1, width - 2, 12, 0, 0, 0, 255);
	Menu_DrawString (x + 5, y + 3, visible, 255, 255, 255, 255, vid.scale, 0);

	if (coop_edit_name || current_menu.cursor == 0)
	{
		caret_x = UI_X(x + 5) + getTextWidth (prefix + start, vid.scale);
		Draw_FillByColor (caret_x, UI_Y(y + 3), UI_W(1), UI_H(_CHAR_HEIGHT), 255, 64, 64, 255);
	}

	current_menu.button[0].width = UI_X(x + width);
}

void Menu_CoopNetwork_Set (void)
{
	NET_RoomClose ();
#ifdef NET_ASYNC_INFRASTRUCTURE
	UDP_CancelInfrastructure ();
#endif
#ifdef NET_ADHOC_BEACONS
	NET_AdhocLeave ();
#endif
	coop_network_pending = COOP_NETWORK_IDLE;
	coop_network_error = NULL;
	Menu_CoopState (m_adhoc);
}

#ifdef NET_SUPPORTS_ADHOC
static void Menu_CoopAdhoc (void)
{
	if (coop_edit_name)
		Menu_CoopSaveName ();
	coop_adhoc = true;
	Menu_CoopNetwork_Set ();
}

#endif

static void Menu_CoopLAN (void)
{
	if (coop_edit_name)
		Menu_CoopSaveName ();
	coop_adhoc = false;
	Menu_CoopNetwork_Set ();
}

void Menu_CoopHostCommands (void)
{
	char room[40];

	snprintf (room, sizeof(room), "%.31s's Game", cl_name.string);
	Cvar_Set ("hostname", room);
	Cbuf_AddText ("maxplayers 8\nlisten 1\n");
}

#ifdef NET_ADHOC_RECONNECT_ON_SCAN
static void Menu_CoopReconnectSearch (void)
{
	int status = NET_SetAdhoc (true, false);

	if (!status)
	{
		coop_network_pending = COOP_NETWORK_REFRESH;
		coop_network_error = "Reconnecting wireless...";
		return;
	}

	coop_network_pending = COOP_NETWORK_IDLE;
	if (status < 0)
		coop_network_error = "Could not reconnect local wireless.";
	else
		coop_network_error = NET_RoomSearch () ? NULL : NET_RoomError ();
}
#endif

static void Menu_CoopRefresh (void)
{
	if (NET_RoomSearching () || coop_network_pending == COOP_NETWORK_REFRESH)
		return;

	coop_room_offset = 0;
	coop_network_error = NULL;
	Menu_ResetMenuButtons ();
#ifdef NET_ADHOC_BEACONS
	if (coop_adhoc)
	{
		if (!NET_AdhocScan ())
			coop_network_error = NET_AdhocError ("Local wireless scan failed.");
		return;
	}
#endif
	if (NET_RoomSearch ())
		return;

#ifdef NET_ADHOC_RECONNECT_ON_SCAN
	if (coop_adhoc)
	{
		Menu_CoopReconnectSearch ();
		return;
	}
#endif
	coop_network_error = NET_RoomError ();
}

static void Menu_CoopPrepare (qboolean hosting)
{
#ifdef NET_SUPPORTS_ADHOC
	int status = NET_SetAdhoc (coop_adhoc, hosting);

	if (status <= 0)
	{
		coop_network_pending = status == 0 ? (hosting ? COOP_NETWORK_HOST : COOP_NETWORK_BROWSE) : COOP_NETWORK_IDLE;
		coop_network_error = status == 0 ? "Connecting wireless..." : "Could not start wireless.";
#ifdef NET_ASYNC_INFRASTRUCTURE
		if (status < 0)
			coop_network_error = coop_adhoc ? NET_AdhocError (coop_network_error) : UDP_InfrastructureError (coop_network_error);
#endif
		return;
	}
#endif
	coop_network_pending = COOP_NETWORK_IDLE;
	coop_network_error = NULL;

	if (hosting)
	{
		if (!NET_RoomOpen ())
		{
			coop_network_error = NET_RoomError ();
			return;
		}
		menu_is_solo = false;
		Menu_StockMaps_Set ();
	}
	else
	{
		Menu_CoopState (m_coop_join);
		Menu_CoopRefresh ();
	}
}

static void Menu_CoopHost (void)
{
	Menu_CoopPrepare (true);
}

static void Menu_CoopBrowse (void)
{
	Menu_CoopPrepare (false);
}

static qboolean Menu_CoopRoomFull (const hostcache_t *room)
{
	return room->users >= room->maxusers || (room->room.state == COOP_LISTING_MATCH && room->users + room->room.bots >= MAX_SQUAD_PLAYERS);
}

static void Menu_CoopJoin (void)
{
	int room = coop_room_offset + current_menu.cursor;

	if (room >= hostCacheCount || Menu_CoopRoomFull (&hostcache[room]))
		return;

#ifdef NET_ADHOC_BEACONS
	if (coop_adhoc && !NET_AdhocJoin (room))
	{
		coop_network_error = NET_AdhocError ("Could not join the wireless group.");
		return;
	}
#endif

	if (hostcache[room].room.state != COOP_LISTING_LOBBY)
	{
		if (!NET_RoomConnect (&hostcache[room]))
		{
			Menu_CoopRefresh ();
			coop_network_error = "Could not connect to the match.";
		}
		return;
	}

	if (NET_RoomJoin (&hostcache[room]))
	{
		menu_is_solo = false;
		Menu_CoopState (m_coop_wait);
	}
	else
		coop_network_error = NET_RoomError ();
}

static void Menu_CoopExit (void)
{
	if (coop_edit_name)
		Menu_CoopSaveName ();
	Menu_Main_Set ();
}

static void Menu_CoopNextRooms (void)
{
	coop_room_offset += COOP_ROOMS_PER_PAGE;
	if (coop_room_offset >= hostCacheCount)
		coop_room_offset = 0;
	Menu_ResetMenuButtons ();
}

void Menu_Cooperative_Draw (void)
{
	int button = 0;

	Menu_DrawCustomBackground (true);
	Menu_DrawTitle ("COOPERATIVE", MENU_COLOR_WHITE);
	Menu_DrawMapPanel ();

	Menu_DrawButton (1, button++, "PLAYER NAME", coop_edit_name ? "Enter to save. Escape to cancel." : "Edit the name shown in-game.", Menu_CoopEditName);
	Menu_CoopDrawName ();
#ifdef NET_SUPPORTS_ADHOC
	Menu_DrawButton (2, button++, "AD-HOC", "Play over local wireless.", Menu_CoopAdhoc);
#endif
	Menu_DrawButton (button + 1, button, "WI-FI LAN", "Play on the same network.", Menu_CoopLAN);
	button++;
	Menu_DrawButton (-1, button, "BACK", "Return to Main Menu.", Menu_CoopExit);

#ifdef PLATFORM_KEYBOARD_OSK
	Con_DrawOSK ();
#endif
}

void Menu_CoopNetwork_Draw (void)
{
	if (coop_network_pending)
	{
		Menu_CoopPrepare (coop_network_pending == COOP_NETWORK_HOST);
		if (m_state != m_adhoc)
			return;
	}

	Menu_DrawCustomBackground (true);
	Menu_DrawTitle (coop_adhoc ? "AD-HOC" : "WI-FI LAN", MENU_COLOR_WHITE);
	Menu_DrawMapPanel ();

	Menu_DrawButton (1, 0, "HOST GAME", coop_network_error ? coop_network_error : "Choose a map and game settings.", Menu_CoopHost);
	Menu_DrawButton (2, 1, "JOIN GAME", coop_network_error ? coop_network_error : "Find games on the network.", Menu_CoopBrowse);
	Menu_DrawButton (-1, 2, "BACK", "Return to Cooperative.", Menu_Cooperative_Set);
}

static void Menu_CoopListText (int x, int y, int width, const char *text, int tone)
{
	char line[128];
	size_t length;

	snprintf (line, sizeof(line), "%s", text);
	length = strlen (line);
	while (length && getTextWidth(line, vid.scale) > UI_W(width))
		line[--length] = 0;

	Menu_DrawString (x, y, line, tone, tone, tone, 255, vid.scale, 0);
}

void Menu_CoopJoin_Draw (void)
{
	int i, button = 0;
	int end;
	int details_x = 159;
	int details_width = (int)(UI_Width() / vid.scale) - details_x - 8;
	static char names[COOP_ROOMS_PER_PAGE][sizeof(hostcache[0].name)];
	char status[64], population[64];
	const coop_room_listing_t *listing;
	hostcache_t *room;
	int row, y;
	size_t length;
	char *error;

#ifdef NET_ADHOC_RECONNECT_ON_SCAN
	if (coop_network_pending == COOP_NETWORK_REFRESH)
		Menu_CoopReconnectSearch ();
#endif

	error = coop_network_error ? coop_network_error : NET_RoomError ();
	Menu_DrawCustomBackground (true);
	Menu_DrawTitle ("JOIN GAME", MENU_COLOR_WHITE);
	Menu_DrawMapPanel ();

	end = MIN(hostCacheCount, coop_room_offset + COOP_ROOMS_PER_PAGE);
	for (i = coop_room_offset; i < end; i++)
	{
		room = &hostcache[i];
		listing = &room->room;
		row = 1 + button * 3;
		y = 30 + row * 15;

		snprintf (names[button], sizeof(names[0]), "%s", room->name);
		length = strlen (names[button]);
		while (length && getTextWidth(names[button], vid.scale) > UI_W(130))
			names[button][--length] = 0;

		if (listing->state == COOP_LISTING_MATCH)
			snprintf (status, sizeof(status), "Round %i  /  %s", NET_RoomListingRound(listing), Menu_DifficultyName(listing->difficulty));
		else
			snprintf (status, sizeof(status), "Lobby  /  %s", Menu_DifficultyName(listing->difficulty));
		snprintf (population, sizeof(population), "%i/%i players + %i %s", room->users, room->maxusers, listing->bots, listing->bots == 1 ? "bot" : "bots");

		Menu_DrawButton (row, button, names[button], Menu_CoopRoomFull(room) ? "Game is full." : listing->state == COOP_LISTING_MATCH ? "Join the match." : "Join the lobby.", Menu_CoopJoin);
		current_menu.button[button].width = UI_X(details_x + details_width);
		current_menu.button[button].height = UI_H(36);
		button++;

		UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
		Menu_CoopListText (details_x, y - 3, details_width, listing->map_title, 255);
		Menu_CoopListText (details_x, y + 6, details_width, Menu_GameModeName(listing->gamemode), 210);
		Menu_CoopListText (details_x, y + 15, details_width, status, 210);
		Menu_CoopListText (details_x, y + 24, details_width, population, 210);
	}

	if (coop_network_pending == COOP_NETWORK_REFRESH)
		Menu_DrawGreyButton (1, "RECONNECTING");
	else if (!hostCacheCount)
		Menu_DrawGreyButton (1, NET_RoomSearching () ? "SEARCHING" : error ? error : "NO GAMES FOUND");
	if (hostCacheCount > COOP_ROOMS_PER_PAGE)
		Menu_DrawButton (-3, button++, coop_room_offset + COOP_ROOMS_PER_PAGE < hostCacheCount ? "NEXT PAGE" : "FIRST PAGE", "", Menu_CoopNextRooms);
	Menu_DrawButton (-2, button++, "REFRESH", error ? error : "Search for games again.", Menu_CoopRefresh);
	Menu_DrawButton (-1, button++, "BACK", "Return to Host Game and Join Game.", Menu_CoopNetwork_Set);
}

void Menu_CoopLaunchFailed (char *error)
{
	LoadingScreen_Finish ();
	SCR_EndLoadingPlaque ();
	Menu_CoopNetwork_Set ();
	coop_network_error = error;
}

void Menu_CoopConnectedLobby (qboolean hosting, char *map)
{
	menu_is_solo = false;

	if (hosting)
	{
		current_selected_bsp = map;
		Menu_Lobby_Set ();
	}
	else
		Menu_CoopState (m_coop_wait);
}

static void Menu_CoopLeave (void)
{
	if (cls.state == ca_connected)
		CL_Disconnect_f ();
	Menu_CoopNetwork_Set ();
}

qboolean Menu_CoopBack (void)
{
	switch (m_state)
	{
	case m_stockmaps:
		if (menu_is_solo)
			return false;
		Menu_CoopNetwork_Set ();
		return true;
	case m_custommaps:
		if (menu_is_solo)
			return false;
		Menu_StockMaps_Set ();
		return true;
	case m_lobby:
		if (menu_is_solo)
			return false;
		Menu_Lobby_SetBack ();
		return true;
	case m_cooperative:
		Menu_CoopExit ();
		return true;
	case m_adhoc:
		Menu_Cooperative_Set ();
		return true;
	case m_coop_wait:
		Menu_CoopLeave ();
		return true;
	case m_coop_join:
		Menu_CoopNetwork_Set ();
		return true;
	default:
		return false;
	}
}

void Menu_CoopWait_Draw (void)
{
	const coop_room_info_t *info = NET_RoomInfo ();
	char *error = NET_RoomError ();
	float countdown = NET_RoomCountdown ();

	if (!NET_RoomWaiting ())
	{
		Menu_CoopNetwork_Set ();
		coop_network_error = error ? error : "The host left the game.";
		return;
	}

	Menu_DrawCustomBackground (true);
	Menu_DrawTitle ("PRE-GAME", MENU_COLOR_WHITE);
	Menu_DrawMapPanel ();
	Menu_DrawGreyButton (1, "WAITING FOR HOST");

	if (info && info->map[0])
		Menu_DrawLobbyInfo (info->map, info->settings[COOP_SETTING_MODE], info->settings[COOP_SETTING_DIFFICULTY], info->settings[COOP_SETTING_START_ROUND], info->settings[COOP_SETTING_MAGIC], info->settings[COOP_SETTING_HEADSHOTS], info->settings[COOP_SETTING_FAST_ROUNDS], info->settings[COOP_SETTING_HORDE_SIZE], countdown);
	else
	{
		UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
		Menu_DrawLobbyPlayers (160, big_bar_height + small_bar_height + 6, UI_Width() / vid.scale - 170, 0);
	}
	Menu_Lobby_CountdownSound (countdown);
	Menu_DrawButton (3, 0, "LEAVE", "Leave the lobby.", Menu_CoopLeave);
}

#endif

/*
===============
Menu_Main_Draw
===============
*/
void Menu_Main_Draw (void)
{
	// Background
	Menu_DrawCustomBackground (true);

	// Header
	Menu_DrawTitle ("MAIN MENU", MENU_COLOR_WHITE);

	// Version String
	Menu_DrawBuildDate();

	if (!in_submenu) {
		int button = 0;

		Menu_DrawButton(1, button++, "SOLO", "Play Solo.", Menu_Solo);
#ifdef MENU_COOPERATIVE
		Menu_DrawButton (2, button++, "COOPERATIVE", "Play with other players.", Menu_Cooperative_Set);
#else
		Menu_DrawGreyButton (2, "COOPERATIVE");
#endif

		Menu_DrawDivider(3);

		Menu_DrawButton(3, button++, "CONFIGURATION", "Tweak Game Related Options", Menu_Configuration_Set);
		Menu_DrawButton(4, button++, "CHARACTER BIOS", "View Character Bios", Menu_Bios_Set);

		Menu_DrawDivider(5);

		Menu_DrawButton(5, button++, "CREDITS", "NZ:P Team + Special Thanks", Menu_Credits_Set);

		Menu_DrawDivider(6);

		Menu_DrawButton(6, button++, "QUIT GAME", "Return to Home Screen", Menu_EnterSubMenu);

		Menu_DrawSocialBadge (1, MENU_SOC_YOUTUBE);
		Menu_DrawSocialBadge (2, MENU_SOC_BLUESKY);
		Menu_DrawSocialBadge (3, MENU_SOC_PATREON);
		Menu_DrawSocialBadge (4, MENU_SOC_DOCS);
	} else {
		Menu_DrawGreyButton(1, "SOLO");
		Menu_DrawGreyButton(2, "COOPERATIVE");
		Menu_DrawDivider(3);
		Menu_DrawGreyButton(3, "CONFIGURATION");
		Menu_DrawGreyButton(4, "CHARACTER BIOS");
		Menu_DrawDivider(5);
		Menu_DrawGreyButton(5, "CREDITS");
		Menu_DrawDivider(6);
		Menu_DrawGreyButton(6, "QUIT GAME");

		Menu_DrawSocialBadge (1, MENU_SOC_YOUTUBE);
		Menu_DrawSocialBadge (2, MENU_SOC_BLUESKY);
		Menu_DrawSocialBadge (3, MENU_SOC_PATREON);
		Menu_DrawSocialBadge (4, MENU_SOC_DOCS);

		// Draw Sub Menu
    	Menu_DrawSubMenu("Are you sure you want to quit?", "You will lose any progress that you have made.");

		Menu_DrawButton (7, 0, "GET ME OUTTA HERE!", "", Menu_Quit);
		Menu_DrawButton (8, 1, "I WILL PERSEVERE", "", Menu_ExitSubMenu);
	}
}
