module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include <algorithm>
#include <iterator>

#include <cstring>
#include <string>
#include <limits>

#include <cstdint>
#include <type_traits>

#include <array>

#include <optional>
#include <variant>

#include <string_view>

#include <filesystem>

#include <concepts>
#include <ranges>
#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#if !defined(__APPLE__)
#if defined(_WIN32)
#include <Windows.h>
/// @brief COM's interface macro collides with the Slang interface parameter names below.
#undef interface
#endif // defined(_WIN32)
#include <boost/hash2/xxhash.hpp>
#include <glad/glad.h>
#if defined(_WIN32)
#include <glad/glad_wgl.h>
#endif // defined(_WIN32)
#include <slang.h>
#include <spirv_glsl.hpp>
#endif // !defined(__APPLE__)

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:opengl_logical_device;
#if !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :cache;
import :command_scheduler_factory;
import :logical_device_dispatch;
import :memory_pressure;
import :opengl_data;
import :opengl_utility;
import :pipeline;
import :pipeline_factory;
import :resource_factory;
import :sampler;
import :sampler_factory;
import :slang;

namespace {
	GLsync FinishResourceCreation(std::string_view operation) {
		auto error = glGetError();
		if (error != GL_NO_ERROR) {
			throw std::runtime_error(
			    std::format("{} failed with OpenGL error 0x{:X}", operation, error)
			);
		}
		auto sync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0u);
		if (!sync) {
			throw std::runtime_error(
			    std::format("{} failed to create its visibility fence", operation)
			);
		}
		glFlush();
		return sync;
	}

	using Bits = fyuu_rhi::ResourceFlagBits;

	GLbitfield BufferStorageFlags(fyuu_rhi::ResourceFlags const& flags) noexcept {
		GLbitfield result = 0u;
		if (flags.Contains(Bits::HostVisible)) {
			result |= GL_MAP_WRITE_BIT | GL_DYNAMIC_STORAGE_BIT;
		}
		if (flags.Contains(Bits::DeviceReadback)) {
			result |= GL_MAP_READ_BIT;
		}
		return result;
	}

	GLsizei SampleCount(fyuu_rhi::ResourceFlags const& flags) {
		if (flags.HasMultipleInRange(Bits::Sample1, Bits::Sample64)) {
			throw std::invalid_argument("An OpenGL texture requires at most one sample count");
		}
		if (flags.Contains(Bits::Sample2)) {
			return 2;
		}
		if (flags.Contains(Bits::Sample4)) {
			return 4;
		}
		if (flags.Contains(Bits::Sample8)) {
			return 8;
		}
		if (flags.Contains(Bits::Sample16)) {
			return 16;
		}
		if (flags.Contains(Bits::Sample32)) {
			return 32;
		}
		if (flags.Contains(Bits::Sample64)) {
			return 64;
		}
		return 1;
	}

	GLenum TextureTarget(
	    fyuu_rhi::ResourceFlags const& flags,
	    std::size_t depth_or_array_layers,
	    GLsizei sample_count
	) {
		if (flags.HasMultipleInRange(Bits::Texture1D, Bits::Texture3D)) {
			throw std::invalid_argument("An OpenGL texture requires one dimension");
		}
		if (flags.Contains(Bits::Texture1D)) {
			if (sample_count > 1) {
				throw std::invalid_argument("OpenGL 1D textures cannot be multisampled");
			}
			return depth_or_array_layers > 1u ? GL_TEXTURE_1D_ARRAY : GL_TEXTURE_1D;
		}
		if (flags.Contains(Bits::Texture3D)) {
			if (sample_count > 1) {
				throw std::invalid_argument("OpenGL 3D textures cannot be multisampled");
			}
			if (depth_or_array_layers <= 1u) {
				throw std::invalid_argument("An OpenGL 3D texture requires depth greater than one");
			}
			return GL_TEXTURE_3D;
		}
		if (sample_count > 1) {
			return depth_or_array_layers > 1u ? GL_TEXTURE_2D_MULTISAMPLE_ARRAY :
			                                    GL_TEXTURE_2D_MULTISAMPLE;
		}
		return depth_or_array_layers > 1u ? GL_TEXTURE_2D_ARRAY : GL_TEXTURE_2D;
	}

	GLsizei Dimension(std::size_t value) {
		if (value > static_cast<std::size_t>((std::numeric_limits<GLsizei>::max)())) {
			throw std::invalid_argument("An OpenGL texture dimension exceeds GLsizei");
		}
		return static_cast<GLsizei>(value);
	}

	void AllocateTextureStorage(
	    GLuint texture,
	    GLenum target,
	    GLenum format,
	    GLsizei width,
	    GLsizei height,
	    GLsizei depth_or_array_layers,
	    GLsizei mip_levels,
	    GLsizei sample_count,
	    bool direct_state_access
	) {
		if (direct_state_access) {
			switch (target) {
				case GL_TEXTURE_1D:
					glTextureStorage1D(texture, mip_levels, format, width);
					return;
				case GL_TEXTURE_1D_ARRAY:
					glTextureStorage2D(texture, mip_levels, format, width, depth_or_array_layers);
					return;
				case GL_TEXTURE_2D:
					glTextureStorage2D(texture, mip_levels, format, width, height);
					return;
				case GL_TEXTURE_2D_ARRAY:
				case GL_TEXTURE_3D:
					glTextureStorage3D(
					    texture,
					    mip_levels,
					    format,
					    width,
					    height,
					    depth_or_array_layers
					);
					return;
				case GL_TEXTURE_2D_MULTISAMPLE:
					glTextureStorage2DMultisample(
					    texture,
					    sample_count,
					    format,
					    width,
					    height,
					    GL_TRUE
					);
					return;
				case GL_TEXTURE_2D_MULTISAMPLE_ARRAY:
					glTextureStorage3DMultisample(
					    texture,
					    sample_count,
					    format,
					    width,
					    height,
					    depth_or_array_layers,
					    GL_TRUE
					);
					return;
				default:
					throw std::invalid_argument("Unsupported OpenGL texture target");
			}
		}

		glBindTexture(target, texture);
		switch (target) {
			case GL_TEXTURE_1D:
				glTexStorage1D(target, mip_levels, format, width);
				break;
			case GL_TEXTURE_1D_ARRAY:
				glTexStorage2D(target, mip_levels, format, width, depth_or_array_layers);
				break;
			case GL_TEXTURE_2D:
				glTexStorage2D(target, mip_levels, format, width, height);
				break;
			case GL_TEXTURE_2D_ARRAY:
			case GL_TEXTURE_3D:
				glTexStorage3D(target, mip_levels, format, width, height, depth_or_array_layers);
				break;
			case GL_TEXTURE_2D_MULTISAMPLE:
				glTexStorage2DMultisample(target, sample_count, format, width, height, GL_TRUE);
				break;
			case GL_TEXTURE_2D_MULTISAMPLE_ARRAY:
				glTexStorage3DMultisample(
				    target,
				    sample_count,
				    format,
				    width,
				    height,
				    depth_or_array_layers,
				    GL_TRUE
				);
				break;
			default:
				glBindTexture(target, 0u);
				throw std::invalid_argument("Unsupported OpenGL texture target");
		}
		glBindTexture(target, 0u);
	}

	using namespace fyuu_rhi;
	using namespace fyuu_rhi::pipeline;

	void ShareContext(opengl::LogicalDevice const* logical_device) {
		opengl::BindSharedContext(logical_device->instance);
		// Object wrappers may have reached their last owner on the completion
		// thread. This thread now has a context in the same share group, so it can
		// safely perform the deferred native deletions before creating more names.
		opengl::CollectRetiredObjects();
	}

	bool SupportsProgramBinary() noexcept {
		return GLAD_GL_VERSION_4_1 || GLAD_GL_ES_VERSION_3_0 || GLAD_GL_ARB_get_program_binary;
	}

	struct ShaderTarget {
		SlangCompileTarget format;
		std::string_view profile;
		std::string_view cache_name;
		std::uint32_t GLSL_version;
		bool embedded;
	};

	ShaderTarget SelectShaderTarget() {
		if (GLAD_GL_ES_VERSION_3_2) {
			return {SLANG_SPIRV, "spirv_1_0", "essl_320", 320u, true};
		}
		if (GLAD_GL_ES_VERSION_3_1) {
			return {SLANG_SPIRV, "spirv_1_0", "essl_310", 310u, true};
		}
		if (GLAD_GL_ES_VERSION_3_0) {
			return {SLANG_SPIRV, "spirv_1_0", "essl_300", 300u, true};
		}
		if (GLAD_GL_ES_VERSION_2_0) {
			throw std::runtime_error("Graphics pipelines require OpenGL ES 3.0 or newer");
		}
		if (GLAD_GL_VERSION_4_6) {
			return {SLANG_SPIRV, "spirv_1_0", "glsl_460", 460u, false};
		}
		if (GLAD_GL_VERSION_4_5) {
			return {SLANG_SPIRV, "spirv_1_0", "glsl_450", 450u, false};
		}
		if (GLAD_GL_VERSION_4_4) {
			return {SLANG_SPIRV, "spirv_1_0", "glsl_440", 440u, false};
		}
		if (GLAD_GL_VERSION_4_3) {
			return {SLANG_SPIRV, "spirv_1_0", "glsl_430", 430u, false};
		}
		if (GLAD_GL_VERSION_4_2) {
			return {SLANG_SPIRV, "spirv_1_0", "glsl_420", 420u, false};
		}
		if (GLAD_GL_VERSION_4_1) {
			return {SLANG_SPIRV, "spirv_1_0", "glsl_410", 410u, false};
		}
		if (GLAD_GL_VERSION_4_0) {
			return {SLANG_SPIRV, "spirv_1_0", "glsl_400", 400u, false};
		}
		if (GLAD_GL_VERSION_3_3) {
			return {SLANG_SPIRV, "spirv_1_0", "glsl_330", 330u, false};
		}
		throw std::runtime_error("OpenGL graphics pipelines require OpenGL 3.3 or newer");
	}

	GLenum ShaderStage(Stage stage) {
		switch (stage) {
			case Stage::Vertex:
				return GL_VERTEX_SHADER;
			case Stage::Fragment:
				return GL_FRAGMENT_SHADER;
			case Stage::TessellationControl:
				return GL_TESS_CONTROL_SHADER;
			case Stage::TessellationEvaluation:
				return GL_TESS_EVALUATION_SHADER;
			case Stage::Geometry:
				return GL_GEOMETRY_SHADER;
			case Stage::Compute:
				return GL_COMPUTE_SHADER;
			case Stage::Task:
				return GL_TASK_SHADER_EXT;
			case Stage::Mesh:
				return GL_MESH_SHADER_EXT;
			default:
				throw std::invalid_argument("Unsupported OpenGL pipeline stage");
		}
	}

	std::string ShaderInfoLog(GLuint shader) {
		GLint length = 0;
		glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
		if (length <= 1) {
			return {};
		}
		std::string result(static_cast<std::size_t>(length), '\0');
		glGetShaderInfoLog(shader, length, nullptr, result.data());
		return result;
	}

	std::string ProgramInfoLog(GLuint program) {
		GLint length = 0;
		glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
		if (length <= 1) {
			return {};
		}
		std::string result(static_cast<std::size_t>(length), '\0');
		glGetProgramInfoLog(program, length, nullptr, result.data());
		return result;
	}

	/// Reports every texture/sampler pair spirv-cross merges into one GLSL
	/// sampled image, in the pipeline's logical (space, slot) coordinates. The
	/// texture half names the pair; the sampler half shares its unit when it is a
	/// separately declared sampler. The unit itself is assigned by
	/// `MakeBindingUnits`, so this only identifies what belongs together.
	std::vector<opengl::Pipeline::CombinedSampler> MakeCombinedSamplers(
	    std::span<shader::SlangCompiledEntryPoint const> entries
	) {
		std::vector<opengl::Pipeline::CombinedSampler> result;
		for (auto const& entry : entries) {
			if (entry.code.empty() || entry.code.size() % sizeof(std::uint32_t) != 0u) {
				throw std::runtime_error(
				    std::format(
				        "Slang produced invalid SPIR-V for OpenGL entry point '{}'",
				        entry.name
				    )
				);
			}
			std::vector<std::uint32_t> spirv(entry.code.size() / sizeof(std::uint32_t));
			std::memcpy(spirv.data(), entry.code.data(), entry.code.size());
			spirv_cross::CompilerGLSL compiler(std::move(spirv));
			auto const dummy_sampler = compiler.build_dummy_sampler_for_combined_images();
			compiler.build_combined_image_samplers();
			for (auto const& combined : compiler.get_combined_image_samplers()) {
				opengl::Pipeline::CombinedSampler mapping{
				    .texture_slot =
				        compiler.get_decoration(combined.image_id, spv::DecorationBinding),
				    .texture_space =
				        compiler.get_decoration(combined.image_id, spv::DecorationDescriptorSet),
				    .sampler_slot = combined.sampler_id == dummy_sampler ?
				        0u :
				        compiler.get_decoration(combined.sampler_id, spv::DecorationBinding),
				    .sampler_space = combined.sampler_id == dummy_sampler ?
				        0u :
				        compiler.get_decoration(combined.sampler_id, spv::DecorationDescriptorSet),
				    .samplerless = combined.sampler_id == dummy_sampler
				};
				auto duplicate = std::ranges::find_if(result, [&](auto const& candidate) {
					return candidate.texture_slot == mapping.texture_slot &&
					    candidate.texture_space == mapping.texture_space &&
					    candidate.sampler_slot == mapping.sampler_slot &&
					    candidate.sampler_space == mapping.sampler_space &&
					    candidate.samplerless == mapping.samplerless;
				});
				if (duplicate == result.end()) {
					result.emplace_back(mapping);
				}
			}
		}
		return result;
	}

	/// Builds the pipeline's GL binding-unit table: one unit per reflected
	/// resource binding and one per pipeline-constant range, all drawn from the
	/// same counter so a logical (space, slot) pair is unique across every kind
	/// of binding. OpenGL is a single flat binding namespace, so this table is
	/// the single source of truth the generated GLSL and the command scheduler
	/// both resolve through.
	opengl::BindingUnits MakeBindingUnits(
	    SlangPipelineInterface const& interface,
	    std::span<opengl::Pipeline::CombinedSampler const> combined_samplers
	) {
		std::vector<opengl::BindingKey> keys;
		std::vector<opengl::BindingKey> constants;
		keys.reserve(interface.bindings.size());
		std::vector<opengl::Pipeline::CombinedSampler> separate_samplers;
		std::ranges::for_each(interface.bindings, [&](auto const& binding) {
			bool sampler_only = binding.flags.Contains(ResourceFlagBits::SamplerBinding) &&
			    !binding.flags.Contains(ResourceFlagBits::TextureBinding);
			// A separately declared sampler is sampled through the unit of the
			// texture GLSL combines it with, so it must not reserve one itself.
			auto pair = combined_samplers.end();
			if (sampler_only) {
				pair = std::ranges::find_if(combined_samplers, [&](auto const& candidate) {
					return !candidate.samplerless && candidate.sampler_space == binding.space &&
					    candidate.sampler_slot == binding.slot;
				});
			}
			if (pair != combined_samplers.end()) {
				separate_samplers.emplace_back(*pair);
				return;
			}
			keys.push_back(opengl::BindingKey{binding.space, binding.slot, binding.count});
		});
		constants.reserve(interface.push_constants.size());
		std::ranges::for_each(interface.push_constants, [&](auto const& range) {
			constants.push_back(opengl::BindingKey{range.abi_space, range.abi_slot, 1u});
		});
		auto const samplerless_begin = keys.size();
		for (auto const& pair : combined_samplers) {
			if (!pair.samplerless) {
				continue;
			}
			auto binding = std::ranges::find_if(interface.bindings, [&](auto const& candidate) {
				return candidate.space == pair.texture_space && candidate.slot == pair.texture_slot;
			});
			if (binding == interface.bindings.end()) {
				throw std::logic_error("OpenGL samplerless image has no reflected binding");
			}
			keys.push_back({pair.texture_space, pair.texture_slot, binding->count});
		}
		auto units = opengl::AssignBindingUnits(keys, constants);
		for (auto index = samplerless_begin; index < units.bindings.size(); ++index) {
			units.bindings[index].samplerless = true;
		}
		std::ranges::for_each(separate_samplers, [&](auto const& pair) {
			opengl::ShareBindingUnit(
			    units.bindings,
			    pair.sampler_space,
			    pair.sampler_slot,
			    pair.texture_space,
			    pair.texture_slot
			);
		});
		return units;
	}

	/** @brief Allows Mesh EXT stage discovery while retaining OpenGL GLSL emission. */
	class OpenGLShaderCompiler final : public spirv_cross::CompilerGLSL {
	public:
		explicit OpenGLShaderCompiler(std::vector<std::uint32_t>&& spirv) :
		    CompilerGLSL(std::move(spirv)) {
		}

	protected:
		void emit_header() override {
			/** @brief SPIRV-Cross gates mesh extension discovery on Vulkan semantics.
			 * @note Restore OpenGL semantics before emitting layouts, resources and instructions.
			 */
			options.vulkan_semantics = false;
			CompilerGLSL::emit_header();
		}
	};

	std::string ConvertSPIRVToGLSL(
	    shader::SlangCompiledEntryPoint const& entry,
	    ShaderTarget const& target,
	    std::span<opengl::Pipeline::CombinedSampler const> combined_samplers,
	    std::span<opengl::BindingUnit const> binding_units,
	    std::span<opengl::Pipeline::ConstantRange const> constant_ranges
	) {
		if (entry.code.empty() || entry.code.size() % sizeof(std::uint32_t) != 0u) {
			throw std::runtime_error(
			    std::format("Slang produced invalid SPIR-V for OpenGL entry point '{}'", entry.name)
			);
		}
		std::vector<std::uint32_t> spirv(entry.code.size() / sizeof(std::uint32_t));
		std::memcpy(spirv.data(), entry.code.data(), entry.code.size());
		OpenGLShaderCompiler compiler(std::move(spirv));
		auto options = compiler.get_common_options();
		options.version = target.GLSL_version;
		options.es = target.embedded;
		options.vulkan_semantics = entry.stage == Stage::Mesh || entry.stage == Stage::Task;
		// The engine authors shaders in the Vulkan [0, 1] depth convention (D3D12, WebGPU,
		// Metal and Vulkan all consume it unchanged), and the scheduler keeps OpenGL in that
		// same convention with glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE). spirv-cross's
		// clip-space fixup would re-map the shader's z from [0, 1] to GL's [-1, 1], which
		// under a zero-to-one clip volume puts the near plane (z = 0) at z = -1, entirely
		// outside the clip volume: every vertex is clipped and the draw silently produces no
		// fragments. Leave the fixup off so the shader's depth passes through untouched.
		options.vertex.fixup_clipspace = false;
		options.vertex.flip_vert_y = false;
		options.fragment.default_float_precision = spirv_cross::CompilerGLSL::Options::Mediump;
		options.fragment.default_int_precision = spirv_cross::CompilerGLSL::Options::Highp;
		options.emit_push_constant_as_uniform_buffer = !constant_ranges.empty();
		compiler.set_common_options(options);
		auto const dummy_sampler = compiler.build_dummy_sampler_for_combined_images();
		compiler.build_combined_image_samplers();
		// The GLSL binding number and the GL binding unit are the same number:
		// both sides resolve a logical (space, slot) through the pipeline's
		// binding-unit table, so the shader and the scheduler cannot disagree.
		std::vector<std::uint32_t> combined_ids;
		std::ranges::for_each(compiler.get_combined_image_samplers(), [&](auto const& combined) {
			auto texture_slot = compiler.get_decoration(combined.image_id, spv::DecorationBinding);
			auto texture_space =
			    compiler.get_decoration(combined.image_id, spv::DecorationDescriptorSet);
			bool const samplerless = combined.sampler_id == dummy_sampler;
			auto sampler_slot = samplerless ?
			    0u :
			    compiler.get_decoration(combined.sampler_id, spv::DecorationBinding);
			auto sampler_space = samplerless ?
			    0u :
			    compiler.get_decoration(combined.sampler_id, spv::DecorationDescriptorSet);
			auto unit = std::ranges::find_if(combined_samplers, [&](auto const& candidate) {
				return candidate.texture_slot == texture_slot &&
				    candidate.texture_space == texture_space &&
				    candidate.sampler_slot == sampler_slot &&
				    candidate.sampler_space == sampler_space &&
				    candidate.samplerless == samplerless;
			});
			if (unit == combined_samplers.end()) {
				throw std::logic_error("OpenGL combined sampler was not reflected as one pair");
			}
			auto binding_unit = std::ranges::find_if(binding_units, [&](auto const& candidate) {
				return candidate.space == texture_space && candidate.slot == texture_slot &&
				    candidate.samplerless == samplerless;
			});
			if (binding_unit == binding_units.end()) {
				throw std::logic_error("OpenGL combined image has no binding unit");
			}
			compiler.set_decoration(
			    combined.combined_id,
			    spv::DecorationBinding,
			    binding_unit->unit
			);
			compiler.unset_decoration(combined.combined_id, spv::DecorationDescriptorSet);
			combined_ids.emplace_back(static_cast<std::uint32_t>(combined.combined_id));
		});
		auto resources = compiler.get_shader_resources();
		// Give every resource the pipeline assigned a unit its unique binding.
		// Resources GLSL never emits on their own (the separate halves of a
		// combined image sampler) have no unit and are skipped: the combined id
		// carries the pair's unit and is the only expression in the output.
		auto remap = [&](spirv_cross::Resource const& resource) {
			if (resource.id == dummy_sampler ||
			    std::ranges::contains(combined_ids, static_cast<std::uint32_t>(resource.id))) {
				return;
			}
			auto unit = opengl::FindBindingUnit(
			    binding_units,
			    compiler.get_decoration(resource.id, spv::DecorationDescriptorSet),
			    compiler.get_decoration(resource.id, spv::DecorationBinding)
			);
			if (unit) {
				compiler.set_decoration(resource.id, spv::DecorationBinding, unit->unit);
			}
		};
		std::ranges::for_each(resources.uniform_buffers, remap);
		std::ranges::for_each(resources.storage_buffers, remap);
		std::ranges::for_each(resources.sampled_images, remap);
		std::ranges::for_each(resources.separate_images, remap);
		std::ranges::for_each(resources.separate_samplers, remap);
		std::ranges::for_each(resources.storage_images, remap);
		std::ranges::for_each(resources.atomic_counters, remap);
		if (resources.push_constant_buffers.size() > constant_ranges.size()) {
			throw std::runtime_error("OpenGL shader exposes an unmatched pipeline-constant block");
		}
		std::ranges::for_each(
		    std::views::iota(std::size_t{0u}, resources.push_constant_buffers.size()),
		    [&](std::size_t index) {
			    compiler.set_decoration(
			        resources.push_constant_buffers[index].id,
			        spv::DecorationBinding,
			        constant_ranges[index].unit
			    );
		    }
		);
		return compiler.compile();
	}

	GLuint CompileShader(
	    shader::SlangCompiledEntryPoint const& entry,
	    ShaderTarget const& target,
	    std::span<opengl::Pipeline::CombinedSampler const> combined_samplers,
	    std::span<opengl::BindingUnit const> binding_units,
	    std::span<opengl::Pipeline::ConstantRange const> constant_ranges
	) {
		auto converted_source =
		    ConvertSPIRVToGLSL(entry, target, combined_samplers, binding_units, constant_ranges);
		GLuint shader = glCreateShader(ShaderStage(entry.stage));
		if (shader == 0u) {
			throw std::runtime_error("Failed to create an OpenGL pipeline stage");
		}
		auto const* source = converted_source.data();
		auto const length = static_cast<GLint>(converted_source.size());
		glShaderSource(shader, 1, &source, &length);
		glCompileShader(shader);
		GLint compiled = GL_FALSE;
		glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
		if (compiled == GL_FALSE) {
			auto diagnostics = ShaderInfoLog(shader);
			std::string source_text(source, static_cast<std::size_t>(length));
			glDeleteShader(shader);
			throw std::runtime_error(
			    std::format(
			        "Failed to compile OpenGL pipeline entry point '{}': {}\nShader source:\n{}",
			        entry.name,
			        diagnostics,
			        source_text
			    )
			);
		}
		return shader;
	}

	template <class Hasher> void HashString(Hasher& hash, std::string_view value) {
		auto size = static_cast<std::uint64_t>(value.size());
		hash.update(&size, sizeof(size));
		hash.update(value.data(), value.size());
	}

	void HashDriver(boost::hash2::xxhash_64& hash) {
		constexpr std::array
		    values{GL_VENDOR, GL_RENDERER, GL_VERSION, GL_SHADING_LANGUAGE_VERSION};
		std::ranges::for_each(values, [&hash](GLenum value) {
			auto text = reinterpret_cast<char const*>(glGetString(value));
			HashString(hash, text ? std::string_view(text) : std::string_view{});
		});
	}

	/// Identifies the SPIR-V -> GLSL translation that produced a cached program binary.
	/// The driver's binary cache is keyed on the SPIR-V, which is byte-identical however it
	/// is translated, so a translation change must also change this tag: otherwise a driver
	/// keeps reloading a binary built from the previous settings and the change looks
	/// inactive. Bump it whenever the options in ConvertSPIRVToGLSL change, including the
	/// binding units it writes: the renumbered `layout(binding = N)` only reaches the
	/// driver through a freshly translated (and therefore cache-missed) program.
	constexpr std::string_view s_PipelineTranslationTag = "opengl-glsl-7";

	std::filesystem::path PipelineCachePath(
	    cache::Cache& cache,
	    shader::SlangProgram const& program,
	    std::string_view profile,
	    bool compute,
	    std::string_view program_name
	) {
		boost::hash2::xxhash_64 hash;
		HashString(hash, profile);
		HashString(hash, s_PipelineTranslationTag);
		HashDriver(hash);
		std::ranges::for_each(program.GetEntryPoints(), [&hash](auto const& entry) {
			auto stage = static_cast<std::uint8_t>(entry.stage);
			hash.update(&stage, sizeof(stage));
			HashString(hash, entry.name);
			hash.update(entry.code.data(), entry.code.size());
		});
		return cache.GetCacheFilePath(
		    std::format("opengl-pipeline-{:016x}.bin", hash.result()),
		    "opengl",
		    compute ? "compute" : "graphics",
		    program_name
		);
	}

	std::string CacheTag(std::string_view profile) {
		boost::hash2::xxhash_64 hash;
		HashString(hash, profile);
		HashDriver(hash);
		return std::format("opengl-{}-{:016x}", profile, hash.result());
	}

	std::vector<opengl::Pipeline::ConstantRange> MakeConstantRanges(
	    SlangPipelineInterface const& interface,
	    std::span<opengl::BindingUnit const> units,
	    GLenum target
	) {
		if (interface.push_constants.size() != units.size()) {
			throw std::logic_error("OpenGL pipeline constants were not assigned binding units");
		}
		std::vector<opengl::Pipeline::ConstantRange> result;
		result.reserve(interface.push_constants.size());
		std::ranges::transform(
		    std::views::iota(std::size_t{0u}, interface.push_constants.size()),
		    std::back_inserter(result),
		    [&](std::size_t index) {
			    auto const& range = interface.push_constants[index];
			    return opengl::Pipeline::ConstantRange{
			        .abi_slot = range.abi_slot,
			        .abi_space = range.abi_space,
			        .unit = units[index].unit,
			        .offset = range.offset,
			        .size = range.size,
			        .target = target
			    };
		    }
		);
		return result;
	}

	GLuint LoadProgramBinary(std::filesystem::path const& path) {
		if (!SupportsProgramBinary()) {
			return 0u;
		}
		auto cached = cache::ReadFile(path);
		if (cached.size() <= sizeof(GLenum)) {
			return 0u;
		}
		GLenum format = 0u;
		std::memcpy(&format, cached.data(), sizeof(format));
		auto bytes = std::span(cached).subspan(sizeof(format));
		GLuint program = glCreateProgram();
		if (program == 0u) {
			throw std::runtime_error("Failed to create an OpenGL pipeline program");
		}
		glProgramBinary(program, format, bytes.data(), static_cast<GLsizei>(bytes.size()));
		GLint linked = GL_FALSE;
		glGetProgramiv(program, GL_LINK_STATUS, &linked);
		if (linked == GL_FALSE) {
			glDeleteProgram(program);
			return 0u;
		}
		return program;
	}

	void SaveProgramBinary(GLuint program, std::filesystem::path const& path) {
		GLint length = 0;
		glGetProgramiv(program, GL_PROGRAM_BINARY_LENGTH, &length);
		if (length <= 0) {
			return;
		}
		GLenum format = 0u;
		std::vector<std::byte> bytes(static_cast<std::size_t>(length));
		GLsizei written = 0;
		glGetProgramBinary(program, length, &written, &format, bytes.data());
		if (written <= 0) {
			return;
		}
		std::vector<std::byte> serialized(sizeof(format) + static_cast<std::size_t>(written));
		std::memcpy(serialized.data(), &format, sizeof(format));
		std::memcpy(
		    serialized.data() + sizeof(format),
		    bytes.data(),
		    static_cast<std::size_t>(written)
		);
		cache::WriteFileAtomically(path, serialized);
	}

	GLuint CreateProgram(
	    cache::Cache& cache,
	    shader::SlangProgram const& program,
	    std::string_view program_name,
	    ShaderTarget const& target,
	    bool compute,
	    std::span<opengl::Pipeline::CombinedSampler const> combined_samplers,
	    std::span<opengl::BindingUnit const> binding_units,
	    std::span<opengl::Pipeline::ConstantRange const> constant_ranges
	) {
		auto cache_path =
		    PipelineCachePath(cache, program, target.cache_name, compute, program_name);
		GLuint result = LoadProgramBinary(cache_path);
		if (result != 0u) {
			return result;
		}
		result = glCreateProgram();
		if (result == 0u) {
			throw std::runtime_error("Failed to create an OpenGL pipeline program");
		}
		if (SupportsProgramBinary()) {
			glProgramParameteri(result, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
		}
		std::vector<GLuint> shaders;
		shaders.reserve(program.GetEntryPoints().size());
		try {
			std::ranges::transform(
			    program.GetEntryPoints(),
			    std::back_inserter(shaders),
			    [&](auto const& entry) {
				    return CompileShader(
				        entry,
				        target,
				        combined_samplers,
				        binding_units,
				        constant_ranges
				    );
			    }
			);
			std::ranges::for_each(shaders, [result](GLuint shader) {
				glAttachShader(result, shader);
			});
			glLinkProgram(result);
			GLint linked = GL_FALSE;
			glGetProgramiv(result, GL_LINK_STATUS, &linked);
			if (linked == GL_FALSE) {
				throw std::runtime_error(
				    std::format(
				        "Failed to link OpenGL {} pipeline: {}",
				        compute ? "compute" : "graphics",
				        ProgramInfoLog(result)
				    )
				);
			}
		} catch (...) {
			std::ranges::for_each(shaders, [result](GLuint shader) {
				glDetachShader(result, shader);
				glDeleteShader(shader);
			});
			glDeleteProgram(result);
			throw;
		}
		std::ranges::for_each(shaders, [result](GLuint shader) {
			glDetachShader(result, shader);
			glDeleteShader(shader);
		});
		if (SupportsProgramBinary()) {
			SaveProgramBinary(result, cache_path);
		}
		return result;
	}

} // namespace

