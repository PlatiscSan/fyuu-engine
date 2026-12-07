module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <vector>

#include <algorithm>

#include <string>

#include <tuple>

#include <variant>
#endif
module fyuu_engine:material_layout;
import :materials;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine {
	/** @brief Extracts binding slots and immutable sampler state for material comparison and hashing. */
	inline auto BindingFields(MaterialTextureBinding const& binding) noexcept {
		auto const& sampler = binding.sampler;
		return std::tuple{
		    binding.space,
		    binding.texture_slot,
		    binding.sampler_slot,
		    binding.array_element,
		    binding.combined,
		    sampler.address_mode_u,
		    sampler.address_mode_v,
		    sampler.address_mode_w,
		    sampler.mag_filter,
		    sampler.min_filter,
		    sampler.mipmap_filter,
		    sampler.max_anisotropy,
		    sampler.compare_function,
		    sampler.min_lod,
		    sampler.max_lod
		};
	}

	/** @brief Reports whether two materials can use the same pipeline, texture storage and bindings. */
	inline bool SameMaterialLayout(
	    MaterialDescriptor const& left,
	    MaterialDescriptor const& right
	) noexcept {
		return left.shader_source == right.shader_source &&
		    left.geometry_stage == right.geometry_stage &&
		    left.fragment_entry == right.fragment_entry && left.attributes == right.attributes &&
		    left.cull_mode == right.cull_mode &&
		    std::ranges::equal(left.textures, right.textures, [](auto const& a, auto const& b) {
			    return BindingFields(a) == BindingFields(b) &&
			        a.texture.width == b.texture.width && a.texture.height == b.texture.height &&
			        a.texture.format == b.texture.format && a.texture.mip_levels == b.texture.mip_levels;
		    });
	}

	/** @brief Validates the replacement and reuses texel storage when the layout matches. */
	inline std::size_t StoreMaterial(
	    MaterialDescriptor& destination,
	    MaterialDescriptor const& source,
	    std::size_t previous_hash
	) {
		source.Validate();
		auto const hash = source.ContentHash();
		if (hash == previous_hash && destination == source) {
			return hash;
		}
		if (SameMaterialLayout(destination, source)) {
			for (std::size_t i = 0; i < source.textures.size(); ++i) {
				std::ranges::copy(
				    source.textures[i].texture.pixels,
				    destination.textures[i].texture.pixels.begin()
				);
			}
		} else {
			destination = MaterialDescriptor{source};
		}
		return hash;
	}
} // namespace fyuu_engine
