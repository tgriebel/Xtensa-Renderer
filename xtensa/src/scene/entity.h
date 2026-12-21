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
	ENT_FLAG_OUTLINE		= ( 1 << 6 ),
};

class Entity
{
public:
	Entity();
	Entity( const Entity& ent );

	std::string		name;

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

	hdl_t			GetModelHandle() const { return modelHdl; }
	void			SetModelHandle( const hdl_t hdl );
	hdl_t			GetMaterialHandle() const { return materialHdl; }
	void			SetMaterialHandle( const hdl_t hdl );
	void			GetIblMaps( hdl_t& outEnv, hdl_t& outDiffuseIbl ) const { outEnv = envMap; outDiffuseIbl = diffuseIblMap; }
	void			SetIblMaps( const hdl_t env, const hdl_t diffuseIbl );

	bool			NeedsRenderUpdate() const { return renderDataDirty; }
	void			MarkRenderUpdate() const { renderDataDirty = false; }

	bool			NeedsTransformUpdate() const { return transformDirty; }
	void			MarkTransformUpdate() const { transformDirty = false; }

private:
	hdl32_t			uniqueId;
	entityFlags_t	flags;
	mat4x4f			orientation;
	mat4x4f			scale;
	vec4f			translation;
	AABB			bounds;
	int8_t			sortOrder;

	hdl_t			modelHdl;
	hdl_t			materialHdl;
	hdl_t			envMap;
	hdl_t			diffuseIblMap;

	mutable bool	renderDataDirty = true;
	mutable bool	transformDirty = true;
};
