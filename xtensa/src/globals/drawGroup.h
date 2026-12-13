#pragma once

#include <cstdint>
#include <unordered_map>
#include <SysCore/bitArray.h>
#include "../scene/sceneBase.h"
#include "common.h"
#include "../render_core/committedModel.h"
#include "../render_core/renderUploader.h"

class GpuBuffer;
class ShaderBindParms;
class GeometryContext;
class GpuProgram;

const static uint32_t KeyMaterialBits = 32;
const static uint32_t KeyStencilBits = 8;
const static uint32_t KeyCustomBits = 8;
const static uint32_t KeyUnused = 15;
const static uint32_t KeyVisBits = 1;


union sortKey_t
{
	struct
	{
		uint64_t	materialId	: KeyMaterialBits;
		uint64_t	stencilBit	: KeyStencilBits;
		uint64_t	customId	: KeyCustomBits;
		uint64_t	unused		: KeyUnused;
		uint64_t	visible		: KeyVisBits;
	};
	uint64_t	key;
};


// Pure surface. Render state coherent within a draw call (not placed in the scene)
// The same model might have a set of different `drawSurf_t`s usedfor different passes (prepass, opaque)
struct drawSurf_t
{
	sortKey_t			sortKey;
	uint32_t			uploadId;
	uint32_t			objectOffset;
	renderFlags_t		flags;
	shaderPermId_t		permSet;
	uint8_t				stencilBit;
	uint8_t				_padding[ 3 ] = {};

	const char*			dbgName;
	GpuProgram*			prog;

	hdl_t				pipelineObject;
};
static_assert( sizeof( drawSurf_t ) == 56, "Informative" );


inline bool operator==( const drawSurf_t& lhs, const drawSurf_t& rhs )
{
	bool isEqual = true;
	const uint32_t sizeBytes = sizeof( drawSurf_t );
	const uint8_t* lhsBytes = reinterpret_cast<const uint8_t*>( &lhs );
	const uint8_t* rhsBytes = reinterpret_cast<const uint8_t*>( &rhs );

	for ( int i = 0; i < sizeBytes; ++i ) {
		isEqual = isEqual && ( lhsBytes[ i ] == rhsBytes[ i ] );
	}
	return isEqual;
}


inline bool operator<( const drawSurf_t& surf0, const drawSurf_t& surf1 )
{
	if ( surf0.sortKey.key == surf1.sortKey.key ) {
		return ( surf0.objectOffset < surf1.objectOffset );
	}
	else {
		return ( surf0.sortKey.key < surf1.sortKey.key );
	}
}


template<> struct std::hash<drawSurf_t>
{
	size_t operator()( drawSurf_t const& surf ) const
	{
		return SysCore::Hash32( reinterpret_cast<const uint8_t*>( &surf ), sizeof( surf ) );
	}
};


class DrawGroup
{
private:
	const GeometryContext*		geo;

	uint32_t					instanceCount;
	uint32_t					surfaceCount;

	slotIndex_t					surfaceId[ MaxSurfaces ]; // Unique identifiers for surfaces across frames

	uint32_t					instanceCounts[ MaxSurfaces ];
	uint32_t					surfaceOffsets[ MaxSurfaces ];
	drawSurf_t					surfaces[ MaxSurfaces ];
	drawSurf_t					merged[ MaxSurfaces ];
	surfaceUpload_t				uploads[ MaxSurfaces ];
	slotIndex_t					sortedSlots[ MaxSurfaces ];

	GpuBufferView				surfaceBuffer;					// Suballocated from the RenderView owning this DrawGroup
	gpuSurface_t				surfaceStaging[ MaxSurfaces ];	// This pass's dense, sorted-order copy of the registry's data -- assembled by Renderer::Commit(), see SurfaceStaging()/UploadSurfaceStaging()

public:

	DrawGroup()
	{
		instanceCount = 0;
		surfaceCount = 0;

		geo = nullptr;

		memset( surfaces,			0, MaxSurfaces );
		memset( merged,				0, MaxSurfaces );
		memset( uploads,			0, MaxSurfaces );
		memset( sortedSlots,		0, MaxSurfaces );
		memset( instanceCounts,		0, MaxSurfaces );
		memset( surfaceStaging,		0, sizeof( surfaceStaging ) );
	}

	void			Pack();


	inline void	Reset()
	{
		instanceCount = 0;
		surfaceCount = 0;
	}


	inline uint32_t	InstanceCount() const
	{
		return instanceCount;
	}


	inline uint32_t	Count() const
	{
		return surfaceCount;
	}


	inline const GeometryContext* Geometry() const
	{
		assert( geo != nullptr );
		return geo;
	}


	inline const drawSurf_t& DrawSurf( const uint32_t surfIx ) const
	{
		return merged[ surfIx ];
	}


	inline const surfaceUpload_t& SurfUpload( const uint32_t surfIx ) const
	{
		return uploads[ surfIx ];
	}


	inline const uint32_t InstanceCount( const uint32_t surfIx ) const
	{
		return instanceCounts[ surfIx ];
	}


	inline const slotIndex_t* SortedSlots() const
	{
		return &sortedSlots[ 0 ];
	}


	inline gpuSurface_t* SurfaceStaging()
	{
		return &surfaceStaging[ 0 ];
	}


	inline void UploadSurfaceStaging()
	{
		surfaceBuffer.SetPos( 0 );
		surfaceBuffer.CopyData( surfaceStaging, sizeof( gpuSurface_t ) * instanceCount );
	}


	inline const GpuBufferView* SurfaceBuffer() const
	{
		return &surfaceBuffer;
	}


	inline void AssignSurfaceBuffer( const GpuBufferView& view )
	{
		surfaceBuffer = view;
	}


	inline void Add( const slotIndex_t resolvedSlot, const drawSurf_t& surf )
	{
		assert( instanceCount < MaxSurfaces );

		surfaces[ instanceCount ] = surf;
		surfaceId[ instanceCount ] = resolvedSlot;

		++instanceCount;
	}

	void AssignGeometryResources( const GeometryContext* context, CommittedModelRegistry& registry );

	//ShaderBindParms*		parms;	// A draw group has coherent raster state so share parms. Anything that doesn't goes to a new group
};
