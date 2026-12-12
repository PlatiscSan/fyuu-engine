module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>

#include <vector>

#include <algorithm>
#include <iterator>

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

export namespace fyuu_gbc {

	/** @brief Commands available from the emulator's menu bar. */
	enum class MenuItem { NoItem, Help, About };

} // namespace fyuu_gbc

namespace {
	constexpr unsigned char s_display_shader[]{
#if defined(FYUU_EXAMPLE_HAS_EMBED)
#embed "../shader/display.slang"
#else
#include "display.slang.bytes"
#endif
	};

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
	constexpr int s_presentation_width = s_screen_width + 2 * s_lcd_border;
	constexpr int s_menu_height = 30;
	constexpr int s_menu_item_width = 64;
	constexpr int s_status_width = s_screen_width - s_badge_display_width - s_lcd_border;
	constexpr int s_status_line_height = 17;
	constexpr int s_status_height = 2 * s_status_line_height;
	constexpr int s_panel_scale = 2;
	constexpr int s_panel_width = s_screen_width / s_panel_scale;
	constexpr int s_panel_height = s_screen_height / s_panel_scale;
	constexpr int s_panel_padding = 18;
	constexpr int s_close_width = 64;
	constexpr int s_close_height = 26;
	constexpr int s_close_left = s_panel_width - s_panel_padding - s_close_width;
	constexpr int s_close_top = s_panel_height - s_panel_padding - s_close_height;

	using Pixel = std::array<std::uint8_t, 4>;
	constexpr Pixel s_primary_text{231, 240, 244, 255};
	constexpr Pixel s_secondary_text{151, 168, 180, 255};

	struct MenuEntry {
		fyuu_gbc::MenuItem item;
		std::string_view label;
		int left;
	};
	constexpr MenuEntry s_menu_entries[]{
	    {fyuu_gbc::MenuItem::Help, "Help", s_lcd_border},
	    {fyuu_gbc::MenuItem::About, "About", s_lcd_border + s_menu_item_width}
	};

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
	constexpr float s_menu_bottom = s_lcd.top + s_top_border;
	constexpr ScreenRect s_menu{
	    .left = 0,
	    .bottom = s_menu_bottom,
	    .right = s_presentation_width,
	    .top = s_menu_bottom + s_menu_height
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
		binding.texture.format = fyuu_engine::ResourceFlagBits::R8G8B8A8Unorm;
		binding.sampler.address_mode_u = fyuu_engine::AddressMode::ClampToEdge;
		binding.sampler.address_mode_v = fyuu_engine::AddressMode::ClampToEdge;
		binding.sampler.mag_filter = fyuu_engine::FilterMode::Nearest;
		binding.sampler.min_filter = fyuu_engine::FilterMode::Nearest;
		binding.sampler.mipmap_filter = fyuu_engine::MipmapFilterMode::Nearest;
		material.shader_source.assign(std::begin(s_display_shader), std::end(s_display_shader));
		return material;
	}

	/** @brief Rasterizes the interface font into an RGBA texture. */
	struct InterfaceText {
		stbtt_fontinfo const& font;
		int width;
		int height;
		std::vector<Pixel> pixels;

