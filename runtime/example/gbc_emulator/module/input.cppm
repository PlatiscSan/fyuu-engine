module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>
#include <utility>

#include <algorithm>
#include <iterator>

#include <string>

#include <fstream>
#include <ios>

#include <cstdint>

#include <array>

#include <system_error>

#include <optional>

#include <charconv>
#include <string_view>

#include <filesystem>

#include <format>
#endif
#include <SDL3/SDL.h>
#include <boost/scope/scope_exit.hpp>
#include <yaml-cpp/yaml.h>

export module fyuu_gbc.input;
import fyuu_gbc;
#if defined(__cpp_lib_modules)
import std;
#endif

export namespace fyuu_gbc {

	/** @brief Physical keyboard keys for the joypad and emulator exit. */
	struct KeyBindings {
		SDL_Scancode up, down, left, right;
		SDL_Scancode a, b, start, select, quit;
	};

	/** @brief Presentation modes used at startup and when switching fullscreen. */
	enum class WindowMode { Windowed, FullscreenWindowed, Fullscreen };

	/** @brief Display resolution in physical pixels. */
	struct Resolution {
		int width;
		int height;
	};

	/** @brief Startup mode and optional exclusive fullscreen resolution. */
	struct DisplaySettings {
		WindowMode mode = WindowMode::Windowed;
		std::optional<Resolution> resolution;
	};

	/** @brief Display settings and keyboard bindings loaded at startup. */
	struct Configuration {
		DisplaySettings display;
		KeyBindings keys;
	};

	/** @brief Parses a positive pixel resolution in WIDTHxHEIGHT format. */
	std::optional<Resolution> ParseResolution(std::string_view text) {
		auto const separator = text.find_first_of("xX");
		if (separator == std::string_view::npos) {
			return std::nullopt;
		}
		Resolution resolution{};
		auto const* split = text.data() + separator;
		auto const [width_end, width_error] = std::from_chars(text.data(), split, resolution.width);
		auto const [height_end, height_error] =
		    std::from_chars(split + 1, text.data() + text.size(), resolution.height);
		if (width_error != std::errc{} || width_end != split || resolution.width <= 0 ||
		    height_error != std::errc{} || height_end != text.data() + text.size() ||
		    resolution.height <= 0) {
			return std::nullopt;
		}
		return resolution;
	}

} // namespace fyuu_gbc

namespace {
	using fyuu_gbc::Button;
	using fyuu_gbc::KeyBindings;

	struct DisplayModeOption {
		std::string_view name;
		fyuu_gbc::WindowMode mode;
	};
	constexpr DisplayModeOption s_display_modes[]{
	    {"windowed", fyuu_gbc::WindowMode::Windowed},
	    {"fullscreen_windowed", fyuu_gbc::WindowMode::FullscreenWindowed},
	    {"fullscreen", fyuu_gbc::WindowMode::Fullscreen}
	};

	struct Binding {
		std::string_view name;
		SDL_Scancode KeyBindings::* key;
		SDL_Scancode default_key;
		std::optional<Button> button;
	};

	constexpr auto s_bindings = std::to_array<Binding>(
	    {{"up", &KeyBindings::up, SDL_SCANCODE_UP, Button::Up},
		 {"down", &KeyBindings::down, SDL_SCANCODE_DOWN, Button::Down},
		 {"left", &KeyBindings::left, SDL_SCANCODE_LEFT, Button::Left},
		 {"right", &KeyBindings::right, SDL_SCANCODE_RIGHT, Button::Right},
		 {"a", &KeyBindings::a, SDL_SCANCODE_X, Button::A},
		 {"b", &KeyBindings::b, SDL_SCANCODE_Z, Button::B},
		 {"start", &KeyBindings::start, SDL_SCANCODE_RETURN, Button::Start},
		 {"select", &KeyBindings::select, SDL_SCANCODE_BACKSPACE, Button::Select},
		 {"quit", &KeyBindings::quit, SDL_SCANCODE_ESCAPE, std::nullopt}}
	);

	/** @brief Writes the default YAML settings without replacing an existing file. */
	std::optional<fyuu_gbc::Configuration> CreateDefaultConfig(
	    std::filesystem::path const& path,
	    std::string_view label
	) {
		fyuu_gbc::Configuration defaults{};
		YAML::Emitter yaml;
		yaml << YAML::BeginMap << YAML::Key << "display" << YAML::Value << YAML::BeginMap
		     << YAML::Key << "mode" << YAML::Value << s_display_modes[0].name.data() << YAML::Key
		     << "resolution" << YAML::Value << YAML::LowerNull << YAML::Null << YAML::EndMap
		     << YAML::Key << "keys" << YAML::Value << YAML::BeginMap;
		for (auto const& binding : s_bindings) {
			defaults.keys.*binding.key = binding.default_key;
			yaml << YAML::Key << binding.name.data() << YAML::Value
			     << SDL_GetScancodeName(binding.default_key);
		}
		yaml << YAML::EndMap << YAML::EndMap;
		if (!yaml.good()) {
			throw std::runtime_error{
			    std::format("Cannot generate configuration {} ({})", label, yaml.GetLastError())
			};
		}
		std::ofstream output(path, std::ios::noreplace);
		if (!output) {
			if (std::filesystem::exists(path)) {
				return std::nullopt;
			}
			throw std::runtime_error{std::format("Cannot create configuration {}", label)};
		}
		boost::scope::scope_exit RemoveIncomplete{[&path]() noexcept {
			std::error_code error;
			std::filesystem::remove(path, error);
		}};
		output << yaml.c_str() << '\n';
		output.close();
		if (!output) {
			throw std::runtime_error{std::format("Cannot write configuration {}", label)};
		}
		RemoveIncomplete.set_active(false);
		return defaults;
	}

