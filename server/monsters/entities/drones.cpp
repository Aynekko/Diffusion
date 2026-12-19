/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*
*	This product contains software technology licensed from Id
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc.
*	All Rights Reserved.
*
*   This source code contains proprietary and confidential information of
*   Valve LLC and its suppliers.  Access to this code is restricted to
*   persons who have executed a written SDK license with Valve.  Any access,
*   use or distribution of this code by or to any unlicensed person is illegal.
*
****/

//=========================================================
// Drone
//=========================================================

#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "monsters.h"
#include "effects.h"
#include "game/schedule.h"
#include "weapons/weapons.h"
#include "squadmonster.h"
#include "game/gamerules.h"
#include "game/game.h"

// CDrone
#include "entities/soundent.h"
#include "player.h"

//=========================================================
// Monster's Anim Events Go Here
//=========================================================
#define CONTROLLER_AE_HEAD_OPEN	1
#define CONTROLLER_AE_BALL_SHOOT	2
#define CONTROLLER_AE_SMALL_SHOOT	3
#define CONTROLLER_AE_POWERUP_FULL	4
#define CONTROLLER_AE_POWERUP_HALF	5

extern void DrawRoute( entvars_t *pev, WayPoint_t *m_Route, int m_iRouteIndex, int r, int g, int b );

struct DroneEvadeTuning_t
{
	bool bEnabled; // quick toggle to disable evasion
	int iMaxCharges; // how many dodges in a row the drone can do
	float flRechargeTime; // seconds to restore one charge
	float flMinInterval; // minimum time between the starts of two dodges
	float flDashTime; // dash duration
	float flDashDist; // distance covered by the dash, in real world units
	float flAimRadius; // how close the enemy's line of fire must pass to make the drone react
	float flReactMin; // reaction delay range for the "being aimed at" trigger
	float flReactMax;
	float flHitChance; // chance to dodge after getting hit
	float flAimChance; // chance to dodge when aimed at
};

static const DroneEvadeTuning_t g_DroneEvadeSecurity = { true, 3, 1.5f, 0.55f, 0.28f, 100.0f, 52.0f, 0.12f, 0.25f, 0.85f, 0.80f };
static const DroneEvadeTuning_t g_DroneEvadeHeavy = { true, 1, 3.0f, 1.20f, 0.35f, 90.0f, 60.0f, 0.20f, 0.35f, 0.60f, 0.50f };
static const DroneEvadeTuning_t g_DroneEvadeAlien = { true, 3, 1.3f, 0.45f, 0.22f, 130.0f, 70.0f, 0.10f, 0.20f, 0.90f, 0.85f };

// chance multiplier by skill level (index = g_iSkillLevel)
static const float g_DroneEvadeSkill[] = { 0.0f, 0.5f, 0.75f, 1.0f };

static float DroneEvadeSkillFactor( void )
{
	return g_DroneEvadeSkill[bound( 1, g_iSkillLevel, 3 )];
}

static void DroneDebugLine( const Vector &vecStart, const Vector &vecEnd, int r, int g, int bl )
{
	MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
	WRITE_BYTE( TE_LINE );
	WRITE_COORD( vecStart.x );
	WRITE_COORD( vecStart.y );
	WRITE_COORD( vecStart.z );
	WRITE_COORD( vecEnd.x );
	WRITE_COORD( vecEnd.y );
	WRITE_COORD( vecEnd.z );
	WRITE_SHORT( 10 ); // life, in 0.1 sec
	WRITE_BYTE( r );
	WRITE_BYTE( g );
	WRITE_BYTE( bl );
	MESSAGE_END();
}

//==========================================================================================================================
// Tactical positioning - tuning
//==========================================================================================================================
struct DroneTacticalTuning_t
{
	float flRangeMin; // closer than this - back off
	float flRangeMax; // farther than this - close in
	float flOrbitMin; // angle of one orbit step around the enemy, degrees
	float flOrbitMax;
	float flHeightDown; // vertical offset of the new position relative to the enemy's center
	float flHeightUp;
	float flHoverMin; // pause between two moves
	float flHoverMax;
};

static const DroneTacticalTuning_t g_DroneTacticalSecurity = { 300.0f, 750.0f, 30.0f, 65.0f, 48.0f, 128.0f, 0.3f, 1.0f };
static const DroneTacticalTuning_t g_DroneTacticalHeavy = { 600.0f, 1200.0f, 20.0f, 40.0f, 32.0f, 96.0f, 0.6f, 1.6f };
static const DroneTacticalTuning_t g_DroneTacticalAlien = { 250.0f, 550.0f, 35.0f, 75.0f, 48.0f, 160.0f, 0.2f, 0.8f };

// custom tasks
enum
{
	TASK_DRONE_PICK_POSITION = LAST_COMMON_TASK + 1, // choose a combat position and build a route to it
	TASK_DRONE_HOVER, // hold the position for a moment (ends early if the enemy gets too close)
};

//==========================================================================================================================
//================================Drone for Diffusion=======================================================================
//==========================================================================================================================
int iDroneMuzzleFlash;
#define ALIEN_EYE "sprites/alien_eye.spr"

void DroneExplosion( Vector center, float randomRange, float time, int magnitude, float scale );

class CDrone : public CSquadMonster
{
	DECLARE_CLASS( CDrone, CSquadMonster );
public:
	void Spawn( void );
	void Precache( void );
	void SetYawSpeed( void );
	int  Classify( void );
	void PrescheduleThink( void );
	void HandleAnimEvent( MonsterEvent_t *pEvent );
	void StartTask( Task_t *pTask );
	void RunTask( Task_t *pTask );
	void RunAI( void );
	Schedule_t *GetSchedule( void );
	Schedule_t *GetScheduleOfType( int Type );
	int ObjectCaps( void );
	void Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );
	float LastSparkTime;

	void PainSound( void );
	void AlertSound( void );
	void IdleSound( void );

	void Stop( void );
	void Move( float flInterval );
	int CheckLocalMove( const Vector &vecStart, const Vector &vecEnd, CBaseEntity *pTarget, float *pflDist );
	void MoveExecute( CBaseEntity *pTargetEnt, const Vector &vecDir, float flInterval );
	void SetActivity( Activity NewActivity );
	BOOL ShouldAdvanceRoute( float flWaypointDist );
	int LookupFloat( void );

	BOOL CheckRangeAttack1( float flDot, float flDist );
	BOOL CheckRangeAttack2( float flDot, float flDist );
	int TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType );
	void Killed( entvars_t *pevAttacker, int iGib );
	void ClearEffects( void );
	void TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType );
	int SpriteExplosion;
	bool CriticalDamage;
	bool bCanInvestigate;
	EHANDLE AlienEye;
	float AlertSoundTime;

	bool IsRocketDrone; // monster_security_heavydrone (not saved, sets in precache)
	float NextRocketAttack; // monster_security_heavydrone

	bool IsAlienDrone; // monster_alien_drone (not saved, sets in precache)

	float SpawnTime; // player's drone only

	float snd_pitch;

	bool sndrestart;

	float m_flShootTime;
	float m_flShootEnd;
	bool m_bInCombat;
	Vector m_velocity; // not saved
	int m_iSoundState; // not saved

	// diffusion - evasive dodge. alien ship doesn't use this.
	virtual const DroneEvadeTuning_t *GetEvadeTuning( void );
	bool DroneEvadeEnabled( void );
	void InitEvasion( void );
	void ResetEvasion( void );
	bool CanEvade( void );
	void RunEvasion( void );
	void CheckIncomingFire( void );
	void OnAttacked( entvars_t *pevAttacker, const Vector &vecShotDir );
	void QueueEvade( const Vector &vecThreatDir, float flDelay, float flChance );
	bool BeginEvade( const Vector &vecThreatDir );

	int m_iEvadeCharges;
	float m_flEvadeRecharge; // when the next charge comes back
	float m_flNextEvadeTime;
	int m_iEvadeSide; // side of the last dodge, -1 left, 1 right

	// everything below is not saved
	float m_flNextAimCheck;
	float m_flPendingEvade; // when to start the queued dodge, 0 - nothing queued
	Vector m_vecPendingThreat;
	float m_flEvadeStart;
	float m_flEvadeEnd; // 0 - not dashing
	float m_flEvadeDuration;
	float m_flEvadeDist;
	float m_flEvadeTravelled;
	Vector m_vecEvadeDir;

	// diffusion - tactical positioning. CAlienShip returns NULL tuning, so it keeps the classic movement.
	virtual const DroneTacticalTuning_t *GetTacticalTuning( void );
	bool UseTactics( void );
	float DesperationFactor( void );
	bool EnemyTooClose( void );
	bool PickCombatPosition( Vector &vecOut );

	// diffusion - threat detection and polish
	bool PlayerIsFiring( CBaseEntity *pEnemy );
	void CheckIncomingProjectiles( void );
	void UpdateLean( float flTargetRoll );
	float m_flNextProjCheck; // not saved

	int m_iOrbitSide; // direction of the current orbit, -1 or 1

	CUSTOM_SCHEDULES;
	DECLARE_DATADESC();
};

LINK_ENTITY_TO_CLASS( monster_security_drone, CDrone );
LINK_ENTITY_TO_CLASS( _playerdrone, CDrone );
LINK_ENTITY_TO_CLASS( monster_security_heavydrone, CDrone );

BEGIN_DATADESC( CDrone )
	DEFINE_FIELD( AlienEye, FIELD_EHANDLE ),
	DEFINE_FIELD( CriticalDamage, FIELD_BOOLEAN ),
	DEFINE_FIELD( bCanInvestigate, FIELD_BOOLEAN ),
	DEFINE_FIELD( LastSparkTime, FIELD_TIME ),
	DEFINE_FIELD( SpawnTime, FIELD_TIME ),
	DEFINE_FIELD( NextRocketAttack, FIELD_TIME ),
	DEFINE_FIELD( AlertSoundTime, FIELD_TIME ),
	DEFINE_FIELD( m_bInCombat, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_flShootTime, FIELD_TIME ),
	DEFINE_FIELD( m_flShootEnd, FIELD_TIME ),
	DEFINE_FIELD( m_iEvadeCharges, FIELD_INTEGER ),
	DEFINE_FIELD( m_flEvadeRecharge, FIELD_TIME ),
	DEFINE_FIELD( m_flNextEvadeTime, FIELD_TIME ),
	DEFINE_FIELD( m_iEvadeSide, FIELD_INTEGER ),
	DEFINE_FIELD( m_iOrbitSide, FIELD_INTEGER ),
END_DATADESC()

//=========================================================
// AI Schedules Specific to this monster
//=========================================================

// Chase enemy schedule
Task_t tlDroneChaseEnemy[] =
{
	{ TASK_GET_PATH_TO_ENEMY,	(float)128		},
	{ TASK_WAIT_FOR_MOVEMENT,	(float)0		},

};

Schedule_t slDroneChaseEnemy[] =
{
	{
		tlDroneChaseEnemy,
		bits_COND_NEW_ENEMY |
		bits_COND_TASK_FAILED,
		0,
		"DroneChaseEnemy"
	},
};


// CDrone follow owner
Task_t tlDroneChaseOwner[] =
{
	{ TASK_MOVE_TO_TARGET_RANGE,	(float)100	},
};

Schedule_t slDroneChaseOwner[] =
{
	{
		tlDroneChaseOwner,
		bits_COND_NEW_ENEMY,
		bits_SOUND_DANGER,
		"DroneChaseOwner"
	},
};



Task_t	tlDroneStrafe[] =
{
	{ TASK_WAIT,					(float)0.2					},
	{ TASK_GET_PATH_TO_ENEMY,		(float)128					},
	{ TASK_WAIT_FOR_MOVEMENT,		(float)0					},
	{ TASK_WAIT,					(float)1					},
};

Schedule_t	slDroneStrafe[] =
{
	{
		tlDroneStrafe,
		bits_COND_NEW_ENEMY,
		0,
		"DroneStrafe"
	},
};


Task_t	tlDroneTakeCover[] =
{
	{ TASK_WAIT,					(float)0.2					},
	{ TASK_FIND_COVER_FROM_ENEMY,	(float)0					},
	{ TASK_WAIT_FOR_MOVEMENT,		(float)0					},
	{ TASK_WAIT,					(float)1					},
};

Schedule_t	slDroneTakeCover[] =
{
	{
		tlDroneTakeCover,
		bits_COND_NEW_ENEMY,
		0,
		"DroneTakeCover"
	},
};


Task_t	tlDroneFail[] =
{
	{ TASK_STOP_MOVING,			0				},
	{ TASK_SET_ACTIVITY,		(float)ACT_IDLE },
	//	{ TASK_WAIT,				(float)2		},
		{ TASK_FACE_IDEAL,			(float)0		}, // diffusion - FIXME this helped, when the flying monster gets hit from nowhere he turns to face the attacker
		{ TASK_WAIT_PVS,			(float)0		},
};

Schedule_t	slDroneFail[] =
{
	{
		tlDroneFail,
		0,
		0,
		"DroneFail"
	},
};

// diffusion - tactical combat: pick a position, fly there, hover for a moment, repeat
Task_t tlDroneCombatMove[] =
{
	{ TASK_DRONE_PICK_POSITION, (float)0 },
	{ TASK_WAIT_FOR_MOVEMENT, (float)0 },
	{ TASK_DRONE_HOVER, (float)0 },
};

Schedule_t slDroneCombatMove[] =
{
	{
		tlDroneCombatMove,
		bits_COND_NEW_ENEMY |
		bits_COND_ENEMY_DEAD |
		bits_COND_ENEMY_OCCLUDED,
		0,
		"DroneCombatMove"
	},
};

// diffusion - tactical chase: stops as soon as the drone can shoot, then the combat movement takes over
Task_t tlDroneChaseTactical[] =
{
	{ TASK_GET_PATH_TO_ENEMY, (float)300 },
	{ TASK_WAIT_FOR_MOVEMENT, (float)0 },
};

Schedule_t slDroneChaseTactical[] =
{
	{
		tlDroneChaseTactical,
		bits_COND_NEW_ENEMY |
		bits_COND_TASK_FAILED |
		bits_COND_CAN_RANGE_ATTACK1,
		0,
		"DroneChaseTactical"
	},
};

DEFINE_CUSTOM_SCHEDULES( CDrone )
{
	slDroneChaseEnemy,
	slDroneStrafe,
	slDroneTakeCover,
	slDroneFail,
	slDroneChaseOwner,
	slDroneCombatMove,
	slDroneChaseTactical,
};

IMPLEMENT_CUSTOM_SCHEDULES( CDrone, CSquadMonster );

bool CDrone::DroneEvadeEnabled( void )
{
	return GetEvadeTuning()->bEnabled;
}

int	CDrone::Classify( void )
{
	return m_iClass ? m_iClass : 14; // Faction A
}

//=========================================================
// SetYawSpeed - allows each sequence to have a different
// turn rate associated with it.
//=========================================================
void CDrone::SetYawSpeed( void )
{
	pev->yaw_speed = 120;
}

int CDrone::ObjectCaps( void )
{
	int flags = 0;

	if( FClassnameIs( pev, "_playerdrone" ) )
		flags = FCAP_IMPULSE_USE;

	return (BaseClass::ObjectCaps()) | flags;
}

void CDrone::Spawn()
{
	Precache();

	if( pev->model )
		SET_MODEL( ENT( pev ), STRING( pev->model ) ); //LRC
	else
		SET_MODEL( ENT( pev ), "models/npc/drone_security.mdl" );

	UTIL_SetSize( this, Vector( -16, -16, 0 ), Vector( 16, 16, 32 ) );

	if( FClassnameIs( pev, "_playerdrone" ) )
		SetFlag( F_PLAYER_DRONE );

	if( IsRocketDrone )
	{
		pev->body = 1;
		NextRocketAttack = 0;
		m_iCounter = 3; // loaded rockets
		if( !pev->rendercolor || (pev->rendercolor == g_vecZero) )
			pev->rendercolor = Vector( 25, 25, 25 );
	}

	pev->solid = SOLID_SLIDEBOX;
	pev->movetype = MOVETYPE_FLY;
	pev->flags |= FL_FLY;
	m_bloodColor = DONT_BLEED;
	if( !pev->health )
	{
		pev->health = 75;
		if( IsRocketDrone )
			pev->health = g_DroneRocketHealth[g_iSkillLevel];
	}
	pev->max_health = pev->health;
	pev->view_ofs = Vector( 0, 0, 6 );// position of the eyes relative to monster's origin.
	m_flFieldOfView = VIEW_FIELD_WIDE;// indicates the width of this monster's forward view cone ( as a dotproduct result )
	if( FClassnameIs( pev, "_playerdrone" ) )
		m_flFieldOfView = VIEW_FIELD_FULL;
	m_MonsterState = MONSTERSTATE_NONE;

	AlienEye = CSprite::SpriteCreate( ALIEN_EYE, GetAbsOrigin(), TRUE );
	if( AlienEye )
	{
		CSprite *pSpr = (CSprite *)(CBaseEntity *)AlienEye;
		pSpr->SetAttachment( edict(), 7 );  // attachment sets in order starting from 0 in mdl file
		pSpr->SetScale( 0.1 );
		if( FClassnameIs( pev, "_playerdrone" ) )
		{
			pSpr->SetTransparency( kRenderTransAdd, 0, 255, 0, 100, 0 );
			pev->skin = 1;
		}
		else
			pSpr->SetTransparency( kRenderTransAdd, 255, 0, 0, 150, 0 );
		pSpr->SetFadeDistance( 1000 );
	}

	EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_spawn.wav", 0.5, ATTN_NORM );

	CriticalDamage = false; // didn't say "critical damage" yet

	if( HasFlag( F_PLAYER_DRONE ) )
	{
		// UNDONE only player drone for now. it follows the grunts too but it's very buggy
		// ...is it really needed though?
		m_hOwner = Instance( pev->owner );
		m_hTargetEnt = m_hOwner;

		// tell player that I'm here
		CBaseEntity *pOwner = CBaseEntity::Instance( pev->owner );
		CBasePlayer *pPlayer = NULL;
		if( pOwner && pOwner->IsPlayer() )
		{
			pPlayer = (CBasePlayer *)pOwner;
			pPlayer->DroneDeployed = true;
		}

		SpawnTime = gpGlobals->time + 5;
		SetFlag( F_ENTITY_BUSY ); // drone can't be grabbed back right now.
		ObjectCaps(); // refresh just in case
	}

	// smoke effect for npc drones only
	pev->iuser3 = 0; // will be set to -672 when hp is low, to enable smoke effect on client
	pev->vuser1.z = 10; // offset for smoke effect

	SetFlag( F_METAL_MONSTER );

	m_afCapability |= bits_CAP_SQUAD;

	MonsterInit();

	m_afCapability &= ~bits_CAP_CANSEEFLASHLIGHT;

	snd_pitch = 100;
	AlertSoundTime = 0;
	Remember( bits_MEMORY_FLINCHED ); // !!! don't flinch

	InitEvasion();
}

