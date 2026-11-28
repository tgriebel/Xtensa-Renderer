#include "snakeScene.h"
#include "../../src/globals/assetDefs.h"

#include <string>

extern Window g_window;


class ParticleEntity : public Entity
{
public:
	std::vector< hdl_t >	frameMaterials;
	float					frameInterval = 0.1f; // Seconds per frame
	float					frameTimer = 0.0f;
	size_t					frameIndex = 0;

	void Tick( const float dt )
	{
		if ( frameMaterials.empty() ) {
			return;
		}

		frameTimer += dt;
		while ( frameTimer >= frameInterval )
		{
			frameTimer -= frameInterval;
			frameIndex = ( frameIndex + 1 ) % frameMaterials.size();
			materialHdl = frameMaterials[ frameIndex ];
		}
	}
};


void FlowScene::ResetGame()
{
	const vec2f startPos = vec2f( 0.0f, 0.0f ); // Floor is centered on the world origin
	const float segRadius = TileSize * 0.4f;

	playerHead->velocity = vec2f( 0.0f, 0.0f );
	const vec3f headWorldPos = vec3f( startPos.x, startPos.y, segRadius );
	playerHead->SetOrigin( headWorldPos );
	playerHead->inner->SetOrigin( headWorldPos );

	m_gameStarted = false;
}


void FlowScene::Init()
{
	mainCamera->SetPosition( vec3f( 0.0f, 0.0f, 140.0f ) ); // Pulled back so the full 200x200 grid is in view as more snakes are added
	mainCamera->SetAngles( vec3f( 0.0f, 0.0f, 0.0f ) );
	mainCamera->Pan( 0.5f * PI );
	mainCamera->Tilt( 0.5f * PI - Radians( 15.0f ) ); // Just off straight-down, instead of a flat top-down view

	Model unitFloor;
	CreateBoxSurface( unitFloor, "SnakeFloor", vec3f( 0.0f, 0.0f, 0.0f ), 1.0f );
	// CreateBoxSurface always UVs a unit box as [0,1] per face. The floor entity below
	// scales that unit box up to GridWidth x GridHeight world units, so scaling the UVs
	// here to match makes the (wrap-sampled) grid texture repeat once per world unit
	// instead of stretching one copy across the whole floor.
	for ( auto& vertex : unitFloor.surfs[ 0 ].vertices )
	{
		vertex.uv0.x *= static_cast<float>( GridWidth );
		vertex.uv0.y *= static_cast<float>( GridHeight );
	}
	const hdl_t unitFloorHdl = ModelLib().Add( "snakeUnitFloor", unitFloor );

	Model unitSphere;
	CreateSphereSurface( unitSphere, "Glass", vec3f( 0.0f, 0.0f, 0.0f ), 1.0f );
	const hdl_t unitSphereHdl = ModelLib().Add( "snakeUnitSphere", unitSphere );

	// Floor
	{
		Entity* floor = new Entity();
		floor->name = "snake_floor";
		CreateEntityBounds( unitFloorHdl, *floor );
		floor->materialHdl = MaterialLib().RetrieveHdl( "SnakeFloor" );
		floor->SetScale( vec3f( GridWidth * TileSize, GridHeight * TileSize, 0.1f ) );
		floor->SetOrigin( vec3f( 0.0f, 0.0f, -0.05f ) );
		entities.push_back( floor );
	}

	// Particle test entity — 1-unit quad at the stage center, cycling through the
	// circle_ VFX frames from the Kenney particle pack.
	{
		Model unitQuad;
		vec2f quadOrigin( 0.0f, 0.0f );
		vec2f quadSize( 1.0f, 1.0f );
		CreateQuadSurface2D( unitQuad, "Particle_circle_01", quadOrigin, quadSize );
		const hdl_t unitQuadHdl = ModelLib().Add( "snakeUnitParticleQuad", unitQuad );

		particleEntity = new ParticleEntity();
		particleEntity->name = "snake_particle_test";
		CreateEntityBounds( unitQuadHdl, *particleEntity );
		particleEntity->frameMaterials =
		{
			MaterialLib().RetrieveHdl( "Particle_circle_01" ),
			MaterialLib().RetrieveHdl( "Particle_circle_02" ),
			MaterialLib().RetrieveHdl( "Particle_circle_03" ),
			MaterialLib().RetrieveHdl( "Particle_circle_04" ),
			MaterialLib().RetrieveHdl( "Particle_circle_05" ),
		};
		particleEntity->materialHdl = particleEntity->frameMaterials[ 0 ];
		particleEntity->SetOrigin( vec3f( 2.0f, 0.0f, 1.0f ) ); // 2 units off center
		entities.push_back( particleEntity );
	}

	SpawnSnakes( unitSphereHdl );

	ResetGame();
	SyncEntities();
}


