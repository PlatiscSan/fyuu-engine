module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>

#include <vector>

#include <algorithm>

#include <string>

#include <cmath>

#include <cstdint>

#include <array>

#include <string_view>

#include <span>

#include <format>
#endif
#include <SDL3/SDL.h>
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

export module fyuu_gbc.display;
import fyuu_gbc;
import fyuu_engine;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace {
	constexpr int s_lcd_scale = 4;
	constexpr int s_lcd_border = 12;
	constexpr int s_screen_width = static_cast<int>(fyuu_gbc::s_lcd_width) * s_lcd_scale;
	constexpr int s_screen_height = static_cast<int>(fyuu_gbc::s_lcd_height) * s_lcd_scale;

	constexpr std::string_view s_fps_placeholder = "FPS  --.-";
	struct Glyph {
		char character;
		std::array<std::string_view, 5> rows;
	};
	constexpr auto s_glyphs = std::to_array<Glyph>(
	    {{'0', {"###", "# #", "# #", "# #", "###"}},
		 {'1', {" # ", "## ", " # ", " # ", "###"}},
		 {'2', {"###", "  #", "###", "#  ", "###"}},
		 {'3', {"###", "  #", " ##", "  #", "###"}},
		 {'4', {"# #", "# #", "###", "  #", "  #"}},
		 {'5', {"###", "#  ", "###", "  #", "###"}},
		 {'6', {"###", "#  ", "###", "# #", "###"}},
		 {'7', {"###", "  #", " # ", " # ", " # "}},
		 {'8', {"###", "# #", "###", "# #", "###"}},
		 {'9', {"###", "# #", "###", "  #", "###"}},
		 {'.', {"   ", "   ", "   ", "   ", " # "}},
		 {'F', {"###", "#  ", "## ", "#  ", "#  "}},
		 {'P', {"## ", "# #", "## ", "#  ", "#  "}},
		 {'S', {"###", "#  ", "###", "  #", "###"}},
		 {'-', {"   ", "   ", "###", "   ", "   "}}}
	);
	constexpr auto s_glyph_width = s_glyphs.front().rows.front().size();
	constexpr auto s_glyph_height = s_glyphs.front().rows.size();
	constexpr auto s_character_pitch = s_glyph_width + 1;
	constexpr unsigned s_badge_padding = 2;
	constexpr auto s_badge_width = static_cast<std::uint32_t>(
	    s_fps_placeholder.size() * s_character_pitch - 1 + 2 * s_badge_padding
	);
	constexpr auto s_badge_height =
	    static_cast<std::uint32_t>(s_glyph_height + 2 * s_badge_padding);
	constexpr int s_badge_scale = 2;
	constexpr int s_badge_display_width = static_cast<int>(s_badge_width) * s_badge_scale;
	constexpr int s_badge_display_height = static_cast<int>(s_badge_height) * s_badge_scale;
	constexpr int s_top_border = s_badge_display_height + 2 * s_lcd_border;
	constexpr int s_status_width = s_screen_width - s_badge_display_width - s_lcd_border;
	constexpr int s_status_line_height = 17;
	constexpr int s_status_height = 2 * s_status_line_height;

	using Pixel = std::array<std::uint8_t, 4>;
	constexpr Pixel s_primary_text{231, 240, 244, 255};
	constexpr Pixel s_secondary_text{151, 168, 180, 255};

	struct ScreenRect {
		float left, bottom, right, top;
	};
	constexpr ScreenRect s_lcd{
	    .left = s_lcd_border,
	    .bottom = s_lcd_border,
	    .right = s_lcd_border + s_screen_width,
	    .top = s_lcd_border + s_screen_height
	};
	constexpr float s_badge_bottom = s_lcd.top + s_lcd_border;
	constexpr ScreenRect s_badge{
	    .left = s_lcd.right - s_badge_display_width,
	    .bottom = s_badge_bottom,
	    .right = s_lcd.right,
	    .top = s_badge_bottom + s_badge_display_height
	};
	constexpr float s_status_bottom = s_lcd.top + (s_top_border - s_status_height) / 2;
	constexpr ScreenRect s_status{
	    .left = s_lcd.left,
	    .bottom = s_status_bottom,
	    .right = s_lcd.left + s_status_width,
	    .top = s_status_bottom + s_status_height
	};

	/** @brief Places a textured rectangle in screen coordinates. */
	fyuu_engine::PlacedStaticGeometry PlaceQuad(fyuu_engine::World& world, ScreenRect rect) {
		float const positions[][3]{
		    {rect.left, rect.bottom, 0},
		    {rect.right, rect.bottom, 0},
		    {rect.left, rect.top, 0},
		    {rect.left, rect.top, 0},
		    {rect.right, rect.bottom, 0},
		    {rect.right, rect.top, 0}
		};
		constexpr float uv[][2]{{0, 1}, {1, 1}, {0, 0}, {0, 0}, {1, 1}, {1, 0}};
		return world.PlaceStaticGeometry(
		    {.model_positions = positions,
			 .model_normals = {},
			 .uv = uv,
			 .colors = {},
			 .model_tangents = {},
			 .bitangent_signs = {}}
		);
	}

	/** @brief Draws a texture with nearest-neighbor sampling and unmodified RGB. */
	fyuu_engine::MaterialDescriptor CreatePixelMaterial(std::uint32_t width, std::uint32_t height) {
		fyuu_engine::MaterialDescriptor material;
		material.attributes = {
		    fyuu_engine::GeometryAttribute::Position,
		    fyuu_engine::GeometryAttribute::UV
		};
		auto& binding = material.textures.emplace_back();
		binding.texture.width = width;
		binding.texture.height = height;
		binding.texture.format = fyuu_rhi::ResourceFlagBits::R8G8B8A8Unorm;
		binding.sampler.address_mode_u = fyuu_rhi::AddressMode::ClampToEdge;
		binding.sampler.address_mode_v = fyuu_rhi::AddressMode::ClampToEdge;
		binding.sampler.mag_filter = fyuu_rhi::FilterMode::Nearest;
		binding.sampler.min_filter = fyuu_rhi::FilterMode::Nearest;
		binding.sampler.mipmap_filter = fyuu_rhi::MipmapFilterMode::Nearest;
		material.shader_source = R"(
			struct Constants {
				row_major float4x4 model_view_projection;
				float4 model_rows[3];
			};
			[[vk::push_constant]] ConstantBuffer<Constants> transforms;
			[[vk::binding(0, 0)]] Texture2D<float4> image;
			[[vk::binding(1, 0)]] SamplerState image_sampler;

			struct Vertex {
				float4 position : SV_Position;
				float2 uv : TEXCOORD0;
			};

			[shader("vertex")]
			Vertex vertex_main(float3 position : POSITION, float2 uv : TEXCOORD0) {
				Vertex result;
				result.position = mul(transforms.model_view_projection, float4(position, 1));
				result.uv = uv;
				return result;
			}

			[shader("fragment")]
			float4 fragment_main(Vertex input) : SV_Target0 {
				return float4(image.SampleLevel(image_sampler, input.uv, 0).rgb, 1);
			}
			)";
		return material;
	}

	/** @brief Paints the two status lines into the left side of the client area's top border. */
	struct StatusText {
		stbtt_fontinfo const& font;
		std::vector<Pixel> pixels =
		    std::vector<Pixel>(s_status_width * s_status_height, {0, 0, 0, 255});

		void DrawLine(std::string_view text, int top, Pixel color) {
			constexpr int font_height = s_status_line_height - 1;
			auto const scale = stbtt_ScaleForPixelHeight(&font, font_height);
			int ascent = 0;
			stbtt_GetFontVMetrics(&font, &ascent, nullptr, nullptr);
			int const baseline =
			    top + static_cast<int>(std::lround(static_cast<float>(ascent) * scale));
			auto const ellipsis = stbtt_FindGlyphIndex(&font, U'…');
			int ellipsis_advance = 0;
			stbtt_GetGlyphHMetrics(&font, ellipsis, &ellipsis_advance, nullptr);
			auto const ellipsis_width = static_cast<float>(ellipsis_advance) * scale;
			float pen = 0;
			std::vector<unsigned char> coverage;
			while (!text.empty()) {
				auto const* cursor = text.data();
				auto remaining = text.size();
				auto const codepoint = SDL_StepUTF8(&cursor, &remaining);
				if (codepoint == 0) {
					break;
				}
				text = {cursor, remaining};
				auto glyph = stbtt_FindGlyphIndex(&font, static_cast<int>(codepoint));
				if (glyph == 0) {
					glyph = stbtt_FindGlyphIndex(&font, '?');
				}
				int advance = 0;
				stbtt_GetGlyphHMetrics(&font, glyph, &advance, nullptr);
				auto const next = pen + static_cast<float>(advance) * scale;
				if (next > s_status_width - (text.empty() ? 0.0f : ellipsis_width)) {
					glyph = ellipsis;
					text = {};
				}

				int left = 0, upper = 0, right = 0, lower = 0;
				stbtt_GetGlyphBitmapBox(&font, glyph, scale, scale, &left, &upper, &right, &lower);
				int const width = right - left;
				int const height = lower - upper;
				int const origin_x = static_cast<int>(std::lround(pen)) + left;
				pen = next;
				if (width <= 0 || height <= 0) {
					continue;
				}
				coverage.resize(static_cast<std::size_t>(width * height));
				stbtt_MakeGlyphBitmap(
				    &font,
				    coverage.data(),
				    width,
				    height,
				    width,
				    scale,
				    scale,
				    glyph
				);
				for (int y = 0; y < height; ++y) {
					int const target_y = baseline + upper + y;
					if (target_y < top || target_y >= top + s_status_line_height) {
						continue;
					}
					for (int x = 0; x < width; ++x) {
						int const target_x = origin_x + x;
						if (target_x < 0 || target_x >= s_status_width) {
							continue;
						}
						auto const alpha = coverage[static_cast<std::size_t>(y * width + x)];
						auto& pixel =
						    pixels[static_cast<std::size_t>(target_y * s_status_width + target_x)];
						for (std::size_t channel = 0; channel < color.size() - 1; ++channel) {
							pixel[channel] = static_cast<std::uint8_t>(
							    (color[channel] * alpha + pixel[channel] * (255 - alpha) + 127) /
							    255
							);
						}
					}
				}
			}
		}
	};

	fyuu_engine::PlacedStaticGeometry PlaceRendererStatus(
	    fyuu_engine::World& world,
	    std::string_view backend,
	    std::string_view device
	) {
		auto const* base_path = SDL_GetBasePath();
		if (!base_path) {
			throw std::runtime_error{SDL_GetError()};
		}
		auto const path = std::string{base_path} + "gbc-assets/BarlowSemiCondensed-SemiBold.ttf";
		std::size_t size = 0;
		std::unique_ptr<void, decltype(&SDL_free)> font_file{
		    SDL_LoadFile(path.c_str(), &size),
		    SDL_free
		};
		stbtt_fontinfo font{};
		if (!font_file || size < 12 ||
		    !stbtt_InitFont(&font, static_cast<unsigned char const*>(font_file.get()), 0)) {
			throw std::runtime_error{"Cannot load the FyuuGBC interface font"};
		}

		StatusText status{.font = font};
		status.DrawLine(backend, 0, s_primary_text);
		status.DrawLine(
		    device.empty() ? "Device name unavailable" : device,
		    s_status_line_height,
		    s_secondary_text
		);
		auto material = CreatePixelMaterial(s_status_width, s_status_height);
		auto const bytes = std::as_bytes(std::span{status.pixels});
		material.textures.front().texture.pixels.assign(bytes.begin(), bytes.end());
		auto geometry = PlaceQuad(world, s_status);
		geometry.SetMaterial(material);
		return geometry;
	}
} // namespace

