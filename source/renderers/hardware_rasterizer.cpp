//==============================================================
//  Graphics Programming 1 (2026-2027)
//  Authors : Matthieu Delaere
//  Copyright (c) 2026 Matthieu Delaere. All rights reserved.
//==============================================================
#include <hardware_rasterizer.h>
#include <scenes.h>
using namespace gfx;

#if defined (GFX_DEBUG)
namespace
{
	void GLAD_API_PTR GLDebugCallback(GLenum source, GLenum type, GLuint id,
		GLenum severity, GLsizei /*length*/, const GLchar* message,
		const void* userParam)
	{
		const auto* context = static_cast<const Context*>(userParam);
		if (!context || !context->logger)
			return;
		const char* source_text{ "Other" };
		switch (source)
		{
		case GL_DEBUG_SOURCE_API: source_text = "API"; break;
		case GL_DEBUG_SOURCE_WINDOW_SYSTEM: source_text = "Window System"; break;
		case GL_DEBUG_SOURCE_SHADER_COMPILER: source_text = "Shader Compiler"; break;
		case GL_DEBUG_SOURCE_THIRD_PARTY: source_text = "Third Party"; break;
		case GL_DEBUG_SOURCE_APPLICATION: source_text = "Application"; break;
		default: break;
		}

		const char* type_text{ "Other" };
		switch (type)
		{
		case GL_DEBUG_TYPE_ERROR: type_text = "Error"; break;
		case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: type_text = "Deprecated Behavior"; break;
		case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR: type_text = "Undefined Behavior"; break;
		case GL_DEBUG_TYPE_PORTABILITY: type_text = "Portability"; break;
		case GL_DEBUG_TYPE_PERFORMANCE: type_text = "Performance"; break;
		case GL_DEBUG_TYPE_MARKER: type_text = "Marker"; break;
		default: break;
		}

		switch (severity)
		{
		case GL_DEBUG_SEVERITY_HIGH:
			context->logger->LogError("[GL] {} {} ({}): {}", source_text, type_text, id, message);
			break;
		case GL_DEBUG_SEVERITY_MEDIUM:
			context->logger->LogWarning("[GL] {} {} ({}): {}", source_text, type_text, id, message);
			break;
		default:
			context->logger->LogInfo("[GL] {} {} ({}): {}", source_text, type_text, id, message);
			break;
		}
	}
}
#endif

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

#if defined(GFX_DEBUG)
	if (GLAD_GL_VERSION_4_3 || GLAD_GL_KHR_debug)
	{
		glEnable(GL_DEBUG_OUTPUT);
		glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
		glDebugMessageCallback(GLDebugCallback, context_);
		glDebugMessageControl(GL_DEBUG_SOURCE_API, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, nullptr, GL_FALSE);
		glDebugMessageInsert(GL_DEBUG_SOURCE_APPLICATION, GL_DEBUG_TYPE_OTHER, 0, GL_DEBUG_SEVERITY_NOTIFICATION, -1, "GL debug output enabled");
	}
	else
	{
		context_->logger->LogWarning("[HW Rasterizer] GL debug output " 
			"unavailable (needs OpenGL 4.3 or KHR_debug),"
			"GL errors will be silent");
	}
#endif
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