void FlowScene::SpawnSnakes( const hdl_t sphereModelHdl )
{
	m_snakeLocations.reserve( SnakeSegmentCount );
	m_spartiallySortedSegments.reserve( SnakeSegmentCount );

	const float segRadius = TileSize * 0.4f;

	// The floor is centered on the world origin, so the spawn range has to be too —
	// sampling [0, GridWidth) would put half the points off the edge of the grid.
	const float halfW = 0.5f * static_cast<float>( GridWidth - 1 ) * TileSize;
	const float halfH = 0.5f * static_cast<float>( GridHeight - 1 ) * TileSize;

	UniformSamplerGen placementSampler;
	placementSampler.AddRange( vec3f( -halfW, -halfH, 0.0f ), vec3f( halfW, halfH, 0.0f ) );

	// One shared pool — every segment starts out alone and unlinked, including the
	// player (segment 0). Chains only form later, via hunting snakes attaching to
	// whatever tail is nearest (FindClosestSnakes / UpdateHuntingSnake).
	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		SnakeSegment& seg = m_snakePool[ i ];
		seg.name = "snake_" + std::to_string( i );
		CreateEntityBounds( sphereModelHdl, seg );
		seg.materialHdl = MaterialLib().RetrieveHdl( "Glass" );
		seg.SetScale( vec3f( TileSize * 0.4f ) );
		entities.push_back( &seg );

		Entity* segInner = new Entity();
		segInner->name = "snake_core_" + std::to_string( i );
		CreateEntityBounds( sphereModelHdl, *segInner );
		segInner->materialHdl = MaterialLib().RetrieveHdl( "GlassCore" );
		segInner->SetScale( vec3f( TileSize * 0.4f * 0.55f ) );
		entities.push_back( segInner );
		seg.inner = segInner;

		seg.prev = nullptr;
		seg.next = nullptr;

		if ( i == 0 )
		{
			// The player — a single segment under keyboard control. ResetGame()
			// positions it at the stage center.
			seg.name = "snake_head";
			seg.controlMode = SNAKE_CONTROL_MODE_KEYBOARD;
			playerHead = &seg;
		}
		else
		{
			seg.active = true;
			seg.controlMode = SNAKE_CONTROL_MODE_HUNT; // No hunting movement until the game starts (see Update())

			const vec2f spawnPos = placementSampler.Sample2D();
			const vec3f spawnWorldPos = vec3f( spawnPos.x, spawnPos.y, segRadius );
			seg.SetOrigin( spawnWorldPos );
			seg.inner->SetOrigin( spawnWorldPos );
		}
	}
}


void FlowScene::FindClosestSnakes()
{
	m_snakeLocations.clear();
	m_spartiallySortedSegments.clear();

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		if ( m_snakePool[ i ].next == nullptr )
		{
			m_snakeLocations.push_back( m_snakePool[ i ].GetOrigin().xy );
			m_spartiallySortedSegments.push_back( &m_snakePool[ i ] );
		}
	}

	// Cells are one TileSize across, matching the floor's own grid units. The floor
	// is centered on the world origin, so the grid's min corner sits at -halfExtent.
	const vec2f gridOrigin = vec2f( -0.5f * GridWidth * TileSize, -0.5f * GridHeight * TileSize );

	SpatialGrid<SnakeSegment*> grid;
	grid.Build( m_snakeLocations, m_spartiallySortedSegments, TileSize, GridWidth, GridHeight, gridOrigin );

	// Then each snake that's still actively hunting (the front of its own chain, not
	// yet attached to anyone — the player's KEYBOARD segment never qualifies) queries
	// the grid instead of doing an O(n) linear scan.
	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		SnakeSegment& searcher = m_snakePool[ i ];

		if ( ( searcher.controlMode != SNAKE_CONTROL_MODE_HUNT ) || ( searcher.prev != nullptr ) )
		{
			searcher.closestSnake = nullptr; // Already attached to someone's tail — no longer hunting
			continue;
		}

		// The one candidate that must never be picked is the searcher's own exposed
		// tail (itself, if it has no followers yet) -- every other candidate belongs
		// to a different chain, so there's nothing else to exclude.
		SnakeSegment* ownTail = &searcher;
		while ( ownTail->next != nullptr ) {
			ownTail = ownTail->next;
		}

		auto isValid = [ ownTail ]( SnakeSegment* candidate ) { return candidate != ownTail; };

		SnakeSegment* closest = nullptr;
		float closestDistSq = 0.0f;
		searcher.closestSnake = grid.FindNearest( searcher.GetOrigin().xy, isValid, closest, closestDistSq ) ? closest : nullptr;
	}
}


