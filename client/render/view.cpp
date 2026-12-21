//=======================================================================
//			Copyright (C) Shambler Team 2005
//			r_view.cpp - multipass renderer
//=======================================================================

#include "hud.h"
#include "utils.h"
#include "r_view.h"
#include "ref_params.h"
#include "pm_movevars.h"
#include "pm_defs.h"
#include "r_local.h"
#include "r_studioint.h"
#include "r_studio.h"
#include "event_api.h"
#include <mathlib.h>

// thirdperson camera
void CAM_Think( void ) {}

Vector weapon_move_angles = g_vecZero;

void CL_CameraOffset( float *ofs )
{
	g_vecZero.CopyToArray( ofs );
}

int CL_IsThirdPerson( void )
{
	if( gHUD.m_iCameraMode == 1 )
		return 1;

	return 0;
}

bool CL_IsCrouching( void )
{
	return (gEngfuncs.GetLocalPlayer()->curstate.usehull == 1);
}

cl_entity_t *v_intermission_spot;
float v_idlescale;
int pause = 0;

float GunPosZCurrent = 0;
float GunPosXYCurrent = 0;

bool UnderwaterSoundPlaying = false;

// spectator mode
Vector		v_origin, v_angles, v_cl_angles, v_sim_org, v_lastAngles;
Vector	vJumpOrigin;
Vector	vJumpAngles;
float		v_frametime, v_lastDistance;
float		v_cameraRelaxAngle = 5.0f;
float		v_cameraFocusAngle = 35.0f;
qboolean	v_resetCamera = 1;
float gun_roll_angle = 0;
static cl_entity_t *tmpViewEnt = NULL;

#define	HL2_BOB_CYCLE_MIN	1.0f
#define	HL2_BOB_CYCLE_MAX	0.45f
#define	HL2_BOB			0.002f
#define	HL2_BOB_UP		0.5f
float    g_lateralBob;
float    g_verticalBob;
float RemapVal( float val, float A, float B, float C, float D );

cvar_t *gl_test;
cvar_t *gl_anisotropy;
cvar_t *r_extensions;
cvar_t *cl_bobcycle;
cvar_t *cl_bob;
cvar_t *cl_bobup;
cvar_t *cl_waterdist;
cvar_t *cl_chasedist;
cvar_t *cl_deathcam_smooth;
cvar_t *cl_weaponlag;
cvar_t *cl_vsmoothing;
cvar_t *v_centermove;
cvar_t *v_centerspeed;
cvar_t *gl_renderer;
cvar_t *gl_check_errors;
cvar_t *r_finish;
cvar_t *r_clear;
cvar_t *r_speeds;
cvar_t *r_novis;
cvar_t *r_nocull;
cvar_t *r_nosort;
cvar_t *r_lockpvs;
cvar_t *r_dynamic;
cvar_t *gl_shadows;
cvar_t *r_lightmap;
cvar_t *vid_gamma;
cvar_t *vid_brightness;
cvar_t *r_adjust_fov;
cvar_t *r_wireframe;
cvar_t *r_fullbright;
cvar_t *r_allow_3dsky;
cvar_t *gl_allow_portals;
cvar_t *gl_allow_screens;
cvar_t *r_drawentities;
cvar_t *r_drawworld;
cvar_t *r_drawsprites;
cvar_t *r_sprites_batch;
cvar_t *r_drawmodels;
cvar_t *r_recursion_depth;
cvar_t *r_lighting_modulate;
cvar_t *r_lighting_extended;
cvar_t *r_lightstyle_lerping;
cvar_t *r_cached_box_culling;
cvar_t *r_polyoffset;
cvar_t *r_grass;
cvar_t *r_grass_lighting;
cvar_t *r_grass_shadows;
cvar_t *r_grass_fade_start;
cvar_t *r_grass_fade_dist;
cvar_t *r_show_renderpass;
cvar_t *r_show_light_scissors;
cvar_t *r_show_normals;
cvar_t *r_show_lightprobes;
cvar_t *r_show_blocklight;
cvar_t *r_fade_props;
cvar_t *r_show_cubemaps;
cvar_t *r_bloom_sprites;
cvar_t *r_bloom;
cvar_t *thirdperson;
cvar_t *cl_hitmarker;
cvar_t *cl_muzzlelight;
cvar_t *cl_localweaponanims;
cvar_t *cl_achievement_notify;
cvar_t *cl_subtitles;
cvar_t *cl_showmsgs;
cvar_t *cl_viewmodelblend;
cvar_t *cl_viewmodel_extras;
cvar_t *cl_viewmodel_offset_x;
cvar_t *cl_viewmodel_offset_y;
cvar_t *cl_viewmodel_offset_z;
cvar_t *cl_tutor;
cvar_t *cl_showhealthbars;
cvar_t *cl_largehud;
cvar_t *cl_centerhud;
cvar_t *gl_sunshafts;
cvar_t *gl_sunshafts_blur;
cvar_t *gl_sunshafts_brightness;
cvar_t *gl_sunshafts_adaptive;
cvar_t *gl_renderscale;
cvar_t *gl_ssao;
cvar_t *gl_hbao;
cvar_t *gl_ssao_debug;
cvar_t *gl_smaa;
cvar_t *gl_tonemap;
cvar_t *gl_lensflare;
cvar_t *gl_water_refraction;
cvar_t *gl_water_planar;
cvar_t *gl_exposure;
cvar_t *gl_emboss;
cvar_t *gl_specular;
cvar_t *gl_cubemaps;
cvar_t *gl_bump;
cvar_t *gl_heateffect_force;
cvar_t *cl_notbn;
cvar_t *r_show_tbn;
cvar_t *r_flashlightlockposition;
cvar_t *cl_crosshair;
cvar_t *cl_crosshair_reloading;
cvar_t *cl_crosshair_scale;
cvar_t *cl_useicon;
cvar_t *cl_oldammohud;
cvar_t *cl_spreesounds;
cvar_t *room_type;
cvar_t *room_type_auto;
cvar_t *r_blur;
cvar_t *r_blur_threshold;
cvar_t *r_blur_strength; // only horizontal blur
cvar_t *r_shadowquality;
cvar_t *r_sun_shadow;
cvar_t *r_sun_shadow_dist;
cvar_t *r_sun_shadow_size;
cvar_t *r_sun_shadow_intensity;
cvar_t *r_sun_shadow_offset_factor;
cvar_t *r_sun_shadow_offset_units;
cvar_t *r_sun_shadow_bias;
cvar_t *r_sun_shadow_twosided;
cvar_t *r_mirrorquality;
cvar_t *r_testdlight;
cvar_t *hud_fontscale;
cvar_t *r_pvs_radius;
cvar_t *r_decals_ext;
cvar_t *gl_fsr;
cvar_t *fps_max;
cvar_t *gl_texture_nearest;
cvar_t *cl_gunsmoke;
cvar_t *gl_msaa;

cvar_t	v_iyaw_cycle = { "v_iyaw_cycle", "2", 0, 2 };
cvar_t	v_iroll_cycle = { "v_iroll_cycle", "0.5", 0, 0.5 };
cvar_t	v_ipitch_cycle = { "v_ipitch_cycle", "1", 0, 1 };
cvar_t	v_iyaw_level = { "v_iyaw_level", "0.3", 0, 0.3f };
cvar_t	v_iroll_level = { "v_iroll_level", "0.1", 0, 0.1f };
cvar_t	v_ipitch_level = { "v_ipitch_level", "0.3", 0, 0.3f };

cvar_t *ui_is_active;
cvar_t *ui_shadersdone;
cvar_t *ui_videooptions_active;
cvar_t *ui_forcenoblur;
cvar_t *cl_background;
cvar_t *ui_crosshair_setup;

int g_iPlayerClass;
int g_iTeamNumber;
int g_iUser1 = 0;
int g_iUser2 = 0;
int g_iUser3 = 0;
float g_fFrametime = 0.0f;

//============================================================================== 
//				VIEW RENDERING 
//============================================================================== 

//============================================================
// V_ChangeView: switch between first/third person view.
//============================================================
void V_ChangeView( void )
{
	if( cl_background->value > 0 )
	{
		gHUD.m_iCameraMode = 0;
		return;
	}
	
	if( CVAR_TO_BOOL( thirdperson ) )
	{
		if( g_iUser1 )
		{
			gEngfuncs.Con_Printf( "Thirdperson is not allowed in spectator mode.\n" );
			gHUD.m_iCameraMode = 0;
		}
		else
			gHUD.m_iCameraMode = 1;
	}
	else
		gHUD.m_iCameraMode = 0;
}

//=======================================================================
// PlayWallSlideSound: play a sound of friction between player and walls
//=======================================================================
void PlayWallSlideSound( ref_params_t *pparams )
{
	bool SoundDisabled = false;

	if( (pparams->waterlevel > 1) || gHUD.InCar || g_iUser1 || pparams->intermission || (pparams->health <= 0) )
		SoundDisabled = true;

	if( SoundDisabled )
	{
		gEngfuncs.pEventAPI->EV_StopSound( gEngfuncs.GetLocalPlayer()->index, CHAN_STATIC, "player/wallslide.wav" );
		return;
	}

	Vector PlayerOrg = gEngfuncs.GetLocalPlayer()->origin;
	pmtrace_t LeftTrace, RightTrace, FrontTrace, BackTrace;

	// first I checked the centers of the sides, but it's better to check the corners after all
	Vector LeftTraceOrigin = PlayerOrg; LeftTraceOrigin.x -= 17;		LeftTraceOrigin.y += 17;
	Vector RightTraceOrigin = PlayerOrg; RightTraceOrigin.x += 17;		RightTraceOrigin.y += 17;
	Vector FrontTraceOrigin = PlayerOrg; FrontTraceOrigin.x -= 17;		FrontTraceOrigin.y -= 17;
	Vector BackTraceOrigin = PlayerOrg; BackTraceOrigin.x += 17;		BackTraceOrigin.y -= 17;

	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
	gEngfuncs.pEventAPI->EV_PlayerTrace( PlayerOrg, LeftTraceOrigin, PM_NORMAL, -1, &LeftTrace );
	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
	gEngfuncs.pEventAPI->EV_PlayerTrace( PlayerOrg, RightTraceOrigin, PM_NORMAL, -1, &RightTrace );
	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
	gEngfuncs.pEventAPI->EV_PlayerTrace( PlayerOrg, FrontTraceOrigin, PM_NORMAL, -1, &FrontTrace );
	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
	gEngfuncs.pEventAPI->EV_PlayerTrace( PlayerOrg, BackTraceOrigin, PM_NORMAL, -1, &BackTrace );
	//	gEngfuncs.Con_NPrintf( 2, "%f %f %f %f\n", LeftTrace.fraction, RightTrace.fraction, FrontTrace.fraction, BackTrace.fraction );

	int pitch = 50 + pparams->simvel.Length2D() * 0.2;
	pitch = bound( 50, pitch, 100 );

	float volume = 0;

	// we are touching the wall at some point.
	if( (LeftTrace.fraction < 1) || (RightTrace.fraction < 1) || (FrontTrace.fraction < 1) || (BackTrace.fraction < 1) )
		volume = pparams->simvel.Length2D() * 0.0005;

	volume = bound( 0, volume, 0.15 );
	if( volume < 0.01 ) volume = 0;

	// need to "play" sound all the time even at 0 volume so it wouldn't start from the beginning on every touch
	gEngfuncs.pEventAPI->EV_PlaySound( gEngfuncs.GetLocalPlayer()->index, NULL, CHAN_STATIC, "player/wallslide.wav", volume, 0, SND_CHANGE_VOL | SND_CHANGE_PITCH, pitch );
}

//=======================================================================
// PlayFlingWhooshSound: just like Portal! :)
//=======================================================================
void PlayFlingWhooshSound( ref_params_t *pparams )
{
	int min_fling_speed = 400;
	static float woosh_vol = 0.0f;

	float fWooshVolume = pparams->simvel.Length() - min_fling_speed;

	if( gHUD.bUsingBhop || CL_IsDead() || pparams->waterlevel == 3 || gHUD.InCar )
		fWooshVolume = 0.0f;

	if( fWooshVolume <= 0.0f && woosh_vol <= 0.0f )
	{
		gEngfuncs.pEventAPI->EV_StopSound( gEngfuncs.GetLocalPlayer()->index, CHAN_STATIC, "player/fling_whoosh.wav" );
		return;
	}

	fWooshVolume /= 2000.0f;
	if( fWooshVolume > 1.0f )
		fWooshVolume = 1.0f;

	woosh_vol = CL_UTIL_Approach( fWooshVolume, woosh_vol, g_fFrametime );

	gEngfuncs.pEventAPI->EV_PlaySound( gEngfuncs.GetLocalPlayer()->index, NULL, CHAN_STATIC, "player/fling_whoosh.wav", woosh_vol, 0, SND_CHANGE_VOL | SND_CHANGE_PITCH, PITCH_NORM );
}

