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
#endif

qboolean		menu_is_solo;

int 			big_bar_height = 25;
int 			small_bar_height = 2;

int 			num_stock_maps;
char*			current_selected_bsp;

qboolean Menu_PreparePics (void)
{
	static qboolean loaded, loading;
	static unsigned int loaded_generation;
	unsigned int generation = Hyena_TextureGeneration ();

	if (loaded && loaded_generation == generation)
		return true;

	if (!loading)
	{
		loading = true;
		return false;
	}

	menu_bk 			= Image_LoadImage("gfx/menu/menu_background", IMAGE_TGA, 0, false, false);
	menu_social 		= Image_LoadImage("gfx/menu/social", IMAGE_TGA, 0, false, false);
	menu_badges 		= Image_LoadImage("gfx/menu/map_badges", IMAGE_TGA, 0, false, false);

	menu_portraits[0]	= Image_LoadImage("gfx/portraits/portrait_0", IMAGE_TGA, 0, false, false);
	menu_portraits[1] 	= Image_LoadImage("gfx/portraits/portrait_1", IMAGE_TGA, 0, false, false);
	menu_portraits[2] 	= Image_LoadImage("gfx/portraits/portrait_2", IMAGE_TGA, 0, false, false);

	Menu_Preload_Custom_Images ();
	menu_background = menu_bk;
	menu_changetime = 0;
	loaded_generation = generation;
	loaded = true;
	loading = false;
	return true;
}

image_t Menu_PickBackground (void)
{
	int choice, i;

	if (num_custom_images == 0)
		return menu_bk;

	choice = rand() % num_custom_images;
	for (i = 0; i < num_user_maps; i++) {
		if (menu_usermap_image[i] < 0)
			continue;
		if (choice-- == 0)
			return menu_usermap_image[i];
	}
	return menu_bk;
}

void Menu_InitStockMaps (void)
{
	num_stock_maps = sizeof(stock_maps)/sizeof(stock_maps[0]);

	for (int i = 0; i < num_stock_maps; i++) {
		stock_maps[i].array_index = -1;
		for (int j = 0; j < num_user_maps; j++) {
			if (!strcmp(stock_maps[i].bsp_name, custom_maps[j].map_name)) {
				stock_maps[i].array_index = j;
				break;
			}
			if (stock_maps[i].array_index < 0 && !Q_strcasecmp(stock_maps[i].bsp_name, custom_maps[j].map_name))
				stock_maps[i].array_index = j;
		}
	}
}

qboolean Menu_IsStockMap (char *bsp_name)
{
	for (int i = 0; i < num_stock_maps; i++) {
		int index = stock_maps[i].array_index;
		if (index >= 0 && !strcmp(custom_maps[index].map_name, bsp_name))
			return true;
	}

	return false;
}

int Menu_UserMapSupportsGameSettings (char *bsp_name)
{
	for (int i = 0; i < num_user_maps; i++) {
		if (!strcmp(bsp_name, custom_maps[i].map_name)) {
			return custom_maps[i].map_allow_game_settings;
		}
	}

	return 0;
}

int Menu_GetMapImage (const char *bsp_name)
{
	for (int i = 0; i < num_user_maps; i++) {
		if (custom_maps[i].map_use_thumbnail) {
			if (!strcmp(bsp_name, custom_maps[i].map_name)) {
				return menu_usermap_image[i];
			}
		}
	}

	return -1;
}

void Map_SetDefaultValues (void)
{
	Cvar_SetValue("sv_gamemode", 0);
	Cvar_SetValue("sv_difficulty", 0);
	Cvar_SetValue("sv_startround", 0);
	Cvar_SetValue("sv_magic", 1);
	Cvar_SetValue("sv_headshotonly", 0);
	Cvar_SetValue("sv_maxai", sv_maxai.value);
	Cvar_SetValue("sv_fastrounds", 0);
}

void Menu_LoadMap (char *selected_map)
{
	int i;
	char map_command[64];

	for (i = 0; i < num_user_maps; i++) {
		if (!strcmp(selected_map, custom_maps[i].map_name)) 
			break;
	}

	key_dest = key_game;
	if (sv.active) {
		Cbuf_AddText ("disconnect\n");
	}
#ifdef MENU_COOPERATIVE
	if (!menu_is_solo)
		Menu_CoopHostCommands ();
	else if (svs.maxclients > 1)
		Cbuf_AddText ("maxplayers 1\n");
#endif
	snprintf (map_command, sizeof(map_command), "map %s\n", selected_map);
	Cbuf_AddText (map_command);
	if (!LoadingScreen_IsActive ())
		LoadingScreen_Begin (selected_map, i < num_user_maps ? custom_maps[i].map_name_pretty : NULL, NULL, menu_is_solo);
}

void Menu_ExitMap (void)
{
	// Stop sounds (especially looping!)
	S_StopAllSounds (true);
	// Disconnect from server
	Cbuf_AddText("disconnect\n");
	// Unload textures
	Hyena_DestroyTextures();
	// Enter main menu
	Menu_Main_Set();
}

void Menu_SetOptionCvar (cvar_t option, char *option_string, int min_option_value, int max_option_value, float increment_amount)
{
	if (current_menu.slider_pressed != 0) {
		// set option value to be modified
		float current_option = option.value;
		// slider_pressed can be a value of
		// 1 or -1, determined by which
		// arrow key was pressed
		current_option = current_option + (current_menu.slider_pressed * increment_amount);

		if (current_option > max_option_value) {
			current_option = max_option_value;
		} else if (current_option < min_option_value) {
			current_option = min_option_value;
		}
		
		Cvar_SetValue (option_string, current_option);
		current_menu.slider_pressed = 0;
	}
}

