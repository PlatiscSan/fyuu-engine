module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <stdexcept>
#include <utility>

#include <map>
#include <vector>

#include <algorithm>
#include <functional>

#include <string>

#include <cmath>
#include <limits>

#include <cstdint>
#include <initializer_list>

#include <array>
#include <unordered_set>

#include <optional>
#include <variant>

#include <string_view>

#include <span>

#include <bit>
#endif

#include <nlohmann/json.hpp>

module fyuu_engine:script_model;
#if defined(__cpp_lib_modules)
import std;
#endif
import :script_values;

namespace {
	using Json = nlohmann::json;
	using Record = std::vector<fyuu_engine::ScriptTableEntry>;
	using Values = std::vector<fyuu_engine::Value>;
	using RawMetadata = std::map<std::string, std::string_view, std::less<>>;

	static_assert(
	    sizeof(float) == 4 && std::numeric_limits<float>::is_iec559 &&
	    std::numeric_limits<float>::digits == 24
	);

	constexpr unsigned s_attribute_role = 1;
	constexpr unsigned s_index_role = 2;
	constexpr unsigned s_sparse_index_role = 4;
	constexpr unsigned s_sparse_value_role = 8;
	constexpr unsigned s_image_role = 16;
	constexpr double s_unit_tolerance = 1e-4;

	/** @brief Reports malformed or unsupported input at its original JSON Pointer. */
	[[noreturn]] void ModelError(std::string_view pointer, std::string_view reason) {
		throw std::invalid_argument{
		    "fyuu.model.Decode " + std::string{pointer.empty() ? "/" : pointer} + ": " +
		    std::string{reason}
		};
	}

	/** @brief Appends one escaped JSON Pointer token. */
	std::string Pointer(std::string_view parent, std::string_view token) {
		std::string result{parent};
		result += '/';
		for (char character : token) {
			if (character == '~') {
				result += "~0";
			} else if (character == '/') {
				result += "~1";
			} else {
				result += character;
			}
		}
		return result;
	}

	/** @brief Addresses an original zero-based JSON array element. */
	std::string ElementPointer(std::string_view parent, std::size_t index) {
		return Pointer(parent, std::to_string(index));
	}

	/** @brief Checks offset addition before indexing input bytes. */
	std::size_t AddSize(std::size_t left, std::size_t right, std::string_view pointer) {
		if (right > std::numeric_limits<std::size_t>::max() - left) {
			throw std::length_error{
			    "fyuu.model.Decode " + std::string{pointer} + ": size addition overflow"
			};
		}
		return left + right;
	}

	/** @brief Checks stream products against host addressing and Value limits. */
	std::size_t MultiplySize(std::size_t left, std::size_t right, std::string_view pointer) {
		if (left != 0 && right > std::numeric_limits<std::size_t>::max() / left) {
			throw std::length_error{
			    "fyuu.model.Decode " + std::string{pointer} + ": size multiplication overflow"
			};
		}
		auto const result = left * right;
		if (!std::in_range<std::int64_t>(result)) {
			throw std::length_error{
			    "fyuu.model.Decode " + std::string{pointer} +
			    ": size exceeds the Value integer range"
			};
		}
		return result;
	}

	/** @brief Rejects malformed UTF-8, overlong encodings and surrogate code points. */
	void RequireUtf8(std::string_view text, std::string_view pointer) {
		for (std::size_t index = 0; index < text.size();) {
			auto const first = static_cast<unsigned char>(text[index++]);
			if (first < 0x80) {
				continue;
			}

			std::uint32_t codepoint = 0;
			std::uint32_t minimum = 0;
			std::size_t continuation = 0;

			if (first >= 0xc2 && first <= 0xdf) {
				codepoint = first & 0x1f;
				minimum = 0x80;
				continuation = 1;
			} else if (first >= 0xe0 && first <= 0xef) {
				codepoint = first & 0x0f;
				minimum = 0x800;
				continuation = 2;
			} else if (first >= 0xf0 && first <= 0xf4) {
				codepoint = first & 0x07;
				minimum = 0x10000;
				continuation = 3;
			} else {
				ModelError(pointer, "invalid UTF-8 leading byte");
			}

			if (continuation > text.size() - index) {
				ModelError(pointer, "truncated UTF-8 sequence");
			}

			for (std::size_t next = 0; next < continuation; ++next) {
				auto const byte = static_cast<unsigned char>(text[index++]);
				if ((byte & 0xc0) != 0x80) {
					ModelError(pointer, "invalid UTF-8 continuation byte");
				}
				codepoint = (codepoint << 6) | (byte & 0x3f);
			}

			if (codepoint < minimum || codepoint > 0x10ffff ||
			    (codepoint >= 0xd800 && codepoint <= 0xdfff)) {
				ModelError(pointer, "invalid UTF-8 scalar value");
			}
		}
	}

	/** @brief Retrieves a required property without inserting a missing field. */
	Json const& Required(Json const& object, std::string_view key, std::string_view pointer) {
		auto const found = object.find(std::string{key});
		if (found == object.end()) {
			ModelError(Pointer(pointer, key), "required property is missing");
		}
		return *found;
	}

	/** @brief Requires an actual JSON string without coercion. */
	std::string const& Text(Json const& value, std::string_view pointer) {
		if (!value.is_string()) {
			ModelError(pointer, "expected a string");
		}
		return value.get_ref<std::string const&>();
	}

	/** @brief Reads an integral JSON number within host and Value ranges. */
	std::size_t Unsigned(Json const& value, std::string_view pointer) {
		std::uint64_t result = 0;

		if (value.is_number_unsigned()) {
			result = value.get<std::uint64_t>();
		} else if (value.is_number_integer()) {
			auto const integer = value.get<std::int64_t>();
			if (integer < 0) {
				ModelError(pointer, "expected a nonnegative integer");
			}
			result = static_cast<std::uint64_t>(integer);
		} else if (value.is_number_float()) {
			auto const number = value.get<double>();
			if (!std::isfinite(number) || number < 0 || std::trunc(number) != number ||
			    number >= 0x1p63) {
				ModelError(pointer, "expected a representable nonnegative integer");
			}
			result = static_cast<std::uint64_t>(number);
		} else {
			ModelError(pointer, "expected a nonnegative integer");
		}

		if (!std::in_range<std::size_t>(result) || !std::in_range<std::int64_t>(result)) {
			ModelError(pointer, "integer exceeds the host or Value range");
		}
		return static_cast<std::size_t>(result);
	}

	/** @brief Reads a finite JSON number without accepting strings or booleans. */
	double Number(Json const& value, std::string_view pointer) {
		if (!value.is_number()) {
			ModelError(pointer, "expected a finite number");
		}
		auto const result = value.get<double>();
		if (!std::isfinite(result)) {
			ModelError(pointer, "nonfinite number");
		}
		return result;
	}

	/** @brief Reads an optional integer without treating explicit null as absent. */
	std::size_t OptionalUnsigned(
	    Json const& object,
	    std::string_view key,
	    std::size_t fallback,
	    std::string_view pointer
	) {
		auto const found = object.find(std::string{key});
		return found == object.end() ? fallback : Unsigned(*found, Pointer(pointer, key));
	}

	/** @brief Validates an optional numeric property and its schema range. */
	double OptionalNumber(
	    Json const& object,
	    std::string_view key,
	    double fallback,
	    std::string_view pointer,
	    double minimum = -std::numeric_limits<double>::max(),
	    double maximum = std::numeric_limits<double>::max()
	) {
		auto const found = object.find(std::string{key});
		auto const result =
		    found == object.end() ? fallback : Number(*found, Pointer(pointer, key));

		if (result < minimum || result > maximum) {
			ModelError(Pointer(pointer, key), "number is outside the allowed range");
		}
		return result;
	}

	/** @brief Reads JSON booleans without accepting numeric flags. */
	bool OptionalBool(
	    Json const& object,
	    std::string_view key,
	    bool fallback,
	    std::string_view pointer
	) {
		auto const found = object.find(std::string{key});
		if (found == object.end()) {
			return fallback;
		}
		if (!found->is_boolean()) {
			ModelError(Pointer(pointer, key), "expected a boolean");
		}
		return found->get<bool>();
	}

	/** @brief Resolves one zero-based reference without inventing a target. */
	std::size_t Reference(Json const& value, std::size_t count, std::string_view pointer) {
		auto const index = Unsigned(value, pointer);
		if (index >= count) {
			ModelError(pointer, "object reference is out of range");
		}
		return index;
	}

	/** @brief Returns an absent root list as empty and rejects explicit wrong types. */
	Json const& List(Json const& root, std::string_view key) {
		static Json const s_empty_array = Json::array();
		auto const found = root.find(std::string{key});
		if (found == root.end()) {
			return s_empty_array;
		}
		if (!found->is_array()) {
			ModelError(Pointer("", key), "expected an array");
		}
		return *found;
	}

	/** @brief Reads a fixed-size vector of finite numeric components. */
	std::vector<double> Numbers(Json const& value, std::size_t count, std::string_view pointer) {
		if (!value.is_array() || value.size() != count) {
			ModelError(pointer, "numeric array has the wrong length");
		}

		std::vector<double> result;
		result.reserve(count);
		for (std::size_t index = 0; index < count; ++index) {
			result.push_back(Number(value[index], ElementPointer(pointer, index)));
		}
		return result;
	}

	/** @brief Supplies only defaults explicitly defined by the model contract. */
	std::vector<double> OptionalNumbers(
	    Json const& object,
	    std::string_view key,
	    std::initializer_list<double> fallback,
	    std::string_view pointer
	) {
		auto const found = object.find(std::string{key});
		if (found == object.end()) {
			return std::vector<double>(fallback.begin(), fallback.end());
		}
		return Numbers(*found, fallback.size(), Pointer(pointer, key));
	}

	/** @brief Converts mathematical components to the explicit Value array. */
	fyuu_engine::Value NumericArray(std::span<double const> numbers) {
		Values result;
		result.reserve(numbers.size());
		for (double number : numbers) {
			result.push_back({number});
		}
		return {std::move(result)};
	}

	/** @brief Holds lexical state for exact metadata spans without another JSON tree. */
	struct RawFrame {
		std::string pointer;                  ///< Source JSON Pointer.
		std::size_t start;                    ///< Opening byte of this value.
		std::size_t index;                    ///< Next source array index.
		bool object;                          ///< Whether this frame represents an object.
		bool needs_comma;                     ///< Whether a preceding member was consumed.
		bool capture;                         ///< Whether its complete source text is retained.
		std::unordered_set<std::string> keys; ///< Duplicate-key validation for this object.
	};

	/** @brief Locates a quoted token in JSON already validated by nlohmann. */
	std::size_t JsonStringEnd(std::string_view text, std::size_t start) {
		auto offset = start + 1;
		while (offset < text.size()) {
			if (text[offset] == '\\') {
				offset += 2;
			} else if (text[offset++] == '"') {
				return offset;
			}
		}
		ModelError("/", "unterminated JSON string");
	}

