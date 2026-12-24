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
    // The end of the one session there is, as it is asked for; and whether it is said that something was left out.
    std::pair<std::string, bool> end(const fs::path& file, std::size_t bytes) {
        const auto read = session(home, system, plain(file), bytes);
        expect(fatal(read.has_value())) << bytes;
        return {(*read)["text"].get<std::string>(), read->contains("notes")};
    }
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
constexpr std::string_view kMark = "<secret:key:e3d5>", kKey = "QZJWVKPHGMBFDTNR";    // no other text here has these letters

// A key is told by what it begins with: what follows alone is taken for any word.
std::string marked(std::string_view text) {
    auto out = without_keys(text);
    for (std::size_t at = 0; (at = out.find("<secret>", at)) != out.npos; at += kMark.size()) out.replace(at, 8, kMark);
    return out;
}

// Nothing of a key, no mark in halves, and no letter.
void shows_nothing(const std::string& text, std::size_t at) {
    for (std::size_t i = 0; i + 3 <= kKey.size(); ++i) expect(fatal(!text.contains(kKey.substr(i, 3)))) << at << text;
    auto rest = text;
    for (std::size_t found = 0; (found = rest.find(kMark)) != rest.npos;) rest.erase(found, kMark.size());
    expect(fatal(rest.find_first_of("<>") == rest.npos && !rest.contains("secret") && !rest.contains("e3d5"))) << at << text;
    expect(fatal(text.empty() || (static_cast<unsigned char>(text.front()) & 0xc0) != 0x80)) << at;
}

}  // namespace

UTest Sessions__TheEndOfOneShowsNoSecret{"Sessions.TheEndOfOneShowsNoSecret", tag{"home"}, clause{"AGENTS-SESSIONS"}, [] {
    There t;
    t.system.hiding = marked;
    const auto file = t.home.person / ".codex/sessions/a.jsonl";
    const auto key  = std::format("sk-{}", kKey);
    for (const auto& text : {std::format("one\nD={} in cfg", key), std::format("{{\"text\":\"Grüße, 中文 {} 中文 ≠ 𝄞\"}}", key), std::format("first {}\nsecond line é\n{}\n", key, key),
                             std::format("中文中文 {} {}", key, key)}) {
        t.write(file, text);
        const auto whole = marked(text);
        for (std::size_t bytes = 0; bytes <= whole.size() + 8; ++bytes) {
            const auto [told, left] = t.end(file, bytes);
            shows_nothing(told, bytes);
            expect(fatal(whole.ends_with(told) && !left)) << bytes << told;
            // At a line, where one begins within the part that was asked for.
            if (bytes >= whole.size()) continue;
            const auto line = whole.find('\n', whole.size() - bytes - 1);
            if (line != whole.npos && line + 1 < whole.size()) expect(fatal(eq(whole.size() - told.size(), line + 1))) << bytes << told;
        }
        expect(eq(t.end(file, 100'000).first, whole));
    }
}};

UTest Sessions__ALineThatCannotBeSeenFromItsStartIsLeftOut{"Sessions.ALineThatCannotBeSeenFromItsStartIsLeftOut", tag{"home"}, clause{"AGENTS-SESSIONS"}, [] {
    There t;
    t.system.hiding = marked;
    const auto             file  = t.home.person / ".codex/sessions/a.jsonl";
    const std::size_t      bytes = 64;
    const std::string      head  = std::format("D=sk-{} ", kKey);
    const std::string_view after = "\nand after é\n";
    // Where the window that is looked through begins, before the key, at each of its letters, and after it.
    for (std::size_t into = 0; into <= head.size() + 2; ++into) {
        const auto fill = kSessionReach + bytes + into - head.size() - after.size();
        t.write(file, std::format("before\n{}{}{}", head, std::string(fill, 'x'), after));
        const auto [told, left] = t.end(file, bytes);
        shows_nothing(told, into);
        const bool seen = into == 0;    // the window begins with the end of the line before
        expect(fatal(eq(left, !seen) && eq(told, "and after é\n"))) << into << told;
    }
    // One that is long, and whose start is within what is looked through, is told from where it is cut.
    t.write(file, std::format("before\n{}{}é", head, std::string(kSessionReach - head.size() - 2, 'x')));
    const auto [told, left] = t.end(file, bytes);
    expect(!left && eq(told, std::string(bytes - 2, 'x') + "é")) << told;
}};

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
