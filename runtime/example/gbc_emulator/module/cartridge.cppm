module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <fstream>
#include <ios>

#include <cstdint>

#include <array>

#include <filesystem>

#include <span>
#endif

export module fyuu_gbc:cartridge;
import :registers;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_gbc {
	enum class CartridgeKind : std::uint8_t {
		ROM = 0x00,
		MBC1 = 0x01,
		MBC1RAM = 0x02,
		MBC1BatteryRAM = 0x03,
		MBC2 = 0x05,
		MBC2BatteryRAM = 0x06,
		ROMAndRAM = 0x08,
		ROMAndBatteryRAM = 0x09,
		MBC3TimerBattery = 0x0f,
		MBC3TimerBatteryRAM = 0x10,
		MBC3 = 0x11,
		MBC3RAM = 0x12,
		MBC3BatteryRAM = 0x13,
		MBC5 = 0x19,
		MBC5RAM = 0x1a,
		MBC5BatteryRAM = 0x1b,
		MBC5Rumble = 0x1c,
		MBC5RumbleRAM = 0x1d,
		MBC5RumbleBatteryRAM = 0x1e
	};

	/** @brief Holds ROM data and the metadata needed to construct a cartridge. */
	struct CartridgeImage {
		std::vector<std::uint8_t> rom;
		std::size_t ram_size;
		CartridgeKind type;
		bool multicart;
	};
} // namespace fyuu_gbc

namespace {
	/** @brief Loads an image, validates it, and extracts its cartridge metadata. */
	fyuu_gbc::CartridgeImage LoadROM(std::filesystem::path const& path) {
		using fyuu_gbc::CartridgeKind;
		constexpr std::streamoff header_end = 0x150;
		constexpr std::size_t header_checksum_start = 0x134;
		constexpr std::size_t header_checksum_address = 0x14d;
		constexpr std::streamoff maximum = 8 * 1024 * 1024;
		constexpr unsigned rom_bank_size = 0x4000;
		constexpr unsigned logo_offset = 0x104;
		constexpr unsigned multicart_header_offset = 0x40000;
		constexpr unsigned multicart_rom_size = 0x100000;
		constexpr unsigned controller_type_offset = 0x147;
		constexpr unsigned rom_size_offset = 0x148;
		constexpr unsigned ram_size_offset = 0x149;
		constexpr unsigned ram_bank_size = 0x2000;
		constexpr std::size_t minimum_rom_size = 2 * rom_bank_size;
		constexpr std::size_t ram_2_kib = 0x800;
		constexpr std::size_t ram_8_kib = ram_bank_size;
		constexpr std::size_t ram_32_kib = 0x8000;
		constexpr std::size_t ram_64_kib = 0x10000;
		constexpr std::size_t ram_128_kib = 0x20000;
		constexpr std::array<std::size_t, 6>
		    ram_sizes{0, ram_2_kib, ram_8_kib, ram_32_kib, ram_128_kib, ram_64_kib};
		std::ifstream input{path, std::ios::binary | std::ios::ate};
		if (!input) {
			throw std::runtime_error{"Cannot open the cartridge image"};
		}
		std::streamoff const size = input.tellg();
		if (size < header_end || size > maximum) {
			throw std::invalid_argument{"Cartridge image size is outside the supported range"};
		}
		std::vector<std::uint8_t> rom(static_cast<std::size_t>(size));
		input.seekg(0);
		if (!input.read(reinterpret_cast<char*>(rom.data()), size)) {
			throw std::runtime_error{"Cannot read the cartridge image"};
		}
		std::uint8_t checksum = 0;
		for (
		    std::size_t offset = header_checksum_start; offset < header_checksum_address; ++offset
		) {
			checksum = static_cast<std::uint8_t>(checksum - rom[offset] - 1);
		}
		if (checksum != rom[header_checksum_address]) {
			throw std::invalid_argument{"Cartridge header checksum does not match"};
		}
		if (rom.size() < minimum_rom_size || rom[rom_size_offset] > 8 ||
		    rom.size() != (minimum_rom_size << rom[rom_size_offset])) {
			throw std::invalid_argument{"Cartridge length does not match a supported ROM size"};
		}
		if (rom[ram_size_offset] >= ram_sizes.size()) {
			throw std::invalid_argument{"Unsupported cartridge RAM size"};
		}
		auto const type = static_cast<CartridgeKind>(rom[controller_type_offset]);
		auto ram_size = ram_sizes[rom[ram_size_offset]];
		bool multicart = false;
		switch (type) {
			case CartridgeKind::ROM:
			case CartridgeKind::ROMAndRAM:
			case CartridgeKind::ROMAndBatteryRAM:
				break;
			case CartridgeKind::MBC1:
			case CartridgeKind::MBC1RAM:
			case CartridgeKind::MBC1BatteryRAM:
				if (rom.size() == multicart_rom_size) {
					multicart = std::ranges::equal(
					    std::span{rom}.subspan(logo_offset, 48),
					    std::span{rom}.subspan(multicart_header_offset + logo_offset, 48)
					);
				}
				break;
			case CartridgeKind::MBC2:
			case CartridgeKind::MBC2BatteryRAM:
				ram_size = 512;
				break;
			case CartridgeKind::MBC3TimerBattery:
			case CartridgeKind::MBC3TimerBatteryRAM:
			case CartridgeKind::MBC3:
			case CartridgeKind::MBC3RAM:
			case CartridgeKind::MBC3BatteryRAM:
				break;
			case CartridgeKind::MBC5:
			case CartridgeKind::MBC5RAM:
			case CartridgeKind::MBC5BatteryRAM:
			case CartridgeKind::MBC5Rumble:
			case CartridgeKind::MBC5RumbleRAM:
			case CartridgeKind::MBC5RumbleBatteryRAM:
				break;
			default:
				throw std::invalid_argument{"Unsupported cartridge controller"};
		}
		return fyuu_gbc::CartridgeImage{std::move(rom), ram_size, type, multicart};
	}
} // namespace

