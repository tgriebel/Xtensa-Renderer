#include <SysCore/timerTree.h>

#include "../render_core/renderer.h"
#include "renderview.h"
#include "cullMethod.h"
#include "../render_binding/bindings.h"
#include "../render_binding/pipeline.h"
#include "../globals/assetDefs.h"
#include "../scene/entity.h"
#include "../render_resources/gpuImage.h"

#if defined( USE_IMGUI )
#include "../../../external/imgui/imgui.h"
#endif

#include "../app/window.h"
#include "../app/input.h"
#include "../render_core/debugMenu.h"

#include "../draw_passes/debug2dPass.h"
#include "../draw_passes/debug3dPass.h"
#include "../draw_passes/prePass.h"
#include "../draw_passes/opaquePass.h"
#include "../draw_passes/transPass.h"
#include "../draw_passes/shadowPass.h"
#include "../draw_passes/skyboxPass.h"
#include "../draw_passes/postPass.h"
#include "../draw_passes/wireFramePass.h"

extern Scene*	g_scene;
extern SysCore::TimerTree g_cpuTimerTree;
extern Window	g_window;

void DrawDebugMenu( RenderView& view )
{
#if defined( USE_IMGUI )
	ImGui::Begin( "Control Panel" );

	if ( ImGui::BeginTabBar( "Tabs" ) )
	{
		for ( uint32_t i = 0; i < view.GetDebugMenuCount(); ++i ) {
			( *view.GetDebugMenu( i ) )( );
		}
		ImGui::EndTabBar();
	}
	ImGui::End();
#endif
}


RenderView::RenderView()
{
	m_viewport = viewport_t( 0, 0, DefaultDisplayWidth, DefaultDisplayHeight, 0.0f, 1.0f );

	m_multiViewCount = 1;

	m_viewBufferId = -1;
	m_surfaceBufferId = -1;
	m_committed = false;

	m_numLights = 0;
	m_skyboxImage = nullptr;

	for( uint32_t multiViewIndex = 0; multiViewIndex < MaxMultiViews; ++multiViewIndex )
	{
		m_viewMatrices[ multiViewIndex ] = mat4x4f( 1.0f );
		m_projMatrices[ multiViewIndex ] = mat4x4f( 1.0f );
		m_invProjMatrices[ multiViewIndex ] = mat4x4f( 1.0f );
		m_viewProjMatrices[ multiViewIndex ] = mat4x4f( 1.0f );

		for( uint32_t passIndex = 0; passIndex < DRAWPASS_COUNT; ++passIndex )
		{
			m_passes[ multiViewIndex ][ passIndex ] = nullptr;
		}
	}
	m_region = renderViewMode_t::UNKNOWN;
}


RenderView::~RenderView()
{
	for ( uint32_t multiViewIndex = 0; multiViewIndex < MaxMultiViews; ++multiViewIndex )
	{
		for ( uint32_t passIndex = 0; passIndex < DRAWPASS_COUNT; ++passIndex )
		{
			if ( m_passes[ multiViewIndex ] != nullptr )
			{
				delete m_passes[ multiViewIndex ][ passIndex ];
				m_passes[ multiViewIndex ][ passIndex ] = nullptr;
			}
		}
	}

	for ( CullMethod* method : m_cullMethods ) {
		delete method;
	}
	m_cullMethods.clear();
}


bool RenderView::CullTest( const Surface& surf, const mat4x4f& matrix ) const
{
	for ( const CullMethod* method : m_cullMethods )
	{
		if ( method->Cull( surf, matrix ) ) {
			return true;
		}
	}
	return false;
}


