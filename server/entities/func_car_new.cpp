#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "player.h"
#include "studio.h"
#include "game/game.h"
#include "weapons/weapons.h"

#define STANCE_GAIN 6.0f // stance change (degrees) from resting to fully compressed or hanging
#define MAX_WHEEL_LEAN 25.0f
#define TURRET_PITCH_LIMIT 30.0f // degrees up and down, relative to the car

void CCarNew::SetView( const edict_t *a, const edict_t *b )
{
	//	ALERT( at_console, "SET VIEW\n" );
	SET_VIEW( a, b );
}

const char *CCarNew::pTireSounds[] =
{
	"func_car/tires/default.wav",
	"func_car/tires/dirt.wav",
	"func_car/tires/grass.wav",
	"func_car/tires/gravel.wav",
	"func_car/tires/snow.wav",
	"func_car/tires/wood.wav",
	"func_car/tires/water.wav",
	"func_car/tires/brake_dirt.wav",
	"func_car/tires/brake_asphalt.wav",
};

const char *CCarNew::pExhaustPopSounds[] =
{
	"func_car/pop01.wav",
	"func_car/pop02.wav",
	"func_car/pop03.wav",
};

LINK_ENTITY_TO_CLASS( func_car_new, CCarNew );

BEGIN_DATADESC( CCarNew )
	DEFINE_FIELD( m_iszWheelModel, FIELD_STRING ),
	DEFINE_FIELD( m_iszRearWheelModel, FIELD_STRING ),
	DEFINE_FIELD( m_iszDriverMdl, FIELD_STRING ),
	DEFINE_FIELD( m_iszEngineSnd, FIELD_STRING ),
	DEFINE_FIELD( m_iszIdleSnd, FIELD_STRING ),
	DEFINE_FIELD( m_flFrontRadius, FIELD_FLOAT ),
	DEFINE_FIELD( m_flRearRadius, FIELD_FLOAT ),
	DEFINE_FIELD( m_flWheelScale, FIELD_FLOAT ),
	DEFINE_FIELD( m_flWheelWidth, FIELD_FLOAT ),
	DEFINE_FIELD( m_flFrontStance, FIELD_FLOAT ),
	DEFINE_FIELD( m_flRearStance, FIELD_FLOAT ),
	DEFINE_FIELD( m_flTravel, FIELD_FLOAT ),
	DEFINE_FIELD( m_flMaxSpeed, FIELD_FLOAT ),
	DEFINE_FIELD( m_flMaxSpeedBackwards, FIELD_FLOAT ),
	DEFINE_FIELD( m_flAccelRate, FIELD_FLOAT ),
	DEFINE_FIELD( m_flBackAccelRate, FIELD_FLOAT ),
	DEFINE_FIELD( m_flBrakeRate, FIELD_FLOAT ),
	DEFINE_FIELD( m_flMaxSteer, FIELD_FLOAT ),
	DEFINE_FIELD( m_flGrip, FIELD_FLOAT ),
	DEFINE_FIELD( m_flComHeight, FIELD_FLOAT ),
	DEFINE_FIELD( m_hDriver, FIELD_EHANDLE ),
	DEFINE_FIELD( m_hDriverMdl, FIELD_EHANDLE ),
	DEFINE_FIELD( m_hCamera, FIELD_EHANDLE ),
	DEFINE_FIELD( m_iszCamera2, FIELD_STRING ),
	DEFINE_FIELD( m_hCamera2, FIELD_EHANDLE ),
	DEFINE_ARRAY( m_hWheel, FIELD_EHANDLE, 4 ),
	DEFINE_ARRAY( m_vecWheelPos, FIELD_VECTOR, 4 ),
	DEFINE_FIELD( m_vecWheelCenter, FIELD_VECTOR ),
	DEFINE_FIELD( m_bReady, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_flSteer, FIELD_FLOAT ),
	DEFINE_FIELD( m_hTankTower, FIELD_EHANDLE ),
	DEFINE_FIELD( m_iszTankTower, FIELD_STRING ),
	DEFINE_FIELD( m_flTankTowerRotationOffset, FIELD_FLOAT ),
	DEFINE_FIELD( IsHeli, FIELD_BOOLEAN ),
	DEFINE_FIELD( IsBoat, FIELD_BOOLEAN ),
	DEFINE_FIELD( m_flCameraModeAddDist, FIELD_FLOAT ),
	DEFINE_FIELD( m_flTmpCameraModeAddDist, FIELD_FLOAT ),
	DEFINE_FIELD( m_vecCameraAngles, FIELD_VECTOR ),
	DEFINE_FIELD( m_flCameraHeight, FIELD_FLOAT ),
	DEFINE_FIELD( m_flCameraDistance, FIELD_FLOAT ),
	DEFINE_FIELD( m_vecCamera2LocalOrigin, FIELD_VECTOR ),
	DEFINE_FIELD( m_vecCamera2LocalAngles, FIELD_VECTOR ),
	DEFINE_FIELD( surf_DirtMult, FIELD_FLOAT ),
	DEFINE_FIELD( surf_GrassMult, FIELD_FLOAT ),
	DEFINE_FIELD( surf_GravelMult, FIELD_FLOAT ),
	DEFINE_FIELD( surf_SnowMult, FIELD_FLOAT ),
	DEFINE_FIELD( surf_WoodMult, FIELD_FLOAT ),
	DEFINE_FIELD( m_flMaxCamera2Sway, FIELD_FLOAT ),
	DEFINE_ARRAY( m_hExhaust, FIELD_EHANDLE, 2 ),
	DEFINE_ARRAY( m_iszExhaust, FIELD_STRING, 2 ),
	DEFINE_FIELD( m_iGearStep, FIELD_INTEGER ),
	DEFINE_FIELD( m_iLastGear, FIELD_INTEGER ),
	DEFINE_FIELD( m_iMaxGears, FIELD_INTEGER ),
	DEFINE_FIELD( m_flShiftingTime, FIELD_FLOAT ),
	DEFINE_FIELD( m_bBroken, FIELD_BOOLEAN ),
	DEFINE_FUNCTION( Setup ),
	DEFINE_FUNCTION( CarThink ),
END_DATADESC()

bool CCarNew::bBack( void )
{
	if( !m_hDriver )
		return false;

	if( m_hDriver->pev->button & IN_BACK )
		return true;

	return false;
}

bool CCarNew::bForward( void )
{
	if( !m_hDriver )
		return false;

	if( m_hDriver->pev->button & IN_FORWARD )
		return true;

	return false;
}

bool CCarNew::bLeft( void )
{
	if( !m_hDriver )
		return false;

	if( m_hDriver->pev->button & IN_MOVELEFT )
		return true;

	return false;
}

bool CCarNew::bRight( void )
{
	if( !m_hDriver )
		return false;

	if( m_hDriver->pev->button & IN_MOVERIGHT )
		return true;

	return false;
}

bool CCarNew::bUp( void )
{
	if( !m_hDriver )
		return false;

	if( m_hDriver->pev->button & IN_JUMP )
		return true;

	return false;
}

bool CCarNew::bDown( void )
{
	if( !m_hDriver )
		return false;

	if( m_hDriver->pev->button & IN_DUCK )
		return true;

	return false;
}

void CCarNew::KeyValue( KeyValueData *pkvd )
{
	const char *key = pkvd->szKeyName;
	string_t *pString = NULL;
	float *pFloat = NULL;
	int *pInt = NULL;

	if( FStrEq( key, "wheelmodel" ) ) pString = &m_iszWheelModel;
	else if( FStrEq( key, "rearwheelmodel" ) ) pString = &m_iszRearWheelModel;
	else if( FStrEq( key, "drivermdl" ) ) pString = &m_iszDriverMdl;
	else if( FStrEq( key, "frontwheelradius" ) ) pFloat = &m_flFrontRadius;
	else if( FStrEq( key, "rearwheelradius" ) ) pFloat = &m_flRearRadius;
	else if( FStrEq( key, "wheelscale" ) ) pFloat = &m_flWheelScale;
	else if( FStrEq( key, "wheelwidth" ) ) pFloat = &m_flWheelWidth;
	else if( FStrEq( key, "frontstance" ) ) pFloat = &m_flFrontStance;
	else if( FStrEq( key, "rearstance" ) ) pFloat = &m_flRearStance;
	else if( FStrEq( key, "suspension" ) ) pFloat = &m_flTravel;
	else if( FStrEq( key, "maxspeed" ) ) pFloat = &m_flMaxSpeed;
	else if( FStrEq( key, "maxspeedback" ) ) pFloat = &m_flMaxSpeedBackwards;
	else if( FStrEq( key, "accel" ) ) pFloat = &m_flAccelRate;
	else if( FStrEq( key, "backaccel" ) ) pFloat = &m_flBackAccelRate;
	else if( FStrEq( key, "brakerate" ) ) pFloat = &m_flBrakeRate;
	else if( FStrEq( key, "maxturn" ) ) pFloat = &m_flMaxSteer;
	else if( FStrEq( key, "grip" ) ) pFloat = &m_flGrip;
	else if( FStrEq( key, "comheight" ) ) pFloat = &m_flComHeight;
	else if( FStrEq( key, "camera2" ) ) pString = &m_iszCamera2;
	else if( FStrEq( key, "tank_tower" ) ) pString = &m_iszTankTower;
	else if( FStrEq( key, "tank_tower_rot_offset" ) ) pFloat = &m_flTankTowerRotationOffset;
	else if( FStrEq( key, "camheight" ) ) pFloat = &m_flCameraHeight;
	else if( FStrEq( key, "camdistance" ) ) pFloat = &m_flCameraDistance;
	else if( FStrEq( key, "surfdirt" ) ) pFloat = &surf_DirtMult;
	else if( FStrEq( key, "surfgrass" ) ) pFloat = &surf_GrassMult;
	else if( FStrEq( key, "surfgravel" ) ) pFloat = &surf_GravelMult;
	else if( FStrEq( key, "surfsnow" ) ) pFloat = &surf_SnowMult;
	else if( FStrEq( key, "surfwood" ) ) pFloat = &surf_WoodMult;
	else if( FStrEq( key, "maxcam2sway" ) ) pFloat = &m_flMaxCamera2Sway;
	else if( FStrEq( key, "exhaust1" ) ) pString = &m_iszExhaust[0];
	else if( FStrEq( key, "exhaust2" ) ) pString = &m_iszExhaust[1];
	else if( FStrEq( key, "maxgears" ) ) pInt = &m_iMaxGears;
	else if( FStrEq( key, "enginesnd" ) ) pString = &m_iszEngineSnd;
	else if( FStrEq( key, "idlesnd" ) ) pString = &m_iszIdleSnd;
	else if( FStrEq( key, "shiftingtime" ) ) pFloat = &m_flShiftingTime;

	if( pString )
	{
		*pString = ALLOC_STRING( pkvd->szValue );
	}
	else if( pFloat )
	{
		*pFloat = Q_atof( pkvd->szValue );
	}
	else if( pInt )
	{
		*pInt = Q_atoi( pkvd->szValue );
	}
	else
	{
		BaseClass::KeyValue( pkvd );
		return;
	}

	pkvd->fHandled = TRUE;
}

