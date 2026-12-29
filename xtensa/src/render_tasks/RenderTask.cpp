#include "RenderTask.h"
#include "../render_core/renderer.h"
#include "../render_state/cmdContext.h"
#include "../render_core/renderview.h"
#include "../render_resources/gpuBuffer.h"
#include "../render_binding/bindings.h"
#include "../globals/assetDefs.h"
#include "../draw_passes/drawpass.h"

#if defined( USE_IMGUI )
#include "../../../external/imgui/imgui.h"
#include "../../../external/imgui/backends/imgui_impl_glfw.h"
#include "../../../external/imgui/backends/imgui_impl_vulkan.h"

#include "../app/imguiInterface.h"

#include <SysCore/timerTree.h>

extern SysCore::TimerTree g_cpuTimerTree;

extern imguiControls_t g_imguiControls;
#endif

static inline bool SkipPass( const drawSurf_t& surf, const drawPass_t pass )
{
	if ( surf.pipelineObject == INVALID_HDL ) {
		return true;
	}

	if ( HasFlags( surf.flags, renderFlags_t::SKIP_OPAQUE ) )
	{
		if ( ( pass == DRAWPASS_SHADOW ) ||
			( pass == DRAWPASS_PREPASS ) ||
			( pass == DRAWPASS_OPAQUE ) ||
			( pass == DRAWPASS_SKYBOX ) ||
			( pass == DRAWPASS_DEBUG_3D )
			) {
			return true;
		}
	}

	if ( ( pass == DRAWPASS_DEBUG_3D ) && ( HasFlags( surf.flags, renderFlags_t::DEBUG_SOLID ) == false ) ) {
		return true;
	}

	if ( ( pass == DRAWPASS_DEBUG_WIREFRAME ) && ( HasFlags( surf.flags, renderFlags_t::WIREFRAME ) == false ) ) {
		return true;
	}

	return false;
}


