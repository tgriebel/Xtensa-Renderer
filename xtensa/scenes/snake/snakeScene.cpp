#include "snakeScene.h"
#include "../../src/globals/assetDefs.h"

#include <string>
#include <cmath>

extern Window g_window;


static Snake* ResolveHuntTarget( Snake& snake )
{
	Snake* target = snake.closestSnake;
	if ( ( target == nullptr ) || ( target->tail != nullptr ) ) {
		return nullptr;
	}

	for ( const Snake* node = target; node != nullptr; node = node->lead )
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

	playerSnake->particle->Reset( startPos );
	const vec3f headWorldPos = vec3f( startPos.x, startPos.y, segRadius );
	playerSnake->SetOrigin( headWorldPos );
	playerSnake->inner->SetOrigin( headWorldPos );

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
	box->SetFlag( ENT_FLAG_NO_SHADOWS );
	entities.push_back( box );
}


void FlowScene::SpawnAttachBurst( const hdl_t quadModelHdl )
{
	m_attachBurstQuadModelHdl = quadModelHdl;
	m_attachBursts.reserve( AttachBurstMaxConcurrent );
	AcquireAttachBurst(); // Pre-warm one instance so the first trigger doesn't pay the spawn cost
}


// Returns a finished (available) burst instance to reuse, or spawns a new
// one -- growing the vector -- if every existing instance is still animating.
// Growth stops at AttachBurstMaxConcurrent; past that, the most-finished
// still-live instance is cut short and reused rather than spawning another.
FlowScene::AttachBurst& FlowScene::AcquireAttachBurst()
{
	AttachBurst* mostFinished = nullptr;
	for ( AttachBurst& burst : m_attachBursts )
	{
		if ( burst.timer >= AttachBurstDuration ) {
			return burst;
		}
		if ( ( mostFinished == nullptr ) || ( burst.timer > mostFinished->timer ) ) {
			mostFinished = &burst;
		}
	}

	if ( static_cast<int32_t>( m_attachBursts.size() ) >= AttachBurstMaxConcurrent )
	{
		return *mostFinished;
	}

	const hdl_t starMaterials[ 9 ] =
	{
		MaterialLib().RetrieveHdl( "Burst_star_01" ),
		MaterialLib().RetrieveHdl( "Burst_star_02" ),
		MaterialLib().RetrieveHdl( "Burst_star_03" ),
		MaterialLib().RetrieveHdl( "Burst_star_04" ),
		MaterialLib().RetrieveHdl( "Burst_star_05" ),
		MaterialLib().RetrieveHdl( "Burst_star_06" ),
		MaterialLib().RetrieveHdl( "Burst_star_07" ),
		MaterialLib().RetrieveHdl( "Burst_star_08" ),
		MaterialLib().RetrieveHdl( "Burst_star_09" ),
	};

	m_attachBursts.emplace_back();
	AttachBurst& burst = m_attachBursts.back();
	const size_t burstIx = m_attachBursts.size() - 1;

	for ( int32_t i = 0; i < AttachBurstCount; ++i )
	{
		Entity* ent = new Entity();
		ent->name = "attach_burst_" + std::to_string( burstIx ) + "_" + std::to_string( i );
		CreateEntityBounds( m_attachBurstQuadModelHdl, *ent );
		ent->materialHdl = starMaterials[ i % 9 ];
		ent->SetScale( vec3f( 2.0f ) );
		ent->SetFlag( ENT_FLAG_NO_MINIMAP );
		ent->SetFlag( ENT_FLAG_NO_SHADOWS );
		ent->SetFlag( ENT_FLAG_NO_DRAW ); // Hidden until the first trigger
		entities.push_back( ent );

		Particle* particle = burst.particleSystem.Alloc( ent );
		particle->SetLifetime( AttachBurstDuration );
		particle->SetAlphaFadeLife( AttachBurstFadeStartLife );

		burst.particles[ i ].entity = ent;
		burst.particles[ i ].particle = particle;
	}

	return burst;
}


