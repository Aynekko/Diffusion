/*
r_main.cpp - renderer main loop
Copyright (C) 2011 Uncle Mike

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "hud.h"
#include "utils.h"
#include "r_local.h"
#include <stringlib.h>
#include "pm_movevars.h"
#include "mathlib.h"
#include "r_studio.h"
#include "r_sprite.h"
#include "entity_types.h"
#include "event_api.h"
#include "r_shader.h"
#include "r_world.h"
#include "pm_defs.h"
#include "cdll_int.h"
#include "buildtime.h"
#include <algorithm>

#define IsLiquidContents( cnt )	( cnt == CONTENTS_WATER || cnt == CONTENTS_SLIME || cnt == CONTENTS_LAVA )

ref_globals_t	tr;
ref_stats_t	r_stats;
char r_speeds_msg[2048];
char r_depth_msg[2048];
ref_instance_t	*RI = &glState.stack[0];
float gldepthmin, gldepthmax;
model_t *worldmodel = NULL;	// must be set at begin each frame
bool g_fRenderInitialized = false;
int r_currentMessageNum = 0;
Vector PrevViewAngles = g_vecZero;
Vector PrevViewOrg = g_vecZero;

// some simple helpers to draw a cube in the special way the ambient visualization wants
static float* CubeSide(const Vector pos, float size, int vert)
{
	static Vector side;

	side = pos;
	side[0] += (vert & 1) ? -size : size;
	side[1] += (vert & 2) ? -size : size;
	side[2] += (vert & 4) ? -size : size;

	return side;
}

static void CubeFace(const vec3_t org, int v0, int v1, int v2, int v3, float size, const byte* color)
{
	uint scale = tr.lightstyles[0];
	uint unclamped[3];
	int col[3];

	unclamped[0] = TEXTURE_TO_TEXGAMMA(color[0]) * scale;
	unclamped[1] = TEXTURE_TO_TEXGAMMA(color[1]) * scale;
	unclamped[2] = TEXTURE_TO_TEXGAMMA(color[2]) * scale;

	col[0] = Q_min((unclamped[0] >> 7), 255);
	col[1] = Q_min((unclamped[1] >> 7), 255);
	col[2] = Q_min((unclamped[2] >> 7), 255);

	//	pglColor3ub( col[0], col[1], col[2] );
	pglColor3ub(color[0], color[1], color[2]);
	pglVertex3fv(CubeSide(org, size, v0));
	pglVertex3fv(CubeSide(org, size, v1));
	pglVertex3fv(CubeSide(org, size, v2));
	pglVertex3fv(CubeSide(org, size, v3));
}

void R_RenderCubemap(mcubemap_t* cube)
{
	float rad = (float)cube->size * 0.1f;
	byte color[3] = { 127, 127, 127 };

	pglBegin(GL_QUADS);

	CubeFace(cube->origin, 4, 6, 2, 0, rad, color);
	CubeFace(cube->origin, 7, 5, 1, 3, rad, color);
	CubeFace(cube->origin, 0, 1, 5, 4, rad, color);
	CubeFace(cube->origin, 3, 2, 6, 7, rad, color);
	CubeFace(cube->origin, 2, 3, 1, 0, rad, color);
	CubeFace(cube->origin, 4, 5, 7, 6, rad, color);

	pglEnd();

	DBG_DrawBBox( cube->mins, cube->maxs, Vector( 40, 40, 240 ) );
}

/*
=============
DrawCubeMaps
=============
*/
void R_DrawCubeMaps(void)
{
	mcubemap_t* cm;

	if( !CVAR_TO_BOOL(r_show_cubemaps) || IsBuildingCubemaps() )
		return;

	GL_Blend( GL_FALSE );
	GL_Bind(GL_TEXTURE0, tr.whiteTexture);
	pglTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

	// draw the all cubemaps
	for (int i = 0; i < world->num_cubemaps; i++)
	{
		cm = &world->cubemaps[i];
		R_RenderCubemap(cm);
	}

	pglColor3f(1.0f, 1.0f, 1.0f);
}

const char *R_GetNameForView( void )
{
	static char	passName[256];

	passName[0] = '\0';

	if( FBitSet( RI->params, RP_MIRRORVIEW ))
		Q_strncat( passName, "mirror ", sizeof( passName ));
	if( FBitSet( RI->params, RP_ENVVIEW ))
		Q_strncat( passName, "cubemap ", sizeof( passName ));	
	if( FBitSet( RI->params, RP_SKYPORTALVIEW ))
		Q_strncat( passName, "3dsky ", sizeof( passName ));	
	if( FBitSet( RI->params, RP_PORTALVIEW ))
		Q_strncat( passName, "portal ", sizeof( passName ));	
	if( FBitSet( RI->params, RP_SCREENVIEW ))
		Q_strncat( passName, "screen ", sizeof( passName ));	
	if( FBitSet( RI->params, RP_SHADOWPASS ))
		Q_strncat( passName, "shadow ", sizeof( passName ));
	if( RP_NORMALPASS( ))
		Q_strncat( passName, "general ", sizeof( passName ));

	return passName;	
}

void R_InitRefState( void )
{
	memset( glState.stack, 0, sizeof( glState.stack ));
	glState.stack_position = 0;

	RI = &glState.stack[glState.stack_position];
}

void R_ResetRefState( void )
{
	ref_instance_t	*prevRI;

	ASSERT( glState.stack_position > 0 );

	prevRI = &glState.stack[glState.stack_position - 1];
	RI = &glState.stack[glState.stack_position];

	// copy params from old refresh
	RI->params = prevRI->params;
	RI->viewentity = prevRI->viewentity;
	RI->fov_x = prevRI->fov_x;
	RI->fov_y = prevRI->fov_y;
	memcpy( RI->viewport, prevRI->viewport, sizeof( int[4] ));
	RI->frustum = prevRI->frustum;
	RI->pvsorigin = prevRI->pvsorigin;
	RI->viewangles = prevRI->viewangles;
	RI->vieworg = prevRI->vieworg;
	RI->vforward = prevRI->vforward;
	RI->vright = prevRI->vright;
	RI->vup = prevRI->vup;

	// store PVS data
	RI->viewleaf = prevRI->viewleaf;
	RI->oldviewleaf = prevRI->oldviewleaf;
	memcpy( RI->visbytes, prevRI->visbytes, MAX_MAP_LEAFS / 8 );

	// reset some global pointers
	RI->num_subview_faces = 0;
	RI->currententity = NULL;
	RI->currentmodel = NULL;
	RI->currentlight = NULL;
	RI->reject_face = NULL;
	GL_BindShader( NULL );
}

void R_PushRefState( void )
{
	if( ++glState.stack_position >= MAX_REF_STACK )
		HOST_ERROR( "Refresh stack overflow\n" );

	RI = &glState.stack[glState.stack_position];
	R_ResetRefState();
}

void R_PopRefState( void )
{
	if( --glState.stack_position < 0 )
		HOST_ERROR( "Refresh stack underflow\n" );
	RI = &glState.stack[glState.stack_position];
}

ref_instance_t *R_GetPrevInstance( void )
{
	ASSERT( glState.stack_position > 0 );

	return &glState.stack[glState.stack_position - 1];
}

static int R_RankForRenderMode( int rendermode )
{
	switch( rendermode )
	{
	case kRenderTransTexture:
	case kRenderFade:
		return 1;	// draw second
	case kRenderTransAdd:
		return 2;	// draw third
	case kRenderGlow:
	case kRenderConstantGlow:
		return 3;	// must be last!
	}
	return 0;
}

/*
===============
R_OpaqueEntity

Opaque entity can be brush or studio model but sprite
===============
*/
static qboolean R_OpaqueEntity( cl_entity_t *ent )
{
	int rendermode = R_GetEntityRenderMode( ent );

	if( R_ModelOpaque( rendermode, ent->curstate.renderamt ))
		return true;
	return false;
}

/*
===============
R_TransEntityCompare

Sorting translucent entities by rendermode then by distance
===============
*/
static int R_TransEntityCompare( const cl_entity_t **a, const cl_entity_t **b )
{
	cl_entity_t *ent1 = (cl_entity_t *)*a;
	cl_entity_t *ent2 = (cl_entity_t *)*b;
	int rendermode1 = R_GetEntityRenderMode( ent1 );
	int rendermode2 = R_GetEntityRenderMode( ent2 );
	float dist1, dist2;

	// sort by distance
	if( ent1->model->type != mod_brush || rendermode1 != kRenderTransAlpha )
	{
		Vector org = ent1->origin + ((ent1->model->mins + ent1->model->maxs) * 0.5f);
		Vector vecLen = RI->vieworg - org;
		dist1 = DotProduct( vecLen, vecLen );
	}
	else dist1 = 1000000000;

	if( ent2->model->type != mod_brush || rendermode2 != kRenderTransAlpha )
	{
		Vector org = ent2->origin + ((ent2->model->mins + ent2->model->maxs) * 0.5f);
		Vector vecLen = RI->vieworg - org;
		dist2 = DotProduct( vecLen, vecLen );
	}
	else dist2 = 1000000000;

	if( dist1 > dist2 )
		return -1;
	if( dist1 < dist2 )
		return 1;

	// then sort by rendermode
	if( R_RankForRenderMode( rendermode1 ) > R_RankForRenderMode( rendermode2 ))
		return 1;
	if( R_RankForRenderMode( rendermode1 ) < R_RankForRenderMode( rendermode2 ))
		return -1;

	return 0;
}

static int SortModels( cl_entity_t *a, cl_entity_t *b )
{
	if( a->curstate.modelindex != b->curstate.modelindex )
		return a->curstate.modelindex > b->curstate.modelindex;

	return 0;
}

static int SortModelsDistance( cl_entity_t *a, cl_entity_t *b )
{
	Vector center_a = (a->curstate.mins + a->curstate.maxs) * 0.5f + a->curstate.origin;
	Vector center_b = (b->curstate.mins + b->curstate.maxs) * 0.5f + b->curstate.origin;
	float dist_to_a = (RI->vieworg - center_a).Length();
	float dist_to_b = (RI->vieworg - center_b).Length();
	if( dist_to_a != dist_to_b )
		return dist_to_a > dist_to_b;

	return 0;
}