void Menu_BuildMenuButtons (int button_index, char *button_name, void *on_activate)
{
	// Button is currently inactive,
	// so set its' attributes
	if (!current_menu.button[button_index].enabled) {
		current_menu.button[button_index].enabled = true;
		current_menu.button[button_index].index = button_index;
		current_menu.button[button_index].name = button_name;
		current_menu.button[button_index].on_activate = on_activate;
	} else {
		// This button is now disabled
		// right now this should never happen
		// unless menu state is undergoing a change
		return;
	}
}

void Menu_DrawFill (int x, int y, int width, int height, int r, int g, int b, int a)
{
	UI_Align (&x, &y);

	int x_value = UI_X(x);
	int y_value = UI_Y(y);

	if (current_frame.point_x != UI_ANCHOR_LEFT) {
		x_value = x;
	}
	if (current_frame.point_y != UI_ANCHOR_TOP) {
		y_value = y;
	}
	
	int width_value = UI_W(width);
	int height_value = UI_H(height);

	if (width == (int)vid.width && x == 0)
		x_value = 0;
	else if (current_frame.point_x == UI_ANCHOR_LEFT && x == 0) {
		width_value += UI_Offset();
		x_value = 0;
	}

	Draw_FillByColor (x_value, y_value, width_value, height_value, r, g, b, a);
}

void Menu_DrawString (int x, int y, char* string, int r, int g, int b, int a, float scale, int FLIP_TEXT_POS_START)
{
	UI_Align (&x, &y);

	int x_value = UI_X(x);
	int y_value = UI_Y(y);

	if (current_frame.point_x != UI_ANCHOR_LEFT) {
		x_value = x;
	} else if (current_frame.point_y != UI_ANCHOR_TOP) {
		y_value = y;
	}

	if (FLIP_TEXT_POS_START) {
		x_value = x_value - getTextWidth(string, scale);
	}

	Draw_ColoredString (x_value, y_value, string, r, g, b, a, scale);
}

void Menu_DrawStringCentered (int x, int y, char* text, int r, int g, int b, int a)
{
	UI_Align (&x, &y);
	if (current_frame.point_x == UI_ANCHOR_LEFT)
		x += UI_Offset();

	x = x - (getTextWidth(text, vid.scale)/2);

	Draw_ColoredString (x, y, text, r, g, b, a, vid.scale);
}

void Menu_DrawPic (int x, int y, int index, int width, int height)
{
	UI_Align (&x, &y);

	int x_value = UI_X((float)x);
	int y_value = UI_Y((float)y);
	int width_value = UI_W((float)width);
	int height_value = UI_H((float)height);

	if (current_frame.point_x != UI_ANCHOR_LEFT) {
		x_value = x;
	} else if (current_frame.point_y != UI_ANCHOR_TOP) {
		y_value = y;
	}

	Draw_StretchPic(x_value, y_value, index, width_value, height_value);
}

void Menu_DrawPicStretch (int x, int y, int index, int width, int height)
{
	UI_Align (&x, &y);
	if (current_frame.point_x == UI_ANCHOR_LEFT)
		x += UI_Offset();

	Draw_StretchPic(x, y, index, width, height);
}

void Menu_DrawSubPic (int x, int y, int pic, float s, float t, float s_coord_size, float t_coord_size, float scale, float r, float g , float b, float a)
{
	UI_Align (&x, &y);
	if (current_frame.point_x == UI_ANCHOR_LEFT)
		x += UI_Offset();

	if (pic >= 0) {
		Draw_SubPic(x, y, pic, s, t, s_coord_size, t_coord_size, scale, r, g, b, a);
	}
}

/*
======================
Menu_DrawDivider
======================
*/
void Menu_DrawDivider (float order)
{
	int y_factor = 15;
	int y_pos = 0;
	int x_length = 140;
	int y_length = 1;

	if (order < 0) {
		y_pos = big_bar_height + ((order*-1)*y_factor);
		UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_BOTTOM);
	} else {
		y_pos = 30 + (order*y_factor) - (_CHAR_HEIGHT/2);
		UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
	}

	Menu_DrawFill(0, y_pos, x_length, y_length, 130, 130, 130, 255);
}

void Menu_DrawSocialBadge (int order, int which)
{
	UI_SetAlignment (UI_ANCHOR_RIGHT, UI_ANCHOR_BOTTOM);

	int y_factor = 15;
	int y_pos = ((big_bar_height + small_bar_height) + 5) + (order*y_factor);
	int x_pos = 20;
	float coord_size = 0.5f;
	float scale = 0.25f*(vid.scale);
	float s = 0;
	float t = 0;

	switch (which) {
		case MENU_SOC_DOCS:
			s = 0;
			t = 0;
			break;

		case MENU_SOC_YOUTUBE:
			s = 0.5;
			t = 0;
			break;

		case MENU_SOC_BLUESKY:
			s = 0;
			t = 0.5;
			break;

		case MENU_SOC_PATREON:
			s = 0.5;
			t = 0.5;
			break;
	}

	Menu_DrawSubPic (x_pos, y_pos, menu_social, s, t, coord_size, coord_size, scale, 255, 255, 255, 255);
}

/*
======================
Menu_DrawTitle
======================
*/
void Menu_DrawTitle (char *title_name, int color)
{
	int x_pos = UI_Offset() + UI_Width()/64;
	int y_pos = 5 * vid.scale;

	switch (color) {
		case MENU_COLOR_WHITE:
			Draw_ColoredString (x_pos, y_pos, title_name, 255, 255, 255, 255, vid.scale*2);
			break;
		case MENU_COLOR_YELLOW:
			Draw_ColoredString (x_pos, y_pos, title_name, 255, 255, 0, 255, vid.scale*2);
			break;
	}
}

