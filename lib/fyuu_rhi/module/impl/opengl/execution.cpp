module;
#include <version>
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__)) &&                         \
    !defined(FYUU_RHI_MEASURE_STORAGE)
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <stdexcept>
#include <utility>

#include <deque>
#include <vector>

#include <algorithm>
#include <functional>

#include <limits>

#include <cstdint>
#include <type_traits>

#include <array>

#include <chrono>

#include <atomic>
#if defined(__linux__) && !defined(__ANDROID__)
#include <mutex>
#endif
#include <thread>

#include <optional>
#include <variant>

#include <string_view>

#include <span>

#include <format>

#include <semaphore>
#include <stop_token>

#include <coroutine>
#endif
#include <boost/scope/defer.hpp>
#include <boost/scope/unique_resource.hpp>
#include <slang.h>
#include <tbb/flow_graph.h>
#include <tbb/task_arena.h>
#if defined(_WIN32)
#include <Windows.h>
#endif
#include <glad/gl.h>
#if !defined(_WIN32)
#include <EGL/egl.h>
#if !defined(__ANDROID__)
#include <boost/scope/scope_exit.hpp>
#include <EGL/eglext.h>
#include <GL/glx.h>
#include <drm_fourcc.h>
#include <unistd.h>
#include <wayland-egl.h>
#undef None
#undef Always
#endif
#endif
#endif

module fyuu_rhi;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__)) &&                         \
    !defined(FYUU_RHI_MEASURE_STORAGE)
#if defined(__cpp_lib_modules)
import std;
#endif
import :resource;
import :pipeline;
import :slang_compiler;
import :execution;
import :execution_dispatching;
import :opengl_shared_handle;
import :opengl_instance;
import :opengl_logical_device;
import :opengl_resource;
import :opengl_pipeline;
import :opengl_execution;
import :opengl_utility;
import :logical_device_dispatching;

namespace {
	namespace ex = fyuu_rhi::execution;
	namespace ogl = fyuu_rhi::opengl;
	namespace pipe_state = fyuu_rhi::pipeline;
	using Bits = fyuu_rhi::ResourceFlagBits;
	using GL = ogl::GLDispatcher;

	void CheckError(auto const& device, std::string_view operation) {
		auto error = device.GetDispatcher().GetError();
		if (error != GL_NO_ERROR) {
			device.LogAndThrow(error, operation);
		}
	}

	struct Format {
		Bits bit;
		GLenum internal, external, type;
		std::uint8_t bytes, components;
		bool integer, normalized;
	};

	Format ToGL(fyuu_rhi::ResourceFlags const& flags) {
		static constexpr Format s_formats[] = {
		    {Bits::R8Unorm, GL_R8, GL_RED, GL_UNSIGNED_BYTE, 1, 1, false, true},
		    {Bits::R8Snorm, GL_R8_SNORM, GL_RED, GL_BYTE, 1, 1, false, true},
		    {Bits::R8Uint, GL_R8UI, GL_RED_INTEGER, GL_UNSIGNED_BYTE, 1, 1, true, false},
		    {Bits::R8Sint, GL_R8I, GL_RED_INTEGER, GL_BYTE, 1, 1, true, false},
		    {Bits::R8G8Unorm, GL_RG8, GL_RG, GL_UNSIGNED_BYTE, 2, 2, false, true},
		    {Bits::R8G8Snorm, GL_RG8_SNORM, GL_RG, GL_BYTE, 2, 2, false, true},
		    {Bits::R8G8Uint, GL_RG8UI, GL_RG_INTEGER, GL_UNSIGNED_BYTE, 2, 2, true, false},
		    {Bits::R8G8Sint, GL_RG8I, GL_RG_INTEGER, GL_BYTE, 2, 2, true, false},
		    {Bits::R8G8B8A8Unorm, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, 4, 4, false, true},
		    {Bits::R8G8B8A8Snorm, GL_RGBA8_SNORM, GL_RGBA, GL_BYTE, 4, 4, false, true},
		    {Bits::R8G8B8A8Uint, GL_RGBA8UI, GL_RGBA_INTEGER, GL_UNSIGNED_BYTE, 4, 4, true, false},
		    {Bits::R8G8B8A8Sint, GL_RGBA8I, GL_RGBA_INTEGER, GL_BYTE, 4, 4, true, false},
		    {Bits::R8G8B8A8Srgb, GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE, 4, 4, false, false},
		    {Bits::B8G8R8A8Srgb, GL_SRGB8_ALPHA8, GL_BGRA, GL_UNSIGNED_BYTE, 4, 4, false, false},
		    {Bits::R16Unorm, GL_R16, GL_RED, GL_UNSIGNED_SHORT, 2, 1, false, true},
		    {Bits::R16Snorm, GL_R16_SNORM, GL_RED, GL_SHORT, 2, 1, false, true},
		    {Bits::R16Uint, GL_R16UI, GL_RED_INTEGER, GL_UNSIGNED_SHORT, 2, 1, true, false},
		    {Bits::R16Sint, GL_R16I, GL_RED_INTEGER, GL_SHORT, 2, 1, true, false},
		    {Bits::R16Float, GL_R16F, GL_RED, GL_HALF_FLOAT, 2, 1, false, false},
		    {Bits::R16G16Unorm, GL_RG16, GL_RG, GL_UNSIGNED_SHORT, 4, 2, false, true},
		    {Bits::R16G16Snorm, GL_RG16_SNORM, GL_RG, GL_SHORT, 4, 2, false, true},
		    {Bits::R16G16Uint, GL_RG16UI, GL_RG_INTEGER, GL_UNSIGNED_SHORT, 4, 2, true, false},
		    {Bits::R16G16Sint, GL_RG16I, GL_RG_INTEGER, GL_SHORT, 4, 2, true, false},
		    {Bits::R16G16Float, GL_RG16F, GL_RG, GL_HALF_FLOAT, 4, 2, false, false},
		    {Bits::R16G16B16A16Unorm, GL_RGBA16, GL_RGBA, GL_UNSIGNED_SHORT, 8, 4, false, true},
		    {Bits::R16G16B16A16Snorm, GL_RGBA16_SNORM, GL_RGBA, GL_SHORT, 8, 4, false, true},
		    {Bits::R16G16B16A16Uint,
			 GL_RGBA16UI,
			 GL_RGBA_INTEGER,
			 GL_UNSIGNED_SHORT,
			 8,
			 4,
			 true,
			 false},
		    {Bits::R16G16B16A16Sint, GL_RGBA16I, GL_RGBA_INTEGER, GL_SHORT, 8, 4, true, false},
		    {Bits::R16G16B16A16Float, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, 8, 4, false, false},
		    {Bits::R32Uint, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, 4, 1, true, false},
		    {Bits::R32Sint, GL_R32I, GL_RED_INTEGER, GL_INT, 4, 1, true, false},
		    {Bits::R32Float, GL_R32F, GL_RED, GL_FLOAT, 4, 1, false, false},
		    {Bits::R32G32Uint, GL_RG32UI, GL_RG_INTEGER, GL_UNSIGNED_INT, 8, 2, true, false},
		    {Bits::R32G32Sint, GL_RG32I, GL_RG_INTEGER, GL_INT, 8, 2, true, false},
		    {Bits::R32G32Float, GL_RG32F, GL_RG, GL_FLOAT, 8, 2, false, false},
		    {Bits::R32G32B32A32Uint,
			 GL_RGBA32UI,
			 GL_RGBA_INTEGER,
			 GL_UNSIGNED_INT,
			 16,
			 4,
			 true,
			 false},
		    {Bits::R32G32B32A32Sint, GL_RGBA32I, GL_RGBA_INTEGER, GL_INT, 16, 4, true, false},
		    {Bits::R32G32B32A32Float, GL_RGBA32F, GL_RGBA, GL_FLOAT, 16, 4, false, false},
		    {Bits::R10G10B10A2Unorm,
			 GL_RGB10_A2,
			 GL_RGBA,
			 GL_UNSIGNED_INT_2_10_10_10_REV,
			 4,
			 4,
			 false,
			 true},
		    {Bits::R10G10B10A2Uint,
			 GL_RGB10_A2UI,
			 GL_RGBA_INTEGER,
			 GL_UNSIGNED_INT_2_10_10_10_REV,
			 4,
			 4,
			 true,
			 false},
		    {Bits::R11G11B10Float,
			 GL_R11F_G11F_B10F,
			 GL_RGB,
			 GL_UNSIGNED_INT_10F_11F_11F_REV,
			 4,
			 3,
			 false,
			 false},
		    {Bits::R9G9B9E5SharedExp,
			 GL_RGB9_E5,
			 GL_RGB,
			 GL_UNSIGNED_INT_5_9_9_9_REV,
			 4,
			 3,
			 false,
			 false},
		    {Bits::D16Unorm,
			 GL_DEPTH_COMPONENT16,
			 GL_DEPTH_COMPONENT,
			 GL_UNSIGNED_SHORT,
			 2,
			 1,
			 false,
			 true},
		    {Bits::D24UnormS8Uint,
			 GL_DEPTH24_STENCIL8,
			 GL_DEPTH_STENCIL,
			 GL_UNSIGNED_INT_24_8,
			 4,
			 1,
			 false,
			 true},
		    {Bits::D32Float,
			 GL_DEPTH_COMPONENT32F,
			 GL_DEPTH_COMPONENT,
			 GL_FLOAT,
			 4,
			 1,
			 false,
			 false},
		    {Bits::D32FloatS8X24Uint,
			 GL_DEPTH32F_STENCIL8,
			 GL_DEPTH_STENCIL,
			 GL_FLOAT_32_UNSIGNED_INT_24_8_REV,
			 8,
			 1,
			 false,
			 false},
		    {Bits::Bc1Unorm, GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, GL_NONE, GL_NONE, 8, 0, false, true},
		    {Bits::Bc1UnormSrgb,
			 GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT,
			 GL_NONE,
			 GL_NONE,
			 8,
			 0,
			 false,
			 true},
		    {Bits::Bc2Unorm,
			 GL_COMPRESSED_RGBA_S3TC_DXT3_EXT,
			 GL_NONE,
			 GL_NONE,
			 16,
			 0,
			 false,
			 true},
		    {Bits::Bc2UnormSrgb,
			 GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT,
			 GL_NONE,
			 GL_NONE,
			 16,
			 0,
			 false,
			 true},
		    {Bits::Bc3Unorm,
			 GL_COMPRESSED_RGBA_S3TC_DXT5_EXT,
			 GL_NONE,
			 GL_NONE,
			 16,
			 0,
			 false,
			 true},
		    {Bits::Bc3UnormSrgb,
			 GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT,
			 GL_NONE,
			 GL_NONE,
			 16,
			 0,
			 false,
			 true},
		    {Bits::Bc4Unorm, GL_COMPRESSED_RED_RGTC1, GL_NONE, GL_NONE, 8, 0, false, true},
		    {Bits::Bc4Snorm, GL_COMPRESSED_SIGNED_RED_RGTC1, GL_NONE, GL_NONE, 8, 0, false, true},
		    {Bits::Bc5Unorm, GL_COMPRESSED_RG_RGTC2, GL_NONE, GL_NONE, 16, 0, false, true},
		    {Bits::Bc5Snorm, GL_COMPRESSED_SIGNED_RG_RGTC2, GL_NONE, GL_NONE, 16, 0, false, true},
		    {Bits::Bc6HUfloat,
			 GL_COMPRESSED_RGB_BPTC_UNSIGNED_FLOAT,
			 GL_NONE,
			 GL_NONE,
			 16,
			 0,
			 false,
			 false},
		    {Bits::Bc6HSfloat,
			 GL_COMPRESSED_RGB_BPTC_SIGNED_FLOAT,
			 GL_NONE,
			 GL_NONE,
			 16,
			 0,
			 false,
			 false},
		    {Bits::Bc7Unorm, GL_COMPRESSED_RGBA_BPTC_UNORM, GL_NONE, GL_NONE, 16, 0, false, true},
		    {Bits::Bc7UnormSrgb,
			 GL_COMPRESSED_SRGB_ALPHA_BPTC_UNORM,
			 GL_NONE,
			 GL_NONE,
			 16,
			 0,
			 false,
			 true},
		    {Bits::R32G32B32Float, GL_RGB32F, GL_RGB, GL_FLOAT, 12, 3, false, false}
		};
		for (auto const& f : s_formats) {
			if (flags.Contains(f.bit)) {
				return f;
			}
		}
		throw std::invalid_argument("Unsupported OpenGL format");
	}