void CCarNew::Precache( void )
{
	if( pev->model ) PRECACHE_MODEL( STRING( pev->model ));
	if( m_iszWheelModel ) PRECACHE_MODEL( STRING( m_iszWheelModel ));
	if( m_iszRearWheelModel ) PRECACHE_MODEL( STRING( m_iszRearWheelModel ));
	m_bViewSet = false;
	m_flMouseTouchedON = 0;
	m_flMouseTouchedOFF = 0;
	m_bCamUnlocked = false;
	m_edLastViewEnt = NULL;
	m_flCameraMoving = 0.0f;

	PRECACHE_MODEL( "sprites/muzzleflash2.spr" ); // exhaust pops
	PRECACHE_SOUND_FOLDER( "func_car" );
	PRECACHE_SOUND_FOLDER( "func_car/tires" );

	if( m_iszEngineSnd )
		PRECACHE_SOUND( (char *)STRING( m_iszEngineSnd ) );

	if( m_iszIdleSnd )
		PRECACHE_SOUND( (char *)STRING( m_iszIdleSnd ) );
}

void CCarNew::Spawn( void )
{
	if( !pev->model || !m_iszWheelModel || !WorldPhysic->Initialized( ))
	{
		ALERT( at_error, "func_car_new: needs model, wheelmodel and physics\n" );
		UTIL_Remove( this );
		return;
	}

	Precache();

	IsBoat = false;
	IsHeli = false;

	if( !m_iszRearWheelModel ) m_iszRearWheelModel = m_iszWheelModel;
	if( m_flFrontRadius <= 0 ) m_flFrontRadius = 16;
	if( m_flRearRadius <= 0 ) m_flRearRadius = m_flFrontRadius;
	if( m_flWheelScale <= 0 ) m_flWheelScale = 1;
	if( m_flWheelWidth <= 0 ) m_flWheelWidth = 10;
	if( m_flTravel <= 0 ) m_flTravel = 8;
	if( m_flMaxSpeed <= 0 ) m_flMaxSpeed = 120; // km/h
	if( m_flMaxSpeedBackwards <= 0 ) m_flMaxSpeedBackwards = 30; // km/h
	if( m_flAccelRate <= 0 ) m_flAccelRate = 350;
	if( m_flBackAccelRate <= 0 ) m_flBackAccelRate = 200;
	if( m_flBrakeRate <= 0 ) m_flBrakeRate = 250;
	if( m_flMaxSteer <= 0 ) m_flMaxSteer = 32;
	if( m_flGrip <= 0 ) m_flGrip = 1.2f;
	if( m_flShiftingTime <= 0 ) m_flShiftingTime = 0.2f;
	if( !m_iMaxGears )
		m_iMaxGears = 5;
	else if( m_iMaxGears > 7 )
		m_iMaxGears = 7;
	m_flShiftStartTime = 0.0f;
	m_bShifting = false;
	m_flCameraBrakeOffsetX = 0.0f;
	m_flTurboAccum = 0.0f;

	if( !surf_DirtMult )
		surf_DirtMult = 1.0f;
	if( !surf_GrassMult )
		surf_GrassMult = 1.0f;
	if( !surf_GravelMult )
		surf_GravelMult = 1.0f;
	if( !surf_SnowMult )
		surf_SnowMult = 1.0f;
	if( !surf_WoodMult )
		surf_WoodMult = 1.0f;

	pev->movetype = MOVETYPE_PHYSIC;
	pev->solid = SOLID_CUSTOM;
	pev->takedamage = DAMAGE_YES;
	SET_MODEL( edict(), STRING( pev->model ));

	Vector mins = g_vecZero, maxs = g_vecZero;
	UTIL_GetModelBounds( pev->modelindex, mins, maxs );
	const float x = Q_max( fabs( mins.x ), fabs( maxs.x ));
	const float y = Q_max( fabs( mins.y ), fabs( maxs.y ));
	const float r = sqrt( x * x + y * y );
	UTIL_SetSize( pev, Vector( -r, -r, mins.z ), Vector( r, r, maxs.z ));
	UTIL_SetOrigin( this, GetLocalOrigin( ));

	// convert km/h to units, they are just for mapper's convenicence
	m_flMaxSpeed *= 15.0f;
	m_flMaxSpeedBackwards *= 15.0f;
	m_iGearStep = m_flMaxSpeed / m_iMaxGears;

	SetThink( &CCarNew::Setup );
	SetNextThink( 0.1f );
}

// model space positions of the first 4 attachments, posed like frame 0 of sequence 0.
// The animation matters: studiomdl usually keeps a 90 degree turn of the root bone there
bool CCarNew::ReadWheelPositions( void )
{
	studiohdr_t *phdr = (studiohdr_t *)GET_MODEL_PTR( edict( ));
	if( !phdr || phdr->numattachments < 4 )
		return false;

	mstudioattachment_t *att = (mstudioattachment_t *)((byte *)phdr + phdr->attachmentindex);
	mstudiobone_t *bones = (mstudiobone_t *)((byte *)phdr + phdr->boneindex);
	mstudioseqdesc_t *seq = (mstudioseqdesc_t *)((byte *)phdr + phdr->seqindex);
	mstudioanim_t *anim = (mstudioanim_t *)((byte *)phdr + seq->animindex);
	m_vecWheelCenter = g_vecZero;

	for( int i = 0; i < 4; i++ )
	{
		Vector p = att[i].org;
		for( int b = att[i].bone; b != -1; b = bones[b].parent )
		{
			Vector pos;
			Radian angle;
			Vector4D q;
			for( int j = 0; j < 6; j++ )
			{
				float value = bones[b].value[j];
				if( anim[b].offset[j] )
				{
					// [0] is the run header, [1] is the value at frame 0
					mstudioanimvalue_t *frames = (mstudioanimvalue_t *)((byte *)&anim[b] + anim[b].offset[j]);
					value += frames[1].value * bones[b].scale[j];
				}
				if( j < 3 ) pos[j] = value;
				else angle[j - 3] = value;
			}
			AngleQuaternion( angle, q );
			p = matrix3x4( pos, q ).VectorTransform( p );
		}
		m_vecWheelPos[i] = p * pev->scale;
		m_vecWheelCenter += m_vecWheelPos[i] * 0.25f;
	}
	return true;
}

void CCarNew::Setup( void )
{
	if( !pev->scale || pev->scale <= 0.0f )
		pev->scale = 1.0f;

	if( !ReadWheelPositions( ))
	{
		ALERT( at_error, "func_car \"%s\": the chassis model needs 4 attachments\n", GetTargetname() );
		UTIL_Remove( this );
		return;
	}

	for( int i = 0; i < 4; i++ )
	{
		const bool front = m_vecWheelPos[i].x > m_vecWheelCenter.x;
		CBaseEntity *pWheel = CBaseEntity::Create( "info_target", GetAbsOrigin(), GetAbsAngles(), edict( ));
		SET_MODEL( pWheel->edict(), STRING( front ? m_iszWheelModel : m_iszRearWheelModel ));
		// not MOVETYPE_NONE: the client must interpolate it like the car body
		pWheel->pev->movetype = MOVETYPE_NOCLIP;
		pWheel->pev->solid = SOLID_NOT;
		pWheel->pev->scale = m_flWheelScale;
		pWheel->pev->iuser2 = (front ? m_flFrontRadius : m_flRearRadius) + 5; // how far the tire sound code looks for the ground
		pWheel->SetParent( this );
		pWheel->SetLocalOrigin( m_vecWheelPos[i] );
		m_hWheel[i] = pWheel;
	}

	m_hCamera = CBaseEntity::Create( "info_target", GetAbsOrigin(), GetAbsAngles(), edict( ));

	if( m_hCamera )
	{
		m_hCamera->SetNullModel();
		m_hCamera->pev->movetype = MOVETYPE_NOCLIP; // MOVETYPE_NONE isn't interpolated
		m_hCamera->pev->effects |= EF_SKIPPVS;
		m_hCamera->pev->iuser3 = -673;
	}
	else
	{
		ALERT( at_error, "func_car \"%s\": can't create main camera!\n", GetTargetname() );
		UTIL_Remove( this );
		return;
	}

	if( !m_flCameraHeight )
	{
		// get camera distance according to model bounds
		Vector mins = g_vecZero;
		Vector maxs = g_vecZero;
		UTIL_GetModelBounds( pev->modelindex, mins, maxs );
		m_flCameraHeight = (int)(fabs( mins.z - maxs.z ) * pev->scale);
	}

	if( !m_flCameraDistance )
	{
		// get camera distance according to model bounds
		Vector mins = g_vecZero;
		Vector maxs = g_vecZero;
		UTIL_GetModelBounds( pev->modelindex, mins, maxs );
		m_flCameraDistance = (int)((mins - maxs).Length() * pev->scale);
	}

	m_hCamera2 = NULL;
	if( m_iszCamera2 )
	{
		m_hCamera2 = UTIL_FindEntityByTargetname( NULL, STRING( m_iszCamera2 ) );
		if( m_hCamera2 )
		{
			if( !m_hCamera2->m_iParent )
				m_hCamera2->SetParent( this );
			m_hCamera2->SetNullModel();
			m_hCamera2->pev->movetype = MOVETYPE_NOCLIP;
			m_vecCamera2LocalOrigin = m_hCamera2->GetLocalOrigin();
			m_vecCamera2LocalAngles = m_hCamera2->GetLocalAngles();
		}
	}

	m_hDriverMdl = NULL;
	if( m_iszDriverMdl )
	{
		m_hDriverMdl = UTIL_FindEntityByTargetname( NULL, STRING( m_iszDriverMdl ));
		if( m_hDriverMdl != NULL )
		{
			m_hDriverMdl->pev->effects |= EF_NODRAW;
			m_hDriverMdl->pev->movetype = MOVETYPE_NOCLIP;
			if( !m_hDriverMdl->m_iParent )
				m_hDriverMdl->SetParent( this );
		}
	}

	m_hTankTower = NULL;
	if( m_iszTankTower )
	{
		m_hTankTower = UTIL_FindEntityByTargetname( NULL, STRING( m_iszTankTower ) );
		if( m_hTankTower )
		{
			m_hTankTower->pev->movetype = MOVETYPE_NOCLIP;
			if( !m_hTankTower->m_iParent )
				m_hTankTower->SetParent( this );
		}
	}

	m_flExhaustNumPops = 0.0f;
	m_hExhaust[0] = NULL;
	m_hExhaust[1] = NULL;
	if( m_iszExhaust[0] )
	{
		m_hExhaust[0] = UTIL_FindEntityByTargetname( NULL, STRING( m_iszExhaust[0] ) );
		if( m_hExhaust[0] && m_iszExhaust[1] )
			m_hExhaust[1] = UTIL_FindEntityByTargetname( NULL, STRING( m_iszExhaust[1] ) );

		if( m_hExhaust[0] )
		{
			SET_MODEL( m_hExhaust[0]->edict(), "sprites/muzzleflash2.spr" );
			m_hExhaust[0]->pev->rendermode = kRenderTransAdd;
			m_hExhaust[0]->pev->scale = 0.1f;
			m_hExhaust[0]->pev->framerate = 10;
			m_hExhaust[0]->pev->iuser1 = 5; // parallel oriented sprite
			if( !m_hExhaust[0]->m_iParent )
				m_hExhaust[0]->SetParent( this );

			if( m_hExhaust[1] )
			{
				SET_MODEL( m_hExhaust[1]->edict(), "sprites/muzzleflash2.spr" );
				m_hExhaust[1]->pev->rendermode = kRenderTransAdd;
				m_hExhaust[1]->pev->scale = 0.1f;
				m_hExhaust[1]->pev->framerate = 10;
				m_hExhaust[1]->pev->iuser1 = 5; // parallel oriented sprite
				if( !m_hExhaust[1]->m_iParent )
					m_hExhaust[1]->SetParent( this );
			}
		}
	}

	// do this step last, because the car can already rotate before parenting stuff to it
	// one convex hull around the whole model
	m_pUserData = WorldPhysic->CreateBodyFromEntity( this );
	if( !m_pUserData )
	{
		ALERT( at_error, "func_car_new: couldn't create the physics body\n" );
		UTIL_Remove( this );
		return;
	}

	m_bReady = true;
	SetThink( &CCarNew::CarThink );
	SetNextThink( 0 );
}

