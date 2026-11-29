#include "snakeScene.h"
#include "../../src/globals/assetDefs.h"

#include <string>
#include <cmath>

extern Window g_window;


static Snake* ResolveHuntTarget( Snake& snake )
{
	Snake* target = snake.closestSnake;
	if ( ( target == nullptr ) || ( target->next != nullptr ) ) {
		return nullptr;
	}

	for ( const Snake* node = target; node != nullptr; node = node->prev )
	{
		if ( node == &snake ) {
			return nullptr;
		}
	}

	return target;
}


// True if `b` is within `maxHops` chain-links of `a` (either direction). Direct
// neighbors (prev/next) are 1 hop away.
static bool WithinChainDistance( const Snake& a, const Snake& b, const int32_t maxHops )
{
	const Snake* fwd = a.next;
	const Snake* back = a.prev;
	for ( int32_t hop = 1; hop <= maxHops; ++hop )
	{
		if ( ( fwd == &b ) || ( back == &b ) ) {
			return true;
		}
		if ( fwd != nullptr ) { fwd = fwd->next; }
		if ( back != nullptr ) { back = back->prev; }
	}
	return false;
}


void FlowScene::ResetGame()
{
	const vec2f startPos = vec2f( 0.0f, 0.0f ); // Floor is centered on the world origin
	const float segRadius = TileSize * 0.4f;

	playerHead->particle->position = startPos;
	playerHead->particle->velocity = vec2f( 0.0f, 0.0f );
	playerHead->particle->acceleration = vec2f( 0.0f, 0.0f );
	const vec3f headWorldPos = vec3f( startPos.x, startPos.y, segRadius );
	playerHead->SetOrigin( headWorldPos );
	playerHead->inner->SetOrigin( headWorldPos );

	m_gameState = GAME_STATE_PENDING;
}


void FlowScene::AddBorderBox( const hdl_t boxModelHdl, const vec3f& origin, const vec3f& scale, const vec3f& rotationDegrees )
{
	Entity* box = new Entity();
	box->name = "snake_border";
	CreateEntityBounds( boxModelHdl, *box );
	box->materialHdl = MaterialLib().RetrieveHdl( "Border" );
	box->SetScale( scale );
	box->SetRotation( rotationDegrees );
	box->SetOrigin( origin );
	entities.push_back( box );
}