/*
======================
Menu_DrawSelectionBox
======================
*/
void Menu_DrawSelectionBox (int x_pos, int y_pos)
{
	int horizontal_border_height = 1;
	int vertical_border_width = 1;
	int border_height = (horizontal_border_height*2) + (_CHAR_HEIGHT);
	int border_width = 140 + vertical_border_width;

	// Draw selection box
	// Done in 4 parts
	if (current_frame.point_y == UI_ANCHOR_TOP) {
		// Back(ground)
		Menu_DrawFill (0, y_pos - horizontal_border_height*4, border_width, border_height + (horizontal_border_height*4), 0, 0, 0, 122);
		// Top
		Menu_DrawFill (0, y_pos - (horizontal_border_height*4), border_width, horizontal_border_height, 255, 0, 0, 255);
		// Bottom
		Menu_DrawFill (0, y_pos + border_height, border_width, horizontal_border_height, 255, 0, 0, 255);
		// Side
		Menu_DrawFill (border_width, y_pos - (horizontal_border_height*4), vertical_border_width, border_height + (horizontal_border_height*4) + 1, 255, 0, 0, 255);
	} else if (current_frame.point_y == UI_ANCHOR_BOTTOM) {
		// Back(ground)
		Menu_DrawFill (0, y_pos + horizontal_border_height*4, border_width, border_height + (horizontal_border_height*4), 0, 0, 0, 122);
		// Top
		Menu_DrawFill (0, y_pos + (horizontal_border_height*4), border_width, horizontal_border_height, 255, 0, 0, 255);
		// Bottom
		Menu_DrawFill (0, y_pos - border_height, border_width, horizontal_border_height, 255, 0, 0, 255);
		// Side
		Menu_DrawFill (border_width, y_pos + (horizontal_border_height*4), vertical_border_width, border_height + (horizontal_border_height*4), 255, 0, 0, 255);
	}
	
}

/*
======================
Menu_DrawMapBorder
======================
*/
void Menu_DrawMapBorder (int x_pos, int y_pos, int image_width, int image_height)
{
	int border_side_width = 2;

	// Top
	Menu_DrawFill (x_pos, y_pos, (image_width/vid.scale)+border_side_width, small_bar_height, 130, 130, 130, 255);
	// Left Side
	Menu_DrawFill (x_pos, y_pos, border_side_width, (image_height/vid.scale), 130, 130, 130, 255);
	// Right Side
	Menu_DrawFill (x_pos+(image_width/vid.scale), y_pos, border_side_width, (image_height/vid.scale), 130, 130, 130, 255);
	// Bottom
	if (current_frame.point_y == UI_ANCHOR_TOP) {
		Menu_DrawFill (x_pos, y_pos+(image_height/vid.scale), (image_width/vid.scale)+border_side_width, small_bar_height, 130, 130, 130, 255);
	} else if (current_frame.point_y == UI_ANCHOR_BOTTOM) {
		Menu_DrawFill (x_pos, y_pos-(image_height/vid.scale), (image_width/vid.scale)+border_side_width, small_bar_height, 130, 130, 130, 255);
	}
	
}


/*
======================
Menu_DrawMapPanel
======================
*/
void Menu_DrawMapPanel (void)
{
	int x_pos = 150;
	int y_pos = big_bar_height + small_bar_height;

	UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
	// Big box
	Draw_FillByColor(UI_X(x_pos), UI_Y(y_pos), vid.width - UI_X(x_pos), vid.height - UI_Y(y_pos) * 2, 0, 0, 0, 118);
	// Yellow bar
	Menu_DrawFill(x_pos, y_pos, 2, (vid.height - (y_pos*(vid.scale*2)))/vid.scale, 255, 255, 0, 200);
}

void Menu_DrawSubMenu (char *line_one, char *line_two)
{
	int y_pos = (vid.height/3)/vid.scale;

	UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
#ifndef MENU_DONT_DRAW_BACKGROUND_IMAGES
	// Dark red background
    Menu_DrawFill (0, 0, vid.width, vid.height, 255, 0, 0, 20);
#endif
    // Black background box
    Menu_DrawFill (0, y_pos, vid.width, 100, 0, 0, 0, 255);
    // Top yellow line
    Menu_DrawFill (0, y_pos-small_bar_height, vid.width, small_bar_height, 255, 255, 0, 255);
    // Bottom yellow line
    Menu_DrawFill (0, y_pos+100, vid.width, small_bar_height, 255, 255, 0, 255);

	y_pos = vid.height/3;

	UI_SetAlignment (UI_ANCHOR_CENTER, UI_ANCHOR_TOP);
	// Quit/Restart Text
    Menu_DrawStringCentered (0, y_pos + (_CHAR_HEIGHT*vid.scale), line_one, 255, 255, 255, 255);
    // Lose progress text
    Menu_DrawStringCentered (0, y_pos+((_CHAR_HEIGHT*2)*vid.scale), line_two, 255, 255, 255, 255);
}

void Menu_DrawCharacterPanel(char **description)
{
	int y_pos = 30;

	UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
#ifndef MENU_DONT_DRAW_BACKGROUND_IMAGES
	// Dark red background
    Menu_DrawFill (0, 0, vid.width, vid.height, 255, 0, 0, 20);
#endif
    // Black background box
    Menu_DrawFill (0, y_pos, vid.width, (vid.height/vid.scale) - 40, 0, 0, 0, 255);
    // Top yellow line
    Menu_DrawFill (0, y_pos-small_bar_height, vid.width, small_bar_height, 255, 255, 0, 255);
    // Bottom yellow line
    Menu_DrawFill (0, (vid.height/vid.scale) - 23, vid.width, small_bar_height, 255, 255, 0, 255);

	UI_SetAlignment (UI_ANCHOR_CENTER, UI_ANCHOR_TOP);

	for (int i = 0; i < 17; i++) {
		Menu_DrawStringCentered (0, (y_pos + (_CHAR_HEIGHT * (i + 3))) * vid.scale, description[i], 255, 255, 255, 255);
	}
}

/*
======================
Menu_DrawCustomBackground
======================
*/
void Menu_DrawCustomBackground (qboolean draw_images)
{
	UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);

#ifdef MENU_DONT_DRAW_BACKGROUND_IMAGES
	draw_images = false;
	Draw_FillByColor(0, 0, vid.width, vid.height, 0, 0, 255, 255);