namespace fyuu_rhi::opengl {

	void PipelineDeleter::operator()(GLuint impl) const noexcept {
		RetireObject(RetiredObjectType::Program, impl);
	}

} // namespace fyuu_rhi::opengl

namespace fyuu_rhi {

	template <> struct CreateBuffer<opengl::LogicalDevice> {
		opengl::LogicalDevice* logical_device;

		Resource operator()(std::size_t size_in_bytes, ResourceFlags const& flags) const {
			ShareContext(logical_device);
			while (glGetError() != GL_NO_ERROR) {
			}
			GLuint buffer = 0u;
			auto storage_flags = BufferStorageFlags(flags);
			if (GLAD_GL_ARB_direct_state_access) {
				glCreateBuffers(1, &buffer);
				if (buffer == 0u) {
					throw std::runtime_error("Failed to create an OpenGL buffer");
				}
				glNamedBufferStorage(
				    buffer,
				    static_cast<GLsizeiptr>(size_in_bytes),
				    nullptr,
				    storage_flags
				);
			} else {
				glGenBuffers(1, &buffer);
				if (buffer == 0u) {
					throw std::runtime_error("Failed to create an OpenGL buffer");
				}
				glBindBuffer(GL_COPY_WRITE_BUFFER, buffer);
				if (GLAD_GL_ARB_buffer_storage) {
					glBufferStorage(
					    GL_COPY_WRITE_BUFFER,
					    static_cast<GLsizeiptr>(size_in_bytes),
					    nullptr,
					    storage_flags
					);
				} else {
					glBufferData(
					    GL_COPY_WRITE_BUFFER,
					    static_cast<GLsizeiptr>(size_in_bytes),
					    nullptr,
					    storage_flags & GL_DYNAMIC_STORAGE_BIT ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW
					);
				}
				glBindBuffer(GL_COPY_WRITE_BUFFER, 0u);
			}
			GLsync creation_sync = nullptr;
			try {
				creation_sync = FinishResourceCreation("OpenGL buffer creation");
			} catch (...) {
				glDeleteBuffers(1u, &buffer);
				throw;
			}
			opengl::ManagedSync managed_sync(creation_sync, opengl::SyncDeleter{});
			return MakeResource(
			    opengl::Resource{
			        .impl = std::make_shared<opengl::ManagedObject>(opengl::ManagedObject(
			            buffer,
			            opengl::ObjectDeleter{opengl::RetiredObjectType::Buffer}
			        )),
			        .creation_sync = std::move(managed_sync),
			        .target = 0u,
			        .format = 0u,
			        .type = opengl::ResourceType::Buffer,
			        .instance = logical_device->instance
			    },
			    size_in_bytes,
			    flags
			);
		}
	};

