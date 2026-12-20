/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
#include <assert.h>
#include "mathlib.h"
#include "const.h"
#include "usercmd.h"
#include "pm_defs.h"
#include "pm_movevars.h"
#include <stdio.h>  // NULL
#include <math.h>   // sqrt
#include <string.h> // strcpy
#include <stdlib.h> // atoi
#include <ctype.h>  // isspace
#include "com_model.h"
#include "stringlib.h"


// g-cont. Damn! stupid valve coders!!!
#ifdef CLIENT_DLL
#include "cdll_int.h"
extern cl_enginefunc_t gEngfuncs;
#define AngleVectors	(*gEngfuncs.pfnAngleVectors)
#include "hud.h"
#include "r_local.h"
#include "event_api.h"
#include "r_quakeparticle.h"
#include "utils.h"
#else
#include "extdll.h"
#include "eiface.h"
#include "util.h"
extern enginefuncs_t g_engfuncs;
#define AngleVectors	(*g_engfuncs.pfnAngleVectors)
extern DLL_GLOBAL BOOL	g_fGameOver;
#endif
static int pm_shared_initialized = 0;

#pragma warning( disable : 4305 )
playermove_t *pmove = NULL;

// diffusion - upside down edits are from Yalter's code (thank you dear sir) - https://bitbucket.org/YaLTeR/bunnymod-pro/branch/Upside-Down

// Ducking time
#define TIME_TO_DUCK	0.4
#define DUCK_HULL_MIN	-18
#define DUCK_HULL_MAX	18
#define DUCK_VIEW		12
#define PM_DEAD_VIEWHEIGHT	-8
#define MAX_CLIMB_SPEED	190
#define STUCK_MOVEUP 1
#define STUCK_MOVEDOWN -1
#define HULL_MIN		-36
#define HULL_MAX		36

#define CTEXTURESMAX		1024			// max number of textures loaded 512
#define CBTEXTURENAMEMAX	24			// only load first n chars of name 13

#define CHAR_TEX_CONCRETE	'C'			// texture types
#define CHAR_TEX_METAL		'M'
#define CHAR_TEX_DIRT		'D'
#define CHAR_TEX_VENT		'V'
#define CHAR_TEX_GRATE		'G'
#define CHAR_TEX_TILE		'T'
#define CHAR_TEX_SLOSH		'S'
#define CHAR_TEX_WOOD		'W'
#define CHAR_TEX_COMPUTER	'P'
#define CHAR_TEX_GLASS		'Y'
#define CHAR_TEX_FLESH		'F'
//diffusion
#define CHAR_TEX_WOODSTEP	'K'
#define CHAR_TEX_SNOW		'J'
#define CHAR_TEX_CARPET		'Q'
#define CHAR_TEX_GRASS		'E'
#define CHAR_TEX_GRAVEL		'R'
#define CHAR_TEX_NONE		'N' // no impact sound

#define STEP_CONCRETE	0		// default step sound
#define STEP_METAL		1		// metal floor
#define STEP_DIRT		2		// dirt, sand, rock
#define STEP_VENT		3		// ventillation duct
#define STEP_GRATE		4		// metal grating
#define STEP_TILE		5		// floor tiles
#define STEP_SLOSH		6		// shallow liquid puddle
#define STEP_WADE		7		// wading in liquid
#define STEP_LADDER		8		// climbing ladder
// diffusion additions
#define STEP_WOOD		9
#define STEP_SNOW		10
#define STEP_CARPET		11
#define STEP_GRASS		12
#define STEP_GRAVEL		13
#define STEP_GLASS		14
#define STEP_NONE		15		// no sound
#define STEP_LADDER_WOOD 16 // custom ladder

#define PLAYER_FATAL_FALL_SPEED		1024// approx 60 feet
#define PLAYER_MAX_SAFE_FALL_SPEED		540//580// approx 20 feet
#define DAMAGE_FOR_FALL_SPEED			(float) 100 / ( PLAYER_FATAL_FALL_SPEED - PLAYER_MAX_SAFE_FALL_SPEED )// damage per unit per second.
#define PLAYER_MIN_BOUNCE_SPEED		200
#define PLAYER_FALL_PUNCH_THRESHHOLD		(float)320 //won't punch player's screen/make scrape noise unless player falling at least this fast.//diffusion - was 350

#define PLAYER_LONGJUMP_SPEED			(pmove->maxspeed * 1.095f) // how fast we longjump
#define PM_CHECKSTUCK_MINTIME			0.05f	// Don't check again too quickly.

// double to float warning
#pragma warning(disable : 4244)
#define max(a, b)  (((a) > (b)) ? (a) : (b))
#define min(a, b)  (((a) < (b)) ? (a) : (b))
// up / down
#define	PITCH	0
// left / right
#define	YAW		1
// fall over
#define	ROLL	2 

#define MAX_CLIENTS 32

static Vector rgv3tStuckTable[54];
static int rgStuckLast[MAX_CLIENTS][2];
static float rgStuckCheckTime[MAX_CLIENTS][2]; // Last time we did a full
	
// Texture names
static int gcTextures = 0;
static char grgszTextureName[CTEXTURESMAX][CBTEXTURENAMEMAX];	
static char grgchTextureType[CTEXTURESMAX];

int g_onladder = 0;

//============================================================================
// waterlevel is always zero on client...
// so this is a weird workaround
//============================================================================
int PM_GetWaterLevel( void )
{
#ifdef CLIENT_DLL
	return tr.viewparams.waterlevel;
#else
	return pmove->waterlevel;
#endif
}

void PM_SwapTextures( int i, int j )
{
	char chTemp;
	char szTemp[ CBTEXTURENAMEMAX ];

	Q_strncpy( szTemp, grgszTextureName[ i ], sizeof( szTemp ));
	chTemp = grgchTextureType[ i ];
	
	Q_strncpy( grgszTextureName[ i ], grgszTextureName[ j ], sizeof( grgszTextureName[ i ] ));
	grgchTextureType[ i ] = grgchTextureType[ j ];

	Q_strncpy( grgszTextureName[ j ], szTemp, sizeof( grgszTextureName[ j ] ));
	grgchTextureType[ j ] = chTemp;
}

void PM_SortTextures( void )
{
	// Bubble sort, yuck, but this only occurs at startup and it's only 512 elements...
	for( int i = 0; i < gcTextures; i++ )
	{
		for( int j = i + 1; j < gcTextures; j++ )
		{
			if( Q_stricmp( grgszTextureName[i], grgszTextureName[j] ) > 0 )
			{
				// Swap
				PM_SwapTextures( i, j );
			}
		}
	}
}

#define DASH_DURATION_MS	150.0f
#define DASH_COOLDOWN_MS	1000.0f
#define DASH_SPEED_MULT		10.0f

void PM_ResetDash( void )
{
	pmove->vuser2[0] = 0;
	pmove->vuser2[1] = 0;
}

void PM_Dash( void )
{
	// predicted state, stored in vuser2 (rolled back on client replays, copied to/from pev on the server)
	float &dashTime = pmove->vuser2.x;	// ms left of the dash, 0 = not dashing
	float &cooldown = pmove->vuser2.y;	// ms left until the next dash is allowed
	float &staminaval = pmove->vuser2.z;

	const float msec = pmove->cmd.msec;

	if( cooldown > 0.0f )
		cooldown = max( 0.0f, cooldown - msec );

	// dash in progress
	if( dashTime > 0.0f )
	{
		dashTime -= msec;

		// clamp velocity to not overshoot
		if( !(pmove->effects & EF_UPSIDEDOWN) && pmove->velocity.z > 500.0f )
		{
			pmove->velocity.z *= 0.25f;
		}
		else if( pmove->effects & EF_UPSIDEDOWN && pmove->velocity.z < -500.0f )
		{
			pmove->velocity.z *= 0.25f;
		}

		if( dashTime <= 0.0f )
		{
			dashTime = 0.0f;

			// dash is over: undo the boost
			pmove->velocity.x /= DASH_SPEED_MULT;
			pmove->velocity.y /= DASH_SPEED_MULT;
			pmove->velocity.z *= 0.2f; // don't throw the player into the floor
		}

		return;
	}

	const bool bHasSuit = (Q_atoi( pmove->PM_Info_ValueForKey( pmove->physinfo, "suit" ) ) > 0);
	const bool bCanDash = (Q_atoi( pmove->PM_Info_ValueForKey( pmove->physinfo, "CanDash" ) ) > 0);

	// start a new dash?
	if( pmove->cmd.impulse != 200 )
		return;

#ifdef CLIENT_DLL
	if( !bCanDash )
		gHUD.m_Message.MessageAdd( "UTIL_NODASH" );
#endif

	if( !bHasSuit || !bCanDash || cooldown > 0.0f || staminaval < 1.0f || pmove->velocity.Length2D() <= 100.0f )
		return;

	if( pmove->cmd.forwardmove == 0 && pmove->cmd.sidemove == 0 )
		return;

	float dash_spd_mult = DASH_SPEED_MULT;
	if( staminaval > 30.0f )
	{
		staminaval -= 30.0f;
	}
	else
	{
		dash_spd_mult *= staminaval / 30.0f;
		staminaval = 0.0f;
	}

	pmove->velocity.x *= dash_spd_mult;
	pmove->velocity.y *= dash_spd_mult;

	dashTime = DASH_DURATION_MS;
	cooldown = DASH_COOLDOWN_MS;

#ifdef CLIENT_DLL
	// add shake
	gHUD.shake.amplitude = dash_spd_mult * 0.25f;
	gHUD.shake.duration = 0.5f;
	gHUD.shake.frequency = 1000.0f;
	gHUD.shake.time = tr.time + 0.5f;
	gHUD.shake.next_shake = 0.0f; // apply immediately

	if( PM_GetWaterLevel() == 3 )
	{
		gEngfuncs.pEventAPI->EV_PlaySound( gEngfuncs.GetLocalPlayer()->index, NULL, CHAN_STATIC, "player/dash_underwater.wav", dash_spd_mult * 0.1f, 0, SND_CHANGE_VOL | SND_CHANGE_PITCH, PITCH_NORM );
		
		// make bubbles. lots of copypaste from UTIL_WaterLevel etc...
		Vector mins = pmove->origin - Vector( 64, 64, 64 );
		Vector maxs = pmove->origin + Vector( 64, 64, 64 );
		Vector mid = (mins + maxs) * 0.5f;
		const Vector position = mid;
		float minz = mid.z;
		float maxz = mid.z + 1024.0f;
		Vector midUp = position;
		midUp.z = minz;

		// set waterlevels
		float flHeight = 0.0f;
		if( POINT_CONTENTS( midUp ) != CONTENTS_WATER )
			flHeight = minz;
		else
		{
			midUp.z = maxz;
			if( POINT_CONTENTS( midUp ) == CONTENTS_WATER )
				flHeight = maxz;
			else
			{
				float diff = maxz - minz;
				while( diff > 1.0 )
				{
					midUp.z = minz + diff / 2.0;
					if( POINT_CONTENTS( midUp ) == CONTENTS_WATER )
						minz = midUp.z;
					else
						maxz = midUp.z;

					diff = maxz - minz;
				}
			}
		}

		flHeight -= mins.z;

		// do bubbles
		R_Bubbles( mins, maxs, flHeight, 50, 8 );
	}
	else
		gEngfuncs.pEventAPI->EV_PlaySound( gEngfuncs.GetLocalPlayer()->index, NULL, CHAN_STATIC, "player/dash.wav", dash_spd_mult * 0.1f, 0, SND_CHANGE_VOL | SND_CHANGE_PITCH, PITCH_NORM );
#endif
}

/*
===============
PM_ParticleLine

================
*/
void PM_ParticleLine( const Vector start, const Vector end, int pcolor )
{
	// determine distance;
	Vector diff = end - start;
	float len = diff.Length();
	diff = diff.Normalize();

	float curdist = 0;

	while( curdist <= len )
	{
		Vector curpos = start + curdist * diff;
		pmove->PM_Particle( curpos, pcolor, 5, 0, 0 );
		curdist += 0.5f;
	}
}

void PM_InitTextureTypes()
{
	char buffer[1024];  // diffusion test 512
	int i, j;
	byte *pMemFile;
	int fileSize, filePos = 0;
	static qboolean bTextureTypeInit = false;

	if ( bTextureTypeInit )
		return;

	memset(&(grgszTextureName[0][0]), 0, sizeof( grgszTextureName ));
	memset(grgchTextureType, 0, sizeof( grgchTextureType ));

	gcTextures = 0;
	memset(buffer, 0, sizeof( buffer ));  // 512

	pMemFile = pmove->COM_LoadFile( "data/materials.txt", 5, &fileSize );
	if ( !pMemFile )
		return;

//	filePos = 0;
	// for each line in the file...
	while ( pmove->memfgets( pMemFile, fileSize, &filePos, buffer, sizeof(buffer) - 1 ) != NULL && gcTextures < CTEXTURESMAX )  // 511
	{
		// skip whitespace
		i = 0;
		/*
		while(buffer[i] && isspace(buffer[i]))
			i++;
		
		if (!buffer[i])
			continue;

		// skip comment lines
		if (buffer[i] == '/' || !isalpha(buffer[i]))
			continue;*/
		// diffusion - https://github.com/ValveSoftware/halflife/issues/3329
		while( buffer[i] && isspace( buffer[i] ) )
			i++;

		char *commentStart = Q_strstr( buffer, "//" );

		if( commentStart )
			*commentStart = '\0';

		if( !buffer[i] )
			continue;

		// skip comment lines
		if( !isalpha( buffer[i] ) )
			continue;

		// get texture type
		grgchTextureType[gcTextures] = toupper(buffer[i++]);

		// skip whitespace
		while(buffer[i] && isspace(buffer[i]))
			i++;
		
		if (!buffer[i])
			continue;

		// get sentence name
		j = i;
		while (buffer[j] && !isspace(buffer[j]))
			j++;

	//	if (!buffer[j])
	//		continue;
		if( i == j ) // diffusion - https://github.com/ValveSoftware/halflife/issues/3328
			continue;

		// null-terminate name and save in sentences array
		j = min (j, CBTEXTURENAMEMAX - 1 + i);
		buffer[j] = 0;
		Q_strcpy( &(grgszTextureName[gcTextures++][0]), &(buffer[i]) );
//		pmove->Con_Printf( "%c %s\n", grgchTextureType[gcTextures-1], grgszTextureName[gcTextures-1] );
	}
	
//	for( i = 0; i < gcTextures; i++ )
//		pmove->Con_Printf( "%c %s\n", grgchTextureType[i], grgszTextureName[i] );
	// Must use engine to free since we are in a .dll
	pmove->COM_FreeFile ( pMemFile );

	PM_SortTextures();

	bTextureTypeInit = true;
}

char PM_FindTextureType( const char *name )
{
	int left, right, pivot;
	int val;

	assert( pm_shared_initialized );

	left = 0;
	right = gcTextures - 1;

	while ( left <= right )
	{
		pivot = ( left + right ) / 2;

		val = Q_stricmp( name, grgszTextureName[ pivot ] );
		if ( val == 0 )
		{
			return grgchTextureType[ pivot ];
		}
		else if ( val > 0 )
		{
			left = pivot + 1;
		}
		else if ( val < 0 )
		{
			right = pivot - 1;
		}
	}

	return CHAR_TEX_CONCRETE;
}

