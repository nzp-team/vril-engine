/*
Copyright (C) 1996-1997 Id Software, Inc.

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
// sv_edict.c -- entity dictionary

#include "../nzportable_def.h"

#include <stdint.h>

dprograms_t		*progs;
dfunction_t		*pr_functions;
dstatement_t	*pr_statements;
globalvars_t	*pr_global_struct;

float			*pr_globals;	// same as pr_global_struct
int				pr_edict_size;	// in bytes

char 			*pr_strings;
int 			pr_strings_size;
static ddef_t	*pr_fielddefs;
static ddef_t	*pr_globaldefs;

// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes  start
cvar_t	pr_builtin_find = {"pr_builtin_find", "0", false, false};
cvar_t	pr_builtin_remap = {"pr_builtin_remap", "0", false, false};
// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes  end

unsigned short		pr_crc;

int		type_size[8] = {
	1,					// ev_void
	1,	// sizeof(string_t) / 4		// ev_string
	1,					// ev_float
	3,					// ev_vector
	1,					// ev_entity
	1,					// ev_field
	1,	// sizeof(func_t) / 4		// ev_function
	1	// sizeof(void *) / 4		// ev_pointer
};

ddef_t *ED_FieldAtOfs (int ofs);
static qboolean	ED_ParseEpair (void *base, ddef_t *key, char *s);

cvar_t	nomonsters = {"nomonsters", "0"};
cvar_t	gamecfg = {"gamecfg", "0"};
cvar_t	scratch1 = {"scratch1", "0"};
cvar_t	scratch2 = {"scratch2", "0"};
cvar_t	scratch3 = {"scratch3", "0"};
cvar_t	scratch4 = {"scratch4", "0"};
cvar_t	savedgamecfg = {"savedgamecfg", "0", true};
cvar_t	saved1 = {"saved1", "0", true};
cvar_t	saved2 = {"saved2", "0", true};
cvar_t	saved3 = {"saved3", "0", true};
cvar_t	saved4 = {"saved4", "0", true};

#define	MAX_FIELD_LEN	64
#define GEFV_CACHESIZE	8

typedef struct {
	ddef_t	*pcache;
	char	field[MAX_FIELD_LEN];
} gefv_cache;

static gefv_cache	gefvCache[GEFV_CACHESIZE];

// evaluation shortcuts
int	eval_gravity;
int eval_idealpitch, eval_pitch_speed;
int eval_path_direct_retry_time;
int eval_is_using_mouse;
int eval_auto_semiauto, eval_toggle_ads, eval_aim_hold;
int eval_spectator_target;
int eval_view_stats[MAX_CL_STATS];

// Half_life modes. Crow_bar
int	eval_renderamt, eval_rendermode, eval_rendercolor;

ddef_t *ED_FindField (char *name);

int FindFieldOffset (char *field)
{
	ddef_t	*d;

	if (!(d = ED_FindField(field)))
		return 0;

	return d->ofs*4;
}

void FindEdictFieldOffsets (void)
{
	int i;

	eval_spectator_target = FindFieldOffset("spectator_target");
	eval_gravity = FindFieldOffset ("gravity");
	eval_path_direct_retry_time = FindFieldOffset ("path_direct_retry_time");
	eval_is_using_mouse = FindFieldOffset ("is_using_mouse");
	eval_auto_semiauto = FindFieldOffset ("auto_semiauto");
	eval_toggle_ads = FindFieldOffset ("toggle_ads");
	eval_aim_hold = FindFieldOffset ("aim_hold");
	eval_view_stats[STAT_EQUIPMENT] = FindFieldOffset("equipment_state");
	for (i = 0; i < MAX_PLAYER_EQUIPMENT; i++)
		eval_view_stats[STAT_EQUIPMENT_FIRST + i] = FindFieldOffset(va("equipment_hud[%d]", i));
	eval_view_stats[STAT_VIEWMODEL2_SPIN] = FindFieldOffset("viewmodel2_spin");

    eval_idealpitch = FindFieldOffset ("idealpitch");
	eval_pitch_speed = FindFieldOffset ("pitch_speed");
	eval_renderamt   = FindFieldOffset ("renderamt");
	eval_rendermode  = FindFieldOffset ("rendermode");
    eval_rendercolor = FindFieldOffset ("rendercolor");
}

/*
=================
ED_ClearEdict

Sets everything to NULL
=================
*/
void ED_ClearEdict (edict_t *e)
{
	SV_ClearEntityAttachments(e);
	e->generation++;
	memset (e->limbs, 0, sizeof(e->limbs));
	memset (&e->v, 0, progs->entityfields * 4);
	e->free = false;
}

/*
=================
ED_Alloc

Either finds a free edict, or allocates a new one.
Try to avoid reusing an entity that was recently freed, because it
can cause the client to think the entity morphed into something else
instead of being removed and recreated, which can cause interpolated
angles and bad trails.
=================
*/
edict_t *ED_Alloc (void)
{
	int			i;
	edict_t		*e;

	for ( i=svs.maxclientslimit+1 ; i<sv.num_edicts ; i++)
	{
		e = EDICT_NUM(i);
		// the first couple seconds of server time can involve a lot of
		// freeing and allocating, so relax the replacement policy
		if (e->free && ( e->freetime < 2 || sv.time - (double)e->freetime > (double)0.5f ) )
		{
			ED_ClearEdict (e);
			return e;
		}
	}

	if (i == MAX_EDICTS)
		Sys_Error ("no free edicts");

	sv.num_edicts++;
	e = EDICT_NUM(i);
	ED_ClearEdict (e);

	return e;
}

