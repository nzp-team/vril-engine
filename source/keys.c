/*
Copyright (C) 1996-1997 Id Software, Inc.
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
#include "nzportable_def.h"
#include "menu/menu_defs.h"

/*
key up events are sent even if in console mode
*/
#define		MAXCMDLINE	256
#define		CMDLINES	32

char		key_lines[CMDLINES][MAXCMDLINE];
int			key_linepos;
int			key_lastpress;

int			edit_line=0;
int			history_line=0;

keydest_t	key_dest;

int			key_count;			// incremented every key event

char		*keybindings[MAX_KEYS];
char		*dtbindings[MAX_KEYS];
char		*holdbindings[MAX_KEYS];
qboolean	consolekeys[MAX_KEYS];	// if true, can't be rebound while in console
qboolean	menubound[MAX_KEYS];	// if true, can't be rebound while in menu
int			keyshift[MAX_KEYS];		// key to map to if shift held down in console
int			key_repeats[MAX_KEYS];	// if > 1, it is autorepeating
qboolean	keydown[MAX_KEYS];
static double holdstart[MAX_KEYS];
static qboolean holdfired[MAX_KEYS];
static qboolean defernormal[MAX_KEYS];
static qboolean dtfired[MAX_KEYS];
#ifdef PLATFORM_HAS_PRES_SENS_INPUTS
extern cvar_t in_pressure, in_pressure_threshold;
static byte pressure_binding[MAX_KEYS];
static qboolean pressure_down[MAX_KEYS];
static int pressure_event = -1;
#endif

static int (*platform_string_to_keynum)(const char *name);
static const char *(*platform_keynum_to_string)(int keynum);


extern float scr_usetime_off;

#ifdef PLATFORM_KEYBOARD_OSK
static qboolean osk_key_consumed[MAX_KEYS];

void Con_OSK_f (char *input, char *output, int outlen);
void Con_SetOSKActive(qboolean active);
qboolean Con_isSetOSKActive(void);
#endif

typedef struct
{
	char	*name;
	int		keynum;
} keyname_t;

void Menu_KeyInput (int key);

keyname_t keynames[] =
{
	{"ENTER", K_ENTER},
	{"ESCAPE", K_ESCAPE},

	{"UPARROW", K_UPARROW},
	{"DOWNARROW", K_DOWNARROW},
	{"LEFTARROW", K_LEFTARROW},
	{"RIGHTARROW", K_RIGHTARROW},

	{"BOTTOMFACE", K_BOTTOMFACE},
	{"LEFTFACE", K_LEFTFACE},
	{"TOPFACE", K_TOPFACE},
	{"RIGHTFACE", K_RIGHTFACE},

	{"LTRIGGER", K_LTRIGGER},
	{"RTRIGGER", K_RTRIGGER},
	{"ZLTRIGGER", K_ZLTRIGGER},
	{"ZRTRIGGER", K_ZRTRIGGER},

	{"START", K_START},
	{"SELECT", K_SELECT},
	{"LTHUMB", K_LTHUMB},
	{"RTHUMB", K_RTHUMB},
	{"DPAD_UP", K_DPAD_UP},
	{"DPAD_DOWN", K_DPAD_DOWN},
	{"DPAD_LEFT", K_DPAD_LEFT},
	{"DPAD_RIGHT", K_DPAD_RIGHT},

	{"CTRL", K_CTRL},
	{"ALT", K_ALT},
	{"SHIFT", K_SHIFT},
	{"VAR", K_VAR},
	{"TAB", K_TAB},
	{"DELETE", K_DELETE},
	{"HOME", K_HOME},
	{"END", K_END},
	{"PGUP", K_PGUP},
	{"PGDN", K_PGDN},
	{"INS", K_INSERT},
	{"PAUSE", K_PAUSE},
	{"CAPSLOCK", K_CAPSLOCK},
	{"NUMLOCK", K_NUMLOCK},
	{"SCROLLLOCK", K_SCROLLLOCK},
	{"PRINTSCREEN", K_PRINTSCREEN},

	{"TOUCH", K_TOUCH},
	{"TOUCH1", K_TOUCHACTION1},
	{"TOUCH2", K_TOUCHACTION2},
	{"TOUCH3", K_TOUCHACTION3},
	{"TOUCH4", K_TOUCHACTION4},
	{"TOUCH5", K_TOUCHACTION5},

	{"MOUSE1", K_MOUSE1},
	{"MOUSE2", K_MOUSE2},
	{"MOUSE3", K_MOUSE3},
	{"MOUSE4", K_MOUSE4},
	{"MOUSE5", K_MOUSE5},
	{"MWHEELUP", K_MWHEELUP},
	{"MWHEELDOWN", K_MWHEELDOWN},
	
	{"SPACE", K_SPACE},

	{"JOY1", K_JOY1},
	{"JOY2", K_JOY2},
	{"JOY3", K_JOY3},
	{"JOY4", K_JOY4},

	{"PLUS", K_PLUS},
	{"MINUS", K_MINUS},

	{"AUX1", K_AUX1},
	{"AUX2", K_AUX2},
	{"AUX3", K_AUX3},
	{"AUX4", K_AUX4},
	{"AUX5", K_AUX5},
	{"AUX6", K_AUX6},
	{"AUX7", K_AUX7},
	{"AUX8", K_AUX8},
	{"AUX9", K_AUX9},
	{"AUX10", K_AUX10},
	{"AUX11", K_AUX11},
	{"AUX12", K_AUX12},
	{"AUX13", K_AUX13},
	{"AUX14", K_AUX14},
	{"AUX15", K_AUX15},
	{"AUX16", K_AUX16},
	{"AUX17", K_AUX17},
	{"AUX18", K_AUX18},
	{"AUX19", K_AUX19},
	{"AUX20", K_AUX20},
	{"AUX21", K_AUX21},
	{"AUX22", K_AUX22},
	{"AUX23", K_AUX23},
	{"AUX24", K_AUX24},
	{"AUX25", K_AUX25},
	{"AUX26", K_AUX26},
	{"AUX27", K_AUX27},
	{"AUX28", K_AUX28},
	{"AUX29", K_AUX29},
	{"AUX30", K_AUX30},
	{"AUX31", K_AUX31},
	{"AUX32", K_AUX32},

	{"SEMICOLON", ';'},	// because a raw semicolon seperates commands

	{NULL,0}
};

