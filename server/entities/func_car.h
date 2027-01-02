//===========================================================
// diffusion - func_car stuff
//===========================================================
#pragma once

#define ADDDIRT_SPEED_THRESHOLD 125.0f // car speed when body dirt state is affected (excluding water)

#define SF_CAR_ONLYTRIGGER		BIT(0) // only trigger or external button
#define SF_CAR_TURBO			BIT(1) // turbo sound (*pfsshhh...*)
#define SF_CAR_STARTSILENT		BIT(2) // StartSilent = true
#define SF_CAR_DRIFTMODE		BIT(3) // DriftMode = true
#define SF_CAR_GEARWHINE		BIT(4) // whining transmission sound, like a race car (hello NFS MW)
#define SF_CAR_ELECTRIC			BIT(5) // for now this only makes different sounds
#define SF_CAR_CANTBEDIRTY		BIT(6) // don't accumulate dirt or wetness
#define SF_CAR_TURNREARWHEELS	BIT(7) // rear wheels will turn too
#define SF_CAR_SQUEAKYBRAKES	BIT(8) // brakes make squeaky sound
#define SF_CAR_EXHAUSTPOPS		BIT(9) // do exhaust pops when player releases acceleration pedal

#define SF_CAR_DOIDLEUNSTICK	BIT(31) // internal flag

#define CAR_FOV 85

#define CAR_CAMERA_MOUSE_WAIT_ON 0.15f // mouse must be moved for this amount of seconds to trigger free camera
#define CAR_CAMERA_MOUSE_WAIT_OFF 1.25f // camera will go back to normal when mouse isn't moved for this amount of seconds

enum
{
	DRIVER_ANIM_IDLE = 0,
	DRIVER_ANIM_LOOKBACK,
	DRIVER_ANIM_DMG,
	DRIVER_ANIM_DMGSMALL,
	DRIVER_ANIM_DMGSMALLBACK
};

