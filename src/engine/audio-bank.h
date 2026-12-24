#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <atomic>
#include <cstddef>
#include <memory>

namespace morph::detail {

// The publisher is serialized externally. Each pin belongs to one audio voice.
// Publish, pin and reclamation intentionally use sequentially consistent order.
template<class Audio, std::size_t liveCount, std::size_t voiceCount>
class AudioBank {
public:
    using Owner = std::shared_ptr<const Audio>;
    static constexpr std::size_t maxRetired = voiceCount;
    static_assert(std::atomic<const Audio*>::is_always_lock_free);

    // Non-RT, under the publisher lock.
    const Owner& owner(std::size_t i) const noexcept { return owners[i]; }

    void publish(std::size_t i, Owner next) noexcept {
        if (owners[i].get() == next.get()) return;
        // A single extra slot stages the previous owner across the atomic swap.
        // collect() leaves that slot empty (at most one retained item per pin).
        retired[voiceCount] = std::move(owners[i]);
        owners[i] = std::move(next);
        live[i].store(owners[i].get());
        collect();
        if (retired[voiceCount]) {
            auto slot = std::find_if(retired.begin(), retired.begin() + voiceCount,
                                     [] (const Owner& old) { return !old; });
            // An empty slot exists because at most voiceCount distinct addresses
            // could survive collect(), including the staged owner.
            assert(slot != retired.begin() + voiceCount);
            *slot = std::move(retired[voiceCount]);
        }
    }

    void collect() noexcept {
        // Snapshot each voice once. Scanning the atomic pins again for every
        // retired object could retain multiple generations for one moving voice.
        std::array<const Audio*, voiceCount> pinned{};
        for (std::size_t i = 0; i < voiceCount; ++i) pinned[i] = pins[i].load();
        const auto first = retired.begin();
        for (auto it = first; it != retired.end(); ++it) {
            if (!*it) continue;
            const auto* address = it->get();
            const auto sameAddress = [address](const Owner& old) { return old.get() == address; };
            if (std::find(pinned.begin(), pinned.end(), address) == pinned.end()
                || std::any_of(first, it, sameAddress))
                it->reset();
        }
    }

    std::size_t retainedCount() const noexcept {
        return std::count_if(retired.begin(), retired.end(), [] (const Owner& old) { return bool(old); });
    }

    // Audio only. peek() is only for comparing addresses, not dereferencing.
    const Audio* peek(std::size_t i) const noexcept { return live[i].load(); }

    // Do not access any previous pointer owned by this pin after this call.
    const Audio* pin(std::size_t i, std::size_t voice) noexcept {
        for (int attempt = 0; attempt < 2; ++attempt) {
            const auto* candidate = live[i].load();
            pins[voice].store(candidate);
            // If publication detached it before our pin became visible, this
            // validation detects that change before any dereference.
            if (candidate == live[i].load()) return candidate;
        }
        // No spinning on the callback. A pathological publication race will
        // skip this note/preview start instead of reading an unpinned address.
        unpin(voice);
        return nullptr;
    }

    void unpin(std::size_t voice) noexcept { pins[voice].store(nullptr); }

private:
    std::array<Owner, liveCount> owners{};
    std::array<Owner, voiceCount + 1> retired{};
    std::array<std::atomic<const Audio*>, liveCount> live{};
    std::array<std::atomic<const Audio*>, voiceCount> pins{};
};

} // namespace morph::detail
