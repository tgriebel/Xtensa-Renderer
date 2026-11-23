#pragma once

#include "../../src/globals/common.h"
#include "../../src/globals/render_util.h"
#include "../../src/app/window.h"
#include "../../src/app/input.h"
#include "../../src/scene/entity.h"
#include "../../src/scene/sceneBase.h"
#include "../../src/asset_types/model.h"
#include <GfxCore/math/samplerGen.h>
#include <deque>
#include <vector>

class SnakeSegment;

class FlowScene : public Scene
{
private:
	static const int32_t		GridWidth = 15;
	static const int32_t		GridHeight = 15;
	static const int32_t		MaxSegments = 5;
	static constexpr float		TileSize = 1.0f;
	static constexpr float		MoveSpeed = 5.0f;			// Max speed — velocity is clamped to this, not snapped to it
	static constexpr float		Acceleration = 20.0f;		// Units/sec^2 applied while a direction is held
	static constexpr float		Damping = 15.0f;			// Units/sec^2 of deceleration applied while no direction is held
	static constexpr float		SegmentSpacing = 0.45f;
	static constexpr float		CollisionRadius = 0.35f;
	static constexpr int32_t	SelfCollisionSkip = 3;

	std::deque< vec2f >		trail;
	vec2f					headPos = vec2f( 0.0f, 0.0f );	// Continuous grid-unit position, not tile-snapped
	vec2f					velocity = vec2f( 0.0f, 0.0f);	// Grid units/sec, built up by acceleration rather than set directly
	float					trailAccumulator = 0.0f;		// Distance travelled since the last trail sample
	int32_t					segmentCount = 0;				// How many trailing points are active body segments

	vec2f					foodPos = vec2f( 0.0f, 0.0f );
	bool					gameStarted = false;	// Waits for the first direction key before moving
	bool					gameOver = false;
	uint32_t				score = 0;

	Entity*						headEntity = nullptr;
	Entity*						headInnerEntity = nullptr;		// Non-refractive glowing core, nested inside headEntity
	Entity*						foodEntity = nullptr;
	Entity*						foodInnerEntity = nullptr;		// Non-refractive glowing core, nested inside foodEntity

	std::vector< SnakeSegment* >	segmentPool;		// Owns the nodes; size MaxSegments - 1
	SnakeSegment*					bodySegmentHead = nullptr;
	SnakeSegment*					bodySegmentTail = nullptr;

	UniformSamplerGen			foodSampler; // Range set once in Init(), reused for every SpawnFood() call

	vec2f	SegmentPos( const int32_t segmentIndex ) const; // 0 = first segment behind the head
	void	TrimTrail();
	void	SpawnFood();
	void	ResetGame();
	void	SyncEntities();

public:
	FlowScene() : Scene() {}

	void Init() override;
	void Update() override;
};
