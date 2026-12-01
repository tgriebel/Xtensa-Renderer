#pragma once

#include <GfxCore/math/matrix.h>
#include <GfxCore/acceleration/aabb.h>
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
	ENT_FLAG_MINIMAP_ONLY	= ( 1 << 6 ),
	ENT_FLAG_NO_MINIMAP		= ( 1 << 7 ),
};

class Entity
{
public:
	Entity()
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

		hash = GenerateHash();
	}

	Entity( const Entity& ent )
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

		hash = GenerateHash();
	}

	std::string		name;
	bool			outline;
	hdl_t			modelHdl;
	hdl_t			materialHdl;

	hdl_t			envMap;
	hdl_t			diffuseIblMap;
	float			alpha; // Per-surface opacity multiplier -- independent of the (possibly shared) material

	hdl_t			GetHash() const { return hash; }

	AABB			GetLocalBounds() const;
	void			ClearBounds();
	void			ExpandBounds( const AABB& bounds );
	vec3f			GetOrigin() const;
	void			SetOrigin( const vec3f& origin );
	vec3f			GetScale() const;
	void			SetScale( const vec3f& scale );
	mat4x4f			GetRotation() const;
	void			SetRotation( const vec3f& xyzDegrees );
	void			SetOrientation( const mat4x4f& orientation ); // Direct basis assignment -- for billboarding and other non-Euler orientations
	mat4x4f			GetMatrix() const;
	void			SetFlag( const entityFlags_t flag );
	void			SetSortOrder( const int8_t order );
	int8_t			GetSortOrder() const;
	void			ClearFlag( const entityFlags_t flag );
	bool			HasFlag( const entityFlags_t flag ) const;

private:
	static hdl_t	GenerateHash();

	hdl_t			hash;
	entityFlags_t	flags;
	mat4x4f			orientation;
	mat4x4f			scale;
	vec4f			translation;
	AABB			bounds;
	int8_t			sortOrder;
};
