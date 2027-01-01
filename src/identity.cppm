// luban.agentsys.identity: who an agent is: a name. What it was let, its self, its home and what it does are by that name.
// The program that is its body is written in its definition, and may be another tomorrow (luban.agentsys.body).
//
// A definition is a file a person writes, `agent.toml`: what the agent is for, its program, when it is there; and what the
// system knows how to read of the run it does, which is passed on as it stands. One identity is there without a file:
// `admin`, which looks after the system. What sets it apart is that definition, and what the system lets it.
export module luban.agentsys.identity;

import std;
export import luban.agentsys.base;
export import luban.agentsys.home;
export import luban.agentsys.system;
export import luban.agentsys.wake;

export namespace luban::agentsys {

// Another system of its owner's that is sent what the agent is after each step, and can go on with it where this one is lost. With a
// `lease` the two agree beforehand: without a word from there for so long it acts here no more, and some time after that it does there.
struct Standby {
    std::string                         at;
    std::optional<std::chrono::seconds> lease;
    bool operator==(const Standby&) const = default;
};

struct Identity {
    std::string              name;
    std::string              purpose;           // what whoever made it wants of it
    std::vector<std::string> program;           // its body, and the arguments of that; empty: nobody said one yet
    Manner                   manner;            // of that body, where its definition says it
    bool                     always { false };  // it is there whenever the system is
    std::optional<std::chrono::seconds> tick;   // without an event for so long it looks around by itself; nothing: never
    Wakes                    wakes;             // what it is woken by, how often a day, and when it goes to sleep
    std::uint32_t            trusts { 8 };      // how often in a month it goes along with somebody unasked, at most (relations)
    std::optional<Standby>   standby;           // who can go on with it, where somebody can
    std::string              in;                // the environment it is in, where one is named
    std::string              description;       // what else is said of its run, for the system to read
    std::string              otherwise;         // what is said of that here, where its file does not
};

Result<Identity>                read_identity(std::string_view name, std::string_view toml);
// As its file says it, `admin` also as is said here; nothing where there is none.
Result<std::optional<Identity>> identity_of(const Home& home, std::string_view name);
// What its body is told: its purpose, and what is the same for each of them.
std::string                     told_of(const Identity& identity);

// What is said of an agent when it is made or changed; what is not said stays as a person wrote it.
struct Said {
    std::optional<std::string>              purpose, in, when, tick, limit, idle, standby, lease;    // the last two `none`: no more
    std::optional<std::vector<std::string>> program, wake;
};
Said                said_in(const Json& with);
Result<std::string> with_said(std::string_view toml, const Said& said);
Json                to_json(const Identity& identity);

}  // namespace luban::agentsys

module :private;

import luban.agentsys.written;

