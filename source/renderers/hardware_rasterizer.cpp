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
	glEnable(GL_FRAMEBUFFER_SRGB);

	if (glClipControl)
		glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
	else
		context_->logger->LogWarning("[HW Rasterizer] glClipControl "
			"unavailable (needs GL 4.5), depth range stays [-1,1].");

	glEnable(GL_DEPTH_TEST);
	glClearDepth(0.0f);
	glDepthFunc(GL_GREATER);

	glFrontFace(GL_CW);

	if (GLAD_GL_VERSION_4_6 || GLAD_GL_EXT_texture_filter_anisotropic)
	{
		glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &max_anisotropy_);
	}
	else
	{
		context_->logger->LogWarning("[HW Rasterizer] Anisotropic filtering "
			"unavailable (needs GL 4.6 or EXT_texture_filter_anisotropic), "
			" falling back to linear.");
	}

	const std::string vert_source{ LoadShaderFile("resources/shaders/scene.vert") };
	const std::string frag_source{ LoadShaderFile("resources/shaders/scene.frag") };
	if (vert_source.empty() || frag_source.empty())
	{
		context_->logger->LogCritical("[HW Rasterizer] Failed to load shader files!");
		return;
	}
	shader_program_ = CreateShaderProgram(vert_source, frag_source);
	if (!shader_program_) return;

	UploadSceneToGpu(context_->scene_manager->GetActiveScene());
}

HardwareRasterizer::~HardwareRasterizer()
{
	ReleaseGpuResources();
	if (shader_program_)
		glDeleteProgram(shader_program_);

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

	const ColorRgba clear_color{ ColorRgba(0.19f, 0.21f, 0.26f).ToLinear() };
	glClearColor(clear_color.r, clear_color.g, clear_color.b, 1.f);

	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	if (!shader_program_)
	{
		SwapBuffers();
		return;
	}
	Scene* const active_scene{ context_->scene_manager->GetActiveScene() };
	if (!active_scene)
	{
		SwapBuffers();
		return;
	}
	if (cached_scene_ != active_scene)
		UploadSceneToGpu(active_scene);


	GLenum min_filter{ GL_NEAREST };
	GLenum mag_filter{ GL_NEAREST };
	const FilterMode fm{ context_->debug_params.filter_mode };
	if (fm == FilterMode::kLinear || fm == FilterMode::kAnisotropic)
	{
		min_filter = GL_LINEAR_MIPMAP_LINEAR;
		mag_filter = GL_LINEAR;
	}
	const float anisotropy{ (fm == FilterMode::kAnisotropic) ? std::min(16.f, max_anisotropy_) : 1.f };
	for (auto& [id, gpu_tex] : texture_cache_)
	{
		glBindTexture(GL_TEXTURE_2D, gpu_tex.id);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min_filter);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag_filter);
		if (max_anisotropy_ > 1.f)
			glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, anisotropy);
	}
	glBindTexture(GL_TEXTURE_2D, 0);

	glUseProgram(shader_program_);

	const float aspect_ratio{ static_cast<float>(surface_info.width) / static_cast<float>(surface_info.height) };
	const float tan_half_fov{ std::tan(active_scene->camera.GetFovAngle() * std::numbers::pi_v<float> / 360.f) };
	const Matrix& view_matrix{ active_scene->camera.GetView() };
	const Matrix& proj_matrix{ active_scene->camera.GetProjection(tan_half_fov, aspect_ratio) };
	Matrix view_proj{ view_matrix * proj_matrix };
	const GLint vp_loc{ glGetUniformLocation(shader_program_, "u_ViewProjection") };
	glUniformMatrix4fv(vp_loc, 1, GL_FALSE, &view_proj[0][0]);

	int light_count{ 0 };
	for (const Light* light : active_scene->lights_factory.GetAllOfType<Light>())
	{
		if (light_count >= 8) break;
		if (light->type != LightType::kDirectional) continue;

		const std::string prefix{ "u_Lights[" + std::to_string(light_count) + "]." };
		glUniform3f(glGetUniformLocation(shader_program_, (prefix + "direction").c_str()),
			light->direction.x, light->direction.y, light->direction.z);
		glUniform3f(glGetUniformLocation(shader_program_, (prefix + "color").c_str()),
			light->color.r, light->color.g, light->color.b);
		glUniform1f(glGetUniformLocation(shader_program_, (prefix + "intensity").c_str()),
			light->intensity);
		++light_count;
	}
	glUniform1i(glGetUniformLocation(shader_program_, "u_LightCount"), light_count);

	const Vector4& cam_pos{ active_scene->camera.GetPosition() };
	glUniform3f(glGetUniformLocation(shader_program_, "u_CameraPosition"),
		cam_pos.x, cam_pos.y, cam_pos.z);

	glUniform1i(glGetUniformLocation(shader_program_, "u_ToneMapOperator"), 
		static_cast<int>(context_->debug_params.tone_map_operator));

	const VisualizationMode vis_mode{ context_->debug_params.visualization_mode };
	glUniform1i(glGetUniformLocation(shader_program_, "u_VisualizationMode"), 
		static_cast<int>(vis_mode));

	const bool is_data_view{ vis_mode !=  VisualizationMode::kNone && vis_mode != VisualizationMode::kAlbedo };
	if (is_data_view)
		glDisable(GL_FRAMEBUFFER_SRGB);

	for (const SceneObject& object : active_scene->objects)
	{
		const Material* material{ active_scene->materials_factory.Get(object.material_index) };
		if (material && material->GetAlphaMode() == AlphaMode::kBlend)
			continue;
		DrawObject(object, active_scene);
	}
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	glDepthMask(GL_FALSE);
	for (const SceneObject& object : active_scene->objects)
	{
		const Material* material{ active_scene->materials_factory.Get(object.material_index) };
		if (!material || material->GetAlphaMode() != AlphaMode::kBlend)
			continue;
		DrawObject(object, active_scene);
	}
	glDepthMask(GL_TRUE);
	glDisable(GL_BLEND);
	glUseProgram(0);

	if (is_data_view)
		glEnable(GL_FRAMEBUFFER_SRGB);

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

