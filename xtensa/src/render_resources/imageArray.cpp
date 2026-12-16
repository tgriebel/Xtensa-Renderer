#include "imageArray.h"
#include "../render_core/renderer.h"

void ImageArray::SetRenderContext( RenderContext* context )
{
	m_context = context;
}


void ImageArray::BindIndex( const uint32_t index, const Image* image, const bool forceUpdate )
{
	assert( m_context );

	const uint32_t generation = ( image != nullptr ) ? image->GetGeneration() : 0;

	const Image* currentImageAtIndex = ( *this )[ index ];

	if( ( currentImageAtIndex != image ) || ( generation != m_lastGeneration[ index ] ) || forceUpdate )
	{
		++m_generation;
		m_lastGeneration[ index ] = generation;

		BaseImageArray::operator[]( index ) = image;
	}
}