#endif

	// Only draw background images if in active
	// menu and not in a game
	if (draw_images && key_dest != key_menu_pause) {
		float elapsed_background_time = menu_time - menu_starttime;
		
		Draw_MenuPanningPic(0, 0, menu_background, vid.width, vid.height, elapsed_background_time);
		Draw_FillByColor(0, 0, vid.width, vid.height, 0, 0, 0, 50);

		//
		// Fade new image in/out
		//
		float alphaf = 0;

		if (elapsed_background_time < 1.0f) {
			alphaf = 1.0f - sinf(elapsed_background_time * ((float)M_PI / 2));  // Opacity from 1 -> 0
		} else if (elapsed_background_time < 6.0f) {
			alphaf = 0.0f;
		} else if (elapsed_background_time < 7.0f) {
			alphaf = sinf((elapsed_background_time - 6.0f) * ((float)M_PI / 2));  // Opacity from 0 -> 1
		}

		if (alphaf < 0.0f) alphaf = 0.0f;
		if (alphaf > 1.0f) alphaf = 1.0f;

		float alpha = (alphaf * 255);

		Draw_FillByColor(0, 0, vid.width, vid.height, 0, 0, 0, alpha);
		Draw_FillByColor(0, 0, vid.width, vid.height, 0, 0, 0, 50);
	}

	// Top Bars
	Menu_DrawFill(0, 0, vid.width, big_bar_height, 0, 0, 0, 225);
	Menu_DrawFill(0, big_bar_height, vid.width, small_bar_height, 130, 130, 130, 255);

	UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_BOTTOM);
	// Bottom Bars
	Menu_DrawFill(0, big_bar_height, vid.width, big_bar_height, 0, 0, 0, 225);
	Menu_DrawFill(0, big_bar_height + small_bar_height, vid.width, small_bar_height, 130, 130, 130, 255);
}

static void Menu_DrawButtonState (int order, int button_index, char* button_name, char* button_summary, void *on_activate, qboolean disabled)
{
	if ((unsigned)button_index >= MAX_MENU_BUTTONS)
		Sys_Error("Menu_DrawButton: invalid button index %d", button_index);

	int y_factor = 15;
	int x_pos = 140;
	int y_pos = 0;

	if (order < 0) {
		y_pos = big_bar_height + ((order*-1)*y_factor);
		UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_BOTTOM);
	} else {
		y_pos = 30 + (order*y_factor);
		UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
	}

	// Button is currently inactive,
	// so set its' attributes
	if (!current_menu.button[button_index].enabled) {
		Menu_BuildMenuButtons (button_index, button_name, on_activate);
	}
	current_menu.button[button_index].on_activate = disabled ? NULL : on_activate;
	current_menu.button[button_index].x = 0;
	current_menu.button[button_index].width = UI_Offset() + UI_W(141);
	current_menu.button[button_index].height = UI_H(_CHAR_HEIGHT + 8);
	if (order < 0)
		current_menu.button[button_index].y = vid.height - UI_Y(y_pos + 4);
	else
		current_menu.button[button_index].y = UI_Y(y_pos - 4);

	if (disabled) {
		Menu_DrawGreyButton(order, button_name);
		return;
	}

	// Active menu buttons
	// Hovering over button
	if (Menu_IsButtonHovered(button_index)) {
		// Make button red and add a box around it

		// Draw selection box
		Menu_DrawSelectionBox (x_pos, y_pos);

		// Draw button string
		Menu_DrawString (x_pos, y_pos, button_name, 255, 0, 0, 255, vid.scale, UI_FLIPTEXTPOS);

		// Draw the bottom screen text for selected button 
		UI_SetAlignment (UI_ANCHOR_CENTER, UI_ANCHOR_BOTTOM);
		Menu_DrawStringCentered (0, big_bar_height + 4 - _CHAR_HEIGHT, button_summary, 255, 255, 255, 255);
	} else {
		// Not hovering over button
		if (order < 0) {
			UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_BOTTOM);
		} else {
			UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
		}
		Menu_DrawString (x_pos, y_pos, button_name, 255, 255, 255, 255, vid.scale, UI_FLIPTEXTPOS);
	}
}

/*
======================
Menu_DrawButton
======================
*/
void Menu_DrawButton (int order, int button_index, char* button_name, char* button_summary, void *on_activate)
{
	Menu_DrawButtonState(order, button_index, button_name, button_summary, on_activate, false);
}

void Menu_DrawDisabledButton(int order, int button_index, char *button_name)
{
	Menu_DrawButtonState(order, button_index, button_name, "", NULL, true);
}

/*
======================
Menu_DrawGreyButton
======================
*/
void Menu_DrawGreyButton (int order, char* button_name)
{
	int y_factor = 15;
	int x_pos = 140;
	int y_pos = 0;

	if (order < 0) {
		y_pos = big_bar_height + ((order*-1)*y_factor);
		UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_BOTTOM);
	} else {
		y_pos = 30 + (order*y_factor);
		UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
	}

	Menu_DrawString (x_pos, y_pos, button_name, 128, 128, 128, 255, vid.scale, UI_FLIPTEXTPOS);
}

/*
======================
Menu_DrawBioButton
======================
*/
void Menu_DrawBioButton (int order, int button_index, char* name, char* map, int portrait, vec2_t portrait_coords, void *on_activate)
{
	int image_width = (UI_Width()/3);

	int pic_region_center = (150 + (((UI_Width()-150)/2)+2));

	int x_pos = pic_region_center - ((image_width/vid.scale)/2);
	int y_pos = 40*vid.scale;

	// Draw the selectable button
	Menu_DrawButton (order, button_index, name, "", on_activate);

	if (Menu_IsButtonHovered(button_index)) {
		UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);

		image_t portrait_pic = menu_portraits[0];

		switch(portrait) {
			case 0: portrait_pic = menu_portraits[0]; break;
			case 1: portrait_pic = menu_portraits[1]; break;
			case 2: portrait_pic = menu_portraits[2]; break;
			default: break;
		}

		Menu_DrawSubPic(x_pos, y_pos, portrait_pic, portrait_coords[0], portrait_coords[1], 0.5f, 0.5f, 0.65f * vid.scale, 255, 255, 255, 255);

		// Draw Map
		UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_BOTTOM);
		Menu_DrawStringCentered (UI_Width()/2, 0 + (_CHAR_HEIGHT * 2), map, 255, 255, 0, 255);
	}
}

