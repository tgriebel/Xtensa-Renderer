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

	m_gameStarted = false;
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


void FlowScene::SpawnBorder( const hdl_t boxModelHdl )
{
	const float innerHalfW = 0.5f * GridWidth * TileSize;	// Grid edge -- where the ramp starts
	const float innerHalfH = 0.5f * GridHeight * TileSize;
	const float outerMargin = BorderRampWidth + BorderTrimWidth;

	// How far from horizontal the ramp leans to climb BorderHeight over a run of
	// BorderRampWidth, and the resulting slope length (box width before tilting).
	const float theta = Degrees( std::atan2( BorderHeight, BorderRampWidth ) );
	const float slopeLength = std::sqrt( ( BorderRampWidth * BorderRampWidth ) + ( BorderHeight * BorderHeight ) );

	// North/south ramps and trim run the full outer width along X -- past the grid's
	// own corners -- so they overlap the east/west pieces there instead of leaving a
	// gap; east/west pieces do the same along Y.
	const float alongLengthNS = ( GridWidth * TileSize ) + ( 2.0f * outerMargin );
	const float alongLengthEW = ( GridHeight * TileSize ) + ( 2.0f * outerMargin );

	// Ramps: a box tilted about the axis running along its own side, so the
	// along-the-border dimension is untouched by the rotation and only the
	// perpendicular (inner-to-outer) dimension tilts up from z=0 to z=BorderHeight.
	// Centered on the ramp's midline, ignoring the small amount BorderThickness
	// pushes the visible face off that line -- harmless, and it leaves a bit of
	// overlap at each seam rather than a gap.
	AddBorderBox( boxModelHdl,
		vec3f( 0.0f, innerHalfH + ( 0.5f * BorderRampWidth ), 0.5f * BorderHeight ),
		vec3f( alongLengthNS, slopeLength, BorderThickness ),
		vec3f( theta, 0.0f, 0.0f ) ); // North

	AddBorderBox( boxModelHdl,
		vec3f( 0.0f, -( innerHalfH + ( 0.5f * BorderRampWidth ) ), 0.5f * BorderHeight ),
		vec3f( alongLengthNS, slopeLength, BorderThickness ),
		vec3f( 180.0f - theta, 0.0f, 0.0f ) ); // South

	AddBorderBox( boxModelHdl,
		vec3f( innerHalfW + ( 0.5f * BorderRampWidth ), 0.0f, 0.5f * BorderHeight ),
		vec3f( slopeLength, alongLengthEW, BorderThickness ),
		vec3f( 0.0f, -theta, 0.0f ) ); // East

	AddBorderBox( boxModelHdl,
		vec3f( -( innerHalfW + ( 0.5f * BorderRampWidth ) ), 0.0f, 0.5f * BorderHeight ),
		vec3f( slopeLength, alongLengthEW, BorderThickness ),
		vec3f( 0.0f, 180.0f + theta, 0.0f ) ); // West

	// Flat trim: axis-aligned, from the top of the ramp out to the outer edge. No
	// rotation, so the top face is placed exactly at BorderHeight.
	const float trimOffsetNS = innerHalfH + BorderRampWidth + ( 0.5f * BorderTrimWidth );
	const float trimOffsetEW = innerHalfW + BorderRampWidth + ( 0.5f * BorderTrimWidth );
	const float trimZ = BorderHeight - ( 0.5f * BorderThickness );

	AddBorderBox( boxModelHdl, vec3f( 0.0f, trimOffsetNS, trimZ ), vec3f( alongLengthNS, BorderTrimWidth, BorderThickness ), vec3f( 0.0f ) ); // North
	AddBorderBox( boxModelHdl, vec3f( 0.0f, -trimOffsetNS, trimZ ), vec3f( alongLengthNS, BorderTrimWidth, BorderThickness ), vec3f( 0.0f ) ); // South
	AddBorderBox( boxModelHdl, vec3f( trimOffsetEW, 0.0f, trimZ ), vec3f( BorderTrimWidth, alongLengthEW, BorderThickness ), vec3f( 0.0f ) ); // East
	AddBorderBox( boxModelHdl, vec3f( -trimOffsetEW, 0.0f, trimZ ), vec3f( BorderTrimWidth, alongLengthEW, BorderThickness ), vec3f( 0.0f ) ); // West

	// Outer wall: vertical, from the trim's outer edge down to the floor's own base
	// height, so the border reads as a solid rim instead of a floating shelf.
	const float outerOffsetNS = innerHalfH + outerMargin;
	const float outerOffsetEW = innerHalfW + outerMargin;
	const float wallHeight = BorderHeight - BorderBaseZ;
	const float wallZ = 0.5f * ( BorderHeight + BorderBaseZ );

	AddBorderBox( boxModelHdl, vec3f( 0.0f, outerOffsetNS, wallZ ), vec3f( alongLengthNS, BorderThickness, wallHeight ), vec3f( 0.0f ) ); // North
	AddBorderBox( boxModelHdl, vec3f( 0.0f, -outerOffsetNS, wallZ ), vec3f( alongLengthNS, BorderThickness, wallHeight ), vec3f( 0.0f ) ); // South
	AddBorderBox( boxModelHdl, vec3f( outerOffsetEW, 0.0f, wallZ ), vec3f( BorderThickness, alongLengthEW, wallHeight ), vec3f( 0.0f ) ); // East
	AddBorderBox( boxModelHdl, vec3f( -outerOffsetEW, 0.0f, wallZ ), vec3f( BorderThickness, alongLengthEW, wallHeight ), vec3f( 0.0f ) ); // West
}


