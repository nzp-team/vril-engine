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
// cl_main.c  -- client main loop

#include "nzportable_def.h"
#include "menu/menu_defs.h"
#ifdef MENU_COOPERATIVE
#include "coop_room.h"
#include "net_connect.h"
#endif
#include "cl_slist.h"

// we need to declare some mouse variables here, because the menu system
// references them even when on a unix system.

// these two are not intended to be set directly
cvar_t	waypoint_mode = {"waypoint_mode", "0", false};// waypoint mode active
cvar_t	autosave_waypoint = {"autosave_waypoint", "0", false};// waypoint mode active
cvar_t	cl_name = {"_cl_name", "player", true};
cvar_t  cl_truelightning = {"cl_truelightning", "1", true};
cvar_t	cl_shownet = {"cl_shownet","0"};	// can be 0, 1, or 2
cvar_t	cl_nolerp = {"cl_nolerp","0"};
cvar_t	cl_lightning_zadjust = {"cl_lightning_zadjust", "0", true};

cvar_t	lookstrafe = {"lookstrafe","0", true};
cvar_t	sensitivity = {"sensitivity","3", true};
cvar_t	in_tolerance = {"tolerance","0.25", true};
cvar_t	in_acceleration = {"acceleration","1.0", true};

cvar_t	cl_rocket2grenade = {"cl_r2g", "0"};
cvar_t	cl_deadbodyfilter = {"cl_deadbodyfilter", "0"};
cvar_t	cl_gibfilter = {"cl_gibfilter", "0"};

cvar_t	m_pitch = {"m_pitch","0", true};
cvar_t	m_yaw = {"m_yaw","0.022", true};
cvar_t	m_forward = {"m_forward","1", true};
cvar_t	m_side = {"m_side","0.8", true};

cvar_t	in_disable_analog = {"in_disable_analog", "0", true};
cvar_t	in_anub_mode = {"in_anub_mode", "0", true};

cvar_t 	cl_chat_enabled = {"cg_chatEnabled", "1", true};

cvar_t 	cl_hitmarkers = {"cl_hitmarkers", "1", true};
cvar_t 	cl_colorblind = {"cl_colorblind", "0", true};
cvar_t  cl_equipmenthud = {"cl_equipmenthud", "0", true};
cvar_t 	cl_textopacity = {"cl_textopacity", "0.20", true};
cvar_t 	cl_cinematic = {"cl_cinematic", "0", true};

cvar_t 	vid_ui_aspect = {"vid_ui_aspect", "2", true};
cvar_t 	cl_crosshairdot = {"cl_crosshairdot", "0", true};
cvar_t 	scr_serverstopwatch = {"scr_serverstopwatch", "0", true};
cvar_t 	scr_playerdebuginfo = {"scr_playerdebuginfo", "0", true};
cvar_t 	scr_playerdebuginfo_x = {"scr_playerdebuginfo_x", "8", true};
cvar_t 	scr_playerdebuginfo_y = {"scr_playerdebuginfo_y", "8", true};
cvar_t 	scr_whiteflash = {"scr_whiteflash", "0", true};

//=================================================//
modelindex_t		cl_modelindex[NUM_MODELINDEX]; //
char				*cl_modelnames[NUM_MODELINDEX];//
//=================================================//
client_static_t	cls;
client_state_t	cl;
// FIXME: put these on hunk?
efrag_t			cl_efrags[MAX_EFRAGS];
entity_t		cl_entities[MAX_EDICTS];
entity_t		cl_static_entities[MAX_STATIC_ENTITIES];
lightstyle_t	cl_lightstyle[MAX_LIGHTSTYLES];
dlight_t		cl_dlights[MAX_DLIGHTS];

modelindex_t		cl_modelindex[NUM_MODELINDEX];

#define RAY_EFFECT_GRACE_TIME 0.10
#define RAY_EFFECT_RING_SPACING_SQUARED (96.0f * 96.0f)

typedef struct
{
	qboolean active;
	qboolean emitted;
	double start_time;
	vec3_t last_ring_origin;
} ray_effect_state_t;

static ray_effect_state_t ray_effect_states[MAX_EDICTS];

static qboolean
CL_ShouldSpawnRayRing(int entnum, entity_t *ent)
{
	ray_effect_state_t *state = &ray_effect_states[entnum];

	if (!(ent->effects & (EF_RAYGREEN | EF_RAYRED)) || (ent->effects & EF_RAYBEAM))
	{
		state->active = false;
		return false;
	}

	if (!state->active || cl.time < state->start_time)
	{
		state->active = true;
		state->emitted = false;
		state->start_time = cl.time;
		VectorCopy (ent->origin, state->last_ring_origin);
		return false;
	}

	if (cl.time - state->start_time < RAY_EFFECT_GRACE_TIME)
		return false;

	if (state->emitted &&
		VectorDistanceSquared(ent->origin, state->last_ring_origin) < RAY_EFFECT_RING_SPACING_SQUARED)
		return false;

	state->emitted = true;
	VectorCopy (ent->origin, state->last_ring_origin);
	return true;
}

