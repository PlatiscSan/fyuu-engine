#include <cstddef>
#include <memory>
#include <new>
#include <stdexcept>

#import <Foundation/NSObject.h>
#import <Metal/MTLSampler.h>
#import <objc/runtime.h>

/** @brief Owns a C++ header constructed in the extra bytes of this object. */
@interface FyuuRhiMetalHeader : NSObject {
@package
  void *m_storage;
  void (*Destroy)(void *) noexcept;
}
@end

@implementation FyuuRhiMetalHeader
- (void)dealloc {
  if (Destroy) {
    Destroy(m_storage);
  }
}
@end

/** @brief Publish the association only after construction succeeds. */
extern "C" void FyuuMetalAttachHeader(void *object, void const *key,
                                      std::size_t size, std::size_t alignment,
                                      void *source,
                                      void (*Construct)(void *, void *),
                                      void (*Destroy)(void *) noexcept) {
  if (!object) {
    throw std::invalid_argument("Metal header requires a native object");
  }
  id native = (__bridge id)object;
  auto space = size + alignment - 1;
  FyuuRhiMetalHeader *header =
      [class_createInstance([FyuuRhiMetalHeader class], space) init];
  if (!header) {
    throw std::bad_alloc{};
  }
  void *storage = object_getIndexedIvars(header);
  header->m_storage = std::align(alignment, size, storage, space);
  if (!header->m_storage) {
    throw std::bad_alloc{};
  }
  Construct(header->m_storage, source);
  header->Destroy = Destroy;
  @synchronized(native) {
    if (objc_getAssociatedObject(native, key)) {
      /** @brief A reused sampler keeps its first device alive. */
      if ([native conformsToProtocol:@protocol(MTLSamplerState)]) {
        return;
      }
      throw std::logic_error("Metal header already attached");
    }
    objc_setAssociatedObject(native, key, header,
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
  }
}

/** @brief The caller keeps the native object alive and the association cannot
 * be replaced. */
extern "C" void *FyuuMetalGetHeader(void *object, void const *key) noexcept {
  FyuuRhiMetalHeader *header =
      objc_getAssociatedObject((__bridge id)object, key);
  return header->m_storage;
}
