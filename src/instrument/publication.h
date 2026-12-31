#pragma once
#include <atomic>
#include <memory>
#include <vector>
// Single writer, single real-time reader. Only the writer allocates/reclaims.
// Seq-cst hazard check prevents freeing a model between reading and pinning it.
namespace morph::instrument {
template<class T> class Publication {
 std::unique_ptr<T> live;std::vector<std::unique_ptr<T>> retired;
 std::atomic<const T*> published{},hazard{};
 static_assert(std::atomic<const T*>::is_always_lock_free);
public:
 void reserveStore() {retired.reserve(retired.size()+1);}
 // Worker can separate pointer exchange from destruction during a paired
 // graph/parameter transaction. reserveStore() must precede publishPrepared().
 void publishPrepared(std::unique_ptr<T> x) noexcept {
     published.store(x.get()); if(live)retired.push_back(std::move(live));live=std::move(x);
 }
 void collect() noexcept {
     auto pin=hazard.load();std::erase_if(retired,[&](auto& old){return old.get()!=pin;});
 }
 void store(std::unique_ptr<T> x){reserveStore();publishPrepared(std::move(x));collect();}
 const T* acquire() noexcept {
     // Bound retries even if producer continuously publishes; silence for an uncontended retry next callback.
     for(int tries=0;tries<3;++tries) {auto* q=published.load();hazard.store(q);if(published.load()==q)return q;}
     release();return nullptr;
 }
 void release() noexcept {hazard.store(nullptr);}
};
}