void FlowScene::UpdateHuntingSnakes( const float dt )
{
	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		SnakeSegment& snake = m_snakePool[ i ];
		if ( ( snake.controlMode == SNAKE_CONTROL_MODE_HUNT ) && ( snake.prev == nullptr ) ) {
			UpdateHuntingSnake( snake, dt );
		}
	}
}


void FlowScene::UpdateHuntingSnake( SnakeSegment& snake, const float dt )
{
	const float segRadius = TileSize * 0.4f;
	const float touchDistance = 2.0f * segRadius;

	SnakeSegment* target = snake.closestSnake;

	// A cached target can go stale within this same frame: someone else may have
	// already claimed it (target->next != nullptr), or — the subtler case — it may
	// have just attached to US a moment ago in this same pass. That happens when two
	// snakes are mutual nearest neighbors: both cache each other as closestSnake, and
	// whichever is processed first attaches, setting target->prev = &snake. If the
	// second one then also attached, it'd form a 2-node cycle (snake->prev == target,
	// target->prev == snake) with no chain root, so it'd be invisible to both the
	// chase pass and future hunts — permanently frozen. Walking target's own prev
	// chain back to `snake` catches that case too.
	bool targetValid = ( target != nullptr ) && ( target->next == nullptr );
	if ( targetValid )
	{
		for ( const SnakeSegment* node = target; node != nullptr; node = node->prev )
		{
			if ( node == &snake )
			{
				targetValid = false;
				break;
			}
		}
	}

	// No valid target this frame — coast to a stop. FindClosestSnakes re-evaluates
	// the real topology at the end of the frame, so a stale pick here is self-correcting.
	if ( !targetValid )
	{
		const float speed = snake.velocity.Length();
		snake.velocity = ( speed > 0.0001f )
			? ( snake.velocity * ( Max( 0.0f, speed - ( Damping * dt ) ) / speed ) )
			: vec2f( 0.0f, 0.0f );
	}
	else
	{
		const vec2f snakePos = snake.GetOrigin().xy;
		const vec2f targetPos = target->GetOrigin().xy;
		const vec2f toTarget = targetPos - snakePos;
		const float dist = toTarget.Length();

		if ( dist <= touchDistance )
		{
			// Contact — attach to the target's tail. SyncEntities picks this chain up
			// from here on, since it now has a prev and is reachable from a chain root.
			snake.prev = target;
			target->next = &snake;
			snake.controlMode = SNAKE_CONTROL_MODE_FOLLOW;
			snake.velocity = vec2f( 0.0f, 0.0f );
			return;
		}

		const vec2f inputDir = Normalize( toTarget );
		vec2f velocity = snake.velocity + ( inputDir * ( Acceleration * dt ) );
		const float speed = velocity.Length();
		if ( speed > MoveSpeed ) {
			velocity = velocity * ( MoveSpeed / speed );
		}
		snake.velocity = velocity;
	}

	const vec3f origin = snake.GetOrigin();
	const vec2f newPos = vec2f( origin.x, origin.y ) + ( snake.velocity * dt );
	const vec3f newWorldPos = vec3f( newPos.x, newPos.y, origin.z );

	snake.SetOrigin( newWorldPos );
	snake.inner->SetOrigin( newWorldPos );
}


