#include "stdafx.h"
#include "platform/MCAllocator.h"
#ifndef __ANDROID__
#include <mimalloc-new-delete.h>
#endif

std::expected<void, std::string> MCInitializeAllocator()
{
    // SDLActivity and JNI use SDL before SDL_main. Keep Android's allocator
    // for the entire process so those allocations are freed by their owner.
#ifndef __ANDROID__
    if (!SDL_SetMemoryFunctions(mi_malloc, mi_calloc, mi_realloc, mi_free))
    {
        return std::unexpected(std::format("SDL_SetMemoryFunctions failed: {}", SDL_GetError()));
    }

    // The new/delete replacements only win when the linker took them instead of the CRT's: check that it did.
    const auto probe = std::make_unique<int>();

    if (!mi_is_in_heap_region(probe.get()))
    {
        return std::unexpected("operator new isn't served by mimalloc (the CRT's won at link time)");
    }

#endif
    return {};
}
