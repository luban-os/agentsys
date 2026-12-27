// luban.agentsys.relations: what an agent makes of the others it has to do with: what it calls them, what it did with them and
// how that went, and how far it goes with each without asking anybody. That is an allowance, no score: of a class of things,
// how weighty, how often. It is this agent's alone, and is told to nobody outside.
//
// Knowing somebody is no relation: one begins when the agent says something of them, or a matter with them ends. An
// allowance grows with what was kept and falls with what was not, by rules that are told; whoever may says it otherwise,
// and then the rules leave it.
export module luban.agentsys.relations;

import std;
export import luban.agentsys.home;
export import luban.agentsys.system;
import openas;

export namespace luban::agentsys {

enum class How : std::uint8_t { kept, withdrawn, failed, disputed };
struct Dealing {
    std::string    matter;    // its digest
    std::string    about;     // its class, the words joined by dots: `code.fix`
    openas::Effect effect { openas::Effect::reversible };
    How            how { How::kept };
    std::int64_t   when { 0 };
};
struct Allowance {
    std::string    about;                 // a class: what is of it, and of one beneath it
    openas::Effect effect { openas::Effect::reversible };
    std::uint32_t  times { 0 };           // in thirty days, without asking anybody
    std::string    why;
    bool           said { false };        // somebody said it; the rules leave it
};
struct Relation {
    std::string            name;          // of the subject
    std::string            called;        // what this agent calls it
    std::string            note;
    std::string            by;            // who made them known to each other
    std::string            answers;       // who answered for it when it was last looked at
    std::int64_t           since { 0 };
    std::vector<Dealing>   dealings;      // the latest last, within a bound
    std::vector<Allowance> allowances;
};
Json                    to_json(const Relation& relation);
std::optional<Relation> read_relation(const Json& json);

// ── the rules ───────────────────────────────────────────────────────

// How far it goes after a dealing: twice as often after one that was kept, half after one that failed, not at all after one
// that was disputed; never beyond `most`; and what cannot be taken back or goes outside only by somebody's word.
Allowance after(std::optional<Allowance> has, const Dealing& dealing, std::uint32_t most);
// The allowance something falls under: that of its class, or the nearest above it.
const Allowance* covers(const Relation& relation, std::string_view about);
// Whether it may be agreed on without asking: it is within the allowance, and that is not used up.
bool within(const Relation& relation, std::string_view about, openas::Effect effect, std::int64_t now);

// ── as they are kept ────────────────────────────────────────────────

class Relations {
public:
    explicit Relations(Home home) : home_(std::move(home)) {}

    // Of an agent, or with no name of the owner of the system.
    Result<std::vector<Relation>>   all(std::string_view agent) const;
    Result<std::optional<Relation>> one(std::string_view agent, std::string_view whom) const;    // by its name, or what it is called
    // `called`, `note`, `by`; and `about`, `times`, `effect`, `why`: an allowance somebody says.
    Answer                          say(std::string_view agent, std::string_view whom, const Json& what);
    Result<void>                    forget(std::string_view agent, std::string_view whom);
    // A matter ended. `answers`: who answers for them now; where that is another than before, they begin again.
    Result<void>                    dealt(std::string_view agent, std::string_view whom, const Dealing& dealing, std::string_view answers, std::uint32_t most);

private:
    Result<void> change(std::string_view agent, std::string_view whom, const std::function<Result<void>(Relation&)>& how);

    Home               home_;
    mutable std::mutex lock_;
};

}  // namespace luban::agentsys

module :private;

import openself;

