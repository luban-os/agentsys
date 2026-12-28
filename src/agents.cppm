// luban.agentsys.agents: the agents of a system, whole: what can be asked of them, what they hear of, and what is seen to
// from time to time. A system makes one of these over what it is itself (luban.agentsys.system), hands on what it is asked
// with who asks, and tells it what happened.
export module luban.agentsys.agents;

import std;
export import luban.agentsys.home;
export import luban.agentsys.network;
export import luban.agentsys.system;
import openas;

export namespace luban::agentsys {

class Agents {
public:
    // Without a network the agents agree on nothing with anybody, and all else is as with one.
    Agents(const Home& home, System& system, Network* network = nullptr);
    ~Agents();

    // What can be asked, by its word; and the answer to one, for whoever asks. Asked by several threads.
    static std::span<const std::string_view> asks();
    Answer answer(std::string_view asked, const Json& with, const Asker& who);

    // An agent that has a name was let do something, to what is its own or to another's.
    void acted(const std::string& agent, const std::string& what, openas::Effect effect, bool own);
    // Something was said to one of them, or in a matter of its. It hears that there is something and from whom, and looks for
    // itself: what was said is content.
    void came(const Message& message);
    // Once in a while, by one thread. `news`: something happened since the last time.
    void look(bool news);
    // Whether there is an agent that is always there: this is to go on then.
    bool stays() const;
    // Whether one of the agents, or the owner, has to do with that subject.
    bool related(std::string_view subject);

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
import luban.agentsys.relations;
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
    {"agent-keys", {}}, {"agent-rekey", "agent.rekey"}, {"relations", {}}, {"relation-set", "relation.set"}, {"relation-forget", "relation.forget"},
    {"matters", {}}, {"matter-say", {}}, {"tasks", {}}, {"works", {}}, {"work-did", "work.publish"}, {"work-attest", "work.attest"}, {"work-place", "work.place"},
    {"want", "agent.admin"}, {"notify", {}}, {"notices", {}}, {"sessions", {}},
    {"recall", "memory.recall"}, {"cases", "memory.recall"}, {"remember", "memory.remember"}, {"useful", "memory.remember"}, {"forget", "memory.forget"},
    {"skills", {}}, {"skill-new", "skill.new"}, {"skill-check", "skill.check"}, {"skill-run", "skill.run"}, {"skill-share", "skill.share"},
    {"skill-remove", "skill.remove"}, {"skill-reflex", "skill.reflex"},
};

std::string_view verb_of(std::string_view asked) {
    const auto one = std::ranges::find(kAsks, asked, &Ask::asked);
    return one == std::end(kAsks) ? std::string_view{} : one->verb;
}

constexpr auto kKnown = std::chrono::seconds{10};

std::string_view after_dot(std::string_view verb) { return verb.substr(verb.find('.') + 1); }

std::string place_of(std::string_view name) { return name.empty() ? std::string{at::agents} : std::format("{}/{}", at::agents, name); }

// The place, and beneath it the rest of what is asked: an answer lets that, and nothing else that is asked for there.
std::string exactly(std::string place, Json rest) {
    if (rest.is_object()) rest.erase("asks"), rest.erase("for");
    return std::format("{}/{}", std::move(place), oself::sha256(rest.dump(-1, ' ', false, Json::error_handler_t::replace)).substr(0, 32));
}

// A word as whoever answers a question reads it: between quotes where it is not plain, with nothing in it that moves
// what stands beside it.
std::string word_of(std::string_view word) {
    if (!word.empty() && word.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_./:=@%+,~") == word.npos) return std::string{word};
    return Json(word).dump(-1, ' ', false, Json::error_handler_t::replace);
}

// What is said of an agent that is made or changed, all of it.
std::string words_of(const Json& with) {
    std::string out;
    const auto  add = [&](std::string text) { out += (out.empty() ? "" : ", ") + std::move(text); };
    if (const auto it = with.find("program"); it != with.end() && it->is_array())
        add("its program " + (*it | std::views::transform([](const Json& one) { return one.is_string() ? word_of(one.get_ref<const std::string&>()) : one.dump(); }) | std::views::join_with(std::string_view{" "}) | std::ranges::to<std::string>()));
    for (const auto* name : {"in", "when", "wake", "limit", "idle", "tick", "purpose"})
        if (const auto it = with.find(name); it != with.end()) add(std::format("{} {}", name, it->is_string() ? word_of(it->get_ref<const std::string&>()) : it->dump()));
    return out;
}

// What is asked about a lesson, all of it.
std::string words_of_lesson(std::string_view asked, const Json& with, std::string_view whose) {
    if (asked == "recall" || asked == "cases") return std::format("look into {}", whose);
    if (asked == "forget") return std::format("forget lesson {} of {}", with.value("id", 0u), whose);
    if (asked == "useful") return std::format("say of lesson {} of {} that it {}", with.value("id", 0u), whose, with.value("helped", true) ? "helped" : "did not help");
    auto out = std::format("add to {}: {}", whose, word_of(with.value("how", std::string{})));
    if (const auto why = with.value("why", std::string{}); !why.empty()) out += std::format(", since {}", word_of(why));
    for (std::string_view head = ", about "; const auto& one : with.value("about", std::vector<std::string>{})) out += std::format("{}{}", std::exchange(head, " "), word_of(one));
    return out;
}

// Whether somebody is that agent, or was started by it, however far above them.
bool is_or_acts_for(const Asker& who, std::string_view name) {
    const auto is = [&](const openas::Actor& one) { return one.kind == openas::Kind::agent && one.name == name; };
    return is(who.who) || std::ranges::any_of(who.who.via, [&](const std::string& above) { const auto one = openas::parse(above); return one && is(*one); });
}

}  // namespace

struct Agents::All {
    All(const Home& home, System& system, Network* network)
        : home_(home), system_(system), network_(network), selves_(home, system), roster_(selves_), experience_(selves_), notices_(home, system), relations_(home), control_(selves_, experience_) {}