//=========================================================
// Precache - precaches all resources this monster needs
//=========================================================
void CDrone::Precache()
{
	if( FClassnameIs( pev, "monster_security_heavydrone" ) )
		IsRocketDrone = true;

	if( pev->model )
		PRECACHE_MODEL( (char *)STRING( pev->model ) ); //LRC
	else
		PRECACHE_MODEL( "models/npc/drone_security.mdl" );

	PRECACHE_SOUND( "buttons/spark1.wav" );
	PRECACHE_SOUND( "buttons/spark2.wav" );
	PRECACHE_SOUND( "buttons/spark3.wav" );
	PRECACHE_SOUND( "buttons/spark4.wav" );
	PRECACHE_SOUND( "buttons/spark5.wav" );
	PRECACHE_SOUND( "buttons/spark6.wav" );

	PRECACHE_SOUND( "drone/drone_running.wav" );

	PRECACHE_SOUND( "drone/drone_hit1.wav" );
	PRECACHE_SOUND( "drone/drone_hit2.wav" );
	PRECACHE_SOUND( "drone/drone_hit3.wav" );
	PRECACHE_SOUND( "drone/drone_hit4.wav" );
	PRECACHE_SOUND( "drone/drone_hit5.wav" );

	PRECACHE_SOUND( "drone/drone_alert1.wav" );
	PRECACHE_SOUND( "drone/drone_alert2.wav" );
	PRECACHE_SOUND( "drone/drone_alert3.wav" );

	PRECACHE_SOUND( "drone/drone_damage.wav" );
	PRECACHE_SOUND( "drone/drone_spawn.wav" );

	PRECACHE_SOUND( "drone/drone_shoot1.wav" );
	PRECACHE_SOUND( "drone/drone_shoot2.wav" );
	PRECACHE_SOUND( "drone/drone_shoot3.wav" );
	PRECACHE_SOUND( "drone/drone_shoot1_d.wav" );
	PRECACHE_SOUND( "drone/drone_shoot2_d.wav" );
	PRECACHE_SOUND( "drone/drone_shoot3_d.wav" );
	PRECACHE_SOUND( "drone/drone_emptyclip.wav" );

	PRECACHE_MODEL( ALIEN_EYE );

	SpriteExplosion = PRECACHE_MODEL( "sprites/white.spr" );

	if( IsRocketDrone )
		UTIL_PrecacheOther( "drone_rocket" );
}

void CDrone::HandleAnimEvent( MonsterEvent_t *pEvent )
{
	switch( pEvent->event )
	{
	case CONTROLLER_AE_HEAD_OPEN:
	case CONTROLLER_AE_BALL_SHOOT:
	case CONTROLLER_AE_SMALL_SHOOT:
		m_flShootTime = gpGlobals->time;
		m_flShootEnd = m_flShootTime + RANDOM_FLOAT( 1.5, 2.5 );//atoi( pEvent->options ) / 15.0;
	case CONTROLLER_AE_POWERUP_FULL:
	case CONTROLLER_AE_POWERUP_HALF:
		break;
	default:
		CBaseMonster::HandleAnimEvent( pEvent );
		break;
	}
}

void CDrone::PrescheduleThink( void )
{
	if( InSquad() && m_hEnemy )
	{
		if( HasConditions( bits_COND_SEE_ENEMY ) )
			MySquadLeader()->m_flLastEnemySightTime = gpGlobals->time; // update the squad's last enemy sighting time.
		else
		{
			if( gpGlobals->time - MySquadLeader()->m_flLastEnemySightTime > 5 )
				MySquadLeader()->m_fEnemyEluded = TRUE; // been a while since we've seen the enemy
		}
	}
}

Schedule_t *CDrone::GetSchedule( void )
{
	if( HasFlag( F_PLAYER_CONTROL ) )
	{
		if( m_MonsterState != MONSTERSTATE_IDLE )
			m_MonsterState = MONSTERSTATE_IDLE;
		return 0;
	}

	switch( m_MonsterState )
	{
	case MONSTERSTATE_ALERT:
		// there's no flinch so face the attacker
		if( HasConditions( bits_COND_LIGHT_DAMAGE | bits_COND_HEAVY_DAMAGE ) && fabs( FlYawDiff() ) >= (1.0 - m_flFieldOfView) * 60 )
			return GetScheduleOfType( SCHED_ALERT_FACE );
		break;
	case MONSTERSTATE_COMBAT:
	{
		// dead enemy
		if( HasConditions( bits_COND_ENEMY_DEAD | bits_COND_ENEMY_LOST ) )
		{
			// call base class, all code to handle dead enemies is centralized there.
			return CSquadMonster::GetSchedule();
		}
	}
	break;
	default:
		break;
	}

	return CSquadMonster::GetSchedule();
}

void CDrone::SetActivity( Activity NewActivity )
{
	CBaseMonster::SetActivity( NewActivity );

	switch( m_Activity )
	{
	case ACT_WALK:
		m_flGroundSpeed = 100;
		break;
	default:
		m_flGroundSpeed = 100;
		break;
	}
}

void CDrone::Stop( void )
{
	m_IdealActivity = GetStoppedActivity();
	m_velocity = g_vecZero; // diffusion - reset velocity value if stopped
}


#define DIST_TO_CHECK	200
void CDrone::Move( float flInterval )
{
	flInterval = gpGlobals->frametime * 0.35f; // diffusion - constant, because monsters are thinking every frame

	float		flWaypointDist;
	float		flCheckDist;
	float		flDist;// how far the lookahead check got before hitting an object.
	float		flMoveDist;
	Vector		vecDir;
	Vector		vecApex;
	CBaseEntity *pTargetEnt;

	if( HasFlag( F_PLAYER_CONTROL ) )
	{
		TaskFail();
		return;
	}

	// diffusion - an evasive dash is in progress, RunEvasion() moves the drone directly.
	// The route stays as it is, the drone continues following it from the new position after the dash.
	if( m_flEvadeEnd > gpGlobals->time )
		return;

	// Don't move if no valid route
	if( FRouteClear() )
	{
		ALERT( at_aiconsole, "Tried to move with no route!\n" );
		TaskFail();
		return;
	}

	if( m_flMoveWaitFinished > gpGlobals->time )
		return;

	// Debug, test movement code
#if 0
//	if ( CVAR_GET_FLOAT("stopmove" ) != 0 )
	{
		if( m_movementGoal == MOVEGOAL_ENEMY )
			RouteSimplify( m_hEnemy );
		else
			RouteSimplify( m_hTargetEnt );
		FRefreshRoute();
		return;
	}
#else
// Debug, draw the route
	DrawRoute( pev, m_Route, m_iRouteIndex, 0, 0, 255 );
#endif

	// if the monster is moving directly towards an entity (enemy for instance), we'll set this pointer
	// to that entity for the CheckLocalMove and Triangulate functions.
	pTargetEnt = NULL;

	if( m_flGroundSpeed == 0 )
	{
		m_flGroundSpeed = 100;
		// TaskFail( );
		// return;
	}

	flMoveDist = m_flGroundSpeed * flInterval;

	do
	{
		// local move to waypoint.
		vecDir = (m_Route[m_iRouteIndex].vecLocation - GetAbsOrigin()).Normalize();
		flWaypointDist = (m_Route[m_iRouteIndex].vecLocation - GetAbsOrigin()).Length();

		// MakeIdealYaw ( m_Route[ m_iRouteIndex ].vecLocation );
		// ChangeYaw ( pev->yaw_speed );

		// if the waypoint is closer than CheckDist, CheckDist is the dist to waypoint
		if( flWaypointDist < DIST_TO_CHECK )
		{
			flCheckDist = flWaypointDist;
		}
		else
		{
			flCheckDist = DIST_TO_CHECK;
		}

		if( (m_Route[m_iRouteIndex].iType & (~bits_MF_NOT_TO_MASK)) == bits_MF_TO_ENEMY )
		{
			// only on a PURE move to enemy ( i.e., ONLY MF_TO_ENEMY set, not MF_TO_ENEMY and DETOUR )
			pTargetEnt = m_hEnemy;
		}
		else if( (m_Route[m_iRouteIndex].iType & ~bits_MF_NOT_TO_MASK) == bits_MF_TO_TARGETENT )
		{
			pTargetEnt = m_hTargetEnt;
		}

		// !!!BUGBUG - CheckDist should be derived from ground speed.
		// If this fails, it should be because of some dynamic entity blocking this guy.
		// We've already checked this path, so we should wait and time out if the entity doesn't move
		flDist = 0;
		if( CheckLocalMove( GetAbsOrigin(), GetAbsOrigin() + vecDir * flCheckDist, pTargetEnt, &flDist ) != LOCALMOVE_VALID )
		{
			CBaseEntity *pBlocker;

			// Can't move, stop
			Stop();
			// Blocking entity is in global trace_ent
			pBlocker = CBaseEntity::Instance( gpGlobals->trace_ent );
			if( pBlocker )
			{
				DispatchBlocked( edict(), pBlocker->edict() );
			}
			if( pBlocker && m_moveWaitTime > 0 && pBlocker->IsMoving() && !pBlocker->IsPlayer() && (gpGlobals->time - m_flMoveWaitFinished) > 3.0 )
			{
				// Can we still move toward our target?
				if( flDist < m_flGroundSpeed )
				{
					// Wait for a second
					m_flMoveWaitFinished = gpGlobals->time + m_moveWaitTime;
					//				ALERT( at_aiconsole, "Move %s!!!\n", STRING( pBlocker->pev->classname ) );
					return;
				}
			}
			else
			{
				// try to triangulate around whatever is in the way.
				if( FTriangulate( GetAbsOrigin(), m_Route[m_iRouteIndex].vecLocation, flDist, pTargetEnt, &vecApex ) )
				{
					InsertWaypoint( vecApex, bits_MF_TO_DETOUR );
					RouteSimplify( pTargetEnt );
				}
				else
				{
					ALERT( at_aiconsole, "Couldn't Triangulate\n" );
					Stop();
					if( m_moveWaitTime > 0 )
					{
						FRefreshRoute();
						m_flMoveWaitFinished = gpGlobals->time + m_moveWaitTime * 0.5;
					}
					else
					{
						TaskFail();
						ALERT( at_aiconsole, "Failed to move!\n" );
						//ALERT( at_aiconsole, "%f, %f, %f\n", GetAbsOrigin().z, (GetAbsOrigin() + (vecDir * flCheckDist)).z, m_Route[m_iRouteIndex].vecLocation.z );
					}
					return;
				}
			}
		}

		// UNDONE: this is a hack to quit moving farther than it has looked ahead.
		if( flCheckDist < flMoveDist )
		{
			MoveExecute( pTargetEnt, vecDir, flCheckDist / m_flGroundSpeed );

			// ALERT( at_console, "%.02f\n", flInterval );
			AdvanceRoute( flWaypointDist );
			flMoveDist -= flCheckDist;
		}
		else
		{
			MoveExecute( pTargetEnt, vecDir, flMoveDist / m_flGroundSpeed );

			if( ShouldAdvanceRoute( flWaypointDist - flMoveDist ) )
			{
				AdvanceRoute( flWaypointDist );
			}
			flMoveDist = 0;
		}

		if( MovementIsComplete() )
		{
			Stop();
			RouteClear();
			break;
		}
	} while( flMoveDist > 0 && flCheckDist > 0 );

	// cut corner?
	if( flWaypointDist < 128 )
	{
		if( m_movementGoal == MOVEGOAL_ENEMY )
			RouteSimplify( m_hEnemy );
		else
			RouteSimplify( m_hTargetEnt );
		FRefreshRoute();

		if( m_flGroundSpeed > 100 )
			m_flGroundSpeed -= 40;
	}
	else
	{
		if( m_flGroundSpeed < 400 )
			m_flGroundSpeed += 10;
	}
}

int CDrone::LookupFloat( void )
{
	if( m_velocity.Length() < 32.0 )
		return LookupSequence( "up" );

	UTIL_MakeAimVectors( GetAbsAngles() );
	float x = DotProduct( gpGlobals->v_forward, m_velocity );
	float y = DotProduct( gpGlobals->v_right, m_velocity );
	float z = DotProduct( gpGlobals->v_up, m_velocity );

	if( fabs( x ) > fabs( y ) && fabs( x ) > fabs( z ) )
	{
		if( x > 0 )
			return LookupSequence( "forward" );
		else
			return LookupSequence( "backward" );
	}
	else if( fabs( y ) > fabs( z ) )
	{
		if( y > 0 )
			return LookupSequence( "right" );
		else
			return LookupSequence( "left" );
	}
	else
	{
		if( z > 0 )
			return LookupSequence( "up" );
		else
			return LookupSequence( "down" );
	}
}

BOOL CDrone::ShouldAdvanceRoute( float flWaypointDist )
{
	if( flWaypointDist <= 32 )
		return TRUE;

	return FALSE;
}

int CDrone::CheckLocalMove( const Vector &vecStart, const Vector &vecEnd, CBaseEntity *pTarget, float *pflDist )
{
	if( HasFlag( F_PLAYER_CONTROL ) )
		return LOCALMOVE_INVALID;

	TraceResult tr;

	UTIL_TraceHull( vecStart + Vector( 0, 0, 32 ), vecEnd + Vector( 0, 0, 32 ), dont_ignore_monsters, large_hull, edict(), &tr );

	// ALERT( at_console, "%.0f %.0f %.0f : ", vecStart.x, vecStart.y, vecStart.z );
	// ALERT( at_console, "%.0f %.0f %.0f\n", vecEnd.x, vecEnd.y, vecEnd.z );

	if( pflDist )
	{
		*pflDist = ((tr.vecEndPos - Vector( 0, 0, 32 )) - vecStart).Length();// get the distance.
	}

	// ALERT( at_console, "check %d %d %f\n", tr.fStartSolid, tr.fAllSolid, tr.flFraction );
	if( tr.fStartSolid || tr.flFraction < 1.0 )
	{
		if( pTarget && pTarget->edict() == gpGlobals->trace_ent )
			return LOCALMOVE_VALID;
		return LOCALMOVE_INVALID;
	}

	return LOCALMOVE_VALID;
}

void CDrone::MoveExecute( CBaseEntity *pTargetEnt, const Vector &vecDir, float flInterval )
{
	if( HasFlag( F_PLAYER_CONTROL ) )
		return;

	if( m_IdealActivity != m_movementActivity )
		m_IdealActivity = m_movementActivity;

	flInterval = gpGlobals->frametime * 0.35f; // diffusion - constant, because monsters are thinking every frame

	// ALERT( at_console, "move %.4f %.4f %.4f : %f\n", vecDir.x, vecDir.y, vecDir.z, flInterval );

	// float flTotal = m_flGroundSpeed * pev->framerate * flInterval;
	// UTIL_MoveToOrigin ( ENT(pev), m_Route[ m_iRouteIndex ].vecLocation, flTotal, MOVE_STRAFE );

	m_velocity = m_velocity * 0.8 + m_flGroundSpeed * vecDir * 0.2;

	UTIL_MoveToOrigin( ENT( pev ), GetAbsOrigin() + m_velocity, m_velocity.Length() * flInterval, MOVE_STRAFE );

	// g-cont. see code of engine function SV_MoveStep for details
	SetAbsOrigin( pev->origin );
}

//=========================================================
//=========================================================
Schedule_t *CDrone::GetScheduleOfType( int Type )
{
	if( HasFlag( F_PLAYER_CONTROL ) )
		return 0;

	// ALERT( at_console, "%d\n", m_iFrustration );
	switch( Type )
	{
	case SCHED_CHASE_ENEMY:
		if( UseTactics() )
			return slDroneChaseTactical;
		return slDroneChaseEnemy;
	case SCHED_CHASE_OWNER:
		return slDroneChaseOwner;
	case SCHED_RANGE_ATTACK1:
		if( UseTactics() )
			return slDroneCombatMove;
		return slDroneStrafe;
	case SCHED_RANGE_ATTACK2:
	case SCHED_MELEE_ATTACK1:
	case SCHED_MELEE_ATTACK2:
	case SCHED_TAKE_COVER_FROM_ENEMY:
		return slDroneTakeCover;
	case SCHED_FAIL:
		return slDroneFail;
	}

	return CSquadMonster::GetScheduleOfType( Type );
}

void CDrone::RunAI( void )
{
	if( HasFlag( F_PLAYER_DRONE ) && (pev->waterlevel > 0) )
	{
		// retrieve the drone instantly on water contact
		Use( NULL, NULL, USE_TOGGLE, 0 );
		return;
	}

	if( AlienEye ) // diffusion - !!! the origin is not being updated, have to do this, otherwise distance culling issues
		AlienEye->pev->origin = pev->origin;

	if( HasFlag( F_PLAYER_DRONE ) )
	{
		if( gpGlobals->time > SpawnTime )
			RemoveFlag( F_ENTITY_BUSY );
	}

	if( IsAlive() && (pev->health <= pev->max_health * 0.4f) )
	{
		if( gpGlobals->time > LastSparkTime )
		{
			Vector vecSparkOrigin = GetAbsOrigin();
			// setting location of the spark roughly in the center of model
			vecSparkOrigin.y -= 16;
			vecSparkOrigin.x -= 16;

			UTIL_DoSpark( pev, vecSparkOrigin );
			LastSparkTime = gpGlobals->time + RANDOM_FLOAT( 0.5, 2.5 );
		}
	}

	Vector velocity = GetAbsVelocity();

	// diffusion - don't update the sound if killed or being removed.
	if( (pev->deadflag == DEAD_NO) && !(pev->flags & FL_KILLME) )
	{
		float new_pitch = 100;
		if( m_iSoundState == 0 )
			m_iSoundState = SND_CHANGE_PITCH; // hack for going through level transitions
		else
		{
			if( HasFlag( F_PLAYER_CONTROL ) )
				new_pitch = 90 + velocity.Length() * 0.07;
			else
				new_pitch = 90 + m_velocity.Length() * 0.07;

			if( velocity.z < 0.01f ) // descending
				new_pitch += velocity.z * 0.1f;

			new_pitch = bound( 60, new_pitch, 115 );

			if( !snd_pitch ) // saverestore issue
				snd_pitch = new_pitch;
			else
				snd_pitch = UTIL_Approach( new_pitch, snd_pitch, 300 * gpGlobals->frametime );

			EMIT_SOUND_DYN( edict(), CHAN_STATIC, "drone/drone_running.wav", 0.5, 1.5, SND_CHANGE_PITCH | SND_CHANGE_VOL, snd_pitch ); //0.5 volume, 1.5 radius
		}
	}

	if( HasFlag( F_PLAYER_CONTROL ) )
	{
		sndrestart = true;
		ResetEvasion(); // AI resumes from a blank state when the player lets go of the controls
		return;
	}

	if( sndrestart )
	{
		// diffusion - PVS issues
		// when we let go of controls and the drone was outside of player's PVS,
		// the sound of the drone was being played near the player,
		// until the drone would appear in the PVS again.
		STOP_SOUND( edict(), CHAN_STATIC, "drone/drone_running.wav" );
		sndrestart = false;
	}

	// diffusion - could be pushed by trigger but never slows down after, fix?
	if( !HasFlag( F_PLAYER_CONTROL ) )
	{
		if( pev->velocity.Length() > 0.1 )
			pev->velocity *= 0.8;
		else
			pev->velocity = g_vecZero;
	}

	CheckIncomingFire();
	CheckIncomingProjectiles();
	RunEvasion();

	CSquadMonster::RunAI();
}