/*
==============================================================================

			LINE TYPING INTO THE CONSOLE

==============================================================================
*/

void Key_SendText(char *text)
{
	Cbuf_AddText(text);
	Cbuf_AddText("\n");
	Con_Printf("]%s\n", text);
	edit_line = (edit_line + 1) & 31;
	history_line = edit_line;
	key_lines[edit_line][0] = ']';
	key_linepos = 1;
}

/*
====================
Key_Console

Interactive line editing and console scrollback
====================
*/
char	consoleInput[MAXCMDLINE];
extern 	qboolean console_enabled;
void Key_Console (int key)
{
	char	*cmd;

	if (key == K_SPACE)
		key = ' ';

#if defined(PLATFORM_KEYBOARD_SYSTEM)
	if (key == K_SELECT) {
		IN_OpenOSKeyboard();
		return;
	}
#elif defined(PLATFORM_KEYBOARD_OSK)
	if (key == K_SELECT) {
		Con_SetOSKActive(true);
		Con_OSK_f(key_lines[edit_line]+1, consoleInput, 72);
		return;
	}
#endif

	if (key == K_BOTTOMFACE || key == K_ENTER) {		
		Cbuf_AddText (key_lines[edit_line]+1);	// skip the >
		Cbuf_AddText ("\n");
		Con_Printf ("%s\n",key_lines[edit_line]);
		edit_line = (edit_line + 1) & 31;
		history_line = edit_line;
		key_lines[edit_line][0] = ']';
		key_linepos = 1;
		if (cls.state == ca_disconnected)
			SCR_UpdateScreen ();	// force an update, because the command
									// may take some time
		return;
	}

	if (key == K_TAB) {	
		// command completion
		cmd = Cmd_CompleteCommand (key_lines[edit_line]+1);
		if (!cmd)
			cmd = Cvar_CompleteVariable (key_lines[edit_line]+1);
		if (cmd)
		{
			Q_strcpy (key_lines[edit_line]+1, cmd);
			key_linepos = Q_strlen(cmd)+1;
			key_lines[edit_line][key_linepos] = ' ';
			key_linepos++;
			key_lines[edit_line][key_linepos] = 0;
			return;
		}
	}

	if (key == '\b' || key == K_LEFTARROW || key == K_DPAD_LEFT) {
		if (key_linepos > 1)
			key_linepos--;
		return;
	}

	if (key == K_UPARROW || key == K_DPAD_UP) {
		do {
			history_line = (history_line - 1) & 31;
		} while (history_line != edit_line
				&& !key_lines[history_line][1]);
		if (history_line == edit_line)
			history_line = (edit_line+1)&31;
		Q_strcpy(key_lines[edit_line], key_lines[history_line]);
		key_linepos = Q_strlen(key_lines[edit_line]);
		return;
	}

	if (key == K_DOWNARROW || key == K_DPAD_DOWN) {
		if (history_line == edit_line) return;
		do {
			history_line = (history_line + 1) & 31;
		} while (history_line != edit_line
			&& !key_lines[history_line][1]);

		if (history_line == edit_line) {
			key_lines[edit_line][0] = ']';
			key_linepos = 1;
		} else {
			Q_strcpy(key_lines[edit_line], key_lines[history_line]);
			key_linepos = Q_strlen(key_lines[edit_line]);
		}
		return;
	}

	if (key == K_LTRIGGER) {
		con_backscroll += 2;
		// Typecasting neccesary for Nspire
		if (con_backscroll > con_totallines - ((int)vid.height>>3) - 1)
			con_backscroll = con_totallines - ((int)vid.height>>3) - 1;
		return;
	}

	if (key == K_RTRIGGER) {
		con_backscroll -= 2;
		if (con_backscroll < 0)
			con_backscroll = 0;
		return;
	}
	
	if (key < 32 || key > 127)
		return;	// non printable

	if (key_linepos < MAXCMDLINE-1) {
		key_lines[edit_line][key_linepos] = key;
		key_linepos++;
		key_lines[edit_line][key_linepos] = 0;
	}

}

