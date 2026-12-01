#include "snakeScene.h"
#include "../../src/globals/assetDefs.h"

#include <string>
#include <cmath>

extern Window g_window;


/////////////////////////////
//          Sprite          //
/////////////////////////////
Sprite* Sprite::SpawnPingSprite( const hdl_t pingModelHdl, ParticleSystem& pingParticleSystem, const int32_t index, Scene& scene )
{
	Sprite* sprite = new Sprite();
	sprite->particle = pingParticleSystem.Alloc( sprite );
	sprite->name = "snake_ping_" + std::to_string( index );
	scene.CreateEntityBounds( pingModelHdl, *sprite );
	sprite->frameMaterials =
	{
		MaterialLib().RetrieveHdl( "Ping_circle_01" ),
		MaterialLib().RetrieveHdl( "Ping_circle_02" ),
		MaterialLib().RetrieveHdl( "Ping_circle_03" ),
		MaterialLib().RetrieveHdl( "Ping_circle_04" ),
		MaterialLib().RetrieveHdl( "Ping_circle_05" ),
	};
	sprite->materialHdl = sprite->frameMaterials[ 0 ];
	sprite->scaleOverTime = true;
	sprite->scaleMinSize = 2.0f;
	sprite->scaleMaxSize = 4.0f;
	sprite->scaleDuration = 1.0f;
	sprite->SetScale( vec3f( sprite->scaleMinSize ) );
	sprite->SetFlag( ENT_FLAG_NO_MINIMAP );
	sprite->SetFlag( ENT_FLAG_NO_SHADOWS );
	scene.entities.push_back( sprite );
	scene.commitList.push_back( sprite );

	return sprite;
}


bool Sprite::TickAnimations( const float dt )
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


void Sprite::TickTransforms( const float dt )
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


/////////////////////////////
//           Board         //
/////////////////////////////
void FlowBoard::AddBorderBox( const hdl_t boxModelHdl, const vec3f& origin, const vec3f& scale, const vec3f& rotationDegrees, Scene& scene )
{
	Entity* box = new Entity();
	box->name = "snake_border";
	scene.CreateEntityBounds( boxModelHdl, *box );
	box->materialHdl = MaterialLib().RetrieveHdl( "Border" );
	box->SetScale( scale );
	box->SetRotation( rotationDegrees );
	box->SetOrigin( origin );
	box->SetFlag( ENT_FLAG_NO_SHADOWS );
	scene.entities.push_back( box );
	scene.commitList.push_back( box );
}


