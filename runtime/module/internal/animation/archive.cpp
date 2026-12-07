module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <memory>

#include <vector>

#include <optional>
#endif
module fyuu_engine:animation_archive;
import :animation;
import :updates;
import :world_archive;
#if defined(__cpp_lib_modules)
import std;
#endif
namespace fyuu_engine {
    /** @brief Returns a privately sampled playback owner and the playing state deferred until archive admission. */
    struct RestoredAnimationPlayback {
        std::shared_ptr<AnimationPlayerData> player;
        bool playing;
    };
    /** @brief Deduplicates animation ownership and defers playback admission until World restoration succeeds.
     * @note Runtime data definitions remain separate after the existing MSVC IFC reader failure.
     */
    class AnimationArchive {
        UpdateWorker* m_updates = nullptr;
        std::vector<std::shared_ptr<AnimationClipData const>> m_clips;
        std::vector<std::shared_ptr<AnimationPlayerData>> m_players;
        std::vector<AnimationBinding> m_bindings;
        std::vector<bool> m_playing;
    public:
        explicit AnimationArchive(UpdateWorker& updates) noexcept : m_updates{&updates} {
        }
        /** @brief Writes a binding identity and reports whether its owner must write a new payload. */
        bool WriteBindingReference(world::ArchiveWriter& writer, AnimationBinding const& binding);
        /** @brief Resolves an existing binding, including an empty binding, or requests a new validated payload. */
        std::optional<AnimationBinding> ReadBindingReference(world::ArchiveReader& reader) const;
        /** @brief Publishes one completely validated binding at the next archive reference index. */
        void RememberBinding(AnimationBinding const& binding);
        /** @brief Writes a shared immutable clip once, preserving reference order within this archive. */
        void WriteClip(world::ArchiveWriter& writer, std::shared_ptr<AnimationClipData const> const& clip);
        /** @brief Resolves a bounded clip reference or restores and validates its first payload. */
        std::shared_ptr<AnimationClipData const> ReadClip(world::ArchiveReader& reader);
        /** @brief Writes a shared playback identity and lets that owner serialize its controls. */
        void WritePlayback(world::ArchiveWriter& writer, std::shared_ptr<AnimationPlayerData> const& player);
        /** @brief Restores playback privately and retains it paused until every owner can be admitted. */
        std::shared_ptr<AnimationPlayerData> ReadPlayback(world::ArchiveReader& reader);
        /** @brief Admits all restored samplers before applying any saved playing state. */
        void Start();
    };
}
