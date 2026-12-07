module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <memory>
#endif // !defined(__cpp_lib_modules)

module fyuu_engine:updates;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :configuration;
import plastic;

namespace fyuu_engine {

	/** @brief Receives simulation updates from the owning update worker. */
	class UpdateTarget {
	public:
		virtual ~UpdateTarget() = default;
		virtual void Update(float seconds) = 0;
	};

	/** @brief Owns the fixed-step worker and its hidden inline implementation. */
	class UpdateWorker {
	private:
		struct Data;
		plastic::FastPimpl<Data, 128u> m_impl;
		Subsystem m_enabled;

	public:
		/** @brief Starts the fixed-step worker for selected simulation subsystems. */
		UpdateWorker(
		    Subsystem enabled,
		    PhysicsOptions const* physics,
		    AnimationOptions const* animation
		);

		UpdateWorker(UpdateWorker const&) = delete;
		UpdateWorker& operator=(UpdateWorker const&) = delete;
		UpdateWorker(UpdateWorker&&) noexcept;
		UpdateWorker& operator=(UpdateWorker&&) noexcept = delete;
		~UpdateWorker() noexcept;

		/** @brief Reports whether a selected update domain is currently accepting owners. */
		bool Enabled(Subsystem subsystem) const noexcept;

		/** @brief Requires an enabled subsystem before creating its native resources. */
		void Require(Subsystem subsystem) const;

		/** @brief Admits a weak target; caller ownership controls lifetime. */
		void Register(Subsystem subsystem, std::shared_ptr<UpdateTarget> const& target);
	};

} // namespace fyuu_engine
