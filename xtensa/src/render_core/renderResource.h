#pragma once
#include <assert.h>
#include <cstdint>
#include <vector>

class CommandList;

enum class swapBuffering_t : uint8_t
{
	SINGLE_FRAME,
	MULTI_FRAME,
};


enum class resourceLifeTime_t : uint8_t
{
	TASK,
	FRAME,
	RESIZE,
	REBOOT,
	ASSET,
	UNMANAGED
};


enum memoryRegion_t
{
	UNKNOWN,
	LOCAL,
	SHARED,
};


enum class resourceType_t : uint8_t
{
	UNKNOWN,
	MEMORY,
	BUFFER,
	BUFFER_VIEW,
	IMAGE,
	GPU_IMAGE,
	SWAPCHAIN,
	IMAGE_VIEW,
	FRAMEBUFFER,
	BINDSET,
	IMAGE_SAMPLER,
	ACCELERATION_STRUCTURE,
	COUNT
};


enum resourcePriority_t
{
	HIGHEST,
	HIGH,
	MEDIUM,
	LOWEST,
};

class RenderResource
{
protected:
	resourceLifeTime_t	m_lifetime				= resourceLifeTime_t::TASK;
	resourceType_t		m_type					= resourceType_t::UNKNOWN;
	resourcePriority_t	m_priority				= resourcePriority_t::HIGHEST;
	memoryRegion_t		m_resourceMemoryRegion	= { };
	uint64_t			m_resourceByteCount		= 0;
	uint32_t			m_id					= 0;
	uint32_t			m_generation			= 0;
	const char*			m_tag					= nullptr;	// Debugging
	bool				m_destroyed				= false;	// Debugging

public:
	virtual ~RenderResource();

	void Create( const resourceType_t type, const resourceLifeTime_t lifetime, const char* tag = nullptr );

	static std::vector<RenderResource*>& GetResourceList( const resourceLifeTime_t lifetime );
	static void Cleanup( const resourceLifeTime_t lifetime );
	static void ResizeResources( const uint32_t displayWidth, const uint32_t displayHeight );
	static void TransitionNewImages( CommandList* cmdList );

	[[nodiscard]]
	inline resourceLifeTime_t GetLifetime() const
	{
		return m_lifetime;
	}


	[[nodiscard]]
	inline resourceType_t GetType() const
	{
		return m_type;
	}


	[[nodiscard]]
	inline resourcePriority_t GetPriority() const
	{
		return m_priority;
	}


	[[nodiscard]]
	inline memoryRegion_t GetMemoryRegion() const
	{
		return m_resourceMemoryRegion;
	}

	[[nodiscard]]
	inline uint64_t GetByteCount() const
	{
		return m_resourceByteCount;
	}


	[[nodiscard]]
	inline uint32_t GetGeneration() const
	{
		return m_generation;
	}


	[[nodiscard]]
	inline const char* GetTag() const
	{
		return m_tag;
	}


	[[nodiscard]]
	inline bool IsDestroyed() const
	{
		return m_destroyed;
	}

	// Returns if the resource was recreated on resize
	virtual bool OnResize( const uint32_t w, const uint32_t h )
	{
		return false;
	}
	virtual void Destroy() = 0;
};
