//==============================================================
//  Graphics Programming 1 (2026-2027)
//  Authors : Matthieu Delaere
//  Copyright (c) 2026 Matthieu Delaere. All rights reserved.
//==============================================================
#include <hardware_rasterizer.h>
#include <scenes.h>
using namespace gfx;

// =============================================================================
// Construction / Destruction
// =============================================================================
HardwareRasterizer::HardwareRasterizer(Context* const context)
	: Renderer(context)
{
	CreateGLContext();

	const int gl_version = gladLoaderLoadGL();
	if (!gl_version)
	{
		context_->logger->LogCritical("[HW Rasterizer] Failed to load OpenGL functions via glad.");
		return;
	}

	context_->logger->LogInfo("[HW Rasterizer] OpenGL {}.{} initialized.", GLAD_VERSION_MAJOR(gl_version), GLAD_VERSION_MINOR(gl_version));
	context_->logger->LogInfo("[HW Rasterizer] Renderer: {}", reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
}

HardwareRasterizer::~HardwareRasterizer()
{
	gladLoaderUnloadGL();
	DestroyGLContext();
}

// =============================================================================
// Public Functions
// =============================================================================
void HardwareRasterizer::Render()
{
	assert(context_ && "Context not available!");

	const SurfaceInfo& surface_info = context_->surface_info;
	glViewport(0, 0, static_cast<GLsizei>(surface_info.width), static_cast<GLsizei>(surface_info.height));

	glClearColor(0.19f, 0.21f, 0.26f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT);
	SwapBuffers();
}

void gfx::HardwareRasterizer::CreateGLContext()
{
	assert(context_ && "Context not available!");
	SDL_Window* window = context_->surface_info.sdl_window;
	assert(window && "SDL_Window not available!");

	SDL_GLContext gl_context = SDL_GL_CreateContext(window);
	if (!gl_context)
	{
		context_->logger->LogCritical("[HW Rasterizer] SDL_GL_CreateContext failed: {}", SDL_GetError());
		return;
	}
	if (!SDL_GL_MakeCurrent(window, gl_context) != 0)
	{
		context_->logger->LogCritical("[HW Rasterizer] SDL_GL_MakeCurrent failed: {}", SDL_GetError());
		SDL_GL_DestroyContext(gl_context);
		return;
	}
	gl_context_ = static_cast<void*>(gl_context);
	context_->logger->LogInfo("[HW Rasterizer] OpenGL context created (SDL).");
}

void gfx::HardwareRasterizer::DestroyGLContext()
{
	if (gl_context_)
	{
		SDL_GL_DestroyContext(static_cast<SDL_GLContext>(gl_context_));
		gl_context_ = nullptr;
	}
}

void gfx::HardwareRasterizer::SwapBuffers()
{
	SDL_GL_SwapWindow(context_->surface_info.sdl_window);
}
