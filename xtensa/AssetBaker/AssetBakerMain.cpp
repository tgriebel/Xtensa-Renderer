// AssetBaker - standalone command-line baker.
//
// Loads a scene JSON the same way the main renderer does, then bakes every
// loaded asset to disk. No Vulkan, no window, no config file.
//
//   Usage:
//       AssetBaker.exe <scene.json>
//

#include <string>

#include "../src/scene/assetManager.h"
#include "../src/scene/sceneBase.h"
#include "../src/scene/assetBaker.h"
#include "../src/scene/codeAssets.h"
#include "../src/app/cvar.h"
#include "../src/asset_types/model.h"
#include "../src/asset_types/material.h"
#include "../src/asset_types/image.h"
#include "../src/asset_types/gpuProgram.h"
#include "../src/asset_types/binaryFile.h"
#include "../src/scene/sceneParser.h"
#include <SysCore/log.h>

// Globals expected by shared translation units (asset libraries, scene parser, etc.)
AssetManager	g_assets;
Scene*			g_scene = nullptr;

// CVars referenced by shared translation units.
MakeCVar( BOOL, s_threadedLoad, true );


static void InitSceneType( const std::string type, Scene** scene )
{
	// AssetBaker doesn't need scene subclass behavior; a base Scene is enough
	// to hold entities long enough for asset loading to resolve.
	*scene = new Scene();
}


int main( int argc, char* argv[] )
{
	LOG_SCOPE_SYSTEM( AssetBaker );

	if ( argc < 2 )
	{
		LogMsg( logSeverity_t::Error, "Usage: AssetBaker <scene.json>" );
		return 1;
	}

	const std::string sceneFile = argv[ 1 ];

	g_assets.RegisterLib<Model>( "Model" );
	g_assets.RegisterLib<Image>( "Image" );
	g_assets.RegisterLib<Material>( "Material" );
	g_assets.RegisterLib<GpuProgram>( "Gpu Program" );
	g_assets.RegisterLib<BinaryFile>( "Binary File" );

	CreateCodeAssets();

	// Always bake from source — skip any pre-baked cache.
	ToggleBakedLoading( false );

	LoadScene( sceneFile, &g_scene, &g_assets, InitSceneType );

	BakeAssets();

	LogMsg( "Baked scene '%s'", sceneFile.c_str() );
	return 0;
}
