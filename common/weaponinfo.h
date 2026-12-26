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

//---------------------------weaponinfo.h--------------------------------

#ifndef WEAPONINFO_H
#define WEAPONINFO_H

#define MAX_WEAPONS				64
#define MAX_WEAPON_BYTES		(( MAX_WEAPONS + 7 ) / 8 )
#define WEAPON_SUIT				(MAX_WEAPONS - 1)

#define MAX_WEAPON_SLOTS		6	// hud item selection buckets
#define MAX_WEAPON_POSITIONS	7 // this is the max number of items in each bucket

#define MAX_ITEM_TYPES			MAX_WEAPON_POSITIONS	// hud item selection slots
#define MAX_ITEMS				5	// hard coded item types

#define MAX_AMMO_TYPES			32
#define MAX_AMMO_SLOTS  		32

#define TRACER_FREQ				0//4			// Tracers fire every fourth bullet

#define CROSSBOW_MAX_ZOOM		20
#define SNIPER_MID_ZOOM			30
#define SNIPER_MAX_ZOOM			10
#define GAUSS_MID_ZOOM			SNIPER_MID_ZOOM
#define GAUSS_MAX_ZOOM			SNIPER_MAX_ZOOM
#define G36C_MAX_ZOOM			45

// Info about weapons player might have in his/her possession
typedef struct weapon_data_s
{
	int		m_iId;
	int		m_iClip;

	float		m_flNextPrimaryAttack;
	float		m_flNextSecondaryAttack;
	float		m_flTimeWeaponIdle;

	int		m_fInReload;
	int		m_fInSpecialReload;
	float		m_flNextReload;
	float		m_flPumpTime;
	float		m_fReloadTime;

	float		m_fAimedDamage;
	float		m_fNextAimBonus;
	int		m_fInZoom;
	int		m_iWeaponState;

	int		iuser1;
	int		iuser2;
	int		iuser3;
	int		iuser4;
	float		fuser1;
	float		fuser2;
	float		fuser3;
	float		fuser4;
} weapon_data_t;

// constant items
#define ITEM_HEALTHKIT		1
#define ITEM_ANTIDOTE		2
#define ITEM_SECURITY		3
#define ITEM_BATTERY		4

#define WEAPON_NONE				0
#define WEAPON_KNIFE			1
#define WEAPON_BERETTA			2
#define WEAPON_DEAGLE			3
#define WEAPON_MRC				4
#define WEAPON_CYCLER			5
#define WEAPON_CROSSBOW			6
#define WEAPON_SHOTGUN			7
#define WEAPON_RPG				8
#define WEAPON_GAUSS			9
#define WEAPON_EGON				10
#define WEAPON_HORNETGUN		11
#define WEAPON_HANDGRENADE		12
#define WEAPON_TRIPMINE			13
#define WEAPON_SATCHEL			14
#define WEAPON_SNARK			15
#define WEAPON_AR2				16
#define WEAPON_DRONE			17
#define WEAPON_SENTRY			18
#define WEAPON_HKMP5			19
#define WEAPON_FIVESEVEN		20
#define WEAPON_SNIPER			21
#define WEAPON_SHOTGUN_XM		22
#define WEAPON_G36C				23
#define WEAPON_SMOKEGRENADE		24

#define TOTAL_WEAPONS 25

#define WEAPON_ALLWEAPONS		(~(1<<WEAPON_SUIT))

#define MAX_NORMAL_BATTERY	100

const char * const g_WpnAmmo[] =
{
	"'\0'",			// WEAPON_NONE
	"'\0'",			// WEAPON_KNIFE
	"9mm",			// WEAPON_BERETTA
	"deagle",		// WEAPON_DEAGLE
	"mrcbullets",	// WEAPON_MRC
	"'\0'",			// WEAPON_CYCLER
	"bolts",		// WEAPON_CROSSBOW
	"buckshot",		// WEAPON_SHOTGUN
	"rockets",		// WEAPON_RPG
	"uranium",		// WEAPON_GAUSS
	"'\0'",			// WEAPON_EGON
	"'\0'",			// WEAPON_HORNETGUN
	"Hand Grenade", // WEAPON_HANDGRENADE
	"Trip Mine",	// WEAPON_TRIPMINE
	"Satchel",		// WEAPON_SATCHEL
	"Snarks",		// WEAPON_SNARK
	"ar2ammo",		// WEAPON_AR2
	"drone",		// WEAPON_DRONE
	"sentry",		// WEAPON_SENTRY
	"hkmp5ammo",	// WEAPON_HKMP5
	"ammo57",		// WEAPON_FIVESEVEN
	"sniperammo",	// WEAPON_SNIPER
	"buckshot",		// WEAPON_SHOTGUN_XM
	"g36cammo",		// WEAPON_G36C
	"Smoke Grenade", // WEAPON_SMOKEGRENADE
};

