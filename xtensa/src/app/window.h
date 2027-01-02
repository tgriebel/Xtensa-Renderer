#pragma once
#include <vector>
#include <GfxCore/math/vector.h>
#include "../globals/common.h"
#include "input.h"

#define WINDOWS

static const char *const ApplicationName = "Xtensa";

enum class fullScreenMode_t : int32_t
{
	WINDOW					= 0,
	WINDOW_BORDERLESS		= 1,
	FULLSCREEN_BORDERLESS	= 2,
	FULLSCREEN_EXCLUSIVE	= 3,
};


class Window {
public:

	Window() : needsImageResize( false ) { }

	~Window()
	{
#ifdef USE_GLFW
		glfwDestroyWindow( window );
		glfwTerminate();
#endif
	}

#ifdef USE_GLFW
	GLFWwindow*				window;
#endif
#ifdef USE_VULKAN
	VkSurfaceKHR			vk_surface;
#endif
	Input					input;
	void					Init();
	void					BeginFrame();
	void					EndFrame();
	bool					IsOpen() const;
	bool					IsMouseLocked() const;
	void					ToggleMouseLocked() { mouseLocked = mouseLocked ? false : true; }
	std::string				OpenFileDialog( const std::string& title, const std::vector<const char*>& filters, const std::string& filterDesc );
	void					PumpMessages();
	vec2f					GetNdc( const float x, const float y );
	void					GetWindowPosition( int& x, int& y );
	void					GetWindowSize( int& width, int& height );
	void					QueryWindowFrameBufferSize( int & width, int & height, const bool wait = false );
	float					QueryWindowFrameBufferAspect( const bool wait = false );
	bool					IsResizeRequested() const { return needsImageResize; }
	void					CompleteImageResize() { needsImageResize = false; }
	void					RequestImageResize() { needsImageResize = true; }

#if defined( USE_VULKAN ) && defined( USE_GLFW )
	void					CreateGlfwSurface( const VkInstance instance );
	void					DestroyGlfwSurface( const VkInstance instance );
#endif

private:
	bool					needsImageResize;
	bool					mouseLocked;
	int32_t					isBorderless;
	int32_t					isFullscreen;

#ifdef USE_GLFW
	friend void FramebufferResizeCallback( GLFWwindow* window, int width, int height );
	friend void MousePressCallback( GLFWwindow* window, int button, int action, int mods );
	friend void MouseMoveCallback( GLFWwindow* window, double xpos, double ypos );
#endif
};
