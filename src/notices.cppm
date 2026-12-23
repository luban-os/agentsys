// luban.agentsys.notices: what whoever's system it is should know, until they have seen it: what an agent chose to say to
// them, and what agents did that cannot be taken back or went outside. An agent that may do much is not asked about each
// thing beforehand; it is seen by this afterwards. A notice waits for no answer: what needs one is a question.
export module luban.agentsys.notices;

import std;
export import luban.agentsys.home;
export import luban.agentsys.system;

export namespace luban::agentsys {

class Notices {
public:
    Notices(Home home, System& system) : file_(home.root / "notices.json"), system_(system) {}

    // In the words of whoever says it, one line.
    Result<void> said(const std::string& from, std::string_view text);
    // By the system, of what was let be done.
    void         did(const std::string& from, std::string_view what);
    // The latest first; those that nobody saw yet, or all that are kept. `see`: they are seen by this.
    Json         list(bool all, bool see);

private:
    Json read() const;
    void add(const std::string& from, const char* kind, std::string text);

    std::filesystem::path file_;
    System&               system_;
    std::mutex            lock_;
};

}  // namespace luban::agentsys

module :private;

namespace luban::agentsys {

namespace {

constexpr std::size_t kKept   = 200;    // in all
constexpr std::size_t kUnseen = 20;     // of one agent: one that says more says less

}  // namespace

// What does not read is nothing: it is told once more by whoever it matters to.
Json Notices::read() const {
    auto json = Json::parse(read_file(file_).value_or(std::nullopt).value_or("[]"), nullptr, false);
    return json.is_array() ? json : Json::array();
}

void Notices::add(const std::string& from, const char* kind, std::string text) {
    const std::scoped_lock held{lock_};
    auto all  = read();
    const auto unseen = [&](const Json& n) { return !n.value("seen", false) && n.value("from", std::string{}) == from; };
    // The same again is one notice, and is as late as the last of them.
    const auto same  = std::ranges::find_if(all, [&](const Json& n) { return unseen(n) && n.value("what", std::string{}) == text; });
    const auto times = same == all.end() ? 1u : same->value("times", 1u) + 1;
    if (same != all.end()) all.erase(same);
    all.push_back({{"when", now()}, {"from", from}, {"kind", kind}, {"what", std::move(text)}, {"times", times}, {"seen", false}});
    for (auto one = all.begin(); std::ranges::count_if(all, unseen) > static_cast<std::ptrdiff_t>(kUnseen);) one = unseen(*one) ? all.erase(one) : std::next(one);
    while (all.size() > kKept) all.erase(all.begin());
    if (const auto kept = write_file(file_, all.dump(-1, ' ', false, Json::error_handler_t::replace)); !kept)
        system_.note({{"what", "a notice is not written"}, {"why", kept.error()}});
}

Result<void> Notices::said(const std::string& from, std::string_view text) {
    if (text.empty()) return refused("the notice", "says nothing");
    add(from, "said", line_of(system_.without_secrets(text)));
    return {};
}

void Notices::did(const std::string& from, std::string_view what) { add(from, "did", line_of(system_.without_secrets(what))); }

Json Notices::list(bool all, bool see) {
    const std::scoped_lock held{lock_};
    auto kept = read();
    Json out  = Json::array();
    for (const auto& n : kept | std::views::reverse)
        if (all || !n.value("seen", false)) out.push_back(n);
    if (!see || std::ranges::all_of(kept, [](const Json& n) { return n.value("seen", false); })) return out;
    for (auto& n : kept) n["seen"] = true;
    static_cast<void>(write_file(file_, kept.dump(-1, ' ', false, Json::error_handler_t::replace)));
    return out;
}

}  // namespace luban::agentsys