	/** @brief Preserves exact metadata spelling and rejects duplicate object keys.
	 * @note Syntax is validated by nlohmann first. An explicit stack avoids adding
	 * a separate recursion limit to arbitrary extras data.
	 */
	RawMetadata IndexRawMetadata(std::string_view text) {
		RawMetadata result;
		std::vector<RawFrame> frames;
		std::size_t offset = 0;

		auto SkipWhitespace = [&] {
			while (
			    offset < text.size() &&
			    (text[offset] == ' ' || text[offset] == '\t' || text[offset] == '\r' ||
				 text[offset] == '\n')
			) {
				++offset;
			}
		};

		auto BeginValue = [&](std::string_view pointer, bool capture) {
			SkipWhitespace();
			if (offset >= text.size()) {
				ModelError(pointer, "missing JSON value");
			}

			auto const start = offset;
			if (text[offset] == '{' || text[offset] == '[') {
				bool const object = text[offset++] == '{';
				frames.push_back({std::string{pointer}, start, 0, object, false, capture, {}});
				return;
			}

			if (text[offset] == '"') {
				offset = JsonStringEnd(text, offset);
			} else {
				while (
				    offset < text.size() && text[offset] != ',' && text[offset] != ']' &&
				    text[offset] != '}' && text[offset] != ' ' && text[offset] != '\t' &&
				    text[offset] != '\r' && text[offset] != '\n'
				) {
					++offset;
				}
			}

			if (capture) {
				result.emplace(std::string{pointer}, text.substr(start, offset - start));
			}
		};

		BeginValue("", false);

		while (!frames.empty()) {
			SkipWhitespace();
			if (offset >= text.size()) {
				ModelError(frames.back().pointer, "unterminated JSON container");
			}

			auto& frame = frames.back();
			if (text[offset] == (frame.object ? '}' : ']')) {
				++offset;
				if (frame.capture) {
					result.emplace(frame.pointer, text.substr(frame.start, offset - frame.start));
				}
				frames.pop_back();
				continue;
			}

			if (frame.needs_comma) {
				if (text[offset] != ',') {
					ModelError(frame.pointer, "missing JSON member separator");
				}
				++offset;
				SkipWhitespace();
			}

			std::string token;
			bool capture = false;

			if (frame.object) {
				if (offset >= text.size() || text[offset] != '"') {
					ModelError(frame.pointer, "invalid JSON property name");
				}
				auto const end = JsonStringEnd(text, offset);
				token = Json::parse(text.begin() + offset, text.begin() + end).get<std::string>();

				if (!frame.keys.insert(token).second) {
					ModelError(Pointer(frame.pointer, token), "duplicate JSON object key");
				}

				offset = end;
				SkipWhitespace();
				if (offset >= text.size() || text[offset] != ':') {
					ModelError(frame.pointer, "missing JSON property separator");
				}
				++offset;
				capture = token == "extras" || token == "name";
			} else {
				token = std::to_string(frame.index++);
			}

			auto const pointer = Pointer(frame.pointer, token);
			frame.needs_comma = true;
			BeginValue(pointer, capture);
		}
		return result;
	}

	/** @brief Copies an explicitly supplied metadata value from its original span. */
	void RetainMetadata(Record& metadata, RawMetadata const& raw, std::string_view pointer) {
		auto const found = raw.find(pointer);
		if (found == raw.end()) {
			ModelError(pointer, "source metadata span is missing");
		}
		metadata.push_back({std::string{pointer}, {std::string{found->second}}});
	}

	/** @brief Validates one supported schema object and retains its own extras.
	 * @note Extras contents are arbitrary JSON data, not glTF schema objects.
	 * Unknown properties and all nonempty extensions are rejected explicitly.
	 */
	void CheckObject(
	    Json const& object,
	    std::string_view pointer,
	    std::initializer_list<std::string_view> properties,
	    RawMetadata const& raw,
	    Record& metadata
	) {
		if (!object.is_object()) {
			ModelError(pointer, "expected an object");
		}

		for (auto const& entry : object.items()) {
			if (entry.key() == "extras") {
				RetainMetadata(metadata, raw, Pointer(pointer, "extras"));
			} else if (entry.key() == "extensions") {
				if (!entry.value().is_object() || !entry.value().empty()) {
					ModelError(
					    Pointer(pointer, "extensions"),
					    "nonempty or invalid extensions are unsupported"
					);
				}
			} else if (
			    std::find(properties.begin(), properties.end(), std::string_view{entry.key()}) ==
			    properties.end()
			) {
				ModelError(Pointer(pointer, entry.key()), "unsupported glTF property");
			}
		}

		if (object.contains("name")) {
			Text(object.at("name"), Pointer(pointer, "name"));
		}
	}

	/** @brief Copies a supplied object name without adding an empty default. */
	void CopyName(Json const& object, Record& result) {
		if (object.contains("name")) {
			result.push_back({"name", {object.at("name").get<std::string>()}});
		}
	}

	/** @brief Reads little-endian integers without unaligned host loads. */
	std::uint32_t LittleUnsigned(std::string_view bytes, std::size_t offset, std::size_t width) {
		std::uint32_t result = 0;
		for (std::size_t index = 0; index < width; ++index) {
			result |= std::uint32_t{static_cast<unsigned char>(bytes[offset + index])}
			    << (8 * index);
		}
		return result;
	}

	/** @brief Appends a canonical little-endian 32-bit word. */
	void AppendWord(std::string& bytes, std::uint32_t word) {
		for (unsigned shift = 0; shift < 32; shift += 8) {
			bytes += static_cast<char>((word >> shift) & 0xff);
		}
	}

	/** @brief Encodes a finite binary32 component independently of host endianness. */
	void AppendFloat(std::string& bytes, double number, std::string_view pointer) {
		if (!std::isfinite(number) || std::abs(number) > std::numeric_limits<float>::max()) {
			ModelError(pointer, "component is not a finite representable float32");
		}
		AppendWord(bytes, std::bit_cast<std::uint32_t>(static_cast<float>(number)));
	}

	/** @brief Borrows container chunks only until Decode returns. */
	struct ModelChunks {
		std::string_view json;               ///< Complete JSON chunk or JSON input.
		std::optional<std::string_view> bin; ///< Optional GLB binary chunk.
	};

	/** @brief Validates GLB 2 framing and rejects unknown or repeated chunks. */
	ModelChunks ReadChunks(std::string_view bytes, std::string_view format) {
		if (bytes.empty()) {
			ModelError("/", "encoded model bytes are empty");
		}
		if (format == "gltf2") {
			return {bytes, std::nullopt};
		}
		if (format != "glb2") {
			ModelError("/format", "format must be exactly gltf2 or glb2");
		}

		if (bytes.size() < 20 || LittleUnsigned(bytes, 0, 4) != 0x46546c67 ||
		    LittleUnsigned(bytes, 4, 4) != 2 || LittleUnsigned(bytes, 8, 4) != bytes.size()) {
			ModelError("/", "invalid GLB magic, version or total length");
		}

		ModelChunks result{};
		std::size_t offset = 12;

		while (offset < bytes.size()) {
			if (bytes.size() - offset < 8) {
				ModelError("/", "truncated GLB chunk header");
			}

			auto const length = LittleUnsigned(bytes, offset, 4);
			auto const type = LittleUnsigned(bytes, offset + 4, 4);
			offset += 8;

			if (length % 4 != 0 || length > bytes.size() - offset) {
				ModelError("/", "unaligned or truncated GLB chunk");
			}

			auto const chunk = bytes.substr(offset, length);
			if (type == 0x4e4f534a && result.json.empty() && offset == 20 && !chunk.empty()) {
				result.json = chunk;
			} else if (type == 0x004e4942 && !result.json.empty() && !result.bin) {
				result.bin = chunk;
			} else {
				ModelError("/", "unknown, repeated or incorrectly ordered GLB chunk");
			}
			offset += length;
		}

		if (result.json.empty()) {
			ModelError("/", "GLB JSON chunk is missing");
		}
		return result;
	}

	/** @brief Decodes one hexadecimal URI digit. */
	int HexDigit(char value) noexcept {
		if (value >= '0' && value <= '9') {
			return value - '0';
		}
		if (value >= 'a' && value <= 'f') {
			return value - 'a' + 10;
		}
		if (value >= 'A' && value <= 'F') {
			return value - 'A' + 10;
		}
		return -1;
	}

	/** @brief Checks relative-file constraints before and after URI percent decoding. */
	void RequireRelativePath(std::string_view path, std::string_view pointer) {
		RequireUtf8(path, pointer);

		if (path.empty() || path.front() == '/' || path.find('\0') != std::string_view::npos ||
		    path.find('\\') != std::string_view::npos || path.find(':') != std::string_view::npos) {
			ModelError(
			    pointer,
			    "external URI must be a nonempty UTF-8 relative path "
			    "without NUL, backslash or colon"
			);
		}

		for (unsigned char character : path) {
			if (character < 0x20 || character == 0x7f) {
				ModelError(pointer, "external path contains a control character");
			}
		}
	}

	/** @brief Decodes only the relative URI path exactly once.
	 * @note Encoded # and ? become literal filename characters and are not reparsed.
	 * Dot and parent components remain for the caller's group-relative resolution.
	 */
	std::string ExternalPath(std::string_view uri, std::string_view pointer) {
		RequireRelativePath(uri, pointer);

		if (uri.find_first_of("?#") != std::string_view::npos ||
		    uri.find(' ') != std::string_view::npos) {
			ModelError(pointer, "external URI contains a query, fragment or unescaped space");
		}

		std::string result;
		result.reserve(uri.size());

		for (std::size_t index = 0; index < uri.size(); ++index) {
			if (uri[index] == '%') {
				if (uri.size() - index < 3 || HexDigit(uri[index + 1]) < 0 ||
				    HexDigit(uri[index + 2]) < 0) {
					ModelError(pointer, "invalid percent escape in external URI");
				}

				result +=
				    static_cast<char>((HexDigit(uri[index + 1]) << 4) | HexDigit(uri[index + 2]));
				index += 2;
			} else {
				result += uri[index];
			}
		}

		RequireRelativePath(result, pointer);
		return result;
	}

	/** @brief Recognizes the standard base64 alphabet without whitespace or URL variants. */
	int Base64Digit(char value) noexcept {
		if (value >= 'A' && value <= 'Z') {
			return value - 'A';
		}
		if (value >= 'a' && value <= 'z') {
			return value - 'a' + 26;
		}
		if (value >= '0' && value <= '9') {
			return value - '0' + 52;
		}
		if (value == '+') {
			return 62;
		}
		if (value == '/') {
			return 63;
		}
		return -1;
	}

	/** @brief Owns one dependency's decoded bytes and optional embedded MIME. */
	struct UriBytes {
		std::string bytes; ///< Owned bytes supplied by base64 or the synchronous reader.
		std::string mime;  ///< Data URI MIME; empty for an external file.
	};

