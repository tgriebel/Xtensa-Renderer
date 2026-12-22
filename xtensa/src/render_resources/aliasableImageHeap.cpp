#include "aliasableImageHeap.h"

#include "gpuImage.h"
#include "../render_state/deviceContext.h"
#include "../render_state/rhi.h"

#ifdef USE_VULKAN

void AliasableImageHeap::Create( const char* name, const imageInfo_t& info, const gpuImageStateFlags_t flags, const resourceLifeTime_t lifetime )
{
	{
		RenderResource::Create( resourceType_t::MEMORY, lifetime, name );
	}

	m_name = name;
	m_info = info;
	m_flags = flags;

	VkImageCreateInfo tempImageInfo{};
	tempImageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	tempImageInfo.imageType = VK_IMAGE_TYPE_2D;
	tempImageInfo.extent.width = info.width;
	tempImageInfo.extent.height = info.height;
	tempImageInfo.extent.depth = 1;
	tempImageInfo.mipLevels = info.mipLevels;
	tempImageInfo.arrayLayers = info.layers;
	tempImageInfo.format = vk_GetTextureFormat( info.fmt );
	tempImageInfo.tiling = ( info.tiling == IMAGE_TILING_LINEAR ) ? VK_IMAGE_TILING_LINEAR : VK_IMAGE_TILING_OPTIMAL;
	tempImageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	tempImageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	tempImageInfo.samples = vk_GetSampleCount( info.subsamples );
	tempImageInfo.flags = VK_IMAGE_CREATE_ALIAS_BIT;

	// Build flags
	const VkImageAspectFlags aspect = vk_GetColorAspectFlags( info.fmt );
	tempImageInfo.usage = 0;
	if ( ( flags & GPU_IMAGE_WRITE ) != 0 )
	{
		tempImageInfo.usage |= ( aspect & VK_IMAGE_ASPECT_COLOR_BIT ) != 0 ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT : 0;
		tempImageInfo.usage |= ( aspect & VK_IMAGE_ASPECT_DEPTH_BIT ) != 0 ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : 0;
		tempImageInfo.usage |= ( aspect & VK_IMAGE_ASPECT_STENCIL_BIT ) != 0 ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : 0;
	}
	tempImageInfo.usage |= ( flags & GPU_IMAGE_STORAGE ) != 0 ? VK_IMAGE_USAGE_STORAGE_BIT : 0;
	tempImageInfo.usage |= ( flags & GPU_IMAGE_READ ) != 0 ? VK_IMAGE_USAGE_SAMPLED_BIT : 0;
	tempImageInfo.usage |= ( flags & GPU_IMAGE_TRANSFER_SRC ) != 0 ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0;
	tempImageInfo.usage |= ( flags & GPU_IMAGE_TRANSFER_DST ) != 0 ? VK_IMAGE_USAGE_TRANSFER_DST_BIT : 0;

	// Create a short-lived image purely to query memory requirements
	VkImage tempImage = VK_NULL_HANDLE;
	VK_CHECK_RESULT( vkCreateImage( context.device, &tempImageInfo, nullptr, &tempImage ) );

	VkMemoryRequirements memReqs{};
	vkGetImageMemoryRequirements( context.device, tempImage, &memReqs );

	vkDestroyImage( context.device, tempImage, nullptr );

	VmaAllocationCreateInfo allocCreateInfo{};
	allocCreateInfo.usage = VMA_MEMORY_USAGE_UNKNOWN;
	allocCreateInfo.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
	allocCreateInfo.flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;

	VmaAllocationInfo allocInfo{};
	VK_CHECK_RESULT( vmaAllocateMemory(
		AllocatorMemory::GetVmaAllocator(),
		&memReqs,
		&allocCreateInfo,
		&m_allocation,
		&allocInfo ) );

	m_sizeBytes = allocInfo.size;
	m_resourceByteCount = m_sizeBytes;

	vmaSetAllocationName( AllocatorMemory::GetVmaAllocator(), m_allocation, name );
}


void AliasableImageHeap::Destroy()
{
	if ( m_allocation != VK_NULL_HANDLE )
	{
		vmaFreeMemory( AllocatorMemory::GetVmaAllocator(), m_allocation );
		m_allocation = VK_NULL_HANDLE;
		m_sizeBytes = 0;
	}
}


bool AliasableImageHeap::OnResize( const uint32_t w, const uint32_t h )
{
	Destroy();

	m_info.width = w;
	m_info.height = h;
	m_info.mipLevels = Min( m_info.mipLevels, MipCount( w, h ) );

	Create( m_name, m_info, m_flags, GetLifetime() );

	return true;
}

#endif // USE_VULKAN
