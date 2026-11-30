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

extern double hud_maxammo_starttime;
extern double hud_maxammo_endtime;
extern int current_gamemode;

extern cvar_t scr_whiteflash;
qboolean 			crosshair_pulse_grenade;

extern int EN_Find(int num,char *string);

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
	[svc_gameovercamera] = "svc_gameovercamera"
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

/*
==================
CL_KeepaliveMessage

When the client is taking a long time to load stuff, send keepalive messages
so the server doesn't disconnect.
==================
*/
void CL_KeepaliveMessage (void)
{
	double	time;
	static double lastmsg;//BLUBSFIX, this was a float
	int		ret;
	sizebuf_t	old;
	byte		olddata[8192];

	if (sv.active)
	{
		//Con_Printf("Active Server...exit keepalive\n");
		return;		// no need if server is local
	}
	if (cls.demoplayback)
	{
		//Con_Printf("Demo Playback...exit keepalive\n");
		return;
	}

// read messages from server, should just be nops
	old = net_message;
#ifdef PSP_VFPU
	memcpy_vfpu(olddata, net_message.data, net_message.cursize);
#else
	memcpy(olddata, net_message.data, net_message.cursize);
#endif // PSP_VFPU

	do
	{
		ret = CL_GetMessage ();
		switch (ret)
		{
		default:
			Host_Error ("CL_KeepaliveMessage: CL_GetMessage failed");
		case 0:
			break;	// nothing waiting
		case 1:
			Host_Error ("CL_KeepaliveMessage: received a message");
			break;
		case 2:
			if (MSG_ReadByte() != svc_nop)
				Host_Error ("CL_KeepaliveMessage: datagram wasn't a nop");
			break;
		}
	} while (ret);

	net_message = old;
#ifdef PSP_VFPU
	memcpy_vfpu(net_message.data, olddata, net_message.cursize);
#else
	memcpy(net_message.data, olddata, net_message.cursize);
#endif // PSP_VFPU

// check time
	time = Sys_FloatTime ();
	if (time - lastmsg < 5)
		return;
	//Con_Printf("Time since last keepAlive msg = %f\n",time - lastmsg);

	lastmsg = time;

// write out a nop
	Con_Printf ("--> client to server keepalive\n");

	MSG_WriteByte (&cls.message, clc_nop);
	NET_SendMessage (cls.netcon, &cls.message);
	SZ_Clear (&cls.message);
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

int has_pap;
int has_perk_revive;
int has_perk_juggernog;
int has_perk_speedcola;
int has_perk_doubletap;
int has_perk_staminup;
int has_perk_flopper;
int has_perk_deadshot;
int has_perk_mulekick;
void CL_ParseServerInfo (void)
{
	char	*str;
	int		i;
	int		nummodels, numsounds;
	char	model_precache[MAX_MODELS][MAX_QPATH];
	char	sound_precache[MAX_SOUNDS][MAX_QPATH];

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
	if (i != PROTOCOL_VERSION && !(cls.demoplayback && (i >= PROTOCOL_LONG_PERKS && i < PROTOCOL_VERSION)))
	{
		Con_Printf ("Server returned version %i, not %i", i, PROTOCOL_VERSION);
		return;
	}

	cl.protocol = i;

// parse maxclients
	cl.maxclients = MSG_ReadByte ();
	if (cl.maxclients < 1 || cl.maxclients > MAX_SCOREBOARD)
	{
		Con_Printf("Bad maxclients (%u) from server\n", cl.maxclients);
		return;
	}
	cl.scores = Hunk_AllocName (cl.maxclients*sizeof(*cl.scores), "scores");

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

	has_pap = EN_Find(0,"perk_pap");
	has_perk_revive = EN_Find(0, "perk_revive");
	has_perk_juggernog = EN_Find(0, "perk_juggernog");
	has_perk_speedcola = EN_Find(0, "perk_speed");
	has_perk_doubletap = EN_Find(0, "perk_double");
	has_perk_staminup = EN_Find(0, "perk_staminup");
	has_perk_flopper = EN_Find(0, "perk_flopper");
	has_perk_deadshot = EN_Find(0, "perk_deadshot");
	has_perk_mulekick = EN_Find(0, "perk_mule");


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

	noclip_anglehack = false;		// noclip is turned off at start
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

void CL_ParseUpdate (int bits)
{
	int			i;
	model_t		*model;
	int			modnum;
	qboolean	forcelink;
	entity_t	*ent;
	int			num;
    //int		    skin;

	if (cls.signon == SIGNONS - 1)
	{	// first update is the final signon stage
		Con_DPrintf("First Update\n");
		cls.signon = SIGNONS;
		CL_SignonReply (); //disabling this temp-mortem
	}
	//Con_Printf("2\n");


	if (bits & U_MOREBITS)
	{
		i = MSG_ReadByte ();
		bits |= (i<<8);
	}

	// Tomaz - QC Control Begin
	if (bits & U_EXTEND1)
	{
		bits |= MSG_ReadByte() << 16;

		if (bits & U_EXTEND2)
		{
			bits |= MSG_ReadByte() << 24;
		}
	}
	// Tomaz - QC Control End

	if (bits & U_LONGENTITY)
		num = MSG_ReadShort ();
	else
		num = MSG_ReadByte ();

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

	if (bits & U_FRAME)
		ent->frame = MSG_ReadByte ();
	else
		ent->frame = ent->baseline.frame;

	if (bits & U_COLORMAP)
		i = MSG_ReadByte();
	else
		i = ent->baseline.colormap;
	if (!i)
		ent->colormap = vid.colormap;
	else
	{
		if (i > cl.maxclients)
			Sys_Error ("i >= cl.maxclients");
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

/*
==================
CL_ParseClientdata

Server information pertaining to this client only
==================
*/
void CL_ParseClientdata (int bits)
{
	int		i, s;

	if (bits & SU_VIEWHEIGHT)
		cl.viewheight = MSG_ReadChar ();
	else
		cl.viewheight = DEFAULT_VIEWHEIGHT;

	if (bits & SU_IDEALPITCH)
		cl.idealpitch = MSG_ReadChar ();
	else
		cl.idealpitch = 0;


	if (bits & SU_PERKS)
		i = cl.protocol == PROTOCOL_LONG_PERKS ? MSG_ReadLong() : (MSG_ReadShort() & 0xffff);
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
	i = MSG_ReadShort();
	if (cl.stats[STAT_WEAPON] != i)
		cl.stats[STAT_WEAPON] = i;


	if (bits & SU_GRENADES)
		i = MSG_ReadLong ();
	else
		i = 0;

	if (cl.stats[STAT_GRENADES] != i)
	{
		HUD_Change_time = Sys_FloatTime() + 7;
		cl.stats[STAT_GRENADES] = i;
	}

	i = MSG_ReadShort ();
	if (cl.stats[STAT_PRIGRENADES] != i)
	{
		HUD_Change_time = Sys_FloatTime() + 7;
		cl.stats[STAT_PRIGRENADES] = i;
	}


	i = MSG_ReadShort ();
	if (cl.stats[STAT_SECGRENADES] != i)
	{
		HUD_Change_time = Sys_FloatTime() + 7;
		cl.stats[STAT_SECGRENADES] = i;
	}

	i = MSG_ReadShort ();
	if (cl.stats[STAT_HEALTH] != i)
		cl.stats[STAT_HEALTH] = i;

	i = MSG_ReadShort ();
	if (cl.stats[STAT_AMMO] != i)
	{
		HUD_Change_time = Sys_FloatTime() + 7;
		cl.stats[STAT_AMMO] = i;
	}

	i = MSG_ReadShort ();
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

	if (cl.protocol > PROTOCOL_FIRE_SALE_STAT) {
		cl.stats[STAT_POWERUP_ICONS] = MSG_ReadShort () & 0xffff;
	} else {
		int icons = cl.stats[STAT_POWERUP_ICONS] & PU_ICON_FIRESALE;
		if (MSG_ReadByte ())
			icons |= PU_ICON_DOUBLEPOINTS;
		if (MSG_ReadByte ())
			icons |= PU_ICON_INSTAKILL;
		cl.stats[STAT_POWERUP_ICONS] = icons;
	}

	i = MSG_ReadByte ();
	if (cl.progress_bar != i)
		cl.progress_bar = i;

	i = MSG_ReadShort ();
	if (cl.stats[STAT_WEAPON2] != i)
		cl.stats[STAT_WEAPON2] = i;

	i = MSG_ReadByte ();
	if (cl.stats[STAT_WEAPON2SKIN] != i)
		cl.stats[STAT_WEAPON2SKIN] = i;

	i = MSG_ReadByte ();
	if (cl.stats[STAT_WEAPON2FRAME] != i)
		cl.stats[STAT_WEAPON2FRAME] = i;

	i = MSG_ReadShort ();
	if (cl.stats[STAT_CURRENTMAG2] != i)
		cl.stats[STAT_CURRENTMAG2] = i;

	i = MSG_ReadShort ();
	if (cl.stats[STAT_VIEWMODEL_EFFECTS] != i)
		cl.stats[STAT_VIEWMODEL_EFFECTS] = i;

	i = MSG_ReadShort ();
	if (cl.stats[STAT_VIEWMODEL2_EFFECTS] != i)
		cl.stats[STAT_VIEWMODEL2_EFFECTS] = i;

	i = MSG_ReadByte ();
	if (cl.stats[STAT_GUNGAME_IDX] != i)
		cl.stats[STAT_GUNGAME_IDX] = i;

	i = MSG_ReadShort ();
	if (cl.stats[STAT_GUNGAME_SCOREGOAL] != i)
		cl.stats[STAT_GUNGAME_SCOREGOAL] = i;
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
	ent->frame = ent->baseline.frame;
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
	crosshair_spread_time = return_time + sv.time;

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

		SHOWNET(svc_strings[cmd]);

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

		case svc_clientdata:
			i = MSG_ReadShort ();
			CL_ParseClientdata (i);
			break;

		case svc_version:
			i = MSG_ReadLong ();
			if (i != PROTOCOL_VERSION && !(cls.demoplayback && (i >= PROTOCOL_LONG_PERKS && i < PROTOCOL_VERSION)))
				Host_Error ("CL_ParseServerMessage: Server is protocol %i instead of %i\n", i, PROTOCOL_VERSION);
			break;

		case svc_disconnect:
			Host_EndGame ("Server disconnected\n");
			break;

		case svc_print:
			Con_Printf ("%s", MSG_ReadString ());
			break;

		case svc_centerprint:
			HUD_CenterPrint (MSG_ReadString ());
			break;

		case svc_useprint:
			useprint_index = MSG_ReadByte ();
			useprint_cost = MSG_ReadShort ();
			HUD_UsePrint (useprint_index, useprint_cost);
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
			screenflash_duration = sv.time + ((screenflash_type & SCREENFLASH_CENTISECONDS) ? i / 100.0 : i);
			screenflash_type &= ~SCREENFLASH_CENTISECONDS;
			screenflash_worktime = 0;
			screenflash_starttime = sv.time;

			if (screenflash_color == SCREENFLASH_COLOR_WHITE && scr_whiteflash.value == 1)
				screenflash_color = SCREENFLASH_COLOR_BLACK;
			break;

		case svc_bettyprompt:
			bettyprompt_time = sv.time + 4;
			break;

		case svc_playername:
			nameprint_time = sv.time + 11;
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
			cl.viewentity = MSG_ReadShort ();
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
			i = MSG_ReadByte ();
			if (i >= cl.maxclients)
				Host_Error ("CL_ParseServerMessage: svc_updatename > MAX_SCOREBOARD");
			strcpy (cl.scores[i].name, MSG_ReadString ());
			break;

		case svc_updatepoints:
			i = MSG_ReadByte ();
			if (i >= cl.maxclients)
				Host_Error ("CL_ParseServerMessage: svc_updatepoints > MAX_SCOREBOARD");
			cl.scores[i].points = MSG_ReadLong ();
			break;

		case svc_updatekills:
			i = MSG_ReadByte ();
			if (i >= cl.maxclients)
				Host_Error ("CL_ParseServerMessage: svc_updatepoints > MAX_SCOREBOARD");
			cl.scores[i].kills = MSG_ReadShort ();
			break;

		case svc_updatescorestats:
			i = MSG_ReadByte ();
			if (i >= cl.maxclients)
				Host_Error ("CL_ParseServerMessage: svc_updatescorestats > MAX_SCOREBOARD");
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
				cl.paused = MSG_ReadByte ();

				if (cl.paused)
				{
					Music_Pause ();
				}
				else
				{
					Music_Resume ();
				}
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

			int value = MSG_ReadLong ();
			if (cl.protocol == PROTOCOL_FIRE_SALE_STAT && i == 29) {
				cl.stats[STAT_POWERUP_ICONS] &= ~PU_ICON_FIRESALE;
				if (value)
					cl.stats[STAT_POWERUP_ICONS] |= PU_ICON_FIRESALE;
				break;
			}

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
