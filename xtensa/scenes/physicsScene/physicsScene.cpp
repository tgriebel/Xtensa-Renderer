#include "physicsScene.h"
#include "../../src/globals/assetDefs.h"

#include <string>
#include <cmath>

extern Window g_window;


void PhysicsScene::Init()
{
	const float cameraYaw = 0.5f * PI;

	mainCamera->SetPosition( vec3f( 0.0f, 0.0f, 20.0f ) );
	mainCamera->SetAngles( vec3f( 0.0f, 0.0f, 0.0f ) );
	mainCamera->Pan( cameraYaw );
	mainCamera->Tilt( 0.5f * PI - Radians( 15.0f ) );

	Model unitFloor;
	CreateBoxSurface( unitFloor, "Floor", vec3f( 0.0f, 0.0f, 0.0f ), 1.0f );
	const hdl_t unitFloorHdl = ModelLib().Add( "ballUnitFloor", unitFloor );

	Model unitSphere;
	CreateSphereSurface( unitSphere, "ShinyBall", vec3f( 0.0f, 0.0f, 0.0f ), 1.0f );
	const hdl_t unitSphereHdl = ModelLib().Add( "ballUnitSphere", unitSphere );

	Model unitBox;
	CreateBoxSurface( unitBox, "Border", vec3f( 0.0f, 0.0f, 0.0f ), 1.0f );
	const hdl_t unitBoxHdl = ModelLib().Add( "ballUnitBorderBox", unitBox );

	{
		Entity* floor = new Entity();
		floor->name = "floor";
		CreateEntityBounds( unitFloorHdl, *floor );
		floor->SetMaterialHandle( MaterialLib().RetrieveHdl( "Floor" ) );
		floor->SetScale( vec3f( GridWidth * TileSize, GridHeight * TileSize, FloorThickness ) );
		floor->SetOrigin( vec3f( 0.0f, 0.0f, -0.5f * FloorThickness ) ); // Top face sits at z = 0, where balls rest
		floor->SetFlag( ENT_FLAG_NO_SHADOWS );
		entities.push_back( floor );
		m_floor = floor;
	}

	const float ballRadius = TileSize * BallEntity::Radius;

	const float halfW = 0.5f * static_cast<float>( GridWidth - 1 ) * TileSize;
	const float halfH = 0.5f * static_cast<float>( GridHeight - 1 ) * TileSize;

	UniformSamplerGen placementSampler;
	placementSampler.AddRange( vec3f( -halfW, -halfH, 0.0f ), vec3f( halfW, halfH, 0.0f ) );

	UniformSamplerGen heightSampler;
	heightSampler.AddRange( 0.0f, DropHeightMax );

	for( int32_t i = 0; i < BallCount; ++i )
	{
		m_ballPool[ i ] = new BallEntity();

		BallEntity* ball = m_ballPool[ i ];
		ball->particle = m_ballParticleSystem.Alloc();
		ball->particle->mass = Mass;

		ball->name = "ball_" + std::to_string( i );
		CreateEntityBounds( unitSphereHdl, *ball );
		ball->SetMaterialHandle( MaterialLib().RetrieveHdl( "ShinyBall" ) );
		ball->SetScale( vec3f( TileSize * BallEntity::Radius ) );
		ball->SetFlag( ENT_FLAG_NO_SHADOWS );
		ball->SetSortOrder( 1 );
		entities.push_back( ball );

		const vec2f spawnPos = placementSampler.Sample2D();
		const float spawnHeight = ballRadius + heightSampler.Sample();
		const vec3f spawnWorldPos = vec3f( spawnPos.x, spawnPos.y, spawnHeight );
		ball->particle->position = spawnWorldPos;
		ball->particle->velocity = vec3f( 0.0f );
		ball->particle->force = vec3f( 0.0f );
		ball->SetOrigin( spawnWorldPos );
	}
}


void PhysicsScene::ApplyCollisionForces()
{
	const float ballRadius = TileSize * BallEntity::Radius;
	const float collisionDistance = 2.0f * ballRadius;

	// Build spatial grid for collision detection
	{
		const float ballRadius = TileSize * BallEntity::Radius;
		const vec3f gridOrigin = vec3f( -0.5f * GridWidth * TileSize, -0.5f * GridHeight * TileSize, 0.0f );
		const int32_t cellsZ = static_cast<int32_t>( DropHeightMax + ( 2.0f * ballRadius ) ) + 1;

		m_ballGrid.Build( BallCount, TileSize, GridWidth, GridHeight, cellsZ, gridOrigin,
			[ this ]( const int32_t i, vec3f& outPoint, BallEntity*& outItem )
			{
				outPoint = m_ballPool[ i ]->GetOrigin();
				outItem = m_ballPool[ i ];
			} );
	}

	for ( int32_t i = 0; i < BallCount; ++i )
	{
		BallEntity* currentBall = m_ballPool[ i ];
		const vec3f currentBallPos = currentBall->GetOrigin();

		int32_t cx, cy, cz;
		m_ballGrid.CellCoords( currentBallPos, cx, cy, cz );

		auto visit = [ & ]( BallEntity* candidate, const vec3f& candidatePos )
		{
			if ( candidate <= currentBall ) {
				return;
			}

			const vec3f delta = ( candidatePos - currentBallPos );
			const float dist = delta.Length();
			if ( dist >= collisionDistance ) {
				return;
			}

			const vec3f dir = ( dist > SceneEpsilon ) ? ( delta * ( 1.0f / dist ) ) : vec3f( 1.0f, 0.0f, 0.0f );

			const float overlap = collisionDistance - dist;
			const float closingRate = -Dot( candidate->particle->velocity - currentBall->particle->velocity, dir );
			const float forceMag = Max( 0.0f, ( CollisionStiffness * overlap ) + ( CollisionDamping * closingRate ) );

			const vec3f force = dir * forceMag;

			currentBall->particle->force += force * -1.0f;
			candidate->particle->force += force;
		};

		const int32_t searchRadius = static_cast<int32_t>( ceilf( collisionDistance / m_ballGrid.CellSize() ) );

		for ( int32_t nz = cz - searchRadius; nz <= cz + searchRadius; ++nz )
		{
			for ( int32_t ny = cy - searchRadius; ny <= cy + searchRadius; ++ny )
			{
				for ( int32_t nx = cx - searchRadius; nx <= cx + searchRadius; ++nx )
				{
					m_ballGrid.ForEachInCell( nx, ny, nz, visit );
				}
			}
		}
	}
}


