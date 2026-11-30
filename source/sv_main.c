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
// sv_main.c -- server main program

#include "nzportable_def.h"

server_t		sv;
server_static_t	svs;

char	localmodels[MAX_MODELS][5];			// inline model names for precache

//============================================================================
cvar_t	r_hlbsponly = {"r_hlbsponly","0",true};
cvar_t 	sv_cheats = {"sv_cheats", "0"};
cvar_t 	sv_maxai = {"sv_maxai", "0", true};
cvar_t 	sv_gamemode = {"sv_gamemode", "0", true};
cvar_t 	sv_difficulty = {"sv_difficulty", "0", true};
cvar_t 	sv_startround = {"sv_startround", "0", true};
cvar_t 	sv_magic = {"sv_magic", "1", true};
cvar_t 	sv_headshotonly = {"sv_headshotonly", "0", true};
cvar_t 	sv_fastrounds = {"sv_fastrounds", "0", true};
cvar_t  sv_gameconfig = {"sv_gameconfig", "", true};
cvar_t 	sv_spoofmonth = {"sv_spoofmonth", "0", true};

cvar_t 	pathfind_test_exit = {"pathfind_test_exit", "0"};

/*
===============
SV_Init
===============
*/
void SV_Init (void)
{
	int		i;
	extern	cvar_t	sv_maxvelocity;
	extern	cvar_t	sv_gravity;
	extern	cvar_t	sv_nostep;
	extern	cvar_t	pm_stepdown;
	extern	cvar_t	sv_friction;
	extern	cvar_t	sv_edgefriction;
	extern	cvar_t	sv_stopspeed;
	extern	cvar_t	sv_maxspeed;
	extern	cvar_t	sv_accelerate;
	extern	cvar_t	sv_idealpitchscale;
	extern	cvar_t	sv_aim;

	Cvar_RegisterVariable (&sv_maxvelocity);
	Cvar_RegisterVariable (&sv_gravity);
	Cvar_RegisterVariable (&sv_friction);
	Cvar_RegisterVariable (&sv_edgefriction);
	Cvar_RegisterVariable (&sv_stopspeed);
	Cvar_RegisterVariable (&sv_maxspeed);
	Cvar_RegisterVariable (&sv_accelerate);
	Cvar_RegisterVariable (&sv_idealpitchscale);
	Cvar_RegisterVariable (&sv_aim);
	Cvar_RegisterVariable (&sv_nostep);
	Cvar_RegisterVariable (&pm_stepdown);
	Cvar_RegisterVariable (&sv_cheats);
	Cvar_RegisterVariable (&sv_maxai);
	Cvar_RegisterVariable (&sv_gamemode);
	Cvar_RegisterVariable (&sv_difficulty);
	Cvar_RegisterVariable (&sv_startround);
	Cvar_RegisterVariable (&sv_magic);
	Cvar_RegisterVariable (&sv_headshotonly);
	Cvar_RegisterVariable (&sv_fastrounds);
	Cvar_RegisterVariable (&sv_gameconfig);
	Cvar_RegisterVariable (&sv_spoofmonth);

	Cvar_RegisterVariable (&pathfind_test_exit);
	Cmd_AddCommand ("pathfind_test", Test_Pathfind_Command);
	
	Cvar_SetValue("sv_maxai", MAX_AI_COUNT);

#ifdef __3DS__
	if (!new3ds_flag)
		Cvar_SetValue("sv_maxai", 12);
#endif // __3DS

	for (i=0 ; i<MAX_MODELS ; i++)
		sprintf (localmodels[i], "*%i", i);
}

/*
=============================================================================

EVENT MESSAGES

=============================================================================
*/

/*
==================
SV_StartParticle

Make sure the event gets sent to all clients
==================
*/
void SV_StartParticle (vec3_t org, vec3_t dir, int color, int count)
{
	int		i, v;

	if (sv.datagram.cursize > MAX_DATAGRAM-16)
		return;
	MSG_WriteByte (&sv.datagram, svc_particle);
	MSG_WriteCoord (&sv.datagram, org[0]);
	MSG_WriteCoord (&sv.datagram, org[1]);
	MSG_WriteCoord (&sv.datagram, org[2]);
	for (i=0 ; i<3 ; i++)
	{
		v = dir[i]*16;
		if (v > 127)
			v = 127;
		else if (v < -128)
			v = -128;
		MSG_WriteChar (&sv.datagram, v);
	}
	MSG_WriteByte (&sv.datagram, count);
	MSG_WriteByte (&sv.datagram, color);
}

/*
==================
SV_StartSound

Each entity can have eight independant sound sources, like voice,
weapon, feet, etc.

Channel 0 is an auto-allocate channel, the others override anything
allready running on that entity/channel pair.

An attenuation of 0 will play full volume everywhere in the level.
Larger attenuations will drop off.  (max 4 attenuation)

==================
*/
void SV_StartSound (edict_t *entity, int channel, char *sample, int volume,
    float attenuation, int speedpct, int flags)
{
    int         sound_num;
    int field_mask;
    int			i;
	int			ent;

	if (volume < 0 || volume > 255)
		Sys_Error ("volume = %i", volume);

	if (attenuation < 0 || attenuation > 4)
		Sys_Error ("attenuation = %f", (double)attenuation);

	if (channel < 0 || channel > 7)
		Sys_Error ("channel = %i", channel);
	if (speedpct < 1 || speedpct > 255)
		Sys_Error ("sound speed = %i", speedpct);

	if (sv.datagram.cursize > MAX_DATAGRAM-16)
		return;

// find precache number for sound
    for (sound_num=1 ; sound_num<MAX_SOUNDS
        && sv.sound_precache[sound_num] ; sound_num++)
        if (!strcmp(sample, sv.sound_precache[sound_num]))
            break;

    if ( sound_num == MAX_SOUNDS || !sv.sound_precache[sound_num] )
    {
        Con_Printf ("SV_StartSound: %s not precacheed\n", sample);
        return;
    }

	ent = NUM_FOR_EDICT(entity);

	channel = (ent<<3) | channel;

	field_mask = 0;
	if (volume != DEFAULT_SOUND_PACKET_VOLUME)
		field_mask |= SND_VOLUME;
	if (attenuation != DEFAULT_SOUND_PACKET_ATTENUATION)
		field_mask |= SND_ATTENUATION;
	if (speedpct != DEFAULT_SOUND_PACKET_SPEED)
		field_mask |= SND_SPEED;
	if (flags & SOUNDFLAG_FOLLOW)
		field_mask |= SND_FOLLOW;
	if (flags & SOUNDFLAG_NODISTANCE)
		field_mask |= SND_NODISTANCE;
	if (flags & SOUNDFLAG_KEEP_INAUDIBLE)
		field_mask |= SND_KEEP_INAUDIBLE;

// directed messages go only to the entity the are targeted on
	MSG_WriteByte (&sv.datagram, svc_sound);
	MSG_WriteByte (&sv.datagram, field_mask);
	if (field_mask & SND_VOLUME)
		MSG_WriteByte (&sv.datagram, volume);
	if (field_mask & SND_ATTENUATION)
		MSG_WriteByte (&sv.datagram, attenuation*64);
	if (field_mask & SND_SPEED)
		MSG_WriteByte (&sv.datagram, speedpct);
	MSG_WriteShort (&sv.datagram, channel);
	MSG_WriteShort (&sv.datagram, sound_num);
	for (i=0 ; i<3 ; i++)
		MSG_WriteCoord (&sv.datagram, entity->v.origin[i]+0.5f*(entity->v.mins[i]+entity->v.maxs[i]));
}

