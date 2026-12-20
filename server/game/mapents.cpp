//=======================================================================
//			Copyright (C) XashXT Group 2011
//		         	mapents.cpp - spawn map entities 
//=======================================================================

#include "extdll.h"
#include "util.h"
#include "cbase.h"

struct CSpawnEntry
{
	CBaseEntity *m_pEntity;
	int m_nDepth; // parent depth
	int m_nIndex; // order in the map file (keeps the sort stable)
};

#define MAX_ENT_KEYVALUES	256	// per one entity
#define MAX_HIERARCHY_DEPTH	128	// anything deeper is considered a parenting loop

// creates an entity by string name, but does not spawn it
CBaseEntity *CreateEntityByName( const char *className, entvars_t *pev )
{
	return EntityFactoryDictionary()->Create( className, pev );
}

void CheckForMultipleParents( CBaseEntity *pEntity, CBaseEntity *pParent )
{
	bool bShownMessage = false;
	CBaseEntity *pSrcParent = pParent;

	while( (pParent = UTIL_FindEntityByTargetname( pParent, STRING( pEntity->m_iParent ) )) != NULL )
	{
		if( bShownMessage )
			ALERT( at_console, "," );

		if( !bShownMessage )
		{
			ALERT( at_warning, "Entity %s[%d] (name: %s) has multiple parent [%s]:", pEntity->GetClassname(), pEntity->entindex(), pEntity->GetTargetname(), pSrcParent->GetDebugName() );
			ALERT( at_console, " %s[%d],", pSrcParent->GetClassname(), pSrcParent->entindex() );
			bShownMessage = true;
		}
		ALERT( at_console, " %s[%d]", pParent->GetClassname(), pParent->entindex() );
	}

	if( bShownMessage )
		ALERT( at_console, "\n" );
}

static int ED_CompareByHierarchyDepth( const void *p1, const void *p2 )
{
	const CSpawnEntry *pEnt1 = (const CSpawnEntry *)p1;
	const CSpawnEntry *pEnt2 = (const CSpawnEntry *)p2;

	if( pEnt1->m_nDepth != pEnt2->m_nDepth )
		return (pEnt1->m_nDepth > pEnt2->m_nDepth) ? 1 : -1;

	// qsort isn't stable, so keep the original map order for equal depths
	if( pEnt1->m_nIndex != pEnt2->m_nIndex )
		return (pEnt1->m_nIndex > pEnt2->m_nIndex) ? 1 : -1;

	return 0;
}

static int ED_ComputeSpawnHierarchyDepth_r( CBaseEntity *pEntity )
{
	if( !pEntity )
		return 1;

	int depth = 1;
	CBaseEntity *pCur = pEntity;

	while( pCur->m_iParent != iStringNull )
	{
		CBaseEntity *pParent = UTIL_FindEntityByTargetname( NULL, STRING( pCur->m_iParent ) );

		if( !pParent )
			break;

		if( pParent == pCur )
		{
			ALERT( at_warning, "LEVEL DESIGN ERROR: Entity %s is parented to itself!\n", pCur->GetTargetname() );
			pCur->m_iParent = iStringNull; // otherwise it will be linked with itself later
			break;
		}

		if( ++depth > MAX_HIERARCHY_DEPTH )
		{
			ALERT( at_warning, "LEVEL DESIGN ERROR: Entity %s[%d] (name: %s) has a parenting loop, parent removed!\n", pCur->GetClassname(), pCur->entindex(), pCur->GetTargetname() );
			pCur->m_iParent = iStringNull; // break the loop
			return ED_ComputeSpawnHierarchyDepth_r( pEntity ); // now it will terminate
		}

		pCur = pParent;
	}

	return depth;
}

static void ED_ComputeSpawnHierarchyDepth( CSpawnEntry *pSpawnList, int nEntities )
{
	// NOTE: This isn't particularly efficient, but so what? It's at the beginning of time
	// I did it this way because it simplified the parent setting in hierarchy (basically
	// eliminated questions about whether you should transform origin from global to local or not)
	for( int nEntity = 0; nEntity < nEntities; nEntity++ )
	{
		CBaseEntity *pEntity = pSpawnList[nEntity].m_pEntity;

		if( pEntity && !pEntity->IsDormant() )
			pSpawnList[nEntity].m_nDepth = ED_ComputeSpawnHierarchyDepth_r( pEntity );
		else
			pSpawnList[nEntity].m_nDepth = 1;
	}
}