qboolean R_WorldToScreen( const Vector &point, Vector &screen )
{
	matrix4x4	worldToScreen;
	qboolean	behind;
	float	w;

	worldToScreen = RI->worldviewProjectionMatrix;

	screen[0] = worldToScreen[0][0] * point[0] + worldToScreen[1][0] * point[1] + worldToScreen[2][0] * point[2] + worldToScreen[3][0];
	screen[1] = worldToScreen[0][1] * point[0] + worldToScreen[1][1] * point[1] + worldToScreen[2][1] * point[2] + worldToScreen[3][1];
	w = worldToScreen[0][3] * point[0] + worldToScreen[1][3] * point[1] + worldToScreen[2][3] * point[2] + worldToScreen[3][3];
	screen[2] = 0.0f; // just so we have something valid here

	if( w < 0.001f )
	{
		screen[0] *= 100000;
		screen[1] *= 100000;
		behind = true;
	}
	else
	{
		float invw = 1.0f / w;
		screen[0] *= invw;
		screen[1] *= invw;
		behind = false;
	}

	return behind;
}

void R_ScreenToWorld( const Vector &screen, Vector &point )
{
	matrix4x4	screenToWorld;
	Vector	temp;
	float	w;

	screenToWorld = RI->worldviewProjectionMatrix.InvertFull();

	temp[0] = 2.0f * (screen[0] - RI->viewport[0]) / RI->viewport[2] - 1;
	temp[1] = -2.0f * (screen[1] - RI->viewport[1]) / RI->viewport[3] + 1;
	temp[2] = 0.0f; // just so we have something valid here

	point[0] = temp[0] * screenToWorld[0][0] + temp[1] * screenToWorld[0][1] + temp[2] * screenToWorld[0][2] + screenToWorld[0][3];
	point[1] = temp[0] * screenToWorld[1][0] + temp[1] * screenToWorld[1][1] + temp[2] * screenToWorld[1][2] + screenToWorld[1][3];
	point[2] = temp[0] * screenToWorld[2][0] + temp[1] * screenToWorld[2][1] + temp[2] * screenToWorld[2][2] + screenToWorld[2][3];
	w = temp[0] * screenToWorld[3][0] + temp[1] * screenToWorld[3][1] + temp[2] * screenToWorld[3][2] + screenToWorld[3][3];
	if( w ) point *= ( 1.0f / w );
}

float ScaleFOVByWidthRatio( float fovDegrees, float ratio )
{
	float halfAngleRadians = fovDegrees * (0.5f * M_PI / 180.0f);
	float t = tan( halfAngleRadians );
	t *= ratio;
	float retDegrees = (180.0f / M_PI) * atan( t );
	return retDegrees * 2.0f;
}

void ScreenToWorld( int mousex, int mousey, float fov, const Vector &vecRenderOrigin, const Vector &vecRenderAngles, Vector &vecPickingRay )
{
	float dx, dy;
	float c_x, c_y;
	float dist;
	Vector vforward, vup, vright;

	float scaled_fov = ScaleFOVByWidthRatio( fov, (glState.width / glState.height) * 0.75f );

	c_x = glState.width / 2;
	c_y = glState.height / 2;

	dx = (float)mousex - c_x;
	// Invert Y
	dy = c_y - (float)mousey;

	// Convert view plane distance
	dist = c_x / tan( M_PI * scaled_fov / 360.0 );

	// Decompose view angles
	AngleVectors( vecRenderAngles, vforward, vright, vup );

	// Offset forward by view plane distance, and then by pixel offsets
//	vecPickingRay = vforward * dist + vright * (dx) + vup * (dy) + vecRenderOrigin;
	vecPickingRay = vforward * dist + vright * (dx) + vup * (dy);

	// Convert to unit vector
	VectorNormalize( vecPickingRay );
}

/*
===============
R_CheckChanges
===============
*/
void R_CheckChanges( void )
{
	static bool fog_enabled_old;
	static float waveheight_old;
	bool settings_changed = false;

	if( FBitSet( r_recursion_depth->flags, FCVAR_CHANGED ))
	{
		float depth = bound( 0.0f, r_recursion_depth->value, MAX_REF_STACK - 2 );
		CVAR_SET_FLOAT( "gl_recursion_depth", depth );
		ClearBits( r_recursion_depth->flags, FCVAR_CHANGED );
	}

	if( FBitSet( r_drawentities->flags, FCVAR_CHANGED ))
	{
		ClearBits( r_drawentities->flags, FCVAR_CHANGED );
		tr.params_changed = true;
	}

	// diffusioncubemaps
	if( FBitSet( gl_cubemaps->flags, FCVAR_CHANGED ) )
	{
		ClearBits( gl_cubemaps->flags, FCVAR_CHANGED );
		settings_changed = true;
	}

	if( FBitSet( gl_anisotropy->flags, FCVAR_CHANGED ) )
	{
		// diffusion - need to reset bloom fbo after changing anisotropy
		if( tr.screen_fbo_texture_color )
		{
			FREE_TEXTURE( tr.screen_fbo_texture_color );
			tr.screen_fbo_texture_color = 0;
		}
		// don't clear the flag - engine does this for this cvar
	}

	if( FBitSet( r_lightmap->flags, FCVAR_CHANGED ))
	{
		ClearBits( r_lightmap->flags, FCVAR_CHANGED );
		settings_changed = true;
	}

	if( FBitSet( r_mirrorquality->flags, FCVAR_CHANGED ))
	{
		ClearBits( r_mirrorquality->flags, FCVAR_CHANGED );
		settings_changed = true;
	}

	if( FBitSet( gl_allow_portals->flags, FCVAR_CHANGED ))
	{
		ClearBits( gl_allow_portals->flags, FCVAR_CHANGED );
		settings_changed = true;
	}

	if( FBitSet( gl_allow_screens->flags, FCVAR_CHANGED ))
	{
		ClearBits( gl_allow_screens->flags, FCVAR_CHANGED );
		settings_changed = true;
	}

	if( FBitSet( r_fullbright->flags, FCVAR_CHANGED ))
	{
		ClearBits( r_fullbright->flags, FCVAR_CHANGED );
		R_StudioClearLightCache();
		settings_changed = true;
	}

	if( FBitSet( r_lighting_modulate->flags, FCVAR_CHANGED ))
	{
		ClearBits( r_lighting_modulate->flags, FCVAR_CHANGED );
		R_StudioClearLightCache();
		settings_changed = true;
	}

	if( FBitSet( gl_test->flags, FCVAR_CHANGED ))
	{
		ClearBits( gl_test->flags, FCVAR_CHANGED );
		settings_changed = true;
	}

	if( FBitSet( gl_emboss->flags, FCVAR_CHANGED ) )
	{
		ClearBits( gl_emboss->flags, FCVAR_CHANGED );
		settings_changed = true;
	}

	if( FBitSet( gl_specular->flags, FCVAR_CHANGED ) )
	{
		ClearBits( gl_specular->flags, FCVAR_CHANGED );
		settings_changed = true;
	}

	if( FBitSet( gl_bump->flags, FCVAR_CHANGED ) )
	{
		ClearBits( gl_bump->flags, FCVAR_CHANGED );
		settings_changed = true;
	}

	if (FBitSet(thirdperson->flags, FCVAR_CHANGED))
	{
		ClearBits(thirdperson->flags, FCVAR_CHANGED);
		V_ChangeView();
	}

	if( FBitSet( r_grass->flags, FCVAR_CHANGED ))
	{
		ClearBits( r_grass->flags, FCVAR_CHANGED );
		settings_changed = true;
	}

	if( FBitSet( gl_shadows->flags, FCVAR_CHANGED ))
	{
		ClearBits( gl_shadows->flags, FCVAR_CHANGED );
		settings_changed = true;
	}

	// this picks shader directives, so the ubershaders have to be rebuilt for a change to show without reloading the map
	if( FBitSet( r_sun_shadow->flags, FCVAR_CHANGED ))
	{
		ClearBits( r_sun_shadow->flags, FCVAR_CHANGED );
		settings_changed = true;
	}

	if( FBitSet( gl_water_refraction->flags, FCVAR_CHANGED ) )
	{
		ClearBits( gl_water_refraction->flags, FCVAR_CHANGED );
		settings_changed = true;
	}

	if( FBitSet( gl_water_planar->flags, FCVAR_CHANGED ) )
	{
		ClearBits( gl_water_planar->flags, FCVAR_CHANGED );
		settings_changed = true;
	}

	if( FBitSet( cl_largehud->flags, FCVAR_CHANGED ) )
	{
		gHUD.VidInit();
		ClearBits( cl_largehud->flags, FCVAR_CHANGED );
	}

	if( FBitSet( cl_centerhud->flags, FCVAR_CHANGED ) )
	{
		gHUD.VidInit();
		ClearBits( cl_centerhud->flags, FCVAR_CHANGED );
	}

	if( FBitSet( vid_gamma->flags, FCVAR_CHANGED ) || FBitSet( vid_brightness->flags, FCVAR_CHANGED ) )
	{
		#ifdef _OPENMP
		#pragma omp parallel for
		#endif
		for( int i = 0; i < worldmodel->numsurfaces; i++ )
			SetBits( worldmodel->surfaces[i].flags, SURF_LM_UPDATE );
		R_StudioClearLightCache();
		tr.bGammaTableUpdate = true;
		settings_changed = true;
	}

	if( FBitSet( gl_renderscale->flags, FCVAR_CHANGED ) )
	{
		R_VidInit();
		ClearBits( gl_renderscale->flags, FCVAR_CHANGED );
	}
	// the window can move to a display with another resolution, e.g. a Mac going from the built-in Retina to an external one
	else if( glState.width != (int)( RENDER_GET_PARM( PARM_SCREEN_WIDTH, 0 ) * tr.renderscale ) || glState.height != (int)( RENDER_GET_PARM( PARM_SCREEN_HEIGHT, 0 ) * tr.renderscale ))
	{
		R_VidInit();
	}

	if( FBitSet( gl_texture_nearest->flags, FCVAR_CHANGED ) )
	{
		tr.bDoInitBloom = true;
		// don't clear the flag - engine does this for this cvar
	}

	if( FBitSet( cl_crosshair_scale->flags, FCVAR_CHANGED ) )
	{
		gHUD.m_CrosshairStatic.VidInitCrosshairs();
		ClearBits( cl_crosshair_scale->flags, FCVAR_CHANGED );
	}

	if( tr.fogEnabled != fog_enabled_old )
	{
		fog_enabled_old = tr.fogEnabled;
		settings_changed = true;
	}

	if( tr.movevars->waveHeight != waveheight_old )
	{
		waveheight_old = tr.movevars->waveHeight;
		settings_changed = true;
	}

	if( settings_changed )
	{
		tr.glsl_valid_sequence++; // now all uber-shaders are invalidate and possible need for recompile
		tr.params_changed = true;
	}
}

