module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>

#include <algorithm>
#include <functional>

#include <string>

#include <cmath>
#include <limits>

#include <cstdint>
#include <tuple>

#include <array>

#include <variant>

#include <string_view>

#endif

module fyuu_engine;
import :materials;
import :material_layout;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine {
	void MaterialDescriptor::Validate() const {
		auto const& descriptor = *this;
		auto ValidName = [](std::string_view value) {
			return !value.empty() && value.find('\0') == std::string_view::npos;
		};
		if (!ValidName(shader_source) || !ValidName(fragment_entry)) {
			throw std::invalid_argument{
			    "Material source and Fragment entry must be nonempty and contain no null character"
			};
		}
		std::visit(
		    [&](auto const& stage) {
			    if (!ValidName(stage.entry)) {
				    throw std::invalid_argument{"Material geometry entry is invalid"};
			    }
			    if constexpr (requires { stage.task_entry; }) {
				    if (stage.task_entry.find('\0') != std::string::npos ||
					    stage.triangles_per_group == 0) {
					    throw std::invalid_argument{"Mesh requires a valid Task entry and a "
						                            "positive triangle workgroup size"};
				    }
			    }
		    },
		    geometry_stage
		);
		std::array<bool, 6> seen_attributes{};
		for (auto attribute : descriptor.attributes) {
			auto index = static_cast<std::size_t>(attribute);
			if (index >= seen_attributes.size() || seen_attributes[index]) {
				throw std::invalid_argument{"Material vertex inputs are invalid or duplicated"};
			}
			seen_attributes[index] = true;
		}
		if (!seen_attributes[0]) {
			throw std::invalid_argument{"Material vertex inputs must include Position"};
		}
		if (descriptor.cull_mode != fyuu_engine::CullMode::None &&
		    descriptor.cull_mode != fyuu_engine::CullMode::Front &&
		    descriptor.cull_mode != fyuu_engine::CullMode::Back) {
			throw std::invalid_argument{"Invalid material cull mode"};
		}
		for (std::size_t i = 0; i < descriptor.textures.size(); ++i) {
			auto const& binding = descriptor.textures[i];
			if (std::holds_alternative<MaterialMeshStage>(geometry_stage) && binding.space == 1) {
				throw std::invalid_argument{"Mesh material space 1 is reserved for geometry"};
			}
			auto const& sampler = binding.sampler;
			auto ValidAddress = [](fyuu_engine::AddressMode value) {
				return value == fyuu_engine::AddressMode::Repeat ||
				    value == fyuu_engine::AddressMode::ClampToEdge ||
				    value == fyuu_engine::AddressMode::MirroredRepeat;
			};
			auto ValidFilter = [](fyuu_engine::FilterMode value) {
				return value == fyuu_engine::FilterMode::Nearest ||
				    value == fyuu_engine::FilterMode::Linear;
			};
			if (!ValidAddress(sampler.address_mode_u) || !ValidAddress(sampler.address_mode_v) ||
			    !ValidAddress(sampler.address_mode_w) || !ValidFilter(sampler.mag_filter) ||
			    !ValidFilter(sampler.min_filter) ||
			    (sampler.mipmap_filter != fyuu_engine::MipmapFilterMode::Nearest &&
			     sampler.mipmap_filter != fyuu_engine::MipmapFilterMode::Linear) ||
			    sampler.max_anisotropy < 1 || sampler.max_anisotropy > 16 ||
			    sampler.compare_function != fyuu_engine::CompareFunction::Unknown ||
			    !std::isfinite(sampler.min_lod) || !std::isfinite(sampler.max_lod) ||
			    sampler.min_lod < 0 || sampler.max_lod < sampler.min_lod) {
				throw std::invalid_argument{"Invalid color-texture sampler parameters"};
			}
			binding.texture.Validate();
			if (!binding.combined && binding.texture_slot == binding.sampler_slot) {
				throw std::invalid_argument{
				    "Material requires valid textures and distinct separate binding slots"
				};
			}
			for (std::size_t j = 0; j < i; ++j) {
				auto const& other = descriptor.textures[j];
				if (binding.space != other.space || binding.array_element != other.array_element) {
					continue;
				}
				if (binding.texture_slot == other.texture_slot ||
				    (!other.combined && binding.texture_slot == other.sampler_slot) ||
				    (!binding.combined &&
				     (binding.sampler_slot == other.texture_slot ||
				      (!other.combined && binding.sampler_slot == other.sampler_slot)))) {
					throw std::invalid_argument{"Material resource bindings overlap"};
				}
			}
		}
	}
	std::size_t TextureDescriptor::TexelSize() const {
		using enum fyuu_engine::ResourceFlagBits;
		switch (format) {
			case R8G8B8A8Unorm:
			case R8G8B8A8Srgb:
				return 4;
			case R16G16B16A16Float:
				return 8;
			case R32G32B32A32Float:
				return 16;
			default:
				throw std::invalid_argument{"Unsupported texture format"};
		}
	}
	void TextureDescriptor::Validate() const {
		auto const texel_size = TexelSize();
		if (width == 0 || height == 0 || mip_levels == 0) {
			throw std::invalid_argument{"Texture dimensions and mip count must be positive"};
		}
		std::size_t size = 0;
		auto w = width, h = height;
		for (std::uint32_t level = 0; level < mip_levels; ++level) {
			if (std::size_t(w) > std::numeric_limits<std::size_t>::max() / texel_size / h) {
				throw std::length_error{"Texture mip byte count overflows"};
			}
			auto const bytes = std::size_t(w) * h * texel_size;
			if (bytes > std::numeric_limits<std::size_t>::max() - size) {
				throw std::length_error{"Texture byte count overflows"};
			}
			size += bytes;
			if (level + 1 < mip_levels && w == 1 && h == 1) {
				throw std::invalid_argument{"Texture mip count exceeds its dimensions"};
			}
			w = std::max(1u, w / 2);
			h = std::max(1u, h / 2);
		}
		if (pixels.size() != size) {
			throw std::invalid_argument{
			    "Texture payload does not match its format, dimensions and mip count"
			};
		}
	}
	std::size_t TextureDescriptor::ContentHash() const noexcept {
		std::size_t hash = 0;
		if (!pixels.empty()) {
			hash = std::hash<std::string_view>{}(
			    {reinterpret_cast<char const*>(pixels.data()), pixels.size()}
			);
		}
		for (
		    auto field :
		    {std::size_t(width), std::size_t(height), std::size_t(format), std::size_t(mip_levels)}
		) {
			hash ^= field + 0x9e3779b9u + (hash << 6) + (hash >> 2);
		}
		return hash;
	}
	std::size_t MaterialDescriptor::ContentHash() const noexcept {
		std::size_t hash = 0;
		auto Combine = [&]<class Value>(Value value) {
			hash ^= std::hash<Value>{}(value) + 0x9e3779b9u + (hash << 6) + (hash >> 2);
		};
		Combine(std::string_view{shader_source});
		Combine(geometry_stage.index());
		std::visit(
		    [&](auto const& stage) {
			    Combine(std::string_view{stage.entry});
			    if constexpr (requires { stage.task_entry; }) {
				    Combine(std::string_view{stage.task_entry});
				    Combine(stage.triangles_per_group);
			    }
		    },
		    geometry_stage
		);
		Combine(std::string_view{fragment_entry});
		Combine(cull_mode);
		Combine(attributes.size());
		for (auto attribute : attributes) {
			Combine(attribute);
		}
		Combine(textures.size());
		for (auto const& binding : textures) {
			Combine(binding.texture.ContentHash());
			std::apply(
			    [&](auto... fields) {
				    (Combine(fields), ...);
			    },
			    BindingFields(binding)
			);
		}
		return hash;
	}
	bool MaterialDescriptor::operator==(MaterialDescriptor const& other) const noexcept {
		return SameMaterialLayout(*this, other) &&
		    std::ranges::equal(textures, other.textures, [](auto const& a, auto const& b) {
			    return a.texture.pixels == b.texture.pixels;
		    });
	}
} // namespace fyuu_engine