int				cl_numvisedicts;
entity_t		*cl_visedicts[MAX_VISEDICTS];
int				cl_numstaticbrushmodels;
entity_t		*cl_staticbrushmodels[MAX_VISEDICTS];

void CL_ClearTEnts (void);

/*
=====================
CL_ClearState

=====================
*/
void CL_ClearState (void)
{
	HUD_ClearChat();
	CL_ResetLocalSaveSession();
	CL_ClearLoadingMessage ();
	CL_EquipmentReset();
	if (!sv.active)
		Host_ClearMemory ();

	CL_ClearTEnts ();
// wipe the entire cl structure
	memset (&cl, 0, sizeof(cl));

	SZ_Clear (&cls.message);

// clear other arrays
	memset (cl_efrags, 0, sizeof(cl_efrags));
	memset (cl_entities, 0, sizeof(cl_entities));
	memset (ray_effect_states, 0, sizeof(ray_effect_states));
	memset (cl_dlights, 0, sizeof(cl_dlights));
	memset (cl_lightstyle, 0, sizeof(cl_lightstyle));
	memset (cl_temp_entities, 0, sizeof(cl_temp_entities));
	memset (cl_beams, 0, sizeof(cl_beams));

    memset (cl_static_entities, 0, sizeof(cl_static_entities));
//
// allocate the efrags and chain together into a free list
//
	cl.free_efrags = cl_efrags;
}

/*
=====================
CL_Disconnect

Sends a disconnect message to the server
This is also called on Host_Error, so it shouldn't cause any errors
=====================
*/
void CL_Disconnect (void)
{
#ifdef MENU_COOPERATIVE
	if (cls.state == ca_connected && (NET_RoomWaiting () || NET_RoomInLobby ()))
		NET_RoomClose ();
#endif
	CL_SavePending(true);
	CL_ResetLocalSaveSession();
	CL_ClearLoadingMessage ();
	CL_EquipmentReset();
// stop sounds (especially looping!)
	S_StopAllSounds (true);

// bring the console down and fade the colors back to normal
//	SCR_BringDownConsole ();

// if running a local server, shut it down
	if (cls.demoplayback)
		CL_StopPlayback ();
	else if (cls.state == ca_connected)
	{
		if (LoadingScreen_IsActive ())
		{
			LoadingScreen_Finish ();
			SCR_EndLoadingPlaque ();
		}
		cl.match_loading = false;

		if (cls.demorecording)
			CL_Stop_f ();

		Con_DPrintf ("Sending clc_disconnect\n");
		SZ_Clear (&cls.message);
		MSG_WriteByte (&cls.message, clc_disconnect);
		NET_SendUnreliableMessage (cls.netcon, &cls.message);
		SZ_Clear (&cls.message);
		NET_Close (cls.netcon);

		cls.state = ca_disconnected;
		if (sv.active)
			Host_ShutdownServer(false);
	}

	cls.demoplayback = cls.timedemo = false;
	cls.signon = 0;
}

void CL_Disconnect_f (void)
{
	CL_Disconnect ();
	if (sv.active)
		Host_ShutdownServer (false);
}


/*
=====================
CL_EstablishConnection

Host should be either "local" or a net address to be passed on
=====================
*/
static qboolean CL_ConnectUsing (char *host, qsocket_t *(*connect)(char *))
{
	if (cls.state == ca_dedicated || cls.demoplayback)
		return false;

	CL_Disconnect ();

	cls.netcon = connect (host);
	if (!cls.netcon)
		return false;
	//Con_DPrintf ("CL_EstablishConnection: connected to %s\n", host);
	Con_Printf ("CL_EstablishConnection: connected to %s\n", host);

	cls.demonum = -1;			// not in the demo loop now
	cls.state = ca_connected;
	cls.signon = 0;				// need all the signon messages before playing
	return true;
}

qboolean CL_TryConnect (char *host)
{
	return CL_ConnectUsing (host, NET_Connect);
}

#ifdef MENU_COOPERATIVE
qboolean CL_TryConnectAddress (char *address)
{
	return CL_ConnectUsing (address, NET_ConnectAddress);
}
#endif

void CL_EstablishConnection (char *host)
{
	if (cls.state != ca_dedicated && !cls.demoplayback && !CL_TryConnect (host))
		Host_Error ("CL_Connect: connect failed\n");
}

