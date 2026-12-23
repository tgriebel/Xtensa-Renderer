#include <cstring>
#include <SysCore/binarySearch.h>
#include "committedModelRegistry.h"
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

	if( ent.HasFlag( ENT_FLAG_OUTLINE ) )
	{
		renderFlags |= renderFlags_t::OUTLINE;
	}

	return renderFlags;
}


CommittedModelRegistry::CommittedModelRegistry()
{
	memset( surfaceData, 0, sizeof( surfaceData ) );
	memset( instanceData, 0, sizeof( instanceData ) );
}


bool CommittedModelRegistry::FindOrAllocateModelSlot( const uint32_t entityId, int32_t& outModelSlot )
{
	uint32_t foundIndex = 0;

	// 1. Find
	{
		auto GetEntityKey = []( const entitySlotMapEntry_t& entry )
			{
				return entry.entityId;
			};

		const uint32_t entityCount = static_cast<uint32_t>( entityModelSlotCount );

		const bool found = BinarySearch( entityModelSlots, entityCount, entityId, foundIndex, GetEntityKey );
		if( found )
		{
			outModelSlot = entityModelSlots[ foundIndex ].modelSlot;
			return false;
		}
	}

	// 2. Allocate
	{
		assert( entityModelSlotCount < MaxModels );
		assert( modelCount < MaxModels );

		const int32_t stopIndex = static_cast<int32_t>( foundIndex );

		// Sorted list insertion
		for( int32_t i = entityModelSlotCount; i > stopIndex; --i )
		{
			entityModelSlots[ i ] = entityModelSlots[ i - 1 ];
		}
		++entityModelSlotCount;

		entityModelSlots[ foundIndex ].entityId = entityId;
		entityModelSlots[ foundIndex ].modelSlot = modelCount;

		++modelCount;

		outModelSlot = entityModelSlots[ foundIndex ].modelSlot;
	}
	return true;
}


slotIndex_t CommittedModelRegistry::AssignSlotBlock( const Entity& entity, const bool forceFlush )
{
	Asset<Model>* modelAsset = ModelLib().Find( entity.GetModelHandle() );
	Model& model = modelAsset->Get();

	const uint32_t surfCount = model.surfCount;

	int32_t modelSlot = 0;
	const bool allocated = FindOrAllocateModelSlot( entity.GetUniqueId().Get(), modelSlot );

	if( allocated )
	{
		assert( newModelCount < MaxModels );
		newModelSlots[ newModelCount ] = modelSlot;
		++newModelCount;
	}

	CommittedModel& entry = committedModels[ modelSlot ];

	// A freshly allocated model slot has no prior surfCount to compare against, so it must always allocate
	if( allocated || forceFlush || ( surfCount > entry.surfCount ) )
	{
		const slotIndex_t base = static_cast<slotIndex_t>( allocatedSlots.Count() );
		assert( ( static_cast<uint32_t>( base ) + entry.surfCount ) <= MaxSurfaces );

		for( uint32_t i = 0; i < surfCount; ++i )
		{
			allocatedSlots.Set( static_cast<uint32_t>( base ) + i );
		}
		entry.baseSurfaceSlot = base;
		entry.surfCount = surfCount;
	}

	entry.flags = GetRenderFlagsFromEntity( entity );
	entry.materialHdl = entity.GetMaterialHandle();
	entry.modelHdl = entity.GetModelHandle();
	entry.sortOrder = entity.GetSortOrder();
	entry.modelMatrix = entity.GetMatrix();

	return entry.baseSurfaceSlot;
}


void CommittedModelRegistry::GetModelAtIndex( const int32_t index, const CommittedModel** outModel ) const
{
	if( ( index < 0 ) || ( index >= modelCount ) )
	{
		*outModel = nullptr;
		return;
	}

	*outModel = &committedModels[ index ];
}


void CommittedModelRegistry::GetNewModelAtIndex( const int32_t index, const CommittedModel** outModel ) const
{
	if( ( index < 0 ) || ( index >= newModelCount ) )
	{
		*outModel = nullptr;
		return;
	}

	*outModel = &committedModels[ newModelSlots[ index ] ];
}


void CommittedModelRegistry::UpdateSurfaceTransform( const slotIndex_t slot, const mat4x4f& modelMatrix )
{
	const int32_t index = ToIndex( slot );

	gpuSurface_t& surface = surfaceData[ index ];
	drawSurfInstance_t& surfInstance = instanceData[ index ];

	surfInstance.modelMatrix = modelMatrix;

	const mat4x4f transposed = modelMatrix.Transpose(); // GPU expects column-major order
	surface.prevModel = initializedSlots.IsSet( index ) ? surface.model : transposed;
	surface.model = transposed;

	initializedSlots.Set( index );
}


void CommittedModelRegistry::CommitSurface( const slotIndex_t slot, const drawSurfInstance_t& instance )
{
	const int32_t index = ToIndex( slot );

	drawSurfInstance_t& surfInstance = instanceData[ index ];
	surfInstance = instance;

	const mat4x4f transposed = instance.modelMatrix.Transpose(); // GPU expects column-major order

	gpuSurface_t& surface = surfaceData[ index ];
	surface.prevModel = initializedSlots.IsSet( index ) ? surface.model : transposed;
	surface.model = transposed;
	surface.envCubeId = instance.envMapId;
	surface.diffuseIblCubeId = instance.diffuseIblId;
	surface.materialId = instance.materialId;
	surface.vertexOffset = instance.vertexOffset;
	surface.firstIndex = instance.firstIndex;

	initializedSlots.Set( index );
}
