// luban.agentsys.roster: which agents there are and how it is with each: those that have a name, whether or not they are there,
// and those without one that run now. Of an agent that somebody started past luban nothing is known here but what it
// wrote down (luban.agentsys.sessions).
export module luban.agentsys.roster;

import std;
export import luban.agentsys.identity;
export import luban.agentsys.self;

export namespace luban::agentsys {

class Roster {
public:
    explicit Roster(Selves& selves) : home_(selves.home()), system_(selves.system()), selves_(selves) {}

    // Those whoever asks may know of.
    Answer list(const Asker& who) const;
    // One that has a name, whole; `why_not`: why it is not there, where that is known.
    Answer one(const std::string& name, const std::string& why_not) const;
    Answer make(const std::string& name, const Json& with, const std::string& by) const;
    Answer change(const std::string& name, const Json& with) const;
    Answer remove(const std::string& name) const;

    // The run an agent does now, by its name, by the one it has while it runs (`omp-12`) or by the number of its run.
    Result<std::optional<Run>> at_work(const std::string& called) const;

private:
    Home        home_;
    System&     system_;
    Selves&     selves_;
};

}  // namespace luban::agentsys

module :private;

import luban.agentsys.skills;
import openas;

namespace luban::agentsys {

namespace {

namespace fs = std::filesystem;

// Whether a run is the work of an agent.
bool is_agents(const Run& r) { return r.active && !r.beside && r.who.kind == openas::Kind::agent; }

// Where it is and how: its run, and who started it.
Json now_of(const Run& r) {
    Json out {{"run", r.id}, {"state", r.state}};
    if (!r.who.via.empty()) out["by"] = r.who.via.back();
    return out;
}

}  // namespace

Result<std::optional<Run>> Roster::at_work(const std::string& called) const {
    return system_.runs(false, {}).transform([&](const std::vector<Run>& all) -> std::optional<Run> {
        for (const auto& r : all | std::views::reverse)
            if (is_agents(r) && (r.who.name == called || std::to_string(r.id) == called)) return r;
        return std::nullopt;
    });
}

Answer Roster::list(const Asker& who) const {
    Json out = Json::array();
    const auto running = system_.runs(false, {});
    if (!running) return std::unexpected(running.error());
    const auto its = who.run ? system_.runs(false, who.run) : running;
    if (!its) return std::unexpected(its.error());
    const auto named = agents_of(home_);
    for (const auto& name : named) {
        if (!system_.sees(who, std::format("{}/{}", at::agents, name))) continue;
        const auto is  = identity_of(home_, name);
        Json       one = is && *is ? to_json(**is) : Json{{"name", name}, {"named", true}};
        if (!is) one["why"] = text_of(is.error());
        for (const auto& r : *running)
            if (is_agents(r) && r.who.name == name) one.update(now_of(r));
        out.push_back(std::move(one));
    }
    for (const auto& r : *its) {
        if (!is_agents(r) || std::ranges::contains(named, r.who.name)) continue;
        Json one {{"name", r.who.name}, {"named", false}, {"program", r.arguments}, {"in", r.in}};
        one.update(now_of(r));
        out.push_back(std::move(one));
    }
    return out;
}

Answer Roster::one(const std::string& name, const std::string& why_not) const {
    const auto is = identity_of(home_, name);
    if (!is) return std::unexpected(is.error());
    if (!*is) return refused(std::format("agent {}", name), std::string{kNotThere});
    auto out = to_json(**is);
    out["home"]       = plain(home_.agent(name));
    out["definition"] = plain(home_.definition(name));
    const auto r = at_work(name);
    if (!r) return std::unexpected(r.error());
    if (*r) out.update(now_of(**r));
    else if (!why_not.empty()) out["why"] = why_not;
    return out;
}

Answer Roster::make(const std::string& name, const Json& with, const std::string& by) const {
    if (!is_agents_name(name)) return refused(std::format("agent {}", name), "is no name for one: small letters, digits, `-` and `_`");
    if (name == kAdmin) return refused("agent admin", "is there already", "luban agent set admin -- <program>");
    std::error_code ec;
    const auto directory = home_.agent(name);
    if (fs::exists(directory, ec)) return refused(std::format("agent {}", name), "is there already", std::format("luban agent set {}", name));
    const auto text = with_said({}, said_in(with));
    if (!text) return std::unexpected(text.error());
    if (const auto reads = read_identity(name, *text); !reads) return std::unexpected(reads.error());
    fs::create_directories(directory / "home", ec);
    if (ec) return refused(plain(directory), ec.message());
    if (const auto written = write_file(home_.definition(name), *text); !written) return refused(plain(home_.definition(name)), written.error());
    if (const auto self = selves_.of(name, by); !self) return std::unexpected(self.error());
    return one(name, {});
}

Answer Roster::change(const std::string& name, const Json& with) const {
    if (!is_agent(home_, name)) return refused(std::format("agent {}", name), std::string{kNotThere}, std::format("luban agent new {}", name));
    const auto file = home_.definition(name);
    const auto is   = read_file(file);
    if (!is) return refused(plain(file), is.error());
    const auto text = with_said(*is ? std::string_view{**is} : std::string_view{}, said_in(with));
    if (!text) return std::unexpected(text.error());
    if (const auto reads = read_identity(name, *text); !reads) return std::unexpected(reads.error());
    std::error_code ignored;
    fs::create_directories(home_.agent(name) / "home", ignored);
    if (const auto written = write_file(file, *text); !written) return refused(plain(file), written.error());
    auto out = one(name, {});
    if (out && out->contains("run")) (*out)["later"] = "it is at work as it was, and is so from its next start";
    return out;
}

Answer Roster::remove(const std::string& name) const {
    if (!is_agent(home_, name)) return refused(std::format("agent {}", name), std::string{kNotThere});
    const auto r = at_work(name);
    if (!r) return std::unexpected(r.error());
    if (*r) return refused(std::format("agent {}", name), std::format("is at work in run {}", (*r)->id), std::format("luban stop {}", (*r)->id));
    const auto held    = selves_.hold();
    const auto subject = selves_.of(name).transform([](const Self& self) { return self.subject(); }).value_or("");
    std::error_code ec;
    fs::remove_all(home_.agent(name), ec);
    if (ec) return refused(std::format("agent {}", name), ec.message());
    selves_.removed(name);
    if (!subject.empty()) selves_.system().forget_subject(subject);
    // Another of that name begins with none of its standing.
    auto       tracks = read_tracks(read_file(home_.tracks()).value_or(std::nullopt).value_or(""));
    const auto own    = track_of(name, {});
    if (std::erase_if(tracks, [&](const auto& one) { return one.first.starts_with(own); }) != 0) static_cast<void>(write_file(home_.tracks(), written(tracks)));
    return Json::object();
}

}  // namespace luban::agentsys