namespace luban::agentsys {

namespace {

// The agent that looks after the system, in the form of a person's agents/admin/agent.toml, whose words come before
// these. Its body is the person's to choose: it uses their account with a model.
constexpr std::string_view kAdminAgent = R"toml(
purpose = """
You look after this Luban system for its owner, and work with them. Keep an eye on what runs, on the services, on the \
room that is left and on what other agents ask. You may do nearly all your owner may: judge for yourself what helps, do \
it, and answer for them what others ask where `luban may` lets you. Told of an event, a run that failed say, look at \
it (`luban show N` for run N, with what it wrote last), judge why, set it right or tell your owner, and keep what helped \
with `luban remember`. What they would want to know, what you could not set right among it, tell them with `luban \
notify`, and nothing else. What waits for their word, ask once, and go on meanwhile. When nothing needs doing, do \
nothing and say so in a word."""
in   = "confined"
when = "always"
tick = "30m"
)toml";

// What every agent that has a name is told beside its purpose; `{}` is its name.
constexpr std::string_view kToldAgent =
    "You are `{}`, an agent on Luban OS. `luban me` says who you are, where you are, what you may do and what waits for you; "
    "`luban show <run | agent/NAME | service/NAME>` says all of one thing; `luban help` lists the commands, and each takes --json. "
    "You find the files you were given, and no others: `luban run --beside -- <program>` asks for one that finds more. "
    "What needs the owner's word comes back at once with the number of a question: go on with something else, or wait with "
    "`luban may <number> --wait`. What takes several steps is one script of these commands and not a call for each: one that is not "
    "done ends with another status than 0, and `stop`, `take` and their like take several runs at once, as `luban ps --ids` numbers them. "
    "Lines that begin with `[luban]` come from the system. Keep what you learn with "
    "`luban remember`, and look with `luban recall` before you do something for the second time.";

// Of an agent alone: the system reads the others.
constexpr std::string_view kOwn[] = {"purpose", "program", "when", "tick", "told", "again", "sessions", "wake", "limit", "idle", "trusts", "standby", "lease"};
constexpr auto kShortest = std::chrono::minutes{1};    // of a lease: a letter may take that long
constexpr std::string_view kNone = "none";

// `8/month`.
std::optional<std::uint32_t> read_trusts(std::string_view text) {
    std::uint32_t n   = 0;
    const auto    cut = text.find('/');
    const auto [at, bad] = std::from_chars(text.data(), text.data() + std::min(cut, text.size()), n);
    return cut != text.npos && text.substr(cut) == "/month" && bad == std::errc{} && at == text.data() + cut ? std::optional{n} : std::nullopt;
}

Result<Identity> read_one(std::string_view name, std::string_view toml) {
    Written  file {toml};
    Identity out {.name = std::string{name}, .purpose = file.word("purpose").value_or(""), .program = file.words("program").value_or(std::vector<std::string>{}),
                  .manner = {file.words("told").value_or(std::vector<std::string>{}), file.words("again").value_or(std::vector<std::string>{}), file.word("sessions").value_or("")},
                  .always = false, .tick = std::nullopt, .wakes = {}, .standby = std::nullopt, .in = file.word("in").value_or(""), .description = std::string{toml}, .otherwise = {}};
    constexpr std::string_view kWhen[] = {"asked", "always"};
    out.always = file.one_of("when", kWhen).value_or(0) == 1;
    if (file.has("tick") && !file.is("tick", "never")) out.tick = file.time("tick");
    file.is("tick", {});    // it is known, whatever it says
    if (auto wakes = read_wakes(file.words_or_word("wake").value_or(std::vector<std::string>{}), file.word("limit").value_or(""))) out.wakes = std::move(*wakes);
    else file.say("wake", wakes.error());
    out.wakes.idle = file.time("idle");
    if (const auto trusts = file.word("trusts")) {
        if (const auto n = read_trusts(*trusts)) out.trusts = *n;
        else file.say("trusts", std::format("`{}` is no measure: `8/month`", *trusts));
    }
    if (auto at = file.word("standby")) out.standby = Standby{std::move(*at), std::nullopt};
    if (const auto lease = file.time("lease")) {
        if (!out.standby) file.say("lease", "is of nobody: no `standby` is named, who would go on after it");
        else if (*lease < kShortest) file.say("lease", std::format("is shorter than {} s", std::chrono::seconds{kShortest}.count()));
        else out.standby->lease = *lease;
    }
    file.leave_the_rest();
    if (auto wrong = file.problems(); !wrong.empty()) return std::unexpected(std::move(wrong));
    for (const auto word : kOwn) out.description = without_word(out.description, word).value_or(out.description);
    return out;
}

}  // namespace

Result<Identity> read_identity(std::string_view name, std::string_view toml) {
    auto said = read_one(name, toml);
    if (!said || name != kAdmin) return said;
    // What a person writes of the admin comes before what is said here.
    const auto here = read_one(name, kAdminAgent).value();
    Written    words {toml};
    if (!words.has("purpose")) said->purpose = here.purpose;
    if (!words.has("when")) said->always = here.always;
    if (!words.has("tick")) said->tick = here.tick;
    if (!words.has("in") && !words.has("files")) {
        said->in        = here.in;
        said->otherwise = here.description;
    }
    words.leave_the_rest();
    return said;
}

