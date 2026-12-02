/*
r_studio.cpp - studio model rendering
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
#include "com_model.h"
#include "r_studioint.h"
#include "pm_movevars.h"
#include "r_studio.h"
#include "r_sprite.h"
#include "event_api.h"
#include <mathlib.h>
#include "pm_defs.h"
#include "triangleapi.h"
#include "r_shader.h"
#include "r_world.h"
#include <vector>
#include <algorithm>

// Global engine <-> studio model rendering code interface
engine_studio_api_t IEngineStudio;

// the renderer object, created on the stack.
CStudioModelRenderer g_StudioRenderer;

#define MAX_STUDIO_SCALE 32.0f

//================================================================================================
//			HUD_GetStudioModelInterface
//	Export this function for the engine to use the studio renderer class to render objects.
//================================================================================================
int HUD_GetStudioModelInterface( int version, struct r_studio_interface_s **ppinterface, struct engine_studio_api_s *pstudio )
{
	if( version != STUDIO_INTERFACE_VERSION )
		return 0;

	// Copy in engine helper functions
	memcpy( &IEngineStudio, pstudio, sizeof( IEngineStudio ) );

	if( g_fRenderInitialized )
	{
		// Initialize local variables, etc.
		g_StudioRenderer.Init();

		g_SpriteRenderer.Init();
	}

	// Success
	return 1;
}

//================================================================================================
//
//	Implementation of bone setup class
//
//================================================================================================
void CBaseBoneSetup::debugMsg( const char *szFmt, ... )
{
	char buffer[2048];	// must support > 1k messages
	va_list args;

	if( developer_level <= DEV_NONE )
		return;

	va_start( args, szFmt );
	Q_vsnprintf( buffer, 2048, szFmt, args );
	va_end( args );

	gEngfuncs.Con_Printf( "%s", buffer );
}

mstudioanim_t *CBaseBoneSetup::GetAnimSourceData( mstudioseqdesc_t *pseqdesc )
{
	return g_StudioRenderer.StudioGetAnim( RI->currentmodel, pseqdesc );
}

void CBaseBoneSetup::debugLine( const Vector &origin, const Vector &dest, int r, int g, int b, bool noDepthTest, float duration )
{
	if( noDepthTest )
		GL_DepthTest( GL_FALSE );

	pglColor3ub( r, g, b );

	pglBegin( GL_LINES );
	pglVertex3fv( origin );
	pglVertex3fv( dest );
	pglEnd();
}

/*
====================
Init

====================
*/
void CStudioModelRenderer::Init( void )
{
	// Set up some variables shared with engine
//	m_pCvarHiModels = IEngineStudio.GetCvar("cl_himodels");
	m_pCvarDrawViewModel = IEngineStudio.GetCvar( "r_drawviewmodel" );
	m_pCvarGlowShellFreq = IEngineStudio.GetCvar( "r_glowshellfreq" );
	m_pCvarHand = CVAR_REGISTER( "cl_righthand", "0", FCVAR_ARCHIVE );
	m_pCvarViewmodelFov = CVAR_REGISTER( "cl_viewmodel_fov", "90", FCVAR_ARCHIVE );
	m_pCvarCompatible = CVAR_REGISTER( "r_studio_compatible", "1", FCVAR_ARCHIVE );
	m_pCvarLodScale = CVAR_REGISTER( "cl_lod_scale", "5.0", FCVAR_ARCHIVE );
	m_pCvarRagdollInterp = CVAR_REGISTER( "r_ragdoll_interp", "0.1", FCVAR_ARCHIVE );
	m_pCvarProbeLerp = CVAR_REGISTER( "r_lightprobe_lerp", "10", FCVAR_ARCHIVE );
	m_pCvarProbeRadius = CVAR_REGISTER( "r_lightprobe_radius", "256", FCVAR_ARCHIVE );
	m_pCvarBindPose = CVAR_REGISTER( "r_bindpose", "0", 0 );
	m_pCvarLodBias = CVAR_REGISTER( "cl_lod_bias", "0", FCVAR_ARCHIVE );
	m_pCvarLod = CVAR_REGISTER( "cl_lod_enable", "0", FCVAR_ARCHIVE );

	m_pChromeSprite = IEngineStudio.GetChromeSprite();
	m_chromeCount = 0;
}

/*
====================
VidInit

====================
*/
void CStudioModelRenderer::VidInit( void )
{
	ResetRenderCache();
}

void CStudioModelRenderer::ResetRenderCache( void )
{
	cached_cubemap = NULL;
	cached_glossscale = -1.0f;
	cached_glosssmoothness = -1.0f;
	cached_embossscale = -1.0f;
	cached_fresnel = -1.0f;
	cached_reflectscale = { -1.0f, 0.0f };
	cached_dynlightscale = -1.0f;
	cached_texture = -1;
	cached_normalmap = -1;
}

/*
====================
CStudioModelRenderer

====================
*/
CStudioModelRenderer::CStudioModelRenderer( void )
{
	m_fDoInterp = true;
	m_pCurrentEntity = NULL;
	//	m_pCvarHiModels = NULL;
	m_pCvarDrawViewModel = NULL;
	m_pCvarHand = NULL;
	m_pChromeSprite = NULL;
	m_pStudioHeader = NULL;
	m_pBodyPart = NULL;
	m_pSubModel = NULL;
	m_pPlayerInfo = NULL;
	m_pRenderModel = NULL;
}

static int SortSolidMeshes( gl_studiomesh_t &a, gl_studiomesh_t &b )
{
	if( a.hProgram != b.hProgram )
		return a.hProgram > b.hProgram;

	return 0;
}

static int SortSolidMeshesByAdditive( gl_studiomesh_t &a, gl_studiomesh_t &b )
{
	if( a.additive != b.additive )
		return a.additive < b.additive;

	return 0;
}

/*
====================
~CStudioModelRenderer

====================
*/
CStudioModelRenderer :: ~CStudioModelRenderer( void )
{
}

/*
====================
Prepare all the pointers for
working with current entity

====================
*/
bool CStudioModelRenderer::StudioSetEntity( cl_entity_t *pEnt )
{
	if( !pEnt || !pEnt->model || pEnt->model->type != mod_studio )
		return false;

	if( tr.pDrone && pEnt == tr.pDrone && RP_NORMALPASS() && GET_ENTITY( RI->viewentity ) == tr.pDrone )
		return false;

	m_pCurrentEntity = RI->currententity = pEnt;
	SET_CURRENT_ENTITY( m_pCurrentEntity );
	m_pPlayerInfo = NULL;

	if( m_pCurrentEntity->curstate.iuser2 == -677 )
		m_pCurrentEntity->origin = m_pCurrentEntity->curstate.origin;

	if( !m_fDrawViewModel && (m_pCurrentEntity->player || m_pCurrentEntity->curstate.renderfx == kRenderFxDeadPlayer) )
	{
		if( m_pCurrentEntity->curstate.renderfx == kRenderFxDeadPlayer )
			iPlayerIndex = m_pCurrentEntity->curstate.renderamt - 1;
		else iPlayerIndex = m_pCurrentEntity->curstate.number - 1;

		if( iPlayerIndex < 0 || iPlayerIndex >= GET_MAX_CLIENTS() )
			return false;

		if( RP_NORMALPASS() && RP_LOCALCLIENT( m_pCurrentEntity ) && !FBitSet( RI->params, RP_THIRDPERSON ) && UTIL_IsLocal( RI->viewentity ) )
		{
			// hide playermodel in firstperson
			return false;
		}
		else
		{
			RI->currentmodel = m_pRenderModel = IEngineStudio.SetupPlayerModel( iPlayerIndex );

			// show highest resolution multiplayer model
//			if (/*CVAR_TO_BOOL(m_pCvarHiModels) && */m_pRenderModel != m_pCurrentEntity->model)
		//	m_pCurrentEntity->curstate.body = 255; // diffusion - always HD model

		//	if( !(!developer_level && GET_MAX_CLIENTS() == 1) && (m_pRenderModel == m_pCurrentEntity->model) )
		//		m_pCurrentEntity->curstate.body = 0; // force helmet
		}

		// setup the playerinfo
		if( m_pCurrentEntity->player )
			m_pPlayerInfo = IEngineStudio.PlayerInfo( iPlayerIndex );
	}
	else
		RI->currentmodel = m_pRenderModel = RI->currententity->model;

	if( m_pRenderModel == NULL )
		return false;

	m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel );

	// downloading in-progress ?
	if( m_pStudioHeader == NULL )
		return false;

	// tell the engine about model
	IEngineStudio.StudioSetHeader( m_pStudioHeader );
	IEngineStudio.SetRenderModel( m_pRenderModel );

	if( !StudioSetupInstance() )
	{
		ALERT( at_error, "Couldn't create instance for entity %d\n", pEnt->index );
		return false; // out of memory ?
	}

	// all done
	return true;
}

//-----------------------------------------------------------------------------
// Fast version without data reconstruction or changing
//-----------------------------------------------------------------------------
bool CStudioModelRenderer::StudioSetEntity( gl_studiomesh_t *entry )
{
	studiohdr_t *phdr;

	if( !entry || !entry->parent || !entry->model )
		return false; // bad entry?

	if( entry->parent->modelhandle == INVALID_HANDLE )
		return false; // not initialized?

	if( (phdr = (studiohdr_t *)IEngineStudio.Mod_Extradata( entry->model )) == NULL )
		return false; // no model?

	RI->currentmodel = m_pRenderModel = entry->model;
	RI->currententity = m_pCurrentEntity = entry->parent;
	m_pModelInstance = &m_ModelInstances[entry->parent->modelhandle];
	m_pStudioHeader = phdr;
	m_pPlayerInfo = NULL;

	return true;
}

bool CStudioModelRenderer::StudioSaveTBN( void )
{
	char szFilename[MAX_PATH];
	char szModelname[MAX_PATH];

	Q_strncpy( szModelname, m_pRenderModel->name + Q_strlen( "models/" ), sizeof( szModelname ) );
	COM_StripExtension( szModelname );
	Q_snprintf( szFilename, sizeof( szFilename ), "cache/%s.tbn", szModelname );
	long tbn_size = sizeof( dmodeltbn_t ) + (m_tbnverts->numverts - 1) * sizeof( dvertmatrix_t );

	if( gRenderfuncs.pfnSaveFile( szFilename, m_tbnverts, tbn_size ) )
		return true;

	ALERT( at_error, "StudioSaveCache: couldn't store %s\n", szFilename );
	return false;
}

bool CStudioModelRenderer::StudioLoadTBN( void )
{
	char	szFilename[MAX_PATH];
	char	szModelname[MAX_PATH];
	int	length, iCompare;

	Q_strncpy( szModelname, m_pRenderModel->name + Q_strlen( "models/" ), sizeof( szModelname ) );
	COM_StripExtension( szModelname );
	Q_snprintf( szFilename, sizeof( szFilename ), "cache/%s.tbn", szModelname );

	if( COMPARE_FILE_TIME( m_pRenderModel->name, szFilename, &iCompare ) )
	{
		// MDL file is newer.
		if( iCompare > 0 )
			return false;
	}
	else
	{
		return false;
	}

	byte *aMemFile = LOAD_FILE( szFilename, &length );

	if( !aMemFile ) return false;

	// TBN is a footprint
	m_tbnverts = (dmodeltbn_t *)aMemFile;

	if( m_tbnverts->ident != IDTBNHEADER )
	{
		//	ALERT( at_warning, "%s has wrong id (%x should be %x)\n", szFilename, m_tbnverts->ident, IDTBNHEADER );
		ConPrintf( "%s has wrong id (%x should be %x)\n", szFilename, m_tbnverts->ident, IDTBNHEADER );
		gEngfuncs.COM_FreeFile( aMemFile );
		m_tbnverts = NULL;
		return false;
	}

	if( m_tbnverts->version != TBN_VERSION )
	{
		//	ALERT( at_warning, "%s has wrong version (%i should be %i)\n", szFilename, m_tbnverts->version, TBN_VERSION );
		ConPrintf( "%s has wrong version (%i should be %i)\n", szFilename, m_tbnverts->version, TBN_VERSION );
		gEngfuncs.COM_FreeFile( aMemFile );
		m_tbnverts = NULL;
		return false;
	}

	if( m_tbnverts->modelCRC != m_pRenderModel->modelCRC )
	{
		//	ALERT( at_console, "%s was changed, TBN cache will be updated\n", szFilename );
		ConPrintf( "%s was changed, TBN cache will be updated\n", szFilename );
		gEngfuncs.COM_FreeFile( aMemFile );
		m_tbnverts = NULL;
		return false;
	}

	// all done, we can load TBN from disk
	m_iTBNState = TBNSTATE_LOADING;

	return true;
}

bool CStudioModelRenderer::StudioSetupInstance( void )
{
	if( m_pCurrentEntity->model->type != mod_studio )
		return false;

	// first call ?
	if( m_pCurrentEntity->modelhandle == INVALID_HANDLE )
	{
		m_pCurrentEntity->modelhandle = m_ModelInstances.AddToTail();

		if( m_pCurrentEntity->modelhandle == INVALID_HANDLE )
			return false; // out of memory ?

		m_pModelInstance = &m_ModelInstances[m_pCurrentEntity->modelhandle];
		ClearInstanceData( true );
	}
	else
	{
		m_pModelInstance = &m_ModelInstances[m_pCurrentEntity->modelhandle];

		// model has been changed or something like
		if( !IsModelInstanceValid( m_pModelInstance ) )
			ClearInstanceData( false );
	}

	m_boneSetup.SetStudioPointers( m_pStudioHeader, m_pModelInstance->m_poseparameter );

	return true;
}

//-----------------------------------------------------------------------------
// It's not valid if the model index changed + we have non-zero instance data
//-----------------------------------------------------------------------------
bool CStudioModelRenderer::IsModelInstanceValid( ModelInstance_t *inst )
{
	const model_t *pModel;

	if( !m_fDrawViewModel && (inst->m_pEntity->player || m_pCurrentEntity->curstate.renderfx == kRenderFxDeadPlayer) )
	{
		if( m_pCurrentEntity->curstate.renderfx == kRenderFxDeadPlayer )
			pModel = IEngineStudio.SetupPlayerModel( inst->m_pEntity->curstate.renderamt - 1 );
		else pModel = IEngineStudio.SetupPlayerModel( inst->m_pEntity->curstate.number - 1 );
	}
	else pModel = inst->m_pEntity->model;

	return inst->m_pModel == pModel;
}

void CStudioModelRenderer::DestroyInstance( word handle )
{
	if( !m_ModelInstances.IsValidIndex( handle ) )
		return;

	ModelInstance_t *inst = &m_ModelInstances[handle];

#if !STUDIODECAL_DISABLE
	DestroyDecalList( inst->m_DecalHandle );
#endif
	inst->m_DecalHandle = INVALID_HANDLE;

	if( inst->materials != NULL )
		Mem_Free( inst->materials );
	inst->materials = NULL;

	if( inst->m_pJiggleBones != NULL )
		delete inst->m_pJiggleBones;
	inst->m_pJiggleBones = NULL;

	m_ModelInstances.Remove( handle );
}

void CStudioModelRenderer::UpdateInstanceMaterials( void )
{
	ASSERT( m_pStudioHeader != NULL );
	ASSERT( m_pModelInstance != NULL );

	// model was changed, so we need to realloc materials
	if( m_pModelInstance->materials != NULL )
		Mem_Free( m_pModelInstance->materials );

	// create a local copy of all the model material for cache uber-shaders
	m_pModelInstance->materials = (mstudiomaterial_t *)Mem_Alloc( sizeof( mstudiomaterial_t ) * m_pStudioHeader->numtextures );
	memcpy( m_pModelInstance->materials, m_pRenderModel->materials, sizeof( mstudiomaterial_t ) * m_pStudioHeader->numtextures );

	// invalidate sequences when a new instance was created
	for( int i = 0; i < m_pStudioHeader->numtextures; i++ )
	{
		m_pModelInstance->materials[i].glsl_sequence = -1;
		m_pModelInstance->materials[i].glsl_sequence_omni[0] = -1;
		m_pModelInstance->materials[i].glsl_sequence_omni[1] = -1;
		m_pModelInstance->materials[i].glsl_sequence_proj[0] = -1;
		m_pModelInstance->materials[i].glsl_sequence_proj[1] = -1;
	}

	// check for texture animations
	mstudiomaterial_t *pmat = (mstudiomaterial_t *)m_pModelInstance->materials;
	for( int i = 0; i < m_pStudioHeader->numtextures; i++, pmat++ )
	{
		int anim_id = tr.materials[pmat->gl_diffuse_id].animation_id;
		if( anim_id >= 0 )
			TryReloadingAnimation( pmat );
	}
}

void CStudioModelRenderer::ClearInstanceData( bool create )
{
	if( create )
	{
		m_pModelInstance->m_pJiggleBones = NULL;
		m_pModelInstance->materials = NULL;
	}
	else
	{
#if !STUDIODECAL_DISABLE
		DestroyDecalList( m_pModelInstance->m_DecalHandle );
#endif
		if( m_pModelInstance->m_pJiggleBones != NULL )
			delete m_pModelInstance->m_pJiggleBones;
		m_pModelInstance->m_pJiggleBones = NULL;
	}

	m_pModelInstance->m_pEntity = m_pCurrentEntity;
	m_pModelInstance->m_pModel = m_pRenderModel;
	m_pModelInstance->m_VlCache = NULL;
	m_pModelInstance->m_DecalCount = 0;
	m_pModelInstance->cached_frame = -1;
	m_pModelInstance->visframe = -1;
	m_pModelInstance->radius = 0.0f;
	m_pModelInstance->info_flags = 0;
	m_pModelInstance->bHasAdditiveMeshes = false;

	ClearBounds( m_pModelInstance->absmin, m_pModelInstance->absmax );
	memset( &m_pModelInstance->bonecache, 0, sizeof( BoneCache_t ) );
	memset( m_pModelInstance->m_protationmatrix, 0, sizeof( matrix3x4 ) );
	memset( m_pModelInstance->m_pbones, 0, sizeof( matrix3x4 ) * MAXSTUDIOBONES );
	memset( m_pModelInstance->m_pwpnbones, 0, sizeof( matrix3x4 ) * MAXSTUDIOBONES );
	memset( m_pModelInstance->attachment, 0, sizeof( StudioAttachment_t ) * MAXSTUDIOATTACHMENTS );
	//	memset( m_pModelInstance->m_glstudiobones, 0, sizeof( Vector4D ) * MAXSTUDIOBONES * 3 );
	memset( m_pModelInstance->m_glbones, 0, sizeof( float ) * 16 * MAXSTUDIOBONES );
	memset( m_pModelInstance->m_studioquat, 0, sizeof( Vector4D ) * MAXSTUDIOBONES );
	memset( m_pModelInstance->m_studiopos, 0, sizeof( Vector ) * MAXSTUDIOBONES );
	memset( m_pModelInstance->m_weaponquat, 0, sizeof( Vector4D ) * MAXSTUDIOBONES );
	memset( m_pModelInstance->m_weaponpos, 0, sizeof( Vector ) * MAXSTUDIOBONES );
	memset( &m_pModelInstance->lighting, 0, sizeof( mstudiolight_t ) );

	memset( &m_pModelInstance->lerp, 0, sizeof( mstudiolerp_t ) );
	memset( &m_pModelInstance->m_controller, 0, sizeof( m_pModelInstance->m_controller ) );
	memset( &m_pModelInstance->m_seqblend, 0, sizeof( m_pModelInstance->m_seqblend ) );
	m_pModelInstance->m_bProceduralBones = false;
	m_pModelInstance->m_procNewest = 0;
	m_pModelInstance->m_procCount = 0;
	// reset the request throttle too, a stale stamp blocks requests after a load
	m_pModelInstance->m_procRequestTime = 0.0f;
	m_pModelInstance->m_procTimeOffset = 0.0f;
	m_pModelInstance->m_procHideUntil = 0.0f;
	m_pModelInstance->m_current_seqblend = 0;
	m_pModelInstance->lerp.stairoldz = m_pCurrentEntity->origin[2];
	m_pModelInstance->lerp.stairtime = tr.time;
	m_pModelInstance->m_DecalHandle = INVALID_HANDLE;
	m_pModelInstance->m_pModel = m_pRenderModel;
	m_pModelInstance->m_flLastBoneUpdate = 0.0f;
	m_pModelInstance->m_pJiggleBones = NULL;
	m_pModelInstance->cached_frame = -1;
	m_pModelInstance->m_DecalCount = 0;
	m_pModelInstance->visframe = -1;
	m_pModelInstance->radius = 0.0f;
	m_pModelInstance->info_flags = 0;
	m_pModelInstance->lerpFactor = 0.0f;
	m_pModelInstance->cubemap = NULL;

	m_boneSetup.SetStudioPointers( m_pStudioHeader, m_pModelInstance->m_poseparameter );

	// set poseparam sliders to their default values
	m_boneSetup.CalcDefaultPoseParameters( m_pModelInstance->m_poseparameter );

	// refresh the materials list
	UpdateInstanceMaterials();

	// copy attachments names
	const mstudioattachment_t *pattachment = (mstudioattachment_t *)((byte *)m_pStudioHeader + m_pStudioHeader->attachmentindex);
	StudioAttachment_t *att = m_pModelInstance->attachment;

	// setup attachment names
	for( int i = 0; i < Q_min( MAXSTUDIOATTACHMENTS, m_pStudioHeader->numattachments ); i++ )
	{
		Q_strncpy( att[i].name, pattachment[i].name, sizeof( att[i].name ) );
#if 0
		att[i].local.Identity();
	//	att[i].local = matrix3x4( g_vecZero, Vector( -88.59, -90, 0 ) );
#else
		if( FBitSet( pattachment[i].flags, STUDIO_ATTACHMENT_LOCAL ) )
		{
			att[i].local[0][0] = pattachment[i].vectors[0][0];
			att[i].local[0][1] = pattachment[i].vectors[0][1];
			att[i].local[0][2] = pattachment[i].vectors[0][2];
			att[i].local[1][0] = pattachment[i].vectors[1][0];
			att[i].local[1][1] = pattachment[i].vectors[1][1];
			att[i].local[1][2] = pattachment[i].vectors[1][2];
			att[i].local[2][0] = pattachment[i].vectors[2][0];
			att[i].local[2][1] = pattachment[i].vectors[2][1];
			att[i].local[2][2] = pattachment[i].vectors[2][2];
		}
		else
			att[i].local.Identity();
#endif
		att[i].local.SetOrigin( pattachment[i].org );
	}
	m_pModelInstance->numattachments = m_pStudioHeader->numattachments;

	for( int map = 0; map < MAXLIGHTMAPS; map++ )
		m_pModelInstance->styles[map] = 255;

	m_pModelInstance->numlods = StudioCheckLOD();
}

void CStudioModelRenderer::ProcessUserData( model_t *mod, qboolean create, const byte *buffer )
{
	m_pRenderModel = mod;

	if( !(m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel )) )
		return;

	IEngineStudio.StudioSetHeader( m_pStudioHeader );
	IEngineStudio.SetRenderModel( m_pRenderModel );

	if( create )
	{
		// compute model CRC to verify vertexlighting data
		// NOTE: source buffer is not equal to Mod_Extradata!
		studiohdr_t *src = (studiohdr_t *)buffer;
		m_pRenderModel->modelCRC = FILE_CRC32( buffer, src->length );
		double start = Sys_DoubleTime();
		m_pRenderModel->studiocache = CreateMeshCache();
		double end = Sys_DoubleTime();
		tr.buildtime += (end - start);
	}
	else
	{
		FreeStudioMaterials();
		DestroyMeshCache();
	}
}

bool CStudioModelRenderer::CheckBoneCache( float f )
{
	if( m_fShootDecal || !m_pModelInstance )
		return false;

	if( m_pModelInstance->m_bProceduralBones )
		return false; // needs to be updated every frame

	if( CVAR_TO_BOOL( m_pCvarBindPose ))
	{
		return false; // bind pose debug view overrides cached bones
	}

	BoneCache_t *cache = &m_pModelInstance->bonecache;
	const cl_entity_t *e = m_pCurrentEntity;

	const bool pos_valid = (cache->transform == m_pModelInstance->m_protationmatrix) ? true : false;
	const bool param_valid = !memcmp( cache->poseparam, m_pModelInstance->m_poseparameter, sizeof( float ) * MAXSTUDIOPOSEPARAM );

	// make sure that all cached values are unchanged
	if( cache->frame == f && cache->sequence == e->curstate.sequence && pos_valid && !memcmp( cache->blending, e->curstate.blending, 2 )
		&& !memcmp( cache->controller, e->curstate.controller, 4 ) && cache->mouthopen == e->mouth.mouthopen && param_valid )
	{
		if( m_pPlayerInfo )
		{
			if( cache->gaitsequence == m_pPlayerInfo->gaitsequence && cache->gaitframe == m_pPlayerInfo->gaitframe )
				return true;
		}
		else
		{
			// cache is valid
			return true;
		}
	}

	// time to check cubemaps
	if( cache->transform.GetOrigin() != m_pModelInstance->m_protationmatrix.GetOrigin() )
	{
		// search for center of bbox
		Vector pos = (m_pModelInstance->absmin + m_pModelInstance->absmax) * 0.5f;
		CL_FindNearestCubeMapBox( pos, &m_pModelInstance->cubemap );
	}

	// save rotationmatrix to GL-style array
	m_pModelInstance->m_protationmatrix.CopyToArray( m_pModelInstance->m_glmatrix );

	// update bonecache
	cache->frame = f;
	cache->mouthopen = e->mouth.mouthopen;
	cache->sequence = e->curstate.sequence;
	cache->transform = m_pModelInstance->m_protationmatrix;
	memcpy( cache->blending, e->curstate.blending, 2 );
	memcpy( cache->controller, e->curstate.controller, 4 );
	memcpy( cache->poseparam, m_pModelInstance->m_poseparameter, sizeof( float ) * MAXSTUDIOPOSEPARAM );

	if( m_pPlayerInfo )
	{
		cache->gaitsequence = m_pPlayerInfo->gaitsequence;
		cache->gaitframe = m_pPlayerInfo->gaitframe;
	}

	return false;
}

void CStudioModelRenderer::LoadLocalMatrix( int bone, mstudioboneinfo_t *boneinfo )
{
	mposetobone_t *m = m_pRenderModel->poseToBone;

	// transform Valve matrix to Xash matrix
	m->posetobone[bone][0][0] = boneinfo->poseToBone[0][0];
	m->posetobone[bone][0][1] = boneinfo->poseToBone[1][0];
	m->posetobone[bone][0][2] = boneinfo->poseToBone[2][0];

	m->posetobone[bone][1][0] = boneinfo->poseToBone[0][1];
	m->posetobone[bone][1][1] = boneinfo->poseToBone[1][1];
	m->posetobone[bone][1][2] = boneinfo->poseToBone[2][1];

	m->posetobone[bone][2][0] = boneinfo->poseToBone[0][2];
	m->posetobone[bone][2][1] = boneinfo->poseToBone[1][2];
	m->posetobone[bone][2][2] = boneinfo->poseToBone[2][2];

	m->posetobone[bone][3][0] = boneinfo->poseToBone[0][3];
	m->posetobone[bone][3][1] = boneinfo->poseToBone[1][3];
	m->posetobone[bone][3][2] = boneinfo->poseToBone[2][3];
}

void CStudioModelRenderer::ComputeSkinMatrix( svert_t *vertex, const matrix3x4 worldtransform[], matrix3x4 &result )
{
	float flWeight0, flWeight1, flWeight2, flWeight3;
	int	numbones = 0;
	float flTotal;

	for( int i = 0; i < MAXSTUDIOBONEWEIGHTS; i++ )
	{
		if( vertex->boneid[i] != -1 )
			numbones++;
	}

	if( numbones == 4 )
	{
		const matrix3x4 &boneMat0 = worldtransform[vertex->boneid[0]];
		const matrix3x4 &boneMat1 = worldtransform[vertex->boneid[1]];
		const matrix3x4 &boneMat2 = worldtransform[vertex->boneid[2]];
		const matrix3x4 &boneMat3 = worldtransform[vertex->boneid[3]];
		flWeight0 = vertex->weight[0] / 255.0f;
		flWeight1 = vertex->weight[1] / 255.0f;
		flWeight2 = vertex->weight[2] / 255.0f;
		flWeight3 = vertex->weight[3] / 255.0f;
		flTotal = flWeight0 + flWeight1 + flWeight2 + flWeight3;

		if( flTotal < 1.0f ) flWeight0 += 1.0f - flTotal;	// compensate rounding error

		result[0][0] = boneMat0[0][0] * flWeight0 + boneMat1[0][0] * flWeight1 + boneMat2[0][0] * flWeight2 + boneMat3[0][0] * flWeight3;
		result[0][1] = boneMat0[0][1] * flWeight0 + boneMat1[0][1] * flWeight1 + boneMat2[0][1] * flWeight2 + boneMat3[0][1] * flWeight3;
		result[0][2] = boneMat0[0][2] * flWeight0 + boneMat1[0][2] * flWeight1 + boneMat2[0][2] * flWeight2 + boneMat3[0][2] * flWeight3;
		result[1][0] = boneMat0[1][0] * flWeight0 + boneMat1[1][0] * flWeight1 + boneMat2[1][0] * flWeight2 + boneMat3[1][0] * flWeight3;
		result[1][1] = boneMat0[1][1] * flWeight0 + boneMat1[1][1] * flWeight1 + boneMat2[1][1] * flWeight2 + boneMat3[1][1] * flWeight3;
		result[1][2] = boneMat0[1][2] * flWeight0 + boneMat1[1][2] * flWeight1 + boneMat2[1][2] * flWeight2 + boneMat3[1][2] * flWeight3;
		result[2][0] = boneMat0[2][0] * flWeight0 + boneMat1[2][0] * flWeight1 + boneMat2[2][0] * flWeight2 + boneMat3[2][0] * flWeight3;
		result[2][1] = boneMat0[2][1] * flWeight0 + boneMat1[2][1] * flWeight1 + boneMat2[2][1] * flWeight2 + boneMat3[2][1] * flWeight3;
		result[2][2] = boneMat0[2][2] * flWeight0 + boneMat1[2][2] * flWeight1 + boneMat2[2][2] * flWeight2 + boneMat3[2][2] * flWeight3;
		result[3][0] = boneMat0[3][0] * flWeight0 + boneMat1[3][0] * flWeight1 + boneMat2[3][0] * flWeight2 + boneMat3[3][0] * flWeight3;
		result[3][1] = boneMat0[3][1] * flWeight0 + boneMat1[3][1] * flWeight1 + boneMat2[3][1] * flWeight2 + boneMat3[3][1] * flWeight3;
		result[3][2] = boneMat0[3][2] * flWeight0 + boneMat1[3][2] * flWeight1 + boneMat2[3][2] * flWeight2 + boneMat3[3][2] * flWeight3;
	}
	else if( numbones == 3 )
	{
		const matrix3x4 &boneMat0 = worldtransform[vertex->boneid[0]];
		const matrix3x4 &boneMat1 = worldtransform[vertex->boneid[1]];
		const matrix3x4 &boneMat2 = worldtransform[vertex->boneid[2]];
		flWeight0 = vertex->weight[0] / 255.0f;
		flWeight1 = vertex->weight[1] / 255.0f;
		flWeight2 = vertex->weight[2] / 255.0f;
		flTotal = flWeight0 + flWeight1 + flWeight2;

		if( flTotal < 1.0f ) flWeight0 += 1.0f - flTotal;	// compensate rounding error

		result[0][0] = boneMat0[0][0] * flWeight0 + boneMat1[0][0] * flWeight1 + boneMat2[0][0] * flWeight2;
		result[0][1] = boneMat0[0][1] * flWeight0 + boneMat1[0][1] * flWeight1 + boneMat2[0][1] * flWeight2;
		result[0][2] = boneMat0[0][2] * flWeight0 + boneMat1[0][2] * flWeight1 + boneMat2[0][2] * flWeight2;
		result[1][0] = boneMat0[1][0] * flWeight0 + boneMat1[1][0] * flWeight1 + boneMat2[1][0] * flWeight2;
		result[1][1] = boneMat0[1][1] * flWeight0 + boneMat1[1][1] * flWeight1 + boneMat2[1][1] * flWeight2;
		result[1][2] = boneMat0[1][2] * flWeight0 + boneMat1[1][2] * flWeight1 + boneMat2[1][2] * flWeight2;
		result[2][0] = boneMat0[2][0] * flWeight0 + boneMat1[2][0] * flWeight1 + boneMat2[2][0] * flWeight2;
		result[2][1] = boneMat0[2][1] * flWeight0 + boneMat1[2][1] * flWeight1 + boneMat2[2][1] * flWeight2;
		result[2][2] = boneMat0[2][2] * flWeight0 + boneMat1[2][2] * flWeight1 + boneMat2[2][2] * flWeight2;
		result[3][0] = boneMat0[3][0] * flWeight0 + boneMat1[3][0] * flWeight1 + boneMat2[3][0] * flWeight2;
		result[3][1] = boneMat0[3][1] * flWeight0 + boneMat1[3][1] * flWeight1 + boneMat2[3][1] * flWeight2;
		result[3][2] = boneMat0[3][2] * flWeight0 + boneMat1[3][2] * flWeight1 + boneMat2[3][2] * flWeight2;
	}
	else if( numbones == 2 )
	{
		const matrix3x4 &boneMat0 = worldtransform[vertex->boneid[0]];
		const matrix3x4 &boneMat1 = worldtransform[vertex->boneid[1]];
		flWeight0 = vertex->weight[0] / 255.0f;
		flWeight1 = vertex->weight[1] / 255.0f;
		flTotal = flWeight0 + flWeight1;

		if( flTotal < 1.0f ) flWeight0 += 1.0f - flTotal;	// compensate rounding error

		// NOTE: Inlining here seems to make a fair amount of difference
		result[0][0] = boneMat0[0][0] * flWeight0 + boneMat1[0][0] * flWeight1;
		result[0][1] = boneMat0[0][1] * flWeight0 + boneMat1[0][1] * flWeight1;
		result[0][2] = boneMat0[0][2] * flWeight0 + boneMat1[0][2] * flWeight1;
		result[1][0] = boneMat0[1][0] * flWeight0 + boneMat1[1][0] * flWeight1;
		result[1][1] = boneMat0[1][1] * flWeight0 + boneMat1[1][1] * flWeight1;
		result[1][2] = boneMat0[1][2] * flWeight0 + boneMat1[1][2] * flWeight1;
		result[2][0] = boneMat0[2][0] * flWeight0 + boneMat1[2][0] * flWeight1;
		result[2][1] = boneMat0[2][1] * flWeight0 + boneMat1[2][1] * flWeight1;
		result[2][2] = boneMat0[2][2] * flWeight0 + boneMat1[2][2] * flWeight1;
		result[3][0] = boneMat0[3][0] * flWeight0 + boneMat1[3][0] * flWeight1;
		result[3][1] = boneMat0[3][1] * flWeight0 + boneMat1[3][1] * flWeight1;
		result[3][2] = boneMat0[3][2] * flWeight0 + boneMat1[3][2] * flWeight1;
	}
	else
	{
		result = worldtransform[vertex->boneid[0]];
	}
}

