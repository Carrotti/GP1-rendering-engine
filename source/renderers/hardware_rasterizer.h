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
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <gpu_material_data.h>


namespace gfx
{
	struct GpuMesh final
	{
		GLuint vao{ 0 };
		GLuint vbo{ 0 };
		GLuint ibo{ 0 };
		GLsizei index_count{ 0 };
	};

	struct GpuVertex final
	{
		float position[3];
		float color[3];
		float tex_coord[2];
		float normal[3];
		float tangent[3];
		float bitangent[3];
	};

	struct GpuTexture final
	{
		GLuint id{ 0 };
	};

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
		std::unordered_map<uint32_t, GpuMesh> mesh_cache_;
		const Scene* cached_scene_{ nullptr };
		GpuMesh UploadMesh(const TriangleMesh* mesh);
		void DrawObject(const SceneObject& object, const Scene* scene);
		void UploadSceneToGpu(const Scene* scene);
		void ReleaseGpuResources();

		std::unordered_map<uint32_t, GpuTexture> texture_cache_;
		GpuTexture UploadTexture(const Texture* texture);
		float max_anisotropy_{ 1.f };

		void SetMaterialUniforms(const Material* material);
	};
}
#endif //HARDWARE_RASTERIZER_HEADER