void CDrone::StartTask( Task_t *pTask )
{
	if( HasFlag( F_PLAYER_CONTROL ) )
		return;

	switch( pTask->iTask )
	{
	case TASK_RANGE_ATTACK1:
		CSquadMonster::StartTask( pTask );
		break;
	case TASK_GET_PATH_TO_ENEMY_LKP:
	{
		if( BuildNearestRoute( m_vecEnemyLKP, pev->view_ofs, pTask->flData, (m_vecEnemyLKP - GetAbsOrigin()).Length() + 1024 ) )
		{
			TaskComplete();
		}
		else
		{
			// no way to get there =(
			ALERT( at_aiconsole, "GetPathToEnemyLKP failed!!\n" );
			TaskFail();
		}
		break;
	}
	case TASK_GET_PATH_TO_ENEMY:
	{
		CBaseEntity *pEnemy = m_hEnemy;

		if( pEnemy == NULL )
		{
			TaskFail();
			return;
		}

		if( BuildNearestRoute( pEnemy->GetAbsOrigin(), pEnemy->pev->view_ofs, pTask->flData, (pEnemy->GetAbsOrigin() - GetAbsOrigin()).Length() + 1024 ) )
		{
			TaskComplete();
		}
		else
		{
			// no way to get there =(
			ALERT( at_aiconsole, "GetPathToEnemy failed!!\n" );
			TaskFail();
		}
		break;
	}
	case TASK_DRONE_PICK_POSITION:
	{
		// if nothing suitable is found, or the route can't be built, the drone just hovers and tries again
		// after the pause. It must not fail here, otherwise GetSchedule would pick the same schedule every frame.
		RouteClear();

		Vector vecPos;
		if( PickCombatPosition( vecPos ) )
		{
			m_vecMoveGoal = vecPos;
			if( !BuildRoute( vecPos, bits_MF_TO_LOCATION, NULL ) )
				RouteClear();
		}

		TaskComplete();
		break;
	}
	case TASK_DRONE_HOVER:
	{
		const DroneTacticalTuning_t *tt = GetTacticalTuning();
		float flHover = tt ? RANDOM_FLOAT( tt->flHoverMin, tt->flHoverMax ) : 0.5f;
		m_flWaitFinished = gpGlobals->time + flHover * DesperationFactor();
		break;
	}
	default:
		CSquadMonster::StartTask( pTask );
		break;
	}
}

void CDrone::RunTask( Task_t *pTask )
{
	if( HasFlag( F_PLAYER_CONTROL ) )
	{
		if( m_bInCombat )
			m_bInCombat = false;

		return;
	}

	if( m_flShootEnd > gpGlobals->time )
	{
		while( m_flShootTime < m_flShootEnd && m_flShootTime < gpGlobals->time )
		{
			if( m_hEnemy && m_hEnemy->IsAlive() )
			{
				Vector vecShootOrigin = GetGunPosition();
				Vector vecShootDir = ShootAtEnemy( vecShootOrigin );
				UTIL_MakeVectors( GetAbsAngles() );

				if( IsRocketDrone && gpGlobals->time > NextRocketAttack )
				{
					Vector rocket_ang = UTIL_VecToAngles( vecShootDir );
					CBaseMonster *pRocket = (CBaseMonster *)Create( "drone_rocket", vecShootOrigin, rocket_ang, edict() );
					if( pRocket )
					{
						MESSAGE_BEGIN( MSG_PVS, gmsgTempEnt, vecShootOrigin );
						WRITE_BYTE( TE_DLIGHT );
						WRITE_COORD( vecShootOrigin.x );		// origin
						WRITE_COORD( vecShootOrigin.y );
						WRITE_COORD( vecShootOrigin.z );
						WRITE_BYTE( 15 );	// radius
						WRITE_BYTE( 255 );	// R
						WRITE_BYTE( 255 );	// G
						WRITE_BYTE( 180 );	// B
						WRITE_BYTE( 0 );	// life * 10
						WRITE_BYTE( 0 ); // decay
						WRITE_BYTE( 125 ); // brightness
						WRITE_BYTE( 0 ); // shadows
						MESSAGE_END();

						m_iCounter--; // at max 3 rockets
						if( m_iCounter <= 0 )
						{
							m_iCounter = 3;
							NextRocketAttack = gpGlobals->time + 8;
							m_flShootTime = m_flShootEnd + 999; // make it stop and go into reload mode (use bullets)
						}
					}
					m_flShootTime += 0.75;
				}
				else if( HasFlag( F_PLAYER_DRONE ) )
				{
					// can I shoot?
					bool DroneCanShoot = true;
					CBaseEntity *pOwner = CBaseEntity::Instance( pev->owner );
					CBasePlayer *pPlayer = NULL;
					if( pOwner && pOwner->IsPlayer() )
					{
						pPlayer = (CBasePlayer *)pOwner;
						DroneCanShoot = !pPlayer->LoudWeaponsRestricted;
					}

					if( DroneCanShoot )
					{
						if( m_iCounter > 0 )
						{
							FireBullets( 1, vecShootOrigin, vecShootDir, VECTOR_CONE_3DEGREES, 4096, BULLET_MONSTER_MP5, 1, DMG_WPN_DRONE_MONST );

							m_iCounter--; // player's drone keeps track of bullets

							PlayClientSound( this, 253 );

							pev->effects |= EF_MUZZLEFLASH;

							Vector	vecShellVelocity = pev->velocity
								+ gpGlobals->v_right * RANDOM_FLOAT( 50, 70 )
								+ gpGlobals->v_up * RANDOM_FLOAT( 100, 150 )
								+ gpGlobals->v_forward * 25;

							Vector ShellPos = GetAbsOrigin();
							ShellPos.z += 30;
							EjectBrass( ShellPos
								+ gpGlobals->v_up * -(RANDOM_LONG( 10, 15 ))
								+ gpGlobals->v_forward * RANDOM_LONG( 15, 25 )
								+ gpGlobals->v_right * RANDOM_LONG( 2, 6 ), vecShellVelocity,
								pev->angles.y, SHELL_9MM, TE_BOUNCE_SHELL );

							MESSAGE_BEGIN( MSG_PVS, gmsgTempEnt, vecShootOrigin );
							WRITE_BYTE( TE_DLIGHT );
							WRITE_COORD( vecShootOrigin.x );		// origin
							WRITE_COORD( vecShootOrigin.y );
							WRITE_COORD( vecShootOrigin.z );
							WRITE_BYTE( 15 );	// radius
							WRITE_BYTE( 255 );	// R
							WRITE_BYTE( 255 );	// G
							WRITE_BYTE( 180 );	// B
							WRITE_BYTE( 0 );	// life * 10
							WRITE_BYTE( 0 ); // decay
							WRITE_BYTE( 125 ); // brightness
							WRITE_BYTE( 0 ); // shadows
							MESSAGE_END();
						}
						else
						{
							// EMIT_SOUND( edict(), CHAN_WEAPON, "drone/drone_emptyclip.wav", 1, ATTN_NORM );
							// retrieve the drone instead, if ammo is out...
							if( pPlayer )
							{
								// "retrieve" the drone (give the new one, technically)
								pPlayer->DroneHealth = pev->health;
								pPlayer->DroneAmmo = 0;
								pPlayer->DroneDeployed = false;
								pPlayer->GiveAmmo( 1, g_WpnAmmo[WEAPON_DRONE], 1 );
								DontThink();
								m_bInCombat = FALSE;
								UTIL_Remove( this );
								return;
							}
						}
					}

					m_flShootTime += 0.1f;
				}
				else
				{
					if( !HasConditions( bits_COND_ENEMY_OCCLUDED ) )
					{
						FireBullets( 1, vecShootOrigin, vecShootDir, VECTOR_CONE_3DEGREES, 4096, BULLET_MONSTER_MP5, 1, g_DroneDmg[g_iSkillLevel] );

						PlayClientSound( this, 253 );

						pev->effects |= EF_MUZZLEFLASH;

						Vector	vecShellVelocity = pev->velocity
							+ gpGlobals->v_right * RANDOM_FLOAT( 50, 70 )
							+ gpGlobals->v_up * RANDOM_FLOAT( 100, 150 )
							+ gpGlobals->v_forward * 25;

						Vector ShellPos = GetAbsOrigin();
						ShellPos.z += 30;
						EjectBrass( ShellPos
							+ gpGlobals->v_up * -(RANDOM_LONG( 10, 15 ))
							+ gpGlobals->v_forward * RANDOM_LONG( 15, 25 )
							+ gpGlobals->v_right * RANDOM_LONG( 2, 6 ), vecShellVelocity,
							pev->angles.y, SHELL_9MM, TE_BOUNCE_SHELL );

						MESSAGE_BEGIN( MSG_PVS, gmsgTempEnt, vecShootOrigin );
						WRITE_BYTE( TE_DLIGHT );
						WRITE_COORD( vecShootOrigin.x );		// origin
						WRITE_COORD( vecShootOrigin.y );
						WRITE_COORD( vecShootOrigin.z );
						WRITE_BYTE( 15 );	// radius
						WRITE_BYTE( 255 );	// R
						WRITE_BYTE( 255 );	// G
						WRITE_BYTE( 180 );	// B
						WRITE_BYTE( 0 );	// life * 10
						WRITE_BYTE( 0 ); // decay
						WRITE_BYTE( 125 ); // brightness
						WRITE_BYTE( 0 ); // shadows
						MESSAGE_END();
					}

					m_flShootTime += 0.1f;
				}
			}
			else
				m_flShootTime += 0.5f;
		}

		if( m_flShootTime > m_flShootEnd )
			m_bInCombat = false;
	}

	switch( pTask->iTask )
	{
	case TASK_WAIT_FOR_MOVEMENT:
	case TASK_WAIT:
	case TASK_WAIT_FACE_ENEMY:
	case TASK_WAIT_PVS:
	case TASK_DRONE_HOVER:
		if( m_hEnemy )
		{
			MakeIdealYaw( m_vecEnemyLKP );
			ChangeYaw( pev->yaw_speed );
		}
		else if( m_hTargetEnt ) // diffusion - look to my scripted_sequence
		{
			MakeIdealYaw( m_hTargetEnt->GetAbsOrigin() );
			ChangeYaw( 20 );// pev->yaw_speed // turn slowly. !!!this must be a editable value.
		}

		if( m_fSequenceFinished )
			m_bInCombat = false;

		// diffusion - end of the pause between two moves. Also cut it short if the enemy rushes in
		if( pTask->iTask == TASK_DRONE_HOVER )
		{
			if( gpGlobals->time >= m_flWaitFinished || !m_hEnemy || EnemyTooClose() )
				TaskComplete();
		}

		CSquadMonster::RunTask( pTask );

		if( !m_bInCombat )
		{
			if( HasConditions( bits_COND_CAN_RANGE_ATTACK1 ) )
			{
				pev->sequence = LookupActivity( ACT_RANGE_ATTACK1 );
				pev->frame = 0;
				ResetSequenceInfo();
				m_bInCombat = true;
			}
			else if( HasConditions( bits_COND_CAN_RANGE_ATTACK2 ) )
			{
				pev->sequence = LookupActivity( ACT_RANGE_ATTACK2 );
				pev->frame = 0;
				ResetSequenceInfo();
				m_bInCombat = true;
			}
			else
			{
				int iFloat = LookupFloat();
				if( m_fSequenceFinished || iFloat != pev->sequence )
				{
					pev->sequence = iFloat;
					pev->frame = 0;
					ResetSequenceInfo();
				}
			}
		}
		break;
	case TASK_MOVE_TO_TARGET_RANGE: // diffusion - only for player's drone
	{
		if( !HasFlag( F_PLAYER_DRONE ) )
		{
			CSquadMonster::RunTask( pTask );
			break;
		}

		if( !m_hTargetEnt )
			TaskFail();
		else
		{
			float distance = (m_vecMoveGoal - GetLocalOrigin()).Length2D();
			// Re-evaluate when you think you're finished, or the target has moved too far
			if( (distance < pTask->flData) || (m_vecMoveGoal - m_hTargetEnt->GetAbsOrigin()).Length() > pTask->flData * 0.5 )
			{
				m_vecMoveGoal = m_hTargetEnt->GetAbsOrigin();
				distance = (m_vecMoveGoal - GetLocalOrigin()).Length2D();
				FRefreshRoute();
			}

			// look at player
			if( (m_MonsterState == MONSTERSTATE_IDLE) || (m_MonsterState == MONSTERSTATE_ALERT) )
			{
				MakeIdealYaw( m_hTargetEnt->GetAbsOrigin() );
				ChangeYaw( 40 );// pev->yaw_speed // turn slowly. !!!this must be a editable value.
			}
			else
			{
				if( m_hEnemy )
				{
					MakeIdealYaw( m_hEnemy->GetAbsOrigin() );
					ChangeYaw( 50 );
				}
			}

			// Set the appropriate activity based on an overlapping range
			// overlap the range to prevent oscillation
			if( distance < pTask->flData )
			{
				TaskComplete();
				Stop(); // diffusion
				RouteClear();		// Stop moving
				m_hTargetEnt = NULL; // clear target
			}
			else if( distance < 190 && m_movementActivity != ACT_WALK )
				m_movementActivity = ACT_WALK;
			else if( distance >= 270 && m_movementActivity != ACT_RUN )
				m_movementActivity = ACT_RUN;
		}

		break;
	}
	default:
		CSquadMonster::RunTask( pTask );
		break;
	}
}

BOOL CDrone::CheckRangeAttack1( float flDot, float flDist )
{
	if( HasFlag( F_PLAYER_CONTROL ) )
		return FALSE;

	if( flDot > 0.5 && flDist > 64 && flDist <= 2048 )
	{
		TraceResult	tr;
		Vector vecSrc = GetGunPosition();

		// verify that a bullet fired from the gun will hit the enemy before the world.
		UTIL_TraceLine( vecSrc, m_hEnemy->BodyTarget( vecSrc ), ignore_monsters, ignore_glass, ENT( pev ), &tr );

		if( tr.flFraction == 1.0 )
			return TRUE;
	}

	return FALSE;
}

BOOL CDrone::CheckRangeAttack2( float flDot, float flDist )
{
	return FALSE; // no secondary attack, maybe create one?
}


void CDrone::PainSound( void )
{
	switch( RANDOM_LONG( 0, 4 ) )
	{
	case 0: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit1.wav", 1, ATTN_NORM ); break;
	case 1: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit2.wav", 1, ATTN_NORM ); break;
	case 2: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit3.wav", 1, ATTN_NORM ); break;
	case 3: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit4.wav", 1, ATTN_NORM ); break;
	case 4: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit5.wav", 1, ATTN_NORM ); break;
	}
}

void CDrone::AlertSound( void )
{
	if( gpGlobals->time < AlertSoundTime )
		return;

	switch( RANDOM_LONG( 0, 2 ) )
	{
	case 0: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_alert1.wav", 1, ATTN_NORM ); break;
	case 1: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_alert2.wav", 1, ATTN_NORM ); break;
	case 2: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_alert3.wav", 1, ATTN_NORM ); break;
	}

	AlertSoundTime = gpGlobals->time + 3;
}

void CDrone::IdleSound( void )
{
	// no sounds...yet?
}

void CDrone::Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	if( !HasFlag( F_PLAYER_DRONE ) )
		return;

	if( pActivator && pActivator->IsPlayer() )
	{
		if( pev->owner != pActivator->edict() )
			return; // you can't steal someone else's drone! (lol)
	}

	CBaseEntity *pOwner = CBaseEntity::Instance( pev->owner );
	CBasePlayer *pPlayer = NULL;
	if( pOwner && pOwner->IsPlayer() )
		pPlayer = (CBasePlayer *)pOwner;

	if( pPlayer )
	{
		pPlayer->GiveAmmo( 1, g_WpnAmmo[WEAPON_DRONE], 1 );
		pPlayer->DroneHealth = pev->health;
		pPlayer->DroneAmmo = m_iCounter;
		pPlayer->DroneDeployed = false;

		// fire target if set
		if( !FStringNull( pPlayer->DroneTarget_OnReturn ) )
			UTIL_FireTargets( pPlayer->DroneTarget_OnReturn, pPlayer, pPlayer, USE_TOGGLE, 0 );
		if( pPlayer->m_pActiveItem )
		{
			CBasePlayerWeapon *gun = (CBasePlayerWeapon *)pPlayer->m_pActiveItem->GetWeaponPtr();
			if( gun )
				gun->m_flNextPrimaryAttack = gun->m_flNextSecondaryAttack = gpGlobals->time + DRONE_DEPLOY_TIME;
		}
	}

	// very important to do this!!!
	if( pev->effects & EF_MERGE_VISIBILITY )
		pev->effects &= ~EF_MERGE_VISIBILITY;

	// disable flashlight
	if( pev->effects & EF_DIMLIGHT )
		pev->effects &= ~EF_DIMLIGHT;

	UTIL_Remove( this );
}

void CDrone::TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType )
{
	if( HasSpawnFlags( SF_MONSTER_NODAMAGE ) )
		return;

	if( HasSpawnFlags( SF_MONSTER_NOPLAYERDAMAGE ) && pevAttacker && (pevAttacker->flags & FL_CLIENT) )
		return;

	if( pev->owner )
	{
		if( pevAttacker && (pevAttacker->flags & FL_CLIENT) && (VARS( pev->owner ) == pevAttacker) )
			return;
	}

	if( RANDOM_LONG( 0, 3 ) == 0 )
		UTIL_Ricochet( ptr->vecEndPos, 1.0 );

	UTIL_Sparks( ptr->vecEndPos );

	OnAttacked( pevAttacker, vecDir );

	CSquadMonster::TraceAttack( pevAttacker, flDamage, vecDir, ptr, bitsDamageType );
}