void CStudioModelRenderer::ComputeSkinMatrix( mstudioboneweight_t *boneweights, const matrix3x4 worldtransform[], matrix3x4 &result )
{
	float flWeight0, flWeight1, flWeight2, flWeight3;
	int	numbones = 0;
	float flTotal;

	for( int i = 0; i < MAXSTUDIOBONEWEIGHTS; i++ )
	{
		if( boneweights->bone[i] != -1 )
			numbones++;
	}

	if( numbones == 4 )
	{
		const matrix3x4 &boneMat0 = worldtransform[boneweights->bone[0]];
		const matrix3x4 &boneMat1 = worldtransform[boneweights->bone[1]];
		const matrix3x4 &boneMat2 = worldtransform[boneweights->bone[2]];
		const matrix3x4 &boneMat3 = worldtransform[boneweights->bone[3]];
		flWeight0 = boneweights->weight[0] / 255.0f;
		flWeight1 = boneweights->weight[1] / 255.0f;
		flWeight2 = boneweights->weight[2] / 255.0f;
		flWeight3 = boneweights->weight[3] / 255.0f;
		flTotal = flWeight0 + flWeight1 + flWeight2 + flWeight3;

		if( flTotal < 1.0f ) flWeight0 += 1.0f - flTotal;	// compensate rounding error

		result[0][0] = boneMat0[0][0] * flWeight0 + boneMat1[0][0] * flWeight1 + boneMat2[0][0] * flWeight2 + boneMat3[0][0] * flWeight3;
		result[0][1] = boneMat0[0][1] * flWeight0 + boneMat1[0][1] * flWeight1 + boneMat2[0][1] * flWeight2 + boneMat3[0][1] * flWeight3;
		result[0][2] = boneMat0[0][2] * flWeight0 + boneMat1[0][2] * flWeight1 + boneMat2[0][2] * flWeight2 + boneMat3[0][2] * flWeight3;
		result[1][0] = boneMat0[1][0] * flWeight0 + boneMat1[1][0] * flWeight1 + boneMat2[1][0] * flWeight2 + boneMat3[1][0] * flWeight3;
		result[1][1] = boneMat0[1][1] * flWeight0 + boneMat1[1][1] * flWeight1 + boneMat2[1][1] * flWeight2 + boneMat3[1][1] * flWeight3;
		result[1][2] = boneMat0[1][2] * flWeight0 + boneMat1[1][2] * flWeight1 + boneMat2[1][2] * flWeight2 + boneMat3[1][2] * flWeight3;
		result[2][0] = boneMat0[2][0] * flWeight0 + boneMat1[2][0] * flWeight1 + boneMat2[2][0] * flWeight2 + boneMat3[2][0] * flWeight3;
		result[2][1] = boneMat0[2][1] * flWeight0 + boneMat1[2][1] * flWeight1 + boneMat2[2][1] * flWeight2 + boneMat3[2][1] * flWeight3;
		result[2][2] = boneMat0[2][2] * flWeight0 + boneMat1[2][2] * flWeight1 + boneMat2[2][2] * flWeight2 + boneMat3[2][2] * flWeight3;
		result[3][0] = boneMat0[3][0] * flWeight0 + boneMat1[3][0] * flWeight1 + boneMat2[3][0] * flWeight2 + boneMat3[3][0] * flWeight3;
		result[3][1] = boneMat0[3][1] * flWeight0 + boneMat1[3][1] * flWeight1 + boneMat2[3][1] * flWeight2 + boneMat3[3][1] * flWeight3;
		result[3][2] = boneMat0[3][2] * flWeight0 + boneMat1[3][2] * flWeight1 + boneMat2[3][2] * flWeight2 + boneMat3[3][2] * flWeight3;
	}
	else if( numbones == 3 )
	{
		const matrix3x4 &boneMat0 = worldtransform[boneweights->bone[0]];
		const matrix3x4 &boneMat1 = worldtransform[boneweights->bone[1]];
		const matrix3x4 &boneMat2 = worldtransform[boneweights->bone[2]];
		flWeight0 = boneweights->weight[0] / 255.0f;
		flWeight1 = boneweights->weight[1] / 255.0f;
		flWeight2 = boneweights->weight[2] / 255.0f;
		flTotal = flWeight0 + flWeight1 + flWeight2;

		if( flTotal < 1.0f ) flWeight0 += 1.0f - flTotal;	// compensate rounding error

		result[0][0] = boneMat0[0][0] * flWeight0 + boneMat1[0][0] * flWeight1 + boneMat2[0][0] * flWeight2;
		result[0][1] = boneMat0[0][1] * flWeight0 + boneMat1[0][1] * flWeight1 + boneMat2[0][1] * flWeight2;
		result[0][2] = boneMat0[0][2] * flWeight0 + boneMat1[0][2] * flWeight1 + boneMat2[0][2] * flWeight2;
		result[1][0] = boneMat0[1][0] * flWeight0 + boneMat1[1][0] * flWeight1 + boneMat2[1][0] * flWeight2;
		result[1][1] = boneMat0[1][1] * flWeight0 + boneMat1[1][1] * flWeight1 + boneMat2[1][1] * flWeight2;
		result[1][2] = boneMat0[1][2] * flWeight0 + boneMat1[1][2] * flWeight1 + boneMat2[1][2] * flWeight2;
		result[2][0] = boneMat0[2][0] * flWeight0 + boneMat1[2][0] * flWeight1 + boneMat2[2][0] * flWeight2;
		result[2][1] = boneMat0[2][1] * flWeight0 + boneMat1[2][1] * flWeight1 + boneMat2[2][1] * flWeight2;
		result[2][2] = boneMat0[2][2] * flWeight0 + boneMat1[2][2] * flWeight1 + boneMat2[2][2] * flWeight2;
		result[3][0] = boneMat0[3][0] * flWeight0 + boneMat1[3][0] * flWeight1 + boneMat2[3][0] * flWeight2;
		result[3][1] = boneMat0[3][1] * flWeight0 + boneMat1[3][1] * flWeight1 + boneMat2[3][1] * flWeight2;
		result[3][2] = boneMat0[3][2] * flWeight0 + boneMat1[3][2] * flWeight1 + boneMat2[3][2] * flWeight2;
	}
	else if( numbones == 2 )
	{
		const matrix3x4 &boneMat0 = worldtransform[boneweights->bone[0]];
		const matrix3x4 &boneMat1 = worldtransform[boneweights->bone[1]];
		flWeight0 = boneweights->weight[0] / 255.0f;
		flWeight1 = boneweights->weight[1] / 255.0f;
		flTotal = flWeight0 + flWeight1;

		if( flTotal < 1.0f ) flWeight0 += 1.0f - flTotal;	// compensate rounding error

		// NOTE: Inlining here seems to make a fair amount of difference
		result[0][0] = boneMat0[0][0] * flWeight0 + boneMat1[0][0] * flWeight1;
		result[0][1] = boneMat0[0][1] * flWeight0 + boneMat1[0][1] * flWeight1;
		result[0][2] = boneMat0[0][2] * flWeight0 + boneMat1[0][2] * flWeight1;
		result[1][0] = boneMat0[1][0] * flWeight0 + boneMat1[1][0] * flWeight1;
		result[1][1] = boneMat0[1][1] * flWeight0 + boneMat1[1][1] * flWeight1;
		result[1][2] = boneMat0[1][2] * flWeight0 + boneMat1[1][2] * flWeight1;
		result[2][0] = boneMat0[2][0] * flWeight0 + boneMat1[2][0] * flWeight1;
		result[2][1] = boneMat0[2][1] * flWeight0 + boneMat1[2][1] * flWeight1;
		result[2][2] = boneMat0[2][2] * flWeight0 + boneMat1[2][2] * flWeight1;
		result[3][0] = boneMat0[3][0] * flWeight0 + boneMat1[3][0] * flWeight1;
		result[3][1] = boneMat0[3][1] * flWeight0 + boneMat1[3][1] * flWeight1;
		result[3][2] = boneMat0[3][2] * flWeight0 + boneMat1[3][2] * flWeight1;
	}
	else
	{
		result = worldtransform[boneweights->bone[0]];
	}
}

void CStudioModelRenderer::UploadBufferBase( vbomesh_t *pOut, svert_t *arrayxvert )
{
	std::vector<svert_v0_t> arraysvert;
	arraysvert.resize( pOut->numVerts );

	// convert to GLSL-compacted array
	#ifdef _OPENMP
	#pragma omp parallel for
	#endif
	for( int i = 0; i < pOut->numVerts; i++ )
	{
		arraysvert[i].vertex[0] = arrayxvert[i].vertex[0];
		arraysvert[i].vertex[1] = arrayxvert[i].vertex[1];
		arraysvert[i].vertex[2] = arrayxvert[i].vertex[2];
		arraysvert[i].normal[0] = arrayxvert[i].normal[0];
		arraysvert[i].normal[1] = arrayxvert[i].normal[1];
		arraysvert[i].normal[2] = arrayxvert[i].normal[2];
		arraysvert[i].tangent[0] = arrayxvert[i].tangent[0];
		arraysvert[i].tangent[1] = arrayxvert[i].tangent[1];
		arraysvert[i].tangent[2] = arrayxvert[i].tangent[2];
		arraysvert[i].binormal[0] = arrayxvert[i].binormal[0];
		arraysvert[i].binormal[1] = arrayxvert[i].binormal[1];
		arraysvert[i].binormal[2] = arrayxvert[i].binormal[2];
		arraysvert[i].stcoord[0] = arrayxvert[i].stcoord[0];
		arraysvert[i].stcoord[1] = arrayxvert[i].stcoord[1];
		arraysvert[i].boneid[0] = arrayxvert[i].boneid[0];
		arraysvert[i].boneid[1] = arrayxvert[i].boneid[1];
		arraysvert[i].boneid[2] = arrayxvert[i].boneid[2];
		arraysvert[i].boneid[3] = arrayxvert[i].boneid[3];
	}

	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, pOut->vbo );
	pglBufferDataARB( GL_ARRAY_BUFFER_ARB, pOut->numVerts * sizeof( svert_v0_t ), &arraysvert[0], GL_STATIC_DRAW_ARB );

	pglVertexAttribPointerARB( ATTR_INDEX_POSITION, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v0_t ), (void *)offsetof( svert_v0_t, vertex ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_POSITION );

	pglVertexAttribPointerARB( ATTR_INDEX_TEXCOORD0, 2, GL_FLOAT, GL_FALSE, sizeof( svert_v0_t ), (void *)offsetof( svert_v0_t, stcoord ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_TEXCOORD0 );

	pglVertexAttribPointerARB( ATTR_INDEX_NORMAL, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v0_t ), (void *)offsetof( svert_v0_t, normal ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_NORMAL );

	pglVertexAttribPointerARB( ATTR_INDEX_BINORMAL, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v0_t ), (void *)offsetof( svert_v0_t, binormal ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_BINORMAL );

	pglVertexAttribPointerARB( ATTR_INDEX_TANGENT, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v0_t ), (void *)offsetof( svert_v0_t, tangent ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_TANGENT );

	pglVertexAttribPointerARB( ATTR_INDEX_BONE_INDEXES, 4, GL_BYTE, GL_FALSE, sizeof( svert_v0_t ), (void *)offsetof( svert_v0_t, boneid ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_BONE_INDEXES );

	pOut->cacheSize = pOut->numVerts * sizeof( svert_v0_t );
}

void CStudioModelRenderer::UploadBufferVLight( vbomesh_t *pOut, svert_t *arrayxvert )
{
	std::vector<svert_v1_t> arraysvert;
	arraysvert.resize( pOut->numVerts );

	// convert to GLSL-compacted array
	#ifdef _OPENMP
	#pragma omp parallel for
	#endif
	for( int i = 0; i < pOut->numVerts; i++ )
	{
		arraysvert[i].vertex[0] = arrayxvert[i].vertex[0];
		arraysvert[i].vertex[1] = arrayxvert[i].vertex[1];
		arraysvert[i].vertex[2] = arrayxvert[i].vertex[2];
		arraysvert[i].normal[0] = arrayxvert[i].normal[0];
		arraysvert[i].normal[1] = arrayxvert[i].normal[1];
		arraysvert[i].normal[2] = arrayxvert[i].normal[2];
		arraysvert[i].tangent[0] = arrayxvert[i].tangent[0];
		arraysvert[i].tangent[1] = arrayxvert[i].tangent[1];
		arraysvert[i].tangent[2] = arrayxvert[i].tangent[2];
		arraysvert[i].binormal[0] = arrayxvert[i].binormal[0];
		arraysvert[i].binormal[1] = arrayxvert[i].binormal[1];
		arraysvert[i].binormal[2] = arrayxvert[i].binormal[2];
		arraysvert[i].stcoord[0] = arrayxvert[i].stcoord[0];
		arraysvert[i].stcoord[1] = arrayxvert[i].stcoord[1];
		arraysvert[i].light[0] = arrayxvert[i].light[0];
		arraysvert[i].light[1] = arrayxvert[i].light[1];
		arraysvert[i].light[2] = arrayxvert[i].light[2];
		arraysvert[i].light[3] = arrayxvert[i].light[3];
		arraysvert[i].deluxe[0] = arrayxvert[i].deluxe[0];
		arraysvert[i].deluxe[1] = arrayxvert[i].deluxe[1];
		arraysvert[i].deluxe[2] = arrayxvert[i].deluxe[2];
		arraysvert[i].deluxe[3] = arrayxvert[i].deluxe[3];
	}

	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, pOut->vbo );
	pglBufferDataARB( GL_ARRAY_BUFFER_ARB, pOut->numVerts * sizeof( svert_v1_t ), &arraysvert[0], GL_STATIC_DRAW_ARB );

	pglVertexAttribPointerARB( ATTR_INDEX_POSITION, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v1_t ), (void *)offsetof( svert_v1_t, vertex ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_POSITION );

	pglVertexAttribPointerARB( ATTR_INDEX_TEXCOORD0, 2, GL_FLOAT, GL_FALSE, sizeof( svert_v1_t ), (void *)offsetof( svert_v1_t, stcoord ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_TEXCOORD0 );

	pglVertexAttribPointerARB( ATTR_INDEX_NORMAL, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v1_t ), (void *)offsetof( svert_v1_t, normal ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_NORMAL );

	pglVertexAttribPointerARB( ATTR_INDEX_BINORMAL, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v1_t ), (void *)offsetof( svert_v1_t, binormal ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_BINORMAL );

	pglVertexAttribPointerARB( ATTR_INDEX_TANGENT, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v1_t ), (void *)offsetof( svert_v1_t, tangent ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_TANGENT );

	pglVertexAttribPointerARB( ATTR_INDEX_LIGHT_COLOR, 4, GL_FLOAT, GL_FALSE, sizeof( svert_v1_t ), (void *)offsetof( svert_v1_t, light ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_LIGHT_COLOR );

	pglVertexAttribPointerARB( ATTR_INDEX_LIGHT_VECS, 4, GL_FLOAT, GL_FALSE, sizeof( svert_v1_t ), (void *)offsetof( svert_v1_t, deluxe ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_LIGHT_VECS );

	pOut->cacheSize = pOut->numVerts * sizeof( svert_v1_t );
}

void CStudioModelRenderer::UploadBufferWeight( vbomesh_t *pOut, svert_t *arrayxvert )
{
	std::vector<svert_v2_t> arraysvert;
	arraysvert.resize( pOut->numVerts );

	// convert to GLSL-compacted array
	#ifdef _OPENMP
	#pragma omp parallel for
	#endif
	for( int i = 0; i < pOut->numVerts; i++ )
	{
		arraysvert[i].vertex[0] = arrayxvert[i].vertex[0];
		arraysvert[i].vertex[1] = arrayxvert[i].vertex[1];
		arraysvert[i].vertex[2] = arrayxvert[i].vertex[2];
		arraysvert[i].normal[0] = arrayxvert[i].normal[0];
		arraysvert[i].normal[1] = arrayxvert[i].normal[1];
		arraysvert[i].normal[2] = arrayxvert[i].normal[2];
		arraysvert[i].tangent[0] = arrayxvert[i].tangent[0];
		arraysvert[i].tangent[1] = arrayxvert[i].tangent[1];
		arraysvert[i].tangent[2] = arrayxvert[i].tangent[2];
		arraysvert[i].binormal[0] = arrayxvert[i].binormal[0];
		arraysvert[i].binormal[1] = arrayxvert[i].binormal[1];
		arraysvert[i].binormal[2] = arrayxvert[i].binormal[2];
		arraysvert[i].stcoord[0] = arrayxvert[i].stcoord[0];
		arraysvert[i].stcoord[1] = arrayxvert[i].stcoord[1];
		arraysvert[i].boneid[0] = arrayxvert[i].boneid[0];
		arraysvert[i].boneid[1] = arrayxvert[i].boneid[1];
		arraysvert[i].boneid[2] = arrayxvert[i].boneid[2];
		arraysvert[i].boneid[3] = arrayxvert[i].boneid[3];
		arraysvert[i].weight[0] = arrayxvert[i].weight[0];
		arraysvert[i].weight[1] = arrayxvert[i].weight[1];
		arraysvert[i].weight[2] = arrayxvert[i].weight[2];
		arraysvert[i].weight[3] = arrayxvert[i].weight[3];
	}

	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, pOut->vbo );
	pglBufferDataARB( GL_ARRAY_BUFFER_ARB, pOut->numVerts * sizeof( svert_v2_t ), &arraysvert[0], GL_STATIC_DRAW_ARB );

	pglVertexAttribPointerARB( ATTR_INDEX_POSITION, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v2_t ), (void *)offsetof( svert_v2_t, vertex ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_POSITION );

	pglVertexAttribPointerARB( ATTR_INDEX_TEXCOORD0, 2, GL_FLOAT, GL_FALSE, sizeof( svert_v2_t ), (void *)offsetof( svert_v2_t, stcoord ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_TEXCOORD0 );

	pglVertexAttribPointerARB( ATTR_INDEX_NORMAL, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v2_t ), (void *)offsetof( svert_v2_t, normal ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_NORMAL );

	pglVertexAttribPointerARB( ATTR_INDEX_BINORMAL, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v2_t ), (void *)offsetof( svert_v2_t, binormal ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_BINORMAL );

	pglVertexAttribPointerARB( ATTR_INDEX_TANGENT, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v2_t ), (void *)offsetof( svert_v2_t, tangent ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_TANGENT );

	pglVertexAttribPointerARB( ATTR_INDEX_BONE_INDEXES, 4, GL_BYTE, GL_FALSE, sizeof( svert_v2_t ), (void *)offsetof( svert_v2_t, boneid ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_BONE_INDEXES );

	pglVertexAttribPointerARB( ATTR_INDEX_BONE_WEIGHTS, 4, GL_UNSIGNED_BYTE, GL_FALSE, sizeof( svert_v2_t ), (void *)offsetof( svert_v2_t, weight ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_BONE_WEIGHTS );

	pOut->cacheSize = pOut->numVerts * sizeof( svert_v2_t );
}

void CStudioModelRenderer::UploadBufferGeneric( vbomesh_t *pOut, svert_t *arrayxvert, bool vertex_light )
{
	std::vector<svert_v3_t> arraysvert;
	arraysvert.resize( pOut->numVerts );

	// convert to GLSL-compacted array
	#ifdef _OPENMP
	#pragma omp parallel for
	#endif
	for( int i = 0; i < pOut->numVerts; i++ )
	{
		arraysvert[i].vertex[0] = arrayxvert[i].vertex[0];
		arraysvert[i].vertex[1] = arrayxvert[i].vertex[1];
		arraysvert[i].vertex[2] = arrayxvert[i].vertex[2];

		//	arraysvert[i].normal[0] = FloatToHalf( arrayxvert[i].normal[0] );
		//	arraysvert[i].normal[1] = FloatToHalf( arrayxvert[i].normal[1] );
		//	arraysvert[i].normal[2] = FloatToHalf( arrayxvert[i].normal[2] );
		arraysvert[i].normal[0] = arrayxvert[i].normal[0];
		arraysvert[i].normal[1] = arrayxvert[i].normal[1];
		arraysvert[i].normal[2] = arrayxvert[i].normal[2];

		arraysvert[i].tangent[0] = arrayxvert[i].tangent[0];
		arraysvert[i].tangent[1] = arrayxvert[i].tangent[1];
		arraysvert[i].tangent[2] = arrayxvert[i].tangent[2];
		arraysvert[i].binormal[0] = arrayxvert[i].binormal[0];
		arraysvert[i].binormal[1] = arrayxvert[i].binormal[1];
		arraysvert[i].binormal[2] = arrayxvert[i].binormal[2];
		arraysvert[i].stcoord[0] = arrayxvert[i].stcoord[0];
		arraysvert[i].stcoord[1] = arrayxvert[i].stcoord[1];
		arraysvert[i].boneid[0] = arrayxvert[i].boneid[0];
		arraysvert[i].boneid[1] = arrayxvert[i].boneid[1];
		arraysvert[i].boneid[2] = arrayxvert[i].boneid[2];
		arraysvert[i].boneid[3] = arrayxvert[i].boneid[3];
		arraysvert[i].weight[0] = arrayxvert[i].weight[0];
		arraysvert[i].weight[1] = arrayxvert[i].weight[1];
		arraysvert[i].weight[2] = arrayxvert[i].weight[2];
		arraysvert[i].weight[3] = arrayxvert[i].weight[3];
		if( vertex_light )
		{
			arraysvert[i].light[0] = arrayxvert[i].light[0];
			arraysvert[i].light[1] = arrayxvert[i].light[1];
			arraysvert[i].light[2] = arrayxvert[i].light[2];
			arraysvert[i].light[3] = arrayxvert[i].light[3];
			arraysvert[i].deluxe[0] = arrayxvert[i].deluxe[0];
			arraysvert[i].deluxe[1] = arrayxvert[i].deluxe[1];
			arraysvert[i].deluxe[2] = arrayxvert[i].deluxe[2];
			arraysvert[i].deluxe[3] = arrayxvert[i].deluxe[3];
		}
	}

	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, pOut->vbo );
	pglBufferDataARB( GL_ARRAY_BUFFER_ARB, pOut->numVerts * sizeof( svert_v3_t ), &arraysvert[0], GL_STATIC_DRAW_ARB );

	pglVertexAttribPointerARB( ATTR_INDEX_POSITION, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v3_t ), (void *)offsetof( svert_v3_t, vertex ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_POSITION );

	pglVertexAttribPointerARB( ATTR_INDEX_TEXCOORD0, 2, GL_FLOAT, GL_FALSE, sizeof( svert_v3_t ), (void *)offsetof( svert_v3_t, stcoord ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_TEXCOORD0 );

	pglVertexAttribPointerARB( ATTR_INDEX_NORMAL, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v3_t ), (void *)offsetof( svert_v3_t, normal ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_NORMAL );

	pglVertexAttribPointerARB( ATTR_INDEX_BINORMAL, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v3_t ), (void *)offsetof( svert_v3_t, binormal ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_BINORMAL );

	pglVertexAttribPointerARB( ATTR_INDEX_TANGENT, 3, GL_FLOAT, GL_FALSE, sizeof( svert_v3_t ), (void *)offsetof( svert_v3_t, tangent ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_TANGENT );

	pglVertexAttribPointerARB( ATTR_INDEX_BONE_INDEXES, 4, GL_BYTE, GL_FALSE, sizeof( svert_v3_t ), (void *)offsetof( svert_v3_t, boneid ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_BONE_INDEXES );

	pglVertexAttribPointerARB( ATTR_INDEX_BONE_WEIGHTS, 4, GL_UNSIGNED_BYTE, GL_FALSE, sizeof( svert_v3_t ), (void *)offsetof( svert_v3_t, weight ) );
	pglEnableVertexAttribArrayARB( ATTR_INDEX_BONE_WEIGHTS );

	if( vertex_light )
	{
		pglVertexAttribPointerARB( ATTR_INDEX_LIGHT_COLOR, 4, GL_FLOAT, GL_FALSE, sizeof( svert_v3_t ), (void *)offsetof( svert_v3_t, light ) );
		pglEnableVertexAttribArrayARB( ATTR_INDEX_LIGHT_COLOR );

		pglVertexAttribPointerARB( ATTR_INDEX_LIGHT_VECS, 4, GL_FLOAT, GL_FALSE, sizeof( svert_v3_t ), (void *)offsetof( svert_v3_t, deluxe ) );
		pglEnableVertexAttribArrayARB( ATTR_INDEX_LIGHT_VECS );
	}

	pOut->cacheSize = pOut->numVerts * sizeof( svert_v3_t );
}


void CStudioModelRenderer::MeshCreateBuffer( vbomesh_t *pOut, const mstudiomesh_t *pMesh, const mstudiomodel_t *pSubModel, const matrix3x4 bones[], dmodellight_t *dml )
{
	// FIXME: if various skinfamilies has different sizes then our texcoords probably will be invalid for pev->skin != 0
	short *pskinref = (short *)((byte *)m_pStudioHeader + m_pStudioHeader->skinindex); // setup skinref for skin == 0
	mstudiotexture_t *ptexture = (mstudiotexture_t *)((byte *)m_pStudioHeader + m_pStudioHeader->textureindex);
	mstudiomaterial_t *pmaterial = (mstudiomaterial_t *)m_pRenderModel->materials;
	ptexture = &ptexture[pskinref[pMesh->skinref]];
	pmaterial = &pmaterial[pskinref[pMesh->skinref]];

	mstudiobone_t *pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);
	short *ptricmds = (short *)((byte *)m_pStudioHeader + pMesh->triindex);
	Vector *pstudioverts = (Vector *)((byte *)m_pStudioHeader + pSubModel->vertindex);
	Vector *pstudionorms = (Vector *)((byte *)m_pStudioHeader + pSubModel->normindex);
	byte *pvertbone = ((byte *)m_pStudioHeader + pSubModel->vertinfoindex);
	byte *pnormbone = ((byte *)m_pStudioHeader + pSubModel->norminfoindex);

	// if weights was missed their offsets just equal to 0
	mstudioboneweight_t *pvertweight = (mstudioboneweight_t *)((byte *)m_pStudioHeader + pSubModel->blendvertinfoindex);
	mstudioboneweight_t *pnormweight = (mstudioboneweight_t *)((byte *)m_pStudioHeader + pSubModel->blendnorminfoindex);
	bool has_boneweights = (m_pStudioHeader->flags & STUDIO_HAS_BONEWEIGHTS) != 0;
	bool has_vertexlight = (dml != NULL && dml->numverts > 0) ? true : false;
	int	i;
	std::vector<Vector> localverts;
	localverts.resize( pSubModel->numverts );

	const float s = 1.0f / (float)ptexture->width;
	const float t = 1.0f / (float)ptexture->height;

	pOut->skinref = pMesh->skinref;

	if( m_iTBNState == TBNSTATE_GENERATE )
	{
		// we need to build TBN in refrence pose to avoid seams
		if( has_boneweights )
		{
			// compute weighted vertexes
			#ifdef _OPENMP
			#pragma omp parallel for
			#endif
			for( int i = 0; i < pSubModel->numverts; i++ )
			{
				matrix3x4 skinMat;
				ComputeSkinMatrix( &pvertweight[i], bones, skinMat );
				localverts[i] = skinMat.VectorTransform( pstudioverts[i] );
			}
		}
		else
		{
			// compute unweighted vertexes
			#ifdef _OPENMP
			#pragma omp parallel for
			#endif
			for( int i = 0; i < pSubModel->numverts; i++ )
				localverts[i] = bones[pvertbone[i]].VectorTransform( pstudioverts[i] );
		}
	}

	// init temporare arrays
	m_nNumArrayVerts = m_nNumArrayElems = 0;

	// first create trifan array from studiomodel mesh

	while( i = *(ptricmds++) )
	{
		bool strip = (i < 0) ? false : true;
		int	vertexState = 0;

		if( i < 0 ) i = -i;

		for( ; i > 0; i--, ptricmds += 4 )
		{
			if( vertexState++ < 3 )
			{
				m_arrayelems[m_nNumArrayElems++] = m_nNumArrayVerts;
			}
			else if( strip )
			{
				// flip triangles between clockwise and counter clockwise
				if( vertexState & 1 )
				{
					// draw triangle [n-2 n-1 n]
					m_arrayelems[m_nNumArrayElems++] = m_nNumArrayVerts - 2;
					m_arrayelems[m_nNumArrayElems++] = m_nNumArrayVerts - 1;
					m_arrayelems[m_nNumArrayElems++] = m_nNumArrayVerts;
				}
				else
				{
					// draw triangle [n-1 n-2 n]
					m_arrayelems[m_nNumArrayElems++] = m_nNumArrayVerts - 1;
					m_arrayelems[m_nNumArrayElems++] = m_nNumArrayVerts - 2;
					m_arrayelems[m_nNumArrayElems++] = m_nNumArrayVerts;
				}
			}
			else
			{
				// draw triangle fan [0 n-1 n]
				m_arrayelems[m_nNumArrayElems++] = m_nNumArrayVerts - (vertexState - 1);
				m_arrayelems[m_nNumArrayElems++] = m_nNumArrayVerts - 1;
				m_arrayelems[m_nNumArrayElems++] = m_nNumArrayVerts;
			}

			// don't concat by matrix here - it's should be done on GPU
			m_arrayxvert[m_nNumArrayVerts].vertex = pstudioverts[ptricmds[0]];
			m_arrayxvert[m_nNumArrayVerts].normal = pstudionorms[ptricmds[1]];

			// replace null normals with random ones, because null normals causes NaNs in vertex shader
			// after normalizing. therefore we should avoid null normals in studiomodels
			// TODO: warn about null normals in studiomodel on loading stage
			if( m_arrayxvert[m_nNumArrayVerts].normal.Length() < 0.1f )
			{
				Vector randomDirection = Vector(
					RANDOM_FLOAT( -1.0f, 1.0f ),
					RANDOM_FLOAT( -1.0f, 1.0f ),
					RANDOM_FLOAT( -1.0f, 1.0f )
				);
				m_arrayxvert[m_nNumArrayVerts].normal = randomDirection.Normalize();
			}

			if( m_iTBNState == TBNSTATE_GENERATE )
			{
				// transformed vertices to build TBN
				m_arrayverts[m_nNumArrayVerts] = localverts[ptricmds[0]];
			}

			if( m_iTBNState == TBNSTATE_LOADING && m_tbnverts != NULL )
			{
				// loading TBN from cache
				m_arrayxvert[m_nNumArrayVerts].tangent = m_tbnverts->verts[m_nNumTBNVerts].tangent;
				m_arrayxvert[m_nNumArrayVerts].binormal = m_tbnverts->verts[m_nNumTBNVerts].binormal;
				m_arrayxvert[m_nNumArrayVerts].normal = m_tbnverts->verts[m_nNumTBNVerts].normal;
				m_nNumTBNVerts++;
			}

			if( dml != NULL && dml->numverts > 0 )
			{
				dvertlight_t *vl = &dml->verts[m_nNumLightVerts++];

				// pack lightvalues into single float
				for( int map = 0; map < MAXLIGHTMAPS; map++ )
				{
					//	byte r = vl->light[map][0], g = vl->light[map][1], b = vl->light[map][2];
					//	float packDirect = (float)((double)((r << 16) | (g << 8) | b) / (double)(1 << 24));
					//	arrayxvert[m_nNumArrayVerts].light[map] = packDirect;
					m_arrayxvert[m_nNumArrayVerts].light[map] = PackColor( vl->light[map] );
					m_arrayxvert[m_nNumArrayVerts].deluxe[map] = PackColor( vl->deluxe[map] );
				}
			}

			if( FBitSet( ptexture->flags, STUDIO_NF_CHROME ) )
			{
				// probably always equal 64 (see studiomdl.c for details)
				m_arrayxvert[m_nNumArrayVerts].stcoord[0] = float( s );
				m_arrayxvert[m_nNumArrayVerts].stcoord[1] = float( t );
			}
			else if( FBitSet( ptexture->flags, STUDIO_NF_UV_COORDS ) )
			{
				m_arrayxvert[m_nNumArrayVerts].stcoord[0] = HalfToFloat( ptricmds[2] );
				m_arrayxvert[m_nNumArrayVerts].stcoord[1] = HalfToFloat( ptricmds[3] );
			}
			else
			{
				m_arrayxvert[m_nNumArrayVerts].stcoord[0] = float( ptricmds[2] * s );
				m_arrayxvert[m_nNumArrayVerts].stcoord[1] = float( ptricmds[3] * t );
			}

			if( m_pRenderModel->poseToBone != NULL && has_boneweights )
			{
				mstudioboneweight_t *pCurWeight = &pvertweight[ptricmds[0]];

				m_arrayxvert[m_nNumArrayVerts].boneid[0] = pCurWeight->bone[0];
				m_arrayxvert[m_nNumArrayVerts].boneid[1] = pCurWeight->bone[1];
				m_arrayxvert[m_nNumArrayVerts].boneid[2] = pCurWeight->bone[2];
				m_arrayxvert[m_nNumArrayVerts].boneid[3] = pCurWeight->bone[3];
				m_arrayxvert[m_nNumArrayVerts].weight[0] = pCurWeight->weight[0];
				m_arrayxvert[m_nNumArrayVerts].weight[1] = pCurWeight->weight[1];
				m_arrayxvert[m_nNumArrayVerts].weight[2] = pCurWeight->weight[2];
				m_arrayxvert[m_nNumArrayVerts].weight[3] = pCurWeight->weight[3];
			}
			else
			{
				m_arrayxvert[m_nNumArrayVerts].boneid[0] = pvertbone[ptricmds[0]];
				m_arrayxvert[m_nNumArrayVerts].boneid[1] = -1;
				m_arrayxvert[m_nNumArrayVerts].boneid[2] = -1;
				m_arrayxvert[m_nNumArrayVerts].boneid[3] = -1;
				m_arrayxvert[m_nNumArrayVerts].weight[0] = 255;
				m_arrayxvert[m_nNumArrayVerts].weight[1] = 0;
				m_arrayxvert[m_nNumArrayVerts].weight[2] = 0;
				m_arrayxvert[m_nNumArrayVerts].weight[3] = 0;
			}

			m_nNumArrayVerts++;
		}
	}

	// compute tangent space for all submodel meshes to avoid seams
	if( m_iTBNState == TBNSTATE_GENERATE )
	{
		#ifdef _OPENMP
		#pragma omp parallel for
		#endif
		for( int vertID = 0; vertID < m_nNumArrayVerts; vertID++ ) {
			m_arrayxvert[vertID].tangent = m_arrayxvert[vertID].binormal = g_vecZero;
		}

		float *v[3], *tc[3];
		Vector triSVect, triTVect;
		for( int triID = 0; triID < (m_nNumArrayElems / 3); triID++ )
		{
			for( int i = 0; i < 3; i++ )
			{
				v[i] = (float *)&m_arrayverts[m_arrayelems[triID * 3 + i]]; // transformed to global pose to avoid seams
				tc[i] = (float *)&m_arrayxvert[m_arrayelems[triID * 3 + i]].stcoord;
			}

			CalcTBN( v[0], v[1], v[2], tc[0], tc[1], tc[2], triSVect, triTVect );

			for( int i = 0; i < 3; i++ )
			{
				m_arrayxvert[m_arrayelems[triID * 3 + i]].tangent += triSVect;
				m_arrayxvert[m_arrayelems[triID * 3 + i]].binormal += triTVect;
			}
		}

		std::vector<int> sort_IDs;
		sort_IDs.reserve( m_nNumArrayVerts );
		for( int i = 0; i < m_nNumArrayVerts; i++ ) {
			sort_IDs.push_back( i );
		}

		auto compareVertsFunc = [&]( int a, int b ) {
			if( m_arrayverts[a].x > m_arrayverts[b].x ) return  1;
			if( m_arrayverts[a].x < m_arrayverts[b].x ) return -1;
			if( m_arrayverts[a].y > m_arrayverts[b].y ) return  1;
			if( m_arrayverts[a].y < m_arrayverts[b].y ) return -1;
			if( m_arrayverts[a].z > m_arrayverts[b].z ) return  1;
			if( m_arrayverts[a].z < m_arrayverts[b].z ) return -1;

			if( m_arrayxvert[a].normal.x > m_arrayxvert[b].normal.x ) return  1;
			if( m_arrayxvert[a].normal.x < m_arrayxvert[b].normal.x ) return -1;
			if( m_arrayxvert[a].normal.y > m_arrayxvert[b].normal.y ) return  1;
			if( m_arrayxvert[a].normal.y < m_arrayxvert[b].normal.y ) return -1;
			if( m_arrayxvert[a].normal.z > m_arrayxvert[b].normal.z ) return  1;
			if( m_arrayxvert[a].normal.z < m_arrayxvert[b].normal.z ) return -1;

			if( m_arrayxvert[a].stcoord[0] > m_arrayxvert[b].stcoord[0] ) return  1;
			if( m_arrayxvert[a].stcoord[0] < m_arrayxvert[b].stcoord[0] ) return -1;
			if( m_arrayxvert[a].stcoord[1] > m_arrayxvert[b].stcoord[1] ) return  1;
			if( m_arrayxvert[a].stcoord[1] < m_arrayxvert[b].stcoord[1] ) return -1;

			return 0;
		};

		std::sort( sort_IDs.begin(), sort_IDs.end(), [&]( const int &a, const int &b ){
			return compareVertsFunc( a, b ) < 0;
			} );

		int dups = 0;
		for( i = 1; i < m_nNumArrayVerts; i++ )
		{
			if( compareVertsFunc( sort_IDs[i], sort_IDs[i - 1] ) == 0 )
			{
				dups++;
				m_arrayxvert[sort_IDs[i]].tangent += m_arrayxvert[sort_IDs[i - 1]].tangent;
				m_arrayxvert[sort_IDs[i]].binormal += m_arrayxvert[sort_IDs[i - 1]].binormal;
			}
			else
			{
				if( dups > 0 )
				{
					for( int j = i - dups - 1; j < i - 1; j++ )
					{
						m_arrayxvert[sort_IDs[j]].tangent = m_arrayxvert[sort_IDs[i - 1]].tangent;
						m_arrayxvert[sort_IDs[j]].binormal = m_arrayxvert[sort_IDs[i - 1]].binormal;
					}
					dups = 0;
				}
			}
		}
		if( dups > 0 )
		{
			for( int j = i - dups - 1; j < i - 1; j++ )
			{
				m_arrayxvert[sort_IDs[j]].tangent = m_arrayxvert[sort_IDs[i - 1]].tangent;
				m_arrayxvert[sort_IDs[j]].binormal = m_arrayxvert[sort_IDs[i - 1]].binormal;
			}
		}

		// calculate an average tangent space for each vertex
		// optimized implementation by ncuxonaT
		#ifdef _OPENMP
		#pragma omp parallel for
		#endif
		for( int vertID = 0; vertID < m_nNumArrayVerts; vertID++ )
		{
			Vector tangent = m_arrayxvert[vertID].tangent.Normalize();
			Vector binormal = m_arrayxvert[vertID].binormal.Normalize();
			Vector normal = m_arrayxvert[vertID].normal;

			matrix3x4 skinMat;
			ComputeSkinMatrix( &m_arrayxvert[vertID], bones, skinMat );
			tangent = skinMat.VectorIRotate( tangent );
			binormal = skinMat.VectorIRotate( binormal );

			// orthogonalization		
			tangent = tangent - normal * DotProduct( normal, tangent );
			binormal = CrossProduct( normal, tangent ) * Q_sign( DotProduct( CrossProduct( normal, tangent ), binormal ) );

			m_arrayxvert[vertID].tangent = tangent.Normalize();
			m_arrayxvert[vertID].binormal = binormal.Normalize();
		}

		// store precomputed TBN into our cache
		for( int i = 0; i < m_nNumArrayVerts; i++ )
		{
			m_tbnverts->verts[m_nNumTBNVerts].tangent = m_arrayxvert[i].tangent;
			m_tbnverts->verts[m_nNumTBNVerts].binormal = m_arrayxvert[i].binormal;
			m_tbnverts->verts[m_nNumTBNVerts].normal = m_arrayxvert[i].normal;
			m_nNumTBNVerts++;
		}
	}

	pOut->numVerts = m_nNumArrayVerts;
	pOut->numElems = m_nNumArrayElems;

	// create GPU static buffer
	pglGenBuffersARB( 1, &pOut->vbo );
	pglGenVertexArrays( 1, &pOut->vao );

	// create vertex array object
	pglBindVertexArray( pOut->vao );

	if( m_pStudioHeader->numbones <= 1 && has_vertexlight )
	{
		// special case for single bone vertex lighting
		UploadBufferVLight( pOut, m_arrayxvert );
	}
	else if( !has_boneweights && !has_vertexlight )
	{
		// typical GoldSrc models without weights
		UploadBufferBase( pOut, m_arrayxvert );
	}
	else if( has_boneweights && !has_vertexlight )
	{
		// extended Xash3D models with boneweights
		UploadBufferWeight( pOut, m_arrayxvert );
	}
	else
	{
		// all other cases
	//	if( m_pStudioHeader->numbones > 1 && has_vertexlight )
	//		ConPrintf( "%s vertexlit model have skeleton\n", m_pRenderModel->name );
		UploadBufferGeneric( pOut, m_arrayxvert, has_vertexlight );
	}

	// create index array buffer
	pglGenBuffersARB( 1, &pOut->ibo );
	pglBindBufferARB( GL_ELEMENT_ARRAY_BUFFER_ARB, pOut->ibo );
	pglBufferDataARB( GL_ELEMENT_ARRAY_BUFFER_ARB, m_nNumArrayElems * sizeof( unsigned int ), &m_arrayelems[0], GL_STATIC_DRAW_ARB );

	// don't forget to unbind them
	pglBindVertexArray( GL_FALSE );
	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, 0 );
	pglBindBufferARB( GL_ELEMENT_ARRAY_BUFFER_ARB, 0 );

	// update stats
	tr.total_vbo_memory += pOut->cacheSize;
}

mvbocache_t *CStudioModelRenderer::CreateMeshCache( dmodellight_t *dml )
{
	const double start_time = Sys_DoubleTime();
	bool unique_model = (dml == NULL);	// just for more readable code
	TmpModel_t	submodel[MAXSTUDIOMODELS];	// list of unique models
	static matrix3x4	bones[MAXSTUDIOBONES];
	static Vector	pos[MAXSTUDIOBONES];
	static Vector4D	q[MAXSTUDIOBONES];
	int		i, j, k, bufSize = 0;
	int		num_submodels = 0;
	byte *buffer, *bufend;		// simple bounds check
	mvbocache_t *studiocache;
	mstudiobodyparts_t *pbodypart;
	mstudiomodel_t *psubmodel;
	msubmodel_t *pModel;
	mstudiobone_t *pbones;

	// materials goes first to determine bump
	if( unique_model )
		LoadStudioMaterials();
	else // precache studio shaders
	{
		const bool bone_weights = FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEWEIGHTS );
		mstudiomaterial_t *pmaterial = (mstudiomaterial_t *)m_pRenderModel->materials;

		for( int i = 0; i < m_pStudioHeader->numtextures; i++, pmaterial++ )
		{
			GL_UberShaderForSolidStudio( pmaterial, false, bone_weights, false, m_pStudioHeader->numbones );
			// diffusion - precache lights too to minimize stutters
			tr.defSpotlight.flags |= CF_NOSHADOWS;
			GL_UberShaderForDlightStudio( &tr.defSpotlight, pmaterial, bone_weights, m_pStudioHeader->numbones );
			tr.defSpotlight.flags = 0;
			GL_UberShaderForDlightStudio( &tr.defSpotlight, pmaterial, bone_weights, m_pStudioHeader->numbones );
			tr.defOmnilight.flags |= CF_NOSHADOWS;
			GL_UberShaderForDlightStudio( &tr.defOmnilight, pmaterial, bone_weights, m_pStudioHeader->numbones );
			tr.defOmnilight.flags = 0;
			GL_UberShaderForDlightStudio( &tr.defOmnilight, pmaterial, bone_weights, m_pStudioHeader->numbones );
		}
	}

	// build default pose to build seamless TBN-space
	pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);

	m_boneSetup.SetStudioPointers( m_pStudioHeader, m_pModelInstance->m_poseparameter );

	// setup local bone matrices
	if( unique_model && FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEINFO ) )
	{
		// NOTE: extended boneinfo goes immediately after bones
		mstudioboneinfo_t *boneinfo = (mstudioboneinfo_t *)((byte *)pbones + m_pStudioHeader->numbones * sizeof( mstudiobone_t ));

		// alloc storage for bone array
		m_pRenderModel->poseToBone = (mposetobone_t *)Mem_Alloc( sizeof( mposetobone_t ) );

		for( j = 0; j < m_pStudioHeader->numbones; j++ )
			LoadLocalMatrix( j, &boneinfo[j] );
	}

	// compute default pose with no anim
	m_boneSetup.InitPose( pos, q );

	for( i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		if( pbones[i].parent == -1 ) bones[i] = matrix3x4( pos[i], q[i] );
		else bones[i] = bones[pbones[i].parent].ConcatTransforms( matrix3x4( pos[i], q[i] ) );
	}

	if( m_pRenderModel->poseToBone != NULL )
	{
		// convert bones into worldtransform
		for( i = 0; i < m_pStudioHeader->numbones; i++ )
			bones[i] = bones[i].ConcatTransforms( m_pRenderModel->poseToBone->posetobone[i] );
	}

	memset( submodel, 0, sizeof( submodel ) );
	num_submodels = 0;
	word meshUniqueID = 0;
	m_nNumTBNVerts = 0;	// counting through all the submodels

	// build list of unique submodels (by name)
	for( i = 0; i < m_pStudioHeader->numbodyparts; i++ )
	{
		pbodypart = (mstudiobodyparts_t *)((byte *)m_pStudioHeader + m_pStudioHeader->bodypartindex) + i;

		for( j = 0; j < pbodypart->nummodels; j++ )
		{
			psubmodel = (mstudiomodel_t *)((byte *)m_pStudioHeader + pbodypart->modelindex) + j;
			if( !psubmodel->nummesh ) continue; // blank submodel, ignore it

			for( k = 0; k < num_submodels; k++ )
			{
				if( !Q_stricmp( submodel[k].name, psubmodel->name ) )
					break;
			}

			// add new one
			if( k == num_submodels )
			{
				Q_strncpy( submodel[k].name, psubmodel->name, sizeof( submodel[k].name ) );
				submodel[k].pmodel = psubmodel;
				num_submodels++;
			}
		}
	}

	m_iTBNState = TBNSTATE_INACTIVE;

	// only models with bump-mapping are required to build TBN matrices
	if( !cl_notbn->value )
	{
		if( !StudioLoadTBN() )
		{
			int	max_model_verts = 0;

			// multiplier 8 is a good enough to predict max vertices count
			for( i = 0; i < num_submodels; i++ )
				max_model_verts += submodel[i].pmodel->numverts * 8;

			// reserve space for all the model verts
			m_tbnverts = (dmodeltbn_t *)calloc( sizeof( dmodeltbn_t ), max_model_verts );
			m_tbnverts->ident = IDTBNHEADER;
			m_tbnverts->version = TBN_VERSION;
			m_tbnverts->modelCRC = m_pRenderModel->modelCRC;

			// store submodel offsets here
			for( i = 0; i < num_submodels; i++ )
			{
				psubmodel = submodel[i].pmodel;
				m_tbnverts->submodels[i].submodel_offset = (byte *)psubmodel - (byte *)m_pStudioHeader;
			}
			m_iTBNState = TBNSTATE_GENERATE;
		}

		if( !unique_model && m_iTBNState == TBNSTATE_GENERATE )
			ALERT( at_warning, "%s: generate TBN due loading light cache\n", m_pRenderModel->name );
	}

	// compute cache size (include individual meshes)
	bufSize = sizeof( mvbocache_t ) + sizeof( mbodypart_t ) * m_pStudioHeader->numbodyparts;

	for( i = 0; i < num_submodels; i++ )
		bufSize += sizeof( msubmodel_t ) + sizeof( vbomesh_t ) * submodel[i].pmodel->nummesh;

	buffer = (byte *)Mem_Alloc( bufSize );
	bufend = buffer + bufSize;

	// setup pointers
	studiocache = (mvbocache_t *)buffer;
	buffer += sizeof( mvbocache_t );
	studiocache->bodyparts = (mbodypart_t *)buffer;
	buffer += sizeof( mbodypart_t ) * m_pStudioHeader->numbodyparts;
	studiocache->numbodyparts = m_pStudioHeader->numbodyparts;

	// begin to build submodels
	for( i = 0; i < num_submodels; i++ )
	{
		psubmodel = submodel[i].pmodel;
		pModel = (msubmodel_t *)buffer;
		buffer += sizeof( msubmodel_t );
		pModel->nummesh = psubmodel->nummesh;

		// setup meshes
		pModel->meshes = (vbomesh_t *)buffer;
		buffer += sizeof( vbomesh_t ) * psubmodel->nummesh;

		// sanity check
		if( dml != NULL && dml->numverts > 0 )
		{
			// search for submodel offset
			int	offset = (byte *)psubmodel - (byte *)m_pStudioHeader;

			for( j = 0; j < MAXSTUDIOMODELS; j++ )
			{
				if( dml->submodels[j].submodel_offset == offset )
					break;
			}

			ASSERT( j != MAXSTUDIOMODELS );
			ASSERT( m_nNumLightVerts == dml->submodels[j].vertex_offset );
		}

		// sanity check for TBN matrix
		if( m_tbnverts != NULL && (m_iTBNState == TBNSTATE_GENERATE || m_iTBNState == TBNSTATE_LOADING) )
		{
			int	offset = (byte *)psubmodel - (byte *)m_pStudioHeader;

			for( j = 0; j < MAXSTUDIOMODELS; j++ )
			{
				if( m_tbnverts->submodels[j].submodel_offset == offset )
					break;
			}

			ASSERT( j != MAXSTUDIOMODELS );

			if( j != MAXSTUDIOMODELS )
			{
				if( m_iTBNState == TBNSTATE_GENERATE )
					m_tbnverts->submodels[j].vertex_offset = m_nNumTBNVerts;
				else
					ASSERT( m_nNumTBNVerts == m_tbnverts->submodels[j].vertex_offset );
			}
		}

		for( j = 0; j < psubmodel->nummesh; j++ )
		{
			mstudiomesh_t *pSrc = (mstudiomesh_t *)((byte *)m_pStudioHeader + psubmodel->meshindex) + j;
			vbomesh_t *pDst = &pModel->meshes[j];

			MeshCreateBuffer( pDst, pSrc, psubmodel, bones, dml );
		}
		submodel[i].pout = pModel; // store unique submodel
	}

	// and finally setup bodyparts
	for( i = 0; i < m_pStudioHeader->numbodyparts; i++ )
	{
		pbodypart = (mstudiobodyparts_t *)((byte *)m_pStudioHeader + m_pStudioHeader->bodypartindex) + i;
		mbodypart_t *pBodyPart = &studiocache->bodyparts[i];

		pBodyPart->base = pbodypart->base;
		pBodyPart->nummodels = pbodypart->nummodels;

		// setup pointers to unique models	
		for( j = 0; j < pBodyPart->nummodels; j++ )
		{
			psubmodel = (mstudiomodel_t *)((byte *)m_pStudioHeader + pbodypart->modelindex) + j;
			if( !psubmodel->nummesh ) continue; // blank submodel, leave null pointer

			// find supposed model
			for( k = 0; k < num_submodels; k++ )
			{
				if( !Q_stricmp( submodel[k].name, psubmodel->name ) )
				{
					pBodyPart->models[j] = submodel[k].pout;
					break;
				}
			}

			if( k == num_submodels )
				ALERT( at_error, "Couldn't find submodel %s for bodypart %i\n", psubmodel->name, i );
		}
	}

	// TBN are created, time to store it
	if( m_iTBNState == TBNSTATE_GENERATE && m_tbnverts != NULL )
	{
		// store total vertices count
		m_tbnverts->numverts = m_nNumTBNVerts;
		if( StudioSaveTBN() )
			ALERT( at_console, "%s: TBN build time %g secs\n", m_pRenderModel->name, Sys_DoubleTime() - start_time );
		m_iTBNState = TBNSTATE_INACTIVE;
		free( m_tbnverts );
		m_tbnverts = NULL;
	}
	else if( m_iTBNState == TBNSTATE_LOADING && m_tbnverts != NULL )
	{
		m_iTBNState = TBNSTATE_INACTIVE;
		gEngfuncs.COM_FreeFile( m_tbnverts );
		m_tbnverts = NULL;
	}

	// bounds checking
	if( buffer != bufend )
	{
		if( buffer > bufend )
			ConPrintf( "CreateMeshCache: memory buffer overrun\n" );
		else ConPrintf( "CreateMeshCache: memory buffer underrun\n" );
	}

	return studiocache;
}

//-----------------------------------------------------------------------------
// all the caches should be build before starting the new map
//-----------------------------------------------------------------------------
void CStudioModelRenderer::CreateMeshCacheVL( const char *modelname, int cacheID )
{
	dvlightlump_t *vl = world->vertex_lighting;

	// first we need throw previous mesh
	ReleaseVBOCache( &tr.vertex_light_cache[cacheID] );

	if( world->vertex_lighting == NULL )
		return; // for some reasons we missed this lump

	m_pRenderModel = IEngineStudio.Mod_ForName( modelname, false );

	if( !m_pRenderModel )
		return;

	m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel );

	if( !m_pStudioHeader )
		return;

	// first initialization
	if( cacheID < vl->nummodels && vl->dataofs[cacheID] != -1 )
	{
		dmodellight_t *dml = (dmodellight_t *)((byte *)vl + vl->dataofs[cacheID]);

		m_nNumLightVerts = 0;

		if( m_pRenderModel->modelCRC == dml->modelCRC )
		{
			double start = Sys_DoubleTime();
			// now create mesh per entity with instanced vertex lighting
			tr.vertex_light_cache[cacheID] = CreateMeshCache( dml );
			double end = Sys_DoubleTime();
			tr.buildtime += (end - start);
		}

		if( dml->numverts == m_nNumLightVerts )
			ALERT( at_aiconsole, "%s: vertexlit instance created, model verts %i, total verts %i\n", modelname, dml->numverts, m_nNumLightVerts );
		else if( m_pRenderModel->modelCRC != dml->modelCRC )
			ALERT( at_error, "%s: failed to create vertex lighting: model CRC %p != %p\n", modelname, m_pRenderModel->modelCRC, dml->modelCRC );
		else ALERT( at_error, "%s: failed to create vertex lighting: model verts %i != total verts %i\n", modelname, dml->numverts, m_nNumLightVerts );
		m_nNumLightVerts = 0;
	}
}

//-----------------------------------------------------------------------------
// all the caches should be build before starting the new map
//-----------------------------------------------------------------------------
void CStudioModelRenderer::FreeMeshCacheVL( void )
{
	for( int i = 0; i < MAX_LIGHTCACHE; i++ )
		ReleaseVBOCache( &tr.vertex_light_cache[i] );
}

void CStudioModelRenderer::CreateMeshCacheVL( dmodellight_t *dml, int cacheID )
{
	if( m_pRenderModel->modelCRC == dml->modelCRC )
	{
		// get lighting cache
		m_pModelInstance->m_VlCache = tr.vertex_light_cache[cacheID];
	}

	if( m_pModelInstance->m_VlCache != NULL )
	{
		SetBits( m_pModelInstance->info_flags, MF_VERTEX_LIGHTING );

		for( int map = 0; map < MAXLIGHTMAPS; map++ )
			m_pModelInstance->styles[map] = dml->styles[map];

		for( int i = 0; i < m_pStudioHeader->numtextures; i++ )
		{
			mstudiomaterial_t *mat = &m_pModelInstance->materials[i];
			mat->glsl_sequence = 0; // refresh shaders
		}
	}
	else
	{
		ALERT( at_warning, "failed to create vertex lighting for %s\n", m_pRenderModel->name );
		SetBits( m_pModelInstance->info_flags, MF_VL_BAD_CACHE );
	}
}

void CStudioModelRenderer::ReleaseVBOCache( mvbocache_t **ppvbocache )
{
	ASSERT( ppvbocache != NULL );

	mvbocache_t *pvbocache = *ppvbocache;
	if( !pvbocache ) return;

	for( int i = 0; i < pvbocache->numbodyparts; i++ )
	{
		mbodypart_t *pBodyPart = &pvbocache->bodyparts[i];

		for( int j = 0; j < pBodyPart->nummodels; j++ )
		{
			msubmodel_t *pSubModel = pBodyPart->models[j];

			if( !pSubModel || pSubModel->nummesh <= 0 )
				continue; // blank submodel

			for( int k = 0; k < pSubModel->nummesh; k++ )
			{
				vbomesh_t *pMesh = &pSubModel->meshes[k];

				// purge all GPU data
				if( pMesh->vao ) pglDeleteVertexArrays( 1, &pMesh->vao );
				if( pMesh->vbo ) pglDeleteBuffersARB( 1, &pMesh->vbo );
				if( pMesh->ibo ) pglDeleteBuffersARB( 1, &pMesh->ibo );
				tr.total_vbo_memory -= pMesh->cacheSize;
				pMesh->cacheSize = 0;
			}
		}
	}

	if( pvbocache != NULL )
		Mem_Free( pvbocache );
	*ppvbocache = NULL;
}

void CStudioModelRenderer::DestroyMeshCache( void )
{
	ReleaseVBOCache( &m_pRenderModel->studiocache );

	if( m_pRenderModel->poseToBone != NULL )
		Mem_Free( m_pRenderModel->poseToBone );
	m_pRenderModel->poseToBone = NULL;
}

void CStudioModelRenderer::LoadStudioMaterials( void )
{
	// first we need alloc copy of all the materials to prevent modify mstudiotexture_t
	m_pRenderModel->materials = (mstudiomaterial_t *)Mem_Alloc( sizeof( mstudiomaterial_t ) * m_pStudioHeader->numtextures );

	mstudiotexture_t *ptexture = (mstudiotexture_t *)((byte *)m_pStudioHeader + m_pStudioHeader->textureindex);
	mstudiomaterial_t *pmaterial = (mstudiomaterial_t *)m_pRenderModel->materials;
	char diffuse[64], texname[64], mdlname[64];
	int i;

	COM_FileBase( m_pRenderModel->name, mdlname );

	// loading studio materials from studio textures
	for( i = 0; i < m_pStudioHeader->numtextures; i++, ptexture++, pmaterial++ )
	{
		COM_FileBase( ptexture->name, texname );

		// build material names
		Q_snprintf( diffuse, sizeof( diffuse ), "textures/%s/%s", mdlname, texname );

		pmaterial->pSource = ptexture;
		pmaterial->flags = ptexture->flags;

		if( !tr.lowmemory && IMAGE_EXISTS( diffuse ) && !FBitSet( ptexture->flags, STUDIO_NF_COLORMAP ) )
		{
			const int texture_ext = LOAD_TEXTURE( diffuse, NULL, 0, 0 );
			const int encodeType = RENDER_GET_PARM( PARM_TEX_ENCODE, texture_ext );

			// NOTE: default renderer can't unpack encoded textures
			// so keep lowres copies for this case
			if( encodeType == DXT_ENCODE_DEFAULT )
			{
				pmaterial->gl_diffuse_id = texture_ext;

				// semi-transparent textures must have additive flag to invoke renderer insert supposed mesh into translist
				if( FBitSet( pmaterial->flags, STUDIO_NF_ADDITIVE ) )
				{
					if( RENDER_GET_PARM( PARM_TEX_FLAGS, pmaterial->gl_diffuse_id ) & TF_HAS_ALPHA )
						pmaterial->flags |= STUDIO_NF_HAS_ALPHA;
				}

				if( RENDER_GET_PARM( PARM_TEX_FLAGS, pmaterial->gl_diffuse_id ) & TF_HAS_ALPHA )
				{
					ptexture->flags |= STUDIO_NF_MASKED;
					pmaterial->flags |= STUDIO_NF_MASKED;
				}
			}
			else
			{
				// can't use encoded textures
				FREE_TEXTURE( texture_ext );
			}
		}

		if( pmaterial->gl_diffuse_id != 0 )
		{
			// so engine can be draw HQ image for gl_renderer 0
			FREE_TEXTURE( ptexture->index );
			ptexture->index = pmaterial->gl_diffuse_id;
		}
		else
		{
			// reuse original texture
			pmaterial->gl_diffuse_id = ptexture->index;
		}

		// diffusion - copy name to material table
		Q_snprintf( tr.materials[pmaterial->gl_diffuse_id].name, sizeof( tr.materials[pmaterial->gl_diffuse_id].name ), "%s/%s", mdlname, texname );
		LoadMaterialSettingsForTexture( pmaterial->gl_diffuse_id );

		// cache the animation into material to reload if needed, because they are purged on map unload, but studio models can stay
		const int anim_id = tr.materials[pmaterial->gl_diffuse_id].animation_id;
		if( anim_id >= 0 )
		{
			pmaterial->anim_framerate = tr.animation[anim_id].framerate;
			Q_strncpy( pmaterial->anim_starttex, tr.animation[anim_id].start_tex, sizeof( pmaterial->anim_starttex ) );
		}

		// precache as many shaders as possible
		GL_UberShaderForSolidStudio( pmaterial, false, FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEWEIGHTS ) ? true : false, false, m_pStudioHeader->numbones );
		// diffusion - precache lights too to minimize stutters
		tr.defSpotlight.flags |= CF_NOSHADOWS;
		GL_UberShaderForDlightStudio( &tr.defSpotlight, pmaterial, FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEWEIGHTS ) ? true : false, m_pStudioHeader->numbones );
		tr.defSpotlight.flags = 0;
		GL_UberShaderForDlightStudio( &tr.defSpotlight, pmaterial, FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEWEIGHTS ) ? true : false, m_pStudioHeader->numbones );
		tr.defOmnilight.flags |= CF_NOSHADOWS;
		GL_UberShaderForDlightStudio( &tr.defOmnilight, pmaterial, FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEWEIGHTS ) ? true : false, m_pStudioHeader->numbones );
		tr.defOmnilight.flags = 0;
		GL_UberShaderForDlightStudio( &tr.defOmnilight, pmaterial, FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEWEIGHTS ) ? true : false, m_pStudioHeader->numbones );
	}
}