//============================================================================

char chat_buffer[CHAT_TEXT_SIZE];
qboolean team_message = false;

void Key_Message (int key)
{
	static int chat_bufferlen = 0;

	if (key == K_SPACE)
		key = ' ';

	if (key == K_BOTTOMFACE || key == K_ENTER) {
		if (team_message)
			Cbuf_AddText ("say_team \"");
		else
			Cbuf_AddText ("say \"");
		Cbuf_AddText(chat_buffer);
		Cbuf_AddText("\"\n");

		key_dest = key_game;
		chat_bufferlen = 0;
		chat_buffer[0] = 0;
		return;
	}

	if (key == K_RIGHTFACE || key == K_ESCAPE || key == K_START) {
		console_enabled = false;
		key_dest = key_game;
		chat_bufferlen = 0;
		chat_buffer[0] = 0;
		return;
	}

	if (key == K_LEFTFACE || key == '\b') {
		if (chat_bufferlen)
		{
			chat_bufferlen--;
			chat_buffer[chat_bufferlen] = 0;
		}
		return;
	}

	if (key < 32 || key > 127)
		return;	// non printable

	if (chat_bufferlen == sizeof(chat_buffer) - 1)
		return; // all full

	chat_buffer[chat_bufferlen++] = key;
	chat_buffer[chat_bufferlen] = 0;
}

//============================================================================


/*
===================
Key_StringToKeynum

Returns a key number to be used to index keybindings[] by looking at
the given string.  Single ascii characters return themselves, while
the K_* names are matched up.
===================
*/
int Key_StringToKeynum (char *str)
{
	keyname_t	*kn;
	
	if (!str || !str[0])
		return -1;
	if (!str[1]) {
		/* Physical keyboard input uses lowercase ASCII key identities. */
		if (str[0] >= 'A' && str[0] <= 'Z')
			return str[0] - 'A' + 'a';
		return str[0];
	}

	for (kn=keynames ; kn->name ; kn++)
	{
		if (!Q_strcasecmp(str,kn->name))
			return kn->keynum;
	}
	if (platform_string_to_keynum)
		return platform_string_to_keynum(str);
	return -1;
}

/*
===================
Key_KeynumToString

Returns a string (either a single ascii char, or a K_* name) for the
given keynum.
FIXME: handle quote special (general escape sequence?)
===================
*/
char *Key_KeynumToString (int keynum)
{
	keyname_t	*kn;	
	static	char	tinystr[2];
	
	if (keynum == -1)
		return "<KEY NOT FOUND>";
	if (keynum > 32 && keynum < 127)
	{	// printable ascii
		tinystr[0] = keynum;
		tinystr[1] = 0;
		return tinystr;
	}
	
	for (kn=keynames ; kn->name ; kn++)
		if (keynum == kn->keynum)
			return kn->name;

	if (platform_keynum_to_string) {
		const char *name = platform_keynum_to_string(keynum);
		if (name && *name)
			return (char *)name;
	}

	return "<UNKNOWN KEYNUM>";
}

void Key_SetPlatformKeyConversion(int (*string_to_keynum)(const char *name), const char *(*keynum_to_string)(int keynum))
{
	platform_string_to_keynum = string_to_keynum;
	platform_keynum_to_string = keynum_to_string;
}