/*
=================
ED_Free

Marks the edict as free
FIXME: walk all entities and NULL out references to this entity
=================
*/
void ED_Free (edict_t *ed)
{
	SV_ClearEntityAttachments(ed);
	ed->generation++;
	PR_ClearEntityPath (NUM_FOR_EDICT(ed));

	SV_UnlinkEdict (ed);		// unlink from world bsp

	ed->free = true;
	ed->v.model = 0;
	ed->v.takedamage = 0;
	ed->v.modelindex = 0;
	ed->v.colormap = 0;
	ed->v.skin = 0;
	ed->v.frame = 0;
	VectorCopy (vec3_origin, ed->v.origin);
	VectorCopy (vec3_origin, ed->v.angles);
	ed->v.nextthink = -1;
	ed->v.solid = 0;

	ed->freetime = sv.time;
}

//===========================================================================

/*
============
ED_GlobalAtOfs
============
*/
ddef_t *ED_GlobalAtOfs (int ofs)
{
	ddef_t		*def;
	int			i;

	for (i=0 ; i<progs->numglobaldefs ; i++)
	{
		def = &pr_globaldefs[i];
		if (def->ofs == ofs)
			return def;
	}
	return NULL;
}

/*
============
ED_FieldAtOfs
============
*/
ddef_t *ED_FieldAtOfs (int ofs)
{
	ddef_t		*def;
	int			i;

	for (i=0 ; i<progs->numfielddefs ; i++)
	{
		def = &pr_fielddefs[i];
		if (def->ofs == ofs)
			return def;
	}
	return NULL;
}

/*
============
ED_FindField
============
*/
ddef_t *ED_FindField (char *name)
{
	ddef_t		*def;
	int			i;

	for (i=0 ; i<progs->numfielddefs ; i++)
	{
		def = &pr_fielddefs[i];
		if (!strcmp(PR_GetString(def->s_name),name))
			return def;
	}
	return NULL;
}


/*
============
ED_FindGlobal
============
*/
ddef_t *ED_FindGlobal (char *name)
{
	ddef_t		*def;
	int			i;

	for (i=0 ; i<progs->numglobaldefs ; i++)
	{
		def = &pr_globaldefs[i];
		if (!strcmp(PR_GetString(def->s_name),name))
			return def;
	}
	return NULL;
}


/*
============
ED_FindFunction
============
*/
dfunction_t *ED_FindFunction (char *name)
{
	dfunction_t		*func;
	int				i;

	for (i=0 ; i<progs->numfunctions ; i++)
	{
		func = &pr_functions[i];
		if (!strcmp(PR_GetString(func->s_name),name))
			return func;
	}
	return NULL;
}

void PR_HostGameOver (void)
{
	dfunction_t *function = ED_FindFunction ("HostGameOver");

	if (!function)
	{
		Con_Printf ("The game does not support ending the match.\n");
		return;
	}

	pr_global_struct->self = EDICT_TO_PROG(sv.edicts);
	pr_global_struct->time = sv.time;
	PR_ExecuteProgram (function - pr_functions);
}

qboolean PR_ParseClientCommand (edict_t *client, char *text)
{
	ddef_t		*override;
	int			saved_self;
	float		saved_time;
	string_t	saved_command;
	qboolean	handled;

	if (!pr_global_struct->ParseClientCommand)
		return false;

	override = ED_FindGlobal ("client_parse_override");
	if (!override)
		return false;
	G_FLOAT(override->ofs) = 0;

	saved_self = pr_global_struct->self;
	saved_time = pr_global_struct->time;
	saved_command = pr_global_struct->CMD_STRING;
	pr_global_struct->self = EDICT_TO_PROG(client);
	pr_global_struct->time = sv.time;
	pr_global_struct->CMD_STRING = PR_SetString(text);
	PR_ExecuteProgram (pr_global_struct->ParseClientCommand);
	handled = G_FLOAT(override->ofs) != 0;
	pr_global_struct->self = saved_self;
	pr_global_struct->time = saved_time;
	pr_global_struct->CMD_STRING = saved_command;
	return handled;
}

float PR_GetEdictFloat (edict_t *ed, const char *field)
{
	ddef_t *def;
	static int next;
	int i;

	for (i = 0; i < GEFV_CACHESIZE; i++)
		if (gefvCache[i].field[0] && !strcmp(field, gefvCache[i].field))
			break;
	if (i < GEFV_CACHESIZE)
		def = gefvCache[i].pcache;
	else
	{
		def = ED_FindField((char *)field);
		if (field[0] && strlen(field) < MAX_FIELD_LEN)
		{
			gefvCache[next].pcache = def;
			strcpy(gefvCache[next].field, field);
			next = (next + 1) % GEFV_CACHESIZE;
		}
	}
	if (!def)
		return 0;
	return ((eval_t *)((byte *)&ed->v + def->ofs * 4))->_float;
}

