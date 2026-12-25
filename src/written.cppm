// luban.agentsys.written: a file a person writes (TOML), read by whoever knows its words. A word is asked for by its name
// and its kind; one of another kind, and one nobody asked for, is a problem that says where it is, so that a word
// mistyped is not a word ignored. All of them are said at once.
export module luban.agentsys.written;

import std;
import tomlplusplus;
import luban.agentsys.base;

export namespace luban::agentsys {

class Written {
public:
    // The whole file; nothing in it where it does not read, and that is the problem.
    explicit Written(std::string_view toml);
    Written(Written&&) noexcept            = default;
    Written& operator=(Written&&) noexcept = default;
    ~Written();

    bool                     has(std::string_view name) const;
    bool                     is(std::string_view name, std::string_view word);    // that word
    std::vector<std::string> names() const;    // all there are
    std::optional<std::string>               word(std::string_view name);     // never an empty one
    std::optional<std::vector<std::string>>  words(std::string_view name);
    std::optional<std::vector<std::string>>  words_or_word(std::string_view name);    // one word is a list of one
    std::optional<std::chrono::seconds>      time(std::string_view name);     // `90s`, `30m`, `2h`, `3d`
    // One of the words given, as its position among them.
    std::optional<std::size_t>               one_of(std::string_view name, std::span<const std::string_view> all);
    // A table of this one; empty where it is not there. It is read before this one is.
    Written                                  table(std::string_view name);

    // What else is there is read by somebody else.
    void leave_the_rest() { known_.insert_range(names()); }

    void say(std::string_view name, std::string what, std::string help = {});
    // Every problem of the file, once all that is known has been asked for; of the whole file's alone.
    Problems problems();

private:
    struct File;
    Written(std::shared_ptr<File> file, const toml::table* table, std::string where);
    const toml::node* node(std::string_view name);
    void              rest();

    std::shared_ptr<File>              file_;
    const toml::table*                 table_ { nullptr };
    std::string                        where_;
    std::set<std::string, std::less<>> known_;
};

// The same text with one word of its own said so, `value` as TOML writes it; all else of it stays as a person wrote it.
// Nothing where the text does not read.
std::optional<std::string> with_word(std::string_view toml, std::string_view name, std::string_view value);
// The same text without a word of its own, each line of it.
std::optional<std::string> without_word(std::string_view toml, std::string_view name);
// Words as TOML writes them.
std::string as_toml(std::string_view word);
std::string as_toml(std::span<const std::string> words);

std::optional<std::chrono::seconds> read_time(std::string_view text);

}  // namespace luban::agentsys

module :private;

