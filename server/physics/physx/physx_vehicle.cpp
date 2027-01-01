// queries and body settings used by func_car_new
#include "physx_impl.h"
#include "collision_filter_data.h"

#ifdef USE_PHYSICS_ENGINE

using namespace physx;

namespace
{
	// wheel rays see everything solid, except their own car and living characters
	class WheelRayFilter : public PxQueryFilterCallback
	{
	public:
		WheelRayFilter( const PxActor *self ) : m_self( self ) {}

		PxQueryHitType::Enum preFilter( const PxFilterData &, const PxShape *shape,
			const PxRigidActor *actor, PxHitFlags & ) override
		{
			if( actor == m_self || (shape->getFlags() & PxShapeFlag::eTRIGGER_SHAPE)
				|| (shape->getSimulationFilterData().word0 & k_FilterCharacter) )
				return PxQueryHitType::eNONE;
			return PxQueryHitType::eBLOCK;
		}

		PxQueryHitType::Enum postFilter( const PxFilterData &, const PxQueryHit & ) override
		{
			return PxQueryHitType::eBLOCK;
		}

	private:
		const PxActor *m_self;
	};
}

// is there room for a box here? Sees vehicles and the world
bool CPhysicPhysX::SpotIsFree( const Vector &center, const Vector &halfExtents )
{
	if( !m_pScene )
		return true;

	WheelRayFilter filter( NULL );
	PxQueryFilterData data( PxQueryFlag::eSTATIC | PxQueryFlag::eDYNAMIC | PxQueryFlag::ePREFILTER | PxQueryFlag::eANY_HIT );
	PxOverlapBuffer hit;

	return !m_pScene->overlap( PxBoxGeometry( halfExtents.x, halfExtents.y, halfExtents.z ),
		PxTransform( PxVec3( center.x, center.y, center.z )), hit, data, &filter );
}

// pose between "previous" and the actor's current one, by how far we are into the next step
void CPhysicPhysX::BlendTransform( CBaseEntity *pEntity, const matrix4x4 &previous, matrix4x4 &out )
{
	PxActor *pActor = ActorFromEntity( pEntity );
	PxRigidActor *pRigid = pActor ? pActor->is<PxRigidActor>() : NULL;
	if( !pRigid )
		return;

	float mat[16];
	matrix4x4( previous ).CopyToArray( mat );
	PxTransform from = PxTransform( PxMat44( mat ) );
	from.q.normalize();
	PxTransform to = pRigid->getGlobalPose();

	float t = bound( 0.0f, (float)(m_flAccumulator * 100.0), 1.0f ); // steps are 1/100 s
	if( (to.p - from.p).magnitudeSquared() > 100.0f * 100.0f )
		t = 1.0f; // it was teleported

	const float sign = from.q.dot( to.q ) < 0.0f ? -1.0f : 1.0f;
	PxTransform pose( from.p + (to.p - from.p) * t, (from.q * (1.0f - t) + to.q * (t * sign)).getNormalized( ));
	PxMat44 poseMat( pose );
	out = matrix4x4( const_cast<float *>( poseMat.front( )));
}

bool CPhysicPhysX::RayCast( CBaseEntity *pIgnore, const Vector &start, const Vector &end, float &fraction, Vector &normal )
{
	const Vector delta = end - start;
	const float length = delta.Length();
	if( !m_pScene || length <= 0.0f )
		return false;

	const Vector dir = delta / length;
	WheelRayFilter filter( ActorFromEntity( pIgnore ));
	PxQueryFilterData data( PxQueryFlag::eSTATIC | PxQueryFlag::eDYNAMIC | PxQueryFlag::ePREFILTER );
	PxRaycastBuffer hit;

	if( !m_pScene->raycast( PxVec3( start.x, start.y, start.z ), PxVec3( dir.x, dir.y, dir.z ), length, hit,
		PxHitFlag::eDEFAULT, data, &filter ))
		return false;

	fraction = hit.block.distance / length;
	normal = Vector( hit.block.normal.x, hit.block.normal.y, hit.block.normal.z );
	return true;
}

// a unit wheel (radius 1, axle along Y from -1 to 1), scaled when used
PxConvexMesh *CPhysicPhysX::WheelMesh( void )
{
	if( m_pWheelMesh )
		return m_pWheelMesh;

	const int segments = 24;
	PxVec3 points[segments * 2];
	for( int i = 0; i < segments; i++ )
	{
		const float a = i * PxTwoPi / segments;
		points[i * 2] = PxVec3( PxSin( a ), -1.0f, PxCos( a ));
		points[i * 2 + 1] = PxVec3( PxSin( a ), 1.0f, PxCos( a ));
	}

	PxConvexMeshDesc desc;
	desc.points.count = segments * 2;
	desc.points.stride = sizeof( PxVec3 );
	desc.points.data = points;
	desc.flags = PxConvexFlag::eCOMPUTE_CONVEX;

	m_pWheelMesh = m_pCooking->createConvexMesh( desc, m_pPhysics->getPhysicsInsertionCallback( ));
	return m_pWheelMesh;
}

