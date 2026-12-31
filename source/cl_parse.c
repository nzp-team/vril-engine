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
// cl_parse.c  -- parse a message received from the server

#include "nzportable_def.h"
#include "menu/menu_defs.h"
#include "net_room_listing.h"
#ifdef MENU_COOPERATIVE
#include "coop_room.h"
#endif

extern double hud_maxammo_starttime;
extern double hud_maxammo_endtime;
extern int current_gamemode;

extern cvar_t scr_whiteflash;
qboolean 			crosshair_pulse_grenade;


char *svc_strings[] =
{
	"svc_bad",
	"svc_nop",
	"svc_disconnect",
	"svc_updatestat",
	"svc_version",		// [long] server version
	"svc_setview",		// [short] entity number
	"svc_sound",			// <see code>
	"svc_time",			// [float] server time
	"svc_print",			// [string] null terminated string
	"svc_stufftext",		// [string] stuffed into client's console buffer
						// the string should be \n terminated
	"svc_setangle",		// [vec3] set the view angle to this absolute value

	"svc_serverinfo",		// [long] version
						// [string] signon string
						// [string]..[0]model cache [string]...[0]sounds cache
						// [string]..[0]item cache
	"svc_lightstyle",		// [byte] [string]
	"svc_updatename",		// [byte] [string]
	"svc_updatepoints",	// [byte] [short]
	"svc_clientdata",		// <shortbits + data>
	"svc_stopsound",		// <see code>
	"",	// [byte] [byte]
	"svc_particle",		// [vec3] <variable>
	"svc_damage",			// [byte] impact [byte] blood [vec3] from

	"svc_spawnstatic",
	"OBSOLETE svc_spawnbinary",
	"svc_spawnbaseline",

	"svc_temp_entity",		// <variable>
	"svc_setpause",
	"svc_signonnum",
	"svc_centerprint",
	"svc_spawnstaticsound",
	"svc_intermission",
	"svc_finale",			// [string] music [string] text
	"svc_cdtrack",			// [byte] track [byte] looptrack
	"svc_sellscreen",
	"svc_cutscene",
	"svc_weaponfire",
	"svc_hitmark",
	"svc_skybox",		   // [string] skyname
	"svc_useprint",
	"svc_updatekills",
	"svc_limbupdate",
    "svc_fog",    // 41		// [byte] start [byte] end [byte] red [byte] green [byte] blue [float] time
    "svc_bspdecal", //42     // [string] name [byte] decal_size [coords] pos
    "svc_achievement",
	"svc_songegg",
	"svc_hudtoast",
	"svc_pulse",
	"svc_bettyprompt",
	"svc_playername",
	"svc_doubletap",
	"svc_screenflash",
	"svc_lockviewmodel",
	"svc_rumble",
	"svc_gamemode",
	"svc_roundcolor",
	"svc_perkorientation",
	"svc_updatescorestats",
	"svc_registeruseprint",
	"svc_hudconfig",
	[svc_spawnstatic2] = "svc_spawnstatic2",
	[svc_equipmentname] = "svc_equipmentname",
	[svc_bankbalance] = "svc_bankbalance",
	[svc_lockerweapon] = "svc_lockerweapon",
	[svc_inventory] = "svc_inventory",
	[svc_progresslabel] = "svc_progresslabel",
	[svc_gameovercamera] = "svc_gameovercamera",
	[svc_playerstate] = "svc_playerstate",
	[svc_spectator] = "svc_spectator",
	[svc_matchloading] = "svc_matchloading",
	[svc_cooplobby] = "svc_cooplobby",
	[svc_chat] = "svc_chat",
	[svc_playernotice] = "svc_playernotice",
	[svc_entitybaselines] = "svc_entitybaselines",
	[svc_submodelcrc] = "svc_submodelcrc"
};

//=============================================================================

/*
===============
CL_EntityNum

This error checks and tracks the total number of entities
===============
*/
entity_t	*CL_EntityNum (int num)
{
	if (num >= cl.num_entities)
	{
		if (num >= MAX_EDICTS)
			Host_Error ("CL_EntityNum: %i is an invalid number",num);
		while (cl.num_entities<=num)
		{
			cl_entities[cl.num_entities].colormap = vid.colormap;
			cl.num_entities++;
		}
	}

	return &cl_entities[num];
}


/*
==================
CL_ParseStartSoundPacket
==================
*/
void CL_ParseStartSoundPacket(void)
{
    vec3_t  pos;
    int 	channel, ent;
    int 	sound_num;
    int 	volume;
    int 	field_mask;
    float 	attenuation;
    int     speedpct, flags;
 	int		i;

    field_mask = MSG_ReadByte();

	if (field_mask & SND_VOLUME)
		volume = MSG_ReadByte ();
	else
		volume = DEFAULT_SOUND_PACKET_VOLUME;

	if (field_mask & SND_ATTENUATION)
		attenuation = MSG_ReadByte () / 64.0;
	else
		attenuation = DEFAULT_SOUND_PACKET_ATTENUATION;

	speedpct = field_mask & SND_SPEED ? MSG_ReadByte() : DEFAULT_SOUND_PACKET_SPEED;
	if (speedpct <= 0)
		Host_Error ("CL_ParseStartSoundPacket: invalid sound speed");

	flags = field_mask & SND_FOLLOW ? SOUNDFLAG_FOLLOW : 0;
	if (field_mask & SND_NODISTANCE)
		flags |= SOUNDFLAG_NODISTANCE;

	if (field_mask & SND_KEEP_INAUDIBLE)
		flags |= SOUNDFLAG_KEEP_INAUDIBLE;

	channel = MSG_ReadShort ();
	sound_num = MSG_ReadShort ();

	ent = channel >> 3;
	channel &= 7;

	if (ent >= MAX_EDICTS)
		Host_Error ("CL_ParseStartSoundPacket: ent = %i", ent);

	if (sound_num <= 0 || sound_num >= MAX_SOUNDS)
		Host_Error ("CL_ParseStartSoundPacket: sound = %i", sound_num);

	for (i=0 ; i<3 ; i++)
		pos[i] = MSG_ReadCoord ();

    S_StartSoundEx (ent, channel, cl.sound_precache[sound_num], pos, volume/255.0, attenuation, speedpct, flags);
}

