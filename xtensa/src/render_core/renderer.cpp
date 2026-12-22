#include "renderer.h"

#include <algorithm>
#include <iterator>
#include <numeric>
#include <map>
#include <sstream>

#include <gfxcore/primitives/geom.h>
#include <gfxcore/primitives/geoBuilder.h>
#include <gfxcore/math/vector.h>

#include "debugMenu.h"
#include "../render_resources/gpuImage.h"
#include "../render_resources/imageArray.h"
#include "gpuTimerPool.h"
#include "swapChain.h"
#include "schedule.h"
#include "cullMethod.h"

#include "../render_state/rhi.h"
#include "../render_state/deviceContext.h"
#include "../render_state/frameBuffer.h"
#include "../render_state/cmdContext.h"
#include "../render_binding/bindings.h"
#include "../render_binding/pipeline.h"
#include "../render_binding/shaderBinding.h"
#include "../render_tasks/ImageReadbackTask.h"
#include "../render_tasks/imageMipTask.h"
#include "../render_tasks/imguiTask.h"
#include "../draw_passes/drawpass.h"
#include "../globals/render_util.h"
#include "../globals/assetDefs.h"

#include "../scene/sceneBase.h"
#include "../scene/entity.h"
#include "../asset_types/image.h"
#include "../asset_types/gpuProgram.h"
#include "../asset_types/assetLib.h"

#include "../app/window.h"
#include "../app/input.h"
#include "../io/io.h"

#if defined( USE_IMGUI )
#include "../../../external/imgui/backends/imgui_impl_glfw.h"
#include "../../../external/imgui/backends/imgui_impl_vulkan.h"
#include "../app/imguiInterface.h"
#endif

#define SHADER_STRUCTS_CPP
#include "../../shaders/gpuShared.h"

#include "../render_resources/gpuAccelerationStructure.h"

#include <SysCore/timerTree.h>

extern imguiControls_t g_imguiControls;

extern Scene* g_scene;

SwapChain g_swapChain;
renderConstants_t rc;

#if defined( USE_IMGUI )
static ImGui_ImplVulkanH_Window imguiMainWindowData;
#endif


extern SysCore::TimerTree g_cpuTimerTree;

MakeCVar( FLOAT, r_mainCameraDistanceCull, 10000.0f );


void Renderer::Commit( const Scene* scene )
{
	SCOPED_TREE_TIMER( g_cpuTimerTree, Commit )

	const uint32_t entCount = static_cast<uint32_t>( scene->entities.size() );

	// 1. Commit views (cameras, lights, active view list) before surfaces are committed to them
	CommitViews( scene );

	// 2. Prepare Render Resources
	for( uint32_t entIx = 0; entIx < entCount; ++entIx )
	{
		const Entity* entity = scene->entities[ entIx ];
		if( entity->HasFlag( ENT_FLAG_NO_DRAW ) ) {
			continue;
		}

		if( entity->NeedsRenderUpdate() )
		{
			CommitSurfaces( *entity );
		}
		else if( entity->NeedsTransformUpdate() )
		{
			Asset<Model>* modelAsset = ModelLib().Find( entity->GetModelHandle() );
			Model& model = modelAsset->Get();

			const slotIndex_t entityBaseSlot = committedEntityRegistry.AssignSlotBlock( *entity );

			const mat4x4f modelMatrix = entity->GetMatrix();
			for( uint32_t i = 0; i < model.surfCount; ++i ) {
				committedEntityRegistry.UpdateSurfaceTransform( entityBaseSlot + static_cast<slotIndex_t>( i ), modelMatrix );
			}
			entity->MarkTransformUpdate();
		}
	}

	// 3. Upload the surface data to the GPU
	{
		const uint32_t allocatedCount = committedEntityRegistry.AllocatedSlotCount();
		resources.surfaceParms.SetPos( 0 );
		resources.surfaceParms.CopyData( committedEntityRegistry.SurfaceData(), sizeof( gpuSurface_t ) * allocatedCount );
	}

	// 4. Add surfaces to views and draw passes
	for ( uint32_t viewIx = 0; viewIx < MaxViews; ++viewIx )
	{
		RenderView& view = views[ viewIx ];
		if( view.IsCommitted() == false ) {
			continue;
		}
		for ( uint32_t passIx = 0; passIx < DRAWPASS_COUNT; ++passIx )
		{
			view.drawGroup[ passIx ].Reset();
		}

		CommitViewSurfaces( view );

		uint32_t drawGroupOffset = 0;
		for ( uint32_t passIx = 0; passIx < DRAWPASS_COUNT; ++passIx )
		{
			view.drawGroup[ passIx ].Pack();
			view.drawGroup[ passIx ].AssignGeometryResources( uploader.GetGeometry() );

			const uint32_t instanceCount = view.drawGroup[ passIx ].InstanceCount();

			view.drawGroup[ passIx ].AssignSurfaceIdBuffer( view.AllocateSurfaceBufferView( resources.surfaceIdParms, drawGroupOffset, instanceCount ) );
			view.drawGroup[ passIx ].UploadSurfaceIds();
			drawGroupOffset += instanceCount;
		}
	}

	// 5. Add to RT Accerlation Structure
	CommitRayTraceInstances( scene );
}


void Renderer::CommitSurfaces( const Entity& ent )
{
	if ( ent.NeedsRenderUpdate() == false ) {
		return;
	}

	Asset<Model>* modelAsset = ModelLib().Find( ent.GetModelHandle() );
	Model& model = modelAsset->Get();

	const slotIndex_t entityBaseSlot = committedEntityRegistry.AssignSlotBlock( ent );

	drawSurfInstance_t instance = {};
	instance.modelMatrix = ent.GetMatrix();
	hdl_t envMapHdl, diffuseIblHdl;
	ent.GetIblMaps( envMapHdl, diffuseIblHdl );
	instance.envMapId = ImageLib().Find( envMapHdl )->Get().gpuImage->GetId();
	instance.diffuseIblId = ImageLib().Find( diffuseIblHdl )->Get().gpuImage->GetId();

	const GeometryContext* geo = uploader.GetGeometry();

	bool allUploaded = modelAsset->IsUploaded();

	for ( uint32_t i = 0; i < model.surfCount; ++i )
	{
		uploader.QueueModelUpload( *modelAsset );

		hdl_t materialHdl = ent.GetMaterialHandle().IsValid() ? ent.GetMaterialHandle() : model.surfs[ i ].materialHdl;
		Asset<Material>* materialAsset = MaterialLib().Find( materialHdl );
		const Material& material = materialAsset->Get();
		uploader.QueueMaterialUpload( *materialAsset );

		allUploaded = allUploaded && materialAsset->IsUploaded();

		const uint32_t uploadId = ( model.uploadId + i );
		const slotIndex_t resolvedSlot = ( entityBaseSlot + static_cast<slotIndex_t>( i ) );

		const surfaceUpload_t& upload = geo->surfUploads[ uploadId ];
		instance.materialId = static_cast<uint32_t>( material.uploadId );
		instance.vertexOffset = upload.vertexOffset;
		instance.firstIndex = upload.firstIndex;

		committedEntityRegistry.CommitSurface( resolvedSlot, instance );
	}

	if ( allUploaded )
	{
		ent.MarkRenderUpdate();
		ent.MarkTransformUpdate(); // the write above already includes the current matrix
	}
}


