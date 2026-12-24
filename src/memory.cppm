// luban.agentsys.memory: what an agent has learnt, and how what fits a moment is found again. A lesson is a line or two,
// by the agent or by the owner; a case is what happened, what was done about it and whether it came again, by the system,
// which saw it. The same problem has the same print, so that the second time it is known for what it is.
//
// What is told first is settled by rules and by no model. Nothing here lets anything be done.
export module luban.agentsys.memory;

import std;
export import luban.agentsys.base;

export namespace luban::agentsys {

struct Lesson {
    std::uint32_t            id { 0 };
    std::vector<std::string> about;      // words, verbs (`run.stop`), places (`runs`), the print of a problem
    std::string              how;        // what to do, in a line or two
    std::string              why;        // what it rests on
    std::string              by;         // who said it
    bool                     owners { false };    // the owner said it
    bool                     is_private { false };    // `private` when written: never shared, never passed to a fork
    std::uint32_t            helped { 0 }, wrong { 0 };
    std::int64_t             made { 0 }, used { 0 };    // milliseconds since 1970
};

struct Case {
    std::uint32_t            id { 0 };
    std::string              print;      // which problem
    std::string              what;       // as it was told
    std::vector<std::string> did;        // what was asked of luban meanwhile, a verb and its place
    std::int64_t             began { 0 }, done { 0 };    // done: the agent had nothing in hand again
    bool                     again { false };            // it came back after that: it was not solved
    bool                     judged { false };           // what was done about it was told how it went
};

struct Book {
    std::vector<Lesson> lessons;
    std::vector<Case>   cases;
    std::uint32_t       last { 0 };      // the last number of either
};
Json to_json(const Lesson& lesson);
Json to_json(const Case& one, std::int64_t now);
Json to_json(const Book& book);
// A book as `to_json` writes one, within its bounds; nothing where any of it does not read: a part of what was learnt is
// never taken for all of it.
std::optional<Book> read_book(const Json& json);
// The text of a `memory.json`, and the book in it; nothing where it does not read, and such a file is never written over.
std::optional<Book> parse_book(std::string_view text);
std::string         written(const Book& book);

// What is looked for: words, and what it is about.
struct Sought {
    std::vector<std::string> words;
    std::string              verb, place, print;
    bool any() const { return !words.empty() || !verb.empty() || !place.empty() || !print.empty(); }
};
// Those that fit, the best first: how exactly it fits, whose word it is, how often it helped, how lately it was used. With
// nothing sought, all of them by the last three.
std::vector<Lesson> best(std::span<const Lesson> lessons, const Sought& sought, std::int64_t now, std::size_t most);

// Which problem this is: its kind, the kind of place, the program, and its words without what is different each time.
std::string print_of(std::string_view kind, std::string_view place, std::string_view program, std::string_view words);

// A problem that comes: a case that is over with the same print was not solved. The new case, or the one in hand.
Case& met(Book& book, std::string print, std::string what, std::int64_t now);
// What was done while cases are in hand; and that the agent has nothing in hand.
void did(Book& book, std::string what);
bool rested(Book& book, std::int64_t now);    // whether a new problem was in hand, and is not any more
// The cases of which it can be said now whether they were solved, each once: it came back, or stayed away long enough.
struct Settled {
    std::string              print;
    std::vector<std::string> did;
    bool                     solved { false };
};
std::vector<Settled> settled(Book& book, std::int64_t now);
// What is known of a problem from before, in a line; empty where it is new.
std::string before(const Book& book, std::string_view print, std::int64_t now);

}  // namespace luban::agentsys

module :private;