void FlowBoard::SpawnBorder( const hdl_t boxModelHdl, const float tileSize, Scene& scene )
{
	constexpr float BorderRampWidth = 3.0f;
	constexpr float BorderTrimWidth = 500.0f;
	constexpr float BorderHeight = 3.0f;
	constexpr float BorderThickness = 0.3f;
	constexpr float BorderBaseZ = -0.1f;

	// Grid edge where border meets the floor
	const float innerHalfW = 0.5f * SnakeSceneGridWidth * tileSize;
	const float innerHalfH = 0.5f * SnakeSceneGridHeight * tileSize;
	const float outerMargin = BorderRampWidth + BorderTrimWidth;

	const float theta = Degrees( std::atan2( BorderHeight, BorderRampWidth ) );
	const float slopeLength = std::sqrt( ( BorderRampWidth * BorderRampWidth ) + ( BorderHeight * BorderHeight ) );

	const float alongLengthNS = ( SnakeSceneGridWidth * tileSize ) + ( 2.0f * outerMargin );
	const float alongLengthEW = ( SnakeSceneGridHeight * tileSize ) + ( 2.0f * outerMargin );

	// North Border
	AddBorderBox( boxModelHdl,
		vec3f( 0.0f, innerHalfH + ( 0.5f * BorderRampWidth ), 0.5f * BorderHeight ),
		vec3f( alongLengthNS, slopeLength, BorderThickness ),
		vec3f( theta, 0.0f, 0.0f ), scene );

	// South Border
	AddBorderBox( boxModelHdl,
		vec3f( 0.0f, -( innerHalfH + ( 0.5f * BorderRampWidth ) ), 0.5f * BorderHeight ),
		vec3f( alongLengthNS, slopeLength, BorderThickness ),
		vec3f( 180.0f - theta, 0.0f, 0.0f ), scene );

	// East Border
	AddBorderBox( boxModelHdl,
		vec3f( innerHalfW + ( 0.5f * BorderRampWidth ), 0.0f, 0.5f * BorderHeight ),
		vec3f( slopeLength, alongLengthEW, BorderThickness ),
		vec3f( 0.0f, -theta, 0.0f ), scene );

	// West Border
	AddBorderBox( boxModelHdl,
		vec3f( -( innerHalfW + ( 0.5f * BorderRampWidth ) ), 0.0f, 0.5f * BorderHeight ),
		vec3f( slopeLength, alongLengthEW, BorderThickness ),
		vec3f( 0.0f, 180.0f + theta, 0.0f ), scene );

	const float trimOffsetNS = innerHalfH + BorderRampWidth + ( 0.5f * BorderTrimWidth );
	const float trimOffsetEW = innerHalfW + BorderRampWidth + ( 0.5f * BorderTrimWidth );
	const float trimZ = BorderHeight - ( 0.5f * BorderThickness );

	AddBorderBox( boxModelHdl, vec3f( 0.0f, trimOffsetNS, trimZ ), vec3f( alongLengthNS, BorderTrimWidth, BorderThickness ), vec3f( 0.0f ), scene ); // North
	AddBorderBox( boxModelHdl, vec3f( 0.0f, -trimOffsetNS, trimZ ), vec3f( alongLengthNS, BorderTrimWidth, BorderThickness ), vec3f( 0.0f ), scene ); // South
	AddBorderBox( boxModelHdl, vec3f( trimOffsetEW, 0.0f, trimZ ), vec3f( BorderTrimWidth, alongLengthEW, BorderThickness ), vec3f( 0.0f ), scene ); // East
	AddBorderBox( boxModelHdl, vec3f( -trimOffsetEW, 0.0f, trimZ ), vec3f( BorderTrimWidth, alongLengthEW, BorderThickness ), vec3f( 0.0f ), scene ); // West

	const float outerOffsetNS = innerHalfH + outerMargin;
	const float outerOffsetEW = innerHalfW + outerMargin;
	const float wallHeight = BorderHeight - BorderBaseZ;
	const float wallZ = 0.5f * ( BorderHeight + BorderBaseZ );

	AddBorderBox( boxModelHdl, vec3f( 0.0f, outerOffsetNS, wallZ ), vec3f( alongLengthNS, BorderThickness, wallHeight ), vec3f( 0.0f ), scene ); // North
	AddBorderBox( boxModelHdl, vec3f( 0.0f, -outerOffsetNS, wallZ ), vec3f( alongLengthNS, BorderThickness, wallHeight ), vec3f( 0.0f ), scene ); // South
	AddBorderBox( boxModelHdl, vec3f( outerOffsetEW, 0.0f, wallZ ), vec3f( BorderThickness, alongLengthEW, wallHeight ), vec3f( 0.0f ), scene ); // East
	AddBorderBox( boxModelHdl, vec3f( -outerOffsetEW, 0.0f, wallZ ), vec3f( BorderThickness, alongLengthEW, wallHeight ), vec3f( 0.0f ), scene ); // West
}


void FlowBoard::SpawnCubeField( const hdl_t boxModelHdl, Scene& scene )
{
	const hdl_t cubeMaterial = MaterialLib().RetrieveHdl( "CubeField" );

	const float halfW = 0.5f * static_cast<float>( CubeFieldCountX - 1 ) * CubeFieldSpacing;
	const float halfH = 0.5f * static_cast<float>( CubeFieldCountY - 1 ) * CubeFieldSpacing;

	int32_t index = 0;
	for( int32_t gy = 0; gy < CubeFieldCountY; ++gy )
	{
		for( int32_t gx = 0; gx < CubeFieldCountX; ++gx )
		{
			const float x = ( static_cast<float>( gx ) * CubeFieldSpacing ) - halfW;
			const float y = ( static_cast<float>( gy ) * CubeFieldSpacing ) - halfH;

			OscillatingCube& cube = m_cubeField[ index ];
			cube.phase = ( x + y ) * CubeFieldOscWaveNumber; // Traveling-wave across grid

			const float topZ = CubeFieldTopZ( 0.0f, cube.phase );
			const float centerZ = topZ - ( 0.5f * CubeFieldCubeSize );

			Entity* ent = new Entity();
			ent->name = "cube_field_" + std::to_string( index );
			scene.CreateEntityBounds( boxModelHdl, *ent );
			ent->materialHdl = cubeMaterial;
			ent->SetScale( vec3f( CubeFieldCubeSize ) );
			ent->SetOrigin( vec3f( x, y, centerZ ) );
			ent->SetFlag( ENT_FLAG_NO_MINIMAP );
			ent->SetFlag( ENT_FLAG_NO_SHADOWS );
			scene.entities.push_back( ent );
			scene.commitList.push_back( ent );
			cube.entity = ent;

			cube.particle = m_cubeParticleSystem.Alloc( ent );
			cube.particle->Reset( vec2f( x, y ) );

			++index;
		}
	}

	BuildCubeFieldGrid();
}


