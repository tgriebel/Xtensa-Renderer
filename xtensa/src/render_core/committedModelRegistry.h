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

class Entity;

enum class renderFlags_t : uint32_t
{
	NONE = 0,
	HIDDEN = ( 1 << 0 ),
	NO_SHADOWS = ( 1 << 1 ),
	WIREFRAME = ( 1 << 2 ),	// FIXME: this needs to make a unique pipeline object if checked
	DEBUG_SOLID = ( 1 << 3 ),	// "
	SKIP_OPAQUE = ( 1 << 4 ),
	OUTLINE = ( 1 << 5 ),
};
DEFINE_ENUM_OPERATORS( renderFlags_t, uint32_t )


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


// Forward-declared for `CommittedModel` friend-relation
class CommittedModelRegistry;


struct entitySlotMapEntry_t
{
	uint32_t	entityId;	// Entity owned id
	int32_t		modelSlot;	// Renderer owned location for model data
};


// Entities are 1:1 with models with now, but eventially will be 1:N
class CommittedModel
{
private:
	mat4x4f			modelMatrix;
	slotIndex_t		baseSurfaceSlot;
	uint32_t		surfCount;
	renderFlags_t	flags;
	hdl_t			materialHdl;
	hdl_t			modelHdl;
	int8_t			sortOrder;

public:

	[[nodiscard]]
	inline const mat4x4f& GetMatrix() const
	{
		return modelMatrix;
	}


	[[nodiscard]]
	inline slotIndex_t GetBaseSlot() const
	{
		return baseSurfaceSlot;
	}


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


	[[nodiscard]]
	inline hdl_t GetModelHandle() const
	{
		return modelHdl;
	}


	[[nodiscard]]
	inline int8_t GetSortOrder() const
	{
		return sortOrder;
	}

	friend CommittedModelRegistry;
};


class CommittedModelRegistry
{
private:

	// Sized for worst-case
	const static int32_t		MaxModels = MaxSurfaces;

	CommittedModel				committedModels[ MaxModels ];
	int32_t						modelCount = 0;

	entitySlotMapEntry_t		entityModelSlots[ MaxModels ];
	int32_t						entityModelSlotCount = 0;

	// Models added this frame
	int32_t						newModelSlots[ MaxModels ];
	int32_t						newModelCount = 0;

	SysCore::BitArray			allocatedSlots{ MaxSurfaces };
	SysCore::BitArray			initializedSlots{ MaxSurfaces };

	gpuSurface_t				surfaceData[ MaxSurfaces ];		// Packed for the GPU
	drawSurfInstance_t			instanceData[ MaxSurfaces ];	// Used by the CPU renderer, mirrors the GPU's order

	bool		FindOrAllocateModelSlot( const uint32_t entityId, int32_t& outModelSlot );

public:
	CommittedModelRegistry();

	slotIndex_t	AssignSlotBlock( const Entity& entity, const bool forceFlush = false );

	void		GetModelAtIndex( const int32_t index, const CommittedModel** outModel ) const;

	inline void FinalizeForFrame()
	{
		newModelCount = 0;
	}

	inline int32_t GetNewModelCount() const
	{
		return newModelCount;
	}

	void		GetNewModelAtIndex( const int32_t index, const CommittedModel** outModel ) const;

	void		CommitSurface( const slotIndex_t slot, const drawSurfInstance_t& instance );

	void		UpdateSurfaceTransform( const slotIndex_t slot, const mat4x4f& modelMatrix );

	inline const gpuSurface_t* SurfaceData() const
	{
		return &surfaceData[ 0 ];
	}

	inline uint32_t AllocatedSlotCount() const
	{
		return allocatedSlots.Count();
	}

	inline int32_t GetModelCount() const
	{
		return modelCount;
	}
};
