#include "imageMipTask.h"

#include <SysCore/systemUtils.h>
#include <SysCore/timerTree.h>

#include "../render_resources/gpuBuffer.h"
#include "../render_binding/bindings.h"
#include "imageShaderTask.h"

extern SysCore::TimerTree g_cpuTimerTree;

std::string ImageMipTask::AsString() const
{
	std::stringstream ss;
	ss << "ImageProcessTask: " << m_dbgName;
	return ss.str();
}


void ImageMipTask::Init( const imageMipTaskCreateInfo_t& info )
{
	SCOPED_TIMER_PRINT( MipImageTaskInit, MICROSECOND )

	assert( ( info.taskImageCount == 0 ) || ( info.taskImageCount == 1 ) ); // >1 is fine, but not implemented (mostly due to testing)

	m_dbgName = info.name;
	m_image = info.outputImage;
	m_context = info.context;
	m_resources = info.resources;
	m_taskImageCount = info.taskImageCount;

	if ( m_taskImageCount > 0 )
	{
		assert( m_image == nullptr );

		m_image = new Image(
				info.createInfos[ 0 ],
				"ImageProcessImage", GPU_IMAGE_RW, resourceLifeTime_t::TASK
			);
	}

	assert( ( m_image->info.type == IMAGE_TYPE_2D ) || ( m_image->info.type == IMAGE_TYPE_CUBE ) );

	//m_context->scratchMemory.AdjustOffset( 0, 0 );

	m_cubeMip = ( m_image->info.type == IMAGE_TYPE_CUBE );
	m_layers = m_cubeMip ? 6 : 1;

	m_requestedMipCount = info.mipCount;
	m_baseMip = info.baseMip; // TODO: Need to adjust when `m_baseMip` is 0 but the source is also 0 and same image
	m_mipLevels = ( m_requestedMipCount == 0 ) ? m_image->info.mipLevels : ( m_baseMip + m_requestedMipCount );
	m_mipLevels = Clamp( m_mipLevels, m_baseMip + 1, m_image->info.mipLevels ); // Clamp [1, mipLevels]
	
	m_viewId = info.viewId;

	m_progHdl = AssetLib<GpuProgram>::Handle( info.progName );
	m_permSet = info.permSet;

	assert( info.constantsByteSize <= MaxCustomConstantBytes );
	m_shaderConstantsByteSize = Min( info.constantsByteSize, MaxCustomConstantBytes );

	if ( ( info.constants != nullptr ) && ( info.constantsByteSize > 0 ) ) {
		memcpy( m_shaderConstants, info.constants, m_shaderConstantsByteSize );
	}

	m_multiPass = info.multiPass;
	m_useApi = ( m_progHdl == INVALID_HDL ) || info.useAPI;
	m_progressiveSampling = info.progressiveSampling;
	m_upsampleProcess = info.upsampleProcess;

	// Images that are attached for sampling at all levels
	for ( uint32_t imageIx = 0; imageIx < MaxImageProcessSampleImages; ++imageIx )
	{
		if( info.resourceImages[ imageIx ] == nullptr ) {
			continue;
		}

		if( info.resourceImages[ imageIx ]->info.type == IMAGE_TYPE_2D )
		{
			m_resourceImages2d[ m_resource2dCount ] = info.resourceImages[ imageIx ];
			++m_resource2dCount;
		}

		if ( info.resourceImages[ imageIx ]->info.type == IMAGE_TYPE_CUBE )
		{
			m_resourceCubeImages[ m_resourceCubeCount ] = info.resourceImages[ imageIx ];
			++m_resourceCubeCount;
		}
	}

	assert( m_progressiveSampling || ( info.sourceImage > 0 ) || ( m_resource2dCount > 0 ) || ( m_resourceCubeCount > 0 ) ); // Need some source for pixels to downsample

	// Finished because shader resources aren't needed
	if( m_useApi ) {
		return;
	}

	// Set-up shader resources
	for ( uint32_t layerId = 0; layerId < m_layers; ++layerId )
	{
		if( m_cubeMip )
		{
			Camera camera = Camera( vec4f( 0.0f, 0.0f, 0.0f, 0.0f ) );
			camera.SetFov( Radians( 90.0f ), 1.0f );

			switch ( layerId )
			{
			case IMAGE_CUBE_FACE_X_POS:	camera.Pan( 0.0f * PI );	break;
			case IMAGE_CUBE_FACE_Y_POS:	camera.Pan( 0.5f * PI );	break;
			case IMAGE_CUBE_FACE_X_NEG:	camera.Pan( 1.0f * PI );	break;
			case IMAGE_CUBE_FACE_Y_NEG:	camera.Pan( 1.5f * PI );	break;
			case IMAGE_CUBE_FACE_Z_POS:	camera.Tilt( -0.5f * PI );	break;
			case IMAGE_CUBE_FACE_Z_NEG:	camera.Tilt( 0.5f * PI );	break;
			}

			mat4x4f& viewMatrix = m_viewMatrices[ layerId ];

			viewMatrix = camera.GetViewMatrix().Transpose(); // FIXME: row/column-order
			viewMatrix[ 3 ][ 3 ] = 0.0f;
		}

		const uint32_t remappedLayerId = m_cubeMip ? vk_MapToGlslCubemapConvention( layerId ) : layerId;

		// Need a unique view to ensure input/output subresources don't overlap.
		{
			const uint32_t firstSampledMip = m_upsampleProcess ? ( m_mipLevels - m_baseMip ) : Max( 0, static_cast<int32_t>( m_baseMip ) - 1 );

			const Image* sourceImage = ( info.sourceImage != nullptr ) ? info.sourceImage : m_image;

			imageInfo_t imageInfo = sourceImage->info;
			imageInfo.type = IMAGE_TYPE_2D;

			imageSubResourceView_t sourceSubresource{};
			sourceSubresource.baseArray = remappedLayerId;
			sourceSubresource.arrayCount = 1;
			sourceSubresource.baseMip = firstSampledMip;
			sourceSubresource.mipLevels = 1;
			sourceSubresource.aspect = GetColorAspectFlags( imageInfo.fmt );

			m_baseViews[ layerId ].Init( sourceImage, imageInfo, sourceSubresource, resourceLifeTime_t::RESIZE );
		}

		// Image Process for writing each MIP
		for ( uint32_t mipLevel = m_baseMip; mipLevel < m_mipLevels; ++mipLevel )
		{
			const uint32_t adjustedMipLevel = m_upsampleProcess ? ( m_mipLevels - mipLevel - 1 ) : mipLevel;
			m_imgProcesses[ layerId ][ mipLevel ] = CreateImageShaderTask( layerId, adjustedMipLevel );
		}
	}
}