void RenderTask::RenderViewSurfaces( GfxCmdList* cmdContext, const uint32_t multiViewIndex )
{
	// For now the pass state is the same for the entire view region
	const DrawPass* pass = m_renderView->GetDrawPass( m_beginPass, multiViewIndex );
	if ( pass == nullptr ) {
		THROW_ERROR( "Missing pass state!" );
	}

	const FrameBuffer* fb = pass->GetFrameBuffer();

	const bool startOnFirstPass = ( m_beginPass == m_renderView->ViewRegionPassBegin() );
	const bool endOnLastPass = ( m_endPass == m_renderView->ViewRegionPassEnd() );
	const bool isBackBuffer = fb->IsBackbuffer();

	renderPassTransition_t transitionState = m_renderView->TransitionState();

	transitionState.flags.clear = pass->Clear() && startOnFirstPass;
	transitionState.flags.store = true;

	// If this is the first write to the backbuffer then it needs to transition from the present state
	if( transitionState.flags.clear ) {
		transitionState.flags.presentBefore = isBackBuffer;
	}
	if( endOnLastPass && m_renderView->Finalize() ) {
		transitionState.flags.presentAfter = isBackBuffer;
	}

	const uint32_t colorAttachmentsCount = fb->ColorLayerCount();

	const VkAttachmentStoreOp storeOp = transitionState.flags.store ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;

	const clearColorTransition_t& clearTransition = pass->GetClearTransition();

	VkClearValue clearDepth = {};
	if ( clearTransition.clearDepth || clearTransition.clearStencil )
	{
		clearDepth.depthStencil = { clearTransition.depthValue, clearTransition.stencilValue };
	}

	const Image* colorImages[ 3 ] = { fb->GetColor(), fb->GetColor1(), fb->GetColor2() };
	const bool clearColorFlags[ 3 ] = { clearTransition.clearColor0, clearTransition.clearColor1, clearTransition.clearColor2 };
	const vec4f clearColors[ 3 ] = { clearTransition.color0, clearTransition.color1, clearTransition.color2 };

	VkRenderingAttachmentInfo colorAttachments[ 3 ] = {};
	for ( uint32_t i = 0; i < colorAttachmentsCount; ++i )
	{
		const bool clearThisAttachment = clearColorFlags[ i ];

		colorAttachments[ i ].sType			= VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
		colorAttachments[ i ].imageView		= colorImages[ i ]->gpuImage->GetVkImageView( context.bufferId );
		colorAttachments[ i ].imageLayout	= VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		colorAttachments[ i ].loadOp		= clearThisAttachment ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
		colorAttachments[ i ].storeOp		= storeOp;

		VkClearValue attachmentClearColor = {};
		if ( clearThisAttachment )
		{
			const vec4f& c = clearColors[ i ];
			attachmentClearColor.color = { c[ 0 ], c[ 1 ], c[ 2 ], c[ 3 ] };
		}
		colorAttachments[ i ].clearValue = attachmentClearColor;
	}

	VkRenderingAttachmentInfo depthAttachment = {};
	const bool hasDepth = ( fb->GetDepthStencil() != nullptr );
	if ( hasDepth )
	{
		depthAttachment.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
		depthAttachment.imageView   = fb->GetDepthStencil()->gpuImage->GetVkImageView( context.bufferId );
		depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		depthAttachment.loadOp      = clearTransition.clearDepth ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
		depthAttachment.storeOp     = storeOp;
		depthAttachment.clearValue  = clearDepth;
	}

	VkRenderingAttachmentInfo stencilAttachment = {};
	const bool hasStencil = ( fb->GetStencil() != nullptr );
	if ( hasStencil )
	{
		stencilAttachment.sType       = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
		stencilAttachment.imageView   = fb->GetDepthStencil()->gpuImage->GetVkImageView( context.bufferId );
		stencilAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		stencilAttachment.loadOp      = clearTransition.clearStencil ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
		stencilAttachment.storeOp     = storeOp;
		stencilAttachment.clearValue  = clearDepth;
	}

	VkRenderingInfo renderingInfo = {};
	renderingInfo.sType                = VK_STRUCTURE_TYPE_RENDERING_INFO;
	renderingInfo.renderArea.offset    = { pass->GetViewport().x, pass->GetViewport().y };
	renderingInfo.renderArea.extent    = { pass->GetViewport().width, pass->GetViewport().height };
	renderingInfo.layerCount           = 1;
	renderingInfo.colorAttachmentCount = colorAttachmentsCount;
	renderingInfo.pColorAttachments    = colorAttachmentsCount > 0 ? colorAttachments : nullptr;
	renderingInfo.pDepthAttachment     = hasDepth    ? &depthAttachment   : nullptr;
	renderingInfo.pStencilAttachment   = hasStencil  ? &stencilAttachment : nullptr;

	VkCommandBuffer cmdBuffer = cmdContext->CommandBuffer();

	if( transitionState.flags.readBefore || transitionState.flags.presentBefore )
	{
		const gpuImageStateFlags_t colorPriorState = transitionState.flags.presentBefore ? GPU_IMAGE_PRESENT : GPU_IMAGE_READ;
		for( uint32_t i = 0; i < colorAttachmentsCount; ++i )
		{
			Transition( cmdContext, *colorImages[ i ], colorPriorState, GPU_IMAGE_WRITE );
		}
	}

	if( hasDepth && transitionState.flags.readBefore ) {
		Transition( cmdContext, *fb->GetDepthStencil(), GPU_IMAGE_READ, GPU_IMAGE_WRITE );
	}

	// FIXME: Better if these could be interleaved inbetween per-pass commands
	// The Vulkan spec is fussy about barriers within `vkCmdBeginRendering`
	for ( uint32_t passIx = m_beginPass; passIx <= m_endPass; ++passIx )
	{
		const DrawPass* pass = m_renderView->GetDrawPass( passIx, multiViewIndex );
		if ( pass == nullptr ) {
			continue;
		}
		pass->RecordResourceBarriers( *cmdContext );
	}

	vkCmdBeginRendering( cmdBuffer, &renderingInfo );

	uint32_t modelOffset = 0;

	for ( uint32_t passIx = m_beginPass; passIx <= m_endPass; ++passIx )
	{
		const DrawPass* pass = m_renderView->GetDrawPass( passIx, multiViewIndex );
		if ( pass == nullptr ) {
			continue;
		}

		const DrawGroup* drawGroup = m_renderView->GetDrawGroup( passIx );

		const uint32_t surfaceCount = drawGroup->SurfaceCount();
		if( surfaceCount == 0 ) {
			continue;
		}

		const GeometryContext* geo = drawGroup->Geometry();

		cmdContext->MarkerBeginRegion( pass->Name(), ColorToVector( Color::Gold ) );

		VkBuffer vertexBuffers[] = { geo->vb.GetVkObject() };
		VkDeviceSize offsets[] = { 0 };
		vkCmdBindVertexBuffers( cmdContext->CommandBuffer(), 0, 1, vertexBuffers, offsets );
		vkCmdBindIndexBuffer( cmdContext->CommandBuffer(), geo->ib.GetVkObject(), 0, VK_INDEX_TYPE_UINT32 );

		const viewport_t& viewport = pass->GetViewport();

		VkViewport vk_viewport{ };
		vk_viewport.x = static_cast<float>( viewport.x );
		vk_viewport.y = static_cast<float>( viewport.y );
		vk_viewport.width = static_cast<float>( viewport.width );
		vk_viewport.height = static_cast<float>( viewport.height );
		vk_viewport.minDepth = 0.0f;
		vk_viewport.maxDepth = 1.0f;
		vkCmdSetViewport( cmdBuffer, 0, 1, &vk_viewport );

		VkRect2D rect{ };
		rect.extent.width = viewport.width;
		rect.extent.height = viewport.height;
		vkCmdSetScissor( cmdBuffer, 0, 1, &rect );
		vkCmdSetLineWidth( cmdBuffer, 1.0f );

		sortKey_t lastKey = {};
		lastKey.materialId = INVALID_HDL.Get();
		lastKey.stencilBit = 0;

		hdl_t pipelineHandle = INVALID_HDL;
		pipelineObject_t* pipelineObject = nullptr;

		for ( uint32_t surfIx = 0; surfIx < surfaceCount; ++surfIx )
		{
			const drawSurf_t& surface = drawGroup->DrawSurf( surfIx );
			const surfaceUpload_t& upload = drawGroup->SurfUpload( surfIx );

			if ( SkipPass( surface, drawPass_t( passIx ) ) ) {
				continue;
			}

			if ( lastKey.key != surface.sortKey.key )
			{
				cmdContext->MarkerInsert( surface.dbgName, ColorToVector( Color::LGrey ) );

				if ( passIx == DRAWPASS_PREPASS ) {
					vkCmdSetStencilReference( cmdBuffer, VK_STENCIL_FACE_FRONT_BIT, surface.stencilBit );
				}

				if( surface.pipelineObject != pipelineHandle )
				{
					GetPipelineObject( surface.pipelineObject, &pipelineObject );
					assert( pipelineObject != nullptr );

					// Rebuild the pipeline (should only happen on hot reloads)
					if ( pipelineObject->pipeline == VK_NULL_HANDLE ){	
						CreateGraphicsPipeline( surface.pipelineObject, pipelineObject->state );
					}
					assert( pipelineObject != nullptr );
					assert( pipelineObject->pipeline != nullptr );
					assert( pipelineObject->pipelineLayout != nullptr );

					const RenderContext* renderContext = cmdContext->GetRenderContext();

					const uint32_t descSetCount = 2;
					VkDescriptorSet descSetArray[ descSetCount ] = { renderContext->globalParms->GetVkObject(), pass->parms->GetVkObject() };

					vkCmdBindPipeline( cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineObject->pipeline );
					vkCmdBindDescriptorSets( cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineObject->pipelineLayout, 0, descSetCount, descSetArray, 0, nullptr );
					pipelineHandle = surface.pipelineObject;
				}
				lastKey = surface.sortKey;
			}

			assert( surface.sortKey.materialId < ( 1ull << KeyMaterialBits ) );

			gpuPushConstants_t pushConstants = {};
			pushConstants.viewId = uint32_t( m_renderView->GetViewBufferUploadId( multiViewIndex ) );
			pushConstants.objectId = surface.objectOffset;
			pushConstants.materialId = uint32_t( surface.sortKey.materialId );

			vkCmdPushConstants( cmdBuffer, pipelineObject->pipelineLayout, VK_SHADER_STAGE_ALL, 0, sizeof( gpuPushConstants_t ), &pushConstants );

			vkCmdDrawIndexed( cmdBuffer, upload.indexCount, drawGroup->VisibleInstanceCount( surfIx ), upload.firstIndex, upload.vertexOffset, 0 );
		}	
		cmdContext->MarkerEndRegion();
	}

	vkCmdEndRendering( cmdBuffer );

	if( transitionState.flags.readAfter || transitionState.flags.presentAfter )
	{
		const gpuImageStateFlags_t colorNextState = transitionState.flags.presentAfter ? GPU_IMAGE_PRESENT : GPU_IMAGE_READ;
		for( uint32_t i = 0; i < colorAttachmentsCount; ++i )
		{
			Transition( cmdContext, *colorImages[ i ], GPU_IMAGE_WRITE, colorNextState );
		}
	}
	if( hasDepth && transitionState.flags.readAfter )
	{
		Transition( cmdContext, *fb->GetDepthStencil(), GPU_IMAGE_WRITE, GPU_IMAGE_READ );
	}
}


