module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>
#include <utility>

#include <iterator>

#include <string>

#include <fstream>
#include <ios>

#include <cstdint>

#include <array>

#include <system_error>

#include <optional>

#include <string_view>

#include <filesystem>

#include <format>
#endif
#include <SDL3/SDL.h>
#include <boost/scope/scope_exit.hpp>
#include <nlohmann/json.hpp>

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

} // namespace fyuu_gbc

namespace {
	using fyuu_gbc::Button;
	using fyuu_gbc::KeyBindings;
	using Json = nlohmann::ordered_json;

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

	/** @brief Saves defaults to a new file and returns the bindings when creation succeeds. */
	std::optional<KeyBindings> CreateDefaultConfig(
	    std::filesystem::path const& path,
	    std::string_view label
	) {
		KeyBindings defaults{};
		auto config = Json::object();
		for (auto const& binding : s_bindings) {
			defaults.*binding.key = binding.default_key;
			config[binding.name] = SDL_GetScancodeName(binding.default_key);
		}
		auto const contents = config.dump(2) + '\n';
		std::ofstream output(path, std::ios::noreplace);
		if (!output) {
			if (std::filesystem::exists(path)) {
				return std::nullopt;
			}
			throw std::runtime_error{std::format("Cannot create key config {}", label)};
		}
		boost::scope::scope_exit RemoveIncomplete{[&path]() noexcept {
			std::error_code error;
			std::filesystem::remove(path, error);
		}};
		output << contents;
		output.close();
		if (!output) {
			throw std::runtime_error{std::format("Cannot write key config {}", label)};
		}
		RemoveIncomplete.set_active(false);
		return defaults;
	}
} // namespace

export namespace fyuu_gbc {

	/** @brief Loads the selected key config, creating it with default bindings if absent. */
	KeyBindings LoadKeyBindings(std::filesystem::path const& path) {
		auto const utf8_path = path.u8string();
		std::string_view const label{
		    reinterpret_cast<char const*>(utf8_path.data()),
		    utf8_path.size()
		};
		if (!std::filesystem::exists(path)) {
			if (auto defaults = CreateDefaultConfig(path, label)) {
				return *defaults;
			}
		}
		if (!std::filesystem::is_regular_file(path)) {
			throw std::runtime_error{std::format("Key config {} is not a regular file", label)};
		}
		std::ifstream input(path);
		if (!input) {
			throw std::runtime_error{std::format("Cannot open key config {}", label)};
		}
		Json config;
		try {
			config = Json::parse(input);
		} catch (Json::exception const& error) {
			throw std::invalid_argument{
			    std::format("Invalid key config {} ({})", label, error.what())
			};
		}
		if (!config.is_object()) {
			throw std::invalid_argument{std::format("Key config {} must be a JSON object", label)};
		}

		KeyBindings keys{};
		for (auto const& binding : s_bindings) {
			auto const name = binding.name;
			auto const entry = config.find(name);
			if (entry == config.end() || !entry->is_string()) {
				throw std::invalid_argument{
				    std::format("Key config {} requires a string for '{}'", label, name)
				};
			}
			auto const& value = entry->get_ref<std::string const&>();
			auto const scancode = value.find('\0') == std::string::npos ?
			    SDL_GetScancodeFromName(value.c_str()) :
			    SDL_SCANCODE_UNKNOWN;
			if (scancode == SDL_SCANCODE_UNKNOWN) {
				throw std::invalid_argument{
				    std::format("Unknown key '{}' for '{}' in {}", value, name, label)
				};
			}
			keys.*binding.key = scancode;
		}
		if (config.size() != s_bindings.size()) {
			throw std::invalid_argument{
			    std::format("Key config {} contains an unknown action", label)
			};
		}
		return keys;
	}

	/** @brief Maps the current keyboard state to the joypad's pressed-button mask. */
	std::uint8_t ReadButtons(KeyBindings const& keys) {
		auto const* pressed = SDL_GetKeyboardState(nullptr);
		std::uint8_t buttons = 0;
		for (auto const& binding : s_bindings) {
			if (binding.button && pressed[keys.*binding.key]) {
				buttons |= std::to_underlying(*binding.button);
			}
		}
		return buttons;
	}

	/** @brief Shows the active keyboard bindings in a modal dialog owned by the emulator window. */
	bool ShowKeyBindings(SDL_Window* window, KeyBindings const& keys) {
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
		return SDL_ShowSimpleMessageBox(
		    SDL_MESSAGEBOX_INFORMATION,
		    "Key Bindings",
		    message.c_str(),
		    window
		);
	}

} // namespace fyuu_gbc
