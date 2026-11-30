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

	bool	alphaFadeEnabled;
	float	alphaFadeLife;	// Age at which alpha starts fading toward 0, reaching 0 at `lifetime`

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

	void	SetLifetime( const float life ); // 0 means "not used" -- see `lifetime` above
	void	SetAlphaFadeLife( const float fadeLife ); // Enables alpha fade starting at this age
	float	GetAlpha() const; // 1 until the fade starts (if enabled), then lerps to 0 by `lifetime`
};
