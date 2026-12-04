#include "particleSystem.h"
#include "entity.h"
#include <cassert>

ParticleSystem::ParticleSystem( const int32_t capacity ) :
	m_capacity( capacity ),
	m_pool( capacity )
{
	m_freeIndices.reserve( capacity );
	for ( int32_t i = capacity - 1; i >= 0; --i )
	{
		m_freeIndices.push_back( i );
	}
}


particle_t* ParticleSystem::Alloc()
{
	assert( ( m_freeIndices.empty() == false ) && "Particle pool exhausted. Raise this system's capacity" );
	if ( m_freeIndices.empty() ) {
		return nullptr;
	}

	const int32_t index = m_freeIndices.back();
	m_freeIndices.pop_back();
	   
	particle_t& particle = m_pool[ index ];
	particle = particle_t{};

	return &particle;
}


void ParticleSystem::Free( particle_t* particle )
{
	if ( particle == nullptr ) {
		return;
	}

	const int32_t index = static_cast<int32_t>( particle - m_pool.data() );
	assert( ( index >= 0 ) && ( index < m_capacity ) && "Free called with a pointer not from this pool" );

	m_freeIndices.push_back( index );
}


void ParticleSystem::Integrate( const float dt )
{
	for ( int32_t i = 0; i < m_capacity; ++i )
	{
		particle_t& particle = m_pool[ i ];

		const vec3f acceleration = ( particle.force / particle.mass );

		particle.velocity += dt * acceleration;
		particle.position += dt * particle.velocity;
		particle.force = vec3f( 0.0f );
	}
}
