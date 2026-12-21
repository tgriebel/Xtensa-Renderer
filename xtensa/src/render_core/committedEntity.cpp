#include <cstring>
#include "committedEntity.h"
#include "../scene/entity.h"
#include "../globals/common.h"
#include "../globals/assetDefs.h"
#include "../asset_types/Model.h"
#include "../asset_types/assetLib.h"


renderFlags_t GetRenderFlagsFromEntity( const Entity& ent )
{
	renderFlags_t renderFlags = renderFlags_t::NONE;

	if( ent.HasFlag( ENT_FLAG_NO_SHADOWS ) )
	{
		renderFlags |= renderFlags_t::NO_SHADOWS;
	}

	if( ent.HasFlag( ENT_FLAG_WIREFRAME ) )
	{
		renderFlags |= renderFlags_t::WIREFRAME;
		renderFlags |= renderFlags_t::SKIP_OPAQUE;
	}

	if( ent.HasFlag( ENT_FLAG_DEBUG ) )
	{
		renderFlags |= renderFlags_t::DEBUG_SOLID;
		renderFlags |= renderFlags_t::SKIP_OPAQUE;
	}

	return renderFlags;
}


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


slotIndex_t CommittedEntityRegistry::AssignSlotBlock( const Entity& entity, const bool forceFlush )
{
	const uint32_t entityId = entity.GetUniqueId().Get();

	Asset<Model>* modelAsset = ModelLib().Find( entity.GetModelHandle() );
	Model& model = modelAsset->Get();

	const uint32_t surfCount = model.surfCount;

	uint32_t index = static_cast<uint32_t>( entityId % SlotMapCapacity );
	for( uint32_t probe = 0; probe < SlotMapCapacity; ++probe )
	{
		committedEntitySlot_t& entry = slotMap[ index ];

		// Same entity, but surface allotment changed
		if( ( entry.baseSlot != UnusedSlot ) && ( entry.key == entityId ) )
		{
			if( forceFlush || ( surfCount > entry.surfCount ) )
			{
				entry.baseSlot = AllocateBlock( surfCount );
				entry.surfCount = surfCount;
			}
			return entry.baseSlot;
		}

		// New entity
		if( entry.baseSlot == UnusedSlot )
		{
			entry.key = entityId;
			entry.baseSlot = AllocateBlock( surfCount );
			entry.surfCount = surfCount;
			entry.flags = GetRenderFlagsFromEntity( entity );
			entry.materialHdl = entity.GetMaterialHandle();

			return entry.baseSlot;
		}
		index = ( index + 1 ) % SlotMapCapacity;
	}
	assert( false ); // SlotMap is full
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
	const mat4x4f transposed = instance.modelMatrix.Transpose(); // GPU expects column-major order

	gpuSurface_t& surface = surfaceData[ slot ];
	surface.prevModel = initializedSlots.IsSet( slot ) ? surface.model : transposed;
	surface.model = transposed;
	surface.envCubeId = instance.envMapId;
	surface.diffuseIblCubeId = instance.diffuseIblId;
	surface.materialId = instance.materialId;
	surface.vertexOffset = instance.vertexOffset;
	surface.firstIndex = instance.firstIndex;

	initializedSlots.Set( slot );
}
