module;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cstring>
#include <string>

#include <limits>

#include <cstdint>
#include <initializer_list>
#include <type_traits>

#include <array>
#include <unordered_map>

#include <optional>
#include <variant>

#include <string_view>

#include <filesystem>

#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <glad/gl.h>
#include <boost/hash2/xxhash.hpp>
#include <boost/scope/scope_fail.hpp>
#include <boost/scope/unique_resource.hpp>
#include <slang.h>
#include <slang-com-ptr.h>
#include <spirv_glsl.hpp>
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))

module fyuu_rhi;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :pipeline;
import :resource;
import :slang_compiler;
import :opengl_instance;
import :opengl_logical_device;
import :opengl_resource;
import :opengl_shared_handle;
import :core;
import :cache_disk;
import :pipeline_dispatching;
import :pipeline_validation;
import :logical_device_dispatching;

import :opengl_pipeline;
import :opengl_utility;

namespace fyuu_rhi::opengl {
	void MeshDispatch::Draw(GladGLContext const& gl, GLuint x, GLuint y, GLuint z) const {
		if (extension == MeshShaderExtension::Unavailable) {
			throw std::logic_error("OpenGL mesh draws require a mesh pipeline");
		}
		if (!x || !y || !z) {
			return;
		}
		if (x > max_groups[0] || y > max_groups[1] || z > max_groups[2] || x > max_total / y / z) {
			throw std::out_of_range("OpenGL mesh draw exceeds the workgroup limits");
		}
		if (extension == MeshShaderExtension::NV) {
			if (group_count_location >= 0) {
				gl.Uniform3ui(group_count_location, x, y, z);
			}
			gl.DrawMeshTasksNV(0, x * y * z);
		} else {
			gl.DrawMeshTasksEXT(x, y, z);
		}
	}

	void PipelineHeader::InternalDestroy(PipelineHeader const& header, GLuint program) noexcept {
		DestroyObject<&GladGLContext::DeleteProgram>(header.logical_device, program);
	}

	LogicalDevice Pipeline::GetLogicalDevice() const {
		if (!Get()) {
			throw std::logic_error("Cannot access an empty OpenGL pipeline");
		}
		return GetHeader().logical_device;
	}

	std::optional<PipelineHeader::GraphicsState> const& Pipeline::GetGraphicsState() const {
		if (!Get()) {
			throw std::logic_error("Cannot query an empty OpenGL pipeline");
		}
		return GetHeader().graphics;
	}

	ProgramBindings const& Pipeline::GetLayout() const {
		if (!Get()) {
			throw std::logic_error("Cannot reflect an empty OpenGL pipeline");
		}
		return GetHeader().layout;
	}
} // namespace fyuu_rhi::opengl

namespace {
	using fyuu_rhi::opengl::LogicalDevice;
	using fyuu_rhi::opengl::MeshShaderExtension;
	using fyuu_rhi::opengl::Pipeline;
	using fyuu_rhi::opengl::ProgramBindings;
	using fyuu_rhi::opengl::ResourceGroup;
	using fyuu_rhi::opengl::ResourceGroupBuilder;
	using fyuu_rhi::pipeline::Stage;

	/** @brief Replaces only the specified array element, deferring shader lookup until Build. */
	void SetBinding(
	    ResourceGroupBuilder& builder,
	    std::string_view path,
	    std::uint32_t array_element,
	    ResourceGroupBuilder::Value&& value
	) {
		if (path.empty() || path.front() == '.' || path.back() == '.' || path.contains("..") ||
		    path.contains('\0')) {
			throw std::invalid_argument("Invalid OpenGL resource binding path");
		}
		for (auto& binding : builder.bindings) {
			if (binding.array_element == array_element && binding.path == path) {
				binding.value = std::move(value);
				return;
			}
		}
		builder.bindings.push_back({std::string(path), std::move(value), array_element});
	}

	/** @brief GL object names are local to their device and object type. */
	void ValidateBindingHandle(ResourceGroupBuilder const& builder, auto const& handle) {
		if (!builder.program) {
			throw std::logic_error("Cannot bind to an empty OpenGL resource group builder");
		}
		if (!handle ||
		    &handle.GetLogicalDevice().GetDevice().GetDispatcher() !=
		        &builder.program.GetLogicalDevice().GetDevice().GetDispatcher()) {
			throw std::invalid_argument(
			    "The OpenGL object must belong to the resource group's device"
			);
		}
	}

	void ValidateBindingView(
	    ResourceGroupBuilder const& builder,
	    fyuu_rhi::opengl::View const& view,
	    bool combined
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		ValidateBindingHandle(builder, view);
		if (combined && !view.GetFlags().Contains(Bits::TextureBinding)) {
			throw std::invalid_argument("A combined OpenGL binding requires a sampled texture");
		}
		if (!view.GetFlags().Contains(Bits::TextureBinding) &&
		    !view.GetFlags().Contains(Bits::StorageBinding) &&
		    !view.GetFlags().Contains(Bits::UniformTexelBuffer) &&
		    !view.GetFlags().Contains(Bits::StorageTexelBuffer)) {
			throw std::invalid_argument("The OpenGL view cannot be bound to a shader");
		}
	}

	/** @brief Match the shader declaration against the effective usage of each bound object. */
	struct ResolveBinding {
		using Bits = fyuu_rhi::ResourceFlagBits;
		using Kind = ResourceGroup::Kind;

		std::string_view path;
		fyuu_rhi::ResourceFlags const& flags;
		SlangResourceShape shape;

		[[noreturn]] void Mismatch() const {
			throw std::invalid_argument(
			    std::format("OpenGL binding does not match shader variable '{}'", path)
			);
		}

		[[nodiscard]] Kind operator()(ResourceGroupBuilder::Buffer const& value) const {
			bool const uniform = flags.Contains(Bits::UniformBuffer);
			if ((!uniform &&
			     (shape == SLANG_TEXTURE_BUFFER || !flags.Contains(Bits::StorageBuffer))) ||
			    !value.handle.GetFlags().Contains(
			        uniform ? Bits::UniformBuffer : Bits::StorageBuffer
			    )) {
				Mismatch();
			}
			if (value.range.offset) {
				auto const alignment =
				    WithDeviceCurrent(value.handle.GetLogicalDevice(), [&](auto const& gl) {
					    GLint bytes{};
					    gl.GetIntegerv(
					        uniform ? GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT :
					                  GL_SHADER_STORAGE_BUFFER_OFFSET_ALIGNMENT,
					        &bytes
					    );
					    return bytes;
				    });
				if (alignment <= 0 || value.range.offset % static_cast<std::size_t>(alignment)) {
					throw std::invalid_argument(
					    std::format("Invalid OpenGL buffer offset for '{}'", path)
					);
				}
			}
			return uniform ? Kind::UniformBuffer : Kind::StorageBuffer;
		}