/*
============
PR_ValueString
(etype_t type, eval_t *val)

Returns a string describing *data in a type specific manner
=============
*/
char *PR_ValueString (etype_t type, eval_t *val)
{
	static char	line[512];
	ddef_t		*def;
	dfunction_t	*f;

	type &= ~DEF_SAVEGLOBAL;

	switch (type)
	{
	case ev_string:
		snprintf (line, sizeof(line), "%s", PR_GetString(val->string));
		break;
	case ev_entity:
		snprintf (line, sizeof(line), "entity %i", NUM_FOR_EDICT(PROG_TO_EDICT(val->edict)) );
		break;
	case ev_function:
		f = pr_functions + val->function;
		snprintf (line, sizeof(line), "%s()", PR_GetString(f->s_name));
		break;
	case ev_field:
		def = ED_FieldAtOfs ( val->_int );
		snprintf (line, sizeof(line), ".%s", PR_GetString(def->s_name));
		break;
	case ev_void:
		snprintf (line, sizeof(line), "void");
		break;
	case ev_float:
		snprintf (line, sizeof(line), "%5.1f", (double)val->_float);
		break;
	case ev_vector:
		snprintf (line, sizeof(line), "'%5.1f %5.1f %5.1f'", (double)val->vector[0], (double)val->vector[1], (double)val->vector[2]);
		break;
	case ev_pointer:
		snprintf (line, sizeof(line), "pointer");
		break;
	default:
		snprintf (line, sizeof(line), "bad type %i", type);
		break;
	}

	return line;
}

/*
============
PR_UglyValueString

Returns a string describing *data in a type specific manner
Easier to parse than PR_ValueString
=============
*/
char *PR_UglyValueString (etype_t type, eval_t *val)
{
	static char	line[1024];
	ddef_t		*def;
	dfunction_t	*f;

	type &= ~DEF_SAVEGLOBAL;

	switch (type)
	{
	case ev_string:
		snprintf (line, sizeof(line), "%s", PR_GetString(val->string));
		break;
	case ev_entity:
		snprintf (line, sizeof(line), "%i", NUM_FOR_EDICT(PROG_TO_EDICT(val->edict)));
		break;
	case ev_function:
		f = pr_functions + val->function;
		snprintf (line, sizeof(line), "%s", PR_GetString(f->s_name));
		break;
	case ev_field:
		def = ED_FieldAtOfs ( val->_int );
		snprintf (line, sizeof(line), "%s", PR_GetString(def->s_name));
		break;
	case ev_void:
		snprintf (line, sizeof(line), "void");
		break;
	case ev_float:
		snprintf (line, sizeof(line), "%f", (double)val->_float);
		break;
	case ev_vector:
		snprintf (line, sizeof(line), "%f %f %f", (double)val->vector[0], (double)val->vector[1], (double)val->vector[2]);
		break;
	default:
		snprintf (line, sizeof(line), "bad type %i", type);
		break;
	}

	return line;
}

/*
============
PR_GlobalString

Returns a string with a description and the contents of a global,
padded to 20 field width
============
*/
char *PR_GlobalString (int ofs)
{
	char	*s;
	int		i;
	ddef_t	*def;
	void	*val;
	static char	line[512];

	val = (void *)&pr_globals[ofs];
	def = ED_GlobalAtOfs(ofs);
	if (!def)
		snprintf (line, sizeof(line), "%i(?\?\?)", ofs);
	else
	{
		s = PR_ValueString (def->type, val);
		snprintf (line, sizeof(line), "%i(%s)%s", ofs, PR_GetString(def->s_name), s);
	}

	i = strlen(line);
	for ( ; i<20 ; i++)
		strcat (line," ");
	strcat (line," ");

	return line;
}

char *PR_GlobalStringNoContents (int ofs)
{
	int		i;
	ddef_t	*def;
	static char	line[512];

	def = ED_GlobalAtOfs(ofs);
	if (!def)
		snprintf (line, sizeof(line), "%i(?\?\?)", ofs);
	else
		snprintf (line, sizeof(line), "%i(%s)", ofs, PR_GetString(def->s_name));

	i = strlen(line);
	for ( ; i<20 ; i++)
		strcat (line," ");
	strcat (line," ");

	return line;
}


/*
=============
ED_Print

For debugging
=============
*/
void ED_Print (edict_t *ed)
{
	int		l;
	ddef_t	*d;
	int		*v;
	int		i, j;
	char	*name;
	int		type;

	if (ed->free)
	{
		Con_Printf ("FREE\n");
		return;
	}

	Con_Printf("\nEDICT %i:\n", NUM_FOR_EDICT(ed));
	for (i=1 ; i<progs->numfielddefs ; i++)
	{
		d = &pr_fielddefs[i];
		name = PR_GetString(d->s_name);
		l = strlen(name);
		if (l > 1 && name[l - 2] == '_')
			continue;	// skip _x, _y, _z vars

		v = (int *)((char *)&ed->v + d->ofs*4);

	// if the value is still all 0, skip the field
		type = d->type & ~DEF_SAVEGLOBAL;

		for (j=0 ; j<type_size[type] ; j++)
			if (v[j])
				break;
		if (j == type_size[type])
			continue;

		Con_Printf ("%s",name);
		l = strlen (name);
		while (l++ < 15)
			Con_Printf (" ");

		Con_Printf ("%s\n", PR_ValueString(d->type, (eval_t *)v));
	}
}

/*
=============
ED_Write

For savegames
=============
*/
void ED_Write (FILE *f, edict_t *ed)
{
	ddef_t	*d;
	int		*v;
	int		i, j;
	char	*name;
	int		type;

	fprintf (f, "{\n");

	if (ed->free)
	{
		fprintf (f, "}\n");
		return;
	}

	for (i=1 ; i<progs->numfielddefs ; i++)
	{
		d = &pr_fielddefs[i];
		name = PR_GetString(d->s_name);
		j = strlen(name);
		if (j > 1 && name[j - 2] == '_')
			continue;	// skip _x, _y, _z vars

		v = (int *)((char *)&ed->v + d->ofs*4);

	// if the value is still all 0, skip the field
		type = d->type & ~DEF_SAVEGLOBAL;
		for (j=0 ; j<type_size[type] ; j++)
			if (v[j])
				break;
		if (j == type_size[type])
			continue;

		fprintf (f,"\"%s\" ",name);
		fprintf (f,"\"%s\"\n", PR_UglyValueString(d->type, (eval_t *)v));
	}

	fprintf (f, "}\n");
}