void Renderer::CommitViewSurfaces( RenderView& view )
{
	assert( DRAWPASS_COUNT <= Material::MaxMaterialShaders );

	const int32_t modelCount = committedEntityRegistry.GetModelCount();
	for ( int32_t modelIx = 0; modelIx < modelCount; ++modelIx )
	{
		const CommittedModel* committedModel = nullptr;
		committedEntityRegistry.GetModelAtIndex( modelIx, &committedModel );
		if ( committedModel == nullptr ) {
			continue;
		}

		Asset<Model>* modelAsset = ModelLib().Find( committedModel->GetModelHandle() );
		Model& model = modelAsset->Get();

		const renderFlags_t renderFlags = committedModel->GetRenderFlags();
		const slotIndex_t baseSlot = committedModel->GetBaseSlot();
		
		const uint32_t surfCount = committedModel->GetSurfCount();

		for ( uint32_t i = 0; i < surfCount; ++i )
		{
			hdl_t materialHdl = committedModel->GetMaterialHandle().IsValid() ? committedModel->GetMaterialHandle() : model.surfs[ i ].materialHdl;
			Asset<Material>* materialAsset = MaterialLib().Find( materialHdl );
			const Material& material = materialAsset->Get();

			if( view.CanRenderSurface( material, renderFlags ) == false ) {
				continue;
			}

			const slotIndex_t resolvedSlot = ( baseSlot + static_cast<slotIndex_t>( i ) );

			if ( view.CullTest( model.surfs[ i ], committedModel->GetMatrix() ) ) {
				continue;
			}

			const bool isOutlined = HasFlags( committedModel->GetRenderFlags(), renderFlags_t::OUTLINE );

			drawSurf_t surf = {};

			surf.uploadId = ( model.uploadId + i );

			surf.stencilBit = isOutlined ? OutlineStencilBit : 0;
			surf.objectOffset = 0;
			surf.flags = renderFlags;

			surf.sortKey = {};
			surf.sortKey.materialId = material.uploadId;
			surf.sortKey.stencilBit = surf.stencilBit;
			surf.sortKey.customId = committedModel->GetSortOrder();

			surf.dbgName = materialAsset->GetName().c_str();

			for ( uint32_t passIx = 0; passIx < DRAWPASS_COUNT; ++passIx )
			{
				surf.pipelineObject = INVALID_HDL;
				if ( material.GetShader( drawPass_t( passIx ) ).IsValid() == false ) {
					continue;
				}

				Asset<GpuProgram>* prog = GpuProgramLib().Find( material.GetShader( drawPass_t( passIx ) ) );
				if ( prog == nullptr ) {
					continue;
				}

				const DrawPass* pass = view.passes[ 0 ][ passIx ];
				if( pass == nullptr ){
					continue;
				}

				shaderPermId_t permSet = static_cast<shaderPermId_t>( material.GetShaderPerms( drawPass_t( passIx ) ) );

				surf.prog = &prog->Get();
				surf.permSet = permSet;
				surf.pipelineObject = FindPipelineObject( pass, *prog, permSet ); // Search the cache first
				if( surf.pipelineObject == INVALID_HDL ) {
					surf.pipelineObject = CreateGraphicsPipeline( pass, *prog, permSet );
				}
				assert( surf.pipelineObject != INVALID_HDL );

				view.drawGroup[ passIx ].Add( resolvedSlot, surf );
			}
		}
	}
}


// The world needs to be separate from individual views because in-view rays can trace offscreen
void Renderer::CommitRayTraceInstances( const Scene* scene )
{
#ifdef USE_VULKAN_RTX
	if ( renderContext.config.rayTracingEnabled == false ) {
		return;
	}

	GpuAccelerationStructure* as = uploader.GetAccelerationStructure();

	const uint32_t entCount = static_cast<uint32_t>( scene->entities.size() );
	for ( uint32_t entIx = 0; entIx < entCount; ++entIx )
	{
		const Entity& ent = *scene->entities[ entIx ];
		if (	ent.HasFlag( ENT_FLAG_NO_DRAW )		||
				ent.HasFlag( ENT_FLAG_WIREFRAME )	||
				ent.HasFlag( ENT_FLAG_DEBUG ) ) {
			continue;
		}

		Asset<Model>* modelAsset = ModelLib().Find( ent.GetModelHandle() );
		Model& model = modelAsset->Get();

		uploader.QueueModelUpload( *modelAsset );

		const mat4x4f modelMatrix = ent.GetMatrix();
		hdl_t envMapHdl, diffuseIblHdl;
		ent.GetIblMaps( envMapHdl, diffuseIblHdl );
		const uint32_t envCubeId = ImageLib().Find( envMapHdl )->Get().gpuImage->GetId();
		const uint32_t diffuseIblCubeId = ImageLib().Find( diffuseIblHdl )->Get().gpuImage->GetId();

		for ( uint32_t i = 0; i < model.surfCount; ++i )
		{
			const hdl_t materialHdl = ent.GetMaterialHandle().IsValid() ? ent.GetMaterialHandle() : model.surfs[ i ].materialHdl;
			Asset<Material>* materialAsset = MaterialLib().Find( materialHdl );
			uploader.QueueMaterialUpload( *materialAsset );

			as->UpdateSurfaceInstance( model.uploadId + i, materialAsset->Get().uploadId, diffuseIblCubeId, envCubeId, modelMatrix );
		}
	}
#endif
}


void Renderer::InitGPU()
{
	assert( 0 ); // Rotted function, reimplement
}


void Renderer::ShutdownGPU()
{
	assert( 0 ); // Rotted function, reimplement
}


void Renderer::RecreateSwapChain()
{
	int width = 0, height = 0;
	g_window.QueryWindowFrameBufferSize( width, height, true );

	renderContext.displayWidth = width;
	renderContext.displayHeight = height;

	FlushGPU();

	g_swapChain.Destroy();
	g_swapChain.Create( &g_window, width, height );

	RenderResource::ResizeResources( width, height );

	schedule->Resize();
}


void Renderer::Resize()
{
	RecreateSwapChain();
	renderContext.RefreshRegisteredBindParms();

	uploader.OnReboot();

	FlushGPU();
}


uint32_t Renderer::OutputImageCount()
{
	return resources.OutputImageCount();
}


const Image* Renderer::FindOutputImage( const uint32_t id )
{
	if( id < resources.OutputImageCount() )
	{
		return &resources.gpuOutput2D[ id ];
	}
	return nullptr;
}


void Renderer::Render()
{
	SCOPED_TREE_TIMER( g_cpuTimerTree, Render )

	WaitForEndFrame();

	frameTimer.Start();

	BuildPipelines();

	uploader.OnFrameBegin( &frameCompleteSemaphore, renderContext.frameNumber - 1 );

	UpdateBuffers();

	UpdateBindSets();

	SubmitFrame();

	frameTimer.Stop();

	g_renderDebugData.frameTimeMs = static_cast<float>( frameTimer.GetElapsed() );
	g_renderDebugData.frameNumber = renderContext.frameNumber;
}


void Renderer::WaitForEndFrame()
{
	SCOPED_TREE_TIMER( g_cpuTimerTree, WaitForEndFrame )

	// Wait for the *oldest* frame to finish, reuse its fence
	// Fences are inserted at the end of the graphics queue
	{
		SCOPED_TREE_TIMER( g_cpuTimerTree, FenceWait )
		gfxContext.frameFence[ context.bufferId ].Wait();
	}

	g_gpuTimerPool.FrameReadback( context.bufferId );

	g_swapChain.WaitOnFlip( gfxContext.presentSemaphore );

#ifdef USE_IMGUI
	ImGui_ImplVulkan_NewFrame();
#endif

	++renderContext.frameNumber;
}