		[[nodiscard]] Kind operator()(fyuu_rhi::opengl::Sampler const&) const {
			if (!flags.Contains(Bits::SamplerBinding) || flags.Contains(Bits::TextureBinding)) {
				Mismatch();
			}
			return Kind::Sampler;
		}

		[[nodiscard]] bool MatchesDimension(fyuu_rhi::opengl::View const& view) const {
			switch (shape) {
				case SLANG_TEXTURE_1D:
				case SLANG_TEXTURE_1D_ARRAY:
					return view.GetFlags().Contains(Bits::TextureView1D) &&
					    (view.GetTarget() == GL_TEXTURE_1D_ARRAY) ==
					    (shape == SLANG_TEXTURE_1D_ARRAY);
				case SLANG_TEXTURE_2D:
					return view.GetFlags().Contains(Bits::TextureView2D);
				case SLANG_TEXTURE_2D_ARRAY:
					return view.GetFlags().Contains(Bits::TextureView2DArray);
				case SLANG_TEXTURE_3D:
					return view.GetFlags().Contains(Bits::TextureView3D);
				case SLANG_TEXTURE_CUBE:
					return view.GetFlags().Contains(Bits::TextureViewCube);
				case SLANG_TEXTURE_CUBE_ARRAY:
					return view.GetFlags().Contains(Bits::TextureViewCubeArray);
				default:
					return false;
			}
		}

		[[nodiscard]] Kind operator()(fyuu_rhi::opengl::View const& view) const {
			if (flags.Contains(Bits::SamplerBinding)) {
				Mismatch();
			}
			bool const storage = flags.Contains(Bits::StorageBinding);
			if (shape == SLANG_TEXTURE_BUFFER) {
				if (!view.GetFlags().Contains(
				        storage ? Bits::StorageTexelBuffer : Bits::UniformTexelBuffer
				    )) {
					Mismatch();
				}
			} else if (
			    !MatchesDimension(view) ||
			    !view.GetFlags().Contains(storage ? Bits::StorageBinding : Bits::TextureBinding)
			) {
				Mismatch();
			}
			return storage ? Kind::Image : Kind::Texture;
		}

		[[nodiscard]] Kind operator()(ResourceGroupBuilder::Combined const& value) const {
			if (!flags.Contains(Bits::TextureBinding) || !flags.Contains(Bits::SamplerBinding) ||
			    !MatchesDimension(value.view)) {
				Mismatch();
			}
			return Kind::Combined;
		}
	};

	/** @brief Replay the cross-stage pairing order with the array lengths from this reflection. */
	[[nodiscard]] std::vector<ResourceGroup::Unit> ResolveUnits(
	    ResourceGroupBuilder const& builder,
	    slang::ProgramLayout* layout
	) {
		using Binding = ResourceGroupBuilder::Binding;
		using Kind = ResourceGroup::Kind;
		using fyuu_rhi::shader::BindingLocation;
		struct Range {
			std::optional<std::uint32_t> first;
			std::uint32_t count;
			Kind kind;
		};

		std::vector<Range> ranges;
		std::string path;
		GLuint unit = 0;
		std::size_t matched = 0;
		auto Append = [&](this auto const& Self, BindingLocation const& field) -> void {
			if (field.parent && (field.parent->parent || !field.block)) {
				Self(*field.parent);
			}
			auto* variable = field.block && !field.parent ? field.block : field.variable;
			auto const* name = variable->getName();
			if (!name || !*name) {
				throw std::runtime_error("Missing OpenGL shader variable name");
			}
			if (path.empty()) {
				path = name;
			} else {
				path = std::format("{}.{}", path, name);
			}
		};
		auto Resolve = [&](auto const& binding, BindingLocation const& field) {
			path.clear();
			Append(field);
			auto const elements =
			    std::ranges::equal_range(builder.bindings, path, {}, &Binding::path);
			auto& range = ranges.emplace_back();
			range.count = binding.count;
			if (elements.empty()) {
				return;
			}
			auto const first = fyuu_rhi::shader::CheckedUint32(
			    elements.begin() - builder.bindings.begin(),
			    "OpenGL binding index"
			);
			if (std::ranges::contains(ranges, first, &Range::first)) {
				throw std::invalid_argument(
				    std::format("Ambiguous OpenGL shader variable '{}'", path)
				);
			}
			if (elements.size() != binding.count ||
			    elements.back().array_element >= binding.count) {
				throw std::invalid_argument(
				    std::format("OpenGL '{}' requires exactly {} elements", path, binding.count)
				);
			}
			auto const shape = field.variable->getTypeLayout()->unwrapArray()->getResourceShape();
			ResolveBinding const Validate{
			    path,
			    binding.flags,
			    static_cast<SlangResourceShape>(
			        shape & ~(SLANG_TEXTURE_COMBINED_FLAG | SLANG_TEXTURE_SHADOW_FLAG)
			    )
			};
			range.first = first;
			for (auto const& element : elements) {
				range.kind = std::visit(Validate, element.value);
			}
			matched += elements.size();
		};
		fyuu_rhi::shader::VisitBindings(layout, layout, Resolve, [&](auto*, auto*) {
			++unit;
		});
		if (matched != builder.bindings.size()) {
			for (auto const& binding : builder.bindings) {
				if (std::ranges::none_of(ranges, [&](auto const& range) {
					    return range.first && builder.bindings[*range.first].path == binding.path;
				    })) {
					throw std::invalid_argument(
					    std::format("Unknown OpenGL shader variable '{}'", binding.path)
					);
				}
			}
		}

		std::vector<ResourceGroup::Unit> result;
		result.reserve(builder.bindings.size());
		for (auto const& entry : builder.program.GetLayout().units) {
			auto const& range = ranges.at(entry.binding);
			if (range.first) {
				auto const kind =
				    range.kind == Kind::Texture && !entry.sampler ? Kind::Fetch : range.kind;
				for (std::uint32_t i = 0; i < range.count; ++i) {
					result.push_back({unit + i, *range.first + i, kind});
				}
			}
			if (entry.sampler) {
				auto const& sampler = ranges.at(*entry.sampler);
				if (sampler.first) {
					/// @brief SPIRV-Cross pairs one separate sampler with the whole texture array.
					for (std::uint32_t i = 0; i < range.count; ++i) {
						result.push_back({unit + i, *sampler.first, Kind::Sampler});
					}
				}
			}
			unit += range.count;
		}
		return result;
	}

	enum class ProgramKind { Vertex, Mesh, TaskMesh, Compute };

	struct ShaderTarget {
		std::uint32_t version;
		GLuint max_task_outputs;
		MeshShaderExtension mesh;
		bool task;
	};

