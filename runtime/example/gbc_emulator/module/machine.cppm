module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <utility>

#include <cstdint>

#include <array>

#include <optional>

#include <filesystem>

#include <span>
#endif

export module fyuu_gbc;
export import :format;
export import :registers;
export import :audio;
export import :cartridge;
export import :cpu;
export import :lcd;
#if defined(__cpp_lib_modules)
import std;
#endif

export namespace fyuu_gbc {
	inline constexpr std::uint64_t s_frame_nanoseconds =
	    1'000'000'000ull * s_lcd_frame_dots / 4'194'304;

	/** @brief Pressed buttons in the directions and action groups of the joypad. */
	enum class Button : std::uint8_t {
		Right = 1u << 0u,
		Left = 1u << 1u,
		Up = 1u << 2u,
		Down = 1u << 3u,
		A = 1u << 4u,
		B = 1u << 5u,
		Select = 1u << 6u,
		Start = 1u << 7u
	};

	/** @brief Views the frame's packed RGBA8 pixels in row order and unsigned stereo PCM samples. */
	struct Frame {
		std::span<std::uint32_t const, s_lcd_width * s_lcd_height> pixels;
		std::span<std::uint8_t const> samples;
	};

	/** @brief Connects the processor, cartridge and timed peripherals to the GB/GBC memory bus. */
	class Machine {
		static constexpr std::uint8_t s_boot_oam_dma_page = 0xff;
		static constexpr unsigned s_oam_dma_startup = s_oam_size + 1;
		static constexpr unsigned s_cpu_clocks_per_cycle = 4;
		static constexpr unsigned s_wram_bank_size = 0x1000;
		static constexpr unsigned s_wram_window_mask = 2 * s_wram_bank_size - 1;
		static constexpr unsigned s_wram_bank_mask = s_wram_bank_size - 1;
		static constexpr unsigned s_hram_size = 0x7f;
		static constexpr std::uint8_t s_joypad_direction_select = 0x10;
		static constexpr std::uint8_t s_joypad_action_select = 0x20;
		static constexpr std::uint8_t s_joypad_select_mask =
		    s_joypad_direction_select | s_joypad_action_select;
		static constexpr unsigned s_joypad_read_as_one = 0xc0;
		static constexpr unsigned s_audio_divider_normal = 0x1000;
		static constexpr unsigned s_audio_divider_double = 0x2000;
		static constexpr unsigned s_serial_transfer_start = 0x80;
		static constexpr unsigned s_serial_control_cgb_mask = 0x83;
		static constexpr unsigned s_serial_control_dmg_mask = 0x81;
		static constexpr unsigned s_serial_internal_clock = 1;
		static constexpr unsigned s_serial_fast_clock = 2;
		static constexpr unsigned s_serial_fast_bit_clocks = 16;
		static constexpr unsigned s_serial_normal_bit_clocks = 512;
		static constexpr unsigned s_serial_bits_per_byte = 8;
		static constexpr unsigned s_tac_read_as_one = 0xf8;
		static constexpr unsigned s_if_read_as_one = 0xe0;
		static constexpr unsigned s_key1_read_as_one = 0x7e;
		static constexpr unsigned s_key1_double_speed = 0x80;
		static constexpr unsigned s_hdma_inactive = 0x80;
		static constexpr unsigned s_hdma_hblank_mode = 0x80;
		static constexpr unsigned s_hdma_length_mask = 0x7f;
		static constexpr unsigned s_svbk_read_as_one = 0xf8;
		static constexpr unsigned s_cgb_75_write_mask = 0x70;
		static constexpr unsigned s_hdma_address_low_mask = 0xf0;
		static constexpr unsigned s_hdma_source_high_mask = 0xff00;
		static constexpr unsigned s_hdma_destination_high_bits = 0x1f;
		static constexpr unsigned s_hdma_destination_high_mask = s_hdma_destination_high_bits << 8;
		static constexpr unsigned s_hdma_vram_offset_mask = s_vram_bank_size - 1;
		static constexpr std::uint16_t s_cgb_boot_divider = 0x1ea0;
		static constexpr std::uint16_t s_dmg_boot_divider = 0xabcc;