void Renderer::SubmitFrame()
{
	SCOPED_TREE_TIMER( g_cpuTimerTree, SubmitFrame )

	assert( schedule != nullptr );
	schedule->FrameBegin();

	{
		computeContext.Begin();
		gfxContext.Begin();

		g_gpuTimerPool.FrameBegin( &gfxContext, context.bufferId );
		{
			GpuScopedTimer frameTimer( &gfxContext, "FrameTime" );

			renderContext.UpdateBindParms();

			while( schedule->HasPendingTasks() )
			{
				schedule->IssueNext( gfxContext );
			}
		}
		gfxContext.End();
		computeContext.End();
	}

	computeContext.Submit();

	{
		gfxContext.Wait( &gfxContext.presentSemaphore );
		gfxContext.Wait( uploader.GetFinishedSemaphore() );
		gfxContext.Signal( &gfxContext.renderFinishedSemaphore );
		gfxContext.Signal( &frameCompleteSemaphore, renderContext.frameNumber );
		gfxContext.Submit( &gfxContext.frameFence[ context.bufferId ] );
	}

	if ( g_swapChain.Present( gfxContext ) == false ) {
		g_window.RequestImageResize();
	}

	schedule->FrameEnd();

	context.bufferId = ( context.bufferId + 1 ) % g_swapChain.GetBufferCount();
}


void Renderer::CommitLight( const light_t& light )
{
	if ( ( light.flags & LIGHT_FLAGS_HIDDEN ) != 0 ) {
		return;
	}

	gpuLight_t lightObject = {};
	lightObject.intensity = light.intensity * ColorToVector( light.color );
	lightObject.lightDir = light.dir;
	lightObject.lightPos = light.pos;

	if ( ( light.flags & LIGHT_FLAGS_SHADOW ) == 0 ) {
		lightObject.shadowViewId = 0xFF;
	}
	else
	{
		lightObject.shadowViewId = shadowCount;

		shadowViews[ shadowCount ]->SetViewRect( 0, 0, ShadowMapWidth, ShadowMapHeight );

		if( HasFlags( light.flags, LIGHT_FLAGS_POINT ) == false )
		{
			Camera shadowCam;
			shadowCam = Camera( light.pos, MatrixFromVector( light.dir.xyz.Reverse() ) );
			shadowCam.SetClip( 0.1f, 1000.0f );
			shadowCam.SetFov( Radians( 90.0f ), ( ShadowMapWidth / (float)ShadowMapHeight ) );

			shadowViews[ shadowCount ]->SetCamera( shadowCam, false );
		}
	}
	committedLights.Append( lightObject );

	++shadowCount;
	assert( shadowCount < MaxShadowMaps );
}


void Renderer::CommitViews( const Scene* scene )
{
	int width;
	int height;
	g_window.GetWindowSize( width, height );

	const uint32_t lightCount = static_cast<uint32_t>( scene->lights.size() );
	assert( lightCount <= MaxLights );

	shadowCount = 0;
	committedLights.Reset();

	for( uint32_t i = 0; i < lightCount; ++i ) {
		CommitLight( scene->lights[ i ] );
	}

	const renderConfig_t& config = renderContext.config;

	Image* skyboxImage = scene->GetSkyBoxImage();

	// Main view
	{
		renderViews[ 0 ]->SetViewRect( 0, 0, width, height );
		renderViews[ 0 ]->SetCamera( *scene->mainCamera );

		renderViews[ 0 ]->numLights = lightCount;
		renderViews[ 0 ]->skyboxImage = skyboxImage;
		for ( uint32_t lightIx = 0; lightIx < lightCount; ++lightIx ) {
			renderViews[ 0 ]->lights[ lightIx ] = lightIx;
		}

		if( config.useCubeViews )
		{
			renderViews[ 1 ]->SetViewRect( 0, 0, 256, 256 );
			for ( uint32_t cubeViewIx = 0; cubeViewIx < 6; ++cubeViewIx ) {
				renderViews[ 1 ]->SetCamera( scene->cameras[ 1 + cubeViewIx ], true, cubeViewIx );
			}

			renderViews[ 1 ]->numLights = lightCount;
			renderViews[ 1 ]->skyboxImage = skyboxImage;
			for ( uint32_t lightIx = 0; lightIx < lightCount; ++lightIx ) {
				renderViews[ 1 ]->lights[ lightIx ] = lightIx;
			}
		}
	}

	// Post view
	{
		view2Ds[ 0 ]->SetViewRect( 0, 0, width, height );
		view2Ds[ 0 ]->SetCamera2D( scene->camera2D, vec4f( 0.0f, (float)width, 0.0f, (float)height ) );

		extern void DrawDebugMenu( RenderView& view );
		DrawDebugMenu( *view2Ds[ 0 ] );
	}

	activeViewCount = 0;
	for( uint32_t i = 0; i < viewCount; ++i )
	{
		if( views[ i ].IsCommitted() )
		{
			activeViews[ activeViewCount ] = &views[ i ];
			++activeViewCount;
		}	
	}
}


void Renderer::UpdateBindSets()
{
	SCOPED_TREE_TIMER( g_cpuTimerTree, UpdateBindSets )

	ShaderBindParms* globalParms = renderContext.globalParms;

	globalParms->Bind( BINDING_NAME( globalsBuffer ),				&resources.globalConstants );
	globalParms->Bind( BINDING_NAME( viewBuffer ),					&resources.viewParms );
	globalParms->Bind( BINDING_NAME( image2DArray ),				&resources.gpuImages2D );
	globalParms->Bind( BINDING_NAME( imageCubeArray ),				&resources.gpuImagesCube );
	globalParms->Bind( BINDING_NAME( materialBuffer ),				&resources.materialBuffers );
	globalParms->Bind( BINDING_NAME( surfaceBuffer ),				&resources.surfaceParms );
	globalParms->Bind( BINDING_NAME( nearestSampler ),				&resources.nearestSampler );
	globalParms->Bind( BINDING_NAME( bilinearSamplerWrap ),			&resources.bilinearSamplers[ samplerAddress_t::SAMPLER_ADDRESS_WRAP ] );
	globalParms->Bind( BINDING_NAME( bilinearSamplerClampEdge ),	&resources.bilinearSamplers[ samplerAddress_t::SAMPLER_ADDRESS_CLAMP_EDGE ] );
	globalParms->Bind( BINDING_NAME( bilinearSamplerClampBorder ),	&resources.bilinearSamplers[ samplerAddress_t::SAMPLER_ADDRESS_CLAMP_BORDER ] );
	globalParms->Bind( BINDING_NAME( depthShadowSampler ),			&resources.depthShadowSampler );

	{
		particleState.parms->Bind( BINDING_NAME( globalsBuffer ),		&resources.globalConstants );
		particleState.parms->Bind( BINDING_NAME( particleWriteBuffer ),	&resources.particleBuffer );
	}
}