bool CCarNew::GetRenderTransform( matrix4x4 &out )
{
	if( !m_bHavePrev )
		return false;

	// physics runs at 100 Hz, so the car must be drawn with blended position, between the last two physics steps
	WorldPhysic->BlendTransform( this, m_matPrev, out );
	return true;
}

// suspension and tires. Runs at the fixed physics rate, so it doesn't depend on FPS
void CCarNew::PhysicsStep( float flStep )
{
	if( !m_bReady || !m_pUserData )
		return;

	if( !m_bBodyTuned ) // also needed again after a save is loaded
	{
		Vector com = m_vecWheelCenter;
		com.z += m_flComHeight;
		WorldPhysic->SetCenterOfMass( this, com );
		m_bBodyTuned = true;
	}

	matrix4x4 m;
	WorldPhysic->GetTransform( this, m );
	m_matPrev = m; // the pose before this step
	m_bHavePrev = true;
	const Vector up = m.GetUp();
	const Vector fwd = m.GetForward();

	const float gravity = g_psv_gravity->value;
	const float share = WorldPhysic->GetMass( this ) * 0.25f; // mass carried by one wheel
	const float stiffness = share * gravity / m_flTravel; // rests at the attachments
	const float damping = 1.4f * sqrt( stiffness * share );
	const float surface = m_flSurfaceMult > 0 ? m_flSurfaceMult : 1.0f;
	// the whole engine goes to the wheels that touch something, not a quarter to each
	const float drivenShare = share * 4.0f / Q_max( 1, m_iWheelsOnGround );
	int wheelsOnGround = 0;

	for( int i = 0; i < 4; i++ )
	{
		const float radius = WheelRadius( i );
		const Vector attach = m.VectorTransform( m_vecWheelPos[i] );
		const bool front = m_vecWheelPos[i].x > m_vecWheelCenter.x;

		Vector wheelFwd = fwd;
		if( front )
		{
			const float a = m_flSteer * (M_PI / 180.0f);
			wheelFwd = fwd * cos( a ) + CrossProduct( up, fwd ) * sin( a ); // up x forward = left
		}

		// the axle, tilted by the current lean, so the collision matches what you see
		const Vector wheelLeft = CrossProduct( up, wheelFwd );
		const float lean = m_flWheelLean[i] * (M_PI / 180.0f);
		const Vector axle = wheelLeft * cos( lean ) - up * sin( lean );

		// move a wheel-shaped cylinder from the top of the suspension to the bottom
		const float drop = m_flTravel * 2;
		float distance = drop;
		Vector contact, normal;
		const bool onGround = WorldPhysic->WheelCast( this, attach + up * m_flTravel, axle, up, radius, m_flWheelWidth, drop, distance, contact, normal );
		const float compression = onGround ? drop - distance : 0.0f;

		// stand upright on the surface, plus stance, which grows under load and drops when hanging
		const bool left = m_vecWheelPos[i].y > m_vecWheelCenter.y;
		const float stance = (front ? m_flFrontStance : m_flRearStance)
			+ (bound( 0.0f, compression, drop ) / m_flTravel - 1.0f) * STANCE_GAIN;
		float targetLean = left ? -stance : stance;
		if( onGround )
			targetLean += atan2( DotProduct( normal, wheelLeft ), DotProduct( normal, up )) * (180.0f / M_PI);
		targetLean = bound( -MAX_WHEEL_LEAN, targetLean, MAX_WHEEL_LEAN );
		m_flWheelLean[i] += (targetLean - m_flWheelLean[i]) * Q_min( 1.0f, 12.0f * flStep );

		if( !onGround )
		{
			m_flWheelOffset[i] = -m_flTravel; // hangs in the air
			continue;
		}

		m_flWheelOffset[i] = bound( -m_flTravel, compression - m_flTravel, m_flTravel );
		wheelsOnGround++;

		Vector vel;
		WorldPhysic->GetPointVelocity( this, contact, vel );

		const float spring = Q_max( 0.0f, stiffness * compression - damping * DotProduct( vel, up ));
		if( spring > 0 )
			WorldPhysic->AddImpulse( this, up * (spring * flStep), attach, 1.0f );

		// tire forces
		wheelFwd = (wheelFwd - normal * DotProduct( wheelFwd, normal )).Normalize();
		const Vector wheelSide = CrossProduct( normal, wheelFwd );

		const float speed = DotProduct( vel, wheelFwd );
		const float sideSpeed = DotProduct( vel, wheelSide );
		float side = -sideSpeed * share * Q_min( 1.0f, 25.0f * flStep );
		float drive = 0;

		if( !m_hDriver ) // parked
		{
			drive = -speed * share * Q_min( 1.0f, 25.0f * flStep );
		}
		else if( m_bHandbrake && !front )
		{
			drive = -speed * share * Q_min( 1.0f, 4.0f * flStep );
			side *= 0.3f; // let the rear slide
		}
		else if( m_flThrottle > 0 )
		{
			// gravity * wheelFwd.z cancels the slope, so accel works uphill like on flat ground
			if( speed < -10 ) drive = share * m_flBrakeRate * 2 * flStep; // brake
			else if( speed < m_flMaxSpeed * surface ) drive = drivenShare * Q_max( 0.0f, m_flAccelRate * surface + gravity * wheelFwd.z ) * flStep;
		}
		else if( m_flThrottle < 0 )
		{
			if( speed > 10 ) drive = -share * m_flBrakeRate * 2 * flStep;
			else if( speed > -m_flMaxSpeedBackwards * surface ) drive = drivenShare * Q_min( 0.0f, gravity * wheelFwd.z - m_flBackAccelRate * surface ) * flStep;
		}
		else
			drive = -speed * share * Q_min( 1.0f, 0.4f * flStep ); // rolling resistance

		// a tire can't push harder than friction allows
		// a wheel that barely touches still gets some grip, or a car resting on its belly can't move
		const float limit = m_flGrip * Q_max( spring, share * gravity * 0.5f ) * flStep;
		const float total = sqrt( drive * drive + side * side );
		if( total > limit )
		{
			drive *= limit / total;
			side *= limit / total;
		}

		WorldPhysic->AddImpulse( this, wheelFwd * drive + wheelSide * side, contact, 1.0f );
		m_flWheelSpin[i] = fmod( m_flWheelSpin[i] + speed * flStep / radius * (180.0f / M_PI), 360.0f );
	}

	m_iWheelsOnGround = wheelsOnGround;
}