int CDrone::TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType )
{
	if( HasSpawnFlags( SF_MONSTER_NODAMAGE ) )
		return 0;

	if( HasSpawnFlags( SF_MONSTER_NOPLAYERDAMAGE ) && pevAttacker && (pevAttacker->flags & FL_CLIENT) )
		return 0;

	if( pev->owner )
	{
		if( pevAttacker && (pevAttacker->flags & FL_CLIENT) && (VARS( pev->owner ) == pevAttacker) )
			return 0;
	}

	// Andrew can kill the player's drone fast
	if( HasFlag( F_PLAYER_DRONE ) && FClassnameIs( pevAttacker, "monster_andrew_grunt" ) )
		flDamage *= 3.0f;

	// HACK HACK -- until we fix this.
	if( IsAlive() && !(bitsDamageType & DMG_BURN) )
		PainSound();

	//------------------------------------------------	
	//	Vector vecSparkOrigin = GetAbsOrigin();
	//	// setting location of the spark in the center of model
	//	vecSparkOrigin.z -= 8;
	//	vecSparkOrigin.y -= 32;
	//	vecSparkOrigin.x -= 32; 
	//	UTIL_DoSparkNoSound( pev, vecSparkOrigin);
	//------------------------------------------------
	if( !m_hEnemy && !HasFlag( F_PLAYER_CONTROL ) )
	{
		if( pevAttacker )
		{
			MakeIdealYaw( pevAttacker->origin );
			//	ChangeYaw( pev->yaw_speed );
			SetTurnActivity();
		}
	}

	bool bWasAlive = IsAlive();
	int ret = CBaseMonster::TakeDamage( pevInflictor, pevAttacker, flDamage, bitsDamageType );

	if( IsAlive() )
	{
		if( pev->health < pev->max_health * 0.4f )
		{
			Vector vecOrigin = GetAbsOrigin();

			MESSAGE_BEGIN( MSG_PVS, gmsgTempEnt, vecOrigin );
			WRITE_BYTE( TE_SMOKE );
			WRITE_COORD( vecOrigin.x );
			WRITE_COORD( vecOrigin.y );
			WRITE_COORD( vecOrigin.z );
			WRITE_SHORT( g_sModelIndexSmoke );
			WRITE_BYTE( 10 ); // scale x1.0
			WRITE_BYTE( 10 ); // framerate
			WRITE_BYTE( 3 ); // pos randomize
			MESSAGE_END();

			if( !CriticalDamage )
			{
				EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_damage.wav", 0.5, ATTN_NORM );
				if( !HasFlag( F_PLAYER_DRONE ) )
					pev->iuser3 = -672; // enable smoke effect
				CriticalDamage = true;
			}
		}
	}

	// let's hope it's dead... now get achievement
	if( bWasAlive && !IsAlive() && !g_pGameRules->IsMultiplayer() && !HasFlag( F_PLAYER_DRONE ) )
	{
		CBasePlayer *pPlayer = (CBasePlayer *)UTIL_PlayerByIndex( 1 );
		// a player's drone killed us, and the player was in 1st-person mode
		if( FClassnameIs( pevInflictor, "_playerdrone" ) && pPlayer->DroneControl )
			pPlayer->SendAchievementStatToClient( ACH_5DRONES, 1, ACHVAL_ADD );
	}

	if( IsAlive() && ret && pevAttacker )
		OnAttacked( pevAttacker, g_vecZero );

	return ret;
}

void CDrone::Killed( entvars_t *pevAttacker, int iGib )
{
	if( HasMemory( bits_MEMORY_KILLED ) )
	{
		CSquadMonster::Killed( pevAttacker, GIB_NEVER );
		return;
	}

	pev->iuser3 = 0; // disable smoke effect
	pev->takedamage = DAMAGE_NO;
	pev->deadflag = DEAD_DEAD;
	FCheckAITrigger();

	// inform the player that I died
	if( HasFlag( F_PLAYER_DRONE ) )
	{
		CBaseEntity *pOwner = CBaseEntity::Instance( pev->owner );
		CBasePlayer *pPlayer = NULL;
		if( pOwner && pOwner->IsPlayer() )
			pPlayer = (CBasePlayer *)pOwner;

		if( pPlayer )
		{
			// "retrieve" the drone (give the new one, technically)
			pPlayer->DroneHealth = 0;
			pPlayer->DroneAmmo = 0;
			pPlayer->DroneDeployed = false;
			pPlayer->GiveAmmo( 1, g_WpnAmmo[WEAPON_DRONE], 1 );
		}
	}

	pev->renderfx = kRenderFxExplode;
	pev->rendercolor.x = 255;
	pev->rendercolor.y = 0;
	pev->rendercolor.z = 0;
	StopAnimation();
	SetThink( &CBaseEntity::SUB_Remove );

	//------------------------------------------------------------
	Vector position = GetAbsOrigin();
	position.z += 32;
	DroneExplosion( position, 75, 0.1, 60, 1 ); //60 + (i*20)	
	//------------------------------------------------------------	
	Vector vecOrigin = GetAbsOrigin();

	MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, vecOrigin );
	WRITE_BYTE( TE_BREAKMODEL );

	// position
	WRITE_COORD( vecOrigin.x );
	WRITE_COORD( vecOrigin.y );
	WRITE_COORD( vecOrigin.z );

	// size
	WRITE_COORD( 0.01 );
	WRITE_COORD( 0.01 );
	WRITE_COORD( 0.01 );

	// velocity
	WRITE_COORD( 0 );
	WRITE_COORD( 0 );
	WRITE_COORD( 0 );

	// randomization of the velocity
	WRITE_BYTE( 25 );

	// Model
	WRITE_SHORT( g_sModelIndexMetalGibs );	//model id#

	// # of shards
	WRITE_BYTE( RANDOM_LONG( 15, 25 ) );

	// duration
	WRITE_BYTE( 20 );// 3.0 seconds

	// flags

	WRITE_BYTE( BREAK_METAL );
	MESSAGE_END();

	// blast effect
	MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, pev->origin );
	WRITE_BYTE( TE_BEAMCYLINDER );
	WRITE_COORD( pev->origin.x );
	WRITE_COORD( pev->origin.y );
	WRITE_COORD( pev->origin.z );
	WRITE_COORD( pev->origin.x );
	WRITE_COORD( pev->origin.y );
	WRITE_COORD( pev->origin.z + RANDOM_LONG( 200, 400 ) ); // reach damage radius over .2 seconds
	WRITE_SHORT( SpriteExplosion );
	WRITE_BYTE( 0 ); // startframe
	WRITE_BYTE( 0 ); // framerate
	WRITE_BYTE( 4 ); // life
	WRITE_BYTE( 12 );  // width
	WRITE_BYTE( 0 );   // noise
	WRITE_BYTE( 255 );   // r, g, b
	WRITE_BYTE( 255 );   // r, g, b
	WRITE_BYTE( 255 );   // r, g, b
	WRITE_BYTE( 120 ); // brightness
	WRITE_BYTE( 0 );		// speed
	MESSAGE_END();

	CSquadMonster::Killed( pevAttacker, GIB_NEVER );
}

void CDrone::ClearEffects( void )
{
	pev->iuser3 = 0; // disable smoke effect
	STOP_SOUND( ENT( pev ), CHAN_STATIC, "drone/drone_running.wav" );
	STOP_SOUND( ENT( pev ), CHAN_STATIC, "drone/drone_damage.wav" );
	STOP_SOUND( ENT( pev ), CHAN_STATIC, "drone/drone_spawn.wav" );
	UTIL_Remove( AlienEye );
	AlienEye = NULL;

	if( pev->effects & EF_MERGE_VISIBILITY )
		pev->effects &= ~EF_MERGE_VISIBILITY;
}

///////////////////////////////////////////////////////////////////////////////////////////////////////////


//==========================================================================================================================
// Evasive maneuvers
//
// A reflex dodge that works on top of the normal route following. While a dash is active CDrone::Move() does nothing and
// RunEvasion() moves the drone directly, so it works even when the drone just hovers without any route. After the dash
// the drone continues following its route from the new position.
//
// Triggers:
//  - the drone got hit (OnAttacked, called from TraceAttack/TakeDamage)
//  - the enemy (a player) is firing and its line of fire passes close to the drone (CheckIncomingFire)
// Dodges are limited by charges, so sustained fire still gets through.
//==========================================================================================================================
const DroneEvadeTuning_t *CDrone::GetEvadeTuning( void )
{
	return IsRocketDrone ? &g_DroneEvadeHeavy : &g_DroneEvadeSecurity;
}

void CDrone::ResetEvasion( void )
{
	m_flPendingEvade = 0;
	m_flEvadeStart = 0;
	m_flEvadeEnd = 0;
	m_flEvadeTravelled = 0;
	m_flNextAimCheck = 0;
}

void CDrone::InitEvasion( void )
{
	m_iEvadeCharges = GetEvadeTuning()->iMaxCharges;
	m_flEvadeRecharge = 0;
	m_flNextEvadeTime = 0;
	m_iEvadeSide = 0;
	m_iOrbitSide = RANDOM_LONG( 0, 1 ) ? 1 : -1;
	ResetEvasion();
}

bool CDrone::CanEvade( void )
{
	if( !DroneEvadeEnabled() )
		return false;

	if( HasFlag( F_PLAYER_CONTROL ) )
		return false;

	if( !IsAlive() || (pev->flags & FL_KILLME) )
		return false;

	if( m_MonsterState == MONSTERSTATE_SCRIPT || m_MonsterState == MONSTERSTATE_DEAD )
		return false;

	return true;
}

// queue a dodge to start after flDelay. vecThreatDir is the direction the incoming fire travels in
void CDrone::QueueEvade( const Vector &vecThreatDir, float flDelay, float flChance )
{
	if( !CanEvade() )
		return;

	if( m_flPendingEvade > 0 || m_flEvadeEnd > 0 )
		return;

	if( m_iEvadeCharges <= 0 || gpGlobals->time < m_flNextEvadeTime )
		return;

	if( RANDOM_FLOAT( 0, 1 ) > flChance * DroneEvadeSkillFactor() )
	{
		// failed the roll. Don't try again right away, otherwise every pellet or poll would be a new attempt
		m_flNextEvadeTime = gpGlobals->time + 0.25f;
		return;
	}

	m_vecPendingThreat = vecThreatDir;
	m_flPendingEvade = gpGlobals->time + flDelay;
}

void CDrone::OnAttacked( entvars_t *pevAttacker, const Vector &vecShotDir )
{
	if( !CanEvade() )
		return;

	// do not evade something you are not aware of
	if( m_MonsterState != MONSTERSTATE_COMBAT || !m_hEnemy )
		return;

	Vector vecThreat = vecShotDir;

	if( vecThreat.Length() < 0.1f )
	{
		// no shot direction (explosion, projectile), use the position of the attacker
		if( !pevAttacker )
			return;

		vecThreat = Center() - (pevAttacker->absmin + pevAttacker->absmax) * 0.5f;

		if( vecThreat.Length() < 1.0f )
			return;
	}

	QueueEvade( vecThreat.Normalize(), RANDOM_FLOAT( 0.0f, 0.05f ), GetEvadeTuning()->flHitChance );
}

// how far a dashing drone leans into the dash, degrees. 0 - off. Flip the sign if it leans the wrong way
#define DRONE_LEAN_ANGLE 18.0f

// is the player shooting right now?
bool CDrone::PlayerIsFiring( CBaseEntity *pEnemy )
{
	if( pEnemy->IsPlayer() )
		return (pEnemy->pev->button & (IN_ATTACK | IN_ATTACK2)) != 0;

	return false;
}

// is the enemy shooting at me? Polled a few times per second, only in combat
void CDrone::CheckIncomingFire( void )
{
	if( gpGlobals->time < m_flNextAimCheck )
		return;

	m_flNextAimCheck = gpGlobals->time + RANDOM_FLOAT( 0.12f, 0.18f );

	if( m_MonsterState != MONSTERSTATE_COMBAT || !m_hEnemy )
		return;

	if( m_flPendingEvade > 0 || m_flEvadeEnd > 0 || m_iEvadeCharges <= 0 || gpGlobals->time < m_flNextEvadeTime )
		return;

	CBaseEntity *pEnemy = m_hEnemy;
	if( !pEnemy || !PlayerIsFiring( pEnemy ) )
		return;

	const DroneEvadeTuning_t *t = GetEvadeTuning();

	Vector vecEye = pEnemy->pev->origin + pEnemy->pev->view_ofs;
	Vector vecMe = Center();
	Vector vecToMe = vecMe - vecEye;
	float flDist = vecToMe.Length();

	if( flDist < 96.0f || flDist > 2048.0f )
		return;

	vecToMe = vecToMe * (1.0f / flDist);

	const float flDeg = 0.0174532925f;
	float flRadius = t->flAimRadius;
	Vector vecAim;

	float cp = cos( pEnemy->pev->v_angle.x * flDeg );
	float sp = sin( pEnemy->pev->v_angle.x * flDeg );
	float cy = cos( pEnemy->pev->v_angle.y * flDeg );
	float sy = sin( pEnemy->pev->v_angle.y * flDeg );
	vecAim = Vector( cp * cy, cp * sy, -sp );

	float flDot = DotProduct( vecAim, vecToMe );
	if( flDot < 0.5f )
		return;

	// how far the line of fire passes from me
	float flSin2 = 1.0f - flDot * flDot;
	if( flSin2 < 0 )
		flSin2 = 0;

	if( flDist * sqrt( flSin2 ) > flRadius )
		return;

	// the shot must be able to reach me
	TraceResult tr;
	UTIL_TraceLine( vecEye, vecMe, dont_ignore_monsters, ENT( pEnemy->pev ), &tr );
	if( tr.flFraction < 1.0f && tr.pHit != edict() )
		return;

	QueueEvade( vecToMe, RANDOM_FLOAT( t->flReactMin, t->flReactMax ), t->flAimChance );
}

// grenades, rockets and so on that are about to hit me. Polled a few times per second, only in combat
void CDrone::CheckIncomingProjectiles( void )
{
	if( gpGlobals->time < m_flNextProjCheck )
		return;

	m_flNextProjCheck = gpGlobals->time + RANDOM_FLOAT( 0.18f, 0.25f );

	if( m_MonsterState != MONSTERSTATE_COMBAT )
		return;

	if( m_flPendingEvade > 0 || m_flEvadeEnd > 0 || m_iEvadeCharges <= 0 || gpGlobals->time < m_flNextEvadeTime )
		return;

	const DroneEvadeTuning_t *t = GetEvadeTuning();
	Vector vecMe = Center();
	int iChecked = 0;

	CBaseEntity *pEnt = NULL;
	while( (pEnt = UTIL_FindEntityInSphere( pEnt, vecMe, 900.0f )) != NULL && iChecked++ < 96 )
	{
		if( pEnt == this )
			continue;

		if( !pEnt->IsProjectile() )
			continue;

		// projectiles of my friends don't scare me
		if( pEnt->pev->owner )
		{
			CBaseEntity *pOwner = CBaseEntity::Instance( pEnt->pev->owner );
			if( pOwner == this || (pOwner && IRelationship( pOwner ) < R_DL) )
				continue;
		}

		Vector vecVel = pEnt->pev->velocity;
		float flSpeed = vecVel.Length();

		if( flSpeed < 150.0f )
			continue;

		// where will it be closest to me, and how close
		Vector vecToMe = vecMe - pEnt->pev->origin;
		float flTime = DotProduct( vecToMe, vecVel ) / (flSpeed * flSpeed);

		if( flTime < 0.0f || flTime > 0.8f )
			continue;

		Vector vecMiss = vecToMe - vecVel * flTime;

		if( vecMiss.Length() > 110.0f )
			continue;

		// react before it arrives
		float flDelay = RANDOM_FLOAT( 0.04f, 0.10f );
		if( flDelay > flTime * 0.5f )
			flDelay = flTime * 0.5f;

		QueueEvade( vecVel.Normalize(), flDelay, t->flHitChance );
		return;
	}
}

// roll of the model, leaning into the dash
void CDrone::UpdateLean( float flTargetRoll )
{
	if( pev->angles.z == flTargetRoll )
		return;

	pev->angles.z = UTIL_Approach( flTargetRoll, pev->angles.z, 240.0f * gpGlobals->frametime );
}

// pick a direction and start the dash. Returns false if there is no room, then no charge is spent
bool CDrone::BeginEvade( const Vector &vecThreatDir )
{
	if( !CanEvade() || m_flEvadeEnd > 0 )
		return false;

	if( m_iEvadeCharges <= 0 || gpGlobals->time < m_flNextEvadeTime )
		return false;

	if( vecThreatDir.Length() < 0.01f )
		return false;

	const DroneEvadeTuning_t *t = GetEvadeTuning();

	// basis perpendicular to the threat line
	Vector vecT = vecThreatDir.Normalize();
	Vector vecRef = (fabs( vecT.z ) > 0.95f) ? Vector( 1, 0, 0 ) : Vector( 0, 0, 1 );
	Vector vecRight = CrossProduct( vecT, vecRef ).Normalize();
	Vector vecUp = CrossProduct( vecRight, vecT ).Normalize();

	const float flWanted = t->flDashDist;
	Vector vecBest = g_vecZero;
	float flBestScore = 0;
	float flBestDist = 0;
	float flBestSide = 0;

	for( int i = 0; i < 8; i++ )
	{
		float flAng = i * 0.78539816f; // 45 degrees
		float flSide = cos( flAng );
		float flVert = sin( flAng );

		// perpendicular to the threat line, with a slight push away from the shooter
		Vector vecDir = (vecRight * flSide + vecUp * flVert + vecT * 0.15f).Normalize();

		// sideways is the best, straight up or down is the worst
		float flWeight = 1.0f - 0.4f * fabs( flVert );

		// don't go to the same side all the time, it's too predictable
		if( (m_iEvadeSide > 0 && flSide > 0.1f) || (m_iEvadeSide < 0 && flSide < -0.1f) )
			flWeight *= 0.6f;

		float flClear = 0;
		CheckLocalMove( GetAbsOrigin(), GetAbsOrigin() + vecDir * (flWanted + 16.0f), NULL, &flClear );

		if( flClear < flWanted * 0.6f )
			continue;

		float flScore = flWeight * RANDOM_FLOAT( 0.85f, 1.15f );
		if( flClear < flWanted )
			flScore *= flClear / flWanted;

		if( flScore > flBestScore )
		{
			flBestScore = flScore;
			vecBest = vecDir;
			flBestDist = (flClear < flWanted) ? (flClear - 8.0f) : flWanted;
			flBestSide = flSide;
		}
	}

	if( flBestScore <= 0 )
		return false;

	m_vecEvadeDir = vecBest;
	m_flEvadeDist = flBestDist;
	m_flEvadeDuration = t->flDashTime * (flBestDist / flWanted); // a shorter dash keeps the same speed
	if( m_flEvadeDuration < 0.1f )
		m_flEvadeDuration = 0.1f;
	m_flEvadeStart = gpGlobals->time;
	m_flEvadeEnd = gpGlobals->time + m_flEvadeDuration;
	m_flEvadeTravelled = 0;
	m_flNextEvadeTime = gpGlobals->time + t->flMinInterval;

	if( flBestSide > 0.1f )
		m_iEvadeSide = 1;
	else if( flBestSide < -0.1f )
		m_iEvadeSide = -1;
	else
		m_iEvadeSide = 0;

	// spending a charge from the full set starts the recharge timer
	if( m_iEvadeCharges >= t->iMaxCharges )
	{
		float flSkill = DroneEvadeSkillFactor();
		if( flSkill < 0.5f )
			flSkill = 0.5f;
		m_flEvadeRecharge = gpGlobals->time + t->flRechargeTime * DesperationFactor() / flSkill;
	}
	m_iEvadeCharges--;

	if( ai_draw_route.value > 0 )
	{
		ALERT( at_console, "Drone %d: evade, %.0f units, %d charges left\n", ENTINDEX( edict() ), flBestDist, m_iEvadeCharges );
		DroneDebugLine( GetAbsOrigin(), GetAbsOrigin() + vecBest * flBestDist, 255, 255, 0 );
	}

	return true;
}