/*
====================
ED_ParseEdict

Parses an edict out of the given string, returning the new position
ed should be a properly initialized empty edict.
====================
*/
CBaseEntity *ED_ParseEdict( char **pfile, edict_t *ent )
{
	KeyValueData pkvd[MAX_ENT_KEYVALUES]; // per one entity
	int i, numpairs = 0;
	const char *classname = NULL;
	char token[2048];
	bool bWarned = false;

	// go through all the dictionary pairs
	while( 1 )
	{
		char keyname[256];

		// parse key
		if( (*pfile = COM_ParseFile( *pfile, token )) == NULL )
			HOST_ERROR( "ED_ParseEdict: EOF without closing brace\n" );

		if( token[0] == '}' ) break; // end of desc

		Q_strncpy( keyname, token, sizeof( keyname ) );

		// parse value	
		if( (*pfile = COM_ParseFile( *pfile, token )) == NULL )
			HOST_ERROR( "ED_ParseEdict: EOF without closing brace\n" );

		if( token[0] == '}' )
			HOST_ERROR( "ED_ParseEdict: closing brace without data\n" );

		// ignore attempts to set key ""
		if( !keyname[0] ) continue;

		// "wad" field is completely ignored in XashXT
		if( !Q_strcmp( keyname, "wad" ) )
			continue;

		// ignore attempts to set value ""
		if( !token[0] ) continue;

		// too many pairs: keep parsing up to the closing brace, otherwise the rest
		// of this entity would be read as a new one
		if( numpairs >= MAX_ENT_KEYVALUES )
		{
			if( !bWarned )
			{
				ALERT( at_warning, "ED_ParseEdict: too many keyvalues (max %d), the rest is ignored\n", MAX_ENT_KEYVALUES );
				bWarned = true;
			}
			continue;
		}

		// create keyvalue strings
		pkvd[numpairs].szClassName = (char *)classname;	// unknown at this moment
		pkvd[numpairs].szKeyName = copystring( keyname );
		pkvd[numpairs].szValue = copystring( token );
		pkvd[numpairs].fHandled = false;

		if( !Q_strcmp( keyname, "classname" ) && classname == NULL )
			classname = pkvd[numpairs].szValue;
		numpairs++;
	}

	CBaseEntity *pEntity;
	if( !classname )
	{
		if( ent ) HOST_ERROR( "worldspawn has no classname\n" );

		ALERT( at_warning, "ED_ParseEdict: entity without classname skipped\n" );

		for( i = 0; i < numpairs; i++ )
		{
			freestring( pkvd[i].szKeyName );
			freestring( pkvd[i].szValue );
		}

		return NULL;
	}

	string_t iszClassName = ALLOC_STRING( classname ); // need to have a valid copy of this string
	classname = STRING( iszClassName ); // the original string is freed together with its keyvalue

	if( ent )
	{
		// initialize world
		pEntity = CreateEntityByName( STRING( iszClassName ), VARS( ent ) );

		// make sure that world is really initailized
		if( !pEntity ) HOST_ERROR( "Can't initialize world!\n" );
		pEntity->m_iParent = iStringNull; // don't allow a parent on the first entity (worldspawn)
	}
	else
	{
		// any other entity
		pEntity = CreateEntityByName( STRING( iszClassName ) );
	}

	if( !pEntity || ENT( pEntity )->free || FBitSet( pEntity->pev->flags, FL_KILLME ) )
	{
		// release allocated strings
		for( i = 0; i < numpairs; i++ )
		{
			freestring( pkvd[i].szKeyName );
			freestring( pkvd[i].szValue );
		}
		return NULL;
	}

	for( i = 0; i < numpairs; i++ )
	{
		if( !Q_strcmp( pkvd[i].szKeyName, "angle" ) )
		{
			float flYawAngle = Q_atof( pkvd[i].szValue );

			freestring( pkvd[i].szKeyName ); // will be replace with 'angles'
			freestring( pkvd[i].szValue ); // release old value, so we don't need these
			pkvd[i].szKeyName = copystring( "angles" );

			if( flYawAngle >= 0.0f )
				pkvd[i].szValue = copystring( va( "%g %g %g", pEntity->pev->angles.x, flYawAngle, pEntity->pev->angles.z ) );
			else if( flYawAngle == -1.0f )
				pkvd[i].szValue = copystring( "-90 0 0" );
			else if( flYawAngle == -2.0f )
				pkvd[i].szValue = copystring( "90 0 0" );
			else pkvd[i].szValue = copystring( "0 0 0" ); // technically an error
		}

		if( !Q_strcmp( pkvd[i].szKeyName, "light" ) )
		{
			freestring( pkvd[i].szKeyName );
			pkvd[i].szKeyName = copystring( "light_level" );
		}

		if( !pkvd[i].fHandled )
		{
			pkvd[i].szClassName = (char *)classname;
			DispatchKeyValue( pEntity->edict(), &pkvd[i] );
		}

		// no reason to keep this data
		freestring( pkvd[i].szKeyName );
		freestring( pkvd[i].szValue );
	}

	return pEntity;
}

int ED_SpawnEdict( edict_t *ent )
{
	if( DispatchSpawn( ent ) < 0 )
	{
		// game rejected the spawn and not marked for delete
		if( !FBitSet( ent->v.flags, FL_KILLME ) )
		{
			REMOVE_ENTITY( ent );
			return 0;
		}
	}
	return 1;
}