namespace fyuu_gbc {
	/** @brief Owns cartridge contents, bank selectors and the MBC3 clock. */
	class Cartridge {
	private:
		enum class Controller { None, Mbc1, Mbc2, Mbc3, Mbc5 };

		static constexpr unsigned s_rom_bank_size = 0x4000;
		static constexpr unsigned s_ram_bank_size = 0x2000;
		static constexpr unsigned s_ram_enable_end = 0x2000;
		static constexpr unsigned s_ram_bank_select_end = 0x6000;
		static constexpr unsigned s_mbc2_bank_select_address_bit = 0x100;
		static constexpr unsigned s_mbc2_ram_read_as_one = 0xf0;
		static constexpr unsigned s_mbc5_rom_bank_low_end = 0x3000;
		static constexpr unsigned s_mbc5_rom_bank_high_bit = 0x100;
		static constexpr unsigned s_rtc_day_high_bit = 0x100;
		static constexpr unsigned s_rtc_halt_bit = 0x40;
		static constexpr unsigned s_rtc_carry_bit = 0x80;
		static constexpr std::uint8_t s_rtc_latch_uninitialized = 0xff;
		static constexpr std::uint8_t s_initial_ram_byte = 0xff;

		/** @brief Stores the MBC3 clock registers and the clock's halt and carry flags. */
		struct Clock {
			std::uint8_t seconds = 0, minutes = 0, hours = 0;
			std::uint16_t days = 0;
			bool halted = false, carry = false;
		};

		static constexpr unsigned s_color_flag_offset = 0x143;
		static constexpr unsigned s_controller_type_offset = 0x147;
		static constexpr unsigned s_color_flag = 0x80;

		std::vector<std::uint8_t> m_rom;
		std::vector<std::uint8_t> m_ram;
		bool m_multicart;
		bool m_ram_enabled;
		/// @brief MBC1 mode selects how the high bank bits affect the lower ROM and RAM windows.
		bool m_second_mode;
		bool m_dirty;
		std::uint16_t m_rom_bank = 1;
		std::uint8_t m_ram_bank = 0, m_latch = s_rtc_latch_uninitialized;
		std::uint32_t m_clock_dots = 0;
		Clock m_clock, m_latched_clock;

		CartridgeKind CartridgeType() const {
			return static_cast<CartridgeKind>(m_rom[s_controller_type_offset]);
		}

		Controller ControllerType() const {
			switch (CartridgeType()) {
				case CartridgeKind::ROM:
				case CartridgeKind::ROMAndRAM:
				case CartridgeKind::ROMAndBatteryRAM:
					return Controller::None;
				case CartridgeKind::MBC1:
				case CartridgeKind::MBC1RAM:
				case CartridgeKind::MBC1BatteryRAM:
					return Controller::Mbc1;
				case CartridgeKind::MBC2:
				case CartridgeKind::MBC2BatteryRAM:
					return Controller::Mbc2;
				case CartridgeKind::MBC3TimerBattery:
				case CartridgeKind::MBC3TimerBatteryRAM:
				case CartridgeKind::MBC3:
				case CartridgeKind::MBC3RAM:
				case CartridgeKind::MBC3BatteryRAM:
					return Controller::Mbc3;
				case CartridgeKind::MBC5:
				case CartridgeKind::MBC5RAM:
				case CartridgeKind::MBC5BatteryRAM:
				case CartridgeKind::MBC5Rumble:
				case CartridgeKind::MBC5RumbleRAM:
				case CartridgeKind::MBC5RumbleBatteryRAM:
					return Controller::Mbc5;
				default:
					throw std::logic_error{"Unsupported cartridge controller"};
			}
		}