void FlowScene::Init()
{
	mainCamera->SetPosition( vec3f( 0.0f, 0.0f, 20.0f ) );
	mainCamera->SetAngles( vec3f( 0.0f, 0.0f, 0.0f ) );
	mainCamera->Pan( 0.5f * PI );
	mainCamera->Tilt( 0.5f * PI - Radians( 15.0f ) );

	// Straight top-down view framing the whole grid, for the picture-in-picture minimap
	{
		const float halfExtent = 0.5f * static_cast<float>( GridWidth ) * TileSize;
		const float minimapHeight = halfExtent * 1.1f; // Small margin so the border isn't clipped at the frame edge

		minimapCamera.SetPosition( vec3f( 0.0f, 0.0f, minimapHeight ) );
		minimapCamera.SetAngles( vec3f( 0.0f, 0.0f, 0.0f ) );
		minimapCamera.Pan( 0.5f * PI ); // Match mainCamera's yaw so the minimap's up/forward lines up with the main view
		minimapCamera.Tilt( 0.5f * PI );
		minimapCamera.SetClip( 1.0f, minimapHeight * 2.0f );
	}

	Model unitFloor;
	CreateBoxSurface( unitFloor, "SnakeFloor", vec3f( 0.0f, 0.0f, 0.0f ), 1.0f );

	// Repeats grid texture
	for ( auto& vertex : unitFloor.surfs[ 0 ].vertices )
	{
		vertex.uv0.x *= static_cast<float>( GridWidth );
		vertex.uv0.y *= static_cast<float>( GridHeight );
	}
	const hdl_t unitFloorHdl = ModelLib().Add( "snakeUnitFloor", unitFloor );

	Model unitSphere;
	CreateSphereSurface( unitSphere, "Glass", vec3f( 0.0f, 0.0f, 0.0f ), 1.0f );
	const hdl_t unitSphereHdl = ModelLib().Add( "snakeUnitSphere", unitSphere );

	Model unitBox;
	CreateBoxSurface( unitBox, "Border", vec3f( 0.0f, 0.0f, 0.0f ), 1.0f );
	const hdl_t unitBoxHdl = ModelLib().Add( "snakeUnitBorderBox", unitBox );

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

	// Border
	{
		constexpr float BorderRampWidth = 3.0f;
		constexpr float BorderTrimWidth = 500.0f;
		constexpr float BorderHeight = 3.0f;
		constexpr float BorderThickness = 0.3f;
		constexpr float BorderBaseZ = -0.1f;

		const float innerHalfW = 0.5f * GridWidth * TileSize;	// Grid edge -- where the ramp starts
		const float innerHalfH = 0.5f * GridHeight * TileSize;
		const float outerMargin = BorderRampWidth + BorderTrimWidth;

		const float theta = Degrees( std::atan2( BorderHeight, BorderRampWidth ) );
		const float slopeLength = std::sqrt( ( BorderRampWidth * BorderRampWidth ) + ( BorderHeight * BorderHeight ) );

		const float alongLengthNS = ( GridWidth * TileSize ) + ( 2.0f * outerMargin );
		const float alongLengthEW = ( GridHeight * TileSize ) + ( 2.0f * outerMargin );

		AddBorderBox( unitBoxHdl,
			vec3f( 0.0f, innerHalfH + ( 0.5f * BorderRampWidth ), 0.5f * BorderHeight ),
			vec3f( alongLengthNS, slopeLength, BorderThickness ),
			vec3f( theta, 0.0f, 0.0f ) ); // North

		AddBorderBox( unitBoxHdl,
			vec3f( 0.0f, -( innerHalfH + ( 0.5f * BorderRampWidth ) ), 0.5f * BorderHeight ),
			vec3f( alongLengthNS, slopeLength, BorderThickness ),
			vec3f( 180.0f - theta, 0.0f, 0.0f ) ); // South

		AddBorderBox( unitBoxHdl,
			vec3f( innerHalfW + ( 0.5f * BorderRampWidth ), 0.0f, 0.5f * BorderHeight ),
			vec3f( slopeLength, alongLengthEW, BorderThickness ),
			vec3f( 0.0f, -theta, 0.0f ) ); // East

		AddBorderBox( unitBoxHdl,
			vec3f( -( innerHalfW + ( 0.5f * BorderRampWidth ) ), 0.0f, 0.5f * BorderHeight ),
			vec3f( slopeLength, alongLengthEW, BorderThickness ),
			vec3f( 0.0f, 180.0f + theta, 0.0f ) ); // West

		const float trimOffsetNS = innerHalfH + BorderRampWidth + ( 0.5f * BorderTrimWidth );
		const float trimOffsetEW = innerHalfW + BorderRampWidth + ( 0.5f * BorderTrimWidth );
		const float trimZ = BorderHeight - ( 0.5f * BorderThickness );

		AddBorderBox( unitBoxHdl, vec3f( 0.0f, trimOffsetNS, trimZ ), vec3f( alongLengthNS, BorderTrimWidth, BorderThickness ), vec3f( 0.0f ) ); // North
		AddBorderBox( unitBoxHdl, vec3f( 0.0f, -trimOffsetNS, trimZ ), vec3f( alongLengthNS, BorderTrimWidth, BorderThickness ), vec3f( 0.0f ) ); // South
		AddBorderBox( unitBoxHdl, vec3f( trimOffsetEW, 0.0f, trimZ ), vec3f( BorderTrimWidth, alongLengthEW, BorderThickness ), vec3f( 0.0f ) ); // East
		AddBorderBox( unitBoxHdl, vec3f( -trimOffsetEW, 0.0f, trimZ ), vec3f( BorderTrimWidth, alongLengthEW, BorderThickness ), vec3f( 0.0f ) ); // West

		const float outerOffsetNS = innerHalfH + outerMargin;
		const float outerOffsetEW = innerHalfW + outerMargin;
		const float wallHeight = BorderHeight - BorderBaseZ;
		const float wallZ = 0.5f * ( BorderHeight + BorderBaseZ );

		AddBorderBox( unitBoxHdl, vec3f( 0.0f, outerOffsetNS, wallZ ), vec3f( alongLengthNS, BorderThickness, wallHeight ), vec3f( 0.0f ) ); // North
		AddBorderBox( unitBoxHdl, vec3f( 0.0f, -outerOffsetNS, wallZ ), vec3f( alongLengthNS, BorderThickness, wallHeight ), vec3f( 0.0f ) ); // South
		AddBorderBox( unitBoxHdl, vec3f( outerOffsetEW, 0.0f, wallZ ), vec3f( BorderThickness, alongLengthEW, wallHeight ), vec3f( 0.0f ) ); // East
		AddBorderBox( unitBoxHdl, vec3f( -outerOffsetEW, 0.0f, wallZ ), vec3f( BorderThickness, alongLengthEW, wallHeight ), vec3f( 0.0f ) ); // West
	}

	// Particle test entity — 1-unit quad at the stage center, cycling through the
	// circle_ VFX frames from the Kenney particle pack.
	{
		Model unitQuad;
		vec2f quadOrigin( 0.0f, 0.0f );
		vec2f quadSize( 1.0f, 1.0f );
		CreateQuadSurface2D( unitQuad, "Particle_circle_01", quadOrigin, quadSize );
		const hdl_t unitQuadHdl = ModelLib().Add( "snakeUnitParticleQuad", unitQuad );

		particleEntity = new Sprite();
		particleEntity->particle = AllocParticle();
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

	// Camera viewport indicator -- 4 thin rectangles (N/S/E/W) laid flat on the
	// floor, tracking the main camera's footprint on the field every frame (see
	// UpdateViewportIndicator). ENT_FLAG_MINIMAP_ONLY keeps these out of every
	// view except the minimap's.
	{
		for ( int32_t i = 0; i < 4; ++i )
		{
			Entity* bar = new Entity();
			bar->name = "camera_viewport_indicator";
			CreateEntityBounds( unitBoxHdl, *bar );
			bar->materialHdl = MaterialLib().RetrieveHdl( "ViewportIndicator" );
			bar->SetFlag( ENT_FLAG_MINIMAP_ONLY );
			entities.push_back( bar );
			viewportIndicatorBars[ i ] = bar;
		}
	}

	ResetGame();
	SyncVisuals();
	UpdateViewportIndicator();
}


void FlowScene::SpawnSnakes( const hdl_t sphereModelHdl )
{
	const float segRadius = TileSize * 0.4f;

	const float halfW = 0.5f * static_cast<float>( GridWidth - 1 ) * TileSize;
	const float halfH = 0.5f * static_cast<float>( GridHeight - 1 ) * TileSize;

	UniformSamplerGen placementSampler;
	placementSampler.AddRange( vec3f( -halfW, -halfH, 0.0f ), vec3f( halfW, halfH, 0.0f ) );

	UniformSamplerGen jitterSampler;
	jitterSampler.AddRange( MovementJitterMin, MovementJitterMax );

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& seg = m_snakePool[ i ];
		seg.particle = AllocParticle();
		seg.speedJitter = jitterSampler.Sample();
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
			seg.particle->position = spawnPos;
			seg.SetOrigin( spawnWorldPos );
			seg.inner->SetOrigin( spawnWorldPos );
		}
	}
}


