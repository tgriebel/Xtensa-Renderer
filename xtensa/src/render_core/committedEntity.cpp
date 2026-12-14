#include <cstring>
#include "committedEntity.h"

CommittedEntityRegistry::CommittedEntityRegistry()
{
	for( uint32_t i = 0; i < SlotMapCapacity; ++i ) {
		slotMap[ i ].baseSlot = UnusedSlot;
	}
	memset( surfaceData, 0, sizeof( surfaceData ) );
}


slotIndex_t CommittedEntityRegistry::AllocateBlock( const uint32_t count )
{
	const slotIndex_t base = static_cast<slotIndex_t>( allocatedSlots.Count() );
	assert( ( static_cast<uint32_t>( base ) + count ) <= MaxSurfaces );

	for( uint32_t i = 0; i < count; ++i ) {
		allocatedSlots.Set( static_cast<uint32_t>( base ) + i );
	}
	return base;
}


slotIndex_t CommittedEntityRegistry::AssignSlotBlock( const uint64_t entityId, const uint32_t surfCount, const bool forceFlush )
{
	uint32_t index = static_cast<uint32_t>( entityId % SlotMapCapacity );
	for( uint32_t probe = 0; probe < SlotMapCapacity; ++probe )
	{
		committedEntitySlot_t& entry = slotMap[ index ];
		if( ( entry.baseSlot != UnusedSlot ) && ( entry.key == entityId ) )
		{
			if( forceFlush || ( surfCount > entry.surfCount ) )
			{
				entry.baseSlot = AllocateBlock( surfCount );
				entry.surfCount = surfCount;
			}
			return entry.baseSlot;
		}
		if( entry.baseSlot == UnusedSlot )
		{
			entry.key = entityId;
			entry.baseSlot = AllocateBlock( surfCount );
			entry.surfCount = surfCount;
			return entry.baseSlot;
		}
		index = ( index + 1 ) % SlotMapCapacity;
	}
	assert( false ); // slotMap is full -- see SlotMapCapacity
	return UnusedSlot;
}


void CommittedEntityRegistry::UpdateSurfaceTransform( const slotIndex_t slot, const mat4x4f& modelMatrix )
{
	gpuSurface_t& surface = surfaceData[ slot ];

	const mat4x4f transposed = modelMatrix.Transpose(); // GPU expects column-major order
	surface.prevModel = initializedSlots.IsSet( slot ) ? surface.model : transposed;
	surface.model = transposed;

	initializedSlots.Set( slot );
}


void CommittedEntityRegistry::CommitSurface( const slotIndex_t slot, const drawSurfInstance_t& instance )
{
	UpdateSurfaceTransform( slot, instance.modelMatrix );

	gpuSurface_t& surface = surfaceData[ slot ];
	surface.envCubeId = instance.envMapId;
	surface.diffuseIblCubeId = instance.diffuseIblId;
	surface.materialId = instance.materialId;
	surface.vertexOffset = instance.vertexOffset;
	surface.firstIndex = instance.firstIndex;

	initializedSlots.Set( slot );
}
