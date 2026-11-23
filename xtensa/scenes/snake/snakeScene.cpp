#include "snakeScene.h"
#include "../../src/globals/assetDefs.h"

#include <string>

extern Window g_window;

// A body segment: an Entity for the outer shell, plus its own nested non-refractive
// core and links to its neighbors so the snake can be walked head-to-tail or back.
class SnakeSegment : public Entity
{
public:
	SnakeSegment*	next = nullptr;
	SnakeSegment*	prev = nullptr;
	Entity*			inner = nullptr;	// Non-refractive glowing core, nested inside this segment
	bool			active = false;		// Currently part of the live snake body, as opposed to an unused pooled node
};


// Body segment i is the point i steps behind the head along the recorded trail.
// trail.back() is the most recently sampled point, i.e. the one nearest the head.
vec2f FlowScene::SegmentPos( const int32_t segmentIndex ) const
{
	const size_t idx = trail.size() - 1 - static_cast<size_t>( segmentIndex );
	return trail[ idx ];
}


// Caps the trail to the body pool size — only the most recent samples are ever
// read by SegmentPos, so older ones can be discarded as soon as they fall out of range.
void FlowScene::TrimTrail()
{
	const size_t maxPoints = segmentPool.size();
	while ( trail.size() > maxPoints ) {
		trail.pop_front();
	}
}


void FlowScene::SpawnFood()
{
	// Grid is small relative to typical snake length, so rejection sampling is fine.
	for ( int32_t attempt = 0; attempt < 1000; ++attempt )
	{
		const vec2f candidate = foodSampler.Sample2D();

		const vec2f headDiff = candidate - headPos;
		bool blocked = ( ( headDiff.x * headDiff.x ) + ( headDiff.y * headDiff.y ) ) < ( CollisionRadius * CollisionRadius );

		if ( blocked == false )
		{
			const int32_t activeCount = Min( segmentCount, static_cast<int32_t>( trail.size() ) );
			for ( int32_t i = 0; i < activeCount; ++i )
			{
				const vec2f diff = candidate - SegmentPos( i );
				if ( ( ( diff.x * diff.x ) + ( diff.y * diff.y ) ) < ( CollisionRadius * CollisionRadius ) )
				{
					blocked = true;
					break;
				}
			}
		}

		if ( blocked == false )
		{
			foodPos = candidate;
			return;
		}
	}
}


void FlowScene::ResetGame()
{
	trail.clear();

	headPos = vec2f( static_cast<float>( GridWidth / 2 ), static_cast<float>( GridHeight / 2 ) );
	velocity = vec2f( 0.0f, 0.0f );
	trailAccumulator = 0.0f;
	segmentCount = 2; // Starting body length behind the head

	const vec2f dirVec = vec2f( -1.0f, 0.0f ); // Opposite of RIGHT
	for ( int32_t i = segmentCount; i >= 1; --i ) {
		trail.push_back( headPos + ( dirVec * ( SegmentSpacing * static_cast<float>( i ) ) ) );
	}

	// Seed the segment entities themselves too, laid out touching one another behind
	// the head, so SyncEntities' chase-and-clamp doesn't have to unfold from a
	// degenerate (all-zero) starting position on the first frame.
	const float segRadius = TileSize * 0.4f;
	const float touchDistance = 2.0f * segRadius;
	vec2f seedPos = headPos;
	int32_t seeded = 0;
	for ( SnakeSegment* seg : segmentPool )
	{
		if ( seeded >= segmentCount ) {
			break;
		}
		seedPos = seedPos + ( dirVec * touchDistance );
		const vec3f segWorldPos = vec3f( seedPos.x, seedPos.y, segRadius );
		seg->SetOrigin( segWorldPos );
		seg->inner->SetOrigin( segWorldPos );
		++seeded;
	}

	gameStarted = false;
	gameOver = false;
	score = 0;

	SpawnFood();
}