// Resets one burst instance's particles to `origin` with a random outward
// velocity. Each call acquires its own instance, so an attach mid-burst from
// an earlier trigger keeps animating independently.
void FlowScene::TriggerAttachBurst( const vec2f& origin )
{
	AttachBurst& burst = AcquireAttachBurst();

	UniformSamplerGen dirSampler;
	dirSampler.AddRange( vec2f( -1.0f, -1.0f ), vec2f( 1.0f, 1.0f ) );

	UniformSamplerGen speedSampler;
	speedSampler.AddRange( AttachBurstSpeedMin, AttachBurstSpeedMax );

	for ( int32_t i = 0; i < AttachBurstCount; ++i )
	{
		AttachBurstParticle& particle = burst.particles[ i ];

		vec2f dir = dirSampler.Sample2D();
		const float len = dir.Length();
		dir = ( len > Epsilon ) ? ( dir * ( 1.0f / len ) ) : vec2f( 1.0f, 0.0f );

		const float speed = speedSampler.Sample();

		particle.particle->Reset( origin );
		particle.particle->Kick( dir * speed );
		particle.entity->ClearFlag( ENT_FLAG_NO_DRAW );
		particle.entity->SetOrigin( vec3f( origin.x, origin.y, AttachBurstHeight ) );
		particle.entity->alpha = 1.0f; // Full opacity at spawn -- UpdateAttachBurst takes over fading from here
	}

	burst.timer = 0.0f;
}


void FlowScene::UpdateAttachBurst( const float dt )
{
	for ( AttachBurst& burst : m_attachBursts )
	{
		if ( burst.timer >= AttachBurstDuration ) {
			continue; // Already finished and hidden -- nothing to animate
		}

		for ( int32_t i = 0; i < AttachBurstCount; ++i )
		{
			Particle* particle = burst.particles[ i ].particle;
			particle->ApplyForce( particle->GetVelocity() * -AttachBurstDrag );
		}

		burst.particleSystem.Integrate( dt );

		for ( int32_t i = 0; i < AttachBurstCount; ++i )
		{
			AttachBurstParticle& particle = burst.particles[ i ];
			particle.entity->alpha = particle.particle->GetAlpha();
		}

		burst.timer += dt;
		if ( burst.timer >= AttachBurstDuration )
		{
			for ( int32_t i = 0; i < AttachBurstCount; ++i ) {
				burst.particles[ i ].entity->SetFlag( ENT_FLAG_NO_DRAW );
			}
		}
	}
}


void FlowScene::SpawnCubeField( const hdl_t boxModelHdl )
{
	const hdl_t cubeMaterial = MaterialLib().RetrieveHdl( "CubeField" );

	const float halfW = 0.5f * static_cast<float>( CubeFieldCountX - 1 ) * CubeFieldSpacing;
	const float halfH = 0.5f * static_cast<float>( CubeFieldCountY - 1 ) * CubeFieldSpacing;

	int32_t index = 0;
	for ( int32_t gy = 0; gy < CubeFieldCountY; ++gy )
	{
		for ( int32_t gx = 0; gx < CubeFieldCountX; ++gx )
		{
			const float x = ( static_cast<float>( gx ) * CubeFieldSpacing ) - halfW;
			const float y = ( static_cast<float>( gy ) * CubeFieldSpacing ) - halfH;

			OscillatingCube& cube = m_cubeField[ index ];
			cube.phase = ( x + y ) * CubeFieldOscWaveNumber; // Traveling-wave look across the grid

			const float topZ = CubeFieldTopZ( 0.0f, cube.phase );
			const float centerZ = topZ - ( 0.5f * CubeFieldCubeSize );

			Entity* ent = new Entity();
			ent->name = "cube_field_" + std::to_string( index );
			CreateEntityBounds( boxModelHdl, *ent );
			ent->materialHdl = cubeMaterial;
			ent->SetScale( vec3f( CubeFieldCubeSize ) );
			ent->SetOrigin( vec3f( x, y, centerZ ) );
			ent->SetFlag( ENT_FLAG_NO_MINIMAP ); // minimapFloor already covers the ground there
			ent->SetFlag( ENT_FLAG_NO_SHADOWS );
			entities.push_back( ent );
			cube.entity = ent;

			cube.particle = m_cubeParticleSystem.Alloc( ent );
			cube.particle->Reset( vec2f( x, y ) ); // Static in XY -- never kicked/forced

			++index;
		}
	}
}


void FlowScene::UpdateCubeField()
{
	const float t = TotalTimeSeconds();

	for ( int32_t i = 0; i < CubeFieldCount; ++i )
	{
		OscillatingCube& cube = m_cubeField[ i ];
		const float topZ = CubeFieldTopZ( t, cube.phase );
		const float centerZ = topZ - ( 0.5f * CubeFieldCubeSize );
		const vec2f pos = cube.particle->GetPosition();
		cube.entity->SetOrigin( vec3f( pos.x, pos.y, centerZ ) );
	}
}


