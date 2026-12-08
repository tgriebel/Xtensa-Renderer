#pragma once

#include <cstdint>
#include <cassert>
#include <SysCore/bitArray.h>
#include <GfxCore/math/matrix.h>

#define SHADER_STRUCTS_CPP
#include "../../shaders/gpuShared.h" // Only needed for `MaxSurfaces`

using slotIndex_t = int32_t;
const static slotIndex_t	UnusedSlot = -1;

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

	slotIndex_t AllocateBlock( const uint32_t count );

public:
	CommittedModelRegistry();

	slotIndex_t AssignSlotBlock( const uint64_t entityId, const uint32_t surfCount, const bool forceFlush = false );
};
