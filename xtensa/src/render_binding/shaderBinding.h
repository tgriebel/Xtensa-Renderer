#pragma once
#include <cstdint>
#include <vector>
#include <unordered_map>
#include "../globals/common.h"
#include "../render_core/renderResource.h"
#include "../render_resources/gpuBuffer.h"

class GpuImage;
class ImageArray;
class ImageSampler;
class GpuAccelerationStructure;

enum class bindType_t
{
	CONSTANT_BUFFER,
	IMAGE_2D,
	IMAGE_2D_ARRAY,
	IMAGE_3D,
	IMAGE_CUBE,
	IMAGE_CUBE_ARRAY,
	READ_BUFFER,
	WRITE_BUFFER,
	READ_IMAGE_BUFFER,
	WRITE_IMAGE_BUFFER,
	IMAGE_SAMPLER,
	ACCELERATION_STRUCTURE,
	COUNT,
};

static const char* s_bindTypeName[]
{
	"Constant Buffer",
	"Image 2D",
	"Image 2D Array",
	"Image 3D",
	"Image Cube",
	"Image Cube Array",
	"Read Buffer",
	"Write Buffer",
	"Read Image Buffer",
	"Write Image Buffer",
	"Image Sampler",
	"Acceleration Structure",
};
static_assert( COUNTARRAY( s_bindTypeName ) == (uint32_t)bindType_t::COUNT, "Name count mismatches enum." );


enum class bindSemantic_t
{
	UNKNOWN,
	BUFFER,
	BUFFER_VIEW,
	IMAGE,
	IMAGE_ARRAY,
	IMAGE_SAMPLER,
	ACCELERATION_STRUCTURE,
	COUNT,
};

static const char* s_bindSemanticName[]
{
	"Unknown",
	"Buffer",
	"Buffer View",
	"Image",
	"Image Array",
	"Image Sampler",
	"Acceleration Structure",
};
static_assert( COUNTARRAY( s_bindSemanticName ) == (uint32_t)bindSemantic_t::COUNT, "Name count mismatches enum." );


enum bindStateFlag_t
{
	BIND_STATE_VS			= ( 1 << 0 ),
	BIND_STATE_PS			= ( 1 << 1 ),
	BIND_STATE_CS			= ( 1 << 2 ),
	BIND_STATE_ANYHIT		= ( 1 << 3 ),
	BIND_STATE_CLOSEST_HIT	= ( 1 << 4 ),
	BIND_STATE_RAYGEN		= ( 1 << 5 ),
	BIND_STATE_MISS			= ( 1 << 6 ),
	BIND_STATE_INTERSECTION	= ( 1 << 7 ),

	BIND_STATE_ALL_GFX	= ( BIND_STATE_VS | BIND_STATE_PS ),
	BIND_STATE_ALL_RTX	= ( BIND_STATE_ANYHIT | BIND_STATE_CLOSEST_HIT | \
							BIND_STATE_RAYGEN | BIND_STATE_MISS | BIND_STATE_INTERSECTION ),
	BIND_STATE_ALL		= ( BIND_STATE_ALL_GFX | BIND_STATE_ALL_RTX | BIND_STATE_CS )

};


static inline bindSemantic_t GetBindSemantic( const bindType_t bindType )
{
	bindSemantic_t bindSemantic = bindSemantic_t::UNKNOWN;
	switch ( bindType )
	{
		case bindType_t::CONSTANT_BUFFER:
		case bindType_t::READ_BUFFER:
		case bindType_t::WRITE_BUFFER:
			return bindSemantic_t::BUFFER;

		case bindType_t::IMAGE_2D:
		case bindType_t::IMAGE_3D:
		case bindType_t::IMAGE_CUBE:
		case bindType_t::READ_IMAGE_BUFFER:
		case bindType_t::WRITE_IMAGE_BUFFER:
			return bindSemantic_t::IMAGE;

		case bindType_t::IMAGE_2D_ARRAY:
		case bindType_t::IMAGE_CUBE_ARRAY:
			return bindSemantic_t::IMAGE_ARRAY;

		case bindType_t::IMAGE_SAMPLER:
			return bindSemantic_t::IMAGE_SAMPLER;

		case bindType_t::ACCELERATION_STRUCTURE:
			return bindSemantic_t::ACCELERATION_STRUCTURE;
	}
	return bindSemantic_t::UNKNOWN;
}


class ShaderBindSet;

class ShaderBinding
{
private:
	struct bindState_t
	{
	private:
		bindType_t		type;
		uint32_t		slot;
		uint32_t		maxDescriptorCount;
		bindStateFlag_t	flags;

		friend ShaderBinding;
	};
	bindState_t		m_state;
	uint32_t		m_hash;
	const char*		m_name;

	inline void SetSlot( const uint32_t slot )
	{
		m_state.slot = slot;
	}
public:

	ShaderBinding() {}

	ShaderBinding( const char* name, const bindType_t type, const uint32_t count, const bindStateFlag_t flags );

	uint32_t		GetSlot() const;
	bindType_t		GetType() const;
	bool			IsArrayType() const;
	uint32_t		GetMaxDescriptorCount() const;
	bindStateFlag_t	GetBindFlags() const;
	uint32_t		GetHash() const;
	const char*		GetName() const;

	friend class ShaderBindSet;
};