void FlowBoard::BuildCubeFieldGrid()
{
	const float halfW = 0.5f * static_cast<float>( CubeFieldCountX - 1 ) * CubeFieldSpacing;
	const float halfH = 0.5f * static_cast<float>( CubeFieldCountY - 1 ) * CubeFieldSpacing;
	const vec2f gridOrigin = vec2f( -halfW, -halfH );

	m_cubeFieldGrid.Build( CubeFieldCount, CubeFieldSpacing, CubeFieldCountX, CubeFieldCountY, gridOrigin,
		[ this ]( const int32_t i, vec2f& outPoint, OscillatingCube*& outItem )
		{
			outPoint = m_cubeField[ i ].entity->GetOrigin().xy;
			outItem = &m_cubeField[ i ];
		} );
}


void FlowBoard::ApplyCubePressForces( const float dt, SpatialGrid<Snake*>* snakeGrid )
{
	for( int32_t i = 0; i < CubeFieldCount; ++i )
	{
		OscillatingCube& cube = m_cubeField[ i ];
		const vec2f cubePos = cube.entity->GetOrigin().xy;

		int32_t cx, cy;
		snakeGrid->CellCoords( cubePos, cx, cy );

		auto visit = [ & ]( Snake* snake, const vec2f& snakePos )
			{
				const vec2f delta = snakePos - cubePos;
				const float distSq = ( delta.x * delta.x ) + ( delta.y * delta.y );
				if( distSq >= ( CubeFieldPressRadius * CubeFieldPressRadius ) )
				{
					return;
				}
				cube.pressAccel += CubeFieldPressForce; // pressDepth is a positive downward offset -- see UpdateCubeField()
			};

		for( int32_t ny = cy - 1; ny <= cy + 1; ++ny )
		{
			for( int32_t nx = cx - 1; nx <= cx + 1; ++nx )
			{
				snakeGrid->ForEachInCell( nx, ny, visit );
			}
		}
	}

	for( int32_t i = 0; i < CubeFieldCount; ++i )
	{
		OscillatingCube& cube = m_cubeField[ i ];

		cube.pressAccel += -CubeFieldPressStiffness * cube.pressDepth;
		cube.pressAccel += -CubeFieldPressDrag * cube.pressVelocity;

		cube.pressVelocity += dt * cube.pressAccel;
		cube.pressDepth += dt * cube.pressVelocity;
		cube.pressDepth = Clamp( cube.pressDepth, 0.0f, CubeFieldMaxPressDepth );

		cube.pressAccel = 0.0f;
	}
}


void FlowBoard::ApplyAttachBurstPress( const vec2f& origin, const int32_t gridRadius, const float kick )
{
	const float worldRadius = static_cast<float>( gridRadius ) * CubeFieldSpacing;

	int32_t centerCx, centerCy;
	m_cubeFieldGrid.CellCoords( origin, centerCx, centerCy );

	auto visit = [ & ]( OscillatingCube* cube, const vec2f& cubePos )
	{
		const float dist = ( cubePos - origin ).Length();
		if ( dist >= worldRadius ) {
			return;
		}
		const float t = dist / worldRadius;
		const float falloff = 0.5f * ( 1.0f + std::cos( t * PI ) );

		cube->pressVelocity += kick * falloff;
	};

	for ( int32_t cy = centerCy - gridRadius; cy <= centerCy + gridRadius; ++cy ) {
		for ( int32_t cx = centerCx - gridRadius; cx <= centerCx + gridRadius; ++cx ) {
			m_cubeFieldGrid.ForEachInCell( cx, cy, visit );
		}
	}
}


void FlowBoard::UpdateCubeField( Scene& scene )
{
	const float t = scene.TotalTimeSeconds();

	for( int32_t i = 0; i < CubeFieldCount; ++i )
	{
		OscillatingCube& cube = m_cubeField[ i ];
		const float topZ = CubeFieldTopZ( t, cube.phase );
		const float centerZ = ( topZ - ( 0.5f * CubeFieldCubeSize ) ) - cube.pressDepth; // Pushed down while a snake is overhead
		const vec2f pos = cube.particle->GetPosition();
		cube.entity->SetOrigin( vec3f( pos.x, pos.y, centerZ ) );
	}
}


void FlowBoard::Update( FlowScene* scene, const float dt )
{
	m_cubeParticleSystem.Integrate( dt );

	ApplyCubePressForces( dt, scene->GetSnakeGrid() );
	UpdateCubeField( *scene );
}


/////////////////////////////
//       EffectsManager    //
/////////////////////////////
void EffectsManager::SpawnAttachBurst( const hdl_t quadModelHdl )
{
	m_attachBurstQuadModelHdl = quadModelHdl;
	m_attachBursts.reserve( AttachBurstMaxConcurrent );
}