/*
======================
Menu_DrawMapButton
======================
*/
void Menu_DrawMapButton (int order, int button_index, int index, int map_category, void *on_activate)
{
	char *button_name;
	char *final_name;
	int desc_y_factor = 10*vid.scale;

	int image_width = (UI_Width()/3);
	int image_height = (vid.height/3);

	int map_region_center = (150 + (((UI_Width()-150)/2)+2));

	int x_pos = map_region_center - ((image_width/vid.scale)/2);
	int y_pos = 40*vid.scale;

	button_name = custom_maps[index].map_name_pretty;
	if (button_name == NULL) {
		button_name = custom_maps[index].map_name;
	}

	// Don't modify map_name_pretty memory location
	// create a copy for uppercase drawing
	final_name = malloc(strlen(button_name) + 1);
	if (!final_name)
		Sys_Error("Menu_DrawMapButton: out of memory");
	strcpy(final_name, button_name);
	strtoupper(final_name);

	// Draw the selectable button
	Menu_DrawButton (order, button_index, final_name, button_name, on_activate);
	if (final_name != NULL) {
		free (final_name);
	}

	if (Menu_IsButtonHovered(button_index)) {

		UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
		// Draw map thumbnail picture
		Menu_DrawPicStretch (x_pos, y_pos, menu_usermap_image[index], image_width, image_height);

		// Draw border around map image
		Menu_DrawMapBorder (x_pos/vid.scale, y_pos/vid.scale, image_width, image_height);

		// Draw Map Badge
		char *badge_name = NULL;
		float s_coord_size = 0.25f;
		float t_coord_size = 0.5f;
		float s = 0;
		float t = 0;
		float scale = (0.175f*vid.scale);
		// Get width/height of the menu badges image
		// hard-coded until there's a global way to 
		// get image dimensions
		int	menu_badges_height = (72*scale);
		int menu_badges_width = (72*scale);

		switch(map_category) {
			case MAP_CATEGORY_NZPBETA: s = 0; t = 0; badge_name = "NZ:P BETA (2011)"; break;
			case MAP_CATEGORY_WAW: s = 0.25; t = 0; badge_name = "WORLD AT WAR"; break;
			case MAP_CATEGORY_NZP: s = 0; t = 0.5; badge_name = "NZ:P ORIGINAL"; break;
			case MAP_CATEGORY_BLACKOPSDS: s = 0.25; t = 0.5; badge_name = "BLACK OPS (DS)"; break;
			case MAP_CATEGORY_USER: s = 0.5; t = 0; badge_name = "USERMAP"; break;
		}

		Menu_DrawString((x_pos + 4 + menu_badges_width)/vid.scale, (y_pos + image_height - (menu_badges_height/2) - (_CHAR_HEIGHT/2))/vid.scale, badge_name, 255, 255, 0, 255, vid.scale, 0);
		Menu_DrawSubPic((x_pos + 4), (y_pos + image_height - menu_badges_height), menu_badges, s, t, s_coord_size, t_coord_size, scale, 255, 255, 255, 255);

#ifndef MENU_HIDE_MAP_DESCRIPTIONS
		// Draw map description
		for (int j = 0; j < 8; j++) {
			Menu_DrawStringCentered ((x_pos + (image_width/2)), (y_pos + image_height + small_bar_height + ((_CHAR_HEIGHT/2)*vid.scale) + j*desc_y_factor), custom_maps[index].map_desc[j], 255, 255, 255, 255);
		}
#endif
		// Draw map author
		UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_BOTTOM);
		if (custom_maps[index].map_author != NULL) {
			Menu_DrawStringCentered (UI_Width()/2, 4 + _CHAR_HEIGHT, custom_maps[index].map_author, 255, 255, 0, 255);
		}
	}
}

void Menu_DrawOptionButton(int order, char* selection_name)
{
	int y_factor = 15;
	int x_pos = 165; 
	int y_pos = 30 + (order*y_factor);

	UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
	Menu_DrawString(x_pos, y_pos, selection_name, 255, 255, 255, 255, vid.scale, 0);
}

#ifdef PLATFORM_USES_GENERIC_GLYPHS
void Menu_DrawControllerGlyphPreview(int order)
{
	int x = UI_X(260);
	int y = UI_Y(28 + order * 15);
	int size = UI_W(10);
	int keys[4] = {K_BOTTOMFACE, K_RIGHTFACE, K_LEFTFACE, K_TOPFACE};
	int i;
	for (i = 0; i < 4; ++i)
		HUD_DrawKeyIcon(x + i * (size + UI_W(2)), y, keys[i], size, 255);
}
#endif