void CCarNew::CarThink( void )
{
	SetNextThink( 0 );

	pev->sequence = 0; // keep the sequence for now

	if( !GetRenderTransform( m_matCar ))
		WorldPhysic->GetTransform( this, m_matCar );
	UTIL_MakeVectors( GetAbsAngles() );
	const bool bUpsideDown = m_matCar.GetUp().z < -0.1f; // roof tilted more than 90 degrees from upright

	m_flCarSpeed = DotProduct( GetAbsVelocity(), m_matCar.GetForward() ); // negative when reversing
	m_flAbsCarSpeed = fabs( m_flCarSpeed );
	const bool bGoingForward = (m_flCarSpeed > 0.0f);

	float steerInput = 0;
	m_flThrottle = 0;
	m_bHandbrake = false;
	m_bLastPlayerAnglesUpdated = false;
	m_bMouseHasMoved = false;

	if( m_hDriver )
	{
		if( !m_vecLastPlayerAngles ) // adjust after saverestore
			m_vecLastPlayerAngles = m_hDriver->pev->v_angle;

		m_bMouseHasMoved = (m_hDriver->pev->v_angle != m_vecLastPlayerAngles);

		const int buttons = m_hDriver->pev->button;
		if( buttons & IN_FORWARD ) m_flThrottle += 1;
		if( buttons & IN_BACK ) m_flThrottle -= 1;
		if( buttons & IN_MOVELEFT ) steerInput += 1;
		if( buttons & IN_MOVERIGHT ) steerInput -= 1;
		m_bHandbrake = (buttons & IN_JUMP) != 0;

		// the hidden player rides in the middle of the car
		m_hDriver->SetAbsOrigin( m_matCar.VectorTransform( Vector( m_vecWheelCenter.x, m_vecWheelCenter.y, m_vecWheelCenter.z + 36 )));
		m_hDriver->pev->velocity = g_vecZero;
		m_hDriver->pev->vuser1.y = GetAbsVelocity().Length(); // speedometer and motion blur on the client

		float flCameraSwayRate = 0;
		if( m_bSecondaryCamera )
			flCameraSwayRate = m_flMaxCamera2Sway;
		UpdateCamera();

		if( !m_bLastPlayerAnglesUpdated ) // could be updated in the middle of the run for any reasons (probably camera)
			m_vecLastPlayerAngles = m_hDriver->pev->v_angle;
	}

	// less steering at speed
	const float speed = GetAbsVelocity().Length();
	const float AbsCarSpeed = fabs( speed );
	const float target = steerInput * m_flMaxSteer / (1.0f + speed / 500.0f);
	m_flSteer = UTIL_Approach( target, m_flSteer, 90.0f * gpGlobals->frametime );

	for( int i = 0; i < 4; i++ )
	{
		if( !m_hWheel[i] )
			continue;

		const bool front = m_vecWheelPos[i].x > m_vecWheelCenter.x;
		const bool right = m_vecWheelPos[i].y < m_vecWheelCenter.y;
		// steer and camber first, then spin around the tilted axle.
		// Plain angles would apply these in the wrong order and the wheel would wobble
		const float yaw = (right ? 180.0f : 0.0f) + (front ? m_flSteer : 0.0f);
		const float roll = right ? m_flWheelLean[i] : -m_flWheelLean[i]; // right wheels are turned around
		const float spin = right ? -m_flWheelSpin[i] : m_flWheelSpin[i];
		matrix4x4 wheel = matrix4x4( g_vecZero, Vector( 0, yaw, roll ), 1.0f ).ConcatTransforms(
			matrix4x4( g_vecZero, Vector( spin, 0, 0 ), 1.0f ));
		const Vector angles = wheel.GetAngles();

		m_hWheel[i]->SetLocalOrigin( m_vecWheelPos[i] + Vector( 0, 0, m_flWheelOffset[i] ));
		m_hWheel[i]->SetLocalAngles( angles );
	}

	//----------------------------
	// texture sound (tires) and chassis shaking (from dirt etc.)
	//----------------------------
	m_flChassisShake = 0.0f;
	float ChassisShake1 = 0.0f;
	float ChassisShake2 = 0.0f;
	float ChassisShake3 = 0.0f;
	float ChassisShake4 = 0.0f;
	m_flSurfaceMult = 1.0f;
	float surf_Mult1 = 1.0f;
	float surf_Mult2 = 1.0f;
	float surf_Mult3 = 1.0f;
	float surf_Mult4 = 1.0f;

	SetupTireSoundAtSurface( 1, AbsCarSpeed, &ChassisShake1, &surf_Mult1 );
	SetupTireSoundAtSurface( 2, AbsCarSpeed, &ChassisShake2, &surf_Mult2 );
	SetupTireSoundAtSurface( 3, AbsCarSpeed, &ChassisShake3, &surf_Mult3 );
	SetupTireSoundAtSurface( 4, AbsCarSpeed, &ChassisShake4, &surf_Mult4 );

	if( !HasSpawnFlags( SF_CAR_CANTBEDIRTY ) )
	{
		if( AbsCarSpeed > ADDDIRT_SPEED_THRESHOLD )
		{
			// add some dirt on the car based on the amount of dirt on wheels
			// ! only if we are driving with significant speed
			pev->fuser2 = (m_hWheel[0]->pev->fuser2 + m_hWheel[1]->pev->fuser2 + m_hWheel[2]->pev->fuser2 + m_hWheel[3]->pev->fuser2) * 0.25f;
		}
	}

	m_flChassisShake = (ChassisShake1 + ChassisShake2 + ChassisShake3 + ChassisShake4) * 0.25f;
	m_flSurfaceMult = (surf_Mult1 + surf_Mult2 + surf_Mult3 + surf_Mult4) * 0.25f; // used by PhysicsStep

	//----------------------------
	// exhaust fx
	//----------------------------
	// this is not supposed to be on electric cars but if the creator wants that...be my guest!
	int num_exhausts = 0;
	if( m_hExhaust[0] )
	{
		num_exhausts++;
		if( m_hExhaust[1] )
			num_exhausts++;
	}

	if( num_exhausts > 0 )
	{
		// write the smoke velocity and exhaust rate - the client will deal with it using "iuser3" tag
		float smoke_vel = -35.0f;
		if( !bGoingForward )
			smoke_vel = 35.0f;
		const Vector v_smoke_vel = GetAbsVelocity() + gpGlobals->v_forward * smoke_vel;
		for( int i = 0; i < 2; i++ )
		{
			if( m_hExhaust[i] )
			{
				m_hExhaust[i]->pev->vuser1 = v_smoke_vel;
				if( bForward() || bBack() )
					m_hExhaust[i]->pev->fuser1 -= gpGlobals->frametime * (bForward() ? m_flAccelRate : m_flBackAccelRate) * 0.01f;
				else
					m_hExhaust[i]->pev->fuser1 += gpGlobals->frametime * 0.35f;
				m_hExhaust[i]->pev->fuser1 = bound( 0.025f, m_hExhaust[i]->pev->fuser1, 0.1f );
				m_hExhaust[i]->pev->renderamt = 255;
			}
		}

		// accumulate the pops
		if( HasSpawnFlags( SF_CAR_EXHAUSTPOPS ) )
		{
			if( !m_bShifting &&
				(
					m_bHeatingTires
					|| (bForward() && bGoingForward)
					|| (bBack() && !bGoingForward)
					|| (AbsCarSpeed < 5.0f && bUp() && (bForward() || bBack()))
					)
				)
			{
				if( m_flExhaustNumPops < 7.0f )
					m_flExhaustNumPops += gpGlobals->frametime * (bGoingForward ? m_flAccelRate : m_flBackAccelRate) * 0.01f;
				m_flExhaustPopTime = gpGlobals->time + 0.1f;
			}
		}

		// do pop-pop-pop!
		bool candopop = true;
		if( m_bShifting )
		{
			// yes
		}
		else if( bForward() && bGoingForward )
			candopop = false;
		else if( bBack() && !bGoingForward )
			candopop = false;

		if( m_flExhaustNumPops > 0.0f && candopop )
		{
			if( gpGlobals->time > m_flExhaustPopTime )
			{
				if( num_exhausts == 2 ) // alternate
					pCurExhaust = (pCurExhaust == m_hExhaust[0]) ? m_hExhaust[1] : m_hExhaust[0];
				else
					pCurExhaust = m_hExhaust[0];
				pCurExhaust->pev->fuser2 = 1.0f;

				if( POINT_CONTENTS( pCurExhaust->GetAbsOrigin() ) == CONTENTS_WATER )
					pCurExhaust->pev->fuser2 = 0.0f; // don't do pops underwater

				if( pCurExhaust->pev->fuser2 == 1.0f )
				{
					EMIT_SOUND_DYN( pCurExhaust->edict(), CHAN_BODY, pExhaustPopSounds[RANDOM_LONG( 0, SIZEOFARRAY( pExhaustPopSounds ) - 1 )], 1.0, ATTN_NORM, 0, RANDOM_LONG( 80, 120 ) );
					Vector exh_spr_rot = pCurExhaust->GetAbsAngles();
					exh_spr_rot[ROLL] = RANDOM_LONG( 0, 359 );
					pCurExhaust->SetAbsAngles( exh_spr_rot );

					Vector PopLightOrg = pCurExhaust->GetAbsOrigin() - gpGlobals->v_forward * 10; // hack - push it back a little
					MESSAGE_BEGIN( MSG_PVS, gmsgTempEnt, PopLightOrg );
					WRITE_BYTE( TE_DLIGHT );
					WRITE_COORD( PopLightOrg.x );		// origin
					WRITE_COORD( PopLightOrg.y );
					WRITE_COORD( PopLightOrg.z );
					WRITE_BYTE( 5 );	// radius
					WRITE_BYTE( 255 - RANDOM_LONG( 0, 25 ) );	// R
					WRITE_BYTE( 255 - RANDOM_LONG( 0, 25 ) );	// G
					WRITE_BYTE( 180 + RANDOM_LONG( -25, 25 ) );	// B
					WRITE_BYTE( 10 );	// life * 10
					WRITE_BYTE( 25 ); // decay
					WRITE_BYTE( 125 ); // brightness
					WRITE_BYTE( 0 ); // shadows
					MESSAGE_END();
				}
				m_flExhaustPopTime = gpGlobals->time + (RANDOM_FLOAT( 0.1f, 0.5f ) / m_flExhaustNumPops);
				m_flExhaustNumPops -= 1.0f;
			}
		}

		// immediately start fading the sprites out because the sound plays at exactly 1.0f
		for( int i = 0; i < 2; i++ )
		{
			if( m_hExhaust[i] )
			{
				if( m_hExhaust[i]->pev->fuser2 > 0.0f )
					m_hExhaust[i]->pev->fuser2 = UTIL_Approach( 0.0f, m_hExhaust[i]->pev->fuser2, gpGlobals->frametime * 7.0f );

				m_hExhaust[i]->pev->renderamt = 255 * m_hExhaust[i]->pev->fuser2;
			}
		}
	}

	//----------------------------
	// engine sound and gear
	//----------------------------

	if( HasSpawnFlags( SF_CAR_TURBO ) )
	{
		if( (m_flCarSpeed > 0 && bForward()) /*|| (CarSpeed < 0 && bBack())*/ )
		{
			m_flTurboAccum += 0.75f * gpGlobals->frametime;
			m_bCanPlayTurboSound = false;
		}
		else
		{
			m_bCanPlayTurboSound = true;
		}
		m_flTurboAccum = bound( 0.0f, m_flTurboAccum, 1.0f );
		//	ALERT( at_console, "turbo %f\n", TurboAccum );
	}

	bool GearUpdate = false;
	bool Upshifting = false;

	if( m_flCarSpeed <= 5.0f || (m_flCarSpeed > 5.0f && !bBack() && !bUp() && bForward()) ) // do not mess with gears during braking, only shift when gas is pressed
	{
		if( !HasSpawnFlags( SF_CAR_ELECTRIC ) )
		{
			if( !m_bShifting )
			{
				if( m_flCarSpeed < -5.0f )
					m_iGear = 8; // R
				else if( m_flCarSpeed > 5.0f )
				{
					m_iGear = 1 + (int)(AbsCarSpeed / m_iGearStep);
					if( m_iGear > m_iMaxGears )
						m_iGear = m_iMaxGears;
				}

				if( m_iGear == 0 || AbsCarSpeed > 5.0f ) // make HUD update only during valuable speed, to prevent 'back-n-forth' spam
				{
					if( (m_iGear == 8 && m_iLastGear != m_iGear) || (m_iGear == 1 && m_iLastGear == 8) || (m_iGear > m_iLastGear && m_iGear == 1) ) // upshifting to first gear from zero speed, or from reverse?
					{
						// skip shifting sequence, just update the HUD
						m_iLastGear = m_iGear;
						GearUpdate = true;
					}
				}
			}
		}
		else // electric cars only have first gear and reverse
		{
			if( m_iGear == 0 || AbsCarSpeed > 5.0f )
				m_iGear = (m_flCarSpeed > 0) ? 1 : 8;
			if( m_iGear != m_iLastGear )
			{
				m_iLastGear = m_iGear;
				GearUpdate = true;
			}
		}
	}

	if( m_iGear > m_iMaxGears && m_iGear != 8 )
		m_iGear = m_iMaxGears;

	if( m_iLastGear != m_iGear )
	{
		// start the shifting
		if( !m_bShifting )
		{
			m_flShiftStartTime = gpGlobals->time;
			m_bShifting = true;
			m_bCanPlayTurboSound = true;
		}
		else
		{
			// shifting finished, update the gear and HUD
			if( gpGlobals->time > m_flShiftStartTime + m_flShiftingTime )
			{
				m_bShifting = false;
				if( m_iGear > m_iLastGear )
				{
					Upshifting = true;
				}

				m_iLastGear = m_iGear;
				GearUpdate = true;
			}
		}
	}

	if( m_hDriver && GearUpdate ) // send to HUD
	{
		MESSAGE_BEGIN( MSG_ONE, gmsgTempEnt, NULL, m_hDriver->pev );
		WRITE_BYTE( TE_CARPARAMS );
		WRITE_BYTE( m_iGear );
		MESSAGE_END();

		if( !HasSpawnFlags( SF_CAR_ELECTRIC ) )
		{
			switch( RANDOM_LONG( 1, 3 ) )
			{
			case 1: EMIT_SOUND( edict(), CHAN_BODY, "func_car/gear1.wav", 0.35, ATTN_NORM ); break;
			case 2: EMIT_SOUND( edict(), CHAN_BODY, "func_car/gear2.wav", 0.35, ATTN_NORM ); break;
			case 3: EMIT_SOUND( edict(), CHAN_BODY, "func_car/gear3.wav", 0.35, ATTN_NORM ); break;
			}
		}

		// shake body only when upshifting and gas pressed
		if( Upshifting && bForward() && m_iWheelsOnGround == 4 )
		{
			const Vector up = m_matCar.GetUp();
			const Vector arm = m_matCar.GetForward() * 64.0f;
			const Vector center = m_matCar.VectorTransform( m_vecWheelCenter );
			const float kick = WorldPhysic->GetMass( this ) * 15.0f; // strength

			// equal and opposite forces, so the car only pitches and isn't lifted
			WorldPhysic->AddImpulse( this, up * kick, center + arm, 1.0f );
			WorldPhysic->AddImpulse( this, up * -kick, center - arm, 1.0f );
		}
	}

	if( AbsCarSpeed < 15.0f && bBack() && bForward() ) // heating up the tires
	{
		m_bHeatingTires = true;
		m_flHeatingMult = UTIL_Approach( 7.0f, m_flHeatingMult, 2.5f * gpGlobals->frametime );
		if( m_flEngPitch < 200 )
			m_flEngPitch = UTIL_Approach( 200, m_flEngPitch, 45 * gpGlobals->frametime );
		else
			m_flEngPitch = 220 + sin( gpGlobals->time * 50 ) * 10.0f;
	}
	else
	{
		if( m_bHeatingTires )
		{
			if( m_flHeatingMult > 5.0f )
				UTIL_ScreenShakeLocal( m_hDriver, GetAbsOrigin(), 2, 100, 0.5, 300, true );

			m_bHeatingTires = false;
		}

		m_flHeatingMult = UTIL_Approach( 0, m_flHeatingMult, 10 * gpGlobals->frametime );
	}

	if( !m_bHeatingTires )
	{
		if( AbsCarSpeed < 5.0f && bUp() )
		{
			// same stuff as heating tires, but we are just revving the engine
			if( bForward() || bBack() )
			{
				if( m_flEngPitch < 200 )
					m_flEngPitch = UTIL_Approach( 200, m_flEngPitch, 125 * gpGlobals->frametime );
				else
					m_flEngPitch = 220 + sin( gpGlobals->time * 50 ) * 10.0f;
			}
			else
				m_flEngPitch -= 150 * gpGlobals->frametime;
		}
		else if( ((m_flCarSpeed < -5.0f) || bBack() || bUp()) && !HasSpawnFlags( SF_CAR_ELECTRIC ) ) // going backwards or braking
		{
			if( m_flCarSpeed < -5.0f )
			{
				m_flEngPitch = 80 + 150 * (AbsCarSpeed / m_flMaxSpeedBackwards) + (5 * m_flHeatingMult);
				// close to max speed?
				if( AbsCarSpeed > (m_flMaxSpeedBackwards - 10) )
					m_flEngPitch = 220 + sin( gpGlobals->time * 50 ) * 15.0f;
			}
			else
				m_flEngPitch = 80 + 150 * (AbsCarSpeed / m_flMaxSpeed) + (5 * m_flHeatingMult);
		}
		else if( !(bForward()) && !HasSpawnFlags( SF_CAR_ELECTRIC ) ) // no gas pressed
		{
			m_flEngPitch -= (m_flMaxSpeed / (1.0f + AbsCarSpeed * 0.1f)) * gpGlobals->frametime;
		}
		else if( (bForward()) || HasSpawnFlags( SF_CAR_ELECTRIC ) ) // stepping on the gas
		{
			if( m_bShifting )
			{
				// during the shift, drop the engine pitch down
				m_flEngPitch = UTIL_Approach( 80, m_flEngPitch, 200 * gpGlobals->frametime );
			}
			else
			{
				m_flEngPitch = UTIL_Approach( 80 + 150.0f * ((AbsCarSpeed / (float)(m_iGearStep * (m_iGear < 1 ? 1 : m_iGear)))) - (m_iGear * 2) + (5 * m_flHeatingMult), m_flEngPitch, 1000 * gpGlobals->frametime );
			}
		}
	}

	if( m_hDriver && m_iszEngineSnd )
	{
		// add "sound shake" on some surfaces
		const float SndShake = m_flChassisShake * /*SuspHardness*/ AbsCarSpeed * 0.0001f;
		m_flEngPitch += RANDOM_FLOAT( -SndShake, SndShake );
		m_flEngPitch = bound( 80, m_flEngPitch, 250 );

		int EngFlags = SND_CHANGE_PITCH;
		float EngVol = 1.0f;

		if( HasSpawnFlags( SF_CAR_ELECTRIC ) )
		{
			EngFlags |= SND_CHANGE_VOL;
			EngVol = bound( 0.0f, AbsCarSpeed / m_flMaxSpeed, 1.0f );
		}

		EMIT_SOUND_DYN( edict(), CHAN_WEAPON, STRING( m_iszEngineSnd ), EngVol, ATTN_NORM, EngFlags, (int)(m_bBroken ? m_flEngPitch * 0.65f : m_flEngPitch) );
	}

	if( !m_hDriver && m_iszIdleSnd && !HasSpawnFlags( SF_CAR_STARTSILENT ) )
		EMIT_SOUND_DYN( edict(), CHAN_WEAPON, STRING( m_iszIdleSnd ), 1.0f, ATTN_NORM, SND_CHANGE_PITCH, PITCH_NORM );

	// add gear whine
	if( m_hDriver && HasSpawnFlags( SF_CAR_GEARWHINE ) )
	{
		float WhinePitch = 90 + (10 * AbsCarSpeed) / (m_flMaxSpeed * 0.35f) + m_iGear;
		WhinePitch = bound( 90, WhinePitch, 120 );
		float WhineVolume = AbsCarSpeed / (m_flMaxSpeed * 0.35f);
		WhineVolume = bound( 0, WhineVolume, 1 );
		if( (WhineVolume > 0.01f) && bForward() && !m_bShifting )
			EMIT_SOUND_DYN( edict(), CHAN_VOICE, "func_car/gear_whine.wav", WhineVolume, ATTN_NORM, SND_CHANGE_VOL | SND_CHANGE_PITCH, (int)WhinePitch );
		else
			STOP_SOUND( edict(), CHAN_VOICE, "func_car/gear_whine.wav" );
	}

	if( HasSpawnFlags( SF_CAR_TURBO ) )
	{
		if( m_bCanPlayTurboSound && (m_flTurboAccum > 0.25f) )
		{
			EMIT_SOUND_DYN( edict(), CHAN_STATIC, "func_car/turbo.wav", m_flTurboAccum, ATTN_NORM, 0, RANDOM_LONG( 90, 110 ) );
			m_bCanPlayTurboSound = false;
			m_flTurboAccum = 0.0f;
		}
	}

	// add turnwheel wobbling :)
	const float NewTurnWheelShake = RANDOM_FLOAT( -m_flChassisShake, m_flChassisShake ) * AbsCarSpeed * 0.01f;
	m_flAddTurnWheelShake = UTIL_Approach( NewTurnWheelShake, m_flAddTurnWheelShake, 50 * gpGlobals->frametime );
	// turn the wheel
	CBaseAnimating *ChassisMdl = (CBaseAnimating *)(CBaseEntity *)this;
	ChassisMdl->SetBlending( 0, (-m_flSteer * 2.0f) + m_flAddTurnWheelShake );

	//----------------------------
	// timed effects
	//----------------------------
	bool bTookDamage = false;
	float fDriverDamage = 0.0f;

	// do timing stuff each 0.5 seconds
	if( m_flImpact > 100.0f && (gpGlobals->time > m_flTime) )
	{
		if( m_hDriver && m_flImpact > 300.0f )
		{
			bTookDamage = true;
			fDriverDamage = m_flImpact * 0.025f;
		}

		// apply collision effects
		UTIL_Sparks( m_vecImpactPoint );

		switch( RANDOM_LONG( 0, 3 ) )
		{
		case 0: EMIT_SOUND( edict(), CHAN_STATIC, "func_car/car_impact1.wav", 1, ATTN_NORM ); break;
		case 1: EMIT_SOUND( edict(), CHAN_STATIC, "func_car/car_impact2.wav", 1, ATTN_NORM ); break;
		case 2: EMIT_SOUND( edict(), CHAN_STATIC, "func_car/car_impact3.wav", 1, ATTN_NORM ); break;
		case 3: EMIT_SOUND( edict(), CHAN_STATIC, "func_car/car_impact4.wav", 1, ATTN_NORM ); break;
		}

		m_flTime = gpGlobals->time + 0.5f;
	}

	//----------------------------
	// driver model
	//----------------------------
	if( m_hDriverMdl )
	{
		int f = 1;
		if( m_flCarSpeed < -10.0f ) f = -1; // ¯\_(ツ)_/¯
		CBaseAnimating *DriverMdl = (CBaseAnimating *)(CBaseEntity *)m_hDriverMdl;
		DriverMdl->SetBlending( 0, (f * -m_flSteer * 2.0f) + m_flAddTurnWheelShake );

		bool SpecialAnim = false;

		if( m_flCarSpeed >= -5.0f || m_bHeatingTires )
			m_iDriverMdlSequence = DRIVER_ANIM_IDLE;
		else if( m_flCarSpeed < 25 && bBack() )
			m_iDriverMdlSequence = DRIVER_ANIM_LOOKBACK;

		if( m_flImpact > 100.0f )
		{
			SpecialAnim = true;

			if( m_flCarSpeed > 0.0f )
				m_iDriverMdlSequence = DRIVER_ANIM_DMGSMALL;
			else if( m_flCarSpeed < 0.0f )
				m_iDriverMdlSequence = DRIVER_ANIM_DMGSMALLBACK;
		}

		if( bTookDamage )
		{
			m_iDriverMdlSequence = DRIVER_ANIM_DMG;
			SpecialAnim = true;
		}

		if( DriverMdl->pev->sequence != m_iDriverMdlSequence && m_flDriverAnimTime < gpGlobals->time )
		{
			DriverMdl->pev->sequence = m_iDriverMdlSequence;
			DriverMdl->pev->frame = 0;
			DriverMdl->ResetSequenceInfo();
			if( SpecialAnim ) // special anims, reserve some time to let it play
				m_flDriverAnimTime = gpGlobals->time + 0.5f;
		}
	}

	m_flImpact = 0.0f;

	if( m_hDriver && bTookDamage && fDriverDamage > 5.0f )
	{
		UTIL_ScreenShakeLocal( m_hDriver, GetAbsOrigin(), AbsCarSpeed * 0.01, 100, 1, 300, true );
		TakeDamage( pev, pev, fDriverDamage, DMG_CRUSH ); // m_hDriver can become NULL after this, if player dies
	}

	//----------------------------
	// shoot!
	//----------------------------
	if( m_hDriver && m_hTankTower )
	{
		const bool bAimingView = !bUpsideDown && (m_hDriver->pev->button & IN_ATTACK2); // not allowed to aim when car is upside down
		const Vector carFwd = m_matCar.GetForward();
		const Vector carUp = m_matCar.GetUp();
		const Vector carLeft = CrossProduct( carUp, carFwd );

		// relative to the car. Zero is straight ahead
		float pitch = 0.0f, yaw = 0.0f;

		if( bAimingView || m_bCamUnlocked )
		{
			// express the view direction in the car's own axes, so the turret stays mounted when the car rolls
			Vector dir;
			g_engfuncs.pfnAngleVectors( m_vecFreeCamRotation, dir, NULL, NULL );
			const float x = DotProduct( dir, carFwd );
			const float y = DotProduct( dir, carLeft );
			const float z = DotProduct( dir, carUp );
			yaw = atan2( y, x ) * (180.0f / M_PI);
			pitch = -atan2( z, sqrt( x * x + y * y )) * (180.0f / M_PI);
		}
		else if( m_bSecondaryCamera )
		{
			// the camera is already relative to the car
			pitch = m_vecCamera2LocalAngles.x + m_vecCamera2Rotation.x;
			yaw = m_vecCamera2LocalAngles.y + m_vecCamera2Rotation.y;
		}

		pitch = bound( -TURRET_PITCH_LIMIT, AngleNormalize( pitch ), TURRET_PITCH_LIMIT );
		m_hTankTower->SetLocalAngles( Vector( pitch, yaw, 0 ));

		// while aiming, the view is the turret, so keep the free camera inside the turret's limit
		if( bAimingView )
		{
			const float p = pitch * (M_PI / 180.0f);
			const float y = yaw * (M_PI / 180.0f);
			const Vector dir = carFwd * (cos( p ) * cos( y )) + carLeft * (cos( p ) * sin( y )) - carUp * sin( p );
			m_vecFreeCamRotation.x = -asin( bound( -1.0f, dir.z, 1.0f )) * (180.0f / M_PI);
			m_vecFreeCamRotation.y = atan2( dir.y, dir.x ) * (180.0f / M_PI);
			m_vecCameraAngles = m_vecFreeCamRotation;
		}

		if( (m_hDriver->pev->button & IN_ATTACK) && (gpGlobals->time > m_flLastShootTime + 1) )
		{
			// use forward vector of the turret
			Vector TowerAbsAngles = m_hTankTower->GetAbsAngles();
			UTIL_MakeVectors( TowerAbsAngles );
			Vector RocketOrg = m_hTankTower->GetAbsOrigin() + gpGlobals->v_forward * 50;
			Vector RocketAng = TowerAbsAngles;

			RocketAng.x -= 5.0f; // aim higher
			CBaseEntity *pRocket = CBaseEntity::Create( "apc_projectile", RocketOrg, RocketAng, m_hDriver->edict() );

			if( pRocket )
			{
				UTIL_MakeVectors( RocketAng );
				pRocket->SetAbsVelocity( gpGlobals->v_forward * 3500 );
				PlayClientSound( m_hTankTower, 248 );
			}

			m_flLastShootTime = gpGlobals->time;

			// bring back the car vectors
			UTIL_MakeVectors( GetAbsAngles() );
		}
	}
}