	void BindGroup(ogl::ResourceGroup const& group, ex::BindResourceGroup const& cmd) {
		auto const& gl = group.program.GetLogicalDevice().GetDevice().GetDispatcher();
		using Kind = ogl::ResourceGroup::Kind;
		using Builder = ogl::ResourceGroupBuilder;
		std::size_t offset_index = 0;
		for (auto const& unit : group.units) {
			std::visit(
			    [&]<class T>(T const& value) {
				    if constexpr (std::is_same_v<T, Builder::Buffer>) {
					    auto target = unit.kind == Kind::UniformBuffer ? GL_UNIFORM_BUFFER :
					                                                     GL_SHADER_STORAGE_BUFFER;
					    auto const extra = cmd.additional_buffer_offsets.empty() ?
					        0 :
					        cmd.additional_buffer_offsets.at(offset_index++);
					    auto const capacity = std::get<std::size_t>(value.handle.GetMetadata());
					    if (value.range.offset > capacity ||
						    extra > capacity - value.range.offset) {
						    throw std::out_of_range("Invalid OpenGL buffer offset");
					    }
					    auto offset = value.range.offset + extra;
					    auto size = value.range.size ? value.range.size : capacity - offset;
					    if (!size || size > capacity - offset) {
						    throw std::out_of_range("Invalid OpenGL buffer range");
					    }
					    gl.BindBufferRange(target, unit.index, *value.handle, offset, size);
				    } else if constexpr (std::is_same_v<T, ogl::Sampler>) {
					    gl.BindSampler(unit.index, *value);
				    } else if constexpr (std::is_same_v<T, Builder::Combined>) {
					    gl.ActiveTexture(GL_TEXTURE0 + unit.index);
					    gl.BindTexture(value.view.GetTarget(), *value.view);
					    gl.BindSampler(unit.index, *value.sampler);
				    } else {
					    auto target = value.GetTarget();
					    if (unit.kind == Kind::Image) {
						    auto layered = target == GL_TEXTURE_3D ||
						        target == GL_TEXTURE_1D_ARRAY || target == GL_TEXTURE_2D_ARRAY ||
						        target == GL_TEXTURE_CUBE_MAP ||
						        target == GL_TEXTURE_CUBE_MAP_ARRAY ||
						        target == GL_TEXTURE_2D_MULTISAMPLE_ARRAY;
						    gl.BindImageTexture(
						        unit.index,
						        *value,
						        0,
						        layered,
						        0,
						        GL_READ_WRITE,
						        ToGL(value.GetFlags()).internal
						    );
					    } else {
						    gl.ActiveTexture(GL_TEXTURE0 + unit.index);
						    gl.BindTexture(target, *value);
						    if (unit.kind == Kind::Fetch) {
							    gl.BindSampler(unit.index, 0);
						    }
					    }
				    }
			    },
			    group.bindings.at(unit.binding).value
			);
		}
		if (offset_index != cmd.additional_buffer_offsets.size()) {
			throw std::invalid_argument("Unexpected OpenGL buffer offsets");
		}
	}

	GLenum BindGraphicsState(GL const& gl, ogl::PipelineHeader::GraphicsState const& state) {
		using namespace fyuu_rhi::pipeline;
		static constexpr GLenum s_topologies[] =
		    {GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP};
		static constexpr GLenum s_compare[] =
		    {GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS};
		static constexpr GLenum s_stencil[] =
		    {GL_KEEP, GL_ZERO, GL_REPLACE, GL_INVERT, GL_INCR, GL_DECR, GL_INCR_WRAP, GL_DECR_WRAP};
		static constexpr GLenum s_factors[] = {
		    GL_ZERO,
		    GL_ONE,
		    GL_SRC_COLOR,
		    GL_ONE_MINUS_SRC_COLOR,
		    GL_SRC_ALPHA,
		    GL_ONE_MINUS_SRC_ALPHA,
		    GL_DST_COLOR,
		    GL_ONE_MINUS_DST_COLOR,
		    GL_DST_ALPHA,
		    GL_ONE_MINUS_DST_ALPHA,
		    GL_SRC_ALPHA_SATURATE,
		    GL_CONSTANT_COLOR,
		    GL_ONE_MINUS_CONSTANT_COLOR
		};
		static constexpr GLenum s_ops[] =
		    {GL_FUNC_ADD, GL_FUNC_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT, GL_MIN, GL_MAX};
		auto const& raster = state.rasterization;
		gl.FrontFace(raster.front_face == FrontFace::CounterClockwise ? GL_CCW : GL_CW);
		if (raster.cull_mode == CullMode::None) {
			gl.Disable(GL_CULL_FACE);
		} else {
			gl.Enable(GL_CULL_FACE);
			gl.CullFace(raster.cull_mode == CullMode::Front ? GL_FRONT : GL_BACK);
		}
		auto const& bias = raster.depth_bias;
		if (bias.constant || bias.slope_scale) {
			gl.Enable(GL_POLYGON_OFFSET_FILL);
			if (bias.clamp) {
				if (!gl.PolygonOffsetClamp) {
					throw std::runtime_error("OpenGL depth bias clamp unavailable");
				}
				gl.PolygonOffsetClamp(
				    bias.slope_scale,
				    static_cast<float>(bias.constant),
				    bias.clamp
				);
			} else {
				gl.PolygonOffset(bias.slope_scale, static_cast<float>(bias.constant));
			}
		} else {
			gl.Disable(GL_POLYGON_OFFSET_FILL);
		}
		auto const ds = state.depth_stencil.value_or(DepthStencilState{});
		(ds.depth_test_enabled || ds.depth_write_enabled ? gl.Enable : gl.Disable)(GL_DEPTH_TEST);
		gl.DepthMask(ds.depth_write_enabled);
		gl.DepthFunc(
		    ds.depth_test_enabled ? s_compare[std::to_underlying(ds.depth_compare)] : GL_ALWAYS
		);
		(ds.stencil_enabled ? gl.Enable : gl.Disable)(GL_STENCIL_TEST);
		if (ds.stencil_enabled) {
			gl.StencilMask(ds.stencil_write_mask);
			for (auto face : {GL_FRONT, GL_BACK}) {
				auto const& f = face == GL_FRONT ? ds.stencil_front : ds.stencil_back;
				gl.StencilFuncSeparate(
				    face,
				    s_compare[std::to_underlying(f.compare)],
				    0,
				    ds.stencil_read_mask
				);
				gl.StencilOpSeparate(
				    face,
				    s_stencil[std::to_underlying(f.fail_operation)],
				    s_stencil[std::to_underlying(f.depth_fail_operation)],
				    s_stencil[std::to_underlying(f.pass_operation)]
				);
			}
		}
		auto const& ms = state.multisample;
		(ms.alpha_to_coverage_enabled ? gl.Enable : gl.Disable)(GL_SAMPLE_ALPHA_TO_COVERAGE);
		if (gl.SampleMaski) {
			gl.SampleMaski(0, ms.mask);
			(ms.mask == ~0u ? gl.Disable : gl.Enable)(GL_SAMPLE_MASK);
		}
		if (!gl.ES_VERSION_3_0) {
			if (gl.VERSION_4_3 || gl.ARB_ES3_compatibility) {
				(state.primitive.strip_index_format ? gl.Enable :
				                                      gl.Disable)(GL_PRIMITIVE_RESTART_FIXED_INDEX);
			} else {
				(state.primitive.strip_index_format ? gl.Enable : gl.Disable)(GL_PRIMITIVE_RESTART);
				gl.PrimitiveRestartIndex(
				    state.primitive.strip_index_format == IndexFormat::Uint16 ? 0xffffu : ~0u
				);
			}
		}
		for (GLuint i = 0; i < state.color_targets.size(); ++i) {
			auto const& color = state.color_targets[i];
			auto mask = std::to_underlying(color.write_mask);
			if (gl.ColorMaski) {
				gl.ColorMaski(i, mask & 1, mask & 2, mask & 4, mask & 8);
			} else if (!i) {
				gl.ColorMask(mask & 1, mask & 2, mask & 4, mask & 8);
			} else {
				throw std::runtime_error("OpenGL indexed color masks unavailable");
			}
			if (gl.Enablei) {
				(color.blend ? gl.Enablei : gl.Disablei)(GL_BLEND, i);
			} else {
				(color.blend ? gl.Enable : gl.Disable)(GL_BLEND);
			}
			if (color.blend) {
				auto const& c = color.blend->color;
				auto const& a = color.blend->alpha;
				auto cs = s_factors[std::to_underlying(c.source_factor)],
				     cd = s_factors[std::to_underlying(c.destination_factor)],
				     as = s_factors[std::to_underlying(a.source_factor)],
				     ad = s_factors[std::to_underlying(a.destination_factor)];
				auto co = s_ops[std::to_underlying(c.operation)],
				     ao = s_ops[std::to_underlying(a.operation)];
				if (gl.BlendFuncSeparatei) {
					gl.BlendFuncSeparatei(i, cs, cd, as, ad);
					gl.BlendEquationSeparatei(i, co, ao);
				} else if (!i) {
					gl.BlendFuncSeparate(cs, cd, as, ad);
					gl.BlendEquationSeparate(co, ao);
				} else {
					throw std::runtime_error("OpenGL independent blending unavailable");
				}
			}
		}
		return s_topologies[std::to_underlying(state.primitive.topology)];
	}

