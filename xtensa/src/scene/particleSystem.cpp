#include "particleSystem.h"
#include "entity.h"
#include <cassert>

void ParticleSystem::EnsureInitialized()
{
	if ( m_initialized ) {
		return;
	}

	m_freeIndices.reserve( MaxParticleCount );
	for ( int32_t i = MaxParticleCount - 1; i >= 0; --i )
	{
		m_freeIndices.push_back( i );
	}
	m_initialized = true;
}


Particle* ParticleSystem::Alloc( Entity* owner )
{
	EnsureInitialized();

	assert( !m_freeIndices.empty() && "Particle pool exhausted. Raise MaxParticleCount" );
	if ( m_freeIndices.empty() ) {
		return nullptr;
	}

	const int32_t index = m_freeIndices.back();
	m_freeIndices.pop_back();

	Particle& particle = m_pool[ index ];
	particle = Particle{};
	m_owners[ index ] = owner;
	return &particle;
}


void ParticleSystem::Free( Particle* particle )
{
	if ( particle == nullptr ) {
		return;
	}

	const int32_t index = static_cast<int32_t>( particle - m_pool );
	assert( ( index >= 0 ) && ( index < MaxParticleCount ) && "Free called with a pointer not from this pool" );

	m_owners[ index ] = nullptr; // Marks the slot free for Integrate
	m_freeIndices.push_back( index );
}


void ParticleSystem::Integrate( const float dt )
{
	EnsureInitialized();

	for ( int32_t i = 0; i < MaxParticleCount; ++i )
	{
		Entity* owner = m_owners[ i ];
		if ( owner == nullptr ) {
			continue;
		}

		Particle& particle = m_pool[ i ];

		const vec3f origin = owner->GetOrigin();
		particle.SetPosition( origin.xy );

		particle.Integrate( dt );

		const vec2f pos = particle.GetPosition();
		owner->SetOrigin( vec3f( pos.x, pos.y, origin.z ) );
	}
}
