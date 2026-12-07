module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstdint>

#include <array>

#include <optional>

#include <span>
#endif

export module fyuu_gbc:lcd;
import :format;
import :registers;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_gbc {
	inline constexpr unsigned s_lcd_line_dots = 456;
	inline constexpr unsigned s_lcd_lines = 154;
	inline constexpr unsigned s_lcd_frame_dots = s_lcd_line_dots * s_lcd_lines;
	inline constexpr unsigned s_oam_size =
	    MemoryAddress::UnusableOAM - MemoryAddress::ObjectAttributeMemory;

	/** @brief Models the LCD modes, tile maps, sprite priority and color palettes. */
	class LCD {
	public:
		enum class ScanMode : std::uint8_t {
			HBlank = 0,
			VBlank = 1,
			OamScan = 2,
			PixelTransfer = 3
		};

	private:
		enum Control : std::uint8_t {
			BackgroundPriority = 1u << 0,
			ObjectsEnabled = 1u << 1,
			TallObjects = 1u << 2,
			HighBackgroundMap = 1u << 3,
			UnsignedTiles = 1u << 4,
			WindowEnabled = 1u << 5,
			HighWindowMap = 1u << 6,
			LcdEnabled = 1u << 7
		};

		enum Stat : std::uint8_t {
			LineMatch = 1u << 2,
			HBlankInterrupt = 1u << 3,
			VBlankInterrupt = 1u << 4,
			OamInterrupt = 1u << 5,
			LineMatchInterrupt = 1u << 6,
			InterruptMask = HBlankInterrupt | VBlankInterrupt | OamInterrupt | LineMatchInterrupt,
			UnusedStatBit = 1u << 7
		};

		enum TileAttribute : std::uint8_t {
			CgbPaletteMask = 0b111,
			VramBank = 1u << 3,
			DmgObjectPalette = 1u << 4,
			FlipX = 1u << 5,
			FlipY = 1u << 6,
			Priority = 1u << 7
		};

		enum OAMField : unsigned {
			ObjectY,
			ObjectX,
			ObjectTile,
			ObjectAttributes,
			ObjectEntrySize
		};

		struct BackgroundPixel {
			std::uint8_t color;
			std::uint8_t palette;
			bool priority;
		};

		/** @brief CGB palette RAM and its indexed, optionally auto-incrementing data port. */
		struct CGBPalette {
			static constexpr unsigned s_colors_per_palette = 4;
			static constexpr unsigned s_palette_count = TileAttribute::CgbPaletteMask + 1;
			static constexpr unsigned s_bytes_per_color = 2;
			static constexpr unsigned s_ram_size =
			    s_palette_count * s_colors_per_palette * s_bytes_per_color;
			static constexpr unsigned s_address_mask = s_ram_size - 1;
			static constexpr unsigned s_auto_increment = 1u << 7;

			std::array<std::uint8_t, s_ram_size> ram = [] {
				constexpr std::uint8_t initial_palette_byte = 0xff;
				std::array<std::uint8_t, s_ram_size> bytes;
				bytes.fill(initial_palette_byte);
				return bytes;
			}();
			std::uint8_t index = 0;

			std::uint8_t ReadIndex() const {
				constexpr unsigned unused_index_bit = 1u << 6;
				return index | unused_index_bit;
			}

			void WriteIndex(std::uint8_t value) {
				index = value & (s_auto_increment | s_address_mask);
			}

			std::uint8_t ReadData(bool accessible) const {
				return accessible ? ram[index & s_address_mask] : s_unmapped_byte;
			}

			void WriteData(std::uint8_t value, bool accessible) {
				if (accessible) {
					ram[index & s_address_mask] = value;
				}
				if (index & s_auto_increment) {
					index = s_auto_increment | ((index + 1) & s_address_mask);
				}
			}

			std::uint32_t Color(unsigned palette, unsigned color) const {
				constexpr unsigned bits_per_channel = 5;
				constexpr unsigned bits_per_byte = 8;
				unsigned const offset =
				    s_bytes_per_color * (s_colors_per_palette * palette + color);
				unsigned const rgb555 = ram[offset] | (unsigned(ram[offset + 1]) << bits_per_byte);
				auto const ExpandChannel = [](unsigned value) {
					constexpr unsigned channel_mask = (1u << bits_per_channel) - 1;
					constexpr unsigned extra_bits = bits_per_byte - bits_per_channel;
					value &= channel_mask;
					return (value << extra_bits) | (value >> (bits_per_channel - extra_bits));
				};
				return Rgba8(
				    ExpandChannel(rgb555),
				    ExpandChannel(rgb555 >> bits_per_channel),
				    ExpandChannel(rgb555 >> (2 * bits_per_channel))
				);
			}
		};

		static constexpr unsigned s_tile_size = 8;
		static constexpr unsigned s_tile_row_bytes = 2;
		static constexpr unsigned s_tile_bytes = s_tile_size * s_tile_row_bytes;
		static constexpr unsigned s_window_x_offset = 7;
		static constexpr std::uint8_t s_dmg_boot_background_palette = 0xfc;
		static constexpr std::uint8_t s_dmg_boot_object_palette = 0xff;
		static constexpr std::uint32_t s_blank_pixel = 0xffffffff;

		std::array<std::array<std::uint8_t, s_vram_bank_size>, 2> m_vram{};
		std::array<std::uint8_t, s_oam_size> m_oam{};
		CGBPalette m_background_palette, m_object_palette;
		std::array<std::uint32_t, s_lcd_width * s_lcd_height> m_frame = [] {
			std::array<std::uint32_t, s_lcd_width * s_lcd_height> frame;
			frame.fill(s_blank_pixel);
			return frame;
		}();
		bool m_color;
		std::uint8_t m_lcdc =
		    Control::LcdEnabled | Control::UnsignedTiles | Control::BackgroundPriority;
		std::uint8_t m_stat_interrupts = 0;
		std::uint8_t m_scroll_y = 0, m_scroll_x = 0, m_line_compare = 0;
		std::uint8_t m_dmg_background_palette = s_dmg_boot_background_palette;
		std::array<std::uint8_t, 2> m_dmg_object_palettes{
		    s_dmg_boot_object_palette,
		    s_dmg_boot_object_palette
		};
		std::uint8_t m_window_y = 0, m_window_x = 0;
		bool m_vram_bank = false;
		bool m_objects_sorted_by_x = false;
		unsigned m_dot = 0, m_line = 0;
		/// @brief Transfer completion stays latched for the line even if SCX changes afterward.
		bool m_line_drawn = false;
		std::optional<unsigned> m_window_line;
		bool m_stat_line = false;

		std::uint8_t LineRegister() const {
			constexpr unsigned last_line_ly_reset_dot = 4;
			constexpr unsigned last_line = s_lcd_lines - 1;
			return m_line == last_line && m_dot >= last_line_ly_reset_dot ?
			    0 :
			    static_cast<std::uint8_t>(m_line);
		}

		/** @brief Raises STAT only on the rising edge of the combined condition. */
		std::uint8_t CheckStat() {
			auto const mode = Mode();
			bool const level = Enabled() &&
			    ((LineRegister() == m_line_compare &&
				  (m_stat_interrupts & Stat::LineMatchInterrupt)) ||
				 (mode == ScanMode::HBlank && (m_stat_interrupts & Stat::HBlankInterrupt)) ||
				 (mode == ScanMode::VBlank && (m_stat_interrupts & Stat::VBlankInterrupt)) ||
				 (mode == ScanMode::OamScan && (m_stat_interrupts & Stat::OamInterrupt)));
			auto const irq =
			    static_cast<std::uint8_t>(level && !m_stat_line ? Interrupt::LCDStat : 0);
			m_stat_line = level;
			return irq;
		}

		/** @brief Combines the tile row's two bitplanes into a two-bit color index. */
		std::uint8_t TilePixel(unsigned bank, unsigned offset, unsigned x, unsigned y) const {
			offset += s_tile_row_bytes * y;
			auto const shift = s_tile_size - 1 - x;
			return static_cast<std::uint8_t>(
			    ((m_vram[bank][offset] >> shift) & 1) |
			    (((m_vram[bank][offset + 1] >> shift) & 1) << 1)
			);
		}

		static std::uint32_t Rgba8(unsigned red, unsigned green, unsigned blue) {
			constexpr std::uint32_t opaque_alpha = std::uint32_t{s_byte_mask} << 24;
			return opaque_alpha | (blue << 16) | (green << 8) | red;
		}

		static std::uint32_t DmgColor(unsigned palette, unsigned color) {
			constexpr unsigned bits_per_shade = 2;
			constexpr unsigned darkest_shade = (1u << bits_per_shade) - 1;
			unsigned const shade = (palette >> (bits_per_shade * color)) & darkest_shade;
			unsigned const intensity = (darkest_shade - shade) * (s_byte_mask / darkest_shade);
			return Rgba8(intensity, intensity, intensity);
		}

		/** @brief Resolves scroll or window coordinates to a tile index, attributes and pixel. */
		BackgroundPixel Background(unsigned screen_x, bool window) const {
			if (!m_color && (m_lcdc & Control::BackgroundPriority) == 0) {
				return {};
			}
			constexpr unsigned map_width_in_tiles = 32;
			constexpr unsigned low_map_offset = 0x1800;
			constexpr unsigned high_map_offset =
			    low_map_offset + map_width_in_tiles * map_width_in_tiles;
			constexpr int signed_tile_base = 0x1000;
			unsigned const x = window ? screen_x + s_window_x_offset - m_window_x :
			                            static_cast<std::uint8_t>(screen_x + m_scroll_x);
			unsigned const y =
			    window ? *m_window_line : static_cast<std::uint8_t>(m_line + m_scroll_y);
			auto const map_select = window ? Control::HighWindowMap : Control::HighBackgroundMap;
			unsigned const map = (m_lcdc & map_select) ? high_map_offset : low_map_offset;
			unsigned const address = map + (y / s_tile_size) * map_width_in_tiles + x / s_tile_size;
			auto const& [tile_ids, tile_attributes] = m_vram;
			auto const id = tile_ids[address];
			unsigned const attr = m_color ? tile_attributes[address] : 0;
			unsigned const offset = (m_lcdc & Control::UnsignedTiles) ?
			    id * s_tile_bytes :
			    signed_tile_base + static_cast<std::int8_t>(id) * static_cast<int>(s_tile_bytes);
			unsigned const tile_x = x % s_tile_size;
			unsigned const tile_y = y % s_tile_size;
			return {
			    .color = TilePixel(
			        (attr & TileAttribute::VramBank) != 0,
			        offset,
			        (attr & TileAttribute::FlipX) ? s_tile_size - 1 - tile_x : tile_x,
			        (attr & TileAttribute::FlipY) ? s_tile_size - 1 - tile_y : tile_y
			    ),
			    .palette = static_cast<std::uint8_t>(attr & TileAttribute::CgbPaletteMask),
			    .priority = (attr & TileAttribute::Priority) != 0
			};
		}

		/** @brief Renders the visible line from the selected background and first ten OAM matches. */
		void DrawLine() {
			constexpr unsigned objects_per_line = 10;
			constexpr int object_x_offset = 8;
			constexpr int object_y_offset = 16;
			bool const tall_objects = (m_lcdc & Control::TallObjects) != 0;
			unsigned const height = tall_objects ? 2 * s_tile_size : s_tile_size;
			int const object_y = static_cast<int>(m_line) + object_y_offset;
			std::array<unsigned, objects_per_line> objects{};
			unsigned count = 0;
			if (m_lcdc & Control::ObjectsEnabled) {
				/// The first ten objects that intersect the scanline count, including off-screen objects.
				for (
				    unsigned index = 0; index < m_oam.size() && count < objects.size();
				    index += OAMField::ObjectEntrySize
				) {
					int const row = object_y - m_oam[index + OAMField::ObjectY];
					if (row >= 0 && static_cast<unsigned>(row) < height) {
						objects[count++] = index;
					}
				}
			}
			/// DMG breaks object ties by X and then OAM index. CGB defaults to OAM index.
			bool const coordinate_priority = !m_color || m_objects_sorted_by_x;
			bool const window_visible = m_window_line && (m_lcdc & Control::WindowEnabled) &&
			    m_window_x < s_lcd_width + s_window_x_offset &&
			    (m_color || (m_lcdc & Control::BackgroundPriority));
			for (unsigned x = 0; x < s_lcd_width; ++x) {
				auto const bg =
				    Background(x, window_visible && x + s_window_x_offset >= m_window_x);
				auto pixel = m_color ? m_background_palette.Color(bg.palette, bg.color) :
				                       DmgColor(m_dmg_background_palette, bg.color);
				unsigned best_x = s_byte_mask + 1, chosen_attr = 0, chosen_color = 0;
				for (unsigned i = 0; i < count; ++i) {
					auto const index = objects[i];
					unsigned const sprite_x = m_oam[index + OAMField::ObjectX];
					int const column = int(x) + object_x_offset - int(sprite_x);
					if (column < 0 || unsigned(column) >= s_tile_size ||
					    (coordinate_priority && sprite_x >= best_x)) {
						continue;
					}
					unsigned const attr = m_oam[index + OAMField::ObjectAttributes];
					auto row = static_cast<unsigned>(object_y - m_oam[index + OAMField::ObjectY]);
					if (attr & TileAttribute::FlipY) {
						row = height - 1 - row;
					}
					unsigned tile = m_oam[index + OAMField::ObjectTile];
					if (tall_objects) {
						tile &= ~1u;
					}
					unsigned const tile_x = static_cast<unsigned>(column);
					auto const color = TilePixel(
					    m_color && (attr & TileAttribute::VramBank),
					    tile * s_tile_bytes,
					    (attr & TileAttribute::FlipX) ? s_tile_size - 1 - tile_x : tile_x,
					    row
					);
					if (color == 0) {
						continue;
					}
					best_x = sprite_x;
					chosen_attr = attr;
					chosen_color = color;
					if (!coordinate_priority) {
						break;
					}
				}
				/// LCDC bit 0 controls CGB background priority. Background color zero lets objects through.
				bool const covered = bg.color != 0 &&
				    (!m_color || (m_lcdc & Control::BackgroundPriority)) &&
				    ((chosen_attr & TileAttribute::Priority) || bg.priority);
				if (chosen_color != 0 && !covered) {
					pixel = m_color ?
					    m_object_palette.Color(
					        chosen_attr & TileAttribute::CgbPaletteMask,
					        chosen_color
					    ) :
					    DmgColor(
					        m_dmg_object_palettes
					            [(chosen_attr & TileAttribute::DmgObjectPalette) != 0],
					        chosen_color
					    );
				}
				m_frame[m_line * s_lcd_width + x] = pixel;
			}
			if (window_visible) {
				++*m_window_line;
			}
		}

	public:
		/** @brief Reports whether LCDC has enabled the LCD timing and renderer. */
		bool Enabled() const {
			return (m_lcdc & Control::LcdEnabled) != 0;
		}

		explicit LCD(bool color) : m_color(color) {
		}

		/** @brief Advances one dot and returns the newly asserted VBlank and STAT bits. */
		std::uint8_t Tick() {
			constexpr unsigned aligned_transfer_end = 252;
			if (!Enabled()) {
				return 0;
			}
			++m_dot;
			std::uint8_t irq = 0;
			if (m_dot == s_lcd_line_dots) {
				m_dot = 0;
				m_line = (m_line + 1) % s_lcd_lines;
				m_line_drawn = false;
				if (m_line == 0) {
					m_window_line = std::nullopt;
				}
				if (m_line == s_lcd_height) {
					irq = Interrupt::VBlank;
				}
			} else if (m_line < s_lcd_height) {
				if (m_dot == 1 && m_line == m_window_y && !m_window_line) {
					m_window_line = 0;
				}
				if (!m_line_drawn && m_dot >= aligned_transfer_end + m_scroll_x % s_tile_size) {
					DrawLine();
					m_line_drawn = true;
				}
			}
			return irq | CheckStat();
		}

		ScanMode Mode() const {
			constexpr unsigned oam_scan_dots = 80;
			if (!Enabled() || m_line_drawn) {
				return ScanMode::HBlank;
			}
			if (m_line >= s_lcd_height) {
				return ScanMode::VBlank;
			}
			return m_dot < oam_scan_dots ? ScanMode::OamScan : ScanMode::PixelTransfer;
		}

		/** @brief Views the pixel buffer owned by this LCD in row order. */
		std::span<std::uint32_t const, s_lcd_width * s_lcd_height> Pixels() const {
			return m_frame;
		}

		std::uint8_t ReadVram(unsigned offset, bool cpu) const {
			return cpu && Mode() == ScanMode::PixelTransfer ? s_unmapped_byte :
			                                                  m_vram[m_vram_bank][offset];
		}

		void WriteVram(unsigned offset, std::uint8_t value, bool cpu) {
			if (!cpu || Mode() != ScanMode::PixelTransfer) {
				m_vram[m_vram_bank][offset] = value;
			}
		}

		std::uint8_t ReadOam(unsigned offset, bool cpu) const {
			return cpu && Mode() >= ScanMode::OamScan ? s_unmapped_byte : m_oam[offset];
		}

		void WriteOam(unsigned offset, std::uint8_t value, bool cpu) {
			if (!cpu || Mode() < ScanMode::OamScan) {
				m_oam[offset] = value;
			}
		}

		std::uint8_t ReadRegister(unsigned address) const {
			constexpr unsigned single_bit_register_read_as_one = s_byte_mask & ~1u;
			switch (address) {
				case IORegister::LCDC:
					return m_lcdc;
				case IORegister::STAT:
					return Stat::UnusedStatBit | m_stat_interrupts |
					    (LineRegister() == m_line_compare ? Stat::LineMatch : 0) |
					    static_cast<std::uint8_t>(Mode());
				case IORegister::SCY:
					return m_scroll_y;
				case IORegister::SCX:
					return m_scroll_x;
				case IORegister::LY:
					return LineRegister();
				case IORegister::LYC:
					return m_line_compare;
				case IORegister::BGP:
					return m_dmg_background_palette;
				case IORegister::OBP0:
					return m_dmg_object_palettes[0];
				case IORegister::OBP1:
					return m_dmg_object_palettes[1];
				case IORegister::WY:
					return m_window_y;
				case IORegister::WX:
					return m_window_x;
				case IORegister::VBK:
					return m_color ?
					    single_bit_register_read_as_one | static_cast<unsigned>(m_vram_bank) :
					    s_unmapped_byte;
				case IORegister::BCPS:
					return m_color ? m_background_palette.ReadIndex() : s_unmapped_byte;
				case IORegister::BCPD:
					return m_color ?
					    m_background_palette.ReadData(Mode() != ScanMode::PixelTransfer) :
					    s_unmapped_byte;
				case IORegister::OCPS:
					return m_color ? m_object_palette.ReadIndex() : s_unmapped_byte;
				case IORegister::OCPD:
					return m_color ? m_object_palette.ReadData(Mode() != ScanMode::PixelTransfer) :
					                 s_unmapped_byte;
				case IORegister::OPRI:
					return m_color ? single_bit_register_read_as_one |
					        static_cast<unsigned>(m_objects_sorted_by_x) :
					                 s_unmapped_byte;
				default:
					return s_unmapped_byte;
			}
		}

		/** @brief Applies a register write and returns any STAT interrupt raised by the write. */
		std::uint8_t WriteRegister(unsigned address, std::uint8_t value) {
			if (!m_color && address >= IORegister::VBK) {
				return 0;
			}
			switch (address) {
				case IORegister::LCDC: {
					bool const was_enabled = Enabled();
					m_lcdc = value;
					if (Enabled() != was_enabled) {
						m_dot = m_line = 0;
						m_line_drawn = false;
						m_window_line = std::nullopt;
						if (!Enabled()) {
							m_frame.fill(s_blank_pixel);
						}
					}
					break;
				}
				case IORegister::STAT:
					m_stat_interrupts = value & Stat::InterruptMask;
					break;
				case IORegister::SCY:
					m_scroll_y = value;
					break;
				case IORegister::SCX:
					m_scroll_x = value;
					break;
				case IORegister::LYC:
					m_line_compare = value;
					break;
				case IORegister::BGP:
					m_dmg_background_palette = value;
					break;
				case IORegister::OBP0:
					m_dmg_object_palettes[0] = value;
					break;
				case IORegister::OBP1:
					m_dmg_object_palettes[1] = value;
					break;
				case IORegister::WY:
					m_window_y = value;
					break;
				case IORegister::WX:
					m_window_x = value;
					break;
				case IORegister::VBK:
					m_vram_bank = (value & 1) != 0;
					break;
				case IORegister::BCPS:
					m_background_palette.WriteIndex(value);
					break;
				case IORegister::BCPD:
					m_background_palette.WriteData(value, Mode() != ScanMode::PixelTransfer);
					break;
				case IORegister::OCPS:
					m_object_palette.WriteIndex(value);
					break;
				case IORegister::OCPD:
					m_object_palette.WriteData(value, Mode() != ScanMode::PixelTransfer);
					break;
				case IORegister::OPRI:
					m_objects_sorted_by_x = (value & 1) != 0;
					break;
				default:
					break;
			}
			return CheckStat();
		}
	};
} // namespace fyuu_gbc