void FlowScene::Init()
{
	foodSampler.AddRange( vec3f( 0.0f, 0.0f, 0.0f ), vec3f( static_cast<float>( GridWidth - 1 ), static_cast<float>( GridHeight - 1 ), 0.0f ) );

	mainCamera->SetPosition( vec3f( 0.0f, 0.0f, 22.0f ) );
	mainCamera->SetAngles( vec3f( 0.0f, 0.0f, 0.0f ) );
	mainCamera->Pan( 0.5f * PI );
	mainCamera->Tilt( 0.5f * PI );

	Model unitFloor;
	CreateBoxSurface( unitFloor, "SnakeFloor", vec3f( 0.0f, 0.0f, 0.0f ), 1.0f );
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

	// Head — sphere radius matches the old box's half-extent (TileSize * 0.4) so it's the same size on the grid.
	// Inner orb is a smaller, non-refractive sphere nested inside, same model, plain alpha-blended material.
	{
		headEntity = new Entity();
		headEntity->name = "snake_head";
		CreateEntityBounds( unitSphereHdl, *headEntity );
		headEntity->materialHdl = MaterialLib().RetrieveHdl( "Glass" );
		headEntity->SetScale( vec3f( TileSize * 0.4f ) );
		entities.push_back( headEntity );

		headInnerEntity = new Entity();
		headInnerEntity->name = "snake_head_core";
		CreateEntityBounds( unitSphereHdl, *headInnerEntity );
		headInnerEntity->materialHdl = MaterialLib().RetrieveHdl( "GlassCore" );
		headInnerEntity->SetScale( vec3f( TileSize * 0.4f * 0.55f ) );
		entities.push_back( headInnerEntity );
	}

	// Food
	{
		foodEntity = new Entity();
		foodEntity->name = "snake_food";
		CreateEntityBounds( unitSphereHdl, *foodEntity );
		foodEntity->materialHdl = MaterialLib().RetrieveHdl( "Glass" );
		foodEntity->SetScale( vec3f( TileSize * 0.3f ) );
		entities.push_back( foodEntity );

		foodInnerEntity = new Entity();
		foodInnerEntity->name = "snake_food_core";
		CreateEntityBounds( unitSphereHdl, *foodInnerEntity );
		foodInnerEntity->materialHdl = MaterialLib().RetrieveHdl( "GlassCore" );
		foodInnerEntity->SetScale( vec3f( TileSize * 0.3f * 0.55f ) );
		entities.push_back( foodInnerEntity );
	}

	// Body segment pool
	segmentPool.reserve( MaxSegments - 1 );
	SnakeSegment* prevNode = nullptr;
	for ( int32_t i = 0; i < ( MaxSegments - 1 ); ++i )
	{
		SnakeSegment* seg = new SnakeSegment();
		seg->name = "snake_body_" + std::to_string( i );
		CreateEntityBounds( unitSphereHdl, *seg );
		seg->materialHdl = MaterialLib().RetrieveHdl( "Glass" );
		seg->SetScale( vec3f( TileSize * 0.4f ) );
		seg->SetFlag( ENT_FLAG_NO_DRAW );
		entities.push_back( seg );

		Entity* segInner = new Entity();
		segInner->name = "snake_body_core_" + std::to_string( i );
		CreateEntityBounds( unitSphereHdl, *segInner );
		segInner->materialHdl = MaterialLib().RetrieveHdl( "GlassCore" );
		segInner->SetScale( vec3f( TileSize * 0.4f * 0.55f ) );
		segInner->SetFlag( ENT_FLAG_NO_DRAW );
		entities.push_back( segInner );
		seg->inner = segInner;

		seg->prev = prevNode;
		if ( prevNode != nullptr ) {
			prevNode->next = seg;
		}
		prevNode = seg;

		segmentPool.push_back( seg );
	}
	bodySegmentHead = segmentPool.empty() ? nullptr : segmentPool.front();
	bodySegmentTail = segmentPool.empty() ? nullptr : segmentPool.back();

	ResetGame();
	SyncEntities();
}


