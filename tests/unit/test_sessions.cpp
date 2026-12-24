// What agent programs wrote down is found where each writes it, and an agent does not say that this is somewhere else.
import std;
import luban.agentsys.base;
import luban.agentsys.home;
import luban.agentsys.sessions;
import luban.agentsys.test;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace luban::agentsys;
namespace fs = std::filesystem;

namespace {
struct There {
    Home       home {.root = temp_dir() / "luban", .person = temp_dir() / "person"};
    FakeSystem system;

    void write(const fs::path& file, std::string_view text = "{}\n") { expect(write_file(file, text).has_value()) << file.string(); }
    // The files that are listed, by whose home they are in and their names.
    std::vector<std::string> listed() {
        std::vector<std::string> out;
        const auto               all = sessions(home, system, 100);
        expect(fatal(all.has_value()));
        for (const auto& one : *all) out.push_back(one.value("agent", std::string{"me"}) + " " + fs::path{one["file"].get<std::string>()}.filename().string());
        std::ranges::sort(out);
        return out;
    }
};
}  // namespace

UTest Sessions__EachIsFoundInItsOwnHome{"Sessions.EachIsFoundInItsOwnHome", tag{"home"}, clause{"AGENTS-SESSIONS"}, [] {
    There t;
    t.write(t.home.definition("dev"), "program = [\"codex\"]\n");
    t.write(t.home.person / ".codex/sessions/2026/a.jsonl", "the key is sk-0123\n");
    t.write(t.home.agent("dev") / "home/.codex/sessions/b.jsonl");
    t.write(t.home.person / ".codex/auth.json");
    expect(eq(t.listed(), (std::vector<std::string>{"dev b.jsonl", "me a.jsonl"})));
    const auto file = plain(t.home.person / ".codex/sessions/2026/a.jsonl");
    const auto read = session(t.home, t.system, file, 1000);
    expect(fatal(read.has_value()));
    expect(eq((*read)["text"], "the key is <secret>\n"));
    expect(!session(t.home, t.system, plain(t.home.person / ".codex/auth.json"), 1000).has_value());
}};

UTest Sessions__AnAgentDoesNotSayWhereTheyAre{"Sessions.AnAgentDoesNotSayWhereTheyAre", tag{"home"}, clause{"AGENTS-SESSIONS"}, [] {
    There t;
    t.write(t.home.definition("dev"), "program = [\"codex\"]\n");
    t.write(t.home.person / "keys/sessions/key.json", "sk-0123\n");
    t.write(t.home.person / "elsewhere/sessions/a.jsonl");
    std::error_code wrong;
    fs::create_directory_symlink(t.home.person / "elsewhere", t.home.person / ".codex", wrong);
    if (wrong) skip("this system makes no link here: " + wrong.message());
    expect(eq(t.listed(), std::vector<std::string>{"me a.jsonl"})) << "a person puts theirs where they like";
    // An agent has `.codex` of a person's at that name, and can write in it.
    fs::remove_all(t.home.person / "elsewhere/sessions");
    fs::create_directory_symlink(t.home.person / "keys/sessions", t.home.person / "elsewhere/sessions");
    expect(t.listed().empty());
    // All of its own home is its own to write.
    fs::create_directories(t.home.agent("dev") / "home");
    fs::create_directory_symlink(t.home.person / "keys", t.home.agent("dev") / "home/.codex");
    expect(t.listed().empty());
    fs::remove(t.home.agent("dev") / "home/.codex");
    t.write(t.home.agent("dev") / "home/.codex/sessions/b.jsonl");
    fs::create_symlink(t.home.person / "keys/sessions/key.json", t.home.agent("dev") / "home/.codex/sessions/c.jsonl");
    expect(eq(t.listed(), std::vector<std::string>{"dev b.jsonl"}));
}};