	template <> struct CreateTexture<opengl::LogicalDevice> {
		opengl::LogicalDevice* logical_device;

		Resource operator()(
		    std::size_t width,
		    std::size_t height,
		    std::size_t depth_or_array_layers,
		    std::size_t mip_levels,
		    ResourceFlags const& flags,
		    TextureClearValue const& clear_value
		) const {
			auto default_clear_value = ResolveTextureClearValue(flags, clear_value);
			while (glGetError() != GL_NO_ERROR) {
			}

			auto sample_count = SampleCount(flags);
			if (sample_count > 1 && mip_levels != 1u) {
				throw std::invalid_argument("An OpenGL multisample texture requires one mip level");
			}
			auto target = TextureTarget(flags, depth_or_array_layers, sample_count);
			auto format = opengl::InternalFormat(flags);
			GLuint texture = 0u;
			auto direct_state_access = GLAD_GL_ARB_direct_state_access != 0;
			if (direct_state_access) {
				glCreateTextures(target, 1, &texture);
			} else {
				glGenTextures(1, &texture);
			}
			if (texture == 0u) {
				throw std::runtime_error("Failed to create an OpenGL texture");
			}
			try {
				AllocateTextureStorage(
				    texture,
				    target,
				    format,
				    Dimension(width),
				    Dimension(height),
				    Dimension(depth_or_array_layers),
				    Dimension(mip_levels),
				    sample_count,
				    direct_state_access
				);
			} catch (...) {
				glDeleteTextures(1, &texture);
				throw;
			}
			GLsync creation_sync = nullptr;
			try {
				creation_sync = FinishResourceCreation("OpenGL texture creation");
			} catch (...) {
				glDeleteTextures(1u, &texture);
				throw;
			}
			opengl::ManagedSync managed_sync(creation_sync, opengl::SyncDeleter{});
			return MakeResource(
			    opengl::Resource{
			        .impl = std::make_shared<opengl::ManagedObject>(opengl::ManagedObject(
			            texture,
			            opengl::ObjectDeleter{opengl::RetiredObjectType::Texture}
			        )),
			        .creation_sync = std::move(managed_sync),
			        .target = target,
			        .format = format,
			        .type = opengl::ResourceType::Texture,
			        .instance = logical_device->instance
			    },
			    ResourceTextureExtent{
			        .width = static_cast<std::uint32_t>(width),
			        .height = static_cast<std::uint32_t>(height),
			        .depth_or_array_layers = static_cast<std::uint32_t>(depth_or_array_layers),
			        .mip_levels = static_cast<std::uint32_t>(mip_levels)
			    },
			    flags,
			    default_clear_value
			);
		}
	};