void FlowScene::FindClosestSnakes()
{
	// Build directly over the pool via callback -- no separate points/items vectors
	// to gather into first. Every snake gets a bucket entry regardless of whether
	// it's a valid attach target right now; that's checked by `isValid` below
	// instead, at query time.
	const vec2f gridOrigin = vec2f( -0.5f * GridWidth * TileSize, -0.5f * GridHeight * TileSize );

	SpatialGrid<Snake*> grid;
	grid.Build( SnakeSegmentCount, TileSize, GridWidth, GridHeight, gridOrigin,
		[ this ]( const int32_t i, vec2f& outPoint, Snake*& outItem )
		{
			outPoint = m_snakePool[ i ].GetOrigin().xy;
			outItem = &m_snakePool[ i ];
		} );

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& searcher = m_snakePool[ i ];

		if ( ( searcher.controlMode != SNAKE_CONTROL_MODE_HUNT ) || ( searcher.prev != nullptr ) )
		{
			searcher.closestSnake = nullptr; // Already attached to someone's tail — no longer hunting
			continue;
		}

		// The one candidate that must never be picked is the searcher's own exposed
		// tail (itself, if it has no followers yet) -- every other candidate belongs
		// to a different chain, so there's nothing else to exclude beyond requiring
		// an exposed tail end (next == nullptr).
		Snake* ownTail = &searcher;
		while ( ownTail->next != nullptr ) {
			ownTail = ownTail->next;
		}

		auto isValid = [ ownTail ]( Snake* candidate )
		{
			return ( candidate->next == nullptr ) && ( candidate != ownTail );
		};

		Snake* closest = nullptr;
		float closestDistSq = 0.0f;
		searcher.closestSnake = grid.FindNearest( searcher.GetOrigin().xy, isValid, closest, closestDistSq ) ? closest : nullptr;
	}
}