	/** @brief Decodes a complete supported data URI or synchronously reads a relative file.
	 * @note Reader exceptions keep a nested original cause and a message containing
	 * the decoded file reference. The callback is never retained.
	 */
	UriBytes ReadUri(
	    std::string_view uri,
	    std::string_view pointer,
	    std::function<std::string(std::string_view)> const& ReadExternalFile
	) {
		if (!uri.starts_with("data:")) {
			auto const path = ExternalPath(uri, pointer);
			try {
				return {ReadExternalFile(path), {}};
			} catch (std::exception const& error) {
				std::throw_with_nested(
				    std::runtime_error{
				        "fyuu.model.Decode " + std::string{pointer} + ": external file '" + path +
				        "': " + error.what()
				    }
				);
			} catch (...) {
				std::throw_with_nested(
				    std::runtime_error{
				        "fyuu.model.Decode " + std::string{pointer} + ": external file '" + path +
				        "' reader raised a nonstandard exception"
				    }
				);
			}
		}

		auto const comma = uri.find(',');
		if (comma == std::string_view::npos || comma < 12 ||
		    uri.substr(comma - 7, 7) != ";base64") {
			ModelError(
			    pointer,
			    "data URI requires a supported MIME and base64 "
			    "without additional parameters"
			);
		}

		auto const mime = uri.substr(5, comma - 12);
		if (mime != "application/octet-stream" && mime != "application/gltf-buffer" &&
		    mime != "image/png" && mime != "image/jpeg") {
			ModelError(pointer, "unsupported data URI MIME or extra parameter");
		}

		auto const encoded = uri.substr(comma + 1);
		if (encoded.size() % 4 != 0) {
			ModelError(pointer, "base64 data is incomplete");
		}

		std::string bytes;
		bytes.reserve(MultiplySize(encoded.size() / 4, 3, pointer));

		for (std::size_t offset = 0; offset < encoded.size(); offset += 4) {
			auto const a = Base64Digit(encoded[offset]);
			auto const b = Base64Digit(encoded[offset + 1]);
			bool const pad_c = encoded[offset + 2] == '=';
			bool const pad_d = encoded[offset + 3] == '=';
			auto const c = pad_c ? 0 : Base64Digit(encoded[offset + 2]);
			auto const d = pad_d ? 0 : Base64Digit(encoded[offset + 3]);

			if (a < 0 || b < 0 || c < 0 || d < 0 || (pad_c && !pad_d) ||
			    ((pad_c || pad_d) && offset + 4 != encoded.size()) || (pad_c && (b & 15) != 0) ||
			    (!pad_c && pad_d && (c & 3) != 0)) {
				ModelError(pointer, "invalid or noncanonical base64 data");
			}

			bytes += static_cast<char>((a << 2) | (b >> 4));
			if (!pad_c) {
				bytes += static_cast<char>(((b & 15) << 4) | (c >> 2));
			}
			if (!pad_d) {
				bytes += static_cast<char>(((c & 3) << 6) | d);
			}
		}

		return {std::move(bytes), std::string{mime}};
	}

	/** @brief Holds one temporary source buffer without copying GLB-owned input bytes. */
	struct BufferData {
		std::variant<std::string, std::string_view> storage; ///< Owned dependency or borrowed BIN.
		std::size_t byte_length;                             ///< Declared accessible byte length.

		/** @brief Restricts all reads to the declared buffer length. */
		std::string_view Bytes() const {
			return std::visit(
			           [](auto const& bytes) -> std::string_view {
				           return bytes;
			           },
			           storage
			)
			    .substr(0, byte_length);
		}
	};

	/** @brief Stores validated buffer layout and cross-use validation state. */
	struct BufferViewData {
		std::size_t buffer;                  ///< Referenced source buffer.
		std::size_t offset;                  ///< Byte offset within that buffer.
		std::size_t length;                  ///< Accessible view length.
		std::optional<std::size_t> stride;   ///< Explicit vertex byte stride.
		std::optional<std::size_t> target;   ///< Optional glTF target hint.
		unsigned roles = 0;                  ///< Validated source-content roles.
		std::size_t attribute_accessors = 0; ///< Distinct vertex accessors sharing this view.
	};

	/** @brief Describes a validated accessor without retaining an unpacked buffer copy. */
	struct AccessorData {
		std::optional<std::size_t> view;         ///< Optional base buffer view.
		std::size_t offset = 0;                  ///< Offset inside the base view.
		std::size_t count = 0;                   ///< Positive element count.
		int component_type = 0;                  ///< glTF component enum.
		std::size_t component_size = 0;          ///< Component width in bytes.
		std::size_t rows = 0;                    ///< Components per matrix column or vector.
		std::size_t columns = 0;                 ///< One for scalar/vector accessors.
		std::size_t column_stride = 0;           ///< Matrix column stride including alignment.
		std::size_t element_size = 0;            ///< Packed element stride including padding.
		std::size_t element_span = 0;            ///< Bytes through the last actual component.
		std::size_t stride = 0;                  ///< Effective base element stride.
		bool normalized = false;                 ///< Integer normalization flag.
		std::optional<std::size_t> sparse_view;  ///< Sparse replacement values view.
		std::size_t sparse_offset = 0;           ///< Offset of packed sparse values.
		std::vector<std::size_t> sparse_indices; ///< Strictly increasing replacement indices.
		std::vector<double> minimum;             ///< Optional bounds in component representation.
		std::vector<double> maximum;             ///< Optional bounds in component representation.
		unsigned roles = 0;                      ///< Vertex/index use validation.
	};

	/** @brief Owns only per-decode layout, dependency storage and output metadata. */
	struct MaterialResults;
	struct NodeResults;
	enum class TextureKind;
	struct ModelInput {
		Json const& root;                    ///< Parsed source borrowed during Decode.
		RawMetadata const& raw_metadata;     ///< Exact metadata spans borrowed during Decode.
		Record metadata;                     ///< Independently owned returned metadata.
		std::vector<BufferData> buffers;     ///< Temporary source buffers.
		std::vector<BufferViewData> views;   ///< Validated source views.
		std::vector<AccessorData> accessors; ///< Validated accessor descriptors.
		std::string_view ViewBytes(std::size_t index) const;
		void MarkView(std::size_t index, unsigned role, std::string_view pointer);
		void LoadBuffers(
		    ModelChunks const& chunks,
		    std::string_view format,
		    std::function<std::string(std::string_view)> const& ReadExternalFile
		);
		void LoadViews();
		std::string_view BaseElement(AccessorData const& accessor, std::size_t index) const;
		std::string_view AccessorElement(AccessorData const& accessor, std::size_t index) const;
		void LoadSparse(AccessorData& accessor, Json const& sparse, std::string_view pointer);
		void ValidateAccessorContents(AccessorData const& accessor, std::string_view pointer) const;
		void LoadAccessors();
		void RequireAccessorUsage(
		    std::size_t accessor_index,
		    unsigned role,
		    std::string_view pointer
		);
		[[nodiscard]] Values LoadSamplers();
		[[nodiscard]] Values LoadImages(
		    std::function<std::string(std::string_view)> const& ReadExternalFile
		);
		[[nodiscard]] Values LoadTextures();
		[[nodiscard]] Record TextureInfo(
		    Json const& object,
		    std::string_view pointer,
		    TextureKind kind
		);
		[[nodiscard]] MaterialResults LoadMaterials();
		[[nodiscard]] Record DecodeGeometry(Json const& primitive, std::string_view pointer);
		[[nodiscard]] Values LoadMeshes(MaterialResults const& materials);
		[[nodiscard]] NodeResults LoadNodes();
		[[nodiscard]] Values LoadScenes(NodeResults const& nodes);
		void ValidateRoot();
		[[nodiscard]] Record LoadAsset();
	};

	/** @brief Borrows the validated accessible bytes of one source view. */
	std::string_view ModelInput::ViewBytes(std::size_t index) const {
		auto const& view = this->views[index];
		return this->buffers[view.buffer].Bytes().substr(view.offset, view.length);
	}

	/** @brief Rejects incompatible content roles and target/stride declarations. */
	void ModelInput::MarkView(std::size_t index, unsigned role, std::string_view pointer) {
		auto& view = this->views[index];
		auto const combined = view.roles | role;

		if (((combined & s_attribute_role) != 0 && (combined & ~s_attribute_role) != 0) ||
		    ((combined & s_index_role) != 0 && (combined & ~s_index_role) != 0) ||
		    ((combined & s_image_role) != 0 && (combined & ~s_image_role) != 0)) {
			ModelError(pointer, "buffer view mixes incompatible data uses");
		}

		if (role == s_attribute_role && view.target && *view.target != 34962) {
			ModelError(pointer, "vertex attribute buffer view has an index target");
		}
		if (role == s_index_role && (view.stride || (view.target && *view.target != 34963))) {
			ModelError(pointer, "index buffer view has an invalid stride or target");
		}
		if ((role == s_sparse_index_role || role == s_sparse_value_role || role == s_image_role) &&
		    (view.stride || view.target)) {
			ModelError(pointer, "sparse or image buffer views cannot declare byteStride or target");
		}
		view.roles = combined;
	}

	/** @brief Checks alignment and the complete range occupied by a typed source sequence. */
	void CheckSpan(
	    BufferViewData const& view,
	    std::size_t offset,
	    std::size_t count,
	    std::size_t stride,
	    std::size_t last_span,
	    std::size_t alignment,
	    std::string_view pointer
	) {
		if (count == 0 || offset % alignment != 0 ||
		    AddSize(view.offset, offset, pointer) % alignment != 0 || stride % alignment != 0) {
			ModelError(pointer, "invalid typed data alignment or element count");
		}

		auto const occupied = AddSize(MultiplySize(count - 1, stride, pointer), last_span, pointer);

		if (offset > view.length || occupied > view.length - offset) {
			ModelError(pointer, "typed data extends beyond its buffer view");
		}
	}

	/** @brief Reads all buffers, including dependencies unused by the default scene. */
	void ModelInput::LoadBuffers(
	    ModelChunks const& chunks,
	    std::string_view format,
	    std::function<std::string(std::string_view)> const& ReadExternalFile
	) {
		auto const& source = List(this->root, "buffers");
		this->buffers.reserve(source.size());
		bool bin_used = false;

		for (std::size_t index = 0; index < source.size(); ++index) {
			auto const pointer = ElementPointer("/buffers", index);
			auto const& object = source[index];

			CheckObject(
			    object,
			    pointer,
			    {"uri", "byteLength", "name"},
			    this->raw_metadata,
			    this->metadata
			);

			if (object.contains("name")) {
				RetainMetadata(this->metadata, this->raw_metadata, Pointer(pointer, "name"));
			}

			auto const length =
			    Unsigned(Required(object, "byteLength", pointer), Pointer(pointer, "byteLength"));
			if (length == 0) {
				ModelError(Pointer(pointer, "byteLength"), "buffer length must be positive");
			}

			if (object.contains("uri")) {
				auto dependency = ReadUri(
				    Text(object.at("uri"), Pointer(pointer, "uri")),
				    Pointer(pointer, "uri"),
				    ReadExternalFile
				);

				if (!dependency.mime.empty() && dependency.mime != "application/octet-stream" &&
				    dependency.mime != "application/gltf-buffer") {
					ModelError(Pointer(pointer, "uri"), "buffer data URI has an image MIME");
				}
				if (dependency.bytes.size() < length) {
					ModelError(
					    Pointer(pointer, "uri"),
					    "buffer bytes are shorter than the declared byteLength"
					);
				}
				this->buffers.push_back({std::move(dependency.bytes), length});
			} else {
				if (format != "glb2" || index != 0 || !chunks.bin) {
					ModelError(
					    pointer,
					    "only GLB buffer zero may omit uri and requires a BIN chunk"
					);
				}

				auto const bin = *chunks.bin;
				if (bin.size() < length || bin.size() - length > 3) {
					ModelError(
					    Pointer(pointer, "byteLength"),
					    "GLB BIN length does not match the declared buffer and padding"
					);
				}
				for (std::size_t padding = length; padding < bin.size(); ++padding) {
					if (bin[padding] != '\0') {
						ModelError(pointer, "GLB BIN padding must contain zero bytes");
					}
				}
				this->buffers.push_back({bin, length});
				bin_used = true;
			}
		}

		if (chunks.bin && !bin_used) {
			ModelError("/buffers", "GLB BIN chunk has no corresponding buffer zero");
		}
	}

