#include "drawpass.h"
#include "../render_binding/bindings.h"
#include "../globals/renderConstants.h"
#include "../render_core/renderer.h"

extern renderConstants_t rc;

const char* DrawPassDebugName( const drawPass_t passIx )
{
	switch( passIx )
	{
		case DRAWPASS_SHADOW:			return "Shadow";
		case DRAWPASS_PREPASS:			return "Prepass";
		case DRAWPASS_OPAQUE:			return "Opaque";
		case DRAWPASS_SKYBOX:			return "Skybox";
		case DRAWPASS_TRANS:			return "Trans";
		case DRAWPASS_DEBUG_3D:			return "Debug 3D";
		case DRAWPASS_DEBUG_WIREFRAME:	return "Debug Wireframe";
		case DRAWPASS_2D:				return "2D";
		case DRAWPASS_DEBUG_2D:			return "Debug 2D";
		default:						return "Unknown";
	}
}


void DrawPass::RecordResourceBarriers( CommandList& cmdContext ) const
{
	const uint32_t codeImageCount = codeImages.Count();
	for ( uint32_t i = 0; i < codeImageCount; ++i )
	{
		if( codeImages[ i ] == nullptr ) {
			continue;
		}
		Transition( &cmdContext, *codeImages[ i ], GPU_IMAGE_READ, GPU_IMAGE_READ );
	}

	const uint32_t codeCubeImageCount = codeCubeImages.Count();
	for ( uint32_t i = 0; i < codeCubeImageCount; ++i )
	{
		if( codeCubeImages[ i ] == nullptr ) {
			continue;
		}
		Transition( &cmdContext, *codeCubeImages[ i ], GPU_IMAGE_READ, GPU_IMAGE_READ );
	}
}