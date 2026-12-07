module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <cstdint>

#include <set>
#include <vector>

#include <algorithm>

#include <string>

#include <initializer_list>

#include <variant>

#include <string_view>

#include <span>
#endif

module fyuu_engine:script_shader;
#if defined(__cpp_lib_modules)
import std;
#endif
import :script_values;

namespace {
	using fyuu_engine::Value;
	using Fields = std::vector<fyuu_engine::ScriptTableEntry>;
	using List = std::vector<Value>;

	/** @brief Orders UTF-8 text by unsigned byte values, independently of locale. */
	struct ByteLess {
		bool operator()(std::string_view left, std::string_view right) const noexcept {
			return std::lexicographical_compare(
			    left.begin(),
			    left.end(),
			    right.begin(),
			    right.end(),
			    [](char a, char b) {
				    return static_cast<unsigned char>(a) < static_cast<unsigned char>(b);
			    }
			);
		}
	};

	/** @brief Validates UTF-8 without accepting NUL, overlong sequences or surrogate code points. */
	bool IsText(std::string_view text) noexcept {
		for (std::size_t index = 0; index < text.size();) {
			auto const first = static_cast<unsigned char>(text[index++]);
			if (first == 0) {
				return false;
			}
			if (first < 0x80u) {
				continue;
			}

			unsigned remaining = 0;
			std::uint32_t code = 0;
			std::uint32_t minimum = 0;

			if (first >= 0xc2u && first <= 0xdfu) {
				remaining = 1;
				code = first & 0x1fu;
				minimum = 0x80u;
			} else if (first >= 0xe0u && first <= 0xefu) {
				remaining = 2;
				code = first & 0x0fu;
				minimum = 0x800u;
			} else if (first >= 0xf0u && first <= 0xf4u) {
				remaining = 3;
				code = first & 0x07u;
				minimum = 0x10000u;
			} else {
				return false;
			}

			if (remaining > text.size() - index) {
				return false;
			}
			for (unsigned part = 0; part < remaining; ++part) {
				auto const byte = static_cast<unsigned char>(text[index++]);
				if ((byte & 0xc0u) != 0x80u) {
					return false;
				}
				code = (code << 6u) | (byte & 0x3fu);
			}
			if (code < minimum || code > 0x10ffffu || (code >= 0xd800u && code <= 0xdfffu)) {
				return false;
			}
		}
		return true;
	}