void ED_PrintNum (int ent)
{
	ED_Print (EDICT_NUM(ent));
}

/*
=============
ED_PrintEdicts

For debugging, prints all the entities in the current server
=============
*/
void ED_PrintEdicts (void)
{
	int		i;

	Con_Printf ("%i entities\n", sv.num_edicts);
	for (i=0 ; i<sv.num_edicts ; i++)
		ED_PrintNum (i);
}

/*
=============
ED_PrintEdict_f

For debugging, prints a single edicy
=============
*/
void ED_PrintEdict_f (void)
{
	int		i;

	i = Q_atoi (Cmd_Argv(1));
	if (i >= sv.num_edicts)
	{
		Con_Printf("Bad edict number\n");
		return;
	}
	ED_PrintNum (i);
}

/*
=============
ED_Count

For debugging
=============
*/
void ED_Count (void)
{
	int		i;
	edict_t	*ent;
	int		active, models, solid, step;

	active = models = solid = step = 0;
	for (i=0 ; i<sv.num_edicts ; i++)
	{
		ent = EDICT_NUM(i);
		if (ent->free)
			continue;
		active++;
		if (ent->v.solid)
			solid++;
		if (ent->v.model)
			models++;
		if (ent->v.movetype == MOVETYPE_STEP)
			step++;
	}

	Con_Printf ("num_edicts:%3i\n", sv.num_edicts);
	Con_Printf ("active    :%3i\n", active);
	Con_Printf ("view      :%3i\n", models);
	Con_Printf ("touch     :%3i\n", solid);
	Con_Printf ("step      :%3i\n", step);

}

/*
==============================================================================

					ARCHIVING GLOBALS

FIXME: need to tag constants, doesn't really work
==============================================================================
*/

/*
=============
ED_WriteGlobals
=============
*/
void ED_WriteGlobals (FILE *f)
{
	ddef_t		*def;
	int			i;
	char		*name;
	int			type;

	fprintf (f,"{\n");
	for (i=0 ; i<progs->numglobaldefs ; i++)
	{
		def = &pr_globaldefs[i];
		type = def->type;
		if ( !(def->type & DEF_SAVEGLOBAL) )
			continue;
		type &= ~DEF_SAVEGLOBAL;

		if (type != ev_string
		&& type != ev_float
		&& type != ev_entity)
			continue;

		name = PR_GetString(def->s_name);
		fprintf (f,"\"%s\" ", name);
		fprintf (f,"\"%s\"\n", PR_UglyValueString(type, (eval_t *)&pr_globals[def->ofs]));
	}
	fprintf (f,"}\n");
}

/*
=============
ED_ParseGlobals
=============
*/
void ED_ParseGlobals (char *data)
{
	char	keyname[64];
	ddef_t	*key;

	while (1)
	{
	// parse key
		data = COM_Parse (data);
		if (com_token[0] == '}')
			break;
		if (!data)
			Sys_Error ("EOF without closing brace");

		Q_strlcpy (keyname, com_token, sizeof(keyname));

	// parse value
		data = COM_Parse (data);
		if (!data)
			Sys_Error ("EOF without closing brace");

		if (com_token[0] == '}')
			Sys_Error ("closing brace without data");

		key = ED_FindGlobal (keyname);
		if (!key)
		{
			Con_Printf ("'%s' is not a global\n", keyname);
			continue;
		}

		if (!ED_ParseEpair ((void *)pr_globals, key, com_token))
			Host_Error ("ED_ParseGlobals: parse error");
	}
}

//============================================================================


/*
=============
ED_NewString
=============
*/
static char *ED_NewString(const char *string) 
{
	char *new, *new_p;
	int i, l;

	l = strlen(string) + 1;
	new = Hunk_Alloc(l);
	new_p = new;

	for (i = 0; i < l; i++) {
		if (string[i] == '\\' && i < l - 1) {
			i++;
			if (string[i] == 'n')
				*new_p++ = '\n';
			else
				*new_p++ = '\\';
		} else
			*new_p++ = string[i];
	}

	return new;
}


/*
=============
ED_ParseEval

Can parse either fields or globals
returns false if error
=============
*/
static qboolean	ED_ParseEpair (void *base, ddef_t *key, char *s)
{
	int		i;
	char	string[128] = {0};
	ddef_t	*def;
	char	*v, *w;
	char	*end;
	void	*d;
	dfunction_t	*func;

	d = (void *)((int *)base + key->ofs);

	switch (key->type & ~DEF_SAVEGLOBAL)
	{
		case ev_string:
			*(string_t *)d = PR_SetString(ED_NewString(s));
			break;

		case ev_float:
			*(float *)d = atof (s);
			break;

		case ev_vector:
			Q_strlcpy (string, s, sizeof(string));
			end = (char *)string + strlen(string);
			v = string;
			w = string;

			for (i = 0; i < 3 && (w <= end); i++) // ericw -- added (w <= end) check
			{
			// set v to the next space (or 0 byte), and change that char to a 0 byte
				while (v < end && *v != ' ')
					v++;
				*v = 0;
				((float *)d)[i] = atof (w);
				if (v == end)
				{
					i++;
					break;
				}
				w = v = v+1;
			}
			// ericw -- fill remaining elements to 0 in case we hit the end of string
			// before reading 3 floats.
			if (i < 3)
			{
				Con_DPrintf ("Avoided reading garbage for \"%s\" \"%s\"\n", PR_GetString(key->s_name), s);
				for (; i < 3; i++)
					((float *)d)[i] = 0.0f;
			}
			break;

		case ev_entity:
			*(int *)d = EDICT_TO_PROG(EDICT_NUM(atoi (s)));
			break;

		case ev_field:
			def = ED_FindField (s);
			if (!def)
			{
				Con_Printf ("Can't find field %s\n", s);
				return false;
			}
			*(int *)d = G_INT(def->ofs);
			break;

		case ev_function:
			func = ED_FindFunction (s);
			if (!func)
			{
				Con_Printf ("Can't find function %s\n", s);
				return false;
			}
			*(func_t *)d = func - pr_functions;
			break;

		default:
			break;
	}
	return true;
}

