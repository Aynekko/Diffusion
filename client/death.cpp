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
//
// death notice
//
#include "hud.h"
#include "utils.h"
#include "parsemsg.h"
#include "r_local.h"

struct DeathNoticeItem
{
	char	szKiller[MAX_PLAYER_NAME_LENGTH*2];
	char	szVictim[MAX_PLAYER_NAME_LENGTH*2];
	int	iId; // the index number of the associated sprite
	int	iSuicide;
	int	iTeamKill;
	int	iNonPlayerKill;
	float	flDisplayTime;
	float	*KillerColor;
	float	*VictimColor;
	float ypos_lerp;
	int iKillerIndex;
	int iVictimIndex;
};

#define MAX_DEATHNOTICES	5
#define DEATHNOTICE_TOP		32
#define DEATHNOTICE_RIGHT	40
#define DEATHNOTICE_ROUNDING 7
#define DEATHNOTICE_SPACING 6

static float DEATHNOTICE_DISPLAY_TIME = 6.0f;
DeathNoticeItem rgDeathNoticeList[MAX_DEATHNOTICES+1];

float g_ColorBlue[3] = { 0.6f, 0.8f, 1.0f };
float g_ColorRed[3]	= { 1.0f, 0.25f, 0.25f };
float g_ColorGreen[3] = { 0.6f, 1.0f, 0.6f };
float g_ColorYellow[3] = { 1.0f, 0.7f, 0.0f };
float g_ColorGrey[3] = { 0.8f, 0.8f, 0.8f };

float *GetClientColor( int clientIndex )
{
	switch( g_PlayerExtraInfo[clientIndex].teamnumber )
	{
	case 1: return g_ColorBlue;
	case 2: return g_ColorRed;
	case 3: return g_ColorYellow;
	case 4: return g_ColorGreen;
	case 0: return g_ColorYellow;
	default: return g_ColorGrey;
	}
	return NULL;
}

DECLARE_MESSAGE( m_DeathNotice, DeathMsg );

int CHudDeathNotice :: Init( void )
{
	gHUD.AddHudElem( this );

	HOOK_MESSAGE( DeathMsg );

	CVAR_REGISTER( "hud_deathnotice_time", "6", 0 );

	return 1;
}

void CHudDeathNotice :: InitHUDData( void )
{
	memset( rgDeathNoticeList, 0, sizeof(rgDeathNoticeList) );
}

int CHudDeathNotice :: VidInit( void )
{
	m_HUD_d_skull = gHUD.GetSpriteIndex( "d_skull" );

	return 1;
}

