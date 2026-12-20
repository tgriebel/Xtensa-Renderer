#pragma once

#include "../globals/common.h"
#include "../render_core/renderResource.h"
#include "../render_core/allocator.h"
#include "../asset_types/image.h"

// Compatible images can alias into this heap
// Only this class instances own the actual heap. The heap can't be released via normal Image::Destroy()
// It's a view-dependent resource and lifetime is bound to the resize events
class AliasableImageHeap : public RenderResource
{
private:
	const char*				m_name;
	imageInfo_t				m_info;
	gpuImageStateFlags_t	m_flags;

#ifdef USE_VULKAN
	VmaAllocation	m_allocation = VK_NULL_HANDLE;
	VkDeviceSize	m_sizeBytes  = 0;
#endif

public:

	void Create( const char* name, const imageInfo_t& refInfo, gpuImageStateFlags_t flags, resourceLifeTime_t lifetime );
	void Destroy() override;

	bool OnResize( const uint32_t w, const uint32_t h );

#ifdef USE_VULKAN
	VmaAllocation GetAllocation() const { return m_allocation; }
	VkDeviceSize  GetSizeBytes()  const { return m_sizeBytes;  }
#endif
};
