// luban.agentsys.base: what every part of the agents' system uses: data as JSON, why something was refused, files that are
// written whole, and the names of places as a grant writes them (openas 5.6).
export module luban.agentsys.base;

import std;
import nlohmann.json;

export namespace luban::agentsys {

using Json = nlohmann::ordered_json;

// Why something was not done: what it is about, what is wrong with it, and what helps.
struct Problem {
    std::string where, what, help;
    bool operator==(const Problem&) const = default;
};
using Problems = std::vector<Problem>;
template <class T>
using Result = std::expected<T, Problems>;
using Answer = Result<Json>;

std::unexpected<Problems> refused(std::string where, std::string what, std::string help = {});
std::string               text_of(const Problems& problems);    // in a line
Json                      to_json(const Problems& problems);    // as an answer carries them
// How a refusal says that whoever asks is not told of a thing, whether or not it is there.
inline constexpr std::string_view kNotThere = "is not there for whoever asks";

// What is in one of these is at `<place>/<its name>`.
namespace at {
inline constexpr std::string_view runs = "runs", agents = "agents", memory = "memory", skills = "skills";
}

std::int64_t now();    // milliseconds since 1970

// A JSON text; discarded where it does not read, or nests deeper than anything that is written here: what is made of it is
// copied and written by functions that call themselves.
Json read_json(std::string_view text);
// The same words where a person or a program reads them line by line: nothing in it ends the line, or moves on a terminal.
std::string in_one_line(std::string_view text);

// A file whole, or what kept it from being read; nothing where there is none.
std::expected<std::optional<std::string>, std::string> read_file(const std::filesystem::path& file);
// Replaces it as a whole, and is on the disk when this returns: a reader finds the old text or the new, whenever the
// writer ends.
std::expected<void, std::string> write_file(const std::filesystem::path& file, std::string_view text);

// The name of a file with `/` between its parts, as it is told and compared.
std::string plain(const std::filesystem::path& file);
// The name of a program, without its directory and what a system adds to it.
std::string called(std::string_view program);
// The first line of a text, as far as `most` bytes go and at the end of a letter.
std::string line_of(std::string_view text, std::size_t most = 1000);

}  // namespace luban::agentsys

module :private;

import mcpplibs.os.fs;

namespace luban::agentsys {

namespace os = mcpplibs::os;

std::unexpected<Problems> refused(std::string where, std::string what, std::string help) {
    return std::unexpected(Problems{{std::move(where), std::move(what), std::move(help)}});
}

std::string text_of(const Problems& problems) {
    std::string out;
    for (const auto& p : problems) out += std::format("{}{} {}", out.empty() ? "" : "; ", p.where, p.what);
    return out;
}

Json to_json(const Problems& problems) {
    Json out = Json::array();
    for (const auto& p : problems) out.push_back({{"where", p.where}, {"what", p.what}, {"help", p.help}});
    return out;
}

std::int64_t now() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

// Counted before it is read: the parser's own way to be asked at each level looks through all that is around it each time, and is
// slow for a list of thousands.
Json read_json(std::string_view text) {
    constexpr int kDeep = 64;
    int  depth  = 0;
    bool quoted = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (quoted) {
            if (c == '\\') ++i;
            else if (c == '"') quoted = false;
        }
        else if (c == '"') quoted = true;
        else if (c == '[' || c == '{') {
            if (++depth > kDeep) return Json(Json::value_t::discarded);
        }
        else if (c == ']' || c == '}') --depth;
    }
    return Json::parse(text, nullptr, false);
}

std::string in_one_line(std::string_view text) {
    std::string out {text};
    for (std::size_t i = 0; i < out.size(); ++i) {
        const auto c = static_cast<unsigned char>(out[i]);
        if (c < 0x20 || c == 0x7f) out[i] = ' ';
        // U+0080 to U+009f, which a terminal takes for what begins with an escape.
        else if (c == 0xc2 && i + 1 < out.size() && static_cast<unsigned char>(out[i + 1]) >= 0x80 && static_cast<unsigned char>(out[i + 1]) < 0xa0) out[i] = out[i + 1] = ' ';
    }
    return out;
}

std::expected<std::optional<std::string>, std::string> read_file(const std::filesystem::path& file) {
    auto text = os::fs::read(file);
    if (text) return std::move(*text);
    if (text.error().code == os::errc::not_found || text.error().code == os::errc::not_directory) return std::nullopt;
    return std::unexpected(text.error().message());
}

std::expected<void, std::string> write_file(const std::filesystem::path& file, std::string_view text) {
    std::error_code ignored;    // writing says what is wrong
    std::filesystem::create_directories(file.parent_path(), ignored);
    if (const auto written = os::fs::write_atomic(file, text); !written) return std::unexpected(written.error().message());
    // Whoever is told that it is kept forgets it: its name is to outlast the loss of power as well.
    if (const auto named = os::fs::sync(file.parent_path().empty() ? "." : file.parent_path()); !named) return std::unexpected(named.error().message());
    return {};
}

std::string plain(const std::filesystem::path& file) {
    auto name = file.string();
    if (name.size() > 1 && name[1] == ':') std::ranges::replace(name, '\\', '/');
    return name;
}

std::string called(std::string_view program) {
    auto name = program.substr(program.find_last_of("/\\") + 1);
    for (const std::string_view ending : {".exe", ".oke", ".cmd"})
        if (name.size() > ending.size() && name.ends_with(ending)) name.remove_suffix(ending.size());
    return std::string{name};
}

std::string line_of(std::string_view text, std::size_t most) {
    auto end = std::min(text.find_first_of("\r\n"), text.size());
    if (end > most)
        for (end = most; end > 0 && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80;) --end;
    return std::string{text.substr(0, end)};
}

}  // namespace luban::agentsys