void FlowScene::SyncEntities()
{
	const float segRadius = TileSize * 0.4f;
	const float hoverHeight = segRadius;
	const float touchDistance = 2.0f * segRadius; // Two touching spheres of equal radius

	const vec3f headWorldPos = vec3f( headPos.x, headPos.y, hoverHeight );
	headEntity->SetOrigin( headWorldPos );
	headInnerEntity->SetOrigin( headWorldPos );

	const int32_t activeCount = Min( segmentCount, static_cast<int32_t>( segmentPool.size() ) );

	// Each segment chases the position just resolved ahead of it.
	// This is similar to circle-circle collision resolution.
	vec2f leaderPos = headPos;
	int32_t i = 0;
	for ( SnakeSegment* seg = bodySegmentHead; seg != nullptr; seg = seg->next, ++i )
	{
		seg->active = ( i < activeCount );

		if ( seg->active == false )
		{
			seg->SetFlag( ENT_FLAG_NO_DRAW );
			seg->inner->SetFlag( ENT_FLAG_NO_DRAW );
			continue;
		}

		const vec3f oldOrigin = seg->GetOrigin();
		vec2f toOld = vec2f( oldOrigin.x, oldOrigin.y ) - leaderPos;
		float dist = toOld.Length();
		if ( dist < 0.0001f )
		{
			toOld = vec2f( 1.0f, 0.0f ); // Degenerate (freshly activated segment) — pick an arbitrary trailing direction
			dist = 1.0f;
		}

		const vec2f segPos = leaderPos + ( toOld * ( touchDistance / dist ) );
		const vec3f segWorldPos = vec3f( segPos.x, segPos.y, hoverHeight );

		seg->ClearFlag( ENT_FLAG_NO_DRAW );
		seg->SetOrigin( segWorldPos );
		seg->inner->ClearFlag( ENT_FLAG_NO_DRAW );
		seg->inner->SetOrigin( segWorldPos );

		leaderPos = segPos;
	}

	const vec3f foodWorldPos = vec3f( foodPos.x, foodPos.y, hoverHeight );
	foodEntity->SetOrigin( foodWorldPos );
	foodInnerEntity->SetOrigin( foodWorldPos );
}


void FlowScene::Update()
{
	const float dt = DeltaTime();

	float xDelta = 0.0f;
	float yDelta = 0.0f;

	if ( g_window.input.IsKeyPressed( KEY_UP_ARROW ) || g_window.input.IsKeyPressed( KEY_W ) )
	{
		xDelta += 0.0f;
		yDelta += 1.0f;
	}
	else if ( g_window.input.IsKeyPressed( KEY_DOWN_ARROW ) || g_window.input.IsKeyPressed( KEY_S ) )
	{
		xDelta += 0.0f;
		yDelta += -1.0f;
	}

	if ( g_window.input.IsKeyPressed( KEY_LEFT_ARROW ) || g_window.input.IsKeyPressed( KEY_A ) )
	{
		xDelta += -1.0f;
		yDelta += 0.0f;
	}
	else if ( g_window.input.IsKeyPressed( KEY_RIGHT_ARROW ) || g_window.input.IsKeyPressed( KEY_D ) )
	{
		xDelta += 1.0f;
		yDelta += 0.0f;
	}

	if ( ( xDelta != 0.0f ) || ( yDelta != 0.0f ) )
	{
		// Held direction accelerates the snake — normalized so diagonal input isn't a bigger push than cardinal input.
		const vec2f inputDir = Normalize( vec2f( xDelta, yDelta ) );
		velocity = velocity + ( inputDir * ( Acceleration * dt ) );
	}
	else
	{
		// No input — bleed off speed at a fixed rate instead of coasting forever.
		const float speed = velocity.Length();
		if ( speed > 0.0001f ) {
			velocity = velocity * ( Max( 0.0f, speed - ( Damping * dt ) ) / speed );
		}
		else {
			velocity = vec2f( 0.0f, 0.0f );
		}
	}

	// Clamp to the unit circle scaled by MoveSpeed, regardless of how velocity got here —
	// this is what actually caps diagonal movement now, not the input itself.
	const float speed = velocity.Length();
	if ( speed > MoveSpeed ) {
		velocity = velocity * ( MoveSpeed / speed );
	}

	headPos = headPos + ( velocity * dt );

	SyncEntities();
}
