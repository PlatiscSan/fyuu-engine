#include <new>
#include <stdexcept>
#include <utility>

#include <vector>

#include <cstdint>

#include <atomic>
#include <mutex>

#include <shared_mutex>

#include <string_view>

#include <filesystem>

#include <source_location>

#import <Foundation/NSObject.h>
#import <Foundation/NSSet.h>
#import <objc/runtime.h>

/** @brief Private association key shared by all registrations on one device. */
static char s_device_instances_key;

/** @brief Owns the cache path and synchronizes access to application-owned
 * sinks. */
@interface FyuuRhiMetalInstance : NSObject {
@package
  std::shared_mutex m_mutex;
  std::uint64_t m_instance_id;
  std::filesystem::path m_cache_directory;
  std::vector<void *> m_sinks;
}
- (instancetype)initWithCacheDirectory:(std::filesystem::path &&)directory
                                 sinks:(std::vector<void *> &&)sinks;
@end

@implementation FyuuRhiMetalInstance
- (instancetype)initWithCacheDirectory:(std::filesystem::path &&)directory
                                 sinks:(std::vector<void *> &&)sinks {
  self = [super init];
  if (self) {
    /// @brief Reserve zero for empty handles and stop at wraparound to prevent
    /// ID reuse.
    static std::atomic_uint64_t s_next_instance_id{1};
    auto next = s_next_instance_id.load(std::memory_order_relaxed);
    do {
      if (next == 0) {
        throw std::overflow_error("Metal instance IDs exhausted");
      }
    } while (!s_next_instance_id.compare_exchange_weak(
        next, next + 1, std::memory_order_relaxed));
    m_instance_id = next;
    m_cache_directory = std::move(directory);
    m_sinks = std::move(sinks);
  }
  return self;
}
@end

/** @brief Transfer one retained reference to the metal-cpp owner. */
extern "C" void *FyuuMetalCreateInstance(std::filesystem::path &&directory,
                                         std::vector<void *> &&sinks) {
  return (__bridge_retained void *)[[FyuuRhiMetalInstance alloc]
      initWithCacheDirectory:std::move(directory)
                       sinks:std::move(sinks)];
}

/** @brief Read the ID assigned once during Objective-C initialization. */
extern "C" std::uint64_t FyuuMetalGetInstanceID(void *instance) noexcept {
  auto *owner = (__bridge FyuuRhiMetalInstance *)instance;
  return owner->m_instance_id;
}

/** @brief Copies of a physical device share one counted association with its
 * originating instance. */
@interface FyuuRhiMetalRegistration : NSObject {
@package
  id m_device;
  std::uint64_t m_instance_id;
}
- (instancetype)initWithDevice:(id)device
                      instance:(FyuuRhiMetalInstance *)instance;
@end

@implementation FyuuRhiMetalRegistration
- (instancetype)initWithDevice:(id)device
                      instance:(FyuuRhiMetalInstance *)instance {
  self = [super init];
  if (self) {
    @synchronized(device) {
      NSCountedSet<FyuuRhiMetalInstance *> *instances =
          objc_getAssociatedObject(device, &s_device_instances_key);
      if (!instances) {
        instances = [[NSCountedSet alloc] initWithCapacity:1];
        if (!instances) {
          throw std::bad_alloc{};
        }
        objc_setAssociatedObject(device, &s_device_instances_key, instances,
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      }
      [instances addObject:instance];
      m_instance_id = instance->m_instance_id;
      m_device = device;
    }
  }
  return self;
}

/** @brief Release exactly one enumeration when its last shared owner goes away.
 */
- (void)dealloc {
  if (!m_device) {
    return;
  }
  @synchronized(m_device) {
    NSCountedSet<FyuuRhiMetalInstance *> *instances =
        objc_getAssociatedObject(m_device, &s_device_instances_key);
    FyuuRhiMetalInstance *match = nil;
    for (FyuuRhiMetalInstance *owner in instances) {
      if (owner->m_instance_id == m_instance_id) {
        match = owner;
        break;
      }
    }
    if (match) {
      [instances removeObject:match];
      if ([instances count] == 0) {
        objc_setAssociatedObject(m_device, &s_device_instances_key, nil,
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      }
    }
  }
}
@end

/** @brief Transfer a retained registration to the shared metal-cpp handle. */
extern "C" void *FyuuMetalAttachInstance(void *device, void *instance) {
  if (!device || !instance) {
    throw std::invalid_argument(
        "Metal registration requires a device and an instance");
  }
  auto *registration = [[FyuuRhiMetalRegistration alloc]
      initWithDevice:(__bridge id)device
            instance:(__bridge FyuuRhiMetalInstance *)instance];
  if (!registration) {
    throw std::bad_alloc{};
  }
  return (__bridge_retained void *)registration;
}

/** @brief Retain the matching instance while holding the device lock. */
extern "C" void *FyuuMetalCopyInstance(void *registration) noexcept {
  auto *entry = (__bridge FyuuRhiMetalRegistration *)registration;
  id native = entry->m_device;
  @synchronized(native) {
    NSCountedSet<FyuuRhiMetalInstance *> *instances =
        objc_getAssociatedObject(native, &s_device_instances_key);
    for (FyuuRhiMetalInstance *owner in instances) {
      if (owner->m_instance_id == entry->m_instance_id) {
        return (__bridge_retained void *)owner;
      }
    }
  }
  return nullptr;
}

/** @brief The owning instance keeps the immutable directory alive. */
extern "C" std::filesystem::path const *
FyuuMetalGetCacheDirectory(void *instance) noexcept {
  auto *owner = (__bridge FyuuRhiMetalInstance *)instance;
  return &owner->m_cache_directory;
}

/** @brief Wait for active deliveries before releasing the old sink list. */
extern "C" void FyuuMetalRebindSinks(void *instance,
                                     std::vector<void *> &&sinks) {
  auto *owner = (__bridge FyuuRhiMetalInstance *)instance;
  std::unique_lock lock(owner->m_mutex);
  owner->m_sinks.swap(sinks);
}

/** @brief Keep borrowed sinks protected until the final synchronous callback
 * returns. */
extern "C" void FyuuMetalWriteLog(
    void *instance, int level, std::string_view message,
    std::source_location const &location,
    void (*Deliver)(void *, int, std::string_view,
                    std::source_location const &) noexcept) noexcept {
  auto *owner = (__bridge FyuuRhiMetalInstance *)instance;
  std::shared_lock lock(owner->m_mutex);
  for (auto *sink : owner->m_sinks) {
    Deliver(sink, level, message, location);
  }
}
