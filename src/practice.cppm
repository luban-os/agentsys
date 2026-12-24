// luban.agentsys.practice: the skills as they are used (luban.agentsys.skills): which fit, how each stands, and what
// makes it stand higher or lower. A check is a program whose end the system sees; whether a use solved its problem is told
// by the memory, once the problem stayed away or came back. What an agent says of its skill counts for nothing here.
//
// Whose skills are meant is an agent's name, or empty for the system's, and was judged before. How a skill of an agent's
// own stands now, and that it is gone, is a line in its history.
export module luban.agentsys.practice;

import std;
export import luban.agentsys.self;
export import luban.agentsys.skills;

export namespace luban::agentsys {

class Practice {
public:
    explicit Practice(Selves& selves) : selves_(selves) {}

    // Those an agent sees that fit, the best first; and one of them, whole, with what it says.
    Answer list(const std::string& agent, const Json& with);
    Answer show(const std::string& agent, const std::string& name);
    Answer make(const std::string& whose, const std::string& name, const Json& with);
    // Whether its check returns 0, tried apart so that it leaves nothing, and gets nothing that run `as` has not.
    Answer check(const std::string& whose, const std::string& name, const Json& with, As as);
    // Whether one can be given to all, as far as that is known before anybody is asked about it.
    Result<Kept> shareable(const std::string& whose, const std::string& name, bool replace);
    // `content`: what it was when somebody was asked about it, and is still.
    Answer share(const std::string& whose, const std::string& name, bool replace, const std::string& content = {});
    Answer remove(const std::string& whose, const std::string& name);
    Answer reflex(const std::string& whose, const std::string& name, bool on);

    // What there is of it now, by its digest; empty where there is none, or it does not read.
    std::string content(const std::string& whose, const std::string& name);
    // Whose a skill of that name is for an agent: its own, else the system's; nothing where there is none.
    std::optional<std::string> whose(const std::string& agent, const std::string& name);
    // What there is for a problem, in a line for whoever has it; and what runs for it by itself.
    std::string         line_for(const std::string& agent, std::string_view print);
    std::optional<Kept> by_itself(const std::string& agent, std::string_view print);
    // The skill whose program a file is, of those an agent sees, as a place; empty where it is none's.
    std::string         place_of(const std::string& agent, const std::filesystem::path& program);
    // What was done about a problem, as the memory has it, and how it went.
    void went(const Json& settled);

private:
    std::vector<Kept> all(const std::string& agent);
    Result<Kept>      one(const std::string& whose, const std::string& name);
    // The track of a skill as `how` says of the one it has; true where it stands differently after.
    bool         changes(const std::string& whose, const std::string& name, const std::function<Track(Track)>& how);
    Result<void> told(const std::string& whose, std::string_view name, Entry::Kind kind, std::string_view standing);
    Result<void> told_if(bool changed, const std::string& whose, const std::string& name);

    Selves& selves_;
};

// A skill as a grant and the memory name it.
std::string place_of_skill(const std::string& whose, std::string_view name);
// How the memory says that one was run, before its place, and after it that it failed.
inline constexpr std::string_view kRanSkill = "skill.run ", kFailed = " failed";

}  // namespace luban::agentsys

module :private;

import luban.agentsys.memory;