//============================================================================================================
// TryReloadingAnimation: this function tries to hot-reload animation during rendering process,
// because all animation are purged on the map unload, but models and materials are not (if the same model
// is present on the next map). If this fails, animation is disabled whatsoever, and material uses default
// texture to indicate the error.
//============================================================================================================
void CStudioModelRenderer::TryReloadingAnimation( mstudiomaterial_t *mat )
{
	// find a free slot
	int f = 0;
	while( f < MAX_ANIMATIONS )
	{
		if( !tr.animation[f].Initialized() )
		{
			tr.animation[f].Init( mat->anim_starttex );
			if( tr.animation[f].Initialized() )
			{
				tr.materials[mat->gl_diffuse_id].animation_id = f;
				tr.animation[f].framerate = mat->anim_framerate;
			}

			break;
		}
		f++;
	}

	// check again
	const int anim_id = tr.materials[mat->gl_diffuse_id].animation_id;
	if( !tr.animation[anim_id].Initialized() )
	{
		// animation failed to load, probably missing texture
		// disable animation (so it won't try to load again)
		// and set error texture for this material
		tr.materials[mat->gl_diffuse_id].animation_id = -1;
		mat->gl_diffuse_id = tr.defaultTexture;
	}
}

void CStudioModelRenderer::FreeStudioMaterials( void )
{
	if( !m_pRenderModel->materials ) return;

	const mstudiomaterial_t *pmaterial = (mstudiomaterial_t *)m_pRenderModel->materials;

	// release textures for current model
	for( int i = 0; i < m_pStudioHeader->numtextures; i++, pmaterial++ )
	{
		if( pmaterial->pSource->index != pmaterial->gl_diffuse_id )
			FREE_TEXTURE( pmaterial->gl_diffuse_id );
	}

	Mem_Free( m_pRenderModel->materials );
	m_pRenderModel->materials = NULL;
}

void CStudioModelRenderer::DestroyAllModelInstances( void )
{
	word i = m_ModelInstances.Head();

	while( m_ModelInstances.IsValidIndex( i ) )
	{
		const word next = m_ModelInstances.Next( i );
		DestroyInstance( i );
		i = next;
	}

	m_DecalMaterial.RemoveAll();

	for( int j = 0; j < RENDER_GET_PARM( PARM_MAX_ENTITIES, 0 ); j++ )
	{
		cl_entity_t *ent = GET_ENTITY( j );
		if( ent ) ent->modelhandle = INVALID_HANDLE;
	}
}

/*
================
R_QSortStudioMeshes

Quick sort
================
*/
/*
void CStudioModelRenderer::QSortStudioMeshes( gl_studiomesh_t *meshes, int Li, int Ri )
{
	int lstack[QSORT_MAX_STACKDEPTH], rstack[QSORT_MAX_STACKDEPTH];
	int li, ri, stackdepth = 0, total = Ri + 1;
	gl_studiomesh_t median, tempbuf;
mark0:
	if( Ri - Li > 8 )
	{
		li = Li;
		ri = Ri;

		R_MeshCopy( meshes[(Li + Ri) >> 1], median );

		if( R_MeshCmp( meshes[Li], median ) )
		{
			if( R_MeshCmp( meshes[Ri], meshes[Li] ) )
				R_MeshCopy( meshes[Li], median );
		}
		else if( R_MeshCmp( median, meshes[Ri] ) )
		{
			R_MeshCopy( meshes[Ri], median );
		}

		do
		{
			while( R_MeshCmp( median, meshes[li] ) ) li++;
			while( R_MeshCmp( meshes[ri], median ) ) ri--;

			if( li <= ri )
			{
				R_MeshCopy( meshes[ri], tempbuf );
				R_MeshCopy( meshes[li], meshes[ri] );
				R_MeshCopy( tempbuf, meshes[li] );

				li++;
				ri--;
			}
		} while( li < ri );

		if( (Li < ri) && (stackdepth < QSORT_MAX_STACKDEPTH) )
		{
			lstack[stackdepth] = li;
			rstack[stackdepth] = Ri;
			stackdepth++;
			li = Li;
			Ri = ri;
			goto mark0;
		}

		if( li < Ri )
		{
			Li = li;
			goto mark0;
		}
	}

	if( stackdepth )
	{
		--stackdepth;
		Ri = ri = rstack[stackdepth];
		Li = li = lstack[stackdepth];
		goto mark0;
	}

	for( li = 1; li < total; li++ )
	{
		R_MeshCopy( meshes[li], tempbuf );
		ri = li - 1;

		while( (ri >= 0) && (R_MeshCmp( meshes[ri], tempbuf )) )
		{
			R_MeshCopy( meshes[ri], meshes[ri + 1] );
			ri--;
		}

		if( li != ri + 1 )
			R_MeshCopy( tempbuf, meshes[ri + 1] );
	}
}*/

/*
================
R_GetEntityRenderMode

check for texture flags
================
*/
int CStudioModelRenderer::GetEntityRenderMode( cl_entity_t *ent )
{
	return ent->curstate.rendermode;
	// diffusion - this isn't needed for me

	/*
	cl_entity_t *oldent = IEngineStudio.GetCurrentEntity();
	int		i, opaque, trans;
	mstudiotexture_t *ptexture;
	model_t *model;
	studiohdr_t *phdr;

	SET_CURRENT_ENTITY( ent );

	if( ent->player ) // check it for real playermodel
		model = IEngineStudio.SetupPlayerModel( ent->curstate.number - 1 );
	else if( ent->curstate.renderfx == kRenderFxDeadPlayer )
		model = IEngineStudio.SetupPlayerModel( ent->curstate.renderamt - 1 );
	else
		model = ent->model;

	SET_CURRENT_ENTITY( oldent );

	if( (phdr = (studiohdr_t *)IEngineStudio.Mod_Extradata( model )) == NULL )
	{
		if( R_ModelOpaque( ent->curstate.rendermode ) )
		{
			// forcing to choose right sorting type
			if( (model && model->type == mod_brush) && FBitSet( model->flags, MODEL_TRANSPARENT ) )
				return kRenderTransAlpha;
		}
		return ent->curstate.rendermode;
	}
	ptexture = (mstudiotexture_t *)((byte *)phdr + phdr->textureindex);

	for( opaque = trans = i = 0; i < phdr->numtextures; i++, ptexture++ )
	{
		// ignore chrome & additive it's just a specular-like effect
		if( FBitSet( ptexture->flags, STUDIO_NF_ADDITIVE ) && !FBitSet( ptexture->flags, STUDIO_NF_CHROME ) )
			trans++;
		else opaque++;
	}

	// if model is more additive than opaque
	if( trans > opaque )
		return kRenderTransAdd;
	return ent->curstate.rendermode;
	*/
}

/*
================
StudioExtractBbox

Extract bbox from current sequence
================
*/
int CStudioModelRenderer::StudioExtractBbox( cl_entity_t *e, studiohdr_t *phdr, int sequence, Vector &mins, Vector &maxs )
{
	if( !phdr || sequence < 0 || sequence >= phdr->numseq )
		return 0;

	mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)phdr + phdr->seqindex);
	mins = pseqdesc[sequence].bbmin;
	maxs = pseqdesc[sequence].bbmax;

	return 1;
}

/*
================
StudioComputeBBox

Compute a full bounding box for current sequence
================
*/
int CStudioModelRenderer::StudioComputeBBox( cl_entity_t *e )
{
	Vector scale = Vector( 1.0f, 1.0f, 1.0f );
	Vector angles, mins, maxs;

	if( FBitSet( m_pModelInstance->info_flags, MF_STATIC_BOUNDS ) )
	{
		// scissor (test)
		/*
		float x, y, w, h;
		if( R_ScissorForAABB( m_pModelInstance->absmin, m_pModelInstance->absmax, &x, &y, &w, &h ) )
		{
		//	ConPrintf( "%i %i %i %i\n", (int)x, (int)y, (int)w, (int)h );
			R_DrawScissorRectangle( x, y, w, h );
			if( w < 50 || h < 50 )
				return false;
		}*/
		return true; // bounds already computed
	}

	if( !StudioExtractBbox( e, m_pStudioHeader, e->curstate.sequence, mins, maxs ) )
		return false;

	// diffusion - added player check. This fixes the bounding box (r_drawentities 5)
	if( m_pModelInstance->m_bProceduralBones || e->player )
	{
		mins = e->curstate.mins;
		maxs = e->curstate.maxs;
	}

	// FIXME: some problems in studiomdl compiler?
	if( BoundsIsCleared( mins, maxs ) || BoundsIsNull( mins, maxs ) )
	{
		mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + e->curstate.sequence;
		if( !(m_pModelInstance->info_flags & MF_INVALID_BOUNDS) )
		{
			ALERT( at_aiconsole, "%s: sequence: %s has invalid bbox\n", RI->currentmodel->name, pseqdesc->label );
			m_pModelInstance->info_flags |= MF_INVALID_BOUNDS; // don't spam anymore
		}
		// some seqeunces can have invalid bbox size, so we need to start from default size
		AddPointToBounds( RI->currentmodel->mins, mins, maxs );
		AddPointToBounds( RI->currentmodel->maxs, mins, maxs );
	}

	// prevent to compute env_static bounds every frame
	if( FBitSet( e->curstate.iuser1, CF_STATIC_ENTITY ) )
		SetBits( m_pModelInstance->info_flags, MF_STATIC_BOUNDS );

	if( FBitSet( e->curstate.iuser1, CF_STATIC_ENTITY ) )
	{
		if( e->curstate.startpos != g_vecZero )
			scale = e->curstate.startpos;
	}
	else if( e->curstate.scale > 0.0f && e->curstate.scale <= MAX_STUDIO_SCALE )
	{
		// apply studiomodel scale (clamp scale to prevent too big sizes on some HL maps)
		scale = Vector( e->curstate.scale, e->curstate.scale, e->curstate.scale );
	}

	// rotate the bounding box
	angles = e->curstate.angles;

	// don't rotate player model, only aim
	if( e->player ) angles[PITCH] = 0;

	matrix3x4 transform = matrix3x4( g_vecZero, angles, scale );

	// rotate and scale bbox for env_static
	TransformAABB( transform, mins, maxs, mins, maxs );

	// compute abs box
	m_pModelInstance->absmin = mins + e->origin;
	m_pModelInstance->absmax = maxs + e->origin;
	m_pModelInstance->radius = RadiusFromBounds( mins, maxs );

	return true;
}