void FlowScene::UpdateHuntingAttachments()
{
	const float segRadius = TileSize * 0.4f;
	const float touchDistance = 2.0f * segRadius; // Two touching spheres of equal radius

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];
		if ( ( snake.controlMode != SNAKE_CONTROL_MODE_HUNT ) || ( snake.prev != nullptr ) ) {
			continue;
		}

		Snake* target = ResolveHuntTarget( snake );
		if ( target == nullptr ) {
			continue;
		}

		if ( ( target->GetOrigin().xy - snake.GetOrigin().xy ).Length() <= touchDistance )
		{
			// Contact — attach to the target's tail. From here on this chain is held
			// together by a spring (ApplySpringForces), since it's reachable by
			// walking `next` from a root.
			snake.prev = target;
			target->next = &snake;
			snake.controlMode = SNAKE_CONTROL_MODE_FOLLOW;
			snake.particle->velocity = vec2f( 0.0f, 0.0f );
		}
	}
}


void FlowScene::ApplyKeyboardForce( Snake& snake )
{
	if ( ( m_keyboardMovementDelta.x != 0.0f ) || ( m_keyboardMovementDelta.y != 0.0f ) )
	{
		const vec2f inputDir = Normalize( m_keyboardMovementDelta );
		ApplyForce( *snake.particle, inputDir * Acceleration );
	}
}


void FlowScene::ApplyHuntingForces()
{
	const float segRadius = TileSize * 0.4f;
	const float touchDistance = 2.0f * segRadius;
	const float slowingRadius = 4.0f * touchDistance; // Start braking well before contact
	const float maxSpeed = Acceleration / LinearDrag;  // Natural top speed under pure seek + drag

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];
		if ( ( snake.controlMode != SNAKE_CONTROL_MODE_HUNT ) || ( snake.prev != nullptr ) ) {
			continue;
		}

		Snake* target = ResolveHuntTarget( snake );
		if ( target == nullptr ) {
			continue;
		}

		const vec2f toTarget = target->GetOrigin().xy - snake.GetOrigin().xy;
		const float dist = toTarget.Length();
		if ( dist < 0.0001f ) {
			continue;
		}

		// Arrival steering: aim for a velocity that ramps down to zero approaching
		// the target, instead of a constant-magnitude "always accelerate toward
		// target" pursuit force. Without this, two mutual pursuers (each one's
		// nearest target is the other) can settle into a stable orbit around each
		// other instead of ever closing to touchDistance -- pure pursuit with
		// momentum and no braking is exactly the classic setup for that.
		const vec2f dir = toTarget * ( 1.0f / dist );
		const float desiredSpeed = Min( maxSpeed, maxSpeed * ( dist / slowingRadius ) ) * snake.speedJitter;
		const vec2f desiredVelocity = dir * desiredSpeed;

		ApplyForce( *snake.particle, ( desiredVelocity - snake.particle->velocity ) * LinearDrag );
	}
}