EffectsManager::AttachBurst& EffectsManager::AcquireAttachBurst( Scene& scene )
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
		scene.CreateEntityBounds( m_attachBurstQuadModelHdl, *ent );
		ent->materialHdl = starMaterials[ i % 9 ];
		ent->SetScale( vec3f( 2.0f ) );
		ent->SetFlag( ENT_FLAG_NO_MINIMAP );
		ent->SetFlag( ENT_FLAG_NO_SHADOWS );
		ent->SetFlag( ENT_FLAG_NO_DRAW );
		scene.entities.push_back( ent );
		scene.commitList.push_back( ent );

		Particle* particle = burst.particleSystem.Alloc( ent );
		particle->SetLifetime( AttachBurstDuration );
		particle->SetAlphaFadeLife( AttachBurstFadeStartLife );

		burst.particles[ i ].entity = ent;
		burst.particles[ i ].particle = particle;
	}

	return burst;
}


void EffectsManager::TriggerAttachBurst( const vec2f& origin, Scene& scene, FlowBoard& board )
{
	AttachBurst& burst = AcquireAttachBurst( scene );

	UniformSamplerGen dirSampler;
	dirSampler.AddRange( vec2f( -1.0f, -1.0f ), vec2f( 1.0f, 1.0f ) );

	UniformSamplerGen speedSampler;
	speedSampler.AddRange( AttachBurstSpeedMin, AttachBurstSpeedMax );

	const vec3f spawnOrigin = vec3f( origin.x, origin.y, AttachBurstHeight );
	const mat4x4f billboardOrientation = ComputeBillboardOrientation( vec3f( scene.mainCamera->GetOrigin().xyz ), spawnOrigin );

	for ( int32_t i = 0; i < AttachBurstCount; ++i )
	{
		AttachBurstParticle& particle = burst.particles[ i ];

		vec2f dir = dirSampler.Sample2D();
		const float len = dir.Length();
		dir = ( len > SnakeSceneEpsilon ) ? ( dir * ( 1.0f / len ) ) : vec2f( 1.0f, 0.0f );

		const float speed = speedSampler.Sample();

		particle.particle->Reset( origin );
		particle.particle->Kick( dir * speed );
		particle.entity->ClearFlag( ENT_FLAG_NO_DRAW );
		particle.entity->SetOrigin( spawnOrigin );
		particle.entity->SetOrientation( billboardOrientation );
		particle.entity->alpha = 1.0f;
		scene.commitList.push_back( particle.entity ); // Flag + alpha change -- needs a full recommit, not just a matrix update
	}

	burst.timer = 0.0f;

	board.ApplyAttachBurstPress( origin, AttachBurstPressGridRadius, AttachBurstPressKick );
}


void EffectsManager::Update( const float dt, Scene& scene )
{
	// Non-spring systems can take larger time-steps
	m_pingParticleSystem.Integrate( dt );

	const vec3f cameraPos = vec3f( scene.mainCamera->GetOrigin().xyz );

	for ( AttachBurst& burst : m_attachBursts )
	{
		if ( burst.timer >= AttachBurstDuration ) {
			continue;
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
			particle.entity->SetOrientation( ComputeBillboardOrientation( cameraPos, particle.entity->GetOrigin() ) );
		}

		burst.timer += dt;
		if ( burst.timer >= AttachBurstDuration )
		{
			for ( int32_t i = 0; i < AttachBurstCount; ++i )
			{
				Entity* ent = burst.particles[ i ].entity;
				ent->SetFlag( ENT_FLAG_NO_DRAW );
				scene.commitList.push_back( ent );
			}
		}
	}
}


/////////////////////////////
//       FlowScene         //
/////////////////////////////
void FlowScene::ResetGame()
{
	if( EnablePlayerControl )
	{
		const vec2f startPos = vec2f( 0.0f, 0.0f );
		const float segRadius = TileSize * Snake::Radius;

		m_playerSnake->particle->Reset( startPos );
		const vec3f headWorldPos = vec3f( startPos.x, startPos.y, segRadius );
		m_playerSnake->SetOrigin( headWorldPos );
		m_playerSnake->inner->SetOrigin( headWorldPos );
	}

	m_gameState = GAME_STATE_PENDING;
}


