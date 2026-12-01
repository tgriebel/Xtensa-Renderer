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

inline mat4x4f ComputeBillboardOrientation( const vec3f& cameraPos, const vec3f& entityPos )
{
	const vec3f worldUp = vec3f( 0.0f, 0.0f, 1.0f );

	vec3f toCamera = cameraPos - entityPos;
	const float toCameraLen = toCamera.Length();
	toCamera = ( toCameraLen > 0.0001f ) ? ( toCamera * ( 1.0f / toCameraLen ) ) : vec3f( 0.0f, 0.0f, 1.0f );

	vec3f right = Cross( worldUp, toCamera );
	const float rightLen = right.Length();
	right = ( rightLen > 0.0001f ) ? ( right * ( 1.0f / rightLen ) ) : vec3f( 1.0f, 0.0f, 0.0f );

	const vec3f up = Cross( toCamera, right );

	return CreateMatrix4x4(
		vec4f( right, 0.0f ),
		vec4f( up, 0.0f ),
		vec4f( toCamera, 0.0f ),
		vec4f( 0.0f, 0.0f, 0.0f, 1.0f ) );
}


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
	float					frameInterval	= 0.1f; // Seconds per frame
	float					frameTimer		= 0.0f;
	size_t					frameIndex		= 0;

	// Feature flag -- when set, size interpolates from scaleMinSize up to scaleMaxSize over
	// scaleDuration seconds, then hard-resets back to scaleMinSize (sawtooth, not ping-pong).
	bool					scaleOverTime	= false;
	float					scaleMinSize	= 1.0f;
	float					scaleMaxSize	= 1.0f;
	float					scaleDuration	= 1.0f; // Seconds to go from scaleMinSize to scaleMaxSize
	float					scaleTimer		= 0.0f;

	// Returns true if the frame (and so materialHdl) actually advanced -- callers use this to tell
	// whether a full recommit is needed or a cheap matrix-only update still suffices.
	bool TickAnimations( const float dt )
	{
		if( frameMaterials.empty() )
		{
			return false;
		}

		const size_t startIndex = frameIndex;

		frameTimer += dt;
		while( frameTimer >= frameInterval )
		{
			frameTimer -= frameInterval;
			frameIndex = ( frameIndex + 1 ) % frameMaterials.size();
			materialHdl = frameMaterials[ frameIndex ];
		}

		return ( frameIndex != startIndex );
	}

	// Size-only -- just the entity's scale (part of the model matrix), so the cheap per-frame instance
	// update already covers it. No commit-list push needed, unlike TickAnimations().
	void TickScale( const float dt )
	{
		if( !scaleOverTime )
		{
			return;
		}

		scaleTimer += dt;
		if( scaleTimer >= scaleDuration )
		{
			scaleTimer = 0.0f; // Hard reset back to scaleMinSize once scaleMaxSize is hit
		}

		const float t = ( scaleDuration > 0.0f ) ? ( scaleTimer / scaleDuration ) : 0.0f;
		const float size = Lerp( scaleMinSize, scaleMaxSize, t );
		SetScale( vec3f( size ) );
	}
};


class Snake : public Entity
{
public:
	static constexpr float Radius				= 0.4f;		// For collision, assumes spherical bounds
	static constexpr float MinimapRectZ			= Radius;

	static constexpr float MinimapRectSize		= 2.0f * Radius;
	static constexpr float MinimapTailRectScale	= 3.0f;

	static constexpr float PingHeightOffset = 1.0f;

	Snake*				tail		= nullptr;	// Snake following this segment (if attached)
	Snake*				lead		= nullptr;	// Snake pulling this segment (if attached)
	Entity*				inner		= nullptr;	// Snake core graphic
	Entity*				minimapRect	= nullptr;	// Minimap-only stand-in for inner/this
	Sprite*				pingEffect	= nullptr;	// Shown only while tail == nullptr
	Particle*			particle	= nullptr;	// Drives motion

	snakeControlMode_t	controlMode = SNAKE_CONTROL_MODE_NONE;

	Snake*				closestSnake = nullptr;

	int32_t				chainId = -1;