void Renderer::UpdateBuffers()
{
	SCOPED_TREE_TIMER( g_cpuTimerTree, UpdateBuffers )

	resources.globalConstants.SetPos( 0 );
	{
		gpuGlobals_t globals = {};
		static std::chrono::steady_clock::time_point startTime = std::chrono::high_resolution_clock::now();
		static std::chrono::steady_clock::time_point currentTime = startTime;
		
		auto previousTime = currentTime;
		currentTime = std::chrono::high_resolution_clock::now();

		auto deltaTime = ( currentTime - previousTime );
				
		float elapsedTime = std::chrono::duration<float, std::chrono::seconds::period>( currentTime - startTime ).count();
		renderContext.deltaTimeMs = std::chrono::duration<float, std::chrono::milliseconds::period>( deltaTime ).count();

		float timeIntPart = 0;
		const float timeFracPart = modf( elapsedTime, &timeIntPart );

		postProcessControls_t& postProcess = g_imguiControls.postProcess;

		const renderConfig_t& config = renderContext.config;

		globals.time = vec4f( elapsedTime, timeIntPart, timeFracPart, renderContext.deltaTimeMs );
#if defined( USE_IMGUI )
		globals.generic = vec4f( g_imguiControls.pbr.roughnessScale, g_imguiControls.pbr.roughnessBias, g_imguiControls.pbr.metalnessScale, g_imguiControls.pbr.metalnessBias );
		globals.toneMapTint = vec4f( postProcess.toneMapColor[ 0 ], postProcess.toneMapColor[ 1 ], postProcess.toneMapColor[ 2 ], postProcess.toneMapColor[ 3 ] );
		globals.bloom = vec4f( postProcess.bloomEnable, postProcess.bloomBlendWeight, 0.0f, 0.0f );
		globals.exposure = vec4f( postProcess.exposureMidGray, postProcess.exposureAdaptation, postProcess.exposureWhitePoint, postProcess.exposureDarkLimit );
		globals.exposure2 = vec4f( ( postProcess.autoExposureEnable && config.autoExposure ) ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f );
		globals.shadowParms = vec4f( 0, ShadowMapWidth, ShadowMapHeight, g_imguiControls.shadowStrength );
		globals.dof = vec4f( postProcess.dofEnable ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f );
		globals.chromaticAberration = vec4f( ( postProcess.caEnable && config.chromaticAberration ) ? 1.0f : 0.0f, postProcess.caIntensity, 0.0f, 0.0f );
		globals.useDiffuseIBL = g_imguiControls.pbr.useDiffuseIBL ? 1 : 0;
		globals.useSpecularIBL = g_imguiControls.pbr.useSpecularIBL ? 1 : 0;
		globals.debugLightingMode = static_cast<gpuDebugLightingMode_t>( g_imguiControls.pbr.debugLightingMode );
#endif
		globals.numSamples = vk_GetSampleCount( config.mainColorSubSamples );
		globals.whiteId = rc.whiteImage->gpuImage->GetId();
		globals.blackId = rc.blackImage->gpuImage->GetId();
		globals.defaultAlbedoId = rc.albImage->gpuImage->GetId();
		globals.defaultNormalId = rc.nmlImage->gpuImage->GetId();
		globals.defaultRoughnessId = rc.rghImage->gpuImage->GetId();
		globals.defaultMetalId = rc.mtlImage->gpuImage->GetId();
		globals.defaultImageId = rc.defaultImage->gpuImage->GetId();
		globals.brdfLutId = ImageLib().Find( "code_assets/brdf_lut.img" )->Get().gpuImage->GetId();
		globals.isTextured = g_imguiControls.isTextured;
		
		globals.shadow2dCount = 0;
		globals.shadowCubeCount = 0;
		for( uint32_t i = 0; i < MaxShadowMaps; ++i )
		{
			globals.shadow2dCount += ( resources.shadowMapImage[ i ]->info.type == imageType_t::IMAGE_TYPE_2D );
			globals.shadowCubeCount += ( resources.shadowMapImage[ i ]->info.type == imageType_t::IMAGE_TYPE_CUBE );
		}
		globals.textureCount = ImageLib().Count();
		globals.materialCount = MaterialLib().Count();

		resources.globalConstants.CopyData( &globals, sizeof( globals ) );
	}

	resources.lightParms.SetPos( 0 );
	resources.lightParms.CopyData( committedLights.Ptr(), sizeof( gpuLight_t ) * MaxLights );

	resources.particleBuffer.SetPos( resources.particleBuffer.GetMaxSize() );
	//state.particleBuffer.CopyData();
}


void Renderer::InitConfig( const renderConfig_t& cfg )
{
	imageSamples_t maxSamples = IMAGE_SMP_1;

#ifdef USE_VULKAN
	maxSamples = vk_MaxImageSamples();
#endif

	// This is the only place the config should be modified
	// In the future, it can be *updated* once-per-frame
	renderConfig_t* config = const_cast<renderConfig_t *>( &renderContext.config );

	*config = cfg;
	config->mainColorSubSamples = maxSamples;
}


void DeviceDebugMenu()
{
#if defined( USE_IMGUI )
	if ( ImGui::BeginTabItem( "Device" ) )
	{
		DebugMenuDeviceProperties( context.deviceProperties, context.deviceFeatures );
		ImGui::EndTabItem();
	}
#endif
}