void CCarNew::UpdateCamera( void )
{
//	if( !AllowCamera )
//		return;

	if( !m_hDriver || !(m_hDriver->pev->flags & FL_CLIENT) )
		return;

	if( !m_hCamera2 )
		m_bSecondaryCamera = false;

	// the chase camera never rolls
	m_vecCameraAngles.z = 0;
	m_vecFreeCamRotation.z = 0;

	float MouseWaitON = CAR_CAMERA_MOUSE_WAIT_ON;
	float MouseWaitOFF = CAR_CAMERA_MOUSE_WAIT_OFF;

	if( m_bSecondaryCamera )
	{
		MouseWaitON = 0.0f;
		//	MouseWaitOFF = 3.0f;
	}

	//	const float ChassisAngleX = pChassis->GetAbsAngles().x;
	const float ChassisAngleY = GetAbsAngles().y;
	const bool bUpsideDown = m_matCar.GetUp().z < -0.1f; // roof tilted more than 90 degrees from upright
	const bool bAimingView = !bUpsideDown && (m_hDriver->pev->button & IN_ATTACK2); // not allowed to aim when car is upside down

	if( m_bMouseHasMoved )
	{
		if( m_flMouseTouchedON < MouseWaitON )
			m_flMouseTouchedON += gpGlobals->frametime;

		if( m_flMouseTouchedON >= MouseWaitON )
		{
			m_flMouseTouchedOFF = 0.0f;
			if( !m_bSecondaryCamera )
			{
				if( !m_bCamUnlocked && !bAimingView )
					SyncPlayerPitch();
				m_bCamUnlocked = true;
			}
		}
	}
	else
	{
		if( m_flMouseTouchedOFF < MouseWaitOFF )
			m_flMouseTouchedOFF += gpGlobals->frametime;

		if( m_flMouseTouchedOFF >= MouseWaitOFF )
		{
			if( m_flAbsCarSpeed > 100.0f )
			{
				m_flMouseTouchedON = 0.0f;
				m_bCamUnlocked = false;
				m_vecCamera2Rotation.y = lerp( m_vecCamera2Rotation.y, 0.0f, 3.0f * gpGlobals->frametime );
				m_vecCamera2Rotation.x = lerp( m_vecCamera2Rotation.x, 0.0f, 3.0f * gpGlobals->frametime );
			}
		}
	}

	if( m_bSecondaryCamera ) // first person or else
	{
		if( m_bMouseHasMoved )
		{
			// get player's turn angle, see if it's changed
			// check the direction of the camera movement
			const float deltaYaw = UTIL_AngleDiff( m_hDriver->pev->v_angle.y, m_vecLastPlayerAngles.y );
			const float deltaPitch = UTIL_AngleDiff( m_hDriver->pev->v_angle.x, m_vecLastPlayerAngles.x );
			m_vecCamera2Rotation.x = AngleNormalize( m_vecCamera2Rotation.x + deltaPitch );
			m_vecCamera2Rotation.y = AngleNormalize( m_vecCamera2Rotation.y + deltaYaw );
		}
	}

	if( !m_bSecondaryCamera )
	{
		m_flCameraModeAddDist = bound( 0.0f, m_flCameraModeAddDist, 100.0f );
		// lerp to the new position
		m_flTmpCameraModeAddDist = lerp( m_flTmpCameraModeAddDist, m_flCameraModeAddDist, 10.0f * gpGlobals->frametime );
	}
	else
		m_flTmpCameraModeAddDist = 0;

	if( !m_vecNewCameraAngles )
	{
		m_vecNewCameraAngles = g_vecZero;
		m_vecNewCameraAngles.y = ChassisAngleY;
	}

	if( !m_flCamDistAdjust )
		m_flCamDistAdjust = 1.0f;

	if( m_flCarSpeed < -20.0f ) // going backwards
	{
		const float newang = ChassisAngleY - 180;
		// check for wrap around of angle
		m_vecNewCameraAngles.y = AngleNormalize( newang );
	}
	else if( m_flCarSpeed >= 20.0f || IsBoat || IsHeli )
	{
		m_vecNewCameraAngles.y = ChassisAngleY;
	}

	const float anglediff = AngleDiff( m_vecNewCameraAngles.y, m_vecCameraAngles.y );
	const float approach_speed = bound( 0.0f, m_flAbsCarSpeed * 0.004f, 3.0f );

	m_vecCameraAngles.y = UTIL_ApproachAngle( m_vecNewCameraAngles.y, m_vecCameraAngles.y, approach_speed * anglediff * gpGlobals->frametime );

	const float max_camera_lean = bound( 0.f, m_flCarSpeed * 0.025f, 10.f );

	if( m_flCarSpeed > 0.01f && (bBack() || bUp()) ) // braking
	{
		if( bUp() && (IsHeli || IsBoat) ) // boats don't have handbrake
			m_flCameraBrakeOffsetX = lerp( m_flCameraBrakeOffsetX, 0, gpGlobals->frametime * 1.25f );
		else
			m_flCameraBrakeOffsetX = lerp( m_flCameraBrakeOffsetX, max_camera_lean, gpGlobals->frametime * 1.25f );
	}
	else
		m_flCameraBrakeOffsetX = lerp( m_flCameraBrakeOffsetX, 0, gpGlobals->frametime * 1.25f );

	// lean the camera view according to the chassis angle (except boats), make sure to compensate the added offsets too
	if( !IsBoat )
	{
		// NewCameraAngleX is being set in Think()
		if( m_flCarSpeed >= 0.0f )
			m_vecCameraAngles.x = lerp( m_vecCameraAngles.x, m_vecNewCameraAngles.x, approach_speed * gpGlobals->frametime );
		else
			m_vecCameraAngles.x = lerp( m_vecCameraAngles.x, -m_vecNewCameraAngles.x, approach_speed * gpGlobals->frametime );
	}

	// just like in NFS MW, move camera closer if we don't press accelerate (car is slowing down)
	if( m_flAbsCarSpeed > 50.0f )
	{
		if( m_flCarSpeed > 50.0f && !bForward() )
		{
			if( bBack() ) // different lerp for brakes
				m_flCamDistAdjust = lerp( m_flCamDistAdjust, 0.65f, gpGlobals->frametime );
			else
				m_flCamDistAdjust = UTIL_Approach( 0.65f, m_flCamDistAdjust, 0.1f * gpGlobals->frametime );
		}
		else
			//	CamDistAdjust = UTIL_Approach( 1.0f, CamDistAdjust, 0.2f * gpGlobals->frametime );
			m_flCamDistAdjust = lerp( m_flCamDistAdjust, 1.0f, gpGlobals->frametime );
	}

	Vector vTraceStartPos = m_matCar.GetOrigin();
	if( !m_flTmpMainCameraHeightLerper )
		m_flTmpMainCameraHeightLerper = vTraceStartPos.z;
	else
	{
		m_flTmpMainCameraHeightLerper = lerp( m_flTmpMainCameraHeightLerper, vTraceStartPos.z, gpGlobals->frametime * 10.0f );
		vTraceStartPos.z = m_flTmpMainCameraHeightLerper;
	}

	if( m_bCamUnlocked || bAimingView )
	{
		if( bAimingView )
		{
			if( m_edLastViewEnt != m_hTankTower->edict() )
			{
				// when we switch to the aiming view from the secondary camera, turret position must reflect the direction where we looking in
				if( m_hCamera2 && m_edLastViewEnt == m_hCamera2->edict() )
					m_vecFreeCamRotation = m_hCamera2->GetAbsAngles();

				SetView( m_hDriver->edict(), m_hTankTower->edict() );
				SyncPlayerPitch();
				m_edLastViewEnt = m_hTankTower->edict();
			}
		}
		else
		{
			if( m_edLastViewEnt != m_hCamera->edict() )
			{
				if( m_hTankTower && m_edLastViewEnt == m_hTankTower->edict() )
					SyncPlayerPitch(); // the turret's limit was narrower than the mouse's
				SetView( m_hDriver->edict(), m_hCamera->edict() );
				m_edLastViewEnt = m_hCamera->edict();
			}
		}

		Vector CamOrg;

		if( m_flPitchSyncTime > 0.0f )
		{
			// wait until the client has the angles we sent, its mouse values are still the old ones
			if( fabs( UTIL_AngleDiff( m_hDriver->pev->v_angle.x, m_vecFreeCamRotation.x )) < 5.0f || gpGlobals->time > m_flPitchSyncTime )
				m_flPitchSyncTime = 0.0f;
		}
		else
		{
			if( m_bMouseHasMoved )
			{
				// get player's turn angle, see if it's changed
				// check the direction of the camera movement
				const float deltaYaw = UTIL_AngleDiff( m_hDriver->pev->v_angle.y, m_vecLastPlayerAngles.y );
				const float deltaPitch = UTIL_AngleDiff( m_hDriver->pev->v_angle.x, m_vecLastPlayerAngles.x );
				m_vecFreeCamRotation.y = AngleNormalize( m_vecFreeCamRotation.y + deltaYaw );
				if( bAimingView )
					m_vecFreeCamRotation.x += deltaPitch;
			}

			// free camera takes the mouse pitch as it is, so it can't drift out of range
			if( !bAimingView )
				m_vecFreeCamRotation.x = m_hDriver->pev->v_angle.x;
		}
		m_vecFreeCamRotation.x = bound( -89.0f, AngleNormalize( m_vecFreeCamRotation.x ), 89.0f );

		// save it so third-person camera will respond properly when we let go of the mouse
		m_vecCameraAngles = m_vecFreeCamRotation;

		Vector vForward;
		g_engfuncs.pfnAngleVectors( m_vecCameraAngles, vForward, NULL, NULL );
		TraceResult CamTr;
		UTIL_TraceLine(
			vTraceStartPos + Vector( 0, 0, m_flCameraHeight ),
			vTraceStartPos + Vector( 0, 0, m_flCameraHeight ) - vForward * (m_flCameraDistance + m_flTmpCameraModeAddDist) * m_flCamDistAdjust,
			dont_ignore_monsters, dont_ignore_glass, edict(), &CamTr );
		CamOrg = CamTr.vecEndPos + CamTr.vecPlaneNormal * 10;
		m_hCamera->SetAbsOrigin( CamOrg );
		m_hCamera->SetAbsAngles( m_vecCameraAngles + Vector( m_flCameraBrakeOffsetX, 0, 0 ) );
	}
	else
	{
		Vector CamOrg;
		float BackSway = m_flCarSpeed * 0.01f;

		if( m_bSecondaryCamera )
		{
			if( m_edLastViewEnt != m_hCamera2->edict() )
			{
				// when we switch FROM the aiming view to the secondary camera, the position must reflect the direction we were looking in
				if( m_hTankTower && m_edLastViewEnt == m_hTankTower->edict() )
				{
					// both are relative to the car. The limits below then pick the nearest side
					const Vector turret = m_hTankTower->GetLocalAngles();
					m_vecCamera2Rotation.x = AngleNormalize( turret.x - m_vecCamera2LocalAngles.x );
					m_vecCamera2Rotation.y = AngleNormalize( turret.y - m_vecCamera2LocalAngles.y );
				}

				SetView( m_hDriver->edict(), m_hCamera2->edict() );
				m_edLastViewEnt = m_hCamera2->edict();
			}
			CamOrg = m_vecCamera2LocalOrigin;
			BackSway = bound( 0, BackSway, m_flMaxCamera2Sway );
			CamOrg.x = m_vecCamera2LocalOrigin.x - BackSway;
			CamOrg.y = m_vecCamera2LocalOrigin.y + m_flCameraMoving;

			// add "soft seat" effect (usually secondary camera is an interior, but if it's any other (hood, wheel) I guess it's fine too)
			if( m_flChassisShake > 0.0f && m_flAbsCarSpeed > 25.0f )
			{
				if( !m_flSoftSeatUpdateTime )
					m_flSoftSeatUpdateTime = gpGlobals->time;

				if( !m_flSoftSeatPosZ_cur )
					m_flSoftSeatPosZ_cur = m_flSoftSeatPosZ_prev = m_flSoftSeatPosZ_new = 0.0f;

				if( gpGlobals->time > m_flSoftSeatUpdateTime )
				{
					m_flSoftSeatPosZ_prev = m_flSoftSeatPosZ_cur;
					m_flSoftSeatPosZ_new = RANDOM_FLOAT( -m_flChassisShake, m_flChassisShake );
					m_flSoftSeatUpdateTime = gpGlobals->time + (RANDOM_FLOAT( 0.1f, 0.25f ) - (0.00005f * m_flAbsCarSpeed));
				}

				m_flSoftSeatPosZ_cur = lerp( m_flSoftSeatPosZ_cur, m_flSoftSeatPosZ_new, gpGlobals->frametime * m_flChassisShake );
			}
			else
				m_flSoftSeatPosZ_cur = lerp( m_flSoftSeatPosZ_cur, 0.0f, gpGlobals->frametime * 0.25f );

			CamOrg.z += m_flSoftSeatPosZ_cur;

			m_vecCamera2Rotation.y = bound( -100, m_vecCamera2Rotation.y, 100 );
			m_vecCamera2Rotation.x = bound( -60, m_vecCamera2Rotation.x, 25 );

			m_hCamera2->SetLocalOrigin( CamOrg );
			m_hCamera2->SetLocalAngles( m_vecCamera2LocalAngles + Vector( m_flCameraBrakeOffsetX + m_vecCamera2Rotation.x, m_vecCamera2Rotation.y, 0 ) );
		}
		else
		{
			// save it so free camera will respond properly when we touch the mouse
			m_vecFreeCamRotation = m_vecCameraAngles;

			Vector vForward;
			g_engfuncs.pfnAngleVectors( m_vecCameraAngles, vForward, NULL, NULL );

			if( m_edLastViewEnt != m_hCamera->edict() )
			{
				SetView( m_hDriver->edict(), m_hCamera->edict() );
				m_edLastViewEnt = m_hCamera->edict();
			}

			TraceResult CamTr;
			UTIL_TraceLine(
				vTraceStartPos + Vector( 0, 0, m_flCameraHeight ),
				vTraceStartPos + Vector( 0, 0, m_flCameraHeight ) - vForward * (m_flCameraDistance + m_flTmpCameraModeAddDist) * m_flCamDistAdjust,
				dont_ignore_monsters, dont_ignore_glass, edict(), &CamTr );
			CamOrg = CamTr.vecEndPos + CamTr.vecPlaneNormal * 10;
			m_hCamera->SetAbsOrigin( CamOrg );
			m_hCamera->SetAbsAngles( m_vecCameraAngles + Vector( m_flCameraBrakeOffsetX, 0, 0 ) );
		}
	}

	// bring back the car vectors
	UTIL_MakeVectors( GetAbsAngles() );
}