/*
==============================================================================

CLIENT SPAWNING

==============================================================================
*/

/*
================
SV_SendServerinfo

Sends the first message from the server to a connected client.
This will be sent on the initial connection and upon each server load.
================
*/
void SV_SendServerinfo (client_t *client)
{
	char			**s;
	char			message[2048];

	MSG_WriteByte (&client->message, svc_print);
	sprintf (message, "%c\nVERSION %4.2f SERVER (%i CRC)", 2, VERSION, pr_crc);
	MSG_WriteString (&client->message,message);

	MSG_WriteByte (&client->message, svc_serverinfo);
	MSG_WriteLong (&client->message, PROTOCOL_VERSION);
	MSG_WriteByte (&client->message, svs.maxclients);

	if (!coop.value && deathmatch.value)
		MSG_WriteByte (&client->message, GAME_DEATHMATCH);
	else
		MSG_WriteByte (&client->message, GAME_COOP);

	sprintf (message, "%s", PR_GetString(sv.edicts->v.message));

	MSG_WriteString (&client->message,message);

	for (s = sv.model_precache+1 ; *s ; s++)
		MSG_WriteString (&client->message, *s);
	MSG_WriteByte (&client->message, 0);

	for (s = sv.sound_precache+1 ; *s ; s++)
		MSG_WriteString (&client->message, *s);
	MSG_WriteByte (&client->message, 0);

// send music
	MSG_WriteByte (&client->message, svc_cdtrack);
	MSG_WriteByte (&client->message, sv.edicts->v.sounds);
	MSG_WriteByte (&client->message, sv.edicts->v.sounds);

// set view
	MSG_WriteByte (&client->message, svc_setview);
	MSG_WriteShort (&client->message, NUM_FOR_EDICT(client->edict));

	MSG_WriteByte (&client->message, svc_signonnum);
	MSG_WriteByte (&client->message, 1);

	client->sendsignon = true;
	client->spawned = false;		// need prespawn, spawn, etc
}

/*
================
SV_ConnectClient

Initializes a client_t for a new net connection.  This will only be called
once for a player each game, not once for each level change.
================
*/
void SV_ConnectClient (int clientnum)
{
	edict_t			*ent;
	client_t		*client;
	int				edictnum;
	struct qsocket_s *netconnection;
	int				i;
	float			spawn_parms[NUM_SPAWN_PARMS];

	client = svs.clients + clientnum;

	//Con_DPrintf ("Client %s connected\n", client->netconnection->address);
	Con_Printf ("Client %s connected\n", client->netconnection->address);

	edictnum = clientnum+1;

	ent = EDICT_NUM(edictnum);

// set up the client_t
	netconnection = client->netconnection;

	if (sv.loadgame) {
#ifdef PSP_VFPU
		memcpy_vfpu(spawn_parms, client->spawn_parms, sizeof(spawn_parms));
#else
		memcpy(spawn_parms, client->spawn_parms, sizeof(spawn_parms));
#endif // PSP_VFPU
	}

	memset (client, 0, sizeof(*client));
	client->netconnection = netconnection;

	strcpy (client->name, "unconnected");
	client->active = true;
	client->spawned = false;
	client->edict = ent;
	client->message.data = client->msgbuf;
	client->message.maxsize = sizeof(client->msgbuf);
	client->message.allowoverflow = true;		// we can catch it

	client->privileged = false;

	if (sv.loadgame) {
#ifdef PSP_VFPU
		memcpy_vfpu(client->spawn_parms, spawn_parms, sizeof(spawn_parms));
#else
		memcpy(client->spawn_parms, spawn_parms, sizeof(spawn_parms));
#endif // PSP_VFPU
	}
	else
	{
	// call the progs to get default spawn parms for the new client
		PR_ExecuteProgram (pr_global_struct->SetNewParms);
		for (i=0 ; i<NUM_SPAWN_PARMS ; i++)
			client->spawn_parms[i] = (&pr_global_struct->parm1)[i];
	}

	SV_SendServerinfo (client);
}


/*
===================
SV_CheckForNewClients

===================
*/
void SV_CheckForNewClients (void)
{
	struct qsocket_s	*ret;
	int				i;

//
// check for new connections
//
	while (1)
	{
		ret = NET_CheckNewConnections ();
		if (!ret)
			break;

	//
	// init a new client structure
	//
		for (i=0 ; i<svs.maxclients ; i++)
			if (!svs.clients[i].active)
				break;
		if (i == svs.maxclients)
			Sys_Error ("no free clients");

		svs.clients[i].netconnection = ret;
		SV_ConnectClient (i);

		net_activeconnections++;
	}
}



/*
===============================================================================

FRAME UPDATES

===============================================================================
*/

/*
==================
SV_ClearDatagram

==================
*/
void SV_ClearDatagram (void)
{
	SZ_Clear (&sv.datagram);
}

/*
=============================================================================

The PVS must include a small area around the client to allow head bobbing
or other small motion on the client side.  Otherwise, a bob might cause an
entity that should be visible to not show up, especially when the bob
crosses a waterline.

=============================================================================
*/

int		fatbytes;
byte	fatpvs[MAX_MAP_LEAFS/8];

void SV_AddToFatPVS (vec3_t org, mnode_t *node)
{
	int		i;
	byte	*pvs;
	mplane_t	*plane;
	float	d;

	while (1)
	{
	// if this is a leaf, accumulate the pvs bits
		if (node->contents < 0)
		{
			if (node->contents != CONTENTS_SOLID)
			{
				pvs = Mod_LeafPVS ( (mleaf_t *)node, sv.worldmodel);
				for (i=0 ; i<fatbytes ; i++)
					fatpvs[i] |= pvs[i];
			}
			return;
		}

		plane = node->plane;
		d = DotProduct (org, plane->normal) - plane->dist;
		if (d > 8)
			node = node->children[0];
		else if (d < -8)
			node = node->children[1];
		else
		{	// go down both
			SV_AddToFatPVS (org, node->children[0]);
			node = node->children[1];
		}
	}
}

/*
=============
SV_FatPVS

Calculates a PVS that is the inclusive or of all leafs within 8 pixels of the
given point.
=============
*/
byte *SV_FatPVS (vec3_t org)
{
	fatbytes = (sv.worldmodel->numleafs+31)>>3;
	Q_memset (fatpvs, 0, fatbytes);
	SV_AddToFatPVS (org, sv.worldmodel->nodes);
	return fatpvs;
}

//=============================================================================