void Renderer::Init( const renderConfig_t& initConfig )
{
	InitApi( initConfig );

	const renderConfig_t& config = renderContext.config;

	InitShaderResources();

	g_gpuTimerPool.Create();


	resources.gpuImages2D.Resize( MaxImageDescriptors );
	resources.gpuImagesCube.Resize( MaxImageDescriptors );

	// Image samplers
	{
		samplerState_t samplerState{};
		samplerState.borderColor = SAMPLER_BORDER_BLACK;
		samplerState.borderColorIsFloat = true;
		samplerState.borderTransparent = false;
		samplerState.minLod = 0.0f;
		samplerState.maxLod = 16.0f;
		samplerState.maxAniso = 16.0f;

		samplerState.filter = SAMPLER_FILTER_NEAREST;
		resources.nearestSampler.Init( samplerState, resourceLifeTime_t::REBOOT );

		samplerState.filter = SAMPLER_FILTER_BILINEAR;

		for( uint32_t i = 0; i < SAMPLER_ADDRESS_MODES; ++i )
		{
			samplerState.addrMode = samplerAddress_t( i );

			samplerState.filter = samplerFilter_t::SAMPLER_FILTER_BILINEAR;
			resources.bilinearSamplers[ samplerState.addrMode ].Init( samplerState, resourceLifeTime_t::REBOOT );

			samplerState.filter = samplerFilter_t::SAMPLER_FILTER_TRILINEAR;
			resources.trilinearSamplers[ samplerState.addrMode ].Init( samplerState, resourceLifeTime_t::REBOOT );
		}

		samplerState.borderColor = SAMPLER_BORDER_WHITE;
		samplerState.borderColorIsFloat = true;
		samplerState.borderTransparent = false;
		samplerState.addrMode = samplerAddress_t::SAMPLER_ADDRESS_CLAMP_BORDER;
		samplerState.maxAniso = 0.0f;
		samplerState.pcf = true;

		resources.depthShadowSampler.Init( samplerState, resourceLifeTime_t::REBOOT );
	}

	viewCount = 0;

	// Shadow Views
	for ( uint32_t i = 0; i < MaxShadowViews; ++i )
	{
		renderViewCreateInfo_t info{};
		info.name = "Shadow View";
		info.viewMode = renderViewMode_t::SHADOW;
		info.viewId = viewCount;
		info.context = &renderContext;
		info.resources = &resources;
		info.isCubeView = ( resources.shadowMapImage[ i ]->info.type == imageType_t::IMAGE_TYPE_CUBE );

		info.clear = true;
		info.clearDepth = 1.0f;

		renderPassTransition_t& t = info.transition;
		{
			t = {};
			t.flags.readBefore = true;
			t.flags.readAfter = true;
		}

		shadowViews[ i ] = &views[ viewCount ];
		shadowViews[ i ]->Init( info );
		shadowViews[ i ]->AddCullMethod( new FrustumCullMethod( *shadowViews[ i ] ) );
		++viewCount;
	}

	// Raster Views
	{
		renderViewCreateInfo_t info{};
		info.name = "Main View";
		info.viewMode = renderViewMode_t::FORWARD;
		info.viewId = viewCount;
		info.context = &renderContext;
		info.resources = &resources;

		info.clear = true;
		info.clearColor = vec4f( 0.0f, 0.5f, 0.5f, 1.0f );

		renderPassTransition_t& t = info.transition;
		{
			t = {};
			t.flags.readBefore = true;
			t.flags.readAfter = true;
		}

		renderViews[ 0 ] = &views[ viewCount ];
		renderViews[ 0 ]->Init( info );
		renderViews[ 0 ]->AddCullMethod( new FrustumCullMethod( *renderViews[ 0 ] ) );
		renderViews[ 0 ]->AddCullMethod( new DistanceCullMethod( *renderViews[ 0 ], r_mainCameraDistanceCull ) );
		++viewCount;
	}

	if ( config.useCubeViews )
	{
		{
			extern CVar r_cubeWidth;
			extern CVar r_cubeHeight;

			imageInfo_t colorInfo{};
			colorInfo.width = r_cubeWidth.GetInt();
			colorInfo.height = r_cubeHeight.GetInt();
			colorInfo.mipLevels = MipCount( colorInfo.width, colorInfo.height );
			colorInfo.layers = 6;
			colorInfo.subsamples = IMAGE_SMP_1;
			colorInfo.fmt = IMAGE_FMT_RGBA_16;
			colorInfo.type = IMAGE_TYPE_CUBE;
			colorInfo.tiling = IMAGE_TILING_MORTON;

			resources.cubeFbColorImage->Create(
				colorInfo,
				"FB_cubeColor", GPU_IMAGE_RW | GPU_IMAGE_TRANSFER, resourceLifeTime_t::REBOOT
			);

			resources.cubeFbColorImage->RegisterResize( nullptr );

			imageInfo_t depthInfo = colorInfo;
			depthInfo.fmt = IMAGE_FMT_D_16;

			resources.cubeFbDepthImage->Create(
				depthInfo,
				"FB_cubeDepth", GPU_IMAGE_RW | GPU_IMAGE_TRANSFER_SRC, resourceLifeTime_t::REBOOT
			);

			resources.cubeFbDepthImage->RegisterResize( nullptr );
		}

		renderViewCreateInfo_t info{};
		info.name = "Cube View";
		info.viewMode = renderViewMode_t::FORWARD;
		info.viewId = viewCount;
		info.context = &renderContext;
		info.resources = &resources;

		info.isCubeView = true;

		info.clear = true;
		info.clearColor = vec4f( 0.0f, 0.5f, 0.5f, 1.0f );

		renderPassTransition_t& t = info.transition;
		{
			t = {};
			t.flags.readBefore = true;
			t.flags.readAfter = true;
		}

		renderViews[ 1 ] = &views[ viewCount ];
		renderViews[ 1 ]->Init( info );
		renderViews[ 1 ]->AddCullMethod( new FrustumCullMethod( *renderViews[ 1 ] ) );
		++viewCount;
	}

	// 2D views
	{
		renderViewCreateInfo_t info{};
		info.name = "2D";
		info.viewMode = renderViewMode_t::DRAW_2D;
		info.viewId = viewCount;
		info.context = &renderContext;
		info.resources = &resources;

		info.clear = false;
		info.clearColor = vec4f( 0.0f, 0.5f, 0.5f, 1.0f );
		info.finalize = true;

		view2Ds[ 0 ] = &views[ viewCount ];
		view2Ds[ 0 ]->Init( info );
		view2Ds[ 0 ]->AddCullMethod( new FrustumCullMethod( *view2Ds[ 0 ] ) );

		++viewCount;
	}

	assert( viewCount <= ( MaxViews - 1 ) ); // Last view is reserved for temp views

	for ( uint32_t i = 0; i < MaxShadowViews; ++i ) {
		shadowViews[ i ]->Commit();
	}
	renderViews[ 0 ]->Commit();

	if( config.useCubeViews ) {
		renderViews[ 1 ]->Commit();
	}
	view2Ds[ 0 ]->Commit();

	// Workaround for ImGui
	// It requires an image to initialize, so a temp framebuffer is created
	// Framebuffers are lightweight and just encapsulate images (in this case the swapchain backbuffer)
	{
		frameBufferCreateInfo_t imguiFbInfo{};
		imguiFbInfo.name = "ImGuiInitFB";
		imguiFbInfo.context = &renderContext;
		imguiFbInfo.lifetime = resourceLifeTime_t::REBOOT;
		imguiFbInfo.swapBuffering = swapBuffering_t::MULTI_FRAME;
		imguiFbInfo.color0 = g_swapChain.GetBackBuffer();

		FrameBuffer* imguiFb = new FrameBuffer();
		imguiFb->Create( imguiFbInfo );

		InitImGui( imguiFb );
	}

	uploader.Boot( &renderContext, &resources );

#ifdef USE_VULKAN_RTX
	resources.tlas = uploader.GetAccelerationStructure();
#endif

	ClearRuntimePipelineCache();
	BuildPipelines();

	// Upload queue commands
	uploader.Upload();

	FlushGPU();
}


void Renderer::Destroy()
{
	g_gpuTimerPool.Destroy();

	RenderResource::Cleanup( resourceLifeTime_t::FRAME );
	RenderResource::Cleanup( resourceLifeTime_t::RESIZE );

	g_swapChain.Destroy();

	ShutdownImGui();

	// Buffers
	gfxContext.Destroy();
	computeContext.Destroy();

	ShutdownShaderResources();

	uploader.Shutdown();

	// Sync
	gfxContext.presentSemaphore.Destroy();
	gfxContext.renderFinishedSemaphore.Destroy();
	frameCompleteSemaphore.Destroy();
	computeContext.semaphore.Destroy();

	for( size_t i = 0; i < MaxFrameStates; ++i )
	{
		gfxContext.frameFence[ i ].Destroy();
	}

	schedule->Clear();

	AllocatorMemory::DestroyVmaAllocator();

	context.Destroy( g_window );

	g_window.~Window();
}


void Renderer::Shutdown()
{
	FlushGPU();
	Destroy();
}


void Renderer::BuildSchedule( TaskSchedule* schedule )
{
	RenderViewContext viewContext;
	viewContext.activeViews = &activeViews[ 0 ];
	viewContext.renderViews = &renderViews[ 0 ];
	viewContext.shadowViews = &shadowViews[ 0 ];
	viewContext.view2Ds = &view2Ds[ 0 ];

	BuildSceneSchedule( renderContext.config, &renderContext, &resources, &viewContext, uploader.GetGeometry(), schedule );
}