	struct Box {
		GLint x, y, z;
		GLsizei width, height, depth;
	};
	Box ToGL(GLenum target, fyuu_rhi::TextureRegion const& r) {
		if (!r.width || !r.height || !r.depth || !r.array_layer_count) {
			throw std::invalid_argument("Empty OpenGL texture region");
		}
		bool one = target == GL_TEXTURE_1D_ARRAY;
		bool volume = target == GL_TEXTURE_3D;
		return {
		    static_cast<GLint>(r.offset_x),
		    static_cast<GLint>(one ? r.base_array_layer : r.offset_y),
		    static_cast<GLint>(
		        one ? 0 :
		            volume ? r.offset_z :
		                     r.base_array_layer
		    ),
		    static_cast<GLsizei>(r.width),
		    static_cast<GLsizei>(one ? r.array_layer_count : r.height),
		    static_cast<GLsizei>(
		        one ? 1 :
		            volume ? r.depth :
		                     r.array_layer_count
		    )
		};
	}

	void TransferTexture(
	    ogl::Resource const& texture,
	    ogl::Resource const& buffer,
	    fyuu_rhi::TextureRegion const& region,
	    fyuu_rhi::TextureDataLayout const& layout,
	    bool upload
	) {
		auto const& gl = texture.GetLogicalDevice().GetDevice().GetDispatcher();
		auto target = texture.GetTarget();
		auto box = ToGL(target, region);
		auto f = ToGL(texture.GetFlags());
		auto capacity = std::get<std::size_t>(buffer.GetMetadata());
		bool compressed = !f.components;
		auto block = compressed ? 4u : 1u;
		std::size_t row_bytes = ((region.width - 1) / block + 1) * std::size_t(f.bytes);
		std::size_t rows = (region.height - 1) / block + 1;
		std::size_t pitch = layout.bytes_per_row ? layout.bytes_per_row : row_bytes;
		std::size_t image_rows = layout.rows_per_image ? layout.rows_per_image : rows;
		std::size_t layers = target == GL_TEXTURE_3D ? region.depth : region.array_layer_count;
		if (layout.offset % layout.OffsetAlignment ||
		    layout.bytes_per_row % layout.RowPitchAlignment || pitch < row_bytes ||
		    pitch % f.bytes || image_rows < rows || layout.offset > capacity ||
		    row_bytes > capacity - layout.offset) {
			throw std::invalid_argument("Invalid OpenGL texture copy layout");
		}
		auto available = (capacity - layout.offset - row_bytes) / pitch;
		if (rows - 1 > available || layers - 1 > (available - (rows - 1)) / image_rows) {
			throw std::out_of_range("OpenGL texture copy exceeds buffer");
		}
		auto guard = ogl::BindTexture(gl, target, *texture);
		auto binding = upload ? GL_PIXEL_UNPACK_BUFFER : GL_PIXEL_PACK_BUFFER;
		auto alignment = upload ? GL_UNPACK_ALIGNMENT : GL_PACK_ALIGNMENT;
		auto row_length = upload ? GL_UNPACK_ROW_LENGTH : GL_PACK_ROW_LENGTH;
		gl.BindBuffer(binding, *buffer);
		gl.PixelStorei(alignment, 1);
		boost::scope::defer_guard restore{[&]() noexcept {
			gl.PixelStorei(row_length, 0);
			gl.PixelStorei(alignment, 4);
			gl.BindBuffer(binding, 0);
		}};
		if (!compressed) {
			gl.PixelStorei(row_length, static_cast<GLint>(pitch / f.bytes));
		}
		bool one = target == GL_TEXTURE_1D_ARRAY;
		bool flat = one || target == GL_TEXTURE_2D;
		for (std::size_t layer = 0; layer < layers; ++layer) {
			auto z = box.z + (one ? 0 : static_cast<GLint>(layer));
			auto level = static_cast<GLint>(region.mip_level);
			for (std::size_t row = 0; row < rows; row += compressed ? 1 : rows) {
				auto y = box.y + static_cast<GLint>(one ? layer : row * block);
				auto height = compressed ?
				    std::min(4, box.height - static_cast<GLint>(row * block)) :
				    one ? 1 :
				          box.height;
				auto ptr =
				    reinterpret_cast<void*>(layout.offset + (layer * image_rows + row) * pitch);
				auto bytes = static_cast<GLsizei>(std::min<std::size_t>(
				    row_bytes + (compressed ? 0 : (rows - 1) * pitch),
				    std::numeric_limits<GLsizei>::max()
				));
				if (!upload) {
					if (compressed && gl.GetCompressedTextureSubImage) {
						gl.GetCompressedTextureSubImage(
						    *texture,
						    level,
						    box.x,
						    y,
						    z,
						    box.width,
						    height,
						    1,
						    bytes,
						    ptr
						);
					} else if (!compressed && gl.GetTextureSubImage) {
						gl.GetTextureSubImage(
						    *texture,
						    level,
						    box.x,
						    y,
						    z,
						    box.width,
						    height,
						    1,
						    f.external,
						    f.type,
						    bytes,
						    ptr
						);
					} else if (!compressed && target == GL_TEXTURE_2D) {
						auto point = f.external == GL_DEPTH_COMPONENT ? GL_DEPTH_ATTACHMENT :
						    f.external == GL_DEPTH_STENCIL ? GL_DEPTH_STENCIL_ATTACHMENT :
						                                     GL_COLOR_ATTACHMENT0;
						gl.FramebufferTexture2D(
						    GL_READ_FRAMEBUFFER,
						    point,
						    target,
						    *texture,
						    level
						);
						gl.ReadBuffer(
						    point == GL_COLOR_ATTACHMENT0 ? GL_COLOR_ATTACHMENT0 : GL_NONE
						);
						gl.ReadPixels(box.x, y, box.width, height, f.external, f.type, ptr);
						gl.FramebufferTexture2D(GL_READ_FRAMEBUFFER, point, target, 0, 0);
					} else {
						throw std::runtime_error("OpenGL texture subimage readback unavailable");
					}
				} else if (compressed) {
					if (flat) {
						gl.CompressedTexSubImage2D(
						    target,
						    level,
						    box.x,
						    y,
						    box.width,
						    height,
						    f.internal,
						    bytes,
						    ptr
						);
					} else if (target == GL_TEXTURE_3D || target == GL_TEXTURE_2D_ARRAY) {
						gl.CompressedTexSubImage3D(
						    target,
						    level,
						    box.x,
						    y,
						    z,
						    box.width,
						    height,
						    1,
						    f.internal,
						    bytes,
						    ptr
						);
					} else {
						throw std::invalid_argument("Unsupported compressed OpenGL texture target");
					}
				} else if (target == GL_TEXTURE_1D) {
					gl.TexSubImage1D(target, level, box.x, box.width, f.external, f.type, ptr);
				} else if (flat) {
					gl.TexSubImage2D(
					    target,
					    level,
					    box.x,
					    y,
					    box.width,
					    height,
					    f.external,
					    f.type,
					    ptr
					);
				} else {
					gl.TexSubImage3D(
					    target,
					    level,
					    box.x,
					    y,
					    z,
					    box.width,
					    height,
					    1,
					    f.external,
					    f.type,
					    ptr
					);
				}
			}
		}
	}