/*
=============
SV_WriteEntitiesToClient

=============
*/
void SV_WriteEntitiesToClient (edict_t	*clent, sizebuf_t *msg, qboolean nomap)
{
	int		e, i;
	int		bits;
	byte	*pvs;
	vec3_t	org;
	float	miss;
	edict_t	*ent;

	// Tomaz - QC Alpha Scale Glow Begin
		eval_t  *val;
		float	renderamt  = 0;
		float	rendermode = 0;

		float	rendercolor[3];
		memset(rendercolor, 0, sizeof(rendercolor));
	// Tomaz - QC Alpha Scale Glow End

	// find the client's PVS
	VectorAdd (clent->v.origin, clent->v.view_ofs, org);
	pvs = SV_FatPVS (org);

// send over all entities (excpet the client) that touch the pvs
	ent = NEXT_EDICT(sv.edicts);
	for (e=1 ; e<sv.num_edicts ; e++, ent = NEXT_EDICT(ent))
	{
		// don't send if flagged for NODRAW and there are no lighting effects
		if (ent->v.effects == EF_NODRAW)
			continue;

// ignore if not touching a PV leaf
		if (ent != clent)	// clent is ALLWAYS sent
		{
// ignore ents without visible models
			if (!ent->v.modelindex || !*PR_GetString(ent->v.model))
				continue;

			for (i=0 ; i < ent->num_leafs ; i++)
			{
				if (pvs[ent->leafnums[i] >> 3] & (1 << (ent->leafnums[i]&7) ))
					break;
			}
			if (i == ent->num_leafs)
				continue;		// not visible
            // joe, from ProQuake: don't send updates if the client doesn't have the map
			if (nomap)
				continue;
		}
		if (msg->maxsize - msg->cursize < 16)
		{
			Con_Printf ("SV_WriteEntitiesToClient: packet overflow->big_value\n");
			return;
		}
// send an update
		bits = 0;

		for (i=0 ; i<3 ; i++)
		{
			miss = ent->v.origin[i] - ent->baseline.origin[i];
			if ( miss < -0.1f || miss > 0.1f )
				bits |= U_ORIGIN1<<i;
		}

		if ( ent->v.angles[0] != ent->baseline.angles[0] )
			bits |= U_ANGLE1;

		if ( ent->v.angles[1] != ent->baseline.angles[1] )
			bits |= U_ANGLE2;

		if ( ent->v.angles[2] != ent->baseline.angles[2] )
			bits |= U_ANGLE3;

		//if (ent->v.movetype == MOVETYPE_STEP) JUkki removed to test interploation
		//	bits |= U_NOLERP;	// don't mess up the step animation

		if (ent->baseline.colormap != ent->v.colormap)
			bits |= U_COLORMAP;

		if (ent->baseline.skin != ent->v.skin)
			bits |= U_SKIN;

		if (ent->baseline.frame != ent->v.frame)
			bits |= U_FRAME;

		if (ent->baseline.effects != ent->v.effects)
			bits |= U_EFFECTS;

		if (ent->baseline.modelindex != ent->v.modelindex)
			bits |= U_MODEL;

		if (ent->v.scale != ENTSCALE_DEFAULT && ent->v.scale != 0)
			bits |= U_SCALE;

        // Tomaz - QC Alpha Scale Glow Begin

	{
		//Smal Size
		if ((val = GETEDICTFIELDVALUE(ent, eval_renderamt)) && val->_float != 255.0f) // HalfLife support
			 renderamt = val->_float / 255.0f;

		if ((val = GETEDICTFIELDVALUE(ent, eval_rendermode)) && val->_float != 0) // HalfLife support
			rendermode = val->_float;

		if ((val = GETEDICTFIELDVALUE(ent, eval_rendercolor))) // HalfLife support
		{
			rendercolor[0] = val->vector[0] / 255.0f;
			rendercolor[1] = val->vector[1] / 255.0f;
			rendercolor[2] = val->vector[2] / 255.0f;
		}

		if (renderamt > 0)
			bits |= U_RENDERAMT;

		if (rendermode > 0)
			bits |= U_RENDERMODE;

		if (rendercolor[0] > 0)
		{
			bits |= U_RENDERCOLOR1;
		}

		if (rendercolor[1] > 0 )
		{
			bits |= U_RENDERCOLOR2;
		}

		if (rendercolor[2] > 0 )
		{
			bits |= U_RENDERCOLOR3;
		}
	}

	// Tomaz - QC Alpha Scale Glow End
		if (e >= 256)//We have more than 256 entities
			bits |= U_LONGENTITY;

		if (bits >= 256)//this is we've exceded some old 8-bit message
			bits |= U_MOREBITS;

		// Tomaz - QC Control Begin
		if (bits >= 65536)//this is if we've excited the original 16-bit message
			bits |= U_EXTEND1;
		if (bits >= 16777216)
			bits |= U_EXTEND2;
		// Tomaz - QC Control End

	//
	// write the message
	//
		MSG_WriteByte (msg,bits | U_SIGNAL);

		if (bits & U_MOREBITS)
			MSG_WriteByte (msg, bits>>8);

		 // Tomaz - QC Control Begin
		if (bits & U_EXTEND1)
			MSG_WriteByte (msg, bits>>16);
		if (bits & U_EXTEND2)
			MSG_WriteByte (msg, bits>>24);
		 // Tomaz - QC Control End

		if (bits & U_LONGENTITY)
			MSG_WriteShort (msg,e);
		else
			MSG_WriteByte (msg,e);

		if (bits & U_MODEL)
			MSG_WriteShort (msg, ent->v.modelindex);
		if (bits & U_FRAME)
			MSG_WriteByte (msg, ent->v.frame);
		if (bits & U_COLORMAP)
			MSG_WriteByte (msg, ent->v.colormap);
		if (bits & U_SKIN)
			MSG_WriteByte (msg, ent->v.skin);
		if (bits & U_EFFECTS)
			MSG_WriteShort (msg, ent->v.effects);
		if (bits & U_ORIGIN1)
			MSG_WriteCoord (msg, ent->v.origin[0]);
		if (bits & U_ANGLE1)
			MSG_WriteAngle(msg, ent->v.angles[0]);
		if (bits & U_ORIGIN2)
			MSG_WriteCoord (msg, ent->v.origin[1]);
		if (bits & U_ANGLE2)
			MSG_WriteAngle(msg, ent->v.angles[1]);
		if (bits & U_ORIGIN3)
			MSG_WriteCoord (msg, ent->v.origin[2]);
		if (bits & U_ANGLE3)
			MSG_WriteAngle(msg, ent->v.angles[2]);
		// Tomaz - QC Alpha Scale Glow Begin
		if (bits & U_RENDERAMT)
			MSG_WriteFloat(msg, renderamt);

		if (bits & U_RENDERMODE)
			MSG_WriteFloat(msg, rendermode);

		if (bits & U_RENDERCOLOR1)
			MSG_WriteFloat(msg, rendercolor[0]);

		if (bits & U_RENDERCOLOR2)
			MSG_WriteFloat(msg, rendercolor[1]);

		if (bits & U_RENDERCOLOR3)
			MSG_WriteFloat(msg, rendercolor[2]);
		// Tomaz - QC Alpha Scale Glow End

		if (bits & U_SCALE)
			MSG_WriteByte(msg, ENTSCALE_ENCODE(ent->v.scale));
 	}
}

/*
=============
SV_CleanupEnts

=============
*/
void SV_CleanupEnts (void)
{
	int		e;
	edict_t	*ent;

	ent = NEXT_EDICT(sv.edicts);
	for (e=1 ; e<sv.num_edicts ; e++, ent = NEXT_EDICT(ent))
	{
		ent->v.effects = (int)ent->v.effects & ~EF_MUZZLEFLASH;
	}

}

