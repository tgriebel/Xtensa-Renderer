#pragma once
#include <cstdint>
#include <vector>
#include "../scene/sceneBase.h"
#include "../globals/common.h"
#include "../globals/drawGroup.h"
#include "../draw_passes/drawpass.h"

#define SHADER_STRUCTS_CPP
#include "../../shaders/gpuShared.h"

class ResourceContext;
class RenderContext;
class CullMethod;
class Surface;

static const uint32_t MaxMultiViews = 6; // Max of 6 because of cubemaps

///////////////////////////////////////////////////////////////////////////////////////////////////////
//                                                                                                   // 
// RenderView: Core abstraction for rendedring                                                       //
//     * Represents a single camera view of a scene rendered to an image                             //
//     * Generalized so that an "image" can be a cubemap or stereoscopic view                        //
//     * THis is the first class citizen for the renderer. The renderer processes RenderViews        //
//                                                                                                   //
///////////////////////////////////////////////////////////////////////////////////////////////////////

// Defines how a render view draws geometry to an image
// These are mutually exclusive since they define specific data-flows
enum class renderViewMode_t : uint32_t
{
	SHADOW		= 0,	// Rasterize once (depth only)
	FORWARD		= 1,	// Rasterize opaques twice (depth prepass + forward pass)
	DEFERRED	= 2,	// Rasterize once (gbuffer prepass / transparent pass)
	VISIBILITY	= 3,	// Rasterize once (visibility buffer prepass / transparent pass)
	DRAW_2D		= 4,	// Draw only 2D elements (UI, overlays, etc)
	COUNT,
	UNKNOWN,
};

struct renderViewCreateInfo_t
{
	renderViewMode_t				viewMode;
	renderPassTransition_t			transition;

	const char*						name;
	ResourceContext*				resources;
	RenderContext*					context;

	vec4f							clearColor;
	float							clearDepth;
	bool							clear;
	uint8_t							clearStencil;
	bool							finalize;

	bool							isCubeView;
	int								viewId;
};


class RenderView
{
private:
	using debugMenuArray_t = Array<debugMenuFuncPtr, 12>;

	ResourceContext*		m_resources;
	RenderContext*			m_context;
	uint32_t				m_uploadViewIds[ MaxMultiViews ];
	GpuBufferView			m_viewParmeters[ MaxMultiViews ];
	DrawPass*				m_passes[ MaxMultiViews ][ DRAWPASS_COUNT ];
	DrawGroup				m_drawGroup[ DRAWPASS_COUNT ]; // TODO: Make per-multiView

	vec4f					m_clearColor;
	float					m_clearDepth;
	vec3f					m_viewOrigin;
	uint32_t				m_clearStencil;
	renderPassTransition_t	m_transitionState;
	viewport_t				m_viewport;
	mat4x4f					m_viewMatrices[ MaxMultiViews ];
	mat4x4f					m_projMatrices[ MaxMultiViews ];
	mat4x4f					m_invProjMatrices[ MaxMultiViews ];
	mat4x4f					m_viewProjMatrices[ MaxMultiViews ];
	mat4x4f					m_previousViewProjMatrices[ MaxMultiViews ];
	const char*				m_name;
	renderViewMode_t		m_region;
	uint32_t				m_multiViewCount;
	int32_t					m_viewBufferId;
	int32_t					m_surfaceBufferId;
	uint64_t				m_lastUpdateFrame = ~0u;
	uint64_t				m_lastResizeFrame = ~0u;
	bool					m_committed;
	bool					m_isCubeView;
	bool					m_clearImage;
	bool					m_finalizeImage;

	std::vector<CullMethod*> m_cullMethods;
	RenderVisibilitySet		m_visibilitySets[ DRAWPASS_COUNT ];

	uint32_t				m_lights[ MaxLights ];
	uint32_t				m_numLights;
	Image*					m_skyboxImage;

	debugMenuArray_t		m_debugMenus;

public:

	RenderView();
	~RenderView();