/*
===================
Key_SetBinding
===================
*/
void Key_SetBinding (int keynum, char *binding)
{
	char	*new;
	int		l;
			
	if (keynum == -1)
		return;

// free old bindings
	if (keybindings[keynum]) {
		Z_Free (keybindings[keynum]);
		keybindings[keynum] = NULL;
	}
			
// allocate memory for new binding
	l = Q_strlen (binding);	
	new = Z_Malloc (l+1);
	Q_strcpy (new, binding);
	new[l] = 0;
	keybindings[keynum] = new;	
}

/*
===================
Key_SetDTBinding
===================
*/
void Key_SetDTBinding (int keynum, char *binding)
{
	char	*new;
	int		l;

	if (keynum == -1)
		return;

// free old bindings
	if (dtbindings[keynum]) {
		Z_Free (dtbindings[keynum]);
		dtbindings[keynum] = NULL;
	}

// allocate memory for new binding
	l = Q_strlen (binding);
	new = Z_Malloc (l+1);
	Q_strcpy (new, binding);
	new[l] = 0;
	dtbindings[keynum] = new;
}


/*
===================
Key_SetHoldBinding
===================
*/
void Key_SetHoldBinding (int keynum, char *binding)
{
	char *new;
	int l;

	if (keynum == -1)
		return;
	if (holdbindings[keynum]) {
		Z_Free (holdbindings[keynum]);
		holdbindings[keynum] = NULL;
	}
	l = Q_strlen (binding);
	new = Z_Malloc (l + 1);
	Q_strcpy (new, binding);
	new[l] = 0;
	holdbindings[keynum] = new;
}

/*
===================
Key_Unbind_f
===================
*/
void Key_Unbind_f (void)
{
	int		b;

	if (Cmd_Argc() != 2) {
		Con_Printf ("unbind <key> : remove commands from a key\n");
		return;
	}
	
	b = Key_StringToKeynum (Cmd_Argv(1));
	if (b==-1) {
		Con_Printf ("\"%s\" isn't a valid key\n", Cmd_Argv(1));
		return;
	}

	Key_SetBinding (b, "");
}

void Key_Unbindall_f (void)
{
	int		i;
	
	for (i=0 ; i<MAX_KEYS ; i++)
		if (keybindings[i])
			Key_SetBinding (i, "");
}


/*
===================
Key_Bind_f
===================
*/
void Key_Bind_f (void)
{
	int			i, c, b;
	char		cmd[1024];
	
	c = Cmd_Argc();

	if (c != 2 && c != 3) {
		Con_Printf ("bind <key> [command] : attach a command to a key\n");
		return;
	}
	b = Key_StringToKeynum (Cmd_Argv(1));
	if (b==-1) {
		Con_Printf ("\"%s\" isn't a valid key\n", Cmd_Argv(1));
		return;
	}

	if (c == 2) {
		if (keybindings[b])
			Con_Printf ("\"%s\" = \"%s\"\n", Cmd_Argv(1), keybindings[b] );
		else
			Con_Printf ("\"%s\" is not bound\n", Cmd_Argv(1) );
		return;
	}
	
// copy the rest of the command line
	cmd[0] = 0;		// start out with a null string
	for (i=2 ; i< c ; i++) {
		if (i > 2)
			strcat (cmd, " ");
		strcat (cmd, Cmd_Argv(i));
	}

	Key_SetBinding (b, cmd);
}

/*
===================
Key_Binddt_f
===================
*/
void Key_Binddt_f (void)
{
	int			i, c, b;
	char		cmd[1024];

	c = Cmd_Argc();

	if (c != 2 && c != 3) {
		Con_Printf ("binddt <key> [command] : attach a command to a double tap key\n");
		return;
	}
	b = Key_StringToKeynum (Cmd_Argv(1));
	if (b==-1) {
		Con_Printf ("\"%s\" isn't a valid key\n", Cmd_Argv(1));
		return;
	}

	if (c == 2) {
		if (dtbindings[b])
			Con_Printf ("\"%s\" = \"%s\"\n", Cmd_Argv(1), dtbindings[b] );
		else
			Con_Printf ("\"%s\" is not bound\n", Cmd_Argv(1) );
		return;
	}

// copy the rest of the command line
	cmd[0] = 0;		// start out with a null string
	for (i=2 ; i< c ; i++) {
		if (i > 2)
			strcat (cmd, " ");
		strcat (cmd, Cmd_Argv(i));
	}

	Key_SetDTBinding (b, cmd);
}