/*
==================
SV_WriteClientdataToMessage

==================
*/
void SV_WriteClientdataToMessage (edict_t *ent, sizebuf_t *msg)
{
	int		bits;
	int		i;

//
// send the current viewpos offset from the view entity
//
	SV_SetIdealPitch ();		// how much to look up / down ideally

// a fixangle might get lost in a dropped packet.  Oh well.
	if ( ent->v.fixangle )
	{
		MSG_WriteByte (msg, svc_setangle);
		for (i=0 ; i < 3 ; i++)
			MSG_WriteAngle (msg, ent->v.angles[i] );
		ent->v.fixangle = 0;
	}

	bits = 0;

	if (ent->v.view_ofs[2] != DEFAULT_VIEWHEIGHT)
		bits |= SU_VIEWHEIGHT;

	if (ent->v.idealpitch)
		bits |= SU_IDEALPITCH;

	if (ent->v.perks)
		bits |= SU_PERKS;

	if ( (int)ent->v.flags & FL_ONGROUND)
		bits |= SU_ONGROUND;

	if ( ent->v.waterlevel >= 2)
		bits |= SU_INWATER;

	for (i=0 ; i<3 ; i++)
	{
		if (ent->v.punchangle[i])
			bits |= (SU_PUNCH1<<i);
		if (ent->v.velocity[i])
			bits |= (SU_VELOCITY1<<i);
	}

	if (ent->v.weaponframe)
		bits |= SU_WEAPONFRAME;

	if (ent->v.weaponskin)
		bits |= SU_WEAPONSKIN;

	// if (ent->v.weapon)
	// 	bits |= SU_WEAPON;

	//if (ent->v.perks)
	//	bits |= SU_PERKS;

	if (ent->v.primary_grenades)
		bits |= SU_PRIGRENADES;

	//Think this is out of range of a short
	//if (ent->v.secondary_grenades)
	//	bits |= SU_SECGRENADES;

	if (ent->v.grenades)
		bits |= SU_GRENADES;

// send the data

	MSG_WriteByte(msg, svc_updatestat);
	MSG_WriteByte(msg, STAT_EQUIPMENT);
	MSG_WriteLong(msg, (int)PR_GetEdictFloat(ent, "equipment_state"));

	MSG_WriteByte (msg, svc_clientdata);
	MSG_WriteShort (msg, bits);

	if (bits & SU_VIEWHEIGHT)
		MSG_WriteChar (msg, ent->v.view_ofs[2]);

	if (bits & SU_IDEALPITCH)
		MSG_WriteChar (msg, ent->v.idealpitch);

	if (bits & SU_PERKS)
		MSG_WriteShort (msg, ent->v.perks);

	for (i=0 ; i<3 ; i++)
	{
		if (bits & (SU_PUNCH1<<i))
			MSG_WriteChar (msg, ent->v.punchangle[i]);
		if (bits & (SU_VELOCITY1<<i))
			MSG_WriteChar (msg, ent->v.velocity[i]/16);
	}


	if (bits & SU_WEAPONFRAME)
		MSG_WriteByte (msg, ent->v.weaponframe);
	if (bits & SU_WEAPONSKIN)
		MSG_WriteByte (msg, ent->v.weaponskin);

	MSG_WriteShort (msg, SV_ModelIndex(PR_GetString(ent->v.weaponmodel)));

	if (bits & SU_GRENADES)
		MSG_WriteLong (msg, ent->v.grenades);

	MSG_WriteShort (msg, ent->v.primary_grenades);
	MSG_WriteShort (msg, ent->v.secondary_grenades);
	MSG_WriteShort (msg, ent->v.health);
	MSG_WriteShort (msg, ent->v.currentammo);
	MSG_WriteShort (msg, ent->v.currentmag);
	MSG_WriteByte (msg, ent->v.zoom);

	MSG_WriteByte (msg, ent->v.weapon);
	MSG_WriteByte (msg, pr_global_struct->rounds);
	MSG_WriteByte (msg, pr_global_struct->rounds_change);
	MSG_WriteShort (msg, ent->v.powerup_icons);
	MSG_WriteByte (msg, ent->v.progress_bar);
	MSG_WriteShort (msg, SV_ModelIndex(PR_GetString(ent->v.weapon2model)));
	MSG_WriteByte (msg, ent->v.weapon2skin);
	MSG_WriteByte (msg, ent->v.weapon2frame);
	MSG_WriteShort (msg, ent->v.currentmag2);
	MSG_WriteShort (msg, ent->v.viewmodel_effects);
	MSG_WriteShort (msg, ent->v.viewmodel2_effects);

	MSG_WriteByte (msg, ent->v.gungame_weapon_idx);
	// Send the remaining score, independent of spendable points.
	MSG_WriteShort (msg, ent->v.gungame_score_threshold - PR_GetEdictFloat(ent, "score"));
}

/*
=======================
SV_SendClientDatagram
=======================
*/
qboolean SV_SendClientDatagram (client_t *client)
{
	byte		buf[MAX_DATAGRAM];
	sizebuf_t	msg;

	msg.data = buf;
	msg.maxsize = sizeof(buf);
	msg.cursize = 0;

	MSG_WriteByte (&msg, svc_time);
	MSG_WriteFloat (&msg, sv.time);

// add the client specific data to the datagram
	SV_WriteClientdataToMessage (client->edict, &msg);//This should be good now

	SV_WriteEntitiesToClient (client->edict, &msg, client->nomap);

// copy the server datagram if there is space
	if (msg.cursize + sv.datagram.cursize < msg.maxsize)
		SZ_Write (&msg, sv.datagram.data, sv.datagram.cursize);

// send the datagram
	if (NET_SendUnreliableMessage (client->netconnection, &msg) == -1)
	{
		SV_DropClient (true);// if the message couldn't send, kick off
		return false;
	}

	return true;
}

void SV_WriteEquipmentStats(client_t *client, qboolean force)
{
	for (int i = 0; i < MAX_PLAYER_EQUIPMENT; i++) {
		eval_t *field = GETEDICTFIELDVALUE(client->edict, eval_equipment_hud[i]);
		int value = field ? (int)field->_float : 0;
		if (!force && value == client->old_equipment_hud[i])
			continue;
		MSG_WriteByte(&client->message, svc_updatestat);
		MSG_WriteByte(&client->message, STAT_EQUIPMENT_FIRST + i);
		MSG_WriteLong(&client->message, value);
		client->old_equipment_hud[i] = value;
	}
}

/*
=======================
SV_UpdateToReliableMessages
=======================
*/
void SV_UpdateToReliableMessages (void)
{
	int			i, j;
	client_t *client;

// check for changes to be sent over the reliable streams
	for (i=0, host_client = svs.clients ; i<svs.maxclients ; i++, host_client++)
	{
		if (host_client->old_points != host_client->edict->v.points)
		{
			for (j=0, client = svs.clients ; j<svs.maxclients ; j++, client++)
			{
				if (!client->active)
					continue;
				MSG_WriteByte (&client->message, svc_updatepoints);
				MSG_WriteByte (&client->message, i);
				MSG_WriteLong (&client->message, host_client->edict->v.points);
			}

			host_client->old_points = host_client->edict->v.points;
		}
	}

	for (i = 0, host_client = svs.clients; i < svs.maxclients; i++, host_client++)
	{
		int headshots, downs, revives, ping;
		float total = 0;
		if (!host_client->active)
			continue;
		headshots = (int)PR_GetEdictFloat(host_client->edict, "headshots");
		downs = (int)PR_GetEdictFloat(host_client->edict, "downs");
		revives = (int)PR_GetEdictFloat(host_client->edict, "revives");
		for (j = 0; j < NUM_PING_TIMES; j++)
			total += host_client->ping_times[j];
		ping = (int)(total * 1000.0f / NUM_PING_TIMES);
		if (headshots == host_client->old_headshots && downs == host_client->old_downs &&
			revives == host_client->old_revives && sv.time < host_client->next_scorestats_update)
			continue;
		for (j = 0, client = svs.clients; j < svs.maxclients; j++, client++) {
			if (!client->active) continue;
			MSG_WriteByte(&client->message, svc_updatescorestats);
			MSG_WriteByte(&client->message, i);
			MSG_WriteShort(&client->message, headshots);
			MSG_WriteShort(&client->message, downs);
			MSG_WriteShort(&client->message, revives);
			MSG_WriteShort(&client->message, ping);
		}
		host_client->old_headshots = headshots;
		host_client->old_downs = downs;
		host_client->old_revives = revives;
		host_client->old_ping = ping;
		host_client->next_scorestats_update = sv.time + 1.0;
	}

	for (i=0, host_client = svs.clients ; i<svs.maxclients ; i++, host_client++)
	{
		if (host_client->old_kills != host_client->edict->v.kills)
		{
			for (j=0, client = svs.clients ; j<svs.maxclients ; j++, client++)
			{
				if (!client->active)
					continue;
				MSG_WriteByte (&client->message, svc_updatekills);
				MSG_WriteByte (&client->message, i);
				MSG_WriteShort (&client->message, host_client->edict->v.kills);
			}

			host_client->old_kills = host_client->edict->v.kills;
		}
	}

	for (j=0, client = svs.clients ; j<svs.maxclients ; j++, client++)
	{
		if (!client->active)
			continue;
		SZ_Write (&client->message, sv.reliable_datagram.data, sv.reliable_datagram.cursize);
	}

	SZ_Clear (&sv.reliable_datagram);
}