/*
====================
ED_ParseEdict

Parses an edict out of the given string, returning the new position
ed should be a properly initialized empty edict.
Used for initial level load and for savegames.
====================
*/
char *ED_ParseEdict (char *data, edict_t *ent)
{
	ddef_t		*key;
	qboolean	anglehack;
	qboolean	init;
	char		keyname[256];
	int			n;

	init = false;

// clear it
	if (ent != sv.edicts)	// hack
		memset (&ent->v, 0, progs->entityfields * 4);

// go through all the dictionary pairs
	while (1)
	{
	// parse key
		data = COM_Parse (data);
		if (com_token[0] == '}')
			break;
		if (!data)
			Sys_Error ("EOF without closing brace");

// anglehack is to allow QuakeEd to write single scalar angles
// and allow them to be turned into vectors. (FIXME...)
if (!strcmp(com_token, "angle"))
{
	strcpy (com_token, "angles");
	anglehack = true;
}
else
	anglehack = false;

// FIXME: change light to _light to get rid of this hack
if (!strcmp(com_token, "light"))
	strcpy (com_token, "light_lev");	// hack for single light def

		strcpy (keyname, com_token);

		// another hack to fix heynames with trailing spaces
		n = strlen(keyname);
		while (n && keyname[n-1] == ' ')
		{
			keyname[n-1] = 0;
			n--;
		}

	// parse value
		data = COM_Parse (data);
		if (!data)
			Sys_Error ("EOF without closing brace");

		if (com_token[0] == '}')
			Sys_Error ("closing brace without data");

		init = true;

// keynames with a leading underscore are used for utility comments,
// and are immediately discarded by quake
		if (keyname[0] == '_')
			continue;

		key = ED_FindField (keyname);
		if (!key)
		{
			Con_DPrintf("'%s' is not a field\n", keyname);
			continue;
		}

if (anglehack)
{
char	temp[32];
strcpy (temp, com_token);
sprintf (com_token, "0 %s 0", temp);
}

		if (!ED_ParseEpair ((void *)&ent->v, key, com_token))
			Host_Error ("ED_ParseEdict: parse error");
	}

	if (!init)
		ent->free = true;

	return data;
}


/*
================
ED_LoadFromFile

The entities are directly placed in the array, rather than allocated with
ED_Alloc, because otherwise an error loading the map would have entity
number references out of order.

Creates a server's entity / program execution context by
parsing textual entity definitions out of an ent file.

Used for both fresh maps and savegame loads.  A fresh map would also need
to call ED_CallSpawnFunctions () to let the objects initialize themselves.
================
*/
void ED_LoadFromFile (char *data)
{
	edict_t		*ent = NULL;
	int			inhibit = 0;
	dfunction_t	*func;
	dfunction_t	*checkspawn;
	char			spawnfuncname[256];

	pr_global_struct->time = sv.time;
	checkspawn = ED_FindFunction("CheckSpawn");

// parse ents
	while (1)
	{
// parse the opening brace
		data = COM_Parse (data);
		if (!data)
			break;
		if (com_token[0] != '{')
			Sys_Error ("found %s when expecting {",com_token);

		if (!ent)
			ent = EDICT_NUM(0);
		else
			ent = ED_Alloc ();
		data = ED_ParseEdict (data, ent);

//
// immediately call spawn function
//
		if (!ent->v.classname)
		{
			Con_Printf ("No classname for:\n");
			ED_Print (ent);
			ED_Free (ent);
			continue;
		}

		// look for the spawn function
		snprintf(spawnfuncname, sizeof(spawnfuncname), "spawnfunc_%s",
			PR_GetString(ent->v.classname));
		func = ED_FindFunction(spawnfuncname);
		if (!func)
			func = ED_FindFunction(PR_GetString(ent->v.classname));

		pr_global_struct->self = EDICT_TO_PROG(ent);

		if (checkspawn)
		{
			G_FUNCTION(OFS_PARM0) = func ? func - pr_functions : 0;
			PR_ExecuteProgram (checkspawn - pr_functions);
			continue;
		}

		if (!func)
		{
			Con_Printf ("No spawn function for:\n");
			ED_Print (ent);
			ED_Free (ent);
			continue;
		}

		PR_ExecuteProgram (func - pr_functions);
	}

	Con_DPrintf ("%i entities inhibited\n", inhibit);
}

func_t	EndFrame;
void PR_InitStringTable(void);
static void PR_ForgetString(char *value);
static float *pr_initial_globals;
static int pr_initial_globals_count;

typedef struct pr_zoned_string_s
{
	struct pr_zoned_string_s *next;
	struct pr_zoned_string_s **prev;
} pr_zoned_string_t;

static pr_zoned_string_t *pr_zoned_strings;

static void PR_ClearZonedStrings (void)
{
	pr_zoned_string_t *string;

	while ((string = pr_zoned_strings) != NULL)
	{
		pr_zoned_strings = string->next;
		Z_Free (string);
	}
}