		/** @brief Tracks the OAM DMA triggered by FF46, which copies one byte per machine cycle. */
		struct SpriteDMA {
			std::uint8_t page = s_boot_oam_dma_page;
			/// @brief An index past OAM marks completion or the initial one-cycle delay.
			std::uint8_t index = s_oam_size;
		};

		/** @brief Tracks CGB VRAM DMA, which transfers 16-byte blocks immediately or at HBlank. */
		struct VideoDMA {
			std::uint16_t source = 0;
			std::uint16_t destination = 0;
			/// @brief HDMA5 stores remaining blocks minus one, with bit 7 set when stopped.
			std::uint8_t status = s_unmapped_byte;
			unsigned stall = 0;
		};

		static constexpr std::array<unsigned, 4> s_timer_bits{9, 3, 5, 7};

		Cartridge m_cartridge;
		CPU m_cpu;
		LCD m_lcd;
		Audio m_audio;
		std::array<std::array<std::uint8_t, s_wram_bank_size>, 8> m_wram{};
		std::array<std::uint8_t, s_hram_size> m_hram{};
		SpriteDMA m_sprite_dma;
		VideoDMA m_video_dma;
		/// @brief LCD, audio and RTC use the 4.194304 MHz base clock in both CPU speed modes.
		std::uint64_t m_dots = 0;
		std::uint16_t m_divider;
		std::uint8_t m_timer_counter = 0, m_timer_modulo = 0, m_timer_control = 0;
		/// @brief TIMA reloads from TMA and requests an interrupt four CPU clocks after overflow.
		std::uint8_t m_timer_reload = 0;
		std::uint8_t m_interrupt_flags = Interrupt::VBlank, m_interrupt_enable = 0;
		std::uint8_t m_wram_bank = 1, m_joypad_select = s_joypad_select_mask, m_buttons = 0;
		std::uint8_t m_serial_data = 0, m_serial_control = 0, m_serial_transmit = 0;
		/// @brief Remaining CPU clocks for the current byte. A nonzero count sets SC bit 7.
		std::uint16_t m_serial_clocks_remaining = 0;
		std::optional<std::uint8_t> m_serial_output;
		std::array<std::uint8_t, 4> m_cgb_registers{};
		bool m_double_speed = false, m_speed_prepared = false;

		unsigned WorkBank() const {
			return m_wram_bank == 0 ? 1 : m_wram_bank;
		}

		/** @brief Combines the selected direction and action lines as active-low JOYP bits. */
		std::uint8_t Joypad() const {
			unsigned lines = 15;
			if ((m_joypad_select & s_joypad_direction_select) == 0) {
				lines &= ~m_buttons;
			}
			if ((m_joypad_select & s_joypad_action_select) == 0) {
				lines &= ~(m_buttons >> 4);
			}
			return static_cast<std::uint8_t>(s_joypad_read_as_one | m_joypad_select | lines);
		}

		/** @brief TIMA advances on a falling edge of the divider bit selected by TAC. */
		bool TimerSignal() const {
			return (m_timer_control & 4) && (m_divider & (1u << s_timer_bits[m_timer_control & 3]));
		}

		bool AudioSignal() const {
			return (m_divider &
			        (m_double_speed ? s_audio_divider_double : s_audio_divider_normal)) != 0;
		}

		void ClockTimer() {
			if (m_timer_reload == 0 && ++m_timer_counter == 0) {
				m_timer_reload = 4;
			}
		}

		/** @brief Resets DIV and clocks TIMA and the APU if their divider signals fall. */
		void ResetDivider() {
			bool const timer = TimerSignal();
			bool const audio = AudioSignal();
			m_divider = 0;
			if (timer) {
				ClockTimer();
			}
			if (audio) {
				m_audio.ClockFrameSequencer();
			}
		}

		/** @brief Decodes the serial clock period selected by SC. */
		unsigned SerialBitClocks() const {
			return m_serial_control & s_serial_fast_clock ? s_serial_fast_bit_clocks :
			                                                s_serial_normal_bit_clocks;
		}

		/** @brief Shifts the serial register at the SC clock rate, with an idle-high input line. */
		void TickSerial() {
			if (m_serial_clocks_remaining == 0 || (m_serial_control & s_serial_internal_clock) == 0) {
				return;
			}
			if ((--m_serial_clocks_remaining & (SerialBitClocks() - 1)) != 0) {
				return;
			}
			m_serial_data = static_cast<std::uint8_t>((m_serial_data << 1) | 1);
			if (m_serial_clocks_remaining == 0) {
				m_interrupt_flags |= Interrupt::Serial;
				m_serial_output = m_serial_transmit;
			}
		}

