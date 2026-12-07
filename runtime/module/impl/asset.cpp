module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>
#include <utility>

#include <cstdint>

#include <vector>

#include <mutex>

#include <shared_mutex>

#include <variant>

#include <string_view>

#include <span>
#endif

module fyuu_engine;
import :asset_package;
import :asset_registry;
import :asset_data;
import :script_values;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine {
	Asset::Asset(AssetRegistry* registry, std::uint64_t entity) noexcept :
	    m_registry{registry}, m_entity{entity} {
	}

	Asset::Asset(Asset&& other) noexcept :
	    m_registry{std::exchange(other.m_registry, nullptr)},
	    m_entity{std::exchange(other.m_entity, 0)} {
	}

	Asset& Asset::operator=(Asset&& other) noexcept {
		if (this != &other) {
			m_registry = std::exchange(other.m_registry, nullptr);
			m_entity = std::exchange(other.m_entity, 0);
		}
		return *this;
	}

	Value Asset::Get(std::string_view name) const {
		if (!m_registry) {
			throw std::logic_error{"Asset is empty after ownership transfer"};
		}
		auto& registry = *m_registry;
		std::shared_lock pin{registry.mutex};
		auto& data = registry.Require<AssetData>(static_cast<AssetEntity>(m_entity));
		std::lock_guard lock{data.mutex};
		return data.RequireProperty(name);
	}

	void Asset::Set(std::string_view name, Value const& value) {
		if (!m_registry) {
			throw std::logic_error{"Asset is empty after ownership transfer"};
		}
		auto& registry = *m_registry;
		std::shared_lock pin{registry.mutex};
		auto& data = registry.Require<AssetData>(static_cast<AssetEntity>(m_entity));
		std::lock_guard lock{data.mutex};
		data.SetProperty(name, value);
	}

	std::vector<Value> Asset::Invoke(
	    std::string_view function,
	    std::span<Value const> arguments
	) {
		if (!m_registry) {
			throw std::logic_error{"Asset is empty after ownership transfer"};
		}
		auto& registry = *m_registry;
		std::shared_lock pin{registry.mutex};
		auto const entity = static_cast<AssetEntity>(m_entity);
		auto& data = registry.Require<AssetData>(entity);
		auto const& registration = registry.Require<AssetRegistration>(entity);
		auto const* package_data = &registry.Require<AssetPackageData>(registration.package);
		std::lock_guard lock{data.mutex};
		return data.Invoke(function, arguments, package_data);
	}
} // namespace fyuu_engine
