#pragma once

#include <cstdint>
#include <vector>
#include <unordered_map>
#include "../scene/sceneBase.h"
#include "common.h"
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


struct drawSurf_t
{
	sortKey_t			sortKey;
	uint32_t			uploadId;
	uint32_t			objectOffset;
	renderFlags_t		flags;
	shaderPermId_t		permSet;
	uint8_t				stencilBit;
	uint8_t				_padding[3];

	const char*			dbgName;
	GpuProgram*			prog;

	hdl_t				pipelineObject;
};
static_assert( sizeof( drawSurf_t ) == 56, "Informative" );

struct drawSurfInstance_t
{
	mat4x4f		modelMatrix;
	mat4x4f		previousModelMatrix;
	uint16_t	surfId;
	uint16_t	envMapId;
	uint16_t	diffuseIblId;
	uint16_t	id;
	float		alpha;
};
static_assert( sizeof( drawSurfInstance_t ) == 140, "Informative" );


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


template<> struct std::hash<drawSurf_t> {
	size_t operator()( drawSurf_t const& surf ) const {
		return Hash( reinterpret_cast<const uint8_t*>( &surf ), sizeof( surf ) );
	}
};


class DrawGroup
{
private:
	const GeometryContext*			geo;

	uint32_t						committedModelCount;
	uint32_t						mergedModelCount;
	std::vector<uint32_t>			instanceCounts;
	std::vector<drawSurf_t>		surfaces;
	std::vector<drawSurf_t>		sortedSurfaces;
	std::vector<drawSurf_t>		merged;
	std::vector<surfaceUpload_t>	uploads;
	std::vector<drawSurfInstance_t>	instances;
	std::vector<drawSurfInstance_t>	sortedInstances;

	std::unordered_map<uint64_t, uint32_t>	hashToCommitIndex;

	std::unordered_map<uint64_t, uint32_t>	hashToRenderIndex;

	static inline void CopyInstanceFields( drawSurfInstance_t& dst, const drawSurfInstance_t& src )
	{
		const uint16_t surfId = dst.surfId;
		const uint16_t id = dst.id;
		dst = src;
		dst.surfId = surfId;
		dst.id = id;
	}

public:

	DrawGroup() :
		instanceCounts( MaxSurfaces ),
		surfaces( MaxSurfaces ),
		sortedSurfaces( MaxSurfaces ),
		merged( MaxSurfaces ),
		uploads( MaxSurfaces ),
		instances( MaxSurfaces ),
		sortedInstances( MaxSurfaces )
	{
		committedModelCount = 0;
		mergedModelCount = 0;

		geo = nullptr;
	}

	void			Sort();
	void			Merge();

	inline void	Reset()
	{
		committedModelCount = 0;
		mergedModelCount = 0;
		hashToCommitIndex.clear();
		hashToRenderIndex.clear();
	}

	inline uint32_t	InstanceCount() const
	{
		return committedModelCount;
	}

	inline uint32_t	Count() const
	{
		return mergedModelCount;
	}

	inline const drawSurfInstance_t* Instances() const
	{
		assert( committedModelCount > 0 );
		return sortedInstances.data();
	}

	inline const GeometryContext* Geometry() const
	{
		assert( geo != nullptr );
		return geo;
	}

	inline uint32_t InstanceId( const uint32_t instanceIx ) const
	{
		const drawSurf_t& surf = merged[ sortedInstances[ instanceIx ].surfId ];
		const uint32_t objectId = ( sortedInstances[ instanceIx ].id + surf.objectOffset );
		return objectId;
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

	inline void Add( const drawSurf_t& surf, const drawSurfInstance_t& instance, const hdl_t entityHash )
	{
		const uint64_t hash = entityHash.Get();
		auto it = hashToCommitIndex.find( hash );

		uint32_t index;
		if ( it != hashToCommitIndex.end() )
		{
			index = it->second;
		}
		else
		{
			assert( committedModelCount < MaxSurfaces );
			index = committedModelCount++;
			hashToCommitIndex[ hash ] = index;
		}

		surfaces[ index ] = surf;
		instances[ index ] = instance;
	}


	inline bool UpdateInstance( const hdl_t entityHash, const drawSurfInstance_t& instance )
	{
		const uint64_t hash = entityHash.Get();

		auto commitIt = hashToCommitIndex.find( hash );
		if ( commitIt != hashToCommitIndex.end() ) {
			CopyInstanceFields( instances[ commitIt->second ], instance );
		}

		auto renderIt = hashToRenderIndex.find( hash );
		if ( renderIt == hashToRenderIndex.end() ) {
			return false;
		}
		CopyInstanceFields( sortedInstances[ renderIt->second ], instance );
		return true;
	}

	void AssignGeometryResources( const GeometryContext* context );

	//ShaderBindParms*		parms;	// A draw group has coherent raster state so share parms. Anything that doesn't goes to a new group
};