void Renderer::InitApi( const renderConfig_t& cfg )
{
	{
		// Device Set-up
		context.Create( g_window );

		InitConfig( cfg ); // Must be after device must be set-up, but before everything is initialized

		int width, height;
		g_window.GetWindowSize( width, height );
		g_swapChain.Create( &g_window, width, height );
	}

	{
		// Memory Allocations
		renderContext.sharedMemory.Create( MaxSharedMemory, memoryRegion_t::SHARED, resourceLifeTime_t::REBOOT );
		renderContext.localMemory.Create( MaxLocalMemory, memoryRegion_t::LOCAL, resourceLifeTime_t::REBOOT );
		renderContext.scratchMemory.Create( MaxScratchMemory, memoryRegion_t::LOCAL, resourceLifeTime_t::REBOOT );
	}

	{
		// Create Frame Resources
		renderContext.frameBufferMemory.Create( MaxFrameBufferMemory, memoryRegion_t::LOCAL, resourceLifeTime_t::RESIZE );

		CreateSyncObjects();
		CreateFramebuffers();

		gfxContext.Create( "GFX Context", &renderContext );
		computeContext.Create( "Compute Context", &renderContext );
	}

	{
		ShaderBindSet* bindset = nullptr;

		bindset = &renderContext.bindSets[ bindset_global ];
		bindset->Create( "GlobalBindings", g_globalBindings, COUNTARRAY( g_globalBindings ) );

		bindset = &renderContext.bindSets[ bindset_pass ];
		bindset->Create( "PassBindings", g_passBindings, COUNTARRAY( g_passBindings ) );

		bindset = &renderContext.bindSets[ bindset_particle ];
		bindset->Create( "ParticleBindings", g_particleBindings, COUNTARRAY( g_particleBindings ) );

		bindset = &renderContext.bindSets[ bindset_computeImageReadback ];
		bindset->Create( "ComputeImageReadbackBindings", g_computeImageReadbackBindings, COUNTARRAY( g_computeImageReadbackBindings ) );

		bindset = &renderContext.bindSets[ bindset_computeGBuffer ];
		bindset->Create( "ComputeGBufferBindings", g_computeGBufferBindings, COUNTARRAY( g_computeGBufferBindings ) );

		bindset = &renderContext.bindSets[ bindset_imageShader ];
		bindset->Create( "ImageProcessBindings", g_imageProcessBindings, COUNTARRAY( g_imageProcessBindings ) );

#ifdef USE_VULKAN_RTX
		bindset = &renderContext.bindSets[ bindset_rayTracing ];
		bindset->Create( "RtBindings", g_rtBindings, COUNTARRAY( g_rtBindings ) );
#endif
	}
}


void Renderer::AssignBindSetsToGpuProgs()
{
	const ShaderBindSet& globalBindSet = renderContext.bindSets[ bindset_global ];
	const ShaderBindSet& passBindSet = renderContext.bindSets[ bindset_pass ];
	const ShaderBindSet& imageProcessBindSet = renderContext.bindSets[ bindset_imageShader ];

	{
		const uint32_t programCount = GpuProgramLib().Count();
		for ( uint32_t i = 0; i < programCount; ++i )
		{
			GpuProgram& prog = GpuProgramLib().Find( i )->Get();

			prog.bindsetCount = 0;

			if ( prog.type == pipelineType_t::RASTER )
			{
				prog.bindsets[ prog.bindsetCount ] = &globalBindSet;
				prog.bindsetCount += 1;

				{
					auto it = renderContext.bindSets.find( prog.bindHash );
					if ( it != renderContext.bindSets.end() ) {
						prog.bindsets[ prog.bindsetCount ] = &it->second;
					} else {
						prog.bindsets[ prog.bindsetCount ] = &passBindSet;
					}
					prog.bindsetCount += 1;
				}
			}
#ifdef USE_VULKAN_RTX
			else if ( prog.type == pipelineType_t::RAY_TRACING )
			{
				prog.bindsets[ prog.bindsetCount ] = &globalBindSet;
				prog.bindsetCount += 1;

				auto it = renderContext.bindSets.find( bindset_rayTracing );
				if ( it != renderContext.bindSets.end() )
				{
					prog.bindsets[ prog.bindsetCount ] = &it->second;
					prog.bindsetCount += 1;
				}
			}
#endif
			else
			{
				// COMPUTE and other pipeline types: single custom bindset
				auto it = renderContext.bindSets.find( prog.bindHash );
				if ( it != renderContext.bindSets.end() ) {
					prog.bindsets[ prog.bindsetCount ] = &it->second;
				} else {
					prog.bindsets[ prog.bindsetCount ] = &passBindSet;
				}
				prog.bindsetCount += 1;
			}
		}
	}
}


void Renderer::InitShaderResources()
{
	const ShaderBindSet& globalBindSet = renderContext.bindSets[ bindset_global ];
	const ShaderBindSet& particleBindSet = renderContext.bindSets[ bindset_particle ];

	renderContext.globalParms = renderContext.RegisterBindParm( "GlobalBindParms", & globalBindSet);

	{
		particleState.parms = renderContext.RegisterBindParm( "ParticleBindParms", &particleBindSet );
		particleState.x = ( MaxParticles / 256 );
	}

	{
		rc.redImage = &ImageLib().Find( "_red" )->Get();
		rc.blueImage = &ImageLib().Find( "_green" )->Get();
		rc.greenImage = &ImageLib().Find( "_blue" )->Get();
		rc.whiteImage = &ImageLib().Find( "_white" )->Get();
		rc.blackImage = &ImageLib().Find( "_black" )->Get();
		rc.lightGreyImage = &ImageLib().Find( "_lightGrey" )->Get();
		rc.darkGreyImage = &ImageLib().Find( "_darkGrey" )->Get();
		rc.brownImage = &ImageLib().Find( "_brown" )->Get();
		rc.cyanImage = &ImageLib().Find( "_cyan" )->Get();
		rc.yellowImage = &ImageLib().Find( "_yellow" )->Get();
		rc.purpleImage = &ImageLib().Find( "_purple" )->Get();
		rc.orangeImage = &ImageLib().Find( "_orange" )->Get();
		rc.pinkImage = &ImageLib().Find( "_pink" )->Get();
		rc.goldImage = &ImageLib().Find( "_gold" )->Get();
		rc.albImage = &ImageLib().Find( "_alb" )->Get();
		rc.nmlImage = &ImageLib().Find( "_nml" )->Get();
		rc.rghImage = &ImageLib().Find( "_rgh" )->Get();
		rc.mtlImage = &ImageLib().Find( "_mtl" )->Get();
		rc.defaultImage = &ImageLib().Find( "_default" )->Get();
		rc.defaultImageCube = &ImageLib().Find( "_defaultCube" )->Get();

		rc.defaultImageArray.Resize( 1 );
		rc.defaultImageArray.BindIndex( 0, rc.defaultImage );

		rc.defaultImageCubeArray.Resize( 1 );
		rc.defaultImageCubeArray.BindIndex( 0, rc.defaultImageCube );

		{
			imageInfo_t info{};
			info.width = 1;
			info.height = 1;
			info.mipLevels = 1;
			info.layers = 1;
			info.subsamples = IMAGE_SMP_1;
			info.fmt = IMAGE_FMT_R_16;
			info.type = IMAGE_TYPE_2D;
			info.tiling = IMAGE_TILING_MORTON;

			rc.defaultStorageImage.Create(
				info,
				"FB_defaultStorage", GPU_IMAGE_STORAGE | GPU_IMAGE_RW, resourceLifeTime_t::RESIZE
			);
		}
	}

	// Buffers
	{
		resources.globalConstants.Create(
			"Globals",
			swapBuffering_t::MULTI_FRAME,
			resourceLifeTime_t::REBOOT,
			1,
			sizeof( gpuGlobals_t ),
			bufferType_t::UNIFORM
		);
		resources.viewParms.Create(
			"View",
			swapBuffering_t::MULTI_FRAME,
			resourceLifeTime_t::REBOOT,
			MaxViews * MaxMultiViews,
			sizeof( gpuView_t ),
			bufferType_t::STORAGE
		);
		resources.surfaceParms.Create(
			"Surface",
			swapBuffering_t::MULTI_FRAME,
			resourceLifeTime_t::REBOOT,
			MaxSurfaces,
			sizeof( gpuSurface_t ),
			bufferType_t::STORAGE
		);
		resources.surfaceIdParms.Create(
			"SurfaceId",
			swapBuffering_t::MULTI_FRAME,
			resourceLifeTime_t::REBOOT,
			MaxViews * MaxSurfaces,
			sizeof( uint32_t ),
			bufferType_t::STORAGE
		);
		resources.materialBuffers.Create(
			"Material",
			swapBuffering_t::MULTI_FRAME,
			resourceLifeTime_t::REBOOT,
			MaxMaterials,
			sizeof( gpuMaterial_t ),
			bufferType_t::STORAGE
		);
		resources.lightParms.Create(
			"Light",
			swapBuffering_t::MULTI_FRAME,
			resourceLifeTime_t::REBOOT,
			MaxLights,
			sizeof( gpuLight_t ),
			bufferType_t::STORAGE
		);
		resources.particleBuffer.Create(
			"Particle",
			swapBuffering_t::MULTI_FRAME,
			resourceLifeTime_t::REBOOT,
			MaxParticles,
			sizeof( gpuParticle_t ),
			bufferType_t::STORAGE
		);
	}
}