// how far down the wheel can travel from "center" before it touches something
bool CPhysicPhysX::WheelCast( CBaseEntity *pIgnore, const Vector &center, const Vector &axle, const Vector &up,
	float radius, float width, float drop, float &distance, Vector &point, Vector &normal )
{
	PxConvexMesh *pMesh = m_pScene ? WheelMesh() : NULL;
	if( !pMesh )
		return false;

	// the cylinder's axis follows the axle, which may be tilted
	const Vector left = axle.Normalize();
	const Vector ahead = CrossProduct( left, up ).Normalize();
	const Vector top = CrossProduct( ahead, left );
	const PxMat33 axes( PxVec3( ahead.x, ahead.y, ahead.z ), PxVec3( left.x, left.y, left.z ), PxVec3( top.x, top.y, top.z ));
	const PxTransform pose( PxVec3( center.x, center.y, center.z ), PxQuat( axes ).getNormalized( ));
	const PxConvexMeshGeometry wheel( pMesh, PxMeshScale( PxVec3( radius, width * 0.5f, radius ), PxQuat( PxIdentity )));

	WheelRayFilter filter( ActorFromEntity( pIgnore ));
	PxQueryFilterData data( PxQueryFlag::eSTATIC | PxQueryFlag::eDYNAMIC | PxQueryFlag::ePREFILTER );
	PxSweepBuffer hit;

	if( !m_pScene->sweep( wheel, pose, PxVec3( -up.x, -up.y, -up.z ), drop, hit, PxHitFlag::eDEFAULT, data, &filter ))
		return false;

	if( !hit.block.hadInitialOverlap( ))
	{
		distance = hit.block.distance;
		point = Vector( hit.block.position.x, hit.block.position.y, hit.block.position.z );
		normal = Vector( hit.block.normal.x, hit.block.normal.y, hit.block.normal.z );
		return true;
	}

	// already touching at the top: the sweep can't say where, so ask a ray.
	// This also ignores walls that only touch the side of the wheel
	float fraction;
	const float length = drop + radius;
	if( !RayCast( pIgnore, center, center - up * length, fraction, normal ))
		return false;

	distance = length * fraction - radius;
	point = center - up * (length * fraction);
	return true;
}

static PxRigidBody *ToRigidBody( PxActor *pActor )
{
	return pActor ? pActor->is<PxRigidBody>() : NULL;
}

void CPhysicPhysX::GetPointVelocity( CBaseEntity *pEntity, const Vector &point, Vector &velocity )
{
	PxRigidBody *pBody = ToRigidBody( ActorFromEntity( pEntity ));
	if( !pBody )
		return;

	const PxVec3 v = PxRigidBodyExt::getVelocityAtPos( *pBody, PxVec3( point.x, point.y, point.z ));
	velocity = Vector( v.x, v.y, v.z );
}

float CPhysicPhysX::GetMass( CBaseEntity *pEntity )
{
	PxRigidBody *pBody = ToRigidBody( ActorFromEntity( pEntity ));
	return pBody ? pBody->getMass() : 0.0f;
}

void CPhysicPhysX::SetCenterOfMass( CBaseEntity *pEntity, const Vector &localPos )
{
	PxRigidBody *pBody = ToRigidBody( ActorFromEntity( pEntity ));
	if( !pBody )
		return;

	PxTransform com = pBody->getCMassLocalPose();
	com.p = PxVec3( localPos.x, localPos.y, localPos.z );
	pBody->setCMassLocalPose( com );

	// if something ends up inside the car, push it out gently instead of launching the car
	pBody->setMaxDepenetrationVelocity( 200.0f );

	// mark it as a vehicle (players don't push it) and let the body slide, so it can't hang on its belly
	if( !m_pVehicleMaterial )
	{
		m_pVehicleMaterial = m_pPhysics->createMaterial( 0.1f, 0.1f, 0.1f );
		m_pVehicleMaterial->setFrictionCombineMode( PxCombineMode::eMIN );
	}

	PxShape *shapes[8];
	const PxU32 count = pBody->getShapes( shapes, 8 );
	for( PxU32 i = 0; i < count; i++ )
	{
		PxFilterData filterData = shapes[i]->getSimulationFilterData();
		filterData.word0 |= k_FilterVehicle;
		shapes[i]->setSimulationFilterData( filterData );
		shapes[i]->setMaterials( &m_pVehicleMaterial, 1 );
	}
}

#endif // USE_PHYSICS_ENGINE
