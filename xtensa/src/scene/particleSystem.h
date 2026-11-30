#pragma once

#include "particle.h"
#include <vector>

class Entity;

class ParticleSystem
{
public:
	static const int32_t MaxParticleCount = 10000;

	ParticleSystem( const int32_t capacity = MaxParticleCount ) : m_capacity( capacity ) {}

	Particle*	Alloc( Entity* owner );
	void		Free( Particle* particle );

	// Integrates every currently-allocated particle in the pool and syncs its
	// owning entity's origin to match (seeding position from that origin
	// first). Pool slots with no owner (free) are skipped.
	void		Integrate( const float dt );

private:
	const int32_t			m_capacity;
	std::vector<Particle>	m_pool;
	std::vector<Entity*>	m_owners;
	std::vector<int32_t>	m_freeIndices;
	bool					m_initialized = false;

	void EnsureInitialized();
};