	/** @brief Validates every buffer view's range, stride and target hint. */
	void ModelInput::LoadViews() {
		auto const& source = List(this->root, "bufferViews");
		this->views.reserve(source.size());

		for (std::size_t index = 0; index < source.size(); ++index) {
			auto const pointer = ElementPointer("/bufferViews", index);
			auto const& object = source[index];

			CheckObject(
			    object,
			    pointer,
			    {"buffer", "byteOffset", "byteLength", "byteStride", "target", "name"},
			    this->raw_metadata,
			    this->metadata
			);

			if (object.contains("name")) {
				RetainMetadata(this->metadata, this->raw_metadata, Pointer(pointer, "name"));
			}

			BufferViewData view{
			    Reference(
			        Required(object, "buffer", pointer),
			        this->buffers.size(),
			        Pointer(pointer, "buffer")
			    ),
			    OptionalUnsigned(object, "byteOffset", 0, pointer),
			    Unsigned(Required(object, "byteLength", pointer), Pointer(pointer, "byteLength")),
			    std::nullopt,
			    std::nullopt,
			    0,
			    0
			};

			if (view.length == 0) {
				ModelError(Pointer(pointer, "byteLength"), "view length must be positive");
			}

			auto const buffer_length = this->buffers[view.buffer].byte_length;
			if (view.offset > buffer_length || view.length > buffer_length - view.offset) {
				ModelError(pointer, "buffer view extends beyond the declared buffer");
			}

			if (object.contains("byteStride")) {
				view.stride = Unsigned(object.at("byteStride"), Pointer(pointer, "byteStride"));
				if (*view.stride < 4 || *view.stride > 252 || *view.stride % 4 != 0) {
					ModelError(
					    Pointer(pointer, "byteStride"),
					    "vertex stride must be a multiple of four between 4 and 252"
					);
				}
			}

			if (object.contains("target")) {
				view.target = Unsigned(object.at("target"), Pointer(pointer, "target"));
				if (*view.target != 34962 && *view.target != 34963) {
					ModelError(Pointer(pointer, "target"), "unsupported buffer target");
				}
				if (*view.target == 34963 && view.stride) {
					ModelError(pointer, "index buffer views cannot declare byteStride");
				}
			}

			this->views.push_back(std::move(view));
		}
	}

	/** @brief Resolves the supported core component types without accepting extension formats. */
	std::size_t ComponentSize(int type, std::string_view pointer) {
		switch (type) {
			case 5120:
			case 5121:
				return 1;
			case 5122:
			case 5123:
				return 2;
			case 5125:
			case 5126:
				return 4;
			default:
				ModelError(pointer, "unsupported accessor componentType");
		}
	}

	/** @brief Converts a declared accessor bound to its actual component representation. */
	double BoundComponent(AccessorData const& accessor, double value, std::string_view pointer) {
		if (accessor.component_type == 5126) {
			if (std::abs(value) > std::numeric_limits<float>::max()) {
				ModelError(pointer, "accessor bound exceeds finite float32 range");
			}
			return static_cast<double>(static_cast<float>(value));
		}

		double minimum = 0;
		double maximum = 0;
		switch (accessor.component_type) {
			case 5120:
				minimum = -128;
				maximum = 127;
				break;
			case 5121:
				maximum = 255;
				break;
			case 5122:
				minimum = -32768;
				maximum = 32767;
				break;
			case 5123:
				maximum = 65535;
				break;
			case 5125:
				maximum = 4294967295.0;
				break;
			default:
				ModelError(pointer, "invalid component type for accessor bounds");
		}

		if (value < minimum || value > maximum || std::trunc(value) != value) {
			ModelError(pointer, "accessor bound does not fit its integer component type");
		}
		return value;
	}