	/** @brief Reads the startup mode and optional exclusive fullscreen resolution. */
	fyuu_gbc::DisplaySettings ReadDisplaySettings(YAML::Node const& display) {
		if (!display || !display.IsMap()) {
			throw std::invalid_argument{"Expected a display mapping"};
		}
		auto const mode = display["mode"];
		auto const resolution = display["resolution"];
		if (!mode || !mode.IsScalar() || display.size() != (resolution ? 2u : 1u)) {
			throw std::invalid_argument{"Expected display.mode and optional display.resolution"};
		}
		fyuu_gbc::DisplaySettings settings{};
		auto const option =
		    std::ranges::find(s_display_modes, mode.Scalar(), &DisplayModeOption::name);
		if (option == std::end(s_display_modes)) {
			throw std::invalid_argument{
			    "display.mode must be windowed, fullscreen_windowed or fullscreen"
			};
		}
		settings.mode = option->mode;
		if (resolution && !resolution.IsNull()) {
			settings.resolution = resolution.IsScalar() ?
			    fyuu_gbc::ParseResolution(resolution.Scalar()) :
			    std::nullopt;
			if (!settings.resolution) {
				throw std::invalid_argument{
				    "display.resolution must be null or a positive WIDTHxHEIGHT"
				};
			}
		}
		return settings;
	}

	/** @brief Reads the physical keyboard bindings for every emulator action. */
	KeyBindings ReadKeyBindings(YAML::Node const& bindings) {
		if (!bindings || !bindings.IsMap() || bindings.size() != s_bindings.size()) {
			throw std::invalid_argument{"Expected a keys mapping with one binding for each action"};
		}
		KeyBindings keys{};
		for (auto const& binding : s_bindings) {
			auto const value = bindings[binding.name.data()];
			if (!value || !value.IsScalar()) {
				throw std::invalid_argument{
				    std::format("Expected a key name for keys.{}", binding.name)
				};
			}
			auto const& name = value.Scalar();
			auto const scancode = name.find('\0') == std::string::npos ?
			    SDL_GetScancodeFromName(name.c_str()) :
			    SDL_SCANCODE_UNKNOWN;
			if (scancode == SDL_SCANCODE_UNKNOWN) {
				throw std::invalid_argument{
				    std::format("Unknown key '{}' for keys.{}", name, binding.name)
				};
			}
			keys.*binding.key = scancode;
		}
		return keys;
	}
} // namespace

export namespace fyuu_gbc {

	/** @brief Loads the YAML settings, creating the default file if absent. */
	Configuration LoadConfiguration(std::filesystem::path const& path) {
		auto const utf8_path = path.u8string();
		std::string_view const label{
		    reinterpret_cast<char const*>(utf8_path.data()),
		    utf8_path.size()
		};
		auto const extension = path.extension();
		if (extension != ".yaml" && extension != ".yml") {
			throw std::invalid_argument{
			    std::format("Configuration {} must use a .yaml or .yml extension", label)
			};
		}
		if (!std::filesystem::exists(path)) {
			if (auto defaults = CreateDefaultConfig(path, label)) {
				return *defaults;
			}
		}
		if (!std::filesystem::is_regular_file(path)) {
			throw std::runtime_error{std::format("Configuration {} is not a regular file", label)};
		}
		std::ifstream input(path);
		if (!input) {
			throw std::runtime_error{std::format("Cannot open configuration {}", label)};
		}
		try {
			auto const documents = YAML::LoadAll(input);
			if (documents.size() != 1 || !documents.front().IsMap() ||
			    documents.front().size() != 2) {
				throw std::invalid_argument{
				    "Expected one YAML document with display and keys mappings"
				};
			}
			auto const& config = documents.front();
			return {
			    .display = ReadDisplaySettings(config["display"]),
			    .keys = ReadKeyBindings(config["keys"])
			};
		} catch (YAML::Exception const& error) {
			throw std::invalid_argument{
			    std::format("Invalid configuration {} ({})", label, error.what())
			};
		} catch (std::invalid_argument const& error) {
			throw std::invalid_argument{
			    std::format("Invalid configuration {} ({})", label, error.what())
			};
		}
	}

	/** @brief Maps the current keyboard state to the joypad, excluding a consumed host key. */
	std::uint8_t ReadButtons(KeyBindings const& keys, SDL_Scancode consumed_key) {
		auto const* pressed = SDL_GetKeyboardState(nullptr);
		std::uint8_t buttons = 0;
		for (auto const& binding : s_bindings) {
			auto const key = keys.*binding.key;
			if (binding.button && key != consumed_key && pressed[key]) {
				buttons |= std::to_underlying(*binding.button);
			}
		}
		return buttons;
	}

	/** @brief Formats the active keyboard bindings for the Help panel. */
	std::string FormatKeyBindings(KeyBindings const& keys) {
		std::string message;
		for (auto const& binding : s_bindings) {
			std::format_to(
			    std::back_inserter(message),
			    "{}{}  —  {}\n",
			    static_cast<char>(SDL_toupper(binding.name.front())),
			    binding.name.substr(1),
			    SDL_GetScancodeName(keys.*binding.key)
			);
		}
		return message;
	}

} // namespace fyuu_gbc