ImageShaderTask* ImageMipTask::CreateImageShaderTask( const uint32_t layerId, const uint32_t mipLevel )
{
	const uint32_t remappedLayerId = m_cubeMip ? vk_MapToGlslCubemapConvention( layerId ) : layerId;

	imageShaderCreateInfo_t imgProcessInfo = {};
	imgProcessInfo.name = m_dbgName.c_str();
	imgProcessInfo.context = m_context;
	imgProcessInfo.resources = m_resources;
	imgProcessInfo.passCount = m_multiPass ? 2 : 1;
	imgProcessInfo.layer = remappedLayerId;
	imgProcessInfo.viewId = m_viewId;
	imgProcessInfo.outputImage = m_image;
	imgProcessInfo.progHdl = m_progHdl;
	imgProcessInfo.permSet = m_permSet;

	uint32_t resourceImages = 0;

	for( uint32_t imageIx = 0; imageIx < m_resource2dCount; ++imageIx )
	{
		imgProcessInfo.resourceImages[ resourceImages ] = m_resourceImages2d[ imageIx ];
		++resourceImages;
	}

	for( uint32_t imageIx = 0; imageIx < m_resourceCubeCount; ++imageIx )
	{
		imgProcessInfo.resourceImages[ imageIx ] = m_resourceCubeImages[ imageIx ];
		++resourceImages;
	}

	// All but the first image need a framebuffer since they are being written to
	imgProcessInfo.mipLevel = mipLevel;

	ImageShaderTask* imageShader = new ImageShaderTask( imgProcessInfo );

	if ( m_cubeMip ) {
		imageShader->UpdateConstants( &m_viewMatrices[ layerId ], sizeof( mat4x4f ) );
	} else if ( m_shaderConstantsByteSize > 0 ) {
		imageShader->UpdateConstants( m_shaderConstants, m_shaderConstantsByteSize );
	}
	return imageShader;
}


void ImageMipTask::FrameBegin()
{
	if ( m_useApi ) {
		return;
	}

	// Can lock to base view
	for ( uint32_t layerId = 0; layerId < m_layers; ++layerId )
	{
		Image* sourceImage = nullptr;
		
		// FIXME: cleanup
		if( ( m_baseMip > 0 ) || m_upsampleProcess ) {
			sourceImage = &m_baseViews[ layerId ];
		} else {
			sourceImage = m_resourceImages2d[ 0 ];
		}

		// Chain mip level N as sample image for mip level N + 1
		for ( uint32_t mipLevel = m_baseMip; mipLevel < m_mipLevels; ++mipLevel )
		{
			ImageShaderTask* shaderTask = m_imgProcesses[ layerId ][ mipLevel ];

			if( m_resourceCubeImages[ 0 ] != nullptr )
			{
				shaderTask->SetSourceCubeImage( 0, m_resourceCubeImages[ 0 ] );
			}
			else
			{
				shaderTask->SetSourceImage( 0, sourceImage );

				for ( uint32_t imageIx = 0; imageIx < m_resource2dCount; ++imageIx ) {
					shaderTask->SetSourceImage( imageIx + 1, m_resourceImages2d[ imageIx ] );
				}
			}

			if( m_progressiveSampling ) {
				sourceImage = shaderTask->GetOutputImage();
			}
		}

		for ( uint32_t mipLevel = m_baseMip; mipLevel < m_mipLevels; ++mipLevel ) {
			m_imgProcesses[ layerId ][ mipLevel ]->FrameBegin();
		}
	}
	GpuTask::OnFrameBegin();
}


