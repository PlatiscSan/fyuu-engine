module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <string>

#include <limits>

#include <cstdint>

#include <string_view>
#endif

#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_FAILURE_USERMSG
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_RESIZE_STATIC
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include <stb_image_resize2.h>

module fyuu_engine:script_image;
#if defined(__cpp_lib_modules)
import std;
#endif
import :script_values;

namespace {
	/** @brief Releases decoder-owned pixels through the matching third-party allocator. */
	struct ImagePixelsDeleter {
		void operator()(stbi_uc* pixels) const noexcept {
			stbi_image_free(pixels);
		}
	};

	/** @brief Checks native decoder dimensions and the complete tightly packed RGBA8 allocation. */
	std::size_t PixelBytes(std::int64_t width, std::int64_t height) {
		if (width <= 0 || height <= 0 || width > std::numeric_limits<int>::max() / 4 ||
		    height > std::numeric_limits<int>::max()) {
			throw std::invalid_argument{"Image dimensions must fit positive native integers"};
		}
		auto const row = static_cast<std::size_t>(width);
		if (row > std::numeric_limits<std::size_t>::max() / 4u ||
		    static_cast<std::size_t>(height) >
		        std::numeric_limits<std::size_t>::max() / (row * 4u)) {
			throw std::length_error{"RGBA8 image dimensions overflow the pixel byte count"};
		}
		return row * 4u * static_cast<std::size_t>(height);
	}

	/** @brief Decodes one network-order integer without assuming input alignment. */
	std::uint32_t ReadBigEndian(std::string_view bytes, std::size_t offset) {
		if (offset > bytes.size() || bytes.size() - offset < 4u) {
			throw std::invalid_argument{"Truncated PNG integer"};
		}
		std::uint32_t result = 0;
		for (std::size_t index = 0; index < 4u; ++index) {
			result = (result << 8u) | static_cast<unsigned char>(bytes[offset + index]);
		}
		return result;
	}

	/** @brief Validates PNG chunk checksums before passing compressed data to the decoder. */
	std::uint32_t PngChecksum(std::string_view bytes) noexcept {
		std::uint32_t crc = 0xffffffffu;
		for (auto const byte : bytes) {
			crc ^= static_cast<unsigned char>(byte);
			for (unsigned bit = 0; bit < 8u; ++bit) {
				crc = (crc >> 1u) ^ ((0u - (crc & 1u)) & 0xedb88320u);
			}
		}
		return ~crc;
	}

	/** @brief Rejects unsupported PNG representations, animations, bad checksums and truncated chunks. */
	void ValidatePng(std::string_view bytes) {
		std::size_t offset = 8u;
		bool header = false;
		bool data = false;
		bool end = false;
		while (offset < bytes.size()) {
			if (bytes.size() - offset < 12u) {
				throw std::invalid_argument{"Truncated PNG chunk"};
			}
			auto const size = static_cast<std::size_t>(ReadBigEndian(bytes, offset));
			if (size > bytes.size() - offset - 12u) {
				throw std::invalid_argument{"PNG chunk extends beyond its input"};
			}
			auto const type = bytes.substr(offset + 4u, 4u);
			if (PngChecksum(bytes.substr(offset + 4u, size + 4u)) !=
			    ReadBigEndian(bytes, offset + 8u + size)) {
				throw std::invalid_argument{"PNG chunk checksum does not match"};
			}
			if (!header && type != "IHDR") {
				throw std::invalid_argument{"PNG must begin with IHDR"};
			}
			if (type == "IHDR") {
				if (header || size != 13u) {
					throw std::invalid_argument{"PNG must contain exactly one valid IHDR"};
				}
				header = true;
				auto const depth = static_cast<unsigned char>(bytes[offset + 16u]);
				auto const color = static_cast<unsigned char>(bytes[offset + 17u]);
				if ((depth != 1u && depth != 2u && depth != 4u && depth != 8u) ||
				    (color != 0u && color != 2u && color != 3u && color != 4u && color != 6u) ||
				    (color != 0u && color != 3u && depth != 8u)) {
					throw std::invalid_argument{
					    "Only standard PNG images with 1/2/4/8-bit samples are supported"
					};
				}
				PixelBytes(ReadBigEndian(bytes, offset + 8u), ReadBigEndian(bytes, offset + 12u));
			} else if (type == "acTL" || type == "fcTL" || type == "fdAT" || type == "CgBI") {
				throw std::invalid_argument{
				    "Animated and nonstandard PNG encodings are not supported"
				};
			} else if (type == "IDAT") {
				data = true;
			} else if (type == "IEND") {
				if (size != 0u || !data || offset + 12u != bytes.size()) {
					throw std::invalid_argument{"Invalid PNG end chunk or trailing bytes"};
				}
				end = true;
				break;
			}
			offset += size + 12u;
		}
		if (!header || !data || !end) {
			throw std::invalid_argument{"PNG is missing its header, image data or end marker"};
		}
	}

