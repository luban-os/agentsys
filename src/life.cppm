// luban.agentsys.life: what an agent lived through, as the system saw it: each run it did, that it began and how it ended,
// is a line in its history (luban.agentsys.self). What happened while nobody looked is written when somebody does.
export module luban.agentsys.life;

import std;
export import luban.agentsys.self;

export namespace luban::agentsys {

class Life {
public:
    explicit Life(Selves& selves) : selves_(selves) {}
    // Of all runs there are and were: what is not in the histories yet. By one thread.
    void saw(std::span<const Run> runs);

private:
    // The runs whose beginning, and whose end, an agent's history has.
    struct Known {
        std::set<RunId> began, ended;
    };
    Known& known_of(const std::string& agent);

    Selves&                      selves_;
    std::map<std::string, Known> known_;
};

}  // namespace luban::agentsys

module :private;

import openas;

namespace luban::agentsys {

namespace {

// The run a line is about; nothing where it names none.
std::optional<RunId> run_in(const Json& with) {
    const auto it = with.find("run");
    return it != with.end() && it->is_number_unsigned() ? std::optional{it->get<RunId>()} : std::nullopt;
}

}  // namespace

Life::Known& Life::known_of(const std::string& agent) {
    const auto [it, anew] = known_.try_emplace(agent);
    if (!anew) return it->second;
    const auto self = selves_.of(agent);
    if (!self) return it->second;
    for (const auto& e : self->history) {
        // The runs of another system, before it was brought here, have the numbers of that one.
        if (e.what == "brought") it->second = {};
        const auto run = run_in(e.with);
        if (run && e.what == "began") it->second.began.insert(*run);
        if (run && e.what == "ended") it->second.ended.insert(*run);
    }
    return it->second;
}

void Life::saw(std::span<const Run> runs) {
    for (const auto& r : runs) {
        if (r.who.kind != openas::Kind::agent || r.beside) continue;
        if (const auto it = known_.find(r.who.name); it != known_.end() && it->second.began.contains(r.id) && (r.active || it->second.ended.contains(r.id))) continue;
        if (!is_agent(selves_.home(), r.who.name)) continue;
        auto& known = known_of(r.who.name);
        if (known.began.insert(r.id).second) static_cast<void>(selves_.add(r.who.name, Entry::Kind::fact, "began", {{"run", r.id}, {"program", called(r.path)}, {"at", r.began}}));
        if (r.active || !known.ended.insert(r.id).second) continue;
        Json with {{"run", r.id}, {"at", r.ended}};
        if (r.status) with["status"] = *r.status;
        else with["how"] = r.stopped ? "stopped" : r.state;
        static_cast<void>(selves_.add(r.who.name, Entry::Kind::fact, "ended", std::move(with)));
    }
}

}  // namespace luban::agentsys
