module;
#include <SDL3/SDL.h>
#if defined(__APPLE__)
#include <SDL3/SDL_metal.h>
#endif
#include <PerlinNoise.hpp>
module walking_simulator;
import fyuu_engine;
import :app;
import :terrain;
import :environment;
import :grass;
import :forest;
import :props;
import :player;

namespace walking_simulator {

	/** @brief Builds every placement the session renders before the first frame is submitted. */
	Application::Application(fyuu_engine::Runtime& runtime, ApplicationOptions const& options) :
	    m_options{options}, m_perlin{options.seed}, m_window{CreateWindow()}
#if defined(__APPLE__)
	    ,
	    m_metal_view(CreateMetalView(m_window.get()))
#endif
	    ,
	    m_native_window(NativeWindowFromSDL(
	        m_window.get()
#if defined(__APPLE__)
	            ,
	    m_metal_view.get()
#endif
	    )),
	    m_renderer{runtime.CreateRenderer(options.backend)},
	    m_world(
	        runtime.CreateWorld(
	        fyuu_engine::Vector3{0, 0, -9.81f},
	        fyuu_engine::Environment{fyuu_engine::HemisphereEnvironment{
	            /** @brief Cool skylight and warm meadow bounce fill surfaces away from the sun. */
	            .sky_radiance = {.53f, .65f, .82f},
	            .ground_radiance = {.47f, .40f, .29f}
	        }},
	        32
	        )
	    ),
	    m_sun(CreateSun(m_world)), m_terrain(CreateTerrain(m_world, m_perlin)),
	    m_grass(CreateGrass(m_world, m_perlin, m_renderer.GetBackend(), GrassMode::Auto)),
	    m_trees(CreateForest(m_world, m_perlin, options.seed)),
	    m_windmill(CreateWindmill(m_world, m_perlin)), m_sky(CreateSky(m_world)),
	    m_boundaries(CreateBoundaries(m_world)), m_walker(CreateWalker(m_world, m_perlin)) {
	}

} // namespace walking_simulator