// weapon weight factors (for auto-switching)   (-1 = noswitch)
#define CROWBAR_WEIGHT		0
#define BERETTA_WEIGHT		10
#define DEAGLE_WEIGHT		15
#define MP5_WEIGHT			15
#define SHOTGUN_WEIGHT		15
#define CROSSBOW_WEIGHT		10
#define RPG_WEIGHT			20
#define GAUSS_WEIGHT		20
#define EGON_WEIGHT			20
#define HORNETGUN_WEIGHT	10
#define HANDGRENADE_WEIGHT	5
#define SNARK_WEIGHT		5
#define SATCHEL_WEIGHT		-10
#define TRIPMINE_WEIGHT		-10

// weapon clip/carry ammo capacities
#define URANIUM_MAX_CARRY		10
#define AR2_MAX_CARRY			100
#define G36C_MAX_CARRY			120
#define MRC_MAX_CARRY			150
#define	BERETTA_MAX_CARRY		45
#define HKMP5_MAX_CARRY			90
#define DEAGLE_MAX_CARRY		21
#define BUCKSHOT_MAX_CARRY		32
#define BOLT_MAX_CARRY			10
#define ROCKET_MAX_CARRY		5
#define HANDGRENADE_MAX_CARRY	5
#define SMOKEGRENADE_MAX_CARRY	3
#define SATCHEL_MAX_CARRY		3
#define TRIPMINE_MAX_CARRY		5
#define M203_GRENADE_MAX_CARRY	4
#define SNIPER_MAX_CARRY		10
#define _57_MAX_CARRY			60

// the maximum amount of ammo each weapon's clip can hold
#define WEAPON_NOCLIP			-1

//#define CROWBAR_MAX_CLIP		WEAPON_NOCLIP
#define BERETTA_MAX_CLIP		15
#define DEAGLE_MAX_CLIP			7 
#define MRC_MAX_CLIP			50
#define MP5_MAX_CLIP			30
#define MP5_DEFAULT_AMMO		50  // 25? What were they smoking in Valve?
#define SHOTGUN_MAX_CLIP		12
#define SHOTGUNXM_MAX_CLIP		8
#define CROSSBOW_MAX_CLIP		5
#define RPG_MAX_CLIP			1
#define GAUSS_MAX_CLIP			URANIUM_MAX_CARRY
#define HANDGRENADE_MAX_CLIP	WEAPON_NOCLIP
#define SATCHEL_MAX_CLIP		WEAPON_NOCLIP
#define TRIPMINE_MAX_CLIP		WEAPON_NOCLIP
#define AR2_MAX_CLIP			30
#define SNIPER_MAX_CLIP			5
#define FIVESEVEN_MAX_CLIP		20
#define G36C_MAX_CLIP			30

// the default amount of ammo that comes with each gun when it spawns
#define BERETTA_DEFAULT_GIVE		BERETTA_MAX_CLIP
#define DEAGLE_DEFAULT_GIVE			DEAGLE_MAX_CLIP
#define MRC_DEFAULT_GIVE			MRC_MAX_CLIP
#define MP5_DEFAULT_GIVE			MP5_MAX_CLIP
#define MRC_GR_DEFAULT_GIVE			0
#define SHOTGUN_DEFAULT_GIVE		SHOTGUN_MAX_CLIP
#define SHOTGUNXM_DEFAULT_GIVE		SHOTGUNXM_MAX_CLIP
#define CROSSBOW_DEFAULT_GIVE		CROSSBOW_MAX_CLIP
#define RPG_DEFAULT_GIVE			RPG_MAX_CLIP
#define GAUSS_DEFAULT_GIVE			GAUSS_MAX_CLIP
#define HANDGRENADE_DEFAULT_GIVE	1
#define SATCHEL_DEFAULT_GIVE		1
#define TRIPMINE_DEFAULT_GIVE		1
#define AR2_DEFAULT_GIVE			50
#define SNIPER_DEFAULT_GIVE			SNIPER_MAX_CLIP
#define G36C_DEFAULT_GIVE			G36C_MAX_CLIP
#define FIVESEVEN_DEFAULT_GIVE		FIVESEVEN_MAX_CLIP