/*
====================
StudioPlayerBlend

====================
*/
void CStudioModelRenderer::StudioPlayerBlend( mstudioseqdesc_t *pseqdesc, int &pBlend, float &pPitch )
{
	pBlend = (pPitch * 3.0f);

	if( pBlend < pseqdesc->blendstart[0] )
	{
		pPitch -= pseqdesc->blendstart[0] / 3.0f;
		pBlend = 0;
	}
	else if( pBlend > pseqdesc->blendend[0] )
	{
		pPitch -= pseqdesc->blendend[0] / 3.0f;
		pBlend = 255;
	}
	else
	{
		if( pseqdesc->blendend[0] - pseqdesc->blendstart[0] < 0.1f ) // catch qc error
			pBlend = 127;
		else pBlend = 255 * (pBlend - pseqdesc->blendstart[0]) / (pseqdesc->blendend[0] - pseqdesc->blendstart[0]);

		pPitch = 0;
	}
}

void CStudioModelRenderer::AddBlendSequence( int oldseq, int newseq, float prevframe, bool gaitseq )
{
	mstudioseqdesc_t *poldseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + oldseq;
	mstudioseqdesc_t *pnewseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + newseq;

	// sequence has changed, hold the previous sequence info
	if( oldseq != newseq && !FBitSet( pnewseqdesc->flags, STUDIO_SNAP ) )
	{
		mstudioblendseq_t *pseqblending;

		// move current sequence into circular buffer
		m_pModelInstance->m_current_seqblend = (m_pModelInstance->m_current_seqblend + 1) & MASK_SEQBLENDS;

		pseqblending = &m_pModelInstance->m_seqblend[m_pModelInstance->m_current_seqblend];

		pseqblending->blendtime = tr.time;
		pseqblending->sequence = oldseq;
		float oldMaxFrame = m_boneSetup.LocalMaxFrame( oldseq );
		pseqblending->cycle = ( oldMaxFrame > 0.0f ) ? ( prevframe / oldMaxFrame ) : 0.0f;
		pseqblending->gaitseq = gaitseq;
		pseqblending->fadeout = Q_min( poldseqdesc->fadeouttime / 100.0f, pnewseqdesc->fadeintime / 100.0f );
		if( pseqblending->fadeout <= 0.0f )
			pseqblending->fadeout = 0.2f; // force to default
	}
}

float CStudioModelRenderer::CalcStairSmoothValue( float oldz, float newz, float smoothtime, float smoothvalue )
{
	if( oldz < newz )
		return bound( newz - tr.movevars->stepsize, oldz + smoothtime * smoothvalue, newz );
	if( oldz > newz )
		return bound( newz, oldz - smoothtime * smoothvalue, newz + tr.movevars->stepsize );
	return 0.0f;
}

int CStudioModelRenderer::StudioCheckLOD( void )
{
	mstudiobodyparts_t *m_pBodyPart;

	for( int i = 0; i < m_pStudioHeader->numbodyparts; i++ )
	{
		m_pBodyPart = (mstudiobodyparts_t *)((byte *)m_pStudioHeader + m_pStudioHeader->bodypartindex) + i;

		if( !Q_stricmp( m_pBodyPart->name, "studioLOD" ) )
			return m_pBodyPart->nummodels;
	}

	return 0; // no lod-levels for this model
}

/*
====================
StudioSetUpTransform

====================
*/
void CStudioModelRenderer::StudioSetUpTransform( void )
{
	bool disable_smooth = false;
	float step, smoothtime;

	if( !m_fShootDecal && m_pCurrentEntity->curstate.renderfx != kRenderFxDeadPlayer )
	{
		// calculate how much time has passed since the last V_CalcRefdef
		smoothtime = bound( 0.0f, tr.time - m_pModelInstance->lerp.stairtime, 0.1f );
		m_pModelInstance->lerp.stairtime = tr.time;

		if( m_pCurrentEntity->curstate.onground == -1 || FBitSet( m_pCurrentEntity->curstate.effects, EF_NOINTERP ) )
			disable_smooth = true;

		if( m_pCurrentEntity->curstate.movetype != MOVETYPE_STEP && m_pCurrentEntity->curstate.movetype != MOVETYPE_WALK )
			disable_smooth = true;

		if( !FBitSet( m_pModelInstance->info_flags, MF_INIT_SMOOTHSTAIRS ) )
		{
			SetBits( m_pModelInstance->info_flags, MF_INIT_SMOOTHSTAIRS );
			disable_smooth = true;
		}

		if( disable_smooth )
			m_pModelInstance->lerp.stairoldz = m_pCurrentEntity->origin[2];
		else
		{
			step = CalcStairSmoothValue( m_pModelInstance->lerp.stairoldz, m_pCurrentEntity->origin[2], smoothtime, STAIR_INTERP_TIME );
			if( step ) m_pModelInstance->lerp.stairoldz = m_pCurrentEntity->origin[2] = step;
		}
	}

	if( m_pCurrentEntity->curstate.effects & EF_ROTATING )
		FuncRotatingClient( m_pCurrentEntity );

	Vector origin = m_pCurrentEntity->curstate.origin;
	Vector angles = m_pCurrentEntity->curstate.angles;
	if( m_fDrawViewModel || m_fShootDecal )
	{
		origin = m_pCurrentEntity->origin;
		angles = m_pCurrentEntity->angles;
	}
	else if( m_pCurrentEntity->player )
	{
		// can't use curstate for origin because camera falls behind in spectate
		origin = m_pCurrentEntity->origin;
	}
	else if( tr.pDrone && m_pCurrentEntity == tr.pDrone && GET_ENTITY( RI->viewentity ) == tr.pDrone )
	{
		// diffusion - do not rotate drone pitch when in first person
		angles[PITCH] = 0;
	}

	Vector scale = Vector( 1.0f, 1.0f, 1.0f );

	if( CVAR_TO_BOOL( m_pCvarLod ) )
	{
		const float lodDist = (origin - RI->vieworg).Length() * tr.lodScale;
		const float radius = Q_max( m_pModelInstance->radius, 1.0f ); // to avoid division by zero
		int lodnum = (int)(lodDist / radius);
		const int numLods = m_pModelInstance->numlods;

		if( CVAR_TO_BOOL( m_pCvarLodScale ) )
			lodnum = (int)((float)lodnum / fabsf( m_pCvarLodScale->value ));
		if( CVAR_TO_BOOL( m_pCvarLodBias ) )
			lodnum += (int)fabs( m_pCvarLodBias->value );

		// apply lodnum to model
		if( numLods > 0 )
		{
			// set derived LOD
			m_pCurrentEntity->curstate.body = Q_min( lodnum, numLods - 1 );
		}
	}

	if( m_pPlayerInfo )
	{
		int m_iGaitSequence = 0;
		int iBlend = 0;
		mstudioseqdesc_t *pseqdesc;

		if( m_pCurrentEntity->curstate.renderfx != kRenderFxDeadPlayer )
			m_iGaitSequence = IEngineStudio.GetPlayerState( iPlayerIndex )->gaitsequence;

		if( m_iGaitSequence )
		{
			pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pCurrentEntity->curstate.sequence;
			// calc blend (FIXME: move to the server) // diffusion - I have moved it, I guess. What now? :) (animating.cpp)
		//	StudioPlayerBlend( pseqdesc, iBlend, angles[PITCH] );
		//	m_pCurrentEntity->curstate.blending[0] = iBlend;
		//	m_pCurrentEntity->latched.prevblending[0] = iBlend;
			m_pPlayerInfo->gaitsequence = m_iGaitSequence;
		}
		else
			m_pPlayerInfo->gaitsequence = 0;

		// don't rotate clients, only aim
		angles[PITCH] = 0.0f;

		if( m_pPlayerInfo->gaitsequence != m_pModelInstance->lerp.gaitsequence )
		{
			AddBlendSequence( m_pModelInstance->lerp.gaitsequence, m_pPlayerInfo->gaitsequence, m_pModelInstance->lerp.gaitframe, true );
			//	m_pModelInstance->lerp.gaitsequence = m_pPlayerInfo->gaitsequence; // moved down below
		}

		m_pModelInstance->lerp.gaitframe = m_pPlayerInfo->gaitframe;
	}

	if( FBitSet( m_pCurrentEntity->curstate.effects, EF_NOINTERP ) || (tr.realframecount - m_pModelInstance->cached_frame) > 1 )
	{
		m_pModelInstance->lerp.sequence = m_pCurrentEntity->curstate.sequence;
	}
	else if( m_pCurrentEntity->curstate.sequence != m_pModelInstance->lerp.sequence )
	{
		// diffusion - added this condition to try and fix gait blending...
		if( !m_pPlayerInfo || (m_pModelInstance->lerp.gaitsequence == 0) )
			AddBlendSequence( m_pModelInstance->lerp.sequence, m_pCurrentEntity->curstate.sequence, m_pModelInstance->lerp.frame );
		m_pModelInstance->lerp.sequence = m_pCurrentEntity->curstate.sequence;
	}

	if( m_pPlayerInfo && (m_pPlayerInfo->gaitsequence != m_pModelInstance->lerp.gaitsequence) ) // diffusionTTTTEST
		m_pModelInstance->lerp.gaitsequence = m_pPlayerInfo->gaitsequence;

	// store prevseqblending manually, engine doesn't do it
	m_pCurrentEntity->latched.prevseqblending[0] = m_pCurrentEntity->curstate.blending[0];
	m_pCurrentEntity->latched.prevseqblending[1] = m_pCurrentEntity->curstate.blending[1];

	// don't blend sequences for a dead player or a viewmodel
	// diffusion - allow viewmodel if needed
	if( (m_fDrawViewModel && (cl_viewmodelblend->value == 0)) || m_pCurrentEntity->curstate.renderfx == kRenderFxDeadPlayer )
		memset( &m_pModelInstance->m_seqblend, 0, sizeof( m_pModelInstance->m_seqblend ) );

	if( m_pCurrentEntity->curstate.startpos != g_vecZero )
		scale = m_pCurrentEntity->curstate.startpos;
	else if( m_pCurrentEntity->curstate.scale > 0.0f && m_pCurrentEntity->curstate.scale <= MAX_STUDIO_SCALE )
	{
		// apply studiomodel scale (clamp scale to prevent too big sizes on some HL maps)
		scale = Vector( m_pCurrentEntity->curstate.scale, m_pCurrentEntity->curstate.scale, m_pCurrentEntity->curstate.scale );
	}

	// build the rotation matrix
	m_pModelInstance->m_protationmatrix = matrix3x4( origin, angles, scale );

	// light matrix is needed for lights, because dynlights are set up in local space of the model
	m_pModelInstance->m_plightmatrix = matrix3x4( origin, angles, Vector( 1.0f / scale.x, 1.0f / scale.y, 1.0f / scale.z ) );

	if( m_pCurrentEntity == GET_VIEWMODEL() && CVAR_TO_BOOL( m_pCvarHand ) )
	{
		// inverse the right vector
		m_pModelInstance->m_protationmatrix.SetRight( -m_pModelInstance->m_protationmatrix.GetRight() );
	}

	StudioFxTransform( m_pCurrentEntity, m_pModelInstance->m_protationmatrix );
}

/*
====================
StudioEstimateFrame

====================
*/
float CStudioModelRenderer::StudioEstimateFrame( mstudioseqdesc_t *pseqdesc )
{
	double dfdt = 0, f = 0;

	if( m_fDoInterp && tr.time >= m_pCurrentEntity->curstate.animtime )
		dfdt = (tr.time - m_pCurrentEntity->curstate.animtime) * m_pCurrentEntity->curstate.framerate * pseqdesc->fps;

	if( pseqdesc->numframes > 1 )
		f = (m_pCurrentEntity->curstate.frame * (pseqdesc->numframes - 1)) / 256.0;

	f += dfdt;

	if( pseqdesc->flags & STUDIO_LOOPING )
	{
		if( pseqdesc->numframes > 1 )
			f -= (int)(f / (pseqdesc->numframes - 1)) * (pseqdesc->numframes - 1);

		if( f < 0.0 )
			f += (pseqdesc->numframes - 1);
	}
	else
	{
		if( f >= pseqdesc->numframes - 1.001 )
			f = pseqdesc->numframes - 1.001;

		if( f < 0.0 )
			f = 0.0;
	}

	return f;
}

/*
====================
StudioEstimateFrame

====================
*/

float CStudioModelRenderer::StudioEstimateGaitFrame( mstudioseqdesc_t *pseqdesc )
{
	double dfdt = 0, f = 0;

	if( m_fDoInterp && tr.time >= m_pCurrentEntity->curstate.animtime )
		dfdt = (tr.time - m_pCurrentEntity->curstate.animtime) / 0.1f;

	if( pseqdesc->numframes > 1 )
		f = m_pCurrentEntity->curstate.fuser1;

	f += dfdt;

	if( pseqdesc->flags & STUDIO_LOOPING )
	{
		if( pseqdesc->numframes > 1 )
			f -= (int)(f / (pseqdesc->numframes - 1)) * (pseqdesc->numframes - 1);

		if( f < 0.0 )
			f += (pseqdesc->numframes - 1);
	}
	else
	{
		if( f >= pseqdesc->numframes - 1.001 )
			f = pseqdesc->numframes - 1.001;

		if( f < 0.0 )
			f = 0.0;
	}

	return f;
}
/*
float CStudioModelRenderer :: StudioEstimateGaitFrame( mstudioseqdesc_t *pseqdesc )
{
	double f;
	cl_entity_t *e = RI->currententity;
	int numframes = m_boneSetup.LocalMaxFrame( e->curstate.gaitsequence );
	float t = StudioEstimateInterpolant();
	float currGaitFrame = e->curstate.fuser1;
	float &lastGaitFrame = m_pModelInstance->lerp.lastgaitframe;
	float &prevGaitFrame = m_pModelInstance->lerp.prevgaitframe;

	if (numframes > 1)
	{
		if (fabsf(currGaitFrame - lastGaitFrame) > 0.001) {
			prevGaitFrame = lastGaitFrame;
		}

		float normCurrFrame = currGaitFrame / (float)numframes;
		float normPrevFrame = prevGaitFrame / (float)numframes;
		f = LoopingLerp(t, normPrevFrame, normCurrFrame) * numframes;
		lastGaitFrame = currGaitFrame;
	}
	else {
		f = 0.0;
	}

	if( pseqdesc->flags & STUDIO_LOOPING )
	{
		if( numframes > 1 )
		{
			f -= (int)(f / numframes) * numframes;
		}

		if( f < 0.0 )
		{
			f += numframes;
		}
	}
	else
	{
		if( f >= numframes - 1.001 )
		{
			f = numframes - 1.001;
		}

		if( f < 0.0 )
		{
			f = 0.0;
		}
	}

	return f;
}*/

/*
====================
StudioEstimateInterpolant

====================
*/
/*
float CStudioModelRenderer::StudioEstimateInterpolant( void )
{
	float dadt = 1.0;

	if( m_fDoInterp && (m_pCurrentEntity->curstate.animtime >= m_pCurrentEntity->latched.prevanimtime + 0.01f) )
	{
		dadt = (tr.time - m_pCurrentEntity->curstate.animtime) / 0.1f;

		if( dadt > 2.0f )
			dadt = 2.0f;
	}

	return dadt;
}*/

float CStudioModelRenderer::StudioEstimateInterpolant( float *dadt_blend )
{
	const cl_entity_t *e = RI->currententity;
	double interval = bound( 0.0001f, g_fFrametime, 1.0f );	// monster think interval
	float dadt = 1.0f;
	*dadt_blend = 1.0f;

	if( e->player )
	{
		float updateRate = Q_atof( gEngfuncs.PlayerInfo_ValueForKey( e->index, "cl_updaterate" ) );
		if( updateRate > 0.0f )
			interval = 1.0f / updateRate;

		if( gEngfuncs.GetMaxClients() == 1 || updateRate < 1.0f ) {
			interval = 1.0f; // in listen server entity state update happens every frame
		}
	}

	if( !m_fShootDecal && (e->curstate.animtime >= e->latched.prevanimtime + 0.01f) )
	{
		dadt = (tr.time - e->curstate.animtime) / interval;
		dadt = bound( 0.0f, dadt, 1.0f );

		*dadt_blend = (tr.time - e->curstate.animtime) / 0.1;
		*dadt_blend = bound( 0.0f, *dadt_blend, 1.0f );
	}

	return dadt;
}

/*
====================
StudioInterpolatePoseParams

====================
*/
void CStudioModelRenderer::StudioInterpolatePoseParams( cl_entity_t *e, float dadt )
{
	// diffusionposeparameters - disable
//	if( !m_boneSetup.CountPoseParameters() )
//	{
		// interpolate blends
//	m_pModelInstance->m_poseparameter[0] = (e->curstate.blending[0] * dadt + e->latched.prevblending[0] * (1.0f - dadt)) / 255.0f;
//	m_pModelInstance->m_poseparameter[1] = (e->curstate.blending[1] * dadt + e->latched.prevblending[1] * (1.0f - dadt)) / 255.0f;
	for( int i = 0; i < 2; i++ )
	{
		const int cur = e->curstate.blending[i];
		const int prev = e->latched.prevblending[i];
		float v;
		
		if( abs( cur - prev ) <= 1 )
			v = (float)cur;
		else
			v = cur * dadt + prev * (1.0f - dadt);

		m_pModelInstance->m_poseparameter[i] = v / 255.0f;
	}
	/*	}
		else
		{
			m_pModelInstance->m_poseparameter[0] = (e->curstate.vuser1[0] * dadt + e->prevstate.vuser1[0] * (1.0f - dadt));
			m_pModelInstance->m_poseparameter[1] = (e->curstate.vuser1[1] * dadt + e->prevstate.vuser1[1] * (1.0f - dadt));
			m_pModelInstance->m_poseparameter[2] = (e->curstate.vuser1[2] * dadt + e->prevstate.vuser1[2] * (1.0f - dadt));

			m_pModelInstance->m_poseparameter[3] = (e->curstate.vuser2[0] * dadt + e->prevstate.vuser2[0] * (1.0f - dadt));
			m_pModelInstance->m_poseparameter[4] = (e->curstate.vuser2[1] * dadt + e->prevstate.vuser2[1] * (1.0f - dadt));
			m_pModelInstance->m_poseparameter[5] = (e->curstate.vuser2[2] * dadt + e->prevstate.vuser2[2] * (1.0f - dadt));

			m_pModelInstance->m_poseparameter[6] = (e->curstate.vuser3[0] * dadt + e->prevstate.vuser3[0] * (1.0f - dadt));
			m_pModelInstance->m_poseparameter[7] = (e->curstate.vuser3[1] * dadt + e->prevstate.vuser3[1] * (1.0f - dadt));
			m_pModelInstance->m_poseparameter[8] = (e->curstate.vuser3[2] * dadt + e->prevstate.vuser3[2] * (1.0f - dadt));

			m_pModelInstance->m_poseparameter[9] = (e->curstate.vuser4[0] * dadt + e->prevstate.vuser4[0] * (1.0f - dadt));
			m_pModelInstance->m_poseparameter[10] = (e->curstate.vuser4[1] * dadt + e->prevstate.vuser4[1] * (1.0f - dadt));
			m_pModelInstance->m_poseparameter[11] = (e->curstate.vuser4[2] * dadt + e->prevstate.vuser4[2] * (1.0f - dadt));
		}*/
}

/*
====================
StudioInterpolateBlends

====================
*/
void CStudioModelRenderer::StudioInterpolateControllers( cl_entity_t *e, float dadt )
{
	mstudiobonecontroller_t *pbonecontroller = (mstudiobonecontroller_t *)((byte *)m_pStudioHeader + m_pStudioHeader->bonecontrollerindex);

	// FIXME !!!! (do not interpolate for now in singleplayer)
	// the reason: controllers are being reset when sequence changes
	if( m_pPlayerInfo ) dadt = 1.0f;

	// interpolate controllers
	for( int j = 0; j < m_pStudioHeader->numbonecontrollers; j++ )
	{
		int i = pbonecontroller[j].index;
		float value;

		if( i < 0 || i > 3 )
			continue;

		if( i <= 3 )
		{
			// check for 360% wrapping
			if( FBitSet( pbonecontroller[j].type, STUDIO_RLOOP ) )
			{
				const int cur = e->curstate.controller[i];
				const int prev = e->latched.prevcontroller[i];

				// slot is i, not j. j is the bonecontroller loop index.
				if( abs( cur - prev ) > 128 )
				{
					const int a = (cur + 128) & 255;
					const int b = (prev + 128) & 255;
					value = (a * dadt) + (b * (1.0f - dadt)) - 128.0f;
					if( value < 0.0f ) value += 256.0f;
				}
				else
				{
					value = ((e->curstate.controller[i] * dadt + (e->latched.prevcontroller[i]) * (1.0f - dadt)));
				}
			}
			else
			{
				value = (e->curstate.controller[i] * dadt + e->latched.prevcontroller[i] * (1.0 - dadt));
			}

			if( value < 0.0f )
				value += 256.0f;
			else if( value >= 256.0f )
				value -= 256.0f;

			m_pModelInstance->m_controller[i] = bound( 0, Q_rint( value ), 255 );
		}
	}
}

/*
====================
StudioGetAnim

====================
*/
mstudioanim_t *CStudioModelRenderer::StudioGetAnim( model_t *m_pSubModel, mstudioseqdesc_t *pseqdesc )
{
	mstudioseqgroup_t *pseqgroup;
	cache_user_t *paSequences;

	pseqgroup = (mstudioseqgroup_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqgroupindex) + pseqdesc->seqgroup;

	if( pseqdesc->seqgroup == 0 )
		return (mstudioanim_t *)((byte *)m_pStudioHeader + pseqgroup->data + pseqdesc->animindex);

	paSequences = (cache_user_t *)m_pSubModel->submodels;

	if( paSequences == NULL )
	{
		paSequences = (cache_user_t *)IEngineStudio.Mem_Calloc( MAXSTUDIOGROUPS, sizeof( cache_user_t ) );
		m_pSubModel->submodels = (dmodel_t *)paSequences;
	}

	// check for already loaded
	if( !IEngineStudio.Cache_Check( (struct cache_user_s *)&(paSequences[pseqdesc->seqgroup]) ) )
	{
		char filepath[128], modelpath[128], modelname[64];

		COM_FileBase( m_pSubModel->name, modelname );
		COM_ExtractFilePath( m_pSubModel->name, modelpath );

		// NOTE: here we build real sub-animation filename because stupid user may rename model without recompile
		Q_snprintf( filepath, sizeof( filepath ), "%s/%s%i%i.mdl", modelpath, modelname, pseqdesc->seqgroup / 10, pseqdesc->seqgroup % 10 );

		ALERT( at_console, "loading: %s\n", filepath );
		IEngineStudio.LoadCacheFile( filepath, (struct cache_user_s *)&paSequences[pseqdesc->seqgroup] );
	}

	return (mstudioanim_t *)((byte *)paSequences[pseqdesc->seqgroup].data + pseqdesc->animindex);
}

/*
====================
Studio_FxTransform

====================
*/
void CStudioModelRenderer::StudioFxTransform( cl_entity_t *ent, matrix3x4 &transform )
{
	switch( ent->curstate.renderfx )
	{
	case kRenderFxDistort:
	case kRenderFxHologram:
		if( RANDOM_LONG( 0, 49 ) == 0 )
		{
			// choose between x & z
			switch( RANDOM_LONG( 0, 1 ) )
			{
			case 0:
				transform.SetForward( transform.GetForward() * RANDOM_FLOAT( 1.0f, 1.484f ) );
				break;
			case 1:
				transform.SetUp( transform.GetUp() * RANDOM_FLOAT( 1.0f, 1.484f ) );
				break;
			}
		}
		else if( RANDOM_LONG( 0, 49 ) == 0 )
		{
			transform[3][RANDOM_LONG( 0, 2 )] += RANDOM_FLOAT( -10.0f, 10.0f );
		}
		break;
	case kRenderFxExplode:
	{
		float scale = 1.0f + (tr.time - ent->curstate.animtime) * 10.0f;
		if( scale > 2 ) scale = 2; // don't blow up more than 200%
		transform.SetRight( transform.GetRight() * scale );
	}
	break;
	}
}

void CStudioModelRenderer::BlendSequence( Vector pos[], Vector4D q[], mstudioblendseq_t *pseqblend )
{
	CIKContext *pIK = NULL;

	// to prevent division by zero
	if( pseqblend->fadeout <= 0.0f )
		pseqblend->fadeout = 0.2f;

	if( m_boneSetup.GetNumIKChains() )
		pIK = &m_pModelInstance->m_ik;

	if( pseqblend->blendtime && (pseqblend->blendtime + pseqblend->fadeout > tr.time) && (pseqblend->sequence < m_pStudioHeader->numseq) )
	{
		float	s = 1.0f - (tr.time - pseqblend->blendtime) / pseqblend->fadeout;

		if( s > 0 && s <= 1.0 )
		{
			// do a nice spline curve
			s = 3.0f * s * s - 2.0f * s * s * s;
		}
		else if( s > 1.0f )
		{
			// Shouldn't happen, but maybe curtime is behind animtime?
			s = 1.0f;
		}

		if( pseqblend->gaitseq )
		{
			mstudiobone_t *pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);
			float m_flGaitBoneWeights[MAXSTUDIOBONES];
			bool copy = true;

			for( int i = 0; i < m_pStudioHeader->numbones; i++ )
			{
				if( !Q_strcmp( pbones[i].name, "Bip01 Spine" ) )
					copy = false;
				else if( pbones[i].parent >= 0 && !Q_strcmp( pbones[pbones[i].parent].name, "Bip01 Pelvis" ) )
					copy = true;
				m_flGaitBoneWeights[i] = (copy) ? 1.0f : 0.0f;
			}

			m_boneSetup.SetBoneWeights( m_flGaitBoneWeights ); // install weightlist for gait sequence
		}

		m_boneSetup.AccumulatePose( pIK, pos, q, pseqblend->sequence, pseqblend->cycle, s );
		m_boneSetup.SetBoneWeights( NULL ); // back to default rules
	}
}