void RenderView::Init( const renderViewCreateInfo_t& info )
{
	const uint32_t frameStateCount = MaxFrameStates;

	m_name = info.name;
	m_region = info.viewMode;
	m_resources = info.resources;
	m_surfaceBufferId = info.viewId;
	m_viewBufferId = info.viewId;

	m_multiViewCount = info.isCubeView ? 6 : 1;
	m_isCubeView = info.isCubeView;

	m_context = info.context;

	for( uint32_t multiViewIndex = 0; multiViewIndex < m_multiViewCount; ++multiViewIndex )
	{
		m_uploadViewIds[ multiViewIndex ] = m_resources->NextRenderView( m_viewParmeters[ multiViewIndex ] );
	}

	for ( uint32_t multiViewIndex = 0; multiViewIndex < m_multiViewCount; ++multiViewIndex )
	{
		for ( uint32_t passIx = 0; passIx < DRAWPASS_COUNT; ++passIx ) {
			m_passes[ multiViewIndex ][ passIx ] = nullptr;
		}
	}

	uint32_t beginPass;
	uint32_t endPass;

	switch ( m_region )
	{
		case renderViewMode_t::SHADOW:
		{
			beginPass = DRAWPASS_SHADOW_BEGIN;
			endPass = DRAWPASS_SHADOW_END;
		} break;
		case renderViewMode_t::FORWARD:
		case renderViewMode_t::VISIBILITY:
		case renderViewMode_t::DEFERRED:
		{
			beginPass = DRAWPASS_MAIN_BEGIN;
			endPass = DRAWPASS_MAIN_END;
		} break;
		case renderViewMode_t::DRAW_2D:
		{
			beginPass = DRAWPASS_2D_BEGIN;
			endPass = DRAWPASS_2D_END;
		} break;
	}

	for ( uint32_t multiViewIndex = 0; multiViewIndex < m_multiViewCount; ++multiViewIndex )
	{
		FrameBuffer* fb = nullptr;

		for ( uint32_t passIx = beginPass; passIx <= endPass; ++passIx )
		{
			switch( passIx )
			{
				case DRAWPASS_SHADOW:
					m_passes[ multiViewIndex ][ passIx ] = new ShadowPass( m_context, fb );
					break;
				case DRAWPASS_PREPASS:
					m_passes[ multiViewIndex ][ passIx ] = new PrePass( m_context, fb );
					break;
				case DRAWPASS_OPAQUE:
					m_passes[ multiViewIndex ][ passIx ] = new OpaquePass( m_context, fb );
					break;
				case DRAWPASS_SKYBOX:
					m_passes[ multiViewIndex ][ passIx ] = new SkyboxPass( m_context, fb );
					break;
				case DRAWPASS_TRANS:
					m_passes[ multiViewIndex ][ passIx ] = new TransPass( m_context, fb );
					break;
				case DRAWPASS_DEBUG_3D:
					m_passes[ multiViewIndex ][ passIx ] = new Debug3dPass( m_context, fb );
					break;
				case DRAWPASS_DEBUG_WIREFRAME:
					m_passes[ multiViewIndex ][ passIx ] = new WireframePass( m_context, fb );
					break;
				case DRAWPASS_2D:
					m_passes[ multiViewIndex ][ passIx ] = new PostPass( m_context, fb );
					break;
				case DRAWPASS_DEBUG_2D:
					m_passes[ multiViewIndex ][ passIx ] = new Debug2dPass( m_context, fb );
					break;
			}

			const ShaderBindSet* bindset_pass = m_context->LookupBindSet( "bindset_pass"  );
			m_passes[ multiViewIndex ][ passIx ]->parms = m_context->RegisterBindParm( std::string( m_name ) + "BindParms", bindset_pass );
		}
	}

	m_transitionState = info.transition;

	m_finalizeImage = info.finalize;

	clearColorTransition_t clearTransition = {};
	if( info.clear )
	{
		clearTransition.clearColor0 = true;
		clearTransition.clearColor1 = true;
		clearTransition.clearColor2 = true;
		clearTransition.color0 = info.clearColor;
		clearTransition.color1 = info.clearColor;
		clearTransition.color2 = info.clearColor;
		clearTransition.clearDepth = true;
		clearTransition.depthValue = info.clearDepth;
		clearTransition.clearStencil = true;
		clearTransition.stencilValue = info.clearStencil;
	}

	for ( uint32_t multiViewIndex = 0; multiViewIndex < m_multiViewCount; ++multiViewIndex )
	{
		for ( uint32_t passIx = beginPass; passIx <= endPass; ++passIx )
		{
			DrawPass* pass = m_passes[ multiViewIndex ][ passIx ];
			pass->SetClear( info.clear );
			pass->SetClearTransition( clearTransition );
		}
	}
}