int CHudDeathNotice :: Draw( float flTime )
{
	if( CVAR_TO_BOOL( ui_is_active ) )
		return 0;

	cl_entity_t *localPlayer = gEngfuncs.GetLocalPlayer();
	const int localIndex = localPlayer ? localPlayer->index : 0;
	
	int x, r, g, b;

	float y_current = 0.0f;

	for( int i = 0; i < MAX_DEATHNOTICES; i++ )
	{
		if( rgDeathNoticeList[i].iId == 0 )
			break; // we've gone through them all

		if( rgDeathNoticeList[i].flDisplayTime < flTime )
		{
			// display time has expired
			// remove the current item from the list
			memmove( &rgDeathNoticeList[i], &rgDeathNoticeList[i+1], sizeof( DeathNoticeItem ) * ( MAX_DEATHNOTICES - i ));
			i--;  // continue on the next item;  stop the counter getting incremented
			continue;
		}

		rgDeathNoticeList[i].flDisplayTime = Q_min( rgDeathNoticeList[i].flDisplayTime, gHUD.m_flTime + DEATHNOTICE_DISPLAY_TIME );

		// Draw the death notice
		rgDeathNoticeList[i].ypos_lerp = lerp( rgDeathNoticeList[i].ypos_lerp, YRES( DEATHNOTICE_TOP ) + y_current + (DEATHNOTICE_SPACING * gHUD.fScale), 7.0f * g_fFrametime );

		const float y = rgDeathNoticeList[i].ypos_lerp;
		float total_height = 0;

		int id = (rgDeathNoticeList[i].iId == -1) ? m_HUD_d_skull : rgDeathNoticeList[i].iId;
		const float SpriteHeight = gHUD.GetSpriteRect( id ).bottom - gHUD.GetSpriteRect( id ).top;
		x = ScreenWidth - DEATHNOTICE_RIGHT - ConsoleStringLen( rgDeathNoticeList[i].szVictim ) - ( gHUD.GetSpriteRect( id ).right - gHUD.GetSpriteRect( id ).left );

		// see what's taller - text or sprite, to get total height
		total_height = SpriteHeight;
		if( TTF_GetCharHeight() > total_height )
			total_height = TTF_GetCharHeight();

		// add in rectangle borders
		total_height += 5.0f;

		if( !rgDeathNoticeList[i].iSuicide )
			x -= (10 + ConsoleStringLen( rgDeathNoticeList[i].szKiller ));

		// diffusion - if there's our name in this deathnotice, draw background
		if( localIndex > 0 && (rgDeathNoticeList[i].iKillerIndex == localIndex || rgDeathNoticeList[i].iVictimIndex == localIndex) )
		{
			const int border = 10;
			FillRoundedRGBA( x - border, y, ScreenWidth - x - DEATHNOTICE_RIGHT + border + border, total_height, DEATHNOTICE_ROUNDING, 0.5f, 0.5f, 0.5f, 0.5f );
		}

		const float txt_y_pos = y + ((total_height - TTF_GetCharHeight()) * 0.5f);
		const float spr_y_pos = y + ((total_height - SpriteHeight) * 0.5f);

		// and now, draw killer's name
		if( !rgDeathNoticeList[i].iSuicide )
		{
			const float *kc = rgDeathNoticeList[i].KillerColor;
			if( kc )
				gEngfuncs.pfnDrawSetTextColor( kc[0], kc[1], kc[2] );
			x = 10 + DrawConsoleString( x, txt_y_pos, rgDeathNoticeList[i].szKiller );
		}

		r = 255;
		g = 80;
		b = 0;

		if( rgDeathNoticeList[i].iTeamKill )
		{
			// display it in sickly green
			r = 10;
			g = 240;
			b = 10;
		}

		// Draw death weapon
		SPR_Set( gHUD.GetSprite( id ), r, g, b );
		SPR_DrawAdditive( 0, x, spr_y_pos, &gHUD.GetSpriteRect( id ));

		x += (gHUD.GetSpriteRect( id ).right - gHUD.GetSpriteRect( id ).left );

		// Draw victims name
		const float *vc = rgDeathNoticeList[i].VictimColor;
		if( vc )
			gEngfuncs.pfnDrawSetTextColor( vc[0], vc[1], vc[2] );
		x = DrawConsoleString( x, txt_y_pos, rgDeathNoticeList[i].szVictim );

		y_current += total_height + (DEATHNOTICE_SPACING * gHUD.fScale);
	}

	return 1;
}