	/** @brief Checks the ASCII identifier grammar used by modules and entries. */
	bool IsIdentifier(std::string_view text) noexcept {
		if (text.empty()) {
			return false;
		}
		for (std::size_t index = 0; index < text.size(); ++index) {
			char const c = text[index];
			if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' ||
			      (index != 0 && c >= '0' && c <= '9'))) {
				return false;
			}
		}
		return true;
	}

	/** @brief Checks canonical virtual paths; only a search directory may be empty. */
	bool IsPath(std::string_view path, bool directory = false) noexcept {
		if (path.empty()) {
			return directory;
		}
		if (!IsText(path) || path.front() == '/' || path.back() == '/' ||
		    path.find('\\') != path.npos || path.find(':') != path.npos) {
			return false;
		}

		std::size_t begin = 0;
		while (begin < path.size()) {
			auto const end = path.find('/', begin);
			auto const part =
			    path.substr(begin, end == path.npos ? path.size() - begin : end - begin);
			if (part.empty() || part == "." || part == "..") {
				return false;
			}
			if (end == path.npos) {
				break;
			}
			begin = end + 1;
		}
		return true;
	}

	/** @brief Borrows an exact string alternative and validates its textual encoding. */
	std::string_view ReadText(Value const& value, std::string_view field, bool nonempty = false) {
		auto const* text = value.GetIf<std::string>();
		if (!text || !IsText(*text) || (nonempty && text->empty())) {
			throw std::invalid_argument{
			    std::string{field} + " requires " + (nonempty ? "nonempty " : "") +
			    "UTF-8 text without NUL"
			};
		}
		return *text;
	}

	/** @brief Rejects duplicate, non-string and unsupported record keys before reading payloads. */
	std::span<fyuu_engine::ScriptTableEntry const> ReadRecord(
	    Value const& value,
	    std::initializer_list<std::string_view> allowed,
	    bool arbitrary_keys = false
	) {
		auto const* fields = value.GetIf<Fields>();
		if (!fields) {
			throw std::invalid_argument{"Shader records require string-keyed table entries"};
		}

		std::set<std::string_view, ByteLess> keys;
		for (auto const& field : *fields) {
			auto const* key = std::get_if<std::string>(&field.key);
			if (!key || !IsText(*key) || !keys.insert(*key).second ||
			    (!arbitrary_keys &&
			     std::find(allowed.begin(), allowed.end(), *key) == allowed.end())) {
				throw std::invalid_argument{
				    "Shader record contains a non-string, duplicate or unsupported field"
				};
			}
		}
		return *fields;
	}

	/** @brief Finds a validated field while preserving the distinction between omission and nil. */
	Value const* FindField(
	    std::span<fyuu_engine::ScriptTableEntry const> fields,
	    std::string_view name,
	    bool required = false
	) {
		for (auto const& field : fields) {
			if (*std::get_if<std::string>(&field.key) == name) {
				return &field.value;
			}
		}
		if (required) {
			throw std::invalid_argument{"Missing shader field: " + std::string{name}};
		}
		return nullptr;
	}

	/** @brief One validated source module of the shader resource. */
	struct ShaderModule {
		std::string_view name;   ///< Unique ASCII module name.
		std::string_view path;   ///< Unique canonical virtual source path.
		std::string_view source; ///< Nonempty Slang source text.
	};

	/** @brief One validated stage selection of the shader resource. */
	struct ShaderEntryPoint {
		std::size_t module;     ///< Index in the module list.
		std::string_view name;  ///< Exact unqualified entry identifier.
		std::string_view stage; ///< Script-facing stage spelling.
	};

	/** @brief Owns validated resource fields while borrowing caller text. */
	struct ShaderResource {
		std::vector<ShaderModule> modules;           ///< Module order preserved.
		std::vector<ShaderEntryPoint> entry_points;  ///< Entry order preserved.
		Fields macros;                               ///< Object-like macro records.
		Fields includes;                             ///< Virtual include file records.
		List include_paths;                          ///< Ordered include directories.
		std::string_view matrix_layout{"row_major"}; ///< Declared matrix orientation.
	};

	/** @brief Validates the shader resource records without compiling any shader. */
	ShaderResource ParseResource(
	    std::span<Value const> sources,
	    std::span<Value const> entry_points,
	    Value const* options
	) {
		if (sources.empty() || entry_points.empty()) {
			throw std::invalid_argument{"sources and entry_points require nonempty lists"};
		}

		ShaderResource result;
		std::set<std::string_view, ByteLess> module_names;
		std::set<std::string_view, ByteLess> source_paths;

		for (auto const& value : sources) {
			auto const fields = ReadRecord(value, {"name", "path", "source"});
			auto const name = ReadText(*FindField(fields, "name", true), "source.name", true);
			auto const path = ReadText(*FindField(fields, "path", true), "source.path", true);
			auto const source =
			    ReadText(*FindField(fields, "source", true), "source.source", true);

			if (!IsIdentifier(name) || !module_names.insert(name).second || !IsPath(path) ||
			    !source_paths.insert(path).second) {
				throw std::invalid_argument{
				    "Module names and canonical virtual source paths must be unique"
				};
			}
			result.modules.push_back({name, path, source});
		}

		std::set<std::string_view, ByteLess> stages;
		for (auto const& value : entry_points) {
			auto const fields = ReadRecord(value, {"module", "name", "stage"});
			auto const module = ReadText(*FindField(fields, "module", true), "entry.module", true);
			auto const name = ReadText(*FindField(fields, "name", true), "entry.name", true);
			auto const stage = ReadText(*FindField(fields, "stage", true), "entry.stage", true);

			auto const source = std::find_if(
			    result.modules.begin(),
			    result.modules.end(),
			    [module](ShaderModule const& candidate) {
				    return candidate.name == module;
			    }
			);

			bool const known_stage = stage == "vertex" || stage == "fragment" ||
			    stage == "compute" || stage == "task" || stage == "mesh";

			if (source == result.modules.end() || !IsIdentifier(name) || !known_stage ||
			    !stages.insert(stage).second) {
				throw std::invalid_argument{
				    "Entry module, name or stage is invalid, or its stage is repeated"
				};
			}

			result.entry_points.push_back(
			    {static_cast<std::size_t>(source - result.modules.begin()), name, stage}
			);
		}

		bool const vertex = stages.contains("vertex");
		bool const mesh = stages.contains("mesh");
		bool const compute = stages.contains("compute");

		if ((compute && stages.size() != 1) || (vertex && mesh) ||
		    (stages.contains("task") && !mesh) || (!compute && !vertex && !mesh)) {
			throw std::invalid_argument{"Unsupported shader entry-stage combination"};
		}

		result.include_paths.push_back(Value{std::string{}});
		if (!options) {
			return result;
		}

		auto const fields =
		    ReadRecord(*options, {"macros", "includes", "include_paths", "matrix_layout"});

		if (auto const* macros = FindField(fields, "macros")) {
			for (auto const& field : ReadRecord(*macros, {}, true)) {
				auto const& name = *std::get_if<std::string>(&field.key);
				auto const replacement = ReadText(field.value, "macro replacement");

				bool const reserved = name.starts_with("__") || name.starts_with("SLANG_") ||
				    name.starts_with("_SLANG_") ||
				    (name.size() >= 2 && name[0] == '_' && name[1] >= 'A' && name[1] <= 'Z');

				if (!IsIdentifier(name) || reserved ||
				    replacement.find_first_of("\r\n") != replacement.npos) {
					throw std::invalid_argument{
					    "Macros require non-reserved object identifiers and single-line text"
					};
				}
				result.macros.push_back(field);
			}
		}

		if (auto const* includes = FindField(fields, "includes")) {
			for (auto const& field : ReadRecord(*includes, {}, true)) {
				auto const& path = *std::get_if<std::string>(&field.key);
				ReadText(field.value, "include source");
				if (!IsPath(path) || !source_paths.insert(path).second) {
					throw std::invalid_argument{
					    "Include paths must be canonical and disjoint from all other files"
					};
				}
				result.includes.push_back(field);
			}
		}

		if (auto const* directories = FindField(fields, "include_paths")) {
			auto const* list = directories->GetIf<List>();
			if (!list) {
				throw std::invalid_argument{"include_paths requires an explicit list of strings"};
			}

			result.include_paths.clear();
			for (auto const& item : *list) {
				auto const directory = ReadText(item, "include search directory");
				if (!IsPath(directory, true)) {
					throw std::invalid_argument{"Invalid virtual include search directory"};
				}
				result.include_paths.push_back(Value{std::string{directory}});
			}
		}

		if (auto const* value = FindField(fields, "matrix_layout")) {
			auto const mode = ReadText(*value, "matrix_layout");
			if (mode != "row_major" && mode != "column_major") {
				throw std::invalid_argument{"matrix_layout must be row_major or column_major"};
			}
			result.matrix_layout = mode;
		}

		return result;
	}
} // namespace