void FlowScene::Init()
{
	const float cameraYaw = 0.5f * PI;

	mainCamera->SetPosition( vec3f( 0.0f, 0.0f, 20.0f ) );
	mainCamera->SetAngles( vec3f( 0.0f, 0.0f, 0.0f ) );
	mainCamera->Pan( cameraYaw );
	mainCamera->Tilt( 0.5f * PI - Radians( 15.0f ) );

	Model unitFloor;
	CreateBoxSurface( unitFloor, "SnakeFloor", vec3f( 0.0f, 0.0f, 0.0f ), 1.0f );

	// Repeats grid texture
	for ( auto& vertex : unitFloor.surfs[ 0 ].vertices )
	{
		vertex.uv0.x *= static_cast<float>( SnakeSceneGridWidth );
		vertex.uv0.y *= static_cast<float>( SnakeSceneGridHeight );
	}
	const hdl_t unitFloorHdl = ModelLib().Add( "snakeUnitFloor", unitFloor );

	Model unitSphere;
	CreateSphereSurface( unitSphere, "Glass", vec3f( 0.0f, 0.0f, 0.0f ), 1.0f );
	const hdl_t unitSphereHdl = ModelLib().Add( "snakeUnitSphere", unitSphere );

	Model unitBox;
	CreateBoxSurface( unitBox, "Border", vec3f( 0.0f, 0.0f, 0.0f ), 1.0f );
	const hdl_t unitBoxHdl = ModelLib().Add( "snakeUnitBorderBox", unitBox );

	// Shared 1x1 quad (circle VFX) -- used by the ping effect that appears above
	// each snake's exposed tail segment, and by the attach-burst explosion.
	Model unitQuad;
	{
		vec2f quadOrigin( 0.0f, 0.0f );
		vec2f quadSize( 1.0f, 1.0f );
		CreateQuadSurface2D( unitQuad, "Particle_circle_01", quadOrigin, quadSize );
	}
	const hdl_t unitQuadHdl = ModelLib().Add( "snakeUnitParticleQuad", unitQuad );

	// Floor
	{
		Entity* minimapFloor = new Entity();
		minimapFloor->name = "snake_minimap_floor";
		CreateEntityBounds( unitFloorHdl, *minimapFloor );
		minimapFloor->materialHdl = MaterialLib().RetrieveHdl( "MinimapFloor" );
		minimapFloor->alpha = 1.0f; // Minimap uses unlit Basic shaders -- always fully opaque
		minimapFloor->SetScale( vec3f( SnakeSceneGridWidth * TileSize, SnakeSceneGridHeight * TileSize, 0.1f ) );
		minimapFloor->SetOrigin( vec3f( 0.0f, 0.0f, -0.05f ) );
		minimapFloor->SetFlag( ENT_FLAG_MINIMAP_ONLY );
		minimapFloor->SetFlag( ENT_FLAG_NO_SHADOWS );

		entities.push_back( minimapFloor );
		commitList.push_back( minimapFloor );

		//Entity* cubeFieldGlass = new Entity();
		//cubeFieldGlass->name = "snake_cube_field_glass";
		//CreateEntityBounds( unitFloorHdl, *cubeFieldGlass );
		//cubeFieldGlass->materialHdl = MaterialLib().RetrieveHdl( "CubeFieldGlass" );
		//cubeFieldGlass->SetScale( vec3f( GridWidth * TileSize, GridHeight * TileSize, 0.1f ) );
		//cubeFieldGlass->SetOrigin( vec3f( 0.0f, 0.0f, -0.05f ) );
		//cubeFieldGlass->SetFlag( ENT_FLAG_NO_MINIMAP );
		//cubeFieldGlass->SetFlag( ENT_FLAG_NO_SHADOWS );

		//entities.push_back( cubeFieldGlass );
	}

	m_board.SpawnCubeField( unitBoxHdl, *this );
	m_board.SpawnBorder( unitBoxHdl, TileSize, *this );

	SpawnSnakes( unitSphereHdl, unitBoxHdl, unitQuadHdl, m_effectsManager.GetPingParticleSystem() );
	m_effectsManager.SpawnAttachBurst( unitQuadHdl );

	m_miniMap.Spawn( unitBoxHdl, TileSize, *this );

	ResetGame();

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i ) {
		SyncSubcomponents( m_snakePool[ i ], 0.0f, *mainCamera );
	}

	m_miniMap.UpdateMinimap( mainCamera->GetOrigin(), CameraZoomHeights[ m_cameraZoomLevel ], CameraZoomHeights[ CAMERA_ZOOM_LEVEL_COUNT - 1 ], TileSize );
}