	template <> struct CreateSampler<opengl::LogicalDevice> {
		opengl::LogicalDevice* logical_device;

		Sampler operator()(SamplerDescriptor const& descriptor) const {
			if (!GLAD_GL_ARB_sampler_objects) {
				throw std::runtime_error("An OpenGL sampler requires GL_ARB_sampler_objects");
			}
			GLuint sampler = 0u;
			if (GLAD_GL_ARB_direct_state_access) {
				glCreateSamplers(1u, &sampler);
			} else {
				glGenSamplers(1u, &sampler);
			}
			if (sampler == 0u) {
				throw std::runtime_error("Failed to create an OpenGL sampler");
			}
			glSamplerParameteri(
			    sampler,
			    GL_TEXTURE_WRAP_S,
			    opengl::SamplerAddressMode(descriptor.address_mode_u)
			);
			glSamplerParameteri(
			    sampler,
			    GL_TEXTURE_WRAP_T,
			    opengl::SamplerAddressMode(descriptor.address_mode_v)
			);
			glSamplerParameteri(
			    sampler,
			    GL_TEXTURE_WRAP_R,
			    opengl::SamplerAddressMode(descriptor.address_mode_w)
			);
			glSamplerParameteri(
			    sampler,
			    GL_TEXTURE_MAG_FILTER,
			    opengl::Filter(descriptor.mag_filter)
			);

			GLenum min_filter = opengl::Filter(descriptor.min_filter);
			if (descriptor.max_lod > descriptor.min_lod) {
				switch (descriptor.min_filter) {
					case FilterMode::Nearest:
						min_filter = descriptor.mipmap_filter == MipmapFilterMode::Nearest ?
						    GL_NEAREST_MIPMAP_NEAREST :
						    GL_NEAREST_MIPMAP_LINEAR;
						break;
					case FilterMode::Linear:
						min_filter = descriptor.mipmap_filter == MipmapFilterMode::Nearest ?
						    GL_LINEAR_MIPMAP_NEAREST :
						    GL_LINEAR_MIPMAP_LINEAR;
						break;
					default:
						min_filter = GL_LINEAR_MIPMAP_LINEAR;
				}
			}
			glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, min_filter);

			if (descriptor.max_anisotropy > 1u && GLAD_GL_ARB_texture_filter_anisotropic) {
				glSamplerParameterf(
				    sampler,
				    GL_TEXTURE_MAX_ANISOTROPY,
				    static_cast<GLfloat>(descriptor.max_anisotropy)
				);
			}

			GLenum compare_func = opengl::ComparisonFunction(descriptor.compare_function);
			if (compare_func != GL_NONE) {
				glSamplerParameteri(sampler, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
				glSamplerParameteri(sampler, GL_TEXTURE_COMPARE_FUNC, compare_func);
			} else {
				glSamplerParameteri(sampler, GL_TEXTURE_COMPARE_MODE, GL_NONE);
			}

			glSamplerParameterf(sampler, GL_TEXTURE_MIN_LOD, descriptor.min_lod);
			glSamplerParameterf(sampler, GL_TEXTURE_MAX_LOD, descriptor.max_lod);

			std::array border_color = {0.0f, 0.0f, 0.0f, 0.0f};
			glSamplerParameterfv(sampler, GL_TEXTURE_BORDER_COLOR, border_color.data());

			return MakeSampler(
			    opengl::Sampler{std::make_shared<opengl::ManagedObject>(opengl::ManagedObject(
			        sampler,
			        opengl::ObjectDeleter{opengl::RetiredObjectType::Sampler}
			    ))}
			);
		}
	};

