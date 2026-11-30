#include "particle.h"
#include <cassert>
#include <vector>

static class Particle			s_particlePool[ MaxParticleCount ];
static std::vector<int32_t>		s_freeIndices;
static bool						s_poolInitialized = false;


static void EnsurePoolInitialized()
{
	if ( s_poolInitialized ) {
		return;
	}

	s_freeIndices.reserve( MaxParticleCount );
	for ( int32_t i = MaxParticleCount - 1; i >= 0; --i )
	{
		s_freeIndices.push_back( i );
	}
	s_poolInitialized = true;
}


Particle* AllocParticle()
{
	EnsurePoolInitialized();

	assert( !s_freeIndices.empty() && "Particle pool exhausted. Raise MaxParticleCount" );
	if ( s_freeIndices.empty() ) {
		return nullptr;
	}

	const int32_t index = s_freeIndices.back();
	s_freeIndices.pop_back();

	Particle& particle = s_particlePool[ index ];
	particle = Particle{};
	return &particle;
}


void FreeParticle( Particle* particle )
{
	if ( particle == nullptr ) {
		return;
	}

	const int32_t index = static_cast<int32_t>( particle - s_particlePool );
	assert( ( index >= 0 ) && ( index < MaxParticleCount ) && "FreeParticle called with a pointer not from this pool" );

	s_freeIndices.push_back( index );
}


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