/*
===============
CL_FxBlend
===============
*/
int CL_FxBlend( cl_entity_t *e )
{
	if( RENDER_GET_PARM( PARAM_GAMEPAUSED, 0 ) || e->curstate.renderfx <= 0 )
		return e->curstate.renderamt;

	int	blend = 0;
	float dist;
	Vector tmp;

	float offset = ((int)e->index ) * 363.0f; // Use ent index to de-sync these fx

	switch( e->curstate.renderfx ) 
	{
	case kRenderFxPulseSlowWide:
		blend = e->curstate.renderamt + 0x80 * sin( tr.time * 2 + offset );	
		break;
	case kRenderFxPulseFastWide:
		blend = e->curstate.renderamt + 0x80 * sin( tr.time * 8 + offset );
		break;
	case kRenderFxPulseSlow:
		blend = e->curstate.renderamt + 0x40 * sin( tr.time * 2 + offset );
		break;
	case kRenderFxPulseFast:
		blend = e->curstate.renderamt + 0x40 * sin( tr.time * 8 + offset );
		break;
	case kRenderFxFadeSlow:			
		if( RP_NORMALPASS( ))
		{
			if( e->curstate.renderamt > 0 ) 
				e->curstate.renderamt -= 1;
			else e->curstate.renderamt = 0;
		}
		blend = e->curstate.renderamt;
		break;
	case kRenderFxFadeFast:
		if( RP_NORMALPASS( ))
		{
			if( e->curstate.renderamt > 3 ) 
				e->curstate.renderamt -= 4;
			else e->curstate.renderamt = 0;
		}
		blend = e->curstate.renderamt;
		break;
	case kRenderFxSolidSlow:
		if( RP_NORMALPASS( ))
		{
			if( e->curstate.renderamt < 255 ) 
				e->curstate.renderamt += 1;
			else e->curstate.renderamt = 255;
		}
		blend = e->curstate.renderamt;
		break;
	case kRenderFxSolidFast:
		if( RP_NORMALPASS( ))
		{
			if( e->curstate.renderamt < 252 ) 
				e->curstate.renderamt += 4;
			else e->curstate.renderamt = 255;
		}
		blend = e->curstate.renderamt;
		break;
	case kRenderFxStrobeSlow:
		blend = 20 * sin( tr.time * 4 + offset );
		if( blend < 0 ) blend = 0;
		else blend = e->curstate.renderamt;
		break;
	case kRenderFxStrobeFast:
		blend = 20 * sin( tr.time * 16 + offset );
		if( blend < 0 ) blend = 0;
		else blend = e->curstate.renderamt;
		break;
	case kRenderFxStrobeFaster:
		blend = 20 * sin( tr.time * 36 + offset );
		if( blend < 0 ) blend = 0;
		else blend = e->curstate.renderamt;
		break;
	case kRenderFxFlickerSlow:
		blend = 20 * (sin( tr.time * 2 ) + sin( tr.time * 17 + offset ));
		if( blend < 0 ) blend = 0;
		else blend = e->curstate.renderamt;
		break;
	case kRenderFxFlickerFast:
		blend = 20 * (sin( tr.time * 16 ) + sin( tr.time * 23 + offset ));
		if( blend < 0 ) blend = 0;
		else blend = e->curstate.renderamt;
		break;
	case kRenderFxHologram:
	case kRenderFxDistort:
		tmp = e->origin - RI->vieworg;
		dist = DotProduct( tmp, RI->vforward );
			
		// Turn off distance fade
		if( e->curstate.renderfx == kRenderFxDistort )
			dist = 1;

		if( dist <= 0 )
			blend = 0;
		else 
		{
			e->curstate.renderamt = 180;
			if( dist <= 100 ) blend = e->curstate.renderamt;
			else blend = (int) ((1.0f - ( dist - 100 ) * ( 1.0f / 400.0f )) * e->curstate.renderamt );
			blend += RANDOM_LONG( -32, 31 );
		}
		break;
	default:
		blend = e->curstate.renderamt;
		break;	
	}

	blend = bound( 0, blend, 255 );
	return blend;
}

/*
===============
GL_CacheState

build matrix pack or find already existed
===============
*/
word GL_CacheState( const Vector &origin, const Vector &angles )
{
	matrix4x4	modelMatrix;
	GLfloat	findMatrix[16];
	int	i;

	modelMatrix = matrix4x4( origin, angles, 1.0f );
	modelMatrix.CopyToArray( findMatrix );

	for( i = 0; i < tr.num_cached_states; i++ )
	{
		if( !memcmp( tr.cached_state[i].modelMatrix, findMatrix, sizeof( findMatrix )))
			return i;	// already cached?
	}

	if( tr.num_cached_states >= MAX_CACHED_STATES )
	{
		ALERT( at_error, "too many brush entities in frame\n" );
		return WORLD_MATRIX;
	}

	// store results
	modelMatrix.CopyToArray( tr.cached_state[i].modelMatrix );
	tr.cached_state[i].transform = modelMatrix;

	return tr.num_cached_states++;
}

/*
===============
R_ClearScene
===============
*/
void R_ClearScene( void )
{
	tr.time = GET_CLIENT_TIME();
	tr.oldtime = GET_CLIENT_OLDTIME();

	memset( &r_stats, 0, sizeof( r_stats ));
	tr.num_cached_states = 0;

	R_CheckChanges();

	CL_DecayLights();

	R_AnimateLight();

	// world matrix is bound to 0
	GET_ENTITY( 0 )->hCachedMatrix = GL_CacheState( g_vecZero, g_vecZero );
	GET_ENTITY( 0 )->curstate.messagenum = r_currentMessageNum;

	tr.num_solid_entities = tr.num_trans_entities = tr.num_subview_entities = 0;
	tr.local_client_added = false;
	tr.num_shadows_used = tr.num_CM_shadows_used = 0;
	tr.sky_camera = NULL;
	tr.shader_modifier = NULL;
}

/*
=============
R_Clear
=============
*/
static void R_Clear( int bitMask )
{
	int	bits = GL_DEPTH_BUFFER_BIT;
	// NOTE: mask should be enabled to properly clear buffer
	GL_DepthMask( GL_TRUE );

	if( FBitSet( RI->params, RP_OVERVIEW ))
		pglClearColor( 0.0f, 1.0f, 0.0f, 1.0f ); // green background (Valve rules)
	else
	{
		if( r_clear->value == 2 )
			pglClearColor( 1, 1, 1, 1.0f );
		else if( r_clear->value == 3 ) // Clear the back buffer to random colors every frame. Helps spot open seams in geometry.
			pglClearColor( RANDOM_FLOAT( 0.0f, 1.0f ), RANDOM_FLOAT( 0.0f, 1.0f ), RANDOM_FLOAT( 0.0f, 1.0f ), 1.0f );
		else
			pglClearColor( 0, 0, 0, 1.0f );
	}

	// force to clear screen to avoid ugly blur
	if( tr.fClearScreen && (r_clear->value == 0) )
		bits |= GL_COLOR_BUFFER_BIT;
#if 0
	if( glState.stencilEnabled )
		bits |= GL_STENCIL_BUFFER_BIT;
#endif
	bits &= bitMask;

	pglClear( bits );
	pglDepthFunc( GL_LEQUAL );
	GL_Cull( GL_FRONT );

	// change ordering for overview
	if( FBitSet( RI->params, RP_OVERVIEW ))
	{
		gldepthmin = 1.0f;
		gldepthmax = 0.0f;
	}
	else
	{
		gldepthmin = 0.0f;
		gldepthmax = 1.0f;
	}

	GL_DepthRange( gldepthmin, gldepthmax );
}


void R_RestoreGLState( void )
{
	pglViewport( RI->viewport[0], RI->viewport[1], RI->viewport[2], RI->viewport[3] );

	pglMatrixMode( GL_PROJECTION );
	GL_LoadMatrix( RI->projectionMatrix );

	pglMatrixMode( GL_MODELVIEW );
	GL_LoadMatrix( RI->worldviewMatrix );

	GL_DepthTest( GL_TRUE );
	GL_DepthMask( GL_TRUE );
	GL_Blend( GL_FALSE );
	GL_Cull( GL_FRONT );
}

//=============================================================================
/*
===============
R_GetFarClip
===============
*/
static float R_GetFarClip( void )
{
	return tr.movevars->zmax * 1.73f;
}

/*
===============
R_SetupFrustum
===============
*/
void R_SetupFrustum( void )
{
	const ref_overview_t *ov = GET_OVERVIEW_PARMS();
	matrix4x4 cullMatrix;

	if( RP_NORMALPASS() && ( tr.viewparams.waterlevel >= 3 ))
	{
		// diffusion - disable screen jerking underwater
	//	RI->fov_x = atan( tan( DEG2RAD( RI->fov_x ) / 2 ) * ( 0.97 + sin( tr.time * 1.5 ) * 0.03 )) * 2 / (M_PI / 180.0);
	//	RI->fov_y = atan( tan( DEG2RAD( RI->fov_y ) / 2 ) * ( 1.03 - sin( tr.time * 1.5 ) * 0.03 )) * 2 / (M_PI / 180.0);
	}

	// build the transformation matrix for the given view angles
	AngleVectors( RI->viewangles, RI->vforward, RI->vright, RI->vup );
	RI->farClip = Q_max( 256.0f, R_GetFarClip());
	cullMatrix.SetForward( RI->vforward );
	cullMatrix.SetRight( RI->vright );
	cullMatrix.SetUp( RI->vup );
	cullMatrix.SetOrigin( RI->vieworg );

	if( FBitSet( RI->params, RP_OVERVIEW ))
		RI->frustum.InitOrthogonal( cullMatrix, ov->xLeft, ov->xRight, ov->yTop, ov->yBottom, ov->zNear, ov->zFar );
	else RI->frustum.InitProjection( cullMatrix, 0.01f, RI->farClip, RI->fov_x, RI->fov_y ); // NOTE: we ignore nearplane here (mirrors only)
																							 // diffusion - UPD: we must have znear as non-zero, otherwise frustum-to-frustum intersection test fails

	tr.lodScale = tan( DEG2RAD( RI->fov_x ) * 0.5f );
}

