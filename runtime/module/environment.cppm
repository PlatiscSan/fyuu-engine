module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <variant>
#endif
export module fyuu_engine:environment;
export import :world_types;
import :materials;
#if defined(__cpp_lib_modules)
import std;
#endif
export namespace fyuu_engine {
	/** @brief Linear RGB radiance from the world +Z sky and -Z ground hemispheres. */
	struct HemisphereEnvironment {
		Vector3 sky_radiance{.35f, .45f, .65f};
		Vector3 ground_radiance{.08f, .07f, .05f};
	};
	/** @brief Owns a 2:1 equirectangular environment image; rotation is about world +Z in radians.
	 * @note Image format and mip payloads follow TextureDescriptor; float formats store linear HDR radiance.
	 */
	struct ImageEnvironment {
		TextureDescriptor radiance;
		float intensity = 1.0f;
		float rotation = 0.0f;
	};
	/** @brief Owns indirect-lighting configuration independently of visible sky and directional lights. */
	struct Environment {
		std::variant<HemisphereEnvironment, ImageEnvironment> lighting;
		/** @brief Rejects nonfinite or negative radiance/intensity, invalid images and nonfinite rotation. */
		void Validate() const;
	};
} // namespace fyuu_engine
