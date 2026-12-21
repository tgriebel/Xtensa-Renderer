#pragma once

#include <cstdint>
#include <cassert>
#include <SysCore/bitArray.h>
#include <SysCore/handle.h>
#include <GfxCore/math/matrix.h>

#define SHADER_STRUCTS_CPP
#include "../../shaders/gpuShared.h" // MaxSurfaces, gpuSurface_t

enum class slotIndex_t : int32_t {};
DEFINE_ENUM_INDEX_OPERATORS( slotIndex_t, int32_t )

constexpr slotIndex_t UnusedSlot = static_cast<slotIndex_t>( -1 );

class Entity;

enum class renderFlags_t : uint32_t;

renderFlags_t GetRenderFlagsFromEntity( const Entity& ent );

// Committed entities are objects that are visible to the renderer
// Since they update at lower frequency than frame-to-frame, they are retained

struct drawSurfInstance_t
{
	mat4x4f		modelMatrix;
	uint16_t	envMapId;
	uint16_t	diffuseIblId;
	uint32_t	materialId;
	uint32_t	vertexOffset;
	uint32_t	firstIndex;
};


// Forware-declared for `CommittedModel` friend-relation
class CommittedEntityRegistry;


// Entities are 1:1 with models with now, but eventially will be 1:N
class CommittedModel
{
private:
	uint64_t		key;
	slotIndex_t		baseSlot;
	uint32_t		surfCount;
	renderFlags_t	flags;
	hdl_t			materialHdl;

public:

	[[nodiscard]]
	inline uint32_t GetSurfCount() const
	{
		return surfCount;
	}


	[[nodiscard]]
	inline renderFlags_t GetRenderFlags() const
	{
		return flags;
	}


	[[nodiscard]]
	inline hdl_t GetMaterialHandle() const
	{
		return materialHdl;
	}

	friend CommittedEntityRegistry;
};


class CommittedEntityRegistry
{
private:
	const static int32_t		Capacity = ( MaxSurfaces * 4 );
	static_assert( Capacity > MaxSurfaces, "Capacity must stay comfortably above MaxSurfaces for a usable load factor" );

	CommittedModel				committedModels[ Capacity ];

	SysCore::BitArray			allocatedSlots{ MaxSurfaces };
	SysCore::BitArray			initializedSlots{ MaxSurfaces };

	gpuSurface_t				surfaceData[ MaxSurfaces ];

	slotIndex_t AllocateBlock( const uint32_t count );

public:
	CommittedEntityRegistry();

	slotIndex_t AssignSlotBlock( const Entity& entity, const bool forceFlush = false );

	void GetModelAtIndex( const int32_t index, const CommittedModel** outModel ) const;

	void CommitSurface( const slotIndex_t slot, const drawSurfInstance_t& instance );

	void UpdateSurfaceTransform( const slotIndex_t slot, const mat4x4f& modelMatrix );

	inline const gpuSurface_t* SurfaceData() const
	{
		return &surfaceData[ 0 ];
	}

	inline uint32_t AllocatedSlotCount() const
	{
		return allocatedSlots.Count();
	}
};
