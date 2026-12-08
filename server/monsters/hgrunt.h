/***
*
*	Copyright (c) 1996-2001, Valve LLC. All rights reserved.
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

#ifndef HGRUNT_H
#define HGRUNT_H

#define HGRUNT_FLASHLIGHT_SPR "sprites/blueflare1.spr"

// monster_andrew_grunt
#define MAX_ANDREW_SPAWNS 10
#define ACCUMULATED_DMG_THRESHOLD 500
#define ANDREW_GRUNT_MODEL "models/npc/andrewgrunt.mdl"

//=========================================================
// hgrunt
//=========================================================
class CHGrunt : public CSquadMonster
{
	DECLARE_CLASS( CHGrunt, CSquadMonster );
public:
	DECLARE_DATADESC();
	virtual void Spawn(void);
	virtual void Precache(void);
	void SetYawSpeed(void);
	virtual int  Classify(void);
	int ISoundMask(void);
	virtual void HandleAnimEvent(MonsterEvent_t *pEvent);
	virtual void OnRagdoll(void);
	void KeyValue( KeyValueData *pkvd );
	BOOL FCanCheckAttacks(void);
	BOOL CheckMeleeAttack1(float flDot, float flDist);
	BOOL CheckRangeAttack1(float flDot, float flDist);
	BOOL CheckRangeAttack2(float flDot, float flDist);
	BOOL CheckRangeAttack2Impl( float grenadeSpeed, float flDot, float flDist );
	void CheckAmmo(void);
	void SetActivity(Activity NewActivity);
	void StartTask(Task_t *pTask);
	void RunTask(Task_t *pTask);
	BOOL HasHumanGibs( void ) { return TRUE; };
	void DropLiveGrenadeAfterDeath( void );

	bool BodyTurn( const Vector &vecTarget );
	bool RunningShooting; // if true, we are firing bullets while running

	virtual void DeathSound(void);
	virtual void PainSound(void);
	virtual void IdleSound(void);
	Vector GetGunPosition(void);
	void Shoot(void);
	void Shotgun(void);
	void RunAI( void );
	void PrescheduleThink(void);
	virtual void GibMonster(void);
	virtual void SpeakSentence(void);
	void ClearEffects(void);
	bool bCanInvestigate;
	int iForceInvestigate; // not saved, used in KeyValue

	float AttackStartTime; // once the enemy is in sight, grunt began range attack, but he needs to wait, so...
	float CombatWaitTime; // ...grunt waits for # seconds before shooting.
	float m_flEnemySeenTime; // last time this grunt had a CLEAR view of his enemy
	float m_flEngageStartTime; // start of the current engagement (first sight after a few seconds without one)
	float m_flLastCanShootTime; // last frame this grunt had a clear shot (CAN_RANGE_ATTACK1)
	float m_flShotSightStart; // when the current clear-shot window began, the reaction delay counts from here
	float m_flNextFlinchTime;
	float m_flNextCoverTime; // don't repeat a cover search that has just failed
	float m_flNextFlankTime; // flank cooldown
	float m_flNextRepositionTime; // reposition cooldown
	float m_flHoldCoverUntil; // stay in cover (ambush) until this time
	float m_flRunFireStart; // don't save - when the current runandfire/flank began
	bool m_bRunShootCached; // don't save
	int m_iRunShootSeq; // don't save (cache sequence to avoid pulling string values every frame)
	int m_iRunShootSeqSG; // don't save

	void CacheRunShootSequences( void );
	bool IsRunShootSequence( int iSequence );
	int WantedRunShootSequence( void );
	bool ShouldRunShoot( void );
	bool SquadMemberEngaging( void );
	bool CanFlankEnemy( void );
	bool FindFlankPosition( Vector &vecOut );
	bool FindSidestepPosition( Vector &vecOut, bool bRequireLOS );
	float AttackDelay( void );
	float GetSpreadScale( void );
	Schedule_t *FlinchSchedule( void );
	Schedule_t *GetNoShotSchedule( void );

	string_t	wpns;
	bool CanSpawnDrone;
	bool DroneSpawned;
	int m_iFlashlightCap;
	EHANDLE FlashlightSpr;
	//monster_alien_soldier:
	int AlternateShoot;
	EHANDLE AlienEye;

//	int	Save(CSave &save);
	int Restore( CRestore &restore );

	CBaseEntity	*Kick(void);
	Schedule_t	*GetSchedule(void);
	Schedule_t  *GetScheduleOfType(int Type);
	void TraceAttack(entvars_t *pevAttacker, float flDamage, Vector vecDir, TraceResult *ptr, int bitsDamageType);
	int TakeDamage(entvars_t *pevInflictor, entvars_t *pevAttacker, float flDamage, int bitsDamageType);

	int IRelationship(CBaseEntity *pTarget);

	virtual BOOL FOkToSpeak(void);
	void JustSpoke(void);

	CUSTOM_SCHEDULES;
//	static TYPEDESCRIPTION m_SaveData[];

	virtual int SizeForGrapple() { return GRAPPLE_MEDIUM; }

	virtual int GetActiveWeaponId( void );

	// checking the feasibility of a grenade toss is kind of costly, so we do it every couple of seconds,
	// not every server frame.
	float m_flNextGrenadeCheck;
	float m_flNextPainTime;
	float m_flLastEnemySightTime;

	Vector	m_vecTossVelocity;

	BOOL	m_fThrowGrenade;
	BOOL	m_fStanding;
	BOOL	m_fFirstEncounter;// only put on the handsign show in the squad's first encounter.
	int		m_cClipSize;
	int		m_iSentence;

	static const char *pGruntSentences[];

	bool ForceEMPGrenade; // use EMP nade when handgrenade is specified

	// monster_andrew_grunt
	float AndrewLastHurt;
	bool AndrewDash;
	float AndrewDashTime;
	float AndrewRechargeTime;
	Vector AndrewRespawnPoint[MAX_ANDREW_SPAWNS]; // an array of origins of spawn points (collected on spawn)
	int RespawnPoints; // total number of escape points found
	bool AndrewSpecialMode; // in recharging mode
	float AndrewEscapeTime; // next time in the future when he will be able to escape again
	float AccumulatedDamage; // he will try to escape after total damage exceeds this amount, then start over
	float FireRocketTime;
	int RocketCount;
	float SpecialModeHealth;
	int m_iTrail;
	float DifficultyScaler;
	float ScaleDifficultyTime;
	bool AndrewHealthbar; // don't save
	int cached_hp; // don't save
	bool bBurstSoundPlayed; // don't save
};

//=========================================================
// CHGruntRepel - when triggered, spawns a monster_human_grunt
// repelling down a line.
//=========================================================
/*
class CHGruntRepel : public CBaseMonster
{
public:
	void Spawn( void );
	void Precache( void );
	void EXPORT RepelUse ( CBaseEntity *pActivator, CBaseEntity *pCaller, USE_TYPE useType, float value );
	int m_iSpriteTexture;	// Don't save, precache
	virtual const char* TrooperName();
	virtual void PrepareBeforeSpawn(CBaseEntity* pEntity);
};
*/
#endif // HGRUNT_H