module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>

#include <vector>

#include <string>

#include <fstream>
#include <ios>

#include <cstdint>

#include <random>

#include <system_error>

#include <filesystem>
#endif
#include <boost/scope/scope_exit.hpp>

module fyuu_gbc;
import :cartridge;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace {
	/** @brief Names a battery save beside its ROM without replacing the ROM extension. */
	std::filesystem::path BatterySavePath(std::filesystem::path const& rom_path) {
		auto save_path = rom_path;
		save_path += ".sav";
		return save_path;
	}

	/** @brief Restores the battery RAM if a save already exists beside the cartridge. */
	void RestoreBattery(fyuu_gbc::Cartridge& cartridge, std::filesystem::path const& path) {
		if (!std::filesystem::exists(path)) {
			return;
		}
		std::ifstream input{path, std::ios::binary | std::ios::ate};
		if (!input) {
			throw std::runtime_error{"Cannot open cartridge save"};
		}
		auto const size = static_cast<std::streamoff>(cartridge.Ram().size());
		if (input.tellg() != size) {
			throw std::invalid_argument{"Cartridge save has the wrong RAM size"};
		}
		std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
		input.seekg(0);
		if (!input.read(reinterpret_cast<char*>(bytes.data()), size)) {
			throw std::runtime_error{"Cannot load cartridge save"};
		}
		cartridge.RestoreRam(bytes);
	}

	/** @brief Reads the ROM and restores battery RAM from its adjacent save. */
	fyuu_gbc::Cartridge LoadCartridge(std::filesystem::path const& rom_path) {
		fyuu_gbc::Cartridge cartridge(rom_path);
		if (cartridge.HasBatteryRam()) {
			RestoreBattery(cartridge, BatterySavePath(rom_path));
		}
		return cartridge;
	}
} // namespace

namespace fyuu_gbc {
	Machine::Machine(std::filesystem::path const& rom_path) : Machine(LoadCartridge(rom_path)) {
	}

	void Machine::SaveBattery(std::filesystem::path const& rom_path) {
		if (!m_cartridge.HasBatteryRam() || !m_cartridge.Dirty()) {
			return;
		}
		auto const save_path = BatterySavePath(rom_path);
		auto temporary = save_path;
		std::random_device Random;
		temporary += ".tmp-" + std::to_string(Random()) + "-" + std::to_string(Random());
		boost::scope::scope_exit RemoveTemporary{[&temporary]() noexcept {
			std::error_code error;
			std::filesystem::remove(temporary, error);
		}};
		auto const ram = m_cartridge.Ram();
		std::ofstream output{temporary, std::ios::binary};
		if (!output.write(
		        reinterpret_cast<char const*>(ram.data()),
		        static_cast<std::streamsize>(ram.size())
		    )) {
			throw std::runtime_error{"Cannot write cartridge save"};
		}
		output.close();
		if (!output) {
			throw std::runtime_error{"Cannot complete cartridge save"};
		}
		std::filesystem::rename(temporary, save_path);
		RemoveTemporary.set_active(false);
		m_cartridge.MarkSaved();
	}
} // namespace fyuu_gbc
