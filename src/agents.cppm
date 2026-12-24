// luban.agentsys.agents: the agents of a system, whole: what can be asked of them, what they hear of, and what is seen to
// from time to time. A system makes one of these over what it is itself (luban.agentsys.system), hands on what it is asked
// with who asks, and tells it what happened.
export module luban.agentsys.agents;

import std;
export import luban.agentsys.home;
export import luban.agentsys.system;
import openas;

export namespace luban::agentsys {

class Agents {
public:
    Agents(const Home& home, System& system);
    ~Agents();

    // What can be asked, by its word; and the answer to one, for whoever asks. Asked by several threads.
    static std::span<const std::string_view> asks();
    Answer answer(std::string_view asked, const Json& with, const Asker& who);

    // An agent that has a name was let do something, to what is its own or to another's.
    void acted(const std::string& agent, const std::string& what, openas::Effect effect, bool own);
    // Once in a while, by one thread. `news`: something happened since the last time.
    void look(bool news);
    // Whether there is an agent that is always there: this is to go on then.
    bool stays() const;

private:
    struct All;
    std::unique_ptr<All> all_;
};

}  // namespace luban::agentsys

module :private;

import luban.agentsys.body;
import luban.agentsys.control;
import luban.agentsys.experience;
import luban.agentsys.identity;
import luban.agentsys.notices;
import luban.agentsys.roster;
import luban.agentsys.self;
import luban.agentsys.sessions;

namespace luban::agentsys {

namespace {

// The word something is asked with, and the verb it is judged by; none: nothing about it is judged, or by each answer.
struct Ask {
    std::string_view asked, verb;
};
constexpr Ask kAsks[] = {
    {"mine", {}}, {"as", {}}, {"agents", {}}, {"agent-new", "agent.new"}, {"agent-set", "agent.set"}, {"agent-remove", "agent.remove"}, {"agent-tell", "agent.tell"},
    {"agent-fork", "agent.fork"}, {"agent-export", "agent.export"}, {"agent-import", "agent.import"}, {"agent-history", {}},
    {"want", "agent.admin"}, {"notify", {}}, {"notices", {}}, {"sessions", {}},
    {"recall", "memory.recall"}, {"cases", "memory.recall"}, {"remember", "memory.remember"}, {"useful", "memory.remember"}, {"forget", "memory.forget"},
    {"skills", {}}, {"skill-new", "skill.new"}, {"skill-check", "skill.check"}, {"skill-run", "skill.run"}, {"skill-share", "skill.share"},
    {"skill-remove", "skill.remove"}, {"skill-reflex", "skill.reflex"},
};

std::string_view verb_of(std::string_view asked) {
    const auto one = std::ranges::find(kAsks, asked, &Ask::asked);
    return one == std::end(kAsks) ? std::string_view{} : one->verb;
}

std::string_view after_dot(std::string_view verb) { return verb.substr(verb.find('.') + 1); }

std::string place_of(std::string_view name) { return name.empty() ? std::string{at::agents} : std::format("{}/{}", at::agents, name); }

}  // namespace

struct Agents::All {
    All(const Home& home, System& system) : home_(home), system_(system), selves_(home, system), roster_(selves_), experience_(selves_), notices_(home, system), control_(selves_, experience_) {}

    Answer answer(std::string_view asked, const Json& with, const Asker& who);
    Answer mine(const Asker& who);
    Answer memory(std::string_view asked, Json with, const Asker& who);
    Answer skill(std::string_view asked, const Json& with, const Asker& who);
    Answer define(std::string_view asked, const std::string& name, const Json& with, const Asker& who);
    Answer self(std::string_view asked, const std::string& name, const Json& with, const Asker& who);
    Answer tell(const std::string& name, const std::string& text, const Asker& who);

    // An agent whose system it is answers for it, but where it is not there: a person puts it there.
    bool starts_the_owner(const std::string& name, const Asker& who) const { return !who.run && who.owner.kind == openas::Kind::agent && who.owner.name == name && !roster_.at_work(name); }