// USE_ON / USE_OFF from scripts put the player in or out, the use key toggles
void CCarNew::Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value )
{
	if( value == 3.0f ) // special mode for chapter 1 intro
	{
		m_bBroken = !m_bBroken;
		return;
	}

	// note for later: if the car is controller by some script, need to add IsPlayer check
	if( !pActivator || !pActivator->IsPlayer( ))
		pActivator = UTIL_PlayerByIndex( 1 );
	if( !pActivator || !m_bReady )
		return;

	CBasePlayer *pPlayer = (CBasePlayer *)pActivator;

	if( m_hDriver == pPlayer )
	{
		if( useType != USE_ON )
			Exit();
	}
	else if( useType != USE_OFF && !m_hDriver && !pPlayer->m_hCarLegacy && !pPlayer->m_hCar )
	{
		if( !IsLockedByMaster( ))
			Enter( pPlayer );
	}
}

void CCarNew::SyncPlayerPitch( void )
{
	// give the player's view the camera's pitch, so mouse up/down has its full range again
	Vector angles = m_hDriver->pev->v_angle;
	angles.x = bound( -89.0f, AngleNormalize( m_vecFreeCamRotation.x ), 89.0f );
	angles.z = 0;
	m_hDriver->SetAbsAngles( angles );
	m_hDriver->pev->fixangle = TRUE;
	m_flPitchSyncTime = gpGlobals->time + 0.5f;
}

