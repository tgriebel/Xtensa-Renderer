#pragma once

#include <GfxCore/math/vector.h>

class Particle
{
private:
	vec2f	position;
	vec2f	velocity;
	vec2f	acceleration;
	float	lifetime;		// Lifetime = 0 means it's deleted by some other criteria
	float	age;

public:
	void	ApplyForce( const vec2f& force );
	void	Integrate( const float dt );
	bool	IsExpired() const;

	void	Reset( const vec2f& pos );	// Zero all phsyics state
	void	Stop();						// Removes velocity
	void	Kick( const vec2f& vel );	// Applies velocity directly

	void			SetPosition( const vec2f& pos );
	const vec2f&	GetPosition() const;
	const vec2f&	GetVelocity() const;
};

static const int32_t MaxParticleCount = 10000;

Particle*	AllocParticle();
void		FreeParticle( Particle* particle );