		/** @brief Copies a block into the VBK-selected VRAM bank and schedules the CPU stall. */
		void CopyVideoBlock() {
			for (unsigned offset = 0; offset < 16; ++offset) {
				auto const source = static_cast<std::uint16_t>(m_video_dma.source + offset);
				auto const destination =
				    (m_video_dma.destination + offset) & s_hdma_vram_offset_mask;
				m_lcd.WriteVram(destination, ReadMapped(source, false), false);
			}
			m_video_dma.source = static_cast<std::uint16_t>(m_video_dma.source + 16);
			m_video_dma.destination = static_cast<std::uint16_t>(
			    (m_video_dma.destination + 16) & s_hdma_vram_offset_mask
			);
			m_video_dma.stall += m_double_speed ? 16 : 8;
			m_video_dma.status = (m_video_dma.status & s_hdma_length_mask) == 0 ?
			    s_unmapped_byte : m_video_dma.status - 1;
		}

		/**
		 * @brief Advances one CPU clock and any peripherals due on the base clock.
		 * @return Whether TIMA reloaded on this clock.
		 */
		bool TickCPU(bool advance_base_clock) {
			bool const timer_reloaded = m_timer_reload != 0 && --m_timer_reload == 0;
			if (timer_reloaded) {
				m_timer_counter = m_timer_modulo;
				m_interrupt_flags |= Interrupt::Timer;
			}
			bool const timer = TimerSignal();
			bool const audio = AudioSignal();
			++m_divider;
			if (timer && !TimerSignal()) {
				ClockTimer();
			}
			if (audio && !AudioSignal()) {
				m_audio.ClockFrameSequencer();
			}
			TickSerial();
			if (!advance_base_clock) {
				return timer_reloaded;
			}
			++m_dots;
			m_cartridge.Tick();
			m_audio.Tick();
			auto const previous_mode = m_lcd.Mode();
			m_interrupt_flags |= m_lcd.Tick();
			if ((m_video_dma.status & s_hdma_inactive) == 0 &&
			    previous_mode == LCD::ScanMode::PixelTransfer &&
			    m_lcd.Mode() == LCD::ScanMode::HBlank) {
				CopyVideoBlock();
			}
			return timer_reloaded;
		}

		/**
		 * @brief Advances four CPU clocks and then steps the OAM DMA transfer.
		 * @return Whether TIMA reloaded on the last CPU clock of the cycle.
		 */
		bool MachineCycle() {
			bool timer_reloaded = false;
			for (unsigned tick = 0; tick < s_cpu_clocks_per_cycle; ++tick) {
				timer_reloaded = TickCPU(!m_double_speed || tick % 2 != 0);
			}
			if (m_sprite_dma.index == s_oam_dma_startup) {
				m_sprite_dma.index = 0;
			} else if (m_sprite_dma.index < s_oam_size) {
				auto const source =
				    static_cast<std::uint16_t>((m_sprite_dma.page << 8) | m_sprite_dma.index);
				m_lcd.WriteOam(m_sprite_dma.index, ReadMapped(source, false), false);
				++m_sprite_dma.index;
			}
			return timer_reloaded;
		}

		/** @brief Identifies CPU accesses competing with OAM DMA for the same bus. */
		bool SpriteDmaBlocks(unsigned address) const {
			if (m_sprite_dma.index >= s_oam_size ||
			    address >= MemoryAddress::HighRAM) {
				return false;
			}
			if (!m_cartridge.IsColor() ||
			    (address >= MemoryAddress::ObjectAttributeMemory && address < IORegister::JOYP)) {
				return true;
			}
			if (address >= IORegister::JOYP) {
				return false;
			}
			auto const Bus = [](unsigned value) {
				if (value < MemoryAddress::VideoRAM ||
				    (value >= MemoryAddress::CartridgeRAM && value < MemoryAddress::WorkRAM)) {
					return 0;
				}
				return value < MemoryAddress::CartridgeRAM ? 1 : 2;
			};
			return Bus(address) == Bus(unsigned(m_sprite_dma.page) << 8);
		}

