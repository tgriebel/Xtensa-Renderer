#pragma once

#include "../../src/globals/common.h"
#include "../../src/globals/render_util.h"
#include "../../src/globals/assetDefs.h"
#include "../../src/app/window.h"
#include "../../src/app/input.h"
#include "../../src/scene/entity.h"
#include "../../src/scene/particleSystem.h"
#include "../../src/scene/sceneBase.h"
#include "../../src/asset_types/model.h"
#include <GfxCore/core/util.h>
#include <GfxCore/math/samplerGen.h>
#include <GfxCore/acceleration/spatialGrid.h>
#include <GfxCore/primitives/plane.h>
#include <vector>
#include <cmath>

static constexpr float		SceneEpsilon	= 0.0001f;
static constexpr int32_t	GridWidth		= 100;
static constexpr int32_t	GridHeight		= 100;

class BallEntity : public Entity
{
public:
	static constexpr float Radius = 1.0f;		// For collision, assumes spherical bounds

	particle_t* particle = nullptr;
};


class PhysicsScene;

// Units are in meters, time in milliseconds, mass in kg
class PhysicsScene : public Scene
{
private:

	// Game world
	static constexpr float			TileSize			= 1.0f;
	static constexpr float			FloorThickness		= 0.1f;
	static const int32_t			BallCount			= 200;

	// Particle physics
	static constexpr float			Epsilon				= 0.0001f;
	static constexpr float			Acceleration		= 300.0f;
	static constexpr float			Mass				= 100.0f;
	static constexpr float			LinearDrag			= 4.0f;
	static constexpr float			CollisionStiffness	= 300.0f;
	static constexpr float			CollisionDamping	= 35.0f;
	static constexpr float			Gravity				= 9.8f;
	static constexpr float			FloorRestitution	= 0.4f;
	static constexpr float			DropHeightMax		= 20.0f;
	static constexpr int32_t		PhysicsSteps		= 8;

	// Game State
	ParticleSystem					m_ballParticleSystem{ BallCount };	// Sized to actual need -- default capacity is 100000
	BallEntity*							m_ballPool[ BallCount ];
	SpatialGrid<BallEntity*>				m_ballGrid;
	Entity*							m_floor = nullptr;
	bool							m_started = false;

	// Semi-implicit-euler isn't stable at large steps, this is used to take sub-frame delta steps
	inline float GetPhysicsStepDeltaTime( const float dt ) const
	{
		constexpr float MaxPhysicsDt = ( 1.0f / 20.0f );

		const float clampedDt = Min( dt, MaxPhysicsDt );
		const float subDt = ( clampedDt / static_cast<float>( PhysicsSteps ) );

		return subDt;
	}

	void	ApplyCollisionForces();
	void	ApplyDrag();
	void	ApplyGravity();
	void	ApplyFloorCollision();
	void	ApplyGridBounds();

public:
	PhysicsScene() : Scene() {}

	void Init() override;
	void Update() override;
};