	[[nodiscard]] ShaderTarget SelectTarget(GladGLContext const& gl, ProgramKind kind) {
		if (!gl.VERSION_3_3 && !gl.ES_VERSION_3_0) {
			throw std::runtime_error("Pipelines require OpenGL 3.3 or OpenGL ES 3.0");
		}
		if (kind == ProgramKind::Compute && !gl.VERSION_4_3 && !gl.ES_VERSION_3_1) {
			throw std::runtime_error("Compute pipelines require OpenGL 4.3 or OpenGL ES 3.1");
		}
		bool const mesh = kind == ProgramKind::Mesh || kind == ProgramKind::TaskMesh;
		auto const extension = mesh ? fyuu_rhi::opengl::SelectMeshShaderExtension(gl) :
		                              MeshShaderExtension::Unavailable;
		if (mesh && extension == MeshShaderExtension::Unavailable) {
			throw std::runtime_error(
			    "OpenGL mesh pipelines require GL_EXT_mesh_shader or GL_NV_mesh_shader"
			);
		}
		GLint major{}, minor{};
		gl.GetIntegerv(GL_MAJOR_VERSION, &major);
		gl.GetIntegerv(GL_MINOR_VERSION, &minor);
		GLint max_task_outputs{};
		if (kind == ProgramKind::TaskMesh && extension == MeshShaderExtension::NV) {
			gl.GetIntegerv(GL_MAX_TASK_OUTPUT_COUNT_NV, &max_task_outputs);
			if (max_task_outputs <= 0) {
				throw std::runtime_error("OpenGL returned an invalid NV task output limit");
			}
		}
		return {
		    .version = static_cast<std::uint32_t>(major * 100 + minor * 10),
		    .max_task_outputs = static_cast<GLuint>(max_task_outputs),
		    .mesh = extension,
		    .task = kind == ProgramKind::TaskMesh
		};
	}

	[[nodiscard]] fyuu_rhi::opengl::MeshDispatch MeshLimits(
	    GladGLContext const& gl,
	    ShaderTarget target,
	    GLuint program
	) {
		if (target.mesh == MeshShaderExtension::Unavailable) {
			return {};
		}
		auto Limit = [](GLint value) {
			if (value <= 0) {
				throw std::runtime_error("OpenGL returned an invalid mesh workgroup limit");
			}
			return static_cast<GLuint>(value);
		};
		GLint total{};
		if (target.mesh == MeshShaderExtension::NV) {
			gl.GetIntegerv(GL_MAX_DRAW_MESH_TASKS_COUNT_NV, &total);
			auto const count = Limit(total);
			return {
			    {count, count, count},
			    count,
			    target.mesh,
			    gl.GetUniformLocation(program, "fyuuDrawGroups")
			};
		}
		gl.GetIntegerv(
		    target.task ? GL_MAX_TASK_WORK_GROUP_TOTAL_COUNT_EXT :
		                  GL_MAX_MESH_WORK_GROUP_TOTAL_COUNT_EXT,
		    &total
		);
		auto Axis = [&](GLuint axis) {
			GLint count{};
			gl.GetIntegeri_v(
			    target.task ? GL_MAX_TASK_WORK_GROUP_COUNT_EXT : GL_MAX_MESH_WORK_GROUP_COUNT_EXT,
			    axis,
			    &count
			);
			return Limit(count);
		};
		return {{Axis(0), Axis(1), Axis(2)}, Limit(total), target.mesh};
	}

	[[nodiscard]] GLenum ShaderStage(Stage stage, ShaderTarget target) {
		switch (stage) {
			case Stage::Vertex:
				return GL_VERTEX_SHADER;
			case Stage::Fragment:
				return GL_FRAGMENT_SHADER;
			case Stage::Hull:
			case Stage::Domain:
			case Stage::Geometry:
				if (target.version < 320 ||
				    (target.version >= 330 && target.version < 400 && stage != Stage::Geometry)) {
					throw std::invalid_argument(
					    "Unsupported OpenGL geometry or tessellation stage"
					);
				}
				return stage == Stage::Geometry ? GL_GEOMETRY_SHADER :
				    stage == Stage::Hull        ? GL_TESS_CONTROL_SHADER :
				                                  GL_TESS_EVALUATION_SHADER;
			case Stage::Compute:
				return GL_COMPUTE_SHADER;
			case Stage::Task:
				return target.mesh == MeshShaderExtension::NV ? GL_TASK_SHADER_NV :
				                                                GL_TASK_SHADER_EXT;
			case Stage::Mesh:
				return target.mesh == MeshShaderExtension::NV ? GL_MESH_SHADER_NV :
				                                                GL_MESH_SHADER_EXT;
			default:
				throw std::invalid_argument("Unsupported OpenGL pipeline stage");
		}
	}

	/** @brief Assigns GL units across stages during SPIR-V translation. */
	struct ProgramLayout {
		struct BindingRange {
			std::uint32_t slot;
			std::uint32_t space;
			std::uint32_t count;
		};

		std::vector<BindingRange> bindings;
		std::vector<ProgramBindings::Unit> units;
		std::vector<std::pair<std::uint32_t, std::uint32_t>> primitive_locations;
		std::uint32_t constant_count = 0;
		bool mesh_has_payload = false;

		[[nodiscard]] std::uint32_t Binding(GLuint space, GLuint slot) const {
			auto const it = std::ranges::find_if(bindings, [&](auto const& binding) {
				return binding.space == space && binding.slot == slot;
			});
			if (it == bindings.end()) {
				throw std::runtime_error(
				    std::format("Missing OpenGL binding at space {}, slot {}", space, slot)
				);
			}
			return static_cast<std::uint32_t>(it - bindings.begin());
		}

		[[nodiscard]] GLuint Unit(
		    std::uint32_t binding,
		    std::optional<std::uint32_t> sampler = std::nullopt
		) {
			auto unit = constant_count;
			for (auto const& entry : units) {
				if (entry.binding == binding && entry.sampler == sampler) {
					return unit;
				}
				unit += bindings[entry.binding].count;
			}
			if (bindings[binding].count > std::numeric_limits<GLuint>::max() - unit) {
				throw std::overflow_error("OpenGL binding unit range overflow");
			}
			units.push_back({binding, sampler});
			return unit;
		}
	};

	[[nodiscard]] ProgramLayout ReflectLayout(slang::ProgramLayout* layout, ShaderTarget target) {
		using Category = slang::ParameterCategory;
		using fyuu_rhi::shader::CheckedUint32;
		ProgramLayout result;
		fyuu_rhi::shader::VisitBindings(
		    layout,
		    layout,
		    [&](auto const& binding, auto const&) {
			    if (binding.space == ~0u || binding.slot == ~0u || !binding.count ||
				    std::ranges::any_of(result.bindings, [&](auto const& previous) {
				        return previous.space == binding.space && previous.slot == binding.slot;
			        })) {
				    throw std::invalid_argument(
				        "OpenGL requires distinct finite bindings and nonempty arrays"
				    );
			    }
			    result.bindings.push_back({binding.slot, binding.space, binding.count});
		    },
		    [&](auto* variable, auto*) {
			    auto* type = variable->getTypeLayout();
			    if (target.version < 310 || (target.version >= 330 && target.version < 430)) {
				    throw std::runtime_error(
				        "OpenGL pipeline constants require OpenGL 4.3 or OpenGL ES 3.1"
				    );
			    }
			    auto* block = type->getElementTypeLayout();
			    CheckedUint32((block ? block : type)->getSize(Category::Uniform), "constant size");
			    ++result.constant_count;
		    }
		);
		return result;
	}