/*
=============
R_SetupProjectionMatrix
=============
*/
void R_SetupProjectionMatrix( float fov_x, float fov_y, matrix4x4 &m )
{
	float z_near = Z_NEAR;
	
	if( FBitSet( RI->params, RP_OVERVIEW ))
	{
		const ref_overview_t *ov = GET_OVERVIEW_PARMS();

		m.CreateOrtho( ov->xLeft, ov->xRight, ov->yTop, ov->yBottom, ov->zNear, ov->zFar );
	}
	else
	{
		if( RI->currententity && RI->currententity == GET_VIEWMODEL() )
			z_near = 2.0f;
		m.CreateProjection( fov_x, fov_y, z_near, RI->farClip );
	}
}

/*
=============
R_SetupModelviewMatrix
=============
*/
void R_SetupModelviewMatrix( matrix4x4 &m )
{
	m.CreateModelview(); // init quake world orientation
	m.ConcatRotate( -RI->viewangles[2], 1, 0, 0 );
	m.ConcatRotate( -RI->viewangles[0], 0, 1, 0 );
	m.ConcatRotate( -RI->viewangles[1], 0, 0, 1 );
	m.ConcatTranslate( -RI->vieworg[0], -RI->vieworg[1], -RI->vieworg[2] );
}

/*
=============
R_LoadIdentity
=============
*/
void R_LoadIdentity( void )
{
	if( tr.modelviewIdentity ) return;

	RI->objectMatrix.Identity();
	RI->modelviewMatrix = RI->worldviewMatrix;

	pglMatrixMode( GL_MODELVIEW );
	GL_LoadMatrix( RI->modelviewMatrix );
	tr.modelviewIdentity = true;
}

/*
=============
R_RotateForEntity
=============
*/
void R_RotateForEntity( cl_entity_t *e )
{
	float	scale = 1.0f;

	if( e == GET_ENTITY( 0 ))
	{
		R_LoadIdentity();
		return;
	}

	if( e->model->type != mod_brush && e->curstate.scale > 0.0f )
		scale = e->curstate.scale;

	if( e->model->type == mod_brush )
	{
		
		gl_state_t *glm = &tr.cached_state[e->hCachedMatrix];
		RI->objectMatrix = glm->transform;
	}
	else
	{
		RI->objectMatrix = matrix4x4( e->origin, e->angles, scale );
	}
	RI->modelviewMatrix = RI->worldviewMatrix.ConcatTransforms( RI->objectMatrix );

	pglMatrixMode( GL_MODELVIEW );
	GL_LoadMatrix( RI->modelviewMatrix );
	tr.modelviewIdentity = false;
}

/*
=============
R_TranslateForEntity
=============
*/
void R_TranslateForEntity( cl_entity_t *e )
{
	float	scale = 1.0f;

	if( e == GET_ENTITY( 0 ))
	{
		R_LoadIdentity();
		return;
	}

	if( e->model->type != mod_brush && e->curstate.scale > 0.0f )
		scale = e->curstate.scale;

	if( e->model->type == mod_brush )
	{
		gl_state_t *glm = &tr.cached_state[e->hCachedMatrix];
		RI->objectMatrix = glm->transform;
	}
	else
	{
		RI->objectMatrix = matrix4x4( e->origin, g_vecZero, scale );
	}
	RI->modelviewMatrix = RI->worldviewMatrix.ConcatTransforms( RI->objectMatrix );

	pglMatrixMode( GL_MODELVIEW );
	GL_LoadMatrix( RI->modelviewMatrix );
	tr.modelviewIdentity = false;
}

/*
=============
R_TransformForEntity
=============
*/
void R_TransformForEntity( const matrix4x4 &transform )
{
	RI->objectMatrix = transform;
	RI->modelviewMatrix = RI->worldviewMatrix.ConcatTransforms( RI->objectMatrix );

	pglMatrixMode( GL_MODELVIEW );
	GL_LoadMatrix( RI->modelviewMatrix );
	tr.modelviewIdentity = false;
}

/*
===============
R_FindViewLeaf
===============
*/
void R_FindViewLeaf( void )
{
	RI->oldviewleaf = RI->viewleaf;
	RI->viewleaf = Mod_PointInLeaf( RI->pvsorigin, worldmodel->nodes );

	if( RP_NORMALPASS() ) // yes, normalpass only. just in case - don't mess with other passes...
	{
		if( RI->viewleaf != RI->oldviewleaf )
		{
			memset( RI->bBoxVisible, -1, sizeof( RI->bBoxVisible ) ); // reset entity cached cull state
			//	Msg( "cull cache reset!\n" );
		}
	}

	const bool bSkyboxView = (RI->params & RP_SKYPORTALVIEW) && !(RI->params & RP_SCREENVIEW) && !(RI->params & RP_PORTALVIEW) && !(RI->params & RP_MIRRORVIEW);
	if( bSkyboxView )
	{
		// in case the camera entity or position has changed, reset everything
		if( tr.sky_camera_origin != tr.sky_camera->curstate.origin )
		{
			tr.sky_camera_origin = tr.sky_camera->curstate.origin;
			tr.sky_camera_leaf = NULL;
		}
		if( tr.sky_camera_leaf != RI->viewleaf )
		{
			// Msg( "sky cull cache reset!\n" );
			memset( RI->bBoxVisibleSkybox, -1, sizeof( RI->bBoxVisibleSkybox ) ); // reset entity cached cull state
			tr.sky_camera_leaf = RI->viewleaf;
		}
	}
}

/*
===============
R_SetupFrame
===============
*/
static void R_SetupFrame( void )
{
	// setup viewplane dist
	RI->viewplanedist = DotProduct( RI->vieworg, RI->vforward );

	// current viewleaf
	R_FindViewLeaf();
}

/*
=============
R_SetupGL
=============
*/
static void R_SetupGL( void )
{
	R_SetupModelviewMatrix( RI->worldviewMatrix );
	R_SetupProjectionMatrix( RI->fov_x, RI->fov_y, RI->projectionMatrix );

	RI->worldviewProjectionMatrix = RI->projectionMatrix.Concat( RI->worldviewMatrix );

	if( RP_NORMALPASS( ))
	{
		// setup main viewport
		// diffusion - this was probably for viewsize?
	//	int x = floor( RI->viewport[0] * glState.width / glState.width );
	//	int x2 = ceil(( RI->viewport[0] + RI->viewport[2] ) * glState.width / glState.width );
	//	int y = floor( glState.height - RI->viewport[1] * glState.height / glState.height );
	//	int y2 = ceil( glState.height - ( RI->viewport[1] + RI->viewport[3] ) * glState.height / glState.height );
	//	pglViewport( x, y2, x2 - x, y - y2 );
	//	pglViewport( 0, 0, glState.width, glState.height );
		pglViewport( 0, 0, glState.width, glState.height );
	}
	else
	{
		// setup sub viewport
		pglViewport( RI->viewport[0], RI->viewport[1], RI->viewport[2], RI->viewport[3] );
	}

	pglMatrixMode( GL_PROJECTION );
	GL_LoadMatrix( RI->projectionMatrix );

	pglMatrixMode( GL_MODELVIEW );
	GL_LoadMatrix( RI->worldviewMatrix );

	if( FBitSet( RI->params, RP_CLIPPLANE ))
	{
		GLdouble	clip[4];
		mplane_t	*p = &RI->clipPlane;

		clip[0] = p->normal[0];
		clip[1] = p->normal[1];
		clip[2] = p->normal[2];
		clip[3] = -p->dist;

		pglClipPlane( GL_CLIP_PLANE0, clip );
		pglEnable( GL_CLIP_PLANE0 );
	}

	GL_Cull( GL_FRONT );

	GL_Blend( GL_FALSE );
	GL_AlphaTest( GL_FALSE );
	GL_Color4f( 1.0f, 1.0f, 1.0f, 1.0f );
}

/*
=============
R_EndGL
=============
*/
static void R_EndGL( void )
{
	if( FBitSet( RI->params, RP_CLIPPLANE ))
		pglDisable( GL_CLIP_PLANE0 );
}

/*
=============
R_RecursiveFindWaterTexture

using to find source waterleaf with
watertexture to grab fog values from it
=============
*/
static int R_RecursiveFindWaterTexture( const mnode_t *node, const mnode_t *ignore, qboolean down )
{
	int tex = -1;

	// assure the initial node is not null
	// we could check it here, but we would rather check it 
	// outside the call to get rid of one additional recursion level
	assert( node != NULL );

	// ignore solid nodes
	if( node->contents == CONTENTS_SOLID )
		return -1;

	if( node->contents < 0 )
	{
		mleaf_t		*pleaf;
		msurface_t	**mark;
		int		i, c;

		// ignore non-liquid leaves
		if( !IsLiquidContents( node->contents ))
			 return -1;

		// find texture
		pleaf = (mleaf_t *)node;
		mark = pleaf->firstmarksurface;
		c = pleaf->nummarksurfaces;	

		for( i = 0; i < c; i++, mark++ )
		{
			if( (*mark)->flags & SURF_WATER && (*mark)->texinfo && (*mark)->texinfo->texture )
				return (*mark)->texinfo->texture->gl_texturenum;
		}

		// texture not found
		return -1;
	}

	// this is a regular node
	// traverse children
	if( node->children[0] && ( node->children[0] != ignore ))
	{
		tex = R_RecursiveFindWaterTexture( node->children[0], node, true );
		if( tex != -1 ) return tex;
	}

	if( node->children[1] && ( node->children[1] != ignore ))
	{
		tex = R_RecursiveFindWaterTexture( node->children[1], node, true );
		if( tex != -1 ) return tex;
	}

	// for down recursion, return immediately
	if( down ) return -1;

	// texture not found, step up if any
	if( node->parent )
		return R_RecursiveFindWaterTexture( node->parent, node, false );

	// top-level node, bail out
	return -1;
}

