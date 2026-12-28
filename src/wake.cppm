// luban.agentsys.wake: when an agent that is not there is there again, and how often: what it is woken by costs something each
// time, so it is said beforehand by whoever made the agent, and bounded. One that has nothing in hand need not be there.
//
// All of it is a function of what it is given, time as well.
export module luban.agentsys.wake;

import std;
export import luban.agentsys.system;

export namespace luban::agentsys {

// `wake = ["message", "run failed", "every 30m"]`, `limit = "40/day"` and `idle = "10m"` of an agent's definition.
struct Wakes {
    std::vector<std::string>            on;             // kinds of events, as they are said
    std::optional<std::chrono::seconds> every;          // and after so long in which nothing woke it
    std::uint32_t                       most { 40 };    // times a day
    std::optional<std::chrono::seconds> idle;           // it goes to sleep when it had nothing in hand for so long; nothing: never
    bool any() const { return !on.empty() || every.has_value(); }
};
// Why it does not read, in a line.
std::expected<Wakes, std::string> read_wakes(const std::vector<std::string>& on, std::string_view limit);

// How it is with one that sleeps, or is not there.
struct Away {
    std::chrono::seconds quiet { 0 };     // since it was there, or was woken last
    std::uint32_t        today { 0 };     // how often it was begun or woken within a day
    bool                 always { false };                // it is to be there whenever the system is
    std::optional<std::chrono::seconds> looks;            // that one looks around after so long
};
enum class Wakened : std::uint8_t { no, by_event, by_time, spent };    // `spent`: it would be, and was as often as is said
// Whether this event wakes it, where it may know of it.
bool    calls(const Wakes& wakes, bool always, const Event& event);
// `called`: one did that it was not told of yet.
Wakened wakened(const Wakes& wakes, const Away& away, bool called);

}  // namespace luban::agentsys

module :private;

import luban.agentsys.written;

namespace luban::agentsys {

std::expected<Wakes, std::string> read_wakes(const std::vector<std::string>& on, std::string_view limit) {
    Wakes out;
    for (const auto& one : on) {
        if (!one.starts_with("every ")) {
            out.on.push_back(one);
            continue;
        }
        const auto time = read_time(std::string_view{one}.substr(6));
        if (!time || time->count() <= 0) return std::unexpected(std::format("`{}` says no time: `every 30m`", one));
        if (out.every) return std::unexpected("says `every` twice");
        out.every = time;
    }
    if (limit.empty()) return out;
    const auto  cut = limit.find('/');
    const auto* end = limit.data() + std::min(cut, limit.size());
    if (const auto [at, bad] = std::from_chars(limit.data(), end, out.most); cut == limit.npos || limit.substr(cut) != "/day" || bad != std::errc{} || at != end)
        return std::unexpected(std::format("`{}` is no limit: `40/day`", limit));
    return out;
}

// One that is to be there is there again for whatever it would be told; any other for what is said of it alone.
bool calls(const Wakes& wakes, bool always, const Event& e) { return std::ranges::contains(wakes.on, e.kind) || (always && wakes.on.empty() && e.weight != Weight::later); }

Wakened wakened(const Wakes& wakes, const Away& away, bool called) {
    const auto after = wakes.every ? wakes.every : away.always ? away.looks : std::nullopt;
    if (!called && !(after && away.quiet >= *after)) return Wakened::no;
    if (away.today >= wakes.most) return Wakened::spent;
    return called ? Wakened::by_event : Wakened::by_time;
}

}  // namespace luban::agentsys
