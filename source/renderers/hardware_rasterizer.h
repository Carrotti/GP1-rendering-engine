//==============================================================
//  Graphics Programming 1 (2026-2027)
//  Authors : Matthieu Delaere
//  Copyright (c) 2026 Matthieu Delaere. All rights reserved.
//==============================================================
#ifndef HARDWARE_RASTERIZER_HEADER
#define HARDWARE_RASTERIZER_HEADER

//--- Standard Includes ---

//--- External Includes ---

//--- Framework Includes ---
#include <renderer.h>
#include <glad/gl.h>
#include <string>
#include <fstream>
#include <sstream>

namespace gfx
{
	//--- Hardware Rasterizer ---
	class HardwareRasterizer final : public Renderer
	{
	public:
		//--- Construction / Destruction ---
		HardwareRasterizer(Context* const context);
		~HardwareRasterizer() override;

		HardwareRasterizer(const HardwareRasterizer&) = delete;
		HardwareRasterizer& operator=(const HardwareRasterizer&) = delete;
		HardwareRasterizer(HardwareRasterizer&&) = delete;
		HardwareRasterizer& operator=(HardwareRasterizer&&) = delete;

		//--- Public Functions ---
		void Render() override;

	private:
		void* gl_context_{ nullptr };
		void CreateGLContext();
		void DestroyGLContext();
		void SwapBuffers();

		GLuint shader_program_{ 0 };
		GLuint CompileShader(GLenum type, const std::string& source);
		GLuint CreateShaderProgram(const std::string& vertex_source, const std::string& fragment_source);
		static std::string LoadShaderFile(const std::string& path);
	};
}
#endif //HARDWARE_RASTERIZER_HEADER