void FlowScene::SyncEntities()
{
	const float segRadius = TileSize * 0.4f;
	const float hoverHeight = segRadius;
	const float touchDistance = 2.0f * segRadius; // Two touching spheres of equal radius

	// Chase pass: walk each chain from its root (prev == nullptr) forward through
	// `next`, so a follower is always processed right after the leader it reads —
	// regardless of pool-array order. That matters now that field snakes can attach
	// to each other at runtime in any order, unlike the player's chain, which happens
	// to already be laid out in chain order.
	auto chaseChain = [ & ]( SnakeSegment* root )
	{
		for ( SnakeSegment* snake = root->next; snake != nullptr; snake = snake->next )
		{
			const vec2f leaderPos = snake->prev->GetOrigin().xy;

			const vec3f oldOrigin = snake->GetOrigin();
			vec2f toOld = vec2f( oldOrigin.x, oldOrigin.y ) - leaderPos;
			float dist = toOld.Length();
			if ( dist < 0.0001f )
			{
				toOld = vec2f( 1.0f, 0.0f ); // Degenerate (freshly activated segment) — pick an arbitrary trailing direction
				dist = 1.0f;
			}

			const vec2f segPos = leaderPos + ( toOld * ( touchDistance / dist ) );
			const vec3f segWorldPos = vec3f( segPos.x, segPos.y, hoverHeight );

			snake->ClearFlag( ENT_FLAG_NO_DRAW );
			snake->SetOrigin( segWorldPos );
			snake->inner->ClearFlag( ENT_FLAG_NO_DRAW );
			snake->inner->SetOrigin( segWorldPos );
		}
	};

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		if ( m_snakePool[ i ].prev == nullptr ) {
			chaseChain( &m_snakePool[ i ] );
		}
	}
}


void FlowScene::SetKeyboardMovementDelta()
{
	m_keyboardMovementDelta = vec2f( 0.0f, 0.0f );

	if( g_window.input.IsKeyPressed( KEY_UP_ARROW ) || g_window.input.IsKeyPressed( KEY_W ) )
	{
		m_keyboardMovementDelta.y += 1.0f;
	}
	else if( g_window.input.IsKeyPressed( KEY_DOWN_ARROW ) || g_window.input.IsKeyPressed( KEY_S ) )
	{
		m_keyboardMovementDelta.y -= 1.0f;
	}

	if( g_window.input.IsKeyPressed( KEY_LEFT_ARROW ) || g_window.input.IsKeyPressed( KEY_A ) )
	{
		m_keyboardMovementDelta.x -= 1.0f;
	}
	else if( g_window.input.IsKeyPressed( KEY_RIGHT_ARROW ) || g_window.input.IsKeyPressed( KEY_D ) )
	{
		m_keyboardMovementDelta.x += 1.0f;
	}
}


void FlowScene::UpdateKeyboardSnake( SnakeSegment& snake, const float dt )
{
	vec2f velocity = snake.velocity;

	if ( ( m_keyboardMovementDelta.x != 0.0f ) || ( m_keyboardMovementDelta.y != 0.0f ) )
	{
		const vec2f inputDir = Normalize( m_keyboardMovementDelta );
		velocity = velocity + ( inputDir * ( Acceleration * dt ) );
	}
	else
	{
		const float speed = velocity.Length();
		if ( speed > 0.0001f ) {
			velocity = velocity * ( Max( 0.0f, speed - ( Damping * dt ) ) / speed );
		}
		else {
			velocity = vec2f( 0.0f, 0.0f );
		}
	}

	const float speed = velocity.Length();
	if ( speed > MoveSpeed ) {
		velocity = velocity * ( MoveSpeed / speed );
	}

	snake.velocity = velocity;

	const vec3f origin = snake.GetOrigin();
	const vec2f newPos = vec2f( origin.x, origin.y ) + ( velocity * dt );
	const vec3f newWorldPos = vec3f( newPos.x, newPos.y, origin.z );

	snake.SetOrigin( newWorldPos );
	snake.inner->SetOrigin( newWorldPos );

	if ( lights.size() > 1 )
	{
		lights[ 1 ].pos = vec4f( newWorldPos.x, newWorldPos.y, newWorldPos.z, 0.0f );
	}
}


void FlowScene::Update()
{
	const float dt = DeltaTime();

	if ( g_window.input.IsKeyPressed( KEY_SPACE ) ) {
		m_gameStarted = true;
	}

	if( m_gameStarted )
	{
		SetKeyboardMovementDelta();

		UpdateKeyboardSnake( *playerHead, dt );
		UpdateHuntingSnakes( dt );

		particleEntity->Tick( dt );

		SyncEntities();

		FindClosestSnakes();
	}
}
