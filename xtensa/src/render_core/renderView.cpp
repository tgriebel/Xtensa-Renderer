#include "../render_core/renderer.h"
#include "renderview.h"
#include "../render_binding/bindings.h"
#include "../scene/entity.h"
#include "../render_resources/gpuImage.h"

#if defined( USE_IMGUI )
#include "../../../external/imgui/imgui.h"
#endif

#include "../app/window.h"
#include "../app/input.h"
#include "../app/imguiInterface.h"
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
extern Window	g_window;

void DrawDebugMenu( RenderView& view )
{
#if defined( USE_IMGUI )
	ImGui::Begin( "Control Panel" );

	if ( ImGui::BeginTabBar( "Tabs" ) )
	{
		for ( uint32_t i = 0; i < view.debugMenus.Count(); ++i ) {
			( *view.debugMenus[ i ] )( );
		}
		ImGui::EndTabBar();
	}
	ImGui::End();
#endif
}


void DrawMinimapOverlay( const Image* image )
{
#if defined( USE_IMGUI )
	extern void AddImageViewerCallback( ImDrawList* dl, const imageViewerCallbackData_t& callbackData );

	int width, height;
	g_window.GetWindowSize( width, height );

	const float margin = 16.0f;
	const float size = 256.0f * 0.9f; // 90% of the original on-screen size

	imageViewerCallbackData_t data{};
	data.image				= image;
	data.x					= static_cast<float>( width ) - size - margin;
	data.y					= margin;
	data.width				= size;
	data.height				= size;
	data.tint				= vec4f( 1.0f, 1.0f, 1.0f, 0.6f ); // 60% alpha
	data.rangeMin			= 0.0f;
	data.rangeMax			= 1.0f;
	data.flags				= 0x02; // Apply sRGB gamma
	data.mipLevel			= 0;
	data.layer				= 0;
	data.msaaSampleIndex	= ~0u;

	ImDrawList* dl = ImGui::GetBackgroundDrawList();
	AddImageViewerCallback( dl, data );
#endif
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
	m_isMinimapView = info.isMinimapView;

	m_context = info.context;
	m_viewParms = m_context->RegisterBindParm( std::string( m_name ) + "BindParms", bindset_view);

	m_surfParmeters = m_resources->surfParms.GetBufferView( m_surfaceBufferId * MaxSurfaces, MaxSurfaces );

	for( uint32_t multiViewIndex = 0; multiViewIndex < m_multiViewCount; ++multiViewIndex )
	{
		m_uploadViewIds[ multiViewIndex ] = m_resources->NextRenderView( m_viewParmeters[ multiViewIndex ] );
	}

	for ( uint32_t multiViewIndex = 0; multiViewIndex < m_multiViewCount; ++multiViewIndex )
	{
		for ( uint32_t passIx = 0; passIx < DRAWPASS_COUNT; ++passIx ) {
			passes[ multiViewIndex ][ passIx ] = nullptr;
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
					passes[ multiViewIndex ][ passIx ] = new ShadowPass( m_context, fb );
					break;
				case DRAWPASS_PREPASS:
					passes[ multiViewIndex ][ passIx ] = new PrePass( m_context, fb );
					break;
				case DRAWPASS_OPAQUE:
					passes[ multiViewIndex ][ passIx ] = new OpaquePass( m_context, fb );
					break;
				case DRAWPASS_SKYBOX:
					passes[ multiViewIndex ][ passIx ] = new SkyboxPass( m_context, fb );
					break;
				case DRAWPASS_TRANS:
					passes[ multiViewIndex ][ passIx ] = new TransPass( m_context, fb );
					break;
				case DRAWPASS_DEBUG_3D:
					passes[ multiViewIndex ][ passIx ] = new Debug3dPass( m_context, fb );
					break;
				case DRAWPASS_DEBUG_WIREFRAME:
					passes[ multiViewIndex ][ passIx ] = new WireframePass( m_context, fb );
					break;
				case DRAWPASS_2D:
					passes[ multiViewIndex ][ passIx ] = new PostPass( m_context, fb );
					break;
				case DRAWPASS_DEBUG_2D:
					passes[ multiViewIndex ][ passIx ] = new Debug2dPass( m_context, fb );
					break;
			}

			const ShaderBindSet* bindset_pass = m_context->LookupBindSet( "bindset_pass"  );
			passes[ multiViewIndex ][ passIx ]->parms = m_context->RegisterBindParm( std::string( m_name ) + "BindParms", bindset_pass );
		}
	}

	m_transitionState = info.transition;
	
	m_clearImage = info.clear;
	m_finalizeImage = info.finalize;

	if( m_clearImage )
	{
		m_clearColor = info.clearColor;
		m_clearDepth = info.clearDepth;
		m_clearStencil = info.clearStencil;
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
			viewBuffer.numLights = numLights;
			viewBuffer.skyboxCubeId = ( skyboxImage != nullptr ) ? skyboxImage->gpuImage->GetId() : 0;

			mat4x4f invCheck = viewBuffer.invProjMat * viewBuffer.projMat;
			assert( IsIdentity( invCheck, 0.001f ) );

			m_viewParmeters[ multiViewIndex ].SetPos(0);
			m_viewParmeters[ multiViewIndex ].CopyData( &viewBuffer, sizeof( viewBuffer ) );
		}
	}

	// Per-surface data
	// TODO: Push into DrawPass since this is draw group specific
	{
		const uint32_t viewId = GetSurfaceBufferId();

		for( uint32_t passIx = 0; passIx < DRAWPASS_COUNT; ++passIx )
		{
			assert( drawGroup[ passIx ].InstanceCount() < MaxSurfaces );

			if( drawGroup[ passIx ].InstanceCount() == 0 )
			{
				continue;
			}

			const drawSurfInstance_t* instances = drawGroup[ passIx ].Instances();
			for( uint32_t surfIx = 0; surfIx < drawGroup[ passIx ].InstanceCount(); ++surfIx )
			{
				const uint32_t instanceId = drawGroupOffset[ passIx ] + drawGroup[ passIx ].InstanceId( surfIx );
				m_surfBuffer[ instanceId ].prevModel = ( currentFrame > 0 ) ? m_surfBuffer[ instanceId ].model : instances[ surfIx ].modelMatrix.Transpose();
				m_surfBuffer[ instanceId ].model = instances[ surfIx ].modelMatrix.Transpose();
				m_surfBuffer[ instanceId ].diffuseIblCubeId = instances[ surfIx ].diffuseIblId;
				m_surfBuffer[ instanceId ].envCubeId = instances[ surfIx ].envMapId;
				m_surfBuffer[ instanceId ].alpha = instances[ surfIx ].alpha;

				const surfaceUpload_t& upload = drawGroup[ passIx ].SurfUpload( instances[ surfIx ].surfId );
				const drawSurf_t& surf = drawGroup[ passIx ].DrawSurf( instances[ surfIx ].surfId );
				m_surfBuffer[ instanceId ].vertexOffset = upload.vertexOffset;
				m_surfBuffer[ instanceId ].firstIndex = upload.firstIndex;
				m_surfBuffer[ instanceId ].materialId = static_cast<uint32_t>( surf.sortKey.materialId );
			}
		}

		m_surfParmeters.SetPos( 0 );
		m_surfParmeters.CopyData( m_surfBuffer, sizeof( gpuSurface_t ) * MaxSurfaces );
	}

	// Bindings
	if( m_lastUpdateFrame != currentFrame )
	{
		m_viewParms->Bind( BINDING_NAME( modelBuffer ), &m_surfParmeters );

		m_lastUpdateFrame = currentFrame;
	}

	// Draw Passes
	for ( uint32_t multiViewIndex = 0; multiViewIndex < MaxMultiViews; ++multiViewIndex )
	{
		for ( uint32_t passIx = begin; passIx <= end; ++passIx )
		{
			DrawPass* pass = passes[ multiViewIndex ][ passIx ];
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
			DrawPass* pass = passes[ multiViewIndex ][ passIx ];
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
			DrawPass* pass = passes[ multiViewIndex ][ passIx ];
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


bool RenderView::Clear() const
{
	return m_clearImage;
}


const vec4f& RenderView::ClearColor() const
{
	return m_clearColor;
}


float RenderView::ClearDepth() const
{
	return m_clearDepth;
}


uint32_t RenderView::ClearStencil() const
{
	return m_clearStencil;
}


const ShaderBindParms* RenderView::BindParms() const
{
	return m_viewParms;
}

// Deprecated. RenderViews no longer own a framebuffer
vec2i RenderView::GetFrameSize() const
{
	const DrawPass* pass = passes[ 0 ][ ViewRegionPassBegin() ];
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


int32_t RenderView::GetSurfaceBufferId() const
{
	return m_surfaceBufferId;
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


const bool RenderView::CanRenderSurface( const Entity& ent, const Material& material, const renderFlags_t renderFlags ) const
{
	if( ent.HasFlag( ENT_FLAG_MINIMAP_ONLY ) && !m_isMinimapView )
	{
		return false;
	}

	if( ent.HasFlag( ENT_FLAG_NO_MINIMAP ) && m_isMinimapView )
	{
		return false;
	}

	if( GetViewMode() == renderViewMode_t::SHADOW )
	{
		if( material.GetShader( DRAWPASS_SHADOW ) == INVALID_HDL )
		{
			return false;
		}
		if( ent.HasFlag( ENT_FLAG_NO_SHADOWS ) )
		{
			return false;
		}
		if( ( renderFlags & SKIP_OPAQUE ) != 0 )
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


const void RenderView::Commit()
{
	m_committed = true;;
}


bool RenderView::IsCommitted() const
{
	return m_committed;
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
	debugMenus.Append( funcPtr );
}