GLuint gfx::HardwareRasterizer::CompileShader(GLenum type, const std::string& source)
{
	assert(context_ && "Context not available!");
	const GLuint shader{ glCreateShader(type) };
	const char* src{ source.c_str() };
	glShaderSource(shader, 1, &src, nullptr);
	glCompileShader(shader);

	//error check
	GLint success{ 0 };
	glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
	if (!success)
	{
		char info_log[512];
		glGetShaderInfoLog(shader, 512, nullptr, info_log);
		context_->logger->LogError("[HW Rasterizer] Shader compilation failed:\n{}", info_log);
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}

GLuint gfx::HardwareRasterizer::CreateShaderProgram(const std::string& vertex_source, const std::string& fragment_source)
{
	assert(context_ && "Context not available!");
	const GLuint vert{ CompileShader(GL_VERTEX_SHADER, vertex_source) };
	const GLuint frag{ CompileShader(GL_FRAGMENT_SHADER, fragment_source) };
	if (!vert || !frag)
	{
		if (vert) glDeleteShader(vert);
		if (frag) glDeleteShader(frag);
		return 0;
	}

	const GLuint program{ glCreateProgram() };
	glAttachShader(program, vert);
	glAttachShader(program, frag);
	glLinkProgram(program);
	glDeleteShader(vert);
	glDeleteShader(frag);

	GLint success{ 0 };
	glGetProgramiv(program, GL_LINK_STATUS, &success);
	if (!success)
	{
		char info_log[512];
		glGetProgramInfoLog(program, 512, nullptr, info_log);
		context_->logger->LogError("[HW Rasterizer] Shader linking failed:\n{}", info_log);
		glDeleteProgram(program);
		return 0;
	}

	return program;
}

std::string gfx::HardwareRasterizer::LoadShaderFile(const std::string& path)
{
	std::ifstream file(path);
	if (!file.is_open()) return {};
	std::stringstream ss;
	ss << file.rdbuf();
	return ss.str();
}

GpuMesh gfx::HardwareRasterizer::UploadMesh(const TriangleMesh* mesh)
{
	GpuMesh gpu{};

	std::vector<GpuVertex> gpu_vertices;
	gpu_vertices.reserve(mesh->vertices.size());
	for (const Vertex& v : mesh->vertices)
	{
		GpuVertex gv{};
		gv.position[0] = v.position.x;
		gv.position[1] = v.position.y;
		gv.position[2] = v.position.z;

		if (v.color.has_value())
		{
			gv.color[0] = v.color->x;
			gv.color[1] = v.color->y;
			gv.color[2] = v.color->z;
		}
		else
			gv.color[0] = gv.color[1] = gv.color[2] = 1.0f;

		if (v.texture_coordinates.has_value())
		{
			gv.tex_coord[0] = v.texture_coordinates->x;
			gv.tex_coord[1] = v.texture_coordinates->y;
		}
		if (v.normal.has_value())
		{
			gv.normal[0] = v.normal->x;
			gv.normal[1] = v.normal->y;
			gv.normal[2] = v.normal->z;
		}
		if (v.tangent.has_value())
		{
			gv.tangent[0] = v.tangent->x;
			gv.tangent[1] = v.tangent->y;
			gv.tangent[2] = v.tangent->z;
		}
		if (v.bitangent.has_value())
		{
			gv.bitangent[0] = v.bitangent->x;
			gv.bitangent[1] = v.bitangent->y;
			gv.bitangent[2] = v.bitangent->z;
		}

		gpu_vertices.push_back(gv);
	}

	glGenVertexArrays(1, &gpu.vao);
	glGenBuffers(1, &gpu.vbo);
	glGenBuffers(1, &gpu.ibo);

	glBindVertexArray(gpu.vao);

	glBindBuffer(GL_ARRAY_BUFFER, gpu.vbo);
	glBufferData(GL_ARRAY_BUFFER,
		static_cast<GLsizeiptr>(gpu_vertices.size() * sizeof(GpuVertex)),
		gpu_vertices.data(), GL_STATIC_DRAW);

	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu.ibo);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER,
		static_cast<GLsizeiptr>(mesh->indices.size() * sizeof(uint32_t)),
		mesh->indices.data(), GL_STATIC_DRAW);
	gpu.index_count = static_cast<GLsizei>(mesh->indices.size());

	constexpr GLsizei stride{ sizeof(GpuVertex) };

	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride,
		reinterpret_cast<void*>(offsetof(GpuVertex, position)));
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride,
		reinterpret_cast<void*>(offsetof(GpuVertex, color)));
	glEnableVertexAttribArray(2);
	glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride,
		reinterpret_cast<void*>(offsetof(GpuVertex, tex_coord)));
	glEnableVertexAttribArray(3);
	glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride,
		reinterpret_cast<void*>(offsetof(GpuVertex, normal)));
	glEnableVertexAttribArray(4);
	glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, stride,
		reinterpret_cast<void*>(offsetof(GpuVertex, tangent)));
	glEnableVertexAttribArray(5);
	glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, stride,
		reinterpret_cast<void*>(offsetof(GpuVertex, bitangent)));

	glBindVertexArray(0);

	return gpu;
}