	/** @brief SPIRV-Cross discovers mesh stages under Vulkan semantics before emitting GLSL. */
	class OpenGLShaderCompiler : public spirv_cross::CompilerGLSL {
	protected:
		ShaderTarget const m_target;

		void emit_header() override {
			options.vulkan_semantics = false;
			options.version = m_target.version;
			options.es = m_target.version < 330;
			CompilerGLSL::emit_header();
		}

	public:
		OpenGLShaderCompiler(std::vector<std::uint32_t>&& words, ShaderTarget target) :
		    CompilerGLSL(std::move(words)), m_target(target) {
		}

		/** @brief Remaps separate images and samplers before either half loses its set number. */
		void BindResources(ProgramLayout& layout) {
			auto Binding = [&](spirv_cross::ID id) {
				return layout.Binding(
				    get_decoration(id, spv::DecorationDescriptorSet),
				    get_decoration(id, spv::DecorationBinding)
				);
			};
			auto Bind = [&](spirv_cross::ID id, GLuint unit) {
				set_decoration(id, spv::DecorationBinding, unit);
				unset_decoration(id, spv::DecorationDescriptorSet);
			};
			auto const resources = get_shader_resources();
			auto const model = get_execution_model();
			if (m_target.mesh == MeshShaderExtension::NV && m_target.task &&
			    (model == spv::ExecutionModelMeshEXT || model == spv::ExecutionModelTaskEXT)) {
				for (auto id : global_variables) {
					auto& variable = get<spirv_cross::SPIRVariable>(id);
					if (variable.storage != spv::StorageClassTaskPayloadWorkgroupEXT ||
					    is_hidden_variable(variable, true)) {
						continue;
					}
					if (model == spv::ExecutionModelMeshEXT) {
						layout.mesh_has_payload = true;
					} else if (!layout.mesh_has_payload) {
						/// @note Keep task-local accesses without adding an unmatched NV output.
						variable.storage = spv::StorageClassWorkgroup;
					}
				}
			}
			if (m_target.mesh != MeshShaderExtension::Unavailable &&
			    (model == spv::ExecutionModelMeshEXT || model == spv::ExecutionModelFragment)) {
				auto const& varyings = model == spv::ExecutionModelMeshEXT ?
				    resources.stage_outputs :
				    resources.stage_inputs;
				for (auto const& varying : varyings) {
					if (!has_decoration(varying.id, spv::DecorationLocation)) {
						continue;
					}
					auto const location = std::pair{
					    get_decoration(varying.id, spv::DecorationLocation),
					    get_decoration(varying.id, spv::DecorationComponent)
					};
					/// @note Slang can omit PerPrimitiveEXT on the matching fragment input.
					if (model == spv::ExecutionModelMeshEXT) {
						if (has_decoration(varying.id, spv::DecorationPerPrimitiveEXT)) {
							layout.primitive_locations.push_back(location);
						}
					} else if (std::ranges::contains(layout.primitive_locations, location)) {
						set_decoration(varying.id, spv::DecorationPerPrimitiveEXT);
					}
					/// @note NV drivers count the outer mesh array towards explicit location usage.
					if (m_target.mesh == MeshShaderExtension::NV) {
						set_name(
						    varying.id,
						    std::format("fyuuVarying{}_{}", location.first, location.second)
						);
						unset_decoration(varying.id, spv::DecorationLocation);
						unset_decoration(varying.id, spv::DecorationComponent);
					}
				}
			}
			auto const dummy = build_dummy_sampler_for_combined_images();
			build_combined_image_samplers();
			for (auto const& pair : get_combined_image_samplers()) {
				auto const sampler = pair.sampler_id == dummy ?
				    std::nullopt :
				    std::optional{Binding(pair.sampler_id)};
				auto const unit = layout.Unit(Binding(pair.image_id), sampler);
				Bind(pair.combined_id, unit);
				set_name(pair.combined_id, std::format("fyuuCombined{}", unit));
			}
			auto Remap = [&](auto const& list) {
				for (auto const& resource : list) {
					Bind(resource.id, layout.Unit(Binding(resource.id)));
				}
			};
			Remap(resources.uniform_buffers);
			Remap(resources.storage_buffers);
			Remap(resources.sampled_images);
			Remap(resources.storage_images);
			/// @brief SPIRV-Cross emits separate buffer images directly as samplerBuffer.
			for (auto const& image : resources.separate_images) {
				if (get_type(image.type_id).image.dim == spv::DimBuffer) {
					Bind(image.id, layout.Unit(Binding(image.id)));
				}
			}
			Remap(resources.atomic_counters);
			if (resources.push_constant_buffers.size() > layout.constant_count) {
				throw std::runtime_error("OpenGL shader has an unmatched pipeline constant block");
			}
			for (std::size_t i = 0; i < resources.push_constant_buffers.size(); ++i) {
				Bind(resources.push_constant_buffers[i].id, static_cast<GLuint>(i));
			}
		}

		[[nodiscard]] std::string Translate(ProgramLayout& layout) {
			auto const model = get_execution_model();
			bool const mesh =
			    model == spv::ExecutionModelMeshEXT || model == spv::ExecutionModelTaskEXT;
			options.version = mesh ? std::max(m_target.version, 450u) : m_target.version;
			options.es = options.version < 330;
			options.vulkan_semantics = mesh;
			options.fragment.default_float_precision = Options::Mediump;
			options.fragment.default_int_precision = Options::Highp;
			options.emit_push_constant_as_uniform_buffer = layout.constant_count != 0;
			BindResources(layout);
			return compile();
		}
	};

	/** @brief Lowers Slang's EXT mesh operations to the NV task and primitive output ABI. */
	class NVShaderCompiler final : public OpenGLShaderCompiler {
		struct PrimitiveIndex {
			std::uint32_t index;
			std::uint32_t width;
		};

		std::unordered_map<std::uint32_t, PrimitiveIndex> m_indices;

		/** @brief NV allows a single task block, even when the shader supplies no payload. */
		[[nodiscard]] std::string TaskBlock(spirv_cross::SPIRVariable const* payload) {
			auto const* direction =
			    get_execution_model() == spv::ExecutionModelTaskEXT ? "out" : "in";
			if (payload) {
				auto const& type = get_variable_data_type(*payload);
				return std::format(
				    "taskNV {} FyuuTask {{ uvec3 fyuuMeshGroups; {}; }}",
				    direction,
				    CompilerGLSL::variable_decl(type, to_name(payload->self))
				);
			}
			return std::format("taskNV {} FyuuTask {{ uvec3 fyuuMeshGroups; }}", direction);
		}

