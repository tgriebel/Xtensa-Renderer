#pragma once

#include <cstdint>
#include <cassert>
#include <SysCore/bitArray.h>
#include <SysCore/handle.h>
#include <GfxCore/math/matrix.h>

#define SHADER_STRUCTS_CPP
#include "../../shaders/gpuShared.h" // MaxSurfaces, gpuSurface_t

using slotIndex_t = int32_t;
const static slotIndex_t UnusedSlot = -1;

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


class CommittedEntityRegistry
{
private:
	struct committedEntitySlot_t
	{
		uint64_t		key;
		slotIndex_t		baseSlot;
		uint32_t		surfCount;
		renderFlags_t	flags;
		hdl_t			materialHdl;
	};

	const static uint32_t		SlotMapCapacity = ( MaxSurfaces * 4 );
	static_assert( SlotMapCapacity > MaxSurfaces, "SlotMapCapacity must stay comfortably above MaxSurfaces for a usable load factor" );
	committedEntitySlot_t		slotMap[ SlotMapCapacity ];

	SysCore::BitArray			allocatedSlots{ MaxSurfaces };
	SysCore::BitArray			initializedSlots{ MaxSurfaces };

	gpuSurface_t				surfaceData[ MaxSurfaces ];

	slotIndex_t AllocateBlock( const uint32_t count );

public:
	CommittedEntityRegistry();

	slotIndex_t AssignSlotBlock( const Entity& entity, const bool forceFlush = false );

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