void gfx::HardwareRasterizer::DrawObject(const SceneObject& object, [[maybe_unused]] const Scene* scene)
{
	auto it{ mesh_cache_.find(object.primitive_index) };
	if (it == mesh_cache_.end()) return;
	const GpuMesh& gpu_mesh{ it->second };

	Matrix world_matrix{ object.instance_transformation.has_value() ? object.instance_transformation.value() : Matrix::CreateIdentity() };
	const GLint world_loc{ glGetUniformLocation(shader_program_, "u_World") };
	glUniformMatrix4fv(world_loc, 1, GL_FALSE, &world_matrix[0][0]);

	const Material* material{ scene->materials_factory.Get(object.material_index) };
	SetMaterialUniforms(material);

	glBindVertexArray(gpu_mesh.vao);

	const TriangleMesh* mesh{ scene->primitives_factory.GetAs<TriangleMesh>(object.primitive_index) };
	if (mesh)
	{
		if (mesh->cull_mode == CullMode::kNoCulling)
			glDisable(GL_CULL_FACE);
		else
		{
			glEnable(GL_CULL_FACE);
			glCullFace(mesh->cull_mode == CullMode::kFrontFaceCulling ? GL_FRONT : GL_BACK);
		}
	}
	const GLenum mode{ static_cast<uint32_t>((mesh && mesh->primitive_topology == PrimitiveTopology::kTriangleStrip) ?
		GL_TRIANGLE_STRIP : GL_TRIANGLES) };

	glDrawElements(mode, gpu_mesh.index_count, GL_UNSIGNED_INT, nullptr);
	glBindVertexArray(0);
}

