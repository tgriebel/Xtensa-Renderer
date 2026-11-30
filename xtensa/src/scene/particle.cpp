#include "particle.h"
#include <GfxCore/core/common.h>


void Particle::ApplyForce( const vec2f& force )
{
	acceleration += force;
}


void Particle::Integrate( const float dt )
{
	velocity += dt * acceleration;
	position += dt * velocity;

	acceleration = vec2f( 0.0f, 0.0f );
	age += dt;
}


bool Particle::IsExpired() const
{
	return ( lifetime > 0.0f ) && ( age >= lifetime );
}


void Particle::Reset( const vec2f& pos )
{
	position = pos;
	velocity = vec2f( 0.0f, 0.0f );
	acceleration = vec2f( 0.0f, 0.0f );
	age = 0.0f; // So a reused particle's lifetime/alpha-fade starts over, not accumulated
}


void Particle::Stop()
{
	velocity = vec2f( 0.0f, 0.0f );
}


void Particle::Kick( const vec2f& vel )
{
	velocity = vel;
	acceleration = vec2f( 0.0f, 0.0f );
}


void Particle::SetPosition( const vec2f& pos )
{
	position = pos;
}


const vec2f& Particle::GetPosition() const
{
	return position;
}


const vec2f& Particle::GetVelocity() const
{
	return velocity;
}


void Particle::SetLifetime( const float life )
{
	lifetime = life;
}


void Particle::SetAlphaFadeLife( const float fadeLife )
{
	alphaFadeEnabled = true;
	alphaFadeLife = fadeLife;
}


float Particle::GetAlpha() const
{
	if ( !alphaFadeEnabled || ( age < alphaFadeLife ) ) {
		return 1.0f;
	}

	const float fadeDuration = lifetime - alphaFadeLife;
	if ( fadeDuration <= 0.0f ) {
		return 0.0f; // No room to fade in -- treat as already dead
	}

	const float t = ( age - alphaFadeLife ) / fadeDuration;
	return Clamp( 1.0f - t, 0.0f, 1.0f );
}