namespace luban::agentsys {

namespace {

Tracks tracks_at(const Home& home) {
    const auto text = read_file(home.tracks());
    return text && *text ? read_tracks(**text) : Tracks{};
}

std::string text_in(const Json& with, const char* name) { return with.value(name, std::string{}); }

}  // namespace

std::string place_of_skill(const std::string& whose, std::string_view name) {
    return whose.empty() ? std::format("{}/{}", at::skills, name) : std::format("{}/{}/skills/{}", at::agents, whose, name);
}

std::vector<Kept> Practice::all(const std::string& agent) {
    Problems unread;
    return seen_by(selves_.home(), agent, tracks_at(selves_.home()), unread);
}

Result<Kept> Practice::one(const std::string& whose, const std::string& name) {
    const auto& home = selves_.home();
    if (!is_skills_name(name) || !std::ranges::contains(skills_in(home.skills(whose)), name)) return refused(std::format("skill {}", name), std::string{kNotThere}, "luban skill");
    return kept_in(home, whose, name, tracks_at(home));
}

std::optional<std::string> Practice::whose(const std::string& agent, const std::string& name) {
    const auto held = selves_.hold();
    for (const auto& of : {agent, std::string{}})
        if (is_skills_name(name) && std::ranges::contains(skills_in(selves_.home().skills(of)), name)) return of;
    return std::nullopt;
}

// Under the lock.
bool Practice::changes(const std::string& whose, const std::string& name, const std::function<Track(Track)>& how) {
    const auto& home    = selves_.home();
    auto        tracks  = tracks_at(home);
    const auto  content = content_of(home.skills(whose) / name);
    if (!content) return false;
    auto&      track = tracks[track_of(whose, name)];
    const auto was   = track.standing;
    track            = how(of_content(track, *content));
    if (const auto kept = write_file(home.tracks(), written(tracks)); !kept) {
        selves_.system().note({{"what", "how the skills stand is not written"}, {"why", kept.error()}});
        return false;
    }
    return track.standing != was;
}

// The system's skills are no part of anybody's self.
Result<void> Practice::told(const std::string& whose, std::string_view name, Entry::Kind kind, std::string_view standing) {
    if (whose.empty()) return {};
    return selves_.add(whose, kind, "skill", {{"name", name}, {"standing", standing}});
}

Result<void> Practice::told_if(bool changed, const std::string& whose, const std::string& name) {
    if (!changed) return {};
    const auto kept = one(whose, name);
    if (!kept) return std::unexpected(kept.error());
    return told(whose, name, Entry::Kind::fact, standing_name(kept->track.standing));
}

Answer Practice::list(const std::string& agent, const Json& with) {
    const auto held = selves_.hold();
    Problems   unread;
    const auto kept = seen_by(selves_.home(), agent, tracks_at(selves_.home()), unread);
    const Sought sought {.words = with.value("words", std::vector<std::string>{}), .verb = text_in(with, "verb"), .place = text_in(with, "place"), .print = text_in(with, "print")};
    Json out {{"skills", Json::array()}};
    for (const auto& k : fitting(kept, sought, with.value("most", std::size_t{50}))) out["skills"].push_back(to_json(k));
    if (!unread.empty()) out["unread"] = to_json(unread);
    return out;
}

Answer Practice::show(const std::string& agent, const std::string& name) {
    const auto of = whose(agent, name);
    if (!of) return refused(std::format("skill {}", name), std::string{kNotThere}, "luban skill");
    const auto held = selves_.hold();
    const auto kept = one(*of, name);
    if (!kept) return std::unexpected(kept.error());
    auto out = to_json(*kept);
    // What another wrote, and no word of the system's.
    out["how"] = {{"content", "file"}, {"text", read_file(kept->at / "SKILL.md").value_or(std::nullopt).value_or("")}};
    return out;
}

Answer Practice::make(const std::string& whose, const std::string& name, const Json& with) {
    const auto held = selves_.hold();
    if (const auto ready = selves_.ready(whose); !ready) return std::unexpected(ready.error());
    const auto file = [&](const char* what) { return with.contains(what) ? std::optional{with[what].get<std::string>()} : std::nullopt; };
    const auto made = make_skill(selves_.home().skills(whose), {.name = name, .description = text_in(with, "description"), .how = text_in(with, "how"), .toml = text_in(with, "about"), .run = file("run"), .check = file("check")},
                                 with.value("replace", false));
    if (!made) return std::unexpected(made.error());
    changes(whose, name, [](Track t) { return t; });    // of another content, it begins again
    const auto kept = one(whose, name);
    if (!kept) return std::unexpected(kept.error());
    if (const auto done = told(whose, name, Entry::Kind::meaning, standing_name(kept->track.standing)); !done) return std::unexpected(done.error());
    return to_json(*kept);
}

Answer Practice::check(const std::string& whose, const std::string& name, const Json& with, As as) {
    std::string content;
    Kept        kept;
    {
        const auto held = selves_.hold();
        if (const auto ready = selves_.ready(whose); !ready) return std::unexpected(ready.error());
        auto there = one(whose, name);
        if (!there) return std::unexpected(there.error());
        kept    = std::move(*there);
        content = kept.track.content;
    }
    if (!kept.skill.checks) return refused(std::format("skill {}", name), "has no `check` that proves it", "write one: luban skill new --check <file> --replace");
    const auto status = selves_.system().try_apart(kept.at / "check", with, as);
    if (!status) return std::unexpected(status.error());
    const bool passed = *status == 0;
    const auto held   = selves_.hold();
    // Of what was checked, and of nothing that was written meanwhile.
    if (const auto there = content_of(kept.at); !there || (!content.empty() && *there != content)) return refused(std::format("skill {}", name), "was changed while it was checked", std::format("luban skill check {}", name));
    const bool moved = changes(whose, name, [&](Track t) { return checked(std::move(t), passed); });
    if (const auto done = told_if(moved, whose, name); !done) return std::unexpected(done.error());
    auto out = one(whose, name).transform([](const Kept& k) { return to_json(k); });
    if (out) (*out)["passed"] = passed;
    return out;
}

// It goes to all as it is: one with a key in any of its files does not.
Result<Kept> Practice::shareable(const std::string& whose, const std::string& name, bool replace) {
    const auto held = selves_.hold();
    if (whose.empty()) return refused(std::format("skill {}", name), "is the system's already");
    auto kept = one(whose, name);
    if (!kept) return kept;
    if (!replace && std::ranges::contains(skills_in(selves_.home().skills({})), name)) return refused(std::format("skill {}", name), "is there already");
    const auto files = files_of_skill(kept->at);
    if (!files) return std::unexpected(files.error());
    if (const auto where = secret_in(*files, selves_.system())) return refused(std::format("skill {}", name), std::format("holds a secret, in its {}", *where), "let it read the secret where it is kept");
    return kept;
}

Answer Practice::share(const std::string& whose, const std::string& name, bool replace, const std::string& content) {
    const auto held = selves_.hold();
    const auto kept = shareable(whose, name, replace);
    if (!kept) return std::unexpected(kept.error());
    // It is the one that was asked about.
    if (!content.empty() && content_of(kept->at).value_or("") != content) return refused(std::format("skill {}", name), "is another by now than the one that was asked about", std::format("luban skill share {}", name));
    const auto shared = share_skill(selves_.home().skills(whose), name, selves_.home().skills({}), replace);
    if (!shared) return std::unexpected(shared.error());
    changes({}, name, [&](Track t) { return *shared == kept->track.content ? handed_on(kept->track) : t; });
    return one({}, name).transform([](const Kept& k) { return to_json(k); });
}

Answer Practice::remove(const std::string& whose, const std::string& name) {
    const auto held = selves_.hold();
    if (const auto ready = selves_.ready(whose); !ready) return std::unexpected(ready.error());
    if (const auto kept = one(whose, name); !kept) return std::unexpected(kept.error());
    if (const auto gone = remove_skill(selves_.home().skills(whose), name); !gone) return std::unexpected(gone.error());
    auto tracks = tracks_at(selves_.home());
    tracks.erase(track_of(whose, name));
    if (const auto kept = write_file(selves_.home().tracks(), written(tracks)); !kept)
        selves_.system().note({{"what", "how the skills stand is not written"}, {"why", kept.error()}});
    if (const auto done = told(whose, name, Entry::Kind::meaning, "gone"); !done) return std::unexpected(done.error());
    return Json::object();
}

Answer Practice::reflex(const std::string& whose, const std::string& name, bool on) {
    const auto held = selves_.hold();
    if (const auto ready = selves_.ready(whose); !ready) return std::unexpected(ready.error());
    const auto kept = one(whose, name);
    if (!kept) return std::unexpected(kept.error());
    bool moved = false;
    if (on) {
        const auto may = as_reflex(kept->skill, kept->track);
        if (!may) return std::unexpected(may.error());
        moved = changes(whose, name, [&](Track) { return *may; });
    } else {
        moved = changes(whose, name, [](Track t) { return no_reflex(std::move(t)); });
    }
    if (const auto done = told_if(moved, whose, name); !done) return std::unexpected(done.error());
    return one(whose, name).transform([](const Kept& k) { return to_json(k); });
}

std::string Practice::content(const std::string& whose, const std::string& name) {
    const auto held = selves_.hold();
    const auto kept = one(whose, name);
    return kept ? content_of(kept->at).value_or("") : std::string{};
}

std::string Practice::line_for(const std::string& agent, std::string_view print) {
    const auto held = selves_.hold();
    const auto fit = fitting(all(agent), {.words = {}, .verb = {}, .place = {}, .print = std::string{print}}, 1);
    if (fit.empty() || !std::ranges::contains(fit.front().skill.problems, print)) return {};
    const auto& k = fit.front();
    return std::format("skill {} is for it ({}, solved {} of {}): {}", k.skill.name, standing_name(k.track.standing), k.track.solved, k.track.solved + k.track.unsolved,
                       k.skill.runs ? std::format("luban skill run {}", k.skill.name) : std::format("luban show skill/{}", k.skill.name));
}

std::string Practice::place_of(const std::string& agent, const std::filesystem::path& program) {
    const auto held = selves_.hold();
    for (const auto& k : all(agent))
        if (plain(k.at / "run") == plain(program)) return place_of_skill(k.agent, k.skill.name);
    return {};
}

std::optional<Kept> Practice::by_itself(const std::string& agent, std::string_view print) {
    const auto held = selves_.hold();
    return reflex_for(all(agent), print);
}

void Practice::went(const Json& settled) {
    for (const auto& c : settled) {
        const auto all = c.value("did", std::vector<std::string>{});
        for (const auto& did : all) {
            if (!did.starts_with(kRanSkill) || did.ends_with(kFailed)) continue;
            // `skills/<name>`, or `agents/<agent>/skills/<name>`.
            const auto place = std::string_view{did}.substr(kRanSkill.size());
            const auto name  = std::string{place.substr(place.rfind('/') + 1)};
            const auto agent = place.starts_with(at::agents) ? std::string{place.substr(at::agents.size() + 1, place.find('/', at::agents.size() + 1) - at::agents.size() - 1)} : std::string{};
            const auto held  = selves_.hold();
            // It is judged by the problem it says it is for: what else was in hand says nothing of it.
            const auto kept = one(agent, name);
            if (!kept || !std::ranges::contains(kept->skill.problems, c.value("print", std::string{}))) continue;
            const bool solved = c.value("solved", false) && !std::ranges::contains(all, did + std::string{kFailed});
            const bool moved  = changes(agent, name, [&](Track t) { return used(std::move(t), solved, now()); });
            if (const auto done = told_if(moved, agent, name); !done) selves_.system().note({{"what", "a history is not written"}, {"why", text_of(done.error())}});
        }
    }
}

}  // namespace luban::agentsys
