#include "committedModel.h"

CommittedModelRegistry::CommittedModelRegistry()
{
	for( uint32_t i = 0; i < SlotMapCapacity; ++i ) {
		slotMap[ i ].baseSlot = UnusedSlot;
	}
}


slotIndex_t CommittedModelRegistry::AllocateBlock( const uint32_t count )
{
	const slotIndex_t base = static_cast<slotIndex_t>( allocatedSlots.Count() );
	assert( ( static_cast<uint32_t>( base ) + count ) <= MaxSurfaces );

	for( uint32_t i = 0; i < count; ++i ) {
		allocatedSlots.Set( static_cast<uint32_t>( base ) + i );
	}
	return base;
}


slotIndex_t CommittedModelRegistry::AssignSlotBlock( const uint64_t entityId, const uint32_t surfCount, const bool forceFlush )
{
	uint32_t index = static_cast<uint32_t>( entityId % SlotMapCapacity );
	for( uint32_t probe = 0; probe < SlotMapCapacity; ++probe )
	{
		committedModelSlot_t& entry = slotMap[ index ];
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