//===============================================================================================================
// PhysX-based car
//===============================================================================================================
class CCarNew : public CBaseDelay
{
	DECLARE_CLASS( CCarNew, CBaseDelay );
public:
	void Spawn( void );
	void Precache( void );
	void KeyValue( KeyValueData *pkvd );
	void Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );
	int ObjectCaps( void ) { return (BaseClass::ObjectCaps() & ~FCAP_ACROSS_TRANSITION) | FCAP_IMPULSE_USE; }
	int TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType );
	void OnRemove( void );
	void PhysicsStep( float flStep ); // called before every PhysX substep
	bool GetRenderTransform( matrix4x4 &out ); // pose between two physics steps
	void SetupTireSoundAtSurface( int wheelnum, float AbsCarSpeed, float *fChassisShake, float *surf_Mult );

	void Setup( void );
	void CarThink( void );

	static const char *pTireSounds[];
	static const char *pExhaustPopSounds[];

	DECLARE_DATADESC();

	bool ReadWheelPositions( void );
	void Enter( CBasePlayer *pPlayer );
	void Exit( void );
	float WheelRadius( int i ) const { return (m_vecWheelPos[i].x > m_vecWheelCenter.x) ? m_flFrontRadius : m_flRearRadius; }
	void SetView( const edict_t *a, const edict_t *b );

	// check for buttons
	bool bForward( void );
	bool bBack( void );
	bool bLeft( void );
	bool bRight( void );
	bool bUp( void );
	bool bDown( void );

	// keyvalues
	string_t m_iszWheelModel;
	string_t m_iszRearWheelModel;
	string_t m_iszDriverMdl;
	string_t m_iszEngineSnd;
	string_t m_iszIdleSnd;
	float m_flFrontRadius;
	float m_flRearRadius;
	float m_flWheelScale;	// wheel model scale, visual only
	float m_flWheelWidth;	// for collision
	float m_flFrontStance;	// degrees, positive tilts the tops of the wheels inward
	float m_flRearStance;
	float m_flTravel;		// suspension travel, each way
	float m_flMaxSpeed;		// units per second
	float m_flMaxSpeedBackwards;
	float m_flAccelRate;	// units per second^2
	float m_flBackAccelRate;
	float m_flBrakeRate;
	float m_flMaxSteer;		// degrees
	float m_flGrip;			// tire friction
	float m_flComHeight;	// center of mass height above the wheel attachments

	EHANDLE m_hDriver;
	EHANDLE m_hDriverMdl;

	EHANDLE m_hWheel[4];
	Vector m_vecWheelPos[4];	// model space
	Vector m_vecWheelCenter;	// average of the four
	bool m_bReady;
	float m_flSteer;
	float m_flChassisShake; // not saved - sets up in Think() and also used in UpdateCamera() afterwards
	bool m_bBroken;

	// not saved
	matrix4x4 m_matCar;
	matrix4x4 m_matPrev;		// pose before the latest physics step
	bool m_bHavePrev;
	int m_iWheelsOnGround;
	float m_flSurfaceMult;
	float m_flThrottle;
	bool m_bHandbrake;
	float m_flWheelOffset[4];	// suspension position relative to the attachment
	float m_flWheelSpin[4];		// degrees
	float m_flWheelLean[4];		// degrees, top of the wheel towards the car's left
	bool m_bBodyTuned;
	bool m_bViewSet;
	bool m_bHeatingTires;
	float m_flHeatingMult;
	float m_flCarSpeed;
	float m_flAbsCarSpeed;
	float m_flEngPitch; // engine sound pitch
	float m_flTurboAccum;
	bool m_bCanPlayTurboSound;
	float m_flAddTurnWheelShake;
	int m_iDriverMdlSequence;
	float m_flDriverAnimTime;
	float m_flTime;
	float m_flDmgTime;
	float m_flLastShootTime;
	bool m_bTireSoundOn[4];

	// surfaces grip/speed multipliers
	float surf_DirtMult;
	float surf_GrassMult;
	float surf_GravelMult;
	float surf_SnowMult;
	float surf_WoodMult;

	// camera-related
	void UpdateCamera( void );
	void SyncPlayerPitch( void );
	float m_flPitchSyncTime; // not saved
	EHANDLE m_hCamera;
	EHANDLE m_hCamera2; // optional
	string_t m_iszCamera2;
	Vector m_vecCamera2Rotation;
	bool m_bSecondaryCamera; // 2nd camera is active (not saved)
	float m_flMouseTouchedON; // not saved
	float m_flMouseTouchedOFF; // not saved
	Vector m_vecLastPlayerAngles;
	bool m_bMouseHasMoved; // not saved
	bool m_bLastPlayerAnglesUpdated; // not saved (sets after every write to m_vecLastPlayerAngles)
	bool m_bCamUnlocked; // not saved
	edict_t *m_edLastViewEnt; // not saved
	float m_flCameraModeAddDist;
	float m_flTmpCameraModeAddDist; // used for lerping
	float m_flTmpMainCameraHeightLerper; // not saved, for smoothing out camera height change
	Vector m_vecCameraAngles;
	Vector m_vecNewCameraAngles; // not saved
	float m_flCamDistAdjust; // not saved
	float m_flCameraBrakeOffsetX; // not saved
	Vector m_vecFreeCamRotation; // not saved
	float m_flCameraHeight;
	float m_flCameraDistance;
	Vector m_vecCamera2LocalOrigin;
	Vector m_vecCamera2LocalAngles;
	float m_flSoftSeatUpdateTime; // not saved - used in Camera(), and secondary camera only
	float m_flSoftSeatPosZ_cur; // not saved
	float m_flSoftSeatPosZ_prev; // not saved
	float m_flSoftSeatPosZ_new; // not saved
	float m_flCameraMoving; // not saved
	float m_flMaxCamera2Sway;

	// tank tower
	EHANDLE m_hTankTower;
	string_t m_iszTankTower;
	float m_flTankTowerRotationOffset; // sometimes car body model can be angled differently...MUST COMPENSATE, sigh...

	// exhausts
	EHANDLE m_hExhaust[2];
	float m_flExhaustNumPops; // not saved
	float m_flExhaustPopTime; // not saved
	CBaseEntity *pCurExhaust; // not saved
	string_t m_iszExhaust[2];

	// gears
	float m_flShiftStartTime; // not saved
	bool m_bShifting; // not saved
	float m_flShiftingTime; // time it takes to change gear
	int m_iMaxGears;
	int m_iGearStep; // maxspeed / 5
	int m_iGear; // not saved
	int m_iLastGear; // to track the gear change, for sound, or maybe some effects

	// impacts
	Vector m_vecImpactPoint;
	float m_flImpact; // speed lost to hits since the last think
	void VehicleImpact( const Vector &point, float speedChange ) { m_vecImpactPoint = point; m_flImpact += speedChange; }

	// currently not used - heli and boats are legacy (func_car_legacy)
	bool IsBoat, IsHeli;
};