/*
==================
CL_ParseBSPDecal

Spawn decals on map
Crow_bar.
==================
*/
void CL_ParseBSPDecal (void)
{
	vec3_t		pos;
	int			decal_size;
	char        *texname;

    texname     = MSG_ReadString ();
    decal_size  = MSG_ReadByte   ();
	pos[0]      = MSG_ReadCoord  ();
    pos[1]      = MSG_ReadCoord  ();
    pos[2]      = MSG_ReadCoord  ();

	if(!texname)
		return;

	Con_DPrintf("BSPDECAL[tex: %s size: %i pos: %f %f %f]\n", texname, decal_size,
		(double)pos[0], (double)pos[1], (double)pos[2]);

	R_SpawnDecalBSP(pos, texname, decal_size);
}

static byte cl_loading_message[NET_MAXMESSAGE];
static int cl_loading_message_size;

void CL_ClearLoadingMessage (void)
{
	cl_loading_message_size = 0;
}

qboolean CL_TakeLoadingMessage (void)
{
	if (!cl_loading_message_size)
		return false;

	SZ_Clear (&net_message);
	SZ_Write (&net_message, cl_loading_message, cl_loading_message_size);
	CL_ClearLoadingMessage ();
	return true;
}

/*
==================
CL_KeepaliveMessage

Allow extended precaching while connected to a remote server.
==================
*/
void CL_KeepaliveMessage (void)
{
	static double lastmsg;
	double time;
	int ret, cursor, size;
	qboolean badread;
	sizebuf_t old, message;
	byte nop = clc_nop;

	if (sv.active || cls.demoplayback)
		return;

	if (!cl_loading_message_size)
	{
		old = net_message;
		cursor = msg_readcount;
		badread = msg_badread;
		net_message.data = cl_loading_message;
		net_message.maxsize = sizeof(cl_loading_message);
		net_message.cursize = 0;

		do
			ret = CL_GetMessage ();
		while (ret == 2);

		size = net_message.cursize;
		net_message = old;
		msg_readcount = cursor;
		msg_badread = badread;

		if (ret == -1 || (ret == 1 && size == 1 && cl_loading_message[0] == svc_disconnect))
			Host_EndGame ("Server disconnected while loading\n");

		// Parse reliable messages after the current sign-on packet.
		if (ret == 1)
			cl_loading_message_size = size;
	}

	time = Sys_FloatTime ();
	if (time - lastmsg < 5 || !NET_CanSendMessage (cls.netcon))
		return;

	lastmsg = time;
	memset (&message, 0, sizeof(message));
	message.data = &nop;
	message.maxsize = message.cursize = sizeof(nop);
	NET_SendMessage (cls.netcon, &message);
}

/*
==================
CL_ParseServerInfo
==================
*/

void CL_UpdateLoadingScreen(qboolean force)
{
	static double last_update_time;
	double current_time = Sys_FloatTime();
	double lscreen_update_ms = LoadingScreen_IntroComplete() ? 0.100 : (1.0 / 30.0);

	if (!force && current_time >= last_update_time && current_time - last_update_time < lscreen_update_ms)
		return;

	SCR_UpdateScreen();
	last_update_time = current_time;
}

void CL_ParseServerInfo (void)
{
	char	*str;
	int		i;
	int		nummodels, numsounds;
	char	model_precache[MAX_MODELS][MAX_QPATH];
	char	sound_precache[MAX_SOUNDS][MAX_QPATH];
	double precache_start = Sys_FloatTime ();

	//void R_PreMapLoad (char *);

	//char	mapname[MAX_QPATH];

	Con_DPrintf ("Serverinfo packet received.\n");
	//Con_Printf ("Serverinfo packet received.\n");
//
// wipe the client_state_t struct
//
	CL_ClearState ();

// parse protocol version number
	i = MSG_ReadLong ();
	if (i != PROTOCOL_VERSION)
	{
		Con_Printf ("Server returned version %i, not %i", i, PROTOCOL_VERSION);
		return;
	}

// parse maxclients
	cl.maxclients = MSG_ReadByte ();
	if (cl.maxclients < 1 || cl.maxclients > MAX_SCOREBOARD)
	{
		Con_Printf("Bad maxclients (%u) from server\n", cl.maxclients);
		return;
	}
	cl.score_slots = MSG_ReadByte ();
	if (cl.score_slots < cl.maxclients || cl.score_slots > MAX_SCOREBOARD)
		Host_Error("Bad scoreboard slot count");

// parse gametype
	cl.gametype = MSG_ReadByte ();

// parse signon message
	str = MSG_ReadString ();
	strncpy (cl.levelname, str, sizeof(cl.levelname)-1);

// seperate the printfs so the server message can have a color
	Con_Printf("\n\n\35\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\36\37\n\n");
	Con_Printf ("%c%s\n", 2, str);

//
// first we go through and touch all of the precache data that still
// happens to be in the cache, so precaching something else doesn't
// needlessly purge it
//

// precache models
	for (i=0 ; i<NUM_MODELINDEX ; i++)
		cl_modelindex[i] = -1;

// precache models
	memset (cl.model_precache, 0, sizeof(cl.model_precache));
	//Con_Printf("GotModelsToLoad: ");
	for (nummodels=1 ; ; nummodels++)
	{
		str = MSG_ReadString ();

		if (!str[0])
			break;

		if (nummodels==MAX_MODELS)
		{
			Con_Printf ("Server sent too many model precaches\n");
			return;
		}

		Q_strncpyz (model_precache[nummodels], str, sizeof(model_precache[nummodels]));
		//Con_Printf("%i,",nummodels);

		Mod_TouchModel (str);

		if (!strcmp(model_precache[nummodels], "models/player.mdl"))
			cl_modelindex[mi_player] = nummodels;
		else if (!strcmp(model_precache[nummodels], "progs/flame.mdl"))
			cl_modelindex[mi_flame1] = nummodels;
		else if (!strcmp(model_precache[nummodels], "progs/flame2.mdl"))
			cl_modelindex[mi_flame2] = nummodels;
  }

// precache sounds
	//Con_Printf("Got Sounds to load: ");
	memset (cl.sound_precache, 0, sizeof(cl.sound_precache));
	for (numsounds=1 ; ; numsounds++)
	{

		str = MSG_ReadString ();
		if (!str[0])
			break;
		if (numsounds==MAX_SOUNDS)
		{
			Con_Printf ("Server sent too many sound precaches\n");
			return;
		}
		strcpy (sound_precache[numsounds], str);
		S_TouchSound (str);
		//Con_Printf("%i,",numsounds);
	}
	//Con_Printf("\n");
    //COM_StripExtension (COM_SkipPath(model_precache[1]), mapname);
	//R_PreMapLoad (mapname);

//
// now we try to load everything else until a cache allocation fails
//

   loading_num_step = loading_num_step +nummodels + numsounds;
   loading_step = 1;
	LoadingScreen_BeginProgressPhase(0.45f, 0.80f, nummodels - 1);
	CL_UpdateLoadingScreen(true);

	//Con_Printf("Loaded Model: ");

	for (i=1 ; i<nummodels ; i++)
	{
		cl.model_precache[i] = Mod_ForName (model_precache[i], false);

		// rbaldwin2 -- At last resort use a missing model
		if (cl.model_precache[i] == NULL)
		{
			cl.model_precache[i] = Mod_ForName("models/missing_model.mdl", false);
		}

		if (cl.model_precache[i] == NULL)
		{
			Con_Printf("Model %s not found\n", model_precache[i]);
			loading_cur_step++;
			LoadingScreen_AdvanceProgress();
			return;
		}
		CL_KeepaliveMessage ();
		loading_cur_step++;
		LoadingScreen_AdvanceProgress();
		//Con_Printf("%i,",i);
		CL_UpdateLoadingScreen(false);
	}

	//Con_Printf("\n");
	//Con_Printf("Total Models loaded: %i\n",nummodels);

	// load the extra "no-flamed-torch" model
	//cl.model_precache[nummodels] = Mod_ForName ("progs/flame0.mdl", false);
	//cl_modelindex[mi_flame0] = nummodels++;

	loading_step = 4;
	LoadingScreen_BeginProgressPhase(0.80f, 0.98f, numsounds - 1);
	CL_UpdateLoadingScreen(true);

	S_BeginPrecaching ();
	//Con_Printf("Loaded Sounds: ");
	for (i=1 ; i<numsounds ; i++)
	{
		cl.sound_precache[i] = S_PrecacheSound (sound_precache[i]);
		CL_KeepaliveMessage ();
		loading_cur_step++;
		LoadingScreen_AdvanceProgress();
		//Con_Printf("%i,",i);
		CL_UpdateLoadingScreen(false);
	}
	S_EndPrecaching ();

	//Con_Printf("...\n");
	//Con_Printf("Total Sounds Loaded: %i\n",numsounds);
	CL_UpdateLoadingScreen(true);

	LoadingScreen_CompleteProgress();

// local state
	cl_entities[0].model = cl.worldmodel = cl.model_precache[1];

	if (!vid_headless)
		R_NewMap ();

	Hunk_Check ();		// make sure nothing is hurt
	if (!vid_headless)
		HUD_NewMap ();
	LoadingScreen_MarkPrecacheComplete();
	if (cls.netcon && cls.netcon->driver != 0)
		Con_Printf ("Client: loaded %d models and %d sounds in %.1fs\n", nummodels - 1, numsounds - 1, Sys_FloatTime () - precache_start);

}