    Home       home_;
    System&    system_;
    Selves     selves_;
    Roster     roster_;
    Experience experience_;
    Notices    notices_;
    Control    control_;
};

// What there is of an agent beside what the system knows of whoever asks.
Answer Agents::All::mine(const Asker& who) {
    Json out = Json::object();
    const auto name = who.agent();
    if (const auto is = name.empty() ? std::nullopt : identity_of(home_, name).value_or(std::nullopt)) out["purpose"] = is->purpose;
    if (system_.sees(who, place_of(kAdmin)))
        if (auto admin = roster_.one(std::string{kAdmin}, control_.why_not(std::string{kAdmin}))) out["admin"] = std::move(*admin);
    if (auto known = experience_.books.ask("recall", {{"who", name}, {"most", 5}}); known) out["known"] = std::move(*known);
    if (who.owns) out["notices"] = notices_.list(false, false);
    return out;
}

// What is known and learnt, by the name of whoever asks: the owner's is the system's, which all share.
Answer Agents::All::memory(std::string_view asked, Json with, const Asker& who) {
    // The owner may look into an agent's; an agent into its own and into what all share.
    const auto name   = who.agent();
    const auto of     = with.value("agent", name);
    const bool shared = with.value("shared", false) || of.empty();
    if (!(asked == "recall" && shared))    // what all share is there for all
        if (const auto yes = system_.judge(who, {.verb = verb_of(asked), .place = shared ? std::string{at::memory} : std::format("{}/{}/memory", at::agents, of), .own = !shared && of == name,
                                               .named = shared ? "what all share" : std::format("agent {}", of), .what = std::format("{} {}", asked, shared ? "for all" : of)}); !yes) return std::unexpected(yes.error());
    with["who"]    = shared && !with.contains("agent") && asked != "recall" ? std::string{} : of;
    with["by"]     = openas::short_form(who.who);
    with["owners"] = who.owns;
    if (asked == "useful") with["id"] = with.value("id", 0u), with["helped"] = with.value("helped", true);
    return experience_.books.ask(asked == "useful" ? "judge" : asked, with);
}

// The skills of whoever asks, by the agent's name, and those of the system; one is an agent's own where it has it.
Answer Agents::All::skill(std::string_view asked, const Json& with, const Asker& who) {
    auto&      skills = experience_.skills;
    const auto agent  = with.value("agent", who.agent());
    const auto name   = with.value("name", std::string{});
    if (!agent.empty() && agent != who.agent() && !system_.sees(who, place_of(agent))) return refused(std::format("agent {}", agent), std::string{kNotThere});
    if (asked == "skills") return name.empty() ? skills.list(agent, with) : skills.show(agent, name);
    const auto called = std::format("skill {}", name);
    const auto there  = skills.whose(agent, name);
    const bool makes  = asked == "skill-new" || asked == "skill-share";
    if (!makes && !there) return refused(called, std::string{kNotThere}, "luban skill");
    // One is made among one's own; it goes to the system by being shared.
    const auto whose = with.value("shared", false) ? std::string{} : makes ? agent : *there;
    const auto does  = verb_of(asked);
    // To give it to all, and to let it run by itself, is not one's own to say of one's own either.
    const bool own   = asked == "skill-run" || (asked != "skill-share" && asked != "skill-reflex" && !whose.empty() && whose == who.agent());
    if (const auto yes = system_.judge(who, {.verb = does, .place = asked == "skill-share" ? place_of_skill({}, name) : place_of_skill(whose, name), .own = own, .named = called,
                                             .what = std::format("{} the skill {}", after_dot(does), name)}); !yes) return std::unexpected(yes.error());
    if (asked == "skill-new") return skills.make(whose, name, with);
    if (asked == "skill-check") return skills.check(whose, name, with, who.run);
    if (asked == "skill-share") return skills.share(whose, name, with.value("replace", false));
    if (asked == "skill-remove") return skills.remove(whose, name);
    if (asked == "skill-reflex") return skills.reflex(whose, name, with.value("on", true));
    // What it does it does as whoever runs it: they start it themselves.
    return skills.show(agent, name);
}

// Which program an agent is, where that runs and whether it is always there says what the system starts for it, with what
// a person has: whoever says so from within a run starts something beside that, and is judged for it.
bool starts_beside(const Json& with, const Asker& who) { return who.run && std::ranges::any_of(std::array{"program", "in", "when"}, [&](const char* word) { return with.contains(word); }); }

// An agent is made, said anew or removed.
Answer Agents::All::define(std::string_view asked, const std::string& name, const Json& with, const Asker& who) {
    const auto called = std::format("agent {}", name);
    // Who somebody is, is said by whoever is above them.
    if (name == who.agent() && !who.owns) return refused(called, "does not change what it is itself: the owner does");
    const auto does = asked == "agent-new" ? "make" : asked == "agent-set" ? "change" : "remove";
    if (const auto yes = system_.judge(who, {.verb = starts_beside(with, who) ? "run.beside" : verb_of(asked), .place = place_of(name), .own = asked == "agent-set" && starts_the_owner(name, who), .named = called,
                                             .what = std::format("{} agent {}{}", does, name, with.size() < 2 ? "" : ": " + with.dump(-1, ' ', false, Json::error_handler_t::replace))}); !yes) return std::unexpected(yes.error());
    if (asked == "agent-new") return roster_.make(name, with, openas::format(who.who));
    if (asked == "agent-remove") return roster_.remove(name);
    const auto done = roster_.change(name, with);
    if (done) control_.changed(name);
    return done;
}

// What makes it one and the same: shown, given to be gone on with elsewhere, brought from there; and another one from it.
Answer Agents::All::self(std::string_view asked, const std::string& name, const Json& with, const Asker& who) {
    const auto called = std::format("agent {}", name);
    const auto by     = openas::format(who.who);
    if (asked == "agent-history") {
        if (!system_.sees(who, place_of(name)) || !is_agent(home_, name)) return refused(called, std::string{kNotThere});
        const auto self = selves_.of(name);
        if (!self) return std::unexpected(self.error());
        Json lines = Json::array();
        for (const auto& e : self->history | std::views::reverse | std::views::take(with.value("most", std::size_t{50})))
            lines.push_back({{"n", e.n}, {"when", e.when}, {"kind", e.kind == Entry::Kind::fact ? "fact" : "meaning"}, {"what", e.what}, {"with", e.with}});
        Json out {{"number", self->number}, {"origin", self->origin}, {"by", self->by}, {"when", self->when}, {"tip", self->tip}, {"lines", self->history.size()}, {"history", std::move(lines)}};
        if (!self->parent.empty()) out["parent"] = self->parent;
        return out;
    }
    // One forks itself without a word of anybody's; whoever forks or gives another needs one.
    const bool own = asked == "agent-fork" && name == who.agent();
    const auto to  = with.value("to", std::string{}), as = with.value("as", std::string{});
    const auto what = asked == "agent-fork" ? std::format("fork agent {} as {}", name, as) : asked == "agent-export" ? std::format("give the self of agent {} into {}", name, to) : std::format("bring the agent in {}", to);
    const bool beside = starts_beside(with, who);
    if (const auto yes = system_.judge(who, {.verb = beside ? "run.beside" : verb_of(asked), .place = place_of(name), .own = own && !beside, .named = called, .what = what}); !yes) return std::unexpected(yes.error());
    if (asked == "agent-export") {
        if (!is_agent(home_, name)) return refused(called, std::string{kNotThere});
        return selves_.give(name, to).transform([&] { return Json{{"to", to}}; });
    }
    // The runs before that line are another system's.
    if (asked == "agent-import")
        return selves_.bring(to, by, as).and_then([&](const std::string& under) {
            return selves_.add(under, Entry::Kind::fact, "brought", {{"by", by}}).and_then([&] { return roster_.one(under, {}); });
        });
    // Its definition is its parent's unless something else is said.
    const auto parent = identity_of(home_, name);
    if (!parent) return std::unexpected(parent.error());
    if (!*parent) return refused(called, std::string{kNotThere});
    auto made = with;
    if (!made.contains("purpose")) made["purpose"] = (*parent)->purpose;
    if (!made.contains("program") && !(*parent)->program.empty()) made["program"] = (*parent)->program;
    if (!made.contains("in") && !(*parent)->in.empty()) made["in"] = (*parent)->in;
    if (is_agent(home_, as)) return refused(std::format("agent {}", as), "is there already");
    if (!is_agents_name(as)) return refused(std::format("agent {}", as), "is no name for one: small letters, digits, `-` and `_`");
    if (const auto fork = selves_.fork(name, as, {.all = with.value("all", false), .words = with.value("words", std::vector<std::string>{})}, by); !fork) return std::unexpected(fork.error());
    if (const auto said = roster_.change(as, made); !said) return static_cast<void>(roster_.remove(as)), said;
    return roster_.one(as, {});
}

Answer Agents::All::tell(const std::string& name, const std::string& text, const Asker& who) {
    const auto called = std::format("agent {}", name);
    const auto at     = roster_.at_work(name);
    const bool named  = is_agent(home_, name);
    if (!at) return refused(called, named && system_.sees(who, place_of(name)) ? "is not at work" : std::string{kNotThere}, named ? std::format("luban run --as {}", name) : "luban agent");
    if (const auto yes = system_.judge(who, {.verb = "agent.tell", .place = named ? place_of(name) : std::format("{}/{}", at::runs, at->id), .of = at->id, .named = called,
                                             .what = std::format("say to agent {}: {}", name, line_of(text, 200))}); !yes) return std::unexpected(yes.error());
    return control_.say(*at, who, text).transform([&] { return Json{{"run", at->id}}; });
}

Answer Agents::All::answer(std::string_view asked, const Json& with, const Asker& who) {
    const auto name = with.value("name", std::string{});
    if (asked == "mine") return mine(who);
    if (asked == "agents") {
        if (name.empty()) return roster_.list(who);
        return system_.sees(who, place_of(name)) ? roster_.one(name, control_.why_not(name)) : Answer{refused(std::format("agent {}", name), std::string{kNotThere})};
    }
    if (asked == "as") {
        if (!system_.sees(who, place_of(name))) return refused(std::format("agent {}", name), std::string{kNotThere});
        return embodied(home_, system_, name, with.value("program", std::vector<std::string>{})).transform([&](const Start& s) {
            return Json{{"arguments", s.arguments}, {"file", std::format("agents/{}/agent.toml", name)}, {"description", s.description}};
        });
    }
    if (asked == "agent-tell") return tell(name, with.value("text", std::string{}), who);
    if (asked == "agent-new" || asked == "agent-set" || asked == "agent-remove") return define(asked, name, with, who);
    if (asked.starts_with("agent-")) return self(asked, name, with, who);
    if (asked == "want") {
        if (const auto yes = system_.judge(who, {.verb = who.run ? "run.beside" : "agent.admin", .place = place_of(name), .own = starts_the_owner(name, who), .named = std::format("agent {}", name), .what = std::format("start agent {}", name)}); !yes) return std::unexpected(yes.error());
        return control_.want(name, with.value("variables", std::vector<std::string>{})).transform([](RunId run) { return Json{{"run", run}}; });
    }
    if (asked == "notify") return notices_.said(openas::short_form(who.who), with.value("text", std::string{})).transform([] { return Json::object(); });
    if (asked == "notices") return who.owns ? Answer{notices_.list(with.value("all", false), true)} : refused("the notices", "are for whoever's system this is");
    if (asked == "sessions") {
        // Whoever sees every agent: one finds its own in its own home.
        if (!system_.sees(who, at::agents)) return refused("sessions", std::string{kNotThere});
        if (!with.contains("file")) return sessions(home_, system_, with.value("most", std::size_t{20}));
        const auto file = with["file"].get<std::string>();
        auto       read = session(home_, system_, file, std::min<std::size_t>(with.value("bytes", std::size_t{16'384}), 262'144));
        if (read) system_.note({{"what", "a session was read"}, {"actor", openas::format(who.who)}, {"file", file}});
        return read;
    }
    return asked.starts_with("skill") ? skill(asked, with, who) : memory(asked, with, who);
}

Agents::Agents(const Home& home, System& system) : all_(std::make_unique<All>(home, system)) {}
Agents::~Agents() = default;

std::span<const std::string_view> Agents::asks() {
    static const auto words = kAsks | std::views::transform(&Ask::asked) | std::ranges::to<std::vector>();
    return words;
}

Answer Agents::answer(std::string_view asked, const Json& with, const Asker& who) {
    if (!std::ranges::contains(asks(), asked)) return refused("the question", std::format("`{}` is not one of the agents'", asked));
    if (with.is_null()) return answer(asked, Json::object(), who);
    try {
        return all_->answer(asked, with, who);
    } catch (const Json::exception& e) {
        return refused("the question", std::format("does not read: {}", e.what()));
    }
}

void Agents::acted(const std::string& agent, const std::string& what, openas::Effect effect, bool own) {
    all_->control_.did(agent, what);
    if (!own && openas::asks_first(effect)) all_->notices_.did(std::format("agent:{}", agent), what);
}

void Agents::look(bool news) { all_->control_.look(news); }
bool Agents::stays() const { return all_->control_.stays(); }

}  // namespace luban::agentsys
