#pragma once

#include <GfxCore/math/matrix.h>
#include <GfxCore/primitives/aabb.h>
#include <SysCore/handle.h>

enum entityFlags_t
{
	ENT_FLAG_NONE			= 0,
	ENT_FLAG_SELECTABLE		= ( 1 << 0 ),
	ENT_FLAG_NO_DRAW		= ( 1 << 1 ),
	ENT_FLAG_NO_SHADOWS		= ( 1 << 2 ),
	ENT_FLAG_WIREFRAME		= ( 1 << 3 ),
	ENT_FLAG_DEBUG			= ( 1 << 4 ),
	ENT_FLAG_CAMERA_LOCKED	= ( 1 << 5 ),
};

class Entity
{
public:
	Entity();
	Entity( const Entity& ent );

	std::string		name;
	bool			outline;
	hdl_t			modelHdl;
	hdl_t			materialHdl;

	hdl_t			envMap;
	hdl_t			diffuseIblMap;
	float			alpha; // Per-surface opacity multiplier -- independent of the (possibly shared) material

	hdl32_t			GetUniqueId() const { return uniqueId; }

	AABB			GetLocalBounds() const;
	void			ClearBounds();
	void			ExpandBounds( const AABB& bounds );
	vec3f			GetOrigin() const;
	void			SetOrigin( const vec3f& origin );
	vec3f			GetScale() const;
	void			SetScale( const vec3f& scale );
	mat4x4f			GetRotation() const;
	void			SetRotation( const vec3f& xyzDegrees );
	mat4x4f			GetMatrix() const;
	void			SetFlag( const entityFlags_t flag );
	void			SetSortOrder( const int8_t order );
	int8_t			GetSortOrder() const;
	void			ClearFlag( const entityFlags_t flag );
	bool			HasFlag( const entityFlags_t flag ) const;

private:
	hdl32_t			uniqueId;
	entityFlags_t	flags;
	mat4x4f			orientation;
	mat4x4f			scale;
	vec4f			translation;
	AABB			bounds;
	int8_t			sortOrder;
};