		bool HasBattery() const {
			auto const type = CartridgeType();
			return type == CartridgeKind::ROMAndBatteryRAM ||
			    type == CartridgeKind::MBC1BatteryRAM || type == CartridgeKind::MBC2BatteryRAM ||
			    type == CartridgeKind::MBC3TimerBattery ||
			    type == CartridgeKind::MBC3TimerBatteryRAM ||
			    type == CartridgeKind::MBC3BatteryRAM || type == CartridgeKind::MBC5BatteryRAM ||
			    type == CartridgeKind::MBC5RumbleBatteryRAM;
		}

		bool HasClock() const {
			auto const type = CartridgeType();
			return type == CartridgeKind::MBC3TimerBattery ||
			    type == CartridgeKind::MBC3TimerBatteryRAM;
		}

		bool HasRumble() const {
			auto const type = CartridgeType();
			return type == CartridgeKind::MBC5Rumble || type == CartridgeKind::MBC5RumbleRAM ||
			    type == CartridgeKind::MBC5RumbleBatteryRAM;
		}

		/** @brief Resolves 4000–7FFF. MBC1 remaps a zero low-bank selection to one. */
		unsigned UpperBank() const {
			if (ControllerType() == Controller::Mbc1) {
				auto const shift = m_multicart ? 4u : 5u;
				auto const low = m_rom_bank & ((1u << shift) - 1u);
				return (unsigned(m_ram_bank) << shift) | (low == 0 ? 1u : low);
			}
			return m_rom_bank;
		}

		/** @brief Maps A000–BFFF to the selected bank and physical RAM capacity. */
		std::size_t RamOffset(unsigned offset) const {
			unsigned bank = 0;
			if ((ControllerType() == Controller::Mbc1 && m_second_mode) ||
			    ControllerType() == Controller::Mbc3 || ControllerType() == Controller::Mbc5) {
				bank = m_ram_bank;
			}
			return (std::size_t(bank) * s_ram_bank_size + offset) % m_ram.size();
		}

		std::uint8_t ReadClock() const {
			switch (m_ram_bank) {
				case 8:
					return m_latched_clock.seconds;
				case 9:
					return m_latched_clock.minutes;
				case 10:
					return m_latched_clock.hours;
				case 11:
					return static_cast<std::uint8_t>(m_latched_clock.days);
				case 12:
					return static_cast<std::uint8_t>(
					    (m_latched_clock.days >> 8) |
					    (m_latched_clock.halted ? s_rtc_halt_bit : 0) |
					    (m_latched_clock.carry ? s_rtc_carry_bit : 0)
					);
				default:
					return s_unmapped_byte;
			}
		}

		void WriteClock(std::uint8_t value) {
			switch (m_ram_bank) {
				case 8:
					m_clock.seconds = value & 63;
					break;
				case 9:
					m_clock.minutes = value & 63;
					break;
				case 10:
					m_clock.hours = value & 31;
					break;
				case 11:
					m_clock.days = (m_clock.days & s_rtc_day_high_bit) | value;
					break;
				case 12:
					m_clock.days = (m_clock.days & s_byte_mask) | ((value & 1) << 8);
					m_clock.halted = (value & s_rtc_halt_bit) != 0;
					m_clock.carry = (value & s_rtc_carry_bit) != 0;
					break;
				default:
					break;
			}
		}

	private:
		/** @brief Initializes cartridge storage from validated ROM metadata. */
		explicit Cartridge(CartridgeImage&& image) :
		    m_rom(std::move(image.rom)), m_ram(image.ram_size, s_initial_ram_byte),
		    m_multicart(image.multicart),
		    m_ram_enabled(
		        image.type == CartridgeKind::ROM || image.type == CartridgeKind::ROMAndRAM ||
		        image.type == CartridgeKind::ROMAndBatteryRAM
		    ),
		    m_second_mode(false), m_dirty(false) {
		}

	public:
		/** @brief Loads, validates, and initializes a cartridge from a ROM path. */
		explicit Cartridge(std::filesystem::path const& rom_path) : Cartridge(LoadROM(rom_path)) {
		}

		bool IsColor() const {
			return (m_rom[s_color_flag_offset] & s_color_flag) != 0;
		}
		bool HasBatteryRam() const {
			return HasBattery() && !m_ram.empty();
		}
		bool Dirty() const {
			return m_dirty;
		}
		void MarkSaved() {
			m_dirty = false;
		}
		std::span<std::uint8_t const> Ram() const {
			return m_ram;
		}