	void Attach(GLenum target, GLenum point, ogl::View const& view) {
		auto const& gl = view.GetLogicalDevice().GetDevice().GetDispatcher();
		if (view.GetTarget() == GL_TEXTURE_2D || view.GetTarget() == GL_TEXTURE_2D_MULTISAMPLE) {
			gl.FramebufferTexture2D(target, point, view.GetTarget(), *view, 0);
		} else if (gl.FramebufferTexture) {
			gl.FramebufferTexture(target, point, *view, 0);
		} else {
			throw std::runtime_error("OpenGL layered framebuffer attachment unavailable");
		}
	}

#if defined(__linux__) && !defined(__ANDROID__)
	/** @brief Present a color texture on the host Wayland connection without changing its render device. */
	void PresentWayland(
	    ogl::Resource const& src,
	    ex::Present const& cmd,
	    ogl::WaylandTarget& target
	) {
		if (cmd.mode == ex::PresentationMode::FullScreen) {
			throw std::invalid_argument(
			    "OpenGL does not support exclusive fullscreen presentation"
			);
		}
		if (!target.handle.display || !target.handle.surface || src.GetTarget() != GL_TEXTURE_2D) {
			throw std::invalid_argument(
			    "Wayland presentation requires a display, surface and 2D texture"
			);
		}
		auto const device = src.GetLogicalDevice().GetDevice();
		auto const& gl = device.GetDispatcher();
		auto texture = ogl::BindTexture(gl, GL_TEXTURE_2D, *src);
		GLint width{}, height{};
		gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
		gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
		CheckError(device, "Wayland source dimensions");
		if (width <= 0 || height <= 0) {
			throw std::invalid_argument("Empty Wayland presentation texture");
		}

		auto const api = eglQueryAPI();
		if (!eglBindAPI(EGL_OPENGL_API)) {
			throw std::runtime_error(std::format("eglBindAPI failed ({:#x})", eglGetError()));
		}
		boost::scope::defer_guard restore_api{std::bind_front(&eglBindAPI, api)};
		auto const display =
		    eglGetPlatformDisplay(EGL_PLATFORM_WAYLAND_KHR, target.handle.display, nullptr);
		if (!display) {
			throw std::runtime_error(std::format("No Wayland EGL display ({:#x})", eglGetError()));
		}
		/** @brief Serialize initial acquisition across copies of the same graph binding. */
		static std::mutex s_wayland_creation;
		{
			std::lock_guard lock(s_wayland_creation);
			if (!target.presentation) {
				/** @brief The host may also use this display and controls its termination. */
				if (!eglInitialize(display, nullptr, nullptr)) {
					throw std::runtime_error(
					    std::format("Wayland eglInitialize failed ({:#x})", eglGetError())
					);
				}
				constexpr EGLint attributes[]{
				    EGL_SURFACE_TYPE,
				    EGL_WINDOW_BIT,
				    EGL_RENDERABLE_TYPE,
				    EGL_OPENGL_BIT,
				    EGL_RED_SIZE,
				    8,
				    EGL_GREEN_SIZE,
				    8,
				    EGL_BLUE_SIZE,
				    8,
				    EGL_NONE
				};
				EGLConfig config{};
				EGLint count{};
				if (!eglChooseConfig(display, attributes, &config, 1, &count) || !count) {
					throw std::runtime_error("No Wayland EGL window configuration for OpenGL");
				}
				auto* native = wl_egl_window_create(target.handle.surface, width, height);
				if (!native) {
					throw std::runtime_error("wl_egl_window_create failed");
				}
				decltype(ogl::WaylandPresentation::window) window{native, &wl_egl_window_destroy};
				auto const context = eglCreateContext(display, config, EGL_NO_CONTEXT, nullptr);
				if (!context) {
					throw std::runtime_error(
					    std::format("Wayland eglCreateContext failed ({:#x})", eglGetError())
					);
				}
				decltype(ogl::WaylandPresentation::context) owned_context{
				    context,
				    std::bind_front(&eglDestroyContext, display)
				};
				auto const surface =
				    eglCreatePlatformWindowSurface(display, config, native, nullptr);
				if (!surface) {
					throw std::runtime_error(
					    std::format("Wayland EGL window surface failed ({:#x})", eglGetError())
					);
				}
				target.presentation.emplace(
				    std::move(window),
				    std::move(owned_context),
				    decltype(ogl::WaylandPresentation::surface){
				        surface,
				        std::bind_front(&eglDestroySurface, display)
				    }
				);
			}
		}
		auto const& presentation = *target.presentation;
		auto const surface = presentation.surface.get();
		auto const source_display = eglGetCurrentDisplay();
		auto const source_context = eglGetCurrentContext();
		auto const draw = eglGetCurrentSurface(EGL_DRAW);
		auto const read = eglGetCurrentSurface(EGL_READ);
		auto* xdisplay = glXGetCurrentDisplay();
		auto const xcontext = glXGetCurrentContext();
		auto const xdraw = glXGetCurrentDrawable();
		auto const xread = glXGetCurrentReadDrawable();

		/** @brief Import a single-plane DMA-BUF only when its layout can be represented exactly. */
		EGLImage imported = EGL_NO_IMAGE;
		auto const* source_extensions =
		    source_display ? eglQueryString(source_display, EGL_EXTENSIONS) : nullptr;
		auto const* window_extensions = eglQueryString(display, EGL_EXTENSIONS);
		if (source_extensions && window_extensions &&
		    std::format(" {} ", source_extensions).contains(" EGL_MESA_image_dma_buf_export ") &&
		    std::format(" {} ", window_extensions).contains(" EGL_EXT_image_dma_buf_import ")) {
			auto const Query = reinterpret_cast<PFNEGLEXPORTDMABUFIMAGEQUERYMESAPROC>(
			    eglGetProcAddress("eglExportDMABUFImageQueryMESA")
			);
			auto const Export = reinterpret_cast<PFNEGLEXPORTDMABUFIMAGEMESAPROC>(
			    eglGetProcAddress("eglExportDMABUFImageMESA")
			);
			constexpr EGLAttrib preserve[]{EGL_IMAGE_PRESERVED, EGL_TRUE, EGL_NONE};
			auto const image = eglCreateImage(
			    source_display,
			    source_context,
			    EGL_GL_TEXTURE_2D,
			    reinterpret_cast<EGLClientBuffer>(static_cast<std::uintptr_t>(*src)),
			    preserve
			);
			if (image) {
				boost::scope::defer_guard destroy{
				    std::bind_front(&eglDestroyImage, source_display, image)
				};
				int fourcc{}, planes{}, fd{-1};
				EGLint pitch{}, offset{};
				EGLuint64KHR modifier{DRM_FORMAT_MOD_INVALID};
				bool const modifiers = std::format(" {} ", window_extensions)
				                           .contains(" EGL_EXT_image_dma_buf_import_modifiers ");
				if (Query && Export && Query(source_display, image, &fourcc, &planes, nullptr) &&
				    planes == 1 && Query(source_display, image, &fourcc, &planes, &modifier) &&
				    (modifiers || modifier == DRM_FORMAT_MOD_INVALID ||
				     modifier == DRM_FORMAT_MOD_LINEAR) &&
				    Export(source_display, image, &fd, &pitch, &offset) && fd >= 0) {
					boost::scope::defer_guard release{std::bind_front(&::close, fd)};
					EGLAttrib const attributes[]{
					    EGL_WIDTH,
					    width,
					    EGL_HEIGHT,
					    height,
					    EGL_LINUX_DRM_FOURCC_EXT,
					    fourcc,
					    EGL_DMA_BUF_PLANE0_FD_EXT,
					    fd,
					    EGL_DMA_BUF_PLANE0_PITCH_EXT,
					    pitch,
					    EGL_DMA_BUF_PLANE0_OFFSET_EXT,
					    offset,
					    modifiers && modifier != DRM_FORMAT_MOD_INVALID ?
					        EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT :
					        EGL_NONE,
					    static_cast<EGLAttrib>(modifier & 0xffffffffu),
					    EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT,
					    static_cast<EGLAttrib>(modifier >> 32),
					    EGL_NONE
					};
					gl.Finish();
					imported = eglCreateImage(
					    display,
					    EGL_NO_CONTEXT,
					    EGL_LINUX_DMA_BUF_EXT,
					    nullptr,
					    attributes
					);
				}
			}
			if (!imported) {
				(void)eglGetError();
			}
		}
		boost::scope::scope_exit destroy_image{
		    std::bind_front(&eglDestroyImage, display, imported),
		    imported != EGL_NO_IMAGE
		};
		for (bool dma = imported != EGL_NO_IMAGE;; dma = false) {
			std::vector<std::uint32_t> pixels;
			if (!dma) {
				pixels.resize(static_cast<std::size_t>(width) * height);
				gl.GetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
				CheckError(device, "Wayland texture readback");
			}
			if (xcontext && !glXMakeContextCurrent(xdisplay, 0, 0, nullptr)) {
				throw std::runtime_error("Cannot release GLX rendering context");
			}
			boost::scope::scope_exit restore_glx{
			    std::bind_front(&glXMakeContextCurrent, xdisplay, xdraw, xread, xcontext),
			    xcontext != nullptr
			};
			if (!eglMakeCurrent(display, surface, surface, presentation.context.get())) {
				throw std::runtime_error(
				    std::format("Wayland eglMakeCurrent failed ({:#x})", eglGetError())
				);
			}
			boost::scope::defer_guard restore{std::bind_front(
			    &eglMakeCurrent,
			    source_display ? source_display : display,
			    draw,
			    read,
			    source_context
			)};
			EGLint current_width{}, current_height{};
			if (!eglQuerySurface(display, surface, EGL_WIDTH, &current_width) ||
			    !eglQuerySurface(display, surface, EGL_HEIGHT, &current_height)) {
				throw std::runtime_error("Cannot query Wayland window dimensions");
			}
			if (width != current_width || height != current_height) {
				wl_egl_window_resize(presentation.window.get(), width, height, 0, 0);
			}
			if (!eglSwapInterval(display, cmd.vertical_sync ? 1 : 0)) {
				throw std::runtime_error(
				    std::format("Wayland eglSwapInterval failed ({:#x})", eglGetError())
				);
			}

			GLuint color{}, framebuffer{};
			gl.GenTextures(1, &color);
			boost::scope::defer_guard delete_texture{std::bind_front(gl.DeleteTextures, 1, &color)};
			gl.BindTexture(GL_TEXTURE_2D, color);
			if (dma) {
				auto const Import = reinterpret_cast<PFNGLEGLIMAGETARGETTEXSTORAGEEXTPROC>(
				    eglGetProcAddress("glEGLImageTargetTexStorageEXT")
				);
				GLint count{};
				gl.GetIntegerv(GL_NUM_EXTENSIONS, &count);
				bool supported = false;
				for (GLint i = 0; i < count; ++i) {
					auto const* name = gl.GetStringi(GL_EXTENSIONS, i);
					if (name &&
					    std::string_view(reinterpret_cast<char const*>(name)) ==
					        "GL_EXT_EGL_image_storage") {
						supported = true;
						break;
					}
				}
				if (!supported || !Import) {
					continue;
				}
				Import(GL_TEXTURE_2D, imported, nullptr);
				if (gl.GetError() != GL_NO_ERROR) {
					continue;
				}
			} else {
				gl.TexImage2D(
				    GL_TEXTURE_2D,
				    0,
				    GL_RGBA8,
				    width,
				    height,
				    0,
				    GL_RGBA,
				    GL_UNSIGNED_BYTE,
				    pixels.data()
				);
				CheckError(device, "Wayland texture upload");
			}
			gl.GenFramebuffers(1, &framebuffer);
			boost::scope::defer_guard delete_framebuffer{
			    std::bind_front(gl.DeleteFramebuffers, 1, &framebuffer)
			};
			gl.BindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
			gl.FramebufferTexture2D(
			    GL_READ_FRAMEBUFFER,
			    GL_COLOR_ATTACHMENT0,
			    GL_TEXTURE_2D,
			    color,
			    0
			);
			if (gl.CheckFramebufferStatus(GL_READ_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
				if (dma) {
					continue;
				}
				throw std::runtime_error("Incomplete Wayland presentation framebuffer");
			}
			gl.BlitFramebuffer(
			    0,
			    0,
			    width,
			    height,
			    0,
			    height,
			    width,
			    0,
			    GL_COLOR_BUFFER_BIT,
			    GL_LINEAR
			);
			CheckError(device, "Wayland presentation blit");
			if (dma) {
				/** @brief Complete the external read before the rendering context can reuse its source. */
				gl.Finish();
			}
			if (!eglSwapBuffers(display, surface)) {
				throw std::runtime_error(
				    std::format("Wayland eglSwapBuffers failed ({:#x})", eglGetError())
				);
			}
			return;
		}
	}
#endif

	void PresentImage(
	    ogl::Resource const& src,
	    ex::PlatformHandle const& window,
	    ex::Present const& cmd
	) {
		if (cmd.mode == ex::PresentationMode::FullScreen) {
			throw std::invalid_argument(
			    "OpenGL does not support exclusive fullscreen presentation"
			);
		}
		auto const device = src.GetLogicalDevice().GetDevice();
		auto const& gl = device.GetDispatcher();
		if (src.GetTarget() != GL_TEXTURE_2D) {
			std::invalid_argument const failure("OpenGL presentation requires a 2D texture");
			device.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
			throw failure;
		}
		GLint width{}, height{};
#if defined(_WIN32)
		auto context = wglGetCurrentContext();
		auto previous = wglGetCurrentDC();
		if (!previous || !context) {
			std::runtime_error const failure("WGL presentation requires a drawable context");
			device.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
			throw failure;
		}
		auto dc = window ? GetDC(window) : nullptr;
		if (!dc) {
			std::invalid_argument const failure("Invalid WGL presentation window");
			device.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
			throw failure;
		}
		boost::scope::defer_guard release{[&]() noexcept {
			ReleaseDC(window, dc);
		}};
		auto format = GetPixelFormat(previous);
		PIXELFORMATDESCRIPTOR desc{};
		if (!GetPixelFormat(dc) &&
		    (!DescribePixelFormat(previous, format, sizeof(desc), &desc) ||
		     !SetPixelFormat(dc, format, &desc))) {
			std::runtime_error const failure("Cannot set WGL presentation pixel format");
			device.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
			throw failure;
		}
		if (GetPixelFormat(dc) != format || !wglMakeCurrent(dc, context)) {
			std::runtime_error const failure("Cannot bind WGL presentation window");
			device.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
			throw failure;
		}
		boost::scope::defer_guard restore{[&]() noexcept {
			wglMakeCurrent(previous, context);
		}};
		if (gl.SwapIntervalEXT && !gl.SwapIntervalEXT(cmd.vertical_sync ? 1 : 0)) {
			device.LogAndThrow(HRESULT_FROM_WIN32(GetLastError()), "wglSwapIntervalEXT");
		}
		RECT rect{};
		if (!GetClientRect(window, &rect)) {
			device.LogAndThrow(HRESULT_FROM_WIN32(GetLastError()), "GetClientRect");
		}
		width = rect.right;
		height = rect.bottom;
#else
		auto display = eglGetCurrentDisplay();
		auto context = eglGetCurrentContext();
		auto draw = eglGetCurrentSurface(EGL_DRAW), read = eglGetCurrentSurface(EGL_READ);
		EGLSurface surface = EGL_NO_SURFACE;
#if !defined(__ANDROID__)
		auto xcontext = glXGetCurrentContext();
		auto xdisplay = glXGetCurrentDisplay();
		auto xdraw = glXGetCurrentDrawable(), xread = glXGetCurrentReadDrawable();
		Window xwindow{};
#endif
		boost::scope::defer_guard restore{[&]() noexcept {
#if !defined(__ANDROID__)
			if (xwindow) {
				glXMakeContextCurrent(xdisplay, xdraw, xread, xcontext);
			}
#endif
			if (surface) {
				eglMakeCurrent(display, draw, read, context);
				eglDestroySurface(display, surface);
			}
		}};
#if !defined(__ANDROID__)
		if (std::holds_alternative<ogl::GLXDevice>(device.native)) {
			auto const& x = std::get<ex::X11PlatformHandle>(window);
			XWindowAttributes attr{};
			if (!xdisplay || !XGetWindowAttributes(xdisplay, x.window, &attr) ||
			    !glXMakeContextCurrent(xdisplay, x.window, x.window, xcontext)) {
				std::runtime_error const failure("Cannot bind GLX presentation window");
				device.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				throw failure;
			}
			xwindow = x.window;
			width = attr.width;
			height = attr.height;
			auto const& api = std::get<ogl::GLXDevice>(device.native).GetDispatcher();
			if (api.SwapIntervalEXT) {
				api.SwapIntervalEXT(xdisplay, xwindow, cmd.vertical_sync ? 1 : 0);
			}
		} else
#endif
		{
#if defined(__ANDROID__)
			auto const& egl = device;
#else
			auto const& egl = std::get<ogl::EGLDevice>(device.native);
#endif
			EGLint id{}, count{};
			EGLConfig config{};
			if (!eglQueryContext(display, context, EGL_CONFIG_ID, &id)) {
				egl.LogAndThrow(eglGetError(), "eglQueryContext");
			}
			EGLint attrs[] = {EGL_CONFIG_ID, id, EGL_NONE};
			if (!eglChooseConfig(display, attrs, &config, 1, &count)) {
				egl.LogAndThrow(eglGetError(), "eglChooseConfig");
			}
			if (!count) {
				std::runtime_error const failure("Cannot match EGL presentation configuration");
				device.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				throw failure;
			}
#if defined(__ANDROID__)
			surface = eglCreateWindowSurface(display, config, window, nullptr);
#else
			if (!std::holds_alternative<ex::X11PlatformHandle>(window)) {
				std::runtime_error const failure("OpenGL EGL presentation requires an X11 window");
				device.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				throw failure;
			}
			auto native = std::get<ex::X11PlatformHandle>(window).window;
			surface = eglCreateWindowSurface(display, config, (EGLNativeWindowType)native, nullptr);
#endif
			if (!surface) {
				egl.LogAndThrow(eglGetError(), "eglCreateWindowSurface");
			}
			if (!eglMakeCurrent(display, surface, surface, context)) {
				egl.LogAndThrow(eglGetError(), "eglMakeCurrent");
			}
			if (!eglSwapInterval(display, cmd.vertical_sync ? 1 : 0)) {
				egl.LogAndThrow(eglGetError(), "eglSwapInterval");
			}
			if (!eglQuerySurface(display, surface, EGL_WIDTH, &width) ||
			    !eglQuerySurface(display, surface, EGL_HEIGHT, &height)) {
				egl.LogAndThrow(eglGetError(), "eglQuerySurface");
			}
		}
#endif
		auto guard = ogl::BindTexture(gl, GL_TEXTURE_2D, *src);
		GLint w{}, h{};
		gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
		gl.GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
		gl.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, *src, 0);
		gl.ReadBuffer(GL_COLOR_ATTACHMENT0);
		gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
		gl.Disable(GL_SCISSOR_TEST);
		if (!gl.ES_VERSION_3_0) {
			gl.Disable(GL_FRAMEBUFFER_SRGB);
		}
		gl.BlitFramebuffer(0, 0, w, h, 0, height, width, 0, GL_COLOR_BUFFER_BIT, GL_LINEAR);
		gl.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
		CheckError(device, "presentation blit");
#if defined(_WIN32)
		if (!SwapBuffers(dc)) {
			device.LogAndThrow(HRESULT_FROM_WIN32(GetLastError()), "SwapBuffers");
		}
#else
#if !defined(__ANDROID__)
		if (xwindow) {
			glXSwapBuffers(xdisplay, xwindow);
			return;
		}
#endif
		if (!eglSwapBuffers(display, surface)) {
#if defined(__ANDROID__)
			device.LogAndThrow(eglGetError(), "eglSwapBuffers");
#else
			std::get<ogl::EGLDevice>(device.native).LogAndThrow(eglGetError(), "eglSwapBuffers");
#endif
		}
#endif
	}