/*
==================
CL_ParseUpdate

Parse an entity update message from the server
If an entities model or origin changes from frame to frame, it must be
relinked.  Other attributes can change without relinking.
==================
*/
int	bitcounts[16];

static int CL_ModelFrame (const model_t *model, int frame)
{
	return model && model->type == mod_sprite && model->numframes == 1 ? 0 : frame;
}

static void CL_ParseEntityUpdate (int num, int bits)
{
	int			i;
	model_t		*model;
	int			modnum;
	qboolean	forcelink;
	entity_t	*ent;
	int frame;

	if (cls.signon == SIGNONS - 1)
	{	// first update is the final signon stage
		Con_DPrintf("First Update\n");
		cls.signon = SIGNONS;
		CL_SignonReply (); //disabling this temp-mortem
	}
	ent = CL_EntityNum (num);

	for (i=0 ; i<16 ; i++)
		if (bits&(1<<i))
			bitcounts[i]++;

	if (ent->msgtime != cl.mtime[1])
		forcelink = true;	// no previous frame to lerp from
	else
		forcelink = false;

	ent->msgtime = cl.mtime[0];

	if (bits & U_MODEL)
	{
		modnum = MSG_ReadShort ();
		if (modnum >= MAX_MODELS)
			Host_Error ("CL_ParseModel: bad modnum");
	}
	else
		modnum = ent->baseline.modelindex;

	model = cl.model_precache[modnum];
	if (model != ent->model)
	{
		ent->model = model;
	// automatic animation (torches, etc) can be either all together
	// or randomized
		if (model)
		{
			if (model->synctype == ST_RAND)
				ent->syncbase = (float)(rand()&0x7fff) / 0x7fff;
			else
				ent->syncbase = 0.0;
		}
		else
			forcelink = true;	// hack to make null model players work
	}

	frame = (bits & U_FRAME) ? MSG_ReadByte () : ent->baseline.frame;
	ent->frame = CL_ModelFrame (model, frame);

	if (bits & U_COLORMAP)
		i = MSG_ReadByte();
	else
		i = ent->baseline.colormap;
	if (!i)
		ent->colormap = vid.colormap;
	else
	{
		if (i > cl.score_slots)
			Sys_Error ("i >= cl.score_slots");
	}

	if (bits & U_SKIN)
		ent->skinnum = MSG_ReadByte();
	else
		ent->skinnum = ent->baseline.skin;

	if (bits & U_EFFECTS)
		ent->effects = MSG_ReadShort();
	else
		ent->effects = ent->baseline.effects;

// shift the known values for interpolation
	VectorCopy (ent->msg_origins[0], ent->msg_origins[1]);
	VectorCopy (ent->msg_angles[0], ent->msg_angles[1]);
	if (bits & U_ORIGIN1)
		ent->msg_origins[0][0] = MSG_ReadCoord ();
	else
		ent->msg_origins[0][0] = ent->baseline.origin[0];
	if (bits & U_ANGLE1)
		ent->msg_angles[0][0] = MSG_ReadAngle();
	else
		ent->msg_angles[0][0] = ent->baseline.angles[0];

	if (bits & U_ORIGIN2)
		ent->msg_origins[0][1] = MSG_ReadCoord ();
	else
		ent->msg_origins[0][1] = ent->baseline.origin[1];
	if (bits & U_ANGLE2)
		ent->msg_angles[0][1] = MSG_ReadAngle();
	else
		ent->msg_angles[0][1] = ent->baseline.angles[1];

	if (bits & U_ORIGIN3)
		ent->msg_origins[0][2] = MSG_ReadCoord ();
	else
		ent->msg_origins[0][2] = ent->baseline.origin[2];
	if (bits & U_ANGLE3)
		ent->msg_angles[0][2] = MSG_ReadAngle();
	else
		ent->msg_angles[0][2] = ent->baseline.angles[2];
	if (num > 0 && num <= cl.score_slots)
	{
		scoreboard_t *score = &cl.scores[num - 1];

		VectorCopy(ent->msg_origins[0], score->marker_origin);
		score->marker_height = model ? model->maxs[2] + 8 : DEFAULT_VIEWHEIGHT + 8;
		score->marker_until = realtime + 1.0;
	}

// Tomaz - QC Alpha Scale Glow Begin
	if (bits & U_RENDERAMT)
	    ent->renderamt = MSG_ReadFloat();
	else
	    ent->renderamt = 0;

    if (bits & U_RENDERMODE)
	    ent->rendermode = MSG_ReadFloat();
    else
	    ent->rendermode = 0;

	if (bits & U_RENDERCOLOR1)
	    ent->rendercolor[0] = MSG_ReadFloat();
	else
	    ent->rendercolor[0] = 0;

	if (bits & U_RENDERCOLOR2)
	    ent->rendercolor[1] = MSG_ReadFloat();
	else
	    ent->rendercolor[1] = 0;

	if (bits & U_RENDERCOLOR3)
	    ent->rendercolor[2] = MSG_ReadFloat();
	else
	    ent->rendercolor[2] = 0;
// Tomaz - QC Alpha Scale Glow End

	if (bits & U_SCALE)
		ent->scale = MSG_ReadByte();
	else
		ent->scale = ENTSCALE_DEFAULT;

    if ( bits & U_NOLERP )//there's no data for nolerp, it is the value itself
		ent->forcelink = true;

	if ( forcelink )
	{	// didn't have an update last message
		VectorCopy (ent->msg_origins[0], ent->msg_origins[1]);
		VectorCopy (ent->msg_origins[0], ent->origin);
		VectorCopy (ent->msg_angles[0], ent->msg_angles[1]);
		VectorCopy (ent->msg_angles[0], ent->angles);
		ent->forcelink = true;
	}
}

