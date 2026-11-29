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
	Particle*			particle = nullptr;

	snakeControlMode_t	controlMode = SNAKE_CONTROL_MODE_NONE;

	Snake*				next = nullptr;
	Snake*				prev = nullptr;
	Entity*				inner = nullptr;
	bool				active = false;

	Snake*				closestSnake = nullptr;

	// Fixed per-segment trait assigned once at spawn (see SpawnSnakes) -- scales
	// hunting speed so each snake has its own consistent pace rather than
	// flickering to a new random speed every frame.
	float				speedJitter = 1.0f;
};


class FlowScene : public Scene
{
private:
	static const int32_t			GridWidth			= 200;
	static const int32_t			GridHeight			= 200;
	static constexpr float			TileSize			= 1.0f;
	static const int32_t			SnakeSegmentCount	= 40;

	// Particle physics
	static constexpr float			Acceleration		= 300.0f;
	static constexpr float			LinearDrag			= 2.0f;
	static constexpr int32_t		SelfCollisionSkip	= 2; // Segments within this many chain-links of each other never collide -- lets a snake curl without its own neighbors fighting it
	static constexpr float			SpringStiffness		= 3000.0f;
	static constexpr float			SpringDamping		= 40.0f;
	static constexpr float			CollisionStiffness	= 300.0f;
	static constexpr float			CollisionDamping	= 35.0f; // ~critical damping for CollisionStiffness
	static constexpr int32_t		PhysicsSubsteps		= 8;
	static constexpr float			MaxPhysicsDt		= 1.0f / 20.0f; // Clamp before substepping, so one bad frame (eg. a hitch) can't still blow things up
	static constexpr float			ExplosionSpeed		= 30.0f; // Outward speed given to every segment when the snake completes
	static constexpr float			ExplodingDuration	= 1.5f; // How long GAME_STATE_EXPLODING runs before falling back to pending
	static constexpr float			MovementJitterMin	= 0.8f; // Random per-substep scale on a hunting snake's desired speed, so movement doesn't look perfectly mechanical
	static constexpr float			MovementJitterMax	= 1.2f;

	// Keyboard now pans the camera rather than the player snake (see UpdateCameraPan) --
	// translation only, restricted to the X/Y field plane. No rotate/tilt/zoom/fly.
	static constexpr float			CameraPanSpeed		= 60.0f;

	// Fixed-step mouse wheel zoom: 3 discrete camera heights, nearest to farthest.
	// The farthest (140, the camera's own previous default height) comfortably frames
	// the whole field at this fixed pan/tilt angle.
	static const int32_t			CameraZoomLevelCount = 4;
	static constexpr float			CameraZoomHeights[ CameraZoomLevelCount ] = { 10.0f, 20.0f, 80.0f, 140.0f };

	// Rectangle on the minimap (4 separate bar entities: N/S/E/W) showing the main
	// camera's current footprint on the field. Sized as a fraction of the camera's
	// zoom height, scaled so the farthest zoom level's rectangle matches the whole
	// field (consistent with CameraZoomHeights' farthest level framing the field).
	static constexpr float			ViewportIndicatorThickness = 1.5f;

	vec2f							m_keyboardMovementDelta = vec2f( 0.0f, 0.0f );

	gameState_t						m_gameState = GAME_STATE_PENDING;
	float							m_explodingTimer = 0.0f;

	int32_t							m_cameraZoomLevel = 1; // Index into CameraZoomHeights; 0 == nearest. Starts at 1 (height 20) to match Init()'s initial camera height.

	Snake							m_snakePool[ SnakeSegmentCount ];
	Snake*							playerHead = nullptr;

	Sprite*							particleEntity = nullptr;

	Camera							minimapCamera;
	Entity*							viewportIndicatorBars[ 4 ] = { nullptr, nullptr, nullptr, nullptr }; // N, S, E, W

	void	ResetGame();
	void	SpawnSnakes( const hdl_t sphereModelHdl );
	void	AddBorderBox( const hdl_t boxModelHdl, const vec3f& origin, const vec3f& scale, const vec3f& rotationDegrees );
	void	SetKeyboardMovementDelta();
	void	UpdateCameraPan( const float dt );
	void	UpdateCameraZoom();
	void	UpdateViewportIndicator();
	void	FindClosestSnakes();
	void	UpdateHuntingAttachments();
	void	ApplyKeyboardForce( Snake& snake );
	void	ApplyHuntingForces();
	void	ApplySpringForces();
	void	ApplyCollisionForces();
	void	ApplyDrag();
	void	IntegrateParticles( const float dt );
	void	SyncVisuals();
	bool	IsChainComplete() const;
	void	ExplodeSnake();

	// One function per overarching game state -- see gameState_t.
	void	UpdatePending();
	void	UpdatePlaying( const float dt );
	void	UpdateExploding( const float dt );

public:
	FlowScene() : Scene() {}

	void Init() override;
	void Update() override;

	const Camera* MinimapCamera() const override { return &minimapCamera; }
};