void FlowScene::Init()
{
	const float cameraYaw = 0.5f * PI;

	mainCamera->SetPosition( vec3f( 0.0f, 0.0f, 20.0f ) );
	mainCamera->SetAngles( vec3f( 0.0f, 0.0f, 0.0f ) );
	mainCamera->Pan( cameraYaw );
	mainCamera->Tilt( 0.5f * PI - Radians( 15.0f ) );

	// Sets the minimap orthogonal to grid
	{
		const float halfExtent = 0.5f * static_cast<float>( GridWidth ) * TileSize;
		const float minimapHeight = halfExtent * 1.1f; // Small margin so the border isn't clipped at the frame edge

		minimapCamera.SetPosition( vec3f( 0.0f, 0.0f, minimapHeight ) );
		minimapCamera.SetAngles( vec3f( 0.0f, 0.0f, 0.0f ) );
		minimapCamera.Pan( cameraYaw );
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

	// Shared 1x1 quad (circle VFX) -- used by the particle test sprite below and
	// by the ping effect that appears above each snake's exposed tail segment.
	Model unitQuad;
	{
		vec2f quadOrigin( 0.0f, 0.0f );
		vec2f quadSize( 1.0f, 1.0f );
		CreateQuadSurface2D( unitQuad, "Particle_circle_01", quadOrigin, quadSize );
	}
	const hdl_t unitQuadHdl = ModelLib().Add( "snakeUnitParticleQuad", unitQuad );

	// Floor
	{
		// Main view ground is now the oscillating cube field (see SpawnCubeField,
		// called below once unitBoxHdl exists) instead of a flat textured plane.

		// Cheap unlit stand-in for the floor on the minimap -- same box, no grid texture/lighting.
		Entity* minimapFloor = new Entity();
		minimapFloor->name = "snake_minimap_floor";
		CreateEntityBounds( unitFloorHdl, *minimapFloor );
		minimapFloor->materialHdl = MaterialLib().RetrieveHdl( "MinimapFloor" );
		minimapFloor->SetScale( vec3f( GridWidth * TileSize, GridHeight * TileSize, 0.1f ) );
		minimapFloor->SetOrigin( vec3f( 0.0f, 0.0f, -0.05f ) );
		minimapFloor->SetFlag( ENT_FLAG_MINIMAP_ONLY );
		minimapFloor->SetFlag( ENT_FLAG_NO_SHADOWS );

		entities.push_back( minimapFloor );

		// Refraction glass pane over the cube field, right at the same surface
		// height (z == 0) the floor used to sit at -- snakes keep resting at the
		// same height as before, now on top of the glass instead of the old
		// textured plane. Own material so it can be tuned independently of the
		// snake "Glass".
		Entity* cubeFieldGlass = new Entity();
		cubeFieldGlass->name = "snake_cube_field_glass";
		CreateEntityBounds( unitFloorHdl, *cubeFieldGlass );
		cubeFieldGlass->materialHdl = MaterialLib().RetrieveHdl( "CubeFieldGlass" );
		cubeFieldGlass->SetScale( vec3f( GridWidth * TileSize, GridHeight * TileSize, 0.1f ) );
		cubeFieldGlass->SetOrigin( vec3f( 0.0f, 0.0f, -0.05f ) );
		cubeFieldGlass->SetFlag( ENT_FLAG_NO_MINIMAP ); // minimapFloor covers the ground on the minimap
		cubeFieldGlass->SetFlag( ENT_FLAG_NO_SHADOWS );

		entities.push_back( cubeFieldGlass );
	}

	SpawnCubeField( unitBoxHdl );

	// Border
	{
		constexpr float BorderRampWidth = 3.0f;
		constexpr float BorderTrimWidth = 500.0f;
		constexpr float BorderHeight = 3.0f;
		constexpr float BorderThickness = 0.3f;
		constexpr float BorderBaseZ = -0.1f;

		// Grid edge where border meets the floor
		const float innerHalfW = 0.5f * GridWidth * TileSize;
		const float innerHalfH = 0.5f * GridHeight * TileSize;
		const float outerMargin = BorderRampWidth + BorderTrimWidth;

		const float theta = Degrees( std::atan2( BorderHeight, BorderRampWidth ) );
		const float slopeLength = std::sqrt( ( BorderRampWidth * BorderRampWidth ) + ( BorderHeight * BorderHeight ) );

		const float alongLengthNS = ( GridWidth * TileSize ) + ( 2.0f * outerMargin );
		const float alongLengthEW = ( GridHeight * TileSize ) + ( 2.0f * outerMargin );
		
		// North Border
		AddBorderBox( unitBoxHdl,
			vec3f( 0.0f, innerHalfH + ( 0.5f * BorderRampWidth ), 0.5f * BorderHeight ),
			vec3f( alongLengthNS, slopeLength, BorderThickness ),
			vec3f( theta, 0.0f, 0.0f ) );

		// South Border
		AddBorderBox( unitBoxHdl,
			vec3f( 0.0f, -( innerHalfH + ( 0.5f * BorderRampWidth ) ), 0.5f * BorderHeight ),
			vec3f( alongLengthNS, slopeLength, BorderThickness ),
			vec3f( 180.0f - theta, 0.0f, 0.0f ) );

		// East Border
		AddBorderBox( unitBoxHdl,
			vec3f( innerHalfW + ( 0.5f * BorderRampWidth ), 0.0f, 0.5f * BorderHeight ),
			vec3f( slopeLength, alongLengthEW, BorderThickness ),
			vec3f( 0.0f, -theta, 0.0f ) );

		// West Border
		AddBorderBox( unitBoxHdl,
			vec3f( -( innerHalfW + ( 0.5f * BorderRampWidth ) ), 0.0f, 0.5f * BorderHeight ),
			vec3f( slopeLength, alongLengthEW, BorderThickness ),
			vec3f( 0.0f, 180.0f + theta, 0.0f ) );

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
		particleEntity = new Sprite();
		particleEntity->particle = m_snakeParticleSystem.Alloc( particleEntity );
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
		particleEntity->SetOrigin( vec3f( 2.0f, 0.0f, 1.0f ) );
		particleEntity->SetFlag( ENT_FLAG_NO_SHADOWS );
		entities.push_back( particleEntity );
	}

	SpawnSnakes( unitSphereHdl, unitBoxHdl, unitQuadHdl );
	SpawnAttachBurst( unitQuadHdl );

	// Camera minimap indicator
	{
		for ( int32_t i = 0; i < 4; ++i )
		{
			Entity* bar = new Entity();
			bar->name = "camera_viewport_indicator";
			CreateEntityBounds( unitBoxHdl, *bar );
			bar->materialHdl = MaterialLib().RetrieveHdl( "ViewportIndicator" );
			bar->SetFlag( ENT_FLAG_MINIMAP_ONLY );
			bar->SetFlag( ENT_FLAG_NO_SHADOWS );
			entities.push_back( bar );
			viewportIndicatorBars[ i ] = bar;
		}
	}

	ResetGame();

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i ) {
		m_snakePool[ i ].SyncSubcomponents( 0.0f, *mainCamera );
	}

	UpdateMinimap();
}


