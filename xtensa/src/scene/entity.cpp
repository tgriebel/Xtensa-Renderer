#include "entity.h"
#include "sceneBase.h"
#include <gfxcore/core/util.h>
#include <gfxcore/primitives/geom.h>

Entity::Entity()
{
	orientation = mat4x4f( 1.0f );
	scale = mat4x4f( 1.0f );
	translation = vec4f( 0.0f );
	modelHdl = INVALID_HDL;
	materialHdl = INVALID_HDL;
	flags = ENT_FLAG_NONE;
	outline = false;
	sortOrder = 0;

	envMap = INVALID_HDL;
	diffuseIblMap = INVALID_HDL;
	alpha = 1.0f;

	uniqueId = Scene::GenerateUniqueHandle();
}


Entity::Entity( const Entity& ent )
{
	orientation = ent.orientation;
	scale = ent.scale;
	translation = ent.translation;
	modelHdl = ent.modelHdl;
	materialHdl = ent.materialHdl;
	flags = ent.flags;
	outline = ent.flags;
	envMap = ent.envMap;
	diffuseIblMap = ent.diffuseIblMap;
	alpha = ent.alpha;

	uniqueId = Scene::GenerateUniqueHandle();
}


AABB Entity::GetLocalBounds() const
{
	return bounds;
}


void Entity::ClearBounds()
{
	bounds.Clear();
}


void Entity::ExpandBounds( const AABB& modelBounds )
{
	bounds.Expand( modelBounds.GetMin() );
	bounds.Expand( modelBounds.GetMax() );
}


vec3f Entity::GetOrigin() const
{
	return vec3f( translation.xyz );
}


vec3f Entity::GetScale() const
{
	return vec3f( scale[0][0], scale[1][1], scale[2][2] );
}


void Entity::SetOrigin( const vec3f& origin )
{
	translation[0] = origin[ 0 ];
	translation[1] = origin[ 1 ];
	translation[2] = origin[ 2 ];
}


void Entity::SetScale( const vec3f& s )
{
	scale[ 0 ][ 0 ] = s[ 0 ];
	scale[ 1 ][ 1 ] = s[ 1 ];
	scale[ 2 ][ 2 ] = s[ 2 ];
	scale[ 3 ][ 3 ] = 1.0f;
}


mat4x4f Entity::GetRotation() const
{
	return orientation;
}


void Entity::SetRotation( const vec3f& xyzDegrees )
{
	orientation = ComputeRotationZYX( xyzDegrees[ 0 ], xyzDegrees[ 1 ], xyzDegrees[ 2 ] );
}


mat4x4f Entity::GetMatrix() const
{
	mat4x4f result;
	result = orientation * scale;
	result[ 0 ][ 3 ] = translation[ 0 ];
	result[ 1 ][ 3 ] = translation[ 1 ];
	result[ 2 ][ 3 ] = translation[ 2 ];
	result[ 3 ][ 3 ] = HasFlag( ENT_FLAG_CAMERA_LOCKED ) ? 0.0f : 1.0f;
	return result;
}


void Entity::SetFlag( const entityFlags_t flag )
{
	flags = static_cast<entityFlags_t>( flags | flag );
}


void Entity::ClearFlag( const entityFlags_t flag )
{
	flags = static_cast<entityFlags_t>( flags & ~flag );
}


bool Entity::HasFlag( const entityFlags_t flag ) const
{
	return ( ( flags & flag ) != 0 );
}


void Entity::SetSortOrder( const int8_t order )
{
	sortOrder = order;
}


int8_t Entity::GetSortOrder() const
{
	return sortOrder;
}
