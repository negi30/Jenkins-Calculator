#pragma once

#include <cstddef>
#include <cstdint>
#include <list>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace calc {

// Remembers recent results within a fixed memory budget. When the budget is
// full, the least recently used result is dropped.
//
// Ownership: entries_ owns every key. index_ only points into entries_, whose
// nodes never move, so an entry must leave index_ before it leaves entries_.
class ResultCache {
public:
    struct Stats {
        std::size_t bytes = 0;
        std::size_t limit_bytes = 0;
        std::size_t items = 0;
        std::uint64_t hits = 0;
        std::uint64_t misses = 0;
        std::uint64_t evictions = 0;
    };

    // A limit of 0 turns the cache off.
    explicit ResultCache(std::size_t limit_bytes) : limit_bytes_(limit_bytes) {}
    ResultCache(const ResultCache&) = delete;
    ResultCache& operator=(const ResultCache&) = delete;

    // Returns a copy, so callers never hold a reference to evictable data.
    [[nodiscard]] std::optional<double> get(std::string_view expression);
    void put(std::string_view expression, double result);
    [[nodiscard]] Stats stats() const;

    // Estimated cost of an entry: the text plus list, map and allocator overhead.
    [[nodiscard]] static std::size_t cost(std::string_view expression) noexcept;

private:
    struct Entry {
        std::string expression;
        double result;
    };
    using Entries = std::list<Entry>;

    void evict_oldest();  // caller must hold mutex_

    const std::size_t limit_bytes_;
    mutable std::mutex mutex_;  // guards everything below
    Entries entries_;           // most recently used first
    std::unordered_map<std::string_view, Entries::iterator> index_;
    std::size_t bytes_ = 0;
    std::uint64_t hits_ = 0;
    std::uint64_t misses_ = 0;
    std::uint64_t evictions_ = 0;
};

}  // namespace calc