void FlowScene::SpawnSnakes( const hdl_t sphereModelHdl, const hdl_t minimapRectModelHdl, const hdl_t pingModelHdl )
{
	const float segRadius = TileSize * 0.4f;

	const float halfW = 0.5f * static_cast<float>( GridWidth - 1 ) * TileSize;
	const float halfH = 0.5f * static_cast<float>( GridHeight - 1 ) * TileSize;

	UniformSamplerGen placementSampler;
	placementSampler.AddRange( vec3f( -halfW, -halfH, 0.0f ), vec3f( halfW, halfH, 0.0f ) );

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& seg = m_snakePool[ i ];
		seg.particle = m_snakeParticleSystem.Alloc( &seg );
		seg.chainId = i;
		seg.name = "snake_" + std::to_string( i );
		CreateEntityBounds( sphereModelHdl, seg );
		seg.materialHdl = MaterialLib().RetrieveHdl( "Glass" );
		seg.SetScale( vec3f( TileSize * 0.4f ) );
		seg.SetFlag( ENT_FLAG_NO_MINIMAP ); // The flat minimapRect stands in for this on the minimap
		seg.SetFlag( ENT_FLAG_NO_SHADOWS );
		entities.push_back( &seg );

		Entity* segInner = new Entity();
		segInner->name = "snake_core_" + std::to_string( i );
		CreateEntityBounds( sphereModelHdl, *segInner );
		segInner->materialHdl = MaterialLib().RetrieveHdl( "GlassCore" );
		segInner->SetScale( vec3f( TileSize * 0.4f * 0.55f ) );
		segInner->SetFlag( ENT_FLAG_NO_MINIMAP );
		segInner->SetFlag( ENT_FLAG_NO_SHADOWS );
		entities.push_back( segInner );
		seg.inner = segInner;

		Entity* segMinimapRect = new Entity();
		segMinimapRect->name = "snake_minimap_rect_" + std::to_string( i );
		CreateEntityBounds( minimapRectModelHdl, *segMinimapRect );
		segMinimapRect->materialHdl = MaterialLib().RetrieveHdl( "MinimapSnakeRect" );
		segMinimapRect->SetScale( vec3f( 2.0f * TileSize * Snake::Radius ) ); // Unit box -> small cube matching the sphere's footprint
		segMinimapRect->SetFlag( ENT_FLAG_MINIMAP_ONLY );
		segMinimapRect->SetFlag( ENT_FLAG_NO_SHADOWS );
		entities.push_back( segMinimapRect );
		seg.minimapRect = segMinimapRect;

		// Ping effect -- only shown (see SyncSubcomponents) while this segment is
		// an exposed tail, main view only.
		Sprite* segPing = new Sprite();
		segPing->particle = m_pingParticleSystem.Alloc( segPing );
		segPing->name = "snake_ping_" + std::to_string( i );
		CreateEntityBounds( pingModelHdl, *segPing );
		segPing->frameMaterials =
		{
			MaterialLib().RetrieveHdl( "Ping_circle_01" ),
			MaterialLib().RetrieveHdl( "Ping_circle_02" ),
			MaterialLib().RetrieveHdl( "Ping_circle_03" ),
			MaterialLib().RetrieveHdl( "Ping_circle_04" ),
			MaterialLib().RetrieveHdl( "Ping_circle_05" ),
		};
		segPing->materialHdl = segPing->frameMaterials[ 0 ];
		segPing->SetScale( vec3f( 3.0f ) ); // 3x the base 1x1 quad
		segPing->SetFlag( ENT_FLAG_NO_MINIMAP ); // Main view only
		segPing->SetFlag( ENT_FLAG_NO_SHADOWS );
		entities.push_back( segPing );
		seg.pingEffect = segPing;

		seg.lead = nullptr;
		seg.tail = nullptr;

		if ( i == 0 )
		{
			// The player — a single segment under keyboard control. ResetGame()
			// positions it at the stage center.
			seg.name = "snake_head";
			seg.controlMode = SNAKE_CONTROL_MODE_KEYBOARD;
			playerSnake = &seg;
		}
		else
		{
			seg.controlMode = SNAKE_CONTROL_MODE_HUNT; // No hunting movement until the game starts (see Update())

			const vec2f spawnPos = placementSampler.Sample2D();
			const vec3f spawnWorldPos = vec3f( spawnPos.x, spawnPos.y, segRadius );
			seg.particle->Reset( spawnPos );
			seg.SetOrigin( spawnWorldPos );
			seg.inner->SetOrigin( spawnWorldPos );
		}
	}
}