char *PR_ZoneString (const char *value)
{
	pr_zoned_string_t *string;
	char *copy;

	string = Z_Malloc (sizeof(*string) + strlen(value) + 1);
	string->next = pr_zoned_strings;
	string->prev = &pr_zoned_strings;
	if (string->next)
		string->next->prev = &string->next;
	pr_zoned_strings = string;

	copy = (char *)(string + 1);
	strcpy (copy, value);
	return copy;
}

void PR_UnzoneString (char *value)
{
	pr_zoned_string_t *string = ((pr_zoned_string_t *)value) - 1;

	PR_ForgetString(value);

	*string->prev = string->next;
	if (string->next)
		string->next->prev = string->prev;
	Z_Free (string);
}
/*
===============
PR_LoadProgs
===============
*/
void PR_LoadProgs (void)
{
	PR_ClearRegisteredUseprints ();
	PR_ClearHUDConfig ();
	PR_JSONClear ();
	dfunction_t	*f;
	int		i;
// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes/Firestorm  start
	int 	j;
	int		funcno;
	char	*funcname;
// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes/Firestorm  end

// flush the non-C variable lookup cache
	for (i=0 ; i<GEFV_CACHESIZE ; i++)
		gefvCache[i].field[0] = 0;

	CRC_Init (&pr_crc);

	progs = (dprograms_t *)COM_LoadHunkFile ("progs.dat");

	if (!progs) {
		Sys_Error("couldn't load progs.dat");
		Host_Error ("couldn't load progs.dat");
	}

	Con_DPrintf ("Programs occupy %iK.\n", com_filesize/1024);

	for (i=0 ; i<com_filesize ; i++)
		CRC_ProcessByte (&pr_crc, ((byte *)progs)[i]);

// byte swap the header
	for (i=0 ; i < (int)sizeof(*progs)/4 ; i++)
		((int *)progs)[i] = LittleLong ( ((int *)progs)[i] );

	pr_functions = (dfunction_t *)((byte *)progs + progs->ofs_functions);
	pr_strings = (char *)progs + progs->ofs_strings;
	pr_strings_size = progs->numstrings;

	if (progs->ofs_strings + pr_strings_size >= com_filesize)
		Host_Error ("progs.dat strings go past end of file\n");

	PR_InitStringTable ();
	pr_globaldefs = (ddef_t *)((byte *)progs + progs->ofs_globaldefs);
	pr_fielddefs = (ddef_t *)((byte *)progs + progs->ofs_fielddefs);
	pr_statements = (dstatement_t *)((byte *)progs + progs->ofs_statements);

	pr_global_struct = (globalvars_t *)((byte *)progs + progs->ofs_globals);
	pr_globals = (float *)pr_global_struct;

// byte swap the lumps
	for (i=0 ; i<progs->numstatements ; i++)
	{
		pr_statements[i].op = LittleShort(pr_statements[i].op);
		pr_statements[i].a = LittleShort(pr_statements[i].a);
		pr_statements[i].b = LittleShort(pr_statements[i].b);
		pr_statements[i].c = LittleShort(pr_statements[i].c);
	}

// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes/Firestorm  start
	// initialize function numbers for PROGS.DAT
	pr_numbuiltins = 0;
	pr_builtins = NULL;
	if (pr_builtin_remap.value)
	{
		// remove all previous assigned function numbers
		for ( j=1 ; j < pr_ebfs_numbuiltins; j++)
		{
			pr_ebfs_builtins[j].funcno = 0;
		}
	}
	else
	{
		// use default function numbers
		for ( j=1 ; j < pr_ebfs_numbuiltins; j++)
		{
			pr_ebfs_builtins[j].funcno = pr_ebfs_builtins[j].default_funcno;
			// determine highest builtin number (when NOT remapped)
			if (pr_ebfs_builtins[j].funcno > pr_numbuiltins)
			{
				pr_numbuiltins = pr_ebfs_builtins[j].funcno;
			}
		}
	}
// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes/Firestorm  end

	for (i=0 ; i<progs->numfunctions; i++)
	{
	pr_functions[i].first_statement = LittleLong (pr_functions[i].first_statement);
	pr_functions[i].parm_start = LittleLong (pr_functions[i].parm_start);
	pr_functions[i].s_name = LittleLong (pr_functions[i].s_name);
	pr_functions[i].s_file = LittleLong (pr_functions[i].s_file);
	pr_functions[i].numparms = LittleLong (pr_functions[i].numparms);
	pr_functions[i].locals = LittleLong (pr_functions[i].locals);
// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes/Firestorm  start
		if (pr_builtin_remap.value)
		{
			if (pr_functions[i].first_statement < 0)	// builtin function
			{
				funcno = -pr_functions[i].first_statement;
				funcname = pr_strings + pr_functions[i].s_name;

				// search function name
				for ( j=1 ; j < pr_ebfs_numbuiltins ; j++)
				{
					if (!(Q_strcasecmp(funcname, pr_ebfs_builtins[j].funcname)))
					{
						break;	// found
					}
				}

				if (j < pr_ebfs_numbuiltins)	// found
				{
					pr_ebfs_builtins[j].funcno = funcno;
				}
				else
				{
					Con_DPrintf("Can not assign builtin number #%i to %s - function unknown\n", funcno, funcname);
				}
			}
		}
// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes/Firestorm  end
	}
// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes/Firestorm  start
	if (pr_builtin_remap.value)
	{
		// check for unassigned functions and try to assign their default function number
		for ( i=1 ; i < pr_ebfs_numbuiltins; i++)
		{
			if ((!pr_ebfs_builtins[i].funcno) && (pr_ebfs_builtins[i].default_funcno))	// unassigned and has a default number
			{
				// check if default number is already assigned to another function
				for ( j=1 ; j < pr_ebfs_numbuiltins; j++)
				{
					if (pr_ebfs_builtins[j].funcno == pr_ebfs_builtins[i].default_funcno)
					{
						break;	// number already assigned to another builtin function
					}
				}

				if (j < pr_ebfs_numbuiltins)	// already assigned
				{
					Con_DPrintf("Can not assign default builtin number #%i to %s - number is already assigned to %s\n",
					pr_ebfs_builtins[i].default_funcno, pr_ebfs_builtins[i].funcname, pr_ebfs_builtins[j].funcname);
				}
				else
				{
					pr_ebfs_builtins[i].funcno = pr_ebfs_builtins[i].default_funcno;
				}
			}
			// determine highest builtin number (when remapped)
			if (pr_ebfs_builtins[i].funcno > pr_numbuiltins)
			{
				pr_numbuiltins = pr_ebfs_builtins[i].funcno;
			}
		}
	}
	pr_numbuiltins++;

	// allocate and initialize builtin list for execution time
	pr_builtins = Hunk_AllocName (pr_numbuiltins*sizeof(builtin_t), "builtins");
	for ( i=0 ; i < pr_numbuiltins ; i++)
	{
		pr_builtins[i] = pr_ebfs_builtins[0].function;
	}

	// create builtin list for execution time and set cvars accordingly
	Cvar_Set("pr_builtin_find", "0");
//	Cvar_Set("pr_checkextension", "0");	// 2001-10-20 Extension System by Lord Havoc/Maddes (DP compatibility)
	for ( j=1 ; j < pr_ebfs_numbuiltins ; j++)
	{
		if (pr_ebfs_builtins[j].funcno)	// only put assigned functions into builtin list
		{
			pr_builtins[pr_ebfs_builtins[j].funcno] = pr_ebfs_builtins[j].function;
		}

		if (pr_ebfs_builtins[j].default_funcno == PR_DEFAULT_FUNCNO_BUILTIN_FIND)
		{
			Cvar_SetValue("pr_builtin_find", pr_ebfs_builtins[j].funcno);
		}

// 2001-10-20 Extension System by Lord Havoc/Maddes (DP compatibility)  start
// not implemented yet
/*
		if (pr_ebfs_builtins[j].default_funcno == PR_DEFAULT_FUNCNO_EXTENSION_FIND)
		{
			Cvar_SetValue("pr_checkextension", pr_ebfs_builtins[j].funcno);
		}
*/
// 2001-10-20 Extension System by Lord Havoc/Maddes (DP compatibility)  end
	}
// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes/Firestorm  end

	for (i=0 ; i<progs->numglobaldefs ; i++)
	{
		pr_globaldefs[i].type = LittleShort (pr_globaldefs[i].type);
		pr_globaldefs[i].ofs = LittleShort (pr_globaldefs[i].ofs);
		pr_globaldefs[i].s_name = LittleLong (pr_globaldefs[i].s_name);
	}

	for (i=0 ; i<progs->numfielddefs ; i++)
	{
		pr_fielddefs[i].type = LittleShort (pr_fielddefs[i].type);
		if (pr_fielddefs[i].type & DEF_SAVEGLOBAL)
			Sys_Error ("pr_fielddefs[i].type & DEF_SAVEGLOBAL");
		pr_fielddefs[i].ofs = LittleShort (pr_fielddefs[i].ofs);
		pr_fielddefs[i].s_name = LittleLong (pr_fielddefs[i].s_name);
	}

	for (i=0 ; i<progs->numglobals ; i++)
		((int *)pr_globals)[i] = LittleLong (((int *)pr_globals)[i]);

	pr_edict_size = progs->entityfields * 4 + sizeof(edict_t) - sizeof(entvars_t);

	// round off to next highest whole word address (esp for Alpha)
	// this ensures that pointers in the engine data area are always
	// properly aligned
	pr_edict_size += sizeof(void *) - 1;
	pr_edict_size &= ~(sizeof(void *) - 1);

   	FindEdictFieldOffsets ();
	EndFrame = 0;

	if ((f = ED_FindFunction ("EndFrame")) != NULL)
		EndFrame = (func_t)(f - pr_functions);

	PR_ClearZonedStrings ();
	pr_initial_globals_count = progs->numglobals;
	pr_initial_globals = Hunk_AllocName (
		pr_initial_globals_count * sizeof(*pr_initial_globals), "pr_globals");
	memcpy (pr_initial_globals, pr_globals,
		pr_initial_globals_count * sizeof(*pr_initial_globals));
}