	/** @brief Reads unnormalized accessor components, rejecting all nonfinite binary floats. */
	double RawComponent(
	    AccessorData const& accessor,
	    std::string_view element,
	    std::size_t component,
	    std::string_view pointer
	) {
		if (element.empty()) {
			return 0;
		}

		auto const offset = (component / accessor.rows) * accessor.column_stride +
		    (component % accessor.rows) * accessor.component_size;

		auto const word = LittleUnsigned(element, offset, accessor.component_size);

		switch (accessor.component_type) {
			case 5120:
				return static_cast<double>(
				    std::bit_cast<std::int8_t>(static_cast<std::uint8_t>(word))
				);
			case 5121:
				return static_cast<double>(word);
			case 5122:
				return static_cast<double>(
				    std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(word))
				);
			case 5123:
			case 5125:
				return static_cast<double>(word);
			case 5126: {
				auto const value = std::bit_cast<float>(word);
				if (!std::isfinite(value)) {
					ModelError(pointer, "accessor contains a nonfinite float32 component");
				}
				return static_cast<double>(value);
			}
			default:
				ModelError(pointer, "unsupported accessor componentType");
		}
	}

	/** @brief Applies glTF normalization after raw-bound validation. */
	double NormalizeComponent(AccessorData const& accessor, double value) {
		if (!accessor.normalized) {
			return value;
		}

		switch (accessor.component_type) {
			case 5120:
				return std::max(-1.0, value / 127.0);
			case 5121:
				return value / 255.0;
			case 5122:
				return std::max(-1.0, value / 32767.0);
			case 5123:
				return value / 65535.0;
			default:
				return value;
		}
	}

	/** @brief Locates a base element, or expresses its specified zero initialization. */
	std::string_view ModelInput::BaseElement(
	    AccessorData const& accessor,
	    std::size_t index
	) const {
		if (!accessor.view) {
			return {};
		}
		return this->ViewBytes(*accessor.view)
		    .substr(accessor.offset + index * accessor.stride, accessor.element_span);
	}

	/** @brief Locates the effective element after ordered sparse substitution. */
	std::string_view ModelInput::AccessorElement(
	    AccessorData const& accessor,
	    std::size_t index
	) const {
		auto const sparse =
		    std::lower_bound(accessor.sparse_indices.begin(), accessor.sparse_indices.end(), index);

		if (sparse != accessor.sparse_indices.end() && *sparse == index) {
			auto const replacement =
			    static_cast<std::size_t>(sparse - accessor.sparse_indices.begin());
			return this->ViewBytes(*accessor.sparse_view)
			    .substr(
			        accessor.sparse_offset + replacement * accessor.element_size,
			        accessor.element_span
			    );
		}

		return this->BaseElement(accessor, index);
	}

	/** @brief Validates sparse descriptors, packed ranges and strictly increasing indices. */
	void ModelInput::LoadSparse(
	    AccessorData& accessor,
	    Json const& sparse,
	    std::string_view pointer
	) {
		CheckObject(
		    sparse,
		    pointer,
		    {"count", "indices", "values"},
		    this->raw_metadata,
		    this->metadata
		);

		auto const count = Unsigned(Required(sparse, "count", pointer), Pointer(pointer, "count"));
		if (count == 0 || count > accessor.count) {
			ModelError(Pointer(pointer, "count"), "invalid sparse replacement count");
		}

		auto const indices_pointer = Pointer(pointer, "indices");
		auto const& indices = Required(sparse, "indices", pointer);
		CheckObject(
		    indices,
		    indices_pointer,
		    {"bufferView", "byteOffset", "componentType"},
		    this->raw_metadata,
		    this->metadata
		);

		auto const index_view = Reference(
		    Required(indices, "bufferView", indices_pointer),
		    this->views.size(),
		    Pointer(indices_pointer, "bufferView")
		);
		auto const index_offset = OptionalUnsigned(indices, "byteOffset", 0, indices_pointer);
		auto const index_type = Unsigned(
		    Required(indices, "componentType", indices_pointer),
		    Pointer(indices_pointer, "componentType")
		);

		if (index_type != 5121 && index_type != 5123 && index_type != 5125) {
			ModelError(
			    Pointer(indices_pointer, "componentType"),
			    "sparse indices require UNSIGNED_BYTE, UNSIGNED_SHORT or UNSIGNED_INT"
			);
		}
		auto const index_size = index_type == 5121 ? 1u : index_type == 5123 ? 2u : 4u;

		this->MarkView(index_view, s_sparse_index_role, indices_pointer);
		CheckSpan(
		    this->views[index_view],
		    index_offset,
		    count,
		    index_size,
		    index_size,
		    index_size,
		    indices_pointer
		);

		auto const values_pointer = Pointer(pointer, "values");
		auto const& values = Required(sparse, "values", pointer);
		CheckObject(
		    values,
		    values_pointer,
		    {"bufferView", "byteOffset"},
		    this->raw_metadata,
		    this->metadata
		);

		accessor.sparse_view = Reference(
		    Required(values, "bufferView", values_pointer),
		    this->views.size(),
		    Pointer(values_pointer, "bufferView")
		);
		accessor.sparse_offset = OptionalUnsigned(values, "byteOffset", 0, values_pointer);

		this->MarkView(*accessor.sparse_view, s_sparse_value_role, values_pointer);
		auto const alignment = accessor.columns > 1 ? 4 : accessor.component_size;
		CheckSpan(
		    this->views[*accessor.sparse_view],
		    accessor.sparse_offset,
		    count,
		    accessor.element_size,
		    accessor.element_span,
		    alignment,
		    values_pointer
		);

		accessor.sparse_indices.reserve(count);
		auto const index_bytes = this->ViewBytes(index_view);

		for (std::size_t replacement = 0; replacement < count; ++replacement) {
			auto const index = static_cast<std::size_t>(
			    LittleUnsigned(index_bytes, index_offset + replacement * index_size, index_size)
			);

			if (index >= accessor.count ||
			    (!accessor.sparse_indices.empty() && index <= accessor.sparse_indices.back())) {
				ModelError(
				    indices_pointer,
				    "sparse indices must be in range and strictly increasing"
				);
			}
			accessor.sparse_indices.push_back(index);
		}
	}

	/** @brief Checks all source float data and the effective declared min/max bounds. */
	void ModelInput::ValidateAccessorContents(
	    AccessorData const& accessor,
	    std::string_view pointer
	) const {
		auto const components = accessor.rows * accessor.columns;

		if (accessor.view && accessor.component_type == 5126) {
			for (std::size_t index = 0; index < accessor.count; ++index) {
				auto const element = this->BaseElement(accessor, index);
				for (std::size_t component = 0; component < components; ++component) {
					RawComponent(accessor, element, component, pointer);
				}
			}
		}

		if (accessor.sparse_view && accessor.component_type == 5126) {
			auto const bytes = this->ViewBytes(*accessor.sparse_view);
			for (std::size_t index = 0; index < accessor.sparse_indices.size(); ++index) {
				auto const element = bytes.substr(
				    accessor.sparse_offset + index * accessor.element_size,
				    accessor.element_span
				);
				for (std::size_t component = 0; component < components; ++component) {
					RawComponent(accessor, element, component, pointer);
				}
			}
		}

		std::vector<double> minimum(components, std::numeric_limits<double>::infinity());
		std::vector<double> maximum(components, -std::numeric_limits<double>::infinity());

		for (std::size_t index = 0; index < accessor.count; ++index) {
			auto const element = this->AccessorElement(accessor, index);
			for (std::size_t component = 0; component < components; ++component) {
				auto const value = RawComponent(accessor, element, component, pointer);
				minimum[component] = std::min(minimum[component], value);
				maximum[component] = std::max(maximum[component], value);
			}
		}

		/** @brief With neither base nor sparse storage, glTF permits externally supplied bounds. */
		if (!accessor.view && !accessor.sparse_view) {
			return;
		}

		for (std::size_t component = 0; component < components; ++component) {
			if (!accessor.minimum.empty() && minimum[component] != accessor.minimum[component]) {
				ModelError(
				    ElementPointer(Pointer(pointer, "min"), component),
				    "declared minimum does not match the effective accessor data"
				);
			}
			if (!accessor.maximum.empty() && maximum[component] != accessor.maximum[component]) {
				ModelError(
				    ElementPointer(Pointer(pointer, "max"), component),
				    "declared maximum does not match the effective accessor data"
				);
			}
		}
	}

	/** @brief Validates all core accessors, including matrix padding and unused entries. */
	void ModelInput::LoadAccessors() {
		auto const& source = List(this->root, "accessors");
		this->accessors.reserve(source.size());

		for (std::size_t index = 0; index < source.size(); ++index) {
			auto const pointer = ElementPointer("/accessors", index);
			auto const& object = source[index];

			CheckObject(
			    object,
			    pointer,
			    {"bufferView",
				 "byteOffset",
				 "componentType",
				 "normalized",
				 "count",
				 "type",
				 "max",
				 "min",
				 "sparse",
				 "name"},
			    this->raw_metadata,
			    this->metadata
			);

			if (object.contains("name")) {
				RetainMetadata(this->metadata, this->raw_metadata, Pointer(pointer, "name"));
			}

			AccessorData accessor{};
			auto const component_type = Unsigned(
			    Required(object, "componentType", pointer),
			    Pointer(pointer, "componentType")
			);
			if (component_type > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
				ModelError(Pointer(pointer, "componentType"), "unsupported accessor componentType");
			}
			accessor.component_type = static_cast<int>(component_type);
			accessor.component_size =
			    ComponentSize(accessor.component_type, Pointer(pointer, "componentType"));
			accessor.normalized = OptionalBool(object, "normalized", false, pointer);

			if (accessor.normalized && accessor.component_type != 5120 &&
			    accessor.component_type != 5121 && accessor.component_type != 5122 &&
			    accessor.component_type != 5123) {
				ModelError(
				    Pointer(pointer, "normalized"),
				    "normalized is valid only for 8-bit or 16-bit integer components"
				);
			}

			auto const& shape = Text(Required(object, "type", pointer), Pointer(pointer, "type"));

			accessor.columns = 1;
			if (shape == "SCALAR") {
				accessor.rows = 1;
			} else if (shape == "VEC2") {
				accessor.rows = 2;
			} else if (shape == "VEC3") {
				accessor.rows = 3;
			} else if (shape == "VEC4") {
				accessor.rows = 4;
			} else if (shape == "MAT2") {
				accessor.rows = 2;
				accessor.columns = 2;
			} else if (shape == "MAT3") {
				accessor.rows = 3;
				accessor.columns = 3;
			} else if (shape == "MAT4") {
				accessor.rows = 4;
				accessor.columns = 4;
			} else {
				ModelError(Pointer(pointer, "type"), "unsupported accessor shape");
			}

			auto const column_bytes = accessor.rows * accessor.component_size;
			accessor.column_stride =
			    accessor.columns > 1 ? (column_bytes + 3) / 4 * 4 : column_bytes;
			accessor.element_size = accessor.columns * accessor.column_stride;
			accessor.element_span = (accessor.columns - 1) * accessor.column_stride + column_bytes;
			accessor.stride = accessor.element_size;
			accessor.count =
			    Unsigned(Required(object, "count", pointer), Pointer(pointer, "count"));

			if (accessor.count == 0) {
				ModelError(Pointer(pointer, "count"), "accessor count must be positive");
			}
			MultiplySize(accessor.count, accessor.element_size, pointer);

			accessor.offset = OptionalUnsigned(object, "byteOffset", 0, pointer);

			if (object.contains("bufferView")) {
				accessor.view = Reference(
				    object.at("bufferView"),
				    this->views.size(),
				    Pointer(pointer, "bufferView")
				);
				auto const& view = this->views[*accessor.view];
				if (view.stride) {
					accessor.stride = *view.stride;
				}
				if (accessor.stride < accessor.element_size) {
					ModelError(pointer, "accessor element is larger than its byteStride");
				}

				auto const alignment = accessor.columns > 1 ? 4 : accessor.component_size;
				CheckSpan(
				    view,
				    accessor.offset,
				    accessor.count,
				    accessor.stride,
				    accessor.element_span,
				    alignment,
				    pointer
				);
			} else if (object.contains("byteOffset")) {
				ModelError(Pointer(pointer, "byteOffset"), "byteOffset requires a base bufferView");
			}

			auto ReadBounds = [&](std::string_view name) {
				std::vector<double> result;
				auto const found = object.find(std::string{name});
				if (found == object.end()) {
					return result;
				}

				result = Numbers(*found, accessor.rows * accessor.columns, Pointer(pointer, name));
				for (std::size_t component = 0; component < result.size(); ++component) {
					result[component] = BoundComponent(
					    accessor,
					    result[component],
					    ElementPointer(Pointer(pointer, name), component)
					);
				}
				return result;
			};

			accessor.minimum = ReadBounds("min");
			accessor.maximum = ReadBounds("max");
			if (!accessor.minimum.empty() && !accessor.maximum.empty()) {
				for (std::size_t component = 0; component < accessor.minimum.size(); ++component) {
					if (accessor.minimum[component] > accessor.maximum[component]) {
						ModelError(pointer, "accessor minimum exceeds its maximum");
					}
				}
			}

			if (object.contains("sparse")) {
				this->LoadSparse(accessor, object.at("sparse"), Pointer(pointer, "sparse"));
			}

			this->ValidateAccessorContents(accessor, pointer);
			this->accessors.push_back(std::move(accessor));
		}
	}

	/** @brief Applies vertex/index layout constraints at each accessor's actual semantic use. */
	void ModelInput::RequireAccessorUsage(
	    std::size_t accessor_index,
	    unsigned role,
	    std::string_view pointer
	) {
		auto& accessor = this->accessors[accessor_index];

		if (accessor.roles != 0 && (accessor.roles & role) == 0) {
			ModelError(pointer, "an accessor cannot be used as both vertex data and indices");
		}

		if (accessor.view) {
			this->MarkView(*accessor.view, role, pointer);
			auto& view = this->views[*accessor.view];

			if (role == s_attribute_role) {
				if (accessor.offset % 4 != 0 ||
				    AddSize(view.offset, accessor.offset, pointer) % 4 != 0 ||
				    (accessor.count > 1 && accessor.stride % 4 != 0)) {
					ModelError(
					    pointer,
					    "vertex attribute elements must start on four-byte boundaries"
					);
				}

				if ((accessor.roles & s_attribute_role) == 0) {
					++view.attribute_accessors;
					if (view.attribute_accessors > 1 && !view.stride) {
						ModelError(
						    pointer,
						    "multiple vertex accessors sharing a buffer view require byteStride"
						);
					}
				}
			} else if (view.stride) {
				ModelError(pointer, "indices must be tightly packed");
			}
		}

		accessor.roles |= role;
	}

	/** @brief Validates one glTF sampler enum and returns its mathematical integer. */
	std::size_t EnumValue(
	    Json const& value,
	    std::initializer_list<std::size_t> allowed,
	    std::string_view pointer
	) {
		auto const result = Unsigned(value, pointer);
		if (std::find(allowed.begin(), allowed.end(), result) == allowed.end()) {
			ModelError(pointer, "unsupported enum value");
		}
		return result;
	}

	/** @brief Preserves all samplers and their explicitly unspecified filters. */
	Values ModelInput::LoadSamplers() {
		auto const& source = List(this->root, "samplers");
		Values result;
		result.reserve(source.size());

		for (std::size_t index = 0; index < source.size(); ++index) {
			auto const pointer = ElementPointer("/samplers", index);
			auto const& object = source[index];

			CheckObject(
			    object,
			    pointer,
			    {"name", "magFilter", "minFilter", "wrapS", "wrapT"},
			    this->raw_metadata,
			    this->metadata
			);

			Record sampler;
			CopyName(object, sampler);

			if (object.contains("magFilter")) {
				auto const value =
				    EnumValue(object.at("magFilter"), {9728, 9729}, Pointer(pointer, "magFilter"));
				sampler.push_back({"mag_filter", {static_cast<std::int64_t>(value)}});
			}
			if (object.contains("minFilter")) {
				auto const value = EnumValue(
				    object.at("minFilter"),
				    {9728, 9729, 9984, 9985, 9986, 9987},
				    Pointer(pointer, "minFilter")
				);
				sampler.push_back({"min_filter", {static_cast<std::int64_t>(value)}});
			}

			auto const wrap_s = object.contains("wrapS") ?
			    EnumValue(object.at("wrapS"), {33071, 33648, 10497}, Pointer(pointer, "wrapS")) :
			    10497;
			auto const wrap_t = object.contains("wrapT") ?
			    EnumValue(object.at("wrapT"), {33071, 33648, 10497}, Pointer(pointer, "wrapT")) :
			    10497;

			sampler.push_back({"wrap_s", {static_cast<std::int64_t>(wrap_s)}});
			sampler.push_back({"wrap_t", {static_cast<std::int64_t>(wrap_t)}});
			result.push_back({std::move(sampler)});
		}
		return result;
	}

	/** @brief Identifies the supported image encoding without decoding pixels. */
	std::string_view ImageMime(std::string_view bytes, std::string_view pointer) {
		static constexpr std::string_view s_png_signature{"\x89PNG\r\n\x1a\n", 8};

		if (bytes.starts_with(s_png_signature)) {
			return "image/png";
		}
		if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xff &&
		    static_cast<unsigned char>(bytes[1]) == 0xd8 &&
		    static_cast<unsigned char>(bytes[2]) == 0xff) {
			return "image/jpeg";
		}

		ModelError(pointer, "image bytes do not have a supported PNG or JPEG header");
	}

	/** @brief Extracts independently owned encoded image bytes from every supported image source. */
	Values ModelInput::LoadImages(
	    std::function<std::string(std::string_view)> const& ReadExternalFile
	) {
		auto const& source = List(this->root, "images");
		Values result;
		result.reserve(source.size());

		for (std::size_t index = 0; index < source.size(); ++index) {
			auto const pointer = ElementPointer("/images", index);
			auto const& object = source[index];

			CheckObject(
			    object,
			    pointer,
			    {"name", "uri", "mimeType", "bufferView"},
			    this->raw_metadata,
			    this->metadata
			);

			bool const has_uri = object.contains("uri");
			bool const has_view = object.contains("bufferView");
			if (has_uri == has_view) {
				ModelError(pointer, "image requires exactly one of uri or bufferView");
			}

			std::string bytes;
			std::string embedded_mime;

			if (has_uri) {
				auto dependency = ReadUri(
				    Text(object.at("uri"), Pointer(pointer, "uri")),
				    Pointer(pointer, "uri"),
				    ReadExternalFile
				);
				bytes = std::move(dependency.bytes);
				embedded_mime = std::move(dependency.mime);
				if (!embedded_mime.empty() && embedded_mime != "image/png" &&
				    embedded_mime != "image/jpeg") {
					ModelError(
					    Pointer(pointer, "uri"),
					    "image data URI requires image/png or image/jpeg"
					);
				}
			} else {
				auto const view = Reference(
				    object.at("bufferView"),
				    this->views.size(),
				    Pointer(pointer, "bufferView")
				);
				this->MarkView(view, s_image_role, Pointer(pointer, "bufferView"));
				Text(Required(object, "mimeType", pointer), Pointer(pointer, "mimeType"));
				bytes = std::string{this->ViewBytes(view)};
			}

			auto const detected_mime = ImageMime(bytes, pointer);
			if (!embedded_mime.empty() && embedded_mime != detected_mime) {
				ModelError(pointer, "data URI MIME does not match the encoded image header");
			}
			if (object.contains("mimeType") &&
			    Text(object.at("mimeType"), Pointer(pointer, "mimeType")) != detected_mime) {
				ModelError(
				    Pointer(pointer, "mimeType"),
				    "declared MIME does not match the encoded image header"
				);
			}

			Record image;
			CopyName(object, image);
			image.push_back({"mime_type", {std::string{detected_mime}}});
			image.push_back({"encoded_bytes", {std::move(bytes)}});
			result.push_back({std::move(image)});
		}
		return result;
	}

	/** @brief Resolves all texture/image/sampler references without adding default records. */
	Values ModelInput::LoadTextures() {
		auto const& source = List(this->root, "textures");
		auto const image_count = List(this->root, "images").size();
		auto const sampler_count = List(this->root, "samplers").size();
		Values result;
		result.reserve(source.size());

		for (std::size_t index = 0; index < source.size(); ++index) {
			auto const pointer = ElementPointer("/textures", index);
			auto const& object = source[index];

			CheckObject(
			    object,
			    pointer,
			    {"name", "source", "sampler"},
			    this->raw_metadata,
			    this->metadata
			);

			Record texture;
			CopyName(object, texture);

			auto const image = Reference(
			    Required(object, "source", pointer),
			    image_count,
			    Pointer(pointer, "source")
			);
			texture.push_back({"image", {static_cast<std::int64_t>(image)}});

			if (object.contains("sampler")) {
				auto const sampler =
				    Reference(object.at("sampler"), sampler_count, Pointer(pointer, "sampler"));
				texture.push_back({"sampler", {static_cast<std::int64_t>(sampler)}});
			}

			result.push_back({std::move(texture)});
		}
		return result;
	}

	/** @brief Distinguishes the three core texture-info schemas. */
	enum class TextureKind { ordinary, normal, occlusion };

	/** @brief Validates texture references and the supported UV set for each material use. */
	Record ModelInput::TextureInfo(
	    Json const& object,
	    std::string_view pointer,
	    TextureKind kind
	) {
		if (kind == TextureKind::normal) {
			CheckObject(
			    object,
			    pointer,
			    {"index", "texCoord", "scale"},
			    this->raw_metadata,
			    this->metadata
			);
		} else if (kind == TextureKind::occlusion) {
			CheckObject(
			    object,
			    pointer,
			    {"index", "texCoord", "strength"},
			    this->raw_metadata,
			    this->metadata
			);
		} else {
			CheckObject(object, pointer, {"index", "texCoord"}, this->raw_metadata, this->metadata);
		}

		auto const texture = Reference(
		    Required(object, "index", pointer),
		    List(this->root, "textures").size(),
		    Pointer(pointer, "index")
		);
		auto const texcoord = OptionalUnsigned(object, "texCoord", 0, pointer);
		if (texcoord != 0) {
			ModelError(Pointer(pointer, "texCoord"), "only TEXCOORD_0 is supported");
		}

		Record result{
		    {"texture", {static_cast<std::int64_t>(texture)}},
		    {"texcoord", {std::int64_t{0}}}
		};

		if (kind == TextureKind::normal) {
			result.push_back({"scale", {OptionalNumber(object, "scale", 1, pointer)}});
		} else if (kind == TextureKind::occlusion) {
			result.push_back({"strength", {OptionalNumber(object, "strength", 1, pointer, 0, 1)}});
		}
		return result;
	}

	/** @brief Reads finite linear material factors constrained to the core unit interval. */
	std::vector<double> UnitFactors(
	    Json const& object,
	    std::string_view key,
	    std::initializer_list<double> fallback,
	    std::string_view pointer
	) {
		auto result = OptionalNumbers(object, key, fallback, pointer);
		for (std::size_t component = 0; component < result.size(); ++component) {
			if (result[component] < 0 || result[component] > 1) {
				ModelError(
				    ElementPointer(Pointer(pointer, key), component),
				    "material factor must be between zero and one"
				);
			}
		}
		return result;
	}

	/** @brief Returns material records alongside their UV0 requirements for primitive validation. */
	struct MaterialResults {
		Values records;                ///< Owned material records in source order.
		std::vector<bool> requires_uv; ///< Whether each material uses any texture.
	};

	/** @brief Preserves the complete supported metallic/roughness material model. */
	MaterialResults ModelInput::LoadMaterials() {
		auto const& source = List(this->root, "materials");
		MaterialResults result;
		result.records.reserve(source.size());
		result.requires_uv.reserve(source.size());
		static Json const s_empty_object = Json::object();

		for (std::size_t index = 0; index < source.size(); ++index) {
			auto const pointer = ElementPointer("/materials", index);
			auto const& object = source[index];

			CheckObject(
			    object,
			    pointer,
			    {"name",
				 "pbrMetallicRoughness",
				 "normalTexture",
				 "occlusionTexture",
				 "emissiveTexture",
				 "emissiveFactor",
				 "alphaMode",
				 "alphaCutoff",
				 "doubleSided"},
			    this->raw_metadata,
			    this->metadata
			);

			auto const pbr_pointer = Pointer(pointer, "pbrMetallicRoughness");
			auto const& pbr = object.contains("pbrMetallicRoughness") ?
			    object.at("pbrMetallicRoughness") :
			    s_empty_object;

			CheckObject(
			    pbr,
			    pbr_pointer,
			    {"baseColorFactor",
				 "baseColorTexture",
				 "metallicFactor",
				 "roughnessFactor",
				 "metallicRoughnessTexture"},
			    this->raw_metadata,
			    this->metadata
			);

			auto const base_color = UnitFactors(pbr, "baseColorFactor", {1, 1, 1, 1}, pbr_pointer);
			Record pbr_result{
			    {"base_color_factor", NumericArray(base_color)},
			    {"metallic_factor", {OptionalNumber(pbr, "metallicFactor", 1, pbr_pointer, 0, 1)}},
			    {"roughness_factor", {OptionalNumber(pbr, "roughnessFactor", 1, pbr_pointer, 0, 1)}}
			};

			bool uses_uv = false;

			if (pbr.contains("baseColorTexture")) {
				auto info = this->TextureInfo(
				    pbr.at("baseColorTexture"),
				    Pointer(pbr_pointer, "baseColorTexture"),
				    TextureKind::ordinary
				);
				pbr_result.push_back({"base_color_texture", {std::move(info)}});
				uses_uv = true;
			}
			if (pbr.contains("metallicRoughnessTexture")) {
				auto info = this->TextureInfo(
				    pbr.at("metallicRoughnessTexture"),
				    Pointer(pbr_pointer, "metallicRoughnessTexture"),
				    TextureKind::ordinary
				);
				pbr_result.push_back({"metallic_roughness_texture", {std::move(info)}});
				uses_uv = true;
			}

			Record material;
			CopyName(object, material);
			material.push_back({"pbr_metallic_roughness", {std::move(pbr_result)}});

			if (object.contains("normalTexture")) {
				auto info = this->TextureInfo(
				    object.at("normalTexture"),
				    Pointer(pointer, "normalTexture"),
				    TextureKind::normal
				);
				material.push_back({"normal_texture", {std::move(info)}});
				uses_uv = true;
			}
			if (object.contains("occlusionTexture")) {
				auto info = this->TextureInfo(
				    object.at("occlusionTexture"),
				    Pointer(pointer, "occlusionTexture"),
				    TextureKind::occlusion
				);
				material.push_back({"occlusion_texture", {std::move(info)}});
				uses_uv = true;
			}
			if (object.contains("emissiveTexture")) {
				auto info = this->TextureInfo(
				    object.at("emissiveTexture"),
				    Pointer(pointer, "emissiveTexture"),
				    TextureKind::ordinary
				);
				material.push_back({"emissive_texture", {std::move(info)}});
				uses_uv = true;
			}

			auto const emissive = UnitFactors(object, "emissiveFactor", {0, 0, 0}, pointer);
			material.push_back({"emissive_factor", NumericArray(emissive)});

			std::string alpha_mode = "OPAQUE";
			if (object.contains("alphaMode")) {
				alpha_mode = Text(object.at("alphaMode"), Pointer(pointer, "alphaMode"));
			}
			if (alpha_mode != "OPAQUE" && alpha_mode != "MASK" && alpha_mode != "BLEND") {
				ModelError(Pointer(pointer, "alphaMode"), "unsupported alpha mode");
			}

			material.push_back({"alpha_mode", {std::move(alpha_mode)}});
			material.push_back(
			    {"alpha_cutoff", {OptionalNumber(object, "alphaCutoff", 0.5, pointer, 0)}}
			);
			material.push_back(
			    {"double_sided", {OptionalBool(object, "doubleSided", false, pointer)}}
			);

			result.records.push_back({std::move(material)});
			result.requires_uv.push_back(uses_uv);
		}
		return result;
	}

	/** @brief Decodes one primitive to independent tightly packed streams. */
	Record ModelInput::DecodeGeometry(Json const& primitive, std::string_view pointer) {
		auto const attributes_pointer = Pointer(pointer, "attributes");
		auto const& attributes = Required(primitive, "attributes", pointer);

		if (!attributes.is_object() || !attributes.contains("POSITION")) {
			ModelError(attributes_pointer, "attributes must be an object containing POSITION");
		}

		auto const position_index = Reference(
		    attributes.at("POSITION"),
		    this->accessors.size(),
		    Pointer(attributes_pointer, "POSITION")
		);
		auto const vertex_count = this->accessors[position_index].count;

		Record geometry{{"vertex_count", {static_cast<std::int64_t>(vertex_count)}}};

		for (auto const& entry : attributes.items()) {
			std::string_view const semantic{entry.key()};
			auto const attribute_pointer = Pointer(attributes_pointer, semantic);

			if (semantic != "POSITION" && semantic != "NORMAL" && semantic != "TEXCOORD_0" &&
			    semantic != "COLOR_0" && semantic != "TANGENT") {
				ModelError(attribute_pointer, "unsupported vertex attribute semantic");
			}

			auto const accessor_index =
			    Reference(entry.value(), this->accessors.size(), attribute_pointer);
			auto const& accessor = this->accessors[accessor_index];

			if (accessor.count != vertex_count) {
				ModelError(attribute_pointer, "vertex attribute counts do not match");
			}
			if (accessor.columns != 1) {
				ModelError(attribute_pointer, "vertex attribute must be a vector");
			}

			std::size_t output_components = 0;
			std::string_view field;

			if (semantic == "POSITION" || semantic == "NORMAL") {
				if (accessor.component_type != 5126 || accessor.normalized || accessor.rows != 3) {
					ModelError(
					    attribute_pointer,
					    "POSITION and NORMAL require non-normalized FLOAT VEC3"
					);
				}
				if (semantic == "POSITION" &&
				    (accessor.minimum.empty() || accessor.maximum.empty())) {
					ModelError(attribute_pointer, "POSITION accessor requires min and max");
				}
				output_components = 3;
				field = semantic == "POSITION" ? "model_positions" : "model_normals";
			} else if (semantic == "TANGENT") {
				if (accessor.component_type != 5126 || accessor.normalized || accessor.rows != 4) {
					ModelError(attribute_pointer, "TANGENT requires non-normalized FLOAT VEC4");
				}
				output_components = 3;
				field = "model_tangents";
			} else {
				bool const float_format = accessor.component_type == 5126 && !accessor.normalized;
				bool const normalized_format =
				    (accessor.component_type == 5121 || accessor.component_type == 5123) &&
				    accessor.normalized;

				if (!float_format && !normalized_format) {
					ModelError(
					    attribute_pointer,
					    "UV/color requires FLOAT or normalized UNSIGNED_BYTE/UNSIGNED_SHORT"
					);
				}

				if (semantic == "TEXCOORD_0") {
					if (accessor.rows != 2) {
						ModelError(attribute_pointer, "TEXCOORD_0 requires VEC2");
					}
					output_components = 2;
					field = "uv";
				} else {
					if (accessor.rows != 3 && accessor.rows != 4) {
						ModelError(attribute_pointer, "COLOR_0 requires VEC3 or VEC4");
					}
					output_components = 4;
					field = "colors";
				}
			}

			this->RequireAccessorUsage(accessor_index, s_attribute_role, attribute_pointer);

			std::string stream;
			stream.reserve(MultiplySize(vertex_count, output_components * 4, attribute_pointer));
			std::string signs;
			if (semantic == "TANGENT") {
				signs.reserve(MultiplySize(vertex_count, 4, attribute_pointer));
			}

			for (std::size_t vertex = 0; vertex < vertex_count; ++vertex) {
				auto const element = this->AccessorElement(accessor, vertex);
				std::array<double, 4> components{0, 0, 0, 1};

				for (std::size_t component = 0; component < accessor.rows; ++component) {
					components[component] = NormalizeComponent(
					    accessor,
					    RawComponent(accessor, element, component, attribute_pointer)
					);
				}

				if (semantic == "NORMAL" || semantic == "TANGENT") {
					auto const length = std::hypot(components[0], components[1], components[2]);
					if (std::abs(length - 1) > s_unit_tolerance) {
						ModelError(attribute_pointer, "normal or tangent XYZ is not a unit vector");
					}
				}

				if (semantic == "TANGENT" && components[3] != -1 && components[3] != 1) {
					ModelError(attribute_pointer, "TANGENT handedness must be exactly -1 or 1");
				}

				if (semantic == "COLOR_0") {
					for (double component : components) {
						if (component < 0 || component > 1) {
							ModelError(
							    attribute_pointer,
							    "vertex color components must be between zero and one"
							);
						}
					}
				}

				for (std::size_t component = 0; component < output_components; ++component) {
					AppendFloat(stream, components[component], attribute_pointer);
				}
				if (semantic == "TANGENT") {
					AppendFloat(signs, components[3], attribute_pointer);
				}
			}

			geometry.push_back({std::string{field}, {std::move(stream)}});
			if (semantic == "TANGENT") {
				geometry.push_back({"bitangent_signs", {std::move(signs)}});
			}
		}

		if (primitive.contains("indices")) {
			auto const indices_pointer = Pointer(pointer, "indices");
			auto const accessor_index =
			    Reference(primitive.at("indices"), this->accessors.size(), indices_pointer);
			auto const& accessor = this->accessors[accessor_index];

			if (accessor.rows != 1 || accessor.columns != 1 || accessor.normalized ||
			    (accessor.component_type != 5121 && accessor.component_type != 5123 &&
			     accessor.component_type != 5125)) {
				ModelError(indices_pointer, "indices require non-normalized unsigned SCALAR data");
			}
			if (accessor.count % 3 != 0) {
				ModelError(indices_pointer, "TriangleList index count must be divisible by three");
			}

			this->RequireAccessorUsage(accessor_index, s_index_role, indices_pointer);

			std::uint32_t const restart = accessor.component_type == 5121 ? 255u :
			    accessor.component_type == 5123                           ? 65535u :
			                                                                0xffffffffu;

			std::string indices;
			indices.reserve(MultiplySize(accessor.count, 4, indices_pointer));

			for (std::size_t index = 0; index < accessor.count; ++index) {
				auto const element = this->AccessorElement(accessor, index);
				auto const value =
				    static_cast<std::uint32_t>(RawComponent(accessor, element, 0, indices_pointer));
				if (value == restart || static_cast<std::size_t>(value) >= vertex_count) {
					ModelError(
					    indices_pointer,
					    "vertex index is out of range or uses the reserved primitive-restart value"
					);
				}
				AppendWord(indices, value);
			}

			geometry.push_back({"indices", {std::move(indices)}});
		} else if (vertex_count % 3 != 0) {
			ModelError(pointer, "non-indexed TriangleList vertex count must be divisible by three");
		}

		return geometry;
	}

	/** @brief Preserves all meshes and primitives while rejecting unsupported deformation and topology. */
	Values ModelInput::LoadMeshes(MaterialResults const& materials) {
		auto const& source = List(this->root, "meshes");
		Values result;
		result.reserve(source.size());

		for (std::size_t index = 0; index < source.size(); ++index) {
			auto const pointer = ElementPointer("/meshes", index);
			auto const& object = source[index];

			CheckObject(
			    object,
			    pointer,
			    {"name", "primitives", "weights"},
			    this->raw_metadata,
			    this->metadata
			);
			if (object.contains("weights")) {
				ModelError(Pointer(pointer, "weights"), "mesh morph weights are unsupported");
			}

			auto const primitives_pointer = Pointer(pointer, "primitives");
			auto const& primitives = Required(object, "primitives", pointer);
			if (!primitives.is_array() || primitives.empty()) {
				ModelError(primitives_pointer, "mesh primitives must be a nonempty array");
			}

			Values decoded_primitives;
			decoded_primitives.reserve(primitives.size());

			for (
			    std::size_t primitive_index = 0; primitive_index < primitives.size();
			    ++primitive_index
			) {
				auto const primitive_pointer = ElementPointer(primitives_pointer, primitive_index);
				auto const& primitive = primitives[primitive_index];

				CheckObject(
				    primitive,
				    primitive_pointer,
				    {"attributes", "indices", "material", "mode", "targets"},
				    this->raw_metadata,
				    this->metadata
				);

				if (primitive.contains("targets")) {
					ModelError(
					    Pointer(primitive_pointer, "targets"),
					    "morph targets are unsupported"
					);
				}
				if (OptionalUnsigned(primitive, "mode", 4, primitive_pointer) != 4) {
					ModelError(
					    Pointer(primitive_pointer, "mode"),
					    "only TRIANGLES mode is supported"
					);
				}

				std::optional<std::size_t> material;
				if (primitive.contains("material")) {
					material = Reference(
					    primitive.at("material"),
					    materials.records.size(),
					    Pointer(primitive_pointer, "material")
					);
					auto const& attributes = Required(primitive, "attributes", primitive_pointer);
					if (materials.requires_uv[*material] &&
					    (!attributes.is_object() || !attributes.contains("TEXCOORD_0"))) {
						ModelError(
						    Pointer(primitive_pointer, "attributes"),
						    "textured material requires TEXCOORD_0"
						);
					}
				}

				auto geometry = this->DecodeGeometry(primitive, primitive_pointer);
				Record decoded{{"geometry", {std::move(geometry)}}};
				if (material) {
					decoded.push_back({"material", {static_cast<std::int64_t>(*material)}});
				}
				decoded_primitives.push_back({std::move(decoded)});
			}

			Record mesh;
			CopyName(object, mesh);
			mesh.push_back({"primitives", {std::move(decoded_primitives)}});
			result.push_back({std::move(mesh)});
		}
		return result;
	}

	/** @brief Validates an affine matrix is decomposable to TRS without changing its values. */
	void ValidateMatrix(std::span<double const> matrix, std::string_view pointer) {
		if (matrix[3] != 0 || matrix[7] != 0 || matrix[11] != 0 || matrix[15] != 1) {
			ModelError(pointer, "matrix must be affine and decomposable to TRS");
		}

		std::array<double, 3> lengths{};
		for (std::size_t column = 0; column < 3; ++column) {
			lengths[column] =
			    std::hypot(matrix[column * 4], matrix[column * 4 + 1], matrix[column * 4 + 2]);
			if (!std::isfinite(lengths[column])) {
				ModelError(pointer, "matrix basis length is not finite");
			}
		}

		for (std::size_t left = 0; left < 3; ++left) {
			for (std::size_t right = left + 1; right < 3; ++right) {
				if (lengths[left] == 0 || lengths[right] == 0) {
					continue;
				}

				double dot = 0;
				for (std::size_t row = 0; row < 3; ++row) {
					dot += (matrix[left * 4 + row] / lengths[left]) *
					    (matrix[right * 4 + row] / lengths[right]);
				}
				if (std::abs(dot) > s_unit_tolerance) {
					ModelError(pointer, "matrix contains shear and is not decomposable to TRS");
				}
			}
		}
	}

	/** @brief Preserves the matrix/TRS source branch and supplies the defined TRS defaults. */
	Record DecodeTransform(Json const& node, std::string_view pointer) {
		if (node.contains("matrix")) {
			if (node.contains("translation") || node.contains("rotation") ||
			    node.contains("scale")) {
				ModelError(pointer, "matrix and TRS properties are mutually exclusive");
			}

			auto const source = Numbers(node.at("matrix"), 16, Pointer(pointer, "matrix"));
			ValidateMatrix(source, Pointer(pointer, "matrix"));

			std::array<double, 16> row_major{};
			for (std::size_t row = 0; row < 4; ++row) {
				for (std::size_t column = 0; column < 4; ++column) {
					row_major[row * 4 + column] = source[column * 4 + row];
				}
			}

			return Record{{"kind", {std::string{"matrix"}}}, {"matrix", NumericArray(row_major)}};
		}

		auto const translation = OptionalNumbers(node, "translation", {0, 0, 0}, pointer);
		auto const rotation = OptionalNumbers(node, "rotation", {0, 0, 0, 1}, pointer);
		auto const scale = OptionalNumbers(node, "scale", {1, 1, 1}, pointer);

		double squared_length = 0;
		for (double component : rotation) {
			if (component < -1 || component > 1) {
				ModelError(
				    Pointer(pointer, "rotation"),
				    "quaternion components must be between -1 and 1"
				);
			}
			squared_length += component * component;
		}
		if (std::abs(std::sqrt(squared_length) - 1) > s_unit_tolerance) {
			ModelError(
			    Pointer(pointer, "rotation"),
			    "rotation quaternion is not a unit quaternion"
			);
		}

		return Record{
		    {"kind", {std::string{"trs"}}},
		    {"translation", NumericArray(translation)},
		    {"rotation", NumericArray(rotation)},
		    {"scale", NumericArray(scale)}
		};
	}

	/** @brief Returns decoded nodes together with the validated parent relation needed by scenes. */
	struct NodeResults {
		Values records;                   ///< Owned node records in source order.
		std::vector<std::size_t> parents; ///< Node count denotes an absent parent.
	};

	/** @brief Validates every node, unique parent ownership and all hierarchy components. */
	NodeResults ModelInput::LoadNodes() {
		auto const& source = List(this->root, "nodes");
		auto const mesh_count = List(this->root, "meshes").size();

		NodeResults result;
		result.records.reserve(source.size());
		result.parents.assign(source.size(), source.size());

		for (std::size_t index = 0; index < source.size(); ++index) {
			auto const pointer = ElementPointer("/nodes", index);
			auto const& object = source[index];

			CheckObject(
			    object,
			    pointer,
			    {"name",
				 "mesh",
				 "children",
				 "matrix",
				 "translation",
				 "rotation",
				 "scale",
				 "skin",
				 "camera",
				 "weights"},
			    this->raw_metadata,
			    this->metadata
			);

			for (auto const* unsupported : {"skin", "camera", "weights"}) {
				if (object.contains(unsupported)) {
					ModelError(
					    Pointer(pointer, unsupported),
					    "node skin, camera and morph weights are unsupported"
					);
				}
			}

			Record node;
			CopyName(object, node);

			if (object.contains("mesh")) {
				auto const mesh =
				    Reference(object.at("mesh"), mesh_count, Pointer(pointer, "mesh"));
				node.push_back({"mesh", {static_cast<std::int64_t>(mesh)}});
			}

			Values children;
			if (object.contains("children")) {
				auto const children_pointer = Pointer(pointer, "children");
				auto const& child_indices = object.at("children");
				if (!child_indices.is_array()) {
					ModelError(children_pointer, "children must be an array");
				}

				children.reserve(child_indices.size());
				for (
				    std::size_t child_index = 0; child_index < child_indices.size(); ++child_index
				) {
					auto const child_pointer = ElementPointer(children_pointer, child_index);
					auto const child =
					    Reference(child_indices[child_index], source.size(), child_pointer);

					if (child == index) {
						ModelError(child_pointer, "node cannot be its own child");
					}
					if (result.parents[child] != source.size()) {
						ModelError(child_pointer, "node is repeated or has multiple parents");
					}
					result.parents[child] = index;
					children.push_back({static_cast<std::int64_t>(child)});
				}
			}

			auto transform = DecodeTransform(object, pointer);
			node.push_back({"children", {std::move(children)}});
			node.push_back({"transform", {std::move(transform)}});
			result.records.push_back({std::move(node)});
		}

		/** @brief Traversal from every root detects cycles even outside all scenes. */
		std::vector<std::size_t> pending;
		pending.reserve(source.size());
		for (std::size_t index = 0; index < source.size(); ++index) {
			if (result.parents[index] == source.size()) {
				pending.push_back(index);
			}
		}

		std::size_t visited = 0;
		while (!pending.empty()) {
			auto const index = pending.back();
			pending.pop_back();
			++visited;

			auto const& object = source[index];
			if (object.contains("children")) {
				for (auto const& child : object.at("children")) {
					pending.push_back(Unsigned(child, "/nodes"));
				}
			}
		}

		if (visited != source.size()) {
			ModelError("/nodes", "node hierarchy contains a cycle");
		}
		return result;
	}

	/** @brief Preserves every scene and requires each referenced root to have no parent. */
	Values ModelInput::LoadScenes(NodeResults const& nodes) {
		auto const& source = List(this->root, "scenes");
		auto const node_count = nodes.records.size();
		Values result;
		result.reserve(source.size());

		for (std::size_t index = 0; index < source.size(); ++index) {
			auto const pointer = ElementPointer("/scenes", index);
			auto const& object = source[index];

			CheckObject(object, pointer, {"name", "nodes"}, this->raw_metadata, this->metadata);

			Record scene;
			CopyName(object, scene);
			Values roots;

			if (object.contains("nodes")) {
				auto const roots_pointer = Pointer(pointer, "nodes");
				auto const& source_roots = object.at("nodes");
				if (!source_roots.is_array()) {
					ModelError(roots_pointer, "scene nodes must be an array");
				}

				std::unordered_set<std::size_t> unique_roots;
				roots.reserve(source_roots.size());

				for (std::size_t root_index = 0; root_index < source_roots.size(); ++root_index) {
					auto const root_pointer = ElementPointer(roots_pointer, root_index);
					auto const node = Reference(source_roots[root_index], node_count, root_pointer);

					if (nodes.parents[node] != node_count) {
						ModelError(root_pointer, "scene root node has a parent");
					}
					if (!unique_roots.insert(node).second) {
						ModelError(root_pointer, "scene contains a repeated root node");
					}
					roots.push_back({static_cast<std::int64_t>(node)});
				}
			}

			scene.push_back({"nodes", {std::move(roots)}});
			result.push_back({std::move(scene)});
		}
		return result;
	}

	/** @brief Validates the root feature scope before loading any external dependency. */
	void ModelInput::ValidateRoot() {
		CheckObject(
		    this->root,
		    "",
		    {"asset",
			 "scene",
			 "scenes",
			 "nodes",
			 "meshes",
			 "materials",
			 "textures",
			 "images",
			 "samplers",
			 "buffers",
			 "bufferViews",
			 "accessors",
			 "skins",
			 "animations",
			 "cameras",
			 "extensionsUsed",
			 "extensionsRequired"},
		    this->raw_metadata,
		    this->metadata
		);

		for (
		    auto const* name :
		    {"scenes",
			 "nodes",
			 "meshes",
			 "materials",
			 "textures",
			 "images",
			 "samplers",
			 "buffers",
			 "bufferViews",
			 "accessors"}
		) {
			List(this->root, name);
		}

		for (auto const* name : {"skins", "animations", "cameras"}) {
			if (!List(this->root, name).empty()) {
				ModelError(Pointer("", name), "skins, animations and cameras are unsupported");
			}
		}

		for (auto const* name : {"extensionsUsed", "extensionsRequired"}) {
			if (!List(this->root, name).empty()) {
				ModelError(
				    Pointer("", name),
				    "all declared extensions, including optional extensions, are unsupported"
				);
			}
		}
	}

	/** @brief Validates the exact supported asset version and copies defined asset fields. */
	Record ModelInput::LoadAsset() {
		auto const& asset = Required(this->root, "asset", "");
		CheckObject(
		    asset,
		    "/asset",
		    {"version", "minVersion", "generator", "copyright"},
		    this->raw_metadata,
		    this->metadata
		);

		if (Text(Required(asset, "version", "/asset"), "/asset/version") != "2.0") {
			ModelError("/asset/version", "asset.version must be exactly 2.0");
		}

		Record result{{"version", {std::string{"2.0"}}}};

		if (asset.contains("minVersion")) {
			auto const& minimum = Text(asset.at("minVersion"), "/asset/minVersion");
			if (minimum != "2.0") {
				ModelError("/asset/minVersion", "asset.minVersion must be exactly 2.0");
			}
			result.push_back({"min_version", {std::string_view{minimum}}});
		}
		if (asset.contains("generator")) {
			result.push_back(
			    {"generator", {std::string_view{Text(asset.at("generator"), "/asset/generator")}}}
			);
		}
		if (asset.contains("copyright")) {
			result.push_back(
			    {"copyright", {std::string_view{Text(asset.at("copyright"), "/asset/copyright")}}}
			);
		}
		return result;
	}
} // namespace