// called every think from RunAI
void CDrone::RunEvasion( void )
{
	if( !CanEvade() )
	{
		if( m_flEvadeEnd > 0 || m_flPendingEvade > 0 )
		{
			ResetEvasion();
			m_velocity = g_vecZero;
		}
		UpdateLean( 0 );
		return;
	}

	const DroneEvadeTuning_t *t = GetEvadeTuning();

	// charges come back one by one
	if( m_iEvadeCharges > t->iMaxCharges )
		m_iEvadeCharges = t->iMaxCharges;

	if( m_iEvadeCharges < t->iMaxCharges && gpGlobals->time >= m_flEvadeRecharge )
	{
		float flSkill = DroneEvadeSkillFactor();
		if( flSkill < 0.5f )
			flSkill = 0.5f;
		m_iEvadeCharges++;
		m_flEvadeRecharge = gpGlobals->time + t->flRechargeTime * DesperationFactor() / flSkill;
	}

	// a queued dodge (reaction delay) is due
	if( m_flPendingEvade > 0 && gpGlobals->time >= m_flPendingEvade )
	{
		m_flPendingEvade = 0;
		BeginEvade( m_vecPendingThreat );
	}

	if( m_flEvadeEnd <= 0 )
	{
		UpdateLean( 0 );
		return;
	}

	// the dash covers flEvadeDist with a speed that falls linearly to zero: fast start, soft stop
	float u = (gpGlobals->time - m_flEvadeStart) / m_flEvadeDuration;
	u = bound( 0.0f, u, 1.0f );

	float flStep = m_flEvadeDist * (2.0f * u - u * u) - m_flEvadeTravelled;
	bool bFinished = (u >= 1.0f);

	if( flStep > 0.01f )
	{
		Vector vecBefore = pev->origin;
		UTIL_MoveToOrigin( ENT( pev ), vecBefore + m_vecEvadeDir * 64.0f, flStep, MOVE_STRAFE );
		SetAbsOrigin( pev->origin ); // see MoveExecute

		float flMoved = (pev->origin - vecBefore).Length();
		m_flEvadeTravelled += flMoved;

		if( flMoved < flStep * 0.25f )
			bFinished = true; // something is in the way, stop
	}

	// the running sound pitch and the movement animation follow m_velocity, so the dash is audible and visible
	m_velocity = m_vecEvadeDir * (100.0f * (1.0f - u));

	if( bFinished )
	{
		m_flEvadeEnd = 0;
		m_velocity = g_vecZero;
	}

	// don't update leaning for alien drone, they are orbs
	if( IsAlienDrone )
		return;

	// lean into the dash
	float flRoll = 0;
	if( !bFinished )
	{
		float flYaw = pev->angles.y * 0.0174532925f;
		Vector vecRightFlat( sin( flYaw ), -cos( flYaw ), 0 );
		flRoll = DotProduct( m_vecEvadeDir, vecRightFlat ) * DRONE_LEAN_ANGLE;
	}

	UpdateLean( flRoll );
}


const DroneTacticalTuning_t *CDrone::GetTacticalTuning( void )
{
	return IsRocketDrone ? &g_DroneTacticalHeavy : &g_DroneTacticalSecurity;
}

bool CDrone::UseTactics( void )
{
	return GetTacticalTuning() != NULL;
}

// 1.0 normally, lower when the drone is badly damaged: shorter pauses, faster dodge recovery
float CDrone::DesperationFactor( void )
{
	if( pev->max_health > 0 && pev->health <= pev->max_health * 0.4f )
		return 0.6f;

	return 1.0f;
}

bool CDrone::EnemyTooClose( void )
{
	const DroneTacticalTuning_t *tt = GetTacticalTuning();
	CBaseEntity *pEnemy = m_hEnemy;

	if( !tt || !pEnemy )
		return false;

	// a little hysteresis, so the drone doesn't react the moment it gets slightly below the minimum
	return (pEnemy->Center() - Center()).Length() < tt->flRangeMin * 0.75f;
}

bool CDrone::PickCombatPosition( Vector &vecOut )
{
	CBaseEntity *pEnemy = m_hEnemy;
	const DroneTacticalTuning_t *tt = GetTacticalTuning();

	if( !pEnemy || !tt )
		return false;

	const float flDeg = 0.0174532925f;
	const float flMid = (tt->flRangeMin + tt->flRangeMax) * 0.5f;

	Vector vecEnemy = pEnemy->Center();
	Vector vecTarget = pEnemy->BodyTarget( GetGunPosition() );
	float flCenterOfs = Center().z - GetAbsOrigin().z; // origin is at the bottom of the bounding box

	Vector vecFromEnemy = Center() - vecEnemy;
	float flDist = vecFromEnemy.Length();
	vecFromEnemy.z = 0;
	float flBearing = (vecFromEnemy.Length() > 1.0f) ? UTIL_VecToYaw( vecFromEnemy ) : RANDOM_FLOAT( 0, 360 );

	int iSide = m_iOrbitSide ? m_iOrbitSide : (RANDOM_LONG( 0, 1 ) ? 1 : -1);

	// when in squad, the new position should be away from them, so the drones surround the enemy instead of piling up
	CBaseEntity *pMates[MAX_SQUAD_MEMBERS];
	int nMates = 0;

	if( InSquad() )
	{
		CSquadMonster *pLeader = MySquadLeader();

		for( int m = 0; pLeader && m < MAX_SQUAD_MEMBERS; m++ )
		{
			CSquadMonster *pMember = pLeader->MySquadMember( m );

			if( pMember && pMember != this && pMember->IsAlive() && nMates < MAX_SQUAD_MEMBERS )
				pMates[nMates++] = pMember;
		}
	}

	Vector vecBest = g_vecZero;
	float flBestScore = -1;
	float flBestDist = 0;
	int iBestSide = iSide;
	int nFound = 0;

	for( int i = 0; i < 6 && nFound < 3; i++ )
	{
		float flNewDist, flNewBearing;

		if( flDist > tt->flRangeMax )
		{
			// too far - close in
			flNewDist = RANDOM_FLOAT( flMid, tt->flRangeMax * 0.95f );
			flNewBearing = flBearing + RANDOM_FLOAT( -20.0f, 20.0f );
		}
		else if( flDist < tt->flRangeMin )
		{
			// too close - back off
			flNewDist = RANDOM_FLOAT( tt->flRangeMin * 1.15f, flMid );
			flNewBearing = flBearing + iSide * RANDOM_FLOAT( 20.0f, 60.0f );
		}
		else
		{
			// normal - hover around
			float flWant = flDist + RANDOM_FLOAT( -0.25f, 0.25f ) * (tt->flRangeMax - tt->flRangeMin);
			flNewDist = bound( tt->flRangeMin * 1.1f, flWant, tt->flRangeMax * 0.9f );
			flNewBearing = flBearing + iSide * RANDOM_FLOAT( tt->flOrbitMin, tt->flOrbitMax );
		}

		float flRad = flNewBearing * flDeg;
		Vector vecPos = vecEnemy + Vector( cos( flRad ) * flNewDist, sin( flRad ) * flNewDist, 0 );
		vecPos.z = vecEnemy.z + RANDOM_FLOAT( -tt->flHeightDown, tt->flHeightUp ) - flCenterOfs;

		if( (vecPos - GetAbsOrigin()).Length() < 96.0f )
			continue;

		// keep some distance to the squadmates, the farther the better
		float flNearest = 600.0f;
		for( int m = 0; m < nMates; m++ )
		{
			float flMate = (vecPos - pMates[m]->GetAbsOrigin()).Length();
			if( flMate < flNearest )
				flNearest = flMate;
		}

		if( flNearest < 128.0f )
			continue;

		// the way there must be clear
		float flClear = 0;
		if( CheckLocalMove( GetAbsOrigin(), vecPos, NULL, &flClear ) != LOCALMOVE_VALID )
		{
			iSide = -iSide; // try the other way around
			continue;
		}

		// the enemy must be visible (same check as in CheckRangeAttack1)
		TraceResult tr;
		UTIL_TraceLine( vecPos + Vector( 0, 0, flCenterOfs ), vecTarget, ignore_monsters, ignore_glass, ENT( pev ), &tr );
		if( tr.flFraction < 1.0f )
			continue;

		float flScore = flNearest + RANDOM_FLOAT( 0, 60.0f );
		nFound++;

		if( flScore > flBestScore )
		{
			flBestScore = flScore;
			vecBest = vecPos;
			flBestDist = flNewDist;
			iBestSide = iSide;
		}

		// alone - nothing to compare with, the first suitable position is ok
		if( !nMates )
			break;
	}

	if( flBestScore < 0 )
		return false;

	m_iOrbitSide = iBestSide;

	// change the direction sometimes (prevents constant circling)
	if( RANDOM_LONG( 0, 2 ) == 0 )
		m_iOrbitSide = -m_iOrbitSide;

	vecOut = vecBest;

	if( ai_draw_route.value > 0 )
	{
		ALERT( at_console, "Drone %d: new position, dist %.0f (band %.0f-%.0f), %d squadmates\n", ENTINDEX( edict() ), flBestDist, tt->flRangeMin, tt->flRangeMax, nMates );
		DroneDebugLine( Center(), vecBest + Vector( 0, 0, flCenterOfs ), 0, 255, 0 );
	}

	return true;
}

void DroneExplosion( Vector center, float randomRange, float time, int magnitude, float scale )
{
	KeyValueData kvd;
	char buf[128];

	center.x += RANDOM_FLOAT( -randomRange, randomRange );
	center.y += RANDOM_FLOAT( -randomRange, randomRange );

	CBaseEntity *pExplosion = CBaseEntity::Create( "env_explosion", center, g_vecZero, NULL );

	if( !pExplosion )
		return;

	Q_sprintf( buf, "%3d", magnitude );
	kvd.szKeyName = "iMagnitude";
	kvd.szValue = buf;
	pExplosion->KeyValue( &kvd );
	//	pExplosion->pev->spawnflags |= SF_ENVEXPLOSION_NODAMAGE;
	pExplosion->pev->scale = scale;
	pExplosion->Spawn();
	pExplosion->SetThink( &CBaseEntity::SUB_CallUseToggle );
	pExplosion->pev->nextthink = gpGlobals->time + time;
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////




// A L I E N    D R O N E

class CDroneAlien : public CDrone
{
	DECLARE_CLASS( CDroneAlien, CDrone );
public:
	void Spawn( void );
	void Precache( void );
	int  Classify( void );
	void HandleAnimEvent( MonsterEvent_t *pEvent );
	void RunTask( Task_t *pTask );
	void MoveExecute( CBaseEntity *pTargetEnt, const Vector &vecDir, float flInterval );
	void RunAI( void );

	void PainSound( void );
	void AlertSound( void );
	void IdleSound( void );

	BOOL CheckRangeAttack1( float flDot, float flDist );
	BOOL CheckRangeAttack2( float flDot, float flDist );
	int TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType );
	void Killed( entvars_t *pevAttacker, int iGib );
	void ClearEffects( void );
	void TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType );
	float SecondaryAttackTime;

	DECLARE_DATADESC();

	int ShootAttachment;

	virtual const DroneEvadeTuning_t *GetEvadeTuning( void );
	virtual const DroneTacticalTuning_t *GetTacticalTuning( void );
};

LINK_ENTITY_TO_CLASS( monster_alien_drone, CDroneAlien );

BEGIN_DATADESC( CDroneAlien )
DEFINE_FIELD( SecondaryAttackTime, FIELD_TIME ),
END_DATADESC()

int	CDroneAlien::Classify( void )
{
	return m_iClass ? m_iClass : CLASS_ALIEN_MILITARY;
}

void CDroneAlien::Spawn()
{
	Precache();

	if( pev->model )
		SET_MODEL( ENT( pev ), STRING( pev->model ) ); //LRC
	else
		SET_MODEL( ENT( pev ), "models/npc/drone_alien.mdl" );
	UTIL_SetSize( pev, Vector( -32, -32, 0 ), Vector( 32, 32, 32 ) );

	pev->solid = SOLID_SLIDEBOX;
	pev->movetype = MOVETYPE_FLY;
	pev->flags |= FL_FLY;
	m_bloodColor = DONT_BLEED;
	if( !pev->health ) pev->health = 75;
	pev->max_health = pev->health;
	pev->view_ofs = Vector( 0, 0, -2 );// position of the eyes relative to monster's origin.
	m_flFieldOfView = VIEW_FIELD_WIDE;// indicates the width of this monster's forward view cone ( as a dotproduct result )
	m_MonsterState = MONSTERSTATE_NONE;

	AlienEye = CSprite::SpriteCreate( ALIEN_EYE, GetAbsOrigin(), TRUE );
	if( AlienEye )
	{
		CSprite *pSpr = (CSprite *)(CBaseEntity *)AlienEye;
		pSpr->SetAttachment( edict(), 1 );
		pSpr->SetScale( 0.2 );
		pSpr->SetTransparency( kRenderTransAdd, 255, 0, 0, 150, 0 );
		pSpr->SetFadeDistance( 1000 );
	}

	SecondaryAttackTime = gpGlobals->time;

	SetFlag( F_METAL_MONSTER );

	m_afCapability |= bits_CAP_SQUAD;
	m_fEnemyEluded = FALSE;

	MonsterInit();

	m_afCapability &= ~bits_CAP_CANSEEFLASHLIGHT; // robots can't recognize player's flashlight

	snd_pitch = 100;
	AlertSoundTime = 0;
	Remember( bits_MEMORY_FLINCHED ); // !!! don't flinch

	InitEvasion();
}

//=========================================================
// Precache - precaches all resources this monster needs
//=========================================================
void CDroneAlien::Precache()
{
	if( FClassnameIs( pev, "monster_alien_drone" ) )
		IsAlienDrone = true;

	if( pev->model )
		PRECACHE_MODEL( (char *)STRING( pev->model ) ); //LRC
	else
		PRECACHE_MODEL( "models/npc/drone_alien.mdl" );

	PRECACHE_MODEL( "sprites/muzzle_shock.spr" );
	PRECACHE_SOUND( "shocktrooper/shock_trooper_attack.wav" );
	PRECACHE_SOUND( "drone/aliendrone_shoot1.wav" );
	PRECACHE_SOUND( "drone/aliendrone_shoot2.wav" );
	PRECACHE_SOUND( "drone/aliendrone_shoot3.wav" );
	PRECACHE_SOUND( "drone/aliendrone_shoot4.wav" );
	PRECACHE_SOUND( "drone/aliendrone_shoot1_d.wav" );
	PRECACHE_SOUND( "drone/aliendrone_shoot2_d.wav" );
	PRECACHE_SOUND( "drone/aliendrone_shoot3_d.wav" );
	PRECACHE_SOUND( "drone/aliendrone_shoot4_d.wav" );

	PRECACHE_SOUND( "buttons/spark1.wav" );
	PRECACHE_SOUND( "buttons/spark2.wav" );
	PRECACHE_SOUND( "buttons/spark3.wav" );
	PRECACHE_SOUND( "buttons/spark4.wav" );
	PRECACHE_SOUND( "buttons/spark5.wav" );
	PRECACHE_SOUND( "buttons/spark6.wav" );

	PRECACHE_SOUND( "drone/aliendrone_loop.wav" );

	PRECACHE_SOUND( "drone/drone_hit1.wav" );
	PRECACHE_SOUND( "drone/drone_hit2.wav" );
	PRECACHE_SOUND( "drone/drone_hit3.wav" );
	PRECACHE_SOUND( "drone/drone_hit4.wav" );
	PRECACHE_SOUND( "drone/drone_hit5.wav" );

	PRECACHE_MODEL( ALIEN_EYE );

	UTIL_PrecacheOther( "shock_beam" );
	UTIL_PrecacheOther( "shootball" ); // combine ball
	PRECACHE_SOUND( "comball/spawn.wav" );

	SpriteExplosion = PRECACHE_MODEL( "sprites/white.spr" );
}

void CDroneAlien::ClearEffects( void )
{
	STOP_SOUND( ENT( pev ), CHAN_STATIC, "drone/aliendrone_loop.wav" );
	STOP_SOUND( ENT( pev ), CHAN_STATIC, "drone/drone_damage.wav" );
	if( AlienEye )
	{
		UTIL_Remove( AlienEye );
		AlienEye = NULL;
	}
}

void CDroneAlien::RunAI( void )
{
	if( AlienEye ) // diffusion - !!! the origin is not being updated, have to do this, otherwise distance culling issues
		AlienEye->pev->origin = pev->origin;

	CheckIncomingFire();
	CheckIncomingProjectiles();
	RunEvasion();

	CBaseMonster::RunAI();
}

const DroneEvadeTuning_t *CDroneAlien::GetEvadeTuning( void )
{
	return &g_DroneEvadeAlien;
}

const DroneTacticalTuning_t *CDroneAlien::GetTacticalTuning( void )
{
	return &g_DroneTacticalAlien;
}

void CDroneAlien::RunTask( Task_t *pTask )
{
	// diffusion - don't update the sound if killed or being removed.
	if( (pev->deadflag == DEAD_NO) && !(pev->flags & FL_KILLME) )
	{
		if( m_iSoundState == 0 )
			m_iSoundState = SND_CHANGE_PITCH; // hack for going through level transitions
		else
		{
			if( m_velocity.Length() > 50 )
				snd_pitch++;
			else
				snd_pitch--;

			snd_pitch = bound( 90, snd_pitch, 115 );

			EMIT_SOUND_DYN( ENT( pev ), CHAN_STATIC, "drone/aliendrone_loop.wav", 0.5, 1.5, SND_CHANGE_PITCH | SND_CHANGE_VOL, snd_pitch ); //0.5 volume, 1.5 radius
		}
	}
	//----------------------------------------------------------------------------------------

	if( HasConditions( bits_COND_CAN_RANGE_ATTACK1 ) && (m_flShootEnd > gpGlobals->time) )
	{
		while( m_flShootTime < m_flShootEnd && m_flShootTime < gpGlobals->time )
		{
			if( m_hEnemy && m_hEnemy->IsAlive() )
			{
				Vector	vecGunPos;
				Vector	vecGunAngles;

				CSprite *pMuzzleFlash = CSprite::SpriteCreate( "sprites/muzzle_shock.spr", GetAbsOrigin(), TRUE );
				if( pMuzzleFlash )
				{
					if( ShootAttachment == 0 )
						pMuzzleFlash->SetAttachment( edict(), 2 );
					else if( ShootAttachment == 1 )
						pMuzzleFlash->SetAttachment( edict(), 3 );
					pMuzzleFlash->pev->scale = 0.5;
					pMuzzleFlash->pev->rendermode = kRenderTransAdd;
					pMuzzleFlash->pev->renderamt = 255;
					pMuzzleFlash->AnimateAndDie( 25 );
				}

				if( ShootAttachment == 0 )
				{
					GetAttachment( 1, vecGunPos, vecGunAngles );
					ShootAttachment = 1;
				}
				else if( ShootAttachment == 1 )
				{
					GetAttachment( 2, vecGunPos, vecGunAngles );
					ShootAttachment = 0;
				}

				UTIL_MakeVectors( pev->angles );
				Vector vecShootOrigin = vecGunPos + gpGlobals->v_forward * 32 + gpGlobals->v_up * -4;
				Vector vecShootDir = ShootAtEnemy( vecShootOrigin );
				vecGunAngles = UTIL_VecToAngles( vecShootDir );

				PlayClientSound( this, 239, 0, 0, vecShootOrigin );
				CBaseEntity *pShock = CBaseEntity::Create( "shock_beam", vecShootOrigin, vecGunAngles, edict() );
				if( pShock )
				{
					pShock->pev->scale = 0.5;
					pShock->pev->velocity = vecShootDir * g_DroneProjectileVelocity[g_iSkillLevel];

					Vector AddVelocity = g_vecZero;
					if( g_iSkillLevel == SKILL_HARD )
						AddVelocity = m_hEnemy->pev->velocity + m_hEnemy->pev->basevelocity;
					else if( g_iSkillLevel == SKILL_MEDIUM )
						AddVelocity = m_hEnemy->pev->velocity.Normalize() * 150 + m_hEnemy->pev->basevelocity;
					pShock->pev->velocity += AddVelocity;
					pShock->pev->nextthink = gpGlobals->time;
					pShock->pev->dmg = 1.25f;
					pShock->pev->iuser3 = -674; // sparkles
				}

				SetBlending( 0, vecGunAngles.x );
				// Play fire sound.
				CSoundEnt::InsertSound( bits_SOUND_COMBAT, GetAbsOrigin(), 384, 0.3, ENTINDEX( edict() ) );
			}

			m_flShootTime += 0.2; // shooting rate
		}

		if( m_flShootTime > m_flShootEnd )
			m_bInCombat = false;
	}

	switch( pTask->iTask )
	{
	case TASK_WAIT_FOR_MOVEMENT:
	case TASK_WAIT:
	case TASK_WAIT_FACE_ENEMY:
	case TASK_WAIT_PVS:
	case TASK_DRONE_HOVER:
		if( m_hEnemy )
		{
			MakeIdealYaw( m_vecEnemyLKP );
			ChangeYaw( pev->yaw_speed );
		}

		if( m_hTargetEnt ) // diffusion - look to my scripted_sequence
		{
			MakeIdealYaw( m_hTargetEnt->GetAbsOrigin() );
			ChangeYaw( 20 );// pev->yaw_speed // turn slowly. !!!this must be a editable value.
		}

		if( m_fSequenceFinished )
			m_bInCombat = false;

		// diffusion - end of the pause between two moves. Also cut it short if the enemy rushes in
		if( pTask->iTask == TASK_DRONE_HOVER )
		{
			if( gpGlobals->time >= m_flWaitFinished || !m_hEnemy || EnemyTooClose() )
				TaskComplete();
		}

		CSquadMonster::RunTask( pTask );

		if( !m_bInCombat )
		{
			if( HasConditions( bits_COND_CAN_RANGE_ATTACK1 ) )
			{
				pev->sequence = LookupActivity( ACT_RANGE_ATTACK1 );
				pev->frame = 0;
				ResetSequenceInfo();
				m_bInCombat = true;
			}
			else if( HasConditions( bits_COND_CAN_RANGE_ATTACK2 ) )
			{
				pev->sequence = LookupActivity( ACT_RANGE_ATTACK2 );
				pev->frame = 0;
				ResetSequenceInfo();
				m_bInCombat = true;
			}
			else
			{
				int iFloat = LookupFloat();
				if( m_fSequenceFinished || iFloat != pev->sequence )
				{
					pev->sequence = iFloat;
					pev->frame = 0;
					ResetSequenceInfo();
				}
			}
		}
		break;
	default:
		CSquadMonster::RunTask( pTask );
		break;
	}
}