		/** @brief Decodes the bus address. DMA may access LCD memory during CPU lockout. */
		std::uint8_t ReadMapped(unsigned address, bool cpu) const {
			if (address < MemoryAddress::VideoRAM) {
				return m_cartridge.ReadRom(address);
			}
			if (address < MemoryAddress::CartridgeRAM) {
				return m_lcd.ReadVram(address - MemoryAddress::VideoRAM, cpu);
			}
			if (address < MemoryAddress::WorkRAM) {
				return m_cartridge.ReadRam(address - MemoryAddress::CartridgeRAM);
			}
			if (address < MemoryAddress::ObjectAttributeMemory) {
				auto const mirrored = address & s_wram_window_mask;
				return m_wram[mirrored < s_wram_bank_size ? 0 : WorkBank()]
				             [mirrored & s_wram_bank_mask];
			}
			if (address < MemoryAddress::UnusableOAM) {
				return m_lcd.ReadOam(address - MemoryAddress::ObjectAttributeMemory, cpu);
			}
			if (address < IORegister::JOYP) {
				return m_cartridge.IsColor() ? 0 : s_unmapped_byte;
			}
			if (address >= MemoryAddress::HighRAM) {
				return address == IORegister::IE ? m_interrupt_enable :
				                                   m_hram[address - MemoryAddress::HighRAM];
			}
			if (address >= IORegister::NR10 && address <= IORegister::WaveRAMEnd) {
				return m_audio.Read(address);
			}
			bool const color = m_cartridge.IsColor();
			switch (address) {
				case IORegister::JOYP:
					return Joypad();
				case IORegister::SB:
					return m_serial_data;
				case IORegister::SC:
					return m_serial_control |
					    (m_serial_clocks_remaining != 0 ? s_serial_transfer_start : 0) |
					    (s_byte_mask ^
						 (color ? s_serial_control_cgb_mask : s_serial_control_dmg_mask));
				case IORegister::DIV:
					return static_cast<std::uint8_t>(m_divider >> 8);
				case IORegister::TIMA:
					return m_timer_counter;
				case IORegister::TMA:
					return m_timer_modulo;
				case IORegister::TAC:
					return s_tac_read_as_one | m_timer_control;
				case IORegister::IF:
					return s_if_read_as_one | m_interrupt_flags;
				case IORegister::DMA:
					return m_sprite_dma.page;
				case IORegister::KEY1:
					return color ? s_key1_read_as_one | (m_double_speed ? s_key1_double_speed : 0) |
					        static_cast<unsigned>(m_speed_prepared) :
					               s_unmapped_byte;
				case IORegister::BOOT:
					return s_unmapped_byte;
				case IORegister::HDMA5:
					return color ? m_video_dma.status : s_unmapped_byte;
				case IORegister::SVBK:
					return color ? s_svbk_read_as_one | m_wram_bank : s_unmapped_byte;
				case IORegister::CGBUndocumented72:
				case IORegister::CGBUndocumented73:
				case IORegister::CGBUndocumented74:
					return color ? m_cgb_registers[address - IORegister::CGBUndocumented72] :
					               s_unmapped_byte;
				case IORegister::CGBUndocumented75:
					return color ? (s_byte_mask ^ s_cgb_75_write_mask) | m_cgb_registers[3] :
					               s_unmapped_byte;
				case IORegister::PCM12:
					return color ? m_audio.Pcm(0) : s_unmapped_byte;
				case IORegister::PCM34:
					return color ? m_audio.Pcm(1) : s_unmapped_byte;
				default:
					return m_lcd.ReadRegister(address);
			}
		}

