#pragma once

#include "../../src/globals/common.h"
#include "../../src/globals/render_util.h"
#include "../../src/app/window.h"
#include "../../src/app/input.h"
#include "../../src/scene/entity.h"
#include "../../src/scene/sceneBase.h"
#include "../../src/asset_types/model.h"
#include <GfxCore/math/samplerGen.h>
#include <vector>

class ParticleEntity;


enum snakeControlMode_t
{
	SNAKE_CONTROL_MODE_NONE		= 0,
	SNAKE_CONTROL_MODE_KEYBOARD	= 1,
	SNAKE_CONTROL_MODE_FOLLOW	= 2,
	SNAKE_CONTROL_MODE_HUNT		= 3,
};


class SnakeSegment : public Entity
{
public:
	snakeControlMode_t	controlMode = SNAKE_CONTROL_MODE_NONE;

	SnakeSegment*		next = nullptr;
	SnakeSegment*		prev = nullptr;
	Entity*				inner = nullptr;
	bool				active = false;

	vec2f				velocity = vec2f( 0.0f, 0.0f );

	// Updated each frame by FindClosestSnakes(). nullptr means no other snake exists yet.
	SnakeSegment*		closestSnake = nullptr;
};


class FlowScene : public Scene
{
private:
	static const int32_t			GridWidth = 200;	// Needs room for ~1000 snakes eventually
	static const int32_t			GridHeight = 200;
	static const int32_t			SnakeSegmentCount = 1000;	// One shared pool — the player is just segment 0
	static constexpr float			TileSize = 1.0f;
	static constexpr float			MoveSpeed = 5.0f;
	static constexpr float			Acceleration = 20.0f;
	static constexpr float			Damping = 15.0f;
	static constexpr int32_t		SelfCollisionSkip = 3;

	vec2f							m_keyboardMovementDelta = vec2f( 0.0f, 0.0f );

	bool							m_gameStarted = false;

	SnakeSegment					m_snakePool[ SnakeSegmentCount ];
	SnakeSegment*					playerHead = nullptr;

	ParticleEntity*					particleEntity = nullptr;

	void	ResetGame();
	void	SyncEntities();
	void	SetKeyboardMovementDelta();
	void	UpdateKeyboardSnake( SnakeSegment& snake, const float dt );
	void	SpawnSnakes( const hdl_t sphereModelHdl );
	void	FindClosestSnakes();
	void	UpdateHuntingSnakes( const float dt );
	void	UpdateHuntingSnake( SnakeSegment& snake, const float dt );

public:
	FlowScene() : Scene() {}

	void Init() override;
	void Update() override;
};