void Renderer::ShutdownShaderResources()
{
	// Managed Cleanup
	RenderResource::Cleanup( resourceLifeTime_t::REBOOT );

	// Images
	const uint32_t textureCount = ImageLib().Count();
	for( uint32_t i = 0; i < textureCount; ++i )
	{
		const Image& texture = ImageLib().Find( i )->Get();
		delete texture.gpuImage;
	}

	for( uint32_t i = 0; i < MaxImageDescriptors; ++i )
	{
		resources.gpuImages2D.BindIndex( i, nullptr );
		resources.gpuImagesCube.BindIndex( i, nullptr );
	}

	// PSO
	Asset<BinaryFile>* pipelineCacheAsset = BinaryFileLib().Find( "PipelineCache" );
	if ( pipelineCacheAsset != nullptr ) {
		DumpPipelineCacheToDisk( *pipelineCacheAsset );
	}
	DestroyRuntimePipelineCache();

	const uint32_t shaderCount = GpuProgramLib().Count();
	for( uint32_t i = 0; i < shaderCount; ++i )
	{
		GpuProgram& prog = GpuProgramLib().Find( i )->Get();

		prog.DestroyApiObjects();
	}

	renderContext.FreeRegisteredBindParms();
}


#if defined( USE_IMGUI )
static void ImGuiCheckVkResult( VkResult err )
{
	if ( err == VK_SUCCESS ) {
		return;
	}
	THROW_ERROR( "ImGui Vulkan backend error: VkResult = " + std::to_string( static_cast<int>( err ) ) );
}
#endif


void Renderer::InitImGui( const FrameBuffer* fb )
{
#if defined( USE_IMGUI )
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
	// Setup Platform/Renderer bindings

#if defined( USE_VULKAN ) && defined( USE_GLFW )
	ImGui_ImplGlfw_InitForVulkan( g_window.window, true );
#endif

	assert( fb != nullptr );

	ImGui_ImplVulkan_InitInfo vkInfo = {};
	vkInfo.ApiVersion = VK_API_VERSION_1_2;
	vkInfo.Instance = context.instance;
	vkInfo.PhysicalDevice = context.physicalDevice;
	vkInfo.Device = context.device;
	vkInfo.QueueFamily = context.queueFamilyIndices[ QUEUE_GRAPHICS ];
	vkInfo.Queue = context.gfxContext;
	vkInfo.PipelineCache = nullptr;
	vkInfo.DescriptorPool = context.descriptorPool;
	vkInfo.Allocator = nullptr;
	vkInfo.MinImageCount = MaxFrameStates;
	vkInfo.ImageCount = MaxFrameStates;
	vkInfo.CheckVkResultFn = ImGuiCheckVkResult;
	vkInfo.UseDynamicRendering = true;
#ifdef USE_VULKAN
#ifdef IMGUI_IMPL_VULKAN_HAS_DYNAMIC_RENDERING
	{
		const renderAttachmentBits_t    attachBits = fb->GetAttachmentBits();
		const renderPassAttachmentMask_t attachMask = fb->GetAttachmentMask();
		static VkFormat colorFmt = ( attachMask & RENDER_PASS_MASK_COLOR0 ) ? vk_GetTextureFormat( attachBits.color0.fmt ) : VK_FORMAT_UNDEFINED;

		vkInfo.PipelineInfoMain.PipelineRenderingCreateInfo.sType                   = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
		vkInfo.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount    = ( colorFmt != VK_FORMAT_UNDEFINED ) ? 1 : 0;
		vkInfo.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &colorFmt;
	}
#endif
#endif

#ifdef USE_VULKAN
	ImGui_ImplVulkan_Init( &vkInfo );
#endif

	// Setup Dear ImGui style
	ImGui::StyleColorsDark();
#ifdef USE_GLFW
	ImGui_ImplGlfw_NewFrame();
#endif
#endif
}


void Renderer::ShutdownImGui()
{
#if defined( USE_IMGUI )
#ifdef USE_VULKAN
	ImGui_ImplVulkan_Shutdown();
#endif
#ifdef USE_GLFW
	ImGui_ImplGlfw_Shutdown();
#endif
	ImGui::DestroyContext();
#endif
}


void Renderer::BuildPipelines()
{
	SCOPED_TREE_TIMER( g_cpuTimerTree, BuildPipelines )

	Asset<BinaryFile>* pipelineCacheAsset = BinaryFileLib().Find( "PipelineCache" );
	if ( pipelineCacheAsset != nullptr ) {
		CreatePipelineCache( pipelineCacheAsset->Get() );
	}

	const uint32_t programCount = GpuProgramLib().Count();

	std::vector< Asset<GpuProgram>* > invalidAssets;
	invalidAssets.reserve( programCount );

	// 1. Collect stale shaders
	for ( uint32_t progIx = 0; progIx < programCount; ++progIx )
	{
		Asset<GpuProgram>* progAsset = GpuProgramLib().Find( progIx );
		if ( progAsset == nullptr ) {
			continue;
		}

		if ( progAsset->IsUploaded() ) {
			continue;
		}
		invalidAssets.push_back( progAsset );
	}

	if( invalidAssets.size() == 0 ) {
		return;
	}

	FlushGPU();

	// 2. Assign the bind sets (i.e. descriptor set layouts)
	AssignBindSetsToGpuProgs();

	// 3. Recreate shaders
	for ( auto it = invalidAssets.begin(); it != invalidAssets.end(); ++it )
	{
		Asset<GpuProgram>* progAsset = *it;
		GpuProgram& prog = progAsset->Get();

		prog.DestroyApiObjects();
		prog.CreateApiObjects();
	}

	// 4. Rebuild Pipelines
	// This does nothing on first load. The rest of the renderer will take care of actually building the pipeline
	// The rederer needs additional state (e.g. blend modes), that make it hard to build a priori
	// The upload mechanism is there mostly to trigger the upload process, unfortunately this is complex for shaders
	for( auto it = invalidAssets.begin(); it != invalidAssets.end(); ++it )
	{
		Asset<GpuProgram>* progAsset = *it;
		DestoryAllPipelines( *progAsset );
		progAsset->CompleteUpload();
	}
}