void PhysicsScene::ApplyDrag()
{
	for ( int32_t i = 0; i < BallCount; ++i )
	{
		BallEntity* ball = m_ballPool[ i ];
		ball->particle->force += ball->particle->velocity * -LinearDrag;
	}
}


void PhysicsScene::ApplyGravity()
{
	for ( int32_t i = 0; i < BallCount; ++i )
	{
		BallEntity* ball = m_ballPool[ i ];
		ball->particle->force.z += ball->particle->mass * -Gravity; // Z is up so gravity is negative in world space
	}
}


void PhysicsScene::ApplyFloorCollision()
{
	const vec3f localTopOffset( 0.0f, 0.0f, m_floor->GetLocalBounds().GetMax()[ 2 ] * m_floor->GetScale()[ 2 ] );
	const vec3f floorPoint = m_floor->GetOrigin() + ( m_floor->GetRotation() * vec4f( localTopOffset, 0.0f ) ).xyz;
	const vec3f floorNormal = Normalize( ( m_floor->GetRotation() * vec4f( 0.0f, 0.0f, 1.0f, 0.0f ) ).xyz );
	const Plane floorPlane = Plane::FromPointNormal( floorPoint, floorNormal );

	const float ballRadius = TileSize * BallEntity::Radius;

	for ( int32_t i = 0; i < BallCount; ++i )
	{
		BallEntity* ball = m_ballPool[ i ];

		if ( floorPlane.SignedDistance( ball->particle->position ) >= ballRadius ) {
			continue;
		}

		ball->particle->position = floorPlane.ClosestPoint( ball->particle->position ) + ( ballRadius * floorPlane.normal );

		const float normalVelocity = Dot( ball->particle->velocity, floorPlane.normal );
		if ( normalVelocity < 0.0f ) {
			ball->particle->velocity -= ( 1.0f + FloorRestitution ) * normalVelocity * floorPlane.normal;
		}

		ball->SetOrigin( ball->particle->position );
	}
}


void PhysicsScene::ApplyGridBounds()
{
	const float ballRadius = TileSize * BallEntity::Radius;
	const float clampHalfW = ( 0.5f * GridWidth * TileSize ) - ballRadius;
	const float clampHalfH = ( 0.5f * GridHeight * TileSize ) - ballRadius;

	for ( int32_t i = 0; i < BallCount; ++i )
	{
		BallEntity* ball = m_ballPool[ i ];

		const vec3f origin = ball->GetOrigin();
		const float clampedX = Clamp( origin.x, -clampHalfW, clampHalfW );
		const float clampedY = Clamp( origin.y, -clampHalfH, clampHalfH );

		if ( ( clampedX != origin.x ) || ( clampedY != origin.y ) )
		{
			ball->SetOrigin( vec3f( clampedX, clampedY, origin.z ) );
			ball->particle->position.x = clampedX;
			ball->particle->position.y = clampedY;

			vec3f vel = ball->particle->velocity;
			if ( clampedX != origin.x ) {
				vel.x = 0.0f;
			}
			if ( clampedY != origin.y ) {
				vel.y = 0.0f;
			}
			ball->particle->velocity = vel;
			ball->particle->force = vec3f( 0.0f );
		}
	}
}


void PhysicsScene::Update()
{
	const float dt = DeltaTime();

	const float subDt = GetPhysicsStepDeltaTime( dt );

	if( g_window.input.IsKeyReleased( KEY_SPACE ) ) {
		m_started = m_started ? false : true;
	}

	if( m_started == false ) {
		return;
	}


	for( int32_t step = 0; step < PhysicsSteps; ++step )
	{
		ApplyCollisionForces();
		ApplyDrag();
		ApplyGravity();

		m_ballParticleSystem.Integrate( subDt );

		for ( int32_t i = 0; i < BallCount; ++i ) {
			m_ballPool[ i ]->SetOrigin( m_ballPool[ i ]->particle->position );
		}

		ApplyFloorCollision();
		ApplyGridBounds();
	}
}