/*
=====================
CL_SignonReply

An svc_signonnum has been received, perform a client side setup
=====================
*/
void CL_SignonReply (void)
{
	char 	str[8192];

	Con_DPrintf ("CL_SignonReply: %i\n", cls.signon);
	//Con_Printf ("CL_SignonReply: %i\n", cls.signon);


	switch (cls.signon)
	{
		case 1:
			MSG_WriteByte (&cls.message, clc_stringcmd);
			MSG_WriteString (&cls.message, "prespawn");
			break;

		case 2:
			if (LoadingScreen_ShouldWaitForSpawn())
				break;

			MSG_WriteByte (&cls.message, clc_stringcmd);
			MSG_WriteString (&cls.message, va("name \"%s\"\n", cl_name.string));

			MSG_WriteByte (&cls.message, clc_stringcmd);
			sprintf (str, "spawn %s", cls.spawnparms);
			MSG_WriteString (&cls.message, str);
			break;

		case 3:	//just sets client.spawned = true
#ifdef MENU_COOPERATIVE
			MSG_WriteByte (&cls.message, clc_platform);
			MSG_WriteByte (&cls.message, NET_RoomLocalPlatform ());
#endif
			MSG_WriteByte (&cls.message, clc_stringcmd);
			MSG_WriteString (&cls.message, "begin");
			Cache_Report ();		// print remaining memory
			break;

		case 4:
		{
			if (cl.match_loading)
				MSG_WriteByte (&cls.message, clc_matchready);
			else
				LoadingScreen_Finish ();
			SCR_EndLoadingPlaque ();		// allow normal screen updates
			break;
		}
	}
}

/*
=====================
CL_NextDemo

Called to play the next demo in the demo loop
=====================
*/
void CL_NextDemo (void)
{
	char	str[1024];

	if (cls.demonum == -1)
		return;		// don't play demos

	SCR_BeginLoadingPlaque ();

	if (!cls.demos[cls.demonum][0] || cls.demonum == MAX_DEMOS)
	{
		cls.demonum = 0;
		if (!cls.demos[cls.demonum][0])
		{
			Con_Printf ("No demos listed with startdemos\n");
			cls.demonum = -1;
			return;
		}
	}

	sprintf (str,"playdemo %s\n", cls.demos[cls.demonum]);
	Cbuf_InsertText (str);
	cls.demonum++;
}

/*
==============
CL_PrintEntities_f
==============
*/
void CL_PrintEntities_f (void)
{
	entity_t	*ent;
	int			i;

	for (i=0,ent=cl_entities ; i<cl.num_entities ; i++,ent++)
	{
		Con_Printf ("%3i:",i);
		if (!ent->model)
		{
			Con_Printf ("EMPTY\n");
			continue;
		}
		Con_Printf ("%s:%2i  (%5.1f,%5.1f,%5.1f) [%5.1f %5.1f %5.1f]\n"
		,ent->model->name,ent->frame,
		(double)ent->origin[0], (double)ent->origin[1], (double)ent->origin[2],
		(double)ent->angles[0],
		(double)ent->angles[1],
		(double)ent->angles[2]);
	}
}


/*
===============
SetPal

Debugging tool, just flashes the screen
===============
*/
void SetPal (int i)
{
#if 0
	static int old;
	byte	pal[768];
	int		c;

	if (i == old)
		return;
	old = i;

	if (i==0)
		VID_SetPalette (host_basepal);
	else if (i==1)
	{
		for (c=0 ; c<768 ; c+=3)
		{
			pal[c] = 0;
			pal[c+1] = 255;
			pal[c+2] = 0;
		}
		VID_SetPalette (pal);
	}
	else
	{
		for (c=0 ; c<768 ; c+=3)
		{
			pal[c] = 0;
			pal[c+1] = 0;
			pal[c+2] = 255;
		}
		VID_SetPalette (pal);
	}
#endif
}

/*
===============
CL_AllocDlight

===============
*/
dlight_t *CL_AllocDlight (int key)
{
	int		i;
	dlight_t	*dl;

// first look for an exact key match
	if (key)
	{
		dl = cl_dlights;
		for (i=0 ; i<MAX_DLIGHTS ; i++, dl++)
		{
			if (dl->key == key)
			{
				memset (dl, 0, sizeof(*dl));
				dl->key = key;
                dl->color[0] = dl->color[1] = dl->color[2] = 1; // LordHavoc: .lit support
				return dl;
			}
		}
	}

// then look for anything else
	dl = cl_dlights;
	for (i=0 ; i<MAX_DLIGHTS ; i++, dl++)
	{
		if (dl->die < (float)cl.time)
		{
			memset (dl, 0, sizeof(*dl));
			dl->key = key;
            dl->color[0] = dl->color[1] = dl->color[2] = 1; // LordHavoc: .lit support
			return dl;
		}
	}

	dl = &cl_dlights[0];
	memset (dl, 0, sizeof(*dl));
	dl->key = key;
    dl->color[0] = dl->color[1] = dl->color[2] = 1; // LordHavoc: .lit support
	return dl;
}

void CL_NewDlight (int key, vec3_t origin, float radius, float time, int type)
{
	dlight_t	*dl;

	dl = CL_AllocDlight (key);
	VectorCopy (origin, dl->origin);
	dl->radius = radius;
	dl->die = (float)cl.time + time;
	dl->type = type;

}

/*
===============
CL_DecayLights

===============
*/
void CL_DecayLights (void)
{
	int			i;
	dlight_t	*dl;
	float		time;

	time = cl.time - cl.oldtime;

	dl = cl_dlights;
	for (i=0 ; i<MAX_DLIGHTS ; i++, dl++)
	{
		if (dl->die < (float)cl.time || !dl->radius)
			continue;

		dl->radius -= time*dl->decay;
		if (dl->radius < 0)
			dl->radius = 0;
	}
}


