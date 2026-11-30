#pragma once

#include "particle.h"
#include <vector>

class Entity;

class ParticleSystem
{
public:
	static const int32_t MaxParticleCount = 10000;

	Particle*	Alloc( Entity* owner );
	void		Free( Particle* particle );

	// Integrates every currently-allocated particle in the pool and syncs its
	// owning entity's origin to match (seeding position from that origin
	// first). Pool slots with no owner (free) are skipped.
	void		Integrate( const float dt );

private:
	Particle				m_pool[ MaxParticleCount ];
	Entity*					m_owners[ MaxParticleCount ] = {};
	std::vector<int32_t>	m_freeIndices;
	bool					m_initialized = false;

	void EnsureInitialized();
};