		/** @brief Handles CGB speed preparation, VRAM DMA and WRAM bank selection. */
		void WriteColorRegister(unsigned address, std::uint8_t value) {
			if (!m_cartridge.IsColor()) {
				return;
			}
			switch (address) {
				case IORegister::KEY1:
					m_speed_prepared = (value & 1) != 0;
					break;
				case IORegister::HDMA1:
					m_video_dma.source =
					    (m_video_dma.source & s_hdma_address_low_mask) | (value << 8);
					break;
				case IORegister::HDMA2:
					m_video_dma.source = (m_video_dma.source & s_hdma_source_high_mask) |
					    (value & s_hdma_address_low_mask);
					break;
				case IORegister::HDMA3:
					m_video_dma.destination = (m_video_dma.destination & s_hdma_address_low_mask) |
					    ((value & s_hdma_destination_high_bits) << 8);
					break;
				case IORegister::HDMA4:
					m_video_dma.destination =
					    (m_video_dma.destination & s_hdma_destination_high_mask) |
					    (value & s_hdma_address_low_mask);
					break;
				case IORegister::HDMA5: {
					bool const hblank = (value & s_hdma_hblank_mode) != 0;
					if ((m_video_dma.status & s_hdma_inactive) == 0 && !hblank) {
						m_video_dma.status |= s_hdma_inactive;
						break;
					}
					m_video_dma.status = value & s_hdma_length_mask;
					if (hblank) {
						if (m_lcd.Mode() == LCD::ScanMode::HBlank && m_lcd.Enabled()) {
							CopyVideoBlock();
						}
					} else {
						m_video_dma.status |= s_hdma_inactive;
						do {
							CopyVideoBlock();
						} while (m_video_dma.status != s_unmapped_byte);
					}
					break;
				}
				case IORegister::SVBK:
					m_wram_bank = value & 7;
					break;
				case IORegister::CGBUndocumented72:
				case IORegister::CGBUndocumented73:
				case IORegister::CGBUndocumented74:
					m_cgb_registers[address - IORegister::CGBUndocumented72] = value;
					break;
				case IORegister::CGBUndocumented75:
					m_cgb_registers[3] = value & s_cgb_75_write_mask;
					break;
			}
		}

		void WriteMapped(unsigned address, std::uint8_t value, bool timer_reloaded) {
			if (address < MemoryAddress::VideoRAM) {
				m_cartridge.WriteControl(address, value);
				return;
			}
			if (address < MemoryAddress::CartridgeRAM) {
				m_lcd.WriteVram(address - MemoryAddress::VideoRAM, value, true);
				return;
			}
			if (address < MemoryAddress::WorkRAM) {
				m_cartridge.WriteRam(address - MemoryAddress::CartridgeRAM, value);
				return;
			}
			if (address < MemoryAddress::ObjectAttributeMemory) {
				auto const mirrored = address & s_wram_window_mask;
				m_wram[mirrored < s_wram_bank_size ? 0 : WorkBank()][mirrored & s_wram_bank_mask] =
				    value;
				return;
			}
			if (address < MemoryAddress::UnusableOAM) {
				m_lcd.WriteOam(address - MemoryAddress::ObjectAttributeMemory, value, true);
				return;
			}
			if (address < IORegister::JOYP) {
				return;
			}
			if (address >= MemoryAddress::HighRAM) {
				if (address == IORegister::IE) {
					m_interrupt_enable = value;
				} else {
					m_hram[address - MemoryAddress::HighRAM] = value;
				}
				return;
			}
			if (address >= IORegister::NR10 && address <= IORegister::WaveRAMEnd) {
				m_audio.Write(address, value);
				return;
			}
			switch (address) {
				case IORegister::JOYP: {
					auto const before = Joypad();
					m_joypad_select = value & s_joypad_select_mask;
					if (before & ~Joypad() & 15) {
						m_interrupt_flags |= Interrupt::Joypad;
					}
					break;
				}
				case IORegister::SB:
					m_serial_data = value;
					break;
				case IORegister::SC: {
					auto const mask = m_cartridge.IsColor() ? s_serial_control_cgb_mask :
					                                          s_serial_control_dmg_mask;
					m_serial_control = value & (mask & ~s_serial_transfer_start);
					m_serial_clocks_remaining = static_cast<std::uint16_t>(
					    (value & s_serial_transfer_start) != 0 ?
					        s_serial_bits_per_byte * SerialBitClocks() :
					        0u
					);
					m_serial_transmit = m_serial_data;
					break;
				}
				case IORegister::DIV:
					ResetDivider();
					break;
				case IORegister::TIMA:
					if (!timer_reloaded) {
						m_timer_counter = value;
						m_timer_reload = 0;
					}
					break;
				case IORegister::TMA:
					m_timer_modulo = value;
					if (timer_reloaded) {
						m_timer_counter = value;
					}
					break;
				case IORegister::TAC: {
					bool const timer = TimerSignal();
					m_timer_control = value & 7;
					if (timer && !TimerSignal()) {
						ClockTimer();
					}
					break;
				}
				case IORegister::IF:
					m_interrupt_flags = value & Interrupt::InterruptMask;
					break;
				case IORegister::DMA:
					m_sprite_dma = {.page = value, .index = s_oam_dma_startup};
					break;
				case IORegister::KEY1:
				case IORegister::HDMA1:
				case IORegister::HDMA2:
				case IORegister::HDMA3:
				case IORegister::HDMA4:
				case IORegister::HDMA5:
				case IORegister::SVBK:
				case IORegister::CGBUndocumented72:
				case IORegister::CGBUndocumented73:
				case IORegister::CGBUndocumented74:
				case IORegister::CGBUndocumented75:
					WriteColorRegister(address, value);
					break;
				default:
					m_interrupt_flags |= m_lcd.WriteRegister(address, value);
					break;
			}
		}