void FlowScene::ApplySpringForces()
{
	const float segRadius = TileSize * 0.4f;
	const float restLength = 2.0f * segRadius; // Two touching spheres of equal radius

	// One spring per FOLLOW link (snake <-> snake.prev). The reaction (Newton's
	// third law) only passes upstream onto another FOLLOW segment, never onto a
	// chain root -- the head drives the chain and shouldn't be dragged backward by
	// its own tail. An interior segment still feels pull from both its leader and
	// its follower, same as a real chain. Order doesn't matter: every spring's
	// contribution just accumulates into each particle's acceleration, and
	// IntegrateParticles consumes (and clears) it once for every snake at the end
	// of the frame -- including FOLLOW snakes, which is what makes this safe to
	// use as the only thing holding the chain together.
	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];
		if ( snake.prev == nullptr ) {
			continue;
		}

		Snake& leader = *snake.prev;

		const vec2f toLeader = leader.GetOrigin().xy - snake.GetOrigin().xy;
		const float dist = toLeader.Length();
		const vec2f dir = ( dist > 0.0001f ) ? ( toLeader * ( 1.0f / dist ) ) : vec2f( 1.0f, 0.0f );

		// Hookean spring-damper: F = k*stretch + c*(rate of change of stretch). Both
		// terms pull the pair back toward restLength; the damping term is what keeps
		// semi-implicit Euler from making the chain oscillate forever.
		const float stretch = dist - restLength;
		const float stretchRate = Dot( leader.particle->velocity - snake.particle->velocity, dir );
		const float forceMag = ( SpringStiffness * stretch ) + ( SpringDamping * stretchRate );

		const vec2f force = dir * forceMag;

		ApplyForce( *snake.particle, force );

		if ( leader.prev != nullptr ) {
			ApplyForce( *leader.particle, force * -1.0f );
		}
	}
}


void FlowScene::ApplyCollisionForces()
{
	const float segRadius = TileSize * 0.4f;
	const float collisionDistance = 2.0f * segRadius; // Two full-size spheres touching

	// Cells are one TileSize across, which is bigger than collisionDistance -- so
	// anything a segment could possibly be overlapping is guaranteed to be in its
	// own cell or one of the 8 immediately around it. No need to check the whole
	// pool, just that neighborhood.
	const vec2f gridOrigin = vec2f( -0.5f * GridWidth * TileSize, -0.5f * GridHeight * TileSize );

	SpatialGrid<Snake*> grid;
	grid.Build( SnakeSegmentCount, TileSize, GridWidth, GridHeight, gridOrigin,
		[ this ]( const int32_t i, vec2f& outPoint, Snake*& outItem )
		{
			outPoint = m_snakePool[ i ].GetOrigin().xy;
			outItem = &m_snakePool[ i ];
		} );

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& a = m_snakePool[ i ];
		const vec2f posA = a.GetOrigin().xy;

		int32_t cx, cy;
		grid.CellCoords( posA, cx, cy );

		auto visit = [ & ]( Snake* candidate, const vec2f& posB )
		{
			// Each unordered pair only needs handling once. The pool is one
			// contiguous array, so comparing addresses is a stable, bookkeeping-free
			// way to dedupe: whichever of the pair has the lower address processes it.
			if ( candidate <= &a ) {
				return;
			}

			// Segments close together along the same chain are already kept apart
			// by a spring (direct neighbors) or are just naturally near each other
			// on a tight curve -- skip those rather than have this fight the spring.
			if ( WithinChainDistance( a, *candidate, SelfCollisionSkip ) ) {
				return;
			}

			const vec2f delta = posB - posA;
			const float dist = delta.Length();
			if ( dist >= collisionDistance ) {
				return;
			}

			const vec2f dir = ( dist > 0.0001f ) ? ( delta * ( 1.0f / dist ) ) : vec2f( 1.0f, 0.0f );

			// Penalty-based repulsion with damping, same shape as the Hookean
			// spring but one-sided: only ever pushes apart, never pulls together.
			// closingRate is positive while the overlap is still increasing.
			const float overlap = collisionDistance - dist;
			const float closingRate = -Dot( candidate->particle->velocity - a.particle->velocity, dir );
			const float forceMag = Max( 0.0f, ( CollisionStiffness * overlap ) + ( CollisionDamping * closingRate ) );

			const vec2f force = dir * forceMag; // Pushes candidate away from a along +dir

			ApplyForce( *a.particle, force * -1.0f );
			ApplyForce( *candidate->particle, force );
		};

		for ( int32_t ny = cy - 1; ny <= cy + 1; ++ny ) {
			for ( int32_t nx = cx - 1; nx <= cx + 1; ++nx ) {
				grid.ForEachInCell( nx, ny, visit );
			}
		}
	}
}