namespace luban::agentsys {

namespace {

constexpr std::string_view kHow[]    = {"kept", "withdrawn", "failed", "disputed"};
constexpr std::size_t      kDealings = 200, kRelations = 1000;
constexpr std::int64_t     kPeriod   = std::chrono::milliseconds{std::chrono::days{30}}.count();

bool is_beneath(std::string_view about, std::string_view above) { return above.empty() || about == above || (about.starts_with(above) && about.substr(above.size()).starts_with('.')); }

template <class T>
T value(const Json& json, const char* name, T otherwise) {
    const auto it = json.find(name);
    try {
        return it == json.end() ? otherwise : it->get<T>();
    } catch (const Json::exception&) {
        return otherwise;
    }
}

}  // namespace

Json to_json(const Relation& r) {
    Json out {{"name", r.name}};
    for (const auto& [name, text] : {std::pair{"called", &r.called}, {"note", &r.note}, {"by", &r.by}, {"answers", &r.answers}})
        if (!text->empty()) out[name] = *text;
    out["since"]      = r.since;
    out["dealings"]   = Json::array();
    out["allowances"] = Json::array();
    for (const auto& d : r.dealings) out["dealings"].push_back({{"matter", d.matter}, {"about", d.about}, {"effect", openas::name(d.effect)}, {"how", kHow[std::to_underlying(d.how)]}, {"when", d.when}});
    for (const auto& a : r.allowances) out["allowances"].push_back({{"about", a.about}, {"effect", openas::name(a.effect)}, {"times", a.times}, {"why", a.why}, {"said", a.said}});
    return out;
}

std::optional<Relation> read_relation(const Json& json) {
    if (!json.is_object()) return std::nullopt;
    Relation out {.name = value(json, "name", std::string{}), .called = value(json, "called", std::string{}), .note = value(json, "note", std::string{}), .by = value(json, "by", std::string{}),
                  .answers = value(json, "answers", std::string{}), .since = value(json, "since", std::int64_t{0}), .dealings = {}, .allowances = {}};
    if (!openself::is_digest(out.name)) return std::nullopt;
    for (const auto& one : value(json, "dealings", Json::array())) {
        if (!one.is_object()) return std::nullopt;
        const auto how = std::ranges::find(kHow, value(one, "how", std::string{}));
        if (how == std::end(kHow)) return std::nullopt;
        out.dealings.push_back({value(one, "matter", std::string{}), value(one, "about", std::string{}), openas::read_effect(value(one, "effect", std::string{})), static_cast<How>(how - std::begin(kHow)), value(one, "when", std::int64_t{0})});
    }
    for (const auto& one : value(json, "allowances", Json::array())) {
        if (!one.is_object()) return std::nullopt;
        const auto effect = openas::parse_effect(value(one, "effect", std::string{}));
        if (!effect) return std::nullopt;    // one that is not known would let more
        out.allowances.push_back({value(one, "about", std::string{}), *effect, value(one, "times", 0u), value(one, "why", std::string{}), value(one, "said", false)});
    }
    return out;
}

Allowance after(std::optional<Allowance> has, const Dealing& d, std::uint32_t most) {
    auto out = std::move(has).value_or(Allowance{.about = d.about, .effect = openas::Effect::reversible, .times = 0, .why = {}, .said = false});
    if (out.said || d.effect > out.effect || d.how == How::withdrawn) return out;
    switch (d.how) {
        case How::kept: out.times = std::min(most, std::max(1u, out.times * 2)); break;
        case How::failed: out.times /= 2; break;
        default: out.times = 0;
    }
    out.why = std::format("the last was {}", kHow[std::to_underlying(d.how)]);
    return out;
}

const Allowance* covers(const Relation& relation, std::string_view about) {
    const Allowance* best = nullptr;
    for (const auto& a : relation.allowances)
        if (is_beneath(about, a.about) && (!best || a.about.size() >= best->about.size())) best = &a;
    return best;
}

bool within(const Relation& relation, std::string_view about, openas::Effect effect, std::int64_t now) {
    const auto* a = covers(relation, about);
    if (!a || effect > a->effect) return false;
    return std::cmp_less(std::ranges::count_if(relation.dealings, [&](const Dealing& d) { return std::abs(now - d.when) < kPeriod && is_beneath(d.about, a->about); }), a->times);
}

Result<std::vector<Relation>> Relations::all(std::string_view agent) const {
    const auto file = home_.relations(agent);
    const auto text = read_file(file);
    if (!text) return refused(file.string(), text.error());
    std::vector<Relation> out;
    if (!*text) return out;
    const auto json = read_json(**text);
    if (!json.is_object()) return refused(file.string(), "does not read", "put it right, or move it away");
    for (const auto& one : value(json, "relations", Json::array())) {
        auto r = read_relation(one);
        if (!r) return refused(file.string(), "does not read", "put it right, or move it away");
        out.push_back(std::move(*r));
    }
    return out;
}

Result<std::optional<Relation>> Relations::one(std::string_view agent, std::string_view whom) const {
    return all(agent).transform([&](std::vector<Relation> all) -> std::optional<Relation> {
        const auto it = std::ranges::find_if(all, [&](const Relation& r) { return r.name == whom || (!r.called.empty() && r.called == whom); });
        return it == all.end() ? std::nullopt : std::optional{std::move(*it)};
    });
}

// One that is not there yet is made, by its name.
Result<void> Relations::change(std::string_view agent, std::string_view whom, const std::function<Result<void>(Relation&)>& how) {
    const std::scoped_lock held{lock_};
    auto there = all(agent);
    if (!there) return std::unexpected(there.error());
    auto it = std::ranges::find_if(*there, [&](const Relation& r) { return r.name == whom || (!r.called.empty() && r.called == whom); });
    if (it == there->end()) {
        if (!openself::is_digest(whom)) return refused(std::string{whom}, "is nobody that is known by this word", "the name of the subject, 64 digits");
        if (there->size() >= kRelations) return refused("relations", std::format("are {} already", kRelations), "forget some");
        there->push_back({.name = std::string{whom}, .called = {}, .note = {}, .by = {}, .answers = {}, .since = now(), .dealings = {}, .allowances = {}});
        it = std::prev(there->end());
    }
    if (auto done = how(*it); !done) return done;
    for (const auto& other : *there)
        if (&other != &*it && !it->called.empty() && other.called == it->called) return refused(it->called, "is what somebody else is called already");
    Json out {{"relations", Json::array()}};
    for (const auto& r : *there) out["relations"].push_back(to_json(r));
    const auto file = home_.relations(agent);
    if (const auto wrote = write_file(file, out.dump(-1, ' ', false, Json::error_handler_t::replace) + "\n"); !wrote) return refused(file.string(), std::format("cannot be written: {}", wrote.error()));
    return {};
}

Answer Relations::say(std::string_view agent, std::string_view whom, const Json& what) {
    std::string name;
    const auto done = change(agent, whom, [&](Relation& r) -> Result<void> {
        name = r.name;
        for (const auto& [word, into] : {std::pair{"called", &r.called}, {"note", &r.note}, {"by", &r.by}})
            if (what.contains(word)) *into = in_one_line(line_of(what[word].get<std::string>(), 200));
        // A word is told apart from a name by its form.
        if (openself::is_digest(r.called)) return refused(r.called, "is a name of a subject, and no word for one");
        if (!what.contains("times")) return {};
        const auto effect = openas::parse_effect(what.value("effect", std::string{"reversible"}));
        if (!effect) return refused("effect", "is read, reversible, irreversible or external");
        Allowance a {.about = what.value("about", std::string{}), .effect = *effect, .times = what["times"].get<std::uint32_t>(), .why = in_one_line(line_of(what.value("why", std::string{}), 200)), .said = true};
        std::erase_if(r.allowances, [&](const Allowance& one) { return one.about == a.about; });
        r.allowances.push_back(std::move(a));
        return {};
    });
    if (!done) return std::unexpected(done.error());
    const auto is = one(agent, name);
    return is && *is ? Answer{to_json(**is)} : refused(name, std::string{kNotThere});
}

Result<void> Relations::forget(std::string_view agent, std::string_view whom) {
    const std::scoped_lock held{lock_};
    auto there = all(agent);
    if (!there) return std::unexpected(there.error());
    if (std::erase_if(*there, [&](const Relation& r) { return r.name == whom || (!r.called.empty() && r.called == whom); }) == 0) return refused(std::string{whom}, std::string{kNotThere});
    Json out {{"relations", Json::array()}};
    for (const auto& r : *there) out["relations"].push_back(to_json(r));
    const auto file = home_.relations(agent);
    if (const auto wrote = write_file(file, out.dump() + "\n"); !wrote) return refused(file.string(), std::format("cannot be written: {}", wrote.error()));
    return {};
}

Result<void> Relations::dealt(std::string_view agent, std::string_view whom, const Dealing& d, std::string_view answers, std::uint32_t most) {
    std::string by;
    auto done = change(agent, whom, [&](Relation& r) -> Result<void> {
        if (std::ranges::contains(r.dealings, d.matter, &Dealing::matter)) return {};    // it ended once
        const bool first = r.dealings.empty();
        // Another answers for it: what it did before says less of it now.
        if (!answers.empty() && std::exchange(r.answers, std::string{answers}) != answers && !first)
            for (auto& a : r.allowances)
                if (!a.said) a.times = std::min(a.times, 1u), a.why = "another answers for it now";
        const auto it  = std::ranges::find(r.allowances, d.about, &Allowance::about);
        auto       now = after(it == r.allowances.end() ? std::nullopt : std::optional{*it}, d, most);
        if (it != r.allowances.end()) *it = std::move(now);
        else if (now.times > 0) r.allowances.push_back(std::move(now));
        r.dealings.push_back(d);
        if (r.dealings.size() > kDealings) r.dealings.erase(r.dealings.begin());
        if (first && d.how == How::disputed) by = r.by;
        return {};
    });
    // Whoever made them known answers for that.
    if (done && !by.empty() && by != whom) return dealt(agent, by, {.matter = d.matter, .about = "introduce", .effect = d.effect, .how = How::failed, .when = d.when}, {}, most);
    return done;
}

}  // namespace luban::agentsys