void CCarNew::Enter( CBasePlayer *pPlayer )
{
	m_hDriver = pPlayer;
	pPlayer->m_hCar = this;
	m_flPitchSyncTime = 0.0f;
	pev->spawnflags &= ~SF_CAR_STARTSILENT; // idles from now on
	pPlayer->m_flFOV = CAR_FOV;
	m_vecLastPlayerAngles = m_hDriver->pev->v_angle;
	m_edLastViewEnt = NULL;
	m_vecCamera2Rotation = g_vecZero;
	m_flCameraModeAddDist = 50.0f;
	m_vecCameraAngles = GetAbsAngles(); // make sure camera is angled properly when we enter the vehicle
	m_vecNewCameraAngles = g_vecZero;
	m_vecNewCameraAngles.y = m_vecCameraAngles.y;
	m_flTurboAccum = 0.0f;
	m_flTmpMainCameraHeightLerper = 0.0f;

	for( int i = 0; i < 2; i++ )
	{
		if( m_hExhaust[i] )
		{
			m_hExhaust[i]->pev->iuser3 = -665;
			m_hExhaust[i]->pev->fuser1 = 0.1f;
			m_hExhaust[i]->pev->renderamt = 0;
		}
	}
	m_flExhaustNumPops = 0.0f;
	m_flExhaustPopTime = 0.0f;

	// right away, or the player's physics box would kick the car from inside
	pPlayer->pev->solid = SOLID_NOT;
	WorldPhysic->EnableCollision( pPlayer, FALSE );

	if( m_hDriverMdl )
		m_hDriverMdl->pev->effects &= ~EF_NODRAW;

	m_bShifting = !HasSpawnFlags( SF_CAR_ELECTRIC );
	m_iGear = 1;
	m_iLastGear = -1;
	m_flShiftStartTime = gpGlobals->time - m_flShiftingTime;

	if( HasSpawnFlags( SF_CAR_ELECTRIC ) )
	{
		EMIT_SOUND( edict(), CHAN_STATIC, "func_car/eng_start_elec.wav", VOL_NORM, ATTN_NORM );
		if( m_hDriver )
		{
			MESSAGE_BEGIN( MSG_ONE, gmsgTempEnt, NULL, m_hDriver->pev );
			WRITE_BYTE( TE_CARPARAMS );
			WRITE_BYTE( 0 );
			MESSAGE_END();
		}
	}
	else
		EMIT_SOUND( edict(), CHAN_STATIC, "func_car/eng_start.wav", VOL_NORM, ATTN_NORM );

	if( m_iszIdleSnd )
		STOP_SOUND( edict(), CHAN_WEAPON, STRING( m_iszIdleSnd ) );

	m_bViewSet = false;
}

