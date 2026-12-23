// luban.agentsys.experience: what an agent has met and learnt, brought to it when it is of use: its books
// (luban.agentsys.books) and its skills (luban.agentsys.practice). A problem it is told of is a case; what it does
// meanwhile is noted with that; and whether the problem came back says how good that was. None of it is taken from what
// the agent says of itself.
export module luban.agentsys.experience;

import std;
export import luban.agentsys.books;
export import luban.agentsys.practice;

export namespace luban::agentsys {

class Experience {
public:
    explicit Experience(Selves& selves) : books(selves), skills(selves), selves_(selves) {}

    Books    books;
    Practice skills;

    // Of what an agent in this run is told: what is known from before, in a line for each that is known; a skill the owner
    // let run by itself for it is started.
    std::vector<std::string> known(const std::string& agent, RunId run, std::span<const Event> events);
    void                     did(const std::string& agent, const std::string& what);
    // It has nothing in hand again: whether what it did is worth a lesson.
    bool                     rested(const std::string& agent);

private:
    void hear_how_it_went(const std::string& agent);

    Selves& selves_;
};

}  // namespace luban::agentsys

module :private;

import luban.agentsys.memory;

namespace luban::agentsys {

std::vector<std::string> Experience::known(const std::string& agent, RunId run, std::span<const Event> events) {
    std::vector<std::string> out;
    for (const auto& e : events | std::views::take(3)) {
        if (!e.kind.contains("failed") && !e.kind.contains("lost") && !e.kind.contains("little")) continue;
        const auto which = print_of(e.kind, e.place, {}, e.what);
        const auto said  = books.ask("met", {{"who", agent}, {"print", which}, {"what", e.what}});
        if (!said) continue;
        hear_how_it_went(agent);    // the same problem again is an answer to what was done about it
        const auto before = said->value("before", std::string{});
        out.push_back(before.empty() ? std::format("nothing of {}, it is new", which) : std::format("{} ({})", before, which));
        if (const auto skill = skills.by_itself(agent, which)) {
            did(agent, std::format("skill.run {}", place_of_skill(skill->agent, skill->skill.name)));
            const auto started = selves_.system().run_skill(skill->at / "run", selves_.home().work(agent), run);
            out.push_back(started ? std::format("skill {} runs for it by itself, in run {}", skill->skill.name, *started) : std::format("skill {} was to run for it by itself and did not start: {}", skill->skill.name, text_of(started.error())));
        } else if (auto line = skills.line_for(agent, which); !line.empty()) {
            out.push_back(std::move(line));
        }
    }
    return out;
}

void Experience::did(const std::string& agent, const std::string& what) { static_cast<void>(books.ask("did", {{"who", agent}, {"what", what}})); }

bool Experience::rested(const std::string& agent) {
    const auto said = books.ask("rested", {{"who", agent}});
    hear_how_it_went(agent);
    return said && said->value("fresh", false);
}

void Experience::hear_how_it_went(const std::string& agent) {
    if (const auto settled = books.ask("settled", {{"who", agent}})) skills.went(*settled);
}

}  // namespace luban::agentsys