void CDroneAlien::MoveExecute( CBaseEntity *pTargetEnt, const Vector &vecDir, float flInterval )
{
	flInterval = gpGlobals->frametime * 0.35f; // diffusion - constant, because monsters are thinking every frame

	if( m_IdealActivity != m_movementActivity )
		m_IdealActivity = m_movementActivity;

	// ALERT( at_console, "move %.4f %.4f %.4f : %f\n", vecDir.x, vecDir.y, vecDir.z, flInterval );

	// float flTotal = m_flGroundSpeed * pev->framerate * flInterval;
	// UTIL_MoveToOrigin ( ENT(pev), m_Route[ m_iRouteIndex ].vecLocation, flTotal, MOVE_STRAFE );

	float SkillMultiplier = 1.0f;
	if( m_MonsterState == MONSTERSTATE_COMBAT )
	{
		if( g_iSkillLevel == SKILL_MEDIUM )
			SkillMultiplier = 1.3f;
		else if( g_iSkillLevel == SKILL_HARD )
			SkillMultiplier = 1.5f;
	}

	m_velocity = m_velocity * 0.8f + m_flGroundSpeed * SkillMultiplier * vecDir * 0.2f;

	UTIL_MoveToOrigin( ENT( pev ), GetAbsOrigin() + m_velocity, m_velocity.Length() * flInterval, MOVE_STRAFE );

	// g-cont. see code of engine function SV_MoveStep for details
	SetAbsOrigin( pev->origin );
}

void CDroneAlien::HandleAnimEvent( MonsterEvent_t *pEvent )
{
	switch( pEvent->event )
	{
	case CONTROLLER_AE_SMALL_SHOOT:
	{
		m_flShootTime = gpGlobals->time;
		m_flShootEnd = m_flShootTime + Q_atoi( pEvent->options ) / 15.0;
	}
	break;
	default:
		CBaseMonster::HandleAnimEvent( pEvent );
		break;
	}
}

BOOL CDroneAlien::CheckRangeAttack1( float flDot, float flDist )
{
	if( flDot > 0.5 && flDist > 64 && flDist <= 4096 )
	{
		TraceResult	tr;
		Vector vecSrc = GetGunPosition();

		// verify that a bullet fired from the gun will hit the enemy before the world.
		UTIL_TraceLine( vecSrc, m_hEnemy->BodyTarget( vecSrc ), ignore_monsters, ignore_glass, ENT( pev ), &tr );

		if( tr.flFraction == 1.0 )
			return TRUE;
	}

	return FALSE;
}

BOOL CDroneAlien::CheckRangeAttack2( float flDot, float flDist )
{
	return FALSE; // no secondary attack, maybe create one?
}


void CDroneAlien::PainSound( void )
{
	switch( RANDOM_LONG( 0, 4 ) )
	{
	case 0: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit1.wav", 1, ATTN_NORM ); break;
	case 1: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit2.wav", 1, ATTN_NORM ); break;
	case 2: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit3.wav", 1, ATTN_NORM ); break;
	case 3: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit4.wav", 1, ATTN_NORM ); break;
	case 4: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit5.wav", 1, ATTN_NORM ); break;
	}
}

void CDroneAlien::AlertSound( void )
{
	//	switch(RANDOM_LONG(0,2))
	//	{
	//	case 0: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_alert1.wav", 1, ATTN_NORM ); break;
	//	case 1: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_alert2.wav", 1, ATTN_NORM ); break;
	//	case 2: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_alert3.wav", 1, ATTN_NORM ); break;
	//	}
}

void CDroneAlien::IdleSound( void )
{
	// no sounds...yet?
}

void CDroneAlien::TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType )
{
	if( HasSpawnFlags( SF_MONSTER_NODAMAGE ) )
		return;

	if( HasSpawnFlags( SF_MONSTER_NOPLAYERDAMAGE ) && pevAttacker && (pevAttacker->flags & FL_CLIENT) )
		return;

	if( RANDOM_LONG( 0, 3 ) == 0 )
		UTIL_Ricochet( ptr->vecEndPos, 1.0 );

	UTIL_Sparks( ptr->vecEndPos );

	OnAttacked( pevAttacker, vecDir );

	CSquadMonster::TraceAttack( pevAttacker, flDamage, vecDir, ptr, bitsDamageType );
}

int CDroneAlien::TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType )
{
	if( HasSpawnFlags( SF_MONSTER_NODAMAGE ) )
		return 0;

	if( HasSpawnFlags( SF_MONSTER_NOPLAYERDAMAGE ) && pevAttacker && (pevAttacker->flags & FL_CLIENT) )
		return 0;

	// HACK HACK -- until we fix this.
	if( IsAlive() && !(bitsDamageType & DMG_BURN) )
		PainSound();

	//------------------------------------------------	
	//	Vector vecSparkOrigin = GetAbsOrigin();
	//	// setting location of the spark in the center of model
	//	vecSparkOrigin.z -= 8;
	//	vecSparkOrigin.y -= 32;
	//	vecSparkOrigin.x -= 32; 
	//	UTIL_DoSparkNoSound( pev, vecSparkOrigin);
	//------------------------------------------------
	if( !m_hEnemy )
	{
		if( pevAttacker )
		{
			MakeIdealYaw( pevAttacker->origin );
			//	ChangeYaw( pev->yaw_speed );
			SetTurnActivity();
		}
	}

	int ret = CBaseMonster::TakeDamage( pevInflictor, pevAttacker, flDamage, bitsDamageType );

	if( IsAlive() )
	{
		if( pev->health < pev->max_health * 0.4f )
		{
			Vector vecOrigin = GetAbsOrigin();

			MESSAGE_BEGIN( MSG_PVS, gmsgTempEnt, vecOrigin );
			WRITE_BYTE( TE_SMOKE );
			WRITE_COORD( vecOrigin.x );
			WRITE_COORD( vecOrigin.y );
			WRITE_COORD( vecOrigin.z );
			WRITE_SHORT( g_sModelIndexSmoke );
			WRITE_BYTE( 10 ); // scale x1.0
			WRITE_BYTE( 10 ); // framerate
			WRITE_BYTE( 3 ); // pos randomize
			MESSAGE_END();

			if( !CriticalDamage )
			{
				//	EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_damage.wav", 0.5, ATTN_NORM ); // UNDONE: SOUND!
				CriticalDamage = true;
			}
		}
	}

	if( IsAlive() && ret && pevAttacker )
		OnAttacked( pevAttacker, g_vecZero );

	return ret;
}

void CDroneAlien::Killed( entvars_t *pevAttacker, int iGib )
{
	if( HasMemory( bits_MEMORY_KILLED ) )
	{
		CSquadMonster::Killed( pevAttacker, GIB_NEVER );
		return;
	}

	pev->takedamage = DAMAGE_NO;
	pev->deadflag = DEAD_DEAD;
	FCheckAITrigger();

	pev->renderfx = kRenderFxExplode;
	pev->rendercolor.x = 255;
	pev->rendercolor.y = 0;
	pev->rendercolor.z = 0;
	StopAnimation();

	//------------------------------------------------------------
	Vector position = GetAbsOrigin();
	position.z += 32;
	DroneExplosion( position, 75, 0.1, 60, 1 ); //60 + (i*20)	
	//------------------------------------------------------------	
	Vector vecOrigin = GetAbsOrigin();

	MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, vecOrigin );
	WRITE_BYTE( TE_BREAKMODEL );

	// position
	WRITE_COORD( vecOrigin.x );
	WRITE_COORD( vecOrigin.y );
	WRITE_COORD( vecOrigin.z );

	// size
	WRITE_COORD( 0.01 );
	WRITE_COORD( 0.01 );
	WRITE_COORD( 0.01 );

	// velocity
	WRITE_COORD( 0 );
	WRITE_COORD( 0 );
	WRITE_COORD( 0 );

	// randomization of the velocity
	WRITE_BYTE( 25 );

	// Model
	WRITE_SHORT( g_sModelIndexMetalGibs );	//model id#

	// # of shards
	WRITE_BYTE( RANDOM_LONG( 15, 25 ) );

	// duration
	WRITE_BYTE( 20 );// 3.0 seconds

	// flags

	WRITE_BYTE( BREAK_METAL );
	MESSAGE_END();

	// blast effect
	MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, pev->origin );
	WRITE_BYTE( TE_BEAMCYLINDER );
	WRITE_COORD( pev->origin.x );
	WRITE_COORD( pev->origin.y );
	WRITE_COORD( pev->origin.z );
	WRITE_COORD( pev->origin.x );
	WRITE_COORD( pev->origin.y );
	WRITE_COORD( pev->origin.z + RANDOM_LONG( 200, 400 ) ); // reach damage radius over .2 seconds
	WRITE_SHORT( SpriteExplosion );
	WRITE_BYTE( 0 ); // startframe
	WRITE_BYTE( 0 ); // framerate
	WRITE_BYTE( 4 ); // life
	WRITE_BYTE( 12 );  // width
	WRITE_BYTE( 0 );   // noise
	WRITE_BYTE( 255 );   // r, g, b
	WRITE_BYTE( 255 );   // r, g, b
	WRITE_BYTE( 255 );   // r, g, b
	WRITE_BYTE( 120 ); // brightness
	WRITE_BYTE( 0 );		// speed
	MESSAGE_END();

	SetThink( &CBaseEntity::SUB_Remove );

	CSquadMonster::Killed( pevAttacker, GIB_NEVER );
}





//============================================================================================
//           A L I E N    S H I P
//============================================================================================
class CAlienShip : public CDrone
{
	DECLARE_CLASS( CAlienShip, CDrone );
public:
	void Spawn( void );
	void Precache( void );
	int  Classify( void );
	void HandleAnimEvent( MonsterEvent_t *pEvent );
	void RunTask( Task_t *pTask );
	void MoveExecute( CBaseEntity *pTargetEnt, const Vector &vecDir, float flInterval );
	void SetYawSpeed( void );
	void RunAI( void );

	void PainSound( void );
	void AlertSound( void );
	void IdleSound( void );

	BOOL CheckRangeAttack1( float flDot, float flDist );
	BOOL CheckRangeAttack2( float flDot, float flDist );
	int TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType );
	void Killed( entvars_t *pevAttacker, int iGib );
	void ClearEffects( void );
	void TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType );
	float SecondaryAttackTime;
	float DroneSpawnTime; // last time when the ship spawned a drone
	int MaxDrones; // maximum number of drones the ship can spawn
	int SpawnedDrones; // number of drones the ship already spawned
	float CriticalHitTime; // for critical hit sound (damage from balls). don't play it too often
	float NextAttackTime; // time when the ship is able to attack
	bool ResetAttack; // yep it's getting out of hand by now

	virtual const DroneTacticalTuning_t *GetTacticalTuning( void ); // NULL - the ship keeps the classic movement

	DECLARE_DATADESC();

	int ShootAttachment;
};

LINK_ENTITY_TO_CLASS( monster_alien_ship, CAlienShip );

const DroneTacticalTuning_t *CAlienShip::GetTacticalTuning( void )
{
	return NULL;
}

BEGIN_DATADESC( CAlienShip )
	DEFINE_FIELD( SecondaryAttackTime, FIELD_TIME ),
	DEFINE_FIELD( DroneSpawnTime, FIELD_TIME ),
	DEFINE_FIELD( MaxDrones, FIELD_INTEGER ),
	DEFINE_FIELD( SpawnedDrones, FIELD_INTEGER ),
	DEFINE_FIELD( CriticalHitTime, FIELD_TIME ),
	DEFINE_FIELD( NextAttackTime, FIELD_TIME ),
	DEFINE_FIELD( ResetAttack, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_bInCombat, FIELD_BOOLEAN ),
END_DATADESC()

int	CAlienShip::Classify( void )
{
	return m_iClass ? m_iClass : CLASS_ALIEN_MILITARY;
}

void CAlienShip::Spawn()
{
	Precache();

	if( pev->model )
		SET_MODEL( ENT( pev ), STRING( pev->model ) ); //LRC
	else
		SET_MODEL( ENT( pev ), "models/npc/alien_ship.mdl" );
	UTIL_SetSize( pev, Vector( -400, -400, 0 ), Vector( 400, 400, 400 ) );

	pev->solid = SOLID_SLIDEBOX;
	pev->movetype = MOVETYPE_FLY;

	// this monster is using custom node_airs specifically for big monsters.
	// smaller drones will use regular node_airs and those two paths don't conflict with each other.
	// I feel it's a better solution than using path_tracks like apache does...
	SetFlag( F_MONSTER_BIGNODE );

	pev->flags |= FL_FLY;
	m_bloodColor = DONT_BLEED;
	if( !pev->health ) pev->health = 3000;
	pev->max_health = pev->health;
	pev->view_ofs = Vector( 0, 0, -2 );// position of the eyes relative to monster's origin.
	m_flFieldOfView = VIEW_FIELD_FULL;// indicates the width of this monster's forward view cone ( as a dotproduct result )
	m_MonsterState = MONSTERSTATE_NONE;

	AlienEye = CSprite::SpriteCreate( ALIEN_EYE, GetAbsOrigin(), TRUE );
	if( AlienEye )
	{
		CSprite *pSpr = (CSprite *)(CBaseEntity *)AlienEye;
		pSpr->SetAttachment( edict(), 1 );
		pSpr->SetScale( 4.0 );
		//		pSpr->SetTransparency( kRenderGlow, 255, 0, 0, 100, kRenderFxNoDissipation );
		pSpr->SetTransparency( kRenderTransAdd, 255, 0, 0, 100, 0 );
		pSpr->SetFadeDistance( 5000 );
	}

	SecondaryAttackTime = gpGlobals->time;

	DroneSpawnTime = gpGlobals->time + 5;
	MaxDrones = 5;
	SpawnedDrones = 0;

	CriticalHitTime = gpGlobals->time;

	NextAttackTime = gpGlobals->time;

	ResetAttack = true;

	SetFlag( F_METAL_MONSTER );

	MonsterInit();

	// override here after monsterinit
	m_flDistTooFar = 4096;
	m_flDistLook = 6000;
	m_afCapability &= ~bits_CAP_CANSEEFLASHLIGHT;
	HealthBarType = 2;
	Remember( bits_MEMORY_FLINCHED ); // !!! don't flinch
}

//=========================================================
// Precache - precaches all resources this monster needs
//=========================================================
void CAlienShip::Precache()
{
	if( pev->model )
		PRECACHE_MODEL( (char *)STRING( pev->model ) ); //LRC
	else
		PRECACHE_MODEL( "models/npc/alien_ship.mdl" );

	PRECACHE_MODEL( "sprites/muzzle_shock_red.spr" );
	PRECACHE_SOUND( "drone/alienship_shoot1.wav" );
	PRECACHE_SOUND( "drone/alienship_shoot2.wav" );
	PRECACHE_SOUND( "drone/alienship_shoot3.wav" );
	PRECACHE_SOUND( "drone/alienship_shoot4.wav" );

	PRECACHE_SOUND( "buttons/spark1.wav" );
	PRECACHE_SOUND( "buttons/spark2.wav" );
	PRECACHE_SOUND( "buttons/spark3.wav" );
	PRECACHE_SOUND( "buttons/spark4.wav" );
	PRECACHE_SOUND( "buttons/spark5.wav" );
	PRECACHE_SOUND( "buttons/spark6.wav" );

	PRECACHE_SOUND( "drone/alienship_loop.wav" );

	PRECACHE_SOUND( "drone/drone_hit1.wav" );
	PRECACHE_SOUND( "drone/drone_hit2.wav" );
	PRECACHE_SOUND( "drone/drone_hit3.wav" );
	PRECACHE_SOUND( "drone/drone_hit4.wav" );
	PRECACHE_SOUND( "drone/drone_hit5.wav" );

	PRECACHE_SOUND( "drone/alienship_lowhp.wav" );
	PRECACHE_SOUND( "drone/alienship_hit.wav" );
	PRECACHE_SOUND( "drone/alienship_dronespawn.wav" );

	PRECACHE_MODEL( ALIEN_EYE );

	UTIL_PrecacheOther( "shock_beam" );
	UTIL_PrecacheOther( "shootball" ); // combine ball
	UTIL_PrecacheOther( "monster_alien_drone" );
	PRECACHE_SOUND( "comball/spawn.wav" );
	SpriteExplosion = PRECACHE_MODEL( "sprites/white.spr" );
}

