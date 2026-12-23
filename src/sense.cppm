// luban.agentsys.sense: what an agent that is there is told of the system, when, and in which words: what happens, by its weight,
// when it has nothing in hand; and when nothing happens for long, how the system is.
//
// All of it is a function of what it is given, time as well.
export module luban.agentsys.sense;

import std;
export import luban.agentsys.system;

export namespace luban::agentsys {

// How it is with an agent at a moment.
struct Moment {
    bool                                nothing_in_hand { false };
    bool                                alone { false };         // no person is at its terminal
    std::optional<std::chrono::seconds> tick;                    // it looks around after so long; nothing: never
    std::chrono::seconds                quiet {0};               // since it was told something
    unsigned                            in_vain { 0 };           // how often it looked and nothing was new
};
enum class Tells : std::uint8_t { nothing, events, system };
Tells tells(const Moment& moment, std::span<const Event> events);

// How long an agent is left alone before it looks around: longer each time it found nothing new, and as before once
// something happens.
std::chrono::seconds until_it_looks(std::chrono::seconds tick, unsigned in_vain);

// What is another than before; nothing is said where nothing is.
std::vector<std::string> changed(const State& before, const State& now);

// The line that is written at an agent's terminal: of the system, and short.
std::string told(std::span<const Event> events);
std::string told(const State& now, const std::vector<std::string>& changed, std::chrono::seconds quiet);
// One that somebody else says, and that says so.
std::string told_by(std::string_view whom, std::string_view text);

}  // namespace luban::agentsys

module :private;

namespace luban::agentsys {

Tells tells(const Moment& m, std::span<const Event> events) {
    if (!events.empty() && events.front().weight == Weight::now) return Tells::events;
    if (!m.nothing_in_hand || !m.alone) return Tells::nothing;
    const bool looks = m.tick && m.quiet >= until_it_looks(*m.tick, m.in_vain);
    if (!events.empty() && (looks || events.front().weight == Weight::soon)) return Tells::events;
    return looks ? Tells::system : Tells::nothing;
}

std::vector<std::string> changed(const State& before, const State& now) {
    std::vector<std::string> out;
    for (const auto& [name, value] : now.facts) {
        const auto was = std::ranges::find(before.facts, name, &std::pair<std::string, std::string>::first);
        if (was == before.facts.end()) out.push_back(std::format("{} {}", name, value));
        else if (was->second != value) out.push_back(std::format("{} {}, was {}", name, value, was->second));
    }
    for (const auto& [name, value] : before.facts)
        if (!std::ranges::contains(now.facts, name, &std::pair<std::string, std::string>::first)) out.push_back(std::format("no {}, was {}", name, value));
    return out;
}

std::chrono::seconds until_it_looks(std::chrono::seconds tick, unsigned in_vain) {
    constexpr std::chrono::seconds kLongest = std::chrono::hours{4};
    auto out = tick;
    for (unsigned i = 0; i < in_vain && out < kLongest; ++i) out *= 2;
    return std::max(tick, std::min(out, kLongest));
}

std::string told(std::span<const Event> events) {
    constexpr std::size_t kSaid = 3;
    std::string out = "[luban] ";
    for (std::size_t i = 0; i < events.size() && i < kSaid; ++i) {
        out += std::format("{}{}", i == 0 ? "" : "; ", events[i].what);
        if (events[i].times > 1) out += std::format(" ({} times)", events[i].times);
    }
    if (events.size() > kSaid) out += std::format("; and {} more", events.size() - kSaid);
    return out + ". luban events tells all of it.";
}

std::string told(const State& now, const std::vector<std::string>& what, std::chrono::seconds quiet) {
    std::string out = std::format("[luban] nothing happened for {} min. {}", std::chrono::duration_cast<std::chrono::minutes>(quiet).count(), now.line);
    if (what.empty()) out += "; as before";
    else out += "; since you last looked: " + (what | std::views::join_with(std::string_view{", "}) | std::ranges::to<std::string>());
    return out + ". Look around, and do what is needed; if nothing is, say so in a word.";
}

std::string told_by(std::string_view whom, std::string_view text) {
    std::string out = std::format("[{}] {}", whom, text);
    std::ranges::replace_if(out, [](char c) { return static_cast<unsigned char>(c) < 0x20; }, ' ');
    return out;
}

}  // namespace luban::agentsys