void Menu_DrawOptionSlider(int order, int button_index, float min_option_value, float max_option_value, cvar_t option, char* option_string, qboolean zero_to_one, qboolean draw_option_string, float increment_amount)
{
	int y_factor = 15;
	int x_pos = 165; 
	int y_pos = 30 + (order*y_factor);
	int slider_box_width = 100;
	int slider_box_height = 4;

	int slider_width = 2;
	menu_button_t *button = &current_menu.button[button_index];
	button->is_slider = true;
	button->slider_x = UI_X(x_pos);
	button->slider_y = UI_Y(y_pos - 5);
	button->slider_width = UI_W(slider_box_width);
	button->slider_height = UI_H(slider_box_height + 10);
	button->slider_min = min_option_value;
	button->slider_max = max_option_value;
	button->slider_step = increment_amount;
	button->slider_cvar = option_string;

	if (Menu_IsButtonHovered(button_index)) {
		Menu_SetOptionCvar(option, option_string, min_option_value, max_option_value, increment_amount);
	}

	char _option_string[16] = "";
	float display_scale = button->slider_display_scale ? button->slider_display_scale : 1;
	if (increment_amount * display_scale < 1) {
		snprintf(_option_string, sizeof(_option_string), "%.2f", (double)(option.value * display_scale));
	} else {
		snprintf(_option_string, sizeof(_option_string), "%i", (int)(option.value * display_scale));
	}

	if (zero_to_one) {
		if (!strcmp(_option_string, "0")) {
			strcpy(_option_string, "1");
		}
	}

	UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);

	float current_option = option.value;
	float option_pos = (current_option - min_option_value)/(max_option_value - min_option_value);
	// Slider box
	Menu_DrawFill(x_pos, y_pos, slider_box_width, slider_box_height, 255, 160, 160, 255);
	// Selection box
	Menu_DrawFill((x_pos+(option_pos*slider_box_width)) - slider_width, y_pos-2, slider_width, slider_box_height+4, 255, 255, 255, 255);
	// Cvar value string
	if (draw_option_string) {
		Menu_DrawString(x_pos + slider_box_width + _CHAR_WIDTH, y_pos - 2, _option_string, 255, 255, 255, 255, vid.scale, 0);
	}
}

void Menu_DrawOptionKey (int order, char *current_bind)
{
	int 	y_factor = 15;
	int 	x_pos = 165; 
	int 	y_pos = 28 + (order*y_factor);
	char 	*b;

	UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);

	int keynum = Key_StringToKeynum (current_bind);
	if (keynum > 0) {
		b = keybindings[keynum];

		if (!b) {
			return;
		}

		if (IN_GetActiveDevice() == IN_DEVICE_GAMEPAD && GetButtonIcon(b) >= 0)
			HUD_DrawCommandIcon(UI_X(x_pos), UI_Y(y_pos), b, UI_W(12), 255);
		else
			Menu_DrawString(x_pos, y_pos, current_bind, 255, 255, 0, 255, vid.scale, 0);
	} else {
		Menu_DrawString(x_pos, y_pos, current_bind, 255, 255, 0, 255, vid.scale, 0);
	}
}

static void Menu_FitLobbyLabel (char *label, size_t size, const char *text, int width)
{
	size_t length;

	snprintf (label, size, "%s", text);
	length = strlen(label);

	while (length && getTextWidth(label, vid.scale) > width * vid.scale)
		label[--length] = 0;
}

void Menu_DrawLobbyPlayers (int x, int y, int width, int bots)
{
	qboolean connected = cls.state == ca_connected && !cls.demoplayback && cl.score_slots;
	const char *name;
#ifdef MENU_COOPERATIVE
	const coop_room_info_t *room = NET_RoomInfo ();
	char *platform;
	int platform_width;
#endif
	char label[MAX_SCOREBOARDNAME];
	int i, slots, brightness;

	Menu_DrawString (x, y, "PLAYERS", 255, 255, 0, 255, vid.scale, 0);
	y += 13;

	slots = menu_is_solo && !connected ? 1 + bots : MAX_SQUAD_PLAYERS;
	for (i = 0; i < slots; i++, y += 10)
	{
		name = "OPEN";
		brightness = 128;

#ifdef MENU_COOPERATIVE
		platform = NULL;
		if (room)
		{
			if (room->players[i][0])
			{
				name = room->players[i];
				platform = NET_RoomPlatformTag (room->platforms[i]);
				brightness = 255;
			}
			else if (i >= slots - bots)
				name = "BOT";
		}
		else
#endif
		if (connected && i < cl.score_slots && cl.scores[i].name[0])
		{
			name = cl.scores[i].name;
			brightness = 255;
		}
		else if (!connected && i == 0)
		{
			name = cl_name.string;
			brightness = 255;
		}
		else if (i >= slots - bots)
			name = "BOT";

#ifdef MENU_COOPERATIVE
		if (platform)
		{
			platform_width = (int)ceilf(getTextWidth(platform, vid.scale) / vid.scale);
			Menu_FitLobbyLabel (label, sizeof(label), name, width - platform_width);
			Menu_DrawString (x, y, label, brightness, brightness, brightness, 255, vid.scale, 0);
			Menu_DrawString (x + (int)ceilf(getTextWidth(label, vid.scale) / vid.scale), y, platform, 255, 0, 0, 255, vid.scale, 0);
			continue;
		}
#endif
		Menu_FitLobbyLabel (label, sizeof(label), name, width);
		Menu_DrawString (x, y, label, brightness, brightness, brightness, 255, vid.scale, 0);
	}
}

