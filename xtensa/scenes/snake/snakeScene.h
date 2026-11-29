#pragma once

#include "../../src/globals/common.h"
#include "../../src/globals/render_util.h"
#include "../../src/app/window.h"
#include "../../src/app/input.h"
#include "../../src/scene/entity.h"
#include "../../src/scene/particle.h"
#include "../../src/scene/sceneBase.h"
#include "../../src/asset_types/model.h"
#include <GfxCore/math/samplerGen.h>
#include <GfxCore/acceleration/spatialGrid.h>
#include <vector>


enum snakeControlMode_t
{
	SNAKE_CONTROL_MODE_NONE		= 0,
	SNAKE_CONTROL_MODE_KEYBOARD	= 1,
	SNAKE_CONTROL_MODE_FOLLOW	= 2,
	SNAKE_CONTROL_MODE_HUNT		= 3,
};


class Sprite : public Entity
{
public:
	Particle*				particle = nullptr;

	std::vector< hdl_t >	frameMaterials;
	float					frameInterval = 0.1f; // Seconds per frame
	float					frameTimer = 0.0f;
	size_t					frameIndex = 0;

	void Tick( const float dt )
	{
		if( frameMaterials.empty() )
		{
			return;
		}

		frameTimer += dt;
		while( frameTimer >= frameInterval )
		{
			frameTimer -= frameInterval;
			frameIndex = ( frameIndex + 1 ) % frameMaterials.size();
			materialHdl = frameMaterials[ frameIndex ];
		}
	}
};


class Snake : public Entity
{
public:
	Particle*			particle = nullptr;

	snakeControlMode_t	controlMode = SNAKE_CONTROL_MODE_NONE;

	Snake*				next = nullptr;
	Snake*				prev = nullptr;
	Entity*				inner = nullptr;
	bool				active = false;

	Snake*				closestSnake = nullptr;
};


class FlowScene : public Scene
{
private:
	static const int32_t			GridWidth = 200;
	static const int32_t			GridHeight = 200;
	static const int32_t			SnakeSegmentCount = 100;
	static constexpr float			TileSize = 1.0f;
	static constexpr float			Acceleration = 20.0f;		// Driving force for keyboard input and hunting pursuit
	static constexpr float			LinearDrag = 4.0f;			// Velocity-proportional drag on every self-directed particle -- keeps things from coasting forever; terminal speed under pure driving force is ~Acceleration / LinearDrag
	static constexpr int32_t		SelfCollisionSkip = 3;

	// Border: a raised rim around the grid -- a sloped ramp up from the grid edge,
	// then a flat trim out to the outer edge, then a vertical wall down to the floor's
	// own base height. See SpawnBorder.
	static constexpr float			BorderRampWidth = 3.0f;
	static constexpr float			BorderTrimWidth = 500.0f;	// Large enough to fill the background past the grid instead of showing sky at the edges
	static constexpr float			BorderHeight = 3.0f;
	static constexpr float			BorderThickness = 0.3f;
	static constexpr float			BorderBaseZ = -0.1f;		// Matches the floor entity's own bottom face

	vec2f							m_keyboardMovementDelta = vec2f( 0.0f, 0.0f );

	bool							m_gameStarted = false;

	Snake							m_snakePool[ SnakeSegmentCount ];
	Snake*							playerHead = nullptr;

	Sprite*							particleEntity = nullptr;

	// Acceleration-strucutre
	std::vector<vec2f>				m_snakeLocations;
	std::vector<Snake*>				m_spartiallySortedSegments;

	void	ResetGame();
	void	SpawnSnakes( const hdl_t sphereModelHdl );
	void	SpawnBorder( const hdl_t boxModelHdl );
	void	AddBorderBox( const hdl_t boxModelHdl, const vec3f& origin, const vec3f& scale, const vec3f& rotationDegrees );
	void	SetKeyboardMovementDelta();
	void	FindClosestSnakes();
	void	UpdateHuntingAttachments();
	void	ApplyKeyboardForce( Snake& snake );
	void	ApplyHuntingForces();
	void	ApplyDrag();
	void	IntegrateSnakes( const float dt );
	void	SyncFollowChain();
	void	SyncVisuals();

public:
	FlowScene() : Scene() {}

	void Init() override;
	void Update() override;
};