// The amount of ammo given to a player by an ammo item.
#define AMMO_URANIUMBOX_GIVE	5
#define AMMO_BERETTACLIP_GIVE	BERETTA_MAX_CLIP
#define AMMO_DEAGLEBOX_GIVE		DEAGLE_MAX_CLIP
#define AMMO_MRCCLIP_GIVE		MRC_MAX_CLIP
#define AMMO_CHAINBOX_GIVE		200
#define AMMO_M203BOX_GIVE		1
#define AMMO_BUCKSHOTBOX_GIVE	8
#define AMMO_CROSSBOWCLIP_GIVE	CROSSBOW_MAX_CLIP
#define AMMO_RPGCLIP_GIVE		RPG_MAX_CLIP
#define AMMO_SNARKBOX_GIVE		5
#define AMMO_SNIPER_GIVE		5
#define AMMO_FIVESEVEN_GIVE		FIVESEVEN_MAX_CLIP
#define AMMO_HKMP5_GIVE			MP5_MAX_CLIP
#define AMMO_G36C_GIVE			MP5_MAX_CLIP

// diffusion - weapon damage
#define DMG_WPN_MRC				15
#define DMG_WPN_G36C			16
#define DMG_WPN_CROSSBOW		110
//#define DMG_WPN_DEAGLE		using BULLET_PLAYER_357 damage (90)
#define DMG_WPN_FIVESEVEN		35
#define DMG_WPN_GAUSS			10
#define DMG_WPN_GAUSS_FULL		150
//#define DMG_WPN_HKMP5			using BULLET_PLAYER_MP5 damage (15)
#define DMG_WPN_PISTOL			25
#define DMG_WPN_SHOTGUN			17
#define DMG_WPN_SHOTGUN_XM		15
#define DMG_WPN_KNIFE			27
#define DMG_WPN_SNIPER			150
#define DMG_WPN_DRONE			8
#define DMG_WPN_DRONE_MONST		2

//====================================================================
// weapon menu positions
//====================================================================
// slot 0 -----------------------------------
#define WPN_SLOT_KNIFE			0

#define WPN_POS_KNIFE			0
// slot 1 -----------------------------------
#define WPN_SLOT_BERETTA		1
#define WPN_SLOT_DEAGLE			1
#define WPN_SLOT_57				1

#define WPN_POS_BERETTA			0
#define WPN_POS_DEAGLE			1
#define WPN_POS_57				2
// slot 2 -----------------------------------
#define WPN_SLOT_AR2			2
#define WPN_SLOT_MRC			2
#define WPN_SLOT_G36C			2
#define WPN_SLOT_HKMP5			2
#define WPN_SLOT_SHOTGUN		2
#define WPN_SLOT_SHOTGUN_XM		2

#define WPN_POS_HKMP5			0
#define WPN_POS_MRC				1
#define WPN_POS_G36C			2
#define WPN_POS_SHOTGUN_XM		3
#define WPN_POS_SHOTGUN			4
#define WPN_POS_AR2				5
// slot 3 -----------------------------------
#define WPN_SLOT_GAUSS			3
#define WPN_SLOT_RPG			3
#define WPN_SLOT_SNIPER			3
#define WPN_SLOT_CROSSBOW		3

#define WPN_POS_RPG				0
#define WPN_POS_GAUSS			1
#define WPN_POS_SNIPER			2
#define WPN_POS_CROSSBOW		3
// slot 4 -----------------------------------
#define WPN_SLOT_TRIPMINE		4
#define WPN_SLOT_HANDGRENADE	4
#define WPN_SLOT_SATCHEL		4
#define WPN_SLOT_SMOKEGRENADE	4

