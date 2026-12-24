// luban.agentsys.sessions: what the agent programs here wrote down of themselves, whoever started them. Luban reads it as it
// lies, for whoever may see every agent, and takes it for what somebody else wrote: nothing is settled by it.
export module luban.agentsys.sessions;

import std;
export import luban.agentsys.home;
export import luban.agentsys.system;

export namespace luban::agentsys {

// Where an agent program writes all its sessions: what luban knows and what a person writes of programs and of agents,
// where the directory is there and nobody said it is private.
struct Sessions {
    std::string program;
    std::string agent;        // whose home it is in; empty: the person's
    std::string directory;
};
std::vector<Sessions> sessions_of(const Home& home, System& system);

// The latest sessions, the newest first; and the end of one of those, by its place in that list.
Answer sessions(const Home& home, System& system, std::size_t most);
Answer session(const Home& home, System& system, const std::string& file, std::size_t bytes);

}  // namespace luban::agentsys

module :private;

import luban.agentsys.body;

namespace luban::agentsys {

namespace fs = std::filesystem;

namespace {

// A directory beneath a home, which an agent can write in: through no link, or it would be whatever that one says. What
// is the first beneath a person's own home the person may have put elsewhere: an agent has it at that name, and cannot
// change it for another.
bool is_itself(const fs::path& home, std::string_view beneath, bool persons) {
    std::error_code none;
    auto            at = home;
    bool            first = persons;
    for (const auto part : beneath | std::views::split('/')) {
        at /= std::string_view{part};
        if (!std::exchange(first, false) && fs::is_symlink(at, none)) return false;
    }
    return fs::is_directory(at, none);
}

}  // namespace

std::vector<Sessions> sessions_of(const Home& home, System& system) {
    const auto            manners = manners_known(system.manners());
    std::vector<Sessions> out;
    std::error_code       none;
    const auto add = [&](const std::string& program, const std::string& agent, const std::string& said, const fs::path& its_home) {
        if (said.empty() || said == "private") return;
        const bool at_home   = said.starts_with("~/");
        auto       directory = at_home ? plain(its_home / said.substr(2)) : said;
        if ((at_home ? is_itself(its_home, std::string_view{said}.substr(2), agent.empty()) : fs::is_directory(directory, none)) && !std::ranges::contains(out, directory, &Sessions::directory)) out.push_back({program, agent, std::move(directory)});
    };
    if (!home.person.empty())
        for (const auto& [program, manner] : manners) add(program, {}, manner.sessions, home.person);
    // An agent that has a home of its own has them there, but for what its program is given of the person's.
    for (const auto& name : agents_of(home)) {
        const auto identity = identity_of(home, name).value_or(std::nullopt);
        if (!identity || identity->program.empty()) continue;
        const auto program = called(identity->program.front());
        const auto known   = manners.find(program);
        add(program, name, !identity->manner.sessions.empty() ? identity->manner.sessions : known != manners.end() ? known->second.sessions : std::string{}, home.agent(name) / "home");
    }
    return out;
}

// The end of a file beneath a directory, through no link: what is there may have been put there by anybody.
std::optional<std::string> end_of(const std::string& directory, std::string_view beneath, std::size_t most) {
    auto at = fs::path{directory};
    std::error_code none;
    for (const auto part : beneath | std::views::split('/')) {
        at /= std::string_view{part};
        if (fs::is_symlink(at, none)) return std::nullopt;
    }
    std::ifstream in {at, std::ios::binary};
    const auto    size = fs::file_size(at, none);
    if (!in || none) return std::nullopt;
    if (size > most) in.seekg(static_cast<std::streamoff>(size - most));
    return std::string{std::istreambuf_iterator<char>{in}, {}};
}

Answer sessions(const Home& home, System& system, std::size_t most) {
    struct Found {
        const Sessions* of;
        std::string     file;
        std::int64_t    when;
        std::uintmax_t  size;
    };
    const auto all = sessions_of(home, system);
    std::vector<Found> found;
    std::error_code    ec;
    for (const auto& s : all) {
        for (fs::recursive_directory_iterator it {s.directory, fs::directory_options::skip_permission_denied, ec}, end; !ec && it != end; it.increment(ec)) {
            std::error_code none;
            const auto ending = it->path().extension();
            if (it->is_symlink(none) || !it->is_regular_file(none) || (ending != ".jsonl" && ending != ".json" && ending != ".md")) continue;
            const auto age = fs::file_time_type::clock::now() - it->last_write_time(none);
            found.push_back({&s, plain(it->path()), now() - std::chrono::duration_cast<std::chrono::milliseconds>(age).count(), it->file_size(none)});
        }
        ec.clear();
    }
    std::ranges::sort(found, std::ranges::greater{}, &Found::when);
    Json out = Json::array();
    for (const auto& f : found | std::views::take(most)) {
        Json one {{"program", f.of->program}, {"file", f.file}, {"when", f.when}, {"size", f.size}, {"working", now() - f.when < 60'000}};
        if (!f.of->agent.empty()) one["agent"] = f.of->agent;
        out.push_back(std::move(one));
    }
    return out;
}

Answer session(const Home& home, System& system, const std::string& file, std::size_t bytes) {
    // One of those that are listed, and nothing else.
    const auto listed = sessions(home, system, 10'000);
    const auto one    = std::ranges::find_if(*listed, [&](const Json& s) { return s["file"] == file; });
    if (one == listed->end()) return refused(file, std::string{kNotThere}, "luban sessions");
    const auto size = (*one)["size"].get<std::uint64_t>();
    std::optional<std::string> read;
    for (const auto& of : sessions_of(home, system))
        if (!read && file.starts_with(of.directory + "/")) read = end_of(of.directory, std::string_view{file}.substr(of.directory.size() + 1), bytes);
    if (!read) return refused(file, "cannot be read as it was listed");
    auto text = std::move(*read);
    // From the start of a line, where some of it is left out.
    if (size > bytes)
        if (const auto line = text.find('\n'); line != text.npos) text.erase(0, line + 1);
    return Json{{"content", "file"}, {"file", file}, {"size", size}, {"text", system.without_secrets(text)}};
}

}  // namespace luban::agentsys
