#include "particle.h"
#include <cassert>
#include <vector>

static Particle					s_particlePool[ MaxParticleCount ];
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


void ApplyForce( Particle& particle, const vec2f& force )
{
	particle.acceleration += force;
}


void Integrate( Particle& particle, const float dt )
{
	particle.velocity += dt * particle.acceleration;
	particle.position += dt * particle.velocity;

	particle.acceleration = vec2f( 0.0f, 0.0f );
	particle.age += dt;
}


bool IsExpired( const Particle& particle )
{
	return ( particle.lifetime > 0.0f ) && ( particle.age >= particle.lifetime );
}