#define WPN_POS_HANDGRENADE		0
#define WPN_POS_SMOKEGRENADE	1
#define WPN_POS_SATCHEL			2
#define WPN_POS_TRIPMINE		3
// slot 5 -----------------------------------
#define WPN_SLOT_DRONE			5
#define WPN_SLOT_SENTRY			5

#define WPN_POS_DRONE			0
#define WPN_POS_SENTRY			1

//====================================================================
// weapon animations
//====================================================================
enum
{
	TRIPMINE_ANIM_IDLE1 = 0,
	TRIPMINE_ANIM_IDLE2,
	TRIPMINE_ANIM_ARM1,
	TRIPMINE_ANIM_ARM2,
	TRIPMINE_ANIM_FIDGET,
	TRIPMINE_ANIM_HOLSTER,
	TRIPMINE_ANIM_DRAW,
	TRIPMINE_ANIM_WORLD,
	TRIPMINE_ANIM_GROUND,
};

enum
{
	AR2_ANIM_IDLE,
	AR2_ANIM_LAUNCH,
	AR2_ANIM_DEPLOY,
	AR2_ANIM_FIRE,
	AR2_ANIM_HOLSTER,
	AR2_ANIM_INSPECT
};

enum
{
	MRC_ANIM_IDLE = 0,
	MRC_ANIM_LAUNCH,
	MRC_ANIM_RELOAD,
	MRC_ANIM_DEPLOY,
	MRC_ANIM_FIRE,
	MRC_ANIM_INSPECT
};

enum
{
	CROSSBOW_ANIM_IDLE = 0,
	CROSSBOW_ANIM_IDLE_EMPTY,
	CROSSBOW_ANIM_FIDGET,
	CROSSBOW_ANIM_FIRE,
	CROSSBOW_ANIM_BOLTBACK,
	CROSSBOW_ANIM_FIRELAST,
	CROSSBOW_ANIM_RELOAD,
	CROSSBOW_ANIM_DRAW,
	CROSSBOW_ANIM_DRAW_EMPTY,
	CROSSBOW_ANIM_INSPECT
};

enum
{
	DRONE_ANIM_IDLE = 0,
	DRONE_ANIM_DEPLOY,
	DRONE_ANIM_DEPLOYSLOW,
	DRONE_ANIM_NODRONE,
};

enum
{
	DRONERADIO_ANIM_IDLE = 0,
	DRONERADIO_ANIM_DEPLOY,
	DRONERADIO_ANIM_CALL,
	DRONERADIO_ANIM_HOLSTER,
};

enum
{
	DEAGLE_ANIM_IDLE = 0,
	DEAGLE_ANIM_FIDGET,
	DEAGLE_ANIM_FIRE,
	DEAGLE_ANIM_RELOAD_EMPTY,
	DEAGLE_ANIM_RELOAD,
	DEAGLE_ANIM_HOLSTER,
	DEAGLE_ANIM_DRAW,
	DEAGLE_ANIM_FIRE_EMPTY,
	DEAGLE_ANIM_INSPECT
};

enum
{
	WPN57_ANIM_IDLE = 0,
	WPN57_ANIM_SHOOT,
	WPN57_ANIM_SHOOT2,
	WPN57_ANIM_SHOOT_EMPTY,
	WPN57_ANIM_RELOAD,
	WPN57_ANIM_RELOAD_EMPTY,
	WPN57_ANIM_DEPLOY,
	WPN57_ANIM_INSPECT
};

enum
{
	G36C_ANIM_IDLE = 0,
	G36C_ANIM_RELOAD,
	G36C_ANIM_DRAW,
	G36C_ANIM_SHOOT,
	G36C_ANIM_RELOAD_EMPTY,
	G36C_ANIM_INSPECT
};

enum
{
	GAUSNIPER_ANIM_IDLE = 0,
	GAUSNIPER_ANIM_FIRE,
	GAUSNIPER_ANIM_HOLSTER,
	GAUSNIPER_ANIM_DRAW,
	GAUSNIPER_ANIM_INSPECT
};