void FlowScene::FindClosestSnakes()
{
	// No grid build here -- this runs right after the last substep's
	// ApplyCollisionForces, so m_snakeGrid is already built from (nearly)
	// current positions. Rebuilding a second grid just for this query would be
	// redundant: same points, same cell layout, built moments apart.
	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& searcher = m_snakePool[ i ];

		if ( ( searcher.controlMode != SNAKE_CONTROL_MODE_HUNT ) || ( searcher.lead != nullptr ) )
		{
			searcher.closestSnake = nullptr; // Already attached to someone's tail — no longer hunting
			continue;
		}

		// The one candidate that must never be picked is the searcher's own exposed
		// tail (itself, if it has no followers yet) -- every other candidate belongs
		// to a different chain, so there's nothing else to exclude beyond requiring
		// an exposed tail end (next == nullptr).
		Snake* ownTail = &searcher;
		while ( ownTail->tail != nullptr ) {
			ownTail = ownTail->tail;
		}

		auto isValid = [ ownTail ]( Snake* candidate )
		{
			return ( candidate->tail == nullptr ) && ( candidate != ownTail );
		};

		Snake* closest = nullptr;
		float closestDistSq = 0.0f;
		searcher.closestSnake = m_snakeGrid.FindNearest( searcher.GetOrigin().xy, isValid, closest, closestDistSq ) ? closest : nullptr;
	}
}


void FlowScene::ConnectNeighboringSnakes()
{
	const float touchDistance = 2.0f * TileSize * Snake::Radius;

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];
		if ( ( snake.controlMode != SNAKE_CONTROL_MODE_HUNT ) || ( snake.lead != nullptr ) ) {
			continue;
		}

		Snake* target = ResolveHuntTarget( snake );
		if ( target == nullptr ) {
			continue;
		}

		if ( ( target->GetOrigin().xy - snake.GetOrigin().xy ).Length() <= touchDistance )
		{
			snake.lead = target;
			target->tail = &snake;
			snake.controlMode = SNAKE_CONTROL_MODE_FOLLOW;
			snake.particle->Stop();

			for ( Snake* node = &snake; node != nullptr; node = node->tail ) {
				node->chainId = target->chainId;
			}

			--m_chainCount; // snake's chain and target's chain just merged into one

			TriggerAttachBurst( snake.GetOrigin().xy );
		}
	}
}