/*
=============
R_CheckFog

check for underwater fog
Using backward recursion to find waterline leaf
from underwater leaf (idea: XaeroX)
=============
*/
void R_CheckFog( void )
{
	cl_entity_t	*ent = NULL;
	int		texture = -1;
	int		waterEntity;
	color24		fogColor;
	byte		fogDensity;

	tr.fogEnabled = false;

	bool CustomFogFor3DSky = false;
	if( FBitSet( RI->params, RP_SKYPORTALVIEW ) && tr.sky_camera )
	{
		if( tr.sky_camera->curstate.controller[0] + tr.sky_camera->curstate.controller[1] + tr.sky_camera->curstate.controller[2] + tr.sky_camera->curstate.controller[3] > 0.1f )
			CustomFogFor3DSky = true;
	}

	// eyes above water
	if( tr.viewparams.waterlevel < 3 )
	{
		if( tr.movevars->fog_settings != 0x00000000 || CustomFogFor3DSky )
		{
			// enable global exponential color
			if( CustomFogFor3DSky )
			{
				tr.fogColor[0] = (float)tr.sky_camera->curstate.controller[0] / 255.0f;
				tr.fogColor[1] = (float)tr.sky_camera->curstate.controller[1] / 255.0f;
				tr.fogColor[2] = (float)tr.sky_camera->curstate.controller[2] / 255.0f;
				tr.fogDensity = (float)tr.sky_camera->curstate.controller[3] * 0.00005f;
			}
			else
			{
				tr.fogColor[0] = ((tr.movevars->fog_settings & 0xFF000000) >> 24) / 255.0f;
				tr.fogColor[1] = ((tr.movevars->fog_settings & 0xFF0000) >> 16) / 255.0f;
				tr.fogColor[2] = ((tr.movevars->fog_settings & 0xFF00) >> 8) / 255.0f;
				tr.fogDensity = (tr.movevars->fog_settings & 0xFF) * 0.000005f;
				if( FBitSet( RI->params, RP_SKYPORTALVIEW ) && tr.sky_camera )
					tr.fogDensity *= tr.sky_camera->curstate.scale;
			}
			tr.fogEnabled = true;
		}
		else
		{
			tr.fogColor = g_vecZero;
			tr.fogDensity = 0.0f;
		}
		return;
	}
	else // underwater
	{
		waterEntity = WATER_ENTITY( RI->vieworg );
		if( waterEntity >= 0 && waterEntity < tr.viewparams.max_entities )
			ent = GET_ENTITY( waterEntity );

		// check for water texture
		if( ent && ent->model && ent->model->type == mod_brush )
		{
			for( int i = 0; i < ent->model->nummodelsurfaces; i++ )
			{
				msurface_t *surf = &ent->model->surfaces[ent->model->firstmodelsurface + i];
				if( FBitSet( surf->flags, SURF_WATER ) )
				{
					texture = surf->texinfo->texture->gl_texturenum;
					break;
				}
			}
		}
		else if( RI->viewleaf )
		{
			texture = R_RecursiveFindWaterTexture( RI->viewleaf->parent, NULL, false );
		}
		if( texture == -1 ) return; // no valid fogs

		// extract fog settings from texture palette
		GET_EXTRA_PARAMS( texture, &fogColor.r, &fogColor.g, &fogColor.b, &fogDensity );

		// copy fog params
		tr.fogColor[0] = fogColor.r / 255.0f;
		tr.fogColor[1] = fogColor.g / 255.0f;
		tr.fogColor[2] = fogColor.b / 255.0f;
		tr.fogDensity = ent ? ((ent->curstate.renderamt) * 0.000025f) : (fogDensity * 0.000025f);
		if( tr.fogDensity > 0.0001f )
			tr.fogEnabled = true;
	}
}

/*
=============
R_DrawParticles

NOTE: particles are drawing with engine methods
=============
*/
void R_DrawParticles( qboolean trans )
{
	ref_viewpass_t	rvp;

	// BUGBUG: drawing particles through sky in too many cases
	// because particles doesn't have individual check for pvs
	if( FBitSet( RI->params, RP_SKYPORTALVIEW ))
		return;

	if( IsBuildingCubemaps() )
		return;

	rvp.viewport[0] = RI->viewport[0];
	rvp.viewport[1] = RI->viewport[1];
	rvp.viewport[2] = RI->viewport[2];
	rvp.viewport[3] = RI->viewport[3];

	rvp.viewangles = RI->viewangles;
	rvp.vieworigin = RI->vieworg;
	rvp.fov_x = RI->fov_x;
	rvp.fov_y = RI->fov_y;
	rvp.flags = 0;

	SetBits( rvp.flags, RF_DRAW_WORLD );

	if( FBitSet( RI->params, RP_ENVVIEW ) )
		SetBits( rvp.flags, RF_DRAW_CUBEMAP );
	if( FBitSet( RI->params, RP_OVERVIEW ))
		SetBits( rvp.flags, RF_DRAW_OVERVIEW );
	R_RestoreGLState();

	DRAW_PARTICLES( &rvp, trans, tr.frametime );
}

//===================================================================
// R_AddEntity: accept incoming entity, make lists of them to draw
//===================================================================
qboolean R_AddEntity( struct cl_entity_s *clent, int entityType )
{		
	if( RENDER_GET_PARM( PARAM_GAMEPAUSED, 0 ))
		return true;

	if( FBitSet( clent->curstate.effects, EF_PROJECTED_LIGHT|EF_DYNAMIC_LIGHT ))
		return true; // no reason to drawing this entity

	if( !CVAR_TO_BOOL( r_drawentities ))
		return false; // not allow to drawing

	if( !clent || !clent->model )
		return false; // if set to invisible, skip

	if( FBitSet( clent->curstate.effects, EF_NODRAW ))
		return false; // done

	if( !R_ModelOpaque( clent->curstate.rendermode, clent->curstate.renderamt ) && CL_FxBlend( clent ) <= 0 )
		return true; // invisible

	if( entityType == ET_PLAYER && RP_LOCALCLIENT( clent ))
	{
		if( tr.local_client_added )
			return false; // already present in list
		tr.local_client_added = true;
	}

	if( entityType == ET_FRAGMENTED )
	{
		// non-solid statics wants a new lighting too :-)
		SetBits( clent->curstate.iuser1, CF_STATIC_ENTITY );
		r_stats.c_client_ents++;
	}

	if( R_OpaqueEntity( clent ) )
	{
		// opaque
		if( tr.num_solid_entities >= MAX_VISIBLE_PACKET )
			return false;

		tr.solid_entities[tr.num_solid_entities] = clent;
		tr.num_solid_entities++;
	}
	else
	{
		// translucent
		if( tr.num_trans_entities >= MAX_VISIBLE_PACKET )
			return false;

		tr.trans_entities[tr.num_trans_entities] = clent;
		tr.num_trans_entities++;
	}

	if( clent->curstate.iuser3 == -662 ) // it's a drone
	{
		tr.subview_entities[tr.num_subview_entities] = clent;
		tr.num_subview_entities++;
	}

	if( (clent->curstate.effects & EF_SCREEN) || (clent->curstate.effects & EF_PORTAL) )
	{
		tr.subview_entities[tr.num_subview_entities] = clent;
		tr.num_subview_entities++;
	}

	if( clent->model->type == mod_brush )
	{
		if( clent->curstate.effects & EF_ROTATING )
		{
			FuncRotatingClient( clent );
			clent->angles += clent->curstate.angles;
		}

		clent->hCachedMatrix = GL_CacheState( clent->origin, clent->angles );

		// check for possible subview textures (mirror and water)
		bool add_subview_ent = false;
		msurface_t *psurf = &clent->model->surfaces[clent->model->firstmodelsurface];
		for( int i = 0; i < clent->model->nummodelsurfaces; i++, psurf++ )
		{
			if( FBitSet( psurf->flags, SURF_REFLECT ) || FBitSet( psurf->flags, SURF_WATER ) )
			{
				add_subview_ent = true;
				break;
			}
		}

		if( add_subview_ent )
		{
			tr.subview_entities[tr.num_subview_entities] = clent;
			tr.num_subview_entities++;
		}
	}

	if( entityType == ET_FRAGMENTED )
	{
		clent->curstate.messagenum = r_currentMessageNum;
		clent->visframe = tr.realframecount;
	}

	return true;
}

//==============================================================================
// R_ComputeFadingDistance: slowly make distant entities disappear to improve
// rendering performance. Note: this is also controlled on server side, look
// for sv_fade_props command.
//==============================================================================
float R_ComputeFadingDistance( cl_entity_t *e )
{
	// diffusion - fix mapper's/hammer's mistake...
	if( e->curstate.rendermode == kRenderNormal && e->curstate.renderamt <= 0 )
		e->curstate.renderamt = 255;
	
	if( e->index >= MAX_FADING_ENTS )
		return 1.0f;
	
	tr.fadeblend[e->index] = 1.0f;

	if( e->index == 0 ) // do not process tempentities or world
		return 1.0f;

	if( r_fade_props->value <= 0 )
		return tr.fadeblend[e->index];

	if( IsBuildingCubemaps() )
		return tr.fadeblend[e->index];

	const int EntFadingDistance = e->curstate.iuser4;

	// fade distance is not set in the entity
	if( EntFadingDistance <= 0 )
		return tr.fadeblend[e->index];

	// calculate correct origin (helps for brush ents)
	const Vector CenterOffset = (e->curstate.mins + e->curstate.maxs) / 2.f;
	const Vector EntOrigin = e->curstate.origin + CenterOffset;

	// calculate new, increased fade distance if we are zoomed
	// for FOV above 70 it is assumed that distance remains unchanged
	const float FOVfactor = bound( 30, RI->fov_x, 70 ) / 70;
	const int FadeDistance = EntFadingDistance / FOVfactor;

	// FIXME: entities in monitor/portal view are not counted
	// they could be culled serverside already, because I only count the distance from the player (host) and entity directly
	Vector ViewOrigin = tr.viewparams.vieworg;

	// if player has a drone active, we need to check this distance too - otherwise the entities won't be seen on the tablet screen
	// the tablet must be selected
	// if the drone is closer to our entity in question, we need to swap the origin
	// same thing is happenning on server side!
	if( tr.pDrone
		&& (gHUD.m_Ammo.WeaponID == WEAPON_DRONE)
		&& (tr.pDrone->curstate.origin - EntOrigin).Length() < (ViewOrigin - EntOrigin).Length()
		)
		{ ViewOrigin = tr.pDrone->curstate.origin; }

	const int iDist = (int)(ViewOrigin - EntOrigin).Length();

	// player within range, no need to fade
	if( iDist <= FadeDistance )
		return tr.fadeblend[e->index];
	else
	{
		// if the distance from model origin and the player exceeds desired fade distance, start fading
		float remapped = RemapVal( iDist, FadeDistance, FadeDistance + 255, 0.0f, 1.0f );
		tr.fadeblend[e->index] = 1.0f - remapped;
	}

	// keep the custom render mode intact, only switch to Fade if Normal or Solid (those can't fade)
	if( tr.fadeblend[e->index] < 1.0f )
	{
		if( R_ModelOpaque( e->curstate.rendermode, e->curstate.renderamt ) )
			e->curstate.rendermode = kRenderFade; // this is a 100% clone of Texture, the only difference is light brightness (Texture has much less - see BMODEL_KRENDERTRANSTEXTURE)
	}

	tr.fadeblend[e->index] = bound( 0.0f, tr.fadeblend[e->index], 1.0f );

	if( tr.fadeblend[e->index] == 0.0f )
		r_stats.num_faded_ents++; // to see this, sv_fade_props must be disabled
	else if( tr.fadeblend[e->index] > 0.0f && tr.fadeblend[e->index] < 1.0f )
		r_stats.num_fading_ents++;

	return tr.fadeblend[e->index];
}