	struct ExecuteCommand {
		GL const& gl;
		ogl::CommandExecutionBindings const& bindings;
		ex::BeginRendering const* rendering{};
		ogl::Pipeline const* pipeline{};
		std::vector<GLuint> constants;
		std::vector<ex::BindVertexBuffer> vertices;
		std::optional<ex::BindIndexBuffer> indices;
		GLuint read, draw;
		GLenum topology{};

		void operator()(ex::BeginRendering const& cmd) {
			using Load = ex::LoadOperation;
			if (rendering) {
				throw std::logic_error("Nested OpenGL rendering scope");
			}
			rendering = &cmd;
			auto const& area = cmd.area;
			gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
			gl.Enable(GL_SCISSOR_TEST);
			gl.Scissor(area.x, area.y, area.width, area.height);
			gl.Viewport(area.x, area.y, area.width, area.height);
			gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
			gl.DepthMask(GL_TRUE);
			gl.StencilMask(~0u);
			if (!gl.ES_VERSION_3_0) {
				gl.Enable(GL_FRAMEBUFFER_SRGB);
			}
			std::vector<GLenum> points;
			for (auto const& color : cmd.colors) {
				auto point = GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(points.size());
				Attach(GL_DRAW_FRAMEBUFFER, point, bindings.views.at(color.view));
				points.push_back(point);
			}
			gl.DrawBuffers(static_cast<GLsizei>(points.size()), points.data());
			if (cmd.depth_stencil) {
				auto const& view = bindings.views.at(cmd.depth_stencil->view);
				Attach(
				    GL_DRAW_FRAMEBUFFER,
				    ToGL(view.GetFlags()).external == GL_DEPTH_STENCIL ?
				        GL_DEPTH_STENCIL_ATTACHMENT :
				        GL_DEPTH_ATTACHMENT,
				    view
				);
			}
			if (gl.CheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
				throw std::runtime_error("Incomplete OpenGL framebuffer");
			}
			for (GLint i = 0; i < static_cast<GLint>(cmd.colors.size()); ++i) {
				auto const& a = cmd.colors[i];
				if (a.load != Load::Clear && a.load != Load::ClearDefault) {
					continue;
				}
				auto c = a.load == Load::Clear ?
				    a.clear :
				    std::get<fyuu_rhi::ColorClearValue>(std::get<fyuu_rhi::TextureClearValue>(
				        bindings.resources.at(a.resource).GetMetadata()
				    ));
				auto f = ToGL(bindings.views.at(a.view).GetFlags());
				GLfloat values[] = {c.red, c.green, c.blue, c.alpha};
				if (!f.integer) {
					gl.ClearBufferfv(GL_COLOR, i, values);
				} else if (f.type == GL_INT || f.type == GL_SHORT || f.type == GL_BYTE) {
					GLint data[4]{};
					for (int j = 0; j < 4; ++j) {
						data[j] = static_cast<GLint>(
						    std::clamp<double>(values[j], -2147483648., 2147483647.)
						);
					}
					gl.ClearBufferiv(GL_COLOR, i, data);
				} else {
					GLuint data[4]{};
					for (int j = 0; j < 4; ++j) {
						data[j] =
						    static_cast<GLuint>(std::clamp<double>(values[j], 0., 4294967295.));
					}
					gl.ClearBufferuiv(GL_COLOR, i, data);
				}
			}
			if (cmd.depth_stencil) {
				auto const& a = *cmd.depth_stencil;
				auto clear = fyuu_rhi::DepthStencilClearValue{a.clear_depth, a.clear_stencil};
				if (a.depth_load == Load::ClearDefault || a.stencil_load == Load::ClearDefault) {
					auto const& defaults = std::get<fyuu_rhi::DepthStencilClearValue>(
					    std::get<fyuu_rhi::TextureClearValue>(
					        bindings.resources.at(a.resource).GetMetadata()
					    )
					);
					if (a.depth_load == Load::ClearDefault) {
						clear.depth = defaults.depth;
					}
					if (a.stencil_load == Load::ClearDefault) {
						clear.stencil = defaults.stencil;
					}
				}
				if (a.depth_load == Load::Clear || a.depth_load == Load::ClearDefault) {
					gl.ClearBufferfv(GL_DEPTH, 0, &clear.depth);
				}
				if (a.stencil_load == Load::Clear || a.stencil_load == Load::ClearDefault) {
					auto value = static_cast<GLint>(clear.stencil);
					gl.ClearBufferiv(GL_STENCIL, 0, &value);
				}
			}
			if (pipeline && pipeline->GetGraphicsState()) {
				topology = BindGraphicsState(gl, *pipeline->GetGraphicsState());
			}
		}