/*
===============
CL_LerpPoint

Determines the fraction between the last two messages that the objects
should be put at.
===============
*/
float CL_LerpPoint (void)
{
	float	f, frac;

	f = cl.mtime[0] - cl.mtime[1];

	if (!f || cl_nolerp.value || cls.timedemo || sv.active)
	{
		cl.ctime = cl.time = cl.mtime[0];
		return 1;
	}

	if (f > 0.1f)
	{	// dropped packet, or start of demo
		cl.mtime[1] = cl.mtime[0] - 0.1;
		f = 0.1f;
	}

	frac = (float)(cl.ctime - cl.mtime[1]) / f;
	if (frac < 0)
	{
		if (frac < -0.01f)
		{
			cl.ctime = cl.time = cl.mtime[1];
		}
		frac = 0.0f;
	}
	else if (frac > 1)
	{
		if (frac > 1.01f)
		{
			cl.ctime = cl.time = cl.mtime[0];
		}
		frac = 1;
	}

	return frac;
}


extern cvar_t scr_fov;
#ifndef SOFTWARE_RENDERER
extern cvar_t scr_fov_viewmodel;
#endif

float 	mdlflag_poweruprotate_duration 	= 0.0f;
float 	mdlflag_poweruprotate_starttime = 0.0f;

vec3_t 	mdlflag_poweruprotate_startangles;
vec3_t 	mdlflag_poweruprotate_differenceangles;
vec3_t 	mdlflag_poweruprotate_currentangles;

float 	last_puframetime = 0.0f;

/*
===============
CL_UpdatePowerUpAngles
===============
*/
void CL_UpdatePowerUpAngles (void)
{
	// Don't update more than once per frame.
	if (last_puframetime != host_frametime) {
		// New cycle, dictate new rotation time and target angle. 
		if (mdlflag_poweruprotate_duration <= (float)cl.time) {
			mdlflag_poweruprotate_starttime = cl.time;
			mdlflag_poweruprotate_duration = (float)cl.time + (float)((rand() % 25 + 25)/10.0f); // Take between 2.5 and 5 seconds.

			mdlflag_poweruprotate_startangles[0] = mdlflag_poweruprotate_currentangles[0];
			mdlflag_poweruprotate_startangles[1] = mdlflag_poweruprotate_currentangles[1];
			mdlflag_poweruprotate_startangles[2] = mdlflag_poweruprotate_currentangles[2];

			int target_pitch = rand() % 120 - 60;
			int target_yaw = rand() % 240 + 60;
			int target_roll = rand() % 90 - 45;

			vec3_t target_angles;
			target_angles[0] = target_pitch;
			target_angles[1] = target_yaw;
			target_angles[2] = target_roll;

			// Calculate the difference from our start to our target.
			for(int i = 0; i < 2; i++) {
				if (mdlflag_poweruprotate_currentangles[i] > target_angles[i])
					mdlflag_poweruprotate_differenceangles[i] = (mdlflag_poweruprotate_currentangles[i] - target_angles[i]) * -1;
				else
					mdlflag_poweruprotate_differenceangles[i] = fabsf(mdlflag_poweruprotate_currentangles[i] - target_angles[i]);
			}
		}

		float percentage_complete = ((float)cl.time - mdlflag_poweruprotate_starttime) / (mdlflag_poweruprotate_duration - mdlflag_poweruprotate_starttime);

		for(int j = 0; j < 2; j++) {
			mdlflag_poweruprotate_currentangles[j] = mdlflag_poweruprotate_startangles[j] + (mdlflag_poweruprotate_differenceangles[j] * percentage_complete);
		}

		last_puframetime = host_frametime;
	}
}

/*
===============
CL_RelinkEntities
===============
*/