void gfx::HardwareRasterizer::UploadSceneToGpu(const Scene* scene)
{
	if (!scene) return;

	ReleaseGpuResources();
	cached_scene_ = scene;

	for (const SceneObject& object : scene->objects)
	{
		if (mesh_cache_.contains(object.primitive_index)) continue;
		const TriangleMesh* mesh{ scene->primitives_factory.GetAs<TriangleMesh>(object.primitive_index) };
		if (!mesh) continue;

		mesh_cache_[object.primitive_index] = UploadMesh(mesh);
	}

	const auto all_textures{ scene->textures_factory.GetAllOfType<Texture>() };
	for (uint32_t i{}; i < all_textures.size(); ++i)
	{
		if (!texture_cache_.contains(i) && all_textures[i])
			texture_cache_[i] = UploadTexture(all_textures[i]);
	}

	context_->logger->LogInfo("[HW Rasterizer] Uploaded {} meshes, {} textures to GPU",
		mesh_cache_.size(), texture_cache_.size());
}

void gfx::HardwareRasterizer::ReleaseGpuResources()
{
	for (auto& [idx, gpu_mesh] : mesh_cache_)
	{
		if (gpu_mesh.vao) glDeleteVertexArrays(1, &gpu_mesh.vao);
		if (gpu_mesh.vbo) glDeleteBuffers(1, &gpu_mesh.vbo);
		if (gpu_mesh.ibo) glDeleteBuffers(1, &gpu_mesh.ibo);
	}
	mesh_cache_.clear();
	for (auto& [idx, gpu_texture] : texture_cache_)
	{
		if (gpu_texture.id) glDeleteTextures(1, &gpu_texture.id);
	}
	texture_cache_.clear();
	cached_scene_ = nullptr;
}

GpuTexture gfx::HardwareRasterizer::UploadTexture(const Texture* texture)
{
	GpuTexture gpu{};
	if (!texture) return gpu;
	glGenTextures(1, &gpu.id);
	glBindTexture(GL_TEXTURE_2D, gpu.id);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

	const int w{ texture->GetWidth() };
	const int h{ texture->GetHeight() };
	const int channels{ texture->GetChannels() };

	GLenum format{ GL_RGBA };
	if (channels == 1) format = GL_RED;
	else if (channels == 2) format = GL_RG;
	else if (channels == 3) format = GL_RGB;

	const GLint internal_format{ texture->IsSrgb() ? GL_SRGB8_ALPHA8 : GL_RGBA16F };
	glTexImage2D(GL_TEXTURE_2D, 0, internal_format, w, h, 0, format, GL_FLOAT, texture->GetData());
	glGenerateMipmap(GL_TEXTURE_2D);

	glBindTexture(GL_TEXTURE_2D, 0);
	return gpu;
}

void gfx::HardwareRasterizer::SetMaterialUniforms(const Material* material)
{
	if (!material) return;

	const GpuMaterialData data{ ExtractMaterialData(material) };

	glUniform4f(glGetUniformLocation(shader_program_, "u_AlbedoFactor"),
		data.albedo_factor.r, data.albedo_factor.g, 
		data.albedo_factor.b, data.albedo_factor.a);
	glUniform1f(glGetUniformLocation(shader_program_, "u_MetallicFactor"), data.metallic_factor);
	glUniform1f(glGetUniformLocation(shader_program_, "u_RoughnessFactor"), data.roughness_factor);
	glUniform1f(glGetUniformLocation(shader_program_, "u_IOR"), data.ior);

	glUniform1i(glGetUniformLocation(shader_program_, "u_AlphaMode"), static_cast<int>(data.alpha_params.mode));
	glUniform1f(glGetUniformLocation(shader_program_, "u_AlphaCutoff"), data.alpha_params.cutoff);

	uint32_t texture_flags{ 0 };
	constexpr int slot_count{ static_cast<int>(TextureSlot::kCount) };
	for (int i{}; i < slot_count; ++i)
	{
		const int32_t idx{ data.textures[i] };
		if (idx >= 0 && texture_cache_.contains(static_cast<uint32_t>(idx)))
		{
			glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(i));
			glBindTexture(GL_TEXTURE_2D, texture_cache_[static_cast<uint32_t>(idx)].id);
			texture_flags |= (1u << i);
		}
	}
	glUniform1ui(glGetUniformLocation(shader_program_, "u_TextureFlags"), texture_flags);
}