void FlowScene::SpawnSnakes( const hdl_t sphereModelHdl, const hdl_t minimapRectModelHdl, const hdl_t pingModelHdl, ParticleSystem& pingParticleSystem )
{
	const float segRadius = TileSize * Snake::Radius;

	const float halfW = 0.5f * static_cast<float>( SnakeSceneGridWidth - 1 ) * TileSize;
	const float halfH = 0.5f * static_cast<float>( SnakeSceneGridHeight - 1 ) * TileSize;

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
		seg.SetScale( vec3f( TileSize * Snake::Radius ) );
		seg.SetFlag( ENT_FLAG_NO_MINIMAP );
		seg.SetFlag( ENT_FLAG_NO_SHADOWS );
		seg.SetSortOrder( 1 );
		entities.push_back( &seg );
		commitList.push_back( &seg );

		Entity* segInner = new Entity();
		segInner->name = "snake_core_" + std::to_string( i );
		CreateEntityBounds( sphereModelHdl, *segInner );
		segInner->materialHdl = MaterialLib().RetrieveHdl( "GlassCore" );
		segInner->SetScale( vec3f( TileSize * Snake::Radius * 0.55f ) );
		segInner->SetFlag( ENT_FLAG_NO_MINIMAP );
		segInner->SetFlag( ENT_FLAG_NO_SHADOWS );
		segInner->SetSortOrder( 2 ); // Higher than the outer Glass shell's sort order -- draws last/on top so it doesn't get occluded by it
		entities.push_back( segInner );
		commitList.push_back( segInner );
		seg.inner = segInner;

		Entity* segMinimapRect = new Entity();
		segMinimapRect->name = "snake_minimap_rect_" + std::to_string( i );
		CreateEntityBounds( minimapRectModelHdl, *segMinimapRect );
		segMinimapRect->materialHdl = MaterialLib().RetrieveHdl( "MinimapSnakeRect" );
		segMinimapRect->alpha = 1.0f; // Minimap uses unlit Basic shaders -- always fully opaque
		segMinimapRect->SetScale( vec3f( 2.0f * TileSize * Snake::Radius ) );
		segMinimapRect->SetFlag( ENT_FLAG_MINIMAP_ONLY );
		segMinimapRect->SetFlag( ENT_FLAG_NO_SHADOWS );
		entities.push_back( segMinimapRect );
		commitList.push_back( segMinimapRect );
		seg.minimapRect = segMinimapRect;

		seg.pingEffect = Sprite::SpawnPingSprite( pingModelHdl, pingParticleSystem, i, *this );

		seg.leader = nullptr;
		seg.follower = nullptr;
		seg.tail = &seg;
		seg.head = &seg;

		if ( EnablePlayerControl && ( i == 0 ) )
		{
			seg.name = "snake_head";
			seg.controlMode = SNAKE_CONTROL_MODE_KEYBOARD;
			m_playerSnake = &seg;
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


void FlowScene::SyncSubcomponents( Snake& snake, const float dt, const Camera& camera )
{
	static const hdl_t minimapRectMaterial = MaterialLib().RetrieveHdl( "MinimapSnakeRect" );
	static const hdl_t minimapTailMaterial = MaterialLib().RetrieveHdl( "MinimapSnakeTailRect" );

	const vec3f origin = snake.GetOrigin();
	const vec2f pos = snake.particle->GetPosition();
	snake.SetOrigin( vec3f( pos.x, pos.y, origin.z ) );

	snake.ClearFlag( ENT_FLAG_NO_DRAW );
	snake.inner->ClearFlag( ENT_FLAG_NO_DRAW );
	snake.inner->SetOrigin( snake.GetOrigin() );

	const bool isTail = ( snake.follower == nullptr );

	Entity* minimapRect = snake.minimapRect;
	minimapRect->ClearFlag( ENT_FLAG_NO_DRAW );
	minimapRect->SetOrigin( vec3f( pos.x, pos.y, Snake::MinimapRectZ ) );
	const hdl_t newMinimapMaterial = isTail ? minimapTailMaterial : minimapRectMaterial;
	const bool minimapMaterialChanged = ( minimapRect->materialHdl != newMinimapMaterial );
	minimapRect->materialHdl = newMinimapMaterial;
	minimapRect->alpha = 1.0f;
	minimapRect->SetScale( vec3f( isTail ? ( Snake::MinimapRectSize * Snake::MinimapTailRectScale ) : Snake::MinimapRectSize ) );

	if ( minimapMaterialChanged ) {
		commitList.push_back( minimapRect );
	}

	Sprite* pingEffect = snake.pingEffect;
	if ( isTail )
	{
		const bool wasHidden = pingEffect->HasFlag( ENT_FLAG_NO_DRAW );
		pingEffect->ClearFlag( ENT_FLAG_NO_DRAW );
		const vec3f pingOrigin = vec3f( pos.x, pos.y, origin.z + Snake::PingHeightOffset );
		pingEffect->SetOrigin( pingOrigin );
		pingEffect->SetOrientation( ComputeBillboardOrientation( vec3f( camera.GetOrigin().xyz ), pingOrigin ) );
		const bool frameChanged = pingEffect->TickAnimations( dt );
		pingEffect->TickTransforms( dt );

		if ( wasHidden || frameChanged ) {
			commitList.push_back( pingEffect );
		}
	}
	else
	{
		const bool wasVisible = ( pingEffect->HasFlag( ENT_FLAG_NO_DRAW ) == false );
		pingEffect->SetFlag( ENT_FLAG_NO_DRAW );

		if ( wasVisible ) {
			commitList.push_back( pingEffect );
		}
	}
}


void FlowScene::FindClosestSnakes()
{
	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& searcher = m_snakePool[ i ];

		if ( ( searcher.controlMode != SNAKE_CONTROL_MODE_HUNT ) || ( searcher.leader != nullptr ) )
		{
			searcher.closestSnake = nullptr; // Already attached
			continue;
		}

		Snake* ownTail = searcher.tail;

		auto isValid = [ ownTail ]( Snake* candidate )
		{
			return ( candidate->follower == nullptr ) && ( candidate != ownTail );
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
		if ( ( snake.controlMode != SNAKE_CONTROL_MODE_HUNT ) || ( snake.leader != nullptr ) ) {
			continue;
		}

		Snake* target = snake.ResolveHuntTarget();
		if ( target == nullptr ) {
			continue;
		}

		if ( ( target->GetOrigin().xy - snake.GetOrigin().xy ).Length() <= touchDistance )
		{
			Snake* targetHead = target->head;
			targetHead->tail = snake.tail;

			snake.tail->head = targetHead;

			snake.leader = target;
			snake.tail = nullptr;
			target->follower = &snake;
			target->head = nullptr;
			snake.controlMode = SNAKE_CONTROL_MODE_FOLLOW;
			snake.particle->Stop();

			for ( Snake* node = &snake; node != nullptr; node = node->follower ) {
				node->chainId = target->chainId;
			}

			--m_chainCount; // Snakes are now merged

			m_effectsManager.TriggerAttachBurst( snake.GetOrigin().xy, *this, m_board );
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
		if ( ( snake.controlMode != SNAKE_CONTROL_MODE_HUNT ) || ( snake.leader != nullptr ) ) {
			continue;
		}

		Snake* target = snake.ResolveHuntTarget();
		if ( target == nullptr ) {
			continue;
		}

		const vec2f toTarget = target->GetOrigin().xy - snake.GetOrigin().xy;
		const float dist = toTarget.Length();
		if ( dist < SnakeSceneEpsilon ) {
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
		if ( snake.leader == nullptr ) {
			continue;
		}

		Snake& leader = *snake.leader;

		const vec2f toLeader = leader.GetOrigin().xy - snake.GetOrigin().xy;
		const float dist = toLeader.Length();
		const vec2f dir = ( dist > SnakeSceneEpsilon ) ? ( toLeader * ( 1.0f / dist ) ) : vec2f( 1.0f, 0.0f );

		const float stretch = dist - restLength;
		const float stretchRate = Dot( leader.particle->GetVelocity() - snake.particle->GetVelocity(), dir );
		const float forceMag = ( SpringStiffness * stretch ) + ( SpringDamping * stretchRate );

		const vec2f force = dir * forceMag;

		snake.particle->ApplyForce( force );

		if ( leader.leader != nullptr ) {
			leader.particle->ApplyForce( force * -1.0f );
		}
	}
}


void FlowScene::BuildSnakeGrid()
{
	const vec2f gridOrigin = vec2f( -0.5f * SnakeSceneGridWidth * TileSize, -0.5f * SnakeSceneGridHeight * TileSize );

	m_snakeGrid.Build( SnakeSegmentCount, TileSize, SnakeSceneGridWidth, SnakeSceneGridHeight, gridOrigin,
		[ this ]( const int32_t i, vec2f& outPoint, Snake*& outItem )
		{
			outPoint = m_snakePool[ i ].GetOrigin().xy;
			outItem = &m_snakePool[ i ];
		} );
}


void FlowScene::ApplyCollisionForces()
{
	// `m_snakeGrid` is set before physics steps, but the collision forces don't need high-accuracy
	const float segRadius = TileSize * Snake::Radius;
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

			const vec2f dir = ( dist > SnakeSceneEpsilon ) ? ( delta * ( 1.0f / dist ) ) : vec2f( 1.0f, 0.0f );

			const float overlap = collisionDistance - dist;
			const float closingRate = -Dot( candidate->particle->GetVelocity() - currentSnake.particle->GetVelocity(), dir );
			const float forceMag = Max( 0.0f, ( CollisionStiffness * overlap ) + ( CollisionDamping * closingRate ) );

			const vec2f force = dir * forceMag;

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
	const float clampHalfW = ( 0.5f * SnakeSceneGridWidth * TileSize ) - segRadius;
	const float clampHalfH = ( 0.5f * SnakeSceneGridHeight * TileSize ) - segRadius;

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
	const float halfW = 0.5f * static_cast<float>( SnakeSceneGridWidth - 1 ) * TileSize;
	const float halfH = 0.5f * static_cast<float>( SnakeSceneGridHeight - 1 ) * TileSize;

	UniformSamplerGen spawnPointSampler;
	spawnPointSampler.AddRange( vec3f( -halfW, -halfH, 0.0f ), vec3f( halfW, halfH, 0.0f ) );

	m_chainCount = SnakeSegmentCount;

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i )
	{
		Snake& snake = m_snakePool[ i ];

		snake.leader = nullptr;
		snake.follower = nullptr;
		snake.tail = &snake;
		snake.head = &snake;
		snake.chainId = i;

		// Don't move the player
		if ( snake.controlMode == SNAKE_CONTROL_MODE_KEYBOARD ) {
			continue;
		}

		snake.controlMode = SNAKE_CONTROL_MODE_HUNT;

		const vec2f spawnPoint = spawnPointSampler.Sample2D();
		const vec2f toSpawnPoint = spawnPoint - snake.GetOrigin().xy;
		const float dist = toSpawnPoint.Length();
		const vec2f dir = ( dist > SnakeSceneEpsilon ) ? ( toSpawnPoint * ( 1.0f / dist ) ) : vec2f( 1.0f, 0.0f );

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

		const float halfW = 0.5f * static_cast<float>( SnakeSceneGridWidth ) * TileSize;
		const float halfH = 0.5f * static_cast<float>( SnakeSceneGridHeight ) * TileSize;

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


void Minimap::Spawn( const hdl_t boxModelHdl, const float tileSize, Scene& scene )
{
	const float cameraYaw = 0.5f * PI;

	// Sets the minimap orthogonal to grid
	{
		const float halfExtent = 0.5f * static_cast<float>( SnakeSceneGridWidth ) * tileSize;
		const float minimapHeight = halfExtent * 1.1f; // Small margin so the border isn't clipped at the frame edge

		m_minimapCamera.SetPosition( vec3f( 0.0f, 0.0f, minimapHeight ) );
		m_minimapCamera.SetAngles( vec3f( 0.0f, 0.0f, 0.0f ) );
		m_minimapCamera.Pan( cameraYaw );
		m_minimapCamera.Tilt( 0.5f * PI );
		m_minimapCamera.SetClip( 1.0f, minimapHeight * 2.0f );
	}

	// Camera minimap indicator
	for ( int32_t i = 0; i < 4; ++i )
	{
		Entity* bar = new Entity();
		bar->name = "camera_viewport_indicator";
		scene.CreateEntityBounds( boxModelHdl, *bar );
		bar->materialHdl = MaterialLib().RetrieveHdl( "ViewportIndicator" );
		bar->alpha = 1.0f; // Minimap uses unlit Basic shaders -- always fully opaque
		bar->SetFlag( ENT_FLAG_MINIMAP_ONLY );
		bar->SetFlag( ENT_FLAG_NO_SHADOWS );
		scene.entities.push_back( bar );
		scene.commitList.push_back( bar );
		m_viewportIndicatorBars[ i ] = bar;
	}
}


void Minimap::UpdateMinimap( const vec4f& cameraOrigin, const float cameraZoomHeight, const float maxCameraZoomHeight, const float tileSize )
{
	const float halfFieldExtent = 0.5f * static_cast<float>( SnakeSceneGridWidth ) * tileSize;
	const float footprintScale = halfFieldExtent / maxCameraZoomHeight;
	const float halfExtent = cameraZoomHeight * footprintScale;

	const float thickness = ViewportIndicatorThickness;
	const float barLength = ( 2.0f * halfExtent ) + thickness;
	const float z = 0.05f; // Lifted avobe floor

	m_viewportIndicatorBars[ 0 ]->SetScale( vec3f( barLength, thickness, 0.05f ) );
	m_viewportIndicatorBars[ 0 ]->SetOrigin( vec3f( cameraOrigin.x, cameraOrigin.y + halfExtent, z ) );

	m_viewportIndicatorBars[ 1 ]->SetScale( vec3f( barLength, thickness, 0.05f ) );
	m_viewportIndicatorBars[ 1 ]->SetOrigin( vec3f( cameraOrigin.x, cameraOrigin.y - halfExtent, z ) );

	m_viewportIndicatorBars[ 2 ]->SetScale( vec3f( thickness, barLength, 0.05f ) );
	m_viewportIndicatorBars[ 2 ]->SetOrigin( vec3f( cameraOrigin.x + halfExtent, cameraOrigin.y, z ) );

	m_viewportIndicatorBars[ 3 ]->SetScale( vec3f( thickness, barLength, 0.05f ) );
	m_viewportIndicatorBars[ 3 ]->SetOrigin( vec3f( cameraOrigin.x - halfExtent, cameraOrigin.y, z ) );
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

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i ) {
		SyncSubcomponents( m_snakePool[ i ], dt, *mainCamera );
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

	for ( int32_t i = 0; i < SnakeSegmentCount; ++i ) {
		SyncSubcomponents( m_snakePool[ i ], dt, *mainCamera );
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
	m_miniMap.UpdateMinimap( mainCamera->GetOrigin(), CameraZoomHeights[ m_cameraZoomLevel ], CameraZoomHeights[ CAMERA_ZOOM_LEVEL_COUNT - 1 ], TileSize );

	m_board.Update( this, dt );
	
	m_effectsManager.Update( dt, *this );

	switch ( m_gameState )
	{
		case GAME_STATE_PLAYING:
			UpdatePlaying( dt );
			break;

		case GAME_STATE_EXPLODING:
			UpdateExploding( dt );
			break;
	}

	for ( Entity* ent : entities ) {
		updateList.push_back( ent );
	}
}