//===============================================================================================================
// the original car, now legacy. It's still used for boats and helicopters for now, as well as the intro
//===============================================================================================================
class CCarLegacy : public CBaseDelay
{
	DECLARE_CLASS( CCarLegacy, CBaseDelay );
public:
	void Spawn( void );
	void Precache( void );
	void KeyValue( KeyValueData *pkvd );
	void Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );
	void Setup( void );
	void Drive( void );
	void Idle( void );
	void ActivateSelfdrive( void );
	void DeactivateSelfdrive( void );
	void GetCollision( const float AbsCarSpeed, const int Forward, Vector *Collision, Vector *SideCollision, float *ColDotProduct, Vector *ColPoint );
	void Wheels( int *FRW_InAir, int *FLW_InAir, int *RRW_InAir, int *RLW_InAir );
	void Camera( void );
	int ObjectCaps( void );
	void ClearEffects( void );
	void OnRemove( void );
	int TakeDamage( entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType );
	bool ExitCar( CBaseEntity *pPlayer );
	void TryUnstick( void );
	void SetupTireSoundAtSurface( int wheelnum, float AbsCarSpeed, float *fChassisShake, float *surf_Mult );
	void TraceAttack( entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType );
	virtual void CarExplode( void );
	void SafeSpawnPosition( void );
	float LastSafeSpawnCollectTime; // not saved
	Vector SafeSpawnPos;
	Vector SafeCarPos;

	EHANDLE hDriver;

	string_t wheel1;
	string_t wheel2;
	string_t wheel3;
	string_t wheel4;
	string_t chassis;
	string_t carhurt;
	string_t drivermdl;
	string_t chassismdl;
	string_t camera2;
	string_t tank_tower;
	string_t door_handle;
	string_t door_handle2;
	string_t exhaust1;
	string_t exhaust2;

	Vector pWheel1Org;
	Vector pWheel2Org;
	Vector pWheel3Org;
	Vector pWheel4Org;
	EHANDLE pWheel1;
	EHANDLE pWheel2;
	EHANDLE pWheel3;
	EHANDLE pWheel4;
	EHANDLE pChassis;
	EHANDLE pCamera1;
	EHANDLE pCamera2;
	EHANDLE pCarHurt;
	EHANDLE pDriverMdl;
	EHANDLE pChassisMdl;
	EHANDLE pTankTower;
	EHANDLE pDoorHandle1;
	EHANDLE pDoorHandle2;
	EHANDLE pExhaust1;
	EHANDLE pExhaust2;

	int m_iszEngineSnd;
	static const char *pTireSounds[];
	int m_iszIdleSnd;

	string_t m_iszAltTarget;

	float CarSpeed;
	float Turning;
	bool TurningOverride;
	float CameraMoving;
	int FrontWheelRadius;
	int RearWheelRadius;
	int MaxLean;
	int FrontSuspDist; // from center
	int RearSuspDist; // from center
	int FrontSuspWidth;
	int RearSuspWidth;
	int MaxCarSpeed;
	int MaxCarSpeedBackwards;
	int AccelRate;
	int BrakeRate;
	int BackAccelRate;
	int TurningRate;
	int MaxTurn;
	float DownForce; // not saved
	float time; // not saved
	float dmgtime; // not saved
	float driveranimtime; // not saved
	float SuspHardness;
	int FrontBumperLength;
	int RearBumperLength;
	bool AllowCamera; // when Car is used with value 2.0, the camera toggles. this is to allow using trigger_camera while in car
	bool CamUnlocked;
	bool CarInAir;
	float EnteringShake; // shake the car when driver enters it (not saved)
	float ChassisShake; // not saved - sets up in Drive() and also used in Camera() later down
	float fSoftSeatUpdateTime; // not saved - used in Camera(), and secondary camera only
	float fSoftSeatPosZ_cur; // not saved
	float fSoftSeatPosZ_prev; // not saved
	float fSoftSeatPosZ_new; // not saved
	Vector Camera2LocalOrigin;
	Vector Camera2LocalAngles;
	Vector CameraAngles;
	float Camera2RotationY; // not saved
	float Camera2RotationX; // not saved
	Vector FreeCamRotation; // not saved
	float CameraBrakeOffsetX; // not saved
	int MaxCamera2Sway;
	bool SecondaryCamera; // 2nd camera is active
	// default camera view
	int CameraHeight;
	int CameraDistance;
	float CameraModeAddDist;
	float TmpCameraModeAddDist; // used for lerping
	float TmpMainCameraHeightLerper; // not saved, for smoothing out camera height change
	float NewCameraAngleY;
	float NewCameraAngleX;
	float CamDistAdjust;
	float BrakeAddX; // not saved
	float AccelAddX; // not saved
	int DriverMdlSequence; // not saved
	float surf_DirtMult;
	float surf_GrassMult;
	float surf_GravelMult;
	float surf_SnowMult;
	float surf_WoodMult;
	bool BrokenCar; // special mode for intro - use car with value 3.0 to activate it
	bool StartSilent; // no idle sound until driver enters the car for the first time
	Vector PrevOrigin; // for calculating travelled distance (achievement)
	float LastTrailTime; // last time I sent a message with trail sprite (not saved)
	float StuckTime; // do not abuse stuck fix (not saved)
	float DamageMult; // if hurt, player will receive flDamage x DamageMult when in this car (can make armored cars this way...)

	float LastCarSpeed;
	float NewAccelAddX;
	float AccelAddX_ShiftAdd;

	int MaxGears;
	int GearStep; // maxspeed / 5
	float EngPitch; // engine sound pitch - not saved
	int Gear; // not saved
	int LastGear; // to track the gear change, for sound, or maybe some effects

	float LastShootTime; // not saved
	float TurboAccum; // not saved, ranged 0-1
	bool CanPlayTurboSound;

	bool DriftMode; // test
	Vector DriftAngles;
	float DriftAmount; // 1/dotproduct. range is 1.0 - 2.0, 1: going straight, 2: sideways 90 deg
	bool CarTouch;

	int m_iSpriteTexture;
	int m_iExplode;

	// check for buttons
	bool bForward( void );
	bool bBack( void );
	bool bLeft( void );
	bool bRight( void );
	bool bUp( void );
	bool bDown( void );

	bool HeatingTires; // not saved
	float HeatingMult; // not saved

	bool IsShifting;
	float ShiftingTime; // full time of the shifting sequence (usually second or less etc.)
	float ShiftStartTime;

	float AddTurnWheelShake;

	static const char *pExhaustPopSounds[];
	int num_exhausts;
	float num_pops; // not saved
	float poptime; // not saved
	CBaseEntity *currentExhaust; // not saved

	float BrakeSqueak; // volume of the squeaky sound (0-1), not saved

	int TankTowerRotationOffset; // sometimes car body model can be angled differently...MUST COMPENSATE, sigh...

	bool IsBoat;
	bool IsHeli;

	float fMouseTouchedON;
	float fMouseTouchedOFF;
	Vector LastPlayerAngles;
	bool bMouseHasMoved; // not saved
	bool bLastPlayerAnglesUpdated; // not saved (sets after every write to LastPlayerAngles)

	float fCarResetHolding; // not saved

	edict_t *LastViewEnt;

	DECLARE_DATADESC();
};