/*
==================
CL_ParseBaseline
==================
*/
void CL_ParseBaseline (entity_t *ent)
{
	int			i;

	ent->baseline.modelindex = MSG_ReadShort ();
	ent->baseline.frame = MSG_ReadByte ();
	ent->baseline.colormap = MSG_ReadByte();
	ent->baseline.skin = MSG_ReadByte();
	for (i=0 ; i<3 ; i++)
	{
		ent->baseline.origin[i] = MSG_ReadCoord ();
		ent->baseline.angles[i] = MSG_ReadAngle ();
	}
}

static void CL_ParseUpdate (int bits)
{
	int num;

	if (bits & U_MOREBITS)
		bits |= MSG_ReadByte () << 8;
	if (bits & U_EXTEND1)
	{
		bits |= MSG_ReadByte () << 16;
		if (bits & U_EXTEND2)
			bits |= MSG_ReadByte () << 24;
	}

	num = (bits & U_LONGENTITY) ? MSG_ReadShort () : MSG_ReadByte ();
	if (msg_badread || num <= 0 || num >= MAX_EDICTS)
		Host_Error ("Invalid entity update number");
	CL_ParseEntityUpdate (num, bits);
}

static void CL_ParseEntityBaselines (void)
{
	int count, block, mask, bit;

	count = MSG_ReadByte ();
	if (count < 0 || count > (MAX_EDICTS + ENTITY_BASELINE_BLOCK_SIZE - 1) / ENTITY_BASELINE_BLOCK_SIZE)
		Host_Error ("Invalid entity baseline block count");
	while (count--)
	{
		block = MSG_ReadByte () * ENTITY_BASELINE_BLOCK_SIZE;
		mask = (unsigned short)MSG_ReadShort ();
		if (msg_badread || block < 0 || block >= MAX_EDICTS || (!block && (mask & 1)))
			Host_Error ("Invalid entity baseline block");
		for (bit = 0; bit < ENTITY_BASELINE_BLOCK_SIZE; bit++)
			if (mask & (1 << bit))
				CL_ParseEntityUpdate (block + bit, 0);
	}
}