//-----------------------------------------------------------------------------
// Purpose: update latched IK contacts if they're in a moving reference frame.
//-----------------------------------------------------------------------------
void CStudioModelRenderer::UpdateIKLocks( CIKContext *pIK )
{
	if( !pIK ) return;

	int targetCount = pIK->m_target.Count();

	if( targetCount == 0 )
		return;

	for( int i = 0; i < targetCount; i++ )
	{
		CIKTarget *pTarget = &pIK->m_target[i];

		if( !pTarget->IsActive() )
			continue;

		if( pTarget->GetOwner() != -1 )
		{
			cl_entity_t *pOwner = GET_ENTITY( pTarget->GetOwner() );

			if( pOwner != NULL )
			{
				pTarget->UpdateOwner( pOwner->index, pOwner->origin, pOwner->angles );
			}
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: Find the ground or external attachment points needed by IK rules
//-----------------------------------------------------------------------------
void CStudioModelRenderer::CalculateIKLocks( CIKContext *pIK )
{
	if( !pIK ) return;

	int targetCount = pIK->m_target.Count();

	if( targetCount == 0 )
		return;

	// FIXME: trace based on gravity or trace based on angles?
	Vector up;
	AngleVectors( m_pCurrentEntity->angles, NULL, NULL, (float *)&up );

	// FIXME: check number of slots?
	float minHeight = FLT_MAX;
	float maxHeight = -FLT_MAX;

	for( int i = 0, j = 0; i < targetCount; i++ )
	{
		pmtrace_t *trace;
		CIKTarget *pTarget = &pIK->m_target[i];
		float flDist = pTarget->est.radius;

		if( !pTarget->IsActive() )
			continue;

		switch( pTarget->type )
		{
		case IK_GROUND:
		{
			Vector estGround;
			Vector p1, p2;

			// adjust ground to original ground position
			estGround = (pTarget->est.pos - m_pCurrentEntity->origin);
			estGround = estGround - (estGround * up) * up;
			estGround = m_pCurrentEntity->origin + estGround + pTarget->est.floor * up;

			p1 = estGround + up * pTarget->est.height;
			p2 = estGround - up * pTarget->est.height;
			float r = Q_max( pTarget->est.radius, 1 );

			Vector mins = Vector( -r, -r, 0.0f );
			Vector maxs = Vector( r, r, r * 2.0f );

			// don't IK to other characters
			gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
			gEngfuncs.pEventAPI->EV_PushTraceBounds( 2, mins, maxs );
			trace = gEngfuncs.pEventAPI->EV_VisTraceLine( p1, p2, PM_STUDIO_IGNORE );
			physent_t *ve = gEngfuncs.pEventAPI->EV_GetVisent( trace->ent );
			cl_entity_t *m_pGround = (ve) ? GET_ENTITY( ve->info ) : NULL;
			gEngfuncs.pEventAPI->EV_PopTraceBounds();

			if( m_pGround != NULL && m_pGround->curstate.movetype == MOVETYPE_PUSH )
			{
				pTarget->SetOwner( m_pGround->index, m_pGround->origin, m_pGround->angles );
			}
			else
			{
				pTarget->ClearOwner();
			}

			if( trace->startsolid )
			{
				// trace from back towards hip
				Vector tmp = (estGround - pTarget->trace.closest).Normalize();

				p1 = estGround - tmp * pTarget->est.height;
				p2 = estGround;
				mins = Vector( -r, -r, 0.0f );
				maxs = Vector( r, r, 1.0f );

				gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
				gEngfuncs.pEventAPI->EV_PushTraceBounds( 2, mins, maxs );
				trace = gEngfuncs.pEventAPI->EV_VisTraceLine( p1, p2, PM_STUDIO_IGNORE );
				ve = gEngfuncs.pEventAPI->EV_GetVisent( trace->ent );
				m_pGround = (ve) ? GET_ENTITY( ve->info ) : NULL;
				gEngfuncs.pEventAPI->EV_PopTraceBounds();

				if( !trace->startsolid )
				{
					p1 = trace->endpos;
					p2 = p1 - up * pTarget->est.height;

					gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
					trace = gEngfuncs.pEventAPI->EV_VisTraceLine( p1, p2, PM_STUDIO_IGNORE );
					ve = gEngfuncs.pEventAPI->EV_GetVisent( trace->ent );
					m_pGround = (ve) ? GET_ENTITY( ve->info ) : NULL;
				}
			}

			if( !trace->startsolid )
			{
				if( m_pGround == GET_ENTITY( 0 ) )
				{
					// clamp normal to 33 degrees
					const float limit = 0.832;
					float dot = DotProduct( trace->plane.normal, up );

					if( dot < limit )
					{
						ASSERT( dot >= 0 );
						// subtract out up component
						Vector diff = trace->plane.normal - up * dot;
						// scale remainder such that it and the up vector are a unit vector
						float d = sqrt( (1.0f - limit * limit) / DotProduct( diff, diff ) );
						trace->plane.normal = up * limit + d * diff;
					}

					// FIXME: this is wrong with respect to contact position and actual ankle offset
					pTarget->SetPosWithNormalOffset( trace->endpos, trace->plane.normal );
					pTarget->SetNormal( trace->plane.normal );
					pTarget->SetOnWorld( true );

					// only do this on forward tracking or commited IK ground rules
					if( pTarget->est.release < 0.1f )
					{
						// keep track of ground height
						float offset = DotProduct( pTarget->est.pos, up );

						if( minHeight > offset )
							minHeight = offset;
						if( maxHeight < offset )
							maxHeight = offset;
					}
					// FIXME: if we don't drop legs, running down hills looks horrible
					/*
					if (DotProduct( pTarget->est.pos, up ) < DotProduct( estGround, up ))
					{
						pTarget->est.pos = estGround;
					}
					*/
				}
				else if( m_pGround != NULL )
				{
					pTarget->SetPos( trace->endpos );
					pTarget->SetAngles( m_pCurrentEntity->angles );

					// only do this on forward tracking or commited IK ground rules
					if( pTarget->est.release < 0.1f )
					{
						float offset = DotProduct( pTarget->est.pos, up );

						if( minHeight > offset )
							minHeight = offset;

						if( maxHeight < offset )
							maxHeight = offset;
					}
					// FIXME: if we don't drop legs, running down hills looks horrible
					/*
					if (DotProduct( pTarget->est.pos, up ) < DotProduct( estGround, up ))
					{
						pTarget->est.pos = estGround;
					}
					*/
				}
				else
				{
					pTarget->IKFailed();
				}
			}
			else
			{
				if( m_pGround != GET_ENTITY( 0 ) )
				{
					pTarget->IKFailed();
				}
				else
				{
					pTarget->SetPos( trace->endpos );
					pTarget->SetAngles( m_pCurrentEntity->angles );
					pTarget->SetOnWorld( true );
				}
			}
		}
		break;
		case IK_ATTACHMENT:
			flDist = pTarget->est.radius;
			for( j = 1; j < RENDER_GET_PARM( PARM_MAX_ENTITIES, 0 ); j++ )
			{
				cl_entity_t *m_pEntity = GET_ENTITY( j );
				float flRadius = 4096.0f; // (64.0f * 64.0f)

				if( !m_pEntity || m_pEntity->modelhandle == INVALID_HANDLE )
					continue;	// not a studiomodel or not in PVS

				ModelInstance_t *inst = &m_ModelInstances[m_pEntity->modelhandle];
				float distSquared = 0.0f, eorg;

				for( int k = 0; k < 3 && distSquared <= flRadius; k++ )
				{
					if( pTarget->est.pos[k] < inst->absmin[k] )
						eorg = pTarget->est.pos[k] - inst->absmin[k];
					else if( pTarget->est.pos[k] > inst->absmax[k] )
						eorg = pTarget->est.pos[k] - inst->absmax[k];
					else eorg = 0.0f;

					distSquared += eorg * eorg;
				}

				if( distSquared >= flRadius )
					continue;	// not in radius

				// Extract the bone index from the name
				if( pTarget->offset.attachmentIndex >= inst->numattachments )
					continue;

				// FIXME: how to validate a index?
				Vector origin = inst->attachment[pTarget->offset.attachmentIndex].origin;
				Vector angles = inst->attachment[pTarget->offset.attachmentIndex].angles;
				float d = (pTarget->est.pos - origin).Length();

				if( d >= flDist )
					continue;
				flDist = d;
				pTarget->SetPos( origin );
				pTarget->SetAngles( angles );
			}

			if( flDist >= pTarget->est.radius )
			{
				// no solution, disable ik rule
				pTarget->IKFailed();
			}
			break;
		}
	}
}

void CStudioModelRenderer::StudioSetBonesExternal( const cl_entity_t *ent, const Vector pos[], const Radian ang[], float flTime, const Vector &anchor )
{
	m_pCurrentEntity = (cl_entity_t *)ent;
	m_pRenderModel = ent->model;

	if( m_pRenderModel == NULL )
		return;

	// setup global pointers
	m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel );

	// aliasmodel instead of studio?
	if( m_pStudioHeader == NULL )
		return;

	if( m_pCurrentEntity->modelhandle == INVALID_HANDLE )
		return; // out of memory ?

	m_pModelInstance = &m_ModelInstances[m_pCurrentEntity->modelhandle];

	if( !m_pModelInstance->m_bProceduralBones )
	{
		m_pModelInstance->m_procNewest = 0;
		m_pModelInstance->m_procCount = 0;
	}

	// snapshots go into a small ring buffer the renderer interpolates across
	ProcBonesSnapshot_t *pSnapshot;

	if( flTime <= 0.0f )
	{
		// untimestamped update (env_rope and other legacy senders): keep a single snapshot that is rendered as-is
		m_pModelInstance->m_procNewest = 0;
		m_pModelInstance->m_procCount = 1;
		m_pModelInstance->m_procTimeOffset = 0.0f;
		pSnapshot = &m_pModelInstance->m_procSnapshots[0];
		pSnapshot->time = tr.time;
		pSnapshot->anchor = ent->curstate.origin;
	}
	else if( m_pModelInstance->m_procCount > 0 && flTime <= m_pModelInstance->m_procSnapshots[m_pModelInstance->m_procNewest].time )
	{
		// duplicate or stale timestamp: overwrite the newest snapshot instead of advancing
		pSnapshot = &m_pModelInstance->m_procSnapshots[m_pModelInstance->m_procNewest];
		pSnapshot->time = flTime;
		pSnapshot->anchor = anchor;
	}
	else
	{
		if( m_pModelInstance->m_procCount > 0 )
		{
			m_pModelInstance->m_procNewest = ( m_pModelInstance->m_procNewest + 1 ) % PROC_BONE_SNAPSHOTS;
		}
		if( m_pModelInstance->m_procCount < PROC_BONE_SNAPSHOTS )
		{
			m_pModelInstance->m_procCount++;
		}
		pSnapshot = &m_pModelInstance->m_procSnapshots[m_pModelInstance->m_procNewest];
		pSnapshot->time = flTime;
		pSnapshot->anchor = anchor;
	}

	for( int i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		pSnapshot->angles[i] = ang[i];
		pSnapshot->origin[i] = pos[i];
	}

	// measure the offset between client time and sender timestamps, snap down fast, drift up slowly
	if( flTime > 0.0f )
	{
		float offset = tr.time - flTime;
		float current = m_pModelInstance->m_procTimeOffset;

		if( m_pModelInstance->m_procCount <= 1 || offset < current || offset - current > 1.0f )
		{
			m_pModelInstance->m_procTimeOffset = offset;
		}
		else { m_pModelInstance->m_procTimeOffset = Q_min( current + 0.002f, offset ); }
	}

	m_pModelInstance->m_flLastBoneUpdate = tr.time + 3.0f;
	m_pModelInstance->m_bProceduralBones = true;
}

void CStudioModelRenderer::StudioCalcBonesProcedural( Vector pos[], Vector4D q[] )
{
	if( !m_pModelInstance->m_bProceduralBones || m_pModelInstance->m_procCount < 1 )
	{
		return;
	}

	ProcBonesSnapshot_t *snapshots = m_pModelInstance->m_procSnapshots;
	int newest = m_pModelInstance->m_procNewest;
	int count = m_pModelInstance->m_procCount;

	// render on a delayed timeline (ex_interp style) to hide packet jitter
	float delay = m_pCvarRagdollInterp->value;
	if( delay > 0.5f ) { delay = 0.1f; } // legacy on/off values fall back to the default delay

	const ProcBonesSnapshot_t *from = &snapshots[newest];
	const ProcBonesSnapshot_t *to = from;
	float frac = 1.0f;

	float renderTime = tr.time - m_pModelInstance->m_procTimeOffset - delay;

	if( delay > 0.0f && count > 1 )
	{
		if( renderTime < from->time )
		{
			// walk back through the buffer to the pair of snapshots bracketing the render time
			for( int k = 1; k < count; k++ )
			{
				to = from;
				from = &snapshots[( newest - k + PROC_BONE_SNAPSHOTS ) % PROC_BONE_SNAPSHOTS];

				if( renderTime >= from->time )
				{
					break;
				}
			}

			if( renderTime <= from->time )
			{
				frac = 0.0f; // older than the whole buffer: clamp to the oldest snapshot
			}
			else if( to->time - from->time > 0.0001f )
			{
				frac = bound( 0.0f, ( renderTime - from->time ) / ( to->time - from->time ), 1.0f );
			}
			else { frac = 1.0f; }
		}
	}

	// bones are relative to the origin at send time, shift the root bones by the anchor difference
	Vector anchorRender;
	if( from == to || frac >= 1.0f )
	{
		anchorRender = to->anchor;
	}
	else if( frac <= 0.0f )
	{
		anchorRender = from->anchor;
	}
	else { anchorRender = from->anchor * ( 1.0f - frac ) + to->anchor * frac; }

	Vector rootShift = m_pModelInstance->m_protationmatrix.VectorIRotate( anchorRender - m_pCurrentEntity->curstate.origin );
	mstudiobone_t *pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);

	for( int i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		if( from == to || frac >= 1.0f )
		{
			q[i] = to->angles[i];
			pos[i] = to->origin[i];
		}
		else if( frac <= 0.0f )
		{
			q[i] = from->angles[i];
			pos[i] = from->origin[i];
		}
		else
		{
			Vector4D q0 = from->angles[i];
			Vector4D q1 = to->angles[i];
			QuaternionSlerp( q0, q1, frac, q[i] );
			pos[i] = from->origin[i] * ( 1.0f - frac ) + to->origin[i] * frac;
		}

		if( pbones[i].parent == -1 )
		{
			pos[i] += rootShift;
		}
	}

	// update expired, but sleeping ragdolls are network-silent and keep their pose
	if( tr.time > m_pModelInstance->m_flLastBoneUpdate && m_pCurrentEntity->curstate.iuser2 != -677 )
	{
		m_pModelInstance->m_bProceduralBones = false;
	}
}

/*
====================
StudioSetupBones

====================
*/

void CStudioModelRenderer::StudioSetupBones( void )
{
	float adj[MAXSTUDIOCONTROLLERS] = { 0 };
	cl_entity_t *e = m_pCurrentEntity;	// for more readability
	CIKContext *pIK = NULL;
	mstudioboneinfo_t *pboneinfo;
	mstudioseqdesc_t *pseqdesc;
	matrix3x4		bonematrix;
	mstudiobone_t *pbones;
	int		i;

	static Vector	pos[MAXSTUDIOBONES];
	static Vector4D	q[MAXSTUDIOBONES];
	float cycle;
	
	if( e->curstate.sequence < 0 || e->curstate.sequence >= m_pStudioHeader->numseq )
	{
		int sequence = (short)e->curstate.sequence;
		ALERT( at_warning, "StudioSetupBones: sequence %i/%i out of range for model %s\n", sequence, m_pStudioHeader->numseq, m_pRenderModel->name );
		e->curstate.sequence = 0;
	}

	pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + e->curstate.sequence;
	float f = StudioEstimateFrame( pseqdesc );

	float dadt_blend;
	float dadt = StudioEstimateInterpolant( &dadt_blend );

	StudioInterpolatePoseParams( e, dadt );

	if( CheckBoneCache( f ) ) return; // using a cached bones no need transformations

	if( m_boneSetup.GetNumIKChains() )
	{
		if( FBitSet( e->curstate.effects, EF_NOINTERP ) )
			m_pModelInstance->m_ik.ClearTargets();
		m_pModelInstance->m_ik.Init( &m_boneSetup, e->angles, e->origin, tr.time, tr.realframecount );
		pIK = &m_pModelInstance->m_ik;
	}

	float seqMaxFrame = m_boneSetup.LocalMaxFrame( e->curstate.sequence );
	cycle = ( seqMaxFrame > 0.0f ) ? ( f / seqMaxFrame ) : 0.0f;
	StudioInterpolateControllers( e, dadt_blend );

	m_boneSetup.InitPose( pos, q );
	m_boneSetup.UpdateRealTime( tr.time );
	if( CVAR_TO_BOOL( m_pCvarCompatible ) )
		m_boneSetup.CalcBoneAdj( adj, m_pModelInstance->m_controller, e->mouth.mouthopen );
	m_boneSetup.AccumulatePose( pIK, pos, q, e->curstate.sequence, cycle, 1.0 );
	m_pModelInstance->lerp.frame = f;
	
	pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);
	pboneinfo = (mstudioboneinfo_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex + m_pStudioHeader->numbones * sizeof( mstudiobone_t ));

	if( m_pPlayerInfo && (m_pPlayerInfo->gaitsequence < 0 || m_pPlayerInfo->gaitsequence >= m_pStudioHeader->numseq) )
		m_pPlayerInfo->gaitsequence = 0;

	// calc gait animation
	if( m_pPlayerInfo && m_pPlayerInfo->gaitsequence != 0 )
	{
		float m_flGaitBoneWeights[MAXSTUDIOBONES];
		bool copy = true;

		for( int i = 0; i < m_pStudioHeader->numbones; i++ )
		{
			if( !Q_strcmp( pbones[i].name, "Bip01 Spine" ) )
				copy = false;
			else if( !Q_strcmp( pbones[pbones[i].parent].name, "Bip01 Pelvis" ) )
				copy = true;
			m_flGaitBoneWeights[i] = (copy) ? 1.0f : 0.0f;
		}

		pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pPlayerInfo->gaitsequence;
		f = StudioEstimateGaitFrame( pseqdesc );

		// convert gaitframe to cycle
		float gaitMaxFrame = m_boneSetup.LocalMaxFrame( m_pPlayerInfo->gaitsequence );
		cycle = ( gaitMaxFrame > 0.0f ) ? ( f / gaitMaxFrame ) : 0.0f;

		m_boneSetup.SetBoneWeights( m_flGaitBoneWeights ); // install weightlist for gait sequence
		m_boneSetup.AccumulatePose( pIK, pos, q, m_pPlayerInfo->gaitsequence, cycle, 1.0 );
		m_boneSetup.SetBoneWeights( NULL ); // back to default rules
		m_pPlayerInfo->gaitframe = f;
		//		m_pModelInstance->lerp.gaitframe = f;
	}

	// blends from previous sequences
	for( i = 0; i < MAX_SEQBLENDS; i++ )
		BlendSequence( pos, q, &m_pModelInstance->m_seqblend[i] );

	CIKContext auto_ik;
	auto_ik.Init( &m_boneSetup, e->angles, e->origin, 0.0f, 0 );
	m_boneSetup.CalcAutoplaySequences( &auto_ik, pos, q );
	m_boneSetup.SetBoneControllers( NULL );
	if( !CVAR_TO_BOOL( m_pCvarCompatible ) )
		m_boneSetup.CalcBoneAdj( pos, q, m_pModelInstance->m_controller, e->mouth.mouthopen );

	byte boneComputed[MAXSTUDIOBONES];

	memset( boneComputed, 0, sizeof( boneComputed ) );

	// don't calculate IK on ragdolls
	if( pIK != NULL )
	{
		UpdateIKLocks( pIK );
		pIK->UpdateTargets( pos, q, m_pModelInstance->m_pbones, boneComputed );
		CalculateIKLocks( pIK );
		pIK->SolveDependencies( pos, q, m_pModelInstance->m_pbones, boneComputed );
	}

	StudioCalcBonesProcedural( pos, q );

	// debug view: show every model in its reference (bind) pose
	if( CVAR_TO_BOOL( m_pCvarBindPose ))
	{
		for( i = 0; i < m_pStudioHeader->numbones; i++ )
		{
			pos[i] = Vector( pbones[i].value[0], pbones[i].value[1], pbones[i].value[2] );
			q[i] = Radian( pbones[i].value[3], pbones[i].value[4], pbones[i].value[5] );
		}
	}

	for( i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		// animate all non-simulated bones
		if( CalcProceduralBone( m_pStudioHeader, i, m_pModelInstance->m_pbones ) )
			continue;

		// initialize bonematrix
		bonematrix = matrix3x4( pos[i], q[i] );

		if( FBitSet( pbones[i].flags, BONE_JIGGLE_PROCEDURAL ) && FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEINFO ) )
		{
			// Physics-based "jiggle" bone
			// Bone is assumed to be along the Z axis
			// Pitch around X, yaw around Y

			// compute desired bone orientation
			matrix3x4 goalMX;

			if( pbones[i].parent == -1 ) goalMX = bonematrix;
			else goalMX = m_pModelInstance->m_pbones[pbones[i].parent].ConcatTransforms( bonematrix );

			// get jiggle properties from QC data
			mstudiojigglebone_t *jiggleInfo = (mstudiojigglebone_t *)((byte *)m_pStudioHeader + pboneinfo[i].procindex);
			if( !m_pModelInstance->m_pJiggleBones ) m_pModelInstance->m_pJiggleBones = new CJiggleBones;

			// do jiggle physics
			if( pboneinfo[i].proctype == STUDIO_PROC_JIGGLE )
				m_pModelInstance->m_pJiggleBones->BuildJiggleTransformations( i, tr.time, jiggleInfo, goalMX, m_pModelInstance->m_pbones[i] );
			else m_pModelInstance->m_pbones[i] = goalMX; // fallback
		}
		else
		{
			if( pbones[i].parent == -1 ) m_pModelInstance->m_pbones[i] = bonematrix;
			else m_pModelInstance->m_pbones[i] = m_pModelInstance->m_pbones[pbones[i].parent].ConcatTransforms( bonematrix );
		}
	}
	
	mposetobone_t *m = m_pModelInstance->m_pModel->poseToBone;

	// convert bones into compacted GLSL array
	if( FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEWEIGHTS ) && m != NULL )
	{
		for( int i = 0; i < m_pStudioHeader->numbones; i++ )
		{
			matrix3x4 out = m_pModelInstance->m_pbones[i].ConcatTransforms( m->posetobone[i] );
			out.CopyToArray4x3( &m_pModelInstance->m_glstudiobones[i * 3] );
			m_pModelInstance->m_studioquat[i] = out.GetQuaternion();
			m_pModelInstance->m_studiopos[i] = out.GetOrigin();
		}
	}
	else
	{
		for( int i = 0; i < m_pStudioHeader->numbones; i++ )
		{
			m_pModelInstance->m_pbones[i].CopyToArray4x3( &m_pModelInstance->m_glstudiobones[i * 3] );
			m_pModelInstance->m_studioquat[i] = m_pModelInstance->m_pbones[i].GetQuaternion();
			m_pModelInstance->m_studiopos[i] = m_pModelInstance->m_pbones[i].GetOrigin();
		}
	}
}

/*
====================
StudioMergeBones

FIXME: this needs to be rewritten with bone weights
====================
*/
void CStudioModelRenderer::StudioMergeBones( matrix3x4 bones[], matrix3x4 cached_bones[], model_t *pModel, model_t *pParentModel )
{
	matrix3x4		bonematrix;
	static Vector	pos[MAXSTUDIOBONES];
	static Vector4D	q[MAXSTUDIOBONES];
	float		poseparams[MAXSTUDIOPOSEPARAM] = { 0.0f };
	int		sequence = m_pCurrentEntity->curstate.sequence;
	model_t *oldmodel = m_pRenderModel;
	studiohdr_t *oldheader = m_pStudioHeader;

	ASSERT( pModel != NULL && pModel->type == mod_studio );
	ASSERT( pParentModel != NULL && pParentModel->type == mod_studio );

	RI->currentmodel = m_pRenderModel = pModel;
	m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel );

	// tell the bonesetup about current model
	m_boneSetup.SetStudioPointers( m_pStudioHeader, poseparams ); // don't touch original parameters

	if( sequence < 0 || sequence >= m_pStudioHeader->numseq )
		sequence = 0;

	mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + sequence;
	float f = StudioEstimateFrame( pseqdesc );
	float maxFrame = m_boneSetup.LocalMaxFrame( sequence );
	float cycle = ( maxFrame > 0.0f ) ? ( f / maxFrame ) : 0.0f;

	m_boneSetup.InitPose( pos, q );
	m_boneSetup.AccumulatePose( NULL, pos, q, sequence, cycle, 1.0 );

	studiohdr_t *m_pParentHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( pParentModel );

	ASSERT( m_pParentHeader != NULL );

	mstudiobone_t *pchildbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);
	mstudiobone_t *pparentbones = (mstudiobone_t *)((byte *)m_pParentHeader + m_pParentHeader->boneindex);

	int i, j;
	for( i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		for( j = 0; j < m_pParentHeader->numbones; j++ )
		{
			if( !Q_stricmp( pchildbones[i].name, pparentbones[j].name ) )
			{
				bones[i] = cached_bones[j];
				break;
			}
		}

		if( j >= m_pParentHeader->numbones )
		{
			// initialize bonematrix
			bonematrix = matrix3x4( pos[i], q[i] );
			if( pchildbones[i].parent == -1 ) bones[i] = bonematrix;
			else bones[i] = bones[pchildbones[i].parent].ConcatTransforms( bonematrix );
		}
	}

	RI->currentmodel = m_pRenderModel = oldmodel;
	m_pStudioHeader = oldheader;

	// restore the bonesetup pointers
	m_boneSetup.SetStudioPointers( m_pStudioHeader, m_pModelInstance->m_poseparameter );
}

/*
====================
StudioBuildNormalTable

NOTE: m_pSubModel must be set
====================
*/
void CStudioModelRenderer::StudioBuildNormalTable( void )
{
	const cl_entity_t *e = m_pCurrentEntity;
	mstudiomesh_t *pmesh;
	int i, j;

	ASSERT( m_pSubModel != NULL );

	// reset chrome cache
	for( i = 0; i < m_pStudioHeader->numbones; i++ )
		m_chromeAge[i] = 0;

	for( i = 0; i < m_pSubModel->numverts; i++ )
		m_normaltable[i] = -1;

	for( j = 0; j < m_pSubModel->nummesh; j++ )
	{
		short *ptricmds;

		pmesh = (mstudiomesh_t *)((byte *)m_pStudioHeader + m_pSubModel->meshindex) + j;
		ptricmds = (short *)((byte *)m_pStudioHeader + pmesh->triindex);

		while( i = *(ptricmds++) )
		{
			if( i < 0 ) i = -i;

			for( ; i > 0; i--, ptricmds += 4 )
			{
				if( m_normaltable[ptricmds[0]] < 0 )
					m_normaltable[ptricmds[0]] = ptricmds[1];
			}
		}
	}

	m_chromeOrigin.x = cos( m_pCvarGlowShellFreq->value * tr.time ) * 4000.0f;
	m_chromeOrigin.y = sin( m_pCvarGlowShellFreq->value * tr.time ) * 4000.0f;
	m_chromeOrigin.z = cos( m_pCvarGlowShellFreq->value * tr.time * 0.33f ) * 4000.0f;

	const int renderamt = (e->curstate.rendermode == kRenderFade) ? (e->curstate.renderamt * tr.fadeblend[e->index]) : e->curstate.renderamt;

	if( e->curstate.rendercolor.r || e->curstate.rendercolor.g || e->curstate.rendercolor.b )
	{
		int r, g, b;
		r = e->curstate.rendercolor.r;
		g = e->curstate.rendercolor.g;
		b = e->curstate.rendercolor.b;
		ScaleColors( r, g, b, renderamt );
		gEngfuncs.pTriAPI->Color4ub( r, g, b, renderamt );
	}
	else
		gEngfuncs.pTriAPI->Color4ub( renderamt, renderamt, renderamt, renderamt );
}

/*
====================
StudioGenerateNormals

NOTE: m_pSubModel must be set
m_verts must be computed
====================
*/
void CStudioModelRenderer::StudioGenerateNormals( void )
{
	Vector e0, e1, norm;
	int v0, v1, v2;
	mstudiomesh_t *pmesh;
	int i, j;

	ASSERT( m_pSubModel != NULL );

	for( i = 0; i < m_pSubModel->numverts; i++ )
		m_norms[i] = g_vecZero;

	for( j = 0; j < m_pSubModel->nummesh; j++ )
	{
		short *ptricmds;

		pmesh = (mstudiomesh_t *)((byte *)m_pStudioHeader + m_pSubModel->meshindex) + j;
		ptricmds = (short *)((byte *)m_pStudioHeader + pmesh->triindex);

		while( i = *(ptricmds++) )
		{
			if( i < 0 )
			{
				i = -i;

				if( i > 2 )
				{
					v0 = ptricmds[0]; ptricmds += 4;
					v1 = ptricmds[0]; ptricmds += 4;

					for( i -= 2; i > 0; i--, ptricmds += 4 )
					{
						v2 = ptricmds[0];

						e0 = m_verts[v1] - m_verts[v0];
						e1 = m_verts[v2] - m_verts[v0];
						norm = CrossProduct( e1, e0 );

						m_norms[v0] += norm;
						m_norms[v1] += norm;
						m_norms[v2] += norm;

						v1 = v2;
					}
				}
				else
				{
					ptricmds += i * 4;
				}
			}
			else
			{
				if( i > 2 )
				{
					qboolean	odd = false;

					v0 = ptricmds[0]; ptricmds += 4;
					v1 = ptricmds[0]; ptricmds += 4;

					for( i -= 2; i > 0; i--, ptricmds += 4 )
					{
						v2 = ptricmds[0];

						e0 = m_verts[v1] - m_verts[v0];
						e1 = m_verts[v2] - m_verts[v0];
						norm = CrossProduct( e1, e0 );

						m_norms[v0] += norm;
						m_norms[v1] += norm;
						m_norms[v2] += norm;

						if( odd ) v1 = v2;
						else v0 = v2;

						odd = !odd;
					}
				}
				else
				{
					ptricmds += i * 4;
				}
			}
		}
	}

	for( i = 0; i < m_pSubModel->numverts; i++ )
		m_norms[i] = m_norms[i].Normalize();
}

/*
====================
StudioSetupChrome

====================
*/
void CStudioModelRenderer::StudioSetupChrome( float *pchrome, int bone, const Vector &normal )
{
	float n;

	if( m_chromeAge[bone] != m_chromeCount )
	{
		// calculate vectors from the viewer to the bone. This roughly adjusts for position
		Vector	chromeupvec;	// g_chrome t vector in world reference frame
		Vector	chromerightvec;	// g_chrome s vector in world reference frame
		Vector	tmp;		// vector pointing at bone in world reference frame

		tmp = (-m_chromeOrigin + m_pworldtransform[bone][3]).Normalize();
		chromeupvec = CrossProduct( tmp, RI->vright ).Normalize();
		chromerightvec = CrossProduct( tmp, chromeupvec ).Normalize();
		m_chromeUp[bone] = m_pworldtransform[bone].VectorIRotate( chromeupvec );
		m_chromeRight[bone] = m_pworldtransform[bone].VectorIRotate( chromerightvec );
		m_chromeAge[bone] = m_chromeCount;
	}

	// calc s coord
	n = DotProduct( normal, m_chromeRight[bone] );
	pchrome[0] = (n + 1.0f) * 32.0f;

	// calc t coord
	n = DotProduct( normal, m_chromeUp[bone] );
	pchrome[1] = (n + 1.0f) * 32.0f;
}

/*
====================
StudioCalcAttachments

====================
*/
void CStudioModelRenderer::StudioCalcAttachments( matrix3x4 bones[], int local_space )
{
	if( m_pCurrentEntity->modelhandle == INVALID_HANDLE || !m_pModelInstance )
		return; // too early ?

	if( FBitSet( m_pModelInstance->info_flags, MF_ATTACHMENTS_DONE ) )
		return; // already computed

	StudioAttachment_t *att = m_pModelInstance->attachment;
	mstudioattachment_t *pattachment;
	cl_entity_t *e = m_pCurrentEntity;

	// prevent to compute env_static bounds every frame
	if( FBitSet( e->curstate.iuser1, CF_STATIC_ENTITY ) )
		SetBits( m_pModelInstance->info_flags, MF_ATTACHMENTS_DONE );

	if( m_pStudioHeader->numattachments <= 0 )
	{
		// clear attachments
		for( int i = 0; i < MAXSTUDIOATTACHMENTS; i++ )
		{
			att[i].angles = e->angles;
			att[i].origin = e->origin;
			if( i < 4 ) e->attachment[i] = att[i].origin;
		}
		return;
	}
	else if( m_pStudioHeader->numattachments > MAXSTUDIOATTACHMENTS )
	{
		m_pStudioHeader->numattachments = MAXSTUDIOATTACHMENTS; // reduce it
		ALERT( at_error, "Too many attachments on %s\n", e->model->name );
	}

	// calculate attachment points
	pattachment = (mstudioattachment_t *)((byte *)m_pStudioHeader + m_pStudioHeader->attachmentindex);

	for( int i = 0; i < m_pStudioHeader->numattachments; i++ )
	{
		matrix3x4 world = bones[pattachment[i].bone].ConcatTransforms( att[i].local );

		if( !local_space )
		{
			// turn back to worldspace
			world = m_pModelInstance->m_protationmatrix.ConcatTransforms( world );
		}

		att[i].origin = world.GetOrigin();
		att[i].angles = world.GetAngles();
		if( i < 4 ) e->attachment[i] = att[i].origin;
	}
}

/*
====================
StudioGetAttachment

====================
*/
void CStudioModelRenderer::StudioGetAttachment( const cl_entity_t *ent, int iAttachment, Vector *origin, Vector *angles, int flags )
{
	// diffusion - rewritten
	int	studio_flags = STUDIO_ATTACHMENTS;

	if( FBitSet( flags, AF_FORCE_RECALC ) )
		SetBits( studio_flags, STUDIO_FORCE );

	if( FBitSet( flags, AF_LOCAL_SPACE ) )
		SetBits( studio_flags, STUDIO_LOCAL_SPACE );

	if( !ent || !ent->model || (!origin && !angles) )
		return;

	RI->currententity = (cl_entity_t *)ent;
	RI->currentmodel = ent->model;
	if( !RI->currentmodel ) return;

	m_fDrawViewModel = (ent == GET_VIEWMODEL());

	// force to compute attachments
	SET_CURRENT_ENTITY( RI->currententity );
	StudioDrawModel( studio_flags );

	SET_CURRENT_ENTITY( NULL );
	RI->currententity = NULL;
	RI->currentmodel = NULL;

	if( ent->modelhandle == INVALID_HANDLE )
	{
		m_fDrawViewModel = false;
		return; // too early ?
	}

	ModelInstance_t *inst = &m_ModelInstances[ent->modelhandle];

	if( inst->numattachments > 0 )
	{
		// make sure we don't overflow
		iAttachment = bound( 0, iAttachment, inst->numattachments - 1 );

		if( origin ) *origin = inst->attachment[iAttachment].origin;
		if( angles ) *angles = inst->attachment[iAttachment].angles;
	}
	else // model doesn't have attachments at all
	{
		if( FBitSet( flags, AF_LOCAL_SPACE ) )
		{
			if( origin ) *origin = Vector( 0, 0, 0 );
			if( angles ) *angles = Vector( 0, 0, 0 );
		}
		else
		{
			if( origin ) *origin = ent->origin;
			if( angles ) *angles = ent->angles;
		}
	}

	if( m_fDrawViewModel && origin )
		StudioFormatAttachment( *origin );

	m_fDrawViewModel = false;
}

/*
====================
StudioGetAttachment

====================
*/
int CStudioModelRenderer::StudioGetAttachmentNumber( const cl_entity_t *ent, const char *attachment )
{
	if( !ent || ent->modelhandle == INVALID_HANDLE )
		return -1;

	ModelInstance_t *inst = &m_ModelInstances[ent->modelhandle];

	for( int i = 0; i < inst->numattachments; i++ )
	{
		StudioAttachment_t *att = &inst->attachment[i];
		if( !Q_stricmp( att->name, attachment ) )
			return i;
	}

	return -1;
}

float CStudioModelRenderer::StudioSequenceDuration( const cl_entity_t *ent, int sequence )
{
	if( !StudioSetEntity( (cl_entity_t *)ent ) )
		return 0.0f;
	return m_boneSetup.LocalDuration( sequence );
}

/*
====================
StudioSetupModel

glow shell used it
====================
*/
int CStudioModelRenderer::StudioSetupModel( int bodypart, void **ppbodypart, void **ppsubmodel )
{
	mstudiobodyparts_t *pbodypart;
	mstudiomodel_t *psubmodel;
	int index;

	if( bodypart >= m_pStudioHeader->numbodyparts )
		bodypart = 0;
	pbodypart = (mstudiobodyparts_t *)((byte *)m_pStudioHeader + m_pStudioHeader->bodypartindex) + bodypart;

	index = m_pCurrentEntity->curstate.body / pbodypart->base;
	index = index % pbodypart->nummodels;

	psubmodel = (mstudiomodel_t *)((byte *)m_pStudioHeader + pbodypart->modelindex) + index;

	*ppbodypart = pbodypart;
	*ppsubmodel = psubmodel;

	return index;
}

/*
===============
StudioLighting

used for lighting decals
===============
*/
void CStudioModelRenderer::StudioLighting( float *lv, int bone, int flags, const Vector &normal )
{
	mstudiolight_t *light = &m_pModelInstance->lighting;

	if( FBitSet( flags, STUDIO_NF_FULLBRIGHT ) || R_FullBright() || (m_pCurrentEntity->curstate.renderfx == kRenderFxFullbright) || (m_pCurrentEntity->curstate.renderfx == kRenderFxFullbrightNoShadows) )
	{
		*lv = 1.0f;
		return;
	}

	float illum = light->ambientlight;

	if( FBitSet( flags, STUDIO_NF_FLATSHADE ) )
	{
		illum += light->shadelight * 0.8f;
	}
	else
	{
		float	lightcos;

		if( bone != -1 ) lightcos = DotProduct( normal, m_bonelightvecs[bone] );
		else lightcos = DotProduct( normal, light->plightvec ); // -1 colinear, 1 opposite
		if( lightcos > 1.0f ) lightcos = 1.0f;

		illum += light->shadelight;

		// do modified hemispherical lighting
		lightcos = (lightcos + (SHADE_LAMBERT - 1.0f)) / SHADE_LAMBERT;
		if( lightcos > 0.0f )
			illum -= light->shadelight * lightcos;
		illum = Q_max( illum, 0.0f );
	}

	illum = Q_min( illum, 255.0f );
	*lv = illum * (1.0f / 255.0f);
}

/*
===============
R_PointAmbientFromLeaf

samples the ambient light cube at a point from the light probes of its leaf, returns how much the probes cover the point, 0 when the leaf has none in reach
===============
*/
static float R_PointAmbientFromLeaf( const Vector &point, float radius, Vector ambient[6] )
{
	memset( ambient, 0, sizeof( Vector ) * 6 );

	if( world->numleaflights <= 0 || !world->leafs )
	{
		return 0.0f;
	}

	mleaf_t *leaf = Mod_PointInLeaf( point, worldmodel->nodes );
	mworldleaf_t *info = &world->leafs[leaf - worldmodel->leafs];

	if( info->num_lightprobes <= 0 )
	{
		return 0.0f;
	}

	// inverse squared distance weighted average of the leaf probes
	mlightprobe_t *probe = info->ambient_light;
	float totalFactor = 0.0f;
	float nearestSqr = -1.0f;

	for( int i = 0; i < info->num_lightprobes; i++, probe++ )
	{
		float dist = (Vector( probe->origin ) - point).LengthSqr();
		float factor = 1.0f / (dist + 1.0f);
		totalFactor += factor;

		if( nearestSqr < 0.0f || dist < nearestSqr )
			nearestSqr = dist;

		for( int j = 0; j < 6; j++ )
		{
			Vector color;
			color.x = probe->cube.color[j][0] * (1.0f / 255.0f);
			color.y = probe->cube.color[j][1] * (1.0f / 255.0f);
			color.z = probe->cube.color[j][2] * (1.0f / 255.0f);
			ambient[j] += color * factor;
		}
	}

	for( int i = 0; i < 6; i++ )
	{
		ambient[i] *= (1.0f / totalFactor);
	}

	// full weight within the radius, fading out at twice the radius so big leaves with a single probe don't light everything in them
	if( radius <= 0.0f )
		return 1.0f;

	const float nearest = sqrtf( nearestSqr );
	return bound( 0.0f, 2.0f - nearest / radius, 1.0f );
}