void RenderView::FrameBegin( const drawPass_t begin, const drawPass_t end )
{
	if( IsCommitted() == false )
	{
		return;
	}

	const uint64_t currentFrame = m_context->FrameNumber();

	// View data
	{	
		const uint32_t multiViewCount = GetMultiViewCount();
		for( uint32_t multiViewIndex = 0; multiViewIndex < multiViewCount; ++multiViewIndex )
		{
			gpuView_t viewBuffer = {};

			const vec2i& frameSize = GetFrameSize(); // TODO: Deprecated
			viewBuffer.viewMat = GetViewMatrix( multiViewIndex );
			viewBuffer.projMat = GetProjMatrix( multiViewIndex );
			viewBuffer.invProjMat = GetInvProjMatrix( multiViewIndex );
			viewBuffer.prevViewProjMat = GetPreviousViewProjMatrix( multiViewIndex );
			viewBuffer.viewProjMat = GetViewProjMatrix( multiViewIndex );
			viewBuffer.viewOrigin = GetViewOrigin();
			viewBuffer.dimensions = vec4f( (float)frameSize[ 0 ], (float)frameSize[ 1 ], 1.0f / frameSize[ 0 ], 1.0f / frameSize[ 1 ] );
			viewBuffer.numLights = m_numLights;
			viewBuffer.skyboxCubeId = ( m_skyboxImage != nullptr ) ? m_skyboxImage->gpuImage->GetId() : 0;

			mat4x4f invCheck = viewBuffer.invProjMat * viewBuffer.projMat;
			assert( IsIdentity( invCheck, 0.001f ) );

			m_viewParmeters[ multiViewIndex ].SetPos(0);
			m_viewParmeters[ multiViewIndex ].CopyData( &viewBuffer, sizeof( viewBuffer ) );
		}
	}

	// Bindings
	if( m_lastUpdateFrame != currentFrame )
	{
		for( uint32_t multiViewIndex = 0; multiViewIndex < MaxMultiViews; ++multiViewIndex )
		{
			for( uint32_t passIx = 0; passIx < DRAWPASS_COUNT; ++passIx )
			{
				DrawPass* pass = m_passes[ multiViewIndex ][ passIx ];
				if( pass == nullptr )
				{
					continue;
				}
				pass->parms->Bind( BINDING_NAME( surfaceIdBuffer ), m_drawGroup[ passIx ].SurfaceIdBuffer() );
			}
		}

		m_lastUpdateFrame = currentFrame;
	}

	// Draw Passes
	for ( uint32_t multiViewIndex = 0; multiViewIndex < MaxMultiViews; ++multiViewIndex )
	{
		for ( uint32_t passIx = begin; passIx <= end; ++passIx )
		{
			DrawPass* pass = m_passes[ multiViewIndex ][ passIx ];
			if ( pass == nullptr ) {
				continue;
			}
			pass->FrameBegin( m_resources );
		}
	}
}


void RenderView::FrameEnd( const drawPass_t begin, const drawPass_t end )
{
	for ( uint32_t multiViewIndex = 0; multiViewIndex < MaxMultiViews; ++multiViewIndex )
	{
		m_previousViewProjMatrices[ multiViewIndex ] = m_viewProjMatrices[ multiViewIndex ];

		for ( uint32_t passIx = begin; passIx <= end; ++passIx )
		{
			DrawPass* pass = m_passes[ multiViewIndex ][ passIx ];
			if ( pass == nullptr ) {
				continue;
			}
			pass->FrameEnd();
		}
	}
}


bool RenderView::NeedsResize() const
{
	return ( m_context == nullptr ) || ( m_context->FrameNumber() != m_lastResizeFrame );
}