/*
=======================
SV_SendNop

Send a nop message without trashing or sending the accumulated client
message buffer
=======================
*/
void SV_SendNop (client_t *client)
{
	sizebuf_t	msg;
	byte		buf[4];

	msg.data = buf;
	msg.maxsize = sizeof(buf);
	msg.cursize = 0;

	MSG_WriteChar (&msg, svc_nop);

	if (NET_SendUnreliableMessage (client->netconnection, &msg) == -1)
		SV_DropClient (true);	// if the message couldn't send, kick off
	client->last_message = realtime;
}

/*
=======================
SV_SendClientMessages
=======================
*/
void SV_SendClientMessages (void)
{
	int			i;

// update points, names, etc
	SV_UpdateToReliableMessages ();

// build individual updates
	for (i=0, host_client = svs.clients ; i<svs.maxclients ; i++, host_client++)
	{
		if (!host_client->active)
			continue;

		if (host_client->spawned)
		{
			SV_WriteEquipmentStats(host_client, false);
			if (!SV_SendClientDatagram (host_client))
				continue;
		}
		else
		{
		// the player isn't totally in the game yet
		// send small keepalive messages if too much time has passed
		// send a full message when the next signon stage has been requested
		// some other message data (name changes, etc) may accumulate
		// between signon stages
			if (!host_client->sendsignon)
			{
				if (realtime - host_client->last_message > 5)
					SV_SendNop (host_client);
				continue;	// don't send out non-signon messages
			}
		}

		// check for an overflowed message.  Should only happen
		// on a very fucked up connection that backs up a lot, then
		// changes level
		if (host_client->message.overflowed)
		{
			SV_DropClient (true);
			host_client->message.overflowed = false;
			continue;
		}

		if (host_client->message.cursize || host_client->dropasap)
		{
			if (!NET_CanSendMessage (host_client->netconnection))
			{
//				I_Printf ("can't write\n");
				continue;
			}

			if (host_client->dropasap)
				SV_DropClient (false);	// went to another level
			else
			{
				if (NET_SendMessage (host_client->netconnection
				, &host_client->message) == -1)
					SV_DropClient (true);	// if the message couldn't send, kick off
				SZ_Clear (&host_client->message);
				host_client->last_message = realtime;
				host_client->sendsignon = false;
			}
		}
	}


// clear muzzle flashes
	SV_CleanupEnts ();
}


/*
==============================================================================

SERVER SPAWNING

==============================================================================
*/

/*
================
SV_ModelIndex

================
*/
int SV_ModelIndex (char *name)
{
	int		i;

	if (!name || !name[0])
		return 0;

	for (i=0 ; i<MAX_MODELS ; i++)
	{
		if (!sv.model_precache[i])
		{
			Con_Printf ("Model (%s) was not precached, precaching\n", name);
			sv.model_precache[i] = name;
			sv.models[i] = Mod_ForName (name, true);
			return i;
		}
		if (!strcmp(sv.model_precache[i], name))
			return i;
	}

	Sys_Error ("model %s not precached", name);
	return -1;
}

/*
================
SV_CreateBaseline

================
*/
void SV_CreateBaseline (void)
{
	int			i;
	edict_t			*svent;
	int				entnum;

	for (entnum = 0; entnum < sv.num_edicts ; entnum++)
	{
	// get the current server version
		svent = EDICT_NUM(entnum);
		if (svent->free)
			continue;
		if (entnum > svs.maxclients && !svent->v.modelindex)
			continue;

	//
	// create entity baseline
	//
		VectorCopy (svent->v.origin, svent->baseline.origin);
		VectorCopy (svent->v.angles, svent->baseline.angles);
		svent->baseline.frame = svent->v.frame;
		svent->baseline.skin = svent->v.skin;
		if (entnum > 0 && entnum <= svs.maxclients)
		{
			svent->baseline.colormap = entnum;
			svent->baseline.modelindex = SV_ModelIndex("models/player.mdl");
		}
		else
		{
			svent->baseline.colormap = 0;
			svent->baseline.modelindex =
				SV_ModelIndex(PR_GetString(svent->v.model));
		}

	//
	// add to the message
	//
		MSG_WriteByte (&sv.signon,svc_spawnbaseline);
		MSG_WriteShort (&sv.signon,entnum);

		MSG_WriteShort (&sv.signon, svent->baseline.modelindex);
		MSG_WriteByte (&sv.signon, svent->baseline.frame);
		MSG_WriteByte (&sv.signon, svent->baseline.colormap);
		MSG_WriteByte (&sv.signon, svent->baseline.skin);
		for (i=0 ; i<3 ; i++)
		{
			MSG_WriteCoord(&sv.signon, svent->baseline.origin[i]);
			MSG_WriteAngle(&sv.signon, svent->baseline.angles[i]);
		}
	}
}


/*
================
SV_SendReconnect

Tell all the clients that the server is changing levels
================
*/
void SV_SendReconnect (void)
{
	char	data[128];
	sizebuf_t	msg;

	msg.data = (byte*)data;
	msg.cursize = 0;
	msg.maxsize = sizeof(data);

	MSG_WriteChar (&msg, svc_stufftext);
	MSG_WriteString (&msg, "reconnect\n");
	NET_SendToAll (&msg, 5);

	if (cls.state != ca_dedicated)
        Cmd_ExecuteString ("reconnect\n", src_command);
}


/*
================
SV_SaveSpawnparms

Grabs the current state of each client for saving across the
transition to another level
================
*/
void SV_SaveSpawnparms (void)
{
	int		i, j;

	svs.serverflags = pr_global_struct->serverflags;

	for (i=0, host_client = svs.clients ; i<svs.maxclients ; i++, host_client++)
	{
		if (!host_client->active)
			continue;

	// call the progs to get default spawn parms for the new client
		pr_global_struct->self = EDICT_TO_PROG(host_client->edict);
		PR_ExecuteProgram (pr_global_struct->SetChangeParms);
		for (j=0 ; j<NUM_SPAWN_PARMS ; j++)
			host_client->spawn_parms[j] = (&pr_global_struct->parm1)[j];
	}
}