/*
==================
CL_ParseClientdata

Server information pertaining to this client only
==================
*/
void CL_ParseClientdata (int bits)
{
	int		i, s, viewdata;

	viewdata = MSG_ReadByte ();

	if (bits & SU_VIEWHEIGHT)
		cl.viewheight = MSG_ReadChar ();
	else
		cl.viewheight = DEFAULT_VIEWHEIGHT;

	if (bits & SU_PERKS)
		i = MSG_ReadCompactStat () & 0xffff;
	else
		i = 0;
	if (cl.perks != i)
	{
        int count = 0;
        int retained = 0;
        const int capacity = sizeof(perk_order) / sizeof(perk_order[0]);

        for (s = 0; s < capacity; ++s) {
            int perk = perk_order[s];
            if ((i & perk) && !(retained & perk)) {
                perk_order[count++] = perk;
                retained |= perk;
            }
        }
        for (s = 0; s < capacity; ++s) {
            int perk = 1 << s;
            if ((i & perk) && !(retained & perk) && count < capacity)
                perk_order[count++] = perk;
        }
        current_perk_order = count;
        while (count < capacity)
            perk_order[count++] = 0;
		cl.perks = i;
	}

	cl.onground = (bits & SU_ONGROUND) != 0;
	cl.inwater = (bits & SU_INWATER) != 0;

	VectorCopy (cl.mvelocity[0], cl.mvelocity[1]);
	for (i=0 ; i<3 ; i++)
	{
		if (bits & (SU_PUNCH1<<i) )
			cl.punchangle[i] = MSG_ReadChar();
		else
			cl.punchangle[i] = 0;
		if (bits & (SU_VELOCITY1<<i) )
			cl.mvelocity[0][i] = MSG_ReadChar()*16;
		else
			cl.mvelocity[0][i] = 0;
	}

	if (bits & SU_WEAPONFRAME)
		cl.stats[STAT_WEAPONFRAME] = MSG_ReadByte ();
	else
		cl.stats[STAT_WEAPONFRAME] = 0;

	if (bits & SU_WEAPONSKIN)
		cl.stats[STAT_WEAPONSKIN] = MSG_ReadByte ();
	else
		cl.stats[STAT_WEAPONSKIN] = 0;

	// Weapon model index
	i = (viewdata & VIEWDATA_WIDE_MODEL) ? MSG_ReadShort () : MSG_ReadByte ();
	if (cl.stats[STAT_WEAPON] != i)
		cl.stats[STAT_WEAPON] = i;


	if (bits & SU_GRENADES)
		i = MSG_ReadCompactStat ();
	else
		i = 0;

	if (cl.stats[STAT_GRENADES] != i)
	{
		HUD_Change_time = Sys_FloatTime() + 7;
		cl.stats[STAT_GRENADES] = i;
	}

	i = MSG_ReadCompactStat ();
	if (cl.stats[STAT_PRIGRENADES] != i)
	{
		HUD_Change_time = Sys_FloatTime() + 7;
		cl.stats[STAT_PRIGRENADES] = i;
	}


	i = MSG_ReadCompactStat ();
	if (cl.stats[STAT_SECGRENADES] != i)
	{
		HUD_Change_time = Sys_FloatTime() + 7;
		cl.stats[STAT_SECGRENADES] = i;
	}

	i = MSG_ReadCompactStat ();
	if (cl.stats[STAT_HEALTH] != i)
		cl.stats[STAT_HEALTH] = i;

	i = MSG_ReadCompactStat ();
	if (cl.stats[STAT_AMMO] != i)
	{
		HUD_Change_time = Sys_FloatTime() + 7;
		cl.stats[STAT_AMMO] = i;
	}

	i = MSG_ReadCompactStat ();
	if (cl.stats[STAT_CURRENTMAG] != i)
	{
		HUD_Change_time = Sys_FloatTime() + 7;
		cl.stats[STAT_CURRENTMAG] = i;
	}

	i = MSG_ReadByte ();
	if (cl.stats[STAT_ZOOM] != i)
		cl.stats[STAT_ZOOM] = i;

	i = MSG_ReadByte ();
	if (cl.stats[STAT_ACTIVEWEAPON] != i)
	{
		HUD_Change_time = Sys_FloatTime() + 7;
		cl.stats[STAT_ACTIVEWEAPON] = i;
	}

	i = MSG_ReadByte ();
	if (cl.stats[STAT_ROUNDS] != i)
		cl.stats[STAT_ROUNDS] = i;

	i = MSG_ReadByte ();
	if (cl.stats[STAT_ROUNDCHANGE] != i)
		cl.stats[STAT_ROUNDCHANGE] = i;

	cl.stats[STAT_POWERUP_ICONS] = (viewdata & VIEWDATA_POWERUPS) ? MSG_ReadShort () & 0xffff : 0;

	cl.progress_bar = (viewdata & VIEWDATA_PROGRESS) ? MSG_ReadByte () : 0;

	if (viewdata & VIEWDATA_SECONDARY)
	{
		cl.stats[STAT_WEAPON2] = MSG_ReadShort ();
		cl.stats[STAT_WEAPON2SKIN] = MSG_ReadByte ();
		cl.stats[STAT_WEAPON2FRAME] = MSG_ReadByte ();
		cl.stats[STAT_CURRENTMAG2] = MSG_ReadCompactStat ();
		cl.stats[STAT_VIEWMODEL2_EFFECTS] = MSG_ReadShort ();
	}
	else
	{
		cl.stats[STAT_WEAPON2] = 0;
		cl.stats[STAT_WEAPON2SKIN] = 0;
		cl.stats[STAT_WEAPON2FRAME] = 0;
		cl.stats[STAT_CURRENTMAG2] = 0;
		cl.stats[STAT_VIEWMODEL2_EFFECTS] = 0;
	}

	cl.stats[STAT_VIEWMODEL_EFFECTS] = (viewdata & VIEWDATA_EFFECTS) ? MSG_ReadShort () : 0;

	if (viewdata & VIEWDATA_GUNGAME)
	{
		cl.stats[STAT_GUNGAME_IDX] = MSG_ReadByte ();
		cl.stats[STAT_GUNGAME_SCOREGOAL] = MSG_ReadShort ();
	}
	else
	{
		cl.stats[STAT_GUNGAME_IDX] = 0;
		cl.stats[STAT_GUNGAME_SCOREGOAL] = 0;
	}

	cl.stats[STAT_FACINGENEMY] = (bits & SU_FACINGENEMY) != 0;

	cl.maxspeed = (viewdata & VIEWDATA_WIDE_SPEED) ? MSG_ReadFloat() : MSG_ReadByte ();

	if (viewdata & VIEWDATA_METADATA)
	{
		cl.viewdata_sequence = (unsigned short)MSG_ReadShort();
		Q_strncpyz(cl.weapon_name, MSG_ReadString(), sizeof(cl.weapon_name));
		for (i = 0; i < 3; i++)
			cl.viewdata_ads_offset[i] = MSG_ReadFloat();
		cl.viewdata_ack_pending = true;
	}
	if (cl.stats[STAT_ZOOM] == 1 || cl.stats[STAT_ZOOM] == 2)
	{
		VectorCopy(cl.viewdata_ads_offset, cl.ads_offset);
	}
	else
	{
		VectorClear(cl.ads_offset);
	}
	if (bits & SU_FLASH)
	{
		for (i = 0; i < 3; i++)
			cl.flash_offset[i] = MSG_ReadFloat();
		cl.flash_size = MSG_ReadFloat();
	}
	else
	{
		cl.flash_size = 0;
	}
	if (bits & SU_AIMSNAP)
	{
		cl.viewangles[PITCH] = MSG_ReadPreciseAngle();
		cl.viewangles[YAW] = MSG_ReadPreciseAngle();
	}
}

/*
=====================
CL_ParseStatic
=====================
*/
void CL_ParseStatic (qboolean extended)
{
	entity_t *ent;
	int		i;

	i = cl.num_statics;
	if (i >= MAX_STATIC_ENTITIES)
		Host_Error ("Too many static entities");
	ent = &cl_static_entities[i];
	cl.num_statics++;
	CL_ParseBaseline (ent);

// copy it to the current state
	ent->model = cl.model_precache[ent->baseline.modelindex];
	ent->frame = CL_ModelFrame (ent->model, ent->baseline.frame);
	ent->colormap = vid.colormap;
	ent->skinnum = ent->baseline.skin;
	ent->scale = extended ? MSG_ReadByte () : ENTSCALE_DEFAULT;
	ent->effects = extended ? MSG_ReadShort () : ent->baseline.effects;

	VectorCopy (ent->baseline.origin, ent->origin);
	VectorCopy (ent->baseline.angles, ent->angles);
	R_AddEfrags (ent);
}

