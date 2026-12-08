#include <numeric>
#include "DrawGroup.h"
#include "../render_core/renderer.h"

void DrawGroup::Pack()
{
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

		std::iota( sortIndices, sortIndices + committedModelCount, 0 );
		std::sort( sortIndices, sortIndices + committedModelCount, Comparator( this ) );
	}

	// 2. Merge surfaces into instances
	// Pack a tight array of unique surfaces
	// Create an expanded array of surface instances that reference the unique surfaces
	{
		mergedModelCount = 0;

		uint32_t sortedIx = 0;
		uint32_t totalCount = 0;
		while( sortedIx < committedModelCount )
		{
			const uint32_t surfaceIx = sortIndices[ sortedIx ];
			const drawSurf_t& surface = surfaces[ surfaceIx ];

			merged[ mergedModelCount ] = surface;

			drawSurfInstance_t& instance = sortedInstances[ sortedIx ];
			instance = instances[ surfaceIx ];

			instance.id = 0;
			instance.surfId = mergedModelCount;

			instanceCounts[ mergedModelCount ] = 1;

			for( uint32_t scanIx = ( sortedIx + 1 ); scanIx < committedModelCount; ++scanIx )
			{
				const uint32_t scanSurfaceIx = sortIndices[ scanIx ];

				if( !( surfaces[ scanSurfaceIx ] == surface ) ) {
					break;
				}

				drawSurfInstance_t& scannedInstance = sortedInstances[ scanIx ];
				scannedInstance = instances[ scanSurfaceIx ];
				scannedInstance.id = instanceCounts[ mergedModelCount ]++;
				scannedInstance.surfId = mergedModelCount;
			}

			merged[ mergedModelCount ].objectOffset += totalCount;
			totalCount += instanceCounts[ mergedModelCount ];

			// Jump ahead to the next unique surface
			sortedIx += instanceCounts[ mergedModelCount ];
			++mergedModelCount;
		}
	}
}


void DrawGroup::AssignGeometryResources( const GeometryContext* context )
{
	geo = context;

	// Cache upload records
	for ( uint32_t i = 0; i < mergedModelCount; ++i ) {
		uploads[ i ] = geo->surfUploads[ merged[ i ].uploadId ];
	}
}


void DrawGroup::UpdateSurfaceBuffer( const uint64_t currentFrame )
{
	for ( uint32_t surfIx = 0; surfIx < committedModelCount; ++surfIx )
	{
		const uint32_t instanceId = InstanceId( surfIx );
		const drawSurfInstance_t& instance = sortedInstances[ surfIx ];

		surfaceStaging[ instanceId ].prevModel = ( currentFrame > 0 ) ? surfaceStaging[ instanceId ].model : instance.modelMatrix.Transpose();
		surfaceStaging[ instanceId ].model = instance.modelMatrix.Transpose();
		surfaceStaging[ instanceId ].diffuseIblCubeId = instance.diffuseIblId;
		surfaceStaging[ instanceId ].envCubeId = instance.envMapId;

		const surfaceUpload_t& upload = SurfUpload( instance.surfId );
		const drawSurf_t& surf = DrawSurf( instance.surfId );
		surfaceStaging[ instanceId ].vertexOffset = upload.vertexOffset;
		surfaceStaging[ instanceId ].firstIndex = upload.firstIndex;
		surfaceStaging[ instanceId ].materialId = static_cast<uint32_t>( surf.sortKey.materialId );
	}

	surfaceBuffer.SetPos( 0 );
	surfaceBuffer.CopyData( surfaceStaging, sizeof( gpuSurface_t ) * committedModelCount );
}