/*
======================
Menu_DrawLobbyInfo
======================
*/
void Menu_DrawLobbyInfo (const char *bsp_name, const char *info_gamemode, const char *info_difficulty, const char *info_startround, const char *info_magic, const char *info_headshotonly, const char *info_fastrounds, const char *info_hordesize, float countdown)
{
	char *labels[] = {"Game Mode", "Difficulty", "Start Round", "Magic", "Headshots Only", "Horde Size", "Fast Rounds", "Bots"};
	char bot_count[8];
	char label[64];
	const char *values[] = {info_gamemode, info_difficulty, info_startround, info_magic, info_headshotonly, info_hordesize, info_fastrounds, bot_count};
	const char *map_name = bsp_name;
	int bots, panel_left, panel_right, top, image_x, image_y, image_width, image_height, image;
	int settings_y, column_width, center, x, y, bar_width, i;

	bots = CLAMP(0, (int)sv_botcount.value, MAX_SQUAD_PLAYERS - 1);
#ifdef MENU_COOPERATIVE
	if (NET_RoomWaiting () && NET_RoomInfo ())
		bots = CLAMP(0, atoi(NET_RoomInfo()->settings[COOP_SETTING_BOTS]), MAX_SQUAD_PLAYERS - 1);
#endif
	snprintf (bot_count, sizeof(bot_count), "%i", bots);

	panel_left = 160;
	panel_right = UI_Width() / vid.scale - 10;
	top = big_bar_height + small_bar_height + 6;
	image_x = 12;
	image_width = 128;
	image_height = 72;
	image_y = vid.height / vid.scale - big_bar_height - small_bar_height - image_height - 10;
	settings_y = vid.height / vid.scale - (big_bar_height + small_bar_height) - 84;
	column_width = (panel_right - panel_left) / 2;
	if (getTextWidth(labels[4], vid.scale) > (column_width - 4) * vid.scale)
		labels[4] = "Headshots";

	for (i = 0; i < num_user_maps; i++)
	{
		if (!strcmp(bsp_name, custom_maps[i].map_name))
		{
			map_name = custom_maps[i].map_name_pretty;
			break;
		}
	}

	UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
	Menu_DrawLobbyPlayers (panel_left, top, panel_right - panel_left, bots);

	image = Menu_GetMapImage (bsp_name);
	if (image >= 0)
	{
		Menu_DrawPic (image_x, image_y, image, image_width, image_height);
		Menu_DrawFill (image_x, image_y + image_height - 14, image_width, 14, 0, 0, 0, 160);
		Menu_DrawMapBorder (image_x, image_y, image_width * vid.scale, image_height * vid.scale);
		image_y += image_height - 11;
	}
	center = (image_x + image_width / 2) * vid.scale;
	Menu_FitLobbyLabel (label, sizeof(label), map_name, image_width - 8);
	Menu_DrawStringCentered (center, image_y * vid.scale, label, 255, 255, 0, 255);

	if (countdown > 0)
	{
		y = 104;
		Menu_DrawStringCentered (center, y * vid.scale, va("Starting in %i", (int)ceilf(countdown)), 255, 255, 255, 255);
		bar_width = image_width * CLAMP(0.0f, countdown / 6.0f, 1.0f);
		Menu_DrawFill (image_x, y + 9, bar_width, 2, 136, 0, 0, 230);
	}

	for (i = 0; i < 8; i++)
	{
		x = panel_left + (i % 2) * column_width + column_width / 2;
		y = settings_y + (i / 2) * 20;

		Menu_FitLobbyLabel (label, sizeof(label), labels[i], column_width - 4);
		Menu_DrawStringCentered (x * vid.scale, y * vid.scale, label, 255, 255, 255, 255);
		Menu_FitLobbyLabel (label, sizeof(label), values[i], column_width - 4);
		Menu_DrawStringCentered (x * vid.scale, (y + 9) * vid.scale, label, 255, 255, 0, 255);
		Menu_DrawFill (x - 27, y + 17, 55, small_bar_height / 2, 130, 130, 130, 255);
	}
}

/*
======================
Menu_DrawBuildDate
======================
*/
void Menu_DrawBuildDate (void)
{
	char* welcome_text = va("Welcome, %s  ", cl_name.string);

	int y_pos = 4;
	int y_offset = 10;

	UI_SetAlignment (UI_ANCHOR_RIGHT, UI_ANCHOR_TOP);

	// Build date/information
	Menu_DrawString(0, y_pos, game_build_date, 255, 255, 255, 255, vid.scale, UI_FLIPTEXTPOS);
	// Welcome text
	Menu_DrawString(0, y_pos + y_offset, welcome_text, 255, 255, 0, 255, vid.scale, UI_FLIPTEXTPOS);
}

void Menu_DrawCreditHeader (int order, char *header)
{
	int y_factor = 30;
	int x_pos = 140; 
	int y_pos = 30 + (order*y_factor);

	UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);

	Menu_DrawString(x_pos, y_pos, header, 255, 255, 0, 255, vid.scale, UI_FLIPTEXTPOS);
}

