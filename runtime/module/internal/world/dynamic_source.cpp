module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <utility>

#include <vector>

#include <system_error>

#include <filesystem>
#endif
#include <boost/scope/unique_resource.hpp>
module fyuu_engine:dynamic_source;
import :configuration;
import :world_types;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::world {
	/** @brief Owns one Runtime's cache directory and admission to the shared record worker. */
	class GeometryRecords {
	private:
		std::filesystem::path m_directory;

		explicit GeometryRecords(std::filesystem::path&& directory) noexcept :
		    m_directory{std::move(directory)} {
		}

	public:
		/** @brief Prepares a Runtime's cache and acquires the record worker. */
		[[nodiscard]] static GeometryRecords Open(RuntimeDescriptor const& descriptor);

		GeometryRecords(GeometryRecords const&) = delete;
		GeometryRecords& operator=(GeometryRecords const&) = delete;
		GeometryRecords(GeometryRecords&& other) noexcept :
		    m_directory{std::move(other.m_directory)} {
			other.m_directory.clear();
		}
		/** @brief Drains accepted writes when the last Runtime retires. */
		~GeometryRecords();

		/** @brief Borrows the immutable cache path until the owning Runtime retires. */
		[[nodiscard]] std::filesystem::path const& Directory() const noexcept {
			return m_directory;
		}
	};

	/** @brief Removes the private initial-source file when its dynamic placement's final owner retires. */
	struct DynamicSourceDeleter {
		void operator()(std::filesystem::path const& path) const noexcept {
			std::error_code ignored;
			std::filesystem::remove(path, ignored);
		}
	};
	/** @brief Owns a disk-backed immutable creation source, independently of mutable GPU contents. */
	using DynamicGeometrySource =
	    boost::scope::unique_resource<std::filesystem::path, DynamicSourceDeleter>;
	/** @brief Persists and verifies initial geometry, indices and capacities in the Runtime geometry cache directory. */
	DynamicGeometrySource StoreDynamicSource(
	    fyuu_engine::DynamicGeometryDescriptor const& descriptor,
	    std::filesystem::path const* record_directory
	);
	/** @brief Reads and verifies the immutable initial source without consulting pending or submitted updates. */
	std::vector<std::byte> ReadDynamicSource(DynamicGeometrySource const& source);
} // namespace fyuu_engine::world