	template <> struct CreateGraphicsPipeline<opengl::LogicalDevice> {
		opengl::LogicalDevice* logical_device;

		Pipeline operator()(pipeline::GraphicsPipelineDescriptor const& descriptor) const {
			ShareContext(logical_device);
			auto shader_target = SelectShaderTarget();
			using EntryPoint = SlangPipelineProgramDescriptor::EntryPoint;
			auto entries = descriptor.program.entry_points;
			bool const mesh = std::ranges::contains(entries, Stage::Mesh, &EntryPoint::stage);
			opengl::Pipeline::MeshLimits mesh_limits;
			if (mesh) {
				/// GL_NV_mesh_shader predates the standardized extension and cannot express every
				/// EXT interface, so mesh pipelines require GL_EXT_mesh_shader.
				if (!GLAD_GL_EXT_mesh_shader || !glDrawMeshTasksEXT) {
					throw std::runtime_error("OpenGL mesh pipelines require GL_EXT_mesh_shader");
				}
				if (shader_target.embedded || shader_target.GLSL_version < 450u) {
					throw std::runtime_error(
					    "OpenGL mesh shader translation requires desktop GLSL 4.50 or newer"
					);
				}
				shader_target.profile = "spirv_1_4";
				bool const task = std::ranges::contains(entries, Stage::Task, &EntryPoint::stage);
				for (GLuint axis = 0u; axis < 3u; ++axis) {
					GLint count = 0;
					glGetIntegeri_v(
					    task ? GL_MAX_TASK_WORK_GROUP_COUNT_EXT : GL_MAX_MESH_WORK_GROUP_COUNT_EXT,
					    axis,
					    &count
					);
					if (count <= 0) {
						throw std::runtime_error("OpenGL returned invalid mesh workgroup limits");
					}
					mesh_limits.group_count[axis] = static_cast<GLuint>(count);
				}
				GLint total = 0;
				glGetIntegerv(
				    task ? GL_MAX_TASK_WORK_GROUP_TOTAL_COUNT_EXT :
				           GL_MAX_MESH_WORK_GROUP_TOTAL_COUNT_EXT,
				    &total
				);
				if (total <= 0) {
					throw std::runtime_error("OpenGL returned invalid mesh workgroup limits");
				}
				mesh_limits.total = static_cast<GLuint>(total);
			}
			slang::TargetDesc target{.format = shader_target.format};
			shader::SlangProgram program(
			    *logical_device->cache,
			    logical_device->log,
			    target,
			    descriptor.program,
			    CacheTag(shader_target.cache_name),
			    shader_target.profile.data()
			);
			auto combined_samplers = MakeCombinedSamplers(program.GetEntryPoints());
			auto binding_units = MakeBindingUnits(program.GetInterface(), combined_samplers);
			auto constant_ranges = MakeConstantRanges(
			    program.GetInterface(),
			    binding_units.constants,
			    GL_UNIFORM_BUFFER
			);
			if (!constant_ranges.empty() && !GLAD_GL_VERSION_4_3 && !GLAD_GL_ES_VERSION_3_1 &&
			    !GLAD_GL_ARB_shader_storage_buffer_object) {
				throw std::runtime_error(
				    "OpenGL pipeline constants require OpenGL 4.3 or OpenGL ES 3.1"
				);
			}

			bool has_vertex_stage = false;
			std::uint32_t stage_mask = 0u;
			std::ranges::for_each(program.GetEntryPoints(), [&](auto const& entry) {
				if (entry.stage == pipeline::Stage::Compute) {
					throw std::invalid_argument(
					    "A compute entry point cannot be used by an OpenGL graphics pipeline"
					);
				}
				(void)ShaderStage(entry.stage);
				if (shader_target.embedded && shader_target.GLSL_version < 320u &&
				    entry.stage != pipeline::Stage::Vertex &&
				    entry.stage != pipeline::Stage::Fragment) {
					throw std::invalid_argument(
					    "OpenGL ES 3.0 and 3.1 graphics pipelines support only vertex and fragment "
						"stages"
					);
				}
				auto stage_bit = 1u << static_cast<std::uint32_t>(entry.stage);
				if (stage_mask & stage_bit) {
					throw std::invalid_argument(
					    "An OpenGL graphics pipeline cannot contain duplicate stages"
					);
				}
				stage_mask |= stage_bit;
				has_vertex_stage |= entry.stage == pipeline::Stage::Vertex;
			});
			if (!has_vertex_stage && !mesh) {
				throw std::invalid_argument("OpenGL graphics pipeline has no vertex entry point");
			}

			auto native_program = CreateProgram(
			    *logical_device->cache,
			    program,
			    descriptor.program.modules.front().name,
			    shader_target,
			    false,
			    combined_samplers,
			    binding_units.bindings,
			    constant_ranges
			);
			return MakePipeline(
			    opengl::Pipeline{
			        opengl::ManagedPipeline(native_program, opengl::PipelineDeleter{}),
			        false,
			        std::vector<pipeline::VertexBufferLayout>(
			            descriptor.vertex.buffers.begin(),
			            descriptor.vertex.buffers.end()
			        ),
			        std::vector<pipeline::VertexAttribute>(
			            descriptor.vertex.attributes.begin(),
			            descriptor.vertex.attributes.end()
			        ),
			        descriptor.primitive,
			        descriptor.rasterization,
			        descriptor.multisample,
			        descriptor.depth_stencil,
			        std::vector<pipeline::ColorTargetState>(
			            descriptor.color_targets.begin(),
			            descriptor.color_targets.end()
			        ),
			        pipeline::MakePipelineBindingMetadata(program.GetInterface()),
			        std::move(binding_units.bindings),
			        std::move(constant_ranges),
			        mesh_limits
			    }
			);
		}
	};