/*
===================
CL_ParseStaticSound
===================
*/
void CL_ParseStaticSound (void)
{
	vec3_t		org;
	int			sound_num, vol, atten;
	int			i;

	for (i=0 ; i<3 ; i++)
		org[i] = MSG_ReadCoord ();
	sound_num = MSG_ReadShort ();
	vol = MSG_ReadByte ();
	atten = MSG_ReadByte ();

	S_StaticSound (cl.sound_precache[sound_num], org, vol, atten);
}

extern int crosshair_spread;
double return_time;
/*
===================
CL_ParseWeaponFire
===================
*/
void CL_ParseWeaponFire (void)
{
	vec3_t		kick;
	int recoil_rate = MSG_ReadLong();
	return_time = recoil_rate > 0 ? 60.0 / recoil_rate : 0;
	crosshair_spread_time = return_time + cl.time;

	kick[0] = MSG_ReadCoord()/5;
	kick[1] = MSG_ReadCoord()/5;
	kick[2] = MSG_ReadCoord()/5;

	cl.gun_kick[0] += kick[0];
	cl.gun_kick[1] += kick[1];
	cl.gun_kick[2] += kick[2];

}
/*
===================
CL_ParseLimbUpdate
===================
*/
void CL_ParseLimbUpdate (void)
{
    int limb = MSG_ReadByte();
    int zombieent = MSG_ReadShort();
    int limbent = MSG_ReadShort();

    if (zombieent <= 0 || zombieent >= MAX_EDICTS || limbent < 0 || limbent >= MAX_EDICTS)
        return;

    switch (limb)
    {
        case 0://head
            cl_entities[zombieent].z_head = limbent;
            break;
        case 1://larm
            cl_entities[zombieent].z_larm = limbent;
            break;
        case 2://rarm
            cl_entities[zombieent].z_rarm = limbent;
            break;

    }
}


#define SHOWNET(x) if(cl_shownet.value==2)Con_Printf ("%3i:%s\n", msg_readcount-1, x);