int DispatchSpawnEntities( const char *mapname, char *entities )
{
	if( !entities ) return 0; // probably this never happens

	char token[2048];
	int inhibited = 0;
	// the edict limit is set by the engine (max_edicts in gameinfo.txt)
	int nMaxSpawn = (gpGlobals->maxEntities > 1) ? gpGlobals->maxEntities : 1;
	CSpawnEntry *pSpawnList = new CSpawnEntry[nMaxSpawn];
	int nEntity, nEntities = 0;
	bool bCreateWorld = true;

	// parse ents
	while( (entities = COM_ParseFile( entities, token )) != NULL )
	{
		if( token[0] != '{' )
			HOST_ERROR( "ED_LoadFromFile: found %s when expecting {\n", token );

		edict_t *ent = NULL;

		if( bCreateWorld )
			ent = INDEXENT( 0 ); // already initialized by engine

		CBaseEntity *pEntity = ED_ParseEdict( &entities, ent );
		if( !pEntity )
		{
			if( bCreateWorld ) HOST_ERROR( "can't initialize the world\n" );
			continue;
		}

		if( pEntity->ObjectCaps() & FCAP_IGNORE_PARENT )
			pEntity->m_iParent = iStringNull; // clear parent for this entity

		if( bCreateWorld )
		{
			if( DispatchSpawn( ent ) < 0 )
				HOST_ERROR( "can't spawn the world\n" );
			bCreateWorld = false;
		}
		else if( pEntity->m_iParent == iStringNull && pEntity->pev->targetname == iStringNull )
		{
			// it's doesn't have parent and can't be parent himself
			// so we can spawn this immediately
			if( !ED_SpawnEdict( pEntity->edict() ) )
				inhibited++;
		}
		else
		{
			// queue up this entity for spawning
			if( nEntities >= nMaxSpawn )
			{
				ALERT( at_warning, "too many entities with parent or name (max %d), %s removed\n", nMaxSpawn, pEntity->GetClassname() );
				REMOVE_ENTITY( pEntity->edict() );
				inhibited++;
				continue;
			}

			pSpawnList[nEntities].m_pEntity = pEntity;
			pSpawnList[nEntities].m_nDepth = 0;
			pSpawnList[nEntities].m_nIndex = nEntities;
			nEntities++;
		}
	}

	ED_ComputeSpawnHierarchyDepth( pSpawnList, nEntities );

	// Sort the entities (other than the world) by hierarchy depth, in order to spawn them in
	// that order. This insures that each entity's parent spawns before it does so that
	// it can properly set up anything that relies on hierarchy.
	qsort( &pSpawnList[0], nEntities, sizeof( pSpawnList[0] ), ED_CompareByHierarchyDepth );

	// Set up entity movement hierarchy in reverse hierarchy depth order. This allows each entity
	// to use its parent's world spawn origin to calculate its local origin.
	for( nEntity = nEntities - 1; nEntity >= 0; nEntity-- )
	{
		CBaseEntity *pEntity = pSpawnList[nEntity].m_pEntity;

		if( pEntity && pEntity->m_iParent != iStringNull && !pEntity->HasAttachment() )
		{
			CBaseEntity *pParent = UTIL_FindEntityByTargetname( NULL, STRING( pEntity->m_iParent ) );

			if( pParent && pParent->edict() )
			{
				ALERT( at_aiconsole, "%s linked with %s\n", pEntity->GetClassname(), pParent->GetClassname() );
				pEntity->SetParent( pParent );
				CheckForMultipleParents( pEntity, pParent );
			}
		}
	}

	// Spawn all the entities in hierarchy depth order so that parents spawn before their children.
	for( nEntity = 0; nEntity < nEntities; nEntity++ )
	{
		CBaseEntity *pEntity = pSpawnList[nEntity].m_pEntity;

		if( pEntity )
		{
			if( !ED_SpawnEdict( pEntity->edict() ) )
			{
				// the entity was removed, don't touch it anymore
				pSpawnList[nEntity].m_pEntity = NULL;
				inhibited++;
			}
		}
	}

	// Set up last remaining entities that linked with model attachments
	for( nEntity = nEntities - 1; nEntity >= 0; nEntity-- )
	{
		CBaseEntity *pEntity = pSpawnList[nEntity].m_pEntity;

		// make sure this entity is really want attachement
		if( pEntity && pEntity->HasAttachment() )
		{
			ALERT( at_aiconsole, "%s attached with %s\n", pEntity->GetClassname(), STRING( pEntity->m_iParent ) );
			pEntity->SetParent( pEntity->m_iParent, 0 );
		}
	}

	delete[] pSpawnList;

	ALERT( at_console, "\n%i entities inhibited\n", inhibited );

	return 1; // done
}