		void emit_header() override {
			for (auto& extension : forced_extensions) {
				if (extension == "GL_EXT_mesh_shader") {
					extension = "GL_NV_mesh_shader";
				}
			}
			auto const model = get_execution_model();
			OpenGLShaderCompiler::emit_header();
			if (model != spv::ExecutionModelTaskEXT && model != spv::ExecutionModelMeshEXT) {
				return;
			}
			resource_names.insert(
			    {"fyuuGroupID", "fyuuDrawGroups", "fyuuMeshGroups", "fyuuGroups"}
			);
			if (model == spv::ExecutionModelTaskEXT || !m_target.task) {
				statement("uniform uvec3 fyuuDrawGroups;");
			}
			statement("uvec3 fyuuGroupID(uvec3 groups)");
			begin_scope();
			statement("uint i = gl_WorkGroupID.x;");
			statement("uint row = i / groups.x;");
			statement("return uvec3(i % groups.x, row % groups.y, row / groups.y);");
			end_scope();

			if (m_target.task) {
				for (auto id : global_variables) {
					auto const& variable = get<spirv_cross::SPIRVariable>(id);
					if (variable.storage == spv::StorageClassTaskPayloadWorkgroupEXT &&
					    !is_hidden_variable(variable, true)) {
						set_name(id, "fyuuPayload");
						return;
					}
				}
				statement(TaskBlock(nullptr), ";");
			}
		}

		using CompilerGLSL::variable_decl;

		std::string variable_decl(spirv_cross::SPIRVariable const& variable) override {
			if (variable.storage == spv::StorageClassTaskPayloadWorkgroupEXT) {
				return TaskBlock(&variable);
			}
			return CompilerGLSL::variable_decl(variable);
		}

		std::string to_interpolation_qualifiers(spirv_cross::Bitset const& flags) override {
			if (!flags.get(spv::DecorationPerPrimitiveEXT)) {
				return CompilerGLSL::to_interpolation_qualifiers(flags);
			}
			auto qualifiers = flags;
			qualifiers.clear(spv::DecorationPerPrimitiveEXT);
			/// @note NVIDIA 621.47 accepts perprimitiveNV in fragments but rejects the directive.
			if (get_execution_model() != spv::ExecutionModelFragment) {
				require_extension_internal("GL_NV_mesh_shader");
			}
			return std::format(
			    "{}perprimitiveNV ",
			    CompilerGLSL::to_interpolation_qualifiers(qualifiers)
			);
		}

		std::string builtin_to_glsl(spv::BuiltIn builtin, spv::StorageClass storage) override {
			auto const* groups =
			    m_target.task && get_execution_model() == spv::ExecutionModelMeshEXT ?
			    "fyuuMeshGroups" :
			    "fyuuDrawGroups";
			switch (builtin) {
				case spv::BuiltInWorkgroupId:
					return std::format("fyuuGroupID({})", groups);
				case spv::BuiltInNumWorkgroups:
					return groups;
				case spv::BuiltInGlobalInvocationId:
					return std::format(
					    "(fyuuGroupID({}) * gl_WorkGroupSize + gl_LocalInvocationID)",
					    groups
					);
				case spv::BuiltInCullPrimitiveEXT:
				case spv::BuiltInPrimitiveShadingRateKHR:
					throw std::invalid_argument(
					    "GL_NV_mesh_shader cannot represent this EXT primitive output"
					);
				default:
					return CompilerGLSL::builtin_to_glsl(builtin, storage);
			}
		}

		void emit_mesh_tasks(spirv_cross::SPIRBlock& block) override {
			auto const& groups = block.mesh.groups;
			auto ConstantCount = [this](spirv_cross::ID id) {
				auto const* count = maybe_get<spirv_cross::SPIRConstant>(id);
				return count && !count->specialization ? count->scalar() : 0u;
			};
			auto const x = ConstantCount(groups[0]);
			auto const y = ConstantCount(groups[1]);
			auto const z = ConstantCount(groups[2]);
			if (y && z && x > m_target.max_task_outputs / y / z) {
				throw std::out_of_range("Mesh task output exceeds GL_MAX_TASK_OUTPUT_COUNT_NV");
			}

			begin_scope();
			statement(
			    "uvec3 fyuuGroups = uvec3(",
			    to_unpacked_expression(groups[0]),
			    ", ",
			    to_unpacked_expression(groups[1]),
			    ", ",
			    to_unpacked_expression(groups[2]),
			    ");"
			);
			statement("barrier();");
			statement("if (gl_LocalInvocationIndex == 0u)");
			begin_scope();
			statement("fyuuMeshGroups = fyuuGroups;");
			/// @note Dynamic counts must fit the NV limit before multiplying the dimensions.
			statement(
			    "gl_TaskCountNV = all(notEqual(fyuuGroups, uvec3(0u))) && fyuuGroups.x <= ",
			    m_target.max_task_outputs,
			    "u / fyuuGroups.y / fyuuGroups.z ? fyuuGroups.x * fyuuGroups.y * fyuuGroups.z : 0u;"
			);
			end_scope();
			end_scope();
			statement("return;");
		}

		void emit_instruction(spirv_cross::Instruction const& instruction) override {
			if (instruction.op == spv::OpSetMeshOutputsEXT) {
				auto const* operands = stream(instruction);
				statement(
				    "if (gl_LocalInvocationIndex == 0u) { gl_PrimitiveCountNV = ",
				    to_unpacked_expression(operands[1]),
				    "; }"
				);
				return;
			}
			if (instruction.op == spv::OpAccessChain ||
			    instruction.op == spv::OpInBoundsAccessChain) {
				auto const* operands = stream(instruction);
				if (instruction.length >= 4 &&
				    get_execution_model() == spv::ExecutionModelMeshEXT &&
				    has_decoration(operands[2], spv::DecorationPerPrimitiveEXT) &&
				    !has_decoration(operands[2], spv::DecorationBuiltIn) &&
				    maybe_get<spirv_cross::SPIRConstant>(operands[3])) {
					CompilerGLSL::emit_instruction(instruction);
					/// @note NVIDIA 621.47 aliases constant primitive indices to element zero.
					/// The native one-dimensional NV dispatch always has a zero Y coordinate.
					auto& expression = get<spirv_cross::SPIRExpression>(operands[1]).expression;
					auto const bracket = expression.find('[');
					if (bracket == std::string::npos) {
						throw std::runtime_error("Missing NV primitive output index");
					}
					auto const view = std::string_view{expression};
					expression = std::format(
					    "{}[gl_WorkGroupID.y + {}",
					    view.substr(0, bracket),
					    view.substr(bracket + 1)
					);
					return;
				}
				auto const builtin = get_decoration(operands[2], spv::DecorationBuiltIn);
				if (builtin == spv::BuiltInPrimitiveTriangleIndicesEXT ||
				    builtin == spv::BuiltInPrimitiveLineIndicesEXT ||
				    builtin == spv::BuiltInPrimitivePointIndicesEXT) {
					if (instruction.length != 4) {
						throw std::invalid_argument(
						    "NV mesh output requires a complete primitive index"
						);
					}
					auto const width = builtin == spv::BuiltInPrimitiveTriangleIndicesEXT ? 3u :
					    builtin == spv::BuiltInPrimitiveLineIndicesEXT                    ? 2u :
					                                                                        1u;
					m_indices.insert_or_assign(operands[1], PrimitiveIndex{operands[3], width});
				}
			}
			CompilerGLSL::emit_instruction(instruction);
		}