/*
===============
StudioStaticLight

===============
*/
void CStudioModelRenderer::StudioStaticLight( cl_entity_t *ent )
{
	// setup advanced vertexlighting for env_static entities
	if( (ent->curstate.iuser3 > 0) && world->vertex_lighting != NULL )
	{
		const int cacheID = ent->curstate.iuser3 - 1;
		dvlightlump_t *vl = world->vertex_lighting;

		if( FBitSet( m_pModelInstance->info_flags, MF_VERTEX_LIGHTING ) )
		{
			// here we do nothing
		}
		else if( !FBitSet( m_pModelInstance->info_flags, MF_VL_BAD_CACHE ) )
		{
			// first initialization
			if( cacheID < vl->nummodels && vl->dataofs[cacheID] != -1 )
			{
				// we have ID of vertex light cache and cache is present
				CreateMeshCacheVL( (dmodellight_t *)((byte *)world->vertex_lighting + vl->dataofs[cacheID]), cacheID );
			}
		}
	}
	
	if( FBitSet( m_pModelInstance->info_flags, MF_VERTEX_LIGHTING ) /*|| FBitSet( ent->curstate.iuser1, CF_STATIC_ENTITY )*/ )
	{
		/*
		if( !(m_pModelInstance->info_flags & MF_STATIC_LIGHTING_DONE) )
		{
			alight_t lighting;
			Vector tmp;
			lighting.plightvec = tmp;

			// setup lighting vectors here, for env_static it should be done only once
			float dynamic = r_dynamic->value;
			r_dynamic->value = 0.0f; // ignore dlights
			IEngineStudio.StudioDynamicLight( ent, &lighting );
			r_dynamic->value = dynamic;
			if( lighting.plightvec[2] < -0.8 )
			{
				lighting.ambientlight *= vid_gamma->value * 0.65f + vid_brightness->value * 0.35f; // this is strangely fitting. maybe the gamma doesn't work?...
				lighting.ambientlight *= 3.0f; // MAGIC
				if( lighting.ambientlight > 128 )
					lighting.ambientlight = 128;
				lighting.shadelight *= vid_gamma->value * 0.65f + vid_brightness->value * 0.35f;
				lighting.shadelight *= 3.0f; // MAGIC
				if( lighting.shadelight > 192 )
					lighting.shadelight = 192;
			}
			else
			{
				if( tr.sunlightscale > 0.0f )
				{
					lighting.ambientlight *= tr.sunlightscale;
					lighting.shadelight *= tr.sunlightscale;
				}
			}
			m_pModelInstance->lighting.ambientlight = lighting.ambientlight;
			m_pModelInstance->lighting.shadelight = lighting.shadelight;
			m_pModelInstance->lighting.color = lighting.color;
			m_pModelInstance->lighting.plightvec = m_pModelInstance->m_plightmatrix.VectorIRotate( lighting.plightvec ); // turn back to model space
			SetBits( m_pModelInstance->info_flags, MF_STATIC_LIGHTING_DONE );
		}*/
	}
	else // dynamic entity or without vertex light
	{
		alight_t lighting;
		Vector tmp; // yes, this is crucial! :D
		lighting.plightvec = tmp;

		// setup classic Half-Life lighting
		const float dynamic = r_dynamic->value;
		r_dynamic->value = 0.0f; // ignore dlights
		IEngineStudio.StudioDynamicLight( ent, &lighting );
		r_dynamic->value = dynamic;

		// diffusion - here's the thing with this half-life lighting
		// ambient and shade seem to be too dark if taken from the floor, compared to those takes from the sunlight, which seem to be absolutely fine (???)
		// so I want to make them brighter, in the floor case only, but how to determine if we took the lighting from the floor?
		// plightvec[2] < -0.8 - this is how. This is probably bad, but works... This, or I rip everything from the engine and rewrite (no, thanks)
		#if 1
		const float magicgamma = vid_gamma->value * 0.65f + vid_brightness->value * 0.35f;
		lighting.ambientlight *= magicgamma; // this is strangely fitting. maybe the gamma doesn't work?...
		lighting.shadelight *= magicgamma;
		if( lighting.plightvec[2] < -0.8 )
		{
			lighting.ambientlight *= 2.0f; // MAGIC
			lighting.shadelight *= 2.0f; // MAGIC
		}
		else
		{
			if( tr.sunlightscale > 0.0f )
			{
				lighting.ambientlight *= tr.sunlightscale;
				lighting.shadelight *= tr.sunlightscale;
			}
		}

		if( ent->curstate.iuser3 == -661 && ent->curstate.effects & EF_DIMLIGHT ) // burning prop_explosive_barrel
		{
			lighting.ambientlight = 128;
			lighting.shadelight = 192;
		}

		if( lighting.ambientlight > 128 )
			lighting.ambientlight = 128;
		if( lighting.shadelight > 192 )
			lighting.shadelight = 192;
		#endif

		// diffusion - smooth light change for everything else (moving models like viewmodel, players etc)
		const bool bDoLerp = !(ent->curstate.effects & EF_NOLIGHTLERP);
		const bool bFirstUpdate = !m_pModelInstance->lighting.initialized;

		if( bFirstUpdate )
		{
			m_pModelInstance->lighting.curambientlight = lighting.ambientlight;
			m_pModelInstance->lighting.curshadelight = lighting.shadelight;
			m_pModelInstance->lighting.color = lighting.color;
			m_pModelInstance->lighting.curworldlightvec = Vector( lighting.plightvec );
		}

		m_pModelInstance->lighting.curambientlight = lerp( m_pModelInstance->lighting.curambientlight, lighting.ambientlight, 10.0f * g_fFrametime );
		m_pModelInstance->lighting.curshadelight = lerp( m_pModelInstance->lighting.curshadelight, lighting.shadelight, 10.0f * g_fFrametime );
		m_pModelInstance->lighting.ambientlight = bDoLerp ? m_pModelInstance->lighting.curambientlight : lighting.ambientlight;
		m_pModelInstance->lighting.shadelight = bDoLerp ? m_pModelInstance->lighting.curshadelight : lighting.shadelight;

		// lerp color too
		m_pModelInstance->lighting.color = LerpRGB( m_pModelInstance->lighting.color, lighting.color, g_fFrametime );
		if( !bDoLerp )
			m_pModelInstance->lighting.color = lighting.color;

		m_pModelInstance->lighting.curplightvec = m_pModelInstance->m_plightmatrix.VectorIRotate( lighting.plightvec ); // turn back to model space
		if( bDoLerp )
		{
			// lerp in world space, in model space a quick turn swings the vector through zero
			const float lightvecFrac = Q_min( 20.0f * g_fFrametime, 1.0f );
			Vector &worldLightVec = m_pModelInstance->lighting.curworldlightvec;
			if( worldLightVec == g_vecZero )
				worldLightVec = Vector( lighting.plightvec );
			else
				worldLightVec = worldLightVec + ( Vector( lighting.plightvec ) - worldLightVec ) * lightvecFrac;
			m_pModelInstance->lighting.plightvec = m_pModelInstance->m_plightmatrix.VectorIRotate( worldLightVec );
		}
		else
		{
			m_pModelInstance->lighting.curworldlightvec = Vector( lighting.plightvec );
			m_pModelInstance->lighting.plightvec = m_pModelInstance->lighting.curplightvec;
		}

		// sample the ambient light cube from the level light probes and turn it to model space, same as plightvec
		Vector worldCube[6];

		// the shader drops the flat ambient once the probes are on, so hand it back as an even cube wherever the probes don't reach
		const Vector flat = m_pModelInstance->lighting.color * ( m_pModelInstance->lighting.ambientlight / 255.0f );

		const float coverage = R_PointAmbientFromLeaf( ent->origin, m_pCvarProbeRadius->value, worldCube );

		for( int i = 0; i < 6; i++ )
		{
			worldCube[i] = LerpRGB( flat, worldCube[i], coverage );
			if( bFirstUpdate )
				m_pModelInstance->lighting.curambient[i] = worldCube[i];
		}

		// the probe set swaps whole at a leaf border, so ease into it like the ambient it replaces
		const float probeRate = m_pCvarProbeLerp->value;
		const float ambientFrac = ( probeRate > 0.0f ) ? Q_min( probeRate * g_fFrametime, 1.0f ) : 1.0f;

		for( int i = 0; i < 6; i++ )
		{
			m_pModelInstance->lighting.curambient[i] = LerpRGB( m_pModelInstance->lighting.curambient[i], worldCube[i], ambientFrac );
		}

		// eased in world space for the same reason as plightvec, turned to model space after
		const Vector *srcCube = bDoLerp ? m_pModelInstance->lighting.curambient : worldCube;

		static const Vector cubeAxes[6] =
		{
			Vector( 1.0f, 0.0f, 0.0f ), Vector( -1.0f, 0.0f, 0.0f ),
			Vector( 0.0f, 1.0f, 0.0f ), Vector( 0.0f, -1.0f, 0.0f ),
			Vector( 0.0f, 0.0f, 1.0f ), Vector( 0.0f, 0.0f, -1.0f ),
		};

		for( int i = 0; i < 6; i++ )
		{
			// the light matrix carries the inverse model scale, keep the axis unit length
			Vector dir = m_pModelInstance->m_plightmatrix.VectorRotate( cubeAxes[i] ).Normalize();

			m_pModelInstance->lighting.ambient[i] =
				dir.x * dir.x * srcCube[( dir.x < 0.0f ) ? 1 : 0] +
				dir.y * dir.y * srcCube[( dir.y < 0.0f ) ? 3 : 2] +
				dir.z * dir.z * srcCube[( dir.z < 0.0f ) ? 5 : 4];
		}

		m_pModelInstance->lighting.initialized = true;
	}
}

/*
===============
StudioClientEvents

===============
*/

void CStudioModelRenderer::StudioClientEvents( void )
{
	// forced events from server
	if( tr.studioevent[m_pCurrentEntity->index].event > 0 )
	{
		HUD_StudioEvent( &tr.studioevent[m_pCurrentEntity->index], m_pCurrentEntity );
		// cleanup
		tr.studioevent[m_pCurrentEntity->index].event = 0;
		tr.studioevent[m_pCurrentEntity->index].frame = 0;
		memset( tr.studioevent[m_pCurrentEntity->index].options, 0, sizeof( tr.studioevent[m_pCurrentEntity->index].options ) );
		tr.studioevent[m_pCurrentEntity->index].type = 0;
	}
	
	mstudioseqdesc_t *pseqdesc;
	mstudioevent_t *pevent;

	// invalid sequence number specified - FIXME happens with cl_lw 1
	if( m_pCurrentEntity->curstate.sequence < 0 || m_pCurrentEntity->curstate.sequence >= m_pStudioHeader->numseq )
		return;

	pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pCurrentEntity->curstate.sequence;
	pevent = (mstudioevent_t *)((byte *)m_pStudioHeader + pseqdesc->eventindex);

	// no events for this animation or gamepaused
	if( pseqdesc->numevents == 0 || tr.time == tr.oldtime )
		return;

	float f = StudioEstimateFrame( pseqdesc ) + 0.01f; // get start offset
	float start = f - m_pCurrentEntity->curstate.framerate * (tr.time - tr.oldtime) * pseqdesc->fps;

	for( int i = 0; i < pseqdesc->numevents; i++ )
	{
		// ignore all non-client-side events
		if( pevent[i].event < EVENT_CLIENT )
			continue;

		if( (float)pevent[i].frame > start && f >= (float)pevent[i].frame )
			HUD_StudioEvent( &pevent[i], m_pCurrentEntity );
	}
}

/*
===============
StudioSetRenderMode

===============
*/
void CStudioModelRenderer::StudioSetRenderMode( const int rendermode )
{
	switch( rendermode )
	{
	case kRenderNormal:
	case kRenderTransAlpha:
		GL_Blend( GL_FALSE );
		GL_DepthMask( GL_TRUE );
		break;
	case kRenderTransColor:
		if( RI->currententity->curstate.renderamt != 255 || tr.fadeblend[RI->currententity->index] < 1.0f ) // diffusion - fix, otherwise it was possible to look through them
		{
			GL_BlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
			pglTexEnvi( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );
			GL_Blend( GL_TRUE );
		}
		break;
	case kRenderTransAdd:
		pglTexEnvf( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );
		GL_Color4f( tr.blend, tr.blend, tr.blend, 1.0f );
		GL_BlendFunc( GL_ONE, GL_ONE );
		GL_DepthMask( GL_FALSE );
		GL_Blend( GL_TRUE );
		break;
	default:
		pglTexEnvf( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );
		GL_BlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
		GL_Color4f( 1.0f, 1.0f, 1.0f, tr.blend );
		GL_DepthMask( GL_TRUE );
		GL_Blend( GL_TRUE );
		break;
	}
}

/*
===============
StudioDrawMeshChrome

===============
*/
void CStudioModelRenderer::StudioDrawMeshChrome( short *ptricmds, float s, float t, float scale )
{
	int	i;

	while( i = *(ptricmds++) )
	{
		if( i < 0 )
		{
			pglBegin( GL_TRIANGLE_FAN );
			i = -i;
		}
		else pglBegin( GL_TRIANGLE_STRIP );

		for( ; i > 0; i--, ptricmds += 4 )
		{
			int idx = m_normaltable[ptricmds[0]];
			Vector v = m_verts[ptricmds[0]] + m_norms[ptricmds[0]] * scale;
			pglTexCoord2f( m_chrome[idx][0] * s, m_chrome[idx][1] * t );
			pglVertex3fv( v );
		}

		pglEnd();
	}
}

/*
===============
StudioDrawPoints

===============
*/
void CStudioModelRenderer::StudioDrawPoints( void )
{
	float shellscale = 0.0f;
	int	i, j, k;

	ASSERT( m_pStudioHeader != NULL );

	// grab the model textures array (with remap infos)
	mstudiotexture_t *ptexture = (mstudiotexture_t *)((byte *)m_pStudioHeader + m_pStudioHeader->textureindex);
	Vector *pstudioverts = (Vector *)((byte *)m_pStudioHeader + m_pSubModel->vertindex);
	mstudiomesh_t *pmesh = (mstudiomesh_t *)((byte *)m_pStudioHeader + m_pSubModel->meshindex);
	int m_skinnum = bound( 0, m_pCurrentEntity->curstate.skin, MAXSTUDIOSKINS - 1 );
	short *pskinref = (short *)((byte *)m_pStudioHeader + m_pStudioHeader->skinindex);
	if( m_skinnum != 0 && m_skinnum < m_pStudioHeader->numskinfamilies )
		pskinref += (m_skinnum * m_pStudioHeader->numskinref);
	m_chromeCount++;

	if( FBitSet( m_pStudioHeader->flags, STUDIO_HAS_BONEWEIGHTS ) && m_pSubModel->blendvertinfoindex != 0 )
	{
		mstudioboneweight_t *pvertweight = (mstudioboneweight_t *)((byte *)m_pStudioHeader + m_pSubModel->blendvertinfoindex);
		matrix3x4 skinMat;

		// compute weighted vertexes
		for( int i = 0; i < m_pSubModel->numverts; i++ )
		{
			ComputeSkinMatrix( &pvertweight[i], m_pworldtransform, skinMat );
			m_verts[i] = skinMat.VectorTransform( pstudioverts[i] );
		}
	}
	else
	{
		byte *pvertbone = ((byte *)m_pStudioHeader + m_pSubModel->vertinfoindex);

		// compute unweighted vertexes
		for( int i = 0; i < m_pSubModel->numverts; i++ )
			m_verts[i] = m_pworldtransform[pvertbone[i]].VectorTransform( pstudioverts[i] );
	}

	// generate shared normals for properly scaling glowing shell
	shellscale = Q_max( GLOWSHELL_FACTOR, RI->currententity->curstate.renderamt * GLOWSHELL_FACTOR );
	StudioBuildNormalTable();
	StudioGenerateNormals();

	Vector *pstudionorms = (Vector *)((byte *)m_pStudioHeader + m_pSubModel->normindex);
	byte *pnormbone = ((byte *)m_pStudioHeader + m_pSubModel->norminfoindex);

	for( j = k = 0; j < m_pSubModel->nummesh; j++ )
	{
		for( i = 0; i < pmesh[j].numnorms; i++, k++, pstudionorms++, pnormbone++ )
			StudioSetupChrome( m_chrome[k], *pnormbone, (float *)pstudionorms );
	}

	for( j = 0; j < m_pSubModel->nummesh; j++ )
	{
		short *ptricmds = (short *)((byte *)m_pStudioHeader + pmesh[j].triindex);
		float	s = 1.0f / (float)ptexture[pskinref[pmesh->skinref]].width;
		float	t = 1.0f / (float)ptexture[pskinref[pmesh->skinref]].height;

		StudioDrawMeshChrome( ptricmds, s, t, shellscale );
	}
}

/*
===============
StudioDrawPoints

===============
*/
void CStudioModelRenderer::StudioDrawShell( void )
{
	if( FBitSet( RI->params, RP_SHADOWPASS ) )
		return;

	if( m_pCurrentEntity->curstate.renderfx != kRenderFxGlowShell )
		return;

	GL_BindShader( NULL );

	// setup worldtransform array
	if( m_pRenderModel->poseToBone != NULL )
	{
		for( int i = 0; i < m_pStudioHeader->numbones; i++ )
			m_pworldtransform[i] = m_pModelInstance->m_pbones[i].ConcatTransforms( m_pRenderModel->poseToBone->posetobone[i] );
	}
	else
	{
		// no pose to bone just copy the bones
		for( int i = 0; i < m_pStudioHeader->numbones; i++ )
			m_pworldtransform[i] = m_pModelInstance->m_pbones[i];
	}

	gEngfuncs.pTriAPI->SpriteTexture( m_pChromeSprite, 0 );

	int i;
	for( i = 0; i < m_pStudioHeader->numbodyparts; i++ )
	{
		StudioSetupModel( i, (void **)&m_pBodyPart, (void **)&m_pSubModel );
		IEngineStudio.GL_SetRenderMode( kRenderTransAdd );
		StudioDrawPoints();
	}

	model_t *pweaponmodel = NULL;

	if( m_pCurrentEntity->curstate.weaponmodel )
		pweaponmodel = IEngineStudio.GetModelByIndex( m_pCurrentEntity->curstate.weaponmodel );

	if( pweaponmodel )
	{
		m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( pweaponmodel );

		// FIXME: allow boneweights for weaponmodel?
		for( i = 0; i < m_pStudioHeader->numbones; i++ )
			m_pworldtransform[i] = m_pModelInstance->m_pwpnbones[i];

		for( i = 0; i < m_pStudioHeader->numbodyparts; i++ )
		{
			StudioSetupModel( i, (void **)&m_pBodyPart, (void **)&m_pSubModel );
			IEngineStudio.GL_SetRenderMode( kRenderTransAdd );
			StudioDrawPoints();
		}

		m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel );
	}

	IEngineStudio.GL_SetRenderMode( kRenderNormal );
}

/*
===============
StudioDrawHulls

===============
*/
void CStudioModelRenderer::StudioDrawHulls( void )
{
	if( FBitSet( RI->params, RP_SHADOWPASS ) )
		return;

	float alpha, lv;
	int	i, j;

	if( r_drawentities->value == 4 )
		alpha = 0.5f;
	else alpha = 1.0f;

	R_TransformForEntity( m_pModelInstance->m_protationmatrix );

	// setup bone lighting
	for( i = 0; i < m_pStudioHeader->numbones; i++ )
		m_bonelightvecs[i] = m_pModelInstance->m_pbones[i].VectorIRotate( m_pModelInstance->lighting.plightvec );

	GL_Bind( GL_TEXTURE0, tr.whiteTexture );
	pglTexEnvf( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );

	for( i = 0; i < m_pStudioHeader->numhitboxes; i++ )
	{
		mstudiobbox_t *pbbox = (mstudiobbox_t *)((byte *)m_pStudioHeader + m_pStudioHeader->hitboxindex);
		vec3_t tmp, p[8];

		for( j = 0; j < 8; j++ )
		{
			tmp[0] = (j & 1) ? pbbox[i].bbmin[0] : pbbox[i].bbmax[0];
			tmp[1] = (j & 2) ? pbbox[i].bbmin[1] : pbbox[i].bbmax[1];
			tmp[2] = (j & 4) ? pbbox[i].bbmin[2] : pbbox[i].bbmax[2];
			p[j] = m_pModelInstance->m_pbones[pbbox[i].bone].VectorTransform( tmp );
		}

		j = (pbbox[i].group % SIZEOFARRAY( g_hullcolor ));

		gEngfuncs.pTriAPI->Begin( TRI_QUADS );
		gEngfuncs.pTriAPI->Color4f( g_hullcolor[j][0], g_hullcolor[j][1], g_hullcolor[j][2], alpha );

		for( j = 0; j < 6; j++ )
		{
			tmp = g_vecZero;
			tmp[j % 3] = (j < 3) ? 1.0f : -1.0f;
			StudioLighting( &lv, pbbox[i].bone, 0, tmp );

			gEngfuncs.pTriAPI->Brightness( lv );
			gEngfuncs.pTriAPI->Vertex3fv( p[g_boxpnt[j][0]] );
			gEngfuncs.pTriAPI->Vertex3fv( p[g_boxpnt[j][1]] );
			gEngfuncs.pTriAPI->Vertex3fv( p[g_boxpnt[j][2]] );
			gEngfuncs.pTriAPI->Vertex3fv( p[g_boxpnt[j][3]] );
		}
		gEngfuncs.pTriAPI->End();
	}
}

/*
===============
StudioDrawAbsBBox

===============
*/
void CStudioModelRenderer::StudioDrawAbsBBox( void )
{
	if( FBitSet( RI->params, RP_SHADOWPASS ) )
		return;

	Vector p[8], tmp;
	float lv;
	int i;

	// looks ugly, skip
	if( m_pCurrentEntity == GET_VIEWMODEL() )
		return;

	R_LoadIdentity();

	// compute a full bounding box
	for( i = 0; i < 8; i++ )
	{
		p[i][0] = (i & 1) ? m_pModelInstance->absmin[0] : m_pModelInstance->absmax[0];
		p[i][1] = (i & 2) ? m_pModelInstance->absmin[1] : m_pModelInstance->absmax[1];
		p[i][2] = (i & 4) ? m_pModelInstance->absmin[2] : m_pModelInstance->absmax[2];
	}

	GL_Bind( GL_TEXTURE0, tr.whiteTexture );
	gEngfuncs.pTriAPI->Color4f( 0.5f, 0.5f, 1.0f, 0.5f );
	gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );

	gEngfuncs.pTriAPI->Begin( TRI_QUADS );

	for( i = 0; i < 6; i++ )
	{
		tmp = g_vecZero;
		tmp[i % 3] = (i < 3) ? 1.0f : -1.0f;
		StudioLighting( &lv, -1, 0, tmp );

		gEngfuncs.pTriAPI->Brightness( lv );
		gEngfuncs.pTriAPI->Vertex3fv( p[g_boxpnt[i][0]] );
		gEngfuncs.pTriAPI->Vertex3fv( p[g_boxpnt[i][1]] );
		gEngfuncs.pTriAPI->Vertex3fv( p[g_boxpnt[i][2]] );
		gEngfuncs.pTriAPI->Vertex3fv( p[g_boxpnt[i][3]] );
	}

	gEngfuncs.pTriAPI->End();
}

/*
===============
StudioDrawBones

===============
*/
void CStudioModelRenderer::StudioDrawBones( void )
{
	if( FBitSet( RI->params, RP_SHADOWPASS ) )
		return;

	mstudiobone_t *pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);
	Vector point;

	R_TransformForEntity( m_pModelInstance->m_protationmatrix );
	GL_Texture2D( GL_FALSE );

	for( int i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		if( pbones[i].parent >= 0 )
		{
			pglPointSize( 3.0f );
			pglColor3f( 1, 0.7f, 0 );
			pglBegin( GL_LINES );

			m_pModelInstance->m_pbones[pbones[i].parent].GetOrigin( point );
			pglVertex3fv( point );

			m_pModelInstance->m_pbones[i].GetOrigin( point );
			pglVertex3fv( point );

			pglEnd();

			pglColor3f( 0, 0, 0.8f );
			pglBegin( GL_POINTS );

			if( pbones[pbones[i].parent].parent != -1 )
			{
				m_pModelInstance->m_pbones[pbones[i].parent].GetOrigin( point );
				pglVertex3fv( point );
			}

			m_pModelInstance->m_pbones[i].GetOrigin( point );
			pglVertex3fv( point );
			pglEnd();
		}
		else
		{
			// draw parent bone node
			pglPointSize( 5.0f );
			pglColor3f( 0.8f, 0, 0 );
			pglBegin( GL_POINTS );

			m_pModelInstance->m_pbones[i].GetOrigin( point );
			pglVertex3fv( point );
			pglEnd();
		}
	}

	pglPointSize( 1.0f );
	GL_Texture2D( GL_TRUE );
}

void CStudioModelRenderer::StudioDrawAttachments( void )
{
	if( FBitSet( RI->params, RP_SHADOWPASS ) )
		return;

	GL_Texture2D( GL_FALSE );
	GL_DepthTest( GL_FALSE );

	for( int i = 0; i < m_pStudioHeader->numattachments; i++ )
	{
		mstudioattachment_t *pattachments;
		Vector v[4];

		pattachments = (mstudioattachment_t *)((byte *)m_pStudioHeader + m_pStudioHeader->attachmentindex);
		v[0] = m_pModelInstance->m_pbones[pattachments[i].bone].VectorTransform( pattachments[i].org );
		v[1] = m_pModelInstance->m_pbones[pattachments[i].bone].VectorTransform( pattachments[i].vectors[0] );
		v[2] = m_pModelInstance->m_pbones[pattachments[i].bone].VectorTransform( pattachments[i].vectors[1] );
		v[3] = m_pModelInstance->m_pbones[pattachments[i].bone].VectorTransform( pattachments[i].vectors[2] );

		pglBegin( GL_LINES );
		pglColor3f( 1, 0, 0 );
		pglVertex3fv( v[0] );
		pglColor3f( 1, 1, 1 );
		pglVertex3fv( v[1] );
		pglColor3f( 1, 0, 0 );
		pglVertex3fv( v[0] );
		pglColor3f( 1, 1, 1 );
		pglVertex3fv( v[2] );
		pglColor3f( 1, 0, 0 );
		pglVertex3fv( v[0] );
		pglColor3f( 1, 1, 1 );
		pglVertex3fv( v[3] );
		pglEnd();

		pglPointSize( 5.0f );
		pglColor3f( 0, 1, 0 );
		pglBegin( GL_POINTS );
		pglVertex3fv( v[0] );
		pglEnd();
		pglPointSize( 1.0f );
	}

	GL_Texture2D( GL_TRUE );
	GL_DepthTest( GL_TRUE );
}

/*
===============
Ragdoll limit visualization (r_drawentities 8)

Client-side mirror of the server ragdoll config: the same models/x.txt
file is parsed here (part name, quoted bone name, optional swingY swingZ
twist limits in degrees) and the resulting joint limits are drawn on the
model as swing cones and twist arcs. Files are re-read every couple of
seconds while the mode is active, so edits show up almost immediately -
run ragdoll_reload on the server to apply them to newly spawned ragdolls.
===============
*/
#define RAGDOLL_VIS_PARTS	10
#define RAGDOLL_VIS_JOINTS	9
#define RAGDOLL_VIS_CACHE	8
#define RAGDOLL_VIS_TTL	2.0f

static const char *g_ragdollVisPartNames[RAGDOLL_VIS_PARTS] =
{
	"head",
	"torso",
	"upper_arm_right",
	"lower_arm_right",
	"upper_arm_left",
	"lower_arm_left",
	"upper_leg_right",
	"lower_leg_right",
	"upper_leg_left",
	"lower_leg_left",
};

struct RagdollVisJoint
{
	int	child;
	int	parent;
	float	yMin, yMax;	// default limits, degrees (must match the server table)
	float	zMin, zMax;
	float	tMin, tMax;
};

static const RagdollVisJoint g_ragdollVisJoints[RAGDOLL_VIS_JOINTS] =
{
{ 0, 1, -30.0f, 30.0f, -35.0f, 35.0f, -20.0f, 20.0f },
{ 2, 1, -75.0f, 75.0f, -95.0f, 95.0f, -45.0f, 45.0f },
{ 3, 2, -8.0f, 8.0f, -145.0f, 5.0f, -10.0f, 10.0f },
{ 4, 1, -75.0f, 75.0f, -95.0f, 95.0f, -45.0f, 45.0f },
{ 5, 4, -8.0f, 8.0f, -145.0f, 5.0f, -10.0f, 10.0f },
{ 6, 1, -65.0f, 65.0f, -85.0f, 45.0f, -35.0f, 35.0f },
{ 7, 6, -8.0f, 8.0f, -145.0f, 5.0f, -8.0f, 8.0f },
{ 8, 1, -65.0f, 65.0f, -85.0f, 45.0f, -35.0f, 35.0f },
{ 9, 8, -8.0f, 8.0f, -145.0f, 5.0f, -8.0f, 8.0f },
};

struct RagdollVisConfig
{
	char	modelname[64];
	float	recheckTime;	// re-read the file after this moment
	bool	valid;
	char	boneNames[RAGDOLL_VIS_PARTS][32];
	// mirror of the server config (see GetRagdollConfig), limits in degrees
	float	limits[RAGDOLL_VIS_PARTS][6];
	int	numLimits[RAGDOLL_VIS_PARTS];	// 0 or 6
	float	swingAxisY[RAGDOLL_VIS_PARTS][3];	// world-space at the reference pose
	float	swingAxisZ[RAGDOLL_VIS_PARTS][3];
	bool	hasAxes[RAGDOLL_VIS_PARTS];
};

static RagdollVisConfig g_ragdollVisCache[RAGDOLL_VIS_CACHE];
static int g_ragdollVisCursor = 0;

// parse models/x.txt next to the model, same format the server reads
static const RagdollVisConfig *RagdollVisGetConfig( const char *modelname )
{
	RagdollVisConfig *cfg = NULL;

	for( int i = 0; i < RAGDOLL_VIS_CACHE; i++ )
	{
		if( !Q_stricmp( g_ragdollVisCache[i].modelname, modelname ))
		{
			cfg = &g_ragdollVisCache[i];
			break;
		}
	}

	if( cfg )
	{
		// short TTL instead of a one-shot cache: the file is meant to be edited while this view is up
		if( tr.time < cfg->recheckTime && cfg->recheckTime <= tr.time + RAGDOLL_VIS_TTL + 0.5f )
		{
			return cfg;
		}
	}
	else
	{
		cfg = &g_ragdollVisCache[g_ragdollVisCursor];
		g_ragdollVisCursor = ( g_ragdollVisCursor + 1 ) % RAGDOLL_VIS_CACHE;
	}

	Q_strncpy( cfg->modelname, modelname, sizeof( cfg->modelname ));
	cfg->recheckTime = tr.time + RAGDOLL_VIS_TTL;
	cfg->valid = false;

	for( int i = 0; i < RAGDOLL_VIS_PARTS; i++ )
	{
		cfg->boneNames[i][0] = '\0';
		cfg->numLimits[i] = 0;
		for( int k = 0; k < 6; k++ )
		{
			cfg->limits[i][k] = 0.0f;
		}
		cfg->hasAxes[i] = false;
		for( int k = 0; k < 3; k++ )
		{
			cfg->swingAxisY[i][k] = 0.0f;
			cfg->swingAxisZ[i][k] = 0.0f;
		}
	}

	char path[128];
	Q_strncpy( path, modelname, sizeof( path ));
	COM_StripExtension( path );
	Q_strncat( path, ".txt", sizeof( path ));

	char *pfile = (char *)gEngfuncs.COM_LoadFile( path, 5, NULL );
	if( !pfile ) { return cfg; }

	char token[256];
	char *pdata = pfile;

	while(( pdata = COM_ParseFile( pdata, token )) != NULL )
	{
		int part = -1;

		for( int i = 0; i < RAGDOLL_VIS_PARTS; i++ )
		{
			if( !Q_stricmp( token, g_ragdollVisPartNames[i] ))
			{
				part = i;
				break;
			}
		}

		if( part == -1 )
		{
			continue;
		}

		if(( pdata = COM_ParseFile( pdata, token )) == NULL )
		{
			break;
		}

		Q_strncpy( cfg->boneNames[part], token, sizeof( cfg->boneNames[part] ));

		// same two forms as the server: bone name alone, or all 13 numbers
		float nums[16];
		int numCount = 0;
		for( ; numCount < 16; numCount++ )
		{
			char *ppeek = COM_ParseFile( pdata, token );

			if( !ppeek || ( !isdigit( token[0] ) && token[0] != '-' && token[0] != '+' && token[0] != '.' ))
			{
				break;
			}

			nums[numCount] = Q_atof( token );
			pdata = ppeek;
		}

		if( numCount == 13 )
		{
			cfg->swingAxisY[part][0] = nums[0];
			cfg->swingAxisY[part][1] = nums[1];
			cfg->swingAxisY[part][2] = nums[2];
			cfg->swingAxisZ[part][0] = nums[3];
			cfg->swingAxisZ[part][1] = nums[4];
			cfg->swingAxisZ[part][2] = nums[5];
			cfg->hasAxes[part] = true;

			for( int k = 0; k < 6; k++ )
			{
				cfg->limits[part][k] = nums[6 + k];
			}
			cfg->numLimits[part] = 6;
		}
	}

	gEngfuncs.COM_FreeFile( pfile );

	cfg->valid = true;
	for( int i = 0; i < RAGDOLL_VIS_PARTS; i++ )
	{
		if( !cfg->boneNames[i][0] )
		{
			cfg->valid = false;
		}
	}

	return cfg;
}

// the bone marking the far end of a part's limb segment, must match the server logic
static int RagdollVisLimbTipBone( studiohdr_t *phdr, mstudiobone_t *pbones, const int bones[], int part, const matrix3x4 refWorld[] )
{
	static const int nextPart[RAGDOLL_VIS_PARTS] = { -1, -1, 3, -1, 5, -1, 7, -1, 9, -1 };

	if( nextPart[part] != -1 )
	{
		return bones[nextPart[part]];
	}

	Vector axis = refWorld[bones[part]].GetForward();
	Vector org = refWorld[bones[part]].GetOrigin();
	float bestDot = 0.25f;
	int best = -1;

	for( int j = 0; j < phdr->numbones; j++ )
	{
		if( pbones[j].parent != bones[part] )
		{
			continue;
		}

		Vector dir = refWorld[j].GetOrigin() - org;

		if( dir.Length() < 0.1f )
		{
			continue;
		}

		float dot = DotProduct( dir.Normalize(), axis );

		if( dot > bestDot )
		{
			best = j;
			bestDot = dot;
		}
	}

	return best;
}

// the joint X (twist/rest) axis swung by ay around Y and az around Z, in joint-local space
static Vector RagdollVisSwingDir( float ay, float az )
{
	float t = sqrtf( ay * ay + az * az );

	if( t < 0.0001f )
	{
		return Vector( 1.0f, 0.0f, 0.0f );
	}

	// Rodrigues rotation of the X axis about the in-plane axis (0, ay, az)/t
	return Vector( cosf( t ), sinf( t ) * az / t, -sinf( t ) * ay / t );
}