class ShaderAttachment
{
private:
	union attach_t
	{
		const GpuBuffer*				buffer;
		const GpuBufferView*			bufferView;
		const Image*					image;
		const ImageArray*				imageArray;
		const ImageSampler*				imageSampler;
		const GpuAccelerationStructure*	accelerationStruction;
		const void*						ptr;
	} u;
	bindSemantic_t semantic;

public:


	ShaderAttachment()
	{
		u.ptr = nullptr;
		semantic = bindSemantic_t::UNKNOWN;
	}

	ShaderAttachment( const GpuBuffer* buffer )
	{
		u.buffer = buffer;
		semantic = bindSemantic_t::BUFFER;
	}

	ShaderAttachment( const GpuBufferView* view )
	{
		u.bufferView = view;
		semantic = bindSemantic_t::BUFFER_VIEW;
	}

	ShaderAttachment( const Image* image )
	{
		u.image = image;
		semantic = bindSemantic_t::IMAGE;
	}

	ShaderAttachment( const ImageArray* imageArray )
	{
		u.imageArray = imageArray;
		semantic = bindSemantic_t::IMAGE_ARRAY;
	}

	ShaderAttachment( const ImageSampler* imageSampler )
	{
		u.imageSampler = imageSampler;
		semantic = bindSemantic_t::IMAGE_SAMPLER;
	}

	ShaderAttachment( const GpuAccelerationStructure* accelStruct )
	{
		u.accelerationStruction = accelStruct;
		semantic = bindSemantic_t::ACCELERATION_STRUCTURE;
	}

	inline bool operator==( const ShaderAttachment& rhs ) const
	{
		if ( semantic != rhs.semantic ) {
			return false;
		}
		return ( u.ptr == rhs.u.ptr );
	}

	inline bool operator!=( const ShaderAttachment& rhs ) const
	{
		return !( *this == rhs );
	}

	inline bindSemantic_t GetSemantic() const
	{
		return semantic;
	}

	inline const GpuBuffer* GetBuffer() const
	{
		if ( semantic == bindSemantic_t::BUFFER ) {
			return u.buffer;
		}
		if ( semantic == bindSemantic_t::BUFFER_VIEW ) {
			return u.bufferView;
		}
		return nullptr;
	}

	inline const Image* GetImage() const
	{
		return ( semantic == bindSemantic_t::IMAGE ) ? u.image : nullptr;
	}

	inline const ImageArray* GetImageArray() const
	{
		return ( semantic == bindSemantic_t::IMAGE_ARRAY ) ? u.imageArray : nullptr;
	}

	inline const ImageSampler* GetImageSampler() const
	{
		return ( semantic == bindSemantic_t::IMAGE_SAMPLER ) ? u.imageSampler : nullptr;
	}

	inline const GpuAccelerationStructure* GetAccelerationStructure() const
	{
		return ( semantic == bindSemantic_t::ACCELERATION_STRUCTURE ) ? u.accelerationStruction : nullptr;
	}
};


class ShaderBindSet : public RenderResource
{
private:
	std::unordered_map<uint32_t, ShaderBinding> m_bindMap;
	uint32_t									m_hash;
	bool										m_valid;
	std::string									m_name;

#ifdef USE_VULKAN
	VkDescriptorSetLayout						vk_layout;
#endif
public:

	ShaderBindSet()
	{}

	void Create( const char* name, const ShaderBinding bindings[], const uint32_t bindCount );
	void Destroy() override;

#ifdef USE_VULKAN
	inline VkDescriptorSetLayout GetVkObject() const
	{
		return vk_layout;
	}
#endif

	const uint32_t			Count() const;
	const uint32_t			GetHash() const;
	const char*				GetName() const;
	const ShaderBinding*	GetBinding( const uint32_t id ) const;
	bool					HasBinding( const uint32_t id ) const;
	bool					HasBinding( const ShaderBinding& binding ) const;
};


class ShaderBindParms
{
private:
	const ShaderBindSet*							m_bindSet;
	std::string										m_name;
	std::unordered_map<uint32_t, ShaderAttachment>	m_attachments[ MaxFrameStates ];
	std::unordered_map<uint32_t, bool>				m_dirty[ MaxFrameStates ];
	uint32_t										m_entryId;

#ifdef USE_VULKAN
	VkDescriptorSet									vk_descriptorSets[ MaxFrameStates ];
#endif

public:

#ifdef USE_VULKAN
	ShaderBindParms()
	{
		InitApiObjects();
	}

	ShaderBindParms::ShaderBindParms( const std::string name, const ShaderBindSet* set, const uint32_t id )
	{
		m_name = name;
		m_bindSet = set;
		for ( uint32_t i = 0; i < MaxFrameStates; ++i ) {
			m_attachments[ i ].reserve( m_bindSet->Count() );
		}
		m_entryId = id;

		InitApiObjects();
	}

	VkDescriptorSet				GetVkObject() const;
	void						SetVkObject( const VkDescriptorSet descSet[ MaxFrameStates ] );
	void						InitApiObjects();
#endif

	inline const ShaderBindSet*	GetSet() const
	{
		return m_bindSet;
	}

	bool						IsValid() const;
	bool						AttachmentChanged( const ShaderBinding& binding ) const;
	void						Clear();
	void						Bind( const ShaderBinding& binding, const ShaderAttachment attachment );
	void						Unbind( const ShaderBinding& binding );
	std::string					AsString() const;
	const ShaderAttachment*		GetAttachment( const ShaderBinding& binding ) const;
	const ShaderAttachment*		GetAttachment( const uint32_t id ) const;
};