		void operator()(ex::EndRendering const&) {
			if (!rendering) {
				throw std::logic_error("No active OpenGL rendering scope");
			}
			auto const& a = rendering->area;
			gl.Disable(GL_SCISSOR_TEST);
			gl.BindFramebuffer(GL_READ_FRAMEBUFFER, draw);
			gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, read);
			std::vector<GLenum> discard;
			GLenum point = GL_COLOR_ATTACHMENT0;
			for (auto const& color : rendering->colors) {
				if (color.resolve_view) {
					Attach(
					    GL_DRAW_FRAMEBUFFER,
					    GL_COLOR_ATTACHMENT0,
					    bindings.views.at(*color.resolve_view)
					);
					gl.ReadBuffer(point);
					GLenum dst = GL_COLOR_ATTACHMENT0;
					gl.DrawBuffers(1, &dst);
					if (gl.CheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
						throw std::runtime_error("Incomplete OpenGL resolve framebuffer");
					}
					GLint right = a.x + static_cast<GLint>(a.width),
					      bottom = a.y + static_cast<GLint>(a.height);
					gl.BlitFramebuffer(
					    a.x,
					    a.y,
					    right,
					    bottom,
					    a.x,
					    a.y,
					    right,
					    bottom,
					    GL_COLOR_BUFFER_BIT,
					    GL_NEAREST
					);
					gl.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, dst, GL_TEXTURE_2D, 0, 0);
				}
				if (color.store == ex::StoreOperation::Discard) {
					discard.push_back(point);
				}
				++point;
			}
			if (rendering->depth_stencil) {
				auto const& ds = *rendering->depth_stencil;
				if (ds.depth_store == ex::StoreOperation::Discard) {
					discard.push_back(GL_DEPTH_ATTACHMENT);
				}
				if (ds.stencil_store == ex::StoreOperation::Discard) {
					discard.push_back(GL_STENCIL_ATTACHMENT);
				}
			}
			if (!discard.empty() && gl.InvalidateSubFramebuffer) {
				gl.InvalidateSubFramebuffer(
				    GL_READ_FRAMEBUFFER,
				    static_cast<GLsizei>(discard.size()),
				    discard.data(),
				    a.x,
				    a.y,
				    a.width,
				    a.height
				);
			}
			for (GLenum i = GL_COLOR_ATTACHMENT0; i < point; ++i) {
				gl.FramebufferTexture2D(GL_READ_FRAMEBUFFER, i, GL_TEXTURE_2D, 0, 0);
			}
			if (rendering->depth_stencil) {
				gl.FramebufferTexture2D(
				    GL_READ_FRAMEBUFFER,
				    GL_DEPTH_STENCIL_ATTACHMENT,
				    GL_TEXTURE_2D,
				    0,
				    0
				);
			}
			gl.BindFramebuffer(GL_READ_FRAMEBUFFER, read);
			gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
			rendering = nullptr;
		}

		void operator()(ex::BindVertexBuffer const& cmd) {
			auto found = std::ranges::find(vertices, cmd.slot, &ex::BindVertexBuffer::slot);
			if (found == vertices.end()) {
				vertices.push_back(cmd);
			} else if (&*found != &cmd) {
				*found = cmd;
			}
			if (!pipeline || !pipeline->GetGraphicsState()) {
				return;
			}
			auto const& state = *pipeline->GetGraphicsState();
			auto layout = std::ranges::find(
			    state.vertex_buffers,
			    cmd.slot,
			    &pipe_state::VertexBufferLayout::slot
			);
			if (layout == state.vertex_buffers.end()) {
				return;
			}
			gl.BindBuffer(GL_ARRAY_BUFFER, *bindings.resources.at(cmd.resource));
			for (auto const& attr : state.vertex_attributes) {
				if (attr.slot != cmd.slot) {
					continue;
				}
				auto f = ToGL({attr.format});
				auto offset = reinterpret_cast<void const*>(cmd.offset + attr.offset);
				auto stride = cmd.stride ? cmd.stride : layout->stride;
				gl.EnableVertexAttribArray(attr.location);
				if (f.integer) {
					gl.VertexAttribIPointer(attr.location, f.components, f.type, stride, offset);
				} else {
					gl.VertexAttribPointer(
					    attr.location,
					    f.components,
					    f.type,
					    f.normalized,
					    stride,
					    offset
					);
				}
				gl.VertexAttribDivisor(
				    attr.location,
				    layout->input_rate == pipe_state::VertexInputRate::Instance ? 1 : 0
				);
			}
		}

		void operator()(ex::BindPipeline const& cmd) {
			auto const& next = bindings.pipelines.at(cmd.pipeline);
			if (pipeline == &next) {
				return;
			}
			if (pipeline && pipeline->GetGraphicsState()) {
				for (auto const& attr : pipeline->GetGraphicsState()->vertex_attributes) {
					gl.DisableVertexAttribArray(attr.location);
				}
			}
			gl.DeleteBuffers(static_cast<GLsizei>(constants.size()), constants.data());
			constants.clear();
			pipeline = &next;
			gl.UseProgram(*next);
			if (auto const& graphics = next.GetGraphicsState()) {
				topology = BindGraphicsState(gl, *graphics);
				for (auto const& v : vertices) {
					(*this)(v);
				}
			}
		}

		void operator()(ex::BindResourceGroup const& cmd) {
			auto const& group = bindings.resource_groups.at(cmd.group);
			if (!pipeline || **pipeline != *group.program) {
				throw std::invalid_argument(
				    "OpenGL resource group does not match the bound program"
				);
			}
			BindGroup(group, cmd);
		}

		void operator()(ex::SetPipelineConstants const& cmd) {
			if (!pipeline) {
				throw std::logic_error("Missing OpenGL pipeline for constants");
			}
			pipeline->GetLayout().modules.WithLayouts(SLANG_SPIRV, [&](auto* layout, auto*) {
				std::uint32_t slot = 0;
				for (unsigned i = 0; i < layout->getParameterCount(); ++i) {
					auto* variable = layout->getParameterByIndex(i);
					if (fyuu_rhi::shader::HasCategory(
					        variable,
					        slang::ParameterCategory::PushConstantBuffer
					    ) &&
					    slot++ == cmd.slot) {
						return;
					}
				}
				throw std::out_of_range("Invalid OpenGL pipeline constant slot");
			});
			GLint blocks{}, size{};
			gl.GetProgramiv(**pipeline, GL_ACTIVE_UNIFORM_BLOCKS, &blocks);
			for (GLuint i = 0; i < static_cast<GLuint>(blocks); ++i) {
				GLint slot{};
				gl.GetActiveUniformBlockiv(**pipeline, i, GL_UNIFORM_BLOCK_BINDING, &slot);
				if (static_cast<GLuint>(slot) == cmd.slot) {
					gl.GetActiveUniformBlockiv(**pipeline, i, GL_UNIFORM_BLOCK_DATA_SIZE, &size);
					break;
				}
			}
			if (size <= 0 || cmd.offset > static_cast<GLuint>(size) ||
			    cmd.data.size() > size - cmd.offset) {
				throw std::out_of_range("Invalid OpenGL pipeline constant range");
			}
			if (constants.size() <= cmd.slot) {
				constants.resize(std::size_t(cmd.slot) + 1);
			}
			auto& buffer = constants[cmd.slot];
			if (!buffer) {
				gl.GenBuffers(1, &buffer);
				gl.BindBuffer(GL_UNIFORM_BUFFER, buffer);
				gl.BufferData(GL_UNIFORM_BUFFER, size, nullptr, GL_DYNAMIC_DRAW);
			} else {
				gl.BindBuffer(GL_UNIFORM_BUFFER, buffer);
			}
			gl.BufferSubData(GL_UNIFORM_BUFFER, cmd.offset, cmd.data.size(), cmd.data.data());
			gl.BindBufferBase(GL_UNIFORM_BUFFER, cmd.slot, buffer);
		}

		void operator()(ex::BindIndexBuffer const& cmd) {
			indices = cmd;
			gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, *bindings.resources.at(cmd.resource));
		}
		void operator()(ex::Viewport const& cmd) {
			if (gl.ClipControl) {
				gl.ClipControl(
				    cmd.clip_space == ex::ClipSpace::YUp ? GL_UPPER_LEFT : GL_LOWER_LEFT,
				    GL_ZERO_TO_ONE
				);
			} else if (gl.ClipControlEXT) {
				gl.ClipControlEXT(
				    cmd.clip_space == ex::ClipSpace::YUp ? GL_UPPER_LEFT : GL_LOWER_LEFT,
				    GL_ZERO_TO_ONE
				);
			} else {
				throw std::runtime_error("OpenGL zero-to-one clip control unavailable");
			}
			if (gl.ViewportIndexedf) {
				gl.ViewportIndexedf(0, cmd.x, cmd.y, cmd.width, cmd.height);
			} else {
				gl.Viewport(
				    static_cast<GLint>(cmd.x),
				    static_cast<GLint>(cmd.y),
				    static_cast<GLsizei>(cmd.width),
				    static_cast<GLsizei>(cmd.height)
				);
			}
			if (gl.DepthRangef) {
				gl.DepthRangef(cmd.minimum_depth, cmd.maximum_depth);
			} else {
				gl.DepthRange(cmd.minimum_depth, cmd.maximum_depth);
			}
		}
		void operator()(ex::Scissor const& cmd) {
			gl.Enable(GL_SCISSOR_TEST);
			gl.Scissor(cmd.x, cmd.y, cmd.width, cmd.height);
		}
		void operator()(ex::Draw const& cmd) {
			if (!rendering || !pipeline || !pipeline->GetGraphicsState()) {
				throw std::logic_error("Invalid OpenGL draw state");
			}
			if (cmd.first_instance) {
				if (!gl.DrawArraysInstancedBaseInstance) {
					throw std::runtime_error("OpenGL base instance unavailable");
				}
				gl.DrawArraysInstancedBaseInstance(
				    topology,
				    cmd.first_vertex,
				    cmd.vertex_count,
				    cmd.instance_count,
				    cmd.first_instance
				);
			} else {
				gl.DrawArraysInstanced(
				    topology,
				    cmd.first_vertex,
				    cmd.vertex_count,
				    cmd.instance_count
				);
			}
		}
		void operator()(ex::DrawIndexed const& cmd) {
			if (!rendering || !pipeline || !pipeline->GetGraphicsState() || !indices) {
				throw std::logic_error("Invalid OpenGL indexed draw state");
			}
			bool use_uint16 = indices->type == ex::IndexType::Uint16;
			auto type = use_uint16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT;
			auto offset = reinterpret_cast<void const*>(
			    indices->offset + std::size_t(cmd.first_index) * (use_uint16 ? 2 : 4)
			);
			if (cmd.first_instance) {
				if (!gl.DrawElementsInstancedBaseVertexBaseInstance) {
					throw std::runtime_error("OpenGL indexed base instance unavailable");
				}
				gl.DrawElementsInstancedBaseVertexBaseInstance(
				    topology,
				    cmd.index_count,
				    type,
				    offset,
				    cmd.instance_count,
				    cmd.vertex_offset,
				    cmd.first_instance
				);
			} else if (cmd.vertex_offset) {
				if (!gl.DrawElementsInstancedBaseVertex) {
					throw std::runtime_error("OpenGL base vertex unavailable");
				}
				gl.DrawElementsInstancedBaseVertex(
				    topology,
				    cmd.index_count,
				    type,
				    offset,
				    cmd.instance_count,
				    cmd.vertex_offset
				);
			} else {
				gl.DrawElementsInstanced(
				    topology,
				    cmd.index_count,
				    type,
				    offset,
				    cmd.instance_count
				);
			}
		}
		void operator()(ex::DrawMeshTasks const& cmd) {
			if (!rendering || !pipeline || !pipeline->GetGraphicsState()) {
				throw std::logic_error("Invalid OpenGL mesh draw state");
			}
			pipeline->GetGraphicsState()->mesh.Draw(
			    gl,
			    cmd.group_count_x,
			    cmd.group_count_y,
			    cmd.group_count_z
			);
		}
		void operator()(ex::Dispatch const& cmd) {
			if (rendering || !pipeline || pipeline->GetGraphicsState() || !gl.DispatchCompute) {
				throw std::logic_error("Invalid OpenGL compute state");
			}
			gl.DispatchCompute(cmd.group_count_x, cmd.group_count_y, cmd.group_count_z);
		}
		void operator()(ex::CopyBuffer const& cmd) {
			gl.BindBuffer(GL_COPY_READ_BUFFER, *bindings.resources.at(cmd.source));
			gl.BindBuffer(GL_COPY_WRITE_BUFFER, *bindings.resources.at(cmd.destination));
			gl.CopyBufferSubData(
			    GL_COPY_READ_BUFFER,
			    GL_COPY_WRITE_BUFFER,
			    cmd.source_offset,
			    cmd.destination_offset,
			    cmd.size
			);
		}
		void operator()(ex::WriteBuffer const& cmd) {
			auto const& dst = bindings.resources.at(cmd.resource);
			auto size = std::get<std::size_t>(dst.GetMetadata());
			if (cmd.offset > size || cmd.data.size() > size - cmd.offset) {
				throw std::out_of_range("OpenGL buffer write exceeds destination");
			}
			GLuint upload{};
			gl.GenBuffers(1, &upload);
			boost::scope::defer_guard release{[&]() noexcept {
				gl.DeleteBuffers(1, &upload);
			}};
			gl.BindBuffer(GL_COPY_READ_BUFFER, upload);
			gl.BufferData(GL_COPY_READ_BUFFER, cmd.data.size(), cmd.data.data(), GL_STREAM_DRAW);
			gl.BindBuffer(GL_COPY_WRITE_BUFFER, *dst);
			gl.CopyBufferSubData(
			    GL_COPY_READ_BUFFER,
			    GL_COPY_WRITE_BUFFER,
			    0,
			    cmd.offset,
			    cmd.data.size()
			);
		}
		void operator()(ex::CopyBufferToTexture const& cmd) {
			TransferTexture(
			    bindings.resources.at(cmd.destination),
			    bindings.resources.at(cmd.source),
			    cmd.destination_region,
			    cmd.source_layout,
			    true
			);
		}
		void operator()(ex::CopyTextureToBuffer const& cmd) {
			TransferTexture(
			    bindings.resources.at(cmd.source),
			    bindings.resources.at(cmd.destination),
			    cmd.source_region,
			    cmd.destination_layout,
			    false
			);
		}
		void operator()(ex::CopyTexture const& cmd) {
			auto const& src = bindings.resources.at(cmd.source);
			auto const& dst = bindings.resources.at(cmd.destination);
			auto a = ToGL(src.GetTarget(), cmd.source_region),
			     b = ToGL(dst.GetTarget(), cmd.destination_region);
			if (!gl.CopyImageSubData) {
				throw std::runtime_error("OpenGL image copy unavailable");
			}
			gl.CopyImageSubData(
			    *src,
			    src.GetTarget(),
			    cmd.source_region.mip_level,
			    a.x,
			    a.y,
			    a.z,
			    *dst,
			    dst.GetTarget(),
			    cmd.destination_region.mip_level,
			    b.x,
			    b.y,
			    b.z,
			    a.width,
			    a.height,
			    a.depth
			);
		}
		void operator()(ex::Present const& cmd) {
#if defined(__linux__) && !defined(__ANDROID__)
			auto const& target = bindings.presentation_targets.at(cmd.target);
			if (std::holds_alternative<ogl::SharedWaylandTarget>(target)) {
				std::get<ogl::SharedWaylandTarget>(target).With(
				    std::bind_front(
				        &PresentWayland,
				        std::cref(bindings.resources.at(cmd.source)),
				        std::cref(cmd)
				    )
				);
				return;
			}
#endif
			PresentImage(
			    bindings.resources.at(cmd.source),
#if defined(__linux__) && !defined(__ANDROID__)
			    std::get<ex::PlatformHandle>(target),
#else
			    bindings.presentation_targets.at(cmd.target),
#endif
			    cmd
			);
		}
		void operator()(ex::TraceRays const&) {
			throw std::runtime_error("OpenGL does not support ray tracing");
		}
		void operator()(ex::BuildAccelerationStructure const&) {
			throw std::runtime_error("OpenGL does not support acceleration structures");
		}
	};
} // namespace