// This message handler may be better off elsewhere
int CHudDeathNotice :: MsgFunc_DeathMsg( const char *pszName, int iSize, void *pbuf )
{
	m_iFlags |= HUD_ACTIVE;

	BEGIN_READ( pszName, pbuf, iSize );

	int killer = READ_BYTE();
	int victim = READ_BYTE();

	if( killer > MAX_PLAYERS )
		killer = 0; // invalid, treat as world
	if( victim <= 0 || victim > MAX_PLAYERS )
		victim = 255; // invalid or object, treat as non-player kill

	char killedwith[32];

	Q_strncpy( killedwith, "d_", 32 );
	Q_strncat( killedwith, READ_STRING(), 32 );

	gHUD.m_Scoreboard.DeathMsg( killer, victim );

	int i;
	for( i = 0; i < MAX_DEATHNOTICES; i++ )
	{
		if( rgDeathNoticeList[i].iId == 0 )
			break;
	}

	if( i == MAX_DEATHNOTICES )
	{
		// move the rest of the list forward to make room for this item
		memmove( rgDeathNoticeList, rgDeathNoticeList + 1, sizeof( DeathNoticeItem ) * MAX_DEATHNOTICES );
		i = MAX_DEATHNOTICES - 1;
	}

	gHUD.m_Scoreboard.GetAllPlayersInfo();

	// Get the Killer's name
	const char *killer_name = g_PlayerInfoList[killer].name;

	if( !killer_name )
	{
		killer_name = "";
		rgDeathNoticeList[i].szKiller[0] = 0;
	}
	else
	{
		rgDeathNoticeList[i].KillerColor = GetClientColor( killer );
		Q_strncpy( rgDeathNoticeList[i].szKiller, killer_name, MAX_PLAYER_NAME_LENGTH - 1 );
		rgDeathNoticeList[i].szKiller[MAX_PLAYER_NAME_LENGTH-1] = 0;
	}

	// Get the Victim's name
	const char *victim_name = NULL;

	// If victim is -1, the killer killed a specific, non-player object (like a sentrygun)
	if( victim != 255 )
		victim_name = g_PlayerInfoList[victim].name;

	if( !victim_name )
	{
		victim_name = "";
		rgDeathNoticeList[i].szVictim[0] = 0;
	}
	else
	{
		rgDeathNoticeList[i].VictimColor = GetClientColor( victim );
		Q_strncpy( rgDeathNoticeList[i].szVictim, victim_name, MAX_PLAYER_NAME_LENGTH - 1 );
		rgDeathNoticeList[i].szVictim[MAX_PLAYER_NAME_LENGTH-1] = 0;
	}

	// Is it a non-player object kill?
	if( victim == 255 )
	{
		rgDeathNoticeList[i].iNonPlayerKill = true;

		// Store the object's name in the Victim slot (skip the d_ bit)
		Q_strncpy( rgDeathNoticeList[i].szVictim, killedwith+2, sizeof( rgDeathNoticeList[i].szVictim ) );
	}
	else
	{
		if( killer == victim || killer == 0 )
			rgDeathNoticeList[i].iSuicide = true;

		if( !Q_strcmp( killedwith, "d_teammate" ))
			rgDeathNoticeList[i].iTeamKill = true;
	}

	// Find the sprite in the list
	int spr = gHUD.GetSpriteIndex( killedwith );

	rgDeathNoticeList[i].iId = spr;

	rgDeathNoticeList[i].iKillerIndex = killer;
	rgDeathNoticeList[i].iVictimIndex = (victim == 255) ? 0 : victim;

	DEATHNOTICE_DISPLAY_TIME = CVAR_GET_FLOAT( "hud_deathnotice_time" );
	rgDeathNoticeList[i].flDisplayTime = gHUD.m_flTime + DEATHNOTICE_DISPLAY_TIME;

	if( rgDeathNoticeList[i].iNonPlayerKill )
	{
		ConsolePrint( rgDeathNoticeList[i].szKiller );
		ConsolePrint( " killed a " );
		ConsolePrint( rgDeathNoticeList[i].szVictim );
		ConsolePrint( "\n" );
	}
	else
	{
		// record the death notice in the console
		if( rgDeathNoticeList[i].iSuicide )
		{
			ConsolePrint( rgDeathNoticeList[i].szVictim );

			if( !Q_strcmp( killedwith, "d_world" ))
			{
				ConsolePrint( " died" );
			}
			else
			{
				ConsolePrint( " killed self" );
			}
		}
		else if( rgDeathNoticeList[i].iTeamKill )
		{
			ConsolePrint( rgDeathNoticeList[i].szKiller );
			ConsolePrint( " killed his teammate " );
			ConsolePrint( rgDeathNoticeList[i].szVictim );
		}
		else
		{
			ConsolePrint( rgDeathNoticeList[i].szKiller );
			ConsolePrint( " killed " );
			ConsolePrint( rgDeathNoticeList[i].szVictim );
		}

		if( killedwith && *killedwith && (*killedwith > 13 ) && Q_strcmp( killedwith, "d_world" ) && !rgDeathNoticeList[i].iTeamKill )
		{
			ConsolePrint( " with " );

			// replace the code names with the 'real' names
			if( !Q_strcmp( killedwith+2, "egon" ))
				Q_strncpy( killedwith, "d_gluon gun", sizeof( killedwith ) );
			if( !Q_strcmp( killedwith+2, "gauss" ))
				Q_strncpy( killedwith, "d_tau cannon", sizeof( killedwith ) );

			ConsolePrint( killedwith+2 ); // skip over the "d_" part
		}
		ConsolePrint( "\n" );
	}

	END_READ();

	return 1;
}