void Menu_DrawCreditContributor (int order, int sub_order, char *header)
{
	int y_factor = 30;
	int x_pos = 160; 
	int y_pos = 30 + (order*y_factor);

	y_pos += sub_order * _CHAR_HEIGHT;

	UI_SetAlignment (UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
	Menu_DrawString(x_pos, y_pos, header, 255, 255, 255, 255, vid.scale, 0);
}

#ifdef PLATFORM_KEYBOARD_OSK
//=============================================================================
/* OSK IMPLEMENTATION */
#define MAX_Y 8
#define MAX_X 12

int  osk_pos_x = 0;
int  osk_pos_y = 0;
int  max_len   = 0;

char* osk_out_buff = NULL;
char  osk_buffer[128];

char *osk_text [] =
{
	" 1 2 3 4 5 6 7 8 9 0 - = ` ",
	" q w e r t y u i o p [ ]   ",
	"   a s d f g h j k l ; ' \\ ",
	"     z x c v b n m   , . / ",
	"                           ",
	" ! @ # $ % ^ & * ( ) _ + ~ ",
	" Q W E R T Y U I O P { }   ",
	"   A S D F G H J K L : \" | ",
	"     Z X C V B N M   < > ? "
};

void Con_OSK_f (char *input, char *output, int outlen)
{
	max_len = bound(0, outlen, (int)sizeof(osk_buffer) - 1);
	Q_strncpyz(osk_buffer, input, max_len + 1);
	osk_out_buff = output;
	Q_strncpyz(osk_out_buff, osk_buffer, max_len + 1);
}

void Con_SetOSKActive(qboolean active);
void Menu_OSK_Key (int key)
{
    switch (key)
	{
	case K_RIGHTARROW:
	case K_DPAD_RIGHT:
		osk_pos_x++;
		if (osk_pos_x > MAX_X)
			osk_pos_x = 0;//MAX_X
		break;
	case K_LEFTARROW:
	case K_DPAD_LEFT:
		osk_pos_x--;
		if (osk_pos_x < 0)
			osk_pos_x = MAX_X;//0
		break;
	case K_DOWNARROW:
	case K_DPAD_DOWN:
		osk_pos_y++;
		if (osk_pos_y > MAX_Y)
			osk_pos_y = 0;//MAX_Y
		break;
	case K_UPARROW:
	case K_DPAD_UP:
		osk_pos_y--;
		if (osk_pos_y < 0)
			osk_pos_y = MAX_Y;//0
		break;
	default:
		break;
	}

	if (key == MENU_KEY_CONFIRM) {
		if (max_len > (int)strlen(osk_buffer)) {
			char *selected_line = osk_text[osk_pos_y];
			char selected_char[2];

			selected_char[0] = selected_line[1+(2*osk_pos_x)];

			if (selected_char[0] == '\t')
				selected_char[0] = ' ';

			selected_char[1] = '\0';
			strcat(osk_buffer,selected_char);
		}
	} else if (key == MENU_KEY_SAVE_INPUT) {
		Q_strncpyz(osk_out_buff, osk_buffer, max_len + 1);
		Con_SetOSKActive(false);
	} else if (key == MENU_KEY_DELETE) {
		if (strlen(osk_buffer) > 0) {
			osk_buffer[strlen(osk_buffer)-1] = '\0';
		}
	} else if (key == MENU_KEY_BACK) {
		Con_SetOSKActive(false);
	}
}

static int Menu_OSK_LineLength (const char *text, int width)
{
	char line[sizeof(osk_buffer)];
	int length;

	for (length = 0; text[length] && length < (int)sizeof(line) - 1; length++) {
		line[length] = text[length];
		line[length + 1] = '\0';
		if (getTextWidth(line, 1) > width)
			break;
	}
	return max(1, length);
}

void Menu_OSK_Draw (void)
{
	char *labels[] = {"CONFIRM", "CANCEL", "DELETE", "ADD CHAR"};
	int keys[] = {MENU_KEY_SAVE_INPUT, MENU_KEY_BACK, MENU_KEY_DELETE, MENU_KEY_CONFIRM};
	char line[sizeof(osk_buffer)];
	const char *text = osk_buffer;
	int keyboard_width = 0, label_width = 0, lines = 1;
	int padding = 8, icon_size = 12, line_height = _CHAR_HEIGHT + 2;
	int i, length, width, height, x_pos, y_pos, sidebar_x, input_y;
	int char_index = 1 + 2 * osk_pos_x;

	// Menu helpers scale logical coordinates; keep the entire panel in that space.
	for (i = 0; i <= MAX_Y; i++)
		keyboard_width = max(keyboard_width, getTextWidth(osk_text[i], 1));
	for (i = 0; i < 4; i++)
		label_width = max(label_width, getTextWidth(labels[i], 1));
	width = padding * 4 + keyboard_width + label_width + icon_size;
	while (*text) {
		length = Menu_OSK_LineLength(text, width - padding * 2 - 2);
		text += length;
		if (*text) lines++;
	}
	height = padding * 3 + _CHAR_HEIGHT * (MAX_Y + 1) + lines * line_height;
	x_pos = ((int)(UI_Width() / vid.scale) - width) / 2;
	y_pos = ((int)(vid.height / vid.scale) - height) / 2;
	sidebar_x = x_pos + padding * 2 + keyboard_width;
	input_y = y_pos + padding * 2 + _CHAR_HEIGHT * (MAX_Y + 1);
	UI_SetAlignment(UI_ANCHOR_LEFT, UI_ANCHOR_TOP);
	Menu_DrawFill(x_pos, y_pos, width, height, 0, 0, 0, 255);
	Menu_DrawMapBorder(x_pos, y_pos, width * vid.scale, height * vid.scale);
	Menu_DrawFill(sidebar_x - padding, y_pos + padding, 1, _CHAR_HEIGHT * (MAX_Y + 1), 130, 130, 130, 255);
	Menu_DrawFill(x_pos + padding, input_y - padding, width - padding * 2, 1, 130, 130, 130, 255);

	// Draw each key once, so selection uses the identical glyph position and rounding.
	for (i = 0; i <= MAX_Y; i++) {
		int j;
		for (j = 0; osk_text[i][j]; j++) {
			qboolean selected = i == osk_pos_y && j == char_index;
			int glyph = osk_text[i][j];
			line[j] = '\0';
			if (selected && (glyph == ' ' || glyph == '\t')) glyph = 'X';
			Draw_CharacterRGBA(UI_X(x_pos + padding) + getTextWidth(line, vid.scale),
				UI_Y(y_pos + padding + _CHAR_HEIGHT * i), glyph,
				255, selected ? 0 : 255, selected ? 0 : 255, 255, vid.scale);
			line[j] = osk_text[i][j];
		}
	}
	for (i = 0; i < 4; i++) {
		int y = y_pos + padding + _CHAR_HEIGHT * i * 2;
		Menu_DrawString(sidebar_x, y, labels[i], 255, 255, 0, 255, vid.scale, 0);
		HUD_DrawKeyIcon(UI_X(x_pos + width - padding - icon_size), UI_Y(y - 2), keys[i], UI_W(icon_size), 255);
	}

	text = osk_buffer;
	do {
		length = *text ? Menu_OSK_LineLength(text, width - padding * 2 - 2) : 0;
		memcpy(line, text, length);
		line[length] = '\0';
		Menu_DrawString(x_pos + padding, input_y, line, 255, 255, 255, 255, vid.scale, 0);
		text += length;
		if (!*text)
			Draw_FillByColor(UI_X(x_pos + padding) + getTextWidth(line, vid.scale), UI_Y(input_y),
				UI_W(1), UI_H(_CHAR_HEIGHT), 255, 0, 0, 255);
		input_y += line_height;
	} while (*text);
}

#endif