namespace fyuu_engine::scripting {
	/** @brief Decodes the supported static glTF 2 or GLB 2 subset into owned script data.
	 * @param encoded_model_bytes Complete nonempty encoded input, never a path.
	 * @param format Exactly gltf2 or glb2.
	 * @param ReadExternalFile Required synchronous reader of already URI-decoded relative paths.
	 * @return A string-keyed record using explicit arrays and zero-based glTF object references.
	 * @throws std::invalid_argument If input is malformed, unsupported or semantically invalid.
	 * @throws std::length_error If a size or offset cannot be represented safely.
	 * @throws std::runtime_error If an external reader fails; its original cause remains nested.
	 * @note Performs no disk, network, resource-manager, renderer or SDK object operations.
	 * All borrowed input, JSON spans and callbacks remain confined to this call.
	 */
	Value DecodeModel(
	    std::string_view encoded_model_bytes,
	    std::string_view format,
	    std::function<std::string(std::string_view)> const& ReadExternalFile
	) {
		if (!ReadExternalFile) {
			ModelError("/", "ReadExternalFile must be a nonempty synchronous callback");
		}

		auto const chunks = ReadChunks(encoded_model_bytes, format);
		auto json_text = chunks.json;

		/** @brief A UTF-8 BOM is an encoding marker, not part of a metadata value. */
		if (json_text.starts_with(std::string_view{"\xef\xbb\xbf", 3})) {
			json_text.remove_prefix(3);
		}

		RequireUtf8(json_text, "/");
		if (json_text.empty() || json_text.find('\0') != std::string_view::npos) {
			ModelError("/", "JSON input is empty or contains a literal NUL byte");
		}

		Json root;
		try {
			root = Json::parse(json_text.begin(), json_text.end());
		} catch (Json::exception const& error) {
			ModelError("/", std::string{"invalid glTF JSON: "} + error.what());
		}

		if (!root.is_object()) {
			ModelError("/", "glTF root must be an object");
		}

		auto const raw_metadata = IndexRawMetadata(json_text);
		ModelInput input{root, raw_metadata, {}, {}, {}, {}};

		input.ValidateRoot();
		auto asset = input.LoadAsset();

		input.LoadBuffers(chunks, format, ReadExternalFile);
		input.LoadViews();
		input.LoadAccessors();

		auto samplers = input.LoadSamplers();
		auto images = input.LoadImages(ReadExternalFile);
		auto textures = input.LoadTextures();
		auto materials = input.LoadMaterials();
		auto meshes = input.LoadMeshes(materials);
		auto nodes = input.LoadNodes();
		auto scenes = input.LoadScenes(nodes);

		std::optional<std::size_t> default_scene;
		if (root.contains("scene")) {
			default_scene = Reference(root.at("scene"), scenes.size(), "/scene");
		}

		Record result{
		    {"format", {std::string{format}}},
		    {"asset", {std::move(asset)}},
		    {"scenes", {std::move(scenes)}},
		    {"nodes", {std::move(nodes.records)}},
		    {"meshes", {std::move(meshes)}},
		    {"materials", {std::move(materials.records)}},
		    {"textures", {std::move(textures)}},
		    {"images", {std::move(images)}},
		    {"samplers", {std::move(samplers)}},
		    {"metadata", {std::move(input.metadata)}}
		};

		if (default_scene) {
			result.push_back({"default_scene", {static_cast<std::int64_t>(*default_scene)}});
		}

		return {std::move(result)};
	}
} // namespace fyuu_engine::scripting
