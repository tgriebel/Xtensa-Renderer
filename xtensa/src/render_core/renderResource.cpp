#include "renderResource.h"
#include "../render_state/cmdContext.h"
#include "../render_resources/gpuImage.h"
#include <algorithm>
#include "../app/window.h"
#include <SysCore/log.h>
#include <SysCore/atomicCounter.h>
#include <SysCore/mutex.h>

extern Window g_window;

static std::vector<RenderResource*> m_taskDependentResources;
static std::vector<RenderResource*> m_frameDependentResources;
static std::vector<RenderResource*> m_viewDependentResources;
static std::vector<RenderResource*> m_appDependentResources;
static std::vector<RenderResource*> m_unmanagedResources;

static std::vector<RenderResource*> m_newImages;

static SysCore::AtomicCounter nextMonotonicId;
static SysCore::Mutex s_allResourceListLock;

static void InsertSorted( std::vector<RenderResource*>& list, RenderResource* resource )
{
	SysCore::ScopedLock allResourceListLock( s_allResourceListLock );

	if ( std::find( list.begin(), list.end(), resource ) != list.end() ) {
		return;
	}

	auto it = std::lower_bound( list.begin(), list.end(), resource,
		[]( const RenderResource* a, const RenderResource* b )
		{
			return a->GetPriority() < b->GetPriority();
		} );
	list.insert( it, resource );
}


static const char* GetLifetimeName( const resourceLifeTime_t lifetime )
{
	switch( lifetime )
	{
	case resourceLifeTime_t::FRAME:		return "Frame";
	case resourceLifeTime_t::RESIZE:	return "Resize";
	case resourceLifeTime_t::REBOOT:	return "Reboot";
	case resourceLifeTime_t::TASK:		return "Task";
	case resourceLifeTime_t::ASSET:		return "Asset";
	case resourceLifeTime_t::UNMANAGED:	return "Unmanaged";
	}
	assert( 0 );
	return "";
}


static const char* GetPriorityName( const resourcePriority_t priority )
{
	switch( priority )
	{
	case resourcePriority_t::HIGHEST:	return "Highest";
	case resourcePriority_t::HIGH:		return "High";
	case resourcePriority_t::MEDIUM:	return "Medium";
	case resourcePriority_t::LOWEST:	return "Lowest";
	}
	return "";
}


std::vector<RenderResource*>& RenderResource::GetResourceList( const resourceLifeTime_t lifetime )
{
	switch( lifetime )
	{
	case resourceLifeTime_t::FRAME:		return m_frameDependentResources;
	case resourceLifeTime_t::RESIZE:	return m_viewDependentResources;
	case resourceLifeTime_t::REBOOT:	return m_appDependentResources;
	case resourceLifeTime_t::TASK:		return m_taskDependentResources;
	case resourceLifeTime_t::ASSET:		return m_unmanagedResources;
	case resourceLifeTime_t::UNMANAGED:	return m_unmanagedResources;
	}
	assert( 0 );
	return m_unmanagedResources;
}


RenderResource::~RenderResource()
{
	// Not tracked.
	// TODO: make these resources more explicit since that's the entire point of the class
	if ( m_type == resourceType_t::UNKNOWN ) {
		return;
	}

	SysCore::ScopedLock allResourceListLock( s_allResourceListLock );

	std::vector<RenderResource*>& list = GetResourceList( m_lifetime );
	auto it = std::find( list.begin(), list.end(), this );
	if ( it != list.end() ) {
		list.erase( it );
	}

	if ( m_type == resourceType_t::GPU_IMAGE )
	{
		auto newImageIt = std::find( m_newImages.begin(), m_newImages.end(), this );
		if ( newImageIt != m_newImages.end() ) {
			m_newImages.erase( newImageIt );
		}
	}
}


void RenderResource::ResizeResources( const uint32_t displayWidth, const uint32_t displayHeight )
{
	// This is tricky b/c recreating new resources adds to this exact list! Uh-oh! No worries though!
	// The solution is to use a move which clears the global list while providing a local copy
	std::vector<RenderResource*> resizeList = std::move( m_viewDependentResources );

	const uint32_t resourceCount = static_cast<uint32_t>( resizeList.size() );
	for( uint32_t i = 0; i < resourceCount; ++i )
	{
		const bool recreated = resizeList[ i ]->OnResize( displayWidth, displayHeight );

		// Add back into the list if no new resource was created
		if( recreated == false ) {
			InsertSorted( m_viewDependentResources, resizeList[ i ] );
		}
	}
}