	template <> struct CreateComputePipeline<opengl::LogicalDevice> {
		opengl::LogicalDevice* logical_device;

		Pipeline operator()(pipeline::ComputePipelineDescriptor const& descriptor) const {
			ShareContext(logical_device);
			if (!GLAD_GL_VERSION_4_3 && !GLAD_GL_ES_VERSION_3_1 && !GLAD_GL_ARB_compute_shader) {
				throw std::runtime_error("Compute pipelines require OpenGL 4.3 or OpenGL ES 3.1");
			}
			auto shader_target = SelectShaderTarget();
			slang::TargetDesc target{.format = shader_target.format};
			shader::SlangProgram program(
			    *logical_device->cache,
			    logical_device->log,
			    target,
			    descriptor.program,
			    CacheTag(shader_target.cache_name),
			    shader_target.profile.data()
			);
			auto combined_samplers = MakeCombinedSamplers(program.GetEntryPoints());
			auto binding_units = MakeBindingUnits(program.GetInterface(), combined_samplers);
			auto constant_ranges = MakeConstantRanges(
			    program.GetInterface(),
			    binding_units.constants,
			    GL_UNIFORM_BUFFER
			);
			if (program.GetEntryPoints().size() != 1u ||
			    program.GetEntryPoints().front().stage != pipeline::Stage::Compute) {
				throw std::invalid_argument(
				    "OpenGL compute pipelines require exactly one compute entry point"
				);
			}

			auto native_program = CreateProgram(
			    *logical_device->cache,
			    program,
			    descriptor.program.modules.front().name,
			    shader_target,
			    true,
			    combined_samplers,
			    binding_units.bindings,
			    constant_ranges
			);
			return MakePipeline(
			    opengl::Pipeline{
			        opengl::ManagedPipeline(native_program, opengl::PipelineDeleter{}),
			        true,
			        {},
			        {},
			        {},
			        {},
			        {},
			        std::nullopt,
			        {},
			        pipeline::MakePipelineBindingMetadata(program.GetInterface()),
			        std::move(binding_units.bindings),
			        std::move(constant_ranges)
			    }
			);
		}
	};

	template <> struct CreateScheduler<opengl::LogicalDevice> {
		opengl::LogicalDevice* logical_device;

		execution::CommandScheduler operator()() const {
			/// The scheduler creates a context sharing with this instance, so this thread
			/// must already be current on a context of the same share group.
			ShareContext(logical_device);
			return execution::MakeCommandScheduler(
			    opengl::CommandSchedulerContext(logical_device->instance, logical_device->log)
			);
		}
	};

} // namespace fyuu_rhi
#endif // !defined(__APPLE__)
#endif // !defined(__EMSCRIPTEN__)