void CStudioModelRenderer::StudioDrawRagdollLimits( void )
{
	if( FBitSet( RI->params, RP_SHADOWPASS ) )
		return;

	const RagdollVisConfig *cfg = RagdollVisGetConfig( m_pRenderModel->name );

	if( !cfg->valid )
	{
		return;
	}

	mstudiobone_t *pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);

	// resolve config bone names against this model
	int bones[RAGDOLL_VIS_PARTS];

	for( int i = 0; i < RAGDOLL_VIS_PARTS; i++ )
	{
		bones[i] = -1;

		for( int j = 0; j < m_pStudioHeader->numbones; j++ )
		{
			if( !Q_stricmp( cfg->boneNames[i], pbones[j].name ))
			{
				bones[i] = j;
				break;
			}
		}

		if( bones[i] == -1 )
		{
			return; // config does not fit this model
		}
	}

	// reference pose: the skeleton's bind pose, the zero orientation the joint rest frames derive from
	static matrix3x4 refWorld[MAXSTUDIOBONES];

	for( int i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		Vector pos;
		Radian angle;
		Vector4D q;

		for( int j = 0; j < 3; j++ )
		{
			pos[j] = pbones[i].value[j];
			angle[j] = pbones[i].value[j+3];
		}

		AngleQuaternion( angle, q );
		matrix3x4 local = matrix3x4( pos, q );

		if( pbones[i].parent == -1 )
		{
			refWorld[i] = local;
		}
		else { refWorld[i] = refWorld[pbones[i].parent].ConcatTransforms( local ); }
	}

	R_TransformForEntity( m_pModelInstance->m_protationmatrix );
	GL_Texture2D( GL_FALSE );
	GL_DepthTest( GL_FALSE );

	for( int n = 0; n < RAGDOLL_VIS_JOINTS; n++ )
	{
		const RagdollVisJoint &joint = g_ragdollVisJoints[n];
		int bp = bones[joint.parent];
		int bc = bones[joint.child];

		// limit ranges, degrees: config values override the table defaults (same rules as the server)
		const float *cfgLim = cfg->limits[joint.child];
		int numLim = cfg->numLimits[joint.child];

		float yMin = joint.yMin, yMax = joint.yMax;
		float zMin = joint.zMin, zMax = joint.zMax;
		float tMin = joint.tMin, tMax = joint.tMax;

		if( numLim >= 4 )
		{
			yMin = cfgLim[0]; yMax = cfgLim[1];
			zMin = cfgLim[2]; zMax = cfgLim[3];
			tMin = cfgLim[4]; tMax = cfgLim[5];
		}
		else
		{
			if( cfgLim[0] > 0.0f ) { yMax = cfgLim[0]; yMin = -yMax; }
			if( cfgLim[1] > 0.0f ) { zMax = cfgLim[1]; zMin = -zMax; }
			if( cfgLim[2] > 0.0f ) { tMax = cfgLim[2]; tMin = -tMax; }
		}

		yMin = DEG2RAD( yMin ); yMax = DEG2RAD( yMax );
		zMin = DEG2RAD( zMin ); zMax = DEG2RAD( zMax );
		tMin = DEG2RAD( tMin ); tMax = DEG2RAD( tMax );

		// joint frame in the reference pose, must match the server: X is the twist/rest axis, Y swing1 (swingY), Z swing2 (swingZ)
		matrix3x4 jointRef = refWorld[bc];
		int tip = RagdollVisLimbTipBone( m_pStudioHeader, pbones, bones, joint.child, refWorld );
		float len = Q_max( 4.0f, ( refWorld[bc].GetOrigin() - refWorld[bp].GetOrigin( )).Length() * 0.5f );
		if( tip != -1 )
		{
			len = Q_max( 4.0f, ( refWorld[tip].GetOrigin() - refWorld[bc].GetOrigin( )).Length() * 0.75f );
		}

		if( cfg->hasAxes[joint.child] )
		{
			// config axes, world space at the reference pose (matches the server)
			Vector axisY( cfg->swingAxisY[joint.child][0], cfg->swingAxisY[joint.child][1], cfg->swingAxisY[joint.child][2] );
			Vector axisZ( cfg->swingAxisZ[joint.child][0], cfg->swingAxisZ[joint.child][1], cfg->swingAxisZ[joint.child][2] );

			if( axisY.Length() > 0.001f && axisZ.Length() > 0.001f )
			{
				axisY = axisY.Normalize();
				Vector axisX = CrossProduct( axisY, axisZ );

				if( axisX.Length() > 0.001f )
				{
					axisX = axisX.Normalize();
					axisZ = CrossProduct( axisX, axisY );

					jointRef.SetForward( axisX );
					jointRef.SetRight( axisY );
					jointRef.SetUp( axisZ );
				}
			}
		}
		else if( tip != -1 )
		{
			Vector axisX = refWorld[tip].GetOrigin() - refWorld[bc].GetOrigin();

			if( axisX.Length() > 0.1f )
			{
				axisX = axisX.Normalize();

				Vector axisY = refWorld[bc].GetRight();
				axisY = axisY - axisX * DotProduct( axisY, axisX );

				if( axisY.Length() < 0.001f )
				{
					axisY = refWorld[bc].GetUp() - axisX * DotProduct( refWorld[bc].GetUp(), axisX );
				}

				axisY = axisY.Normalize();

				jointRef.SetForward( axisX );
				jointRef.SetRight( axisY );
				jointRef.SetUp( CrossProduct( axisX, axisY ));
			}
		}

		// carried by the current parent bone (cone) and child bone (red line)
		matrix3x4 parentLocal = refWorld[bp].Invert().ConcatTransforms( jointRef );
		matrix3x4 childLocal = refWorld[bc].Invert().ConcatTransforms( jointRef );
		matrix3x4 frame = m_pModelInstance->m_pbones[bp].ConcatTransforms( parentLocal );
		matrix3x4 curFrame = m_pModelInstance->m_pbones[bc].ConcatTransforms( childLocal );

		Vector anchor = frame.GetOrigin();

		// boundary of the swing range: the pyramid limit is a rectangle in angle space (Y rotation x Z rotation), walk its perimeter
		float bay[32], baz[32];

		for( int s = 0; s < 32; s++ )
		{
			float e = (float)( s % 8 ) / 8.0f;

			switch( s / 8 )
			{
			case 0: bay[s] = yMin + ( yMax - yMin ) * e; baz[s] = zMin; break;
			case 1: bay[s] = yMax; baz[s] = zMin + ( zMax - zMin ) * e; break;
			case 2: bay[s] = yMax - ( yMax - yMin ) * e; baz[s] = zMax; break;
			default: bay[s] = yMin; baz[s] = zMax - ( zMax - zMin ) * e; break;
			}
		}

		// swing limit: ring at the boundary plus spokes from the anchor
		pglColor3f( 1.0f, 0.9f, 0.0f );
		pglBegin( GL_LINE_LOOP );
		for( int s = 0; s < 32; s++ )
		{
			pglVertex3fv( anchor + frame.VectorRotate( RagdollVisSwingDir( bay[s], baz[s] )) * len );
		}
		pglEnd();

		pglColor3f( 0.6f, 0.5f, 0.0f );
		pglBegin( GL_LINES );
		for( int s = 0; s < 32; s += 4 )
		{
			pglVertex3fv( anchor );
			pglVertex3fv( anchor + frame.VectorRotate( RagdollVisSwingDir( bay[s], baz[s] )) * len );
		}
		pglEnd();

		// rest axis (green) and the limb's current direction (red, magenta when outside the configured limits)
		Vector curOrigin = curFrame.GetOrigin();
		Vector curDir = curFrame.GetForward();
		bool outside = false;

		Vector local = frame.VectorIRotate( curDir );
		float swing = acosf( bound( -1.0f, local.x, 1.0f ));

		if( swing > 0.001f )
		{
			float w = swing / sinf( swing );
			float cay = -local.z * w;
			float caz = local.y * w;
			outside = ( cay < yMin || cay > yMax || caz < zMin || caz > zMax );
		}

		if( !outside )
		{
			// twist: the child frame's roll around the rest axis
			matrix3x4 relCur = frame.Invert().ConcatTransforms( curFrame );
			Vector4D q = relCur.GetQuaternion();
			float phi = 2.0f * atan2f( q.x, q.w );

			if( phi > M_PI ) { phi -= M_PI * 2.0f; }
			if( phi < -M_PI ) { phi += M_PI * 2.0f; }

			outside = ( phi < tMin || phi > tMax );
		}

		pglBegin( GL_LINES );
		pglColor3f( 0.0f, 1.0f, 0.0f );
		pglVertex3fv( anchor );
		pglVertex3fv( anchor + frame.GetForward() * ( len * 1.2f ));
		if( outside ) { pglColor3f( 1.0f, 0.0f, 1.0f ); }
		else { pglColor3f( 1.0f, 0.0f, 0.0f ); }
		pglVertex3fv( curOrigin );
		pglVertex3fv( curOrigin + curDir * ( len * 1.2f ));
		pglEnd();

		// twist range: an arc around the rest axis, halfway along it, with a tick marking the rest (zero) angle
		pglColor3f( 0.2f, 0.6f, 1.0f );
		pglBegin( GL_LINE_STRIP );
		for( int s = 0; s <= 16; s++ )
		{
			float phi = tMin + ( tMax - tMin ) * (float)s / 16.0f;
			Vector dir = Vector( 0.5f, cosf( phi ) * 0.4f, sinf( phi ) * 0.4f );
			pglVertex3fv( anchor + frame.VectorRotate( dir ) * len );
		}
		pglEnd();

		pglBegin( GL_LINES );
		pglVertex3fv( anchor + frame.VectorRotate( Vector( 0.5f, 0.35f, 0.0f )) * len );
		pglVertex3fv( anchor + frame.VectorRotate( Vector( 0.5f, 0.45f, 0.0f )) * len );
		pglEnd();
	}

	GL_Texture2D( GL_TRUE );
	GL_DepthTest( GL_TRUE );
}

/*
===============
StudioSetupRenderer

===============
*/
void CStudioModelRenderer::StudioSetupRenderer( int rendermode )
{
	pglTexEnvf( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE );
	pglShadeModel( GL_SMOOTH );
}

/*
===============
StudioRestoreRenderer

===============
*/
void CStudioModelRenderer::StudioRestoreRenderer( void )
{
	pglTexEnvf( GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE );
	pglShadeModel( GL_FLAT );
	GL_Blend( GL_FALSE );
}

/*
====================
StudioRenderModel

====================
*/
void CStudioModelRenderer::StudioRenderModel( void )
{
#if 0
	m_pCurrentEntity->curstate.renderfx = kRenderFxGlowShell;
	m_pCurrentEntity->curstate.renderamt = 255;
#endif

	const int draw_ents = (int)r_drawentities->value;

	switch( draw_ents )
	{
		default:
			DrawStudioMeshes();
			// do not reset shader here - this reduces shader binds
			// it will be reset in StudioDrawShell if the model has this effect
			StudioDrawShell();
			break;
		case 2:
			StudioDrawBones();
			break;
		case 3:
			GL_BindShader( NULL );
			StudioDrawHulls();
			break;
		case 4:
			DrawStudioMeshes();
			GL_BindShader( NULL );
		//	gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
			StudioDrawHulls();
		//	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
			break;
		case 5:
			DrawStudioMeshes();
			GL_BindShader( NULL );
			StudioDrawAbsBBox();
			break;
		case 6:
			DrawStudioMeshes();
			GL_BindShader( NULL );
			StudioDrawAttachments();
			break;
		case 7:
			DrawStudioMeshes();
			GL_BindShader( NULL );
			DBG_DrawBBox( m_pCurrentEntity->curstate.mins, m_pCurrentEntity->curstate.maxs );
			break;
		case 8:
			DrawStudioMeshes();
			GL_BindShader( NULL );
			StudioDrawRagdollLimits();
			break;
	}
}

/*
====================
StudioDrawModel

====================
*/
int CStudioModelRenderer::StudioDrawModel( int flags )
{
	alight_t lighting;
	Vector dir;

	if( !StudioSetEntity( IEngineStudio.GetCurrentEntity() ) )
		return 0;

	if( m_fDrawViewModel && gHUD.IsZoomed && !(flags & STUDIO_ATTACHMENTS) )
		flags = STUDIO_EVENTS;
	
	if( FBitSet( flags, STUDIO_RENDER ) )
	{
		// server ragdoll marker but no bone data yet, pull the pose and skip drawing until the first reply lands
		if( m_pCurrentEntity->curstate.iuser2 == -677 && (!m_pModelInstance->m_bProceduralBones || m_pModelInstance->m_procCount < 1) )
		{
			if( m_pModelInstance->m_procHideUntil > tr.time + 0.5f )
				m_pModelInstance->m_procHideUntil = 0.0f;

			if( tr.time > m_pModelInstance->m_procRequestTime || m_pModelInstance->m_procRequestTime > tr.time + 2.5f )
			{
				bool firstRequest = (m_pModelInstance->m_procRequestTime == 0.0f) || (m_pModelInstance->m_procRequestTime > tr.time + 2.5f);
				char szCmd[32];

				Q_snprintf( szCmd, sizeof( szCmd ), "ragdoll_request %i\n", m_pCurrentEntity->index );
				gEngfuncs.pfnServerCmd( szCmd );
				m_pModelInstance->m_procRequestTime = tr.time + 2.0f;

				// bounded hide, fall back to the animation pose if the server has nothing to send
				if( firstRequest )
				{
					m_pModelInstance->m_procHideUntil = tr.time + 0.5f;
				}
			}

			if( tr.time < m_pModelInstance->m_procHideUntil )
			{
				return 0;
			}
		}

		if( !StudioComputeBBox( m_pCurrentEntity ) )
			return 0; // invalid sequence

		// see if the bounding box lets us trivially reject, also sets
		if( R_CullModel( m_pCurrentEntity, m_pModelInstance->absmin, m_pModelInstance->absmax ) )
			return 0;

		if( !Mod_CheckBoxVisible( m_pModelInstance->absmin, m_pModelInstance->absmax ) )
			return 0;
		
		m_pModelInstance->visframe = tr.realframecount; // visible

		r_stats.c_studio_models_drawn++; // render data cache cookie

		if( m_pStudioHeader->numbodyparts == 0 )
			return 1;
	}

	if( FBitSet( flags, STUDIO_FORCE ) || (m_pModelInstance->cached_frame != tr.realframecount) )
	{
		if( m_pCurrentEntity->player || m_pCurrentEntity->curstate.renderfx == kRenderFxDeadPlayer )
			m_pPlayerInfo = IEngineStudio.PlayerInfo( iPlayerIndex );

		StudioSetUpTransform();

		if( m_pCurrentEntity->curstate.movetype == MOVETYPE_FOLLOW && m_pCurrentEntity->curstate.aiment > 0 )
		{
			cl_entity_t *parent = gEngfuncs.GetEntityByIndex( m_pCurrentEntity->curstate.aiment );
			if( parent != NULL && parent->modelhandle != INVALID_HANDLE )
			{
				ModelInstance_t *inst = &m_ModelInstances[parent->modelhandle];
				StudioMergeBones( m_pModelInstance->m_pbones, inst->m_pbones, m_pRenderModel, parent->model );
			}
			else
			{
				ALERT( at_error, "FollowEntity: %i with model %s has missed parent!\n", m_pCurrentEntity->index, m_pRenderModel->name );
				return 0;
			}
		}
		else
			StudioSetupBones();

		// convert bones into gl-format
		for( int i = 0; i < m_pStudioHeader->numbones; i++ )
			m_pModelInstance->m_pbones[i].CopyToArray( m_pModelInstance->m_glbones[i] );

		m_pPlayerInfo = NULL;

		// grab the static lighting from world
		StudioStaticLight( m_pCurrentEntity );

		model_t *pweaponmodel = NULL;

		if( m_pCurrentEntity->curstate.weaponmodel )
			pweaponmodel = IEngineStudio.GetModelByIndex( m_pCurrentEntity->curstate.weaponmodel );

		// compute weaponmodel matrices too
		if( pweaponmodel )
		{
			StudioMergeBones( m_pModelInstance->m_pwpnbones, m_pModelInstance->m_pbones, pweaponmodel, m_pRenderModel );

			m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( pweaponmodel );

			// convert weapon bones into compacted GLSL array
			if( pweaponmodel->poseToBone != NULL )
			{
				for( int i = 0; i < m_pStudioHeader->numbones; i++ )
				{
					matrix3x4 out = m_pModelInstance->m_pwpnbones[i].ConcatTransforms( pweaponmodel->poseToBone->posetobone[i] );
					m_pModelInstance->m_weaponquat[i] = out.GetQuaternion();
					m_pModelInstance->m_weaponpos[i] = out.GetOrigin();
				}
			}
			else
			{
				for( int i = 0; i < m_pStudioHeader->numbones; i++ )
				{
					m_pModelInstance->m_weaponquat[i] = m_pModelInstance->m_pwpnbones[i].GetQuaternion();
					m_pModelInstance->m_weaponpos[i] = m_pModelInstance->m_pwpnbones[i].GetOrigin();
				}
			}

			// restore right header
			m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel );
		}

		// now this frame is cached
		m_pModelInstance->cached_frame = tr.realframecount;
	}

	if( FBitSet( flags, STUDIO_EVENTS ) || FBitSet( flags, STUDIO_ATTACHMENTS ) )
	{
		// calc attachments only once per frame
		StudioCalcAttachments( m_pModelInstance->m_pbones, FBitSet( flags, STUDIO_LOCAL_SPACE ) );

		// copy attachments into global entity array
		// g-cont: share client attachments with viewmodel
		if( m_pCurrentEntity->index > 0 )
		{
			cl_entity_t *ent = GET_ENTITY( m_pCurrentEntity->index );
			memcpy( ent->attachment, m_pCurrentEntity->attachment, sizeof( Vector ) * 4 );
		}
	}

	if( FBitSet( flags, STUDIO_EVENTS ) )
		StudioClientEvents();

	if( FBitSet( flags, STUDIO_RENDER ) )
	{
		mbodypart_t *pbodyparts = NULL;
		model_t *pweaponmodel = NULL;

		if( !FBitSet( RI->params, RP_SHADOWPASS ) )
		{
			if( m_pCurrentEntity->player )
				m_pPlayerInfo = IEngineStudio.PlayerInfo( iPlayerIndex );

			// get remap colors
			if( m_pPlayerInfo != NULL )
			{
				m_nTopColor = bound( 0, m_pPlayerInfo->topcolor, 255 );
				m_nBottomColor = bound( 0, m_pPlayerInfo->bottomcolor, 255 );
			}
			else
			{
				m_nTopColor = m_pCurrentEntity->curstate.colormap & 0xFF;
				m_nBottomColor = (m_pCurrentEntity->curstate.colormap & 0xFF00) >> 8;
			}

			IEngineStudio.StudioSetRemapColors( m_nTopColor, m_nBottomColor );
		}

		m_nNumDrawMeshes = 0;

		// change shared model with instanced model for this entity (it has personal vertex light cache)
		if( m_pModelInstance->m_VlCache != NULL )
			pbodyparts = m_pModelInstance->m_VlCache->bodyparts;

		for( int i = 0; i < m_pStudioHeader->numbodyparts; i++ )
			AddBodyPartToDrawList( m_pStudioHeader, pbodyparts, i, (RI->currentlight != NULL), true );

		if( m_pCurrentEntity->curstate.weaponmodel )
			pweaponmodel = IEngineStudio.GetModelByIndex( m_pCurrentEntity->curstate.weaponmodel );

		if( pweaponmodel )
		{
			m_pRenderModel = RI->currentmodel = pweaponmodel;
			m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel );

			// add weaponmodel parts (weaponmodel can't cache materials because doesn't have instance)
			for( int i = 0; i < m_pStudioHeader->numbodyparts; i++ )
				AddBodyPartToDrawList( m_pStudioHeader, NULL, i, (RI->currentlight != NULL), false );

			m_pRenderModel = RI->currentmodel = m_pModelInstance->m_pModel;
			m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel );

			r_stats.c_studio_models_drawn++;
		}
		
		StudioRenderModel();

		// restore LOD back to default after rendering the model through a specific pass
		if( m_pModelInstance->numlods > 0 )
			m_pCurrentEntity->curstate.body = 0;
	}

	return 1;
}

/*
====================
StudioFormatAttachment

====================
*/
void CStudioModelRenderer::StudioFormatAttachment( Vector &point )
{
	const float worldx = tan( (float)RI->fov_x * M_PI / 360.0 );
	float viewx = tan( m_flViewmodelFov * M_PI / 360.0 );

	// BUGBUG: workaround
	if( viewx == 0.0f ) viewx = 1.0f;

	// aspect ratio cancels out, so only need one factor
	// the difference between the screen coordinates of the 2 systems is the ratio
	// of the coefficients of the projection matrices (tan (fov/2) is that coefficient)
	const float factor = worldx / viewx;

	// get the coordinates in the viewer's space.
	const Vector tmp = point - RI->vieworg;
	Vector vTransformed;

	vTransformed.x = DotProduct( RI->vright, tmp );
	vTransformed.y = DotProduct( RI->vup, tmp );
	vTransformed.z = DotProduct( RI->vforward, tmp );
	vTransformed.x *= factor;
	vTransformed.y *= factor;

	// Transform back to world space.
	Vector vOut = (RI->vright * vTransformed.x) + (RI->vup * vTransformed.y) + (RI->vforward * vTransformed.z);
	point = RI->vieworg + vOut;
}

/*
=================
DrawStudioModel
=================
*/
void CStudioModelRenderer::DrawStudioModelInternal( cl_entity_t *e )
{
	if( r_drawmodels->value == 0 )
		return;

	// diffusion - allow static models during cubemap pass
	if( IsBuildingCubemaps() && !FBitSet( e->curstate.iuser1, CF_STATIC_ENTITY ) )
		return;

	if( !(RI->params & RP_SHADOWPASS) && (e->curstate.renderfx == kRenderFxOnlyShadows) )
		return;

	// diffusion - don't draw dummy models
	if( tr.nullmodelindex > 0 && e->curstate.modelindex == tr.nullmodelindex )
		return;

	int flags = STUDIO_RENDER;

	if( !(RI->params & RP_SHADOWPASS) )
		flags |= STUDIO_EVENTS;

	if( e->player )
	{
		StudioDrawModel( flags );
	}
	else
	{
		if( e->curstate.movetype == MOVETYPE_FOLLOW && e->curstate.aiment > 0 )
		{
			cl_entity_t *parent = GET_ENTITY( e->curstate.aiment );

			if( parent && parent->model && parent->model->type == mod_studio )
			{
				RI->currententity = parent;
				StudioDrawModel( 0 );
				e->curstate.origin = parent->curstate.origin;
				e->origin = parent->origin;
				RI->currententity = e;
			}
		}

		StudioDrawModel( flags );
	}
}


/*
===============
ChooseStudioProgram

Select the program for mesh (diffuse\bump\debug)
===============
*/
word CStudioModelRenderer::ChooseStudioProgram( studiohdr_t *phdr, mstudiomaterial_t *mat, bool lightpass )
{
	const bool vertex_lighting = FBitSet( m_pModelInstance->info_flags, MF_VERTEX_LIGHTING ) ? true : false;
	const bool bone_weighting = (m_pRenderModel->poseToBone != NULL) ? true : false;
	bool fullbright = false;

	// diffusion - shader must be reset when model changes appearance
	// UPD: doesn't work if the model was outside of pvs when the change occured!!!
	if( (m_pCurrentEntity->curstate.renderfx != m_pCurrentEntity->prevstate.renderfx) || (m_pCurrentEntity->curstate.rendermode != m_pCurrentEntity->prevstate.rendermode) )
		mat->glsl_sequence = 0;

	if( FBitSet( RI->params, RP_SHADOWPASS ) )
		return (glsl.studioDepthFill[bone_weighting] - glsl_programs);

	if( lightpass )
		return GL_UberShaderForDlightStudio( RI->currentlight, mat, bone_weighting, phdr->numbones );

	switch( m_pCurrentEntity->curstate.rendermode )
	{
	case kRenderTransAdd:
		fullbright = true;
		break;
	}

	if( (m_pCurrentEntity->curstate.renderfx == kRenderFxFullbright) || (m_pCurrentEntity->curstate.renderfx == kRenderFxFullbrightNoShadows) )
		fullbright = true;

	return GL_UberShaderForSolidStudio( mat, vertex_lighting, bone_weighting, fullbright, phdr->numbones );
}

/*
====================
AddMeshToDrawList

====================
*/
void CStudioModelRenderer::AddMeshToDrawList( studiohdr_t *phdr, const vbomesh_t *mesh, bool lightpass, bool cached_materials )
{
	cl_entity_t *e = m_pCurrentEntity;
	int m_skinnum = bound( 0, e->curstate.skin, phdr->numskinfamilies - 1 );
	short *pskinref = (short *)((byte *)phdr + phdr->skinindex);
	pskinref += (m_skinnum * phdr->numskinref);

	mstudiomaterial_t *mat = NULL;
	if( cached_materials )
		mat = &m_pModelInstance->materials[pskinref[mesh->skinref]]; // NOTE: use local copy for right cache shadernums
	else
		mat = &m_pRenderModel->materials[pskinref[mesh->skinref]];

	// goes into regular arrays
	if( FBitSet( RI->params, RP_SHADOWPASS ) )
		lightpass = false;

	if( lightpass )
	{
		if( FBitSet( mat->flags, STUDIO_NF_FULLBRIGHT ) )
			return; // can't light fullbrights
		
		if( (e->curstate.renderfx == kRenderFxFullbright) || (e->curstate.renderfx == kRenderFxFullbrightNoShadows) )
			return;

		if( e->curstate.rendermode == kRenderFade )
			return; // don't light fading entities

		if( FBitSet( mat->flags, STUDIO_NF_NODLIGHT ) )
			return; // shader has failed to compile

		if( m_nNumLightMeshes >= MAX_MODEL_MESHES )
		{
			ALERT( at_error, "R_AddMeshToLightList: light list is full\n" );
			return;
		}
	}
	else
	{
		if( FBitSet( mat->flags, STUDIO_NF_NODRAW ) )
			return; // shader was failed to compile

		if( m_nNumDrawMeshes >= MAX_MODEL_MESHES )
		{
			ALERT( at_error, "R_AddMeshToDrawList: mesh draw list is full\n" );
			return;
		}
	}

	gl_studiomesh_t *entry = NULL;
	word hProgram = 0;

	if( !(hProgram = ChooseStudioProgram( phdr, mat, lightpass )) )
		return; // failed to build shader, don't draw this surface

	if( lightpass )
		entry = &m_LightMeshes[m_nNumLightMeshes++];
	else
		entry = &m_DrawMeshes[m_nNumDrawMeshes++];

	entry->mesh = (vbomesh_t *)mesh;
	entry->hProgram = hProgram;
	entry->parent = e;
	entry->model = m_pRenderModel;
	entry->additive = FBitSet( mat->flags, STUDIO_NF_ADDITIVE ) ? true : false;
	if( entry->additive )
		m_pModelInstance->bHasAdditiveMeshes = true;
}

/*
====================
AddBodyPartToDrawList

====================
*/
void CStudioModelRenderer::AddBodyPartToDrawList( studiohdr_t *phdr, mbodypart_s *bodyparts, int bodypart, bool lightpass, bool cached_materials )
{
	if( !bodyparts ) bodyparts = m_pRenderModel->studiocache->bodyparts;
	if( !bodyparts ) HOST_ERROR( "%s missed cache\n", m_pCurrentEntity->model->name );

	bodypart = bound( 0, bodypart, phdr->numbodyparts - 1 );
	mbodypart_t *pBodyPart = &bodyparts[bodypart];
	int index = m_pCurrentEntity->curstate.body / pBodyPart->base;
	index = index % pBodyPart->nummodels;

	msubmodel_t *pSubModel = pBodyPart->models[index];
	if( !pSubModel ) return; // blank submodel, just ignore

	for( int i = 0; i < pSubModel->nummesh; i++ )
		AddMeshToDrawList( phdr, &pSubModel->meshes[i], lightpass, cached_materials );
}

void CStudioModelRenderer::DrawMeshFromBuffer( const vbomesh_t *mesh )
{
	pglBindVertexArray( mesh->vao );
	pglBindBufferARB( GL_ELEMENT_ARRAY_BUFFER_ARB, mesh->ibo );

	if( GL_Support( R_DRAW_RANGEELEMENTS_EXT ) )
		pglDrawRangeElementsEXT( GL_TRIANGLES, 0, mesh->numVerts - 1, mesh->numElems, GL_UNSIGNED_INT, 0 );
	else
		pglDrawElements( GL_TRIANGLES, mesh->numElems, GL_UNSIGNED_INT, 0 );

	r_stats.c_total_tris += (mesh->numElems / 3);
	r_stats.dip_count++;
	r_stats.c_studio_meshes_drawn++;
}

void CStudioModelRenderer::AddStudioToLightList( plight_t *pl )
{
	mbodypart_t *pbodyparts = NULL;
	model_t *pweaponmodel = NULL;

	if( (m_pCurrentEntity->curstate.renderfx == kRenderFxFullbright) || (m_pCurrentEntity->curstate.renderfx == kRenderFxFullbrightNoShadows) )
		return;

	ASSERT( m_pModelInstance != NULL );

	if( m_pModelInstance->visframe != tr.realframecount )
		return;

	// diffusion - HACKHACK: don't light your own player/weapon model with your own flashlight
	if( pl->effect == 1 || pl->effect == 2 )
	{
		if( m_pCurrentEntity->index == pl->entindex )
			return;
	}

	RI->currentmodel = m_pRenderModel = m_pModelInstance->m_pModel;
	m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel );

	const Vector modelpos = m_pModelInstance->m_protationmatrix.GetOrigin();
	const float dist = (pl->origin - modelpos).Length();
	if( !dist )
		return;

	if( pl->frustum.CullBox( m_pModelInstance->absmin, m_pModelInstance->absmax ) )
		return;

	// change shared model with instanced model for this entity (it has personal vertex light cache)
	if( m_pModelInstance->m_VlCache != NULL )
		pbodyparts = m_pModelInstance->m_VlCache->bodyparts;

	// all checks have passed, now all the model meshes will be lighted
	for( int i = 0; i < m_pStudioHeader->numbodyparts; i++ )
		AddBodyPartToDrawList( m_pStudioHeader, pbodyparts, i, true, true );

	if( m_pCurrentEntity->curstate.weaponmodel )
		pweaponmodel = IEngineStudio.GetModelByIndex( m_pCurrentEntity->curstate.weaponmodel );

	if( pweaponmodel )
	{
		m_pRenderModel = RI->currentmodel = pweaponmodel;
		m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel );

		// add weaponmodel parts (weaponmodel can't cache materials because doesn't has instance)
		for( int i = 0; i < m_pStudioHeader->numbodyparts; i++ )
			AddBodyPartToDrawList( m_pStudioHeader, NULL, i, true, false );

		m_pRenderModel = RI->currentmodel = m_pModelInstance->m_pModel;
		m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel );
	}
}

void CStudioModelRenderer::BuildMeshListForLight( plight_t *pl )
{
	m_nNumLightMeshes = 0;
	tr.modelorg = pl->origin;

	AddStudioToLightList( pl );
}

void CStudioModelRenderer::DrawLightForMeshList( plight_t *pl )
{
	model_t *cached_model = NULL;
	GLfloat	gl_lightViewProjMatrix[16];

	float y2 = (float)RI->viewport[3] - pl->h - pl->y;
	pglScissor( pl->x, y2, pl->w, pl->h );

	// sorting list to reduce shader switches
	if( !CVAR_TO_BOOL( r_nosort ) )
		// QSortStudioMeshes( m_LightMeshes, 0, m_nNumLightMeshes - 1 );
		std::sort( m_LightMeshes, m_LightMeshes + m_nNumLightMeshes, SortSolidMeshes );

	m_pModelInstance = &m_ModelInstances[RI->currententity->modelhandle];

	tr.modelorg = m_pModelInstance->m_plightmatrix.VectorITransform( RI->vieworg );
	const Vector right = m_pModelInstance->m_plightmatrix.VectorIRotate( RI->vright );
	const Vector lightorg = m_pModelInstance->m_plightmatrix.VectorITransform( pl->origin );
	const Vector lightdir = m_pModelInstance->m_plightmatrix.VectorIRotate( pl->frustum.GetPlane( FRUSTUM_FAR )->normal );

	const matrix4x4 lightView = pl->modelviewMatrix.ConcatTransforms( m_pModelInstance->m_protationmatrix );
	const matrix4x4 projectionView = pl->projectionMatrix.Concat( lightView );
	projectionView.CopyToArray( gl_lightViewProjMatrix );

	GL_Bind( GL_TEXTURE1, pl->projectionTexture );

	float shadowWidth = 0.0f;
	float shadowHeight = 0.0f;

	if( !pl->shadowTexture )
	{
		// in some cases shadow cubemaps are not available at all (old Intel),
		// so render it as shadowless light with stub values (shader won't use them) and no texture bind
		// see R_SetupLightProjection() in r_light.cpp
		// ...but still check for missing texture
		if( !(pl->flags & CF_NOSHADOWS) )
			Msg( "^1Error:^7 DrawLightForMeshList: shadow texture for the light is missing!\n" );
	}
	else
	{
		GL_Bind( GL_TEXTURE2, pl->shadowTexture );
		shadowWidth = 1.0f / (float)RENDER_GET_PARM( PARM_TEX_WIDTH, pl->shadowTexture );
		shadowHeight = 1.0f / (float)RENDER_GET_PARM( PARM_TEX_HEIGHT, pl->shadowTexture );
	}

	Vector4D light_params[7];
	// light dir
	light_params[0] = Vector4D( lightdir.x, lightdir.y, lightdir.z, pl->fov );
	// light diffuse
	light_params[1] = Vector4D( pl->color.r / 255.0f, pl->color.g / 255.0f, pl->color.b / 255.0f, pl->lightFalloff );
	// shadow parameters
	light_params[2] = Vector4D( shadowWidth, shadowHeight, -pl->projectionMatrix[2][2], pl->projectionMatrix[3][2] );
	// light origin
	light_params[3] = Vector4D( lightorg.x, lightorg.y, lightorg.z, (1.0f / pl->radius) );
	// view origin
	light_params[4] = Vector4D( tr.modelorg.x, tr.modelorg.y, tr.modelorg.z, 0.0f );
	// view right
	light_params[5] = Vector4D( right.x, right.y, right.z, 0.0f );
	// fog params
	if( m_pCurrentEntity->curstate.rendermode == kRenderTransAdd )
		light_params[6] = Vector4D( 0.0f, 0.0f, 0.0f, 0.0f ); // disable fog
	else
		light_params[6] = Vector4D( tr.fogColor[0], tr.fogColor[1], tr.fogColor[2], tr.fogDensity );

	float scale = m_pCurrentEntity->curstate.scale;
	if( scale <= 0.0f ) scale = 1.0f;
	Vector meshparams[3];
	meshparams[0] = m_pCurrentEntity->curstate.origin;
	meshparams[1] = m_pCurrentEntity->angles;
	meshparams[2] = Vector( scale, m_pCurrentEntity->curstate.fuser2, 0.0f ); // fuser2 is the dirt on the car body/wheels

	// sorting list to reduce shader switches
	for( int i = 0; i < m_nNumLightMeshes; i++ )
	{
		const gl_studiomesh_t *entry = &m_LightMeshes[i];
		RI->currentmodel = m_pRenderModel = entry->model;
		m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel );
		const int m_skinnum = bound( 0, m_pCurrentEntity->curstate.skin, m_pStudioHeader->numskinfamilies - 1 );
		const vbomesh_t *pMesh = entry->mesh;
		

		short *pskinref = (short *)((byte *)m_pStudioHeader + m_pStudioHeader->skinindex);
		pskinref += (m_skinnum * m_pStudioHeader->numskinref);

		const mstudiomaterial_t *mat = &m_pRenderModel->materials[pskinref[pMesh->skinref]];
		const int iTexnum = mat->gl_diffuse_id;
		int num_bones;

		// begin to draw the sorted list
		if( (i == 0) || (RI->currentshader != &glsl_programs[entry->hProgram]) )
		{
			const bool reset_cache = (RI->currentshader != &glsl_programs[entry->hProgram]);
			
			GL_BindShader( &glsl_programs[entry->hProgram] );

			ASSERT( RI->currentshader != NULL );

			// write constants
			pglUniformMatrix4fvARB( RI->currentshader->u_LightViewProjectionMatrix, 1, GL_FALSE, &gl_lightViewProjMatrix[0] );

			// depth scale and bias and shadowmap resolution
		//	R_SetRenderColor( m_pCurrentEntity );
			// send through one call
			pglUniform4fvARB( RI->currentshader->u_LightParams, 7, &light_params[0][0] );

			num_bones = Q_min( m_pStudioHeader->numbones, glConfig.max_skinning_bones );
			pglUniform4fvARB( RI->currentshader->u_BoneQuaternion, num_bones, &m_pModelInstance->m_studioquat[0][0] );
			pglUniform3fvARB( RI->currentshader->u_BonePosition, num_bones, &m_pModelInstance->m_studiopos[0][0] );
			pglUniform3fvARB( RI->currentshader->u_MeshParams, 3, &meshparams[0][0] );

			if( tr.materials[iTexnum].FoliageSwayHeight != 0 )
			{
				pglUniform1fARB( RI->currentshader->u_RealTime, tr.time );
				pglUniform1iARB( RI->currentshader->u_FoliageSwayHeight, tr.materials[iTexnum].FoliageSwayHeight );
			}

			// reset cache
			if( reset_cache )
			{
				cached_texture = -1;
				cached_dynlightscale = -1.0f;
				cached_glossscale = -1.0f;
				cached_glosssmoothness = -1.0f;
				cached_embossscale = -1.0f;
				cached_normalmap = -1;
			}

			cached_model = NULL;
		}

		if( cached_model != m_pRenderModel )
		{
			num_bones = Q_min( m_pStudioHeader->numbones, glConfig.max_skinning_bones );

			// update bones array
			if( m_pRenderModel == IEngineStudio.GetModelByIndex( m_pCurrentEntity->curstate.weaponmodel ) )
			{
				pglUniform4fvARB( RI->currentshader->u_BoneQuaternion, num_bones, &m_pModelInstance->m_weaponquat[0][0] );
				pglUniform3fvARB( RI->currentshader->u_BonePosition, num_bones, &m_pModelInstance->m_weaponpos[0][0] );
			}
			else
			{
				pglUniform4fvARB( RI->currentshader->u_BoneQuaternion, num_bones, &m_pModelInstance->m_studioquat[0][0] );
				pglUniform3fvARB( RI->currentshader->u_BonePosition, num_bones, &m_pModelInstance->m_studiopos[0][0] );
			}

			ModelInstance_t *inst = &m_ModelInstances[m_pCurrentEntity->modelhandle];

			cached_model = m_pRenderModel;
		}

		if( mat->flags & STUDIO_NF_TWOSIDE || (m_pCurrentEntity->curstate.renderfx == kRenderFxTwoSide) )
			GL_Cull( GL_NONE );
		else
			GL_Cull( GL_FRONT );

		if( FBitSet( mat->flags, STUDIO_NF_COLORMAP ) )
			cached_texture = -1;

		const float newdynlightscale = pl->brightness * tr.materials[iTexnum].DynlightScale;
		if( newdynlightscale != cached_dynlightscale )
		{
			pglUniform1fARB( RI->currentshader->u_DynLightBrightness, newdynlightscale );
			cached_dynlightscale = newdynlightscale;
		}

		if( cached_texture == -1 || cached_texture != iTexnum )
		{		
			if( r_lightmap->value && !r_fullbright->value )
				GL_Bind( GL_TEXTURE0, tr.whiteTexture );
			else if( FBitSet( mat->flags, STUDIO_NF_COLORMAP ) )
				IEngineStudio.StudioSetupSkin( m_pStudioHeader, pskinref[pMesh->skinref] );
			else if( tr.materials[iTexnum].gl_fallbacktex_id > 0 )
				GL_Bind( GL_TEXTURE0, tr.materials[iTexnum].gl_fallbacktex_id );
			else if( iTexnum != tr.defaultTexture && tr.materials[iTexnum].animation_id >= 0 )
			{
				int anim_id = tr.materials[iTexnum].animation_id;
				GL_Bind( GL_TEXTURE0, tr.animation[anim_id].GetAnimationCurFrame() );
			}
			else if( tr.materials[iTexnum].drone_view )
				GL_Bind( GL_TEXTURE0, tr.DroneViewTex );
			else if( (m_pCurrentEntity->curstate.iuser3 == -670) && tr.materials[iTexnum].monitor && tr.studio_screen_tex[m_pCurrentEntity->index] )
				GL_Bind( GL_TEXTURE0, tr.studio_screen_tex[m_pCurrentEntity->index] );
			else
				GL_Bind( GL_TEXTURE0, iTexnum );

			if( RI->currentshader->status & SHADER_USE_BUMP && cached_normalmap != tr.materials[iTexnum].gl_normalmap_id ) // u_NormalMap
			{
				GL_Bind( GL_TEXTURE3, tr.materials[iTexnum].gl_normalmap_id );
				cached_normalmap = tr.materials[iTexnum].gl_normalmap_id;
			}

			// diffusion - interior mapping
			if( RI->currentshader->status & SHADER_USE_INTERIOR )
			{
				pglUniform3fARB( RI->currentshader->u_InteriorParams, tr.materials[iTexnum].InteriorGrid.x, tr.materials[iTexnum].InteriorGrid.y, (float)tr.materials[iTexnum].InteriorLightState );
				GL_Bind( GL_TEXTURE4, tr.materials[iTexnum].gl_interiormap_id ); // u_InteriorMap
			}
			else if( tr.materials[iTexnum].gl_blendtex_id > 0 )
			{
				GL_Bind( GL_TEXTURE4, tr.materials[iTexnum].gl_blendtex_id ); // u_BlendTexture
			}

			if( RI->currentshader->status & SHADER_USE_SPECULAR )
			{
				if( tr.materials[iTexnum].GlossSmoothness != cached_glosssmoothness )
				{
					pglUniform1fARB( RI->currentshader->u_GlossSmoothness, tr.materials[iTexnum].GlossSmoothness );
					cached_glosssmoothness = tr.materials[iTexnum].GlossSmoothness;
				}

				if( tr.materials[iTexnum].GlossScale != cached_glossscale )
				{
					pglUniform1fARB( RI->currentshader->u_GlossScale, tr.materials[iTexnum].GlossScale );
					cached_glossscale = tr.materials[iTexnum].GlossScale;
				}
			}

			if( RI->currentshader->status & SHADER_USE_EMBOSS )
			{
				if( tr.materials[iTexnum].EmbossScale != cached_embossscale )
				{
					pglUniform1fARB( RI->currentshader->u_EmbossScale, tr.materials[iTexnum].EmbossScale );
					cached_embossscale = tr.materials[iTexnum].EmbossScale;
				}
			}

			cached_texture = iTexnum;
		}

		// diffusion - apply custom color to a specific texture
		if( !r_lightmap->value )
		{
			if( tr.materials[iTexnum].ApplyColor || tr.materials[iTexnum].gl_colormask_id > 0 )
			{
				// hack
				if( RI->currententity->curstate.rendermode == kRenderTransAdd )
				{
					if( RI->currententity->curstate.rendercolor.r == 0 && RI->currententity->curstate.rendercolor.g == 0 && RI->currententity->curstate.rendercolor.b == 0 )
						pglUniform4fARB( RI->currentshader->u_RenderColor, 1.0f, 1.0f, 1.0f, tr.blend );
					else
						pglUniform4fARB( RI->currentshader->u_RenderColor, RI->currententity->curstate.rendercolor.r / 255.0f, RI->currententity->curstate.rendercolor.g / 255.0f, RI->currententity->curstate.rendercolor.b / 255.0f, tr.blend );
				}
				else
					pglUniform4fARB( RI->currentshader->u_RenderColor, RI->currententity->curstate.rendercolor.r / 255.0f, RI->currententity->curstate.rendercolor.g / 255.0f, RI->currententity->curstate.rendercolor.b / 255.0f, tr.blend );

				// color mask
				if( tr.materials[iTexnum].gl_colormask_id > 0 )
					GL_Bind( GL_TEXTURE5, tr.materials[iTexnum].gl_colormask_id ); // u_ColorMask
			}
			else
				R_SetRenderColor( m_pCurrentEntity );
		}
		else
			R_SetRenderColor( RI->currententity );

		DrawMeshFromBuffer( pMesh );
	}

	GL_Cull( GL_FRONT );
}