/*
===================
Key_Bindhold_f
===================
*/
static void Key_BindHold_f (void)
{
	int i, c, b;
	char cmd[1024];

	c = Cmd_Argc();
	if (c != 2 && c != 3) {
		Con_Printf ("bindhold <key> [command] : attach a command to a held key\n");
		return;
	}
	b = Key_StringToKeynum (Cmd_Argv(1));
	if (b == -1) {
		Con_Printf ("\"%s\" isn't a valid key\n", Cmd_Argv(1));
		return;
	}
	if (c == 2) {
		if (holdbindings[b])
			Con_Printf ("\"%s\" = \"%s\"\n", Cmd_Argv(1), holdbindings[b]);
		else
			Con_Printf ("\"%s\" is not bound\n", Cmd_Argv(1));
		return;
	}
	cmd[0] = 0;
	for (i = 2; i < c; i++) {
		if (i > 2)
			strcat (cmd, " ");
		strcat (cmd, Cmd_Argv(i));
	}
	Key_SetHoldBinding (b, cmd);
}

/*
============
Key_WriteBindings

Writes lines containing "bind key value"
============
*/
void Key_WriteBindings (FILE *f)
{
	int		i;

	for (i=0 ; i<MAX_KEYS ; i++)
		if (keybindings[i])
			if (*keybindings[i])
				fprintf (f, "bind \"%s\" \"%s\"\n", Key_KeynumToString(i), keybindings[i]);
}

/*
============
Key_WriteDTBindings

Writes lines containing "binddt key value"
============
*/
void Key_WriteDTBindings (FILE *f)
{
	int		i;

	for (i=0 ; i<MAX_KEYS ; i++)
		if (dtbindings[i])
			if (*dtbindings[i])
				fprintf (f, "binddt \"%s\" \"%s\"\n", Key_KeynumToString(i), dtbindings[i]);
}


/*
============
Key_WriteHoldBindings

Writes lines containing "bindhold key value"
============
*/
void Key_WriteHoldBindings (FILE *f)
{
	int i;

	for (i = 0; i < MAX_KEYS; i++)
		if (holdbindings[i] && *holdbindings[i])
			fprintf (f, "bindhold \"%s\" \"%s\"\n", Key_KeynumToString(i), holdbindings[i]);
}

static void Key_RunBinding (char *binding, int key)
{
	char cmd[1024];

	if (!binding || !*binding)
		return;
	if (binding[0] == '+') {
		sprintf (cmd, "%s %i\n", binding, key);
		Cbuf_AddText (cmd);
	} else {
		Cbuf_AddText (binding);
		Cbuf_AddText ("\n");
	}
}


#ifdef PLATFORM_HAS_PRES_SENS_INPUTS
static void Key_ReleasePressureBinding(int key)
{
	const char *binding = pressure_binding[key] == 2 ? holdbindings[key] : keybindings[key];
	char cmd[1024];
	if (binding && binding[0] == '+') {
		snprintf(cmd, sizeof(cmd), "-%.*s %i\n", (int)strcspn(binding + 1, " ;\t\r\n"), binding + 1, key);
		Cbuf_AddText(cmd);
	}
}

void Key_PressureEvent(int key, qboolean down, int pressure)
{
	if (key < 0 || key >= MAX_KEYS)
		return;
	if (pressure_binding[key] && (pressure < 0 || !in_pressure.value || key_dest != key_game || con_forcedup))
		Key_Event(key, false);
	if (down != pressure_down[key]) {
		pressure_down[key] = down;
		pressure_event = pressure;
		Key_Event(key, down);
		pressure_event = -1;
	} else if (down && keydown[key] && pressure_binding[key] == 1 &&
		pressure >= bound(1, in_pressure_threshold.value, 255)) {
		Key_ReleasePressureBinding(key);
		pressure_binding[key] = 2;
		Key_RunBinding(holdbindings[key], key);
	}
}
#endif

/*
============
Key_UpdateHoldBindings
============
*/
void Key_UpdateHoldBindings (void)
{
	int key;
	double now = Sys_FloatTime();

	for (key = 0; key < MAX_KEYS; key++) {
		if (key_dest == key_game && !con_forcedup && keydown[key] && holdstart[key] && !holdfired[key] &&
			now - holdstart[key] >= HOLD_BIND_TIME) {
			Key_RunBinding (holdbindings[key], key);
			holdfired[key] = true;
		}
	}
}

