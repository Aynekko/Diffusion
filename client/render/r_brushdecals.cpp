/*
r_decals.cpp - decal surfaces rendering
Copyright (C) 2018 Uncle Mike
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
#include "r_shader.h"
#include <algorithm>

#define MAX_DECALVERTS 4096 // per batch
#define MAX_DECALS_PER_BATCH (MAX_DECALVERTS / 3)
#define MAX_RENDER_DECALS 4096 // per brush model (including worldmodel)
#define MAX_DECAL_BATCHES 1024 // per brush model (including worldmodel)

static struct decalarray_s
{
	Vector4D texcoord0;
	Vector4D texcoord1;
	Vector4D texcoord2;
	byte lightstyles[4];
	Vector position;
} decal_verts[MAX_DECALVERTS];

static GLuint decal_vao;
static GLuint decal_vbo;
static unsigned int num_render_decals = 0;
decal_t *decal_list[MAX_RENDER_DECALS];
static short cached_decal_texture = -1;
static short cached_brush_texture = -1;
static short cached_lightmap = -1;
static short cached_shader = -1;

static unsigned int m_arrayfirsts[MAX_DECALVERTS];
static unsigned int decal_numverts[MAX_DECALVERTS];
static unsigned int num_batches;
static struct DecalBatch_s
{
	bool bUsed;
	short texnum; // if any of those three changes, we have to start a new batch...
	short lightmap_texnum;
	short brush_texnum;
	short shader;
	decalarray_s decal_verts[MAX_DECALVERTS];
	int numverts[MAX_DECALS_PER_BATCH];
	int total_verts;
	unsigned int numdecals;
	int arrayfirsts[MAX_DECALS_PER_BATCH];
} DecalBatch[MAX_DECAL_BATCHES];

static void R_CreateDecalsVAO()
{
	const int decalSize = sizeof( struct decalarray_s );
	pglGenVertexArrays( 1, &decal_vao );
	pglGenBuffersARB( 1, &decal_vbo );
	pglBindVertexArray( decal_vao );
	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, decal_vbo );

	pglVertexAttribPointerARB(ATTR_INDEX_TEXCOORD0, 4, GL_FLOAT, GL_FALSE, decalSize, (void*)offsetof(decalarray_s, texcoord0));
	pglEnableVertexAttribArrayARB(ATTR_INDEX_TEXCOORD0);
	pglVertexAttribPointerARB(ATTR_INDEX_TEXCOORD1, 4, GL_FLOAT, GL_FALSE, decalSize, (void*)offsetof(decalarray_s, texcoord1));
	pglEnableVertexAttribArrayARB(ATTR_INDEX_TEXCOORD1);
	pglVertexAttribPointerARB(ATTR_INDEX_TEXCOORD2, 4, GL_FLOAT, GL_FALSE, decalSize, (void*)offsetof(decalarray_s, texcoord2));
	pglEnableVertexAttribArrayARB(ATTR_INDEX_TEXCOORD2);
	pglVertexAttribPointerARB(ATTR_INDEX_LIGHT_STYLES, 4, GL_UNSIGNED_BYTE, GL_FALSE, decalSize, (void*)offsetof(decalarray_s, lightstyles));
	pglEnableVertexAttribArrayARB(ATTR_INDEX_LIGHT_STYLES);
	pglVertexAttribPointerARB(ATTR_INDEX_POSITION, 3, GL_FLOAT, GL_FALSE, decalSize, (void*)offsetof(decalarray_s, position));
	pglEnableVertexAttribArrayARB(ATTR_INDEX_POSITION);

	pglBindVertexArray( 0 );
	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, 0 );
}

// legacy code for decal lightpass. Needs to be rewritten.
void DrawSingleDecalLightPass( decal_t *decal )
{
	int	numVerts = 0;

	// check for valid
	if( !decal->psurface )
		return; // bad decal?

	float *v = DECAL_SETUP_VERTS( decal, decal->psurface, decal->texture, &numVerts );

	if( numVerts > 32 ) // engine limit > renderer limit
		numVerts = 32;

	GL_Bind( GL_TEXTURE0, decal->texture );

	pglBegin( GL_POLYGON );
	for( int i = 0; i < numVerts; i++, v += VERTEXSIZE )
	{
		Vector av = RI->objectMatrix.VectorTransform( Vector( v ) );
		pglTexCoord2f( v[3], v[4] );
		pglVertex3fv( av );
	}
	pglEnd();
}

void DrawSurfaceDecalsLightPass( msurface_t *surf )
{
	if( !surf->pdecals ) return;

	decal_t *p;

	for( p = surf->pdecals; p; p = p->pnext )
	{
		DrawSingleDecalLightPass( p );
	}
}

static bool SortDecals( const decal_t *a, const decal_t *b )
{	
	// sort priority
	// 1. shaders
	if( a->shaderNum != b->shaderNum )
		return a->shaderNum > b->shaderNum;

	// 2. texture number
	if( a->texture != b->texture )
		return a->texture > b->texture;

	// 3. brush texture number
	int texa = a->psurface->texinfo->texture->gl_texturenum;
	int texb = b->psurface->texinfo->texture->gl_texturenum;
	if( texa != texb )
		return texa < texb;

	// 4. lightmap texture number
	return a->psurface->info->lightmaptexturenum < b->psurface->info->lightmaptexturenum;
}

void AddDecalToBatch( decal_t *decal )
{
	int	numVerts;
	float *v, s, t;
	Vector4D lmcoord0, lmcoord1;

	// check for valid
	if( !decal->psurface )
		return; // bad decal?

	if( num_batches + 1 == MAX_DECAL_BATCHES )
		return;

	v = DECAL_SETUP_VERTS( decal, decal->psurface, decal->texture, &numVerts );

	mextrasurf_t *es = decal->psurface->info;
	msurface_t *surf = decal->psurface;
	mtexinfo_t *tex = surf->texinfo;
	Vector normal = FBitSet( surf->flags, SURF_PLANEBACK ) ? -surf->plane->normal : surf->plane->normal;

	bool bAdvanceBatch = false;

	if( numVerts < 3 || numVerts > MAX_DECALVERTS )
		return;

	if( DecalBatch[num_batches].total_verts + numVerts > MAX_DECALVERTS
		|| DecalBatch[num_batches].numdecals >= MAX_DECALS_PER_BATCH )
		bAdvanceBatch = true;

	if( cached_decal_texture == -1 )
		cached_decal_texture = decal->texture;
	
	if( cached_decal_texture != decal->texture )
	{
		cached_decal_texture = decal->texture;
		bAdvanceBatch = true;
	}

	if( cached_brush_texture == -1 )
		cached_brush_texture = decal->psurface->texinfo->texture->gl_texturenum;

	if( cached_brush_texture != decal->psurface->texinfo->texture->gl_texturenum )
	{
		cached_brush_texture = decal->psurface->texinfo->texture->gl_texturenum;
		bAdvanceBatch = true;
	}

	if( cached_lightmap == -1 )
		cached_lightmap = tr.lightmaps[es->lightmaptexturenum].lightmap;
	
	if( cached_lightmap != tr.lightmaps[es->lightmaptexturenum].lightmap )
	{
		cached_lightmap = tr.lightmaps[es->lightmaptexturenum].lightmap;
		bAdvanceBatch = true;
	}

	if( cached_shader == -1 )
		cached_shader = decal->shaderNum;
	
	if( cached_shader != decal->shaderNum )
	{
		cached_shader = decal->shaderNum;
		bAdvanceBatch = true;
	}

	if( bAdvanceBatch )
		num_batches++;

	const int B = num_batches; // batch ID

	DecalBatch[B].texnum = cached_decal_texture;
	DecalBatch[B].lightmap_texnum = cached_lightmap;
	DecalBatch[B].brush_texnum = cached_brush_texture;
	DecalBatch[B].shader = cached_shader;
	DecalBatch[B].bUsed = true;
	DecalBatch[B].arrayfirsts[DecalBatch[B].numdecals] = DecalBatch[B].total_verts;
	DecalBatch[B].numverts[DecalBatch[B].numdecals] = numVerts;

	for( int i = DecalBatch[B].total_verts; i < DecalBatch[B].total_verts + numVerts; i++, v += VERTEXSIZE )
	{
		s = (DotProductA( v, tex->vecs[0] ) + tex->vecs[0][3]) / tex->texture->width;
		t = (DotProductA( v, tex->vecs[1] ) + tex->vecs[1][3]) / tex->texture->height;
		R_LightmapCoords( surf, v, lmcoord0, 0 ); // styles 0-1
		R_LightmapCoords( surf, v, lmcoord1, 2 ); // styles 2-3
		DecalBatch[B].decal_verts[i].texcoord0.Init( v[3], v[4], s, t );
		DecalBatch[B].decal_verts[i].texcoord1 = lmcoord0;
		DecalBatch[B].decal_verts[i].texcoord2 = lmcoord1;
		memcpy( DecalBatch[B].decal_verts[i].lightstyles, surf->styles, 4 );

		if( !CVAR_TO_BOOL( r_polyoffset ) )
			DecalBatch[B].decal_verts[i].position = Vector( v ) + normal * 0.05;
		else DecalBatch[B].decal_verts[i].position = Vector( v ) + normal * 0.1f;
	}

	DecalBatch[B].total_verts += numVerts;
	DecalBatch[B].numdecals++;
}

//============================================================================================
// PrepareSurfaceDecals: check each surface of the bmodel and add decals to a single list
//============================================================================================
void PrepareSurfaceDecals( msurface_t *fa, bool project )
{
	for( decal_t *p = fa->pdecals; p; p = p->pnext )
	{
		if( num_render_decals >= MAX_RENDER_DECALS )
			break;

		if( !p->texture || !p->psurface )
			continue;

		p->shaderNum = GL_UberShaderForBmodelDecal( p );
		decal_list[num_render_decals++] = p;
	}
}

//============================================================================================
// DrawDecalsBatch: draw all decals for specified bmodel
//============================================================================================
void DrawDecalsBatch( void )
{
	if( !tr.num_draw_decals )
		return;

	if( !decal_vao )
		R_CreateDecalsVAO();

	// reset cache
	cached_decal_texture = -1;
	cached_brush_texture = -1;
	cached_lightmap = -1;
	cached_shader = -1;
	num_render_decals = 0;

	int i;
	unsigned int k;
	const cl_entity_t *e = RI->currententity;
	ASSERT(e != NULL);

	if( e->curstate.rendermode == kRenderFade )
		return;
	
	for( i = 0; i < tr.num_draw_decals; i++ )
	{
		PrepareSurfaceDecals( tr.draw_decals[i], false );
	}

	if( num_render_decals == 0 )
		return;

	std::stable_sort( decal_list, decal_list + num_render_decals, SortDecals );

	num_batches = 0;
	for( i = 0; i < MAX_DECAL_BATCHES; i++ )
	{
		if( !DecalBatch[i].bUsed )
			break;

		DecalBatch[i].bUsed = false;
		DecalBatch[i].total_verts = 0;
		DecalBatch[i].numdecals = 0;
		DecalBatch[i].lightmap_texnum = 0;
		DecalBatch[i].texnum = 0;
	}

	for( k = 0; k < num_render_decals; k++ )
		AddDecalToBatch( decal_list[k] );

	GL_AlphaTest( GL_FALSE );
	GL_Blend( GL_TRUE );
	GL_BlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
	GL_DepthMask( GL_FALSE );

	if ((e->curstate.rendermode == kRenderTransTexture) || (e->curstate.rendermode == kRenderTransAdd))
		GL_Cull(GL_NONE);

	if (CVAR_TO_BOOL(r_polyoffset))
	{
		pglEnable(GL_POLYGON_OFFSET_FILL);
		pglPolygonOffset(-1.0f, -r_polyoffset->value);
	}

	pglBindVertexArray( decal_vao );
	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, decal_vbo );
	
	cached_shader = -1;
	cached_brush_texture = -1;
	cached_decal_texture = -1;
	cached_lightmap = -1;

	gl_state_t *glm = &tr.cached_state[e->hCachedMatrix];
	Vector4D fogParams[2];
	fogParams[0] = Vector4D( tr.fogColor[0], tr.fogColor[1], tr.fogColor[2], tr.fogDensity );
	fogParams[1] = Vector4D( RI->vieworg.x, RI->vieworg.y, RI->vieworg.z, 0.0f );

	for( k = 0; k <= num_batches; k++ )
	{
		if( !DecalBatch[k].bUsed || !DecalBatch[k].numdecals )
			continue;

		if( cached_shader != DecalBatch[k].shader )
		{
			GL_BindShader( &glsl_programs[DecalBatch[k].shader] );
			// update transformation matrix	
			pglUniformMatrix4fvARB( RI->currentshader->u_ModelMatrix, 1, GL_FALSE, &glm->modelMatrix[0] );
			pglUniform1fvARB( RI->currentshader->u_LightStyleValues, MAX_LIGHTSTYLES, &tr.lightstyles[0] );
			pglUniform4fvARB( RI->currentshader->u_FogParams, 2, &fogParams[0][0] );
			cached_shader = DecalBatch[k].shader;
		}

		if( cached_decal_texture != DecalBatch[k].texnum )
		{
			GL_Bind( GL_TEXTURE0, DecalBatch[k].texnum );
			cached_decal_texture = DecalBatch[k].texnum;
		}
		
		if( cached_brush_texture != DecalBatch[k].brush_texnum )
		{
			GL_Bind( GL_TEXTURE1, DecalBatch[k].brush_texnum );
			cached_brush_texture = DecalBatch[k].brush_texnum;
		}

		if( cached_lightmap != DecalBatch[k].lightmap_texnum )
		{
			GL_Bind( GL_TEXTURE2, DecalBatch[k].lightmap_texnum );
			cached_lightmap = DecalBatch[k].lightmap_texnum;
		}

		pglBufferDataARB( GL_ARRAY_BUFFER_ARB, sizeof( DecalBatch[k].decal_verts[0] ) * DecalBatch[k].total_verts, DecalBatch[k].decal_verts, GL_DYNAMIC_DRAW_ARB );
		pglMultiDrawArrays( GL_POLYGON, DecalBatch[k].arrayfirsts, DecalBatch[k].numverts, DecalBatch[k].numdecals );
		r_stats.c_decals += DecalBatch[k].numdecals;
		r_stats.dip_count++;
		r_stats.c_decals_batches++;
	}

	pglBindVertexArray( 0 );
	pglBindBufferARB( GL_ARRAY_BUFFER_ARB, 0 );

	// legacy code for decal lightpass. Needs to be rewritten.
	// ------------------------------
	if (R_CountPlights())
	{
		RI->objectMatrix = matrix4x4(e->origin, e->angles);	// FIXME

		for (i = 0; i < MAX_PLIGHTS; i++)
		{
			plight_t* pl = &cl_plights[i];

			if (pl->die < tr.time || !pl->radius || pl->culled)
				continue;

			if (!R_BeginDrawProjectionGLSL(pl, 0.5f))
				continue;

			for( int k = 0; k < tr.num_draw_decals; k++ )
			{
				DrawSurfaceDecalsLightPass( tr.draw_decals[k] );
			}

			R_EndDrawProjectionGLSL();
		}
	}
	// ------------------------------

	GL_DepthMask(GL_TRUE);
	GL_Blend( GL_FALSE );

	if (CVAR_TO_BOOL(r_polyoffset))
		pglDisable(GL_POLYGON_OFFSET_FILL);

	if( (e->curstate.rendermode == kRenderTransTexture) || (e->curstate.rendermode == kRenderTransAdd) )
		GL_Cull(GL_FRONT);

	GL_SelectTexture(glConfig.max_texture_units - 1); // force to cleanup all the units
	GL_CleanUpTextureUnits(0);
	GL_BindShader(NULL);
}