void CCarNew::Exit( void )
{
	if( !m_hDriver )
		return;

	CBasePlayer *pPlayer = (CBasePlayer *)(CBaseEntity *)m_hDriver;
	// note for later: if the car is controller by some script, need to add IsPlayer check

	// reset player's angles, look in the vehicle direction
	if( !(pPlayer->pev->effects & EF_UPSIDEDOWN) )
	{
		pPlayer->SetAbsAngles( Vector( 0, GetAbsAngles().y, 0 )); // no pitch or roll for the player
		pPlayer->pev->fixangle = TRUE;
	}

	Vector mins = g_vecZero, maxs = g_vecZero;
	UTIL_GetModelBounds( pev->modelindex, mins, maxs );
	UTIL_MakeVectors( Vector( 0, GetAbsAngles().y, 0 ));

	const Vector center = GetAbsOrigin() + Vector( 0, 0, 36 );
	const float side = maxs.y + 24, length = maxs.x + 24;
	const Vector spots[4] =
	{
		center - gpGlobals->v_right * side, center + gpGlobals->v_right * side,
		center - gpGlobals->v_forward * length, center + gpGlobals->v_forward * length,
	};

	// the hull trace ignores this car, so also ask PhysX, which doesn't
	static const Vector playerSize( 16, 16, 36 );
	Vector spot = g_vecZero;
	bool found = false;

	for( int i = 0; i < 4 && !found; i++ )
	{
		TraceResult hull, line;
		UTIL_TraceHull( spots[i], spots[i], dont_ignore_monsters, human_hull, edict(), &hull );
		UTIL_TraceLine( center, spots[i], ignore_monsters, edict(), &line );
		if( !hull.fStartSolid && !hull.fAllSolid && line.flFraction == 1.0f && WorldPhysic->SpotIsFree( spots[i], playerSize ))
		{
			spot = spots[i];
			found = true;
		}
	}

	// otherwise above the car, going up until clear of it
	for( int i = 0; i < 10 && !found; i++ )
	{
		spot = GetAbsOrigin() + Vector( 0, 0, maxs.z + 40 + i * 16 );
		found = WorldPhysic->SpotIsFree( spot, playerSize );
	}

	m_hDriver = NULL;
	pPlayer->m_hCar = NULL;
	pPlayer->m_flFOV = 0;
	pPlayer->pev->vuser1.y = 0;
	if( pPlayer->IsAlive( ))
		pPlayer->pev->solid = SOLID_SLIDEBOX;
	pPlayer->SetAbsOrigin( spot );
	m_bCamUnlocked = false;
	m_edLastViewEnt = NULL;
	m_flTurboAccum = 0.0f;
	m_bShifting = false;
	m_flShiftStartTime = 0;
	m_iLastGear = -1;

	// the player's physics box is still in the car, with a move queued to there.
	// Jump it out first, then MoveCharacter replaces that move and turns collision back on
	WorldPhysic->TeleportCharacter( pPlayer );
	WorldPhysic->MoveCharacter( pPlayer );
	SetView( pPlayer->edict(), pPlayer->edict( ));

	if( m_hDriverMdl )
		m_hDriverMdl->pev->effects |= EF_NODRAW;

	if( m_hTankTower )
	{
		m_hTankTower->SetLocalAngles( g_vecZero );
	}

	for( int i = 0; i < 2; i++ )
	{
		if( m_hExhaust[i] )
		{
			m_hExhaust[i]->pev->iuser3 = 0;
			m_hExhaust[i]->pev->fuser2 = 0.0f; // alpha multiplier
			m_hExhaust[i]->pev->renderamt = 0;
		}
	}

	m_flExhaustNumPops = 0.0f;

	if( m_iszEngineSnd ) // stop engine sounds
	{
		STOP_SOUND( edict(), CHAN_WEAPON, STRING( m_iszEngineSnd ) );
		if( pev->deadflag != DEAD_DEAD )
		{
			if( HasSpawnFlags( SF_CAR_ELECTRIC ) )
				EMIT_SOUND( edict(), CHAN_STATIC, "func_car/eng_stop_elec.wav", VOL_NORM, ATTN_NORM );
			else
				EMIT_SOUND( edict(), CHAN_STATIC, "func_car/eng_stop.wav", VOL_NORM, ATTN_NORM );
		}
	}

	if( HasSpawnFlags( SF_CAR_GEARWHINE ) )
		STOP_SOUND( edict(), CHAN_VOICE, "func_car/gear_whine.wav" );
}

// the hitbox is now the car itself, so damage arrives here
int CCarNew::TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType )
{
	if( m_hDriver )
	{
		m_hDriver->PlayerCarDmgOverride = true;
		m_hDriver->TakeDamage( pevInflictor, pevAttacker, flDamage, bitsDamageType );
	}
	return 0;
}

void CCarNew::OnRemove( void )
{
	Exit();

	for( int i = 0; i < 4; i++ )
	{
		if( m_hWheel[i] )
		{
			UTIL_Remove( m_hWheel[i] );
			m_hWheel[i] = NULL;
		}
	}

	if( m_hCamera != NULL )
	{
		UTIL_Remove( m_hCamera );
		m_hCamera = NULL;
	}
}

void CCarNew::SetupTireSoundAtSurface( int wheelnum, float AbsCarSpeed, float *fChassisShake, float *surf_Mult )
{
	TraceResult TexTr;
	edict_t *pWorld = INDEXENT( 0 );
	char szBuffer[64];
	char chTextureType = 0;
	int soundtype = 0;
	int handbrakesoundtype = 8; // default asphalt brake sound
	bool Particle = false;
	bool AddDirt = false;
	int Type = 2; // 0 asphalt, 1 sand, 2 dirt, 3 watersplash
	CBaseEntity *pWheelX = m_hWheel[wheelnum - 1];

	*fChassisShake = 0.0f;
	const bool rear = m_vecWheelPos[wheelnum - 1].x < m_vecWheelCenter.x;

	// trace down from the wheel origin
	Vector Tex_vecStart = pWheelX->GetAbsOrigin();
	Vector Tex_vecEnd = pWheelX->GetAbsOrigin() - Vector( 0, 0, pWheelX->pev->iuser2 + 5 );
	UTIL_TraceLine( Tex_vecStart, Tex_vecEnd, ignore_monsters, dont_ignore_glass, pWheelX->edict(), &TexTr );
	if( TexTr.pHit )
		pWorld = TexTr.pHit;
	if( pWorld->v.solid == SOLID_BSP )
	{
		const char *pTextureName = TRACE_TEXTURE( pWorld, Tex_vecStart, Tex_vecEnd );
		if( pTextureName )
		{
			Q_strncpy( szBuffer, pTextureName, sizeof( szBuffer ) );
			chTextureType = TEXTURETYPE_Find( szBuffer );
			switch( chTextureType )
			{
			case CHAR_TEX_GRASS:
				*fChassisShake = 1.25f;
				soundtype = 2;
				handbrakesoundtype = 7;
				*surf_Mult = surf_GrassMult;
				Particle = true;
				Type = 2;
				AddDirt = true;
				break;
			case CHAR_TEX_GRAVEL:
				*fChassisShake = 2.0f;
				soundtype = 3;
				handbrakesoundtype = 7;
				*surf_Mult = surf_GravelMult;
				Particle = true;
				AddDirt = true;
				Type = 1;
				break;
			case CHAR_TEX_SNOW:
				*fChassisShake = 1.25f;
				soundtype = 4;
				handbrakesoundtype = 7;
				*surf_Mult = surf_SnowMult;
				// UNDONE PARTICLES
				// UNDONE snow "dirt"?
				break;
			case CHAR_TEX_DIRT:
				*fChassisShake = 1.75f;
				soundtype = 1;
				handbrakesoundtype = 7;
				*surf_Mult = surf_DirtMult;
				Particle = true;
				Type = 1;
				AddDirt = true;
				break;
			case CHAR_TEX_WOOD:
			case CHAR_TEX_WOODSTEP:
				soundtype = 5;
				handbrakesoundtype = 7;
				*surf_Mult = surf_WoodMult;
				break;
			}
		}
	}
	else
	{
		soundtype = 6;
	}

	// override the particle if in water
//	if( pev->waterlevel > 0 )
//	{
//		Particle = true;
//		Type = 3;
//	}

	float tirevolume = AbsCarSpeed * 0.001f * 0.5f;
	int tirepitch = 60 + ((AbsCarSpeed - ((2 - wheelnum) * 1000.0f)) * 0.03f); // move the pitch slightly, using wheelnum :)

	if( (m_bHeatingTires || m_flHeatingMult > 1.0f) && rear )
	{
		tirepitch = 60 + 10 * m_flHeatingMult;
		tirevolume = m_flHeatingMult * 0.05f;
		soundtype = handbrakesoundtype;
		*fChassisShake = 0.5f * m_flHeatingMult;
		if( m_iWheelsOnGround > 0 && !Particle ) // assume all wheels on ground, and no particle was set, so it's asphalt...
		{
			Particle = true;
			Type = 0;
		}
	}
	else if( bUp() ) // handbrake
	{
		tirepitch += 130 + (2 - wheelnum);
		soundtype = handbrakesoundtype;
		if( m_iWheelsOnGround > 0 && !Particle ) // assume all wheels on ground, and no particle was set, so it's asphalt...
		{
			Particle = true;
			Type = 0;
		}
	}

	if( tirepitch > 250 )
		tirepitch = 250;
	if( tirevolume > 0.5f )
		tirevolume = 0.5f;

	if( tirevolume > 0.01f && (TexTr.flFraction < 1.0f) )
	{
		// desync using time
		if( gpGlobals->time >= pWheelX->pev->fuser3 )
		{
			EMIT_SOUND_DYN( pWheelX->edict(), CHAN_ITEM, pTireSounds[soundtype], tirevolume, ATTN_NORM, SND_CHANGE_VOL | SND_CHANGE_PITCH, tirepitch );
			pWheelX->pev->fuser3 = gpGlobals->time + RANDOM_FLOAT( 0.025f, 0.1f );
			m_bTireSoundOn[wheelnum - 1] = true;
		}
	}
	else if( m_bTireSoundOn[wheelnum - 1] )
	{
		EMIT_SOUND( pWheelX->edict(), CHAN_ITEM, "common/null.wav", 0, 0 ); // this works...
		m_bTireSoundOn[wheelnum - 1] = false;
	}

	if( Particle && pev->waterlevel == 0 ) // TODO allow water particles
		pWheelX->pev->iuser3 = -668;
	else
		pWheelX->pev->iuser3 = 0;

	if( m_bHeatingTires && rear )
		pWheelX->pev->fuser1 = 100 * m_flHeatingMult;
	else
		pWheelX->pev->fuser1 = AbsCarSpeed;

	pWheelX->pev->iuser1 = Type;

	// add some dirt on the wheels
	if( !HasSpawnFlags( SF_CAR_CANTBEDIRTY ) )
	{
		if( pev->waterlevel != 0 )
			AddDirt = false; // wash the car!

		if( pev->waterlevel != 0 || m_bHeatingTires || AbsCarSpeed > ADDDIRT_SPEED_THRESHOLD )
		{
			float targetdirt = (AddDirt ? 1.0f : 0.0f);
			float adddirt_speed = 0.0f;

			if( pev->waterlevel != 0 )
				adddirt_speed = gpGlobals->frametime * 0.5f;
			else if( m_bHeatingTires && rear )
				adddirt_speed = gpGlobals->frametime * m_flHeatingMult * 0.05f;
			else
				adddirt_speed = 0.05f * gpGlobals->frametime * AbsCarSpeed * 0.001f;

			pWheelX->pev->fuser2 = UTIL_Approach( targetdirt, pWheelX->pev->fuser2, adddirt_speed );
			if( pWheelX->m_hChild ) // the actual wheel can be an invisible brush, and a wheel model was attached instead
				pWheelX->m_hChild->pev->fuser2 = pWheelX->pev->fuser2;
		}
	}
}