enum // smokegrenade uses this too
{
	HANDGRENADE_ANIM_IDLE = 0,
	HANDGRENADE_ANIM_FIDGET,
	HANDGRENADE_ANIM_PINPULL,
	HANDGRENADE_ANIM_THROW1,	// toss
	HANDGRENADE_ANIM_THROW2,	// medium
	HANDGRENADE_ANIM_THROW3,	// hard
	HANDGRENADE_ANIM_HOLSTER,
	HANDGRENADE_ANIM_DRAW,
};

enum
{
	HKMP5_ANIM_IDLE = 0,
	HKMP5_ANIM_RELOAD_EMPTY,
	HKMP5_ANIM_RELOAD,
	HKMP5_ANIM_DRAW,
	HKMP5_ANIM_FIRE,
	HKMP5_ANIM_INSPECT
};


enum
{
	KNIFE_ANIM_IDLE = 0,
	KNIFE_ANIM_DRAW,
	KNIFE_ANIM_HOLSTER,
	KNIFE_ANIM_ATTACK1HIT,
	KNIFE_ANIM_ATTACK1MISS,
	KNIFE_ANIM_ATTACK2MISS,
	KNIFE_ANIM_ATTACK2HIT,
	KNIFE_ANIM_ATTACK3MISS,
	KNIFE_ANIM_ATTACK3HIT
};

enum
{
	RPG_ANIM_IDLE = 0,
	RPG_ANIM_FIDGET,
	RPG_ANIM_RELOAD,	// to reload
	RPG_ANIM_FIRE,	// to empty
	RPG_ANIM_HOLSTER1,	// loaded
	RPG_ANIM_DRAW1,	// loaded
	RPG_ANIM_HOLSTER2,	// unloaded
	RPG_ANIM_DRAW_UL,	// unloaded
	RPG_ANIM_IDLE_UL,	// unloaded idle
	RPG_ANIM_FIDGET_UL,	// unloaded fidget
};

enum
{
	SATCHEL_ANIM_IDLE1 = 0,
	SATCHEL_ANIM_FIDGET1,
	SATCHEL_ANIM_DRAW,
	SATCHEL_ANIM_DROP
};

enum
{
	SATCHEL_RADIO_ANIM_IDLE1 = 0,
	SATCHEL_RADIO_ANIM_FIDGET1,
	SATCHEL_RADIO_ANIM_DRAW,
	SATCHEL_RADIO_ANIM_FIRE,
	SATCHEL_RADIO_ANIM_HOLSTER
};

enum
{
	SENTRY_ANIM_IDLE = 0,
	SENTRY_ANIM_DEPLOY,
	SENTRY_ANIM_DEPLOYSLOW,
	SENTRY_ANIM_NOSENTRY,
};

enum
{
	SHOTGUN_ANIM_IDLE = 0,
	SHOTGUN_ANIM_FIRE,
	SHOTGUN_ANIM_FIRE2,
	SHOTGUN_ANIM_RELOAD,
	SHOTGUN_ANIM_END_RELOAD,
	SHOTGUN_ANIM_START_RELOAD,
	SHOTGUN_ANIM_DRAW,
	SHOTGUN_ANIM_END_RELOAD_EMPTY,
	SHOTGUN_ANIM_INSPECT
};

enum
{
	SHOTGUNXM_ANIM_IDLE = 0,
	SHOTGUNXM_ANIM_FIRE,
	SHOTGUNXM_ANIM_RELOAD,
	SHOTGUNXM_ANIM_END_RELOAD,
	SHOTGUNXM_ANIM_START_RELOAD,
	SHOTGUNXM_ANIM_DRAW,
	SHOTGUNXM_ANIM_END_RELOAD_EMPTY,
	SHOTGUNXM_ANIM_DRAW_AFTER_RELOAD,
	SHOTGUNXM_ANIM_INSPECT
};

enum
{
	SNIPER_ANIM_IDLE = 0,
	SNIPER_ANIM_DRAW,
	SNIPER_ANIM_SHOOT,
	SNIPER_ANIM_RELOAD_EMPTY,
	SNIPER_ANIM_RELOAD,
	SNIPER_ANIM_INSPECT
};

