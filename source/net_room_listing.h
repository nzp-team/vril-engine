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
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
*/

#pragma once

typedef struct
{
	char name[40];
	char map_title[MAX_QPATH];
	byte players;
	byte bots;
	byte capacity;
	byte difficulty;
	byte gamemode;
	byte state;
	byte round[2];
} coop_room_listing_t;

typedef enum
{
	COOP_SETTING_MODE,
	COOP_SETTING_DIFFICULTY,
	COOP_SETTING_START_ROUND,
	COOP_SETTING_MAGIC,
	COOP_SETTING_HEADSHOTS,
	COOP_SETTING_HORDE_SIZE,
	COOP_SETTING_FAST_ROUNDS,
	COOP_SETTING_BOTS,
	COOP_SETTING_COUNT
} coop_setting_t;

typedef struct
{
	char map[MAX_QPATH];
	char settings[COOP_SETTING_COUNT][20];
	char players[MAX_SQUAD_PLAYERS][MAX_SCOREBOARDNAME];
	byte countdown;
	byte platforms[MAX_SQUAD_PLAYERS];
} coop_room_info_t;
