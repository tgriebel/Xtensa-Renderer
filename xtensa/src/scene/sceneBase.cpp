#include "sceneBase.h"

#include <atomic>
#include <gfxcore/primitives/ray.h>
#include "entity.h"
#include <SysCore/log.h>
#include "../globals/assetDefs.h"
#ifdef RENDERER
#include "../app/cvar.h"
extern CVar c_editorMode;
#endif

bool FilterSelectable( const Entity* ent )
{
	return ent->HasFlag( ENT_FLAG_SELECTABLE );
}


hdl32_t Scene::GenerateUniqueHandle()
{
	static std::atomic<uint32_t> nextHandle{ 1 };
	return hdl32_t( nextHandle.fetch_add( 1, std::memory_order_relaxed ) );
}


void Scene::Tick()
{
#ifdef RENDERER
	if ( !c_editorMode.GetBool() ) {
		Update();
	}
#else
	Update();
#endif
}


void Scene::CreateEntityBounds( const hdl_t modelHdl, Entity& entity )
{
	const AssetLib<Model>& modelLib = *g_assets.GetLib<Model>();
	if( modelLib.Exists( modelHdl ) == false ) {
		LogMsg( "Scene", logSeverity_t::Error, "Invalid model handle" );
	}

	const Model& model = modelLib.Find( modelHdl )->Get();
	entity.SetModelHandle( modelHdl );
	entity.ClearBounds();
	entity.ExpandBounds( model.bounds );
}


Entity* Scene::GetTracedEntity( const Ray& ray, traceFilter_t filter )
{
	Entity* closestEnt = nullptr;
	float closestT = FLT_MAX;
	const uint32_t entityNum = static_cast<uint32_t>( entities.size() );
	for ( uint32_t i = 0; i < entityNum; ++i )
	{
		Entity* ent = entities[ i ];
		if ( ( filter != nullptr ) && !filter( ent ) ) {
			continue;
		}

		float t0, t1;

		const vec3f min = ( ent->GetMatrix() * vec4f( ent->GetLocalBounds().GetMin(), 1.0f ) ).xyz;
		const vec3f max = ( ent->GetMatrix() * vec4f( ent->GetLocalBounds().GetMax(), 1.0f ) ).xyz;

		const AABB bounds = AABB( min, max );

		if ( bounds.Intersect( ray, t0, t1 ) )
		{
			if ( t0 < closestT )
			{
				closestT = t0;
				closestEnt = ent;
			}
		}
	}
	return closestEnt;
}


uint32_t Scene::EntityCount() const
{
	return static_cast<uint32_t>( entities.size() );
}


Entity* Scene::FindEntity( const uint32_t entityIx )
{
	return entities[ entityIx ];
}


const Entity* Scene::FindEntity( const uint32_t entityIx ) const
{
	return entities[ entityIx ];
}


Entity* Scene::FindEntity( const char* name )
{
	const uint32_t entCount = static_cast<uint32_t>( entities.size() );
	for ( uint32_t i = 0; i < entCount; ++i ) {
		if ( entities[ i ]->name == name ) {
			return entities[ i ];
		}
	}
	return nullptr;
}


const Entity* Scene::FindEntity( const char* name ) const
{
	const uint32_t entCount = static_cast<uint32_t>( entities.size() );
	for ( uint32_t i = 0; i < entCount; ++i ) {
		if ( entities[ i ]->name == name ) {
			return entities[ i ];
		}
	}
	return nullptr;
}


Image* Scene::GetSkyBoxImage() const
{
	Asset<Image>* imageAsset = ImageLib().Find( envMap.c_str() );
	return ( imageAsset != nullptr ) ? &imageAsset->Get() : nullptr;
}
