#pragma once

#include "../../src/globals/common.h"
#include "../../src/globals/render_util.h"
#include "../../src/app/window.h"
#include "../../src/app/input.h"
#include "../../src/scene/entity.h"
#include "../../src/scene/particle.h"
#include "../../src/scene/particleSystem.h"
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


enum gameState_t
{
	GAME_STATE_PENDING		= 0,
	GAME_STATE_PLAYING		= 1,
	GAME_STATE_EXPLODING	= 2,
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
	static constexpr float Radius = 0.4f;		// For collision, assumes spherical bounds

	// Small cube, cheap unlit, shown on the minimap instead of inner/this --
	// see ENT_FLAG_NO_MINIMAP/ENT_FLAG_MINIMAP_ONLY and FlowScene::SpawnSnakes.
	// Half its size, so its bottom face rests on the floor like the sphere does.
	static constexpr float MinimapRectZ = Radius; // == 0.5 * (2 * Radius), the cube's scale in SpawnSnakes

	static constexpr float MinimapRectSize = 2.0f * Radius;	// Non-tail (white) cube size
	static constexpr float MinimapTailRectScale = 3.0f;		// Tail (red) cubes are this much bigger

	Snake*				tail		= nullptr;	// Snake following this segment (if attached)
	Snake*				lead		= nullptr;	// Snake pulling this segment (if attached)
	Entity*				inner		= nullptr;	// Snake core graphic
	Entity*				minimapRect	= nullptr;	// Minimap-only stand-in for inner/this
	Particle*			particle	= nullptr;	// Drives motion

	snakeControlMode_t	controlMode = SNAKE_CONTROL_MODE_NONE;

	Snake*				closestSnake = nullptr;

	int32_t				chainId = -1;

	// minimapRectMaterial/minimapTailMaterial: resolved once by the caller (not
	// per segment) and handed in here, since this runs for every segment every
	// frame. `tail == nullptr` means this segment is the exposed end of its
	// chain -- the one other snakes hunt toward -- so it's shown in the tail color.
	void SyncSubcomponents( const hdl_t minimapRectMaterial, const hdl_t minimapTailMaterial )
	{
		const vec3f origin = GetOrigin();
		const vec2f pos = particle->GetPosition();
		SetOrigin( vec3f( pos.x, pos.y, origin.z ) );

		ClearFlag( ENT_FLAG_NO_DRAW );
		inner->ClearFlag( ENT_FLAG_NO_DRAW );
		inner->SetOrigin( GetOrigin() );

		const bool isTail = ( tail == nullptr );

		minimapRect->ClearFlag( ENT_FLAG_NO_DRAW );
		minimapRect->SetOrigin( vec3f( pos.x, pos.y, MinimapRectZ ) );
		minimapRect->materialHdl = isTail ? minimapTailMaterial : minimapRectMaterial;
		minimapRect->SetScale( vec3f( isTail ? ( MinimapRectSize * MinimapTailRectScale ) : MinimapRectSize ) );
	}
};


class FlowScene : public Scene
{
private:

	enum CameraZoomLevel_t
	{
		CAMERA_ZOOM_NEAR		= 0,
		CAMERA_ZOOM_MEDIUM		= 1,
		CAMERA_ZOOM_FAR			= 2,
		CAMERA_ZOOM_FARTHEST	= 3,
		CAMERA_ZOOM_LEVEL_COUNT = 4
	};

	// Game world
	static const int32_t			GridWidth			= 200;
	static const int32_t			GridHeight			= 200;
	static constexpr float			TileSize			= 1.0f;
	static const int32_t			SnakeSegmentCount	= 4000;

	// Particle physics
	static constexpr float			Acceleration		= 300.0f;
	static constexpr float			LinearDrag			= 4.0f;
	static constexpr float			SpringStiffness		= 3000.0f;
	static constexpr float			SpringDamping		= 40.0f;
	static constexpr float			CollisionStiffness	= 300.0f;
	static constexpr float			CollisionDamping	= 35.0f;
	static constexpr int32_t		PhysicsSteps		= 8;
	static constexpr float			ExplosionSpeed		= 30.0f; // Outward speed given to every segment when the snake completes
	static constexpr float			ExplodingDuration	= 1.5f; // How long GAME_STATE_EXPLODING runs before falling back to pending

	// Game State
	ParticleSystem					m_particleSystem;
	Snake							m_snakePool[ SnakeSegmentCount ];
	SpatialGrid<Snake*>				m_snakeGrid;
	gameState_t						m_gameState = GAME_STATE_PENDING;
	vec2f							m_keyboardMovementDelta = vec2f( 0.0f, 0.0f );
	float							m_explodingTimer = 0.0f;
	Snake*							playerHead = nullptr;
	Sprite*							particleEntity = nullptr;

	// Number of distinct snake chains currently in play -- starts at
	// SnakeSegmentCount (every segment its own chain), decremented by one each
	// time ConnectNeighboringSnakes merges two chains, and reset back to
	// SnakeSegmentCount in ExplodeSnake (every segment unlinks). Reaching 1 means
	// every segment is part of the same chain.
	int32_t							m_chainCount = SnakeSegmentCount;

	// Camera
	static constexpr float			CameraPanSpeed = 60.0f;
	static constexpr float			CameraZoomHeights[ CAMERA_ZOOM_LEVEL_COUNT ] = { 10.0f, 20.0f, 80.0f, 140.0f };
	CameraZoomLevel_t				m_cameraZoomLevel = CAMERA_ZOOM_MEDIUM;

	// Minimap
	static constexpr float			ViewportIndicatorThickness = 1.5f;
	Camera							minimapCamera;
	Entity*							viewportIndicatorBars[ 4 ] = { nullptr, nullptr, nullptr, nullptr };

	// Implicit-euler isn't stable at large steps so this corrects it
	inline float GetPhysicsStepDeltaTime( const float dt ) const
	{
		constexpr float MaxPhysicsDt = ( 1.0f / 20.0f );

		const float clampedDt = Min( dt, MaxPhysicsDt );
		const float subDt = ( clampedDt / static_cast<float>( PhysicsSteps ) );

		return subDt;
	}

	void	ResetGame();
	void	SpawnSnakes( const hdl_t sphereModelHdl, const hdl_t minimapRectModelHdl );
	void	AddBorderBox( const hdl_t boxModelHdl, const vec3f& origin, const vec3f& scale, const vec3f& rotationDegrees );
	void	ReadKeyboard();
	void	UpdateCamera( const float dt );
	void	UpdateMinimap();
	void	BuildSnakeGrid();
	void	FindClosestSnakes();
	void	ConnectNeighboringSnakes();
	void	ApplyKeyboardForce( Snake& snake );
	void	ApplyHuntingForces();
	void	ApplySpringForces();
	void	ApplyCollisionForces();
	void	ApplyDrag();
	void	ApplyGridBounds();
	void	ExplodeSnake();

	void	UpdatePending();
	void	UpdatePlaying( const float dt );
	void	UpdateExploding( const float dt );

public:
	FlowScene() : Scene() {}

	void Init() override;
	void Update() override;

	const Camera* MinimapCamera() const override { return &minimapCamera; }
};