		Machine(Cartridge cartridge, bool color) :
		    m_cartridge(std::move(cartridge)), m_cpu(color), m_lcd(color), m_audio(color),
		    m_divider(color ? s_cgb_boot_divider : s_dmg_boot_divider) {
		}

		explicit Machine(Cartridge cartridge) : Machine(std::move(cartridge), cartridge.IsColor()) {
		}

	public:
		explicit Machine(std::filesystem::path const& rom_path);
		Machine(Machine const&) = delete;
		Machine& operator=(Machine const&) = delete;

		/**
		 * @brief Advances one CPU machine cycle after any outstanding VRAM DMA stall.
		 * @return Whether TIMA reloaded on the last CPU clock.
		 */
		bool Idle() {
			while (m_video_dma.stall != 0) {
				--m_video_dma.stall;
				MachineCycle();
			}
			return MachineCycle();
		}

		/** @brief Samples the CPU bus at the end of the read machine cycle. */
		std::uint8_t Read(std::uint16_t address) {
			Idle();
			return SpriteDmaBlocks(address) ? s_unmapped_byte : ReadMapped(address, true);
		}

		/** @brief Applies a CPU bus write and its side effects at the end of the machine cycle. */
		void Write(std::uint16_t address, std::uint8_t value) {
			bool const timer_reloaded = Idle();
			if (address == IORegister::DMA || !SpriteDmaBlocks(address)) {
				WriteMapped(address, value, timer_reloaded);
			}
		}

		std::uint8_t PendingInterrupts() const {
			return m_interrupt_enable & m_interrupt_flags & Interrupt::InterruptMask;
		}

		void AcknowledgeInterrupt(unsigned index) {
			m_interrupt_flags &= static_cast<std::uint8_t>(~(1u << index));
		}

		/** @brief Resets DIV and switches the CPU speed when KEY1 has armed a switch. */
		bool Stop() {
			ResetDivider();
			if (!m_cartridge.IsColor() || !m_speed_prepared) {
				return false;
			}
			m_speed_prepared = false;
			m_double_speed = !m_double_speed;
			return true;
		}

		bool JoypadPressed() const {
			return m_buttons != 0;
		}

		void SetButtons(std::uint8_t buttons) {
			auto const before = Joypad();
			m_buttons = buttons;
			if (before & ~Joypad() & 15) {
				m_interrupt_flags |= Interrupt::Joypad;
			}
		}

		void Step() {
			m_cpu.Step(*this);
		}

		/** @brief Latches buttons, advances to the next frame boundary and borrows its output.
		 * @note The frame views are valid until the next advance or destruction of the machine.
		 */
		[[nodiscard]] Frame AdvanceFrame(std::uint8_t buttons) {
			SetButtons(buttons);
			m_audio.ClearSamples();
			auto const frame_end = m_dots + (s_lcd_frame_dots - m_dots % s_lcd_frame_dots);
			while (m_dots < frame_end) {
				Step();
			}
			return {.pixels = m_lcd.Pixels(), .samples = m_audio.Samples()};
		}

		std::optional<std::uint8_t> TakeSerialOutput() {
			auto const output = m_serial_output;
			m_serial_output = std::nullopt;
			return output;
		}

		/** @brief Writes dirty battery RAM and atomically replaces the save beside the ROM. */
		void SaveBattery(std::filesystem::path const& rom_path);
	};
} // namespace fyuu_gbc