void FlowScene::ApplyKeyboardForce( Snake& snake )
{
	if ( ( m_keyboardMovementDelta.x != 0.0f ) || ( m_keyboardMovementDelta.y != 0.0f ) )
	{
		const vec2f inputDir = Normalize( m_keyboardMovementDelta );
		snake.particle->ApplyForce( inputDir * Acceleration );
	}
}


void FlowScene::ApplyHuntingForces()
{
	const float segRadius = TileSize * Snake::Radius;
	const float touchDistance = 2.0f * segRadius;
	const float slowingRadius = 4.0f * touchDistance; // Start braking well before contact
	const float maxSpeed = Acceleration / LinearDrag;  // Natural top speed under pure seek + drag

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];
		if ( ( snake.controlMode != SNAKE_CONTROL_MODE_HUNT ) || ( snake.lead != nullptr ) ) {
			continue;
		}

		Snake* target = ResolveHuntTarget( snake );
		if ( target == nullptr ) {
			continue;
		}

		const vec2f toTarget = target->GetOrigin().xy - snake.GetOrigin().xy;
		const float dist = toTarget.Length();
		if ( dist < Epsilon ) {
			continue;
		}

		const vec2f dir = toTarget * ( 1.0f / dist );
		const float desiredSpeed = Min( maxSpeed, maxSpeed * ( dist / slowingRadius ) );
		const vec2f desiredVelocity = dir * desiredSpeed;

		snake.particle->ApplyForce( ( desiredVelocity - snake.particle->GetVelocity() ) * LinearDrag );
	}
}


void FlowScene::ApplySpringForces()
{
	const float segRadius = TileSize * Snake::Radius;
	const float restLength = 2.0f * segRadius;

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];
		if ( snake.lead == nullptr ) {
			continue;
		}

		Snake& leader = *snake.lead;

		const vec2f toLeader = leader.GetOrigin().xy - snake.GetOrigin().xy;
		const float dist = toLeader.Length();
		const vec2f dir = ( dist > Epsilon ) ? ( toLeader * ( 1.0f / dist ) ) : vec2f( 1.0f, 0.0f );

		const float stretch = dist - restLength;
		const float stretchRate = Dot( leader.particle->GetVelocity() - snake.particle->GetVelocity(), dir );
		const float forceMag = ( SpringStiffness * stretch ) + ( SpringDamping * stretchRate );

		const vec2f force = dir * forceMag;

		snake.particle->ApplyForce( force );

		if ( leader.lead != nullptr ) {
			leader.particle->ApplyForce( force * -1.0f );
		}
	}
}


void FlowScene::BuildSnakeGrid()
{
	const vec2f gridOrigin = vec2f( -0.5f * GridWidth * TileSize, -0.5f * GridHeight * TileSize );

	m_snakeGrid.Build( SnakeSegmentCount, TileSize, GridWidth, GridHeight, gridOrigin,
		[ this ]( const int32_t i, vec2f& outPoint, Snake*& outItem )
		{
			outPoint = m_snakePool[ i ].GetOrigin().xy;
			outItem = &m_snakePool[ i ];
		} );
}