enum
{
	BERETTA_ANIM_IDLE = 0,
	BERETTA_ANIM_SHOOT,
	BERETTA_ANIM_SHOOT_EMPTY,
	BERETTA_ANIM_RELOAD,
	BERETTA_ANIM_RELOAD_NOT_EMPTY,
	BERETTA_ANIM_DRAW,
	BERETTA_ANIM_HOLSTER,
	BERETTA_ANIM_INSPECT
};

//====================================================================
// weapon timings
//====================================================================
#define DEFAULT_DEPLOY_TIME		0.5

#define AR2_DEPLOY_TIME			0.5
#define AR2_NEXT_PA_TIME		0.1
#define AR2_NEXT_SA_TIME		1.0

#define MRC_DEPLOY_TIME			1.0
#define MRC_NEXT_PA_TIME		0.1
#define MRC_NEXT_SA_TIME		1.0
#define MRC_RELOAD_TIME			2.0

#define CROSSBOW_DEPLOY_TIME	0.9
#define CROSSBOW_NEXT_PA_TIME	0.4
#define CROSSBOW_RELOAD_TIME	5.2
#define CROSSBOW_PUMP_TIME		1.7

#define DEAGLE_DEPLOY_TIME		1.0
#define DEAGLE_NEXT_PA_TIME		0.75
#define DEAGLE_RELOAD_TIME		2.6
#define DEAGLE_RELOADEMPTY_TIME	3.5

#define DRONE_DEPLOY_TIME		1.5

#define WPN57_DEPLOY_TIME		1.0
#define WPN57_NEXT_PA_TIME		0.2
#define WPN57_RELOAD_TIME		2.5
#define WPN57_RELOADEMPTY_TIME	2.8

#define G36C_DEPLOY_TIME		1.3
#define G36C_NEXT_PA_TIME		0.1
#define G36C_RELOAD_TIME		3.0
#define G36C_RELOADEMPTY_TIME	4.8

#define HKMP5_DEPLOY_TIME		1.0
#define HKMP5_NEXT_PA_TIME		0.1
#define HKMP5_RELOAD_TIME		2.6
#define HKMP5_RELOADEMPTY_TIME	3.5

#define KNIFE_DEPLOY_TIME		1.1
#define KNIFE_NEXT_PA_TIME		0.5
#define KNIFE_NEXT_SA_TIME		1.25

#define BERETTA_DEPLOY_TIME		1.0
#define BERETTA_NEXT_PA_TIME	0.3
#define BERETTA_NEXT_SA_TIME	0.2
#define BERETTA_RELOAD_TIME		2.5
#define BERETTA_RELOADEMPTY_TIME 2.9

#define RPG_RELOAD_TIME			2.1

#define SENTRY_DEPLOY_TIME		2.0

#define SHOTGUN_DEPLOY_TIME		0.6
#define SHOTGUN_NEXT_PA_TIME	0.9
#define SHOTGUN_NEXT_SA_TIME	1.2
#define SHOTGUN_STARTRELOAD_TIME 0.6
#define SHOTGUN_RELOAD_TIME		0.6
#define SHOTGUN_RELOAD_FINISH_TIME 0.7
#define SHOTGUN_RELOADEMPTY_FINISH_TIME 1.0

#define SHOTGUNXM_DEPLOY_TIME	0.6
#define SHOTGUNXM_NEXT_PA_TIME	0.5
#define SHOTGUNXM_STARTRELOAD_TIME 0.4
#define SHOTGUNXM_RELOAD_TIME	0.55
#define SHOTGUNXM_RELOAD_FINISH_TIME 0.8
#define SHOTGUNXM_RELOADEMPTY_FINISH_TIME 1.5
#define SHOTGUNXM_DRAWRELOADEMPTY_FINISH_TIME 1.8

#define SNIPER_DEPLOY_TIME		1.0
#define SNIPER_NEXT_PA_TIME		1.0
#define SNIPER_RELOAD_TIME		4.5
#define SNIPER_RELOADEMPTY_TIME 5.5

//====================================================================
// shell models (body)
//====================================================================
enum gun_shells
{
	SHELL_9MM = 0,
	SHELL_57,
	SHELL_50AE,
	SHELL_556,
	SHELL_50BMG,
	SHELL_12GAUGE,
};

#endif//WEAPONINFO_H