    Answer answer(std::string_view asked, const Json& with, const Asker& who);
    Answer mine(const Asker& who);
    Answer memory(std::string_view asked, Json with, const Asker& who);
    Answer skill(std::string_view asked, const Json& with, const Asker& who);
    Answer define(std::string_view asked, const std::string& name, const Json& with, const Asker& who);
    Answer self(std::string_view asked, const std::string& name, const Json& with, const Asker& who);
    Answer bring(const std::string& from, const std::string& as, const Asker& who);
    Answer tell(const std::string& name, const std::string& text, const Asker& who);
    Answer keys(std::string_view asked, const std::string& name, const Json& with, const Asker& who);
    Answer others(std::string_view asked, const std::string& name, const Json& with, const Asker& who);
    Answer agree(const std::string& name, const Json& with, const Asker& who);
    void   came(const Message& message);

    // The subject an agent is; with no name that of the owner, whom the network knows. Empty: it has no name to sign by.
    std::string subject_of(const std::string& name) { return name.empty() ? std::string{} : selves_.of(name).transform([](const Self& self) { return self.subject(); }).value_or(""); }
    // The agent of a subject; nothing where it is none of them.
    std::optional<std::string> agent_of(std::string_view subject) {
        for (const auto& name : agents_of(home_))
            if (subject_of(name) == subject) return name;
        return std::nullopt;
    }
    // Whom a word names, for an agent: a subject itself, an agent here, or somebody by what this one calls them.
    Result<std::string> whom(const std::string& name, const std::string& word) {
        if (openself::is_name(word)) return word;
        if (is_agent(home_, word))
            if (const auto subject = subject_of(word); !subject.empty()) return subject;
        const auto known = relations_.one(name, word);
        if (!known) return std::unexpected(known.error());
        if (*known) return (*known)->name;
        return refused(word, "is nobody that is known by this word", "the name of the subject, 64 digits; luban relation set gives them a word");
    }
    // What an agent calls those it has to do with, beside their names.
    Json with_words_for(const std::string& name, Json said) {
        std::map<std::string, std::string, std::less<>> words;
        for (const auto& r : relations_.all(name).value_or(std::vector<Relation>{}))
            if (!r.called.empty()) words.emplace(r.name, r.called);
        const auto add = [&](Json& one) {
            if (!one.is_object() || one.contains("who")) return;
            for (const auto* whose : {"with", "from", "name"})
                if (const auto it = one.find(whose); it != one.end() && it->is_string())
                    if (const auto word = words.find(it->get_ref<const std::string&>()); word != words.end()) one["who"] = word->second;
        };
        if (said.is_array()) for (auto& one : said) add(one);
        else if (add(said); true)
            for (const auto* list : {"said", "drawn"})
                if (said.contains(list)) for (auto& one : said[list]) add(one);
        return said;
    }
    // Asked for whoever writes from outside, as often as they like: all are looked at once in a while.
    bool related(std::string_view subject) {
        const std::scoped_lock held{relating_};
        if (std::chrono::steady_clock::now() >= known_until_) {
            known_.clear();
            const auto add = [&](std::string_view name) {
                for (const auto& r : relations_.all(name).value_or(std::vector<Relation>{})) known_.insert(r.name);
            };
            add({});
            for (const auto& name : agents_of(home_)) add(name);
            known_until_ = std::chrono::steady_clock::now() + kKnown;
        }
        return known_.contains(subject);
    }
    std::uint32_t trusts(const std::string& name) { const auto is = identity_of(home_, name).value_or(std::nullopt); return is ? is->trusts : Identity{}.trusts; }