namespace {
	struct PendingWait;
	std::atomic<PendingWait*> s_waiters{};
	std::counting_semaphore<> s_changed{0};

	void RunPolling(std::stop_token stop);

	/** @brief Query the join fence with the submission's context temporarily bound. */
	struct PendingWait {
		ogl::LogicalDevice::SharedContext const& context;
		GL const& gl;
		GLsync fence;
		PendingWait* next{};
		std::coroutine_handle<> continuation{};
		GLenum status{GL_TIMEOUT_EXPIRED};

		bool await_ready() noexcept {
			try {
#if defined(_WIN32) || defined(__ANDROID__)
				context.get().WithCurrent([this] {
#else
				context.WithCurrent([this] {
#endif
					status = gl.ClientWaitSync(fence, 0, 0);
				});
			} catch (...) {
				status = GL_WAIT_FAILED;
			}
			return status != GL_TIMEOUT_EXPIRED;
		}

		void await_suspend(std::coroutine_handle<> parent) {
			static std::jthread s_poller{RunPolling};
			continuation = parent;
			auto* head = s_waiters.load();
			do {
				next = head;
			} while (!s_waiters.compare_exchange_weak(head, this));
			if (!head) {
				s_changed.release();
			}
		}

		GLenum await_resume() const noexcept {
			return status;
		}
	};

	struct ResumeWait {
		std::coroutine_handle<> continuation;

		void operator()() const noexcept {
			continuation.resume();
		}
	};

	/** @brief Service all in-flight submissions without occupying TBB workers between queries. */
	void RunPolling(std::stop_token stop) {
		std::stop_callback wake{
		    stop,
		    std::bind_front(&std::counting_semaphore<>::release, &s_changed, 1)
		};
		PendingWait* pending = nullptr;
		while (!stop.stop_requested()) {
			if (!pending) {
				s_changed.acquire();
			} else {
				static_cast<void>(s_changed.try_acquire_for(std::chrono::milliseconds{1}));
			}
			auto* incoming = s_waiters.exchange(nullptr);
			while (incoming) {
				auto* wait = incoming;
				incoming = wait->next;
				wait->next = pending;
				pending = wait;
			}
			for (auto link = &pending; *link;) {
				auto* wait = *link;
				if (!wait->await_ready()) {
					link = &wait->next;
					continue;
				}
				*link = wait->next;
				auto const continuation = wait->continuation;
				try {
					tbb::this_task_arena::enqueue(ResumeWait{continuation});
				} catch (...) {
					continuation.resume();
				}
			}
		}
	}

	struct SubmissionTask {
		struct promise_type {
			SubmissionTask get_return_object() const noexcept {
				return {};
			}

			std::suspend_never initial_suspend() const noexcept {
				return {};
			}

			std::suspend_never final_suspend() const noexcept {
				return {};
			}

			void return_void() const noexcept {
			}

			void unhandled_exception() const noexcept {
				std::terminate();
			}
		};
	};

	/** @brief Retain the exclusive context leases through GPU completion and readback. */
	SubmissionTask RunSubmissions(
	    ex::details::IOperation* op,
	    ogl::CommandScheduler const& scheduler,
	    ogl::CommandExecutionBindings const& bindings,
	    std::span<ex::details::ExecutionBatch const> batches,
	    std::optional<ex::ReadbackOutput> output
	) {
		std::vector<std::byte> bytes;
		bool stopped = false;
		try {
			stopped = op->StopRequested();
			if (!stopped && (!batches.empty() || output)) {
				auto const& device = scheduler.device;
				auto const& gl = device.GetDevice().GetDispatcher();
				/// @brief GL names are local to the share group and can collide across devices.
				for (auto const& resource : bindings.resources) {
					if (&resource.GetLogicalDevice().GetDevice().GetDispatcher() != &gl) {
						throw std::invalid_argument("OpenGL resource belongs to another device");
					}
				}
				for (auto const& view : bindings.views) {
					if (&view.GetLogicalDevice().GetDevice().GetDispatcher() != &gl) {
						throw std::invalid_argument("OpenGL view belongs to another device");
					}
				}
				for (auto const& pipeline : bindings.pipelines) {
					if (&pipeline.GetLogicalDevice().GetDevice().GetDispatcher() != &gl) {
						throw std::invalid_argument("OpenGL pipeline belongs to another device");
					}
				}
				for (auto const& group : bindings.resource_groups) {
					if (&group.program.GetLogicalDevice().GetDevice().GetDispatcher() != &gl) {
						throw std::invalid_argument(
						    "OpenGL resource group belongs to another device"
						);
					}
				}
				if (output) {
					auto const& resource = bindings.resources.at(output->slot);
					if (resource.GetTarget() ||
					    !resource.GetFlags().Contains(Bits::DeviceReadback)) {
						throw std::invalid_argument(
						    "ReadbackOutput requires an OpenGL readback buffer"
						);
					}
				}
				if (!gl.FenceSync || !gl.WaitSync || !gl.ClientWaitSync || !gl.DeleteSync) {
					throw std::runtime_error("OpenGL shared-context synchronization unavailable");
				}
				using Context = ogl::LogicalDevice::SharedContext;
				std::vector<std::optional<Context>> contexts(batches.size());
				std::optional<Context> coordinator;
				auto DeleteFence = std::bind_front(
				    &ogl::DestroyObject<&GladGLContext::DeleteSync, GLsync>,
				    device
				);
				std::optional<boost::scope::unique_resource<GLsync, decltype(DeleteFence)>>
				    completion;
				device.WithSharedContext([&](Context&& join) {
					coordinator.emplace(std::move(join));
					using Fence = boost::scope::unique_resource<GLsync, PFNGLDELETESYNCPROC>;
					using Message = tbb::flow::continue_msg;
					using Task = tbb::flow::continue_node<Message>;
					std::vector<std::optional<Fence>> fences(batches.size());
					std::optional<std::size_t>
					    tails[std::to_underlying(ex::QueueType::Present) + 1]{};
					tbb::flow::graph graph;
					tbb::flow::broadcast_node<Message> start{graph};
					std::deque<Task> tasks;
					for (std::size_t index = 0; index < batches.size(); ++index) {
						auto const& batch = batches[index];
						auto& tail = tails[std::to_underlying(batch.queue)];
						auto& task =
						    tasks.emplace_back(graph, [&, index, previous = tail](Message) {
							    device.WithSharedContext([&](Context&& context) {
								    auto const& lease = contexts[index].emplace(std::move(context));
#if defined(_WIN32) || defined(__ANDROID__)
								    auto const& objects = lease.get();
								    auto const vao = objects.vertex_array;
								    auto const read = objects.read_framebuffer;
								    auto const draw = objects.draw_framebuffer;
#else
								    auto const [vao, read, draw] = std::visit(
								        [](auto const& handle) {
									        auto const& objects = handle.get();
									        return std::array{
									            objects.vertex_array,
									            objects.read_framebuffer,
									            objects.draw_framebuffer
									        };
								        },
								        lease.native
								    );
#endif
								    /// @brief Graph edges order submission. GPU waits order execution across contexts.
								    if (previous) {
									    gl.WaitSync(
									        fences[*previous]->get(),
									        0,
									        GL_TIMEOUT_IGNORED
									    );
								    }
								    for (auto dependency : batch.dependencies) {
									    if (dependency != previous) {
										    gl.WaitSync(
										        fences[dependency]->get(),
										        0,
										        GL_TIMEOUT_IGNORED
										    );
									    }
								    }
								    gl.BindVertexArray(vao);
								    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, read);
								    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
								    CheckError(device.GetDevice(), "submission setup");
								    for (auto const& node : batch.nodes) {
									    if (gl.MemoryBarrier &&
										    std::ranges::any_of(batch.barriers, [&](auto const& b) {
										        return b.destination_node == node.id;
									        })) {
										    gl.MemoryBarrier(GL_ALL_BARRIER_BITS);
									    }
									    ExecuteCommand execute{
									        .gl = gl,
									        .bindings = bindings,
									        .read = read,
									        .draw = draw
									    };
									    boost::scope::defer_guard cleanup{[&]() noexcept {
										    gl.DeleteBuffers(
										        static_cast<GLsizei>(execute.constants.size()),
										        execute.constants.data()
										    );
										    if (execute.pipeline &&
											    execute.pipeline->GetGraphicsState()) {
											    for (
											        auto const& attr :
											        execute.pipeline->GetGraphicsState()
											            ->vertex_attributes
											    ) {
												    gl.DisableVertexAttribArray(attr.location);
											    }
										    }
										    gl.UseProgram(0);
									    }};
									    for (auto const& command : node.commands) {
										    std::visit(execute, command);
										    if (auto error = gl.GetError(); error != GL_NO_ERROR) {
											    device.GetDevice().LogAndThrow(
											        error,
											        std::format(
											            "OpenGL node {} command {}",
											            node.id,
											            command.index()
											        )
											    );
										    }
									    }
									    if (execute.rendering) {
										    throw std::logic_error(
										        "Unclosed OpenGL rendering scope"
										    );
									    }
								    }
								    if (gl.MemoryBarrier) {
									    gl.MemoryBarrier(GL_ALL_BARRIER_BITS);
								    }
								    gl.BindBuffer(GL_COPY_READ_BUFFER, 0);
								    gl.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
								    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
								    gl.BindBuffer(GL_ARRAY_BUFFER, 0);
								    gl.BindVertexArray(0);
								    gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
								    auto fence = gl.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
								    if (!fence) {
									    throw std::runtime_error(
									        "Cannot create OpenGL batch fence"
									    );
								    }
								    fences[index].emplace(fence, gl.DeleteSync);
								    gl.Flush();
								    CheckError(device.GetDevice(), "batch submission");
							    });
							    return Message{};
						    });
						if (tail) {
							tbb::flow::make_edge(tasks[*tail], task);
						} else if (batch.dependencies.empty()) {
							tbb::flow::make_edge(start, task);
						}
						for (auto dependency : batch.dependencies) {
							if (dependency >= index) {
								throw std::logic_error(
								    "OpenGL batch dependency must precede its consumer"
								);
							}
							if (dependency != tail) {
								tbb::flow::make_edge(tasks[dependency], task);
							}
						}
						tail = index;
					}
					start.try_put(Message{});
					graph.wait_for_all();
					/// @brief Join the queues on the GPU. No client wait occurs during submission.
					for (auto tail : tails) {
						if (tail) {
							gl.WaitSync(fences[*tail].value().get(), 0, GL_TIMEOUT_IGNORED);
						}
					}
					auto fence = gl.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
					if (!fence) {
						std::runtime_error const failure("Cannot create OpenGL submission fence");
						device.GetDevice().WriteLog(fyuu_rhi::log::Level::Error, failure.what());
						throw failure;
					}
					completion.emplace(fence, std::move(DeleteFence));
					gl.Flush();
					CheckError(device.GetDevice(), "submission completion");
				});

				auto const status = co_await PendingWait{*coordinator, gl, completion->get()};
				if (status != GL_ALREADY_SIGNALED && status != GL_CONDITION_SATISFIED) {
					std::runtime_error const failure("OpenGL submission completion query failed");
					device.GetDevice().WriteLog(fyuu_rhi::log::Level::Error, failure.what());
					throw failure;
				}
				if (output) {
					auto const& buffer = bindings.resources.at(output->slot);
#if defined(_WIN32) || defined(__ANDROID__)
					coordinator->get().WithCurrent([&] {
#else
					coordinator->WithCurrent([&] {
#endif
						bytes.resize(std::get<std::size_t>(buffer.GetMetadata()));
						gl.BindBuffer(GL_COPY_READ_BUFFER, *buffer);
						auto ptr = gl.MapBufferRange(
						    GL_COPY_READ_BUFFER,
						    0,
						    bytes.size(),
						    GL_MAP_READ_BIT
						);
						if (!ptr) {
							std::runtime_error const failure("Cannot map OpenGL readback buffer");
							device.GetDevice().WriteLog(
							    fyuu_rhi::log::Level::Error,
							    failure.what()
							);
							throw failure;
						}
						std::copy_n(static_cast<std::byte const*>(ptr), bytes.size(), bytes.data());
						if (!gl.UnmapBuffer(GL_COPY_READ_BUFFER)) {
							std::runtime_error const failure(
							    "OpenGL readback buffer contents lost"
							);
							device.GetDevice().WriteLog(
							    fyuu_rhi::log::Level::Error,
							    failure.what()
							);
							throw failure;
						}
						gl.BindBuffer(GL_COPY_READ_BUFFER, 0);
						CheckError(device.GetDevice(), "readback");
					});
				}
			}
		} catch (...) {
			std::exchange(op, nullptr)->SetError(std::current_exception());
			co_return;
		}
		auto* receiver = std::exchange(op, nullptr);
		if (stopped) {
			receiver->SetStopped();
		} else if (output) {
			receiver->SetValue(std::move(bytes));
		} else {
			receiver->SetValue();
		}
		co_return;
	}

	struct ExecuteOperation {
		mutable ex::details::IOperation* operation;
		ogl::CommandScheduler const& scheduler;
		ogl::CommandExecutionBindings const& bindings;
		std::span<ex::details::ExecutionBatch const> batches;
		std::optional<ex::ReadbackOutput> output;

		void operator()() const noexcept {
			auto* op = std::exchange(operation, nullptr);
			try {
				RunSubmissions(op, scheduler, bindings, batches, output);
			} catch (...) {
				op->SetError(std::current_exception());
			}
		}
	};
} // namespace

namespace fyuu_rhi {
	void EnqueueOperation<opengl::CommandScheduler, opengl::CommandExecutionBindings>::operator()(
	    execution::details::IOperation* op,
	    opengl::CommandScheduler const& scheduler,
	    opengl::CommandExecutionBindings const& bindings,
	    std::span<execution::details::ExecutionBatch const> batches,
	    std::optional<execution::ReadbackOutput> const& output
	) const {
		tbb::this_task_arena::enqueue(ExecuteOperation{op, scheduler, bindings, batches, output});
	}
} // namespace fyuu_rhi

namespace fyuu_rhi::opengl {
	bool CommandScheduler::operator==(CommandScheduler const& other) const noexcept {
		return &device.GetDevice().GetDispatcher() == &other.device.GetDevice().GetDispatcher();
	}
} // namespace fyuu_rhi::opengl

namespace {
	/** @brief Preserves the command graph's registration order. */
	template <class T>
	void AppendCommandObject(std::vector<T>& objects, std::size_t index, T const& object) {
		if (objects.size() != index) {
			throw std::logic_error("OpenGL binding index is out of order");
		}
		objects.emplace_back(object);
	}
} // namespace

namespace fyuu_rhi {
	opengl::CommandScheduler CreateScheduler<opengl::LogicalDevice>::operator()() const {
		return {logical_device};
	}

	void AppendCommandBinding<opengl::CommandExecutionBindings, opengl::Resource>::operator()(
	    std::size_t index,
	    opengl::Resource const& object
	) const {
		AppendCommandObject(bindings.resources, index, object);
	}

	void AppendCommandBinding<opengl::CommandExecutionBindings, opengl::View>::operator()(
	    std::size_t index,
	    opengl::View const& object
	) const {
		AppendCommandObject(bindings.views, index, object);
	}

	void AppendCommandBinding<opengl::CommandExecutionBindings, opengl::Pipeline>::operator()(
	    std::size_t index,
	    opengl::Pipeline const& object
	) const {
		AppendCommandObject(bindings.pipelines, index, object);
	}

	void AppendCommandBinding<opengl::CommandExecutionBindings, opengl::ResourceGroup>::operator()(
	    std::size_t index,
	    opengl::ResourceGroup const& object
	) const {
		AppendCommandObject(bindings.resource_groups, index, object);
	}
} // namespace fyuu_rhi
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