//=============================================================================
// R_DrawEntitiesOnList: draw all entities which are listed for rendering
//=============================================================================
void R_DrawEntitiesOnList( void )
{	
	R_RunViewmodelEvents(); // diffusion - FIXED!!!

	HUD_DrawNormalTriangles();

	// solid ents first
	R_DrawSolidEntities();
	
	R_DrawParticles( false );

	GL_CheckForErrors();

	if( RP_NORMALPASS() )
	{
		GL_Setup2D();
		SSAO();
		GL_Setup3D();
	}

	// then translucent ents
	R_DrawTranslucentEntities();
	
	R_RestoreGLState();
	pglTexEnvi( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );
	HUD_DrawTransparentTriangles();

	GL_CheckForErrors();

	R_DrawParticles( true );
	
	GL_CheckForErrors();

	glState.drawTrans = false;
}


//=============================================================================
// R_DrawSolidEntities: draw solid entities - brushes, studio models,
// sprites (in that order)
//=============================================================================
void R_DrawSolidEntities(void)
{
	int	i;

	glState.drawTrans = false;
	GL_CheckForErrors();
	tr.blend = 1.0f;
	GL_AlphaTest( GL_FALSE ); // just in case

	// sort by modelindex
//	std::sort( tr.solid_entities, tr.solid_entities + tr.num_solid_entities, SortModels );
	std::sort( tr.solid_entities, tr.solid_entities + tr.num_solid_entities, SortModelsDistance );
	
	// 1: brush entities
	for( i = 0; i < tr.num_solid_entities; i++ )
	{
		if( tr.solid_entities[i]->model->type != mod_brush )
			continue;
		
		RI->currententity = tr.solid_entities[i];
		RI->currentmodel = RI->currententity->model;

		// tell engine about current entity
		SET_CURRENT_ENTITY( RI->currententity );

		R_DrawBrushModel( RI->currententity, false );
	}

	GL_CheckForErrors();

	// 2: studio models
	GL_BindShader( NULL );
	g_StudioRenderer.ResetRenderCache();
	for( i = 0; i < tr.num_solid_entities; i++ )
	{
		if( tr.solid_entities[i]->model->type != mod_studio )
			continue;
		
		RI->currententity = tr.solid_entities[i];
		RI->currentmodel = RI->currententity->model;

		SET_CURRENT_ENTITY( RI->currententity );

		R_DrawStudioModel( RI->currententity );
	}
	GL_BindShader( NULL );

	GL_CheckForErrors();

	// 3: sprites
	g_SpriteRenderer.ResetRenderCache();
	for( i = 0; i < tr.num_solid_entities; i++ )
	{
		if( tr.solid_entities[i]->model->type != mod_sprite )
			continue;
		
		RI->currententity = tr.solid_entities[i];
		RI->currentmodel = RI->currententity->model;

		if( RI->currententity->curstate.iuser3 == -669 )
			continue; // env_cable

		if( RI->currententity->curstate.iuser3 == -664 )
			continue; // env_volumetric_light

		SET_CURRENT_ENTITY( RI->currententity );

		R_DrawSpriteModel( RI->currententity );
	}

	GL_CheckForErrors();
}

//=============================================================================
// R_DrawTranslucentEntities: draw translucent entities - brushes, studio models,
// sprites (in that order)
//=============================================================================
void R_DrawTranslucentEntities(void)
{
	int i;
	
	glState.drawTrans = true;
	GL_AlphaTest( GL_FALSE ); // just in case

	// sort by modelindex
//	std::sort( tr.trans_entities, tr.trans_entities + tr.num_trans_entities, SortModels );
	// then sort by distance
	std::sort( tr.trans_entities, tr.trans_entities + tr.num_trans_entities, SortModelsDistance );

	// brushes:
	for( i = 0; i < tr.num_trans_entities; i++ )
	{
		if( tr.trans_entities[i]->model->type != mod_brush )
			continue;
		
		RI->currententity = tr.trans_entities[i];
		RI->currentmodel = RI->currententity->model;

		// tell engine about current entity
		SET_CURRENT_ENTITY( RI->currententity );

		tr.blend = CL_FxBlend( RI->currententity ) / 255.0f;

		if( RI->currententity->index < MAX_FADING_ENTS )
		{
			if( tr.fadeblend[RI->currententity->index] < 1.0f )
				tr.blend *= tr.fadeblend[RI->currententity->index];
		}

		if( tr.blend <= 0.0f ) continue;

		R_DrawBrushModel( RI->currententity, true );
	}

	GL_CheckForErrors();

	// models:
	GL_BindShader( NULL );
	g_StudioRenderer.ResetRenderCache();
	for( i = 0; i < tr.num_trans_entities; i++ )
	{
		if( tr.trans_entities[i]->model->type != mod_studio )
			continue;
		
		RI->currententity = tr.trans_entities[i];
		RI->currentmodel = RI->currententity->model;

		SET_CURRENT_ENTITY( RI->currententity );

		tr.blend = CL_FxBlend( RI->currententity ) / 255.0f;

		if( RI->currententity->index < MAX_FADING_ENTS )
		{
			if( tr.fadeblend[RI->currententity->index] < 1.0f )
				tr.blend *= tr.fadeblend[RI->currententity->index];
		}

		if( tr.blend <= 0.0f ) continue;

		R_DrawStudioModel( RI->currententity );
	}
	GL_BindShader( NULL );

	GL_CheckForErrors();

	// diffusion - do not bloom sprites.
	if( RP_NORMALPASS() && (r_bloom_sprites->value == 0) )
	{
		GL_Setup2D();
		Bloom();
		GL_Setup3D();
	}

	// sprites:
	g_SpriteRenderer.ResetRenderCache();
	for( i = 0; i < tr.num_trans_entities; i++ )
	{
		if( tr.trans_entities[i]->model->type != mod_sprite )
			continue;

		if( tr.trans_entities[i]->curstate.iuser3 == -669 )
			continue; // env_cable

		if( tr.trans_entities[i]->curstate.iuser3 == -664 )
			continue; // env_volumetric_light
		
		RI->currententity = tr.trans_entities[i];
		RI->currentmodel = RI->currententity->model;

		SET_CURRENT_ENTITY( RI->currententity );

		tr.blend = CL_FxBlend( RI->currententity ) / 255.0f;

		if( RI->currententity->index < MAX_FADING_ENTS )
		{
			if( tr.fadeblend[RI->currententity->index] < 1.0f )
				tr.blend *= tr.fadeblend[RI->currententity->index];
		}

		if( tr.blend <= 0.0f ) continue;

		R_DrawSpriteModel( RI->currententity );
	}
	g_SpriteRenderer.RenderSpritesBatch();

	GL_CheckForErrors();
}

/*
================
R_RenderScene

RI->refdef must be set before the first call
================
*/
void R_RenderScene( void )
{
	// set the worldmodel
	if( (worldmodel = GET_ENTITY( 0 )->model) == NULL )
		HOST_ERROR( "R_RenderScene: NULL worldmodel\n" );
	
	if( (int)r_speeds->value == 7 )
	{
		int	num_faces = 0;
		unsigned int i;
		char empty[MAX_REF_STACK];

		if( glState.stack_position > 0 )
			num_faces = R_GetPrevInstance()->num_subview_faces;
		for( i = 0; i < glState.stack_position; i++ )
			empty[i] = ' ';
		empty[i] = '\0';

		// build pass hierarchy
		const char *string = va( "%s->%d %s (%d subview)\n", empty, glState.stack_position, R_GetNameForView( ), num_faces );
		Q_strncat( r_depth_msg, string, sizeof( r_depth_msg ));
	}
	
	if( RP_NORMALPASS() ) // no shadowpass for 3D sky and subviews
	{
		R_RenderShadowmaps();

		static bool sunShadowWasActive = false;
		R_RenderSunShadow();

		// the ubershaders pick the sun shadow variant from sunShadowActive, which is off while paused (e.g. loading a save), so rebuild them whenever it flips
		if( tr.sunShadowActive != sunShadowWasActive )
		{
			sunShadowWasActive = tr.sunShadowActive;
			tr.glsl_valid_sequence++;
		}
	}

	// recursive draw mirrors, portals, etc
	R_RenderSubview(); // diffusion - I moved this here. position before shadowmaps cause the flashlight to flicker if there is a monitor or two in view (and no shadows).

	R_CheckSkyPortal( tr.sky_camera );

	// frametime is valid only for normal pass
	if( RP_NORMALPASS() )
		tr.frametime = tr.time - tr.oldtime;
	else
		tr.frametime = 0.0;

	r_stats.num_passes++;

	// begin a new frame
	R_SetupFrustum();
	R_SetupFrame();
	R_SetupGL();
	R_Clear( ~0 );

	R_PushDlights();

	R_CheckFog();

	R_MarkLeaves();

	R_DrawWorld();

	R_DrawEntitiesOnList();

	R_DrawCubeMaps(); // diffusioncubemaps

	// these must be before viewmodel
	if( RP_NORMALPASS() )
	{
		GL_Setup2D();
		HorizontalBlur();
		MotionBlur();
		GL_Setup3D();
		R_DrawViewModel();
	}

	R_EndGL();

	R_DrawPostEffects();
}