void FlowScene::ApplyCollisionForces()
{
	// `m_snakeGrid` lags a little bit, but the collision forces don't need high-accuracy
	const float segRadius = TileSize * 0.4f;
	const float collisionDistance = 2.0f * segRadius;

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& currentSnake = m_snakePool[ i ];
		const vec2f currentSnakePos = currentSnake.GetOrigin().xy;

		int32_t cx, cy;
		m_snakeGrid.CellCoords( currentSnakePos, cx, cy );

		auto visit = [ & ]( Snake* candidate, const vec2f& candidatePos )
		{
			if ( candidate <= &currentSnake ) {
				return;
			}

			// Snakes are already part of the same chain
			if ( candidate->chainId == currentSnake.chainId ) {
				return;
			}

			const vec2f delta = ( candidatePos - currentSnakePos );
			const float dist = delta.Length();
			if ( dist >= collisionDistance ) {
				return;
			}

			const vec2f dir = ( dist > Epsilon ) ? ( delta * ( 1.0f / dist ) ) : vec2f( 1.0f, 0.0f );

			// Penalty-based repulsion with damping, same shape as the Hookean
			// spring but one-sided: only ever pushes apart, never pulls together.
			// closingRate is positive while the overlap is still increasing.
			const float overlap = collisionDistance - dist;
			const float closingRate = -Dot( candidate->particle->GetVelocity() - currentSnake.particle->GetVelocity(), dir );
			const float forceMag = Max( 0.0f, ( CollisionStiffness * overlap ) + ( CollisionDamping * closingRate ) );

			const vec2f force = dir * forceMag; // Pushes candidate away from a along +dir

			currentSnake.particle->ApplyForce( force * -1.0f );
			candidate->particle->ApplyForce( force );
		};

		for ( int32_t ny = cy - 1; ny <= cy + 1; ++ny ) {
			for ( int32_t nx = cx - 1; nx <= cx + 1; ++nx ) {
				m_snakeGrid.ForEachInCell( nx, ny, visit );
			}
		}
	}
}


void FlowScene::ApplyDrag()
{
	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];
		snake.particle->ApplyForce( snake.particle->GetVelocity() * -LinearDrag );
	}
}


void FlowScene::ApplyGridBounds()
{
	const float segRadius = TileSize * Snake::Radius;
	const float clampHalfW = ( 0.5f * GridWidth * TileSize ) - segRadius;
	const float clampHalfH = ( 0.5f * GridHeight * TileSize ) - segRadius;

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];

		const vec3f origin = snake.GetOrigin();
		const float clampedX = Clamp( origin.x, -clampHalfW, clampHalfW );
		const float clampedY = Clamp( origin.y, -clampHalfH, clampHalfH );

		if ( ( clampedX != origin.x ) || ( clampedY != origin.y ) )
		{
			snake.SetOrigin( vec3f( clampedX, clampedY, origin.z ) );
			snake.particle->SetPosition( vec2f( clampedX, clampedY ) );

			vec2f vel = snake.particle->GetVelocity();
			if ( clampedX != origin.x ) {
				vel.x = 0.0f;
			}
			if ( clampedY != origin.y ) {
				vel.y = 0.0f;
			}
			snake.particle->Kick( vel );
		}
	}
}


void FlowScene::ExplodeSnake()
{
	const float halfW = 0.5f * static_cast<float>( GridWidth - 1 ) * TileSize;
	const float halfH = 0.5f * static_cast<float>( GridHeight - 1 ) * TileSize;

	UniformSamplerGen spawnPointSampler;
	spawnPointSampler.AddRange( vec3f( -halfW, -halfH, 0.0f ), vec3f( halfW, halfH, 0.0f ) );

	m_chainCount = SnakeSegmentCount;

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];

		snake.lead = nullptr;
		snake.tail = nullptr;
		snake.chainId = i;

		// Don't move the player
		if ( snake.controlMode == SNAKE_CONTROL_MODE_KEYBOARD ) {
			continue;
		}

		snake.controlMode = SNAKE_CONTROL_MODE_HUNT;

		const vec2f spawnPoint = spawnPointSampler.Sample2D();
		const vec2f toSpawnPoint = spawnPoint - snake.GetOrigin().xy;
		const float dist = toSpawnPoint.Length();
		const vec2f dir = ( dist > Epsilon ) ? ( toSpawnPoint * ( 1.0f / dist ) ) : vec2f( 1.0f, 0.0f );

		snake.particle->Kick( dir * ExplosionSpeed );
	}
}