void Renderer::CreateFramebuffers()
{
	int width = 0;
	int height = 0;
	g_window.QueryWindowFrameBufferSize( width, height );

	renderContext.displayWidth = width;
	renderContext.displayHeight = height;

	resources.RegisterOutputImages();

	// TODO: Force all FrameBuffers to be resize for now
	// TODO: Need new function or have resize callback/function that adjusts dimensions if marked as RESIZE
	const resourceLifeTime_t lifeTime = resourceLifeTime_t::RESIZE;

	// Shadow images
	for( uint32_t shadowIx = 0; shadowIx < MaxShadowMaps; ++shadowIx )
	{
		imageInfo_t info{};
		info.width = Renderer::ShadowMapWidth;
		info.height = Renderer::ShadowMapHeight;
		info.mipLevels = 1;
		info.layers = 1;
		info.subsamples = IMAGE_SMP_1;
		info.fmt = IMAGE_FMT_D_32;
		info.type = IMAGE_TYPE_2D;
		info.tiling = IMAGE_TILING_MORTON;

		Image* shadowImage = resources.shadowMapImage[ shadowIx ];

		shadowImage->Create(
			info,
			"FB_shadowMap", GPU_IMAGE_RW, lifeTime
		);

		shadowImage->RegisterResize( nullptr );
	}

	// Main Scene Render Images
	{
		imageInfo_t info{};
		info.width = width;
		info.height = height;
		info.mipLevels = 1;
		info.layers = 1;
		info.subsamples = renderContext.config.mainColorSubSamples;
		info.fmt = IMAGE_FMT_RGBA_16;
		info.type = IMAGE_TYPE_2D;
		info.tiling = IMAGE_TILING_MORTON;

		resources.mainColorImage->Create(
			info,
			"FB_mainColor", GPU_IMAGE_RW | GPU_IMAGE_TRANSFER_SRC, lifeTime
		);

		resources.gBufferLayerImage0->Create(
			info,
			"FB_gBufferLayer", GPU_IMAGE_RW | GPU_IMAGE_STORAGE | GPU_IMAGE_TRANSFER_SRC, lifeTime
		);

		resources.gBufferLayerImage1->Create(
			info,
			"FB_gBufferLayer", GPU_IMAGE_RW | GPU_IMAGE_STORAGE | GPU_IMAGE_TRANSFER_SRC, lifeTime
		);

		info.fmt = IMAGE_FMT_RG_32_UINT;

		resources.visBufferImage->Create(
			info,
			"FB_visBuffer", GPU_IMAGE_RW, lifeTime
		);

		info.fmt = IMAGE_FMT_D_32_S8;
		info.type = IMAGE_TYPE_2D;

		resources.depthStencilImage->Create(
			info,
			"FB_viewDepth", GPU_IMAGE_RW | GPU_IMAGE_TRANSFER_SRC, lifeTime
		);
	}

	// Post-Scene Render Images
	{
		imageInfo_t info{};
		info.width = width;
		info.height = height;
		info.mipLevels = MipCount( info.width, info.height );
		info.layers = 1;
		info.subsamples = IMAGE_SMP_1;
		info.fmt = resources.mainColorImage->info.fmt;
		info.type = IMAGE_TYPE_2D;
		info.tiling = resources.mainColorImage->info.tiling;

		resources.mainColorResolvedImage->Create(
			info,
			"FB_mainColorResolvedImage", GPU_IMAGE_RW | GPU_IMAGE_TRANSFER, lifeTime
		);

		info.fmt = resources.gBufferLayerImage0->info.fmt;
		resources.gBufferLayerResolvedImage0->Create(
			info,
			"FB_gBufferLayerResolvedImage0", GPU_IMAGE_RW | GPU_IMAGE_TRANSFER, lifeTime
		);

		info.fmt = resources.gBufferLayerImage1->info.fmt;
		resources.gBufferLayerResolvedImage1->Create(
			info,
			"FB_gBufferLayerResolvedImage1", GPU_IMAGE_RW | GPU_IMAGE_TRANSFER, lifeTime
		);

		resources.blurredImage->Create(
			info,
			"FB_blurredImage", GPU_IMAGE_RW | GPU_IMAGE_TRANSFER, lifeTime
		);
	}

	// Depth-stencil views
	{
		imageSubResourceView_t depthView = resources.depthStencilImage->subResourceView;
		depthView.aspect = IMAGE_ASPECT_DEPTH_FLAG;
		resources.depthImageView.Init( resources.depthStencilImage, resources.depthStencilImage->info, depthView, lifeTime );

		imageSubResourceView_t stencilView = resources.depthStencilImage->subResourceView;
		stencilView.aspect = IMAGE_ASPECT_STENCIL_FLAG;
		resources.stencilImageView.Init( resources.depthStencilImage, resources.depthStencilImage->info, stencilView, lifeTime );
	}

	// Resolve depth-stencil image
	{
		imageInfo_t info{};
		info.width = width;
		info.height = height;
		info.mipLevels = 1;
		info.layers = 1;
		info.subsamples = IMAGE_SMP_1;
		info.fmt = IMAGE_FMT_RG_32;
		info.type = IMAGE_TYPE_2D;
		info.tiling = resources.depthStencilImage->info.tiling;

		resources.depthStencilResolvedImage->Create(
			info,
			"FB_depthStencilResolvedImage", GPU_IMAGE_RW, lifeTime
		);
	}

	// Depth-stencil views
	{
		resources.depthResolvedImageView.Init( resources.depthStencilResolvedImage, resources.depthStencilResolvedImage->info, lifeTime );
		resources.stencilResolvedImageView.Init( resources.depthStencilResolvedImage, resources.depthStencilResolvedImage->info, lifeTime );
	}

	// Temp image
	{
		imageInfo_t info{};
		info.width = width;
		info.height = height;
		info.mipLevels = MipCount( width, height );
		info.layers = 1;
		info.subsamples = IMAGE_SMP_1;
		info.fmt = IMAGE_FMT_RGBA_16;
		info.type = IMAGE_TYPE_2D;
		info.tiling = IMAGE_TILING_MORTON;

		resources.tempColorImage->Create(
			info,
			"FB_tempColor", GPU_IMAGE_RW, lifeTime
		);
	}

	// Aliasable heap for temp images
	// Conservative sizing so aliased images fit within the space
	{
		imageInfo_t heapRef{};
		heapRef.width = width;
		heapRef.height = height;
		heapRef.mipLevels = 1;
		heapRef.layers = 1;
		heapRef.subsamples = IMAGE_SMP_1;
		heapRef.fmt = IMAGE_FMT_RGBA_32;
		heapRef.type = IMAGE_TYPE_2D;
		heapRef.tiling = IMAGE_TILING_MORTON;

		resources.tempColorImageHeap.Create( "FB_TempColorHeap", heapRef, GPU_IMAGE_RW, resourceLifeTime_t::RESIZE );
	}

	// Luminance MIP-chain
	{
		imageInfo_t info{};
		info.width = 1024;
		info.height = 1024;
		info.mipLevels = MipCount( info.width, info.height );
		info.layers = 1;
		info.subsamples = IMAGE_SMP_1;
		info.fmt = IMAGE_FMT_R_16;
		info.type = IMAGE_TYPE_2D;
		info.tiling = IMAGE_TILING_MORTON;

		resources.currentLum->Create(
			info,
			"FB_currentLuminance", GPU_IMAGE_RW | GPU_IMAGE_TRANSFER_SRC, lifeTime
		);

		resources.currentLum->RegisterResize( nullptr );
	}
}


void Renderer::CreateSyncObjects()
{
	gfxContext.presentSemaphore.Create( "PresentSemaphore" );
	gfxContext.renderFinishedSemaphore.Create( "RenderSemaphore" );
	computeContext.semaphore.Create( "ComputeSemaphore" );
	frameCompleteSemaphore.Create( "FrameCompleteTimeline" );

	for ( size_t i = 0; i < MaxFrameStates; ++i ) {
		gfxContext.frameFence[ i ].Create( "FrameFence" );
	}

#ifdef USE_VULKAN
	gfxContext.presentSemaphore.waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
	frameCompleteSemaphore.waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
#endif
}