		void DrawLine(std::string_view text, int text_left, int top, int line_width, Pixel color) {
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
				if (next > line_width - (text.empty() ? 0.0f : ellipsis_width)) {
					glyph = ellipsis;
					text = {};
				}

				int left = 0, upper = 0, right = 0, lower = 0;
				stbtt_GetGlyphBitmapBox(&font, glyph, scale, scale, &left, &upper, &right, &lower);
				int const glyph_width = right - left;
				int const glyph_height = lower - upper;
				int const origin_x = static_cast<int>(std::lround(pen)) + left;
				pen = next;
				if (glyph_width <= 0 || glyph_height <= 0) {
					continue;
				}
				coverage.resize(static_cast<std::size_t>(glyph_width * glyph_height));
				stbtt_MakeGlyphBitmap(
				    &font,
				    coverage.data(),
				    glyph_width,
				    glyph_height,
				    glyph_width,
				    scale,
				    scale,
				    glyph
				);
				for (int y = 0; y < glyph_height; ++y) {
					int const target_y = baseline + upper + y;
					if (target_y < top || target_y >= top + s_status_line_height) {
						continue;
					}
					for (int x = 0; x < glyph_width; ++x) {
						int const target_x = origin_x + x;
						if (target_x < 0 || target_x >= line_width) {
							continue;
						}
						auto const alpha = coverage[static_cast<std::size_t>(y * glyph_width + x)];
						auto& pixel = pixels[static_cast<std::size_t>(
						    target_y * width + text_left + target_x
						)];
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

		fyuu_engine::PlacedStaticGeometry Place(fyuu_engine::World& world, ScreenRect rect) const {
			auto material = CreatePixelMaterial(width, height);
			auto const bytes = std::as_bytes(std::span{pixels});
			material.textures.front().texture.pixels.assign(bytes.begin(), bytes.end());
			auto geometry = PlaceQuad(world, rect);
			geometry.SetMaterial(material);
			return geometry;
		}
	};

	struct InterfaceGeometry {
		fyuu_engine::PlacedStaticGeometry renderer_status;
		fyuu_engine::PlacedStaticGeometry menu;
		fyuu_engine::PlacedStaticGeometry help;
		fyuu_engine::PlacedStaticGeometry about;
	};

	/** @brief Draws an initially hidden menu panel into the LCD area. */
	fyuu_engine::PlacedStaticGeometry PlacePanel(
	    fyuu_engine::World& world,
	    stbtt_fontinfo const& font,
	    std::string_view title,
	    std::string_view body
	) {
		constexpr Pixel background{24, 29, 34, 255};
		constexpr Pixel button_color{53, 67, 77, 255};
		constexpr int text_width = s_panel_width - 2 * s_panel_padding;
		constexpr int row_spacing = 19;
		InterfaceText panel{
		    .font = font,
		    .width = s_panel_width,
		    .height = s_panel_height,
		    .pixels = std::vector<Pixel>(s_panel_width * s_panel_height, background)
		};
		panel.DrawLine(title, s_panel_padding, s_panel_padding, text_width, s_primary_text);
		for (int y = s_panel_padding + 2 * row_spacing; !body.empty(); y += row_spacing) {
			auto const newline = body.find('\n');
			panel.DrawLine(body.substr(0, newline), s_panel_padding, y, text_width, s_secondary_text);
			if (newline == std::string_view::npos) {
				break;
			}
			body.remove_prefix(newline + 1);
		}
		for (int y = s_close_top; y < s_close_top + s_close_height; ++y) {
			std::fill_n(panel.pixels.begin() + y * s_panel_width + s_close_left, s_close_width, button_color);
		}
		constexpr int button_padding = 18;
		panel.DrawLine(
		    "Close",
		    s_close_left + button_padding,
		    s_close_top + (s_close_height - s_status_line_height) / 2,
		    s_close_width - button_padding,
		    s_primary_text
		);
		auto geometry = panel.Place(world, s_lcd);
		geometry.SetVisible(false);
		return geometry;
	}

	/** @brief Places the renderer status, menu, and panels using the same loaded font. */
	InterfaceGeometry PlaceInterfaceText(
	    fyuu_engine::World& world,
	    std::string_view backend,
	    std::string_view device,
	    std::string_view key_bindings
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

		InterfaceText status{
		    .font = font,
		    .width = s_status_width,
		    .height = s_status_height,
		    .pixels = std::vector<Pixel>(s_status_width * s_status_height, {0, 0, 0, 255})
		};
		status.DrawLine(backend, 0, 0, s_status_width, s_primary_text);
		status.DrawLine(
		    device.empty() ? "Device name unavailable" : device,
		    0,
		    s_status_line_height,
		    s_status_width,
		    s_secondary_text
		);

		InterfaceText menu{
		    .font = font,
		    .width = s_presentation_width,
		    .height = s_menu_height,
		    .pixels = std::vector<Pixel>(s_presentation_width * s_menu_height, {24, 29, 34, 255})
		};
		constexpr int horizontal_padding = 8;
		for (auto const& entry : s_menu_entries) {
			menu.DrawLine(
			    entry.label,
			    entry.left + horizontal_padding,
			    (s_menu_height - s_status_line_height) / 2,
			    s_menu_item_width - 2 * horizontal_padding,
			    s_primary_text
			);
		}
		return {
		    status.Place(world, s_status),
		    menu.Place(world, s_menu),
		    PlacePanel(world, font, "Key Bindings", key_bindings),
		    PlacePanel(world, font, "About FyuuGBC", "Game Boy and Game Boy Color emulator\nPowered by FyuuEngine")
		};
	}
} // namespace

export namespace fyuu_gbc {
	inline constexpr int s_ui_width = s_presentation_width;
	inline constexpr int s_ui_height = static_cast<int>(s_menu.top);

	/** @brief Applies a click measured from the presentation's top left to the open menu panel. */
	MenuItem MenuPanelAfterClick(float x, float y, MenuItem open_panel) {
		if (y >= 0 && y < s_menu_height) {
			for (auto const& entry : s_menu_entries) {
				if (x >= entry.left && x < entry.left + s_menu_item_width) {
					return entry.item == open_panel ? MenuItem::NoItem : entry.item;
				}
			}
		}
		auto const panel_x = (x - s_lcd.left) / s_panel_scale;
		auto const panel_y = (y - (s_ui_height - s_lcd.top)) / s_panel_scale;
		if (panel_x >= s_close_left && panel_x < s_close_left + s_close_width &&
		    panel_y >= s_close_top && panel_y < s_close_top + s_close_height) {
			return MenuItem::NoItem;
		}
		return open_panel;
	}

	/** @brief Presents the emulated LCD as a nearest-sampled texture. */
	class Display {
		fyuu_engine::PlacedStaticGeometry m_lcd;
		fyuu_engine::MaterialDescriptor m_lcd_material;
		fyuu_engine::PlacedStaticGeometry m_badge;
		fyuu_engine::MaterialDescriptor m_badge_material;
		InterfaceGeometry m_interface;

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
		Display(fyuu_engine::World& world, std::string_view backend, std::string_view device,
		        std::string_view key_bindings) :
		    m_lcd(PlaceQuad(world, s_lcd)),
		    m_lcd_material(CreatePixelMaterial(s_lcd_width, s_lcd_height)),
		    m_badge(PlaceQuad(world, s_badge)),
		    m_badge_material(CreatePixelMaterial(s_badge_width, s_badge_height)),
		    m_interface(PlaceInterfaceText(world, backend, device, key_bindings)) {
			DrawFrameRate(s_fps_placeholder);
		}

		void UpdatePixels(std::span<std::uint32_t const, s_lcd_width * s_lcd_height> pixels) {
			auto const bytes = std::as_bytes(pixels);
			m_lcd_material.textures.front().texture.pixels.assign(bytes.begin(), bytes.end());
			m_lcd.SetMaterial(m_lcd_material);
		}

		/** @brief Swaps the LCD with the selected panel in the same render output. */
		void SetMenuPanel(MenuItem panel) {
			m_lcd.SetVisible(panel == MenuItem::NoItem);
			m_interface.help.SetVisible(panel == MenuItem::Help);
			m_interface.about.SetVisible(panel == MenuItem::About);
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