void CAlienShip::ClearEffects( void )
{
	STOP_SOUND( ENT( pev ), CHAN_STATIC, "drone/alienship_loop.wav" );
	if( AlienEye )
	{
		UTIL_Remove( AlienEye );
		AlienEye = NULL;
	}
}

void CAlienShip::RunTask( Task_t *pTask )
{
	switch( pTask->iTask )
	{
	case TASK_WAIT_FOR_MOVEMENT:
	case TASK_WAIT:
	case TASK_WAIT_FACE_ENEMY:
	case TASK_WAIT_PVS:
	{
		if( m_hTargetEnt ) // diffusion - look at my scripted_sequence
		{
			MakeIdealYaw( m_hTargetEnt->GetAbsOrigin() );
			ChangeYaw( 20 );// pev->yaw_speed // turn slowly. !!!this must be a editable value.
		}

		CSquadMonster::RunTask( pTask );
	}
	break;
	default:
		CSquadMonster::RunTask( pTask );
		break;
	}
}

void CAlienShip::MoveExecute( CBaseEntity *pTargetEnt, const Vector &vecDir, float flInterval )
{
	flInterval = gpGlobals->frametime * 0.5f; // diffusion - constant, because monsters are thinking every frame

	if( m_IdealActivity != m_movementActivity )
		m_IdealActivity = m_movementActivity;

	// ALERT( at_console, "move %.4f %.4f %.4f : %f\n", vecDir.x, vecDir.y, vecDir.z, flInterval );

	// float flTotal = m_flGroundSpeed * pev->framerate * flInterval;
	// UTIL_MoveToOrigin ( ENT(pev), m_Route[ m_iRouteIndex ].vecLocation, flTotal, MOVE_STRAFE );

//	ALERT( at_console, "m_movact %i\n", m_movementActivity );

	m_velocity = m_velocity * 0.8 + m_flGroundSpeed * vecDir * 0.28f;

	UTIL_MoveToOrigin( ENT( pev ), GetAbsOrigin() + m_velocity, m_velocity.Length() * flInterval, MOVE_STRAFE );

	// g-cont. see code of engine function SV_MoveStep for details
	SetAbsOrigin( pev->origin );
}

void CAlienShip::RunAI( void )
{
	if( AlienEye ) // diffusion - !!! the origin is not being updated, have to do this, otherwise distance culling issues
		AlienEye->pev->origin = pev->origin;

	// diffusion - don't update the sound if killed or being removed.
	if( (pev->deadflag == DEAD_NO) && !(pev->flags & FL_KILLME) )
	{
		if( m_iSoundState == 0 )
			m_iSoundState = SND_CHANGE_PITCH; // hack for going through level transitions
		else
		{
			if( m_velocity.Length() > 50 )
				snd_pitch += 1.0f;
			else
				snd_pitch -= 1.0f;

			snd_pitch = bound( 90.0f, snd_pitch, 115.0f );
			EMIT_SOUND_DYN( ENT( pev ), CHAN_STATIC, "drone/alienship_loop.wav", 1, 0.2, SND_CHANGE_PITCH | SND_CHANGE_VOL, snd_pitch ); // 1 volume, 0.2 radius
		}
	}

	if( m_bInCombat )
	{
		if( m_flShootTime < m_flShootEnd && m_flShootTime < gpGlobals->time )
		{
			if( m_hEnemy && m_hEnemy->IsAlive() && FInViewCone( m_hEnemy, 0.5 ) ) // ship has full field of view, so we must do another check for shooting
			{
				Vector	vecGunPos;
				Vector	vecGunAngles;

				CSprite *pMuzzleFlash = CSprite::SpriteCreate( "sprites/muzzle_shock_red.spr", GetAbsOrigin(), TRUE );
				if( pMuzzleFlash )
				{
					if( ShootAttachment == 0 )
						pMuzzleFlash->SetAttachment( edict(), 2 );
					else if( ShootAttachment == 1 )
						pMuzzleFlash->SetAttachment( edict(), 3 );
					pMuzzleFlash->pev->scale = 1.5;
					pMuzzleFlash->pev->rendermode = kRenderTransAdd;
					pMuzzleFlash->pev->renderamt = 255;
					pMuzzleFlash->AnimateAndDie( 25 );
				}

				if( ShootAttachment == 0 )
				{
					GetAttachment( 1, vecGunPos, vecGunAngles );
					ShootAttachment = 1;
				}
				else if( ShootAttachment == 1 )
				{
					GetAttachment( 2, vecGunPos, vecGunAngles );
					ShootAttachment = 0;
				}

				UTIL_MakeVectors( pev->angles );
				Vector vecShootOrigin = vecGunPos + gpGlobals->v_forward * 32;

				Vector vecShootDir = ShootAtEnemy( vecShootOrigin );
				vecGunAngles = UTIL_VecToAngles( vecShootDir );

				// the time has come for secondary attack
				if( gpGlobals->time > SecondaryAttackTime )
				{
					CBaseMonster *pBall = (CBaseMonster *)Create( "shootball", vecShootOrigin, vecGunAngles, edict() );
					if( pBall )
					{
						pBall->pev->scale = 0.3;
						pBall->SetAbsVelocity( vecShootDir * 2000 );
						pBall->pev->spawnflags |= BIT( 12 ); // ENVBALL_ALIENSHIP: explode on first bounce
						pBall->pev->fuser2 = 75; // damage
						EMIT_SOUND_DYN( ENT( pev ), CHAN_WEAPON, "drone/alienship_shoot1.wav", 1, 0.3, 0, RANDOM_LONG( 30, 50 ) );
					}
					m_flShootTime += 2;
					SecondaryAttackTime = gpGlobals->time + RANDOM_FLOAT( 7.0, 15.0 );
				}
				else // regular attack
				{
					switch( RANDOM_LONG( 0, 3 ) )
					{
					case 0: EMIT_SOUND_DYN( ENT( pev ), CHAN_WEAPON, "drone/alienship_shoot1.wav", 1, 0.3, 0, RANDOM_LONG( 80, 90 ) ); break;
					case 1: EMIT_SOUND_DYN( ENT( pev ), CHAN_WEAPON, "drone/alienship_shoot2.wav", 1, 0.3, 0, RANDOM_LONG( 80, 90 ) ); break;
					case 2: EMIT_SOUND_DYN( ENT( pev ), CHAN_WEAPON, "drone/alienship_shoot3.wav", 1, 0.3, 0, RANDOM_LONG( 80, 90 ) ); break;
					case 3: EMIT_SOUND_DYN( ENT( pev ), CHAN_WEAPON, "drone/alienship_shoot4.wav", 1, 0.3, 0, RANDOM_LONG( 80, 90 ) ); break;
					}

					CBaseEntity *pShock = CBaseEntity::Create( "shock_beam", vecShootOrigin, vecGunAngles, edict() );
					if( pShock )
					{
						pShock->pev->spawnflags |= BIT( 0 ); // SHOCK_ALIENSHIP
						pShock->pev->dmg = 7.5;
						pShock->pev->velocity = vecShootDir * 4000;
						Vector AddVelocity = g_vecZero;
						if( g_iSkillLevel == SKILL_HARD )
							AddVelocity = m_hEnemy->pev->velocity + m_hEnemy->pev->basevelocity;
						else if( g_iSkillLevel == SKILL_MEDIUM )
							AddVelocity = m_hEnemy->pev->velocity.Normalize() * 150 + m_hEnemy->pev->basevelocity;
						pShock->pev->velocity += AddVelocity;
						pShock->pev->nextthink = gpGlobals->time;
					}
				}

				SetBlending( 0, vecGunAngles.x );
				// Play combat sound.
				CSoundEnt::InsertSound( bits_SOUND_COMBAT, GetAbsOrigin(), 1024, 0.3, ENTINDEX( edict() ) );

				// spawn a drone when the time comes to it (and when we are able to attack)
				if( (gpGlobals->time > DroneSpawnTime) && (SpawnedDrones < MaxDrones) && HasConditions( bits_COND_CAN_RANGE_ATTACK1 ) )
				{
					Vector vecStart = GetAbsOrigin();
					vecStart.x -= 40 * SpawnedDrones;
					vecStart.z -= 100;  // spawn the drone at the bottom of the ship
					CBaseMonster *pDrone = (CBaseMonster *)Create( "monster_alien_drone", vecStart, GetAbsAngles(), edict() );
					if( pDrone )
					{
						pDrone->m_iClass = m_iClass; // do not shoot at the owner!!!
						// make the drone aware of the enemy which alien ship was angry at
						// even if the drone didn't see him at the moment of spawn.
						if( m_hEnemy )
						{
							pDrone->SetEnemy( m_hEnemy );
							pDrone->SetConditions( bits_COND_NEW_ENEMY );
							pDrone->m_IdealMonsterState = m_IdealMonsterState;
						}

						DroneSpawnTime = gpGlobals->time + RANDOM_LONG( 20, 30 );
						SpawnedDrones++;
						EMIT_SOUND_DYN( edict(), CHAN_STATIC, "drone/alienship_dronespawn.wav", 1, 0.2, 0, RANDOM_LONG( 90, 110 ) );

						// copy these parameters too to act similarly
						pDrone->m_flDistLook = m_flDistLook;
						pDrone->m_flDistTooClose = m_flDistTooClose;
						pDrone->m_flDistTooFar = m_flDistTooFar;

						// add targetname too
						if( GetTargetname()[0] != '\0' )
						{
							char newname[64];
							Q_snprintf( newname, sizeof( newname ), "%s_drone", GetTargetname() );
							pDrone->pev->targetname = ALLOC_STRING( newname );
						}
					}
				}
			}

			m_flShootTime += 0.2;
		}

		if( (m_flShootTime > m_flShootEnd) && !ResetAttack )
		{
			m_bInCombat = false;
			m_flShootTime = m_flShootEnd = 0;
			NextAttackTime = gpGlobals->time + RANDOM_FLOAT( 2.5, 4.0 );
			ResetAttack = true;
			//	ALERT(at_aiconsole, "AlienShip: ATTACK FINISHED!\n");
		}
	}

	if( m_hEnemy )
	{
		MakeIdealYaw( m_vecEnemyLKP );
		ChangeYaw( pev->yaw_speed );
	}

	if( !m_bInCombat && (gpGlobals->time > NextAttackTime) && HasConditions( bits_COND_CAN_RANGE_ATTACK1 ) )
	{
		if( ResetAttack && m_hEnemy )
		{
			m_flShootTime = gpGlobals->time;
			m_flShootEnd = m_flShootTime + 4;
			pev->sequence = LookupActivity( ACT_RANGE_ATTACK1 );
			pev->frame = 0;
			ResetSequenceInfo();
			m_bInCombat = true;
			ResetAttack = false;
			//	ALERT(at_aiconsole, "AlienShip: ATTACK RESET!\n");
		}
	}

	CBaseMonster::RunAI();
}

void CAlienShip::SetYawSpeed( void )
{
	pev->yaw_speed = 15;
}

void CAlienShip::HandleAnimEvent( MonsterEvent_t *pEvent )
{
	CBaseMonster::HandleAnimEvent( pEvent );
}

BOOL CAlienShip::CheckRangeAttack1( float flDot, float flDist )
{
	if( flDot > 0 && flDist > 128 && flDist <= 8192 )
	{
		TraceResult	tr;
		Vector vecSrc = GetGunPosition();

		// verify that a bullet fired from the gun will hit the enemy before the world.
		UTIL_TraceLine( vecSrc, m_hEnemy->BodyTarget( vecSrc ), ignore_monsters, ignore_glass, ENT( pev ), &tr );

		if( tr.flFraction == 1.0 )
			return TRUE;
	}

	return FALSE;
}

BOOL CAlienShip::CheckRangeAttack2( float flDot, float flDist )
{
	return FALSE; // no secondary attack, maybe create one?
}


void CAlienShip::PainSound( void )
{
	switch( RANDOM_LONG( 0, 4 ) )
	{
	case 0: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit1.wav", 1, ATTN_NORM ); break;
	case 1: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit2.wav", 1, ATTN_NORM ); break;
	case 2: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit3.wav", 1, ATTN_NORM ); break;
	case 3: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit4.wav", 1, ATTN_NORM ); break;
	case 4: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_hit5.wav", 1, ATTN_NORM ); break;
	}
}

void CAlienShip::AlertSound( void )
{
	//	switch(RANDOM_LONG(0,2))
	//	{
	//	case 0: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_alert1.wav", 1, ATTN_NORM ); break;
	//	case 1: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_alert2.wav", 1, ATTN_NORM ); break;
	//	case 2: EMIT_SOUND( edict(), CHAN_STATIC, "drone/drone_alert3.wav", 1, ATTN_NORM ); break;
	//	}
}

void CAlienShip::IdleSound( void )
{
	// no sounds...yet?
}

void CAlienShip::TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType )
{
	if( HasSpawnFlags( SF_MONSTER_NODAMAGE ) )
		return;

	if( HasSpawnFlags( SF_MONSTER_NOPLAYERDAMAGE ) && pevAttacker && (pevAttacker->flags & FL_CLIENT) )
		return;

	if( RANDOM_LONG( 0, 3 ) == 0 )
		UTIL_Ricochet( ptr->vecEndPos, 1.0 );

	UTIL_Sparks( ptr->vecEndPos );

	CSquadMonster::TraceAttack( pevAttacker, flDamage, vecDir, ptr, bitsDamageType );
}

int CAlienShip::TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType )
{
	if( HasSpawnFlags( SF_MONSTER_NODAMAGE ) )
		return 0;

	if( HasSpawnFlags( SF_MONSTER_NOPLAYERDAMAGE ) && pevAttacker && (pevAttacker->flags & FL_CLIENT) )
		return 0;

	// HACK HACK -- until we fix this.
	if( IsAlive() && !(bitsDamageType & DMG_BURN) )
		PainSound();

	if( FClassnameIs( pevInflictor, "shootball" ) || FClassnameIs( pevInflictor, "playerball" ) )
		flDamage *= 3;

	if( FClassnameIs( pevInflictor, "crossbow_bolt" ) )
		flDamage *= 0.01;

	if( bitsDamageType & DMG_BULLET )
		flDamage *= 0.2;

	if( bitsDamageType & DMG_SHOCK )
		flDamage *= 2;

	int ret = CBaseMonster::TakeDamage( pevInflictor, pevAttacker, flDamage, bitsDamageType );

	if( IsAlive() )
	{
		if( !CriticalDamage && pev->health < pev->max_health * 0.2f )
		{
			EMIT_SOUND_DYN( edict(), CHAN_STATIC, "drone/alienship_lowhp.wav", 1, 0.2, 0, RANDOM_LONG( 90, 110 ) );
			CriticalDamage = true;
		}

		if( FClassnameIs( pevInflictor, "shootball" ) || FClassnameIs( pevInflictor, "playerball" ) )
		{
			Vector vecOrigin = GetAbsOrigin();

			MESSAGE_BEGIN( MSG_PVS, gmsgTempEnt, vecOrigin );
			WRITE_BYTE( TE_SMOKE );
			WRITE_COORD( vecOrigin.x );
			WRITE_COORD( vecOrigin.y );
			WRITE_COORD( vecOrigin.z + 600 );
			WRITE_SHORT( g_sModelIndexSmoke );
			WRITE_BYTE( 100 ); // scale x1.0
			WRITE_BYTE( 10 ); // framerate
			WRITE_BYTE( 30 ); // pos randomize
			MESSAGE_END();

			if( (gpGlobals->time > CriticalHitTime) && (pev->health > pev->max_health * 0.2f) )
			{
				EMIT_SOUND_DYN( edict(), CHAN_STATIC, "drone/alienship_hit.wav", 1, 0.2, 0, RANDOM_LONG( 90, 110 ) );
				CriticalHitTime = gpGlobals->time + 5.0f;
			}

			if( m_bInCombat )
				m_flShootTime += RANDOM_LONG( 5, 10 );
		}
	}

	return ret;
}

void CAlienShip::Killed( entvars_t *pevAttacker, int iGib )
{
	if( HasMemory( bits_MEMORY_KILLED ) )
	{
		CSquadMonster::Killed( pevAttacker, GIB_NEVER );
		return;
	}

	pev->deadflag = DEAD_DEAD;
	FCheckAITrigger();

	pev->renderfx = kRenderFxExplode;
	pev->rendercolor.x = 255;
	pev->rendercolor.y = 0;
	pev->rendercolor.z = 0;
	StopAnimation();
	SetThink( &CBaseEntity::SUB_Remove );

	//------------------------------------------------------------
	Vector position = GetAbsOrigin();
	position.z += 32;
	DroneExplosion( position, 75, 0.1, 250, 4 ); //60 + (i*20)	
	//------------------------------------------------------------	
	Vector vecOrigin = GetAbsOrigin();

	MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, vecOrigin );
	WRITE_BYTE( TE_BREAKMODEL );

	// position
	WRITE_COORD( vecOrigin.x );
	WRITE_COORD( vecOrigin.y );
	WRITE_COORD( vecOrigin.z + 32 );

	// size     (this doesn't seem to change anything at all)
	WRITE_COORD( 16 );
	WRITE_COORD( 16 );
	WRITE_COORD( 16 );

	// velocity
	WRITE_COORD( 0 );
	WRITE_COORD( 0 );
	WRITE_COORD( 0 );

	// randomization of the velocity
	WRITE_BYTE( 25 );

	// Model
	WRITE_SHORT( g_sModelIndexMetalGibs );	//model id#

	// # of shards
	WRITE_BYTE( RANDOM_LONG( 40, 50 ) );

	// duration
	WRITE_BYTE( 20 );// 3.0 seconds

	// flags
	WRITE_BYTE( BREAK_METAL );
	MESSAGE_END();

	// blast effect
	MESSAGE_BEGIN( MSG_PVS, SVC_TEMPENTITY, pev->origin );
	WRITE_BYTE( TE_BEAMCYLINDER );
	WRITE_COORD( pev->origin.x );
	WRITE_COORD( pev->origin.y );
	WRITE_COORD( pev->origin.z );
	WRITE_COORD( pev->origin.x );
	WRITE_COORD( pev->origin.y );
	WRITE_COORD( pev->origin.z + RANDOM_LONG( 400, 800 ) ); // reach damage radius over .2 seconds
	WRITE_SHORT( SpriteExplosion );
	WRITE_BYTE( 0 ); // startframe
	WRITE_BYTE( 0 ); // framerate
	WRITE_BYTE( 4 ); // life
	WRITE_BYTE( 12 );  // width
	WRITE_BYTE( 0 );   // noise
	WRITE_BYTE( 255 );   // r, g, b
	WRITE_BYTE( 255 );   // r, g, b
	WRITE_BYTE( 255 );   // r, g, b
	WRITE_BYTE( 120 ); // brightness
	WRITE_BYTE( 0 );		// speed
	MESSAGE_END();

	CSquadMonster::Killed( pevAttacker, GIB_NEVER );
}

//================================================================================================
// PROJECTILES
//================================================================================================
// diffusion - for monster_alien_soldier
class CAlienZapBall : public CBaseMonster
{
	DECLARE_CLASS( CAlienZapBall, CBaseMonster );

	void Spawn( void );
	void Precache( void );
	void AnimateThink( void );
	void ExplodeTouch( CBaseEntity *pOther );

	DECLARE_DATADESC();
};