namespace luban::agentsys {

namespace {

constexpr std::int64_t  kHour = 3'600'000, kDay = 24 * kHour;
constexpr std::int64_t  kSettled = kHour;    // without coming again for so long it is taken for solved
constexpr std::size_t   kLessons = 500, kCases = 300, kDid = 12;

std::string small(std::string_view text) {
    std::string out {text};
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return out;
}

bool holds(std::string_view place, std::string_view one) { return one.starts_with(place) && (one.size() == place.size() || one[place.size()] == '/'); }

// 4: the problem itself; 3: the place; 2: the verb, or the kind of place; 1: words alone; 0: not at all.
int fits(const Lesson& lesson, const Sought& sought) {
    int out = 0;
    const auto kind = std::string_view{sought.place}.substr(0, sought.place.find('/'));
    for (const auto& one : lesson.about) {
        if (!sought.print.empty() && one == sought.print) return 4;
        if (!sought.place.empty() && one == sought.place) out = std::max(out, 3);
        if (!sought.place.empty() && one.contains('/') && holds(one, sought.place)) out = std::max(out, 3);
        if ((!sought.verb.empty() && one == sought.verb) || (!kind.empty() && one == kind)) out = std::max(out, 2);
    }
    if (out != 0 || sought.words.empty()) return out;
    // Every word that is looked for, wherever it is said.
    std::string all = small(lesson.how) + " " + small(lesson.why);
    for (const auto& one : lesson.about) all += " " + small(one);
    return std::ranges::all_of(sought.words, [&](const std::string& w) { return all.contains(small(w)); }) ? 1 : 0;
}

std::string lasting(std::int64_t ms) {
    const auto s = std::max<std::int64_t>(0, ms / 1000);
    return s < 120 ? std::format("{} s", s) : s < 7200 ? std::format("{} min", s / 60) : std::format("{} h", s / 3600);
}

bool solved(const Case& c, std::int64_t now) { return c.done != 0 && !c.again && now - c.done >= kSettled; }

}  // namespace

std::vector<Lesson> best(std::span<const Lesson> lessons, const Sought& sought, std::int64_t now, std::size_t most) {
    struct Placed {
        int fit, whose, worth;
        std::int64_t lately;
        const Lesson* lesson;
    };
    std::vector<Placed> placed;
    for (const auto& l : lessons) {
        const int fit = sought.any() ? fits(l, sought) : 1;
        if (fit == 0) continue;
        // One that was wrong more often than it helped is told of only where it is looked for by itself.
        const int worth = static_cast<int>(l.helped) - 2 * static_cast<int>(l.wrong);
        if (worth < 0 && fit < 4) continue;
        const auto weeks = (now - std::max(l.used, l.made)) / (7 * kDay);
        placed.push_back({fit, l.owners ? 1 : 0, std::min(worth, 5) - static_cast<int>(std::min<std::int64_t>(weeks, 5)), std::max(l.used, l.made), &l});
    }
    std::ranges::sort(placed, [](const Placed& a, const Placed& b) { return std::tie(a.fit, a.whose, a.worth, a.lately) > std::tie(b.fit, b.whose, b.worth, b.lately); });
    std::vector<Lesson> out;
    for (const auto& p : placed | std::views::take(most)) out.push_back(*p.lesson);
    return out;
}

std::string print_of(std::string_view kind, std::string_view place, std::string_view program, std::string_view words) {
    // A word with a digit or a `/` in it is a number, a path, an address: another each time.
    std::string same;
    for (const auto part : words | std::views::split(' ')) {
        const std::string_view word {part};
        if (word.empty() || word.find_first_of("0123456789/\\") != word.npos) continue;
        (same += small(word)) += ' ';
    }
    std::uint64_t hash = 14695981039346656037ull;
    for (const auto text : {kind, place.substr(0, place.find('/')), program, std::string_view{same}}) {
        for (const char c : text) hash = (hash ^ static_cast<unsigned char>(c)) * 1099511628211ull;
        hash = (hash ^ 0xff) * 1099511628211ull;
    }
    return std::format("problem-{:012x}", hash & 0xffff'ffff'ffffull);
}

Case& met(Book& book, std::string print, std::string what, std::int64_t now) {
    for (auto& c : book.cases) {
        if (c.print != print) continue;
        if (c.done == 0) return c;
        if (now - c.done < kSettled) c.again = true;
    }
    if (book.cases.size() >= kCases) book.cases.erase(book.cases.begin());
    book.cases.push_back({.id = ++book.last, .print = std::move(print), .what = std::move(what), .did = {}, .began = now});
    return book.cases.back();
}

void did(Book& book, std::string what) {
    for (auto& c : book.cases)
        if (c.done == 0 && c.did.size() < kDid && !std::ranges::contains(c.did, what)) c.did.push_back(what);
}

bool rested(Book& book, std::int64_t now) {
    bool fresh = false;
    for (auto& c : book.cases) {
        if (c.done != 0) continue;
        c.done = now;
        fresh  = fresh || (!c.did.empty() && std::ranges::none_of(book.lessons, [&](const Lesson& l) { return std::ranges::contains(l.about, c.print); }));
    }
    return fresh;
}

std::vector<Settled> settled(Book& book, std::int64_t now) {
    std::vector<Settled> out;
    for (auto& c : book.cases) {
        if (c.judged || c.done == 0 || (!c.again && !solved(c, now))) continue;
        c.judged = true;
        out.push_back({c.print, c.did, !c.again});
    }
    return out;
}

std::string before(const Book& book, std::string_view print, std::int64_t now) {
    std::size_t times = 0, well = 0;
    const Case* last = nullptr;
    for (const auto& c : book.cases) {
        if (c.print != print || c.done == 0) continue;
        ++times;
        if (solved(c, now)) ++well;
        if (!last || (solved(c, now) && !c.did.empty())) last = &c;
    }
    std::string out;
    if (last) {
        out = std::format("met {} time{} before, solved {}", times, times == 1 ? "" : "s", well);
        if (!last->did.empty())
            out += std::format("; {}: {}, in {}", solved(*last, now) ? "what solved it" : "what was tried", last->did | std::views::join_with(std::string_view{", "}) | std::ranges::to<std::string>(),
                               lasting(last->done - last->began));
    }
    const Sought same {.words = {}, .verb = {}, .place = {}, .print = std::string{print}};
    for (const auto& l : best(book.lessons, same, now, 2)) out += std::format("{}learnt ({}): {}", out.empty() ? "" : "; ", l.id, l.how);
    return out;
}

// ── written and read ─────────────────────────────────────────────────

Json to_json(const Lesson& l) {
    Json out {{"id", l.id}, {"about", l.about}, {"how", l.how}, {"by", l.by}, {"helped", l.helped}, {"wrong", l.wrong}, {"made", l.made}, {"used", l.used}};
    if (!l.why.empty()) out["why"] = l.why;
    if (l.owners) out["owners"] = true;
    if (l.is_private) out["private"] = true;
    return out;
}

Json to_json(const Case& c, std::int64_t now) {
    Json out {{"id", c.id}, {"print", c.print}, {"what", c.what}, {"did", c.did}, {"began", c.began}};
    if (c.done != 0) out["done"] = c.done;
    if (c.again) out["again"] = true;
    if (c.judged) out["judged"] = true;
    if (now != 0) out["solved"] = solved(c, now);
    return out;
}

Json to_json(const Book& b) {
    Json out {{"last", b.last}, {"lessons", Json::array()}, {"cases", Json::array()}};
    for (const auto& l : b.lessons) out["lessons"].push_back(to_json(l));
    for (const auto& c : b.cases) out["cases"].push_back(to_json(c, 0));
    return out;
}

std::optional<Book> read_book(const Json& json) {
    if (!json.is_object()) return std::nullopt;
    Book out;
    try {
        out.last = json.value("last", 0u);
        for (const auto& l : json.value("lessons", Json::array()))
            out.lessons.push_back({.id = l.value("id", 0u), .about = l.value("about", std::vector<std::string>{}), .how = l.value("how", std::string{}),
                                   .why = l.value("why", std::string{}), .by = l.value("by", std::string{}), .owners = l.value("owners", false), .is_private = l.value("private", false),
                                   .helped = l.value("helped", 0u), .wrong = l.value("wrong", 0u), .made = l.value("made", std::int64_t{0}), .used = l.value("used", std::int64_t{0})});
        for (const auto& c : json.value("cases", Json::array()))
            out.cases.push_back({c.value("id", 0u), c.value("print", std::string{}), c.value("what", std::string{}), c.value("did", std::vector<std::string>{}),
                                 c.value("began", std::int64_t{0}), c.value("done", std::int64_t{0}), c.value("again", false), c.value("judged", false)});
    } catch (const Json::exception&) {
        return std::nullopt;
    }
    if (out.lessons.size() > kLessons) out.lessons.erase(out.lessons.begin(), out.lessons.end() - static_cast<std::ptrdiff_t>(kLessons));
    return out;
}

std::optional<Book> parse_book(std::string_view text) {
    return read_book(read_json(text));
}

std::string written(const Book& book) { return to_json(book).dump(-1, ' ', false, Json::error_handler_t::replace); }

}  // namespace luban::agentsys