export namespace fyuu_gbc {
	inline constexpr int s_ui_width = s_screen_width + 2 * s_lcd_border;
	inline constexpr int s_ui_height = s_screen_height + s_lcd_border + s_top_border;

	/** @brief Presents the emulated LCD as a nearest-sampled texture. */
	class Display {
		fyuu_engine::PlacedStaticGeometry m_lcd;
		fyuu_engine::MaterialDescriptor m_lcd_material;
		fyuu_engine::PlacedStaticGeometry m_badge;
		fyuu_engine::MaterialDescriptor m_badge_material;
		fyuu_engine::PlacedStaticGeometry m_renderer_status;

		void DrawFrameRate(std::string_view text) {
			constexpr Pixel background{24, 29, 34, 255};
			constexpr auto caption_length = std::string_view{"FPS"}.size();
			std::array<Pixel, s_badge_width * s_badge_height> pixels;
			pixels.fill(background);
			for (std::size_t index = 0; index < text.size(); ++index) {
				auto const glyph = std::ranges::find(s_glyphs, text[index], &Glyph::character);
				if (glyph == s_glyphs.end()) {
					continue;
				}
				auto const color = index < caption_length ? s_secondary_text : s_primary_text;
				auto const left = s_badge_padding + index * s_character_pitch;
				for (std::size_t y = 0; y < s_glyph_height; ++y) {
					for (std::size_t x = 0; x < s_glyph_width; ++x) {
						if (glyph->rows[y][x] == '#') {
							pixels[(s_badge_padding + y) * s_badge_width + left + x] = color;
						}
					}
				}
			}
			auto const bytes = std::as_bytes(std::span{pixels});
			m_badge_material.textures.front().texture.pixels.assign(bytes.begin(), bytes.end());
			m_badge.SetMaterial(m_badge_material);
		}

	public:
		Display(fyuu_engine::World& world, std::string_view backend, std::string_view device) :
		    m_lcd(PlaceQuad(world, s_lcd)),
		    m_lcd_material(CreatePixelMaterial(s_lcd_width, s_lcd_height)),
		    m_badge(PlaceQuad(world, s_badge)),
		    m_badge_material(CreatePixelMaterial(s_badge_width, s_badge_height)),
		    m_renderer_status(PlaceRendererStatus(world, backend, device)) {
			DrawFrameRate(s_fps_placeholder);
		}

		void UpdatePixels(std::span<std::uint32_t const, s_lcd_width * s_lcd_height> pixels) {
			auto const bytes = std::as_bytes(pixels);
			m_lcd_material.textures.front().texture.pixels.assign(bytes.begin(), bytes.end());
			m_lcd.SetMaterial(m_lcd_material);
		}

		/** @brief Updates the badge with the measured rate of completed frames. */
		void UpdateFrameRate(double frames_per_second) {
			constexpr double maximum_displayed_rate = 999.9;
			DrawFrameRate(
			    std::format(
			        "FPS {:5.1f}",
			        std::clamp(frames_per_second, 0.0, maximum_displayed_rate)
			    )
			);
		}
	};
} // namespace fyuu_gbc
