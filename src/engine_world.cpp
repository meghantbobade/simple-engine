/* Private C++ owner for the existing C World storage and lifecycle. */
#include "internal.h"

#include <cstddef>
#include <new>
#include <type_traits>

namespace {

/*
 * Keep the C-compatible World storage first. Existing C modules continue to
 * receive the same opaque World pointer while this owner controls its lifetime.
 */
struct EngineWorld final {
    World storage;
    bool initialized;

    explicit EngineWorld(int workers) : storage{}, initialized(false) {
        initialized = WorldInitialize(&storage, workers);
    }

    ~EngineWorld() {
        if (initialized) WorldShutdown(&storage);
    }

    World *api_handle() { return &storage; }

    static EngineWorld *owner(World *world) {
        return reinterpret_cast<EngineWorld *>(world);
    }
};

static_assert(offsetof(EngineWorld, storage) == 0,
              "World must remain the first member of its private owner");
static_assert(std::is_standard_layout<EngineWorld>::value,
              "The private owner must preserve the C World pointer layout");

} // namespace

extern "C" World *WorldCreateWithPhysicsWorkers(int workers) {
    EngineWorld *owner = new (std::nothrow) EngineWorld(workers);
    if (!owner) return nullptr;
    if (!owner->initialized) {
        delete owner;
        return nullptr;
    }
    return owner->api_handle();
}

extern "C" World *WorldCreate(void) {
    return WorldCreateWithPhysicsWorkers(1);
}

extern "C" void WorldDestroy(World *world) {
    if (!world) return;
    delete EngineWorld::owner(world);
}