void R_DrawPostEffects(void)
{
	GL_Setup2D();

	if( RP_NORMALPASS() )
	{
		if( r_bloom_sprites->value > 0 )
			Bloom();
	}

	// diffusionFIXME - this looks bad and I have no idea why it works like this,
	// but it fixed almost all issues with sunshafts (except the bug below)
	if( tr.sky_camera == NULL ) // there's no 3D sky
	{
		if( RP_NORMALPASS() )
		{
			if( FBitSet( RI->params, RP_SKYBOXRENDERED ) )
				RenderSunShafts();
		}
	}
	else // there's a 3D sky on the map
	{
		// BUGBUG brushes and models in 3d skybox also generate sunshafts! (should they?)
		if( !FBitSet( RI->params, RP_MIRRORVIEW | RP_ENVVIEW | RP_SHADOWPASS | RP_SKYPORTALVIEW | RP_SKYBOXRENDERED ) )
			RenderSunShafts();
	}

	if( RP_NORMALPASS() )
	{
		HeatDistortionShader();
		ScreenWater();
		WaterDrops();
		Glitch();
		DroneScreenShader();
		LensFlare();
		Monochrome();
		Enhance();
		ToneMap();
	}

	GaussBlur();

	GL_Setup3D();
}

/*
==============
R_Speeds_Printf

helper to print into r_speeds message
==============
*/
void R_Speeds_Printf( const char *msg, ... )
{
	va_list	argptr;
	char	text[2048];

	va_start( argptr, msg );
	Q_vsprintf( text, msg, argptr );
	va_end( argptr );

	Q_strncat( r_speeds_msg, text, sizeof( r_speeds_msg ));
}

void HUD_PrintStats( void )
{
	if( !CVAR_TO_BOOL( r_speeds ) )
		return;

	msurface_t *surf = r_stats.debug_surface;
	mleaf_t *curleaf = RI->viewleaf;
	GLint cur_avail_mem_kb = 0;
	GLint total_mem_kb = 0;

	if( tr.lowmemory )
	{
		R_Speeds_Printf( "Renderer: ^2XashXT | Diffusion^7\n" );
		R_Speeds_Printf( "^3LOW MEMORY MODE^7\n\n" );
	}
	else
		R_Speeds_Printf( "Renderer: ^2XashXT | Diffusion^7\n\n" );

	R_Speeds_Printf( "DLL: ^5%s %s^7\n\n", BUILD_DATE, BUILD_TIME );

	switch( (int)r_speeds->value )
	{
	case 1:
		R_Speeds_Printf( "%3i wpoly %3i epoly\n", r_stats.c_world_polys, r_stats.c_studio_polys );
		R_Speeds_Printf( "%3i spoly %3i grass\n\n", r_stats.c_sprite_polys, r_stats.c_grass_polys );
		R_Speeds_Printf( "%3i mdl (%3i meshes) %3i spr (+ %i batches)\n", r_stats.c_studio_models_drawn, r_stats.c_studio_meshes_drawn, r_stats.c_sprite_models_drawn, r_stats.c_sprite_batches_drawn );
		R_Speeds_Printf( "%3i temp entities, %3i decals (%i batches)\n", r_stats.c_active_tents_count, r_stats.c_decals, r_stats.c_decals_batches );
		R_Speeds_Printf( "%3i particles (%i total)\n", r_stats.c_particles_total - r_stats.c_particles_culled, r_stats.c_particles_total );
		R_Speeds_Printf( "%3i cables\n\n", r_stats.c_cables );
		R_Speeds_Printf( "%3i mirrors\n", r_stats.c_mirror_passes );
		R_Speeds_Printf( "%3i portals\n", r_stats.c_portal_passes );
		R_Speeds_Printf( "%3i screens\n", r_stats.c_screen_passes );
		if( r_stats.c_sunshadow_passes > 0 )
			R_Speeds_Printf( "%3i shadows, %i sun shadows\n", r_stats.c_shadow_passes, r_stats.c_sunshadow_passes );
		else
			R_Speeds_Printf( "%3i shadows\n", r_stats.c_shadow_passes );
		R_Speeds_Printf( "%3i 3d sky\n", r_stats.c_sky_passes );
		R_Speeds_Printf( "%3i vis mergers\n", r_stats.c_vis_mergers );
		R_Speeds_Printf( "%3i total\n\n", r_stats.num_passes );
		R_Speeds_Printf( "Dynamic lights:\n" );
		R_Speeds_Printf( "%3i total (%3i mdl | %3i surf)\n\n", r_stats.c_plights, r_stats.c_plights_meshes, r_stats.num_light_surfaces );
		R_Speeds_Printf( "GLSL shaders: %3i\n\n", Q_max( num_glsl_programs - 1, 0 ) );
		R_Speeds_Printf( "TEX used mem. %s\n", Q_memprint( RENDER_GET_PARM( PARM_TEX_MEMORY, 0 ) ) );
		R_Speeds_Printf( "VBO used mem. %s\n", Q_memprint( tr.total_vbo_memory ) );
		break;		
	case 2:
		if( !curleaf ) curleaf = worldmodel->leafs;
		R_Speeds_Printf( "visible leafs:\n%3i leafs\ncurrent leaf %3i\n", r_stats.c_world_leafs, curleaf - worldmodel->leafs );
		R_Speeds_Printf( "RecursiveWorldNode: %3lf secs\nDrawTextureChains %lf\n", r_stats.t_world_node, r_stats.t_world_draw );
		R_Speeds_Printf( "PVS culling / render time ratio: %2.2lf\n", r_stats.t_world_node / r_stats.t_world_draw );
		break;
	case 3:
		// FIXME num_faded_ents is always 0 because the entites never come to the client, but can be seen with sv_fade_props disabled
		R_Speeds_Printf( "%3i static entities\n%3i normal entities\n%3i fading entities\n%3i faded entities\n", r_numStatics, r_numEntities - r_numStatics, r_stats.num_fading_ents, r_stats.num_faded_ents );
		break;
	case 4:
		R_Speeds_Printf( "DIP count %3i\nShader bind %3i\n", r_stats.dip_count, r_stats.num_shader_binds );
		R_Speeds_Printf( "Total GLSL shaders %3i\n", Q_max( num_glsl_programs - 1, 0 ));
		R_Speeds_Printf( "frame total tris %3i\n\n", r_stats.c_total_tris );
		if( glConfig.hardware_type == GLHW_NVIDIA )
		{
			pglGetIntegerv( GPU_MEMORY_INFO_TOTAL_AVAILABLE_MEMORY_NVX, &total_mem_kb );
			pglGetIntegerv( GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, &cur_avail_mem_kb );
			//	R_Speeds_Printf( "GPU used mem. %.2fMb, total: %iMb\n", (float)((total_mem_kb - cur_avail_mem_kb) / 1024.0f), (int)(total_mem_kb / 1024) );
			R_Speeds_Printf( "%s:\n%.2fMb / %iMb\n", glConfig.renderer_string, (float)((total_mem_kb - cur_avail_mem_kb) / 1024.0f), (int)(total_mem_kb / 1024) );
		}
		break;
	case 5:
		// draw hierarchy map of recursion calls
		Q_strncpy( r_speeds_msg, r_depth_msg, sizeof( r_speeds_msg ));
		break;
	case 6:
		if( surf && surf->texinfo && surf->texinfo->texture )
		{
			glsl_program_t *cur = &glsl_programs[surf->info->shaderNum[0]];
			R_Speeds_Printf( "Surf: ^1%s^7\n", surf->texinfo->texture->name );
			R_Speeds_Printf( "Origin: %.2f %.2f %.2f\n", surf->info->origin.x, surf->info->origin.y, surf->info->origin.z );
			R_Speeds_Printf( "Shader: ^3#%i %s^7\n", surf->info->shaderNum[0], cur->name );
			R_Speeds_Printf( "List Options:\n" ); 
			R_Speeds_Printf( "%s\n", GL_PretifyListOptions( cur->options, true ));
		}
		break;
	case 7:
		R_Speeds_Printf( "%s grass total size\n", Q_memprint( tr.grass_total_size ));
		break;
	case 8:
		R_Speeds_Printf( "Active shaders:\n\n" );
		R_Speeds_Printf( "%3ix sunshaft\n", r_stats.sh_sunshafts_pass );
		R_Speeds_Printf( "%3ix motion blur\n", r_stats.sh_motionblur_pass );
		R_Speeds_Printf( "%3ix gauss blur\n", r_stats.sh_gaussblur_pass );
		R_Speeds_Printf( "%3ix horizontal blur\n", r_stats.sh_horizontalblur_pass );
		R_Speeds_Printf( "%3ix screen water\n", r_stats.sh_screenwater_pass );
		R_Speeds_Printf( "%3ix glitch\n", r_stats.sh_glitch_pass );
		R_Speeds_Printf( "%3ix monochrome\n", r_stats.sh_monochrome_pass );
		R_Speeds_Printf( "%3ix SSAO\n", r_stats.sh_ssao_pass );
		R_Speeds_Printf( "%3ix waterdrops\n", r_stats.sh_waterdrops_pass );
		break;
	}

	memset( &r_stats, 0, sizeof( r_stats ));
}

