module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <algorithm>

#include <array>

#include <span>

#endif
module fyuu_engine:render_pipelines;
import :render_outputs;
import fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace {
	/** @brief Builds a single-sample attachment contract accepted by every rendering backend. */
	fyuu_rhi::ResourceFlags TextureFlags(fyuu_rhi::ResourceFlagBits format) {
		using enum fyuu_rhi::ResourceFlagBits;
		fyuu_rhi::ResourceFlags flags;
		for (
		    auto bit : std::array{
		        DeviceLocal,
		        Texture2D,
		        TextureView2D,
		        TextureViewAspectAll,
		        RenderAttachment,
		        CopySRC,
		        Sample1,
		        format
		    }
		) {
			flags.Add(bit);
		}
		return flags;
	}
} // namespace

namespace fyuu_engine::rendering {
	/** @brief Captures the closest caster depth in a sampleable single-channel attachment. */
	fyuu_rhi::Pipeline CreateShadowPipeline(fyuu_rhi::LogicalDevice& device) {
		using namespace fyuu_rhi::pipeline;
		using enum fyuu_rhi::ResourceFlagBits;
		std::array modules{SlangPipelineProgramDescriptor::Module{"fyuu_directional_shadow", R"(
struct ShadowTransform { row_major float4x4 model_to_light; };
[[vk::push_constant]] ConstantBuffer<ShadowTransform> transform;
[shader("vertex")]
float4 vertex_main(float3 position : POSITION) : SV_Position {
    return mul(transform.model_to_light, float4(position, 1.0));
}
[shader("fragment")]
float fragment_main(float4 position : SV_Position) : SV_Target0 {
    return position.z;
}
)"}};
		std::array entries{
		    SlangPipelineProgramDescriptor::EntryPoint{"vertex_main", Stage::Vertex},
		    SlangPipelineProgramDescriptor::EntryPoint{"fragment_main", Stage::Fragment}
		};
		std::array buffers{VertexBufferLayout{0, sizeof(float[3])}};
		std::array attributes{VertexAttribute{0, 0, 0, R32G32B32Float}};
		std::array targets{ColorTargetState{.format = R32Float, .blend = std::nullopt}};
		GraphicsPipelineDescriptor descriptor;
		descriptor.program.modules = modules;
		descriptor.program.entry_points = entries;
		descriptor.vertex = {buffers, attributes};
		descriptor.color_targets = targets;
		descriptor.rasterization.cull_mode = CullMode::None;
		descriptor.depth_stencil = DepthStencilState{
		    .format = D32Float,
		    .depth_test_enabled = true,
		    .depth_write_enabled = true,
		    .depth_compare = CompareOperation::LessEqual
		};
		return device.CreateGraphicsPipeline(descriptor);
	}

	/** @brief Creates missing frame resources after a claim, including recovery from partial binding failure. */
	void PrepareFrame(
	    fyuu_rhi::LogicalDevice& device,
	    fyuu_engine::rendering::Ticket& ticket,
	    std::array<bool, 2> const& layouts
	) {
		auto& frame = *ticket.m_frame;
		auto const& descriptor = ticket.m_slot->output->descriptor;
		if (!frame.color) {
			frame.color = device.CreateTexture(
			    descriptor.width,
			    descriptor.height,
			    1,
			    1,
			    TextureFlags(descriptor.color_format),
			    descriptor.clear
			);
		}
		if (!frame.color_view) {
			frame.color_view =
			    frame.color.CreateTextureView(0, 1, 0, 1, TextureFlags(descriptor.color_format));
		}
		if (!frame.depth) {
			frame.depth = device.CreateTexture(
			    descriptor.width,
			    descriptor.height,
			    1,
			    1,
			    TextureFlags(fyuu_rhi::ResourceFlagBits::D32Float),
			    fyuu_rhi::DepthStencilClearValue{}
			);
		}
		if (!frame.depth_view) {
			frame.depth_view = frame.depth.CreateTextureView(
			    0,
			    1,
			    0,
			    1,
			    TextureFlags(fyuu_rhi::ResourceFlagBits::D32Float)
			);
		}
		for (std::size_t layout = 0; layout < layouts.size(); ++layout) {
			if (!layouts[layout] || frame.pipelines[layout]) {
				continue;
			}
			using namespace fyuu_rhi::pipeline;
			std::array modules{SlangPipelineProgramDescriptor::Module{
			    "fyuu_world_geometry",
			    R"(
					struct Input {
						float3 position : POSITION;
						float3 normal : NORMAL;
					#if FYUU_HAS_COLOR
						float4 color : COLOR0;
					#endif
					};
					struct TransformConstants {
						float4x4 model_view_projection;
						float4 model_rows[3];
					};
					[[vk::push_constant]] ConstantBuffer<TransformConstants> transforms;
					struct LightingConstants {
						float4 sky;
						float4 ground;
						float4 direction_to_light;
						float4 directional_radiance;
					};
					[[vk::binding(0, 0)]] ConstantBuffer<LightingConstants> lighting : register(b0, space0);
					struct Output {
						float4 position : SV_Position;
						float4 color : COLOR0;
						float3 world_normal : TEXCOORD0;
					};
					[shader("vertex")]
					Output vertex_main(Input input) {
						Output result;
						float4 position = float4(input.position, 1.0);
						result.position = mul(transforms.model_view_projection, position);
						/** @brief Cofactor columns divided by determinant implement the inverse transpose, including mirrored scale. */
						float3 a = float3(transforms.model_rows[0].x, transforms.model_rows[1].x, transforms.model_rows[2].x);
						float3 b = float3(transforms.model_rows[0].y, transforms.model_rows[1].y, transforms.model_rows[2].y);
						float3 c = float3(transforms.model_rows[0].z, transforms.model_rows[1].z, transforms.model_rows[2].z);
						float determinant = dot(a, cross(b, c));
						result.world_normal = determinant != 0.0
							? (cross(b, c) * input.normal.x + cross(c, a) * input.normal.y + cross(a, b) * input.normal.z) / determinant
							: float3(0.0);
						#if FYUU_HAS_COLOR
						result.color = input.color;
					#else
						result.color = float4(1.0);
					#endif
						return result;
					}
					[shader("fragment")]
					float4 fragment_main(Output input) : SV_Target0 {
						float length_squared = dot(input.world_normal, input.world_normal);
						float3 normal = length_squared > 0.0
							? input.world_normal * rsqrt(length_squared) : float3(0.0);
						float sky_weight = saturate(0.5 + 0.5 * normal.z);
						float3 ambient = lerp(lighting.ground.rgb, lighting.sky.rgb, sky_weight);
						float facing = saturate(dot(normal, lighting.direction_to_light.xyz));
						float3 direct = lighting.directional_radiance.rgb * facing;
						return float4(input.color.rgb * (ambient + direct), input.color.a);
					}
				)"
			}};
			std::array entries{
			    SlangPipelineProgramDescriptor::EntryPoint{"vertex_main", Stage::Vertex},
			    SlangPipelineProgramDescriptor::EntryPoint{"fragment_main", Stage::Fragment}
			};
			std::array buffers{
			    VertexBufferLayout{0, sizeof(float[3])},
			    VertexBufferLayout{1, sizeof(float[3])},
			    VertexBufferLayout{3, sizeof(float[4])}
			};
			std::array attributes{
			    VertexAttribute{0, 0, 0, fyuu_rhi::ResourceFlagBits::R32G32B32Float},
			    VertexAttribute{1, 1, 0, fyuu_rhi::ResourceFlagBits::R32G32B32Float},
			    VertexAttribute{2, 3, 0, fyuu_rhi::ResourceFlagBits::R32G32B32A32Float}
			};
			auto const attribute_count = layout + 2;
			std::array macros{
			    SlangPipelineProgramDescriptor::Macro{"FYUU_HAS_COLOR", layout == 1 ? "1" : "0"}
			};
			std::array targets{
			    ColorTargetState{.format = descriptor.color_format, .blend = std::nullopt}
			};
			GraphicsPipelineDescriptor pipeline;
			pipeline.program.modules = modules;
			pipeline.program.entry_points = entries;
			pipeline.program.macros = macros;
			pipeline.program.matrix_layout = SlangPipelineProgramDescriptor::MatrixLayout::RowMajor;
			pipeline.vertex = {
			    std::span{buffers}.first(attribute_count),
			    std::span{attributes}.first(attribute_count)
			};
			pipeline.rasterization.cull_mode = CullMode::None;
			pipeline.color_targets = targets;
			pipeline.depth_stencil = DepthStencilState{
			    .format = fyuu_rhi::ResourceFlagBits::D32Float,
			    .depth_test_enabled = true,
			    .depth_write_enabled = true,
			    .depth_compare = CompareOperation::LessEqual
			};
			frame.pipelines[layout] = device.CreateGraphicsPipeline(pipeline);
		}
	}
} // namespace fyuu_engine::rendering