void CStudioModelRenderer::RenderDynLightList( void )
{
	if( IsBuildingCubemaps() )
		return;

	if( !tr.num_dynlights )
		return;

	GL_Blend( GL_TRUE );
	GL_DepthMask( GL_FALSE );
	GL_BlendFunc( GL_ONE, GL_ONE );
	pglEnable( GL_SCISSOR_TEST );
	plight_t *pl = NULL;

	for( int i = 0; i < tr.num_dynlights; i++ )
	{
		pl = tr.cur_dynlights[i];

		RI->currentlight = pl;

		// draw world from light position
		BuildMeshListForLight( pl );

		r_stats.c_plights_meshes += m_nNumLightMeshes;

		if( !m_nNumLightMeshes )
			continue;	// no interaction with this light?

		DrawLightForMeshList( pl );
	}

	GL_SelectTexture( glConfig.max_texture_units - 1 ); // force to cleanup all the units
	pglDisable( GL_SCISSOR_TEST );
	GL_DepthMask( GL_TRUE ); // diffusion
	GL_CleanUpTextureUnits( 0 );
	RI->currentlight = NULL;
}

void CStudioModelRenderer::DrawStudioMeshes( void )
{
	if( FBitSet( RI->params, RP_SHADOWPASS ) )
	{
		DrawStudioMeshesShadow();
		return;
	}

	if( !m_nNumDrawMeshes )
		return;

	if( m_pCurrentEntity->modelhandle == INVALID_HANDLE )
		return; // out of memory ?

	cl_entity_t *cached_entity = NULL;
	model_t *cached_model = NULL;
	int	i;

	m_pModelInstance = &m_ModelInstances[m_pCurrentEntity->modelhandle];
	tr.modelorg = m_pModelInstance->m_plightmatrix.VectorITransform( RI->vieworg );
	const Vector right = m_pModelInstance->m_plightmatrix.VectorIRotate( RI->vright );

	Vector cubemap_params[3];
	Vector4D studio_params[3];
	Vector4D studio_lighting[2];
	Vector meshparams[3];

	// constants
	// view origin + realtime
	studio_params[0] = Vector4D( tr.modelorg.x, tr.modelorg.y, tr.modelorg.z, tr.time );
	// view right
	studio_params[1] = Vector4D( right.x, right.y, right.z, 0.0f );
	// fog params
	if( m_pCurrentEntity->curstate.rendermode == kRenderTransAdd )
		studio_params[2] = Vector4D( 0.0f, 0.0f, 0.0f, 0.0f ); // disable fog
	else
		studio_params[2] = Vector4D( tr.fogColor[0], tr.fogColor[1], tr.fogColor[2], tr.fogDensity );

	float scale = m_pCurrentEntity->curstate.scale;
	if( scale <= 0.0f ) scale = 1.0f;
	meshparams[0] = m_pCurrentEntity->origin;
	meshparams[1] = m_pCurrentEntity->angles;
	meshparams[2] = Vector( scale, m_pCurrentEntity->curstate.fuser2, 0.0f ); // fuser2 is the dirt on the car body/wheels

	const mstudiolight_t *light = &m_pModelInstance->lighting;

	Vector4D lightstyles;
	for( int map = 0; map < MAXLIGHTMAPS; map++ )
	{
		if( m_pModelInstance->styles[map] != 255 )
			lightstyles[map] = tr.lightstyles[m_pModelInstance->styles[map]];
		else lightstyles[map] = 0.0f;
	}

	if( FBitSet( m_pModelInstance->info_flags, MF_VERTEX_LIGHTING ) )
	{
		studio_lighting[0] = Vector4D( lightstyles.x, lightstyles.y, lightstyles.z, lightstyles.w );
		studio_lighting[1] = Vector4D( light->plightvec[0], light->plightvec[1], light->plightvec[2], 0.0f );
	}
	else
	{
		// light color + ambientlight
		studio_lighting[0] = Vector4D( light->color.x, light->color.y, light->color.z, light->ambientlight );
		// light dir + shadelight
		studio_lighting[1] = Vector4D( light->plightvec[0], light->plightvec[1], light->plightvec[2], light->shadelight );
	}

	R_TransformForEntity( m_pModelInstance->m_protationmatrix );
	//	R_LoadIdentity();
	GL_Blend( GL_FALSE );
	GL_DepthMask( GL_TRUE );

	// sorting list to reduce shader switches
	if( !CVAR_TO_BOOL( r_nosort ) )
	{
	//	QSortStudioMeshes( m_DrawMeshes, 0, m_nNumDrawMeshes - 1 );
		std::sort( m_DrawMeshes, m_DrawMeshes + m_nNumDrawMeshes, SortSolidMeshes );
		// then push additive meshes to be the last to draw
		if( m_pModelInstance->bHasAdditiveMeshes )
			std::sort( m_DrawMeshes, m_DrawMeshes + m_nNumDrawMeshes, SortSolidMeshesByAdditive );
	}
	
	// sorting list to reduce shader switches
	for( i = 0; i < m_nNumDrawMeshes; i++ )
	{
		const gl_studiomesh_t *entry = &m_DrawMeshes[i];
		RI->currentmodel = m_pRenderModel = entry->model;
		m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel );
		int m_skinnum = bound( 0, m_pCurrentEntity->curstate.skin, m_pStudioHeader->numskinfamilies - 1 );
		vbomesh_t *pMesh = entry->mesh;

		short *pskinref = (short *)((byte *)m_pStudioHeader + m_pStudioHeader->skinindex);
		pskinref += (m_skinnum * m_pStudioHeader->numskinref);

		const mstudiomaterial_t *mat = &m_pRenderModel->materials[pskinref[pMesh->skinref]];
		const int iTexnum = mat->gl_diffuse_id;

		ASSERT( m_pCurrentEntity->modelhandle != INVALID_HANDLE );

		// begin draw the sorted list
		if( (i == 0) || (RI->currentshader != &glsl_programs[entry->hProgram]) )
		{
			const bool reset_cache = (RI->currentshader != &glsl_programs[entry->hProgram]);
			GL_BindShader( &glsl_programs[entry->hProgram] );

			ASSERT( RI->currentshader != NULL );

			// write constants
			pglUniform4fvARB( RI->currentshader->u_StudioParams, 3, &studio_params[0][0] );

			if( FBitSet( m_pModelInstance->info_flags, MF_VERTEX_LIGHTING ) )
				pglUniform4fvARB( RI->currentshader->u_GammaTable, 64, &tr.gamma_table[0][0] );

			pglUniform3fvARB( RI->currentshader->u_MeshParams, 3, &meshparams[0][0] );

			// realtime sun shadow (only present on the sun shader variant)
			if( tr.sunShadowActive && RI->currentshader->u_SunMatrix != -1 )
			{
				GLfloat gl_sunMatrix[16];
				// fold in the model transform so the lookup follows the mesh as it's drawn
				matrix4x4 sunObjectMatrix = tr.sunShadowMatrix.Concat( matrix4x4( m_pModelInstance->m_protationmatrix ));
				sunObjectMatrix.CopyToArray( gl_sunMatrix );
				pglUniformMatrix4fvARB( RI->currentshader->u_SunMatrix, 1, GL_FALSE, gl_sunMatrix );

				const float sunTexel = 1.0f / (float)RENDER_GET_PARM( PARM_TEX_WIDTH, tr.sunShadowTexture );
				const float sunIntensity = bound( 0.0f, r_sun_shadow_intensity->value, 1.0f );
				pglUniform4fARB( RI->currentshader->u_SunShadowParams, sunTexel, sunIntensity, r_sun_shadow_dist->value, r_sun_shadow_dist->value * 0.25f );
				GL_Bind( GL_TEXTURE6, tr.sunShadowTexture );
			}

			// reset cache
			if( reset_cache )
			{
				cached_texture = -1;
				cached_cubemap = NULL;
				cached_glossscale = -1.0f;
				cached_glosssmoothness = -1.0f;
				cached_embossscale = -1.0f;
				cached_fresnel = -1.0f;
				cached_reflectscale = { -1.0f, 0.0f };
				cached_normalmap = -1;
			}

			cached_entity = NULL;
			cached_model = NULL;
		}

		if( FBitSet( mat->flags, STUDIO_NF_ADDITIVE ) )
		{
			GL_DepthMask( GL_FALSE );
			GL_Blend( GL_TRUE );
			GL_BlendFunc( GL_SRC_ALPHA, GL_ONE );
		}
		else
			StudioSetRenderMode( m_pCurrentEntity->curstate.rendermode );

		if( cached_entity != m_pCurrentEntity || (cached_model != m_pRenderModel) )
		{
			const int num_bones = Q_min( m_pStudioHeader->numbones, glConfig.max_skinning_bones );

			// update bones array
			if( m_pRenderModel == IEngineStudio.GetModelByIndex( m_pCurrentEntity->curstate.weaponmodel ) )
			{
				pglUniform4fvARB( RI->currentshader->u_BoneQuaternion, num_bones, &m_pModelInstance->m_weaponquat[0][0] );
				pglUniform3fvARB( RI->currentshader->u_BonePosition, num_bones, &m_pModelInstance->m_weaponpos[0][0] );
			}
			else
			{
				pglUniform4fvARB( RI->currentshader->u_BoneQuaternion, num_bones, &m_pModelInstance->m_studioquat[0][0] );
				pglUniform3fvARB( RI->currentshader->u_BonePosition, num_bones, &m_pModelInstance->m_studiopos[0][0] );
			}

			pglUniform4fvARB( RI->currentshader->u_StudioLighting, 2, &studio_lighting[0][0] );
			pglUniform3fvARB( RI->currentshader->u_AmbientCube, 6, &light->ambient[0][0] );

			if( RI->currentshader->u_SunParams != -1 )
			{
				float sunGate = 0.0f;
				float sunSlot = -1.0f;

				if( FBitSet( m_pModelInstance->info_flags, MF_VERTEX_LIGHTING ))
				{
					// the sun contribution sits in its own lightstyle slot
					for( int map = 0; map < MAXLIGHTMAPS; map++ )
					{
						if( m_pModelInstance->styles[map] == LS_SUN )
							sunSlot = (float)map;
					}
				}
				else
				{
					// gate the shadow on how much the sampled light direction points along the sun, so models lit by local lights are left untouched. curplightvec is unlerped, the lerped one lags behind when the model turns
					const Vector worldLightVec = m_pModelInstance->m_plightmatrix.VectorRotate( light->curplightvec );
					float align = DotProduct( worldLightVec.Normalize( ), tr.sky_normal.Normalize( ));
					sunGate = bound( 0.0f, ( align - 0.5f ) * 4.0f, 1.0f );
				}

				pglUniform2fARB( RI->currentshader->u_SunParams, sunGate, sunSlot );
			}

		//	R_SetRenderColor( m_pCurrentEntity );
			cached_entity = m_pCurrentEntity;
			cached_model = m_pRenderModel;
		}

		if( mat->flags & STUDIO_NF_TWOSIDE || (m_pCurrentEntity->curstate.renderfx == kRenderFxTwoSide) )
			GL_Cull( GL_NONE );
		else
			GL_Cull( GL_FRONT );

		if( FBitSet( mat->flags, STUDIO_NF_COLORMAP ) )
			cached_texture = -1;

		if( cached_texture == -1 || cached_texture != iTexnum )
		{
			if( r_lightmap->value && !r_fullbright->value )
				GL_Bind( GL_TEXTURE0, tr.whiteTexture );
			else if( FBitSet( mat->flags, STUDIO_NF_COLORMAP ) )
				IEngineStudio.StudioSetupSkin( m_pStudioHeader, pskinref[pMesh->skinref] );
			else if( (m_pCurrentEntity->curstate.iuser3 == -670) && tr.materials[iTexnum].monitor && tr.studio_screen_tex[m_pCurrentEntity->index] )
				GL_Bind( GL_TEXTURE0, tr.studio_screen_tex[m_pCurrentEntity->index] );
			else if( tr.materials[iTexnum].gl_fallbacktex_id > 0 )
				GL_Bind( GL_TEXTURE0, tr.materials[iTexnum].gl_fallbacktex_id );
			else if( iTexnum != tr.defaultTexture && tr.materials[iTexnum].animation_id >= 0 )
			{
				int anim_id = tr.materials[iTexnum].animation_id;
				GL_Bind( GL_TEXTURE0, tr.animation[anim_id].GetAnimationCurFrame() );
			}
			else if( tr.materials[iTexnum].drone_view )
				GL_Bind( GL_TEXTURE0, tr.DroneViewTex );
			else 
				GL_Bind( GL_TEXTURE0, iTexnum );

			if( RI->currentshader->status & SHADER_USE_BUMP && cached_normalmap != tr.materials[iTexnum].gl_normalmap_id )
			{
				GL_Bind( GL_TEXTURE1, tr.materials[iTexnum].gl_normalmap_id ); // u_NormalMap
				cached_normalmap = tr.materials[iTexnum].gl_normalmap_id;
			}

			// diffusion - interior mapping
			if( RI->currentshader->status & SHADER_USE_INTERIOR )
			{
				pglUniform3fARB( RI->currentshader->u_InteriorParams, tr.materials[iTexnum].InteriorGrid.x, tr.materials[iTexnum].InteriorGrid.y, (float)tr.materials[iTexnum].InteriorLightState );
				GL_Bind( GL_TEXTURE4, tr.materials[iTexnum].gl_interiormap_id ); // u_InteriorMap
			}
			else if( tr.materials[iTexnum].gl_blendtex_id > 0 )
			{
				GL_Bind( GL_TEXTURE4, tr.materials[iTexnum].gl_blendtex_id ); // u_BlendTexture
			}

			if( tr.materials[iTexnum].FoliageSwayHeight != 0 )
				pglUniform1iARB( RI->currentshader->u_FoliageSwayHeight, tr.materials[iTexnum].FoliageSwayHeight );

			if( RI->currentshader->status & SHADER_USE_SPECULAR )
			{
				if( tr.materials[iTexnum].GlossSmoothness != cached_glosssmoothness )
				{
					pglUniform1fARB( RI->currentshader->u_GlossSmoothness, tr.materials[iTexnum].GlossSmoothness );
					cached_glosssmoothness = tr.materials[iTexnum].GlossSmoothness;
				}

				if( tr.materials[iTexnum].GlossScale != cached_glossscale )
				{
					pglUniform1fARB( RI->currentshader->u_GlossScale, tr.materials[iTexnum].GlossScale );
					cached_glossscale = tr.materials[iTexnum].GlossScale;
				}
			}

			if( RI->currentshader->status & SHADER_USE_EMBOSS )
			{
				if( tr.materials[iTexnum].EmbossScale != cached_embossscale )
				{
					pglUniform1fARB( RI->currentshader->u_EmbossScale, tr.materials[iTexnum].EmbossScale );
					cached_embossscale = tr.materials[iTexnum].EmbossScale;
				}
			}

			cached_texture = iTexnum;
		}

		// diffusion - apply custom color to a specific texture
		if( !r_lightmap->value )
		{
			if( tr.materials[iTexnum].ApplyColor || tr.materials[iTexnum].gl_colormask_id > 0 )
			{
				// hack
				if( RI->currententity->curstate.rendermode == kRenderTransAdd )
				{
					if( RI->currententity->curstate.rendercolor.r == 0 && RI->currententity->curstate.rendercolor.g == 0 && RI->currententity->curstate.rendercolor.b == 0 )
						pglUniform4fARB( RI->currentshader->u_RenderColor, 1.0f, 1.0f, 1.0f, tr.blend );
					else
						pglUniform4fARB( RI->currentshader->u_RenderColor, RI->currententity->curstate.rendercolor.r / 255.0f, RI->currententity->curstate.rendercolor.g / 255.0f, RI->currententity->curstate.rendercolor.b / 255.0f, tr.blend );
				}
				else
					pglUniform4fARB( RI->currentshader->u_RenderColor, RI->currententity->curstate.rendercolor.r / 255.0f, RI->currententity->curstate.rendercolor.g / 255.0f, RI->currententity->curstate.rendercolor.b / 255.0f, tr.blend );

				// color mask
				if( tr.materials[iTexnum].gl_colormask_id > 0 )
					GL_Bind( GL_TEXTURE5, tr.materials[iTexnum].gl_colormask_id ); // u_ColorMask
			}
			else
				R_SetRenderColor( m_pCurrentEntity );
		}
		else
			R_SetRenderColor( m_pCurrentEntity );
		
		if( RI->currentshader->status & SHADER_USE_CUBEMAPS )
		{
			if( m_pModelInstance->cubemap )
			{
				if( cached_cubemap != m_pModelInstance->cubemap )
				{
					GL_Bind( GL_TEXTURE2, m_pModelInstance->cubemap->texture );
					// box mins
					cubemap_params[0] = m_pModelInstance->cubemap->mins;
					// box maxs
					cubemap_params[1] = m_pModelInstance->cubemap->maxs;
					// origin
					cubemap_params[2] = m_pModelInstance->cubemap->origin;
					pglUniform3fvARB( RI->currentshader->u_Cubemap, 3, &cubemap_params[0][0] );
					cached_cubemap = m_pModelInstance->cubemap;
				}
				
			}
			else // model doesn't have a cubemap
			{
				GL_Bind( GL_TEXTURE2, tr.blackCubeTexture );
				cubemap_params[0] = g_vecZero;
				cubemap_params[1] = g_vecZero;
				cubemap_params[2] = g_vecZero;
				pglUniform3fvARB( RI->currentshader->u_Cubemap, 3, &cubemap_params[0][0] );
				cached_cubemap = NULL;
			}

			if( tr.materials[iTexnum].ReflectScale != cached_reflectscale )
			{
				pglUniform2fARB( RI->currentshader->u_ReflectScale, tr.materials[iTexnum].ReflectScale[0], cached_cubemap != NULL ? bound( 0, tr.materials[iTexnum].ReflectScale[1], cached_cubemap->numMips) : 0.0f );
				cached_reflectscale = tr.materials[iTexnum].ReflectScale;
			}

			if( tr.materials[iTexnum].Fresnel != cached_fresnel )
			{
				pglUniform1fARB( RI->currentshader->u_Fresnel, tr.materials[iTexnum].Fresnel );
				cached_fresnel = tr.materials[iTexnum].Fresnel;
			}
		}

		r_stats.c_studio_polys += (pMesh->numElems / 3);
		DrawMeshFromBuffer( pMesh );
	}

	GL_SelectTexture( glConfig.max_texture_units - 1 ); // force to cleanup all the units
	GL_CleanUpTextureUnits( 0 );

	GL_DepthMask( GL_TRUE );
	GL_Blend( GL_FALSE );
	GL_Cull( GL_FRONT );

	RenderDynLightList();

	pglBindBufferARB( GL_ELEMENT_ARRAY_BUFFER_ARB, 0 );
	pglBindVertexArray( GL_FALSE );

#if !STUDIODECAL_DISABLE
	DrawDecal( RI->currententity );
#endif
	m_nNumDrawMeshes = 0;
}

void CStudioModelRenderer::DrawStudioMeshesShadow( void )
{
	int cached_texture = -1;
	int cur_texture = -1;
	model_t *cached_model = NULL;
	int i;

	if( !m_nNumDrawMeshes )
		return;

	if( m_pCurrentEntity->modelhandle == INVALID_HANDLE )
		return; // out of memory ?

	m_pModelInstance = &m_ModelInstances[m_pCurrentEntity->modelhandle];

	R_TransformForEntity( m_pModelInstance->m_protationmatrix );

	GL_DepthMask( GL_TRUE );
	bool Additive = false; // watch for depth mask switches

	// sorting list to reduce shader switches
	if( !CVAR_TO_BOOL( r_nosort ) ) 
		std::sort( m_DrawMeshes, m_DrawMeshes + m_nNumDrawMeshes, SortSolidMeshes );

	// sorting list to reduce shader switches
	for( i = 0; i < m_nNumDrawMeshes; i++ )
	{
		const gl_studiomesh_t *entry = &m_DrawMeshes[i];
		RI->currentmodel = m_pRenderModel = entry->model;
		m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( m_pRenderModel );
		const int m_skinnum = bound( 0, m_pCurrentEntity->curstate.skin, m_pStudioHeader->numskinfamilies - 1 );
		const bool bone_weighting = (m_pRenderModel->poseToBone != NULL) ? true : false;
		vbomesh_t *pMesh = entry->mesh;

		short *pskinref = (short *)((byte *)m_pStudioHeader + m_pStudioHeader->skinindex);
		pskinref += (m_skinnum * m_pStudioHeader->numskinref);

		const mstudiomaterial_t *mat = &m_pRenderModel->materials[pskinref[pMesh->skinref]];

		ASSERT( m_pCurrentEntity->modelhandle != INVALID_HANDLE );

		// begin draw the sorted list
		if( (i == 0) || (RI->currentshader != &glsl_programs[entry->hProgram]) )
		{
			GL_BindShader( &glsl_programs[entry->hProgram] );

			ASSERT( RI->currentshader != NULL );

			pglUniform1fARB( RI->currentshader->u_RealTime, tr.time );

			// reset cache
			cached_model = NULL;
			cached_texture = -1;
		}

		if( tr.materials[mat->gl_diffuse_id].FoliageSwayHeight != 0 )
			pglUniform1iARB( RI->currentshader->u_FoliageSwayHeight, tr.materials[mat->gl_diffuse_id].FoliageSwayHeight );
		else
			pglUniform1iARB( RI->currentshader->u_FoliageSwayHeight, 0 ); // stub value

		if( cached_model != m_pRenderModel )
		{
			// update bones array
			int num_bones = Q_min( m_pStudioHeader->numbones, glConfig.max_skinning_bones );

			if( m_pRenderModel == IEngineStudio.GetModelByIndex( m_pCurrentEntity->curstate.weaponmodel ) )
			{
				pglUniform4fvARB( RI->currentshader->u_BoneQuaternion, num_bones, &m_pModelInstance->m_weaponquat[0][0] );
				pglUniform3fvARB( RI->currentshader->u_BonePosition, num_bones, &m_pModelInstance->m_weaponpos[0][0] );
			}
			else
			{
				pglUniform4fvARB( RI->currentshader->u_BoneQuaternion, num_bones, &m_pModelInstance->m_studioquat[0][0] );
				pglUniform3fvARB( RI->currentshader->u_BonePosition, num_bones, &m_pModelInstance->m_studiopos[0][0] );
				//	pglUniform4fvARB( RI->currentshader->u_BonesArray, num_bones * 3, &m_pModelInstance->m_glstudiobones[0][0] );
			}

			cached_model = m_pRenderModel;
		}

		if( FBitSet( mat->flags, STUDIO_NF_MASKED ) )
			cur_texture = mat->gl_diffuse_id;
		else
			cur_texture = tr.whiteTexture;

		if( cached_texture != cur_texture )
		{
			GL_Bind( GL_TEXTURE0, cur_texture );
			cached_texture = cur_texture;
		}

		if( tr.sunShadowTwoSided || mat->flags & STUDIO_NF_TWOSIDE || (m_pCurrentEntity->curstate.renderfx == kRenderFxTwoSide) )
			GL_Cull( GL_NONE );
		else
			GL_Cull( GL_FRONT );

		if( FBitSet( mat->flags, STUDIO_NF_ADDITIVE ) )
		{
			if( !Additive )
			{
				GL_DepthMask( GL_FALSE );
				Additive = true;
			}
		}
		else
		{
			if( Additive )
			{
				GL_DepthMask( GL_TRUE );
				Additive = false;
			}
		}

		DrawMeshFromBuffer( pMesh );
	}

	GL_SelectTexture( glConfig.max_texture_units - 1 ); // force to cleanup all the units
	GL_CleanUpTextureUnits( 0 );

	if( Additive )
		GL_DepthMask( GL_TRUE );

	GL_Cull( GL_FRONT );

	pglBindBufferARB( GL_ELEMENT_ARRAY_BUFFER_ARB, 0 );
	pglBindVertexArray( GL_FALSE );
	m_nNumDrawMeshes = 0;
}

/*
=================
RunViewModelEvents

=================
*/
void CStudioModelRenderer::RunViewModelEvents( void )
{
	if( !CVAR_TO_BOOL( m_pCvarDrawViewModel ) )
		return;

	if( !RP_NORMALPASS() )
		return;

	// ignore in thirdperson, camera view or client is dead
	if( FBitSet( RI->params, RP_THIRDPERSON ) || CL_IsDead() || !UTIL_IsLocal( RI->viewentity ) )
		return;

	RI->currententity = GET_VIEWMODEL();
	RI->currentmodel = RI->currententity->model;
	if( !RI->currentmodel ) return;

	m_fDrawViewModel = true;

	SET_CURRENT_ENTITY( RI->currententity );
	StudioDrawModel( STUDIO_EVENTS );
	SET_CURRENT_ENTITY( NULL );

	m_fDrawViewModel = false;
	RI->currententity = NULL;
	RI->currentmodel = NULL;
}

/*
=================
DrawViewModel

=================
*/
void CStudioModelRenderer::DrawViewModel( void )
{
	if( !CVAR_TO_BOOL( m_pCvarDrawViewModel ) )
		return;

	if( !RP_NORMALPASS() )
		return;

	// ignore in thirdperson, camera view or client is dead
	if( FBitSet( RI->params, RP_THIRDPERSON ) || CL_IsDead() || !UTIL_IsLocal( RI->viewentity ) )
		return;

	if( !IEngineStudio.Mod_Extradata( GET_VIEWMODEL()->model ) )
		return;

	RI->currententity = GET_VIEWMODEL();

	RI->currentmodel = RI->currententity->model;
	if( !RI->currentmodel ) return;

	SET_CURRENT_ENTITY( RI->currententity );

	if( gHUD.m_Ammo.WeaponID == WEAPON_DRONE )
	{
		RI->currententity->curstate.rendercolor.r = gHUD.DroneColor.x;
		RI->currententity->curstate.rendercolor.g = gHUD.DroneColor.y;
		RI->currententity->curstate.rendercolor.b = gHUD.DroneColor.z;
	}

	tr.blend = CL_FxBlend( RI->currententity ) / 255.0f;

	if( !R_ModelOpaque( RI->currententity->curstate.rendermode, RI->currententity->curstate.renderamt ) && tr.blend <= 0.0f )
		return; // invisible ?

	// hack the depth range to prevent view model from poking into walls
	GL_DepthRange( gldepthmin, gldepthmin + 0.3f * (gldepthmax - gldepthmin) );

	// backface culling for left-handed weapons
	if( CVAR_TO_BOOL( m_pCvarHand ) )
		GL_FrontFace( !glState.frontFace );

	m_fDrawViewModel = true;

	// bound FOV values
	if( m_pCvarViewmodelFov->value < 50 )
		gEngfuncs.Cvar_SetValue( "cl_viewmodel_fov", 50 );
	else if( m_pCvarViewmodelFov->value > 120 )
		gEngfuncs.Cvar_SetValue( "cl_viewmodel_fov", 120 );

	// Find the offset our current FOV is from the default value
	float flFOVOffset = gHUD.default_fov->value - RI->fov_x;

	// Adjust the viewmodel's FOV to move with any FOV offsets on the viewer's end
	m_flViewmodelFov = bound( 10.0f, m_pCvarViewmodelFov->value - flFOVOffset, 120.0f );

	// calc local FOV
	const float x = (float)ScreenWidth / tan( m_flViewmodelFov / 360 * M_PI );

	const float fov_x = m_flViewmodelFov;
	const float fov_y = atan( (float)ScreenHeight / x ) * 360 / M_PI;

	if( fov_x != RI->fov_x )
	{
		matrix4x4	oldProjectionMatrix = RI->projectionMatrix;
		R_SetupProjectionMatrix( fov_x, fov_y, RI->projectionMatrix );

		pglMatrixMode( GL_PROJECTION );
		GL_LoadMatrix( RI->projectionMatrix );

		StudioDrawModel( STUDIO_RENDER );

		// restore original matrix
		RI->projectionMatrix = oldProjectionMatrix;

		pglMatrixMode( GL_PROJECTION );
		GL_LoadMatrix( RI->projectionMatrix );
	}
	else
		StudioDrawModel( STUDIO_RENDER );

	// restore depth range
	GL_DepthRange( gldepthmin, gldepthmax );

	// backface culling for left-handed weapons
	if( CVAR_TO_BOOL( m_pCvarHand ) )
		GL_FrontFace( !glState.frontFace );

	SET_CURRENT_ENTITY( NULL );
	m_fDrawViewModel = false;
	RI->currententity = NULL;
	RI->currentmodel = NULL;
}

void CStudioModelRenderer::ClearLightCache( void )
{
	/*
	// force to recalc static light again
	for( int i = m_ModelInstances.Count(); --i >= 0; )
	{
		ModelInstance_t *inst = &m_ModelInstances[i];
		if( inst )
			inst->info_flags &= ~MF_STATIC_LIGHTING_DONE;
	}*/
}