void FlowScene::ApplyDrag()
{
	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];
		ApplyForce( *snake.particle, snake.particle->velocity * -LinearDrag );
	}
}


// Seeds particle.position from the entity's current origin (picking up anything
// that moved it since last frame), integrates, then writes the result back. The
// entity origin stays the single source of truth for "current position" between
// frames; see particle.h.
static void IntegrateParticleEntity( Entity& entity, Particle& particle, const float dt )
{
	const vec3f origin = entity.GetOrigin();
	particle.position = origin.xy;

	Integrate( particle, dt );

	entity.SetOrigin( vec3f( particle.position.x, particle.position.y, origin.z ) );
}


void FlowScene::IntegrateParticles( const float dt )
{
	// Segments are TileSize*0.4 radius spheres -- inset the clamp by that so the
	// sphere's edge stops at the grid line instead of its center.
	const float segRadius = TileSize * 0.4f;
	const float clampHalfW = ( 0.5f * GridWidth * TileSize ) - segRadius;
	const float clampHalfH = ( 0.5f * GridHeight * TileSize ) - segRadius;

	// Every snake integrates now -- a spring (ApplySpringForces) is what holds a
	// FOLLOW snake to its leader, so it has to actually move under its own particle
	// rather than being positioned afterward. Skipping FOLLOW snakes here would also
	// leave their accumulated spring force never cleared, growing unboundedly frame
	// after frame instead of being consumed.
	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];
		IntegrateParticleEntity( snake, *snake.particle, dt );

		// Hard stop at the grid bounds: clamp position, and kill any velocity still
		// pushing outward so the clamp doesn't end up fighting it every frame.
		const vec3f origin = snake.GetOrigin();
		const float clampedX = Clamp( origin.x, -clampHalfW, clampHalfW );
		const float clampedY = Clamp( origin.y, -clampHalfH, clampHalfH );

		if ( ( clampedX != origin.x ) || ( clampedY != origin.y ) )
		{
			snake.SetOrigin( vec3f( clampedX, clampedY, origin.z ) );
			snake.particle->position = vec2f( clampedX, clampedY );

			if ( clampedX != origin.x ) {
				snake.particle->velocity.x = 0.0f;
			}
			if ( clampedY != origin.y ) {
				snake.particle->velocity.y = 0.0f;
			}
		}
	}

	// ...and anything else in the scene that owns a particle, not just snakes.
	IntegrateParticleEntity( *particleEntity, *particleEntity->particle, dt );
}


void FlowScene::SyncVisuals()
{
	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];
		snake.ClearFlag( ENT_FLAG_NO_DRAW );
		snake.inner->ClearFlag( ENT_FLAG_NO_DRAW );
		snake.inner->SetOrigin( snake.GetOrigin() );
	}
}


bool FlowScene::IsChainComplete() const
{
	int32_t rootCount = 0;
	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		if ( m_snakePool[ i ].prev == nullptr )
		{
			++rootCount;
			if ( rootCount > 1 ) {
				return false;
			}
		}
	}
	return ( rootCount == 1 );
}