class CBoat : public CCarLegacy
{
	DECLARE_CLASS( CBoat, CCarLegacy );
public:
	void Spawn( void );
	void Precache( void );
	void KeyValue( KeyValueData *pkvd );
	void Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );
	void Setup( void );
	void Drive( void );
	void Idle( void );
	int ObjectCaps( void );
	void ClearEffects( void );
	void OnRemove( void );
	bool ExitCar( CBaseEntity *pPlayer );
	void SafeSpawnPosition( void );
	void GetCollision( const float AbsCarSpeed, const int Forward, Vector *Collision, float *ColDotProduct, Vector *ColPoint );

	int BoatLength;
	int BoatWidth;
	int BoatDepth; // how much boat sinks into the water. the origin of func_boat is the waterline

	Vector PushVelocity; // not saved
	float landing_effect_time; // not saved
	float AddZ;

	DECLARE_DATADESC();
};

class CHelicopter : public CCarLegacy
{
	DECLARE_CLASS( CHelicopter, CCarLegacy );
public:
	void Spawn( void );
	void Precache( void );
	void KeyValue( KeyValueData *pkvd );
	void Use( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );
	void Setup( void );
	void Drive( void );
	void Idle( void );
	int ObjectCaps( void );
	void ClearEffects( void );
	void OnRemove( void );
	bool ExitCar( CBaseEntity *pPlayer );
	void CarExplode( void );

	int HeliLength;
	int HeliWidth;
	float VerticalVelocity;
	float BladeSpeed;

	EHANDLE pBlade;
	string_t blade;
	EHANDLE pBlade2; // vertical small blade on the tail
	string_t blade2;
	float BladeAddVel; // not saved

	DECLARE_DATADESC();
};