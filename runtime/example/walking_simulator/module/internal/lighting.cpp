module walking_simulator:lighting;

namespace walking_simulator {

	/** @brief Reads the Renderer-owned lighting block shared by all views and lit materials. */
	inline constexpr unsigned char s_world_lighting_shader[]{
#if defined(FYUU_EXAMPLE_HAS_EMBED)
#embed "../../shader/world_lighting.slang"
#else
#include "world_lighting.slang.bytes"
#endif
	};
	/** @brief Shares continuous meadow coverage, dry patches and worn path edges between soil and blades. */
	inline constexpr unsigned char s_meadow_shader[]{
#if defined(FYUU_EXAMPLE_HAS_EMBED)
#embed "../../shader/meadow.slang"
#else
#include "meadow.slang.bytes"
#endif
	};

} // namespace walking_simulator