void FlowScene::Init()
{
	mainCamera->SetPosition( vec3f( 0.0f, -50.0f, 140.0f ) );
	mainCamera->SetAngles( vec3f( 0.0f, 0.0f, 0.0f ) );
	mainCamera->Pan( 0.5f * PI );
	mainCamera->Tilt( 0.5f * PI - Radians( 15.0f ) );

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

	SpawnBorder( unitBoxHdl );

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

	ResetGame();
	SyncVisuals();
}


void FlowScene::SpawnSnakes( const hdl_t sphereModelHdl )
{
	m_snakeLocations.reserve( SnakeSegmentCount );
	m_spartiallySortedSegments.reserve( SnakeSegmentCount );

	const float segRadius = TileSize * 0.4f;

	const float halfW = 0.5f * static_cast<float>( GridWidth - 1 ) * TileSize;
	const float halfH = 0.5f * static_cast<float>( GridHeight - 1 ) * TileSize;

	UniformSamplerGen placementSampler;
	placementSampler.AddRange( vec3f( -halfW, -halfH, 0.0f ), vec3f( halfW, halfH, 0.0f ) );

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& seg = m_snakePool[ i ];
		seg.particle = AllocParticle();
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

	const vec2f gridOrigin = vec2f( -0.5f * GridWidth * TileSize, -0.5f * GridHeight * TileSize );

	SpatialGrid<Snake*> grid;
	grid.Build( m_snakeLocations, m_spartiallySortedSegments, TileSize, GridWidth, GridHeight, gridOrigin );

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& searcher = m_snakePool[ i ];

		if ( ( searcher.controlMode != SNAKE_CONTROL_MODE_HUNT ) || ( searcher.prev != nullptr ) )
		{
			searcher.closestSnake = nullptr; // Already attached to someone's tail — no longer hunting
			continue;
		}

		Snake* ownTail = &searcher;
		while ( ownTail->next != nullptr ) {
			ownTail = ownTail->next;
		}

		auto isValid = [ ownTail ]( Snake* candidate ) { return candidate != ownTail; };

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
			// Contact — attach to the target's tail. From here on this chain is picked
			// up by SyncFollowChain, since it's reachable by walking `next` from a root.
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
		ApplyForce( *snake.particle, Normalize( toTarget ) * Acceleration );
	}
}


void FlowScene::ApplyDrag()
{
	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];
		if ( snake.prev == nullptr ) {
			ApplyForce( *snake.particle, snake.particle->velocity * -LinearDrag );
		}
	}
}


void FlowScene::IntegrateSnakes( const float dt )
{
	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];
		if ( snake.prev != nullptr ) {
			continue;
		}

		const vec3f origin = snake.GetOrigin();
		snake.particle->position = origin.xy;

		Integrate( *snake.particle, dt );

		snake.SetOrigin( vec3f( snake.particle->position.x, snake.particle->position.y, origin.z ) );
	}
}


void FlowScene::SyncFollowChain()
{
	const float segRadius = TileSize * 0.4f;
	const float touchDistance = 2.0f * segRadius; // Two touching spheres of equal radius

	auto chaseChain = [ & ]( Snake* root )
	{
		for ( Snake* snake = root->next; snake != nullptr; snake = snake->next )
		{
			const vec2f leaderPos = snake->prev->GetOrigin().xy;

			vec2f toOld = snake->GetOrigin().xy - leaderPos;
			float dist = toOld.Length();
			if ( dist < 0.0001f )
			{
				toOld = vec2f( 1.0f, 0.0f ); // Degenerate (freshly attached segment) — pick an arbitrary trailing direction
				dist = 1.0f;
			}

			const vec2f segPos = leaderPos + ( toOld * ( touchDistance / dist ) );
			const vec3f origin = snake->GetOrigin();
			snake->SetOrigin( vec3f( segPos.x, segPos.y, origin.z ) );
		}
	};

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		if ( m_snakePool[ i ].prev == nullptr ) {
			chaseChain( &m_snakePool[ i ] );
		}
	}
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

	if ( lights.size() > 1 )
	{
		const vec3f headPos = playerHead->GetOrigin();
		lights[ 1 ].pos = vec4f( headPos.x, headPos.y, headPos.z, 0.0f );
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


void FlowScene::Update()
{
	const float dt = DeltaTime();

	if ( g_window.input.IsKeyPressed( KEY_SPACE ) ) {
		m_gameStarted = true;
	}

	if( m_gameStarted )
	{
		SetKeyboardMovementDelta();

		UpdateHuntingAttachments();

		ApplyKeyboardForce( *playerHead );
		ApplyHuntingForces();
		ApplyDrag();

		IntegrateSnakes( dt );
		SyncFollowChain();

		particleEntity->Tick( dt );

		SyncVisuals();

		FindClosestSnakes();
	}
}