		/** @brief Restores exactly the physical RAM layout of this cartridge. */
		void RestoreRam(std::span<std::uint8_t const> bytes) {
			if (bytes.size() != m_ram.size()) {
				throw std::invalid_argument{"Cartridge save has the wrong RAM size"};
			}
			std::ranges::copy(bytes, m_ram.begin());
			m_dirty = false;
		}

		std::uint8_t ReadRom(unsigned address) const {
			unsigned bank = 0;
			if (address >= s_rom_bank_size) {
				bank = UpperBank();
			} else if (ControllerType() == Controller::Mbc1 && m_second_mode) {
				bank = unsigned(m_ram_bank) << (m_multicart ? 4 : 5);
			}
			auto const bank_count = m_rom.size() / s_rom_bank_size;
			return m_rom[(bank % bank_count) * s_rom_bank_size + (address & (s_rom_bank_size - 1))];
		}

		/** @brief Decodes a write in 0000–7FFF according to the cartridge's controller. */
		void WriteControl(unsigned address, std::uint8_t value) {
			switch (ControllerType()) {
				case Controller::None:
					break;
				case Controller::Mbc1:
					if (address < s_ram_enable_end) {
						m_ram_enabled = (value & 15) == 10;
					} else if (address < s_rom_bank_size) {
						m_rom_bank = value & 31;
					} else if (address < s_ram_bank_select_end) {
						m_ram_bank = value & 3;
					} else {
						m_second_mode = (value & 1) != 0;
					}
					break;
				case Controller::Mbc2:
					if (address < s_rom_bank_size) {
						if (address & s_mbc2_bank_select_address_bit) {
							m_rom_bank = value & 15;
							if (m_rom_bank == 0) {
								m_rom_bank = 1;
							}
						} else {
							m_ram_enabled = (value & 15) == 10;
						}
					}
					break;
				case Controller::Mbc3:
					if (address < s_ram_enable_end) {
						m_ram_enabled = (value & 15) == 10;
					} else if (address < s_rom_bank_size) {
						m_rom_bank = value & 127;
						if (m_rom_bank == 0) {
							m_rom_bank = 1;
						}
					} else if (address < s_ram_bank_select_end) {
						m_ram_bank = value;
					} else {
						if (m_latch == 0 && value == 1) {
							m_latched_clock = m_clock;
						}
						m_latch = value;
					}
					break;
				case Controller::Mbc5:
					if (address < s_ram_enable_end) {
						m_ram_enabled = (value & 15) == 10;
					} else if (address < s_mbc5_rom_bank_low_end) {
						m_rom_bank = (m_rom_bank & s_mbc5_rom_bank_high_bit) | value;
					} else if (address < s_rom_bank_size) {
						m_rom_bank = (m_rom_bank & s_byte_mask) | ((value & 1) << 8);
					} else if (address < s_ram_bank_select_end) {
						m_ram_bank = value & (HasRumble() ? 7 : 15);
					}
					break;
			}
		}

		/** @brief Reads enabled cartridge RAM or the latched MBC3 clock register. */
		std::uint8_t ReadRam(unsigned offset) const {
			if (!m_ram_enabled) {
				return s_unmapped_byte;
			}
			if (ControllerType() == Controller::Mbc3 && m_ram_bank > 3) {
				return HasClock() ? ReadClock() : s_unmapped_byte;
			}
			if (m_ram.empty()) {
				return s_unmapped_byte;
			}
			auto const value = m_ram[RamOffset(offset)];
			return ControllerType() == Controller::Mbc2 ? value | s_mbc2_ram_read_as_one : value;
		}

		/** @brief Updates the selected RAM bank. Each MBC2 RAM cell stores four bits. */
		void WriteRam(unsigned offset, std::uint8_t value) {
			if (!m_ram_enabled) {
				return;
			}
			if (ControllerType() == Controller::Mbc3 && m_ram_bank > 3) {
				if (HasClock()) {
					WriteClock(value);
				}
				return;
			}
			if (m_ram.empty()) {
				return;
			}
			if (ControllerType() == Controller::Mbc2) {
				value |= s_mbc2_ram_read_as_one;
			}
			auto& byte = m_ram[RamOffset(offset)];
			m_dirty |= value != byte;
			byte = value;
		}

		/** @brief Advances the real-time counter at the base oscillator frequency. */
		void Tick() {
			if (!HasClock() || m_clock.halted || ++m_clock_dots != 4'194'304) {
				return;
			}
			m_clock_dots = 0;
			if (++m_clock.seconds < 60) {
				return;
			}
			m_clock.seconds = 0;
			if (++m_clock.minutes < 60) {
				return;
			}
			m_clock.minutes = 0;
			if (++m_clock.hours < 24) {
				return;
			}
			m_clock.hours = 0;
			if (++m_clock.days == 512) {
				m_clock.days = 0;
				m_clock.carry = true;
			}
		}
	};
} // namespace fyuu_gbc