void RenderView::Resize()
{
	if( NeedsResize() == false ) {
		return;
	}

	for ( uint32_t multiViewIndex = 0; multiViewIndex < m_multiViewCount; ++multiViewIndex )
	{
		for ( uint32_t passIx = 0; passIx < DRAWPASS_COUNT; ++passIx )
		{
			DrawPass* pass = m_passes[ multiViewIndex ][ passIx ];
			if ( pass == nullptr ) {
				continue;
			}
			pass->Resize();
		}
	}
	const vec2i frameSize = GetFrameSize(); // TODO: Deprecated
	SetViewRect( 0, 0, frameSize[ 0 ], frameSize[ 1 ] );

	m_lastResizeFrame = m_context->FrameNumber();
}


void RenderView::SetDrawPassFB( FrameBuffer* fb, const uint32_t passBeginIx, const uint32_t passEndIx )
{
	const uint32_t multiViewCount = GetMultiViewCount();
	for( uint32_t multiViewIndex = 0; multiViewIndex < multiViewCount; ++multiViewIndex )
	{
		for( uint32_t passIx = passBeginIx; passIx <= passEndIx; ++passIx )
		{
			DrawPass* pass = m_passes[ multiViewIndex ][ passIx ];
			if( pass == nullptr )
			{
				continue;
			}
			pass->SetFrameBuffer( fb );
		}
	}
}


void RenderView::SetDrawPassClearTransition( const clearColorTransition_t& transition, const uint32_t passBeginIx, const uint32_t passEndIx )
{
	const uint32_t multiViewCount = GetMultiViewCount();
	for( uint32_t multiViewIndex = 0; multiViewIndex < multiViewCount; ++multiViewIndex )
	{
		for( uint32_t passIx = passBeginIx; passIx <= passEndIx; ++passIx )
		{
			DrawPass* pass = m_passes[ multiViewIndex ][ passIx ];
			if( pass == nullptr )
			{
				continue;
			}
			pass->SetClearTransition( transition );
		}
	}
}


void RenderView::SetViewRect( const int32_t x, const int32_t y, const uint32_t width, const uint32_t height )
{
	m_viewport.x = x;
	m_viewport.y = y;
	m_viewport.width = width;
	m_viewport.height = height;
}


drawPass_t RenderView::ViewRegionPassBegin() const
{
	switch ( m_region )
	{
		case renderViewMode_t::SHADOW:		return DRAWPASS_SHADOW_BEGIN;
		case renderViewMode_t::FORWARD:		return DRAWPASS_MAIN_BEGIN;
		case renderViewMode_t::DEFERRED:	return DRAWPASS_MAIN_BEGIN;
		case renderViewMode_t::VISIBILITY:	return DRAWPASS_MAIN_BEGIN;
		case renderViewMode_t::DRAW_2D:		return DRAWPASS_2D_BEGIN;
	}
	return DRAWPASS_COUNT;
}


drawPass_t RenderView::ViewRegionPassEnd() const
{
	switch ( m_region )
	{
		case renderViewMode_t::SHADOW:		return DRAWPASS_SHADOW_END;
		case renderViewMode_t::FORWARD:		return DRAWPASS_MAIN_END;
		case renderViewMode_t::DEFERRED:	return DRAWPASS_MAIN_END;
		case renderViewMode_t::VISIBILITY:	return DRAWPASS_MAIN_END;
		case renderViewMode_t::DRAW_2D:		return DRAWPASS_2D_END;
	}
	return DRAWPASS_COUNT;
}


renderPassTransition_t RenderView::TransitionState() const
{
	return m_transitionState;
}


bool RenderView::Finalize() const
{
	return m_finalizeImage;
}


// Deprecated. RenderViews no longer own a framebuffer
vec2i RenderView::GetFrameSize() const
{
	const DrawPass* pass = m_passes[ 0 ][ ViewRegionPassBegin() ];
	if( ( pass == nullptr ) || ( pass->GetFrameBuffer() == nullptr ) ) {
		return vec2i( 0, 0 );
	}
	const FrameBuffer* fb = pass->GetFrameBuffer();
	return vec2i( static_cast<int32_t>( fb->GetWidth() ), static_cast<int32_t>( fb->GetHeight() ) );
}