    // An agent whose system it is answers for it, but where it is not there: a person puts it there.
    bool starts_the_owner(const std::string& name, const Asker& who) const {
        if (who.run || who.owner.kind != openas::Kind::agent || who.owner.name != name) return false;
        const auto at = roster_.at_work(name);
        return at && !*at;
    }

    Home       home_;
    System&    system_;
    Network*   network_;
    Selves     selves_;
    Roster     roster_;
    Experience experience_;
    Notices    notices_;
    Relations  relations_;
    std::mutex                            relating_;
    std::set<std::string, std::less<>>    known_;    // those any of them has to do with, and until when that is taken for so
    std::chrono::steady_clock::time_point known_until_ {};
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
    const bool shared = with.value("shared", false) || with.value("agent", name).empty();
    const auto of     = shared ? std::string{} : with.value("agent", name);
    const bool own    = !shared && of == name, reads = asked == "recall" || asked == "cases";
    const auto place  = shared ? std::string{at::memory} : std::format("{}/{}/memory", at::agents, of);
    if (!(asked == "recall" && shared))    // what all share is there for all
        if (const auto yes = system_.judge(who, {.verb = verb_of(asked), .place = own || reads ? place : exactly(place, with), .own = own, .named = shared ? "what all share" : std::format("agent {}", of),
                                               .what = words_of_lesson(asked, with, shared ? std::string{"what all share"} : std::format("what agent {} knows", of))}); !yes) return std::unexpected(yes.error());
    with["who"]    = of;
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
    // Nobody is asked for what would be refused whatever they answer.
    if (asked == "skill-share")
        if (const auto can = skills.shareable(whose, name, with.value("replace", false)); !can) return std::unexpected(can.error());
    // What is let is this one, as it is now.
    const auto content = asked == "skill-share" || asked == "skill-reflex" ? skills.content(whose, name) : std::string{};
    const auto place   = place_of_skill(asked == "skill-share" ? std::string{} : whose, name);
    const auto what    = asked == "skill-reflex" ? std::format("let the skill {} run by itself {}", name, with.value("on", true) ? "when its problem comes" : "no longer") : std::format("{} the skill {}", after_dot(does), name);
    if (const auto yes = system_.judge(who, {.verb = does, .place = own ? place : exactly(place, {{"content", content}, {"with", with}}), .own = own, .named = called, .what = what}); !yes)
        return std::unexpected(yes.error());
    if (asked == "skill-new") return skills.make(whose, name, with);
    if (asked == "skill-check") return skills.check(whose, name, with, who.run);
    if (asked == "skill-share") return skills.share(whose, name, with.value("replace", false), content);
    if (asked == "skill-remove") return skills.remove(whose, name);
    if (asked == "skill-reflex") return skills.reflex(whose, name, with.value("on", true));
    // What it does it does as whoever runs it: they start it themselves.
    return skills.show(agent, name);
}

// Which program an agent is, where that runs and whether it is always there says what the system starts for it, with what
// a person has: whoever says so from within a run starts something beside that, and is judged for it.
bool starts_beside(std::string_view asked, const Json& with, const Asker& who) {
    return who.run && (asked == "agent-new" || asked == "agent-set" || asked == "agent-fork") && std::ranges::any_of(std::array{"program", "in", "when"}, [&](const char* word) { return with.contains(word); });
}

// An agent is made, said anew or removed.
Answer Agents::All::define(std::string_view asked, const std::string& name, const Json& with, const Asker& who) {
    const auto called = std::format("agent {}", name);
    // Who somebody is, is said by whoever is above them, and by nobody they started.
    if (is_or_acts_for(who, name) && !who.owns) return refused(called, "does not change what it is itself: the owner does");
    const auto does = asked == "agent-new" ? "make" : asked == "agent-set" ? "change" : "remove";
    const auto words = asked == "agent-remove" ? std::string{} : words_of(with);
    if (const auto yes = system_.judge(who, {.verb = starts_beside(asked, with, who) ? "run.beside" : verb_of(asked), .place = asked == "agent-remove" ? place_of(name) : exactly(place_of(name), with),
                                             .own = asked == "agent-set" && starts_the_owner(name, who), .named = called, .what = std::format("{} agent {}{}{}", does, name, words.empty() ? "" : ": ", words)}); !yes) return std::unexpected(yes.error());
    const auto done = asked == "agent-new" ? roster_.make(name, with, openas::format(who.who)) : asked == "agent-remove" ? roster_.remove(name) : roster_.change(name, with);
    if (done) control_.changed(name);
    return done;
}

// What makes it one and the same: shown, given to be gone on with elsewhere, brought from there; and another one from it.
Answer Agents::All::self(std::string_view asked, const std::string& name, const Json& with, const Asker& who) {
    const auto called = std::format("agent {}", name);
    const auto by     = openas::format(who.who);
    // It is looked at as far as it has come: what ran since somebody looked last belongs to it.
    if (const auto seen = control_.catch_up(); !seen) return std::unexpected(seen.error());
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
    const auto to = with.value("to", std::string{}), as = with.value("as", std::string{});
    if (asked == "agent-import") return bring(to, as, who);
    // One forks itself without a word of anybody's; whoever forks or gives another needs one.
    const bool own    = asked == "agent-fork" && name == who.agent();
    const bool beside = starts_beside(asked, with, who);
    const auto words  = with.value("words", std::vector<std::string>{});
    auto       passes = with.value("all", false) ? std::string{", with all it knows"} : words.empty() ? std::string{} : std::string{", with what it knows of"};
    if (!with.value("all", false))
        for (const auto& one : words) passes += " " + word_of(one);
    if (const auto more = words_of(with); !more.empty()) passes += ": " + more;
    if (const auto yes = system_.judge(who, {.verb = beside ? "run.beside" : verb_of(asked), .place = exactly(place_of(name), with), .own = own && !beside, .named = called,
                                             .what = asked == "agent-fork" ? std::format("fork agent {} as {}{}", name, word_of(as), passes) : std::format("give the self of agent {} into {}", name, word_of(to))}); !yes) return std::unexpected(yes.error());
    if (asked == "agent-export") {
        if (!is_agent(home_, name)) return refused(called, std::string{kNotThere});
        return selves_.give(name, to).transform([&](const Problems& left) {
            Json out {{"to", to}};
            if (!left.empty()) out["notes"] = to_json(left);
            return out;
        });
    }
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
    if (const auto fork = selves_.fork(name, as, {.all = with.value("all", false), .words = words}, by); !fork) return std::unexpected(fork.error());
    if (const auto said = roster_.change(as, made); !said) return static_cast<void>(roster_.remove(as)), said;
    control_.changed(as);
    return roster_.one(as, {});
}

// One that was given is brought as it was read before anybody was asked about it. What does not read is said to whoever
// may bring one.
Answer Agents::All::bring(const std::string& from, const std::string& as, const Asker& who) {
    const auto given = read_given(from);
    const auto name  = as.empty() && given ? given->self.name() : as;
    const auto its   = given && !given->program.empty() && name != kAdmin ? ", " + words_of({{"program", given->program}}) : std::string{};
    if (const auto yes = system_.judge(who, {.verb = verb_of("agent-import"), .place = exactly(place_of(name), {{"from", from}, {"as", as}, {"is", given ? given->digest() : std::string{}}}), .own = false, .named = std::format("agent {}", name),
                                             .what = std::format("bring agent {} from {}{}", word_of(name), word_of(from), its)}); !yes) return std::unexpected(yes.error());
    if (!given) return std::unexpected(given.error());
    const auto by  = openas::format(who.who);
    const auto one = selves_.bring(*given, by, as);
    if (!one) return std::unexpected(one.error());
    control_.changed(name);
    // The runs before that line are another system's.
    if (one->anew)
        if (const auto said = selves_.add(one->name, Entry::Kind::fact, "brought", {{"by", by}}); !said) return std::unexpected(said.error());
    auto out = roster_.one(one->name, {});
    if (!out) return out;
    (*out)["anew"] = one->anew;
    if (!one->left_out.empty()) (*out)["notes"] = to_json(one->left_out);
    if (!one->anew)
        (*out)["notes"] = to_json(Problems{{std::format("agent {}", one->name),
                                            std::format("is here already{}: nothing of what was brought is taken, its memory and skills neither", one->further ? ", and what is here goes further" : ""), {}}});
    return out;
}

Answer Agents::All::tell(const std::string& name, const std::string& text, const Asker& who) {
    const auto called = std::format("agent {}", name);
    const auto there  = roster_.at_work(name);
    if (!there) return std::unexpected(there.error());
    const auto& at    = *there;
    const bool  named = is_agent(home_, name);
    // First what is there for whoever asks, and then the text: a refusal of the text, or what would help, tells nothing
    // of an agent they do not see.
    const bool seen = (at || named) && system_.sees(who, named ? place_of(name) : std::format("{}/{}", at::runs, at->id));
    if (!seen && (!at || text.size() > kSaid)) return refused(called, std::string{kNotThere}, "luban agent");
    if (!at) return refused(called, "is not at work", std::format("luban run --as {}", name));
    if (text.size() > kSaid) return refused("what was said", std::format("is longer than {} bytes", kSaid), "write it to a file, and say where that is");
    if (const auto yes = system_.judge(who, {.verb = "agent.tell", .place = exactly(named ? place_of(name) : std::format("{}/{}", at::runs, at->id), {{"text", text}}), .of = at->id, .named = called,
                                             .what = std::format("say to agent {}: {}", name, in_one_line(text))}); !yes) return std::unexpected(yes.error());
    return control_.say(*at, who, text).transform([&] { return Json{{"run", at->id}}; });
}

// By which others know what an agent says; and the next of its keys, where one was lost or another has it.
Answer Agents::All::keys(std::string_view asked, const std::string& name, const Json& with, const Asker& who) {
    const auto called = std::format("agent {}", name);
    if (!is_agent(home_, name) || !system_.sees(who, place_of(name))) return refused(called, std::string{kNotThere});
    if (asked == "agent-rekey") {
        // Not by itself: whoever has its current key is not enough to take its name.
        if (is_or_acts_for(who, name) && !who.owns) return refused(called, "does not change its own keys: the owner does");
        if (const auto yes = system_.judge(who, {.verb = verb_of(asked), .place = place_of(name), .named = called, .what = std::format("give agent {} its next key: what is signed by the one it has now is taken from it no more", name)}); !yes) return std::unexpected(yes.error());
        if (const auto done = selves_.rekey(name, with.value("holds", std::vector<std::string>{}), openas::format(who.who)); !done) return std::unexpected(done.error());
        if (network_) network_->changed(subject_of(name));
    }
    const auto keys = selves_.keys(name);
    if (!keys) return std::unexpected(keys.error());
    if (keys->empty()) return refused(called, "has no name to sign by: this system keeps no keys for it");
    return Json{{"name", subject_of(name)}, {"keys", *keys}};
}

// What an agent, or with no name the owner, has to do with others: whom it knows, what was agreed, what was done.
Answer Agents::All::others(std::string_view asked, const std::string& name, const Json& with, const Asker& who) {
    const bool own    = name == who.agent();
    const auto called = name.empty() ? std::string{"the owner"} : std::format("agent {}", name);
    // Only whoever sees all of one sees whom it knows and what it agreed on.
    if (!own && !(who.owns && (name.empty() || is_agent(home_, name)))) return refused(called, std::string{kNotThere});
    if (asked == "relations") {
        const auto word = with.value("whom", std::string{});
        if (word.empty()) return relations_.all(name).transform([](const std::vector<Relation>& all) { return Json(all | std::views::transform([](const Relation& r) { return to_json(r); }) | std::ranges::to<std::vector>()); });
        const auto is = whom(name, word);
        if (!is) return std::unexpected(is.error());
        const auto known = relations_.one(name, *is);
        if (!known) return std::unexpected(known.error());
        Json out = *known ? to_json(**known) : Json{{"name", *is}};
        if (network_)
            if (auto told = network_->known(*is)) out["known"] = std::move(*told);
        return out;
    }
    if (asked.starts_with("relation-")) {
        const auto is = whom(name, with.value("whom", std::string{}));
        if (!is) return std::unexpected(is.error());
        // To go further with somebody than the rules say is the owner's to say, or what an agent was let.
        const bool more = with.contains("times") && with["times"].get<std::uint32_t>() > trusts(name);
        const bool grave = with.contains("times") && openas::read_effect(with.value("effect", std::string{"reversible"})) > openas::Effect::reversible;
        if (const auto yes = system_.judge(who, {.verb = verb_of(asked), .place = exactly(place_of(name), with), .own = own && !more && !grave, .named = called,
                                                 .what = asked == "relation-forget" ? std::format("have {} forget {}", called, *is) : std::format("say what {} makes of {}: {}", called, *is, word_of(with.dump(-1, ' ', false, Json::error_handler_t::replace)))}); !yes) return std::unexpected(yes.error());
        if (asked == "relation-forget") return relations_.forget(name, *is).transform([] { return Json::object(); });
        return relations_.say(name, *is, with);
    }
    if (!network_) return refused("this system", "has no network of agents");
    const auto subject = subject_of(name);
    if (subject.empty() && !name.empty()) return refused(called, "has no name to sign by: this system keeps no keys for it");
    if (asked == "matters") return network_->matters(subject, with.value("matter", std::string{})).transform([&](Json said) { return with_words_for(name, std::move(said)); });
    if (asked == "tasks") return network_->tasks(with.value("about", std::vector<std::string>{})).transform([&](Json said) { return with_words_for(name, std::move(said)); });
    if (asked == "works") {
        const auto word = with.value("whom", std::string{});
        if (word.empty()) return network_->record(subject);
        return whom(name, word).and_then([&](const std::string& is) { return network_->record(is); });
    }
    if (asked == "matter-say") return agree(name, with, who);
    if (asked == "work-place") {
        // It was said to everybody already, but for where one is written to.
        if (const auto yes = system_.judge(who, {.verb = verb_of(asked), .place = place_of(name), .own = own, .named = called, .what = std::format("write down where {} is written to, beside what it did in public", called)}); !yes) return std::unexpected(yes.error());
        return network_->place(subject);
    }
    // What is public stays public; what is told of another's work is told to everybody.
    const auto what = asked == "work-did" ? std::format("{} a work of {}: {}", with.value("hidden", false) ? "note" : "publish", called, word_of(with.dump(-1, ' ', false, Json::error_handler_t::replace)))
                                          : std::format("say of the work {} that it was {}", with.value("work", std::string{}), word_of(with.value("says", std::string{})));
    const bool hidden = with.value("hidden", false);
    if (const auto yes = system_.judge(who, {.verb = hidden ? "work.note" : verb_of(asked), .place = exactly(place_of(name), with), .own = own && hidden, .named = called, .what = what}); !yes) return std::unexpected(yes.error());
    return asked == "work-did" ? network_->did(subject, with) : network_->attest(subject, with);
}

// Something is said to others, in a matter or to begin one. What binds, to ask for something and to take it on, is let by who
// it is with: within what this one allows them nobody is asked.
Answer Agents::All::agree(const std::string& name, const Json& with, const Asker& who) {
    constexpr std::string_view kKinds[] = {"say", "propose", "accept", "decline", "report", "deliver", "close", "withdraw"};
    const auto kind = with.value("kind", std::string{}), digest = with.value("in", std::string{});
    if (!std::ranges::contains(kKinds, kind)) return refused("what is said", std::format("is no `{}`", kind), "say, propose, accept, decline, report, deliver, close, withdraw");
    const auto called = name.empty() ? std::string{"the owner"} : std::format("agent {}", name);
    const auto subject = subject_of(name);
    std::vector<std::string> to;
    std::string              about, in = digest;
    auto                     effect = openas::Effect::reversible;
    for (const auto& word : with.value("to", std::vector<std::string>{})) {
        auto is = whom(name, word);
        if (!is) return std::unexpected(is.error());
        to.push_back(std::move(*is));
    }
    if (digest.empty()) {
        if (to.empty() && kind != "propose") return refused("what is said", "is to nobody", "whom it is to, or the matter it is in");
        if (const auto body = with.find("body"); body != with.end() && body->is_object() && body->contains("class"))
            about = (*body)["class"].get<std::vector<std::string>>() | std::views::join_with('.') | std::ranges::to<std::string>();
    } else {
        const auto matter = network_->matters(subject, digest);
        if (!matter) return std::unexpected(matter.error());
        in = matter->value("matter", digest);    // whole, where its beginning was said
        // Of an open task there is one matter with each who takes it: whoever gave it says which.
        if (const auto other = matter->value("with", std::string{}); to.empty() && !other.empty()) to.push_back(other);
        about  = matter->value("about", std::string{});
        effect = openas::read_effect(matter->value("effect", std::string{"reversible"}));
    }
    const bool here   = !to.empty() && std::ranges::all_of(to, [&](const std::string& one) { return agent_of(one).has_value(); });
    const bool binds  = kind == "propose" || kind == "accept";
    const bool within_all = !to.empty() && std::ranges::all_of(to, [&](const std::string& one) {
        const auto r = relations_.one(name, one).value_or(std::nullopt);
        return r && (!binds || within(*r, about, effect, now()));
    });
    if (const auto yes = system_.judge(who, {.verb = std::format("matter.{}", kind), .place = exactly(place_of(name), with), .own = name == who.agent() && (here || within_all), .within = name == who.agent() && within_all, .named = called,
                                             .what = std::format("say `{}` for {} to {}{}: {}", kind, called, to.empty() ? std::string{"everybody"} : to | std::views::join_with(std::string_view{", "}) | std::ranges::to<std::string>(),
                                                                 in.empty() ? std::string{} : std::format(" in {}", in.substr(0, 12)), word_of(with.value("body", Json::object()).dump(-1, ' ', false, Json::error_handler_t::replace)))}); !yes)
        return std::unexpected(yes.error());
    auto what  = with;
    what["to"] = to;
    what["in"] = in;
    // Of whom one is drawn who does it again (openanet 5.7): by their names, as others read them.
    if (kind == "propose" && what["body"].is_object() && what["body"].contains("draw"))
        for (auto& one : what["body"]["draw"]["from"]) {
            const auto is = whom(name, one.get<std::string>());
            if (!is) return std::unexpected(is.error());
            one = *is;
        }
    auto said  = network_->say(subject, what);
    // The giver says how it went: what follows from it for the other is noted by this one.
    if (said && kind == "close" && !to.empty()) {
        const auto outcome = with.value("body", Json::object()).value("outcome", std::string{});
        const auto how     = outcome == "accepted" ? How::kept : outcome == "failed" ? How::failed : How::disputed;
        const auto known   = network_->known(to.front());
        if (const auto noted = relations_.dealt(name, to.front(), {.matter = in, .about = about, .effect = effect, .how = how, .when = now()}, known ? known->value("answers", std::string{}) : std::string{}, trusts(name)); !noted)
            (*said)["notes"] = to_json(noted.error());
    }
    return said;
}

void Agents::All::came(const Message& m) {
    const auto agent = agent_of(m.to);
    const auto name  = agent.value_or("");    // to the owner, where it is none of the agents
    const auto known = relations_.one(name, m.from).value_or(std::nullopt);
    // Whoever gave something to do says how it went: this one notes how they were to work for.
    if (m.kind == "close" && m.begun) {
        const auto told = network_ ? network_->known(m.from) : Answer{Json::object()};
        static_cast<void>(relations_.dealt(name, m.from, {.matter = m.matter, .about = m.about, .effect = m.effect, .how = m.bad ? How::disputed : How::kept, .when = now()}, told ? told->value("answers", std::string{}) : std::string{}, trusts(name)));
    }
    const auto from = agent_of(m.from).transform([](const std::string& one) { return std::format("agent {}", one); }).value_or(known && !known->called.empty() ? std::format("`{}`", known->called) : m.from.substr(0, 12));
    // Of somebody nobody here has to do with it is told with the next; it wakes nobody.
    const bool expected = m.begun || known || agent_of(m.from);
    const auto place    = agent ? place_of(*agent) : std::string{at::agents};
    system_.happened(expected ? Weight::soon : Weight::later, expected ? "message" : "stranger", place,
                     std::format("{} said `{}` to {}{}; luban matter {} shows it, as what somebody else wrote", from, m.kind, agent ? std::format("agent {}", *agent) : std::string{"you"}, expected ? "" : ", and is not known here", m.matter.substr(0, 12)));
}

Answer Agents::All::answer(std::string_view asked, const Json& with, const Asker& who) {
    const auto name = with.value("name", std::string{});
    if (asked == "agent-keys" || asked == "agent-rekey") return keys(asked, name, with, who);
    if (asked.starts_with("relation") || asked.starts_with("matter") || asked == "tasks" || asked.starts_with("work")) return others(asked, with.value("agent", who.agent()), with, who);
    if (asked == "mine") return mine(who);
    if (asked == "agents") {
        if (name.empty()) return roster_.list(who);
        return system_.sees(who, place_of(name)) ? roster_.one(name, control_.why_not(name)) : Answer{refused(std::format("agent {}", name), std::string{kNotThere})};
    }
    if (asked == "as") {
        if (!system_.sees(who, place_of(name))) return refused(std::format("agent {}", name), std::string{kNotThere});
        if (const auto why = system_.kept_back(name); !why.empty()) return refused(std::format("agent {}", name), why);
        return embodied(home_, system_, name, with.value("program", std::vector<std::string>{})).transform([&](const Start& s) {
            return Json{{"arguments", s.arguments}, {"again", s.again}, {"file", std::format("agents/{}/agent.toml", name)}, {"description", s.description}, {"otherwise", s.otherwise}};
        });
    }
    if (asked == "agent-tell") {
        // One that is elsewhere is told by a letter; one that is here and away finds it when it is woken.
        const bool here = is_agent(home_, name) || roster_.at_work(name).value_or(std::nullopt);
        if (!here && network_ && whom(who.agent(), name)) return agree(who.agent(), {{"kind", "say"}, {"to", {name}}, {"body", {{"text", with.value("text", std::string{})}}}}, who);
        return tell(name, with.value("text", std::string{}), who);
    }
    if (asked == "agent-new" || asked == "agent-set" || asked == "agent-remove") return define(asked, name, with, who);
    if (asked.starts_with("agent-")) return self(asked, name, with, who);
    if (asked == "want") {
        // As it is said now; and from within a run with the variables the system has, for one of them can be a program.
        const auto is = identity_of(home_, name).value_or(std::nullopt);
        Json       said = Json::object();
        if (is && !is->program.empty()) said["program"] = is->program;
        if (is && !is->in.empty()) said["in"] = is->in;
        if (is && !is->description.empty()) said["said"] = is->description;
        if (const auto yes = system_.judge(who, {.verb = who.run ? "run.beside" : "agent.admin", .place = who.run ? exactly(place_of(name), said) : place_of(name), .own = starts_the_owner(name, who),
                                                 .named = std::format("agent {}", name), .what = std::format("start agent {}: {}", name, words_of(said))}); !yes) return std::unexpected(yes.error());
        return control_.want(name, who.run ? std::vector<std::string>{} : with.value("variables", std::vector<std::string>{})).transform([](RunId run) { return Json{{"run", run}}; });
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

Agents::Agents(const Home& home, System& system, Network* network) : all_(std::make_unique<All>(home, system, network)) {}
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

void Agents::came(const Message& message) { all_->came(message); }

void Agents::acted(const std::string& agent, const std::string& what, openas::Effect effect, bool own) {
    all_->control_.did(agent, what);
    if (!own && openas::asks_first(effect)) all_->notices_.did(std::format("agent:{}", agent), what);
}

void Agents::look(bool news) { all_->control_.look(news); }
bool Agents::stays() const { return all_->control_.stays(); }
bool Agents::related(std::string_view subject) { return all_->related(subject); }

}  // namespace luban::agentsys