void RenderTask::Init( RenderView* view, drawPass_t begin, drawPass_t end )
{
	m_renderView = view;
	m_beginPass = begin;
	m_endPass= end;

	m_finishedSemaphore.Create( "Task Finished" );

#if defined( USE_IMGUI )
	RegisterControls( [ this ]()
	{
		for ( uint32_t passIx = m_beginPass; passIx <= m_endPass; ++passIx )
		{
			ImGui::PushID( passIx );
			if ( ImGui::CollapsingHeader( DrawPassDebugName( drawPass_t( passIx ) ) ) )
			{
				const DrawGroup* drawGroup = m_renderView->GetDrawGroup( passIx );
				const uint32_t surfaceCount = drawGroup->SurfaceCount();

				ImGui::Text( "Instance SurfaceCount: %u", drawGroup->VisibleInstanceCount() );
				ImGui::Text( "Draw Call SurfaceCount: %u", surfaceCount );

				if ( ImGui::TreeNode( "Draw Calls" ) )
				{
					const GpuBufferView* surfaceIdBuffer = drawGroup->SurfaceIdBuffer();
					ImGui::Text( "Buffer: offset=%llu size=%llu", surfaceIdBuffer->GetBaseOffset(), surfaceIdBuffer->GetSize() );

					static const ImGuiTableFlags tableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
					if ( ImGui::BeginTable( "SurfaceIds", 4, tableFlags ) )
					{
						ImGui::TableSetupColumn( "Draw Call" );
						ImGui::TableSetupColumn( "Instance Index" );
						ImGui::TableSetupColumn( "Object Offset" );
						ImGui::TableSetupColumn( "Surface Id" );
						ImGui::TableHeadersRow();

						uint32_t sortedIx = 0;
						for ( uint32_t surfIx = 0; surfIx < surfaceCount; ++surfIx )
						{
							const drawSurf_t& surf = drawGroup->DrawSurf( surfIx );
							const uint32_t localInstanceCount = drawGroup->VisibleInstanceCount( surfIx );
							for ( uint32_t localIx = 0; localIx < localInstanceCount; ++localIx )
							{
								ImGui::TableNextRow();
								ImGui::TableSetColumnIndex( 0 );
								ImGui::Text( "%u", surfIx );
								ImGui::TableSetColumnIndex( 1 );
								ImGui::Text( "%u", localIx );
								ImGui::TableSetColumnIndex( 2 );
								ImGui::Text( "%u", surf.objectOffset );
								ImGui::TableSetColumnIndex( 3 );
								ImGui::Text( "%d", drawGroup->SortedSlot( sortedIx ) );
								++sortedIx;
							}
						}
						ImGui::EndTable();
					}
					ImGui::TreePop();
				}
			}
			ImGui::PopID();
		}
	} );
#endif
}