void FlowScene::ExplodeSnake()
{
	// Same sampling range as the initial scatter in SpawnSnakes -- each exploding
	// segment gets a fresh point to launch toward, instead of just a direction away
	// from wherever the completed chain happened to be.
	const float halfW = 0.5f * static_cast<float>( GridWidth - 1 ) * TileSize;
	const float halfH = 0.5f * static_cast<float>( GridHeight - 1 ) * TileSize;

	UniformSamplerGen spawnPointSampler;
	spawnPointSampler.AddRange( vec3f( -halfW, -halfH, 0.0f ), vec3f( halfW, halfH, 0.0f ) );

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];

		snake.prev = nullptr;
		snake.next = nullptr;

		if ( snake.controlMode == SNAKE_CONTROL_MODE_KEYBOARD ) {
			continue; // The player stays put, still under keyboard control
		}

		snake.controlMode = SNAKE_CONTROL_MODE_HUNT;

		const vec2f spawnPoint = spawnPointSampler.Sample2D();
		const vec2f toSpawnPoint = spawnPoint - snake.GetOrigin().xy;
		const float dist = toSpawnPoint.Length();
		const vec2f dir = ( dist > 0.0001f ) ? ( toSpawnPoint * ( 1.0f / dist ) ) : vec2f( 1.0f, 0.0f );

		snake.particle->velocity = dir * ExplosionSpeed;
		snake.particle->acceleration = vec2f( 0.0f, 0.0f );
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


// Keyboard now drives the camera instead of the player snake -- ApplyKeyboardForce
// is left as-is (and still callable) for the player-control logic, it's just no
// longer wired to playerHead anywhere below. Pan only: translates along the field's
// X/Y plane, height and angles stay exactly as set in Init() -- no rotate/tilt/zoom.
void FlowScene::UpdateCameraPan( const float dt )
{
	if ( ( m_keyboardMovementDelta.x == 0.0f ) && ( m_keyboardMovementDelta.y == 0.0f ) ) {
		return;
	}

	const vec2f dir = Normalize( m_keyboardMovementDelta );
	const vec4f origin = mainCamera->GetOrigin();

	const float halfW = 0.5f * static_cast<float>( GridWidth ) * TileSize;
	const float halfH = 0.5f * static_cast<float>( GridHeight ) * TileSize;

	const float newX = Clamp( origin.x + ( dir.x * CameraPanSpeed * dt ), -halfW, halfW );
	const float newY = Clamp( origin.y + ( dir.y * CameraPanSpeed * dt ), -halfH, halfH );

	mainCamera->SetPosition( vec3f( newX, newY, origin.z ) );
}


// Fixed-step zoom: each wheel notch moves exactly one level, not a continuous
// distance -- scroll direction only decides which way to step, never how far.
// Scrolling up (away from the user) steps toward the nearest level; scrolling
// down steps toward the farthest (which frames the whole field).
void FlowScene::UpdateCameraZoom()
{
	const float scroll = g_window.input.GetMouse().ScrollDelta();
	if ( scroll == 0.0f ) {
		return;
	}

	const int32_t step = ( scroll > 0.0f ) ? -1 : 1;
	m_cameraZoomLevel = Clamp( m_cameraZoomLevel + step, 0, CameraZoomLevelCount - 1 );

	const vec4f origin = mainCamera->GetOrigin();
	mainCamera->SetPosition( vec3f( origin.x, origin.y, CameraZoomHeights[ m_cameraZoomLevel ] ) );
}


