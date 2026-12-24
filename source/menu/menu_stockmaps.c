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
/* STOCK MAPS MENU */

#define STOCK_MAPS_PER_PAGE 6

static int stock_maps_page;

static void Menu_StockMaps_NextPage(void)
{
    stock_maps_page++;
    Menu_ResetMenuButtons();
}

static void Menu_StockMaps_PrevPage(void)
{
    stock_maps_page--;
    Menu_ResetMenuButtons();
}

void Menu_StockMaps_SetMap (void)
{
    int button = current_menu.cursor;
    int first = stock_maps_page * STOCK_MAPS_PER_PAGE;
    int end = min(first + STOCK_MAPS_PER_PAGE, num_stock_maps);

    for (int i = first; i < end; i++) {
        int index = stock_maps[i].array_index;
        if (index < 0)
            continue;
        if (button-- == 0) {
            Map_SetDefaultValues();
            current_selected_bsp = custom_maps[index].map_name;
            Menu_Lobby_Set();
            return;
        }
    }
}

void Menu_StockMaps_SetRandomMap (void)
{
    int i = (rand() % num_user_maps);

    Map_SetDefaultValues();
    current_selected_bsp = custom_maps[i].map_name;
    Menu_Lobby_Set();
}

void Menu_StockMaps_SetMainMenu (void)
{
    if (Menu_LobbyReturnFromMaps ())
        return;

#ifdef MENU_COOPERATIVE
    if (!menu_is_solo) {
        Menu_CoopNetwork_Set ();
        return;
    }
#endif
    Menu_Main_Set ();
}

/*
=======================
Menu_SinglePlayer_Set
=======================
*/
void Menu_StockMaps_Set (void)
{
    Menu_ResetMenuButtons();
    
    key_dest = key_menu;
    m_previous_state = m_main;
	m_state = m_stockmaps;
}

/*
=======================
Menu_SinglePlayer_Draw
=======================
*/
void Menu_StockMaps_Draw (void)
{
    char*   header_text;
    char*   back_text;

    // Background
	Menu_DrawCustomBackground(true);

    if (menu_is_solo) {
        header_text = "SELECT MAP: SOLO";
        back_text = "Return to Main Menu.";
    } else {
        header_text = "SELECT MAP: COOP";
        back_text = "Return to Create Game Menu.";
    }

    // Header
	Menu_DrawTitle(header_text, MENU_COLOR_WHITE);
    // Map panel makes the background darker
    Menu_DrawMapPanel();

    int button = 0;
    int first = stock_maps_page * STOCK_MAPS_PER_PAGE;
    int end = min(first + STOCK_MAPS_PER_PAGE, num_stock_maps);

    for (int i = first; i < end; i++) {
        int row = i - first + 1;
        int index = stock_maps[i].array_index;
        if (index >= 0)
            Menu_DrawMapButton(row, button++, index, stock_maps[i].category, Menu_StockMaps_SetMap);
        else
            Menu_DrawGreyButton(row, stock_maps[i].bsp_name);
    }

    Menu_DrawDivider(-5.5);

    if (end < num_stock_maps)
        Menu_DrawButton(-5, button++, "NEXT PAGE", "Advance to next Stock Map page.", Menu_StockMaps_NextPage);
    else
        Menu_DrawGreyButton(-5, "NEXT PAGE");

    if (stock_maps_page > 0)
        Menu_DrawButton(-4, button++, "PREVIOUS PAGE", "Return to last Stock Map page.", Menu_StockMaps_PrevPage);
    else
        Menu_DrawGreyButton(-4, "PREVIOUS PAGE");

    Menu_DrawButton(-3, button++, "USER MAPS", "View User-Created Maps.", Menu_CustomMaps_Set);
    if (num_user_maps)
        Menu_DrawButton(-2, button++, "RANDOM", "Feeling indecisive? Try rolling the dice.", Menu_StockMaps_SetRandomMap);
    else
        Menu_DrawGreyButton(-2, "RANDOM");

    Menu_DrawButton(-1, button, "BACK", back_text, Menu_StockMaps_SetMainMenu);
}