void CL_RelinkEntities (void)
{
	entity_t	*ent;
	int			i, j;
	float		frac, f, d;
	vec3_t		delta;
	vec3_t		oldorg;
	qboolean	emit_ray_ring;
    //model_t		*model;
	dlight_t	*dl;
    //vec3_t		smokeorg, smokeorg2;
	//float		scale;
// determine partial update time
	frac = CL_LerpPoint ();

	CL_UpdatePowerUpAngles();

	cl_numvisedicts = 0;
	cl_numstaticbrushmodels = 0;
//
// interpolate player info
//
	for (i=0 ; i<3 ; i++)
		cl.velocity[i] = cl.mvelocity[1][i] + frac * (cl.mvelocity[0][i] - cl.mvelocity[1][i]);

	if (cls.demoplayback || cl.viewentity != cl.playerentity)
	{
	// interpolate the angles
		for (j=0 ; j<3 ; j++)
		{
			d = cl.mviewangles[0][j] - cl.mviewangles[1][j];
			if (d > 180)
				d -= 360;
			else if (d < -180)
				d += 360;
			cl.viewangles[j] = cl.mviewangles[1][j] + frac*d;
		}
	}

	// Lerp spectator cameras
	if (cl.viewentity != cl.playerentity && !cls.demoplayback && !cl_nolerp.value)
	{
		float angle, blend;

		blend = 1.0f - expf(-18.0f * host_frametime);
		for (j = 0; j < 3; j++)
		{
			d = cl.viewangles[j] - cl.spectator_angles[j];
			if (d > 180)
				d -= 360;
			if (d < -180)
				d += 360;

			angle = cl.spectator_angles[j] + blend * d;
			if (angle > 180)
				angle -= 360;
			if (angle < -180)
				angle += 360;
			cl.viewangles[j] = cl.spectator_angles[j] = angle;
		}
	}

// start on the entity after the world
	for (i=1,ent=cl_entities+1 ; i<cl.num_entities ; i++,ent++)
	{
		if (!ent->model)
		{
			ray_effect_states[i].active = false;
			continue;
		}

// if the object wasn't included in the last packet, remove it
		if (ent->msgtime != cl.mtime[0])
		{
			ent->model = NULL;
			ray_effect_states[i].active = false;
            // fenix@io.com: model transform interpolation
            ent->frame_start_time     = 0;
            ent->translate_start_time = 0;
            ent->rotate_start_time    = 0;
			continue;
		}

		VectorCopy (ent->origin, oldorg);

		if (ent->forcelink)
		{	// the entity was not updated in the last message
			// so move to the final spot
			ent->translate_start_time = ent->rotate_start_time = 0;
			VectorCopy (ent->msg_origins[0], ent->origin);
			VectorCopy (ent->msg_angles[0], ent->angles);
		}
		else
		{	// if the delta is large, assume a teleport and don't lerp
			qboolean teleport = false;
			f = frac;
			for (j=0 ; j<3 ; j++)
			{
				delta[j] = ent->msg_origins[0][j] - ent->msg_origins[1][j];
				if (delta[j] > 100 || delta[j] < -100)//blubs check here for interpolating zombies
				{
					f = 1;
					teleport = true;
				}
			}

		// fenix@io.com: model transform interpolation
        // interpolation should be reset in the event of a large delta
            if (teleport)
            {
				//ent->frame_start_time     = 0;
				ent->translate_start_time = 0;
				ent->rotate_start_time    = 0;
            }

		// interpolate the origin and angles
			for (j=0 ; j<3 ; j++)
			{
				ent->origin[j] = ent->msg_origins[1][j] + f*delta[j];

				d = ent->msg_angles[0][j] - ent->msg_angles[1][j];
				if (d > 180)
					d -= 360;
				else if (d < -180)
					d += 360;
				ent->angles[j] = ent->msg_angles[1][j] + f*d;
			}

		}
		
		if (ent->model->type == mod_brush && !(ent->effects & EF_NODRAW) &&
			cl_numstaticbrushmodels < MAX_VISEDICTS &&
			VectorCompare(ent->origin, vec3_origin) && VectorCompare(ent->angles, vec3_origin) &&
			(ent->rendermode == 0 || ent->rendermode == TEX_SOLID || ent->rendermode == TEX_TEXTURE))
		{
			cl_staticbrushmodels[cl_numstaticbrushmodels++] = ent;
			ent->forcelink = false;
			continue;
		}

// rotate binary objects locally

		if (ent->model->flags & EF_ROTATE) {
			ent->angles[0] = mdlflag_poweruprotate_currentangles[0];
			ent->angles[1] = mdlflag_poweruprotate_currentangles[1];
			ent->angles[2] = mdlflag_poweruprotate_currentangles[2];
		}

		if (ent->effects & EF_MUZZLEFLASH)
		{
#ifdef PLATFORM_SUPPORTS_LIGHTBAR
			if (i == cl.viewentity) {
				int red, green, blue;
				QMB_MuzzleFlashColor(&red, &green, &blue);
				IN_TriggerLightbarMuzzleFlash(red, green, blue);
			}
#endif

			if (i == cl.viewentity && qmb_initialized && r_part_muzzleflash.value)
			{
				vec3_t		start, smokeorg, v_forward, v_right, v_up;
				vec3_t tempangles;
				float forward_offset, up_offset, right_offset;

				VectorAdd(cl.viewangles,CWeaponRot,tempangles);
				VectorAdd(tempangles,cl.gun_kick,tempangles);


				AngleVectors (tempangles, v_forward, v_right, v_up);
				VectorCopy (cl_entities[cl.viewentity].origin, smokeorg);
				smokeorg[2] += cl.viewheight; // account for beta maps
				VectorCopy(smokeorg,start);

				right_offset = cl.flash_offset[0];
				up_offset = cl.flash_offset[1];
				forward_offset = cl.flash_offset[2];
				 
				right_offset	= right_offset/1000;
				up_offset		= up_offset/1000;
				forward_offset  = forward_offset/1000;
#ifndef SOFTWARE_RENDERER
				if (scr_render_viewmodel_fov)
					forward_offset *= SCR_GetViewmodelScale();
#endif
				
				VectorMA (start, forward_offset, v_forward ,smokeorg);
				VectorMA (smokeorg, up_offset, v_up ,smokeorg);
				VectorMA (smokeorg, right_offset, v_right ,smokeorg);
				VectorAdd(smokeorg,CWeaponOffset,smokeorg);
				QMB_MuzzleFlash (smokeorg, v_forward);
			}

		}

		if (ent->effects & EF_BLUELIGHT)
		{
			dl = CL_AllocDlight (i);
			VectorCopy (ent->origin,  dl->origin);
			dl->die = cl.time + 0.001;
			dl->radius = 100;
			dl->color[0] = 0.25;
			dl->color[1] = 0.25;
			dl->color[2] = 2;
		}

		if (ent->effects & EF_REDLIGHT)
		{
			dl = CL_AllocDlight (i);
			VectorCopy (ent->origin,  dl->origin);
			dl->die = cl.time + 0.001;
			dl->radius = 100;
			dl->color[0] = 2;
			dl->color[1] = 0.25;
			dl->color[2] = 0.25;
		}

		if (ent->effects & EF_ORANGELIGHT)
		{
			dl = CL_AllocDlight (i);
			VectorCopy (ent->origin,  dl->origin);
			dl->die = cl.time + 0.001;
			dl->radius = 100;
			dl->color[0] = 2;
			dl->color[1] = 1;
			dl->color[2] = 0;
		}

		if (ent->effects & EF_GREENLIGHT)
		{
			dl = CL_AllocDlight (i);
			VectorCopy (ent->origin,  dl->origin);
			dl->die = cl.time + 0.001;
			dl->radius = 100;
			dl->color[0] = 0.25;
			dl->color[1] = 2;
			dl->color[2] = 0.25;
		}
		
		if (ent->effects & EF_PURPLELIGHT)
		{
			dl = CL_AllocDlight (i);
			VectorCopy (ent->origin,  dl->origin);
			dl->die = cl.time + 0.001;
			dl->radius = 100;
			dl->color[0] = 2;
			dl->color[1] = 0.25;
			dl->color[2] = 2;
		}

		if (ent->effects & EF_CYANLIGHT)
		{
			dl = CL_AllocDlight (i);
			VectorCopy (ent->origin, dl->origin);
			dl->die = cl.time + 0.001;
			dl->radius = 100;
			dl->color[0] = 0.765;
			dl->color[1] = 1.40;
			dl->color[2] = 1.95;
		}

		if (ent->effects & EF_PINKLIGHT)
		{
			dl = CL_AllocDlight (i);
			VectorCopy (ent->origin, dl->origin);
			dl->die = cl.time + 0.001;
			dl->radius = 100;
			dl->color[0] = 2.37;
			dl->color[1] = 1.35;
			dl->color[2] = 1.35;
		}

		if (ent->effects & EF_LIMELIGHT)
		{
			dl = CL_AllocDlight (i);
			VectorCopy (ent->origin, dl->origin);
			dl->die = cl.time + 0.001;
			dl->radius = 100;
			dl->color[0] = 1;
			dl->color[1] = 2;
			dl->color[2] = 1;
		}

		if (ent->effects & EF_YELLOWLIGHT)
		{
			dl = CL_AllocDlight (i);
			VectorCopy (ent->origin, dl->origin);
			dl->die = cl.time + 0.001;
			dl->radius = 100;
			dl->color[0] = 2;
			dl->color[1] = 2;
			dl->color[2] = 1;
		}

		emit_ray_ring = CL_ShouldSpawnRayRing(i, ent);

		if ((ent->effects & EF_RAYGREEN) && emit_ray_ring)
		{
			R_RocketTrail (oldorg, ent->origin, RAYGREEN_TRAIL);
			dl = CL_AllocDlight (i);
			VectorCopy (ent->origin, dl->origin);
			dl->radius = 25;
			dl->die = cl.time + 0.01;
			dl->color[0] = 0.24f;
			dl->color[1] = 2.0f;
			dl->color[2] = 0.48f;
		}

		if ((ent->effects & EF_RAYRED) && emit_ray_ring)
		{
			R_RocketTrail (oldorg, ent->origin, RAYRED_TRAIL);
			dl = CL_AllocDlight (i);
			VectorCopy (ent->origin, dl->origin);
			dl->radius = 25;
			dl->die = cl.time + 0.01;
			dl->color[0] = 2.0f;
			dl->color[1] = 0.20f;
			dl->color[2] = 0.62f;
		}

		if ((ent->effects & EF_RAYBEAMGREEN) == EF_RAYBEAMGREEN)
			R_RocketTrail (oldorg, ent->origin, RAYBEAMGREEN_TRAIL);

		if ((ent->effects & EF_RAYBEAMRED) == EF_RAYBEAMRED)
			R_RocketTrail (oldorg, ent->origin, RAYBEAMRED_TRAIL);

		if (!strcmp(ent->model->name, "progs/flame2.mdl"))
		{
			if (qmb_initialized && r_part_flames.value)
			{
				//QMB_BigTorchFlame (ent->origin);
				if (qmb_initialized && r_part_trails.value)
					R_RocketTrail (oldorg, ent->origin, LAVA_TRAIL);
			}
		}

		if ((!strcmp(ent->model->name, "progs/s_spike.mdl"))||(!strcmp(ent->model->name, "progs/spike.mdl")))
		{
			if (qmb_initialized && r_part_trails.value)
			{
				R_RocketTrail (oldorg, ent->origin, NAIL_TRAIL);
			}
		}

        if (ent->model->flags)
		{
			if (ent->model->flags & EF_GIB)
				R_RocketTrail (oldorg, ent->origin, 2);
			else if (ent->model->flags & EF_ZOMGIB)
				R_RocketTrail (oldorg, ent->origin, 4);
			else if (ent->model->flags & EF_TRACER)
				R_RocketTrail (oldorg, ent->origin, 3);
			else if (ent->model->flags & EF_TRACER2)
				R_RocketTrail (oldorg, ent->origin, 5);
			else if (ent->model->flags & EF_ROCKET)
			{
				R_RocketTrail (oldorg, ent->origin, 0);
				dl = CL_AllocDlight (i);
				VectorCopy (ent->origin, dl->origin);
				dl->radius = 200;
				dl->die = cl.time + 0.01;
	            dl->color[0] = 0.2;
				dl->color[1] = 0.1;
				dl->color[2] = 0.5;
			}
			else if (ent->model->flags & EF_GRENADE)
				R_RocketTrail (oldorg, ent->origin, 1);
			else if (ent->model->flags & EF_TRACER3)
				R_RocketTrail (oldorg, ent->origin, 6);
		}

		// Tomaz - QC Glow Begin
        if (ISLMPOINT(ent))
        {
	        dl = CL_AllocDlight (i);
	        VectorCopy (ent->origin, dl->origin);
	        dl->radius = 150;
	        dl->die = cl.time + 0.001;
	        dl->color[0] = ent->rendercolor[0];
	        dl->color[1] = ent->rendercolor[1];
	        dl->color[2] = ent->rendercolor[2];
        }
		// Tomaz - QC Glow End

		ent->forcelink = false;

		if (i == cl.viewentity && !chase_active.value)
			continue;


		if ( ent->effects & EF_NODRAW )
			continue;

		if (cl_numvisedicts < MAX_VISEDICTS)
		{
			cl_visedicts[cl_numvisedicts] = ent;
			cl_numvisedicts++;
		}
	}
}

