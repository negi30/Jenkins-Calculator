#include "result_cache.hpp"

namespace calc {

std::size_t ResultCache::cost(std::string_view expression) noexcept {
    constexpr std::size_t kOverhead = 128;  // estimate, rounded up
    return sizeof(Entry) + expression.size() + kOverhead;
}

std::optional<double> ResultCache::get(std::string_view expression) {
    const std::lock_guard lock(mutex_);
    const auto found = index_.find(expression);
    if (found == index_.end()) {
        ++misses_;
        return std::nullopt;
    }
    ++hits_;
    entries_.splice(entries_.begin(), entries_, found->second);
    return found->second->result;
}

void ResultCache::put(std::string_view expression, double result) {
    const std::size_t needed = cost(expression);
    if (needed > limit_bytes_) {
        return;
    }
    const std::lock_guard lock(mutex_);
    // Another thread may have stored the same expression since our get().
    if (const auto found = index_.find(expression); found != index_.end()) {
        found->second->result = result;
        entries_.splice(entries_.begin(), entries_, found->second);
        return;
    }
    // Make room first, so the budget is never exceeded, even briefly.
    while (bytes_ + needed > limit_bytes_) {
        evict_oldest();
    }
    entries_.push_front(Entry{std::string(expression), result});
    try {
        index_.emplace(entries_.front().expression, entries_.begin());
    } catch (...) {
        entries_.pop_front();  // keep both containers in step if memory runs out
        throw;
    }
    bytes_ += needed;
}

void ResultCache::evict_oldest() {
    const Entry& oldest = entries_.back();
    bytes_ -= cost(oldest.expression);
    index_.erase(oldest.expression);
    entries_.pop_back();
    ++evictions_;
}

ResultCache::Stats ResultCache::stats() const {
    const std::lock_guard lock(mutex_);
    return {bytes_, limit_bytes_, entries_.size(), hits_, misses_, evictions_};
}

}  // namespace calc