		/** @brief NV stores scalar indices consecutively, including line and triangle vertices. */
		void emit_store_statement(std::uint32_t lhs, std::uint32_t rhs) override {
			auto const it = m_indices.find(lhs);
			if (it == m_indices.end()) {
				CompilerGLSL::emit_store_statement(lhs, rhs);
				return;
			}
			auto const [index, width] = it->second;
			auto const value = to_unpacked_expression(rhs);
			if (width == 1) {
				statement("gl_PrimitiveIndicesNV[", to_expression(index), "] = ", value, ";");
			} else {
				statement("{");
				statement(
				    "    uint fyuuBaseIndex = uint(",
				    to_expression(index),
				    ") * ",
				    width,
				    "u;"
				);
				statement("    uvec", width, " fyuuIndices = ", value, ";");
				for (unsigned i = 0; i < width; ++i) {
					statement(
					    "    gl_PrimitiveIndicesNV[fyuuBaseIndex + ",
					    i,
					    "u] = fyuuIndices[",
					    i,
					    "];"
					);
				}
				statement("}");
			}
			register_write(lhs);
		}

	public:
		using OpenGLShaderCompiler::OpenGLShaderCompiler;

		std::string compile() override {
			auto source = CompilerGLSL::compile();
			if (get_execution_model() != spv::ExecutionModelMeshEXT) {
				return source;
			}
			/** @note SPIRV-Cross hardcodes these interface block names in access chains. */
			static constexpr std::pair<std::string_view, std::string_view> s_builtins[]{
			    {"gl_MeshPerVertexEXT", "gl_MeshPerVertexNV"},
			    {"gl_MeshPerPrimitiveEXT", "gl_MeshPerPrimitiveNV"},
			    {"gl_MeshVerticesEXT", "gl_MeshVerticesNV"},
			    {"gl_MeshPrimitivesEXT", "gl_MeshPrimitivesNV"}
			};
			for (auto const& [ext, nv] : s_builtins) {
				auto pos = source.find(ext);
				while (pos != std::string::npos) {
					source.replace(pos, ext.size(), nv);
					pos = source.find(ext, pos + nv.size());
				}
			}
			return source;
		}
	};

	struct ShaderSource {
		std::string_view name;
		std::string source;
		GLenum stage;
	};

	[[nodiscard]] std::vector<std::uint32_t> SPIRVWords(fyuu_rhi::shader::ShaderCode const& code) {
		auto const bytes = std::visit(
		    []<class T>(T const& storage) -> std::span<std::byte const> {
			    if constexpr (std::is_same_v<T, std::vector<std::byte>>) {
				    return storage;
			    } else {
				    return {
				        static_cast<std::byte const*>(storage->getBufferPointer()),
				        storage->getBufferSize()
				    };
			    }
		    },
		    code
		);
		if (bytes.empty() || bytes.size() % sizeof(std::uint32_t)) {
			throw std::runtime_error("Slang produced invalid OpenGL SPIR-V");
		}
		std::vector<std::uint32_t> words(bytes.size() / sizeof(std::uint32_t));
		std::memcpy(words.data(), bytes.data(), bytes.size());
		return words;
	}

	/** @brief Includes the actual translated dialect, binding assignments and driver in the key. */
	[[nodiscard]] std::string ProgramKey(
	    GladGLContext const& gl,
	    std::span<ShaderSource const> sources
	) {
		boost::hash2::xxhash_64 hash;
		auto Hash = [&](std::string_view value) {
			auto const size = value.size();
			hash.update(&size, sizeof(size));
			hash.update(value.data(), size);
		};
		for (GLenum property : {GL_VENDOR, GL_RENDERER, GL_VERSION, GL_SHADING_LANGUAGE_VERSION}) {
			auto const* text = reinterpret_cast<char const*>(gl.GetString(property));
			if (!text) {
				return {};
			}
			Hash(text);
		}
		for (auto const& entry : sources) {
			hash.update(&entry.stage, sizeof(entry.stage));
			Hash(entry.source);
		}
		return std::format("{:016x}.bin", hash.result());
	}

	/** @brief Driver binaries are only consumed by a context advertising their format. */
	struct ProgramCache {
		LogicalDevice& device;
		std::string_view name;
		std::string_view kind;
		std::string key;

		void Access(auto const& Operation) const {
			try {
				device.GetDevice().GetDiskCache().WithPipelineFile(
				    key,
				    "opengl",
				    kind,
				    name,
				    Operation
				);
			} catch (std::filesystem::filesystem_error const& error) {
				device.GetDevice().WriteLog(fyuu_rhi::log::Level::Warning, error.what());
			}
		}

		[[nodiscard]] bool Load(GLuint program) const {
			std::vector<std::byte> data;
			Access([&](auto const& path) {
				data = fyuu_rhi::cache::ReadBytes(path);
			});
			if (data.size() <= sizeof(GLenum) ||
			    !std::in_range<GLsizei>(data.size() - sizeof(GLenum))) {
				return false;
			}
			GLenum format{};
			std::memcpy(&format, data.data(), sizeof(format));
			GLint count{};
			auto const& gl = device.GetDevice().GetDispatcher();
			gl.GetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &count);
			if (count <= 0) {
				return false;
			}
			std::vector<GLint> formats(static_cast<std::size_t>(count));
			gl.GetIntegerv(GL_PROGRAM_BINARY_FORMATS, formats.data());
			if (!std::ranges::contains(formats, static_cast<GLint>(format))) {
				return false;
			}
			auto const bytes = std::span(data).subspan(sizeof(format));
			gl.ProgramBinary(program, format, bytes.data(), static_cast<GLsizei>(bytes.size()));
			GLint linked{};
			gl.GetProgramiv(program, GL_LINK_STATUS, &linked);
			return linked == GL_TRUE;
		}