/*
===============
CL_ReadFromServer

Read all incoming data from the server
===============
*/
int CL_ReadFromServer (void)
{
	int		ret;

	cl.oldtime = cl.time;
	cl.time += (double)host_frametime;

	do
	{
		ret = CL_TakeLoadingMessage () ? 1 : CL_GetMessage ();

		if (ret == -1 && LoadingScreen_IsActive ())
			Host_EndGame ("Server disconnected while loading\n");
		if (ret == -1)
			Host_Error ("CL_ReadFromServer: lost server connection");
		if (!ret)
			break;

		//if(ret)
		//{
			//Con_Printf("++++++++++++++Got a new server message!+++++++++\n");
		//}
		cl.last_received_message = realtime;
			//Con_Printf("ParseServerMessage \n");
		CL_ParseServerMessage ();
		//}

	} while (ret && cls.state == ca_connected);


		//Con_Printf("-------------Done with server messages---------------=====\n");

	if (cl_shownet.value)
		Con_Printf ("\n");

	CL_RelinkEntities ();
	CL_UpdateTEnts ();

//
// bring the links up to date
//
	return 0;
}

/*
=================
CL_SendCmd
=================
*/
void CL_SendCmd (void)
{
	usercmd_t		cmd;
	float		move_limit, move_speed;
	qboolean	have_usercmd = true;

	CL_SavePending(false);

	if (cls.state != ca_connected)
		return;

#ifdef MENU_COOPERATIVE
	have_usercmd = !NET_RoomInLobby ();
#endif
	if (cls.signon == SIGNONS && !cl.match_loading && have_usercmd)
	{
	// get basic movement from keyboard
		CL_BaseMove (&cmd);

	// allow mice or other external controllers to add to the move
		if (!in_disable_analog.value)
			IN_Move (&cmd);

		move_limit = cl.maxspeed;

		if (waypoint_mode.value)
			move_limit *= 1.5f;

		if (in_speed.state & 1)
			move_limit *= cl_movespeedkey.value;

		move_speed = sqrtf(cmd.forwardmove * cmd.forwardmove + cmd.sidemove * cmd.sidemove);
		if (move_limit > 0.0f && move_speed > move_limit) {
			float scale = move_limit / move_speed;
			cmd.forwardmove *= scale;
			cmd.sidemove *= scale;
		}

	// send the unreliable message
		CL_SendMove (&cmd);

	}

	if (cls.demoplayback)
	{
		SZ_Clear (&cls.message);
		return;
	}

// send the reliable message
	if (!cls.message.cursize)
		return;		// no message at all

	if (!NET_CanSendMessage (cls.netcon))
	{
		Con_DPrintf ("CL_WriteToServer: can't send\n");
		return;
	}

	if (NET_SendMessage (cls.netcon, &cls.message) == -1)
		Host_Error ("CL_WriteToServer: lost server connection");

	SZ_Clear (&cls.message);
}