LINK_ENTITY_TO_CLASS( alien_energy_ball, CAlienZapBall );

BEGIN_DATADESC( CAlienZapBall )
DEFINE_FUNCTION( AnimateThink ),
DEFINE_FUNCTION( ExplodeTouch ),
END_DATADESC()

void CAlienZapBall::Spawn( void )
{
	Precache();
	// motor
	pev->movetype = MOVETYPE_FLY;
	pev->solid = SOLID_BBOX;

	SET_MODEL( ENT( pev ), "sprites/xspark4.spr" );
	pev->rendermode = kRenderTransAdd;
	pev->rendercolor.x = 255;
	pev->rendercolor.y = 255;
	pev->rendercolor.z = 255;
	pev->iuser3 = -674; // sparkles
	pev->renderamt = 200;
	pev->scale = 0.25;
	pev->dmg = 5;

	UTIL_SetSize( pev, g_vecZero, g_vecZero );

	SetThink( &CAlienZapBall::AnimateThink );
	SetTouch( &CAlienZapBall::ExplodeTouch );

	m_hOwner = Instance( pev->owner );
	pev->dmgtime = gpGlobals->time; // keep track of when ball spawned
	pev->nextthink = gpGlobals->time + 0.1;
}

void CAlienZapBall::Precache( void )
{
	PRECACHE_MODEL( "sprites/xspark4.spr" );
	PRECACHE_SOUND( "weapons/alien_zap1.wav" );
	PRECACHE_SOUND( "weapons/alien_zap2.wav" );
	PRECACHE_SOUND( "weapons/alien_zap3.wav" );
	PRECACHE_SOUND( "weapons/alien_zap4.wav" );
}

void CAlienZapBall::AnimateThink( void )
{
	SetNextThink( 0.1 );

	pev->frame = ((int)pev->frame + 1) % 11;

	if( gpGlobals->time - pev->dmgtime > 5 || GetAbsVelocity().Length() < 10 )
	{
		SetTouch( NULL );
		UTIL_Remove( this );
	}
}

void CAlienZapBall::ExplodeTouch( CBaseEntity *pOther )
{
	TraceResult tr = UTIL_GetGlobalTrace();

	if( pOther->pev->takedamage )
	{
		entvars_t *pevOwner;
		if( m_hOwner )
			pevOwner = m_hOwner->pev;
		else
			pevOwner = pev;

		ClearMultiDamage();
		pOther->TraceAttack( pevOwner, pev->dmg, GetAbsVelocity().Normalize(), &tr, DMG_ENERGYBEAM ); // 5 dmg
		ApplyMultiDamage( pev, pevOwner );
	}

	switch( RANDOM_LONG( 0, 3 ) )
	{
	case 0:
		UTIL_EmitAmbientSound( ENT( pev ), tr.vecEndPos, "weapons/alien_zap1.wav", 0.3, ATTN_NORM, 0, RANDOM_LONG( 95, 105 ) );
		break;
	case 1:
		UTIL_EmitAmbientSound( ENT( pev ), tr.vecEndPos, "weapons/alien_zap2.wav", 0.3, ATTN_NORM, 0, RANDOM_LONG( 95, 105 ) );
		break;
	case 2:
		UTIL_EmitAmbientSound( ENT( pev ), tr.vecEndPos, "weapons/alien_zap3.wav", 0.3, ATTN_NORM, 0, RANDOM_LONG( 95, 105 ) );
		break;
	case 3:
		UTIL_EmitAmbientSound( ENT( pev ), tr.vecEndPos, "weapons/alien_zap4.wav", 0.3, ATTN_NORM, 0, RANDOM_LONG( 95, 105 ) );
		break;
	}

	SetTouch( NULL );
	UTIL_Remove( this );
}

//=======================================================================================================================
// shotgun alien_soldier ================================================================================================
//=======================================================================================================================

class CAlienZapShotgun : public CBaseMonster
{
	DECLARE_CLASS( CAlienZapShotgun, CBaseMonster );

	void Spawn( void );
	void Precache( void );
	void AnimateThink( void );
	void ExplodeTouch( CBaseEntity *pOther );
	int m_iTrail;

	DECLARE_DATADESC();
};

LINK_ENTITY_TO_CLASS( alien_shotgun_ball, CAlienZapShotgun );

BEGIN_DATADESC( CAlienZapShotgun )
DEFINE_FUNCTION( AnimateThink ),
DEFINE_FUNCTION( ExplodeTouch ),
END_DATADESC()

void CAlienZapShotgun::Spawn( void )
{
	Precache();
	// motor
	pev->movetype = MOVETYPE_FLY;
	pev->solid = SOLID_BBOX;

	SET_MODEL( ENT( pev ), "sprites/animglow01.spr" );
	pev->rendermode = kRenderTransAdd;
	pev->rendercolor.x = 200;
	pev->rendercolor.y = 0;
	pev->rendercolor.z = 0;
	pev->iuser3 = -674; // sparkles
	pev->renderamt = 255;
	pev->scale = 1;

	UTIL_SetSize( pev, Vector( -4, -4, 0 ), Vector( 4, 4, 4 ) );

	SetThink( &CAlienZapShotgun::AnimateThink );
	SetTouch( &CAlienZapShotgun::ExplodeTouch );

	m_hOwner = Instance( pev->owner );
	pev->dmgtime = gpGlobals->time; // keep track of when ball spawned
	pev->nextthink = gpGlobals->time + 0.1;

	// create trail
	MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
	WRITE_BYTE( TE_BEAMFOLLOW );
	WRITE_SHORT( entindex() );	// entity
	WRITE_SHORT( m_iTrail );	// model
	WRITE_BYTE( 2 ); // life
	WRITE_BYTE( 10 );  // width
	WRITE_BYTE( pev->rendercolor.x );   // r
	WRITE_BYTE( pev->rendercolor.y );   // g
	WRITE_BYTE( pev->rendercolor.z );   // b
	WRITE_BYTE( 15 );	// brightness
	MESSAGE_END();
}

void CAlienZapShotgun::Precache( void )
{
	PRECACHE_MODEL( "sprites/animglow01.spr" );
	// PRECACHE_SOUND("debris/zap4.wav");
	// PRECACHE_SOUND("weapons/electro4.wav");
	PRECACHE_SOUND( "weapons/alien_zap1.wav" );
	PRECACHE_SOUND( "weapons/alien_zap2.wav" );
	PRECACHE_SOUND( "weapons/alien_zap3.wav" );
	PRECACHE_SOUND( "weapons/alien_zap4.wav" );
	m_iTrail = PRECACHE_MODEL( "sprites/smoke.spr" );
}

void CAlienZapShotgun::AnimateThink( void )
{
	SetNextThink( 0.1 );

	pev->frame = ((int)pev->frame + 1) % 11;

	if( gpGlobals->time - pev->dmgtime > 5 || GetAbsVelocity().Length() < 10 )
	{
		SetTouch( NULL );
		UTIL_Remove( this );
	}
}

void CAlienZapShotgun::ExplodeTouch( CBaseEntity *pOther )
{
	TraceResult tr = UTIL_GetGlobalTrace();

	if( pOther->pev->takedamage )
	{
		entvars_t *pevOwner;
		if( m_hOwner )
		{
			pevOwner = m_hOwner->pev;
		}
		else
		{
			pevOwner = pev;
		}

		ClearMultiDamage();
		pOther->TraceAttack( pevOwner, 6.66f, GetAbsVelocity().Normalize(), &tr, DMG_ENERGYBEAM ); // 6.66 dmg
		ApplyMultiDamage( pev, pevOwner );
	}

	MESSAGE_BEGIN( MSG_PVS, gmsgTempEnt, pev->origin );
	WRITE_BYTE( TE_DLIGHT );
	WRITE_COORD( pev->origin.x );	// X
	WRITE_COORD( pev->origin.y );	// Y
	WRITE_COORD( pev->origin.z );	// Z
	WRITE_BYTE( 16 );		// radius * 0.1
	WRITE_BYTE( 255 );		// r
	WRITE_BYTE( 255 );		// g
	WRITE_BYTE( 255 );		// b
	WRITE_BYTE( 10 );		// time * 10
	WRITE_BYTE( 10 );		// decay * 0.1
	WRITE_BYTE( 100 ); // brightness
	WRITE_BYTE( 0 ); // shadows
	MESSAGE_END();

	switch( RANDOM_LONG( 0, 3 ) )
	{
	case 0:
		UTIL_EmitAmbientSound( ENT( pev ), tr.vecEndPos, "weapons/alien_zap1.wav", 0.3, ATTN_NORM, 0, RANDOM_LONG( 95, 105 ) );
		break;
	case 1:
		UTIL_EmitAmbientSound( ENT( pev ), tr.vecEndPos, "weapons/alien_zap2.wav", 0.3, ATTN_NORM, 0, RANDOM_LONG( 95, 105 ) );
		break;
	case 2:
		UTIL_EmitAmbientSound( ENT( pev ), tr.vecEndPos, "weapons/alien_zap3.wav", 0.3, ATTN_NORM, 0, RANDOM_LONG( 95, 105 ) );
		break;
	case 3:
		UTIL_EmitAmbientSound( ENT( pev ), tr.vecEndPos, "weapons/alien_zap4.wav", 0.3, ATTN_NORM, 0, RANDOM_LONG( 95, 105 ) );
		break;
	}

	UTIL_DoSparkNoSound( pev, tr.vecEndPos );

	SetTouch( NULL );
	UTIL_Remove( this );
}

//==========================================================================================================================
// grenade launcher for alien_soldier ======================================================================================
//==========================================================================================================================
class CAlienSuperBall : public CBaseMonster
{
	DECLARE_CLASS( CAlienSuperBall, CBaseMonster );

	void Spawn( void );
	void Precache( void );
	void HuntThink( void );
	void DieThink( void );
	void BounceTouch( CBaseEntity *pOther );
	void MovetoTarget( Vector vecTarget );
	void Crawl( void );
	int m_flNextAttack;
	int m_iSoundState;
	Vector m_vecIdeal;
	int m_iTrail;

	DECLARE_DATADESC();
};
LINK_ENTITY_TO_CLASS( alien_super_ball, CAlienSuperBall );

BEGIN_DATADESC( CAlienSuperBall )
	DEFINE_FUNCTION( HuntThink ),
	DEFINE_FUNCTION( DieThink ),
	DEFINE_FUNCTION( BounceTouch ),
END_DATADESC()

void CAlienSuperBall::Spawn( void )
{
	Precache();
	// motor
	pev->movetype = MOVETYPE_FLY;
	pev->solid = SOLID_BBOX;

	SET_MODEL( ENT( pev ), "sprites/animglow01.spr" );
	pev->rendermode = kRenderTransAdd;
	pev->rendercolor.x = 0;
	pev->rendercolor.y = 100;
	pev->rendercolor.z = 255;
	pev->renderamt = 255;
	pev->scale = 1.0;
	pev->iuser3 = -674; // sparkles

	//	UTIL_SetSize( pev, g_vecZero, g_vecZero );
	UTIL_SetSize( pev, Vector( -18, -18, -18 ), Vector( 18, 18, 18 ) );

	SetThink( &CAlienSuperBall::HuntThink );
	SetTouch( &CAlienSuperBall::BounceTouch );

	m_vecIdeal = Vector( 0, 0, 0 );

	pev->nextthink = gpGlobals->time + 0.1;

	m_hOwner = Instance( pev->owner );
	pev->dmgtime = gpGlobals->time;

	// create trail
	MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
		WRITE_BYTE( TE_BEAMFOLLOW );
		WRITE_SHORT( entindex() );	// entity
		WRITE_SHORT( m_iTrail );	// model
		WRITE_BYTE( 2 ); // life
		WRITE_BYTE( 15 );  // width
		WRITE_BYTE( pev->rendercolor.x );   // r
		WRITE_BYTE( pev->rendercolor.y );   // g
		WRITE_BYTE( pev->rendercolor.z );   // b
		WRITE_BYTE( 15 );	// brightness
	MESSAGE_END();
}

void CAlienSuperBall::Precache( void )
{
	PRECACHE_MODEL( "sprites/animglow01.spr" );
	PRECACHE_SOUND( "weapons/alien_zap1.wav" );
	PRECACHE_SOUND( "weapons/alien_zap2.wav" );
	PRECACHE_SOUND( "weapons/alien_zap3.wav" );
	PRECACHE_SOUND( "weapons/alien_zap4.wav" );
	PRECACHE_SOUND( "weapons/alien_superball.wav" );
	m_iTrail = PRECACHE_MODEL( "sprites/smoke.spr" );
}

void CAlienSuperBall::HuntThink( void )
{
	if( pev->deadflag == DEAD_NO )
	{
		if( m_iSoundState == 0 )
			m_iSoundState = SND_CHANGE_PITCH; // hack for going through level transitions		
		else
		{
			CBaseEntity *pPlayer = NULL;

			pPlayer = UTIL_FindEntityByClassname( NULL, "player" );
			// UNDONE: this needs to send different sounds to every player for multiplayer.	
			if( pPlayer )
			{

				float pitch = DotProduct( GetAbsVelocity() - pPlayer->GetAbsVelocity(), (pPlayer->GetAbsOrigin() - GetAbsOrigin()).Normalize() );

				pitch = (int)(100 + pitch / 50.0);

				if( pitch > 250 )
					pitch = 250;
				if( pitch < 50 )
					pitch = 50;
				if( pitch == 100 )
					pitch = 101;

				EMIT_SOUND_DYN( ENT( pev ), CHAN_STATIC, "weapons/alien_superball.wav", 0.5, 1.5, SND_CHANGE_PITCH | SND_CHANGE_VOL, pitch ); //0.5 volume, 1.5 radius
			}
		}
	}

	SetNextThink( 0.1 );
	pev->renderamt -= 5;
	Vector vecOrigin = GetAbsOrigin();

	// check world boundaries
	if( gpGlobals->time - pev->dmgtime > 5 || pev->renderamt < 64 || !m_hEnemy || !m_hOwner || !IsInWorld( FALSE ) )
	{
		SetTouch( NULL );
		STOP_SOUND( ENT( pev ), CHAN_STATIC, "weapons/alien_superball.wav" );
		UTIL_Remove( this );
		return;
	}

	MovetoTarget( m_hEnemy->Center() );

	if( (m_hEnemy->Center() - GetAbsOrigin()).Length() < 80 )
	{
		TraceResult tr;

		UTIL_TraceLine( GetAbsOrigin(), m_hEnemy->Center(), dont_ignore_monsters, ENT( pev ), &tr );

		CBaseEntity *pEntity = CBaseEntity::Instance( tr.pHit );
		if( pEntity != NULL && pEntity->pev->takedamage )
		{
			ClearMultiDamage();
			// 15 instead of gSkillData.controllerDmgZap
			pEntity->TraceAttack( m_hOwner->pev, 15, GetAbsVelocity().Normalize(), &tr, DMG_SHOCK );
			ApplyMultiDamage( pev, m_hOwner->pev );
		}
		// fire a lightning
		MESSAGE_BEGIN( MSG_BROADCAST, SVC_TEMPENTITY );
			WRITE_BYTE( TE_BEAMENTPOINT );
			WRITE_SHORT( entindex() );
			WRITE_COORD( tr.vecEndPos.x );
			WRITE_COORD( tr.vecEndPos.y );
			WRITE_COORD( tr.vecEndPos.z );
			WRITE_SHORT( g_sModelIndexLaser );
			WRITE_BYTE( 0 ); // frame start
			WRITE_BYTE( 10 ); // framerate
			WRITE_BYTE( 3 ); // life
			WRITE_BYTE( 10 );  // width
			WRITE_BYTE( 150 );   // noise
			WRITE_BYTE( 255 );   // r, g, b
			WRITE_BYTE( 255 );   // r, g, b
			WRITE_BYTE( 255 );   // r, g, b
			WRITE_BYTE( 150 );	// brightness
			WRITE_BYTE( 10 );		// speed
		MESSAGE_END();

		// emit a light on impact
		MESSAGE_BEGIN( MSG_PVS, gmsgTempEnt, pev->origin );
			WRITE_BYTE( TE_DLIGHT );
			WRITE_COORD( pev->origin.x );	// X
			WRITE_COORD( pev->origin.y );	// Y
			WRITE_COORD( pev->origin.z );	// Z
			WRITE_BYTE( 16 );		// radius * 0.1
			WRITE_BYTE( 255 );		// r
			WRITE_BYTE( 255 );		// g
			WRITE_BYTE( 255 );		// b
			WRITE_BYTE( 10 );		// time * 10
			WRITE_BYTE( 15 );		// decay * 0.1
			WRITE_BYTE( 100 ); // brightness
			WRITE_BYTE( 0 ); // shadows
		MESSAGE_END();

		switch( RANDOM_LONG( 0, 3 ) )
		{
		case 0:
			UTIL_EmitAmbientSound( ENT( pev ), tr.vecEndPos, "weapons/alien_zap1.wav", 0.3, ATTN_NORM, 0, RANDOM_LONG( 95, 105 ) );
			break;
		case 1:
			UTIL_EmitAmbientSound( ENT( pev ), tr.vecEndPos, "weapons/alien_zap2.wav", 0.3, ATTN_NORM, 0, RANDOM_LONG( 95, 105 ) );
			break;
		case 2:
			UTIL_EmitAmbientSound( ENT( pev ), tr.vecEndPos, "weapons/alien_zap3.wav", 0.3, ATTN_NORM, 0, RANDOM_LONG( 95, 105 ) );
			break;
		case 3:
			UTIL_EmitAmbientSound( ENT( pev ), tr.vecEndPos, "weapons/alien_zap4.wav", 0.3, ATTN_NORM, 0, RANDOM_LONG( 95, 105 ) );
			break;
		}

		UTIL_ScreenShake( GetAbsOrigin(), 15.0, 150.0, 1.0, 500, true );

		//		m_flNextAttack = gpGlobals->time + 3.0;

		SetThink( &CAlienSuperBall::DieThink );
		pev->nextthink = gpGlobals->time + 0.3;
	}
}

void CAlienSuperBall::DieThink( void )
{
	STOP_SOUND( ENT( pev ), CHAN_STATIC, "weapons/alien_superball.wav" );
	UTIL_Remove( this );
}

void CAlienSuperBall::MovetoTarget( Vector vecTarget )
{
	// accelerate
	float flSpeed = m_vecIdeal.Length();
	if( flSpeed == 0 )
	{
		m_vecIdeal = GetAbsVelocity();
		flSpeed = m_vecIdeal.Length();
	}

	if( flSpeed > 400 )
	{
		m_vecIdeal = m_vecIdeal.Normalize() * 400;
	}
	m_vecIdeal = m_vecIdeal + (vecTarget - GetAbsOrigin()).Normalize() * 100;
	SetAbsVelocity( m_vecIdeal );
}

void CAlienSuperBall::BounceTouch( CBaseEntity *pOther )
{
	Vector vecDir = m_vecIdeal.Normalize();

	TraceResult tr = UTIL_GetGlobalTrace();

	float n = -DotProduct( tr.vecPlaneNormal, vecDir );

	vecDir = 2.0 * tr.vecPlaneNormal * n + vecDir;

	m_vecIdeal = vecDir * m_vecIdeal.Length();
}