RenderTask::RenderTask( RenderView* view, drawPass_t begin, drawPass_t end, const frameBufferCreateInfo_t& fbInfo, const clearColorTransition_t& clearTransition )
{
	Init( view, begin, end );
	CreateFrameBuffer( fbInfo );

	m_renderView->SetDrawPassClearTransition( clearTransition, m_beginPass, m_endPass );
}


void RenderTask::Shutdown()
{
	m_finishedSemaphore.Destroy();

	delete m_frameBuffer;
	m_frameBuffer = nullptr;
}


void RenderTask::CreateFrameBuffer( const frameBufferCreateInfo_t& fbInfo )
{
	assert( m_frameBuffer == nullptr );

	m_frameBuffer = new FrameBuffer();
	m_frameBuffer->Create( fbInfo );

	m_renderView->SetDrawPassFB( m_frameBuffer, m_beginPass, m_endPass );
}


void RenderTask::FrameBegin()
{
	if( m_renderView != nullptr ) {
		m_renderView->FrameBegin( m_beginPass, m_endPass );
	}
	GpuTask::OnFrameBegin();
}


void RenderTask::FrameEnd()
{
	if ( m_renderView != nullptr ) {
		m_renderView->FrameEnd( m_beginPass, m_endPass );
	}
}


void RenderTask::Resize()
{
	if ( m_renderView != nullptr ) {
		m_renderView->Resize();
	}
}


std::string RenderTask::AsString() const
{
	std::stringstream ss;
	ss << "RenderTask: " << m_renderView->GetName();
	return ss.str();
}


void RenderTask::Execute( CommandList& context )
{
	SCOPED_TREE_TIMER( g_cpuTimerTree, RenderTask_Execute )
	context.MarkerBeginRegion( m_renderView->GetName(), ColorToVector( Color::Cyan ) );

	const uint32_t multiViewCount = m_renderView->GetMultiViewCount();
	for( uint32_t multiViewIndex = 0; multiViewIndex < multiViewCount; ++multiViewIndex ) {
		RenderViewSurfaces( reinterpret_cast<GfxCmdList*>( &context ), multiViewIndex );
	}

	context.MarkerEndRegion();
}