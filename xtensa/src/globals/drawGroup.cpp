#include <numeric>
#include "DrawGroup.h"
#include "../render_core/renderer.h"

void DrawGroup::Pack()
{
	uint32_t sortIndices[ MaxSurfaces ];

	// 1. Sort
	{
		class Comparator
		{
		private:
			DrawGroup* drawgroup;
		public:
			Comparator( DrawGroup* drawgroup ) : drawgroup( drawgroup )
			{}
			bool operator()( const uint32_t ix0, const uint32_t ix1 )
			{
				const drawSurf_t& surf0 = drawgroup->surfaces[ ix0 ];
				const drawSurf_t& surf1 = drawgroup->surfaces[ ix1 ];
				if ( surf0.sortKey.key != surf1.sortKey.key ) {
					return ( surf0.sortKey.key < surf1.sortKey.key );
				}
				// Do a deeper comparison to ensure a stable sort
				return ( memcmp( &surf0, &surf1, sizeof( drawSurf_t ) ) < 0 );
			}
		};

		std::iota( sortIndices, sortIndices + instanceCount, 0 );
		std::sort( sortIndices, sortIndices + instanceCount, Comparator( this ) );
	}

	// 2. Merge surfaces into instances
	// Pack a tight array of unique surfaces
	// Create an expanded array of stable slots, in the same order the GPU will see instances
	{
		surfaceCount = 0;

		uint32_t sortedIx = 0;
		uint32_t totalCount = 0;
		while( sortedIx < instanceCount )
		{
			const uint32_t surfaceIx = sortIndices[ sortedIx ];
			const drawSurf_t& surface = surfaces[ surfaceIx ];

			merged[ surfaceCount ] = surface;
			sortedSlots[ sortedIx ] = surfaceId[ surfaceIx ];

			instanceCounts[ surfaceCount ] = 1;
			surfaceOffsets[ surfaceCount ] = totalCount;

			for( uint32_t scanIx = ( sortedIx + 1 ); scanIx < instanceCount; ++scanIx )
			{
				const uint32_t scanSurfaceIx = sortIndices[ scanIx ];

				if( !( surfaces[ scanSurfaceIx ] == surface ) ) {
					break;
				}

				sortedSlots[ scanIx ] = surfaceId[ scanSurfaceIx ];
				++instanceCounts[ surfaceCount ];
			}

			merged[ surfaceCount ].objectOffset += totalCount;
			totalCount += instanceCounts[ surfaceCount ];

			// Jump ahead to the next unique surface
			sortedIx += instanceCounts[ surfaceCount ];
			++surfaceCount;
		}
	}
}


void DrawGroup::AssignGeometryResources( const GeometryContext* context, CommittedModelRegistry& registry )
{
	geo = context;

	for ( uint32_t surfIx = 0; surfIx < surfaceCount; ++surfIx ) {
		uploads[ surfIx ] = geo->surfUploads[ merged[ surfIx ].uploadId ];
	}

	for ( uint32_t instanceIx = 0; instanceIx < instanceCount; ++instanceIx )
	{
		const surfaceUpload_t& upload = geo->surfUploads[ surfaces[ instanceIx ].uploadId ];
		registry.SetSurfaceUpload( surfaceId[ instanceIx ], upload.vertexOffset, upload.firstIndex );
	}
}