/*
===================
Key_Init
===================
*/
void Key_Init (void)
{
	int		i;

	for (i=0 ; i<32 ; i++) {
		key_lines[i][0] = ']';
		key_lines[i][1] = 0;
	}
	key_linepos = 1;

//
// init ascii characters in console mode
//
	for (i=32 ; i<128 ; i++) {
		consolekeys[i] = true;
	}

	consolekeys[K_ENTER] = true;
	consolekeys[K_ESCAPE] = true;
	consolekeys[K_LEFTARROW] = true;
	consolekeys[K_RIGHTARROW] = true;
	consolekeys[K_UPARROW] = true;
	consolekeys[K_DOWNARROW] = true;
	consolekeys[K_BOTTOMFACE] = true;
	consolekeys[K_LEFTFACE] = true;
	consolekeys[K_TOPFACE] = true;
	consolekeys[K_RIGHTFACE] = true;
	consolekeys[K_LTRIGGER] = true;
	consolekeys[K_RTRIGGER] = true;
	consolekeys[K_ZLTRIGGER] = true;
	consolekeys[K_ZRTRIGGER] = true;
	consolekeys['`'] = false;
	consolekeys['~'] = false;
	consolekeys[K_START] = true;
	consolekeys[K_SELECT] = true;
	consolekeys[K_LTHUMB] = true;
	consolekeys[K_RTHUMB] = true;
	consolekeys[K_DPAD_UP] = true;
	consolekeys[K_DPAD_DOWN] = true;
	consolekeys[K_DPAD_LEFT] = true;
	consolekeys[K_DPAD_RIGHT] = true;
	consolekeys[K_PLUS] = true;
	consolekeys[K_MINUS] = true;

	consolekeys[K_CTRL] = true;
	consolekeys[K_ALT] = true;
	consolekeys[K_SHIFT] = true;
	consolekeys[K_VAR] = true;
	consolekeys[K_TAB] = true;
	consolekeys['\b'] = true;
	consolekeys[K_SPACE] = true;
	consolekeys[K_DELETE] = true;

	consolekeys[K_TOUCH] = true;
	consolekeys[K_TOUCHACTION1] = true;
	consolekeys[K_TOUCHACTION2] = true;
	consolekeys[K_TOUCHACTION3] = true;
	consolekeys[K_TOUCHACTION4] = true;
	consolekeys[K_TOUCHACTION5] = true;
	consolekeys[K_MOUSE1] = true;
	consolekeys[K_MOUSE2] = true;
	consolekeys[K_MOUSE3] = true;
	consolekeys[K_MOUSE4] = true;
	consolekeys[K_MOUSE5] = true;
	consolekeys[K_MWHEELUP] = true;
	consolekeys[K_MWHEELDOWN] = true;

	consolekeys[K_JOY1] = true;
	consolekeys[K_JOY2] = true;
	consolekeys[K_JOY3] = true;
	consolekeys[K_JOY4] = true;

	consolekeys[K_SELECT] = true;

	for (i=0 ; i<MAX_KEYS ; i++)
		keyshift[i] = i;
	for (i='a' ; i<='z' ; i++)
		keyshift[i] = i - 'a' + 'A';
	keyshift['1'] = '!';
	keyshift['2'] = '@';
	keyshift['3'] = '#';
	keyshift['4'] = '$';
	keyshift['5'] = '%';
	keyshift['6'] = '^';
	keyshift['7'] = '&';
	keyshift['8'] = '*';
	keyshift['9'] = '(';
	keyshift['0'] = ')';
	keyshift['-'] = '_';
	keyshift['='] = '+';
	keyshift[','] = '<';
	keyshift['.'] = '>';
	keyshift['/'] = '?';
	keyshift[';'] = ':';
	keyshift['\''] = '"';
	keyshift['['] = '{';
	keyshift[']'] = '}';
	keyshift['`'] = '~';
	keyshift['\\'] = '|';

//
// register our functions
//
	Cmd_AddCommand ("bind",Key_Bind_f);
	Cmd_AddCommand ("binddt",Key_Binddt_f);
	Cmd_AddCommand ("bindhold",Key_BindHold_f);
	Cmd_AddCommand ("unbind",Key_Unbind_f);
	Cmd_AddCommand ("unbindall",Key_Unbindall_f);

	Key_SetBinding(K_TAB, "+showscores");
#if defined(__PSP__) || defined(__3DS__)
	Key_SetHoldBinding(K_START, "+showscores");
#else
	Key_SetBinding(K_SELECT, "togglescores");
#endif
}