const viewport_t& RenderView::GetViewport() const
{
	return m_viewport;
}


const mat4x4f& RenderView::GetViewMatrix( const uint32_t multiViewIndex ) const
{
	return m_viewMatrices[ multiViewIndex ];
}


const mat4x4f& RenderView::GetProjMatrix( const uint32_t multiViewIndex ) const
{
	return m_projMatrices[ multiViewIndex ];
}


const mat4x4f& RenderView::GetInvProjMatrix( const uint32_t multiViewIndex ) const
{
	return m_invProjMatrices[ multiViewIndex ];
}


const mat4x4f& RenderView::GetViewProjMatrix( const uint32_t multiViewIndex ) const
{
	return m_viewProjMatrices[ multiViewIndex ];
}


const mat4x4f& RenderView::GetPreviousViewProjMatrix( const uint32_t multiViewIndex ) const
{
	return m_previousViewProjMatrices[ multiViewIndex ];
}


int32_t RenderView::GetViewBufferUploadId( const int32_t multiViewIndex ) const
{
	return m_uploadViewIds[ multiViewIndex ];
}


uint32_t RenderView::GetMultiViewCount() const
{
	return m_multiViewCount;
}


const char* RenderView::GetName() const
{
	return m_name;
}


const renderViewMode_t RenderView::GetViewMode() const
{
	return m_region;
}


const bool RenderView::CanRenderSurface( const Material& material, const renderFlags_t renderFlags ) const
{
	if( GetViewMode() == renderViewMode_t::SHADOW )
	{
		if( material.GetShader( DRAWPASS_SHADOW ) == INVALID_HDL )
		{
			return false;
		}
		if( HasFlags( renderFlags, renderFlags_t::NO_SHADOWS ) )
		{
			return false;
		}
		if( HasFlags( renderFlags, renderFlags_t::SKIP_OPAQUE ) )
		{
			return false;
		}
	}
	else if( GetViewMode() == renderViewMode_t::DRAW_2D )
	{
		if( ( material.GetShader( DRAWPASS_2D ) == INVALID_HDL ) && ( material.GetShader( DRAWPASS_DEBUG_2D ) == INVALID_HDL ) )
		{
			return false;
		}
	}
	else if( GetViewMode() == renderViewMode_t::FORWARD )
	{
		const drawPass_t mainPasses[] = { DRAWPASS_PREPASS,
											DRAWPASS_OPAQUE,
											DRAWPASS_SKYBOX,
											DRAWPASS_TRANS,
											DRAWPASS_DEBUG_3D,
											DRAWPASS_DEBUG_WIREFRAME
		};
		const uint32_t passCount = COUNTARRAY( mainPasses );

		uint32_t passId = 0;
		for( passId = 0; passId < passCount; ++passId )
		{
			if( material.GetShader( mainPasses[ passId ] ) != INVALID_HDL )
			{
				break;
			}
		}
		if( passId >= passCount )
		{
			return false;
		}
	}
	return true;
}