namespace luban::agentsys {

namespace {

// A number and one letter after it.
std::optional<std::pair<std::uint64_t, char>> measured(std::string_view text) {
    std::uint64_t n = 0;
    const auto [end, wrong] = std::from_chars(text.data(), text.data() + text.size(), n);
    const auto rest = static_cast<std::size_t>(text.data() + text.size() - end);
    if (wrong != std::errc{} || rest > 1) return std::nullopt;
    return std::pair{n, rest == 0 ? '\0' : *end};
}

}  // namespace

std::optional<std::chrono::seconds> read_time(std::string_view text) {
    const auto m = measured(text);
    if (!m || m->first > 1'000'000'000) return std::nullopt;
    const std::chrono::seconds::rep n = static_cast<std::chrono::seconds::rep>(m->first);
    switch (m->second) {
        case 's': return std::chrono::seconds{n};
        case 'm': return std::chrono::minutes{n};
        case 'h': return std::chrono::hours{n};
        case 'd': return std::chrono::days{n};
        default: return std::nullopt;
    }
}

struct Written::File {
    toml::table table;
    Problems    wrong;
};

Written::Written(std::string_view text) : file_(std::make_shared<File>()) {
    try {
        file_->table = toml::parse(text);
        table_       = &file_->table;
    } catch (const toml::parse_error& e) {
        file_->wrong.push_back({std::format("line {}", e.source().begin.line), std::string{e.description()}, {}});
    }
}

Written::Written(std::shared_ptr<File> file, const toml::table* table, std::string where)
    : file_(std::move(file)), table_(table), where_(std::move(where)) {}

Written::~Written() { rest(); }

const toml::node* Written::node(std::string_view name) {
    known_.emplace(name);
    return table_ ? table_->get(name) : nullptr;
}

bool Written::has(std::string_view name) const { return table_ && table_->contains(name); }

std::vector<std::string> Written::names() const {
    std::vector<std::string> out;
    if (table_)
        for (const auto& [key, _] : *table_) out.emplace_back(key.str());
    return out;
}

void Written::say(std::string_view name, std::string what, std::string help) {
    const auto* at = table_ ? table_->get(name) : nullptr;
    auto where = std::format("{}{}", where_, name);
    if (!at) at = table_;    // what is not there is missing in its table
    if (at && at->source().begin.line != 0) where += std::format(" (line {})", at->source().begin.line);
    file_->wrong.push_back({std::move(where), std::move(what), std::move(help)});
}

std::optional<std::string> Written::word(std::string_view name) {
    const auto* n = node(name);
    if (!n) return std::nullopt;
    if (auto value = n->value_exact<std::string>(); value && !value->empty()) return value;
    say(name, "is not a word");
    return std::nullopt;
}

std::optional<std::vector<std::string>> Written::words(std::string_view name) {
    const auto* n = node(name);
    if (!n) return std::nullopt;
    std::vector<std::string> out;
    const auto* list = n->as_array();
    if (list)
        for (const auto& one : *list)
            if (auto value = one.value_exact<std::string>()) out.push_back(std::move(*value));
    if (list && out.size() == list->size()) return out;
    say(name, "is not a list of words");
    return std::nullopt;
}

std::optional<std::vector<std::string>> Written::words_or_word(std::string_view name) {
    const auto* n = node(name);
    if (!n || !n->is_string()) return words(name);
    return word(name).transform([](std::string one) { return std::vector{std::move(one)}; });
}

bool Written::is(std::string_view name, std::string_view word) {
    const auto* n = node(name);
    return n && n->value_exact<std::string>() == word;
}

std::optional<std::chrono::seconds> Written::time(std::string_view name) {
    const auto* n = node(name);
    if (!n) return std::nullopt;
    if (const auto text = n->value_exact<std::string>())
        if (const auto value = read_time(*text)) return value;
    say(name, "is not a time, as in 30m or 2h");
    return std::nullopt;
}

std::optional<std::size_t> Written::one_of(std::string_view name, std::span<const std::string_view> all) {
    const auto given = word(name);
    if (!given) return std::nullopt;
    if (const auto it = std::ranges::find(all, *given); it != all.end()) return static_cast<std::size_t>(it - all.begin());
    say(name, std::format("is `{}`", *given), all | std::views::join_with(std::string_view{", "}) | std::ranges::to<std::string>());
    return std::nullopt;
}

Written Written::table(std::string_view name) {
    const auto* n = node(name);
    const auto* t = n ? n->as_table() : nullptr;
    if (n && !t) say(name, "is not a table");
    return {file_, t, std::format("{}{}.", where_, name)};
}

void Written::rest() {
    if (!file_ || !table_) return;
    for (const auto& [key, _] : *std::exchange(table_, nullptr))
        if (!known_.contains(std::string_view{key.str()})) {
            const auto at = key.source().begin.line;
            file_->wrong.push_back({std::format("{}{} (line {})", where_, key.str(), at), "is not known here",
                                    known_ | std::views::join_with(std::string_view{", "}) | std::ranges::to<std::string>()});
        }
}

std::string as_toml(std::string_view word) {
    std::string out {'"'};
    for (const char c : word) {
        if (c == '"' || c == '\\') (out += '\\') += c;
        else if (c == '\n') out += "\\n";
        else if (static_cast<unsigned char>(c) < 0x20) out += std::format("\\u{:04x}", static_cast<unsigned>(c));
        else out += c;
    }
    return out + '"';
}

std::string as_toml(std::span<const std::string> words) {
    return std::format("[{}]", words | std::views::transform([](const std::string& w) { return as_toml(std::string_view{w}); })
                                   | std::views::join_with(std::string_view{", "}) | std::ranges::to<std::string>());
}

namespace {

// Where in a text a place in its source is.
std::size_t place_in(std::string_view text, const toml::source_position& at) {
    std::size_t from = 0;
    for (std::uint32_t line = 1; line < at.line; ++line) from = text.find('\n', from) + 1;
    // A column counts characters, and one may be several bytes.
    for (std::uint32_t column = 1; column < at.column && from < text.size(); ++column)
        do ++from; while (from < text.size() && (static_cast<unsigned char>(text[from]) & 0xc0) == 0x80);
    return from;
}

}  // namespace

std::optional<std::string> without_word(std::string_view toml, std::string_view name) {
    std::string text {toml};
    try {
        const auto table = toml::parse(toml);
        for (const auto& [key, one] : table) {
            if (key.str() != name) continue;
            const auto from = place_in(text, key.source().begin), to = text.find('\n', place_in(text, one.source().end));
            return text.erase(from, to == text.npos ? to : to + 1 - from);
        }
        return text;
    } catch (const toml::parse_error&) {
        return std::nullopt;
    }
}

std::optional<std::string> with_word(std::string_view toml, std::string_view name, std::string_view value) {
    std::string text {toml};
    const auto  place = [&](const toml::source_position& at) { return place_in(text, at); };
    try {
        const auto table = toml::parse(toml);
        if (const auto* node = table.get(name)) {
            const auto from = place(node->source().begin), to = place(node->source().end);
            return text.replace(from, to - from, value);
        }
        // Before the first table, where the words of the whole file are.
        std::size_t at = 0;
        for (const auto& [key, one] : table)
            if (one.is_value() || (one.is_array() && !one.as_array()->is_array_of_tables())) at = std::max(at, place(one.source().end));
        if (at != 0) at = std::min(text.find('\n', at), text.size());
        const auto line = std::format("{} = {}", name, value);
        return at == 0 ? std::format("{}\n{}", line, text) : text.insert(at, "\n" + line);
    } catch (const toml::parse_error&) {
        return std::nullopt;
    }
}

Problems Written::problems() {
    rest();
    return std::move(file_->wrong);
}

}  // namespace luban::agentsys