void PM_PlayGroupSound( const char* szValue, int irand, float fvol )
{
	static char szBuf[128];
	int i;
	for (i = 0; szValue[i]; i++)
	{
		if (szValue[i] == '?')
		{
			Q_strncpy(szBuf, szValue, sizeof( szBuf ));
			switch (irand)
			{
			// right foot
			case 0:	szBuf[i] = '1';	break;
			case 1:	szBuf[i] = '3';	break;
			// left foot
			case 2:	szBuf[i] = '2';	break;
			case 3:	szBuf[i] = '4';	break;
			default: szBuf[i] = '#';
			}
			pmove->PM_PlaySound( CHAN_BODY, szBuf, fvol, ATTN_NORM, 0, PITCH_NORM );
			return;
		}
	}
	pmove->PM_PlaySound( CHAN_BODY, szValue, fvol, ATTN_NORM, 0, PITCH_NORM );
}

void PM_PlayStepSound( int step, float fvol )
{
	static int last_rand = -1; // the footstep sound will never repeat twice in a row
	static int irand = 0;
	Vector hvel;

	if ( !pmove->runfuncs )
		return;

	// diffusion - small price to pay for a drone without step sounds...ugh
	if( pmove->flags & FL_ONTRAIN )
		return;

	// FIXME mp_footsteps needs to be a movevar
	if ( pmove->multiplayer && !pmove->movevars->footsteps )
		return;

	hvel = pmove->velocity;
	hvel[2] = 0.0;

	// irand - 0,1 for right foot, 2,3 for left foot
	// used to alternate left and right foot
	// FIXME, move to player state
#ifdef CLIENT_DLL
	float height = (pmove->player_maxs[pmove->usehull][2] - pmove->player_mins[pmove->usehull][2]) * 0.5f;
	Vector SplashOrg = pmove->origin; // initialize vector
#endif
	switch (step)
	{
	default:
	case STEP_CONCRETE:
		irand = pmove->RandomLong( 0, 5 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 5 );
		last_rand = irand;
		switch (irand)
		{
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/step1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/step2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 2:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/step3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 3:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/step4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 4:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/step5.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 5:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/step6.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
		break;
	case STEP_NONE:
		break;
	case STEP_METAL:
		irand = pmove->RandomLong( 0, 3 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 3 );
		last_rand = irand;
		switch(irand)
		{
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/metal1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/metal3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 2:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/metal2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 3:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/metal4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
		break;
	case STEP_DIRT:
		irand = pmove->RandomLong( 0, 3 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 3 );
		last_rand = irand;
		switch(irand)
		{
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/dirt1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/dirt3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 2:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/dirt2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 3:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/dirt4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
#ifdef CLIENT_DLL
		// make dust particles
		if( !PM_GetWaterLevel() && fvol > 0.2f )
			g_pParticles.Smoke( 0, 1/*sand particle*/, pmove->origin - Vector( 0, 0, height - 2 ), Vector( 0, 0, 5 ), 1, 0.15f, 10, 1 );
#endif
		break;
	case STEP_VENT:
		irand = pmove->RandomLong( 0, 3 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 3 );
		last_rand = irand;
		switch(irand)
		{
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/duct1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/duct3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 2:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/duct2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 3:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/duct4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
		break;
	case STEP_GRATE:
		irand = pmove->RandomLong( 0, 3 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 3 );
		last_rand = irand;
		switch(irand)
		{
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/grate1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/grate3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 2:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/grate2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 3:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/grate4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
		break;
	case STEP_TILE:
		irand = pmove->RandomLong( 0, 4 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 4 );
		last_rand = irand;
		switch(irand)
		{
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/tile1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/tile3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 2:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/tile2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 3:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/tile4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 4: pmove->PM_PlaySound( CHAN_BODY, "footsteps/tile5.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
		break;
	case STEP_SLOSH:
		irand = pmove->RandomLong( 0, 3 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 3 );
		last_rand = irand;
		switch(irand)
		{
		// diffusion - chan_static so the sound won't be cut off
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_STATIC, "footsteps/slosh1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_STATIC, "footsteps/slosh3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 2:	pmove->PM_PlaySound( CHAN_STATIC, "footsteps/slosh2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 3:	pmove->PM_PlaySound( CHAN_STATIC, "footsteps/slosh4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
#ifdef CLIENT_DLL
		SplashOrg = R_MakeWaterSplash( pmove->origin + Vector( 0, 0, height ), pmove->origin - Vector( 0, 0, height ) );
#endif
		break;
	case STEP_WADE:
		irand = pmove->RandomLong( 0, 3 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 3 );
		last_rand = irand;
		// diffusion - chan_static so the sound won't be cut off
		switch (irand)
		{
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_STATIC, "footsteps/wade1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_STATIC, "footsteps/wade2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 2:	pmove->PM_PlaySound( CHAN_STATIC, "footsteps/wade3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 3:	pmove->PM_PlaySound( CHAN_STATIC, "footsteps/wade4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}

		// diffusion - add water splash
#ifdef CLIENT_DLL
		SplashOrg = R_MakeWaterSplash( pmove->origin + Vector( 0, 0, height ), pmove->origin - Vector( 0, 0, height ) );
		g_pParticles.WaterRingParticle( 0, SplashOrg );
#endif
		break;
	case STEP_LADDER:
		irand = pmove->RandomLong( 0, 3 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 3 );
		last_rand = irand;
		switch(irand)
		{
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/ladder1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/ladder3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 2:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/ladder2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 3:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/ladder4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
		break;
	case STEP_LADDER_WOOD:
		irand = pmove->RandomLong( 0, 3 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 3 );
		last_rand = irand;
		switch( irand )
		{
			// right foot
		case 0:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/ladder_wood1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/ladder_wood3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
			// left foot
		case 2:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/ladder_wood2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 3:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/ladder_wood4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
		break;
	case STEP_WOOD:
		irand = pmove->RandomLong( 0, 5 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 5 );
		last_rand = irand;
		switch(irand)
		{
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/wood1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/wood2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 2:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/wood3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 3:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/wood4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 4:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/wood5.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 5:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/wood6.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
		break;
	case STEP_SNOW:
		irand = pmove->RandomLong( 0, 5 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 5 );
		last_rand = irand;
		switch(irand)
		{
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/snow1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/snow2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 2:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/snow3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 3:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/snow4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 4:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/snow5.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 5:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/snow6.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
		break;
	case STEP_CARPET:
		irand = pmove->RandomLong( 0, 5 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 5 );
		last_rand = irand;
		switch(irand)
		{
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/carpet1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/carpet2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 2:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/carpet3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 3:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/carpet4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 4:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/carpet5.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 5:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/carpet6.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
		break;
	case STEP_GRASS:
		irand = pmove->RandomLong( 0, 5 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 5 );
		last_rand = irand;
		switch(irand)
		{
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/grass1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/grass2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 2:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/grass3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 3:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/grass4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 4:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/grass5.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 5:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/grass6.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
		break;
	case STEP_GRAVEL:
		irand = pmove->RandomLong( 0, 5 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 5 );
		last_rand = irand;
		switch(irand)
		{
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/gravel1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/gravel2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 2:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/gravel3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 3:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/gravel4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 4:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/gravel5.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 5:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/gravel6.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
#ifdef CLIENT_DLL
		// make dust particles
		if( !PM_GetWaterLevel() && fvol > 0.2f )
			g_pParticles.Smoke( 0, 1/*sand particle*/, pmove->origin - Vector( 0, 0, height - 2 ), Vector( 0, 0, 5 ), 1, 0.15f, 10, 1 );
#endif
		break;
	case STEP_GLASS:
		irand = pmove->RandomLong( 0, 5 );
		while( irand == last_rand )
			irand = pmove->RandomLong( 0, 5 );
		last_rand = irand;
		switch(irand)
		{
		// right foot
		case 0:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/glass1.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 1:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/glass2.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 2:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/glass3.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		// left foot
		case 3:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/glass4.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 4:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/glass5.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		case 5:	pmove->PM_PlaySound( CHAN_BODY, "footsteps/glass6.wav", fvol, ATTN_NORM, 0, PITCH_NORM );	break;
		}
		break;
	}
}	

int PM_MapTextureTypeStepType(char chTextureType)
{
	switch (chTextureType)
	{
		default:
		case CHAR_TEX_CONCRETE:	return STEP_CONCRETE; break;
		case CHAR_TEX_METAL: return STEP_METAL;	break;
		case CHAR_TEX_DIRT: return STEP_DIRT; break;
		case CHAR_TEX_VENT: return STEP_VENT; break;
		case CHAR_TEX_GRATE: return STEP_GRATE; break;
		case CHAR_TEX_TILE: return STEP_TILE; break;
		case CHAR_TEX_SLOSH: return STEP_SLOSH; break;

		case CHAR_TEX_WOOD: return STEP_WOOD; break; // UNDONE those two should be unified
		case CHAR_TEX_WOODSTEP: return STEP_WOOD; break;

		case CHAR_TEX_SNOW: return STEP_SNOW; break;
		case CHAR_TEX_CARPET: return STEP_CARPET; break;
		case CHAR_TEX_GRASS: return STEP_GRASS; break;
		case CHAR_TEX_GRAVEL: return STEP_GRAVEL; break;
		case CHAR_TEX_GLASS: return STEP_GLASS; break;
		case CHAR_TEX_NONE: return STEP_NONE; break;
	}
}

/*
====================
PM_CategorizeTextureType

Determine texture info for the texture we are standing on.
====================
*/
void PM_CategorizeTextureType( void )
{
	if( pmove->movetype == MOVETYPE_NOCLIP )
		return;

	const float dir = (pmove->effects & EF_UPSIDEDOWN) ? -1.0f : 1.0f;
	const float depth = (pmove->flags & FL_DUCKING) ? 25.0f : 50.0f;

	// center first, then 4 corners
	static const float offs[5][2] = { {0,0}, {-16,-16}, {16,-16}, {16,16}, {-16,16} };

	for( int i = 0; i < 5; i++ )
	{
		Vector start = pmove->origin;
		start[0] += offs[i][0];
		start[1] += offs[i][1];

		Vector end = start;
		end[2] -= dir * depth;

		pmtrace_t *trace = pmove->PM_TraceLine( start, end, 0, 2, -1 );
		if( trace->fraction >= 1.0f || trace->ent < 0 )
			continue;

		// onground can be -1 on slopes at speed, so use the entity we actually hit
		int ground = (pmove->onground != -1) ? pmove->onground : trace->ent;

		const char *pTextureName = pmove->PM_TraceTexture( ground, start, end );
		if( !pTextureName )
			continue;

		// strip leading '-0' or '+0~' or '{' or '!'
		if( *pTextureName == '-' || *pTextureName == '+' )
			pTextureName += 2;

		if( *pTextureName == '{' || *pTextureName == '!' || *pTextureName == '~' || *pTextureName == ' ' )
			pTextureName++;

		Q_strncpy( pmove->sztexturename, pTextureName, sizeof( pmove->sztexturename ) );
		pmove->sztexturename[sizeof( pmove->sztexturename ) - 1] = 0;
		pmove->chtexturetype = PM_FindTextureType( pmove->sztexturename );
		return;
	}

	// if nothing found (maybe not onground) keep the last known texture instead of resetting to concrete
}

void PM_StayOnGround( void )
{
	pmtrace_t trace;
	Vector start, end;

	// don't snap if we're not supposed to be on ground or are in water jump
	if( pmove->onground == -1 || pmove->waterjumptime )
		return;

	if( pmove->movetype == MOVETYPE_NOCLIP || pmove->spectator )
		return;

	if( pmove->cmd.buttons & IN_DUCK || pmove->flags & FL_DUCKING )
		return;

	const float speed = pmove->velocity.Length();
	if( speed < 100.0f || speed > 500.0f )
		return;

	start = end = pmove->origin;

	if( pmove->effects & EF_UPSIDEDOWN )
	{
		start.z -= 2.0f;
		end.z += pmove->movevars->stepsize;
	}
	else
	{
		start.z += 2.0f;
		end.z -= pmove->movevars->stepsize;
	}

	// see how far we can go without getting stuck
	trace = pmove->PM_PlayerTrace( pmove->origin, start, PM_NORMAL, -1 );
	start = trace.endpos;

	// trace the full step distance from the safe position
	trace = pmove->PM_PlayerTrace( start, end, PM_NORMAL, -1 );

	if( trace.fraction > 0.0f &&			// moved at least a little
		trace.fraction < 1.0f &&			// hit something
		!trace.startsolid && !trace.allsolid &&
		((pmove->effects & EF_UPSIDEDOWN) ?
			(trace.plane.normal[2] <= -0.7f) :
			(trace.plane.normal[2] >= 0.7f)) )
	{
		// only snap if the distance is meaningful
		float flDelta = fabs( pmove->origin.z - trace.endpos.z );
		if( flDelta > 0.03125f )			// 1/32 unit, similar to Source's COORD_RESOLUTION check
		{
			pmove->origin = trace.endpos;
		}
	}
}

void PM_UpdateStepSound( int LadderSound = 0 )
{
	if( pmove->movetype == MOVETYPE_NOCLIP )
		return;

	if( pmove->flTimeStepSound > 0 )
		return;

	if( pmove->flags & FL_FROZEN )
		return;
	
	int	fWalking;
	float fvol;
	Vector knee;
	Vector feet;
	Vector center;
	float height;
	
	float velrun;
	float velwalk;
	float flduck;
	int step;

	float speed = pmove->velocity.Length();

	// diffusion - don't play step sound when fully submerged and walking on the bottom
	if( PM_GetWaterLevel() == 3 )
		return;

	PM_CategorizeTextureType();

	// determine if we are on a ladder
	bool fLadder = ( pmove->movetype == MOVETYPE_FLY );

	// diffusion - don't do this every frame during these conditions
	if( !fLadder )
	{
		if( (pmove->onground == -1) || (speed == 0) )
		{
			pmove->flTimeStepSound = 10; // 0.01 sec delay
			return;
		}

		if( speed < 50 )
			return; // diffusion - don't bother
	}

	// UNDONE: need defined numbers for run, walk, crouch, crouch run velocities!!!!	
	if ( ( pmove->flags & FL_DUCKING) || fLadder )
	{
		velwalk = 60;		// These constants should be based on cl_movespeedkey * cl_forwardspeed somehow
		velrun = 80;		// UNDONE: Move walking to server
		flduck = 100;
	}
	else
	{
		velwalk = 120;
		velrun = 210;
		flduck = 100;  // diffusion - more time between regular walking sounds (to account player's model animation)
	}
	
	if ( (pmove->cmd.buttons & IN_RUN) && (pmove->cmd.buttons & IN_FORWARD) && !(pmove->flags & FL_DUCKING))  // DiffusionSprint
		flduck = -20;

	// If we're on a ladder or on the ground, and we're moving fast enough,
	//  play step sound.  Also, if pmove->flTimeStepSound is zero, get the new
	//  sound right away - we just started moving in new level.
	if ( (fLadder || ( pmove->onground != -1 ) ) &&
		( speed > 0.0 ) &&
		( speed >= velwalk || !pmove->flTimeStepSound ) )
	{
		fWalking = speed < velrun;		

		center = knee = feet = pmove->origin;

		height = pmove->player_maxs[ pmove->usehull ][ 2 ] - pmove->player_mins[ pmove->usehull ][ 2 ];

		knee[2] = pmove->origin[2] - 0.3 * height;
		feet[2] = pmove->origin[2] - 0.5 * height;

		// find out what we're stepping in or on...
		if (fLadder)
		{
			switch( LadderSound )
			{
			default:
			case 0:
				step = STEP_LADDER;
			break;
			case 1:
				step = STEP_LADDER_WOOD;
			break;
			}

			fvol = 0.1 + pmove->velocity.Length() * 0.001;// diffusion - was 0.35; some changes here
			if( fvol < 0.15 ) fvol = 0;
			fvol = bound(0, fvol, 0.35);
			pmove->flTimeStepSound = 350;
		}
		else if ( pmove->PM_PointContents ( knee, NULL ) == CONTENTS_WATER )
		{
			step = STEP_WADE;
			fvol = 0.65;
		//	pmove->flTimeStepSound = 600;
			pmove->flTimeStepSound = fWalking ? 500 : 400;
		}
		else if ( pmove->PM_PointContents ( feet, NULL ) == CONTENTS_WATER )
		{
			step = STEP_SLOSH;
			fvol = fWalking ? 0.2 : 0.5;
			pmove->flTimeStepSound = fWalking ? 400 : 300;		
		}
		else
		{
			// find texture under player, if different from current texture, 
			// get material type
			step = PM_MapTextureTypeStepType( pmove->chtexturetype );

			switch ( pmove->chtexturetype )
			{
			default:
			case CHAR_TEX_CONCRETE:						
				fvol = fWalking ? 0.2 : 0.5;
				pmove->flTimeStepSound = fWalking ? 400 : 300;
				break;

			case CHAR_TEX_METAL:	
				fvol = fWalking ? 0.2 : 0.5;
				pmove->flTimeStepSound = fWalking ? 400 : 300;
				break;

			case CHAR_TEX_DIRT:	
				fvol = fWalking ? 0.25 : 0.55;
				pmove->flTimeStepSound = fWalking ? 400 : 300;
				break;

			case CHAR_TEX_VENT:	
				fvol = fWalking ? 0.4 : 0.7;
				pmove->flTimeStepSound = fWalking ? 400 : 300;
				break;

			case CHAR_TEX_GRATE:
				fvol = fWalking ? 0.2 : 0.5;
				pmove->flTimeStepSound = fWalking ? 400 : 300;
				break;

			case CHAR_TEX_TILE:	
				fvol = fWalking ? 0.2 : 0.5;
				pmove->flTimeStepSound = fWalking ? 400 : 300;
				break;

			case CHAR_TEX_SLOSH:
				fvol = fWalking ? 0.2 : 0.5;
				pmove->flTimeStepSound = fWalking ? 400 : 300;
				break;
			}
		}
		
		pmove->flTimeStepSound += flduck; // slower step time if ducking

		// play the sound
		// 35% volume if ducking
		if ( pmove->flags & FL_DUCKING )
			fvol *= 0.35;
		
		PM_PlayStepSound( step, fvol );
	}
}

/*
=================
PM_UpdateTurnStepSound

when the player turns in place on the ground, play a faint footstep (this idea is common, but I got inspired by BioShock)
=================
*/
#define PM_TURNSTEP_DEGREES		35.0f	// accumulated yaw change needed for one step
#define PM_TURNSTEP_MININTERVAL	0.35	// seconds, hard rate limit between turn steps, to prevent spam
#define PM_TURNSTEP_RESETTIME	0.3		// seconds without turning - forget accumulated angle
#define PM_TURNSTEP_MAXSPEED	75.0f	// horizontal speed limit
#define PM_TURNSTEP_VOLSCALE	0.5f	// play at half volume

struct turnstep_state_t
{
	float	prevYaw;
	float	accum;
	double	lastCallTime;
	double	lastTurnTime;
	double	lastSoundTime;
	bool	valid;
};

static turnstep_state_t g_TurnStep[MAX_CLIENTS];

void PM_UpdateTurnStepSound( void )
{
	const int idx = pmove->player_index;

	if( idx < 0 || idx >= MAX_CLIENTS )
		return;

	turnstep_state_t &ts = g_TurnStep[idx];
	const double now = pmove->Sys_FloatTime();

	// the angle tracks every call, including client prediction replays (runfuncs = 0).
	// This way, the call that actually has runfuncs set sees the previous command's angle.
	const float yaw = pmove->cmd.viewangles[YAW];
	float delta = yaw - ts.prevYaw;
	const bool wasValid = ts.valid;
	const double gap = now - ts.lastCallTime;

	ts.prevYaw = yaw;
	ts.lastCallTime = now;
	ts.valid = true;

	// only the real (non-replayed) command may accumulate and play sounds,
	// otherwise the client would count the same rotation several times
	if( !pmove->runfuncs )
		return;

	// first call or we haven't been here for a while (spectator, dead, changelevel etc.)
	if( !wasValid || gap > 0.25 )
	{
		ts.accum = 0;
		return;
	}

	while( delta > 180.0f ) delta -= 360.0f;
	while( delta < -180.0f ) delta += 360.0f;

	if( pmove->dead || ( pmove->flags & ( FL_FROZEN | FL_ONTRAIN ) ) )
	{
		ts.accum = 0;
		return;
	}

	if( pmove->movetype != MOVETYPE_WALK || g_onladder || pmove->onground == -1 )
	{
		ts.accum = 0;
		return;
	}

	if( PM_GetWaterLevel() == 3 )
	{
		ts.accum = 0;
		return;
	}

	Vector hvel = pmove->velocity;
	hvel[2] = 0;

	if( hvel.Length() >= PM_TURNSTEP_MAXSPEED )
	{
		ts.accum = 0;
		return;
	}

	// forget partial turns after a pause
	if( ( now - ts.lastTurnTime ) > PM_TURNSTEP_RESETTIME )
		ts.accum = 0;

	if( fabsf( delta ) > 0.05f )
	{
		ts.lastTurnTime = now;
		ts.accum += fabsf( delta );
	}

	if( ts.accum < PM_TURNSTEP_DEGREES )
		return;

	// rate limit (very fast or scripted rotations): wait but don't build up a bunch of sounds
	if( ( now - ts.lastSoundTime ) < PM_TURNSTEP_MININTERVAL )
	{
		ts.accum = PM_TURNSTEP_DEGREES;
		return;
	}

	PM_CategorizeTextureType();

	Vector knee = pmove->origin;
	Vector feet = pmove->origin;
	const float height = pmove->player_maxs[pmove->usehull][2] - pmove->player_mins[pmove->usehull][2];
	knee[2] = pmove->origin[2] - 0.3f * height;
	feet[2] = pmove->origin[2] - 0.5f * height;

	int step;
	float fvol;

	if( pmove->PM_PointContents( knee, NULL ) == CONTENTS_WATER )
	{
		step = STEP_WADE;
		fvol = 0.65f;
	}
	else if( pmove->PM_PointContents( feet, NULL ) == CONTENTS_WATER )
	{
		step = STEP_SLOSH;
		fvol = 0.2f;
	}
	else
	{
		step = PM_MapTextureTypeStepType( pmove->chtexturetype );

		switch( pmove->chtexturetype )
		{
		case CHAR_TEX_DIRT:	fvol = 0.25f; break;
		case CHAR_TEX_VENT:	fvol = 0.4f; break;
		default:			fvol = 0.2f; break;
		}
	}

	if( step == STEP_NONE )
		return;

	fvol *= PM_TURNSTEP_VOLSCALE;

	if( pmove->flags & FL_DUCKING )
		fvol *= 0.35f;

	PM_PlayStepSound( step, fvol );

	ts.accum = 0;
	ts.lastSoundTime = now;
}

/*
================
PM_AddToTouched

Add's the trace result to touch list, if contact is not already in list.
================
*/
qboolean PM_AddToTouched(pmtrace_t trace, Vector impactvelocity)
{
	int i;

	for (i = 0; i < pmove->numtouch; i++)
	{
		if (pmove->touchindex[i].ent == trace.ent)
			break;
	}
	if (i != pmove->numtouch)  // Already in list.
		return false;

	if( pmove->onground != -1 && trace.ent == pmove->onground )
	{
		physent_t *pe = &pmove->physents[pmove->onground];

		// we're standing on pushable. Clear impulse
		if( pe->movetype == MOVETYPE_PUSHSTEP )
			impactvelocity = g_vecZero;
	}

	trace.deltavelocity = impactvelocity;

	if( pmove->numtouch >= MAX_PHYSENTS )
	{
		pmove->Con_DPrintf( "Too many entities were touched!\n" );
		return false;
	}

	pmove->touchindex[pmove->numtouch++] = trace;

	return true;
}

/*
================
PM_CheckVelocity

See if the player has a bogus velocity value.
================
*/
void PM_CheckVelocity( void )
{
	// bound velocity
	for( int i = 0; i < 3; i++ )
	{
		// See if it's bogus.
		if (IS_NAN(pmove->velocity[i]))
		{
			pmove->Con_Printf ("PM  Got a NaN velocity %i\n", i);
			pmove->velocity[i] = 0;
		}
		if (IS_NAN(pmove->origin[i]))
		{
			pmove->Con_Printf ("PM  Got a NaN origin on %i\n", i);
			pmove->origin[i] = 0;
		}

		// Bound it.
		if (pmove->velocity[i] > pmove->movevars->maxvelocity) 
		{
			pmove->Con_DPrintf ("PM  Got a velocity too high on %i\n", i);
			pmove->velocity[i] = pmove->movevars->maxvelocity;
		}
		else if (pmove->velocity[i] < -pmove->movevars->maxvelocity)
		{
			pmove->Con_DPrintf ("PM  Got a velocity too low on %i\n", i);
			pmove->velocity[i] = -pmove->movevars->maxvelocity;
		}
	}
}

/*
==================
PM_ClipVelocity

Slide off of the impacting object
returns the blocked flags:
0x01 == floor
0x02 == step / wall
==================
*/
int PM_ClipVelocity( Vector in, Vector normal, Vector &out, float overbounce )
{
	float backoff;
	float angle;
	
	angle = normal[ 2 ];

	int blocked = 0x00; // Assume unblocked.
	if( angle > 0 ) // If the plane that is blocking us has a positive z component, then assume it's a floor.
		blocked |= 0x01;
	if( !angle ) // If the plane has no Z, it is vertical (wall/step)
		blocked |= 0x02;
	
	// Determine how far along plane to slide based on incoming direction.
	// Scale by overbounce factor.
	backoff = DotProduct( in, normal ) * overbounce;
	out = in - normal * backoff;

	// iterate once to make sure we aren't still moving through the plane
	float adjust = DotProduct( out, normal );
	if( adjust < 0.0f )
	{
		// min this against a small number (but no further from zero than -DIST_EPSILON) to account for crossing a plane with a near-parallel normal
		adjust = min( adjust, -DIST_EPSILON );
		out -= normal * adjust;
	}
	
	// Return blocking flags.
	return blocked;
}

void PM_AddCorrectGravity( void )
{
	if ( pmove->waterjumptime )
		return;

	float ent_gravity;

	if (pmove->gravity)
		ent_gravity = pmove->gravity;
	else
		ent_gravity = 1.0;

	// Add gravity so they'll be in the correct position during movement
	// yes, this 0.5 looks wrong, but it's not.  
	pmove->velocity[2] -= (ent_gravity * pmove->movevars->gravity * 0.5 * pmove->frametime );
	pmove->velocity[2] += pmove->basevelocity[2] * pmove->frametime;
	pmove->basevelocity[2] = 0;

	PM_CheckVelocity();
}


void PM_FixupGravityVelocity( void )
{
	if ( pmove->waterjumptime )
		return;

	float ent_gravity;

	if (pmove->gravity)
		ent_gravity = pmove->gravity;
	else
		ent_gravity = 1.0;

	// Get the correct velocity for the end of the dt 
  	pmove->velocity[2] -= (ent_gravity * pmove->movevars->gravity * pmove->frametime * 0.5 );

	PM_CheckVelocity();
}

/*
============
PM_FlyMove

The basic solid body movement clip that slides along multiple planes
============
*/
int PM_FlyMove( void )
{
	int		numbumps;
	Vector		dir;
	float		d;
	int			numplanes;
	Vector		planes[MAX_CLIP_PLANES];
	Vector		primal_velocity, original_velocity;
	Vector      new_velocity = g_vecZero;
	int			i, j;
	pmtrace_t	trace;
	Vector		end;
	float		time_left, allFraction;
	int			blocked;
		
	numbumps  = 4;           // Bump up to four times
	
	blocked   = 0;           // Assume not blocked
	numplanes = 0;           //  and not sliding along any planes
	original_velocity = primal_velocity = pmove->velocity;  // Store original velocity
	
	allFraction = 0;
	time_left = pmove->frametime;   // Total time for this movement operation.

	for( int bumpcount = 0; bumpcount < numbumps; bumpcount++ )
	{
		if( pmove->velocity.Length() == 0.0f )
			break;

		// Assume we can move all the way from the current origin to the
		// end point.
		VectorMA( pmove->origin, time_left, pmove->velocity, end );

		// See if we can make it from origin to end point.
		trace = pmove->PM_PlayerTrace (pmove->origin, end, PM_NORMAL, -1 );

		allFraction += trace.fraction;

		// If we started in a solid object, or we were in solid space
		//  the whole way, zero out our velocity and return that we
		//  are blocked by floor and wall.
		if( trace.allsolid )
		{	
			// entity is trapped in another solid
			pmove->velocity = g_vecZero;
			pmove->flags |= FL_STUCKED;
			return 4;
		}

		// If we moved some portion of the total distance, then
		//  copy the end position into the pmove->origin and 
		//  zero the plane counter.
		if( trace.fraction > 0 )
		{
			// actually covered some distance
			pmove->origin = trace.endpos;
			original_velocity = pmove->velocity;
			numplanes = 0;
		}

		// If we covered the entire distance, we are done
		//  and can return.
		if( trace.fraction == 1.0f )
			 break; // moved the entire distance

		//if (!trace.ent)
		//	Sys_Error ("PM_PlayerTrace: !trace.ent");

		// Save entity that blocked us (since fraction was < 1.0)
		//  for contact
		// Add it if it's not already in the list!!!
		PM_AddToTouched( trace, pmove->velocity );

		// If the plane we hit has a high z component in the normal, then
		//  it's probably a floor
		if( trace.plane.normal[2] > 0.7f )
		{
			blocked |= 1;		// floor
		}
		// If the plane has a zero z component in the normal, then it's a 
		//  step or wall
		if( !trace.plane.normal.z )
		{
			blocked |= 2; // step / wall
			//Con_DPrintf("Blocked by %i\n", trace.ent);
		}

		// Reduce amount of pmove->frametime left by total time left * fraction
		//  that we covered.
		time_left -= time_left * trace.fraction;
		
		// Did we run out of planes to clip against?
		if( numplanes >= MAX_CLIP_PLANES )
		{	
			// this shouldn't really happen
			// Stop our movement if so.
			pmove->velocity = g_vecZero;
//			pmove->Con_Printf( "Too many planes 4\n" );
			break;
		}

		// Set up next clipping plane
		planes[numplanes] = trace.plane.normal;
		numplanes++;
//

// modify original_velocity so it parallels all of the clip planes
//
		// reflect player velocity
		// Only give this a try for first impact plane because you can get yourself stuck in an acute corner by jumping in place
		// and pressing forward and nobody was really using this bounce/reflection feature anyway...
		if( numplanes == 1 && pmove->movetype == MOVETYPE_WALK && pmove->onground == -1 )
		{
			for( i = 0; i < numplanes; i++ )
			{
				if ( planes[i][2] > 0.7  )
				{// floor or slope
					PM_ClipVelocity( original_velocity, planes[i], new_velocity, 1 );
					original_velocity = new_velocity;
				}
				else															
					PM_ClipVelocity( original_velocity, planes[i], new_velocity, 1.0 + pmove->movevars->bounce * (1-pmove->friction) );
			}

			pmove->velocity = original_velocity = new_velocity;
		}
		else
		{
			for( i = 0; i < numplanes; i++ )
			{
				PM_ClipVelocity( original_velocity, planes[i], pmove->velocity, 1 );
				for( j = 0; j < numplanes; j++ )
				{
					if( j != i )
					{
						// Are we now moving against this plane?
						if( DotProduct( pmove->velocity, planes[j] ) < 0 )
							break;	// not ok
					}
				}

				if( j == numplanes )  // Didn't have to clip, so we're ok
					break;
			}
			
			// Did we go all the way through plane set
			if( i != numplanes )
			{	
				// go along this plane
				// pmove->velocity is set in clipping call, no need to set again.
				;  
			}
			else
			{	// go along the crease
				if( numplanes != 2 )
				{
					//Con_Printf ("clip velocity, numplanes == %i\n",numplanes);
					pmove->velocity = g_vecZero;
					//Con_DPrintf("Trapped 4\n");

					break;
				}
				dir = CrossProduct (planes[0], planes[1]);
				dir.Normalize();
				d = DotProduct (dir, pmove->velocity);
				pmove->velocity = dir * d;
			}

			// if original velocity is against the original velocity, stop dead
			// to avoid tiny occilations in sloping corners
			if( DotProduct( pmove->velocity, primal_velocity ) <= 0.0f )
			{
				//Con_DPrintf("Back\n");
				pmove->velocity = g_vecZero;
				break;
			}
		}
	}

	if( allFraction == 0.0f )
	{
		pmove->velocity = g_vecZero;
//		pmove->Con_Printf( "Don't stick\n" );
	}

	return blocked;
}

/*
==============
PM_Accelerate
==============
*/
void PM_Accelerate (Vector wishdir, float wishspeed, float accel)
{
	// Dead player's don't accelerate
	if (pmove->dead)
		return;

	// If waterjumping, don't accelerate
	if (pmove->waterjumptime)
		return;

	// See if we are changing direction a bit
	float currentspeed = DotProduct (pmove->velocity, wishdir);

	// Reduce wishspeed by the amount of veer.
	float addspeed = wishspeed - currentspeed;

	// If not going to add any speed, done.
	if (addspeed <= 0)
		return;

	// Determine amount of accleration.
	float accelspeed = accel * pmove->frametime * wishspeed * pmove->friction;
	
	// Cap at addspeed
	if (accelspeed > addspeed)
		accelspeed = addspeed;
	
	// Adjust velocity.
	pmove->velocity += accelspeed * wishdir;
}

/*
=====================
PM_WalkMove

Only used by players.  Moves along the ground when player is a MOVETYPE_WALK.
======================
*/
void PM_WalkMove( void )
{
	int			clip;
	int			oldonground;

	Vector		wishvel;
	float		fmove, smove;
	Vector		wishdir;
	float		wishspeed;

	Vector dest, start;
	Vector original, originalvel;
	Vector down, downvel;
	float downdist, updist;
	Vector upOrigin;

	pmtrace_t trace;

// DiffusionSprint by Ku2zoff
	bool bIsSprint;
	const float iSprintFactor = 1.5f;
	if ( (pmove->cmd.buttons & IN_RUN) && (pmove->cmd.buttons & IN_FORWARD) && !(pmove->flags & FL_DUCKING) )
	{
		pmove->oldbuttons |= IN_RUN;
		bIsSprint = true;
	}
	else
	{
		pmove->oldbuttons &= ~IN_RUN;
		bIsSprint = false;
	} 
//DiffusionSprintEND
	
	// Copy movement amounts
	fmove = pmove->cmd.forwardmove;
	smove = pmove->cmd.sidemove;
	
	// Zero out z components of movement vectors
	pmove->forward[2] = 0;
	pmove->right[2]   = 0;
	
	pmove->forward = pmove->forward.Normalize();  // Normalize remainder of vectors.
	pmove->right = pmove->right.Normalize();    // 

	// Determine x and y parts of velocity
	if( bIsSprint && (!(pmove->flags & FL_DUCKING)) )
		wishvel = pmove->forward * (fmove * iSprintFactor) + pmove->right * (smove * iSprintFactor * 0.9f);
	else
		wishvel = pmove->forward * fmove + pmove->right * smove;
	
	wishvel[2] = 0;             // Zero out z part of velocity

	wishdir = wishvel;		// determine maginitude of speed of move
	wishspeed = wishdir.Length();
	wishdir = wishdir.Normalize();

	// Clamp to server defined max speed
	if( !bIsSprint )
	{
		if( wishspeed > pmove->maxspeed / iSprintFactor )
		{
			wishvel *= ((pmove->maxspeed / iSprintFactor) / wishspeed);
			wishspeed = pmove->maxspeed / iSprintFactor;
		}
	}
	else
	{
		if( wishspeed > pmove->maxspeed )
		{
			wishvel *= (pmove->maxspeed / wishspeed);
			wishspeed = pmove->maxspeed;
		}
	}

	// Set pmove velocity
	pmove->velocity[2] = 0;
	PM_Accelerate (wishdir, wishspeed, pmove->movevars->accelerate);
	pmove->velocity[2] = 0;

	// Add in any base velocity to the current velocity.
	pmove->velocity += pmove->basevelocity;

	// If we are not moving, do nothing
	//if (!pmove->velocity[0] && !pmove->velocity[1] && !pmove->velocity[2])
	//	return;

	oldonground = pmove->onground;

	// first try just moving to the destination	
	dest[0] = pmove->origin[0] + pmove->velocity[0] * pmove->frametime;
	dest[1] = pmove->origin[1] + pmove->velocity[1] * pmove->frametime;	
	dest[2] = pmove->origin[2];

	// first try moving directly to the next spot
	start = dest;
	trace = pmove->PM_PlayerTrace (pmove->origin, dest, PM_NORMAL, -1 );
	// If we made it all the way, then copy trace end
	//  as new player position.
	if( trace.fraction == 1.0f )
	{
		pmove->origin = trace.endpos;
		PM_StayOnGround();
		return;
	}

	// Don't walk up stairs if not on ground.
	if( oldonground == -1 && (PM_GetWaterLevel() == 0 || pmove->watertype == CONTENT_FOG) )
		return;

	if (pmove->waterjumptime)         // If we are jumping out of water, don't do anything more.
		return;

	// Try sliding forward both on ground and up 16 pixels
	//  take the move that goes farthest
	original = pmove->origin;       // Save out original pos &
	originalvel = pmove->velocity;  //  velocity.

	// Slide move
	clip = PM_FlyMove ();

	// Copy the results out
	down = pmove->origin;
	downvel = pmove->velocity;

	// Reset original values.
	pmove->origin = original;
	pmove->velocity = originalvel;

	// Start out up one stair height
	dest = pmove->origin;
	if( pmove->effects & EF_UPSIDEDOWN )
		dest.z -= pmove->movevars->stepsize;
	else
		dest.z += pmove->movevars->stepsize;
	
	trace = pmove->PM_PlayerTrace (pmove->origin, dest, PM_NORMAL, -1 );
	// If we started okay and made it part of the way at least,
	//  copy the results to the movement start position and then
	//  run another move try.
	if (!trace.startsolid && !trace.allsolid)
		pmove->origin = trace.endpos;

// slide move the rest of the way.
	clip = PM_FlyMove ();

// Now try going back down from the end point
//  press down the stepheight
	dest = pmove->origin;
	if( pmove->effects & EF_UPSIDEDOWN )
		dest.z += pmove->movevars->stepsize;
	else
		dest.z -= pmove->movevars->stepsize;
	
	trace = pmove->PM_PlayerTrace (pmove->origin, dest, PM_NORMAL, -1 );

	// If we are not on the ground any more then
	//  use the original movement attempt
	if( pmove->effects & EF_UPSIDEDOWN )
	{
		if( trace.plane.normal[2] > -0.7 )
			goto usedown;
	}
	else
	{
		if( trace.plane.normal[2] < 0.7 )
			goto usedown;
	}

	// If the trace ended up in empty space, copy the end
	//  over to the origin.
	if (!trace.startsolid && !trace.allsolid)
		pmove->origin = trace.endpos;

	// Copy this origin to up.
	upOrigin = pmove->origin;

	// decide which one went farther
	downdist = (down[0] - original[0]) * (down[0] - original[0]) + (down[1] - original[1]) * (down[1] - original[1]);
	updist = (upOrigin[0] - original[0]) * (upOrigin[0] - original[0]) + (upOrigin[1] - original[1]) * (upOrigin[1] - original[1]);

	if( downdist > updist )
	{
usedown:
		pmove->origin = down;
		pmove->velocity = downvel;
	}
	else
	{
		// copy z value from slide move
		pmove->velocity.z = downvel.z;
	}

	PM_StayOnGround();
}

/*
==================
PM_Friction

Handles both ground friction and water friction
==================
*/
void PM_Friction (void)
{
	float	speed, newspeed, control;
	float	friction;
	float	drop;
	Vector newvel;
	
	// If we are in water jump cycle, don't apply friction
	if (pmove->waterjumptime)
		return;
	
	// Calculate speed
	speed = sqrt( DotProduct( pmove->velocity, pmove->velocity ));
	
	// If too slow, return
	if (speed < 0.1f)
		return;

	drop = 0;

// apply ground friction
	if (pmove->onground != -1)  // On an entity that is the ground
	{
		Vector start, stop;
		pmtrace_t trace;

		start[0] = stop[0] = pmove->origin[0] + pmove->velocity[0] / speed * 16;
		start[1] = stop[1] = pmove->origin[1] + pmove->velocity[1] / speed * 16;
		if( pmove->effects & EF_UPSIDEDOWN )
		{
			start[2] = pmove->origin[2] + pmove->player_maxs[pmove->usehull][2];
			stop[2] = start[2] + 34;
		}
		else
		{
			start[2] = pmove->origin[2] + pmove->player_mins[pmove->usehull][2];
			stop[2] = start[2] - 34;
		}

		trace = pmove->PM_PlayerTrace (start, stop, PM_NORMAL, -1 );

		if (trace.fraction == 1.0)
			friction = pmove->movevars->friction*pmove->movevars->edgefriction;
		else
			friction = pmove->movevars->friction;
		
		// Grab friction value.
		//friction = pmove->movevars->friction;      

		friction *= pmove->friction;  // player friction?

		// Bleed off some speed, but if we have less than the bleed
		//  threshhold, bleed the theshold amount.
		control = (speed < pmove->movevars->stopspeed) ?
			pmove->movevars->stopspeed : speed;
		// Add the amount to t'he drop amount.
		drop += control*friction*pmove->frametime;
	}

// apply water friction
//	if (pmove->waterlevel)
//		drop += speed * pmove->movevars->waterfriction * waterlevel * pmove->frametime;

// scale the velocity
	newspeed = speed - drop;
	if (newspeed < 0)
		newspeed = 0;

	// Determine proportion of old speed we are using.
	newspeed /= speed;

	// Adjust velocity according to proportion.
	pmove->velocity *= newspeed;
}

void PM_AirAccelerate (Vector wishdir, float wishspeed, float accel)
{
	float addspeed, accelspeed, currentspeed, wishspd = wishspeed;
		
	if (pmove->dead)
		return;
	if (pmove->waterjumptime)
		return;

	// Cap speed

	if (wishspd > 30)
		wishspd = 30;
	// Determine veer amount
	currentspeed = DotProduct (pmove->velocity, wishdir);
	// See how much to add
	addspeed = wishspd - currentspeed;
	// If not adding any, done.
	if (addspeed <= 0)
		return;
	// Determine acceleration speed after acceleration

	accelspeed = accel * wishspeed * pmove->frametime * pmove->friction;
	// Cap it
	if (accelspeed > addspeed)
		accelspeed = addspeed;
	
	// Adjust pmove vel.
	pmove->velocity += accelspeed * wishdir;
}

/*
===================
PM_WaterMove

===================
*/
void PM_WaterMove (void)
{
	Vector	wishvel;
	float	wishspeed;
	Vector	wishdir;
	Vector	start, dest;
	Vector  temp;
	pmtrace_t	trace;

	float speed, newspeed, addspeed, accelspeed;

//
// user intentions
//
	wishvel = pmove->forward * pmove->cmd.forwardmove + pmove->right * pmove->cmd.sidemove;

	// Sinking after no other movement occurs
	if (!pmove->cmd.forwardmove && !pmove->cmd.sidemove && !pmove->cmd.upmove && pmove->watertype != CONTENT_FLYFIELD)
		wishvel[2] -= 60;		// drift towards bottom
	else  // Go straight up by upmove amount.
		wishvel[2] += pmove->cmd.upmove;

	// Copy it over and determine speed
	wishdir = wishvel;
	wishspeed = wishdir.Length();
	wishdir = wishdir.Normalize();

	// Cap speed.
	if (wishspeed > pmove->maxspeed)
	{
		wishvel *= ( pmove->maxspeed / wishspeed );
		wishspeed = pmove->maxspeed;
	}
	// Slow us down a bit.
	wishspeed *= 0.8;

	pmove->velocity += pmove->basevelocity;

	// water friction
	speed = pmove->velocity.Length();

	if (speed)
	{
		newspeed = speed - pmove->frametime * speed * pmove->movevars->friction * pmove->friction;

		if( newspeed < 0 ) newspeed = 0;
		pmove->velocity *= ( newspeed / speed );
	}
	else
		newspeed = 0;

//
// water acceleration
//
	if ( wishspeed < 0.1f )
		return;

	addspeed = wishspeed - newspeed;
	if (addspeed > 0)
	{

		wishvel = wishvel.Normalize();
		accelspeed = pmove->movevars->accelerate * wishspeed * pmove->frametime * pmove->friction;
		if (accelspeed > addspeed)
			accelspeed = addspeed;

		pmove->velocity += accelspeed * wishvel;
	}

	// Now move
	// assume it is a stair or a slope, so press down from stepheight above
	dest = pmove->origin + pmove->velocity * pmove->frametime;
	start = dest;
	
	start[2] += pmove->movevars->stepsize + 1;
	trace = pmove->PM_PlayerTrace (start, dest, PM_NORMAL, -1 );
	if( !trace.startsolid && !trace.allsolid )	// FIXME: check steep slope?
	{	
		// walked up the step, so just keep result and exit
		pmove->origin = trace.endpos;
		return;
	}
	
	// Try moving straight along out normal path.
	PM_FlyMove ();
}


/*
===================
PM_AirMove

===================
*/
void PM_AirMove (void)
{
	Vector		wishvel;
	float		fmove, smove;
	Vector		wishdir;
	float		wishspeed;

	// Copy movement amounts
	fmove = pmove->cmd.forwardmove;
	smove = pmove->cmd.sidemove;
	
	// Zero out z components of movement vectors
	pmove->forward[2] = 0;
	pmove->right[2]   = 0;

	// Renormalize
	pmove->forward = pmove->forward.Normalize();
	pmove->right = pmove->right.Normalize(); 

	// Determine x and y parts of velocity
	wishvel = pmove->forward * fmove + pmove->right * smove;

	// Zero out z part of velocity
	wishvel[2] = 0;             

	 // Determine maginitude of speed of move
	wishdir = wishvel;		// determine maginitude of speed of move
	wishspeed = wishdir.Length();
	wishdir = wishdir.Normalize();

	// Clamp to server defined max speed
	if (wishspeed > pmove->maxspeed)
	{
		wishvel *= ( pmove->maxspeed / wishspeed );
		wishspeed = pmove->maxspeed;
	}
	
	PM_AirAccelerate (wishdir, wishspeed, pmove->movevars->airaccelerate);

	// Add in any base velocity to the current velocity.
	pmove->velocity += pmove->basevelocity;

	PM_FlyMove ();


}

qboolean PM_InWater( void )
{
	return (PM_GetWaterLevel() > 1 && pmove->watertype != CONTENT_FOG);
}

/*
=============
PM_CheckWater

Sets pmove->waterlevel and pmove->watertype values.
=============
*/
qboolean PM_CheckWater ()
{
	Vector	point;
	int		cont;
	int		truecont;
	float     height;
	float		heightover2;

	// Pick a spot just above the players feet.
	point[0] = pmove->origin[0] + (pmove->player_mins[pmove->usehull][0] + pmove->player_maxs[pmove->usehull][0]) * 0.5;
	point[1] = pmove->origin[1] + (pmove->player_mins[pmove->usehull][1] + pmove->player_maxs[pmove->usehull][1]) * 0.5;
	if( pmove->effects & EF_UPSIDEDOWN )
		point[2] = pmove->origin[2] + pmove->player_maxs[pmove->usehull][2] - 1;
	else
		point[2] = pmove->origin[2] + pmove->player_mins[pmove->usehull][2] + 1;
	
	// Assume that we are not in water at all.
	pmove->waterlevel = 0;
	pmove->watertype = CONTENTS_EMPTY;

	// Grab point contents.
	cont = pmove->PM_PointContents (point, &truecont );
	// Are we under water? (not solid and not empty?)
	if ((cont <= CONTENTS_WATER && cont > CONTENTS_TRANSLUCENT ) || (cont >= CONTENT_FOG && cont <= CONTENT_FLYFIELD))
	{
		// Set water type
		pmove->watertype = cont;

		// We are at least at level one
		pmove->waterlevel = 1;

		height = (pmove->player_mins[pmove->usehull][2] + pmove->player_maxs[pmove->usehull][2]);
		heightover2 = height * 0.5;

		// Now check a point that is at the player hull midpoint.
		point[2] = pmove->origin[2] + heightover2;
		cont = pmove->PM_PointContents (point, NULL );
		// If that point is also under water...
		if ((cont <= CONTENTS_WATER && cont > CONTENTS_TRANSLUCENT ) || (cont >= CONTENT_FOG && cont <= CONTENT_FLYFIELD))
		{
			// Set a higher water level.
			pmove->waterlevel = 2;

			// Now check the eye position.  (view_ofs is relative to the origin)
			point[2] = pmove->origin[2] + pmove->view_ofs[2];

			cont = pmove->PM_PointContents (point, NULL );
			if ((cont <= CONTENTS_WATER && cont > CONTENTS_TRANSLUCENT ) || cont == CONTENT_FOG) // Flyfields never cover the eyes
				pmove->waterlevel = 3;  // In over our eyes
		}

		// Adjust velocity based on water current, if any.
		if ( ( truecont <= CONTENTS_CURRENT_0 ) &&
			 ( truecont >= CONTENTS_CURRENT_DOWN ) )
		{
			// The deeper we are, the stronger the current.
			const Vector current_table[] =
			{
			Vector( 1,  0,  0 ), 
			Vector( 0,  1,  0 ), 
			Vector(-1,  0,  0 ),
			Vector( 0, -1,  0 ), 
			Vector( 0,  0,  1 ), 
			Vector( 0,  0, -1 )
			};

			pmove->basevelocity = pmove->basevelocity + current_table[CONTENTS_CURRENT_0 - truecont] * (pmove->waterlevel * 50.0f);
		}
	}

	return PM_GetWaterLevel() > 1;
}

/*
====================
PM_NoClip

====================
*/

void PM_NoClip()
{
	Vector		wishvel;
	float		fmove, smove;

	// Copy movement amounts
	// diffusion - faster and slower speeds!
	int FasterMultiplier = 10;
	int NormalMultipier = 3;
	// custom for spectator
	if( pmove->iuser1 == OBS_ROAMING )
	{
		FasterMultiplier = 5;
		NormalMultipier = 2;
	}

	if( pmove->cmd.buttons & IN_RUN )
	{
		fmove = pmove->cmd.forwardmove * FasterMultiplier;
		smove = pmove->cmd.sidemove * FasterMultiplier;
	}
	else if( pmove->cmd.buttons & IN_DUCK )
	{
		fmove = pmove->cmd.forwardmove * 0.5;
		smove = pmove->cmd.sidemove * 0.5;
	}
	else
	{
		fmove = pmove->cmd.forwardmove * NormalMultipier;
		smove = pmove->cmd.sidemove * NormalMultipier;
	}

	pmove->forward = pmove->forward.Normalize();
	pmove->right = pmove->right.Normalize();

	// Determine x and y parts of velocity
	wishvel = pmove->forward * fmove + pmove->right * smove;

	wishvel[2] += pmove->cmd.upmove;
	pmove->origin += wishvel * pmove->frametime;

	// Zero out the velocity so that we don't accumulate a huge downward velocity from
	//  gravity, etc.
	pmove->velocity = g_vecZero;

}

/*
=============
PM_CategorizePosition
=============
*/
void PM_CategorizePosition (void)
{
	Vector point;
	pmtrace_t trace;

	// if the player hull point one unit down is solid, the player is on ground
	// see if standing on something solid	

	// Doing this before we move may introduce a potential latency in water detection, but
	// doing it after can get us stuck on the bottom in water if the amount we move up
	// is less than the 1 pixel 'threshold' we're about to snap to.	Also, we'll call
	// this several times per frame, so we really need to avoid sticking to the bottom of
	// water on each call, and the converse case will correct itself if called twice.
	PM_CheckWater();

	point[0] = pmove->origin[0];
	point[1] = pmove->origin[1];

	if( pmove->movetype == MOVETYPE_NOCLIP || pmove->spectator )
		point[2] = pmove->origin[2]; // diffusion - no glueing with ground when noclipping or spectating
	else
	{
		if( pmove->effects & EF_UPSIDEDOWN )
			point[2] = pmove->origin[2] + 2;
		else
			point[2] = pmove->origin[2] - 2;
	}

	if (pmove->velocity[2] > 180 && !(pmove->effects & EF_UPSIDEDOWN))   // Shooting up really fast.  Definitely not on ground.
		pmove->onground = -1;
	else if( pmove->velocity[2] < -180 && (pmove->effects & EF_UPSIDEDOWN) )   // Shooting up really fast.  Definitely not on ground.
		pmove->onground = -1;
	else
	{
		// Try and move down.
		trace = pmove->PM_PlayerTrace (pmove->origin, point, PM_NORMAL, -1 );
		// If we hit a steep plane, we are not on ground
		if ( trace.plane.normal[2] < 0.7 && !(pmove->effects & EF_UPSIDEDOWN) )
			pmove->onground = -1;	// too steep
		else if( trace.plane.normal[2] > -0.7 && (pmove->effects & EF_UPSIDEDOWN) )
			pmove->onground = -1;	// too steep
		else
			pmove->onground = trace.ent;  // Otherwise, point to index of ent under us.

		// If we are on something...
		if (pmove->onground != -1)
		{
			// Then we are not in water jump sequence
			pmove->waterjumptime = 0;
			// If we could make the move, drop us down that 1 pixel
			if( PM_GetWaterLevel() < 2 && !trace.startsolid && !trace.allsolid )
				pmove->origin = trace.endpos;
		}

		// Standing on an entity other than the world
		if ( trace.ent > 0)   // So signal that we are touching something.
			PM_AddToTouched( trace, pmove->velocity);
	}
}

/*
=================
PM_GetRandomStuckOffsets

When a player is stuck, it's costly to try and unstick them
Grab a test offset for the player based on a passed in index
=================
*/
int PM_GetRandomStuckOffsets( int nIndex, int server, Vector &offset )
{
	// last time we did a full
	int idx = rgStuckLast[nIndex][server]++;
	offset = rgv3tStuckTable[idx % 54];

	return (idx % 54);
}

void PM_ResetStuckOffsets( int nIndex, int server )
{
	rgStuckLast[nIndex][server] = 0;
}

/*
=================
NudgePosition

If pmove->origin is in a solid position,
try nudging slightly on all axis to
allow for the cut precision of the net coordinates
=================
*/
int PM_CheckStuck( void )
{
	pmtrace_t traceresult;

	// If position is okay, exit
	int hitent = pmove->PM_TestPlayerPosition( pmove->origin, &traceresult );
	
	if( hitent == -1 )
	{
		PM_ResetStuckOffsets( pmove->player_index, pmove->server );
		return 0;
	}

	Vector base = pmove->origin;
	Vector offset, test;

	// Deal with precision error in network or stuck with physics body
	if( !pmove->server || pmove->physents[hitent].solid == SOLID_CUSTOM )
	{
		// world, BSP model or custom convex hull
		if(( hitent == 0 ) || pmove->physents[hitent].model || pmove->physents[hitent].solid == SOLID_CUSTOM )
		{
			int nReps = 0;
			PM_ResetStuckOffsets( pmove->player_index, pmove->server );

			do 
			{
				PM_GetRandomStuckOffsets( pmove->player_index, pmove->server, offset );
				test = base + offset;

				if( pmove->PM_TestPlayerPosition( test, &traceresult ) == -1 )
				{
					PM_ResetStuckOffsets( pmove->player_index, pmove->server );
//					pmove->Con_Printf( "Unstick by %i\n", i );
					pmove->origin = test;

					return 0;
				}
			} while( ++nReps < 54 );
		}
	}

	// only an issue on the client.
	int idx = (pmove->server) ? 0 : 1;
	float fTime = pmove->Sys_FloatTime();

	// too soon?
	if( rgStuckCheckTime[pmove->player_index][idx] >= ( fTime - PM_CHECKSTUCK_MINTIME ))
	{
		// can't move we're stuck!
		pmove->flags |= FL_STUCKED;
		return 1;
	}

	rgStuckCheckTime[pmove->player_index][idx] = fTime;
	pmove->PM_StuckTouch( hitent, &traceresult );

	PM_GetRandomStuckOffsets( pmove->player_index, pmove->server, offset );
	test = base + offset;

	if(( hitent = pmove->PM_TestPlayerPosition( test, NULL )) == -1 )
	{
		PM_ResetStuckOffsets( pmove->player_index, pmove->server );
		pmove->origin = test;

		return 0;
	}

	// If player is flailing while stuck in another player ( should never happen ), then see
	// if we can't "unstick" them forceably.
	if( pmove->cmd.buttons & ( IN_JUMP|IN_DUCK|IN_ATTACK ) && pmove->physents[hitent].player )
	{
		for( float z = 0; z <= (4 * pmove->movevars->stepsize); z += pmove->movevars->stepsize )
		{
			for( float x = -8.0f; x <= 8.0f; x += 8.0f )
			{
				for( float y = -8.0f; y <= 8.0f; y += 8.0f )
				{
					test = base;
					test.x += x;
					test.y += y;
					test.z += z;

					if( pmove->PM_TestPlayerPosition( test, NULL ) == -1 )
					{
						pmove->origin = test;
						return 0;
					}
				}
			}
		}
	}

	// can't move we're stuck!
	pmove->flags |= FL_STUCKED;

	return 1;
}

/*
===============
PM_SpectatorMove
===============
*/
void PM_SpectatorMove (void)
{
	// this routine keeps track of the spectators psoition
	// there a two different main move types : track player or moce freely (OBS_ROAMING)
	// doesn't need excate track position, only to generate PVS, so just copy
	// targets position and real view position is calculated on client (saves server CPU)
	
	if ( pmove->iuser1 == OBS_ROAMING)
	{
		// diffusion - use this.
		PM_NoClip();
	}
	else
	{
		// all other modes just track some kind of target, so spectator PVS = target PVS

		int target;

		// no valid target ?
		if ( pmove->iuser2 <= 0)
			return;

		// Find the client this player's targeting
		for (target = 0; target < pmove->numphysent; target++)
		{
			if ( pmove->physents[target].info == pmove->iuser2 )
				break;
		}

		if (target == pmove->numphysent)
			return;

		// use targets position as own origin for PVS
		pmove->angles = pmove->physents[target].angles;
		pmove->origin = pmove->physents[target].origin;

		// no velocity
		pmove->velocity = g_vecZero;
	}
}

/*
==================
PM_SplineFraction

Use for ease-in, ease-out style interpolation (accel/decel)
Used by ducking code.
==================
*/
float PM_SplineFraction( float value, float scale )
{
	float valueSquared;

	value = scale * value;
	valueSquared = value * value;

	// Nice little ease-in, ease-out spline-like curve
	return 3 * valueSquared - 2 * valueSquared * value;
}

void PM_FixPlayerCrouchStuck( int direction )
{
	if( pmove->PM_TestPlayerPosition ( pmove->origin, NULL ) == -1 )
		return;
	
	Vector test = pmove->origin;
	
	for( int i = 0; i < 36; i++ )
	{
		pmove->origin.z += direction;

		if( pmove->PM_TestPlayerPosition ( pmove->origin, NULL ) == -1 )
			return;
	}

	pmove->origin = test; // Failed
}

void PM_UnDuck( void )
{
	pmtrace_t trace;
	Vector newOrigin;
	int VecView = VIEW_HEIGHT;
	if( pmove->effects & EF_UPSIDEDOWN )
		VecView = -VIEW_HEIGHT;

	newOrigin = pmove->origin;

	if ( pmove->onground != -1 && pmove->flags & FL_DUCKING && pmove->bInDuck == false)
	{
		if( pmove->effects & EF_UPSIDEDOWN )
			newOrigin -= ( pmove->player_mins[1] - pmove->player_mins[0] );
		else
			newOrigin += (pmove->player_mins[1] - pmove->player_mins[0]);
	}
	
	trace = pmove->PM_PlayerTrace( newOrigin, newOrigin, PM_NORMAL, -1 );

	if ( !trace.startsolid )
	{
		pmove->usehull = 0;

		// Oh, no, changing hulls stuck us into something, try unsticking downward first.
		trace = pmove->PM_PlayerTrace( newOrigin, newOrigin, PM_NORMAL, -1  );
		if ( trace.startsolid )
		{
			// See if we are stuck?  If so, stay ducked with the duck hull until we have a clear spot
			//Con_Printf( "unstick got stuck\n" );
			pmove->usehull = 1;
			return;
		}

		pmove->flags &= ~FL_DUCKING;
		pmove->bInDuck  = false;
		pmove->view_ofs[2] = VecView;
		pmove->flDuckTime = 0;
		
		pmove->origin = newOrigin;

		// Recategorize position since ducking can change origin
		PM_CategorizePosition();
	}
}

void PM_Duck( void )
{
	float time;
	float duckFraction;
	int VecDuckView = DUCK_VIEW;
	int VecView = VIEW_HEIGHT;
	if( pmove->effects & EF_UPSIDEDOWN )
	{
		VecDuckView = -DUCK_VIEW;
		VecView = -VIEW_HEIGHT;
	}

	int buttonsChanged	= ( pmove->oldbuttons ^ pmove->cmd.buttons );	// These buttons have changed this frame
	int nButtonPressed	=  buttonsChanged & pmove->cmd.buttons;		// The changed ones still down are "pressed"

	if ( pmove->cmd.buttons & IN_DUCK )
	{
		pmove->oldbuttons |= IN_DUCK;
	}
	else
	{
		pmove->oldbuttons &= ~IN_DUCK;
	}

	// Prevent ducking if the iuser3 variable is set
	if ( pmove->iuser3 || pmove->dead )
	{
		// Try to unduck
		if ( pmove->flags & FL_DUCKING )
			PM_UnDuck();

		return;
	}

	if ( pmove->flags & FL_DUCKING )
	{
		pmove->cmd.forwardmove *= 0.333;
		pmove->cmd.sidemove    *= 0.333;
		pmove->cmd.upmove      *= 0.333;
	}

	if ( ( pmove->cmd.buttons & IN_DUCK ) || ( pmove->bInDuck ) || ( pmove->flags & FL_DUCKING ) )
	{
		if ( pmove->cmd.buttons & IN_DUCK )
		{
			if ( (nButtonPressed & IN_DUCK ) && !( pmove->flags & FL_DUCKING ) )
			{
				// Use 1 second so super long jump will work
				pmove->flDuckTime = 1000;
				pmove->bInDuck    = true;
			}

			time = max( 0.0, ( 1.0 - (float)pmove->flDuckTime / 1000.0 ) );
			
			if ( pmove->bInDuck )
			{
#if 0
				pmove->usehull = 1;
				pmove->view_ofs[2] = DUCK_VIEW;
				pmove->flags |= FL_DUCKING;
#endif
				// Finish ducking immediately if duck time is over or not on ground
				if ( ( (float)pmove->flDuckTime / 1000.0 <= ( 1.0 - TIME_TO_DUCK ) ) ||
					 ( pmove->onground == -1 ) )
				{
					pmove->usehull = 1;
					pmove->view_ofs[2] = VecDuckView;
					pmove->flags |= FL_DUCKING;
					pmove->bInDuck = false;

					// HACKHACK - Fudge for collision bug - no time to fix this properly
					if ( pmove->onground != -1 )
					{
						if( pmove->effects & EF_UPSIDEDOWN )
							pmove->origin += ( pmove->player_mins[1] - pmove->player_mins[0] );
						else
							pmove->origin -= ( pmove->player_mins[1] - pmove->player_mins[0]);

						// See if we are stuck?
						PM_FixPlayerCrouchStuck( (pmove->effects & EF_UPSIDEDOWN) ? STUCK_MOVEDOWN : STUCK_MOVEUP );

						// Recategorize position since ducking can change origin
						PM_CategorizePosition();
					}
				}
				else
				{
					float fMore = (DUCK_HULL_MIN - HULL_MIN);
					if( pmove->effects & EF_UPSIDEDOWN )
						fMore = (DUCK_HULL_MAX - HULL_MAX);

					// Calc parametric time
					duckFraction = PM_SplineFraction( time, (1.0/TIME_TO_DUCK) );
					pmove->view_ofs[2] = ((VecDuckView - fMore ) * duckFraction) + (VecView * (1-duckFraction));
				}
			}
		}
		else
		{
			// Try to unduck
			PM_UnDuck();
		}
	}
}

void PM_LadderMove( physent_t *pLadder )
{
	Vector	ladderCenter;
	trace_t	trace;
	qboolean	onFloor;
	Vector	floor;
	Vector	modelmins, modelmaxs;
	pmtrace_t	*pmtr;

	if( pmove->movetype == MOVETYPE_NOCLIP )
		return;

	pmove->PM_GetModelBounds( pLadder->model, modelmins, modelmaxs );
	ladderCenter = pLadder->origin + ( modelmins + modelmaxs ) * 0.5f;

	pmove->movetype = MOVETYPE_FLY;

	// On ladder, convert movement to be relative to the ladder
	floor = pmove->origin;
	floor.z += pmove->player_mins[pmove->usehull][2] - 1;

	// g-cont. check bmodels ground too
	pmtr = pmove->PM_TraceLine( floor, floor, PM_STUDIO_IGNORE, 2, -1 );

	if( /*pmove->PM_PointContents( floor, NULL ) == CONTENTS_SOLID || */ pmtr->ent != -1 )
		onFloor = true;
	else onFloor = false;

	pmove->gravity = 0;
	pLadder->solid = SOLID_BSP;	// HACKHACK: to allow rotating on ladder model
	pmove->PM_TraceModel( pLadder, pmove->origin, ladderCenter, &trace );
	pLadder->solid = SOLID_NOT;

	if( trace.fraction != 1.0 )
	{
		float forward = 0, right = 0;
		Vector vpn, v_right;

		AngleVectors( pmove->angles, vpn, v_right, NULL );
		if ( pmove->cmd.buttons & IN_BACK )
			forward -= MAX_CLIMB_SPEED;
		if ( pmove->cmd.buttons & IN_FORWARD )
			forward += MAX_CLIMB_SPEED;
		if ( pmove->cmd.buttons & IN_MOVELEFT )
			right -= MAX_CLIMB_SPEED;
		if ( pmove->cmd.buttons & IN_MOVERIGHT )
			right += MAX_CLIMB_SPEED;

		if ( pmove->cmd.buttons & IN_JUMP )
		{
			pmove->movetype = MOVETYPE_WALK;
			pmove->velocity = trace.plane.normal * 270;
		}
		else
		{
			if ( forward != 0 || right != 0 )
			{
				Vector velocity, cross, lateral, tmp;
				float normal;

				//ALERT(at_console, "pev %.2f %.2f %.2f - ",
				//	pev->velocity.x, pev->velocity.y, pev->velocity.z);
				// Calculate player's intended velocity
				//Vector velocity = (forward * gpGlobals->v_forward) + (right * gpGlobals->v_right);
				velocity = vpn * forward;
				velocity += v_right * right;

				
				// Perpendicular in the ladder plane
				Vector perp = CrossProduct( Vector(0,0,1), trace.plane.normal );
				perp = perp.Normalize();

				// decompose velocity into ladder plane
				normal = DotProduct( velocity, trace.plane.normal );
				// This is the velocity into the face of the ladder
				cross = trace.plane.normal * normal;


				// This is the player's additional velocity
				lateral = velocity - cross;

				// This turns the velocity into the face of the ladder into velocity that
				// is roughly vertically perpendicular to the face of the ladder.
				// NOTE: It IS possible to face up and move down or face down and move up
				// because the velocity is a sum of the directional velocity and the converted
				// velocity through the face of the ladder -- by design.
				tmp = CrossProduct( trace.plane.normal, perp );
				if( pmove->effects & EF_UPSIDEDOWN )
					pmove->velocity = lateral - tmp * -normal;
				else
					pmove->velocity = lateral + tmp * -normal;

				if( onFloor && normal > 0 )	// On ground moving away from the ladder
				{
					pmove->velocity += trace.plane.normal * MAX_CLIMB_SPEED;
				}
				//pev->velocity = lateral - (CrossProduct( trace.vecPlaneNormal, perp ) * normal);

				
			}
			else
				pmove->velocity = g_vecZero;
		}
	}

	// diffusion - climb speed fix (thanks to SNMetamorph for the correct writing)
	float climbVel = pmove->velocity.Length();
	const float ClimbDuckSpeed = MAX_CLIMB_SPEED * 0.333f;
	if (pmove->flags & FL_DUCKING)
	{
		if( climbVel > ClimbDuckSpeed )
			pmove->velocity = pmove->velocity.Normalize() * ClimbDuckSpeed;
	}
	else
	{
		if( climbVel > MAX_CLIMB_SPEED )
			pmove->velocity = pmove->velocity.Normalize() * MAX_CLIMB_SPEED;
	}
}

physent_t *PM_Ladder( void )
{
	physent_t	*pe;
	Vector	offset, test;

	for( int i = 0; i < pmove->nummoveent; i++ )
	{
		pe = &pmove->moveents[i];
		
		if( pe->model && (modtype_t)pmove->PM_GetModelType( pe->model ) == mod_brush && pe->skin == CONTENTS_LADDER )
		{
			hull_t *hull = (hull_t *)pmove->PM_HullForBsp( pe, offset );
			int num = hull->firstclipnode;

			// Offset the test point appropriately for this hull.
			test = pmove->origin - offset;

			// support for rotational triggers
			if(( pe->model->flags & 2 ) && pe->angles != g_vecZero )
			{
				// g-cont. can't access to CBase->EntityToWorldTransform() :'-(
				// so we build matrix from scratch
				matrix4x4	entityToWorld( offset, pe->angles );
				test = entityToWorld.VectorITransform( pmove->origin );
			}

			// Test the player's hull for intersection with this model
			if( pmove->PM_HullPointContents( hull, num, test ) == CONTENTS_EMPTY )
				continue;
			
			return pe;
		}
	}

	return NULL;
}

void PM_WaterJump (void)
{
	if( pmove->waterjumptime > 10000 )
		pmove->waterjumptime = 10000;

	if ( !pmove->waterjumptime )
		return;

	pmove->waterjumptime -= pmove->cmd.msec;
	if ( pmove->waterjumptime < 0 || !PM_GetWaterLevel() )
	{
		pmove->waterjumptime = 0;
		pmove->flags &= ~FL_WATERJUMP;
	}

	pmove->velocity[0] = pmove->movedir[0];
	pmove->velocity[1] = pmove->movedir[1];
}

/*
============
PM_AddGravity

============
*/
void PM_AddGravity( void )
{
	float ent_gravity;

	if (pmove->gravity)
		ent_gravity = pmove->gravity;
	else
		ent_gravity = 1.0;

	// Add gravity incorrectly
	pmove->velocity[2] -= (ent_gravity * pmove->movevars->gravity * pmove->frametime );
	pmove->velocity[2] += pmove->basevelocity[2] * pmove->frametime;
	pmove->basevelocity[2] = 0;
	PM_CheckVelocity();
}
/*
============
PM_PushEntity

Does not change the entities velocity at all
============
*/
pmtrace_t PM_PushEntity( const Vector &push )
{
	Vector end = pmove->origin + push;
	pmtrace_t trace = pmove->PM_PlayerTrace( pmove->origin, end, PM_NORMAL, -1 );
	
	pmove->origin = trace.endpos;

	// So we can run impact function afterwards.
	if( trace.fraction < 1.0 && !trace.allsolid )
		PM_AddToTouched( trace, pmove->velocity );

	return trace;
}	

/*
============
PM_Physics_Toss()

Dead player flying through air., e.g.
============
*/
void PM_Physics_Toss( void )
{
	pmtrace_t trace;
	Vector	move;
	float	backoff;

	PM_CheckWater();

	if (pmove->velocity[2] > 0)
		pmove->onground = -1;

	// If on ground and not moving, return.
	if ( pmove->onground != -1 )
	{
		if(( pmove->basevelocity == g_vecZero) && ( pmove->velocity == g_vecZero ))
			return;
	}

	PM_CheckVelocity ();

// add gravity
	if ( pmove->movetype != MOVETYPE_FLY &&
		 pmove->movetype != MOVETYPE_BOUNCEMISSILE &&
		 pmove->movetype != MOVETYPE_FLYMISSILE )
		PM_AddGravity ();

// move origin
	// Base velocity is not properly accounted for since this entity will move again after the bounce without
	// taking it into account
	pmove->velocity += pmove->basevelocity;
	
	PM_CheckVelocity();

	move = pmove->velocity * pmove->frametime;
	pmove->velocity -= pmove->basevelocity;

	trace = PM_PushEntity (move);	// Should this clear basevelocity

	PM_CheckVelocity();

	if (trace.allsolid)
	{	
		// entity is trapped in another solid
		pmove->onground = trace.ent;
		pmove->velocity = g_vecZero;
		return;
	}
	
	if (trace.fraction == 1)
	{
		PM_CheckWater();
		return;
	}


	if (pmove->movetype == MOVETYPE_BOUNCE)
		backoff = 2.0 - pmove->friction;
	else if (pmove->movetype == MOVETYPE_BOUNCEMISSILE)
		backoff = 2.0;
	else
		backoff = 1;

	PM_ClipVelocity (pmove->velocity, trace.plane.normal, pmove->velocity, backoff);

	// stop if on ground
	if (trace.plane.normal[2] > 0.7)
	{		
		float vel;
		Vector base;

		base = g_vecZero;

		if( pmove->velocity[2] < pmove->movevars->gravity * pmove->frametime )
		{
			// we're rolling on the ground, add static friction.
			pmove->onground = trace.ent;
			pmove->velocity[2] = 0;
		}

		vel = DotProduct( pmove->velocity, pmove->velocity );

		// Con_DPrintf("%f %f: %.0f %.0f %.0f\n", vel, trace.fraction, ent->velocity[0], ent->velocity[1], ent->velocity[2] );

		if (vel < (30 * 30) || (pmove->movetype != MOVETYPE_BOUNCE && pmove->movetype != MOVETYPE_BOUNCEMISSILE))
		{
			pmove->onground = trace.ent;
			pmove->velocity = g_vecZero;
		}
		else
		{
			move = pmove->velocity * (( 1.0f - trace.fraction ) * pmove->frametime * 0.9f );
			trace = PM_PushEntity (move);
		}

		pmove->velocity -= base;
	}
	
// check for in water
	PM_CheckWater();
}

// Only allow bunny jumping up to 1.7x server / player maxspeed setting
#define BUNNYJUMP_MAX_SPEED_FACTOR 1.7f

//-----------------------------------------------------------------------------
// Purpose: Corrects bunny jumping ( where player initiates a bunny jump before other
//  movement logic runs, thus making onground == -1 thus making PM_Friction get skipped and
//  running PM_AirMove, which doesn't crop velocity to maxspeed like the ground / other
//  movement logic does.
//-----------------------------------------------------------------------------
void PM_PreventMegaBunnyJumping( void )
{
	// Current player speed
	float spd;
	// If we have to crop, apply this cropping fraction to velocity
	float fraction;
	// Speed at which bunny jumping is limited
	float maxscaledspeed;

	maxscaledspeed = BUNNYJUMP_MAX_SPEED_FACTOR * pmove->maxspeed;

	// Don't divide by zero
	if ( maxscaledspeed <= 0.0f )
		return;

	spd = pmove->velocity.Length();

	if ( spd <= maxscaledspeed )
		return;

	fraction = ( maxscaledspeed / spd ) * 0.65; //Returns the modifier for the velocity
	
	pmove->velocity *= fraction; //Crop it down!.
}

/*
=============
PM_Jump
=============
*/
void PM_Jump (void)
{
	qboolean cansuperjump = false;
	bool bUsingBhop = Q_atoi( pmove->PM_Info_ValueForKey( pmove->physinfo, "bhop" ) ) > 0;
#ifdef CLIENT_DLL
	gHUD.bUsingBhop = bUsingBhop;
#endif

	if (pmove->dead || pmove->flags & FL_ONTRAIN) // diffusion - added ontrain
	{
		pmove->oldbuttons |= IN_JUMP ;	// don't jump again until released
		return;
	}

	// See if we are waterjumping.  If so, decrement count and return.
	if ( pmove->waterjumptime )
	{
		pmove->waterjumptime -= pmove->cmd.msec;
		if (pmove->waterjumptime < 0)
			pmove->waterjumptime = 0;
		return;
	}

	// If we are in the water most of the way...
	if( PM_GetWaterLevel() >= 2 && pmove->watertype != CONTENT_FOG )
	{	// swimming, not jumping
		pmove->onground = -1;

		if (pmove->watertype == CONTENTS_WATER)    // We move up a certain amount
			pmove->velocity[2] = 100;
		else if (pmove->watertype == CONTENTS_SLIME)
			pmove->velocity[2] = 80;
		else  // LAVA
			pmove->velocity[2] = 50;

		// play swiming sound
		if ( pmove->flSwimTime <= 0 )
		{
			// Don't play sound again for 1 second
			pmove->flSwimTime = 1000;
			static int last_rand = -1;
			static int rand = 0;
			rand = pmove->RandomLong( 0, 3 );
			while( last_rand == rand )
				rand = pmove->RandomLong( 0, 3 );
			switch ( rand )
			{ 
			case 0:
				pmove->PM_PlaySound( CHAN_BODY, "footsteps/wade1.wav", 1, ATTN_NORM, 0, PITCH_NORM );
				break;
			case 1:
				pmove->PM_PlaySound( CHAN_BODY, "footsteps/wade2.wav", 1, ATTN_NORM, 0, PITCH_NORM );
				break;
			case 2:
				pmove->PM_PlaySound( CHAN_BODY, "footsteps/wade3.wav", 1, ATTN_NORM, 0, PITCH_NORM );
				break;
			case 3:
				pmove->PM_PlaySound( CHAN_BODY, "footsteps/wade4.wav", 1, ATTN_NORM, 0, PITCH_NORM );
				break;
			}
			last_rand = rand;
		}

		return;
	}

	// No more effect
 	if ( pmove->onground == -1 )
	{
		// Flag that we jumped.
		// HACK HACK HACK
		// Remove this when the game .dll no longer does physics code!!!!
		if( !bUsingBhop )
			pmove->oldbuttons |= IN_JUMP;	// don't jump again until released
		return;		// in air, so no effect
	}

	if( !bUsingBhop )
	{
		if( pmove->oldbuttons & IN_JUMP )
			return;		// don't pogo stick
	}

	// In the air now.
	pmove->onground = -1;

	if( !bUsingBhop )
		PM_PreventMegaBunnyJumping();

	PM_CategorizeTextureType();
	PM_PlayStepSound( PM_MapTextureTypeStepType( pmove->chtexturetype ), 1.0 );

	// See if user can super long jump?
	cansuperjump = Q_atoi( pmove->PM_Info_ValueForKey( pmove->physinfo, "slj" ) ) == 1 ? true : false;

	// Acclerate upward
	// If we are ducking...
	if ( ( pmove->bInDuck ) || ( pmove->flags & FL_DUCKING ) )
	{
		// Adjust for super long jump module
		// UNDONE -- note this should be based on forward angles, not current velocity.
		if ( cansuperjump &&
			( pmove->cmd.buttons & IN_DUCK ) &&
			( pmove->flDuckTime > 0 ) &&
			pmove->velocity.Length() > 50 )
		{
			pmove->punchangle[0] = -5;
			
			pmove->velocity = pmove->forward * PLAYER_LONGJUMP_SPEED * 1.6;
		
			pmove->velocity[2] = 300;// sqrt( 2 * 800 * 56.0 );
			if( pmove->effects & EF_UPSIDEDOWN )
				pmove->velocity[2] *= -1;
		}
		else
		{
			pmove->velocity[2] = 270;// sqrt( 2 * 800 * 45.0 );
			if( pmove->effects & EF_UPSIDEDOWN )
				pmove->velocity[2] *= -1;
		}
	}
	else
	{
		pmove->velocity[2] = 270;// sqrt( 2 * 800 * 45.0 );
		if( pmove->effects & EF_UPSIDEDOWN )
			pmove->velocity[2] *= -1;

		// diffusion - speed boost similar to HL2. needs to be tested more.
		if( (pmove->cmd.buttons & IN_FORWARD) && (pmove->cmd.buttons & IN_JUMP) && !(pmove->cmd.buttons & IN_RUN) && !(pmove->cmd.buttons & IN_DUCK) )
		{
			if( (pmove->velocity.Length2D() < 270) )
			{
				pmove->velocity[0] *= 1.35f;
				pmove->velocity[1] *= 1.35f;
			}
		}
	}

	// Decay it for simulation
	PM_FixupGravityVelocity();

	// Flag that we jumped.
	pmove->oldbuttons |= IN_JUMP;	// don't jump again until released
}

/*
=============
PM_CheckWaterJump
=============
*/
#define WJ_HEIGHT 8
void PM_CheckWaterJump (void)
{
	Vector	vecStart, vecEnd;
	Vector	flatforward;
	Vector	flatvelocity;
	float curspeed;
	pmtrace_t trace;
	int		savehull;

	// Already water jumping.
	if ( pmove->waterjumptime )
		return;

	// Don't hop out if we just jumped in, only hop out if we are moving up
	if( pmove->effects & EF_UPSIDEDOWN )
	{
		if( pmove->velocity[2] > 180 )
			return;
	}
	else
	{
		if( pmove->velocity[2] < -180 )
			return;
	}

	// See if we are backing up
	flatvelocity = pmove->velocity;
	flatvelocity.z = 0;

	// Must be moving
	curspeed = flatvelocity.Length();
	flatvelocity = flatvelocity.Normalize();
	
	// see if near an edge
	flatforward = pmove->forward.Normalize();
	flatforward.z = 0;

	// Are we backing into water from steps or something?  If so, don't pop forward
	if ( curspeed != 0.0 && ( DotProduct( flatvelocity, flatforward ) < 0.0 ) )
		return;

	vecStart = pmove->origin;
	if( pmove->effects & EF_UPSIDEDOWN )
		vecStart.z -= WJ_HEIGHT;
	else
		vecStart.z += WJ_HEIGHT;

	vecEnd = vecStart + flatforward * 24;
	
	// Trace, this trace should use the point sized collision hull
	savehull = pmove->usehull;
	pmove->usehull = 2;
	trace = pmove->PM_PlayerTrace( vecStart, vecEnd, PM_NORMAL, -1 );

	if( trace.fraction < 1.0 && fabs( trace.plane.normal[2] ) < 0.1f ) // Facing a near vertical wall?
	{
		if (pmove->effects & EF_UPSIDEDOWN)
			vecStart[2] -= pmove->player_maxs[savehull][2] - WJ_HEIGHT;
		else
			vecStart[2] += pmove->player_maxs[ savehull ][2] - WJ_HEIGHT;

		vecEnd = vecStart + flatforward * 24;
		pmove->movedir = trace.plane.normal * -50;

		trace = pmove->PM_PlayerTrace( vecStart, vecEnd, PM_NORMAL, -1 );
		if ( trace.fraction == 1.0 )
		{
			pmove->waterjumptime = 2000;
			pmove->velocity[2] = 225;
			if( pmove->effects & EF_UPSIDEDOWN )
				pmove->velocity[2] *= -1;
			pmove->oldbuttons |= IN_JUMP;
			pmove->flags |= FL_WATERJUMP;
		}
	}

	// Reset the collision hull
	pmove->usehull = savehull;
}



void PM_CheckFalling( void )
{
	if ( pmove->onground != -1 && !pmove->dead && pmove->flFallVelocity >= 200 )
	{// diffusion - always play step sound when landing
		float fvol = 0.5;

		if( pmove->flags & FL_DUCKING )
			fvol *= 0.35f;

		PM_CategorizeTextureType();
		PM_PlayStepSound( PM_MapTextureTypeStepType( pmove->chtexturetype ), fvol );

		pmove->flTimeStepSound = 300;
	}

	// diffusion - no crash sounds when god
	if( pmove->flags & FL_GODMODE )
	{
		pmove->flFallVelocity = 0;
		return;
	}
	
	if ( pmove->onground != -1 && !pmove->dead && pmove->flFallVelocity >= PLAYER_FALL_PUNCH_THRESHHOLD )
	{
		float fvol = 0.5;

		if( PM_GetWaterLevel() > 0 )
		{
		}
		else if ( pmove->flFallVelocity > PLAYER_MAX_SAFE_FALL_SPEED )
		{
			switch( pmove->RandomLong(0,1) )  // diffusion
			{
			case 0: pmove->PM_PlaySound( CHAN_VOICE, "player/fallpain1.wav", 1, ATTN_NORM, 0, PITCH_NORM ); break;
			case 1: pmove->PM_PlaySound( CHAN_VOICE, "player/fallpain2.wav", 1, ATTN_NORM, 0, PITCH_NORM ); break;
			}
			fvol = 1.0;
		}
		else if ( pmove->flFallVelocity > PLAYER_MAX_SAFE_FALL_SPEED / 2 )
		{
			fvol = 0.85;
		}
		else if ( pmove->flFallVelocity < PLAYER_MIN_BOUNCE_SPEED )
			fvol = 0;

		if ( fvol > 0.0 )
		{
			// Knock the screen around a little bit, temporary effect
			pmove->punchangle.z = pmove->flFallVelocity * 0.004;  // diffusion - soft screen shake
			if ( pmove->punchangle.z > 5 )
				pmove->punchangle.z = 5;

		}
	}

	if ( pmove->onground != -1 ) 
		pmove->flFallVelocity = 0;
}

/*
=================
PM_PlayWaterSounds

=================
*/
void PM_PlayWaterSounds( void )
{
	// Did we enter or leave water?
	if  ( ( pmove->oldwaterlevel == 0 && PM_GetWaterLevel() != 0 && pmove->watertype > CONTENT_FLYFIELD) ||
		  ( pmove->oldwaterlevel != 0 && PM_GetWaterLevel() == 0 ))
	{
		static int last_rand = -1;
		static int rand = 0;
		rand = pmove->RandomLong( 0, 3 );
		while( last_rand == rand )
			rand = pmove->RandomLong( 0, 3 );

		switch ( rand )
		{
		case 0:
			pmove->PM_PlaySound( CHAN_BODY, "footsteps/wade1.wav", 1, ATTN_NORM, 0, PITCH_NORM );
			break;
		case 1:
			pmove->PM_PlaySound( CHAN_BODY, "footsteps/wade2.wav", 1, ATTN_NORM, 0, PITCH_NORM );
			break;
		case 2:
			pmove->PM_PlaySound( CHAN_BODY, "footsteps/wade3.wav", 1, ATTN_NORM, 0, PITCH_NORM );
			break;
		case 3:
			pmove->PM_PlaySound( CHAN_BODY, "footsteps/wade4.wav", 1, ATTN_NORM, 0, PITCH_NORM );
			break;
		}
		last_rand = rand;
	}
}

/*
===============
PM_CalcRoll

===============
*/
float PM_CalcRoll (Vector angles, Vector velocity, float rollangle, float rollspeed )
{
	float   sign;
	float   side;
	float   value;
	Vector  forward, right, up;
    
	AngleVectors (angles, forward, right, up);
    
	side = DotProduct (velocity, right);
	sign = side < 0 ? -1 : 1;
	side = fabs(side);
	value = rollangle;
    
	if (side < rollspeed)
		side = side * value / rollspeed;
	else
		side = value;
  
	return side * sign;
}

#define PUNCH_DAMPING 9.0f
#define PUNCH_SPRING_CONSTANT 65.0f
void PM_DropPunchAngle(Vector& punchangle)
{
	float damping;
	float springForceMagnitude;

	if (punchangle.Length() > 0.001 || pmove->vuser3.Length() > 0.001)
	{
			punchangle += pmove->vuser3 * pmove->frametime;
			damping = 1.0f - (PUNCH_DAMPING * pmove->frametime);

			if (damping < 0.0f)
				damping = 0.0f;

			pmove->vuser3 *= damping;

			// torsional spring
			// UNDONE: Per-axis spring constant?
			springForceMagnitude = PUNCH_SPRING_CONSTANT * pmove->frametime;
			springForceMagnitude = bound(0, springForceMagnitude, 2);

			pmove->vuser3 += punchangle * -springForceMagnitude;

			// don't wrap around
			punchangle[0] = bound(-89, punchangle[0], 89);
			punchangle[1] = bound(-179, punchangle[1], 179);
			punchangle[2] = bound(-89, punchangle[2], 89);
	}
}

//==========================================================================
// PM_CheckParameters
//==========================================================================
void PM_CheckParameters( void )
{
	float spd;
	float maxspeed;
	Vector	v_angle;

	// clear stuck flag for each frame
	pmove->flags &= ~FL_STUCKED;

	spd = ( pmove->cmd.forwardmove * pmove->cmd.forwardmove ) +
		  ( pmove->cmd.sidemove * pmove->cmd.sidemove ) +
		  ( pmove->cmd.upmove * pmove->cmd.upmove );
	spd = sqrt( spd );

	maxspeed = pmove->clientmaxspeed; //atof( pmove->PM_Info_ValueForKey( pmove->physinfo, "maxspd" ) );
	if ( maxspeed != 0.0 )
		pmove->maxspeed = min( maxspeed, pmove->maxspeed );

	if ( ( spd != 0.0 ) &&
		 ( spd > pmove->maxspeed ) )
	{
		float fRatio = pmove->maxspeed / spd;
		pmove->cmd.forwardmove *= fRatio;
		pmove->cmd.sidemove    *= fRatio;
		pmove->cmd.upmove      *= fRatio;
	}

	if ( pmove->flags & FL_FROZEN || pmove->dead )
	{
		pmove->cmd.forwardmove = 0;
		pmove->cmd.sidemove    = 0;
		pmove->cmd.upmove      = 0;
		pmove->cmd.buttons     = 0;
	}

	if ( pmove->flags & FL_ONTRAIN )
	{
		pmove->cmd.forwardmove = 0;
		pmove->cmd.sidemove    = 0;
		pmove->cmd.upmove      = 0;
	}

	PM_DropPunchAngle(pmove->punchangle);

	// Take angles from command.
	if ( !pmove->dead )
	{
		v_angle = pmove->cmd.viewangles;          
		v_angle += pmove->punchangle;

		// set up view angles.
		pmove->angles[PITCH] = v_angle[PITCH];
		pmove->angles[YAW] = v_angle[YAW];
		pmove->angles[ROLL]	= PM_CalcRoll( v_angle, pmove->velocity, pmove->movevars->rollangle, pmove->movevars->rollspeed ) * 4;
	}
	else
		pmove->angles = pmove->oldangles;

	// Set dead player view_offset
	if ( pmove->dead )
		pmove->view_ofs[2] = PM_DEAD_VIEWHEIGHT;

	// Adjust client view angles to match values used on server.
	if (pmove->angles[YAW] > 180.0f)
		pmove->angles[YAW] -= 360.0f;
}

void PM_ReduceTimers( void )
{
	if ( pmove->flTimeStepSound > 0 )
	{
		pmove->flTimeStepSound -= pmove->cmd.msec;
		if ( pmove->flTimeStepSound < 0 )
			pmove->flTimeStepSound = 0;
	}
	if ( pmove->flDuckTime > 0 )
	{
		pmove->flDuckTime -= pmove->cmd.msec;
		if ( pmove->flDuckTime < 0 )
			pmove->flDuckTime = 0;
	}
	if ( pmove->flSwimTime > 0 )
	{
		pmove->flSwimTime -= pmove->cmd.msec;
		if ( pmove->flSwimTime < 0 )
			pmove->flSwimTime = 0;
	}
}

/*
=============
PlayerMove

Returns with origin, angles, and velocity modified in place.

Numtouch and touchindex[] will be set if any of the physents
were contacted during the move.
=============
*/
void PM_PlayerMove ( qboolean server )
{
	physent_t *pLadder = NULL;

	// Are we running server code?
	pmove->server = server;       

#ifndef CLIENT_DLL
	if( g_fGameOver ) // diffusion
		return;
#endif

	// # of msec to apply movement
	pmove->frametime = pmove->cmd.msec * 0.001;

	// Adjust speeds etc.
	PM_CheckParameters();

	// Assume we don't touch anything
	pmove->numtouch = 0;                    

	PM_ReduceTimers();

	// Convert view angles to vectors
	AngleVectors( pmove->angles, pmove->forward, pmove->right, pmove->up );

	// Special handling for spectator and observers. (iuser1 is set if the player's in observer mode)
	if ( pmove->spectator || pmove->iuser1 > 0 )
	{
		PM_SpectatorMove();
		PM_CategorizePosition();
		return;
	}

	// PVS for death camera
	if( pmove->dead && pmove->iuser2 > 0 )
	{
		// Find the client this player's targeting
		int target;
		for( target = 0; target < pmove->numphysent; target++ )
		{
			if( pmove->physents[target].info == pmove->iuser2 )
				break;
		}

		if( target == pmove->numphysent )
			return;

		// use targets position as own origin for PVS
		pmove->angles = pmove->physents[target].angles;
		pmove->origin = pmove->physents[target].origin;

		// no velocity
		pmove->velocity = g_vecZero;

		PM_CategorizePosition();
		return;
	}

	// Always try and unstick us unless we are in NOCLIP mode
	if( pmove->movetype != MOVETYPE_NOCLIP && pmove->movetype != MOVETYPE_NONE )
	{
		if( PM_CheckStuck() )
			return;  // Can't move, we're stuck
	}

	// Now that we are "unstuck", see where we are ( waterlevel and type, pmove->onground ).
	PM_CategorizePosition();

	// Store off the starting water level
	pmove->oldwaterlevel = PM_GetWaterLevel();
	if (pmove->watertype > CONTENT_FLYFIELD)
		pmove->oldwaterlevel = PM_GetWaterLevel();
	else
		pmove->oldwaterlevel = 0;

	// If we are not on ground, store off how fast we are moving down
	if( pmove->onground == -1 )
	{
		pmove->flFallVelocity = -pmove->velocity[2];
		if( pmove->effects & EF_UPSIDEDOWN )
			pmove->flFallVelocity *= -1;
	}

	g_onladder = 0;
	int LadderSound = 0;

	// Don't run ladder code if dead or on a train
	if ( !pmove->dead && !(pmove->flags & FL_ONTRAIN) )
	{
		pLadder = PM_Ladder();
		if( pLadder )
		{
			g_onladder = 1;
			LadderSound = pLadder->iuser1;
		}
	}

	PM_UpdateStepSound( LadderSound );
	PM_UpdateTurnStepSound(); // diffusion - turn-in-place footsteps

	if( pmove->movetype == MOVETYPE_NOCLIP ) // diffusion
		PM_UnDuck();
	else
		PM_Duck();
	
	// Don't run ladder code if dead or on a train
	if ( !pmove->dead && !(pmove->flags & FL_ONTRAIN) )
	{
		if ( pLadder )
			PM_LadderMove( pLadder );
		else if ( pmove->movetype != MOVETYPE_WALK && pmove->movetype != MOVETYPE_NOCLIP && pmove->movetype != MOVETYPE_NONE )
		{
			// Clear ladder stuff unless player is noclipping
			//  it will be set immediately again next frame if necessary
			pmove->movetype = MOVETYPE_WALK;
		}
	}

/*	// Slow down, I'm pulling it! (a box maybe) but only when I'm standing on ground
	if ( ( pmove->onground != -1 ) && ( pmove->cmd.buttons & IN_USE) )
	{
		pmove->velocity *= 0.3f;
	}
*/
	// Handle movement
	switch ( pmove->movetype )
	{
	default:
		pmove->Con_DPrintf("Bogus pmove player movetype %i on (%i) 0=cl 1=sv\n", pmove->movetype, pmove->server);
		break;

	case MOVETYPE_NONE:
		break;

	case MOVETYPE_NOCLIP:
		PM_ResetDash();
		PM_NoClip();
		break;

	case MOVETYPE_TOSS:
	case MOVETYPE_BOUNCE:
		PM_Physics_Toss();
		break;

	case MOVETYPE_FLY:
	
		PM_CheckWater();

		// Was jump button pressed?
		// If so, set velocity to 270 away from ladder.  This is currently wrong.
		// Also, set MOVE_TYPE to walk, too.
		if ( pmove->cmd.buttons & IN_JUMP )
		{
			if ( !pLadder )
				PM_Jump ();
		}
		else
			pmove->oldbuttons &= ~IN_JUMP;
		
		// perform the move accounting for any base velocity.
		pmove->velocity += pmove->basevelocity;

		PM_FlyMove();

		pmove->velocity -= pmove->basevelocity;
		break;

	case MOVETYPE_WALK:
		if ( !PM_InWater() )
			PM_AddCorrectGravity();

		// If we are leaping out of the water, just update the counters.
		if ( pmove->waterjumptime )
		{
			PM_WaterJump();
			PM_FlyMove();
			PM_ResetDash();

			// Make sure waterlevel is set correctly
			PM_CheckWater();
			return;
		}

		// If we are swimming in the water, see if we are nudging against a place we can jump up out
		//  of, and, if so, start out jump.  Otherwise, if we are not moving up, then reset jump timer to 0
		if( PM_GetWaterLevel() >= 2 && pmove->watertype != CONTENT_FOG )
		{
			if( PM_GetWaterLevel() == 2 )
				PM_CheckWaterJump();

			// If we are falling again, then we must not trying to jump out of water any more.
			if( pmove->effects & EF_UPSIDEDOWN )
			{
				if( pmove->velocity[2] > 0 && pmove->waterjumptime )
					pmove->waterjumptime = 0;
			}
			else
			{
				if( pmove->velocity[2] < 0 && pmove->waterjumptime )
					pmove->waterjumptime = 0;
			}

			// Was jump button pressed?
			if( pmove->cmd.buttons & IN_JUMP )
				PM_Jump ();
			else
				pmove->oldbuttons &= ~IN_JUMP;

			PM_Dash();

			// Perform regular water movement
			PM_WaterMove();
			
			pmove->velocity -= pmove->basevelocity;

			// Get a final position
			PM_CategorizePosition();
		}
		else

		// Not underwater
		{
			// Was jump button pressed?
			if ( pmove->cmd.buttons & IN_JUMP )
			{
				if ( !pLadder )
					PM_Jump ();
			}
			else
				pmove->oldbuttons &= ~IN_JUMP;

			PM_Dash();

			// Fricion is handled before we add in any base velocity. That way, if we are on a conveyor, 
			//  we don't slow when standing still, relative to the conveyor.
			if ( pmove->onground != -1 )
			{
				pmove->velocity[2] = 0.0;
				PM_Friction();
			}

			// Make sure velocity is valid.
			PM_CheckVelocity();

			// Are we on ground now
			if ( pmove->onground != -1 )
				PM_WalkMove();
			else
				PM_AirMove();  // Take into account movement when in air.

			// Set final flags.
			PM_CategorizePosition();

			// Now pull the base velocity back out.
			// Base velocity is set if you are on a moving object, like
			//  a conveyor (or maybe another monster?)
			pmove->velocity -= pmove->basevelocity;
				
			// Make sure velocity is valid.
			PM_CheckVelocity();

			// Add any remaining gravitational component.
			if ( !PM_InWater() )
				PM_FixupGravityVelocity();

			// If we are on ground, no downward velocity.
			if ( pmove->onground != -1 )
				pmove->velocity[2] = 0;

			// See if we landed on the ground with enough force to play
			//  a landing sound.
			PM_CheckFalling();
		}

		// Did we enter or leave the water?
		PM_PlayWaterSounds();
		break;
	}
}

void PM_CreateStuckTable( void )
{
	float x, y, z;
	int idx;
	int i;
	float zi[3];

	memset( rgv3tStuckTable, 0, sizeof( rgv3tStuckTable ));

	idx = 0;
	// Little Moves.
	x = y = 0;
	// Z moves
	for (z = -0.125 ; z <= 0.125 ; z += 0.125)
	{
		rgv3tStuckTable[idx][0] = x;
		rgv3tStuckTable[idx][1] = y;
		rgv3tStuckTable[idx][2] = z;
		idx++;
	}
	x = z = 0;
	// Y moves
	for (y = -0.125 ; y <= 0.125 ; y += 0.125)
	{
		rgv3tStuckTable[idx][0] = x;
		rgv3tStuckTable[idx][1] = y;
		rgv3tStuckTable[idx][2] = z;
		idx++;
	}
	y = z = 0;
	// X moves
	for (x = -0.125 ; x <= 0.125 ; x += 0.125)
	{
		rgv3tStuckTable[idx][0] = x;
		rgv3tStuckTable[idx][1] = y;
		rgv3tStuckTable[idx][2] = z;
		idx++;
	}

	// Remaining multi axis nudges.
	for ( x = - 0.125; x <= 0.125; x += 0.250 )
	{
		for ( y = - 0.125; y <= 0.125; y += 0.250 )
		{
			for ( z = - 0.125; z <= 0.125; z += 0.250 )
			{
				rgv3tStuckTable[idx][0] = x;
				rgv3tStuckTable[idx][1] = y;
				rgv3tStuckTable[idx][2] = z;
				idx++;
			}
		}
	}

	// Big Moves.
	x = y = 0;
	zi[0] = 0.0f;
	zi[1] = 1.0f;
	zi[2] = 6.0f;

	for (i = 0; i < 3; i++)
	{
		// Z moves
		z = zi[i];
		rgv3tStuckTable[idx][0] = x;
		rgv3tStuckTable[idx][1] = y;
		rgv3tStuckTable[idx][2] = z;
		idx++;
	}

	x = z = 0;

	// Y moves
	for (y = -2.0f ; y <= 2.0f ; y += 2.0)
	{
		rgv3tStuckTable[idx][0] = x;
		rgv3tStuckTable[idx][1] = y;
		rgv3tStuckTable[idx][2] = z;
		idx++;
	}
	y = z = 0;
	// X moves
	for (x = -2.0f ; x <= 2.0f ; x += 2.0f)
	{
		rgv3tStuckTable[idx][0] = x;
		rgv3tStuckTable[idx][1] = y;
		rgv3tStuckTable[idx][2] = z;
		idx++;
	}

	// Remaining multi axis nudges.
	for (i = 0 ; i < 3; i++)
	{
		z = zi[i];
		
		for (x = -2.0f ; x <= 2.0f ; x += 2.0f)
		{
			for (y = -2.0f ; y <= 2.0f ; y += 2.0)
			{
				rgv3tStuckTable[idx][0] = x;
				rgv3tStuckTable[idx][1] = y;
				rgv3tStuckTable[idx][2] = z;
				idx++;
			}
		}
	}

	assert( idx < sizeof( rgv3tStuckTable ) / sizeof( rgv3tStuckTable[0] ));
}

/*
This modume implements the shared player physics code between any particular game and 
the engine.  The same PM_Move routine is built into the game .dll and the client .dll and is
invoked by each side as appropriate.  There should be no distinction, internally, between server
and client.  This will ensure that prediction behaves appropriately.
*/
void PM_Move ( struct playermove_s *ppmove, int server )
{
	assert( pm_shared_initialized );

	pmove = ppmove;

	PM_PlayerMove( ( server != 0 ) ? true : false );

	if ( pmove->onground != -1 )
		pmove->flags |= FL_ONGROUND;
	else
		pmove->flags &= ~FL_ONGROUND;

	// In single player, reset friction after each movement to FrictionModifier Triggers work still.
//	if ( !pmove->multiplayer && ( pmove->movetype == MOVETYPE_WALK  ) )
//		pmove->friction = 1.0f;
	if( pmove->movetype == MOVETYPE_WALK ) // diffusion - https://github.com/SamVanheer/halflife-updated/commit/1d5610c1786715909107096f45599b3396451840
		pmove->friction = 1.0f;
}

int PM_GetVisEntInfo( int ent )
{
	if ( ent >= 0 && ent < pmove->numvisent )
		return pmove->visents[ ent ].info;

	return -1;
}

int PM_GetPhysEntInfo( int ent )
{
	if ( ent >= 0 && ent < pmove->numphysent)
		return pmove->physents[ ent ].info;

	return -1;
}

void PM_Init( struct playermove_s *ppmove )
{
	assert( !pm_shared_initialized );

	pmove = ppmove;

	PM_CreateStuckTable();
	PM_InitTextureTypes();

	pm_shared_initialized = 1;
}