		void Save(GLuint program) const {
			GLint length{};
			auto const& gl = device.GetDevice().GetDispatcher();
			gl.GetProgramiv(program, GL_PROGRAM_BINARY_LENGTH, &length);
			if (length <= 0) {
				return;
			}
			GLenum format{};
			GLsizei written{};
			std::vector<std::byte> data(sizeof(format) + static_cast<std::size_t>(length));
			gl.GetProgramBinary(program, length, &written, &format, data.data() + sizeof(format));
			if (written <= 0) {
				return;
			}
			std::memcpy(data.data(), &format, sizeof(format));
			data.resize(sizeof(format) + static_cast<std::size_t>(written));
			bool failed = false;
			Access([&](auto const& path) {
				failed = !fyuu_rhi::cache::WriteFileAtomically(path, data);
			});
			if (failed) {
				device.GetDevice().WriteLog(
				    fyuu_rhi::log::Level::Warning,
				    "Failed to cache OpenGL program binary"
				);
			}
		}
	};

	[[nodiscard]] std::string InfoLog(GLuint object, auto GetParameter, auto GetLog) {
		GLint length{};
		GetParameter(object, GL_INFO_LOG_LENGTH, &length);
		if (length <= 1) {
			return {};
		}
		std::string result(static_cast<std::size_t>(length), '\0');
		GLsizei written{};
		GetLog(object, length, &written, result.data());
		result.resize(static_cast<std::size_t>(written));
		return result;
	}

	void LinkProgram(
	    GLuint program,
	    std::span<ShaderSource const> sources,
	    ProgramCache const& cache
	) {
		auto const& gl = cache.device.GetDevice().GetDispatcher();
		if (!cache.key.empty()) {
			if (cache.Load(program)) {
				return;
			}
			gl.ProgramParameteri(program, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
		}
		std::vector<boost::scope::unique_resource<GLuint, PFNGLDELETESHADERPROC>> shaders;
		shaders.reserve(sources.size());
		for (auto const& entry : sources) {
			auto const shader = gl.CreateShader(entry.stage);
			if (!shader) {
				std::runtime_error const failure(
				    std::format("Failed to create OpenGL shader {}", entry.name)
				);
				cache.device.GetDevice().WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				throw failure;
			}
			shaders.emplace_back(shader, gl.DeleteShader);
			auto const* source = entry.source.c_str();
			gl.ShaderSource(shader, 1, &source, nullptr);
			gl.CompileShader(shader);
			GLint compiled{};
			gl.GetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
			if (!compiled) {
				std::runtime_error const failure(
				    std::format(
				        "OpenGL compilation of '{}' failed: {}\n{}",
				        entry.name,
				        InfoLog(shader, gl.GetShaderiv, gl.GetShaderInfoLog),
				        entry.source
				    )
				);
				cache.device.GetDevice().WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				throw failure;
			}
			gl.AttachShader(program, shader);
		}
		gl.LinkProgram(program);
		GLint linked{};
		gl.GetProgramiv(program, GL_LINK_STATUS, &linked);
		if (!linked) {
			std::runtime_error const failure(
			    std::format(
			        "OpenGL {} pipeline link failed: {}",
			        cache.kind,
			        InfoLog(program, gl.GetProgramiv, gl.GetProgramInfoLog)
			    )
			);
			cache.device.GetDevice().WriteLog(fyuu_rhi::log::Level::Error, failure.what());
			throw failure;
		}
		for (auto const& shader : shaders) {
			gl.DetachShader(program, shader.get());
		}
		if (!cache.key.empty()) {
			cache.Save(program);
		}
	}

	struct RejectPipeline {
		LogicalDevice const& device;

		[[noreturn]] void operator()(char const* message) const {
			std::invalid_argument const failure(message);
			device.GetDevice().WriteLog(fyuu_rhi::log::Level::Error, failure.what());
			throw failure;
		}
	};

	[[nodiscard]] Pipeline CompileProgram(
	    LogicalDevice& device,
	    fyuu_rhi::shader::Program const& program,
	    ProgramKind kind,
	    std::optional<fyuu_rhi::opengl::PipelineHeader::GraphicsState> graphics
	) {
		fyuu_rhi::shader::Compiler compiler{
		    program,
		    [&](fyuu_rhi::log::Level level, std::string_view message) {
			    device.GetDevice().WriteLog(level, message);
		    }
		};
		auto const target = WithDeviceCurrent(device, [&](auto const& gl) {
			return SelectTarget(gl, kind);
		});

		auto const* profile =
		    target.mesh == MeshShaderExtension::Unavailable ? "spirv_1_3" : "spirv_1_4";
		slang::TargetDesc const targets[]{
		    {.format = SLANG_SPIRV, .profile = compiler.global->findProfile(profile)}
		};
		auto session = compiler.CreateSession(targets);
		auto linked = compiler.LinkProgram(session.get());
		auto* reflection = compiler.Layout(linked.get(), 0);
		auto const entries = program.entry_points;
		for (std::size_t i = 0; i < entries.size(); ++i) {
			auto* entry = reflection->getEntryPointByIndex(static_cast<SlangUInt>(i));
			if (!entry || entry->getStage() != fyuu_rhi::shader::ShaderStage(entries[i].stage)) {
				compiler.Reject(std::format("Slang stage mismatch: {}", entries[i].name));
			}
		}
		auto layout = ReflectLayout(reflection, target);
		auto const code = compiler.CompileEntryPoints(
		    device.GetDevice().GetDiskCache(),
		    linked.get(),
		    SLANG_SPIRV
		);
		std::vector<ShaderSource> sources;
		sources.reserve(entries.size());
		/// @brief Determine the mesh interface before translating its task and fragment stages.
		for (bool const mesh_pass : {true, false}) {
			for (std::size_t i = 0; i < entries.size(); ++i) {
				if ((entries[i].stage == Stage::Mesh) != mesh_pass) {
					continue;
				}
				auto const stage = ShaderStage(entries[i].stage, target);
				auto source = target.mesh == MeshShaderExtension::NV ?
				    NVShaderCompiler{SPIRVWords(code[i]), target}.Translate(layout) :
				    OpenGLShaderCompiler{SPIRVWords(code[i]), target}.Translate(layout);
				sources.push_back({entries[i].name, std::move(source), stage});
			}
		}

		auto bindings = ProgramBindings{
		    fyuu_rhi::shader::CompiledModules::Capture(session.get(), program, targets[0].profile),
		    std::move(layout.units)
		};
		return WithDeviceCurrent(device, [&](auto const& gl) {
			if (!gl.CreateProgram || !gl.DeleteProgram || !gl.CreateShader || !gl.DeleteShader ||
			    !gl.ShaderSource || !gl.CompileShader || !gl.AttachShader || !gl.DetachShader ||
			    !gl.LinkProgram || !gl.GetShaderiv || !gl.GetShaderInfoLog || !gl.GetProgramiv ||
			    !gl.GetProgramInfoLog) {
				std::runtime_error const failure(
				    "OpenGL shader or program entry points are unavailable"
				);
				device.GetDevice().WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				throw failure;
			}
			auto const name = gl.CreateProgram();
			if (!name) {
				std::runtime_error const failure("Failed to create an OpenGL pipeline program");
				device.GetDevice().WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				throw failure;
			}
			boost::scope::scope_fail rollback{[&gl, name]() noexcept {
				gl.DeleteProgram(name);
			}};
			bool const binary =
			    (gl.VERSION_4_1 || gl.ARB_get_program_binary || gl.ES_VERSION_3_0) &&
			    gl.ProgramBinary && gl.GetProgramBinary && gl.ProgramParameteri;
			LinkProgram(
			    name,
			    sources,
			    {device,
				 program.modules.front().name,
				 kind == ProgramKind::Compute ? "compute" : "graphics",
				 binary ? ProgramKey(gl, sources) : std::string{}}
			);
			if (graphics) {
				graphics->mesh = MeshLimits(gl, target, name);
			}
			return Pipeline{name, device, std::move(bindings), std::move(graphics)};
		});
	}
} // namespace

