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
	/**
	 * \~english
	 * @brief Linear RGB radiance from the world +Z sky and -Z ground hemispheres.
	 * \~chinese
	 * @brief 世界空间 +Z 天空半球和 -Z 地面半球的线性 RGB 辐亮度。
	 * \~
	 */
	struct HemisphereEnvironment {
		Vector3 sky_radiance{.35f, .45f, .65f};
		Vector3 ground_radiance{.08f, .07f, .05f};
	};
	/**
	 * \~english
	 * @brief Owns a 2:1 equirectangular environment image; rotation is about world +Z in radians.
	 * @note Image format and mip payloads follow TextureDescriptor; float formats store linear HDR radiance.
	 * \~chinese
	 * @brief 持有宽高比为 2:1 的等距柱状投影环境图。绕世界 +Z 轴旋转，角度使用弧度。
	 * @note 图像格式和 mip 数据遵循 TextureDescriptor。浮点格式保存线性 HDR 辐亮度。
	 * \~
	 */
	struct ImageEnvironment {
		TextureDescriptor radiance;
		float intensity = 1.0f;
		float rotation = 0.0f;
	};
	/**
	 * \~english
	 * @brief Owns indirect-lighting configuration independently of visible sky and directional lights.
	 * \~chinese
	 * @brief 独立于可见天空和方向光持有间接光照配置。
	 * \~
	 */
	struct Environment {
		std::variant<HemisphereEnvironment, ImageEnvironment> lighting;
		/**
		 * \~english
		 * @brief Rejects nonfinite or negative radiance/intensity, invalid images and nonfinite rotation.
		 * \~chinese
		 * @brief 拒绝非有限或为负的辐亮度和强度、无效图像及非有限旋转值。
		 * \~
		 */
		void Validate() const;
	};
} // namespace fyuu_engine