namespace fyuu_engine::scripting {
	/** @brief Validates a shader resource definition without compiling or reflecting it.
	 * @param sources Nonempty module records, borrowed until this function returns.
	 * @param entry_points Nonempty stage-marked entry records in resource order.
	 * @param options Optional macros, virtual includes, search paths and matrix layout.
	 * @return Owned resource records containing modules, entries and normalized options.
	 * @throws std::invalid_argument If a record or stage combination is invalid.
	 * @note Slang compilation, linking, reflection and pipeline ABI checks belong to RHI.
	 */
	Value PrepareShader(
	    std::span<Value const> sources,
	    std::span<Value const> entry_points,
	    Value const* options
	) {
		auto const resource = ParseResource(sources, entry_points, options);

		List modules;
		modules.reserve(resource.modules.size());
		for (auto const& module : resource.modules) {
			modules.push_back(Value{Fields{
			    {"name", {std::string{module.name}}},
			    {"path", {std::string{module.path}}},
			    {"source", {std::string{module.source}}}
			}});
		}

		List entries;
		entries.reserve(resource.entry_points.size());
		for (auto const& entry : resource.entry_points) {
			entries.push_back(Value{Fields{
			    {"module", {std::string{resource.modules[entry.module].name}}},
			    {"name", {std::string{entry.name}}},
			    {"stage", {std::string{entry.stage}}}
			}});
		}

		return {Fields{
		    {"modules", {std::move(modules)}},
		    {"entry_points", {std::move(entries)}},
		    {"options",
		     {Fields{
		         {"macros", {resource.macros}},
		         {"includes", {resource.includes}},
		         {"include_paths", {resource.include_paths}},
		         {"matrix_layout", {std::string{resource.matrix_layout}}}
		     }}}
		}};
	}
} // namespace fyuu_engine::scripting
