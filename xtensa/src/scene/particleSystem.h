#pragma once

#include <vector>
#include <GfxCore/math/vector.h>

struct particle_t
{
	vec3f	position;
	vec3f	velocity;
	vec3f	acceleration;
	float	mass;
};


class ParticleSystem
{
public:
	static const int32_t MaxParticleCount = 100000;

	ParticleSystem( const int32_t capacity = MaxParticleCount );

	particle_t*	Alloc();
	void		Free( particle_t* particle );
	void		Integrate( const float dt );

private:
	const int32_t			m_capacity;
	std::vector<particle_t>	m_pool;
	std::vector<int32_t>	m_freeIndices;
};