void FlowScene::ReadKeyboard()
{
	if( g_window.input.IsKeyPressed( KEY_SPACE ) && ( m_gameState == GAME_STATE_PENDING ) )
	{
		m_gameState = GAME_STATE_PLAYING;
	}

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


void FlowScene::UpdateCamera( const float dt )
{
	if( ( m_keyboardMovementDelta.x != 0.0f ) || ( m_keyboardMovementDelta.y != 0.0f ) )
	{
		const vec2f dir = Normalize( m_keyboardMovementDelta );
		const vec4f origin = mainCamera->GetOrigin();

		const float halfW = 0.5f * static_cast<float>( GridWidth ) * TileSize;
		const float halfH = 0.5f * static_cast<float>( GridHeight ) * TileSize;

		const float newX = Clamp( origin.x + ( dir.x * CameraPanSpeed * dt ), -halfW, halfW );
		const float newY = Clamp( origin.y + ( dir.y * CameraPanSpeed * dt ), -halfH, halfH );

		mainCamera->SetPosition( vec3f( newX, newY, origin.z ) );
	}

	const float scroll = g_window.input.GetMouse().ScrollDelta();
	if ( scroll != 0.0f )
	{
		const int32_t step = ( scroll > 0.0f ) ? -1 : 1;
		const int32_t newZoomLevel = Clamp( static_cast<int32_t>( m_cameraZoomLevel ) + step, 0, CAMERA_ZOOM_LEVEL_COUNT - 1 );
		m_cameraZoomLevel = static_cast<CameraZoomLevel_t>( newZoomLevel );

		const vec4f origin = mainCamera->GetOrigin();
		mainCamera->SetPosition( vec3f( origin.x, origin.y, CameraZoomHeights[ m_cameraZoomLevel ] ) );
	}
}


void FlowScene::UpdateMinimap()
{
	const vec4f camOrigin = mainCamera->GetOrigin();

	const float halfFieldExtent = 0.5f * static_cast<float>( GridWidth ) * TileSize;
	const float footprintScale = halfFieldExtent / CameraZoomHeights[ CAMERA_ZOOM_LEVEL_COUNT - 1 ];
	const float half = CameraZoomHeights[ m_cameraZoomLevel ] * footprintScale;

	const float thickness = ViewportIndicatorThickness;
	const float barLength = ( 2.0f * half ) + thickness;
	const float z = 0.05f; // Lifted avobe floor

	viewportIndicatorBars[ 0 ]->SetScale( vec3f( barLength, thickness, 0.05f ) );
	viewportIndicatorBars[ 0 ]->SetOrigin( vec3f( camOrigin.x, camOrigin.y + half, z ) );

	viewportIndicatorBars[ 1 ]->SetScale( vec3f( barLength, thickness, 0.05f ) );
	viewportIndicatorBars[ 1 ]->SetOrigin( vec3f( camOrigin.x, camOrigin.y - half, z ) );

	viewportIndicatorBars[ 2 ]->SetScale( vec3f( thickness, barLength, 0.05f ) );
	viewportIndicatorBars[ 2 ]->SetOrigin( vec3f( camOrigin.x + half, camOrigin.y, z ) );

	viewportIndicatorBars[ 3 ]->SetScale( vec3f( thickness, barLength, 0.05f ) );
	viewportIndicatorBars[ 3 ]->SetOrigin( vec3f( camOrigin.x - half, camOrigin.y, z ) );
}


void FlowScene::UpdatePlaying( const float dt )
{
	const float subDt = GetPhysicsStepDeltaTime( dt );

	// Built once even though physics updates the motion
	// It serves as more as a heuristic for collision since movement should be slight per update
	BuildSnakeGrid();

	for ( int32_t step = 0; step < PhysicsSteps; ++step )
	{
		// Physics can cause snakes to attach
		ConnectNeighboringSnakes();

		ApplyHuntingForces();
		ApplySpringForces();
		ApplyCollisionForces();
		ApplyDrag();

		m_snakeParticleSystem.Integrate( subDt );

		ApplyGridBounds();
	}

	particleEntity->Tick( dt );

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i ) {
		m_snakePool[ i ].SyncSubcomponents( dt, *mainCamera );
	}

	if ( m_chainCount == 1 )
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
	const float subDt = GetPhysicsStepDeltaTime( dt );

	for ( int32_t step = 0; step < PhysicsSteps; ++step )
	{
		ApplyDrag();

		m_snakeParticleSystem.Integrate( subDt );

		ApplyGridBounds();
	}

	particleEntity->Tick( dt );

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i ) {
		m_snakePool[ i ].SyncSubcomponents( dt, *mainCamera );
	}

	m_explodingTimer -= dt;
	if ( m_explodingTimer <= 0.0f ) {
		ResetGame();
	}
}


void FlowScene::Update()
{
	const float dt = DeltaTime();

	ReadKeyboard();

	UpdateCamera( dt );
	UpdateMinimap();

	// Neither ever has a force applied -- integrating is a no-op pass-through,
	// kept for consistency with how every entity-with-a-particle is driven.
	m_pingParticleSystem.Integrate( dt );
	m_cubeParticleSystem.Integrate( dt );

	UpdateCubeField();
	UpdateAttachBurst( dt );

	switch ( m_gameState )
	{
		case GAME_STATE_PLAYING:
			UpdatePlaying( dt );
			break;

		case GAME_STATE_EXPLODING:
			UpdateExploding( dt );
			break;
	}
}