void PR_ResetProgs (void)
{
	PR_ClearRegisteredUseprints ();
	PR_ClearHUDConfig ();
	PR_JSONClear ();
	if (!pr_initial_globals || pr_initial_globals_count != progs->numglobals)
		Host_Error ("PR_ResetProgs: no initial globals snapshot");

	memcpy (pr_globals, pr_initial_globals, pr_initial_globals_count * sizeof(*pr_initial_globals));
	PR_ClearZonedStrings ();
	PR_InitStringTable ();
	memset (gefvCache, 0, sizeof(gefvCache));
}

// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes  start
/*
=============
PR_BuiltInList_f

For debugging, prints all builtin functions with assigned and default number
=============
*/
void PR_BuiltInList_f (void)
{
	int		i;
	char	*partial;
	int		len;
	int		count;

	if (Cmd_Argc() > 1)
	{
		partial = Cmd_Argv (1);
		len = strlen(partial);
	}
	else
	{
		partial = NULL;
		len = 0;
	}

	count=0;
	for (i=1; i < pr_ebfs_numbuiltins; i++)
	{
		if (partial && Q_strncasecmp (partial, pr_ebfs_builtins[i].funcname, len))
		{
			continue;
		}
		count++;
		Con_Printf ("%i(%i): %s\n", pr_ebfs_builtins[i].funcno, pr_ebfs_builtins[i].default_funcno, pr_ebfs_builtins[i].funcname);
	}

	Con_Printf ("------------\n");
	if (partial)
	{
		Con_Printf ("%i beginning with \"%s\" out of ", count, partial);
	}
	Con_Printf ("%i builtin functions\n", i);
}
// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes  end

