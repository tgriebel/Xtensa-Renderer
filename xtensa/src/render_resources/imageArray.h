#pragma once



#include <SysCore/array.h>
#include <SysCore/bitArray.h>
#include "gpuImage.h"
#include "../asset_types/image.h"

using BaseImageArray = Array<const Image*, MaxImageDescriptors>;

class ImageArray : public BaseImageArray
{
private:
	uint32_t		m_generation = 0;							// Overall generation for the entire ImageArray
	uint32_t		m_lastGeneration[ MaxImageDescriptors ];	// ImageArray is a compound type and needs to track the generation of each individual Image

public:
	ImageArray()
	{
		m_generation = 0;

		memset( m_lastGeneration, 0, MaxImageDescriptors * sizeof( uint32_t ) );
	}

	const Image* operator[](uint32_t index) const
	{
		return BaseImageArray::operator[](index);
	}

	// This name makes the intent more explicit than [] and allows additional book-keeping easily
	void BindIndex( const uint32_t index, const Image* image, const bool forceUpdate = false );

	[[nodiscard]]
	inline uint32_t GetGeneration() const
	{
		return m_generation;
	}
};