/*
===================
Key_Event

Called by the system between frames for both key up and key down events
Should NOT be called during an interrupt!
===================
*/
int 	lastkey;
double 	lastkeytime;
int 	oldkey;
double 	oldkeytime;
void Key_Event (int key, qboolean down)
{
	char	*kb;
	char	cmd[1024];

	if (key < 0 || key >= MAX_KEYS)
		return;

#ifdef PLATFORM_KEYBOARD_OSK
	// Don't pass the button that closed the OSK back to the menu.
	if (down && osk_key_consumed[key])
		return;
	if (!down)
		osk_key_consumed[key] = false;
#endif

	if (LoadingScreen_Key(key, down))
		return;

	// Spectating must work even with legacy configs that bind mouse2
	// to movement. Let releases through for keys held before bleed-out.
	if (down && cl.viewentity != cl.playerentity && key_dest == key_game && !con_forcedup)
	{
		int button;

		switch (key)
		{
		case K_MOUSE1:
		case K_RTRIGGER:
		case K_ZRTRIGGER:
			button = 1;
			break;
		case K_MOUSE2:
		case K_LTRIGGER:
		case K_ZLTRIGGER:
			button = MOVE_BUTTON_AIM;
			break;
		default:
			button = 0;
			break;
		}

		if (button)
		{
			if (!keydown[key])
				cl.spectator_buttons |= button;
			keydown[key] = true;
			return;
		}
	}

	// Picker keys bypass tap/hold/double-tap bindings. Releases still reach
	// the normal path so actions held before opening cannot get stuck.
	if (CL_EquipmentKey(key, down)) {
		lastkey = oldkey = 0;
		lastkeytime = oldkeytime = 0;
		return;
	}

#ifdef PLATFORM_KEYBOARD_OSK
	if (Con_isSetOSKActive () && down) {
		osk_key_consumed[key] = true;
		if (keydown[key])
			return;

		keydown[key] = true;
		Menu_OSK_Key (key);

		if (!Con_isSetOSKActive ()) {
			if (key_dest == key_console) {
				strcpy(key_lines[edit_line]+1, consoleInput);
				key_linepos = Q_strlen(key_lines[edit_line]);
				consoleInput[0] = 0;
			}
#ifdef MENU_COOPERATIVE
			else if (key_dest == key_menu)
				Menu_CoopNameOSKClosed (key == MENU_KEY_SAVE_INPUT);
#endif
		}
		return;
	}
#endif

	oldkey = lastkey;
	keydown[key] = down;
#ifdef PLATFORM_HAS_PRES_SENS_INPUTS
	if (!down && pressure_binding[key]) {
		Key_ReleasePressureBinding(key);
		pressure_binding[key] = 0;
	}
	if (down && !key_repeats[key] && pressure_event >= 0 && in_pressure.value &&
		key_dest == key_game && !con_forcedup && holdbindings[key] && *holdbindings[key]) {
		pressure_binding[key] = pressure_event >= bound(1, in_pressure_threshold.value, 255) ? 2 : 1;
		defernormal[key] = true;
		holdstart[key] = 0;
		holdfired[key] = false;
	} else
#endif
	if (down && key_repeats[key] == 0 && key_dest == key_game && !con_forcedup &&
		holdbindings[key] && *holdbindings[key]) {
		holdstart[key] = Sys_FloatTime();
		holdfired[key] = false;

		// A key with both bindings is a tap/hold pair. Delay the normal action
		// until release; if the hold threshold is reached, run only the hold action.
		defernormal[key] = key == K_START || (keybindings[key] && *keybindings[key]);
	}
	lastkey = key;

	if (!down) {
		if (holdstart[key]) {
			if (!holdfired[key] && (key != K_START || (key_dest == key_game && !con_forcedup)) &&
				Sys_FloatTime() - holdstart[key] >= HOLD_BIND_TIME) {
				Key_RunBinding (holdbindings[key], key);
				holdfired[key] = true;
			}
			if (holdfired[key] && holdbindings[key] && holdbindings[key][0] == '+') {
				sprintf (cmd, "-%s %i\n", holdbindings[key] + 1, key);
				Cbuf_AddText (cmd);
			}
			if (key == K_START) {
				if (!holdfired[key] && key_dest == key_game && !con_forcedup)
					Cbuf_AddText("togglemenu\n");
				defernormal[key] = false;
			} else if (defernormal[key] && !holdfired[key]) {
				Key_RunBinding (keybindings[key], key);
				if (keybindings[key] && keybindings[key][0] == '+') {
					sprintf (cmd, "-%s %i\n", keybindings[key] + 1, key);
					Cbuf_AddText (cmd);
				}
			}
			holdstart[key] = 0;
			holdfired[key] = false;
		}
		key_repeats[key] = 0;
	}

	key_lastpress = key;
	key_count++;
	if (key_count <= 0) {
		return;		// just catching keys for Con_NotifyBox
	}

// update auto-repeat status
	if (down) {
		oldkeytime = lastkeytime;
		lastkeytime = Sys_FloatTime();
		key_repeats[key]++;
		if (key != K_RIGHTFACE && key_repeats[key] > 1) {
			return;	// ignore most autorepeats
		}
			
		if (key >= 200 && !keybindings[key])
			Con_Printf ("%s is unbound, hit START to set.\n", Key_KeynumToString (key) );
	}

	//
	// handle escape specialy, so the user can never unbind it
	//
	
	if (key == K_START && holdstart[key])
		return;

	if (key == K_ESCAPE || key == K_START)
	{
		if (!down)
			return;
		switch (key_dest)
		{
		case key_message:
			Key_Message (key);
			break;
		case key_menu:
		case key_menu_pause:
			Menu_KeyInput (key);
			break;
		case key_game:
		case key_console:
			Menu_ToggleMenu_f ();
			break;
		default:
			Sys_Error ("Bad key_dest");
		}
		return;
	}
	
//
// key up events only generate commands if the game key binding is
// a button command (leading + sign).  These will occur even in console mode,
// to keep the character from continuing an action started before a console
// switch.  Button commands include the kenum as a parameter, so multiple
// downs can be matched with ups
//
	if (!down) {
		if (dtfired[key]) {
			kb = dtbindings[key];
			if (kb && kb[0] == '+') {
				sprintf (cmd, "-%.*s %i\n",
					(int)strcspn(kb + 1, " ;\t\r\n"), kb + 1, key);
				Cbuf_AddText (cmd);
			}
			dtfired[key] = false;
		}
		kb = keybindings[key];
		if (!defernormal[key] && kb && kb[0] == '+') {
			sprintf (cmd, "-%s %i\n", kb+1, key);
			Cbuf_AddText (cmd);
		}
		if (!defernormal[key] && keyshift[key] != key) {
			kb = keybindings[keyshift[key]];
			if (kb && kb[0] == '+') {
				sprintf (cmd, "-%s %i\n", kb+1, key);
				Cbuf_AddText (cmd);
			}
		}
		defernormal[key] = false;
		return;
	}

//
// if not a consolekey, send to the interpreter no matter what mode is
//
	if ( ((key_dest == key_menu || key_dest == key_menu_pause) && menubound[key])
	|| (key_dest == key_console && !consolekeys[key])
	|| (key_dest == key_game && ( !con_forcedup || !consolekeys[key] ) ) )
	{
#ifdef PLATFORM_HAS_PRES_SENS_INPUTS
		if (!pressure_binding[key])
#endif
		if (oldkey == key && ((oldkeytime + 0.3) > lastkeytime))
		{
			kb = dtbindings[key];
			if (kb)
			{
				if (kb[0] == '+')
				{	// button commands add keynum as a parm
					sprintf (cmd, kb, key);
					Cbuf_AddText (cmd);
					dtfired[key] = true;
				}
				else
				{
					Cbuf_AddText (kb);
					Cbuf_AddText ("\n");
				}
			}
			oldkey = 0;
			oldkeytime = 0;
			lastkeytime = 0;
			lastkey = 0;
		}

#ifdef PLATFORM_HAS_PRES_SENS_INPUTS
		if (pressure_binding[key])
			kb = pressure_binding[key] == 2 ? holdbindings[key] : keybindings[key];
		else
#endif
		kb = defernormal[key] ? NULL : keybindings[key];
		if (kb)
		{
			if (kb[0] == '+')
			{	// button commands add keynum as a parm
				sprintf (cmd, "%s %i\n", kb, key);
				Cbuf_AddText (cmd);
			}
			else
			{
				Cbuf_AddText (kb);
				Cbuf_AddText ("\n");
			}
		}
		return;
	}

	if (!down) {
		return;		// other systems only care about key down events
	}

	if (keydown[K_SHIFT])
		key = keyshift[key];

	switch (key_dest)
	{
	case key_message:
		Key_Message (key);
		break;
	case key_menu:
	case key_menu_pause:
		Menu_KeyInput (key);
		break;

	case key_game:
	case key_console:
		Key_Console (key);
		break;
	default:
		Sys_Error ("Bad key_dest");
	}
}


/*
===================
Key_ClearStates
===================
*/
void Key_ClearStates (void)
{
	int		i;

	for (i=0 ; i<MAX_KEYS ; i++) {
#ifdef PLATFORM_HAS_PRES_SENS_INPUTS
		if (pressure_binding[i])
			Key_ReleasePressureBinding(i);
		pressure_binding[i] = 0;
		pressure_down[i] = false;
#endif
#ifdef PLATFORM_KEYBOARD_OSK
		osk_key_consumed[i] = false;
#endif
		keydown[i] = false;
		key_repeats[i] = 0;
		holdstart[i] = 0;
		holdfired[i] = false;
		defernormal[i] = false;
		dtfired[i] = false;
	}
}