	/** @brief Checks JPEG frame precision and components without accepting CMYK as RGB data. */
	void ValidateJpeg(std::string_view bytes) {
		if (!bytes.ends_with(std::string_view{"\xff\xd9", 2u})) {
			throw std::invalid_argument{"JPEG is missing its final end-of-image marker"};
		}
		std::size_t offset = 2u;
		while (offset < bytes.size()) {
			if (static_cast<unsigned char>(bytes[offset++]) != 0xffu) {
				throw std::invalid_argument{"Invalid JPEG marker"};
			}
			while (offset < bytes.size() && static_cast<unsigned char>(bytes[offset]) == 0xffu) {
				++offset;
			}
			if (offset == bytes.size()) {
				break;
			}
			auto const marker = static_cast<unsigned char>(bytes[offset++]);
			if (marker == 0xdau || marker == 0xd9u) {
				break;
			}
			if (marker == 0x01u || (marker >= 0xd0u && marker <= 0xd8u)) {
				continue;
			}
			if (bytes.size() - offset < 2u) {
				break;
			}
			auto const length = (static_cast<unsigned char>(bytes[offset]) << 8u) |
			    static_cast<unsigned char>(bytes[offset + 1u]);
			if (length < 2u || static_cast<std::size_t>(length) > bytes.size() - offset) {
				throw std::invalid_argument{"Truncated JPEG segment"};
			}
			if (marker >= 0xc0u && marker <= 0xcfu && marker != 0xc4u && marker != 0xc8u &&
			    marker != 0xccu) {
				if ((marker != 0xc0u && marker != 0xc1u && marker != 0xc2u) || length < 8u ||
				    static_cast<unsigned char>(bytes[offset + 2u]) != 8u ||
				    (bytes[offset + 7u] != 1 && bytes[offset + 7u] != 3)) {
					throw std::invalid_argument{
					    "Only 8-bit grayscale and three-component JPEG frames are supported"
					};
				}
				return;
			}
			offset += static_cast<std::size_t>(length);
		}
		throw std::invalid_argument{"JPEG has no supported image frame"};
	}
} // namespace

namespace fyuu_engine::scripting {
	/** @brief Decodes supported PNG/JPEG bytes into independently owned straight-alpha RGBA8 data. */
	Value DecodeImage(std::string_view encoded) {
		if (encoded.empty() ||
		    encoded.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
			throw std::invalid_argument{
			    "Encoded image is empty or exceeds the decoder's byte-count range"
			};
		}
		if (encoded.starts_with(std::string_view{"\x89PNG\r\n\x1a\n", 8u})) {
			ValidatePng(encoded);
		} else if (encoded.starts_with(std::string_view{"\xff\xd8", 2u})) {
			ValidateJpeg(encoded);
		} else {
			throw std::invalid_argument{"Only PNG and JPEG image bytes are supported"};
		}
		int width = 0;
		int height = 0;
		int channels = 0;
		std::unique_ptr<stbi_uc, ImagePixelsDeleter> pixels{stbi_load_from_memory(
		    reinterpret_cast<stbi_uc const*>(encoded.data()),
		    static_cast<int>(encoded.size()),
		    &width,
		    &height,
		    &channels,
		    STBI_rgb_alpha
		)};
		if (!pixels) {
			auto const* reason = stbi_failure_reason();
			throw std::runtime_error{
			    std::string{"Image decoding failed: "} +
			    (reason ? reason : "unreported decoder error")
			};
		}
		auto const size = PixelBytes(width, height);
		return {std::vector<ScriptTableEntry>{
		    {std::string{"pixels"},
			 Value{std::string{reinterpret_cast<char const*>(pixels.get()), size}}},
		    {std::string{"width"}, Value{static_cast<std::int64_t>(width)}},
		    {std::string{"height"}, Value{static_cast<std::int64_t>(height)}}
		}};
	}

	/** @brief Resamples RGBA8 with explicit RGB transfer space and linear, non-premultiplied alpha. */
	std::string ResizeImage(
	    std::string_view pixels,
	    std::int64_t source_width,
	    std::int64_t source_height,
	    std::int64_t target_width,
	    std::int64_t target_height,
	    std::string_view color_space
	) {
		if (pixels.size() != PixelBytes(source_width, source_height)) {
			throw std::invalid_argument{"Pixel byte length does not match source dimensions"};
		}
		if (color_space != "srgb" && color_space != "linear") {
			throw std::invalid_argument{"Image color space must be srgb or linear"};
		}
		std::string output(PixelBytes(target_width, target_height), '\0');
		auto const* source = reinterpret_cast<unsigned char const*>(pixels.data());
		auto* target = reinterpret_cast<unsigned char*>(output.data());
		auto const* resized = color_space == "srgb" ? stbir_resize_uint8_srgb(
		                                                  source,
		                                                  static_cast<int>(source_width),
		                                                  static_cast<int>(source_height),
		                                                  0,
		                                                  target,
		                                                  static_cast<int>(target_width),
		                                                  static_cast<int>(target_height),
		                                                  0,
		                                                  STBIR_RGBA
		                                              ) :
		                                              stbir_resize_uint8_linear(
		                                                  source,
		                                                  static_cast<int>(source_width),
		                                                  static_cast<int>(source_height),
		                                                  0,
		                                                  target,
		                                                  static_cast<int>(target_width),
		                                                  static_cast<int>(target_height),
		                                                  0,
		                                                  STBIR_RGBA
		                                              );
		if (!resized) {
			throw std::runtime_error{
			    "Image resampling could not produce the complete target image"
			};
		}
		return output;
	}
} // namespace fyuu_engine::scripting
