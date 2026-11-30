#include "particle.h"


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
