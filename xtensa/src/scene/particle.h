#pragma once

#include <GfxCore/math/vector.h>

struct Particle
{
	vec2f	position;
	vec2f	velocity;
	vec2f	acceleration;
	float	lifetime;		// Lifetime = 0 means it's deleted by some other criteria
	float	age;
};

static const int32_t MaxParticleCount = 10000;

Particle*	AllocParticle();
void		FreeParticle( Particle* particle );

void		ApplyForce( Particle& particle, const vec2f& force );
void		Integrate( Particle& particle, const float dt );
bool		IsExpired( const Particle& particle );
