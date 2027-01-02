// luban.agentsys.home: where the agents are kept: a directory of theirs, with one for each that has a name.
//
//   memory.json   what all share          agents/<name>/agent.toml    its definition, which a person writes
//   skills/       what all can do                       self/         where it comes from, and its history
//   skills.json   how each skill stands                 memory.json   what it learnt
//                                                       relations.json    whom it knows, and how far it trusts them
//                                                       skills/       what it can do
//                                                       home/ work/   of its body, and no part of itself
//
// What is written for all of them by the program that has them, `memory.json`, `relations.json`, `skills.json` and what it has told, may have a
// directory of its own.
export module luban.agentsys.home;

import std;

export namespace luban::agentsys {

// The agent that looks after the system: it is there without a file.
inline constexpr std::string_view kAdmin = "admin";

struct Home {
    std::filesystem::path root;
    std::filesystem::path person {};    // the home of whoever's system it is; empty where none is known
    std::filesystem::path state {};     // where what is written for all of them is; empty: beside the others

    std::filesystem::path agents() const { return root / "agents"; }
    std::filesystem::path agent(std::string_view name) const { return agents() / name; }
    std::filesystem::path definition(std::string_view name) const { return agent(name) / "agent.toml"; }
    std::filesystem::path self(std::string_view name) const { return agent(name) / "self"; }
    std::filesystem::path work(std::string_view name) const { return agent(name) / "work"; }
    std::filesystem::path of_all() const { return state.empty() ? root : state; }
    // Of an agent, or with no name of all of them.
    std::filesystem::path memory(std::string_view name) const { return (name.empty() ? of_all() : agent(name)) / "memory.json"; }
    std::filesystem::path relations(std::string_view name) const { return (name.empty() ? of_all() : agent(name)) / "relations.json"; }
    std::filesystem::path skills(std::string_view name) const { return (name.empty() ? root : agent(name)) / "skills"; }
    std::filesystem::path tracks() const { return of_all() / "skills.json"; }
    std::filesystem::path notices() const { return of_all() / "notices.json"; }    // what the owner was told
};

// Small letters, digits, `-` and `_`.
bool                     is_agents_name(std::string_view name);
bool                     is_agent(const Home& home, std::string_view name);
std::vector<std::string> agents_of(const Home& home);

}  // namespace luban::agentsys

module :private;

namespace luban::agentsys {

namespace fs = std::filesystem;

bool is_agents_name(std::string_view name) {
    return !name.empty() && name.size() <= 64 && std::ranges::all_of(name, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_'; });
}

bool is_agent(const Home& home, std::string_view name) {
    std::error_code none;
    return is_agents_name(name) && (name == kAdmin || fs::is_directory(home.agent(name), none));
}

std::vector<std::string> agents_of(const Home& home) {
    std::vector<std::string> out {std::string{kAdmin}};
    std::error_code          none;
    for (const auto& one : fs::directory_iterator{home.agents(), none})
        if (auto name = one.path().filename().string(); one.is_directory(none) && is_agents_name(name) && name != kAdmin) out.push_back(std::move(name));
    std::ranges::sort(out | std::views::drop(1));
    return out;
}

}  // namespace luban::agentsys