void R_RenderDebugSurface( void )
{
	r_stats.debug_surface = NULL;

	if( r_speeds->value != 6 )
		return;

	Vector vecSrc = RI->vieworg;
	Vector vecEnd = vecSrc + RI->vforward * RI->farClip;
	pmtrace_t trace;

	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
	gEngfuncs.pEventAPI->EV_PlayerTrace( (float *)&vecSrc, (float *)&vecEnd, 0, -1, &trace );
	r_stats.debug_surface = gEngfuncs.pEventAPI->EV_TraceSurface( trace.ent, (float *)&vecSrc, (float *)&vecEnd );
	if( !r_stats.debug_surface ) return;

	physent_t *pe = gEngfuncs.pEventAPI->EV_GetPhysent( trace.ent );
	cl_entity_t *ent = (pe) ? GET_ENTITY( pe->info ) : NULL;

	if( !ent || !ent->model || ent->model->type != mod_brush )
		return;

	if( ent->curstate.angles != g_vecZero )
		R_RotateForEntity( ent );
	else R_TranslateForEntity( ent );

	GL_Blend( GL_TRUE );
	GL_BlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
	pglPolygonMode( GL_FRONT_AND_BACK, GL_LINE );
	GL_Color4f( 0.5f, 1.0f, 0.36f, 0.99f );
	GL_Texture2D( GL_FALSE );
	pglLineWidth( 2.0f );

	GL_DepthTest( GL_FALSE );
	pglEnable( GL_LINE_SMOOTH );
	pglEnable( GL_POLYGON_SMOOTH );
	pglHint( GL_LINE_SMOOTH_HINT, GL_NICEST );
	pglHint( GL_POLYGON_SMOOTH_HINT, GL_NICEST );

	mextrasurf_t *es = r_stats.debug_surface->info;

	pglBegin( GL_POLYGON );
	for( int j = 0; j < es->numverts; j++ )
	{
		bvert_t *v = &world->vertexes[es->firstvertex + j];
		pglVertex3fv( v->vertex + v->normal * 0.1f );
	}
	pglEnd();

	GL_Texture2D( GL_TRUE );
	pglPolygonMode( GL_FRONT_AND_BACK, GL_FILL );
	pglDisable( GL_POLYGON_SMOOTH );
	pglDisable( GL_LINE_SMOOTH );
	GL_DepthTest( GL_TRUE );
	GL_Blend( GL_FALSE );
	pglLineWidth( 1.0f );
	R_LoadIdentity ();
}

bool R_CheckMonsterView( const ref_viewpass_t *rvp )
{
	if( rvp->viewentity <= tr.viewparams.maxclients )
		return false;

	// get viewentity and monster eyeposition
	cl_entity_t *view = GET_ENTITY( rvp->viewentity );

 	if( view && view->model && view->model->type == mod_studio && FBitSet( view->curstate.eflags, EFLAG_SLERP ))
		return true;
	return false;
}

bool IsBuildingCubemaps( void )
{
	if( RP_CUBEPASS() )
		return true;

	if( world->rebuilding_cubemaps > CMREBUILD_INACTIVE_NEEDSREBUILD )
		return true;

	return false;
}

/*
===============
R_SetupRefParams

set initial params for renderer
===============
*/
void R_SetupRefParams( const ref_viewpass_t *rvp )
{
	RI->params = RP_NONE;
	RI->farClip = 0;

	tr.time = GET_CLIENT_TIME();
	tr.oldtime = GET_CLIENT_OLDTIME();
	tr.fGamePaused = RENDER_GET_PARM( PARAM_GAMEPAUSED, 0 );

	if( !FBitSet( rvp->flags, RF_DRAW_CUBEMAP ))
	{
		if( FBitSet( rvp->flags, RF_DRAW_OVERVIEW ))
		{
			SetBits( RI->params, RP_THIRDPERSON );
			SetBits( RI->params, RP_OVERVIEW );
		}

		if( gHUD.m_iCameraMode )
			SetBits( RI->params, RP_THIRDPERSON );
	}
	else
	{
		SetBits( RI->params, RP_ENVVIEW );

		// now all uber-shaders are invalidate
		// and possible need for recompile
		tr.params_changed = true;
		tr.glsl_valid_sequence++;
	}

	// setup viewport
	RI->viewport[0] = rvp->viewport[0];
	RI->viewport[1] = rvp->viewport[1];
	RI->viewport[2] = rvp->viewport[2];
	RI->viewport[2] *= tr.renderscale;
	RI->viewport[3] = rvp->viewport[3];
	RI->viewport[3] *= tr.renderscale;
	RI->vieworg = rvp->vieworigin;
	RI->viewangles = rvp->viewangles;

	bool Drone_View = (GET_ENTITY( rvp->viewentity ) == tr.pDrone);

	// calc FOV
	if( Drone_View || R_CheckMonsterView( rvp ) )
	{
		RI->fov_x = 100; // adjust fov for monster view
		RI->fov_y = V_CalcFov( RI->fov_x, RI->viewport[2], RI->viewport[3] );
		if( Drone_View )
			RI->vieworg.z += 8.0f; // droneheightfix
	}
	else
	{
		RI->fov_x = rvp->fov_x;
		RI->fov_y = rvp->fov_y;
	}

	RI->pvsorigin = RI->vieworg; // use RI in case we edited it, like for the drone above
	RI->viewentity = rvp->viewentity;
	RI->num_subview_faces = 0;

	tr.cached_vieworigin = RI->vieworg;
	tr.cached_viewangles = rvp->viewangles;

	// setup skyparams
	tr.sky_normal.x = tr.movevars->skyvec_x;
	tr.sky_normal.y = tr.movevars->skyvec_y;
	tr.sky_normal.z = tr.movevars->skyvec_z;
	
	tr.sky_ambient.x = tr.movevars->skycolor_r;
	tr.sky_ambient.y = tr.movevars->skycolor_g;
	tr.sky_ambient.z = tr.movevars->skycolor_b;

	GL_Setup3D(); // diffusion - add
}

/*
===============
HUD_RenderFrame

A callback that replaces RenderFrame
engine function. Return 1 if you
override ALL the rendering and return 0
if we don't want draw from
the client (e.g. playersetup preview)
===============
*/
int HUD_RenderFrame( const ref_viewpass_t *rvp )
{	
	r_speeds_msg[0] = r_depth_msg[0] = '\0';
	tr.fCustomRendering = false;

	// it's playersetup overview, ignore it	
	if( !FBitSet( rvp->flags, RF_DRAW_WORLD ))
		return 0;

	// draw client things through engine renderer
	if( FBitSet( rvp->flags, RF_ONLY_CLIENTDRAW ))
		return 0;

	R_SetupRefParams( rvp );

	if( !g_fRenderInitialized )
		return 0;

	// use engine renderer
	if( !CVAR_TO_BOOL( gl_renderer ))
	{
		tr.fResetVis = true;
		return 0;
	}

	memset( tr.visbytes, 0, tr.pvssize );

	GL_LoadAndRebuildCubemaps( RI->params );  // diffusioncubemaps

	tr.fCustomRendering = true;
	tr.realframecount++;

	R_Animatex();

	R_BeginSceneTarget();

	// draw main view
	R_RenderScene();

	R_RenderDebugSurface();

	if( CVAR_TO_BOOL( r_show_renderpass ) )
		R_DrawRenderPasses( (int)r_show_renderpass->value - 1 );

	if( CVAR_TO_BOOL( r_show_light_scissors ) )
		R_DrawLightScissors();

	if( CVAR_TO_BOOL( r_show_lightprobes ) )
		DrawLightProbes();

	GL_DepthTest( GL_FALSE );
	GL_DepthMask( GL_FALSE );

	SMAA();

	if( gl_fsr->value > 0.0f && gl_renderscale->value <= 1.0f )
		FSR();
	else
		DownScale();

	R_PresentSceneTarget();

	R_RestoreGLState();

	R_UnloadFarGrass();

	HUD_PrintStats();

	gHUD.bShadersCompiled = GL_PrecompileUberShaders( gHUD.shaders_processed, gHUD.shaders_total );

	// restore global blur after saving the game
	ui_forcenoblur->value = 0;

	return 1;
}

int HUD_SpeedsMessage( char *out, size_t size )
{
	if( !g_fRenderInitialized || !CVAR_TO_BOOL( gl_renderer ))
		return false; // let the engine use built-in counters

	if( r_speeds->value <= 0 || !out || !size )
		return false;

	Q_strncpy( out, r_speeds_msg, size );

	return true;
}

void HUD_ProcessEntData( qboolean allocate )
{
	if (allocate)
	{
		Mod_PrepareModelInstances();
		if (strlen(world->name) < 1)
		{
			// flush world name, cached in GL_InitModelLightCache
			world->ignore_restart_check = true;
		}
	}
	else Mod_ThrowModelInstances();

}

void HUD_ProcessModelData( model_t *mod, qboolean create, const byte *buffer )
{
	if( !g_fRenderInitialized ) return;

	// g-cont. probably this is redundant :-)
	if( RENDER_GET_PARM( PARM_DEDICATED_SERVER, 0 ))
		return;

	if( FBitSet( mod->flags, MODEL_WORLD ))
		R_ProcessWorldData( mod, create, buffer );
	else R_ProcessStudioData( mod, create, buffer );
}

//
// Xash3D render interface
//
static render_interface_t gRenderInterface = 
{
	CL_RENDER_INTERFACE_VERSION,
	HUD_RenderFrame,
	HUD_BuildLightmaps,
	Mod_SetOrthoBounds,
	R_CreateStudioDecalList,
	R_ClearStudioDecals,
	HUD_SpeedsMessage,
	HUD_ProcessModelData,
	HUD_ProcessEntData,
	Mod_GetEngineVis,
	R_NewMap,
	R_ClearScene,
};

int HUD_GetRenderInterface( int version, render_api_t *renderfuncs, render_interface_t *callback )
{
	if ( !callback || !renderfuncs || version != CL_RENDER_INTERFACE_VERSION )
	{
		return false;
	}

	size_t iImportSize = sizeof( render_interface_t );
	size_t iExportSize = sizeof( render_api_t );
	
	// copy new physics interface
	memcpy( &gRenderfuncs, renderfuncs, iExportSize );

	// fill engine callbacks
	memcpy( callback, &gRenderInterface, iImportSize );

	// get pointer to movevars
	tr.movevars = gEngfuncs.pEventAPI->EV_GetMovevars();

	g_fRenderInitialized = true;

	return true;
}

//=========================================================
// R_Animatex: this function advances all animations so they
// can run regardless of being in the player's view
//=========================================================
void R_Animatex( void )
{
	if( !RP_NORMALPASS() )
		return;

	if( tr.time == tr.oldtime )
		return; // not in paused

	int i = 0;

	while( i < MAX_ANIMATIONS )
	{
		if( !tr.animation[i].Initialized() )
			break;

		tr.animation[i].AdvanceFrame( tr.animation[i].framerate );
		i++;
	}
}