/*
================
SV_SpawnServer

This is called at the start of each level
================
*/
extern float		scr_centertime_off;
void Load_Waypoint ();
static int sv_restart_hunkmark;

void SV_SpawnServer (char *server)
{
	edict_t		*ent;
	int			i;
	static char	dummy[8] = { 0,0,0,0,0,0,0,0 };

	// let's not have any servers with no name
	if (hostname.string[0] == 0)
		Cvar_Set ("hostname", "UNNAMED");
	scr_centertime_off = 0;

	Con_DPrintf ("SpawnServer: %s\n",server);
	svs.changelevel_issued = false;		// now safe to issue another

//
// tell all connected clients that we are going to a new level
//
	if (sv.active)
	{
		SV_SendReconnect ();
	}

//
// make cvars consistant
//
	if (coop.value)
		Cvar_SetValue ("deathmatch", 0);
	current_skill = (int)(skill.value + 0.5f);
	if (current_skill < 0)
		current_skill = 0;
	if (current_skill > 3)
		current_skill = 3;

	Cvar_SetValue ("skill", (float)current_skill);

//
// set up the new server
//
	Host_ClearMemory ();

	memset (&sv, 0, sizeof(sv));

	strcpy (sv.name, server);

// load progs to get entity field count
	PR_LoadProgs ();

// allocate server memory
	sv.max_edicts = MAX_EDICTS;

	sv.edicts = Hunk_AllocName (sv.max_edicts*pr_edict_size, "edicts");

	sv.datagram.maxsize = sizeof(sv.datagram_buf);
	sv.datagram.cursize = 0;
	sv.datagram.data = sv.datagram_buf;

	sv.reliable_datagram.maxsize = sizeof(sv.reliable_datagram_buf);
	sv.reliable_datagram.cursize = 0;
	sv.reliable_datagram.data = sv.reliable_datagram_buf;

	sv.signon.maxsize = sizeof(sv.signon_buf);
	sv.signon.cursize = 0;
	sv.signon.data = sv.signon_buf;

// leave slots at start for clients only
	sv.num_edicts = svs.maxclients+1;
	for (i=0 ; i<svs.maxclients ; i++)
	{
		ent = EDICT_NUM(i+1);
		svs.clients[i].edict = ent;
	}

	sv.state = ss_loading;
	sv.paused = false;

	sv.time = 1.0;

	strcpy (sv.name, server);
	snprintf (sv.modelname, sizeof(sv.modelname), "maps/%.*s.bsp", (int)sizeof(sv.modelname) - (int)sizeof("maps/.bsp"), server);
	sv.worldmodel = Mod_ForName (sv.modelname, false);
	if (!sv.worldmodel)
	{
		Con_Printf ("Couldn't spawn server %s\n", sv.modelname);
		sv.active = false;
		return;
	}
	sv.models[1] = sv.worldmodel;


//
// clear world interaction links
//
	SV_ClearWorld ();

	sv.sound_precache[0] = dummy;

	sv.model_precache[0] = dummy;
	sv.model_precache[1] = sv.modelname;
	for (i=1 ; i<sv.worldmodel->numsubmodels ; i++)
	{
		sv.model_precache[1+i] = localmodels[i];
		sv.models[i+1] = Mod_ForName (localmodels[i], false);
	}

//
// load the rest of the entities
//
	ent = EDICT_NUM(0);
	memset (&ent->v, 0, progs->entityfields * 4);
	ent->free = false;
	ent->v.model = PR_SetString (sv.worldmodel->name);
	ent->v.modelindex = 1;		// world model
	ent->v.solid = SOLID_BSP;
	ent->v.movetype = MOVETYPE_PUSH;

	if (coop.value)
		pr_global_struct->coop = coop.value;
	else
		pr_global_struct->deathmatch = deathmatch.value;

	pr_global_struct->mapname = PR_SetString (sv.name);

// serverflags are for cross level information (sigils)
	pr_global_struct->serverflags = svs.serverflags;

	ED_LoadFromFile (sv.worldmodel->entities);

	sv.active = true;

// all setup is completed, any further precache statements are errors
	sv.state = ss_active;

// run two frames to allow everything to settle
	host_frametime = 0.1;
	SV_Physics ();
	SV_Physics ();

// create a baseline for more efficient communications
	SV_CreateBaseline ();

// send serverinfo to all connected clients
	for (i=0,host_client = svs.clients ; i<svs.maxclients ; i++, host_client++)
		if (host_client->active)
			SV_SendServerinfo (host_client);

	Load_Waypoint ();
	sv_restart_hunkmark = Hunk_LowMark ();
	Con_DPrintf ("Server spawned.\n");
}

/*
================
SV_RestartServer

Rebuild the current server while retaining its loaded map and asset caches.
================
*/
void SV_RestartServer (void)
{
	static char dummy[8] = { 0,0,0,0,0,0,0,0 };
	model_t *worldmodel;
	edict_t *edicts;
	edict_t *ent;
	char mapname[MAX_QPATH];
	int i;

	if (!sv.active || !sv.worldmodel || !sv.edicts || !sv_restart_hunkmark)
		return;

	Con_DPrintf ("RestartServer: %s\n", sv.name);
	SV_SendReconnect ();
	S_StopAllSounds (true);

	worldmodel = sv.worldmodel;
	edicts = sv.edicts;
	Q_strncpyz (mapname, sv.name, sizeof(mapname));

	Hunk_FreeToLowMark (sv_restart_hunkmark);
	PR_ResetProgs ();
	memset (edicts, 0, MAX_EDICTS * pr_edict_size);
	memset (&sv, 0, sizeof(sv));

	scr_centertime_off = 0;
	svs.changelevel_issued = false;
	sv.max_edicts = MAX_EDICTS;
	sv.edicts = edicts;
	sv.num_edicts = svs.maxclients + 1;
	for (i = 0; i < svs.maxclients; i++)
		svs.clients[i].edict = EDICT_NUM(i + 1);

	sv.datagram.maxsize = sizeof(sv.datagram_buf);
	sv.datagram.data = sv.datagram_buf;
	sv.reliable_datagram.maxsize = sizeof(sv.reliable_datagram_buf);
	sv.reliable_datagram.data = sv.reliable_datagram_buf;
	sv.signon.maxsize = sizeof(sv.signon_buf);
	sv.signon.data = sv.signon_buf;

	sv.state = ss_loading;
	sv.time = 1.0;
	Q_strncpyz (sv.name, mapname, sizeof(sv.name));
	snprintf (sv.modelname, sizeof(sv.modelname), "maps/%.*s.bsp", (int)sizeof(sv.modelname) - (int)sizeof("maps/.bsp"), mapname);
	sv.worldmodel = worldmodel;
	sv.models[1] = worldmodel;

	SV_ClearWorld ();
	sv.sound_precache[0] = dummy;
	sv.model_precache[0] = dummy;
	sv.model_precache[1] = sv.modelname;
	for (i = 1; i < worldmodel->numsubmodels; i++)
	{
		sv.model_precache[i + 1] = localmodels[i];
		sv.models[i + 1] = Mod_ForName (localmodels[i], false);
	}

	ent = EDICT_NUM(0);
	ent->free = false;
	ent->v.model = PR_SetString (worldmodel->name);
	ent->v.modelindex = 1;
	ent->v.solid = SOLID_BSP;
	ent->v.movetype = MOVETYPE_PUSH;

	if (coop.value)
		pr_global_struct->coop = coop.value;
	else
		pr_global_struct->deathmatch = deathmatch.value;
	pr_global_struct->mapname = PR_SetString (sv.name);
	pr_global_struct->serverflags = svs.serverflags;

	ED_LoadFromFile (worldmodel->entities);
	sv.active = true;
	sv.state = ss_active;

	host_frametime = 0.1;
	SV_Physics ();
	SV_Physics ();
	SV_CreateBaseline ();

	for (i = 0, host_client = svs.clients; i < svs.maxclients; i++, host_client++)
		if (host_client->active)
			SV_SendServerinfo (host_client);

	Load_Waypoint ();
	Con_DPrintf ("Server restarted.\n");
}