void RenderResource::Cleanup( const resourceLifeTime_t lifetime )
{
	std::vector<RenderResource*> resourceList;
	{
		SysCore::ScopedLock allResourceListLock( s_allResourceListLock );
		resourceList = std::move( GetResourceList( lifetime ) );
	}

	// List goes in reverse priority
	const int32_t resourceCount = static_cast<int32_t>( resourceList.size() );

	if( resourceCount == 0 ) {
		return;
	}

	LogMsg( "Renderer", logSeverity_t::Info, "Destroying Resource List: %s", GetLifetimeName( lifetime ) );

	for( int32_t i = ( resourceCount - 1 ); i >= 0; --i )
	{
		if( resourceList[ i ]->m_type == resourceType_t::GPU_IMAGE )
		{
			GpuImage* gpuImage = reinterpret_cast<GpuImage*>( resourceList[ i ] );
			assert( gpuImage != nullptr );
			LogMsg( "Renderer", logSeverity_t::Info, "Destroying GPU Image: %s (%s)", gpuImage->GetDebugName(), GetPriorityName( resourceList[ i ]->GetPriority() ) );
		}
		else if( resourceList[ i ]->m_tag != nullptr )
		{
			LogMsg( "Renderer", logSeverity_t::Info, "Destroying resource: %s (%s)", resourceList[ i ]->m_tag, GetPriorityName( resourceList[ i ]->GetPriority() ) );
		}

		assert( resourceList[ i ]->m_destroyed == false );

		resourceList[ i ]->Destroy();
		resourceList[ i ]->m_destroyed = true;
	}
}


void RenderResource::TransitionNewImages( CommandList* cmdList )
{
#ifdef USE_VULKAN
	std::vector<RenderResource*> resourceList;
	{
		SysCore::ScopedLock allResourceListLock( s_allResourceListLock );
		resourceList = std::move( m_newImages );
	}

	const uint32_t resourceCount = static_cast<uint32_t>( resourceList.size() );
	for ( uint32_t i = 0; i < resourceCount; ++i )
	{
		if ( resourceList[ i ]->m_type == resourceType_t::GPU_IMAGE )
		{
			GpuImage* gpuImage = reinterpret_cast<GpuImage*>( resourceList[ i ] );
			if( HasFlags( gpuImage->GetFlags(), gpuImageStateFlags_t::GPU_IMAGE_READ ) )
			{
				Transition( cmdList, gpuImage, swapBuffering_t::MULTI_FRAME, GPU_IMAGE_NONE, GPU_IMAGE_READ );
			}
			else if( HasFlags( gpuImage->GetFlags(), gpuImageStateFlags_t::GPU_IMAGE_STORAGE ) )
			{
				Transition( cmdList, gpuImage, swapBuffering_t::MULTI_FRAME, GPU_IMAGE_NONE, GPU_IMAGE_STORAGE );
			}
		}
	}
#else
	(void)cmdList;
#endif
}


static resourcePriority_t GetPriorityForType( const resourceType_t type )
{
	// Defines a dependency hierachy from most fundamental to least
	// Destruction should run in reverse priority order
	// Example: Resize events 1) set the new dimensions, 2) allocate appropriate memory 3) Rebuilds core resources 4) Rebuilds dependent resources
	switch( type )
	{
	case resourceType_t::MEMORY:		return resourcePriority_t::HIGHEST;	break;
	case resourceType_t::BUFFER:		return resourcePriority_t::HIGH;	break;
	case resourceType_t::BUFFER_VIEW:	return resourcePriority_t::HIGH;	break;
	case resourceType_t::IMAGE:			return resourcePriority_t::HIGH;	break;
	case resourceType_t::GPU_IMAGE:		return resourcePriority_t::MEDIUM;	break;
	case resourceType_t::SWAPCHAIN:		return resourcePriority_t::MEDIUM;	break;
	case resourceType_t::IMAGE_VIEW:	return resourcePriority_t::MEDIUM;	break;
	case resourceType_t::FRAMEBUFFER:	return resourcePriority_t::LOWEST;	break;
	case resourceType_t::BINDSET:		return resourcePriority_t::LOWEST;	break;
	case resourceType_t::IMAGE_SAMPLER:	return resourcePriority_t::LOWEST;	break;
	default:							return resourcePriority_t::LOWEST;	break;
	}
}


void RenderResource::Create( const resourceType_t type, const resourceLifeTime_t lifetime, const char* tag )
{
	m_type = type;
	m_lifetime = lifetime;
	m_priority = GetPriorityForType( type );

	m_resourceMemoryRegion = memoryRegion_t::UNKNOWN;
	m_resourceByteCount = 0;
	m_tag = tag;
	m_destroyed = false;

	++m_generation;

	m_id = nextMonotonicId.Increment();

	switch ( m_lifetime )
	{
	case resourceLifeTime_t::TASK:		InsertSorted( m_taskDependentResources,		this ); break;
	case resourceLifeTime_t::FRAME:		InsertSorted( m_frameDependentResources,	this ); break;
	case resourceLifeTime_t::RESIZE:	InsertSorted( m_viewDependentResources,		this ); break;
	case resourceLifeTime_t::REBOOT:	InsertSorted( m_appDependentResources,		this ); break;
	case resourceLifeTime_t::UNMANAGED:	InsertSorted( m_unmanagedResources,			this ); break;
	case resourceLifeTime_t::ASSET:		InsertSorted( m_unmanagedResources,			this ); break;
	}

	if( type == resourceType_t::GPU_IMAGE )
	{
		InsertSorted( m_newImages, this );
	}
}