/*
=================
CL_PlayerColor
=================
*/
void CL_PlayerColor(int player, int *red, int *green, int *blue)
{
	static const byte colors[8][3] = {
		{255, 255, 255}, {0, 117, 179}, {235, 189, 0}, {0, 230, 33},
		{255, 145, 163}, {204, 51, 140}, {107, 209, 209}, {255, 222, 33}
	};
	static const byte colorblind[8][3] = {
		{255, 255, 255}, {99, 194, 237}, {237, 107, 0}, {0, 176, 133},
		{255, 117, 138}, {186, 74, 138}, {92, 214, 245}, {219, 199, 64}
	};
	const byte (*palette)[3] = cl_colorblind.value ? colorblind : colors;
	int index = player & 7;
	*red = palette[index][0];
	*green = palette[index][1];
	*blue = palette[index][2];
}


static void CL_LegacyUIAspect_f(void)
{
	if (Cmd_Argc() == 2)
		Cvar_SetValue("vid_ui_aspect", Q_atof(Cmd_Argv(1)) != 0 ? 1 : 2);
}

/*
=================
CL_Init
=================
*/
void CL_Init (void)
{
	SZ_Alloc (&cls.message, 1024);

	SList_Init ();
	SList_Load ();

	CL_InitInput ();
	CL_InitTEnts ();
//
// register our commands
//
	Cvar_RegisterVariable (&cl_name);
	Cvar_RegisterVariable (&waypoint_mode);
	Cvar_RegisterVariable (&autosave_waypoint);
	Cvar_RegisterVariable (&cl_upspeed);
	Cvar_RegisterVariable (&cl_movespeedkey);
	Cvar_RegisterVariable (&cl_yawspeed);
	Cvar_RegisterVariable (&cl_pitchspeed);
	Cvar_RegisterVariable (&cl_anglespeedkey);
	Cvar_RegisterVariable (&cl_shownet);
	Cvar_RegisterVariable (&cl_nolerp);
	Cvar_RegisterVariable (&lookstrafe);
	Cvar_RegisterVariable (&cl_rocket2grenade);
	Cvar_RegisterVariable (&cl_deadbodyfilter);
	Cvar_RegisterVariable (&cl_gibfilter);
	Cvar_RegisterVariable (&cl_lightning_zadjust);
    Cvar_RegisterVariable (&cl_truelightning);
	Cvar_RegisterVariable (&sensitivity);
    Cvar_RegisterVariable (&in_mlook); //Heffo - mlook cvar
	Cvar_RegisterVariable (&in_aimassist);
	Cvar_RegisterVariable (&in_tolerance);
	Cvar_RegisterVariable (&in_acceleration);
	Cvar_RegisterVariable (&in_disable_analog);
	Cvar_RegisterVariable (&in_anub_mode);
	
#ifdef __WII__
	Cvar_RegisterVariable (&ads_center);
	Cvar_RegisterVariable (&sniper_center);
#endif

	Cvar_RegisterVariable (&m_pitch);
	Cvar_RegisterVariable (&m_yaw);
	Cvar_RegisterVariable (&m_forward);
	Cvar_RegisterVariable (&m_side);

	Cvar_RegisterVariable (&cl_chat_enabled);
	Cvar_RegisterVariable (&cl_hitmarkers);
	Cvar_RegisterVariable (&cl_colorblind);
	Cvar_RegisterVariable (&cl_textopacity);
	Cvar_RegisterVariable (&cl_equipmenthud);
	Cvar_RegisterVariable (&cl_cinematic);
	Cvar_RegisterVariable (&vid_ui_aspect);
	Cmd_AddCommand ("vid_ultrawide_limiter", CL_LegacyUIAspect_f);
	Cvar_RegisterVariable (&cl_crosshairdot);
	Cvar_RegisterVariable (&scr_serverstopwatch);
	Cvar_RegisterVariable (&scr_playerdebuginfo);
	Cvar_RegisterVariable (&scr_playerdebuginfo_x);
	Cvar_RegisterVariable (&scr_playerdebuginfo_y);
	Cvar_RegisterVariable (&scr_whiteflash);

//	Cvar_RegisterVariable (&cl_autofire);

	Cmd_AddCommand ("entities", CL_PrintEntities_f);
	Cmd_AddCommand ("disconnect", CL_Disconnect_f);
	Cmd_AddCommand ("record", CL_Record_f);
	Cmd_AddCommand ("stop", CL_Stop_f);
	Cmd_AddCommand ("playdemo", CL_PlayDemo_f);
	Cmd_AddCommand ("timedemo", CL_TimeDemo_f);
}