void RenderView::AddModelsToView( const CommittedModelRegistry& registry )
{
	SCOPED_TREE_TIMER( g_cpuTimerTree, AddModelsToView )

	assert( DRAWPASS_COUNT <= Material::MaxMaterialShaders );

	// 1. Add new models
	{
		SCOPED_TREE_TIMER( g_cpuTimerTree, AddModels )

		const int32_t newModelCount = registry.GetNewModelCount();
		for ( int32_t newIx = 0; newIx < newModelCount; ++newIx )
		{
			const CommittedModel* committedModel = nullptr;
			registry.GetNewModelAtIndex( newIx, &committedModel );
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

				if( CanRenderSurface( material, renderFlags ) == false ) {
					continue;
				}

				const slotIndex_t resolvedSlot = ( baseSlot + static_cast<slotIndex_t>( i ) );

				const bool isOutlined = HasFlags( renderFlags, renderFlags_t::OUTLINE );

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

					const DrawPass* pass = m_passes[ 0 ][ passIx ];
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

					m_drawGroup[ passIx ].Add( resolvedSlot, surf, committedModel, i );
				}
			}
		}
	}

	// 2. Test visibility
	{
		SCOPED_TREE_TIMER( g_cpuTimerTree, TestVisibility )

		for ( uint32_t passIx = 0; passIx < DRAWPASS_COUNT; ++passIx )
		{
			RenderVisibilitySet& visibility = m_visibilitySets[ passIx ];
			visibility.ResetVisibility();

			const uint32_t rawCount = m_drawGroup[ passIx ].InstanceCount();
			for ( uint32_t rawIx = 0; rawIx < rawCount; ++rawIx )
			{
				const CommittedModel* committedModel = m_drawGroup[ passIx ].CommittedModelAt( rawIx );
				const uint32_t surfIx = m_drawGroup[ passIx ].SurfIndexInModelAt( rawIx );

				Asset<Model>* modelAsset = ModelLib().Find( committedModel->GetModelHandle() );
				Model& model = modelAsset->Get();

				if ( CullTest( model.surfs[ surfIx ], committedModel->GetMatrix() ) == false ) {
					visibility.MarkVisible( rawIx );
				}
			}
		}
	}
}


const void RenderView::Commit()
{
	m_committed = true;;
}


bool RenderView::IsCommitted() const
{
	return m_committed;
}


void RenderView::PackageDrawGroups( const GeometryContext* geo )
{
	SCOPED_TREE_TIMER( g_cpuTimerTree, PackageDrawGroups )

	uint32_t drawGroupOffset = 0;
	for ( uint32_t passIx = 0; passIx < DRAWPASS_COUNT; ++passIx )
	{
		m_drawGroup[ passIx ].Pack( m_visibilitySets[ passIx ] );
		m_drawGroup[ passIx ].AssignGeometryResources( geo );

		const uint32_t instanceCount = m_drawGroup[ passIx ].VisibleInstanceCount();

		m_drawGroup[ passIx ].AssignSurfaceIdBuffer( AllocateSurfaceBufferView( m_resources->surfaceIdParms, drawGroupOffset, instanceCount ) );
		m_drawGroup[ passIx ].UploadSurfaceIds();
		drawGroupOffset += instanceCount;
	}
}


void RenderView::SetCamera( const Camera& camera, const bool reverseZ, const uint32_t multiView )
{
	m_viewMatrices[ multiView ] = camera.GetViewMatrix();
	m_projMatrices[ multiView ] = camera.GetPerspectiveMatrix( reverseZ );
	m_invProjMatrices[ multiView ] = camera.GetInversePerspectiveMatrix( reverseZ );
	m_viewProjMatrices[ multiView ] = m_projMatrices[ multiView ] * m_viewMatrices[ multiView ];

	m_viewport.near = camera.GetNearClip();
	m_viewport.far = camera.GetFarClip();

	m_viewOrigin = camera.GetOrigin().xyz;

	for ( CullMethod* method : m_cullMethods ) {
		method->OnCameraUpdated( camera );
	}
}


void RenderView::SetCamera2D( const Camera& camera, const vec4f& frame, const uint32_t multiView )
{
	m_viewMatrices[ multiView ] = mat4x4f::Identity();
	m_projMatrices[ multiView ] = camera.GetOrthographicMatrix( frame[ 0 ], frame[ 1 ], frame[ 3 ], frame[ 2 ] );
	m_invProjMatrices[ multiView ] = camera.GetInverseOrthographicMatrix( frame[ 0 ], frame[ 1 ], frame[ 3 ], frame[ 2 ] );
	m_viewProjMatrices[ multiView ] = m_projMatrices[ multiView ] * m_viewMatrices[ multiView ];

	m_viewport.near = camera.GetNearClip();
	m_viewport.far = camera.GetFarClip();

	m_viewOrigin = camera.GetOrigin().xyz;
}

void RenderView::AttachDebugMenu( const debugMenuFuncPtr funcPtr )
{
	m_debugMenus.Append( funcPtr );
}
