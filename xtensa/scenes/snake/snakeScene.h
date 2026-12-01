#pragma once

#include "../../src/globals/common.h"
#include "../../src/globals/render_util.h"
#include "../../src/globals/assetDefs.h"
#include "../../src/app/window.h"
#include "../../src/app/input.h"
#include "../../src/scene/entity.h"
#include "../../src/scene/particle.h"
#include "../../src/scene/particleSystem.h"
#include "../../src/scene/sceneBase.h"
#include "../../src/asset_types/model.h"
#include <GfxCore/core/util.h>
#include <GfxCore/math/samplerGen.h>
#include <GfxCore/acceleration/spatialGrid.h>
#include <vector>
#include <cmath>

static constexpr float		SnakeSceneEpsilon		= 0.0001f;
static constexpr int32_t	SnakeSceneGridWidth		= 200;
static constexpr int32_t	SnakeSceneGridHeight	= 200;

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
private:
	Particle*				particle = nullptr;

	std::vector< hdl_t >	frameMaterials;
	float					frameInterval	= 0.1f; // Seconds per frame
	float					frameTimer		= 0.0f;
	size_t					frameIndex		= 0;

	bool					scaleOverTime	= false;
	float					scaleMinSize	= 1.0f;
	float					scaleMaxSize	= 1.0f;
	float					scaleDuration	= 1.0f;
	float					scaleTimer		= 0.0f;

public:
	static Sprite*	SpawnPingSprite( const hdl_t pingModelHdl, ParticleSystem& pingParticleSystem, const int32_t index, Scene& scene );
	bool			TickAnimations( const float dt );
	void			TickTransforms( const float dt );
};


class Snake : public Entity
{
public:
	static constexpr float Radius				= 0.4f;		// For collision, assumes spherical bounds
	static constexpr float MinimapRectZ			= Radius;

	static constexpr float MinimapRectSize		= 2.0f * Radius;
	static constexpr float MinimapTailRectScale	= 3.0f;

	static constexpr float PingHeightOffset = 1.0f;

	Snake*				tail		= nullptr;	// Null if not a snake head (can be self)
	Snake*				head		= nullptr;	// Null if not a snake tail (can be self)
	Snake*				follower	= nullptr;	// Snake following this segment (if attached)
	Snake*				leader		= nullptr;	// Snake pulling this segment (if attached)
	Entity*				inner		= nullptr;	// Snake core graphic
	Entity*				minimapRect	= nullptr;	// Minimap-only stand-in for inner/this
	Sprite*				pingEffect	= nullptr;	// Shown only while follower == nullptr
	Particle*			particle	= nullptr;	// Drives motion

	snakeControlMode_t	controlMode = SNAKE_CONTROL_MODE_NONE;

	Snake*				closestSnake = nullptr;

	int32_t				chainId = -1;

	inline Snake* ResolveHuntTarget() const
	{
		Snake* target = closestSnake;
		if( ( target == nullptr ) || ( target->follower != nullptr ) || ( target->chainId == chainId ) )
		{
			return nullptr;
		}
		return target;
	}
};


class FlowScene;


class FlowBoard
{
private:
	// Cube field
	static constexpr float			CubeFieldCubeSize		= 5.0f;
	static constexpr float			CubeFieldSpacing		= CubeFieldCubeSize;
	static constexpr float			CubeFieldOscAmplitude	= 0.1f;
	static constexpr float			CubeFieldOscFrequency	= 1.5f;
	static constexpr float			CubeFieldOscWaveNumber	= 0.3f;
	static constexpr float			CubeFieldPressRadius	= 2.0f;		// How far from a cube's center a snake needs to be to press it down
	static constexpr float			CubeFieldPressForce		= 400.0f;	// Downward push while a snake is in range
	static constexpr float			CubeFieldPressStiffness	= 300.0f;	// Spring pulling the cube back up to its natural height
	static constexpr float			CubeFieldPressDrag		= 12.0f;	// Damping on the press motion
	static constexpr float			CubeFieldMaxPressDepth	= 2.0f;		// Clamp so cubes can't be pushed through the floor

	static const int32_t			CubeFieldCountX	= static_cast<int32_t>( SnakeSceneGridWidth / CubeFieldSpacing );
	static const int32_t			CubeFieldCountY	= static_cast<int32_t>( SnakeSceneGridHeight / CubeFieldSpacing );
	static const int32_t			CubeFieldCount	= CubeFieldCountX * CubeFieldCountY;

	struct OscillatingCube
	{
		Entity*		entity			= nullptr;
		Particle*	particle		= nullptr;
		float		phase			= 0.0f;
		float		pressDepth		= 0.0f;
		float		pressVelocity	= 0.0f;
		float		pressAccel		= 0.0f;
	};

	OscillatingCube					m_cubeField[ CubeFieldCount ];
	SpatialGrid<OscillatingCube*>	m_cubeFieldGrid;
	ParticleSystem					m_cubeParticleSystem;

	// Occilate cube to create a bouncing movement
	static float CubeFieldTopZ( const float t, const float phase )
	{
		return -CubeFieldOscAmplitude * ( 1.0f - std::sin( ( t * CubeFieldOscFrequency ) + phase ) );
	}

	void	BuildCubeFieldGrid();
	void	UpdateCubeField( Scene& scene );
	void	AddBorderBox( const hdl_t boxModelHdl, const vec3f& origin, const vec3f& scale, const vec3f& rotationDegrees, Scene& scene );

public:

	void	Update( FlowScene* scene, const float dt );
	void	ApplyCubePressForces( const float dt, SpatialGrid<Snake*>* snakeGrid );
	void	ApplyAttachBurstPress( const vec2f& origin, const int32_t gridRadius, const float kick );
	void	SpawnBorder( const hdl_t boxModelHdl, const float tileSize, Scene& scene );
	void	SpawnCubeField( const hdl_t boxModelHdl, Scene& scene );
};


class Minimap
{
private:
	static constexpr float			ViewportIndicatorThickness = 1.5f;
	Camera							m_minimapCamera;

	Entity* m_viewportIndicatorBars[ 4 ] = { nullptr, nullptr, nullptr, nullptr };

public:
	void			Spawn( const hdl_t boxModelHdl, const float tileSize, Scene& scene );
	void			UpdateMinimap( const vec4f& cameraOrigin, const float cameraZoomHeight, const float maxCameraZoomHeight, const float tileSize );
	const Camera*	GetCamera() const { return &m_minimapCamera; }
};

// For gameplay effects
class EffectsManager
{
private:
	ParticleSystem					m_pingParticleSystem;

	static const int32_t			AttachBurstCount			= 32;		// Sprites per burst
	static const int32_t			AttachBurstMaxConcurrent	= 128;		// Caps unique bursts
	static constexpr float			AttachBurstSpeedMin			= 25.0f;	// Randomized per particle
	static constexpr float			AttachBurstSpeedMax			= 50.0f;	// Randomized per particle
	static constexpr float			AttachBurstDrag				= 5.0f;
	static constexpr float			AttachBurstHeight			= 1.0f;
	static constexpr float			AttachBurstDuration			= 0.7f;		// Seconds visible after triggering
	static constexpr float			AttachBurstFadeStartLife	= 0.1f;		// Age at which alpha starts fading toward 0

	static const int32_t			AttachBurstPressGridRadius	= 4;
	static constexpr float			AttachBurstPressKick		= 8000.0f;	// Instant downward velocity kick at the burst's center, falling off toward the edge

	struct AttachBurstParticle
	{
		Entity* entity = nullptr;
		Particle* particle = nullptr;
	};

	struct AttachBurst
	{
		ParticleSystem		particleSystem{ AttachBurstCount };
		AttachBurstParticle	particles[ AttachBurstCount ];
		float				timer = AttachBurstDuration;
	};
	std::vector<AttachBurst>		m_attachBursts;
	hdl_t							m_attachBurstQuadModelHdl;

public:
	AttachBurst& AcquireAttachBurst( Scene& scene );

	void	SpawnAttachBurst( const hdl_t quadModelHdl );
	void	TriggerAttachBurst( const vec2f& origin, Scene& scene, FlowBoard& board );
	void	Update( const float dt, Scene& scene );

	inline  ParticleSystem& GetPingParticleSystem()
	{
		return m_pingParticleSystem;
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
	static const bool				EnablePlayerControl = false;
	static constexpr float			TileSize			= 1.0f;
	static const int32_t			SnakeSegmentCount	= 2000;

	// Particle physics
	static constexpr float			Epsilon				= 0.0001f;
	static constexpr float			Acceleration		= 300.0f;
	static constexpr float			LinearDrag			= 4.0f;
	static constexpr float			SpringStiffness		= 7000.0f;
	static constexpr float			SpringDamping		= 40.0f;
	static constexpr float			CollisionStiffness	= 300.0f;
	static constexpr float			CollisionDamping	= 35.0f;
	static constexpr int32_t		PhysicsSteps		= 8;
	static constexpr float			ExplosionSpeed		= 30.0f;
	static constexpr float			ExplodingDuration	= 3.0f;

	// Game State
	ParticleSystem					m_snakeParticleSystem;
	Snake							m_snakePool[ SnakeSegmentCount ];
	SpatialGrid<Snake*>				m_snakeGrid;
	gameState_t						m_gameState			= GAME_STATE_PENDING;
	vec2f							m_keyboardMovementDelta	= vec2f( 0.0f, 0.0f );
	float							m_explodingTimer	= 0.0f;
	Snake*							m_playerSnake		= nullptr;
	int32_t							m_chainCount		= SnakeSegmentCount;

	// Camera
	static constexpr float			CameraPanSpeed		= 60.0f;
	static constexpr float			CameraZoomHeights[ CAMERA_ZOOM_LEVEL_COUNT ] = { 10.0f, 20.0f, 80.0f, 140.0f };
	CameraZoomLevel_t				m_cameraZoomLevel	= CAMERA_ZOOM_MEDIUM;

	FlowBoard						m_board;
	EffectsManager					m_effectsManager;
	Minimap							m_miniMap;

	// Implicit-euler isn't stable at large steps, this is used to take sub-frame delta steps
	inline float GetPhysicsStepDeltaTime( const float dt ) const
	{
		constexpr float MaxPhysicsDt = ( 1.0f / 20.0f );

		const float clampedDt = Min( dt, MaxPhysicsDt );
		const float subDt = ( clampedDt / static_cast<float>( PhysicsSteps ) );

		return subDt;
	}

	void	ResetGame();
	void	SpawnSnakes( const hdl_t sphereModelHdl, const hdl_t minimapRectModelHdl, const hdl_t pingModelHdl, ParticleSystem& pingParticleSystem );
	void	SyncSubcomponents( Snake& snake, const float dt, const Camera& camera );
	void	ReadKeyboard();
	void	UpdateCamera( const float dt );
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

	SpatialGrid<Snake*>* GetSnakeGrid() { return &m_snakeGrid; }

	const Camera* MinimapCamera() const override { return m_miniMap.GetCamera(); }
};