	void SyncSubcomponents( const float dt, const Camera& camera, Scene& scene )
	{
		static const hdl_t minimapRectMaterial = MaterialLib().RetrieveHdl( "MinimapSnakeRect" );
		static const hdl_t minimapTailMaterial = MaterialLib().RetrieveHdl( "MinimapSnakeTailRect" );

		const vec3f origin = GetOrigin();
		const vec2f pos = particle->GetPosition();
		SetOrigin( vec3f( pos.x, pos.y, origin.z ) );

		ClearFlag( ENT_FLAG_NO_DRAW );
		inner->ClearFlag( ENT_FLAG_NO_DRAW );
		inner->SetOrigin( GetOrigin() );

		// Position-only -- FlowScene::Update()'s catch-all pass already puts every entity on
		// updateList each frame, so nothing needs pushing here unless it needs a full recommit.
		const bool isTail = ( tail == nullptr );

		minimapRect->ClearFlag( ENT_FLAG_NO_DRAW );
		minimapRect->SetOrigin( vec3f( pos.x, pos.y, MinimapRectZ ) );
		const hdl_t newMinimapMaterial = isTail ? minimapTailMaterial : minimapRectMaterial;
		const bool minimapMaterialChanged = ( minimapRect->materialHdl != newMinimapMaterial );
		minimapRect->materialHdl = newMinimapMaterial;
		minimapRect->alpha = 1.0f;
		minimapRect->SetScale( vec3f( isTail ? ( MinimapRectSize * MinimapTailRectScale ) : MinimapRectSize ) );

		// Only the rare tail-handoff actually changes the material (drawSurf_t) -- everything else
		// here is just position/scale/alpha, which the catch-all update pass already covers.
		if ( minimapMaterialChanged ) {
			scene.commitList.push_back( minimapRect );
		}

		if ( isTail )
		{
			const bool wasHidden = pingEffect->HasFlag( ENT_FLAG_NO_DRAW );
			pingEffect->ClearFlag( ENT_FLAG_NO_DRAW );
			const vec3f pingOrigin = vec3f( pos.x, pos.y, origin.z + PingHeightOffset );
			pingEffect->SetOrigin( pingOrigin );
			pingEffect->SetOrientation( ComputeBillboardOrientation( vec3f( camera.GetOrigin().xyz ), pingOrigin ) );
			const bool frameChanged = pingEffect->TickAnimations( dt );
			pingEffect->TickScale( dt );

			if ( wasHidden || frameChanged ) {
				scene.commitList.push_back( pingEffect ); // Became visible and/or its material just changed
			}
		}
		else
		{
			const bool wasVisible = ( pingEffect->HasFlag( ENT_FLAG_NO_DRAW ) == false );
			pingEffect->SetFlag( ENT_FLAG_NO_DRAW );

			if ( wasVisible ) {
				scene.commitList.push_back( pingEffect ); // Just stopped being the tail -- needs to disappear
			}
		}
	}
};


class FlowBoard
{
public:
	// Cube field
	static constexpr float			CubeFieldCubeSize		= 5.0f;
	static constexpr float			CubeFieldSpacing		= CubeFieldCubeSize;
	static constexpr float			CubeFieldOscAmplitude	= 0.1f;
	static constexpr float			CubeFieldOscFrequency	= 1.5f;
	static constexpr float			CubeFieldOscWaveNumber	= 0.3f;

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

	static constexpr float			CubeFieldPressRadius	= 2.0f;		// How far from a cube's center a snake needs to be to press it down
	static constexpr float			CubeFieldPressForce		= 400.0f;	// Downward push while a snake is in range
	static constexpr float			CubeFieldPressStiffness	= 300.0f;	// Spring pulling the cube back up to its natural height
	static constexpr float			CubeFieldPressDrag		= 12.0f;	// Damping on the press motion
	static constexpr float			CubeFieldMaxPressDepth	= 2.0f;		// Clamp so cubes can't be pushed through the floor

	void	BuildCubeFieldGrid();
	void	ApplyCubePressForces( const float dt, const Snake* snakePool, const int32_t snakeCount );
	void	SpawnCubeField( const hdl_t boxModelHdl, Scene& scene, ParticleSystem& cubeParticleSystem );
	void	UpdateCubeField( Scene& scene );

	// Occilate cube to create a bouncing movement
	static float CubeFieldTopZ( const float t, const float phase )
	{
		return -CubeFieldOscAmplitude * ( 1.0f - std::sin( ( t * CubeFieldOscFrequency ) + phase ) );
	}

	// Border
	void	AddBorderBox( const hdl_t boxModelHdl, const vec3f& origin, const vec3f& scale, const vec3f& rotationDegrees, Scene& scene );
	void	SpawnBorder( const hdl_t boxModelHdl, const float tileSize, Scene& scene );
};


class Minimap
{
public:
	static constexpr float			ViewportIndicatorThickness = 1.5f;
	Camera							m_minimapCamera;

	Entity* m_viewportIndicatorBars[ 4 ] = { nullptr, nullptr, nullptr, nullptr };
};

// For gameplay effects
class EffectsManager
{
public:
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

	void	ApplyAttachBurstPress( const vec2f& origin, FlowBoard& board );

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

	AttachBurst& AcquireAttachBurst( Scene& scene );

	void	SpawnAttachBurst( const hdl_t quadModelHdl );
	void	TriggerAttachBurst( const vec2f& origin, Scene& scene, FlowBoard& board );
	void	UpdateAttachBurst( const float dt, Scene& scene );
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
	ParticleSystem					m_pingParticleSystem;
	ParticleSystem					m_cubeParticleSystem;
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

	FlowBoard						board;
	EffectsManager					effectsManager;
	Minimap							miniMap;

	// Implicit-euler isn't stable at large steps, this is used to take sub-frame delta steps
	inline float GetPhysicsStepDeltaTime( const float dt ) const
	{
		constexpr float MaxPhysicsDt = ( 1.0f / 20.0f );

		const float clampedDt = Min( dt, MaxPhysicsDt );
		const float subDt = ( clampedDt / static_cast<float>( PhysicsSteps ) );

		return subDt;
	}

	void	ResetGame();
	void	SpawnSnakes( const hdl_t sphereModelHdl, const hdl_t minimapRectModelHdl, const hdl_t pingModelHdl );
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

	const Camera* MinimapCamera() const override { return &miniMap.m_minimapCamera; }
};