/*
=====================
CL_ParseServerMessage
=====================
*/
extern double bettyprompt_time;
extern qboolean doubletap_has_damage_buff;
extern int lock_viewmodel;
void CL_ParseServerMessage (void)
{
	int			spectator = 0;
	int			value;
	int			cmd;
	int			i;
	int			useprint_cost;
	int			useprint_index;
	int			useprint_red, useprint_green, useprint_blue;
	int 		hud_config_index;
	char		useprint_text[256];

//
// if recording demos, copy the message out
//
	if (cl_shownet.value == 1)
		Con_Printf ("%i ",net_message.cursize);
	else if (cl_shownet.value == 2)
		Con_Printf ("------------------\n");

//
// parse the message
//
	MSG_BeginReading ();

	while (1)
	{
		if (msg_badread)
			Host_Error ("CL_ParseServerMessage: Bad server message");

		cmd = MSG_ReadByte ();

		if (cmd == -1)
		{
			SHOWNET("END OF MESSAGE");
			return;		// end of message
		}

	// if the high bit of the command byte is set, it is a fast update
		if (cmd & 128)//checking if it's an entity update, if it is the 7th bit will be on, this is checking for that
		{
			SHOWNET("fast update");
			CL_ParseUpdate (cmd&127);//here we strip the cmd from the value of the 7th (128) bit, to only give the rest of the commands
			continue;
		}

		if (cmd < (int)(sizeof(svc_strings) / sizeof(svc_strings[0])) && svc_strings[cmd])
		{
			SHOWNET(svc_strings[cmd]);
		}

	// other commands
		switch (cmd)
		{
		default:
			Host_Error ("CL_ParseServerMessage: Illegible server message (%i)\n", cmd);
			break;

		case svc_nop:
			break;

		case svc_time:
			cl.mtime[1] = cl.mtime[0];
			cl.mtime[0] = (double)MSG_ReadFloat ();
			break;

		case svc_spectator:
		{
			spectator = MSG_ReadByte();
			if (spectator < 1 || spectator > cl.score_slots)
				Host_Error("Invalid spectator target %d", spectator);
			VectorCopy(cl.mviewangles[0], cl.mviewangles[1]);
			for (i = 0; i < 3; i++)
				cl.mviewangles[0][i] = MSG_ReadPreciseAngle();
			if (spectator != cl.viewentity)
			{
				VectorCopy(cl.mviewangles[0], cl.mviewangles[1]);
				VectorCopy(cl.mviewangles[0], cl.spectator_angles);
			}
			break;
		}

		case svc_clientdata:
		{
			int view;
			qboolean changed;

			view = spectator ? spectator : cl.playerentity;
			changed = view != cl.viewentity;
			cl.viewentity = view;
			CL_ParseClientdata(MSG_ReadShort());
			if (changed)
			{
				VectorCopy(cl.mvelocity[0], cl.mvelocity[1]);
				VectorClear(cl.gun_kick);
				cl.equipment_open = false;
				cl.spectator_buttons = 0;
#ifdef PLATFORM_SUPPORTS_TOUCH
				if (IN_GetActiveDevice() == IN_DEVICE_TOUCH)
					Touch_Clear();
#endif
				HUD_Change_time = Sys_FloatTime() + 7;
			}
			spectator = 0;
			break;
		}

		case svc_version:
			i = MSG_ReadLong ();
			if (i != PROTOCOL_VERSION)
				Host_Error ("CL_ParseServerMessage: Server is protocol %i instead of %i\n", i, PROTOCOL_VERSION);
			break;

		case svc_disconnect:
			Host_EndGame ("Server disconnected\n");
			break;

		case svc_print:
			Con_Printf ("%s", MSG_ReadString ());
			break;

		case svc_chat:
		{
			int slot;
			qboolean team;
			char name[MAX_SCOREBOARDNAME];

			slot = MSG_ReadByte ();
			team = MSG_ReadByte ();
			snprintf(name, sizeof(name), "%s", MSG_ReadString());
			HUD_RegisterChat(slot, team, name, MSG_ReadString());
			break;
		}

		case svc_submodelcrc:
		{
			unsigned short checksum;

			checksum = (unsigned short)MSG_ReadShort ();
			if (!msg_badread && cl.worldmodel && checksum != cl.worldmodel->submodel_crc)
				Con_Printf("Warning: %s brush models differ from the server (local %04x, server %04x). Geometry may be missing or misplaced.\n",
					cl.worldmodel->name, cl.worldmodel->submodel_crc, checksum);
			break;
		}

		case svc_entitybaselines:
			CL_ParseEntityBaselines ();
			break;

		case svc_playernotice:
		{
			int type, duration;
			const char *name;

			type = MSG_ReadByte ();
			duration = MSG_ReadByte ();
			name = MSG_ReadString ();
			if (!msg_badread)
				HUD_SetPlayerNotice(type, duration, name);
			break;
		}

		case svc_centerprint:
			HUD_CenterPrint (MSG_ReadString ());
			break;

		case svc_useprint:
			useprint_index = MSG_ReadByte ();
			useprint_cost = MSG_ReadShort ();
			HUD_UsePrint(useprint_index, useprint_cost, MSG_ReadString ());
			break;
		case svc_registeruseprint:
			useprint_index = MSG_ReadByte ();
			Q_strncpyz (useprint_text, MSG_ReadString (), sizeof(useprint_text));
			useprint_red = MSG_ReadByte ();
			useprint_green = MSG_ReadByte ();
			useprint_blue = MSG_ReadByte ();
			HUD_RegisterUsePrint (useprint_index, useprint_text, useprint_red,
				useprint_green, useprint_blue);
			break;
		case svc_equipmentname:
		{
			int index = MSG_ReadByte();
			char *name = MSG_ReadString();

			if (index < 0 || index >= MAX_EQUIPMENT_TYPES)
				Host_Error("svc_equipmentname: invalid index %i", index);

			Q_strncpyz(cl.equipment_names[index], name, sizeof(cl.equipment_names[index]));
			break;
		}
		case svc_bankbalance:
			CL_ParseLocalSave(false);
			break;
		case svc_progresslabel:
			Q_strncpyz(cl.progress_label, MSG_ReadString(), sizeof(cl.progress_label));
			break;
		case svc_gameovercamera:
			cl.gameover_camera.start = MSG_ReadFloat();
			cl.gameover_camera.duration = MSG_ReadFloat();
			for (i = 0; i < 3; i++)
				cl.gameover_camera.origin[i] = MSG_ReadFloat();
			for (i = 0; i < 3; i++)
				cl.gameover_camera.angles[i] = MSG_ReadFloat();
			for (i = 0; i < 3; i++)
				cl.gameover_camera.velocity[i] = MSG_ReadFloat();
			for (i = 0; i < 3; i++)
				cl.gameover_camera.avelocity[i] = MSG_ReadFloat();
			break;
		case svc_inventory:
			HUD_ParseInventory();
			break;
		case svc_lockerweapon:
			CL_ParseLocalSave(true);
			break;
		case svc_hudconfig:
			hud_config_index = MSG_ReadByte();
			if (vid_headless)
				MSG_ReadString();
			else
				HUD_Configure(hud_config_index, MSG_ReadString());
			break;
		case svc_hudtoast:
			HUD_PowerupToast (MSG_ReadString ());
			break;

		case svc_pulse:
			crosshair_pulse_grenade = true;
			break;

		case svc_doubletap:
			doubletap_has_damage_buff = MSG_ReadByte();
			break;
		case svc_gamemode:
			current_gamemode = MSG_ReadByte();
			break;
		case svc_roundcolor:
			round_color_target[0] = MSG_ReadCoord();
			round_color_target[1] = MSG_ReadCoord();
			round_color_target[2] = MSG_ReadCoord();
			break;
		case svc_perkorientation:
			perk_orientation = MSG_ReadByte();
			break;
		case svc_lockviewmodel:
			lock_viewmodel = MSG_ReadByte();
			break;

		case svc_rumble: {
#ifdef PLATFORM_SUPPORTS_RUMBLE
			int low_frequency = (unsigned short) MSG_ReadShort();
			int high_frequency = (unsigned short) MSG_ReadShort();
			int duration = (unsigned short) MSG_ReadShort();
			IN_StartRumble(low_frequency, high_frequency, duration);
#else
			// We still need to read rumble messages for the protocol.
			MSG_ReadShort();
			MSG_ReadShort();
			MSG_ReadShort();
#endif
			break;
		}

		case svc_screenflash:
			screenflash_color = MSG_ReadByte();
			i = MSG_ReadByte();
			screenflash_type = MSG_ReadByte();
			screenflash_duration = cl.time + ((screenflash_type & SCREENFLASH_CENTISECONDS) ? i / 100.0 : i);
			screenflash_type &= ~SCREENFLASH_CENTISECONDS;
			screenflash_worktime = 0;
			screenflash_starttime = cl.time;

			if (screenflash_color == SCREENFLASH_COLOR_WHITE && scr_whiteflash.value == 1)
				screenflash_color = SCREENFLASH_COLOR_BLACK;
			break;

		case svc_bettyprompt:
			bettyprompt_time = cl.time + 4;
			break;

		case svc_playername:
			nameprint_time = cl.time + 11;
			strcpy(player_name, MSG_ReadString());
			break;

		case svc_stufftext:
			Cbuf_AddText (MSG_ReadString ());
			break;
		case svc_serverinfo:
			CL_ParseServerInfo ();
			vid.recalc_refdef = true;	// leave intermission full screen
			break;

		case svc_setangle:
			for (i=0 ; i<3 ; i++)
				cl.viewangles[i] = MSG_ReadAngle ();
			break;

		case svc_setview:
			cl.playerentity = cl.viewentity = MSG_ReadShort ();
			break;

		case svc_lightstyle:
			i = MSG_ReadByte ();
			if (i >= MAX_LIGHTSTYLES)
				Sys_Error ("svc_lightstyle > MAX_LIGHTSTYLES");
			Q_strcpy (cl_lightstyle[i].map,  MSG_ReadString());
			cl_lightstyle[i].length = Q_strlen(cl_lightstyle[i].map);
			break;

		case svc_sound:
			CL_ParseStartSoundPacket();
			break;

		case svc_stopsound:
			i = MSG_ReadShort();
			S_StopSound(i>>3, i&7);
			break;

		case svc_updatename:
		{
			char *name;

			i = MSG_ReadByte ();
			if (i < 0 || i >= cl.score_slots)
				Host_Error ("CL_ParseServerMessage: bad name slot");
			name = MSG_ReadString ();
			if (!name[0])
			{
				cl.scores[i].playerstate = 0;
				cl.scores[i].marker_until = 0;
			}
			Q_strncpyz(cl.scores[i].name, name, sizeof(cl.scores[i].name));
			break;
		}

		case svc_updatepoints:
			i = MSG_ReadByte ();
			if (i < 0 || i >= cl.score_slots)
				Host_Error ("CL_ParseServerMessage: bad points slot");
			cl.scores[i].points = MSG_ReadLong ();
			break;

		case svc_updatekills:
			i = MSG_ReadByte ();
			if (i < 0 || i >= cl.score_slots)
				Host_Error ("CL_ParseServerMessage: bad kills slot");
			cl.scores[i].kills = MSG_ReadShort ();
			break;

		case svc_playerstate:
		{
			scoreboard_t *score;
			int state;
			i = MSG_ReadByte();
			if (i < 0 || i >= cl.score_slots)
				Host_Error("Invalid player state slot");
			score = &cl.scores[i];
			state = MSG_ReadByte();
			if (score->playerstate != state)
			{
				if (!(state & PLAYERSTATE_DOWNED) || !(score->playerstate & PLAYERSTATE_DOWNED))
					score->revive_wait = 0;
				else if (!(score->playerstate & PLAYERSTATE_REVIVING))
					score->revive_wait += (float)fmax(0, cl.time - score->revive_state_time);
				score->revive_state_time = cl.time;
				score->playerstate = state;
				if (state & PLAYERSTATE_SPECTATOR)
					score->marker_until = 0;
			}
			break;
		}
		case svc_updatescorestats:
			i = MSG_ReadByte ();
			if (i < 0 || i >= cl.score_slots)
				Host_Error ("CL_ParseServerMessage: bad score stats slot");
			cl.scores[i].headshots = MSG_ReadShort ();
			cl.scores[i].downs = MSG_ReadShort ();
			cl.scores[i].revives = MSG_ReadShort ();
			cl.scores[i].ping = MSG_ReadShort ();
			break;


		case svc_particle:
			R_ParseParticleEffect ();
			break;

		case svc_spawnbaseline:
			i = MSG_ReadShort ();
			// must use CL_EntityNum() to force cl.num_entities up
			CL_ParseBaseline (CL_EntityNum(i));
			break;
		case svc_spawnstatic:
			CL_ParseStatic (false);
			break;
		case svc_spawnstatic2:
			CL_ParseStatic (true);
			break;
		case svc_temp_entity:
			CL_ParseTEnt ();
			break;

		case svc_setpause:
			{
				i = MSG_ReadByte ();
				cl.pause_allowed = (i & PAUSE_ALLOWED) != 0;
				if (cl.paused != ((i & PAUSE_ACTIVE) != 0))
				{
					cl.paused = (i & PAUSE_ACTIVE) != 0;
					if (cl.paused)
						Music_Pause ();
					else
						Music_Resume ();
				}
			}
			break;

		case svc_cooplobby:
#ifdef MENU_COOPERATIVE
			NET_RoomReadLobby ();
#else
			// A guest can connect by address without the co-op menu.
			for (i = 0; i < 1 + (int)sizeof(coop_room_info_t); i++)
				MSG_ReadByte ();
#endif
			break;

		case svc_matchloading:
			cl.match_loading = MSG_ReadByte () != 0;
			if (!cl.match_loading && cls.signon == SIGNONS)
			{
				LoadingScreen_Finish ();
				SCR_EndLoadingPlaque ();
			}
			break;

		case svc_signonnum:
			i = MSG_ReadByte ();
			if (i <= cls.signon)
				Host_Error ("Received signon %i when at %i", i, cls.signon);
			cls.signon = i;
			Con_DPrintf("Signon: %i \n",i);
			CL_SignonReply ();
			break;

		case svc_updatestat:
			i = MSG_ReadByte ();
			if (i < 0 || i >= MAX_CL_STATS)
				Sys_Error ("svc_updatestat: %i is invalid", i);

			value = MSG_ReadLong ();
			if (i == STAT_EQUIPMENT && ((cl.stats[i] ^ value) & EQUIPMENT_UNDERBARREL_HINT))
				cl.underbarrel_hint_until = Sys_FloatTime() + 4;

			if (i >= STAT_EQUIPMENT_FIRST && i < STAT_EQUIPMENT_FIRST + MAX_PLAYER_EQUIPMENT && cl.stats[i] != value)
				HUD_Change_time = Sys_FloatTime() + 7;

			if (i == STAT_GAMEOVER && value == GAMEOVER_DEATH && cl.stats[i] != value)
				cl.gameover_death_time = cl.time;

			if (i == STAT_VIEWMODEL2_SPIN) {
				if (cl.stats[i] > 0 && value > 0)
					cl.viewmodel2_angle = fmod((double)cl.viewmodel2_angle + (cl.time - cl.viewmodel2_spin_time) * (cl.stats[i] - 1), 360.0);
				else
					cl.viewmodel2_angle = 0;
				cl.viewmodel2_spin_time = cl.time;
			}
			cl.stats[i] = value;
			break;

		case svc_spawnstaticsound:
			CL_ParseStaticSound ();
			break;

		case svc_cdtrack:
			cl.cdtrack = MSG_ReadByte ();
			cl.looptrack = MSG_ReadByte ();
			break;

		case svc_intermission:
			cl.intermission = 1;
			cl.completed_time = cl.time;
			vid.recalc_refdef = true;	// go to full screen
			break;

		case svc_finale:
			cl.intermission = 2;
			cl.completed_time = cl.time;
			vid.recalc_refdef = true;	// go to full screen
			HUD_CenterPrint (MSG_ReadString ());
			break;

		case svc_cutscene:
			cl.intermission = 3;
			cl.completed_time = cl.time;
			vid.recalc_refdef = true;	// go to full screen
			HUD_CenterPrint (MSG_ReadString ());
			break;

		case svc_sellscreen:
			Cmd_ExecuteString ("help", src_command);
			break;

	    case svc_skybox:
			Sky_LoadSkyBox(MSG_ReadString());
			break;
		case svc_fog:
			Fog_ParseServerMessage ();
			break;

		case svc_achievement:
			(void)MSG_ReadByte();
			break;

		case svc_hitmark:
			HUD_Hitmark(MSG_ReadByte());
			break;

		case svc_weaponfire:
			CL_ParseWeaponFire();
			break;

		case svc_limbupdate:
			CL_ParseLimbUpdate();
			break;

		case svc_bspdecal:
			CL_ParseBSPDecal ();
			break;
		}
	}
}
