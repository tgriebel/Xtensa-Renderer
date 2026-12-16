#include "imageArray.h"

void ImageArray::BindIndex( const uint32_t index, const Image* image, const bool forceUpdate )
{
	const uint32_t generation = ( image != nullptr ) ? image->GetGeneration() : 0;

	const Image* currentImageAtIndex = ( *this )[ index ];

	if( ( currentImageAtIndex != image ) || ( generation != m_lastGeneration[ index ] ) || forceUpdate )
	{
		++m_generation;
		m_lastGeneration[ index ] = generation;

		BaseImageArray::operator[]( index ) = image;
	}
}