	void					Init( const renderViewCreateInfo_t& info );
	void					FrameBegin( const drawPass_t begin, const drawPass_t end );
	void					FrameEnd( const drawPass_t begin, const drawPass_t end );
	void					Resize();

	drawPass_t				ViewRegionPassBegin() const;
	drawPass_t				ViewRegionPassEnd() const;
	renderPassTransition_t	TransitionState() const;
	bool					Finalize() const;
	bool					Clear() const;
	const vec4f&			ClearColor() const;
	float					ClearDepth() const;
	uint32_t				ClearStencil() const;

	void					SetCamera( const Camera& camera, const bool reverseZ = true, const uint32_t multiView = 0 );
	void					SetCamera2D( const Camera& camera, const vec4f& frame, const uint32_t multiView = 0 );
	void					SetViewRect( const int32_t x, const int32_t y, const uint32_t width, const uint32_t height );
	const viewport_t&		GetViewport() const;
	vec2i					GetFrameSize() const;
	const mat4x4f&			GetViewMatrix( const uint32_t multiViewIndex = 0 ) const;
	const mat4x4f&			GetProjMatrix( const uint32_t multiViewIndex = 0 ) const;
	const mat4x4f&			GetInvProjMatrix( const uint32_t multiViewIndex = 0 ) const;
	const mat4x4f&			GetViewProjMatrix( const uint32_t multiViewIndex = 0 ) const;
	const mat4x4f&			GetPreviousViewProjMatrix( const uint32_t multiViewIndex = 0 ) const;
	int32_t					GetViewBufferUploadId( const int multiViewIndex = 0 ) const;

	inline GpuBufferView	AllocateSurfaceBufferView( const GpuBuffer& surfaceIdParms, const uint32_t localElementOffset, const uint32_t elementCount ) const
	{
		assert( ( localElementOffset + elementCount ) <= MaxSurfaces );
		return surfaceIdParms.GetBufferView( m_surfaceBufferId * MaxSurfaces + localElementOffset, elementCount );
	}

	uint32_t				GetMultiViewCount() const;

	void					SetDrawPassFB( FrameBuffer* fb, const uint32_t passBeginIx, const uint32_t passEndIx );


	inline const DrawGroup*	GetDrawGroup( const uint32_t index ) const
	{
		if( index >= DRAWPASS_COUNT ) {
			return nullptr;
		}
		return &m_drawGroup[ index ];
	}


	inline const DrawPass* GetDrawPass( const uint32_t index, const uint32_t multiView = 0 ) const
	{
		if( index >= DRAWPASS_COUNT )
		{
			return nullptr;
		}
		return m_passes[ multiView ][ index ];
	}

	inline void				AddCullMethod( CullMethod* method ) { m_cullMethods.push_back( method ); }
	bool					CullTest( const Surface& surf, const mat4x4f& matrix ) const;

	inline const vec3f&		GetViewOrigin( const uint32_t multiView = 0 ) const { return m_viewOrigin; }

	const char*				GetName() const;
	const renderViewMode_t	GetViewMode() const;
	const bool				CanRenderSurface( const Material& material, const renderFlags_t renderFlags ) const;

	void					AddModelsToView( const CommittedModelRegistry& registry );

	const void				Commit();
	bool					IsCommitted() const;
	bool					NeedsResize() const;
	void					PackageDrawGroups( const GeometryContext* geo );

	void					AttachDebugMenu( const debugMenuFuncPtr funcPtr );

	inline uint32_t			GetDebugMenuCount() const { return m_debugMenus.Count(); }
	inline debugMenuFuncPtr	GetDebugMenu( const uint32_t ix ) const { return m_debugMenus[ ix ]; }

	inline void				ResetLightCount()
	{
		m_numLights = 0;
	}

	inline void				AddLight( const uint32_t lightIndex )
	{
		assert( lightIndex <= MaxLights );

		m_lights[ m_numLights ] = lightIndex;
		++m_numLights;
	}

	inline uint32_t			GetNumLights() const { return m_numLights; }

	inline void				SetSkyboxImage( Image* image ) { m_skyboxImage = image; }
	inline Image*			GetSkyboxImage() const { return m_skyboxImage; }
};
