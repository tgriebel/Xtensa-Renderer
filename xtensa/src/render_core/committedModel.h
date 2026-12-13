#pragma once

#include <cstdint>
#include <cassert>
#include <SysCore/bitArray.h>
#include <GfxCore/math/matrix.h>

#define SHADER_STRUCTS_CPP
#include "../../shaders/gpuShared.h" // MaxSurfaces, gpuSurface_t

using slotIndex_t = int32_t;
const static slotIndex_t	UnusedSlot = -1;

// Ensures stable indexing for models/surfaces across frames
class CommittedModelRegistry
{
private:
	struct committedModelSlot_t
	{
		uint64_t	key;
		slotIndex_t	baseSlot;
		uint32_t	surfCount;
	};

	const static uint32_t		SlotMapCapacity = ( MaxSurfaces * 4 );
	static_assert( SlotMapCapacity > MaxSurfaces, "SlotMapCapacity must stay comfortably above MaxSurfaces for a usable load factor" );
	committedModelSlot_t		slotMap[ SlotMapCapacity ];

	SysCore::BitArray			allocatedSlots{ MaxSurfaces };
	SysCore::BitArray			initializedSlots{ MaxSurfaces };

	gpuSurface_t				surfaceData[ MaxSurfaces ];

	slotIndex_t AllocateBlock( const uint32_t count );

public:
	CommittedModelRegistry();

	slotIndex_t AssignSlotBlock( const uint64_t entityId, const uint32_t surfCount, const bool forceFlush = false );

	void SetSurfaceTransform( const slotIndex_t slot, const mat4x4f& modelMatrix, const uint16_t envMapId, const uint16_t diffuseIblId, const uint32_t materialId );
	void SetSurfaceUpload( const slotIndex_t slot, const uint32_t vertexOffset, const uint32_t firstIndex );

	inline const gpuSurface_t* SurfaceData() const
	{
		return &surfaceData[ 0 ];
	}
};