//ZOMBIE AI THINGS BELOVE THIS!!!
#define W_MAX_TEMPSTRING 2048
static char	w_string_temp[128];
static byte	*w_file_buffer;
static int	w_file_size;
static int	w_file_pos;

static int W_fopen_path (char *path)
{
	FILE *file = NULL;
	int size;

	size = COM_FOpenFile (path, &file);
	if (size < 0 || !file)
		return -1;

	w_file_buffer = Z_Malloc(size + 1);
	if (size > 0 && fread(w_file_buffer, 1, size, file) != (size_t)size)
	{
		fclose(file);
		Z_Free(w_file_buffer);
		w_file_buffer = NULL;
		return -1;
	}

	fclose(file);
	w_file_buffer[size] = 0;
	w_file_size = size;
	w_file_pos = 0;
	return 1;
}

int W_fopen (void)
{
	return W_fopen_path (va("maps/%s.way", sv.name));
}

int W_fopenbeta(void)
{
	return W_fopen_path (va("data/%s", sv.name));
}

void W_fclose (int h)
{
	(void)h;
	if (w_file_buffer)
		Z_Free(w_file_buffer);
	w_file_buffer = NULL;
	w_file_size = 0;
	w_file_pos = 0;
}

char *W_fgets (int h)
{
	int i = 0;

	(void)h;
	if (!w_file_buffer || w_file_pos >= w_file_size)
		return "";

	while (w_file_pos < w_file_size && w_file_buffer[w_file_pos] != '\n')
	{
		char c = w_file_buffer[w_file_pos++];
		if (c != '\r' && i < (int)sizeof(w_string_temp) - 1)
			w_string_temp[i++] = c;
	}
	if (w_file_pos < w_file_size && w_file_buffer[w_file_pos] == '\n')
		w_file_pos++;

	w_string_temp[i] = 0;
	return w_string_temp;
}

char *W_substring (char *p, int offset, int length)
{
	int		maxoffset;		// 2001-10-25 Enhanced temp string handling by Maddes

	// cap values
	maxoffset = strlen(p);
	if (offset > maxoffset)
	{
		offset = maxoffset;
	}
	if (offset < 0)
		offset = 0;
// 2001-10-25 Enhanced temp string handling by Maddes  start
	if (length >= maxoffset)
		length = maxoffset-1;
// 2001-10-25 Enhanced temp string handling by Maddes  end
	if (length < 0)
		length = 0;

	p += offset;
	memmove(w_string_temp, p, length);
	w_string_temp[length]=0;

	return w_string_temp;
}

void W_stov (char *v, vec3_t out)
{
    int i;
    vec3_t d = {0.0f, 0.0f, 0.0f};

    for (i = 0; i < 3; i++)
    {
        while (v && (*v == ' ' || *v == '\''))
            v++;

        if (!v || *v == '\0')
            break;

        d[i] = (float)atof(v);

        while (*v && *v != ' ')
            v++;
    }

    VectorCopy (d, out);
}


waypoint_ai waypoints[MAX_WAYPOINTS];
int n_waypoints;


//
// Load_Waypoint_NZPBETA
// Attempts to load an NZ:P Beta formatted
// Waypoint file.
//
void Load_Waypoint_NZPBETA() {
	int i, p;
	int h = 0;

	// Keep track of the waypoint with the highest index we've loaded
	int max_waypoint_idx = -1;
	int n_waypoints_parsed = 0;


	h = W_fopenbeta();

	if (h == -1) {
		return; // don't bother notifying..
	}

	for (i = 0; i < MAX_WAYPOINTS; i++) {
		waypoints[i].used = 0;
		// waypoints[i].id = -1;
		for (p = 0; p < 8; p++) {
			waypoints[i].target[p] = -1;
			// waypoints[i].target_id[p] = -1;
		}
	}


	if (sys_testmode.value <= 0)
		Con_DPrintf("Loading BETA waypoints\n");

	vec3_t way_origin;

	while (1) {
		// End of file.
		if(!strcmp(W_fgets(h), "")) {
			break;
		}

		W_stov(w_string_temp, way_origin); // <origin>
		int waypoint_idx = atoi(W_fgets(h)) - 1; // <id> (1-based index, swap to 0-based)

		n_waypoints_parsed += 1;
		if(waypoint_idx > max_waypoint_idx) {
			max_waypoint_idx = waypoint_idx;
		}

		if(waypoint_idx < 0 || waypoint_idx >= MAX_WAYPOINTS) {
		 	Sys_Error ("Waypoint with idx %d past MAX_WAYPOINTS {%i)\n", waypoint_idx, MAX_WAYPOINTS);
		}

		// waypoints[waypoint_idx].id = way_id;
		VectorCopy(way_origin, waypoints[waypoint_idx].origin);

		// [link1, link2, link3, link4, owner1, owner2, owner3, owner4]
		for(i = 0; i < 8; i++) {
			W_fgets(h);
			// Skip "link1..link4"
			// Parse "owner1..owner4"
			if (i >= 4) {
				int src_waypoint_idx = atoi(w_string_temp) - 1; // Fix 0-based index
				if (src_waypoint_idx >= MAX_WAYPOINTS) {
					Sys_Error ("Waypoint owner %d past MAX_WAYPOINTS (%i)\n", src_waypoint_idx, MAX_WAYPOINTS);
				}
				if (src_waypoint_idx >= 0) {
					// Search for an empty slot in waypoint `src_waypoint_idx`
					for(int j = 0; j < 8; j++) {
						if(waypoints[src_waypoint_idx].target[j] < 0) {
							waypoints[src_waypoint_idx].target[j] = waypoint_idx;
							break;
						}
					}
				}
			}
		}

		waypoints[waypoint_idx].used = 1;
		waypoints[waypoint_idx].open = 1;
	}
	if (sys_testmode.value <= 0)
		Con_DPrintf("Total waypoints: %i, num parsed: %i\n", max_waypoint_idx, n_waypoints_parsed);
	// Store in global `n_waypoints`
	n_waypoints = max_waypoint_idx;
	
	// Cache distance between waypoints
	for(i = 0; i < MAX_WAYPOINTS; i++) {
		for(p = 0; p < 8; p++) {
			if(waypoints[i].target[p] < 0) {
				continue;
			}
			float dist = VecLength2(waypoints[waypoints[i].target[p]].origin, waypoints[i].origin);
			waypoints[i].dist[p] = dist;
		}
		if (sys_testmode.value <= 0)
			Con_DPrintf("Waypoint (%i)\n target1: (%i, %f),\n target2: (%i, %f),\n target3: (%i, %f),\n target4: (%i, %f),\n target5: (%i, %f),\n target6: (%i, %f),\n target7: (%i, %f),\n target8: (%i, %f)\n",
				i,
				waypoints[i].target[0], (double)waypoints[i].dist[0],
				waypoints[i].target[1], (double)waypoints[i].dist[1],
				waypoints[i].target[2], (double)waypoints[i].dist[2],
				waypoints[i].target[3], (double)waypoints[i].dist[3],
				waypoints[i].target[4], (double)waypoints[i].dist[4],
				waypoints[i].target[5], (double)waypoints[i].dist[5],
				waypoints[i].target[6], (double)waypoints[i].dist[6],
				waypoints[i].target[7], (double)waypoints[i].dist[7]
			);
	}
	W_fclose(h);
}

