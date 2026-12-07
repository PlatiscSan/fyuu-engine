module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

#include <map>
#include <vector>

#include <algorithm>
#include <functional>

#include <limits>

#include <cstdint>

#include <array>
#include <unordered_map>

#include <optional>
#include <variant>

#include <span>
#endif
module fyuu_engine:render_materials;
import :materials;
import :material_layout;
import fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::rendering {
	/** @brief Retains a GPU image and the texels it will contain after its next successful upload. */
	struct CachedTexture {
		TextureDescriptor source;
		fyuu_rhi::Resource resource;
		std::size_t content_hash = 0;
		bool shared = true; ///< Makes this image eligible for content-based sharing.
		bool ready = false;
	};
	using TextureCache =
	    std::unordered_multimap<std::optional<std::size_t>, std::weak_ptr<CachedTexture>>;
	/** @brief One graph slot owns each shared GPU image exactly once, irrespective of its material bindings. */
	struct TextureBinding {
		std::shared_ptr<CachedTexture> cached;
		std::size_t resource;
	};
	using MaterialOwner = std::pair<std::uint64_t, std::uint64_t>;
	/** @brief Locates a shared material by content or a dynamic material by placement. */
	struct MaterialKey {
		std::size_t content;
		fyuu_rhi::ResourceFlagBits format;
		MaterialOwner owner{};
		bool operator==(MaterialKey const&) const = default;
	};
	/** @brief Hashes the material lookup key and attachment format. */
	struct MaterialHash {
		std::size_t operator()(MaterialKey const& key) const noexcept {
			auto hash = key.content ^ (std::size_t(key.format) * 0x9e3779b9u);
			for (auto field : {key.owner.first, key.owner.second}) {
				hash ^= std::hash<std::uint64_t>{}(field) + 0x9e3779b9u + (hash << 6) + (hash >> 2);
			}
			return hash;
		}
	};
	/** @brief Shader space reserved when a material declares the World lighting constant buffer. */
	inline constexpr std::uint32_t s_world_lighting_space = 2;
	/** @brief Owns one compiled material and its GPU textures between serialized graph executions. */
	struct CachedMaterial {
		MaterialDescriptor source{};
		std::shared_ptr<fyuu_rhi::Pipeline> pipeline; ///< Shared by bindings with compatible material definitions.
		std::vector<std::shared_ptr<CachedTexture>> textures;
		std::vector<std::pair<std::uint32_t, fyuu_rhi::PipelineResourceGroup>> groups;
		MaterialOwner owner{}; ///< Identifies the sole placement using this cache entry, when known.
		std::size_t content_hash = 0;
		std::size_t last_use = 0;
		bool dynamic = false;
		bool ready = false;
		bool world_lighting = false;
		bool receives_shadow = false;
	};
	using MaterialCache = std::unordered_multimap<MaterialKey, CachedMaterial, MaterialHash>;
	/** @brief Finds the exact definition prepared for this placement and attachment format. */
	inline CachedMaterial* FindMaterial(
	    MaterialCache& cache,
	    MaterialKey key,
	    MaterialOwner owner,
	    MaterialDescriptor const& source
	) {
		for (auto candidate : {MaterialKey{0, key.format, owner}, key}) {
			auto [first, last] = cache.equal_range(candidate);
			for (; first != last; ++first) {
				if (first->second.content_hash == key.content && first->second.source == source) {
					return &first->second;
				}
			}
		}
		return nullptr;
	}

	/** @brief Matches a texture hash and verifies equality to guard against hash collisions. */
	inline bool MatchesTexture(
	    CachedTexture const& cached,
	    TextureDescriptor const& source,
	    std::size_t hash
	) {
		return cached.content_hash == hash && cached.source == source;
	}

	/** @brief Schedules changed texels for upload and replaces images still shared by other bindings. */
	inline void UpdateMaterialPixels(
	    CachedMaterial& cached,
	    TextureCache& textures,
	    MaterialDescriptor const& source
	) {
		for (std::size_t i = 0; i < cached.textures.size(); ++i) {
			auto& texture = cached.textures[i];
			auto& image = *texture;
			auto const& next = source.textures[i].texture;
			auto const hash = next.ContentHash();
			if (MatchesTexture(image, next, hash)) {
				continue;
			}
			std::ranges::copy(next.pixels, cached.source.textures[i].texture.pixels.begin());
			if (texture.use_count() != 1) {
				texture = {};
				cached.ready = false;
				continue;
			}
			if (image.shared) {
				auto const [first, last] = textures.equal_range(image.content_hash);
				auto entry = std::find_if(first, last, [&image](auto const& item) {
					return item.second.lock().get() == &image;
				});
				if (entry == last) {
					throw std::logic_error{"Material texture is missing from its content cache"};
				}
				auto tracked = textures.extract(entry);
				tracked.key().reset();
				textures.insert(std::move(tracked));
				image.shared = false;
			}
			std::ranges::copy(next.pixels, image.source.pixels.begin());
			image.content_hash = hash;
			image.ready = false;
		}
	}

	/** @brief Creates independent bindings with the compatible pipeline and any unchanged images. */
	inline CachedMaterial& CacheMaterialBindings(
	    MaterialCache& cache,
	    MaterialKey key,
	    MaterialOwner owner,
	    MaterialDescriptor const& source,
	    CachedMaterial const* compatible
	) {
		CachedMaterial material{
		    .source = source,
		    .pipeline = compatible ? compatible->pipeline : nullptr,
		    .textures = {},
		    .groups = {},
		    .owner = owner,
	    .content_hash = key.content
		};
		if (compatible) {
			material.textures.resize(source.textures.size());
			for (std::size_t i = 0; i < source.textures.size(); ++i) {
				auto const& image = compatible->textures[i];
				auto const& next = source.textures[i].texture;
				if (MatchesTexture(*image, next, next.ContentHash())) {
					material.textures[i] = image;
				}
			}
		}
		return cache.emplace(key, std::move(material))->second;
	}

	/** @brief Retains compatible GPU resources across SetMaterial calls on a single placement. */
	inline CachedMaterial& CacheMaterial(
	    MaterialCache& cache,
	    TextureCache& textures,
	    MaterialKey key,
	    MaterialOwner owner,
	    MaterialDescriptor const& source,
	    std::size_t submission
	) {
		auto const placement_key = MaterialKey{0, key.format, owner};
		auto const [first, last] = cache.equal_range(placement_key);
		auto previous = std::find_if(first, last, [&](auto const& entry) {
			return SameMaterialLayout(entry.second.source, source);
		});
		if (previous == last) {
			auto [matching, end] = cache.equal_range(key);
			for (; matching != end; ++matching) {
				auto& cached = matching->second;
				if (cached.source == source) {
					if (cached.owner != owner) {
						cached.owner = {};
					}
					return cached;
				}
			}
			previous = cache.end();
			if (!source.textures.empty()) {
				previous = std::ranges::find_if(cache, [&](auto const& entry) {
					return entry.first.format == key.format && entry.second.owner == owner &&
					    entry.second.last_use != submission && entry.second.ready &&
					    SameMaterialLayout(entry.second.source, source);
				});
			}
		}
		if (previous == cache.end()) {
			auto compatible = cache.end();
			if (!source.textures.empty()) {
				compatible = std::ranges::find_if(cache, [&](auto const& entry) {
					return entry.first.format == key.format && entry.second.pipeline &&
					    entry.second.textures.size() == source.textures.size() &&
					    SameMaterialLayout(entry.second.source, source);
				});
			}
			return CacheMaterialBindings(
			    cache,
			    key,
			    owner,
			    source,
			    compatible == cache.end() ? nullptr : &compatible->second
			);
		}
		auto& cached = previous->second;
		if (cached.content_hash == key.content && cached.source == source) {
			return cached;
		}
		UpdateMaterialPixels(cached, textures, source);
		cached.content_hash = key.content;
		if (!cached.dynamic) {
			auto entry = cache.extract(previous);
			entry.key() = placement_key;
			entry.mapped().dynamic = true;
			return cache.insert(std::move(entry))->second;
		}
		return cached;
	}
	/** @brief Borrows one cache entry while graph slots temporarily own its RHI resources. */
	struct MaterialBinding {
		CachedMaterial* cached;
		std::size_t pipeline;
		bool owns_pipeline_slot;
		std::vector<std::size_t> textures;
		std::vector<std::pair<std::uint32_t, std::size_t>> groups;
		std::optional<std::size_t> lighting_group{};
	};
	/** @brief Compiles the material shader and fixed graphics state for the attachment format. */
	inline fyuu_rhi::Pipeline CreateMaterialPipeline(
	    fyuu_rhi::LogicalDevice& device,
	    fyuu_rhi::ResourceFlagBits format,
	    MaterialDescriptor const& source
	) {
		using namespace fyuu_rhi::pipeline;
		using enum fyuu_rhi::ResourceFlagBits;
		std::array modules{
		    SlangPipelineProgramDescriptor::Module{"fyuu_material", source.shader_source}
		};
		std::vector<SlangPipelineProgramDescriptor::EntryPoint> entries;
		if (auto* vertex = std::get_if<MaterialVertexStage>(&source.geometry_stage)) {
			entries.push_back({vertex->entry, Stage::Vertex});
		} else {
			auto const& mesh = std::get<MaterialMeshStage>(source.geometry_stage);
			if (!mesh.task_entry.empty()) {
				entries.push_back({mesh.task_entry, Stage::Task});
			}
			entries.push_back({mesh.entry, Stage::Mesh});
		}
		entries.push_back({source.fragment_entry, Stage::Fragment});
		std::array widths{12u, 12u, 8u, 16u, 12u, 4u};
		std::array formats{
		    R32G32B32Float,
		    R32G32B32Float,
		    R32G32Float,
		    R32G32B32A32Float,
		    R32G32B32Float,
		    R32Float
		};
		std::vector<VertexBufferLayout> buffers;
		std::vector<VertexAttribute> attributes;
		if (std::holds_alternative<MaterialVertexStage>(source.geometry_stage)) {
			for (auto input : source.attributes) {
				auto index = static_cast<std::uint32_t>(input);
				buffers.push_back({index, widths[index]});
				attributes.push_back(
				    {static_cast<std::uint32_t>(attributes.size()), index, 0, formats[index]}
				);
			}
		}
		std::array targets{ColorTargetState{.format = format, .blend = std::nullopt}};
		GraphicsPipelineDescriptor descriptor;
		descriptor.program.modules = modules;
		descriptor.program.entry_points = entries;
		descriptor.program.matrix_layout = SlangPipelineProgramDescriptor::MatrixLayout::RowMajor;
		descriptor.vertex = {buffers, attributes};
		descriptor.rasterization.cull_mode = source.cull_mode;
		descriptor.color_targets = targets;
		descriptor.depth_stencil = DepthStencilState{
		    .format = D32Float,
		    .depth_test_enabled = true,
		    .depth_write_enabled = true,
		    .depth_compare = CompareOperation::LessEqual
		};
		return device.CreateGraphicsPipeline(descriptor);
	}

	/** @brief Creates reflected bindings and resolves textures for the existing material pipeline. */
	inline void CreateMaterialBindings(
	    CachedMaterial& cached,
	    fyuu_rhi::LogicalDevice& device,
	    TextureCache& textures
	) {
		using namespace fyuu_rhi::pipeline;
		using enum fyuu_rhi::ResourceFlagBits;
		auto const& source = cached.source;
		auto& pipeline = *cached.pipeline;
		std::vector<fyuu_rhi::View> views;
		std::vector<fyuu_rhi::Sampler> samplers;
		views.reserve(source.textures.size());
		samplers.reserve(source.textures.size());
		std::vector<std::shared_ptr<CachedTexture>> bound_textures;
		bound_textures.reserve(source.textures.size());
		std::map<std::uint32_t, std::vector<ResourceBinding>> groups;
		for (std::size_t i = 0; i < source.textures.size(); ++i) {
			auto const& binding = source.textures[i];
			auto const& image = binding.texture;
			fyuu_rhi::ResourceFlags flags;
			for (
			    auto bit : std::array{
			        DeviceLocal,
			        Texture2D,
			        TextureView2D,
			        TextureViewAspectAll,
			        TextureBinding,
			        CopyDST,
			        Sample1,
			        image.format
			    }
			) {
				flags.Add(bit);
			}
			auto texture = i < cached.textures.size() ? cached.textures[i] : nullptr;
			auto const hash = texture ? texture->content_hash : image.ContentHash();
			if (!texture && !cached.dynamic) {
				auto [first, last] = textures.equal_range(hash);
				for (; first != last; ++first) {
					if (auto candidate = first->second.lock();
					    candidate && MatchesTexture(*candidate, image, hash)) {
						texture = std::move(candidate);
						break;
					}
				}
			}
			if (!texture) {
				texture = std::make_shared<CachedTexture>(
				    CachedTexture{
				        .source = image,
				        .resource = {},
				        .content_hash = hash,
				        .shared = !cached.dynamic
				    }
				);
				texture->resource = device.CreateTexture(image.width, image.height, 1, image.mip_levels, flags);
				textures.emplace(cached.dynamic ? std::nullopt : std::optional{hash}, texture);
			}
			bound_textures.push_back(texture);
			views.push_back(texture->resource.CreateTextureView(0, image.mip_levels, 0, 1, flags));
			samplers.push_back(device.CreateSampler(binding.sampler));
			auto& values = groups[binding.space];
			if (binding.combined) {
				values.push_back(
				    {binding.texture_slot,
					 binding.array_element,
					 BindingValue::FromCombined(views.back(), samplers.back())}
				);
			} else {
				values.push_back(
				    {binding.texture_slot,
					 binding.array_element,
					 BindingValue::FromView(views.back())}
				);
				values.push_back(
				    {binding.sampler_slot,
					 binding.array_element,
					 BindingValue::FromSampler(samplers.back())}
				);
			}
		}
		auto const reflected_bindings = pipeline.Bindings();
		auto const world_lighting = std::ranges::any_of(reflected_bindings, [](auto const& binding) {
			return binding.space == s_world_lighting_space && binding.slot == 0 &&
			    binding.flags.Contains(fyuu_rhi::ResourceFlagBits::UniformBuffer);
		});
		bool shadow_texture = false;
		bool shadow_sampler = false;
		for (auto const& reflected : reflected_bindings) {
			if (world_lighting && reflected.space == s_world_lighting_space) {
				using enum fyuu_rhi::ResourceFlagBits;
				if (reflected.count != 1 || groups.contains(s_world_lighting_space)) {
					throw std::invalid_argument{"World lighting requires an exclusive resource group"};
				}
				if (reflected.slot == 1 && reflected.flags.Contains(TextureBinding)) {
					shadow_texture = true;
				} else if (reflected.slot == 2 && reflected.flags.Contains(SamplerBinding)) {
					shadow_sampler = true;
				} else if (reflected.slot != 0 || !reflected.flags.Contains(UniformBuffer)) {
					throw std::invalid_argument{"Unexpected World lighting binding"};
				}
				continue;
			}
			if (std::holds_alternative<MaterialMeshStage>(source.geometry_stage) &&
			    reflected.space == 1) {
				continue;
			}
			if (!groups.contains(reflected.space)) {
				throw std::invalid_argument{
				    "Material does not supply a reflected shader resource space"
				};
			}
		}
		if (shadow_texture != shadow_sampler) {
			throw std::invalid_argument{"Directional shadows require both the texture and sampler"};
		}
		decltype(cached.groups) bound_groups;
		bound_groups.reserve(groups.size());
		for (auto& [space, bindings] : groups) {
			bound_groups.emplace_back(
			    space,
			    pipeline.CreatePipelineResourceGroup(space, bindings)
			);
		}
		cached.world_lighting = world_lighting;
		cached.receives_shadow = shadow_texture;
		cached.textures = std::move(bound_textures);
		cached.groups = std::move(bound_groups);
	}
	/** @brief Registers cached objects and records uploads for newly created or updated textures. */
	inline MaterialBinding PrepareMaterial(
	    CachedMaterial& cached,
	    fyuu_rhi::LogicalDevice& device,
	    fyuu_rhi::ResourceFlagBits format,
	    TextureCache& textures,
	    std::span<MaterialBinding const> materials,
	    std::vector<TextureBinding>& bindings,
	    fyuu_rhi::execution::CommandGraphBuilder& builder,
	    std::vector<std::pair<std::size_t, fyuu_rhi::Resource>>& uploads,
	    std::vector<std::optional<fyuu_rhi::execution::CommandGraphBuilder::Node>>& initialization
	) {
		using namespace fyuu_rhi::execution;
		if (!cached.pipeline) {
			cached.pipeline = std::make_shared<fyuu_rhi::Pipeline>(
			    CreateMaterialPipeline(device, format, cached.source)
			);
		}
		if (!cached.ready) {
			CreateMaterialBindings(cached, device, textures);
		}
		auto const previous = std::ranges::find_if(materials, [&](auto const& binding) {
			return binding.cached->pipeline == cached.pipeline;
		});
		auto const owns_pipeline = previous == materials.end();
		MaterialBinding result{
		    &cached, owns_pipeline ? builder.RegisterPipeline() : previous->pipeline, owns_pipeline, {}, {}
		};
		for (std::size_t i = 0; i < cached.textures.size(); ++i) {
			auto const& texture = cached.textures[i];
			auto existing = std::ranges::find_if(bindings, [&](auto const& value) {
				return value.cached == texture;
			});
			if (existing != bindings.end()) {
				if (std::ranges::find(result.textures, existing->resource) ==
				    result.textures.end()) {
					result.textures.push_back(existing->resource);
				}
				continue;
			}
			auto slot = builder.RegisterResource();
			bindings.push_back({texture, slot});
			result.textures.push_back(slot);
			if (texture->ready) {
				continue;
			}
			auto const& image = texture->source;
			/** @brief Upload each supplied mip with portable row alignment; source payloads remain tightly packed. */
			constexpr auto alignment = fyuu_rhi::TextureDataLayout::RowPitchAlignment;
			std::size_t offset = 0;
			auto width = image.width, height = image.height;
			for (std::uint32_t level = 0; level < image.mip_levels; ++level) {
				auto const row_bytes = std::size_t(width) * image.TexelSize();
				if (row_bytes > std::numeric_limits<std::size_t>::max() - (alignment - 1)) {
					throw std::length_error{"Texture row pitch overflows"};
				}
				auto const pitch = (row_bytes + alignment - 1) / alignment * alignment;
				if (pitch > std::numeric_limits<std::uint32_t>::max() ||
				    height > std::numeric_limits<std::size_t>::max() / pitch) {
					throw std::length_error{"Texture upload layout overflows"};
				}
				fyuu_rhi::ResourceFlags flags;
				flags.Add(fyuu_rhi::ResourceFlagBits::HostVisible);
				flags.Add(fyuu_rhi::ResourceFlagBits::CopySRC);
				auto upload = device.CreateBuffer(pitch * height, flags);
				auto const pixels = std::span{image.pixels}.subspan(offset, row_bytes * height);
				if (pitch == row_bytes) {
					auto mapping = upload.Map({0, pixels.size()});
					mapping.Write(pixels);
				} else {
					/** @brief Bound temporary row padding to 64 KiB or one row, independently of total texture size. */
					auto const rows =
					    std::min<std::size_t>(height, std::max<std::size_t>(1, 65536 / pitch));
					std::vector<std::byte> scratch(rows * pitch);
					for (std::size_t first = 0; first < height; first += rows) {
						auto const count = std::min<std::size_t>(rows, height - first);
						for (std::size_t row = 0; row < count; ++row) {
							std::ranges::copy(
							    pixels.subspan((first + row) * row_bytes, row_bytes),
							    scratch.begin() + row * pitch
							);
						}
						auto mapping = upload.Map({first * pitch, count * pitch});
						mapping.Write(std::span{scratch}.first(count * pitch));
					}
				}
				auto source = builder.RegisterResource();
				auto transfer = builder.CreateNode(QueueType::Transfer);
				transfer.Access({source, AccessMode::Read, ResourceUsage::CopySource, {}})
				    .Access({slot, AccessMode::Write, ResourceUsage::CopyDestination, {}})
				    .Record(
				        CopyBufferToTexture{
				            source,
				            slot,
				            {0, static_cast<std::uint32_t>(pitch), height},
				            {.mip_level = level, .width = width, .height = height}
				        }
				    );
				uploads.emplace_back(source, std::move(upload));
				initialization.push_back(transfer);
				offset += pixels.size();
				width = std::max(1u, width / 2);
				height = std::max(1u, height / 2);
			}
		}
		for (auto const& group : cached.groups) {
			result.groups.emplace_back(group.first, builder.RegisterResourceGroup());
		}
		return result;
	}
} // namespace fyuu_engine::rendering