//==========================
// V_Init
//==========================
void V_Init( void )
{
	v_centermove = CVAR_REGISTER( "v_centermove", "0.15", 0 );
	v_centerspeed = CVAR_REGISTER( "v_centerspeed", "500", 0 );

	cl_bobcycle = CVAR_REGISTER( "cl_bobcycle", "0.8", 0 );
	cl_bob = CVAR_REGISTER( "cl_bob", "0.01", 0 );
	cl_bobup = CVAR_REGISTER( "cl_bobup", "0.5", 0 );
	cl_waterdist = CVAR_REGISTER( "cl_waterdist", "4", 0 );
	cl_chasedist = CVAR_REGISTER( "cl_chasedist", "112", 0 );
	cl_deathcam_smooth = CVAR_REGISTER( "cl_deathcam_smooth", "14", FCVAR_ARCHIVE );
	cl_weaponlag = CVAR_REGISTER( "cl_weaponlag", "0.3", FCVAR_ARCHIVE );
	cl_hitmarker = CVAR_REGISTER( "cl_hitmarker", "1", FCVAR_ARCHIVE );
	cl_achievement_notify = CVAR_REGISTER( "cl_achievement_notify", "1", FCVAR_ARCHIVE );
	cl_showhealthbars = CVAR_REGISTER( "cl_showhealthbars", "0", FCVAR_ARCHIVE );
	cl_localweaponanims = CVAR_REGISTER( "cl_localweaponanims", "0", FCVAR_ARCHIVE );
	cl_subtitles = CVAR_REGISTER( "cl_subtitles", "1", FCVAR_ARCHIVE );
	cl_muzzlelight = CVAR_REGISTER( "cl_muzzlelight", "1", FCVAR_ARCHIVE );
	cl_showmsgs = CVAR_REGISTER( "cl_showmsgs", "0", FCVAR_ARCHIVE );
	cl_viewmodelblend = CVAR_REGISTER( "cl_viewmodelblend", "0", FCVAR_ARCHIVE );
	cl_viewmodel_extras = CVAR_REGISTER( "cl_viewmodel_extras", "0.5", FCVAR_ARCHIVE );
	cl_viewmodel_offset_x = CVAR_REGISTER( "cl_viewmodel_offset_x", "0", FCVAR_ARCHIVE );
	cl_viewmodel_offset_y = CVAR_REGISTER( "cl_viewmodel_offset_y", "0", FCVAR_ARCHIVE );
	cl_viewmodel_offset_z = CVAR_REGISTER( "cl_viewmodel_offset_z", "0", FCVAR_ARCHIVE );
	cl_tutor = CVAR_REGISTER( "cl_tutor", "1", FCVAR_ARCHIVE );
	cl_notbn = CVAR_REGISTER( "cl_notbn", "0", 0 );
	r_show_tbn = CVAR_REGISTER( "r_show_tbn", "0", 0 );
	cl_crosshair = CVAR_REGISTER( "cl_crosshair", "1", FCVAR_ARCHIVE );
	cl_crosshair_reloading = CVAR_REGISTER( "cl_crosshair_reloading", "1", FCVAR_ARCHIVE );
	cl_crosshair_scale = CVAR_REGISTER( "cl_crosshair_scale", "1.0", FCVAR_ARCHIVE );
	cl_useicon = CVAR_REGISTER( "cl_useicon", "1", FCVAR_ARCHIVE );
	cl_oldammohud = CVAR_REGISTER( "cl_oldammohud", "0", FCVAR_ARCHIVE ); // Camblu request
	cl_spreesounds = CVAR_REGISTER( "cl_spreesounds", "1", FCVAR_ARCHIVE );
	cl_largehud = CVAR_REGISTER( "cl_largehud", "2", FCVAR_ARCHIVE );
	cl_centerhud = CVAR_REGISTER( "cl_centerhud", "0", FCVAR_ARCHIVE );

	// setup some engine cvars for custom rendering
	r_extensions = CVAR_GET_POINTER( "gl_allow_extensions" );
	r_finish = CVAR_GET_POINTER( "gl_finish" );
	r_clear = CVAR_GET_POINTER( "gl_clear" );
	r_speeds = CVAR_GET_POINTER( "r_speeds" );
	gl_test = CVAR_GET_POINTER( "gl_test" );
	gl_anisotropy = CVAR_GET_POINTER( "gl_anisotropy" );
	room_type = CVAR_GET_POINTER( "room_type" );
	r_novis = CVAR_GET_POINTER( "r_novis" );
	r_nocull = CVAR_GET_POINTER( "r_nocull" );
	r_nosort = CVAR_GET_POINTER( "gl_nosort" );
	r_lockpvs = CVAR_GET_POINTER( "r_lockpvs" );
	r_dynamic = CVAR_GET_POINTER( "r_dynamic" );
	r_lightmap = CVAR_GET_POINTER( "r_lightmap" );
	r_wireframe = CVAR_GET_POINTER( "gl_wireframe" );
	r_adjust_fov = CVAR_GET_POINTER( "r_adjust_fov" );
	gl_check_errors = CVAR_GET_POINTER( "gl_check_errors" );
	vid_gamma = CVAR_GET_POINTER( "gamma" );
	vid_brightness = CVAR_GET_POINTER( "brightness" );
	r_polyoffset = CVAR_GET_POINTER( "gl_polyoffset" );
	hud_fontscale = CVAR_GET_POINTER( "hud_fontscale" );
	r_fullbright = CVAR_GET_POINTER( "r_fullbright" );
	r_drawentities = CVAR_GET_POINTER( "r_drawentities" );
	r_lighting_modulate = CVAR_GET_POINTER( "r_lighting_modulate" );
	r_lightstyle_lerping = CVAR_GET_POINTER( "cl_lightstyle_lerping" );
	r_lighting_extended = CVAR_GET_POINTER( "r_lighting_extended" );
	r_pvs_radius = CVAR_GET_POINTER( "r_pvs_radius" );
	fps_max = CVAR_GET_POINTER( "fps_max" );
	gl_texture_nearest = CVAR_GET_POINTER( "gl_texture_nearest" );

	cl_vsmoothing = CVAR_REGISTER( "cl_vsmoothing", "0.05", FCVAR_ARCHIVE );
	gl_allow_portals = CVAR_REGISTER( "gl_allow_portals", "1", FCVAR_ARCHIVE | FCVAR_CLIENTDLL );
	gl_allow_screens = CVAR_REGISTER( "gl_allow_screens", "1", FCVAR_ARCHIVE | FCVAR_CLIENTDLL );
	gl_renderer = CVAR_REGISTER( "gl_renderer", "1", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	gl_shadows = CVAR_REGISTER( "gl_shadows", "1", FCVAR_CLIENTDLL | FCVAR_ARCHIVE );
	r_allow_3dsky = CVAR_REGISTER( "gl_allow_3dsky", "1", FCVAR_CHEAT );
	r_recursion_depth = CVAR_REGISTER( "gl_recursion_depth", "1", FCVAR_ARCHIVE );
	r_drawmodels = CVAR_REGISTER( "r_drawmodels", "1", FCVAR_CHEAT );
	r_cached_box_culling = CVAR_REGISTER( "r_cached_box_culling", "1", FCVAR_ARCHIVE );

	r_grass = CVAR_REGISTER( "r_grass", "1", FCVAR_ARCHIVE );
	r_grass_lighting = CVAR_REGISTER( "r_grass_lighting", "1", FCVAR_ARCHIVE );
	r_grass_shadows = CVAR_REGISTER( "r_grass_shadows", "1", FCVAR_ARCHIVE );
	r_grass_fade_start = CVAR_REGISTER( "r_grass_fade_start", "2048", FCVAR_ARCHIVE );
	r_grass_fade_dist = CVAR_REGISTER( "r_grass_fade_dist", "2048", FCVAR_ARCHIVE );

	r_drawworld = CVAR_REGISTER( "r_drawworld", "1", FCVAR_CHEAT );
	r_drawsprites = CVAR_REGISTER( "r_drawsprites", "1", FCVAR_CHEAT );
	r_sprites_batch = CVAR_REGISTER( "r_sprites_batch", "1", FCVAR_ARCHIVE );
	r_show_renderpass = CVAR_REGISTER( "r_show_renderpass", "0", 0 );
	r_show_light_scissors = CVAR_REGISTER( "r_show_light_scissors", "0", 0 );
	r_show_normals = CVAR_REGISTER( "r_show_normals", "0", 0 );
	r_show_lightprobes = CVAR_REGISTER( "r_show_lightprobes", "0", 0 );
	r_show_blocklight = CVAR_REGISTER( "r_show_blocklight", "0", 0 );

	r_fade_props = CVAR_REGISTER( "r_fade_props", "1", FCVAR_ARCHIVE );
	r_show_cubemaps = CVAR_REGISTER( "r_show_cubemaps", "0", 0 );
	r_bloom_sprites = CVAR_REGISTER( "r_bloom_sprites", "0", FCVAR_ARCHIVE );
	r_bloom = CVAR_REGISTER( "r_bloom", "0", FCVAR_ARCHIVE );
	thirdperson = CVAR_REGISTER( "thirdperson", "0", FCVAR_CHEAT );
	r_blur = CVAR_REGISTER( "r_blur", "1", FCVAR_ARCHIVE );
	r_blur_threshold = CVAR_REGISTER( "r_blur_threshold", "5", FCVAR_ARCHIVE );
	r_blur_strength = CVAR_REGISTER( "r_blur_strength", "1", FCVAR_ARCHIVE );
	gl_sunshafts = CVAR_REGISTER( "gl_sunshafts", "1", FCVAR_ARCHIVE );
	gl_sunshafts_blur = CVAR_REGISTER( "gl_sunshafts_blur", "0.15", FCVAR_ARCHIVE );
	gl_sunshafts_brightness = CVAR_REGISTER( "gl_sunshafts_brightness", "0", FCVAR_ARCHIVE );
	gl_sunshafts_adaptive = CVAR_REGISTER( "gl_sunshafts_adaptive", "0", FCVAR_ARCHIVE );
	gl_ssao = CVAR_REGISTER( "gl_ssao", "0", FCVAR_ARCHIVE );
	gl_hbao = CVAR_REGISTER( "gl_hbao", "0", FCVAR_ARCHIVE );
	gl_ssao_debug = CVAR_REGISTER( "gl_ssao_debug", "0", FCVAR_CHEAT );
	gl_smaa = CVAR_REGISTER( "gl_smaa", "0", FCVAR_ARCHIVE );
	gl_tonemap = CVAR_REGISTER( "gl_tonemap", "0", FCVAR_ARCHIVE );
	r_shadowquality = CVAR_REGISTER( "r_shadowquality", "2", FCVAR_ARCHIVE );
	r_sun_shadow = CVAR_REGISTER( "r_sun_shadow", "1", FCVAR_ARCHIVE );		// realtime directional shadow for the sun near the view
	r_sun_shadow_dist = CVAR_REGISTER( "r_sun_shadow_dist", "800", FCVAR_ARCHIVE );	// cascade coverage distance around the view
	r_sun_shadow_size = CVAR_REGISTER( "r_sun_shadow_size", "1024", FCVAR_ARCHIVE );	// sun shadow map resolution
	r_sun_shadow_intensity = CVAR_REGISTER( "r_sun_shadow_intensity", "0.65", FCVAR_ARCHIVE );	// how dark the sun shadow gets, the rest stands in for baked bounce light
	r_sun_shadow_offset_factor = CVAR_REGISTER( "r_sun_shadow_offset_factor", "2", FCVAR_ARCHIVE );	// slope-scaled depth offset for the sun shadow casters
	r_sun_shadow_offset_units = CVAR_REGISTER( "r_sun_shadow_offset_units", "4", FCVAR_ARCHIVE );	// constant depth offset for the sun shadow casters
	r_sun_shadow_bias = CVAR_REGISTER( "r_sun_shadow_bias", "2", FCVAR_ARCHIVE );		// receiver depth bias in world units, raise to fight acne, lower to fight peter-panning
	r_sun_shadow_twosided = CVAR_REGISTER( "r_sun_shadow_twosided", "1", FCVAR_ARCHIVE );	// draw the sun shadow casters double-sided so one-sided walls can't leak light
	r_mirrorquality = CVAR_REGISTER( "r_mirrorquality", "3", FCVAR_ARCHIVE );
	r_testdlight = CVAR_REGISTER( "r_testdlight", "0", FCVAR_CHEAT );
	gl_lensflare = CVAR_REGISTER( "gl_lensflare", "1", FCVAR_ARCHIVE );
	gl_water_refraction = CVAR_REGISTER( "gl_water_refraction", "1", FCVAR_ARCHIVE );
	gl_water_planar = CVAR_REGISTER( "gl_water_planar", "0", FCVAR_ARCHIVE );
	gl_exposure = CVAR_REGISTER( "gl_exposure", "1", FCVAR_ARCHIVE );
	gl_emboss = CVAR_REGISTER( "gl_emboss", "1", FCVAR_ARCHIVE );
	gl_specular = CVAR_REGISTER( "gl_specular", "1", FCVAR_ARCHIVE );
	gl_bump = CVAR_REGISTER( "gl_bump", "1", FCVAR_ARCHIVE );
	r_flashlightlockposition = CVAR_REGISTER( "r_flashlightlockposition", "0", FCVAR_CHEAT );
	gl_heateffect_force = CVAR_REGISTER( "gl_heateffect_force", "0", FCVAR_CHEAT );
	gl_renderscale = CVAR_REGISTER( "gl_renderscale", "1.0", FCVAR_ARCHIVE );
	room_type_auto = CVAR_REGISTER( "room_type_auto", "0", FCVAR_ARCHIVE );
	r_decals_ext = CVAR_REGISTER( "r_decals_ext", "1", FCVAR_ARCHIVE );
	gl_fsr = CVAR_REGISTER( "gl_fsr", "0", FCVAR_ARCHIVE );
	cl_gunsmoke = CVAR_REGISTER( "cl_gunsmoke", "1", FCVAR_ARCHIVE );
	gl_msaa = CVAR_GET_POINTER( "gl_msaa" );

	// cubemaps
	gEngfuncs.pfnAddCommand( "buildcubemaps", CL_BuildCubemaps_f );
	gl_cubemaps = CVAR_REGISTER( "gl_cubemaps", "1", FCVAR_ARCHIVE );

	ADD_COMMAND( "centerview", V_StartPitchDrift );

	ui_is_active = CVAR_REGISTER( "ui_is_active", "0", FCVAR_UNLOGGED );
	ui_shadersdone = CVAR_REGISTER( "ui_shadersdone", "0", FCVAR_UNLOGGED );
	ui_crosshair_setup = CVAR_REGISTER( "ui_crosshair_setup", "0", FCVAR_UNLOGGED );
	ui_videooptions_active = CVAR_REGISTER( "ui_videooptions_active", "0", FCVAR_UNLOGGED );
	ui_forcenoblur = CVAR_REGISTER( "ui_forcenoblur", "0", FCVAR_UNLOGGED );
	cl_background = CVAR_GET_POINTER( "cl_background" );
}

void V_VidInit( void )
{
	PrevViewAngles = g_vecZero;
	PrevViewOrg = g_vecZero;
	gun_roll_angle = 0;
	weapon_move_angles = g_vecZero;
	tmpViewEnt = NULL;
	gHUD.iKillerIndex = 0;
	gHUD.fLerpToKiller = 0.0f;
	if( vid_brightness->value <= 0.0 ) CVAR_SET_FLOAT( "brightness", 1.5f ); // set default brightness to middle
}

float V_CalcBob( struct ref_params_s *pparams )
{
	if( cl_bob->value <= 0.0f )
		return 0.0f;

	static	double	bobtime;
	static float	bob;
	float	cycle;
	static float	lasttime;
	Vector	vel;

	if( pparams->onground == -1 || pparams->time == lasttime )
	{
		// just use old value
		return bob;
	}

	lasttime = pparams->time;

	bobtime += pparams->frametime;
	cycle = bobtime - (int)(bobtime / cl_bobcycle->value) * cl_bobcycle->value;
	cycle /= cl_bobcycle->value;

	if( cycle < cl_bobup->value )
		cycle = M_PI * cycle / cl_bobup->value;
	else
		cycle = M_PI + M_PI * (cycle - cl_bobup->value) / (1.0 - cl_bobup->value);

	// bob is proportional to simulated velocity in the xy plane
	// (don't count Z, or jumping messes it up)
	vel = pparams->simvel;
	vel[2] = 0;

	bob = sqrt( vel[0] * vel[0] + vel[1] * vel[1] ) * bound( 0.0f, cl_bob->value, 0.1f );
	bob = bob * 0.3 + bob * 0.7 * sin( cycle );
	//	bob = Q_min( bob, 4 );
	//	bob = Q_max( bob, -7 );
	return bob;
}

float V_CalcNewBob( struct ref_params_s *pparams )  // diffusion hl2 bob
{
	static    float bobtime;
	static    float lastbobtime;
	float    cycle;

	Vector vel = pparams->simvel;
	vel[2] = 0;

	if( pparams->onground == -1 || pparams->time == lastbobtime )
		return 0.0f;

	float speed = sqrt( vel[0] * vel[0] + vel[1] * vel[1] );

	speed = bound( -320, speed, 320 );

	float bob_offset = RemapVal( speed, 0, 320, 0.0f, 1.0f );

	bobtime += (pparams->time - lastbobtime) * bob_offset;
	lastbobtime = pparams->time;

	// Calculate the vertical bob
	cycle = bobtime - (int)(bobtime / HL2_BOB_CYCLE_MAX) * HL2_BOB_CYCLE_MAX;
	cycle /= HL2_BOB_CYCLE_MAX;

	if( cycle < HL2_BOB_UP )
		cycle = M_PI * cycle / HL2_BOB_UP;
	else
		cycle = M_PI + M_PI * (cycle - HL2_BOB_UP) / (1.0 - HL2_BOB_UP);

	g_verticalBob = speed * 0.01f;

	if( gEngfuncs.GetLocalPlayer()->curstate.effects & EF_UPSIDEDOWN )
		g_verticalBob = g_verticalBob * 0.3 - g_verticalBob * 0.7 * sin( cycle );
	else
		g_verticalBob = g_verticalBob * 0.3 + g_verticalBob * 0.7 * sin( cycle );

	g_verticalBob = bound( -15.0f, g_verticalBob, 4.0f );

	//Calculate the lateral bob
	cycle = bobtime - (int)(bobtime / HL2_BOB_CYCLE_MAX * 2) * HL2_BOB_CYCLE_MAX * 2;
	cycle /= HL2_BOB_CYCLE_MAX * 2;

	if( cycle < HL2_BOB_UP )
		cycle = M_PI * cycle / HL2_BOB_UP;
	else
		cycle = M_PI + M_PI * (cycle - HL2_BOB_UP) / (1.0 - HL2_BOB_UP);

	g_lateralBob = speed * 0.004f;
	g_lateralBob = g_lateralBob * 0.3 + g_lateralBob * 0.7 * sin( cycle );

	g_lateralBob = bound( -7.0f, g_lateralBob, 4.0f );

	//NOTENOTE: We don't use this return value in our case (need to restructure the calculation function setup!)
	return 0.0f;
}

//=================================================================================================
// DSP_Automatic: an experiment to set room_type automatically based on room size
//=================================================================================================
void DSP_Automatic( void )
{
	static int current_room_type = 0;
	static int current_trace = 0;
	
	if( room_type_auto->value <= 0 )
	{
		// make sure to reset to default when turned off
		if( current_room_type > 0 )
		{
			room_type->value = 0;
			current_room_type = 0;
			current_trace = 0;
		}
		return;
	}

	const bool bDebug = (room_type_auto->value > 1);

	// one trace per frame
	Vector PlayerOrg = tr.viewparams.vieworg;
	pmtrace_t LeftTrace, RightTrace, FrontTrace, BackTrace, UpTrace, DownTrace;
	static int RoomW = 0;
	static int RoomL = 0;
	static int RoomH = 0;
	static bool Outdoors = false;
	static bool bRoomReady = false;
	static int LeftContents = 0;
	static int RightContents = 0;
	static int FrontContents = 0;
	static int BackContents = 0;
	static int UpContents = 0;
	static int DownContents = 0;

	// new map or DSP reset, check from the beginning
	if( current_trace == 0 )
	{
		RoomW = 0;
		RoomL = 0;
		RoomH = 0;
		Outdoors = false;
		LeftContents = 0;
		RightContents = 0;
		FrontContents = 0;
		BackContents = 0;
		UpContents = 0;
		DownContents = 0;
		bRoomReady = false;
	}

	// check all horizontal directions and upwards
	Vector LeftTraceOrigin = PlayerOrg;		LeftTraceOrigin.x -= 10000;
	Vector RightTraceOrigin = PlayerOrg;	RightTraceOrigin.x += 10000;
	Vector FrontTraceOrigin = PlayerOrg;	FrontTraceOrigin.y -= 10000;
	Vector BackTraceOrigin = PlayerOrg;		BackTraceOrigin.y += 10000;
	Vector UpTraceOrigin = PlayerOrg;		UpTraceOrigin.z += 10000;
	Vector DownTraceOrigin = PlayerOrg;		DownTraceOrigin.z -= 10000;

	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
	switch( current_trace )
	{
	case 0:
		gEngfuncs.pEventAPI->EV_PlayerTrace( PlayerOrg, UpTraceOrigin, PM_NORMAL, -1, &UpTrace );
		if( POINT_CONTENTS( UpTrace.endpos ) == CONTENTS_SKY )
			Outdoors = true;
		RoomH += (UpTrace.endpos - PlayerOrg).Length();
		if( bDebug )
		{
			gEngfuncs.pEfxAPI->R_ParticleLine( (float *)PlayerOrg, (float *)UpTrace.endpos, 70, 169, 255, 0 );
			CL_UTIL_Sparks( UpTrace.endpos );
		}
		current_trace++;
		break;

	case 1:
		gEngfuncs.pEventAPI->EV_PlayerTrace( PlayerOrg, DownTraceOrigin, PM_NORMAL, -1, &DownTrace );
		//	DownContents = POINT_CONTENTS( DownTrace.endpos );
		RoomH += (DownTrace.endpos - PlayerOrg).Length();
		if( bDebug )
		{
			gEngfuncs.pEfxAPI->R_ParticleLine( (float *)PlayerOrg, (float *)DownTrace.endpos, 70, 169, 255, 0 );
			CL_UTIL_Sparks( DownTrace.endpos );
		}
		current_trace++;
		break;

	case 2:
		gEngfuncs.pEventAPI->EV_PlayerTrace( PlayerOrg, LeftTraceOrigin, PM_NORMAL, -1, &LeftTrace );
		//	LeftContents = POINT_CONTENTS( LeftTrace.endpos );
		RoomW += (LeftTrace.endpos - PlayerOrg).Length();
		if( bDebug )
		{
			gEngfuncs.pEfxAPI->R_ParticleLine( (float *)PlayerOrg, (float *)LeftTrace.endpos, 70, 169, 255, 0 );
			CL_UTIL_Sparks( LeftTrace.endpos );
		}
		current_trace++;
		break;

	case 3:
		gEngfuncs.pEventAPI->EV_PlayerTrace( PlayerOrg, RightTraceOrigin, PM_NORMAL, -1, &RightTrace );
		//	RightContents = POINT_CONTENTS( RightTrace.endpos );
		RoomW += (RightTrace.endpos - PlayerOrg).Length();
		if( bDebug )
		{
			gEngfuncs.pEfxAPI->R_ParticleLine( (float *)PlayerOrg, (float *)RightTrace.endpos, 70, 169, 255, 0 );
			CL_UTIL_Sparks( RightTrace.endpos );
		}
		current_trace++;
		break;

	case 4:
		gEngfuncs.pEventAPI->EV_PlayerTrace( PlayerOrg, FrontTraceOrigin, PM_NORMAL, -1, &FrontTrace );
		//	FrontContents = POINT_CONTENTS( FrontTrace.endpos );
		RoomL += (FrontTrace.endpos - PlayerOrg).Length();
		if( bDebug )
		{
			gEngfuncs.pEfxAPI->R_ParticleLine( (float *)PlayerOrg, (float *)FrontTrace.endpos, 70, 169, 255, 0 );
			CL_UTIL_Sparks( FrontTrace.endpos );
		}
		current_trace++;
		break;

	case 5:
		gEngfuncs.pEventAPI->EV_PlayerTrace( PlayerOrg, BackTraceOrigin, PM_NORMAL, -1, &BackTrace );
		//	BackContents = POINT_CONTENTS( BackTrace.endpos );
		RoomL += (BackTrace.endpos - PlayerOrg).Length();
		if( bDebug )
		{
			gEngfuncs.pEfxAPI->R_ParticleLine( (float *)PlayerOrg, (float *)BackTrace.endpos, 70, 169, 255, 0 );
			CL_UTIL_Sparks( BackTrace.endpos );
		}
		current_trace = 0; // reset trace sequence
		bRoomReady = true; // room is now ready to change to new DSP
		break;
	}

	if( bRoomReady )
	{
		// select desired room type
		int new_room_type = 0;
		if( Outdoors )
		{
			if( RoomW < 50 || RoomL < 50 )
				new_room_type = 17; // Concrete Small
			else if( RoomW < 500 || RoomL < 500 )
				new_room_type = 18; // Concrete Medium
			else
				new_room_type = 22; // Big 3
		}
		else // check for room sizes
		{
			if( RoomH < 50 ) // vent
			{
				if( RoomW < 50 || RoomL < 50 )
					new_room_type = 2; // Metal Small
				else if( RoomW < 250 || RoomL < 250 )
					new_room_type = 18; // Concrete Medium
				else if( RoomW < 500 || RoomL < 500 )
					new_room_type = 19; // Concrete Large
			}
			else if( RoomH < 160 ) // room
			{
				if( RoomW > 1000 || RoomL > 1000 )
					new_room_type = 10; // Chamber Large
				else if( RoomW > 600 || RoomL > 600 )
					new_room_type = 9; // Chamber Medium
				else
					new_room_type = 8; // Chamber Small
			}
			else if( RoomH < 500 ) // tunnel
			{
				if( RoomW > 1400 || RoomL > 1400 )
					new_room_type = 7; // Tunnel Large
				else if( RoomW > 1000 || RoomL > 1000 )
					new_room_type = 6; // Tunnel Medium
				else
					new_room_type = 5; // Tunnel Small
			}
			else if( RoomH < 1200 ) // cavern
			{
				if( RoomW > 2000 || RoomL > 2000 )
					new_room_type = 25; // Cavern Large
				else if( RoomW > 1000 || RoomL > 1000 )
					new_room_type = 24; // Cavern Medium
				else
					new_room_type = 23; // Cavern Small
			}
			else // just a huge space
			{
				if( RoomW > 4000 || RoomL > 4000 )
					new_room_type = 22; // Big 3
				else if( RoomW > 2200 || RoomL > 2200 )
					new_room_type = 21; // Big 2
				else
					new_room_type = 20; // Big 1
			}
		}

		if( current_room_type != new_room_type )
		{
			room_type->value = new_room_type;
			current_room_type = new_room_type;
		}

		if( bDebug )
		{
			const char *RoomTypes[29] =
			{
				"Normal (off)",		// (0) - The default, echo-less sound style.
				"Generic",			// (1) - A slightly more closed in sound than default.
				"Metal Small",		// (2) - Quite similar to Generic, with slightly more ring.
				"Metal Medium",		// (3) - As above, but with slightly longer echo.
				"Metal Large",		// (4) - As above, but with longer echo.
				"Tunnel Small",		// (5) - A drawn out, tinny sound.
				"Tunnel Medium",	// (6) - As above, by with more drawn out echo.
				"Tunnel Large",		// (7) - As above, but with a very drawn out echo.
				"Chamber Small",	// (8) - Similar to Generic, but with more echo.
				"Chamber Medium",	// (9) - As above, but with slightly longer echo.
				"Chamber Large",	// (10) - As above, but with a long echo.
				"Bright Small",		// (11) - Very similar to Generic.
				"Bright Medium",	// (12) - As above, but more open-sounding.
				"Bright Large",		// (13) - As above, but more open-sounding.
				"Water 1",			// (14) - A claustrophobic, muffled sound.
				"Water 2",			// (15) - As above, but with an echo.
				"Water 3",			// (16) - As above, but with a longer, ringing echo.
				"Concrete Large",	// (17) - Similar to Generic, but with a short echo.
				"Concrete Medium",	// (18) - As above, but with a longer echo.
				"Concrete Large",	// (19) - As above, but with a longer echo.
				"Big 1",			// (20) - An open sound with a spaced out, ringing echo.
				"Big 2",			// (21) - As above, but with a longer-lingering echo.
				"Big 3",			// (22) - As above, but with a much longer-lingering echo.
				"Cavern Small",		// (23) - A closed in sound with a fast-ringing echo.
				"Cavern Medium",	// (24) - As above, but with a longer-lingering echo.
				"Cavern Large",		// (25) - As above, but with a much longer-lingering echo.
				"Weirdo 1",			// (26) - Similar to Generic, but with a sharper sound.
				"Weirdo 2",			// (27) - As above, but with a high, ringing echo.
				"Weirdo 3",			// (28) - As above, but with a strange, high-pitched echo.
			};
			gEngfuncs.Con_NPrintf( 6, "ROOM (%s[%i]) W%i L%i H%i Sky? %s\n", RoomTypes[current_room_type], current_room_type, RoomW, RoomL, RoomH, Outdoors ? "Yes" : "No" );
		}
	}
}

extern cvar_t *cl_forwardspeed;

struct
{
	float	pitchvel;
	int  	nodrift;
	float	driftmove;
	double	laststop;
} pd;

//==========================
// V_StartPitchDrift
//==========================
void V_StartPitchDrift( void )
{
	if( pd.laststop == GET_CLIENT_TIME() )
	{
		// something else is keeping it from drifting
		return;
	}

	if( pd.nodrift || !pd.pitchvel )
	{
		pd.pitchvel = v_centerspeed->value;
		pd.driftmove = 0;
		pd.nodrift = 0;
	}
}

//==========================
// V_StopPitchDrift
//==========================
void V_StopPitchDrift( void )
{
	pd.laststop = GET_CLIENT_TIME();
	pd.nodrift = 1;
	pd.pitchvel = 0;
}

/*
===============
V_DriftPitch

Moves the client pitch angle towards idealpitch sent by the server.

If the user is adjusting pitch manually, either with lookup/lookdown,
mlook and mouse, or klook and keyboard, pitch drifting is constantly stopped.
===============
*/
void V_DriftPitch( struct ref_params_s *pparams )
{
	if( gEngfuncs.IsNoClipping() || !pparams->onground || pparams->demoplayback )
	{
		pd.driftmove = 0;
		pd.pitchvel = 0;
		return;
	}

	if( pd.nodrift )
	{
		if( fabs( pparams->cmd->forwardmove ) < cl_forwardspeed->value )
		{
			pd.driftmove = 0;
		}
		else
		{
			pd.driftmove += pparams->frametime;
		}

		if( pd.driftmove > v_centermove->value )
			V_StartPitchDrift();
		return;
	}

	float delta = pparams->idealpitch - pparams->cl_viewangles[PITCH];

	if( !delta )
	{
		pd.pitchvel = 0;
		return;
	}

	float move = pparams->frametime * pd.pitchvel;
	pd.pitchvel += pparams->frametime * v_centerspeed->value;

	if( delta > 0 )
	{
		if( move > delta )
		{
			pd.pitchvel = 0;
			move = delta;
		}

		pparams->cl_viewangles[PITCH] += move;
	}
	else if( delta < 0 )
	{
		if( move > -delta )
		{
			pd.pitchvel = 0;
			move = -delta;
		}

		pparams->cl_viewangles[PITCH] -= move;
	}
}

// diffusion - this is unfinished
void V_CalcSpectatorRefdef( struct ref_params_s *pparams )
{
	static vec3_t velocity( 0.0f, 0.0f, 0.0f );

	static int lastWeaponModelIndex = 0;
	static int lastViewModelIndex = 0;

	cl_entity_t *ent = gEngfuncs.GetEntityByIndex( g_iUser2 );

	pparams->onlyClientDraw = false;

	// refresh position
	v_sim_org = pparams->simorg;

	// get old values
	v_cl_angles = pparams->cl_viewangles;
	v_angles = pparams->viewangles;
	v_origin = pparams->vieworg;

	if( (g_iUser1 == OBS_IN_EYE /*|| gHUD.m_Spectator.m_pip->value == INSET_IN_EYE*/) && ent )
	{
		// calculate player velocity
		float timeDiff = ent->curstate.msg_time - ent->prevstate.msg_time;

		if( timeDiff > 0 )
		{
			Vector distance = ent->prevstate.origin - ent->curstate.origin;
			distance *= 1.0f / timeDiff;

			pparams->simvel = velocity * 0.9f + distance * 0.1f;
		}

		// predict missing client data and set weapon model ( in HLTV mode, inset in eye mode or in AG )
		if( gEngfuncs.IsSpectateOnly() ) // FIXME this doesn't work! it never activates.
		{
			V_GetInEyePos( g_iUser2, pparams->simorg, pparams->cl_viewangles );

			pparams->health = 1;

			cl_entity_t *gunModel = gEngfuncs.GetViewModel();

			if( lastWeaponModelIndex != ent->curstate.weaponmodel )
			{
				// weapon model changed
				lastWeaponModelIndex = ent->curstate.weaponmodel;
				lastViewModelIndex = V_FindViewModelByWeaponModel( lastWeaponModelIndex );
				if( lastViewModelIndex )
					gEngfuncs.pfnWeaponAnim( 0, 0 );	// reset weapon animation
				else
				{
					// model not found
					gunModel->model = NULL;	// disable weapon model
					lastWeaponModelIndex = lastViewModelIndex = 0;
				}
			}

			if( lastViewModelIndex )
			{
				gunModel->model = IEngineStudio.GetModelByIndex( lastViewModelIndex );
				gunModel->curstate.modelindex = lastViewModelIndex;
				gunModel->curstate.frame = 0;
				gunModel->curstate.colormap = 0;
				gunModel->index = g_iUser2;
			}
			else
				gunModel->model = NULL;	// disable weapon model
		}
		else
		{
			// only get viewangles from entity
			pparams->cl_viewangles = ent->angles;
			pparams->cl_viewangles[PITCH] *= -3.0f;	// see CL_ProcessEntityUpdate()
		}
	}

	v_frametime = pparams->frametime;

	if( pparams->nextView == 0 )
	{
		Vector null_vec( 0, 0, 0 );
		// first renderer cycle, full screen

		switch( g_iUser1 )
		{
		case OBS_CHASE_LOCKED:
			V_GetChasePos( g_iUser2, null_vec, v_origin, v_angles );
			break;

		case OBS_CHASE_FREE:
			V_GetChasePos( g_iUser2, v_cl_angles, v_origin, v_angles );
			break;

		case OBS_ROAMING:
			v_angles = v_cl_angles;
			v_origin = v_sim_org;
			break;

		case OBS_IN_EYE:
			V_GetInEyePos( g_iUser2, v_origin, v_angles ); //V_CalcFirstPersonRefdef(pparams);   // FIXME - it's supposed to be here. viewmodel doesn't work
			break;

		case OBS_MAP_FREE:
			//		pparams->onlyClientDraw = true;
			//		V_GetMapFreePosition(v_cl_angles, v_origin, v_angles);
			break;

		case OBS_MAP_CHASE:
			//		pparams->onlyClientDraw = true;
			//		V_GetMapChasePosition(g_iUser2, v_cl_angles, v_origin, v_angles);
			break;
		}

		//		if (gHUD.m_Spectator.m_pip->value)
		//			pparams->nextView = 1;	// force a second renderer view

		//		gHUD.m_Spectator.m_iDrawCycle = 0;
	}
	/*	else
		{
			// second renderer cycle, inset window

			// set inset parameters
			pparams->viewport[0] = XRES(gHUD.m_Spectator.m_OverviewData.insetWindowX);	// change viewport to inset window
			pparams->viewport[1] = YRES(gHUD.m_Spectator.m_OverviewData.insetWindowY);
			pparams->viewport[2] = XRES(gHUD.m_Spectator.m_OverviewData.insetWindowWidth);
			pparams->viewport[3] = YRES(gHUD.m_Spectator.m_OverviewData.insetWindowHeight);
			pparams->nextView = 0;	// on further view

			// override some settings in certain modes
			switch ((int)gHUD.m_Spectator.m_pip->value)
			{
			case INSET_CHASE_FREE: V_GetChasePos(g_iUser2, v_cl_angles, v_origin, v_angles);
				break;

			case INSET_IN_EYE:	V_CalcFirstPersonRefdef(pparams);
				break;

			case INSET_MAP_FREE:	pparams->onlyClientDraw = true;
	//			V_GetMapFreePosition(v_cl_angles, v_origin, v_angles);
				break;

			case INSET_MAP_CHASE:	pparams->onlyClientDraw = true;

	//			if (g_iUser1 == OBS_ROAMING)
	//				V_GetMapChasePosition(0, v_cl_angles, v_origin, v_angles);
	//			else
	//				V_GetMapChasePosition(g_iUser2, v_cl_angles, v_origin, v_angles);

				break;
			}

			gHUD.m_Spectator.m_iDrawCycle = 1;
		}*/

		// write back new values into pparams
	pparams->cl_viewangles = v_cl_angles;
	pparams->viewangles = v_angles;
	pparams->vieworg = v_origin;
}

int V_FindViewModelByWeaponModel( int weaponindex )
{
	// diffusion - FIXME need to check all the models and assignations...
	static const char *modelmap[][2] = {
		{ "models/p_crossbow.mdl",		"models/v_crossbow.mdl"		},
		{ "models/p_crowbar.mdl",		"models/v_crowbar.mdl"		},
		{ "models/p_egon.mdl",			"models/v_egon.mdl"			},
		{ "models/p_gausniper.mdl",		"models/v_gausniper.mdl"	},
		{ "models/p_9mmhandgun.mdl",	"models/v_9mmhandgun.mdl"	},
		{ "models/p_grenade.mdl",		"models/v_grenade.mdl"		},
		{ "models/p_hgun.mdl",			"models/v_hgun.mdl"			},
		{ "models/p_9mmAR.mdl",			"models/v_9mmAR.mdl"		},
		{ "models/p_357.mdl",			"models/v_357.mdl"			},
		{ "models/p_rpg.mdl",			"models/v_rpg.mdl"			},
		{ "models/p_shotgun.mdl",		"models/v_shotgun.mdl"		},
		{ "models/p_squeak.mdl",		"models/v_squeak.mdl"		},
		{ "models/p_tripmine.mdl",		"models/v_tripmine.mdl"		},
		{ "models/p_satchel_radio.mdl",	"models/v_satchel_radio.mdl"},
		{ "models/p_satchel.mdl",		"models/v_satchel.mdl"		},
		{ NULL, NULL } };

	struct model_s *weaponModel = IEngineStudio.GetModelByIndex( weaponindex );

	if( weaponModel )
	{
		int len = static_cast<int>(strlen( weaponModel->name ));
		int i = 0;

		while( modelmap[i] != NULL )
		{
			if( !Q_strnicmp( weaponModel->name, modelmap[i][0], len ) )
				return gEngfuncs.pEventAPI->EV_FindModelIndex( modelmap[i][1] );
			i++;
		}

		return 0;
	}
	else
		return 0;

}

void V_GetInEyePos( int target, Vector &origin, Vector &angles )
{
	if( !target )
	{
		// just copy a save in-map position
		angles = vJumpAngles;
		origin = vJumpOrigin;
		return;
	}

	cl_entity_t *ent = gEngfuncs.GetEntityByIndex( target );

	if( !ent )
		return;

	origin = ent->origin;
	angles = ent->angles;

	angles[PITCH] *= -3.0f;	// see CL_ProcessEntityUpdate()

	if( ent->curstate.solid == SOLID_NOT )
	{
		angles[ROLL] = 80;	// dead view angle
		origin[2] += -8; // PM_DEAD_VIEWHEIGHT
	}
	else if( ent->curstate.usehull == 1 )
		origin[2] += 12; // VEC_DUCK_VIEW;
	else
		// exact eye position can't be caluculated since it depends on
		// client values like cl_bobcycle, this offset matches the default values
		origin[2] += 28; // DEFAULT_VIEWHEIGHT
}

void V_GetChasePos( int target, Vector &cl_angles, Vector &origin, Vector &angles )
{
	cl_entity_t *ent = NULL;

	if( target )
		ent = gEngfuncs.GetEntityByIndex( target );

	if( !ent )
	{
		// just copy a save in-map position
		angles = vJumpAngles;
		origin = vJumpOrigin;
		return;
	}

	/*	if (gHUD.m_Spectator.m_autoDirector->value)
		{
			if (g_iUser3)
				V_GetDirectedChasePosition(ent, gEngfuncs.GetEntityByIndex(g_iUser3),
					angles, origin);
			else
				V_GetDirectedChasePosition(ent, (cl_entity_t*)0xFFFFFFFF, angles, origin);
		}
		else
		{*/
	if( cl_angles == g_vecZero )	// no mouse angles given, use entity angles ( locked mode )
	{
		angles = ent->angles;
		angles[0] *= -1;
	}
	else
		angles = cl_angles;

	origin = ent->origin;

	// a dead player trails its ragdoll, whose origin only moves at the ragdoll tick
	static Vector chaseOrg;
	static float chaseTime = 0.0f;
	static int chaseTarget = 0;

	if( FBitSet( ent->curstate.effects, EF_NODRAW ) && cl_deathcam_smooth->value > 0.0f )
	{
		float now = gEngfuncs.GetClientTime();
		float gap = now - chaseTime;

		// new target, a stall or a teleport: start from the target
		if( chaseTarget != target || chaseTime == 0.0f || gap <= 0.0f || gap > 0.5f || ( origin - chaseOrg ).Length() > 256.0f )
			chaseOrg = origin;
		else
			chaseOrg += ( origin - chaseOrg ) * ( 1.0f - exp( -g_fFrametime * cl_deathcam_smooth->value ));

		chaseTime = now;
		chaseTarget = target;
		origin = chaseOrg;
	}
	else
	{
		chaseTime = 0.0f;
	}

	origin[2] += 28; // DEFAULT_VIEWHEIGHT - some offset

	V_GetChaseOrigin( angles, origin, cl_chasedist->value, origin );
	//	}

	v_resetCamera = false;
}

void V_GetChaseOrigin( const Vector &angles, const Vector &origin, float distance, Vector &returnvec )
{
	Vector vecStart, vecEnd;
	int maxLoops = 8;

	Vector forward, right, up;

	// trace back from the target using the player's view angles
	AngleVectors( angles, forward, right, up );
	forward = -forward;
	
	vecStart = origin;
	vecEnd = vecStart + forward * distance;

	int ignoreent = -1;	// first, ignore no entity

#if 0
	pmtrace_t *trace;
	cl_entity_t *ent = NULL;
	while( maxLoops > 0 )
	{
		trace = gEngfuncs.PM_TraceLine( vecStart, vecEnd, PM_TRACELINE_PHYSENTSONLY, 2, ignoreent );
		if( trace->ent <= 0 ) break; // we hit the world or nothing, stop trace

		ent = GET_ENTITY( PM_GetPhysEntInfo( trace->ent ) );
		if( ent == NULL ) break;

		// hit non-player solid BSP, stop here
		if( ent->curstate.solid == SOLID_BSP && !ent->player )
			break;

		// if close enought to end pos, stop, otherwise continue trace
		if( (vecEnd - trace->endpos).Length() < 1.0f )
		{
			break;
		}
		else
		{
			ignoreent = trace->ent;	// ignore last hit entity
			vecStart = trace->endpos;
		}
		maxLoops--;
	}

	//	if( ent )
	//		ConPrintf( "Trace loops %i , entity %i, model %s, solid %i\n", (8 - maxLoops), ent->curstate.number, ent->model->name, ent->curstate.solid );

	//	returnvec = trace->endpos + trace->plane.normal * 8;
	VectorMA( trace->endpos, 4, trace->plane.normal, returnvec );
#else
	pmtrace_t trace;
	while( maxLoops > 0 )
	{
		gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
		// diffusion - PM_GLASS_IGNORE and PM_TRACELINE_PHYSENTSONLY take a lot of fps...
		gEngfuncs.pEventAPI->EV_PlayerTrace( vecStart, vecEnd, PM_TRACELINE_ANYVISIBLE, ignoreent, &trace );

		if( trace.ent > 0 )
		{
			cl_entity_t *ent = GET_ENTITY( PM_GetPhysEntInfo( trace.ent ) );

			if( ent != NULL )
			{
				if( ent->curstate.rendermode == kRenderNormal )
					break;

				if( ent->curstate.rendermode == kRenderTransTexture && ent->curstate.renderamt == 0 ) // HACKHACK invisible brush "collision"
					break;

				if( ent->curstate.rendermode == kRenderTransColor && ent->curstate.renderamt == 255 )
					break;
			}
		}
		else
			break;

		ignoreent = trace.ent;	// ignore last hit entity
		vecStart = trace.endpos;
		maxLoops--;
	}

	VectorMA( trace.endpos, 4, trace.plane.normal, returnvec );
#endif
}

//==========================
// V_CalcGunAngle
//==========================
void V_CalcGunAngle( struct ref_params_s *pparams )
{
	cl_entity_t *viewent;

	viewent = GET_VIEWMODEL();
	if( !viewent ) return;

	viewent->angles[YAW] = pparams->viewangles[YAW] + pparams->crosshairangle[YAW];
	viewent->angles[PITCH] = pparams->viewangles[PITCH] + pparams->crosshairangle[PITCH] * 0.25f;
	viewent->angles[ROLL] -= v_idlescale * sin( pparams->time * v_iroll_cycle.value ) * v_iroll_level.value;

	// don't apply all of the v_ipitch to prevent normally unseen parts of viewmodel from coming into view.
	viewent->angles[PITCH] -= v_idlescale * sin( pparams->time * v_ipitch_cycle.value ) * (v_ipitch_level.value * 0.5f);
	viewent->angles[YAW] -= v_idlescale * sin( pparams->time * v_iyaw_cycle.value ) * v_iyaw_level.value;

	viewent->angles[0] -= pparams->punchangle[0] / 2;
	viewent->angles[1] += pparams->punchangle[1] / 2;
	viewent->angles[2] += pparams->punchangle[2] / 2;

	viewent->latched.prevangles = viewent->angles;
	viewent->curstate.angles = viewent->angles;
}

//==========================
// V_CalcViewModelLag
//==========================
void V_CalcViewModelLag( ref_params_t *pparams, Vector &origin, Vector &angles, const Vector &original_angles )
{
	Vector vOriginalOrigin = origin;
	Vector vOriginalAngles = angles;

	// Calculate our drift
	Vector forward, right, up;

	AngleVectors( angles, forward, right, up );

	Vector vDifference;

	vDifference = forward - gHUD.m_vecLastFacing;

	float flSpeed = 3.0f;

	// If we start to lag too far behind, we'll increase the "catch up" speed.
	// Solves the problem with fast cl_yawspeed, m_yaw or joysticks rotating quickly.
	// The old code would slam lastfacing with origin causing the viewmodel to pop to a new position
	float flDiff = vDifference.Length();

	if( (flDiff > cl_weaponlag->value) && (cl_weaponlag->value > 0.0f) )
	{
		float flScale = flDiff / cl_weaponlag->value;
		flSpeed *= flScale;
	}

	// FIXME:  Needs to be predictable?
	if( tr.time != tr.oldtime )
		gHUD.m_vecLastFacing += vDifference * (flSpeed * g_fFrametime);
	// Make sure it doesn't grow out of control!!!
	gHUD.m_vecLastFacing = gHUD.m_vecLastFacing.Normalize();
	origin += (vDifference * -1.0f) * flSpeed * 0.25;

	// add subtle rolls
	// ----------------------------------------------------
	if( tr.time != tr.oldtime )
	{
		if( PrevViewAngles != g_vecZero && fabs( vOriginalAngles.x ) < 45 )
		{
			Vector2D vDifference2D = { vDifference.x, vDifference.y };
			float flDiff2D = vDifference2D.Length();
			float anglediff = (PrevViewAngles.y - pparams->viewangles.y);
			float dir = anglediff >= 0 ? 1.0f : -1.0f;
			if( fabs( anglediff ) < 0.01f )
				gun_roll_angle = lerp( gun_roll_angle, 0.0f, pparams->frametime * 5 );
			else
			{
				// fighting sudden countersteer, looks better
				if( dir == -1.0f && gun_roll_angle > 0.05f )
					gun_roll_angle = CL_UTIL_Approach( 0.0f, gun_roll_angle, pparams->frametime * (3.0f + fabs( anglediff )) );
				else if( dir == 1.0f && gun_roll_angle < -0.05f )
					gun_roll_angle = CL_UTIL_Approach( 0.0f, gun_roll_angle, pparams->frametime * (3.0f + fabs( anglediff )) );
				else
					gun_roll_angle = lerp( gun_roll_angle, flDiff2D * dir, pparams->frametime * 5.0f );
			}
		}
		else
			gun_roll_angle = CL_UTIL_Approach( 0.0f, gun_roll_angle, pparams->frametime * 3.0f );
	}

	if( gEngfuncs.GetLocalPlayer()->curstate.effects & EF_UPSIDEDOWN )
	{
		angles.z -= gun_roll_angle * 5.0f;
		angles.y -= gun_roll_angle * 2.0f;
	}
	else
	{
		angles.z += gun_roll_angle * 5.0f;
		angles.y -= gun_roll_angle * 2.0f;
	}
	// ----------------------------------------------------

	AngleVectors( original_angles, forward, right, up );

	float pitch = original_angles[PITCH];

	if( gEngfuncs.GetLocalPlayer()->curstate.effects & EF_UPSIDEDOWN )
	{
		if( pitch > 0.0f )
			pitch -= 360.0f;
		else if( pitch < -360.0f )
			pitch += 360.0f;
	}
	else
	{
		if( pitch > 180.0f )
			pitch -= 360.0f;
		else if( pitch < -180.0f )
			pitch += 360.0f;
	}

	if( cl_weaponlag->value <= 0.0f )
	{
		origin = vOriginalOrigin;
		angles = vOriginalAngles;
	}
	else
	{
		if( gEngfuncs.GetLocalPlayer()->curstate.effects & EF_UPSIDEDOWN )
		{
			origin += forward * (-(pitch + 180) * 0.015f);  // diffusion - was 0.035f
			origin += right * (-(pitch + 180) * 0.01f);    // was 0.03f
			if( pitch > -180.0f )
				origin += up * (-(pitch + 180) * 0.02f);
		}
		else
		{
			origin += forward * (-pitch * 0.015f);  // diffusion - was 0.035f
			origin += right * (-pitch * 0.01f);    // was 0.03f
			if( pitch > 0.0f ) // by Lev's request - lower weapon when looking down, but don't move it when looking up
				origin += up * (-pitch * 0.02f);
		}
	}

	// diffusion - addidle for weapon model
	float wpn_idle_scale = CL_IsCrouching() ? 0.4f : 0.75f;
	origin[ROLL] += sin( pparams->time * 0.5 ) * 0.05 * wpn_idle_scale;
	origin[PITCH] += sin( pparams->time ) * 0.15 * wpn_idle_scale;
	origin[YAW] += sin( pparams->time * 2 ) * 0.15 * wpn_idle_scale;

	// diffusion - lower the weapon
	static float add = 0.0f;
	if( gHUD.WeaponLowered )
		add = lerp( add, 25.0f, 5.0f * g_fFrametime );
	else
		add = lerp( add, 0.0f, 5.0f * g_fFrametime );
	if( add > 0.0f )
	{
		angles.x += add;
		angles.z -= add * 0.5f;
		origin += forward * add * 0.15f - right * add * 0.05f + up * add * 0.025f;
	//	origin.z += add * 0.025f;
	}

	// diffusion - add offsets
	origin += right * cl_viewmodel_offset_x->value;
	origin += forward * cl_viewmodel_offset_y->value;
	origin += up * cl_viewmodel_offset_z->value;
}

//==========================
// V_AddIdle
//==========================
void V_AddIdle( struct ref_params_s *pparams )
{
	pparams->viewangles[ROLL] += v_idlescale * sin( pparams->time * v_iroll_cycle.value ) * v_iroll_level.value;
	pparams->viewangles[PITCH] += v_idlescale * sin( pparams->time * v_ipitch_cycle.value ) * v_ipitch_level.value;
	pparams->viewangles[YAW] += v_idlescale * sin( pparams->time * v_iyaw_cycle.value ) * v_iyaw_level.value;
}

//==========================
// V_CalcViewRoll
//==========================
void V_CalcViewRoll( struct ref_params_s *pparams )
{
	float   sign, side, value;
	Vector  right;

	cl_entity_t *viewentity = GET_ENTITY( pparams->viewentity );
	if( !viewentity ) return;

	AngleVectors( viewentity->angles, NULL, right, NULL );
	side = DotProduct( pparams->simvel, right );
	sign = side < 0 ? -1 : 1;
	side = fabs( side );
	value = pparams->movevars->rollangle;

	if( side < pparams->movevars->rollspeed )
		side = side * value / pparams->movevars->rollspeed;
	else side = value;

	side = side * sign;
	pparams->viewangles[ROLL] += side;

	if( pparams->health <= 0 && (pparams->viewheight[2] != 0) )
	{
		// only roll the view if the player is dead and the viewheight[2] is nonzero 
		// this is so deadcam in multiplayer will work.
		pparams->viewangles[ROLL] = 80; // dead view angle
		return;
	}
}

//==========================
// V_CalcSendOrigin
//==========================
void V_CalcSendOrigin( struct ref_params_s *pparams )
{
	// never let view origin sit exactly on a node line, because a water plane can
	// dissapear when viewed with the eye exactly on it.
	// FIXME, we send origin at 1/128 now, change this?
	// the server protocol only specifies to 1/16 pixel, so add 1/32 in each axis
	pparams->vieworg += 0.03125f; // 1.0f / 32;
}

// remaps an angular variable to a 3 band function:
// 0 <= t < start :		f(t) = 0
// start <= t <= end :	f(t) = end * spline(( t-start) / (end-start) )  // s curve between clamped and linear
// end < t :			f(t) = t
float RemapAngleRange( float startInterval, float endInterval, float value, RemapAngleRange_CurvePart_t *peCurvePart )
{
	// Fixup the roll
	value = AngleNormalize( value );
	float absAngle = fabs( value );

	// beneath cutoff?
	if( absAngle < startInterval )
	{
		if( peCurvePart )
		{
			*peCurvePart = RemapAngleRange_CurvePart_Zero;
		}
		value = 0;
	}
	// in spline range?
	else if( absAngle <= endInterval )
	{
		float newAngle = SimpleSpline( (absAngle - startInterval) / (endInterval - startInterval) ) * endInterval;

		// grab the sign from the initial value
		if( value < 0 )
			newAngle *= -1;

		if( peCurvePart )
			*peCurvePart = RemapAngleRange_CurvePart_Spline;

		value = newAngle;
	}
	// else leave it alone, in linear range
	else if( peCurvePart )
		*peCurvePart = RemapAngleRange_CurvePart_Linear;

	return value;
}

float ApplyViewLocking( ref_params_t *params, float flAngleRaw, float flAngleClamped, ViewLockData_t &lockData, RemapAngleRange_CurvePart_t eCurvePart )
{
	// If we're set up to never lock this degree of freedom, return the clamped value.
	if( lockData.flLockInterval == 0 )
		return flAngleClamped;

	float flAngleOut = flAngleClamped;

	// Lock the view if we're in the linear part of the curve, and keep it locked
	// until some duration after we return to the flat (zero) part of the curve.
	if( (eCurvePart == RemapAngleRange_CurvePart_Linear) || (lockData.bLocked && (eCurvePart == RemapAngleRange_CurvePart_Spline)) )
	{
		lockData.bLocked = true;
		lockData.flUnlockTime = params->time + lockData.flLockInterval;
		flAngleOut = flAngleRaw;
	}
	else
	{
		if( (lockData.bLocked) && (params->time > lockData.flUnlockTime) )
		{
			lockData.bLocked = false;
			if( lockData.flUnlockBlendInterval > 0 )
				lockData.flUnlockTime = params->time;
			else
				lockData.flUnlockTime = 0;
		}

		if( !lockData.bLocked )
		{
			if( lockData.flUnlockTime != 0 )
			{
				// Blend out from the locked raw view (no remapping) to a remapped view.
				float flBlend = RemapValClamped( params->time - lockData.flUnlockTime, 0, lockData.flUnlockBlendInterval, 0, 1 );
				Msg( "BLEND %f\n", flBlend );

				flAngleOut = Lerp( flBlend, flAngleRaw, flAngleClamped );

				if( flBlend >= 1.0f )
					lockData.flUnlockTime = 0;
			}
			else
			{
				// Not blending out from a locked view to a remapped view.
				Msg( "CLAMPED\n" );
				flAngleOut = flAngleClamped;
			}
		}
		else
		{
			Msg( "STILL LOCKED\n" );
			flAngleOut = flAngleRaw;
		}
	}

	return flAngleOut;
}

//==========================
// V_CalcCameraRefdef
//==========================
void V_CalcCameraRefdef( struct ref_params_s *pparams )
{
	static float lasttime, oldz = 0;

	// get viewentity and monster eyeposition
	cl_entity_t *view = GET_ENTITY( pparams->viewentity );

	if( view )
	{
		// interpolate views for vehicle
		static Vector CarViewAng = g_vecZero;
		static Vector CarViewOrg = g_vecZero;
		static float lerptime = 1.0f;
		static float lerptime2 = 1.0f;
		if( tmpViewEnt == NULL || view->player )
			tmpViewEnt = view;

		if( gHUD.InCar )
		{
			if( tmpViewEnt != view )
			{
				lerptime = 0.0f;
				lerptime2 = 0.0f;
				tmpViewEnt = view;
			}

			if( CarViewOrg == g_vecZero )
				CarViewOrg = view->origin;
			if( CarViewAng == g_vecZero )
				CarViewAng = view->angles;

			if( lerptime < 1.0f )
			{
				const float lerpminspeed = (g_fFrametime * 0.5f);
				float lerpspeed = (g_fFrametime * 0.1f) + (gHUD.CarSpeed * 0.00025f);
				if( lerpspeed < lerpminspeed ) lerpspeed = lerpminspeed;
				lerptime += lerpspeed;
			}

			InterpolateOrigin( CarViewOrg, view->origin, CarViewOrg, lerptime );

			if( lerptime2 < 1.0f )
				lerptime2 += g_fFrametime * 0.5f;

			InterpolateAngles( CarViewAng, view->angles, CarViewAng, lerptime2 );
				
			pparams->viewangles = CarViewAng;
			pparams->vieworg = CarViewOrg;
		}
		else
		{
			tmpViewEnt = NULL;
			lerptime = 1.0f;
			lerptime2 = 1.0f;
			pparams->vieworg = view->origin;
			pparams->viewangles = view->angles;
			CarViewOrg = g_vecZero;
			CarViewAng = g_vecZero;
		}

		if( view == tr.pDrone )
		{
			Vector forward;
			AngleVectors( pparams->viewangles, forward, NULL, NULL );
			pparams->vieworg += forward * 4;
		}
		else
		{
			studiohdr_t *viewmonster = (studiohdr_t *)IEngineStudio.Mod_Extradata( view->model );

			if( viewmonster && view->curstate.eflags & EFLAG_SLERP )
			{
				Vector forward;
				AngleVectors( pparams->viewangles, forward, NULL, NULL );

				Vector viewpos = viewmonster->eyeposition;

				if( viewpos == g_vecZero )
					viewpos = Vector( 0, 0, 8 );	// monster_cockroach

				pparams->vieworg += viewpos + forward * 8;	// best value for humans
				// NOTE: fov computation moved into r_main.cpp

				// this is smooth stair climbing in thirdperson mode but not affected for client model :(
				if( !pparams->smoothing && pparams->onground && viewmonster != NULL )
				{
					const float delta = view->origin[2] - oldz;
					float steptime = pparams->time - lasttime;
					if( steptime < 0 )
						steptime = 0;

					if( delta > 0.0f )
					{
						oldz += steptime * 150.0f;

						if( oldz > view->origin[2] )
							oldz = view->origin[2];
						if( view->origin[2] - oldz > pparams->movevars->stepsize )
							oldz = view->origin[2] - pparams->movevars->stepsize;
					}
					else if( delta < 0.0f )
					{
						oldz -= steptime * 150.0f;

						if( oldz < view->origin[2] )
							oldz = view->origin[2];
						if( oldz - view->origin[2] > pparams->movevars->stepsize )
							oldz = view->origin[2] + pparams->movevars->stepsize;
					}
					else
					{
						oldz = view->origin[2];
					}

					pparams->vieworg[2] += oldz - view->origin[2];
				}
				else
				{
					oldz = view->origin[2];
				}
			}

			lasttime = pparams->time;
		}

		if( view->curstate.effects & EF_NUKE_ROCKET )
			pparams->viewangles.x = -pparams->viewangles.x; // stupid quake bug!

		// g-cont. apply shake to camera
		CalcShake();
		ApplyShake( pparams->vieworg, pparams->viewangles, 1.0f );
	}
}

#define MAX_SPOTS	16

//==========================
// V_FindIntermissionSpot
//==========================
cl_entity_t *V_FindIntermissionSpot( struct ref_params_s *pparams )
{
	int spotindex[MAX_SPOTS];
	cl_entity_t *ent;
	int i, j;

	// found intermission point
	for( i = 0, j = 0; i < pparams->max_entities; i++ )
	{
		ent = GET_ENTITY( i );

		if( ent && ent->curstate.eflags & EFLAG_INTERMISSION )
		{
			spotindex[j] = ent->index;
			if( ++j >= MAX_SPOTS ) break; // full
		}
	}

	// ok, we have list of intermission spots
	if( j != 0 )
	{
		if( j > 1 ) j = RANDOM_LONG( 0, j );
		ent = GET_ENTITY( spotindex[j - 1] );
	}
	else
	{
		// defaulted to player view
		ent = gEngfuncs.GetLocalPlayer();
	}

	return ent;
}

//==========================
// V_CalcIntermissionRefdef
//==========================
void V_CalcIntermissionRefdef( struct ref_params_s *pparams )
{
	// old code
/*	if (!v_intermission_spot)
		v_intermission_spot = V_FindIntermissionSpot( pparams );

	pparams->vieworg = v_intermission_spot->origin;
	pparams->viewangles = v_intermission_spot->angles;

	cl_entity_t *view = GET_VIEWMODEL();
	view->model = NULL;

	// allways idle in intermission
	float old = v_idlescale;
	v_idlescale = 1;
	V_AddIdle( pparams );
	v_idlescale = old;
*/
	cl_entity_t *ent, *view;
	float		old;

	// ent is the player model ( visible when out of body )
	ent = gEngfuncs.GetLocalPlayer();

	// view is the weapon model (only visible from inside body )
	view = gEngfuncs.GetViewModel();

	pparams->vieworg = pparams->simorg;
	pparams->viewangles = pparams->cl_viewangles;

	view->model = NULL;

	// always idle in intermission
	old = v_idlescale;
	v_idlescale = 1;

	V_AddIdle( pparams );

	//	if (gEngfuncs.IsSpectateOnly())
	//	{
	//		// in HLTV we must go to 'intermission' position by ourself
	//		VectorCopy(gHUD.m_Spectator.m_cameraOrigin, pparams->vieworg);
	//		VectorCopy(gHUD.m_Spectator.m_cameraAngles, pparams->viewangles);
	//	}

	v_idlescale = old;

	v_cl_angles = pparams->cl_viewangles;
	v_origin = pparams->vieworg;
	v_angles = pparams->viewangles;
}

//==========================
// V_CalcThirdPersonRefdef
//==========================
void V_CalcThirdPersonRefdef( struct ref_params_s *pparams )
{
	static float lasttime, oldz = 0;

	pparams->vieworg = pparams->simorg + pparams->viewheight;
	pparams->viewangles = pparams->cl_viewangles;

	if( pparams->health <= 0 && g_iUser2 > 0 )
	{
		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( g_iUser2 );
		if( ent && ent != GET_LOCAL_PLAYER() && ent->player )
		{
			Vector MyOrg = gHUD.vDeathPosition + pparams->viewheight;
			Vector KillerOrg = ent->origin + pparams->viewheight;

			Vector dest;
			if( gHUD.fLerpToKiller < 1.0f )
				gHUD.fLerpToKiller += g_fFrametime * 2.0f;
			VectorLerp( MyOrg, gHUD.fLerpToKiller, KillerOrg, dest );
			V_GetChaseOrigin( pparams->viewangles, dest, cl_chasedist->value, pparams->vieworg );
		}

		return;
	}

	V_CalcSendOrigin( pparams );

	static int lastHull = -1;
	const int currentHull = gEngfuncs.GetLocalPlayer()->curstate.usehull;
	if( currentHull == 1 && lastHull != 1 )
	{
		oldz = pparams->simorg[2];
	}
	lastHull = currentHull;

	const bool bSkipDownwardSmooth = (gHUD.m_iKeyBits & IN_DUCK) || CL_IsCrouching();
	const int iUpsideDown = (gEngfuncs.GetLocalPlayer()->curstate.effects & EF_UPSIDEDOWN) ? -1 : 1;

	// this is smooth stair climbing in thirdperson mode but not affected for client model :(
	if( !pparams->smoothing && pparams->onground )
	{
		const float delta = (pparams->simorg[2] - oldz) * iUpsideDown;
		float steptime = pparams->time - lasttime;
		if( steptime < 0 )
			steptime = 0;

		if( delta > 0.0f )
		{
			// stepping up
			oldz += steptime * 150.0f * iUpsideDown;
			if( (oldz - pparams->simorg[2]) * iUpsideDown > 0.0f )
				oldz = pparams->simorg[2];
			if( (pparams->simorg[2] - oldz) * iUpsideDown > pparams->movevars->stepsize )
				oldz = pparams->simorg[2] - pparams->movevars->stepsize * iUpsideDown;

			pparams->vieworg[2] += oldz - pparams->simorg[2];
		}
		else if( delta < 0.0f && !bSkipDownwardSmooth )
		{
			// stepping down
			oldz -= steptime * 150.0f * iUpsideDown;
			if( (oldz - pparams->simorg[2]) * iUpsideDown < 0.0f )
				oldz = pparams->simorg[2];
			if( (oldz - pparams->simorg[2]) * iUpsideDown > pparams->movevars->stepsize )
				oldz = pparams->simorg[2] + pparams->movevars->stepsize * iUpsideDown;

			pparams->vieworg[2] += oldz - pparams->simorg[2];
		}
		else
		{
			oldz = pparams->simorg[2];
		}
	}
	else
	{
		oldz = pparams->simorg[2];
	}

	lasttime = pparams->time;

	// the ragdoll origin only moves at the server's ragdoll tick
	static Vector deathCamOrg;
	static float deathCamTime = 0.0f;

	if( pparams->health <= 0 && cl_deathcam_smooth->value > 0.0f )
	{
		float gap = pparams->time - deathCamTime;

		// just died, a stall or a teleport: start from the target
		if( deathCamTime == 0.0f || gap <= 0.0f || gap > 0.5f || ( pparams->vieworg - deathCamOrg ).Length() > 256.0f )
			deathCamOrg = pparams->vieworg;
		else
			deathCamOrg += ( pparams->vieworg - deathCamOrg ) * ( 1.0f - exp( -pparams->frametime * cl_deathcam_smooth->value ));

		deathCamOrg.z += 1.0f; // hack: sometimes origin can end up in the floor
		deathCamTime = pparams->time;
		pparams->vieworg = deathCamOrg;
	}
	else
	{
		deathCamTime = 0.0f;
	}

	V_GetChaseOrigin( pparams->viewangles, pparams->vieworg, cl_chasedist->value, pparams->vieworg );

	float pitch = pparams->viewangles[PITCH];

	// normalize angles
	if( pitch > 180.0f )
		pitch -= 360.0f;
	else if( pitch < -180.0f )
		pitch += 360.0f;

	// player pitch is inverted
	pitch /= -3.0;

	cl_entity_t *ent = GET_LOCAL_PLAYER();

	// slam local player's pitch value
	ent->angles[PITCH] = pitch;
	ent->curstate.angles[PITCH] = pitch;
	ent->prevstate.angles[PITCH] = pitch;
	ent->latched.prevangles[PITCH] = pitch;
}

//==========================
// V_CalcWaterLevel
//==========================
float V_CalcWaterLevel( struct ref_params_s *pparams )
{
	float waterOffset = 0.0f;

	if( pparams->waterlevel >= 2 )
	{
		int waterEntity = WATER_ENTITY( pparams->simorg );
		float waterDist = cl_waterdist->value;

		if( waterEntity >= 0 && waterEntity < pparams->max_entities )
		{
			cl_entity_t *pwater = GET_ENTITY( waterEntity );
			if( pwater && (pwater->model != NULL) )
				waterDist += (pwater->curstate.scale * 16.0f);
		}

		Vector point = pparams->vieworg;

		// eyes are above water, make sure we're above the waves
		if( pparams->waterlevel == 2 )
		{
			point.z -= waterDist;

			for( int i = 0; i < waterDist; i++ )
			{
				int contents = POINT_CONTENTS( point );
				if( contents > CONTENTS_WATER )
					break;
				point.z += 1;
			}
			waterOffset = (point.z + waterDist) - pparams->vieworg[2];
		}
		else
		{
			// eyes are under water. Make sure we're far enough under
			point[2] += waterDist;

			for( int i = 0; i < waterDist; i++ )
			{
				int contents = POINT_CONTENTS( point );
				if( contents <= CONTENTS_WATER )
					break;

				point.z -= 1;
			}
			waterOffset = (point.z - waterDist) - pparams->vieworg[2];
		}
	}

	return waterOffset;
}

#define ORIGIN_BACKUP	64
#define ORIGIN_MASK		( ORIGIN_BACKUP - 1 )

typedef struct
{
	Vector	Origins[ORIGIN_BACKUP];
	float	OriginTime[ORIGIN_BACKUP];

	Vector	Angles[ORIGIN_BACKUP];
	float	AngleTime[ORIGIN_BACKUP];

	int	CurrentOrigin;
	int	CurrentAngle;
} viewinterp_t;

// diffusion - I tried to get this to work for the whole month (still learning)
// - thanks to g-cont for a bit of help
// - main function is from Quake 3
//=====================================================================
// V_LandDip: move the player's view down and up after landing.
//=====================================================================
static void V_LandDip( struct ref_params_s *pparams )
{
#define LAND_DEFLECT_TIME 0.15
#define LAND_RETURN_TIME 0.3
	float delta;
	static float landtime;
	static float f;
	float landChange;

	if( !pparams->onground && pparams->health > 0 )
	{
		if( gEngfuncs.GetLocalPlayer()->curstate.effects & EF_UPSIDEDOWN )
		{
			if( pparams->simvel[2] > 200 )
				landtime = pparams->time;
		}
		else
		{
			if( pparams->simvel[2] < -200 )
				landtime = pparams->time;
		}
	}

	if( pparams->onground )
	{
		if( landtime > pparams->time )
		{
			landtime = 0;
			return;
		}

		if( gEngfuncs.GetLocalPlayer()->curstate.effects & EF_UPSIDEDOWN )
			landChange = 4;
		else
			landChange = -4;

		delta = pparams->time - landtime;

		if( delta > (LAND_DEFLECT_TIME + LAND_RETURN_TIME) )
		{
			landtime = 0;
			delta = 0;
			return;
		}

		if( delta < LAND_DEFLECT_TIME )
		{
			f = delta / LAND_DEFLECT_TIME;
			pparams->simorg[2] += landChange * f;
		}
		else if( delta < LAND_DEFLECT_TIME + LAND_RETURN_TIME )
		{
			delta -= LAND_DEFLECT_TIME;
			f = 1.0 - (delta / LAND_RETURN_TIME);
			pparams->simorg[2] += landChange * f;
		}
	}
}


// diffusion - land dip from CS:GO
/*
void V_LandDip( struct ref_params_s *pparams)
{
	static float landtime;

	if( !pparams->onground )
	{
		landtime = pparams->time;
	}
	else
	{
		float landseconds = Q_max(pparams->time - landtime, 0.0f);
		float landFraction = SimpleSpline( landseconds / 0.25f );
		clamp( landFraction, 0.0f, 1.0f );
		float flDipAmount = (1 / 300) * 0.1f;  //200 = flOldFallVel
		int dipHighOffset = 64;
		int dipLowOffset = dipHighOffset - 4;
		Vector temp = pparams->simorg;
		temp.z = ( ( dipLowOffset - flDipAmount ) * landFraction ) +
				( dipHighOffset * ( 1 - landFraction ) );

			if ( temp.z > dipHighOffset )
			{
				temp.z = dipHighOffset;
			}
			pparams->simorg[2] -= ( dipHighOffset - temp.z );
	}
}
*/

// diffusion - that's super lame, sure there's an easier way for that
// it's also using different landchange value, otherwise it's the same
//=====================================================================
// V_LandDipWeapon: move the player's weapon when he lands.
//=====================================================================
static void V_LandDipWeapon( struct ref_params_s *pparams )
{
#define WEP_DEFLECT_TIME 0.1
#define WEP_RETURN_TIME 0.25
	float delta;
	static float weptime;
	float f;
	float wepChange;

	if( !pparams->onground &&
		(
			(!(gEngfuncs.GetLocalPlayer()->curstate.effects & EF_UPSIDEDOWN) && (pparams->simvel[2] < -200)) ||
			((gEngfuncs.GetLocalPlayer()->curstate.effects & EF_UPSIDEDOWN) && (pparams->simvel[2] > 200))
			)
		)
		weptime = pparams->time;
	else
	{
		if( gEngfuncs.GetLocalPlayer()->curstate.effects & EF_UPSIDEDOWN )
			wepChange = -0.4;
		else
			wepChange = 0.4;

		delta = pparams->time - weptime;

		if( delta < 0 )
			return;

		if( delta > ( WEP_DEFLECT_TIME + WEP_RETURN_TIME ) )
		{
			weptime = 0;
			delta = 0;
			return;
		}

		if( delta < WEP_DEFLECT_TIME )
		{
			f = delta / WEP_DEFLECT_TIME;
			pparams->simorg[2] += wepChange * f;
		}
		else if( delta < WEP_DEFLECT_TIME + WEP_RETURN_TIME )
		{
			delta -= WEP_DEFLECT_TIME;
			f = 1.0 - (delta / WEP_RETURN_TIME);
			pparams->simorg[2] += wepChange * f;
		}
	}

}

//==========================
// V_InterpolatePos
//==========================
void V_InterpolatePos( struct ref_params_s *pparams )
{
	static Vector lastorg;
	static viewinterp_t	ViewInterp;

	// view is the weapon model (only visible from inside body )
	cl_entity_t *view = GET_VIEWMODEL();

	Vector delta = pparams->simorg - lastorg;

	if( delta.Length() != 0.0f )
	{
		ViewInterp.Origins[ViewInterp.CurrentOrigin & ORIGIN_MASK] = pparams->simorg;
		ViewInterp.OriginTime[ViewInterp.CurrentOrigin & ORIGIN_MASK] = pparams->time;
		ViewInterp.CurrentOrigin++;

		lastorg = pparams->simorg;
	}

	if( cl_vsmoothing->value && pparams->smoothing && (pparams->maxclients > 1) )
	{
		int i, foundidx;
		float t;

		if( cl_vsmoothing->value < 0.0f )
			CVAR_SET_FLOAT( "cl_vsmoothing", 0.0 );

		t = pparams->time - cl_vsmoothing->value;

		for( i = 1; i < ORIGIN_MASK; i++ )
		{
			foundidx = ViewInterp.CurrentOrigin - 1 - i;

			if( ViewInterp.OriginTime[foundidx & ORIGIN_MASK] <= t )
				break;
		}

		if( i < ORIGIN_MASK && ViewInterp.OriginTime[foundidx & ORIGIN_MASK] != 0.0f )
		{
			// Interpolate
			Vector neworg;
			double dt, frac;

			dt = ViewInterp.OriginTime[(foundidx + 1) & ORIGIN_MASK] - ViewInterp.OriginTime[foundidx & ORIGIN_MASK];
			if( dt > 0.0f )
			{
				frac = (t - ViewInterp.OriginTime[foundidx & ORIGIN_MASK]) / dt;
				delta = ViewInterp.Origins[(foundidx + 1) & ORIGIN_MASK] - ViewInterp.Origins[foundidx & ORIGIN_MASK];
				frac = Q_min( 1.0, frac );

				neworg = ViewInterp.Origins[foundidx & ORIGIN_MASK] + delta * frac;

				// dont interpolate large changes (less than 64 units)
				if( delta.Length() < 64 )
				{
					delta = neworg - pparams->simorg;
					pparams->simorg += delta;
					pparams->vieworg += delta;
					view->origin += delta;
				}
			}
		}
	}
}

//==========================
// V_CalcFirstPersonRefdef
//==========================
void V_CalcFirstPersonRefdef( struct ref_params_s *pparams )
{
	cl_entity_t *view;
	cl_entity_t *plr;
	Vector	angles;
	static float lasttime = 0;
	static bool IsUpsideDown = false;

	V_DriftPitch( pparams );

	if( gEngfuncs.IsSpectateOnly() )
		plr = gEngfuncs.GetEntityByIndex( g_iUser2 );
	else
		plr = gEngfuncs.GetLocalPlayer(); // ent is the player model ( visible when out of body )

	if( plr->curstate.effects & EF_UPSIDEDOWN )
	{
		if( !IsUpsideDown )
		{
			pparams->cl_viewangles[PITCH] = -180;
			pparams->cl_viewangles[YAW] += 180;
			IsUpsideDown = true;
		}
	}
	else
	{
		if( IsUpsideDown )
		{
			pparams->cl_viewangles[PITCH] = 0;
			pparams->cl_viewangles[YAW] += 180;
			IsUpsideDown = false;
		}
	}

	view = GET_VIEWMODEL();

	V_LocalWeaponAnimations( pparams );

	//==========================================

	float bob = V_CalcBob( pparams );
	pparams->simorg.z += bob;

	V_LandDip( pparams );

	pparams->vieworg = pparams->simorg;
	pparams->vieworg += pparams->viewheight;
	//	pparams->vieworg.z += bob;

	pparams->viewangles = pparams->cl_viewangles;

	CalcShake();
	ApplyShake( pparams->vieworg, pparams->viewangles, 1.0f );

	//================================================
	// I'm drunk
	//================================================
	float oldidlescale = v_idlescale;
	if( gHUD.DrunkLevel > 0 )
	{
		v_idlescale = gHUD.DrunkLevel;
		V_AddIdle( pparams );
	}
	v_idlescale = oldidlescale;

	//================================================
	// screen wiggling - standing on a windy cliff :)
	//================================================
	static float wiggling_mult = 0;

	if( gHUD.WigglingEffect )
	{
		if( wiggling_mult < 1 )
			wiggling_mult += 0.35 * g_fFrametime;
	}
	else
	{
		if( wiggling_mult > 0 )
			wiggling_mult -= 0.5 * g_fFrametime;
	}

	wiggling_mult = bound( 0, wiggling_mult, 1 );

	if( wiggling_mult > 0 )
	{
		static float angle = 0;
		static float tmtm = 0;
		if( tmtm > tr.time + 1 )
			tmtm = tr.time;
		static float Roll = 0;
		if( tr.time > tmtm )
		{
			angle = RANDOM_FLOAT( -5, 5 ); // amplitude
			tmtm = tr.time + 0.75;
		}

		if( tr.time != tr.oldtime )
			Roll = CL_UTIL_Approach( angle, Roll, g_fFrametime );
		pparams->viewangles[ROLL] = Roll * wiggling_mult;
	}
	else
	{
#if 0
		// turning roll like in first Mirror's Edge
		float AddRoll = bound( -5.0f, gHUD.MxMy.x, 5.0f );
		if( !CVAR_TO_BOOL( ui_is_active ) && (tr.time != tr.oldtime) )
			pparams->viewangles[ROLL] -= AddRoll;
#endif
	}
	//=================================================

	// view angles swaying using viewmodel attachment
	if( cl_viewmodel_extras->value > 0.0f )
	{
		Vector weapon_attachment_angles = R_StudioAttachmentAngles( view, 0, AF_LOCAL_SPACE );
		float wpn_mult = 0.1f * cl_viewmodel_extras->value;
		weapon_move_angles.x = lerp( weapon_move_angles.x, weapon_attachment_angles.x * wpn_mult, 5 * g_fFrametime );
		weapon_move_angles.y = lerp( weapon_move_angles.y, weapon_attachment_angles.y * wpn_mult, 5 * g_fFrametime );
		weapon_move_angles.z = lerp( weapon_move_angles.z, weapon_attachment_angles.z * wpn_mult, 5 * g_fFrametime );
		pparams->viewangles += weapon_move_angles;
	//	gEngfuncs.Con_NPrintf( 1, "%.2f %.2f %.2f\n", weapon_attachment_angles.x, weapon_attachment_angles.y, weapon_attachment_angles.z );
	}

	V_CalcSendOrigin( pparams );

	float waterOffset = V_CalcWaterLevel( pparams );
	pparams->vieworg[2] += waterOffset;

	V_CalcViewRoll( pparams );
	v_idlescale = 0;
	V_AddIdle( pparams );

	float WaterEffect = gEngfuncs.GetLocalPlayer()->curstate.vuser1.x;
	if( WaterEffect > 0 )
	{
		pparams->viewangles[ROLL] += sin( pparams->time * 0.5 ) * 0.05 * WaterEffect * 0.5;
		pparams->viewangles[PITCH] += sin( pparams->time ) * 0.15 * WaterEffect * 0.5;
		pparams->viewangles[YAW] += sin( pparams->time * 2 ) * 0.15 * WaterEffect * 0.5;
	}

	V_LandDipWeapon( pparams );

	// offsets
	AngleVectors( pparams->cl_viewangles, pparams->forward, pparams->right, pparams->up );

	Vector lastAngles = view->angles = pparams->cl_viewangles;

	V_CalcGunAngle( pparams );

	// use predicted origin as view origin.
	view->origin = pparams->simorg;
	view->origin += pparams->viewheight;
	view->origin.z += waterOffset;

	// Let the viewmodel shake at about 10% of the amplitude
	ApplyShake( view->origin, view->angles, 0.9f );

	//---------diffusion hl2 bob start
	Vector forward, right;

	AngleVectors( view->angles, forward, right, NULL );

	V_CalcNewBob( pparams );

	// Apply bob, but scaled down to 40%
	if( gEngfuncs.GetLocalPlayer()->curstate.effects & EF_UPSIDEDOWN )
	{
		view->origin -= g_verticalBob * 0.1f * forward;
		// Z bob a bit more
		view->origin[2] -= g_verticalBob * 0.1f;
		// bob the angles
		angles[ROLL] -= g_verticalBob * 0.3f;
		angles[PITCH] += g_verticalBob * 0.8f;
		angles[YAW] += g_lateralBob * 0.5f;
		view->origin -= g_lateralBob * 0.8f * right;
		view->origin.z += 1.0f;  // weapon height lower a bit
	}
	else
	{
		view->origin += g_verticalBob * 0.1f * forward;
		// Z bob a bit more
		view->origin.z += g_verticalBob * 0.1f;
		// bob the angles
		angles[ROLL] += g_verticalBob * 0.3f;
		angles[PITCH] -= g_verticalBob * 0.8f;
		angles[YAW] -= g_lateralBob * 0.5f;
		view->origin += g_lateralBob * 0.8f * right;
		view->origin.z -= 1.0f;  // weapon height lower a bit
	}

	//----------hl2 bob end

		// diffusion - lower the gun when walking, just like CS:GO :)
	//	float LowerGunAmount = pparams->simvel.Length2D() * 0.003;
	//	LowerGunAmount = bound(0, LowerGunAmount, 1);
	//	view->origin[2] -= LowerGunAmount;
		// another solution:
	if( tr.time != tr.oldtime )
	{
		if( CL_IsCrouching() )
		{
			GunPosZCurrent = lerp( GunPosZCurrent, 0, 2.0f * g_fFrametime );
			GunPosXYCurrent = lerp( GunPosXYCurrent, 1, 1.5f * g_fFrametime );
		}
		else if( gHUD.m_iKeyBits & (IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT) )
		{
			if( pparams->simvel.Length2D() > 0 && (GunPosZCurrent < 1) )
				GunPosZCurrent += pparams->simvel.Length2D() * 0.02f * g_fFrametime;
			GunPosXYCurrent = lerp( GunPosXYCurrent, 0, 1.5f * g_fFrametime );
		}
		else
		{
			GunPosZCurrent = lerp( GunPosZCurrent, 0, 2.0f * g_fFrametime );
			GunPosXYCurrent = lerp( GunPosXYCurrent, 0, 1.5f * g_fFrametime );
		}
	}

	if( gEngfuncs.GetLocalPlayer()->curstate.effects & EF_UPSIDEDOWN )
		view->origin.z += GunPosZCurrent;
	else
		view->origin.z -= GunPosZCurrent;

	view->origin -= forward * GunPosXYCurrent + right * GunPosXYCurrent * 1.25f;

	// and move the gun in the direction opposite to movement
	float VelX = -pparams->simvel.x * 0.004f;
	VelX = bound( -1, VelX, 1 );
	view->origin.x += VelX;
	float VelY = -pparams->simvel.y * 0.004f;
	VelY = bound( -1, VelY, 1 );
	view->origin.y += VelY;

	// move weapon back if there's an obstacle
	if( !RP_OUTSIDE( RI->viewleaf ) )
	{
		pmtrace_t ptr;
		Vector VecEnd;
		VecEnd = view->origin + forward * 32;
		gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
		gEngfuncs.pEventAPI->EV_PlayerTrace( view->origin, VecEnd, PM_NORMAL, -1, &ptr );
		static float move_back_dist = 0.0f;
		float move_back_speed = (ptr.fraction < 1.0f) ? 35 : 15;
		move_back_dist = CL_UTIL_Approach( ((1 / (1 + ptr.fraction) - 0.5f)) * 25, move_back_dist, gHUD.m_flTimeDelta * move_back_speed );
		view->origin -= forward * move_back_dist;
	}

	V_CalcViewModelLag( pparams, view->origin, view->angles, lastAngles );

	pparams->viewangles += pparams->punchangle;

	static float oldz = 0;
	static int lastHull = -1;

	// fuck this shit mang.
	// don't use downward smoothing when player is crouching, this produces a hitch in MP
	// (by ALL means, if button is pressed or we use crouch hull)
	// P.S. the reason this started to happen was adding PM_StayOnGround, but it is needed.
	const int currentHull = gEngfuncs.GetLocalPlayer()->curstate.usehull;
	if( currentHull == 1 && lastHull != 1 )
	{
		oldz = pparams->simorg[2];
	}
	lastHull = currentHull;

	const bool bSkipDownwardSmooth = (gHUD.m_iKeyBits & IN_DUCK) || CL_IsCrouching();
	const int iUpsideDown = (gEngfuncs.GetLocalPlayer()->curstate.effects & EF_UPSIDEDOWN) ? -1 : 1;

	if( !pparams->smoothing && pparams->onground )
	{
		const float delta = (pparams->simorg[2] - oldz) * iUpsideDown;
		float steptime = pparams->time - lasttime;
		if( steptime < 0 )
			steptime = 0;

		if( delta > 0.0f )
		{
			// stepping up
			oldz += steptime * 150.0f * iUpsideDown;
			if( (oldz - pparams->simorg[2]) * iUpsideDown > 0.0f )
				oldz = pparams->simorg[2];
			if( (pparams->simorg[2] - oldz) * iUpsideDown > pparams->movevars->stepsize )
				oldz = pparams->simorg[2] - pparams->movevars->stepsize * iUpsideDown;

			pparams->vieworg[2] += oldz - pparams->simorg[2];
			view->origin.z += oldz - pparams->simorg[2];
		}
		else if( delta < 0.0f && !bSkipDownwardSmooth )
		{
			// stepping down
			oldz -= steptime * 150.0f * iUpsideDown;
			if( (oldz - pparams->simorg[2]) * iUpsideDown < 0.0f )
				oldz = pparams->simorg[2];
			if( (oldz - pparams->simorg[2]) * iUpsideDown > pparams->movevars->stepsize )
				oldz = pparams->simorg[2] + pparams->movevars->stepsize * iUpsideDown;

			pparams->vieworg[2] += oldz - pparams->simorg[2];
			view->origin.z += oldz - pparams->simorg[2];
		}
		else
		{
			oldz = pparams->simorg[2];
		}
	}
	else
	{
		oldz = pparams->simorg[2];
	}

	lasttime = pparams->time;

	// smooth player view in multiplayer
	V_InterpolatePos( pparams );

	if( pparams->viewentity > pparams->maxclients )
	{
		cl_entity_t *viewentity;
		viewentity = gEngfuncs.GetEntityByIndex( pparams->viewentity );

		if( viewentity )
		{
			pparams->vieworg = viewentity->origin;
			pparams->viewangles = viewentity->angles;

			// Store off overridden viewangles
			v_angles = pparams->viewangles;
		}
	}
}

//==========================
// V_CalcRefdef
//==========================
void V_CalcRefdef( struct ref_params_s *pparams )
{
	if( pparams->vieworg == g_vecZero )
		pparams->vieworg = PrevViewOrg;

	// store a local copy in case we need to calc firstperson later
	tr.viewparams = *pparams;
	g_fFrametime = pparams->frametime;
	pause = pparams->paused;
	if( pause ) return;

	// dead. switch to thirdperson, only in multiplayer
	if( !CVAR_TO_BOOL( thirdperson ) && (pparams->maxclients > 1) )
	{
		if( pparams->health <= 0 )
			gHUD.m_iCameraMode = 1;
		else
			gHUD.m_iCameraMode = 0;
	}

	if( pparams->health > 0 )
	{
		gHUD.iKillerIndex = 0;
		gHUD.fLerpToKiller = 0.0f;
	}

	// switch to 1st-person in spectator mode (camera issues)
	if( g_iUser1 && (gHUD.m_iCameraMode == 1) )
		gHUD.m_iCameraMode = 0;

	if( pparams->intermission )
		V_CalcIntermissionRefdef( pparams );
	else if( pparams->viewentity > pparams->maxclients )
		V_CalcCameraRefdef( pparams );
	else if( gHUD.m_iCameraMode )
		V_CalcThirdPersonRefdef( pparams );
	else if( pparams->spectator || g_iUser1 )	// g_iUser true if in spectator mode
		V_CalcSpectatorRefdef( pparams );
	else
		V_CalcFirstPersonRefdef( pparams );

	PlayWallSlideSound( pparams );
	PlayFlingWhooshSound( pparams );
	DSP_Automatic();

	// roll camera when in car
	static float car_roll_ang = 0.0f;
	if( gHUD.InCar )
	{
		int roll_dir = (gHUD.m_iKeyBits & IN_MOVELEFT) ? -1 : 1;
		if( !(gHUD.m_iKeyBits & IN_MOVELEFT) && !(gHUD.m_iKeyBits & IN_MOVERIGHT) )
			roll_dir = 0;
		car_roll_ang = CL_UTIL_Approach( gHUD.CarSpeed * 0.05 * roll_dir, car_roll_ang, 3 * g_fFrametime );
		pparams->viewangles[ROLL] += car_roll_ang * 0.75f;
	}
	else
		car_roll_ang = 0.0f;

	// diffusion - play this sound when underwater
	if( pparams->waterlevel == 3 )
	{
		UnderwaterSoundPlaying = true;
		gEngfuncs.pEventAPI->EV_PlaySound( gEngfuncs.GetLocalPlayer()->index, NULL, CHAN_STATIC, "player/underwater.wav", 0.3, 2.0, SND_CHANGE_VOL | SND_CHANGE_PITCH, 100 );
	}
	else
	{
		if( UnderwaterSoundPlaying )
		{
			gEngfuncs.pEventAPI->EV_StopSound( gEngfuncs.GetLocalPlayer()->index, CHAN_STATIC, "player/underwater.wav" );
			UnderwaterSoundPlaying = false;
		}
	}

	// diffusion - cache viewangles and origin if they have changed
	if( PrevViewAngles != pparams->viewangles )
		PrevViewAngles = pparams->viewangles;

	if( PrevViewOrg != pparams->vieworg )
		PrevViewOrg = pparams->vieworg;

	// diffusion - cool thingy ^^ camera moves slightly with cursor
	if( CVAR_TO_BOOL( ui_is_active ) )
	{
		int posx = 0;
		int posy = 0;
		gEngfuncs.GetMousePosition( &posx, &posy );
		if( !IS_NAN( posx ) && !IS_NAN( posy ) )
		{
			float cposx = RemapVal( posx, 0, ScreenWidth, -1.0f, 1.0f );
			float cposy = RemapVal( posy, 0, ScreenHeight, -1.0f, 1.0f );
			pparams->viewangles.y -= cposx;
			pparams->viewangles.x += cposy;
		}
	}
}