namespace fyuu_rhi {
	std::vector<pipeline::GlobalVariableMetadata> GetGlobalVariables<
	    opengl::Pipeline>::operator()() const {
		return pipeline.GetLayout().modules.ReflectGlobalVariables(SLANG_SPIRV);
	}

	opengl::ResourceGroupBuilder CreateResourceGroupBuilder<opengl::Pipeline>::operator()(
	    std::string_view name
	) const {
		if (!pipeline) {
			throw std::logic_error("Cannot create a resource group on an empty OpenGL pipeline");
		}
		if (name.empty()) {
			throw std::invalid_argument("OpenGL resource group name cannot be empty");
		}

		return {.program = pipeline, .name = std::string(name)};
	}

	void BindBuffer<opengl::ResourceGroupBuilder, opengl::Resource>::operator()(
	    std::string_view path,
	    opengl::Resource const& buffer,
	    std::size_t offset,
	    std::size_t size,
	    std::uint32_t array_element
	) const {
		using Bits = ResourceFlagBits;
		ValidateBindingHandle(builder, buffer);
		if (!std::holds_alternative<std::size_t>(buffer.GetMetadata()) ||
		    (!buffer.GetFlags().Contains(Bits::UniformBuffer) &&
		     !buffer.GetFlags().Contains(Bits::StorageBuffer))) {
			throw std::invalid_argument(
			    "An OpenGL buffer binding requires uniform or storage buffer usage"
			);
		}
		auto const buffer_size = std::get<std::size_t>(buffer.GetMetadata());
		if (offset >= buffer_size || !size) {
			throw std::invalid_argument(
			    "An OpenGL buffer binding requires a nonempty range within the buffer"
			);
		}
		auto const remaining = buffer_size - offset;
		if (size == pipeline::PipelineWholeBuffer) {
			size = remaining;
		} else if (size > remaining) {
			throw std::invalid_argument("The OpenGL binding range exceeds the buffer size");
		}
		SetBinding(
		    builder,
		    path,
		    array_element,
		    opengl::ResourceGroupBuilder::Buffer{buffer, {offset, size}}
		);
	}

	void BindView<opengl::ResourceGroupBuilder, opengl::View>::operator()(
	    std::string_view path,
	    opengl::View const& view,
	    std::uint32_t array_element
	) const {
		ValidateBindingView(builder, view, false);
		SetBinding(builder, path, array_element, view);
	}

	void BindSampler<opengl::ResourceGroupBuilder, opengl::Sampler>::operator()(
	    std::string_view path,
	    opengl::Sampler const& sampler,
	    std::uint32_t array_element
	) const {
		ValidateBindingHandle(builder, sampler);
		SetBinding(builder, path, array_element, sampler);
	}

	void BindCombined<opengl::ResourceGroupBuilder, opengl::View, opengl::Sampler>::operator()(
	    std::string_view path,
	    opengl::View const& view,
	    opengl::Sampler const& sampler,
	    std::uint32_t array_element
	) const {
		ValidateBindingView(builder, view, true);
		ValidateBindingHandle(builder, sampler);
		SetBinding(
		    builder,
		    path,
		    array_element,
		    opengl::ResourceGroupBuilder::Combined{view, sampler}
		);
	}

	[[noreturn]] void BindAccelerationStructure<opengl::ResourceGroupBuilder, opengl::Resource>::
	operator()(std::string_view, opengl::Resource const&, std::uint32_t) const {
		throw std::invalid_argument("OpenGL does not support acceleration structure bindings");
	}

	opengl::ResourceGroup BuildResourceGroup<opengl::ResourceGroupBuilder>::operator()() const {
		if (!builder.program) {
			throw std::logic_error("Cannot build an empty OpenGL resource group builder");
		}
		std::vector<opengl::ResourceGroup::Unit> units;
		if (!builder.bindings.empty()) {
			std::ranges::sort(builder.bindings, [](auto const& a, auto const& b) {
				return a.path == b.path ? a.array_element < b.array_element : a.path < b.path;
			});
			auto const& program = builder.program.GetLayout();
			units = program.modules.WithLayouts(SLANG_SPIRV, [&](auto* layout, auto*) {
				return ResolveUnits(builder, layout);
			});
		}
		return {
		    .program = std::move(builder.program),
		    .bindings = std::move(builder.bindings),
		    .units = std::move(units),
		    .name = std::move(builder.name)
		};
	}

	std::string_view GetResourceGroupName<opengl::ResourceGroup>::operator()() const noexcept {
		return group.name;
	}

	opengl::Pipeline CreateGraphicsPipeline<opengl::LogicalDevice>::operator()(
	    pipeline::GraphicsPipelineDescriptor const& descriptor
	) const {
		auto const stages = ValidateGraphicsPipeline(descriptor, RejectPipeline{logical_device});
		auto const kind = stages.task ? ProgramKind::TaskMesh :
		    stages.mesh               ? ProgramKind::Mesh :
		                                ProgramKind::Vertex;
		return CompileProgram(
		    logical_device,
		    descriptor.program,
		    kind,
		    opengl::PipelineHeader::GraphicsState{
		        .vertex_buffers =
		            {descriptor.vertex.buffers.begin(), descriptor.vertex.buffers.end()},
		        .vertex_attributes =
		            {descriptor.vertex.attributes.begin(), descriptor.vertex.attributes.end()},
		        .color_targets = {descriptor.color_targets.begin(), descriptor.color_targets.end()},
		        .primitive = descriptor.primitive,
		        .rasterization = descriptor.rasterization,
		        .multisample = descriptor.multisample,
		        .depth_stencil = descriptor.depth_stencil,
		        .mesh = {}
		    }
		);
	}

	opengl::Pipeline CreateComputePipeline<opengl::LogicalDevice>::operator()(
	    pipeline::ComputePipelineDescriptor const& descriptor
	) const {
		ValidateComputePipeline(descriptor, RejectPipeline{logical_device});
		return CompileProgram(
		    logical_device,
		    descriptor.program,
		    ProgramKind::Compute,
		    std::nullopt
		);
	}
} // namespace fyuu_rhi
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