void ImageMipTask::FrameEnd()
{
	if ( m_useApi ) {
		return;
	}
	for ( uint32_t layerId = 0; layerId < m_layers; ++layerId )
	{
		for ( uint32_t mipLevel = m_baseMip; mipLevel < m_mipLevels; ++mipLevel ) {
			m_imgProcesses[ layerId ][ mipLevel ]->FrameEnd();
		}
	}
}


void ImageMipTask::Resize()
{
	const uint32_t newMipLevels = ( m_requestedMipCount == 0 ) ? m_image->info.mipLevels : Min( m_baseMip + m_requestedMipCount, m_image->info.mipLevels );
	if ( m_useApi )
	{
		m_mipLevels = newMipLevels;
		return;
	}

	for ( uint32_t layerId = 0; layerId < m_layers; ++layerId )
	{
		for ( uint32_t mipLevel = m_baseMip; mipLevel < m_mipLevels; ++mipLevel )
		{
			delete m_imgProcesses[ layerId ][ mipLevel ];
			m_imgProcesses[ layerId ][ mipLevel ] = nullptr;
		}
	}

	for ( uint32_t layerId = 0; layerId < m_layers; ++layerId )
	{
		const uint32_t firstSampledMip = m_upsampleProcess ? ( newMipLevels - m_baseMip ) : Max( 0, static_cast<int32_t>( m_baseMip ) - 1 );

		imageSubResourceView_t subView = m_baseViews[ layerId ].subResourceView;
		subView.baseMip = firstSampledMip;

		m_baseViews[ layerId ].UpdateSubView( subView );

		for ( uint32_t mipLevel = m_baseMip; mipLevel < newMipLevels; ++mipLevel )
		{
			const uint32_t adjustedMipLevel = m_upsampleProcess ? ( newMipLevels - mipLevel - 1 ) : mipLevel;
			m_imgProcesses[ layerId ][ mipLevel ] = CreateImageShaderTask( layerId, adjustedMipLevel );
		}
	}

	m_mipLevels = newMipLevels;

	for ( uint32_t layerId = 0; layerId < m_layers; ++layerId )
	{
		for ( uint32_t mipLevel = m_baseMip; mipLevel < m_mipLevels; ++mipLevel ) {
			m_imgProcesses[ layerId ][ mipLevel ]->Resize();
		}
	}
}


void ImageMipTask::Shutdown()
{
	if ( m_useApi ) {
		return;
	}

	for ( uint32_t layerId = 0; layerId < m_layers; ++layerId )
	{
		for ( uint32_t mipLevel = m_baseMip; mipLevel < m_mipLevels; ++mipLevel ) {
			delete m_imgProcesses[ layerId ][ mipLevel ];
		}
		m_baseViews[ layerId ].Destroy();
	}
}


Image* ImageMipTask::GetOutputImage()
{
	return m_image;
}


uint32_t ImageMipTask::GetMipCount() const
{
	return m_mipLevels;
}


void ImageMipTask::UpdateConstants()
{
	for ( uint32_t layerId = 0; layerId < m_layers; ++layerId )
	{
		for ( uint32_t mipLevel = m_baseMip; mipLevel < m_mipLevels; ++mipLevel )
		{
			if ( m_imgProcesses[ layerId ][ mipLevel ] != nullptr )
			{
				m_imgProcesses[ layerId ][ mipLevel ]->UpdateConstants( m_shaderConstants, m_shaderConstantsByteSize );
			}
		}
	}
}


void ImageMipTask::Execute( CommandList& cmdContext )
{
	SCOPED_TREE_TIMER( g_cpuTimerTree, ImageMipTask_Execute )

	cmdContext.MarkerBeginRegion( m_dbgName.c_str(), ColorToVector( ColorPurple ) );

	if ( m_useApi )
	{
		Transition( &cmdContext, *m_image, GPU_IMAGE_READ, GPU_IMAGE_TRANSFER_DST );
		GenerateMipmaps( &cmdContext, *m_image );

		cmdContext.MarkerEndRegion();
		return;
	}

	for ( uint32_t layerId = 0; layerId < m_layers; ++layerId )
	{
		const bool useMarker = m_cubeMip;
		if( useMarker )
		{
			static const char* debugFaceNames[ 6 ] = { "X+", "X-", "Y+", "Y-", "Z+", "Z-" };
			const uint32_t writeLayer = m_imgProcesses[ layerId ][ m_baseMip ]->GetOutputImage()->subResourceView.baseArray;

			cmdContext.MarkerBeginRegion( debugFaceNames[ writeLayer ], ColorToVector( ColorPurple ) );
		}
		
		for ( uint32_t mipLevel = m_baseMip; mipLevel < m_mipLevels; ++mipLevel ) {
			m_imgProcesses[ layerId ][ mipLevel ]->Execute( cmdContext );
		}

		if ( useMarker ) {
			cmdContext.MarkerEndRegion();
		}
	}

	cmdContext.MarkerEndRegion();
}
