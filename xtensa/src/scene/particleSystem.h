#pragma once

#include "particle.h"
#include <vector>

class Entity;

class ParticleSystem
{
public:
	static const int32_t MaxParticleCount = 10000;

	Particle*	Alloc();
	void		Free( Particle* particle );

	void		Integrate( Entity& entity, Particle& particle, const float dt );

private:
	Particle				m_pool[ MaxParticleCount ];
	std::vector<int32_t>	m_freeIndices;
	bool					m_initialized = false;

	void EnsureInitialized();
};