// Updates the 4 viewport-indicator bars to frame the main camera's approximate
// footprint on the field: a square centered on the camera's X/Y, sized from its
// current zoom height. The scale factor is derived from CameraZoomHeights' own
// farthest/nearest relationship so the farthest zoom level's rectangle matches
// the whole field, same as that level is meant to frame it.
void FlowScene::UpdateViewportIndicator()
{
	const vec4f camOrigin = mainCamera->GetOrigin();

	const float halfFieldExtent = 0.5f * static_cast<float>( GridWidth ) * TileSize;
	const float footprintScale = halfFieldExtent / CameraZoomHeights[ CameraZoomLevelCount - 1 ];
	const float half = CameraZoomHeights[ m_cameraZoomLevel ] * footprintScale;

	const float thickness = ViewportIndicatorThickness;
	const float barLength = ( 2.0f * half ) + thickness; // Slight overlap so corners don't gap
	const float z = 0.05f; // Just above the floor

	// North / South -- long axis along X
	viewportIndicatorBars[ 0 ]->SetScale( vec3f( barLength, thickness, 0.05f ) );
	viewportIndicatorBars[ 0 ]->SetOrigin( vec3f( camOrigin.x, camOrigin.y + half, z ) );

	viewportIndicatorBars[ 1 ]->SetScale( vec3f( barLength, thickness, 0.05f ) );
	viewportIndicatorBars[ 1 ]->SetOrigin( vec3f( camOrigin.x, camOrigin.y - half, z ) );

	// East / West -- long axis along Y
	viewportIndicatorBars[ 2 ]->SetScale( vec3f( thickness, barLength, 0.05f ) );
	viewportIndicatorBars[ 2 ]->SetOrigin( vec3f( camOrigin.x + half, camOrigin.y, z ) );

	viewportIndicatorBars[ 3 ]->SetScale( vec3f( thickness, barLength, 0.05f ) );
	viewportIndicatorBars[ 3 ]->SetOrigin( vec3f( camOrigin.x - half, camOrigin.y, z ) );
}


void FlowScene::UpdatePending()
{
	// Frozen -- nothing moves, nothing is scheduled, until the player kicks off
	// the next round.
	if ( g_window.input.IsKeyPressed( KEY_SPACE ) ) {
		m_gameState = GAME_STATE_PLAYING;
	}
}


void FlowScene::UpdatePlaying( const float dt )
{
	// The spring chain is only stable at a small enough step -- substep the
	// whole force+integrate sequence instead of running it once with the full
	// (and clamped, in case of a hitch) frame dt. closestSnake is only
	// refreshed once per rendered frame (FindClosestSnakes, below), which is
	// fine: a target doesn't need to be re-picked every substep.
	const float clampedDt = Min( dt, MaxPhysicsDt );
	const float subDt = clampedDt / static_cast<float>( PhysicsSubsteps );

	for ( int32_t step = 0; step < PhysicsSubsteps; ++step )
	{
		UpdateHuntingAttachments();

		ApplyHuntingForces();
		ApplySpringForces();
		ApplyCollisionForces();
		ApplyDrag();

		IntegrateParticles( subDt );
	}

	particleEntity->Tick( dt );

	SyncVisuals();

	if ( IsChainComplete() )
	{
		ExplodeSnake();
		m_explodingTimer = ExplodingDuration;
		m_gameState = GAME_STATE_EXPLODING;
		return;
	}

	FindClosestSnakes();
}


void FlowScene::UpdateExploding( const float dt )
{
	// Let the explosion's momentum carry everyone out to their new spots. No
	// hunting/attachment/spring logic here -- every segment is unlinked and
	// nothing should be picking a target or re-attaching mid-scatter.
	const float clampedDt = Min( dt, MaxPhysicsDt );
	const float subDt = clampedDt / static_cast<float>( PhysicsSubsteps );

	for ( int32_t step = 0; step < PhysicsSubsteps; ++step )
	{
		ApplyDrag();

		IntegrateParticles( subDt );
	}

	particleEntity->Tick( dt );

	SyncVisuals();

	m_explodingTimer -= dt;
	if ( m_explodingTimer <= 0.0f ) {
		ResetGame(); // Also returns to GAME_STATE_PENDING
	}
}


void FlowScene::Update()
{
	const float dt = DeltaTime();

	// Keyboard pans and the wheel zooms the camera now, independent of game state.
	SetKeyboardMovementDelta();
	UpdateCameraPan( dt );
	UpdateCameraZoom();
	UpdateViewportIndicator();

	switch ( m_gameState )
	{
		case GAME_STATE_PENDING:
			UpdatePending();
			break;

		case GAME_STATE_PLAYING:
			UpdatePlaying( dt );
			break;

		case GAME_STATE_EXPLODING:
			UpdateExploding( dt );
			break;
	}
}
