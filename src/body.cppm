// luban.agentsys.body: a program as the body of an agent. Any program that runs at a terminal and can start another can be
// one. It is told who it is and goes on with what it did before, each in its own manner; what is known of the common ones is
// here, and what people wrote of any comes before that. Who an agent is, whoever starts it says, and no program of itself.
export module luban.agentsys.body;

import std;
export import luban.agentsys.identity;

export namespace luban::agentsys {

// What is known of a program, with what people here wrote of it; nothing in it where nobody knows it.
Manner                             manner_of(std::string_view program, const std::map<std::string, Manner>& written);
// Those that are known here, and those that were written of.
std::map<std::string, Manner>      manners_known(std::map<std::string, Manner> written);

// The run of an agent: with this program, or with none its own.
Result<Start> embodied(const Home& home, System& system, std::string_view name, std::vector<std::string> program, bool goes_on = false);

}  // namespace luban::agentsys

module :private;

namespace luban::agentsys {

namespace {

const std::map<std::string, Manner>& known() {
    static const std::map<std::string, Manner> all {
        {"omp", {{"--append-system-prompt={}"}, {"--continue"}, "~/.omp/agent/sessions"}},
        {"claude", {{"--append-system-prompt", "{}"}, {"--continue"}, "~/.claude/projects"}},
        {"codex", {{}, {}, "~/.codex/sessions"}},
        {"gemini", {{}, {}, "~/.gemini/tmp"}},
        {"opencode", {{}, {}, "~/.local/share/opencode"}},
    };
    return all;
}

// The first that says something decides it.
Manner first_of(std::initializer_list<const Manner*> all) {
    Manner out;
    for (const auto* one : all) {
        if (!one) continue;
        if (out.told.empty()) out.told = one->told;
        if (out.again.empty()) out.again = one->again;
        if (out.sessions.empty()) out.sessions = one->sessions;
    }
    return out;
}

const Manner* in(const std::map<std::string, Manner>& all, const std::string& name) {
    const auto it = all.find(name);
    return it == all.end() ? nullptr : &it->second;
}

}  // namespace

Manner manner_of(std::string_view program, const std::map<std::string, Manner>& written) {
    const auto name = called(program);
    return first_of({in(written, name), in(known(), name)});
}

std::map<std::string, Manner> manners_known(std::map<std::string, Manner> written) {
    for (const auto& [name, manner] : known()) written[name] = first_of({in(written, name), &manner});
    return written;
}

Result<Start> embodied(const Home& home, System& system, std::string_view name, std::vector<std::string> program, bool goes_on) {
    const auto identity = identity_of(home, name);
    if (!identity) return std::unexpected(identity.error());
    if (!*identity) return refused("as", std::format("there is no agent `{}`", name), std::format("luban agent new {}", name));
    if (program.empty()) program = (*identity)->program;
    if (program.empty()) return refused(std::format("agent {}", name), "has no program that is its body", std::format("luban agent set {} -- <program>", name));
    // What it writes to its skills later is seen where it runs: they are there before it is.
    std::error_code ignored;
    for (const auto& directory : {home.skills({}), home.skills(name), home.work(name)}) std::filesystem::create_directories(directory, ignored);
    const auto known  = manner_of(program.front(), system.manners());
    const auto manner = first_of({&(*identity)->manner, &known});
    for (auto word : manner.told) {
        if (const auto at = word.find("{}"); at != word.npos) word.replace(at, 2, told_of(**identity));
        program.push_back(std::move(word));
    }
    std::vector<std::string> again;
    if (!manner.again.empty()) again = program, again.append_range(manner.again);
    return Start{.agent = std::string{name}, .arguments = goes_on && !again.empty() ? again : std::move(program), .description = (*identity)->description, .otherwise = (*identity)->otherwise,
                 .work = plain(home.work(name)), .variables = {}, .again = std::move(again)};
}

}  // namespace luban::agentsys