//
// Some waypoint slots in the global list may not have been loaded
// Look for these empty slots, and shift all waypoints down to fill them
// This also fixes waypoint reference links
// 
void cleanup_waypoints() {
	int remap[MAX_WAYPOINTS];
	int ids[MAX_WAYPOINTS];
	int count = 0;

	for (int i = 0; i < MAX_WAYPOINTS; i++) {
		remap[i] = -1;
		if (waypoints[i].used) {
			remap[i] = count;
			ids[count] = i;
			waypoints[count++] = waypoints[i];
		}
	}
	n_waypoints = count;
	for (int i = 0; i < count; i++) {
		int slot = 0;
		for (int j = 0; j < 8; j++) {
			int target = waypoints[i].target[j];
			if (target < 0)
				continue;
			if (target >= MAX_WAYPOINTS || remap[target] < 0) {
				Test_Pathfind_InvalidLink(i, ids[i], target);
				Con_Printf("Waypoint %i references missing waypoint %i\n", ids[i], target);
				continue;
			}
			waypoints[i].target[slot] = remap[target];
			waypoints[i].dist[slot] = VecLength2(waypoints[i].origin, waypoints[remap[target]].origin);
			slot++;
		}
		while (slot < 8) {
			waypoints[i].target[slot] = -1;
			waypoints[i].dist[slot++] = 0;
		}
	}
	for (int i = count; i < MAX_WAYPOINTS; i++)
		memset(&waypoints[i], 0, sizeof(waypoints[i]));
}


void Load_Waypoint () {
	char temp[64];
	int p;
	int h = 0;
	vec3_t d;

	Test_Pathfind_Reset();
	PR_ResetWaypointState ();

	// ---------------------------------------
	// Clear the structs
	// ---------------------------------------
	n_waypoints = 0;
	for (int i = 0; i < MAX_WAYPOINTS; i++) {
		waypoints[i].used = 0;
		// waypoints[i].id = -1;
		for (p = 0; p < 8; p++) {
			waypoints[i].target[p] = -1;
			// waypoints[i].target_id[p] = -1;
		}
	}
	// ---------------------------------------


	h = W_fopen();

	if (h == -1) {
		if (sys_testmode.value <= 0)
			Con_DPrintf("No waypoint file (%s/maps/%s.way) found, trying beta format..\n", com_gamedir, sv.name);
		Load_Waypoint_NZPBETA();
		cleanup_waypoints();
		return;
	}
	

	int i;
	// Keep track of the waypoint with the highest index we've loaded
	int max_waypoint_idx = -1;
	int n_waypoints_parsed = 0;
	if (sys_testmode.value <= 0)
		Con_DPrintf("Loading waypoints\n");
	while (1) {
		if (strncmp(W_fgets (h), "Waypoint", 8)) {
			if (sys_testmode.value <= 0)
				Con_DPrintf("Last waypoint\n");
			break;
		}
		else {
			W_fgets (h);
			W_stov (W_substring (W_fgets (h), 9, 20), d);
			strcpy(temp, W_substring (W_fgets (h), 5, 20));
			i = atoi (temp);
			if (i < 0 || i >= MAX_WAYPOINTS) {
				Sys_Error ("Waypoint with id %d past MAX_WAYPOINTS {%i)\n", i, MAX_WAYPOINTS);
			}

			n_waypoints_parsed += 1;
			if(i > max_waypoint_idx) {
				max_waypoint_idx = i;
			}
			VectorCopy (d, waypoints[i].origin);
			strcpy(waypoints[i].special, W_substring (W_fgets (h), 10, 20));

			if (waypoints[i].special[0]) {
				waypoints[i].open = 0;
			}
			else {
				waypoints[i].open = 1;
			}
			
			// Note: this block makes sure that empty/invalid neighbors are always packed to the end
			// In other words, when iterating from start, first empty means rest are empty too.
			int slot = 0;
			for (int t = 0; t < 8; t++) {
				int start = t == 0 ? 9 : 10;
				strcpy(temp, W_substring (W_fgets (h), start, 20));
				if (isdigit((int)temp[0])) {
					int target = atoi (temp);
					if (target >= MAX_WAYPOINTS) {
						Sys_Error ("Waypoint target %d past MAX_WAYPOINTS (%i)\n", target, MAX_WAYPOINTS);
					}
					waypoints[i].target[slot] = target;
					slot++;
				}
			}
			W_fgets (h);
			W_fgets (h);
			waypoints[i].used = 1;
			if (sys_testmode.value <= 0)
				Con_DPrintf("Waypoint (%i), tag: %s, open: %i, target1: %i, target2: %i, target3: %i, target4: %i, target5: %i, target6: %i, target7: %i, target8: %i\n",
					i,
					waypoints[i].special,
					waypoints[i].open,
					waypoints[i].target[0],
					waypoints[i].target[1],
					waypoints[i].target[2],
					waypoints[i].target[3],
					waypoints[i].target[4],
					waypoints[i].target[5],
					waypoints[i].target[6],
					waypoints[i].target[7]
				);
		}
	}
	if (sys_testmode.value <= 0)
		Con_DPrintf("Total waypoints: %i, num parsed: %i\n", max_waypoint_idx, n_waypoints_parsed);
	// Store in global `n_waypoints`
	n_waypoints = max_waypoint_idx;
	
	// Cache distance between waypoints
	for(i = 0; i < MAX_WAYPOINTS; i++) {
		for(p = 0; p < 8; p++) {
			if(waypoints[i].target[p] < 0) {
				continue;
			}
			float dist = VecLength2(waypoints[waypoints[i].target[p]].origin, waypoints[i].origin);
			waypoints[i].dist[p] = dist;
		}
		if (sys_testmode.value <= 0)
			Con_DPrintf("Waypoint (%i)\n target1: (%i, %f),\n target2: (%i, %f),\n target3: (%i, %f),\n target4: (%i, %f),\n target5: (%i, %f),\n target6: (%i, %f),\n target7: (%i, %f),\n target8: (%i, %f)\n",
				i,
				waypoints[i].target[0], (double)waypoints[i].dist[0],
				waypoints[i].target[1], (double)waypoints[i].dist[1],
				waypoints[i].target[2], (double)waypoints[i].dist[2],
				waypoints[i].target[3], (double)waypoints[i].dist[3],
				waypoints[i].target[4], (double)waypoints[i].dist[4],
				waypoints[i].target[5], (double)waypoints[i].dist[5],
				waypoints[i].target[6], (double)waypoints[i].dist[6],
				waypoints[i].target[7], (double)waypoints[i].dist[7]
			);
	}
	W_fclose(h);
	//Z_Free (w_string_temp);
	cleanup_waypoints();
}


// Util for qsort
int argsort_comparator(const void *lhs, const void *rhs) {
	const argsort_entry_t *a = lhs;
	const argsort_entry_t *b = rhs;
	if (a->value < b->value)
		return -1;
	if (a->value > b->value)
		return 1;
	return (a->index > b->index) - (a->index < b->index);
}