/*
===============
PR_Init
===============
*/
void PR_Init (void)
{
	Cmd_AddCommand ("edict", ED_PrintEdict_f);
	Cmd_AddCommand ("edicts", ED_PrintEdicts);
	Cmd_AddCommand ("edictcount", ED_Count);
	Cmd_AddCommand ("profile", PR_Profile_f);
	Cvar_RegisterVariable (&nomonsters);
	Cvar_RegisterVariable (&gamecfg);
	Cvar_RegisterVariable (&scratch1);
	Cvar_RegisterVariable (&scratch2);
	Cvar_RegisterVariable (&scratch3);
	Cvar_RegisterVariable (&scratch4);
	Cvar_RegisterVariable (&savedgamecfg);
	Cvar_RegisterVariable (&saved1);
	Cvar_RegisterVariable (&saved2);
	Cvar_RegisterVariable (&saved3);
	Cvar_RegisterVariable (&saved4);
	// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes  start
	Cvar_RegisterVariable (&pr_builtin_find);
	Cvar_RegisterVariable (&pr_builtin_remap);
	Cmd_AddCommand ("builtinlist", PR_BuiltInList_f);	// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes
	// 2001-09-14 Enhanced BuiltIn Function System (EBFS) by Maddes  end
}


edict_t *EDICT_NUM(int n)
{
	if (n < 0 || n >= sv.max_edicts)
		Sys_Error ("bad number %i", n);
	return (edict_t *)((byte *)sv.edicts+ (n)*pr_edict_size);
}

int NUM_FOR_EDICT(edict_t *e)
{
	int		b;

	b = (byte *)e - (byte *)sv.edicts;
	b = b / pr_edict_size;

	if (b < 0 || b >= sv.num_edicts)
		Sys_Error ("bad pointer");
	return b;
}

#define PR_STRTBL_CHUNK 256
static char **pr_strtbl = NULL;
static int pr_strtbl_size;
static int num_prstr;

static void PR_ForgetString(char *value)
{
    int i;
    for (i = 0; i < num_prstr; i++) {
        if (pr_strtbl[i] == value) pr_strtbl[i] = NULL;
	}
}


void PR_InitStringTable(void) 
{
    if (pr_strtbl) {
        Z_Free(pr_strtbl);
        pr_strtbl = NULL;
    }
    pr_strtbl_size = 0;
    num_prstr = 0;
}

char *PR_GetString(int num) 
{
    char *s = "";

    if (num >= 0 && num < pr_strings_size - 1) {
        s = pr_strings + num;
	} else if (num < 0 && num >= -num_prstr) {
        s = pr_strtbl[-num - 1];
        if (!s)
			Host_Error("PR_GetString: freed string handle %d", num);
	} else {
		const char *function_name = "<outside QCVM>";
		int opcode = -1;
		int operand_a = 0;
		int operand_b = 0;
		int operand_c = 0;

		if (pr_xfunction && pr_xfunction->s_name >= 0
			&& pr_xfunction->s_name < pr_strings_size - 1)
			function_name = pr_strings + pr_xfunction->s_name;
		if (pr_xstatement >= 0 && pr_xstatement < progs->numstatements)
		{
			dstatement_t *statement = &pr_statements[pr_xstatement];
			opcode = statement->op;
			operand_a = statement->a;
			operand_b = statement->b;
			operand_c = statement->c;
		}
		Host_Error("%s: invalid string offset %d (%d to %d valid); "
			"QC %s statement %d opcode %d (%d, %d, %d)\n",
			__func__, num, -num_prstr, pr_strings_size - 2,
			function_name, pr_xstatement, opcode,
			operand_a, operand_b, operand_c);
	}

    return s;
}

int PR_SetString(char *s) 
{
	uintptr_t address = (uintptr_t)s;
	uintptr_t strings_address = (uintptr_t)pr_strings;
	uintptr_t offset;
    int i, vacant = -1;

    if (!s) 
		return 0;
	if (pr_strings_size < 2
		|| address < strings_address
		|| (offset = address - strings_address) > (uintptr_t)(pr_strings_size - 2)) {
        for (i = 0; i < num_prstr; i++) {
            if (pr_strtbl[i] == s) return -i - 1;
            if (!pr_strtbl[i] && vacant < 0) vacant = i;
        }
        if (vacant >= 0) {
            pr_strtbl[vacant] = s;
            return -vacant - 1;
        }
        if (num_prstr == pr_strtbl_size) {
            pr_strtbl_size += PR_STRTBL_CHUNK;
            pr_strtbl = Z_Realloc(pr_strtbl, pr_strtbl_size * sizeof(char *));
        }
        pr_strtbl[num_prstr] = s;
        num_prstr++;
        return -num_prstr;
    }
	return (int)offset;
}
