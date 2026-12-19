#pragma once

#include <GfxCore/primitives/sphere.h>
#include <GfxCore/primitives/frustum.h>
#include "../asset_types/model.h"
#include "../scene/camera.h"
#include "../app/cvar.h"
#include "renderview.h"

// Abstract interface for culling methods
class CullMethod
{
public:
	virtual ~CullMethod() = default;

	// Returns true if surf should be culled
	virtual bool Cull( const Surface& surf, const mat4x4f& matrix ) const = 0;

	// Cull methods are view-dependent
	virtual void OnCameraUpdated( const Camera& camera ) {}
};


class FrustumCullMethod : public CullMethod
{
private:
	const RenderView&	m_view;
	Frustum				m_frustum;
	bool				m_hasFrustum = false;

public:
	FrustumCullMethod( const RenderView& view ) : m_view( view ) {}

	void OnCameraUpdated( const Camera& camera ) override
	{
		// TODO: A multi-view (cubemap) render can't be culled by frustum since the DrawGroup is shared across each face
		if ( m_view.GetMultiViewCount() != 1 ) {
			return;
		}

		const float cullDistance = 10000.0f;

		Frustum::camera_t frustumCam = {};
		frustumCam.origin = camera.GetOrigin().xyz;
		frustumCam.forward = camera.GetForward().xyz;
		frustumCam.right = camera.GetRight().xyz;
		frustumCam.up = camera.GetUp().xyz;
		frustumCam.fovYRadians = camera.GetFov();
		frustumCam.aspect = camera.GetAspectRatio();
		frustumCam.nearDist = camera.GetNearClip();
		frustumCam.farDist = camera.GetFarClip();

		m_frustum = Frustum::FromCamera( frustumCam, cullDistance );
		m_hasFrustum = true;
	}

	bool Cull( const Surface& surf, const mat4x4f& matrix ) const override
	{
		if ( m_hasFrustum == false ) {
			return false; // Nothing to test against - never rejects
		}
		const Sphere bounds( surf.bounds, matrix );
		return ( m_frustum.Intersects( bounds ) == false );
	}
};


// Cull based on distance from the camera
class DistanceCullMethod : public CullMethod
{
private:
	const RenderView&	m_view;
	const CVar&			m_maxDistanceCVar;

public:
	DistanceCullMethod( const RenderView& view, const CVar& maxDistanceCVar ) : m_view( view ), m_maxDistanceCVar( maxDistanceCVar ) {}

	bool Cull( const Surface& surf, const mat4x4f& matrix ) const override
	{
		const float maxDistance = m_maxDistanceCVar.GetFloat();
		const vec3f worldCenter = ( matrix * vec4f( surf.bounds.GetCenter(), 1.0f ) ).xyz;
		const vec3f diff = worldCenter - m_view.GetViewOrigin();
		return ( Dot( diff, diff ) > ( maxDistance * maxDistance ) );
	}
};
