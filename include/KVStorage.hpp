#pragma once
#include <string>
#include <string_view>
#include <optional>
#include <vector>
#include <tuple>
#include <span>
#include <unordered_map>
#include <map>
#include <queue>
#include <chrono>
#include <memory>

template <typename Clock>
class KVStorage
{
public:
    using time_point = decltype(std::declval<Clock>().now());

    explicit KVStorage(std::span<std::tuple<std::string, std::string, uint32_t>> entries)
        : owned_clock_(std::make_unique<Clock>()), clock_(owned_clock_.get())
    {
        for (auto &t : entries)
        {
            auto &k = std::get<0>(t);
            auto &v = std::get<1>(t);
            auto ttl = std::get<2>(t);
            set(k, v, ttl);
        }
    }

    explicit KVStorage(std::span<std::tuple<std::string, std::string, uint32_t>> entries, Clock &clock)
        : clock_(&clock)
    {
        for (auto &t : entries)
        {
            auto &k = std::get<0>(t);
            auto &v = std::get<1>(t);
            auto ttl = std::get<2>(t);
            set(k, v, ttl);
        }
    }

    explicit KVStorage(std::span<std::tuple<std::string, std::string, uint32_t>> entries, Clock &&clock)
        : owned_clock_(std::make_unique<Clock>(std::move(clock))), clock_(owned_clock_.get())
    {
        for (auto &t : entries)
        {
            auto &k = std::get<0>(t);
            auto &v = std::get<1>(t);
            auto ttl = std::get<2>(t);
            set(k, v, ttl);
        }
    }

    ~KVStorage() = default;

    void set(std::string key, std::string value, uint32_t ttl)
    {
        auto it = by_key_.find(key);
        auto now = clock_->now();
        if (it != by_key_.end())
        {
            auto sp = it->second;
            sp->value = std::move(value);
            if (ttl == 0)
            {
                sp->immortal = true;
                sp->version++;
            }
            else
            {
                sp->immortal = false;
                sp->expires_at = now + std::chrono::seconds(ttl);
                sp->version++;
                push_expiration(sp);
            }
            return;
        }
        // Create node
        auto node = std::make_shared<Node>();
        node->value = std::move(value);
        node->immortal = (ttl == 0);
        node->version = 1;
        if (!node->immortal)
        {
            node->expires_at = now + std::chrono::seconds(ttl);
        }
        // Insert into sorted map first to set iterator
        auto [mit, ok] = sorted_.emplace(key, node);
        (void)ok;
        node->sorted_it = mit;
        by_key_.emplace(mit->first, node);
        if (!node->immortal)
        {
            push_expiration(node);
        }
    }

    bool remove(std::string_view key)
    {
        auto it = by_key_.find(std::string(key));
        if (it == by_key_.end())
            return false;
        auto sp = it->second;
        // preserve key string before erase
        auto kcopy = it->first;
        by_key_.erase(it);
        sorted_.erase(sp->sorted_it); // destroys shared_ptr; heap entries will be ignored by weak_ptr
        return true;
    }

    std::optional<std::string> get(std::string_view key) const
    {
        auto it = by_key_.find(std::string(key));
        if (it == by_key_.end())
            return std::nullopt;
        auto sp = it->second;
        if (!sp->immortal)
        {
            if (clock_->now() >= sp->expires_at)
                return std::nullopt;
        }
        return sp->value;
    }

    std::vector<std::pair<std::string, std::string>> getManySorted(std::string_view key, uint32_t count) const
    {
        std::vector<std::pair<std::string, std::string>> out;
        out.reserve(count);
        auto it = sorted_.upper_bound(std::string(key)); // "following" keys after 'key'
        auto now = clock_->now();
        while (it != sorted_.end() && count > 0)
        {
            const auto &k = it->first;
            auto sp = it->second;
            if (sp->immortal || now < sp->expires_at)
            {
                out.emplace_back(k, sp->value);
                --count;
            }
            ++it;
        }
        return out;
    }

    std::optional<std::pair<std::string, std::string>> removeOneExpiredEntry()
    {
        auto now = clock_->now();
        while (!expq_.empty())
        {
            auto top = expq_.top();
            if (top.exp > now)
                break; // earliest not yet expired
            expq_.pop();
            auto sp = top.node.lock();
            if (!sp)
                continue; // already removed
            // Invalidate outdated heap entries
            if (sp->version != top.version)
                continue;
            if (sp->immortal)
                continue;
            if (now < sp->expires_at)
                continue; // not expired anymore (clock went back? just skip)
            // Erase
            auto k = sp->sorted_it->first;
            auto v = sp->value;
            by_key_.erase(k);
            sorted_.erase(sp->sorted_it);
            return std::make_optional(std::make_pair(std::move(k), std::move(v)));
        }
        return std::nullopt;
    }

private:
    struct Node
    {
        std::string value;
        time_point expires_at{};
        bool immortal{true};
        uint64_t version{0};
        typename std::map<std::string, std::shared_ptr<Node>>::iterator sorted_it;
    };

    struct ExpItem
    {
        time_point exp;
        uint64_t version;
        std::weak_ptr<Node> node;
        bool operator>(const ExpItem &other) const noexcept
        {
            return exp > other.exp;
        }
    };

    void push_expiration(const std::shared_ptr<Node> &n)
    {
        expq_.push(ExpItem{n->expires_at, n->version, n});
    }

    std::unique_ptr<Clock> owned_clock_{};
    Clock *clock_{nullptr};
    // Sorted index (owns nodes)
    std::map<std::string, std::shared_ptr<Node>> sorted_;
    // Fast key lookup
    std::unordered_map<std::string, std::shared_ptr<Node>> by_key_;
    // Min-heap of expirations
    std::priority_queue<ExpItem, std::vector<ExpItem>, std::greater<ExpItem>> expq_;
};