Result<std::optional<Identity>> identity_of(const Home& home, std::string_view name) {
    if (!is_agents_name(name)) return std::nullopt;
    const auto text = read_file(home.definition(name));
    if (!text) return refused(plain(home.definition(name)), text.error());
    if (!*text && !is_agent(home, name)) return std::nullopt;
    auto identity = read_identity(name, text->value_or(""));
    if (identity) return std::move(*identity);
    for (auto& p : identity.error()) p.where = std::format("agents/{}/agent.toml: {}", name, p.where);
    return std::unexpected(std::move(identity.error()));
}

std::string told_of(const Identity& identity) {
    std::string every {kToldAgent};
    if (const auto at = every.find("{}"); at != every.npos) every.replace(at, 2, identity.name);
    return identity.purpose.empty() ? every : std::format("{}\n\n{}", identity.purpose, every);
}

Said said_in(const Json& with) {
    const auto word = [&](const char* name) { return with.contains(name) ? std::optional{with[name].get<std::string>()} : std::nullopt; };
    const auto words = [&](const char* name) { return with.contains(name) ? std::optional{with[name].get<std::vector<std::string>>()} : std::nullopt; };
    return {.purpose = word("purpose"), .in = word("in"), .when = word("when"), .tick = word("tick"), .limit = word("limit"), .idle = word("idle"), .standby = word("standby"), .lease = word("lease"), .program = words("program"), .wake = words("wake")};
}

Result<std::string> with_said(std::string_view toml, const Said& said) {
    std::string text {toml};
    bool        reads = true;
    const auto  put   = [&](std::string_view name, const std::string& value) {
        auto more = with_word(text, name, value);
        if (more) text = std::move(*more);
        reads = reads && more.has_value();
    };
    for (const auto& [name, value] : {std::pair{"purpose", &said.purpose}, {"in", &said.in}, {"when", &said.when}, {"tick", &said.tick}, {"limit", &said.limit}, {"idle", &said.idle}})
        if (*value) put(name, as_toml(std::string_view{**value}));
    // Without a standby there is no lease.
    const auto gone = [&](std::string_view name) {
        if (auto less = without_word(text, name)) text = std::move(*less);
        else reads = false;
    };
    if (said.standby && *said.standby == kNone) gone("standby"), gone("lease");
    else if (said.standby) put("standby", as_toml(std::string_view{*said.standby}));
    if (said.lease && *said.lease == kNone) gone("lease");
    else if (said.lease) put("lease", as_toml(std::string_view{*said.lease}));
    if (said.program) put("program", as_toml(std::span<const std::string>{*said.program}));
    if (said.wake) put("wake", as_toml(std::span<const std::string>{*said.wake}));
    if (!reads) return refused("its definition", "does not read as TOML");
    if (!text.ends_with('\n')) text += '\n';
    return text;
}

Json to_json(const Identity& one) {
    Json out {{"name", one.name}, {"named", true}, {"purpose", one.purpose}, {"program", one.program}, {"always", one.always}};
    if (!one.in.empty()) out["in"] = one.in;
    if (one.tick) out["tick"] = one.tick->count();
    if (one.wakes.any()) {
        out["wake"] = one.wakes.on;
        if (one.wakes.every) out["wake"].push_back(std::format("every {}s", one.wakes.every->count()));
        out["limit"] = one.wakes.most;
    }
    if (one.wakes.idle) out["idle"] = one.wakes.idle->count();
    if (one.standby) out["standby"] = one.standby->at;
    if (one.standby && one.standby->lease) out["lease"] = one.standby->lease->count();
    return out;
}

}  // namespace luban::agentsys
