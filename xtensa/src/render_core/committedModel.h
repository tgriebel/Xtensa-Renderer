#pragma once

#include <cstdint>
#include <cassert>
#include <SysCore/bitArray.h>
#include <GfxCore/math/matrix.h>

#define SHADER_STRUCTS_CPP
#include "../../shaders/gpuShared.h" // MaxSurfaces, gpuSurface_t

using slotIndex_t = int32_t;
const static slotIndex_t	UnusedSlot = -1;

// Pure parameter bundle for CommitSurface() -- not stored anywhere, just saves that call
// from carrying six loose arguments.
struct drawSurfInstance_t
{
	mat4x4f		modelMatrix;
	uint16_t	envMapId;
	uint16_t	diffuseIblId;
	uint32_t	materialId;
	uint32_t	vertexOffset;
	uint32_t	firstIndex;
};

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

	void CommitSurface( const slotIndex_t slot, const drawSurfInstance_t& instance );

	inline const gpuSurface_t* SurfaceData() const
	{
		return &surfaceData[ 0 ];
	}
};
