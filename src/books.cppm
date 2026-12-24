// luban.agentsys.books: what the agents have learnt, kept (luban.agentsys.memory). There is a book for each, `memory.json`
// in its directory, and one all share; each is read when it is asked and written whole and lasting after every change,
// for what a self is made of may be put in its place anew (luban.agentsys.self). Whoever asks was judged by then, and
// says whose book is meant: `who`, an agent's name, or empty for what all share. That an agent learnt or forgot a lesson
// of its own is a line in its history; a private one is never shared.
export module luban.agentsys.books;

import std;
export import luban.agentsys.memory;
export import luban.agentsys.self;

export namespace luban::agentsys {

// Asked by several threads, one question at a time.
class Books {
public:
    explicit Books(Selves& selves) : selves_(selves) {}
    // `recall`, `remember`, `judge`, `forget`, `cases`; and of the problems an agent has in hand: `met`, `did`, `rested`,
    // `settled`.
    Answer ask(std::string_view what, const Json& with);

private:
    Answer recall(const Json& with);
    Answer remember(const Json& with);
    Answer judge(const Json& with);
    Answer forget(const Json& with);
    Answer meet(const Json& with);
    Answer note(const Json& with);
    Answer rest(const Json& with);
    Answer list(const Json& with);
    Answer settle(const Json& with);

    Result<Book> book(const std::string& who) const;
    Result<void> keep(const std::string& who, const Book& book) const;
    // In the history of whose book it is; what all share is no part of a self.
    Result<void> told_of(const std::string& who, Entry::Kind kind, std::string_view what, std::uint32_t lesson);

    Selves& selves_;
};

}  // namespace luban::agentsys

module :private;

namespace luban::agentsys {

namespace {

constexpr std::size_t kLine = 1000;    // bytes in one line of what is kept
constexpr std::size_t kTold = 5;       // lessons told where the question names no number

bool one_line(std::string_view text) { return text.size() <= kLine && text.find_first_of("\r\n") == text.npos; }

// The agent's meaning, unless the owner said it.
Entry::Kind kind_of(bool owners) { return owners ? Entry::Kind::fact : Entry::Kind::meaning; }

Json told(const Lesson& lesson, const std::string& of) {
    Json out = to_json(lesson);
    out["of"] = of;    // whose book: the `who` it is judged and forgotten by
    return out;
}

}  // namespace

Answer Books::ask(std::string_view what, const Json& with) {
    constexpr std::pair<std::string_view, Answer (Books::*)(const Json&)> verbs[] = {
        {"recall", &Books::recall}, {"remember", &Books::remember}, {"judge", &Books::judge}, {"forget", &Books::forget},
        {"met", &Books::meet}, {"did", &Books::note}, {"rested", &Books::rest}, {"cases", &Books::list}, {"settled", &Books::settle}};
    const auto one = std::ranges::find(verbs, what, &std::pair<std::string_view, Answer (Books::*)(const Json&)>::first);
    if (one == std::end(verbs)) return refused("the question", std::format("`{}` is not one of the memory's", what));
    const auto held = selves_.hold();
    try {
        return (this->*one->second)(with);
    } catch (const Json::exception& e) {
        return refused("the question", std::format("does not read: {}", e.what()));
    }
}

Result<Book> Books::book(const std::string& who) const {
    if (!who.empty() && !is_agents_name(who)) return refused("`who`", std::format("is `{}`, which is no agent's name", who));
    const auto file = selves_.home().memory(who);
    const auto text = read_file(file);
    if (!text) return refused(file.string(), text.error());
    if (!*text) return Book{};
    auto read = parse_book(**text);
    // Never written over: what it holds was learnt.
    if (!read) return refused(file.string(), "does not read", "put it right, or move it away");
    return std::move(*read);
}

Result<void> Books::keep(const std::string& who, const Book& book) const {
    const auto file = selves_.home().memory(who);
    if (const auto done = write_file(file, written(book)); !done) return refused(file.string(), std::format("cannot be written: {}", done.error()));
    return {};
}

Result<void> Books::told_of(const std::string& who, Entry::Kind kind, std::string_view what, std::uint32_t lesson) {
    if (who.empty()) return {};
    return selves_.add(who, kind, what, {{"lesson", lesson}});
}

// The lessons of one's book and of the shared one, put in order together; each told is used.
Answer Books::recall(const Json& with) {
    const auto   who = with.value("who", std::string{});
    const Sought sought {.words = with.value("words", std::vector<std::string>{}), .verb = with.value("verb", std::string{}),
                         .place = with.value("place", std::string{}), .print = with.value("print", std::string{})};
    const auto   most = with.value("most", kTold);
    std::vector<std::string> whose {who};
    if (!who.empty()) whose.emplace_back();
    // The two number their lessons apart: in order they go under numbers of this question's.
    std::map<std::string, Book>                         read;
    std::vector<Lesson>                                 all;
    std::vector<std::pair<const std::string*, Lesson*>> kept;
    for (const auto& of : whose) {
        auto one = book(of);
        if (!one) return std::unexpected(one.error());
        auto& [name, held] = *read.insert_or_assign(of, std::move(*one)).first;
        for (auto& lesson : held.lessons) {
            all.push_back(lesson);
            all.back().id = static_cast<std::uint32_t>(kept.size());
            kept.emplace_back(&name, &lesson);
        }
    }
    const auto            when = now();
    Json                  out  = Json::array();
    std::set<std::string> used;
    for (const auto& found : best(all, sought, when, most)) {
        const auto& [of, lesson] = kept[found.id];
        lesson->used = when;
        used.insert(*of);
        out.push_back(told(*lesson, *of));
    }
    for (const auto& of : used)
        if (const auto done = keep(of, read.at(of)); !done) return std::unexpected(done.error());
    return out;
}

Answer Books::remember(const Json& with) {
    const auto of     = with.value("shared", false) ? std::string{} : with.value("who", std::string{});
    auto&      system = selves_.system();
    Lesson lesson {.about = with.value("about", std::vector<std::string>{}) | std::views::transform([&](const std::string& one) { return system.without_secrets(one); }) | std::ranges::to<std::vector>(),
                   .how = system.without_secrets(with.value("how", std::string{})),
                   .why = system.without_secrets(with.value("why", std::string{})), .by = with.value("by", std::string{}), .owners = with.value("owners", false),
                   .is_private = with.value("private", false)};
    if (lesson.how.empty()) return refused("the lesson", "says nothing: `how` is empty");
    if (lesson.is_private && of.empty()) return refused("the lesson", "is private, and what is private is not shared", "say whose it is, and do not share it");
    if (!one_line(lesson.how) || !one_line(lesson.why) || !one_line(lesson.by) || !std::ranges::all_of(lesson.about, one_line))
        return refused("the lesson", std::format("is told in lines: `how`, `why` and each other word one line of at most {} bytes", kLine));
    // With a history that cannot be written to, nothing is learnt.
    if (const auto ready = selves_.ready(of); !ready) return std::unexpected(ready.error());
    auto into = book(of);
    if (!into) return std::unexpected(into.error());
    const bool owners = lesson.owners;
    lesson.id         = ++into->last;
    lesson.made       = now();
    Json       out    = told(lesson, of);
    const auto id     = lesson.id;
    into->lessons.push_back(std::move(lesson));
    const auto bounded = read_book(to_json(*into)).value_or(*into);    // within the bounds of a book, which reading keeps
    if (const auto done = keep(of, bounded); !done) return std::unexpected(done.error());
    if (const auto done = told_of(of, kind_of(owners), "learnt", id); !done) return std::unexpected(done.error());
    // The oldest make room, and that they are gone is said.
    for (const auto& gone : into->lessons | std::views::take(into->lessons.size() - bounded.lessons.size()))
        if (const auto done = told_of(of, Entry::Kind::fact, "forgot", gone.id); !done) return std::unexpected(done.error());
    return out;
}

Answer Books::judge(const Json& with) {
    const auto who    = with.value("who", std::string{});
    const auto id     = with.at("id").get<std::uint32_t>();
    const bool helped = with.at("helped").get<bool>();
    auto       held   = book(who);
    if (!held) return std::unexpected(held.error());
    const auto lesson = std::ranges::find(held->lessons, id, &Lesson::id);
    if (lesson == held->lessons.end()) return refused(std::format("lesson {}", id), "is not there");
    ++(helped ? lesson->helped : lesson->wrong);
    Json out = told(*lesson, who);
    if (const auto done = keep(who, *held); !done) return std::unexpected(done.error());
    return out;
}

Answer Books::forget(const Json& with) {
    const auto who  = with.value("who", std::string{});
    const auto id   = with.at("id").get<std::uint32_t>();
    if (const auto ready = selves_.ready(who); !ready) return std::unexpected(ready.error());
    auto held = book(who);
    if (!held) return std::unexpected(held.error());
    if (std::erase_if(held->lessons, [&](const Lesson& l) { return l.id == id; }) == 0) return refused(std::format("lesson {}", id), "is not there");
    if (const auto done = keep(who, *held); !done) return std::unexpected(done.error());
    if (const auto done = told_of(who, kind_of(with.value("owners", false)), "forgot", id); !done) return std::unexpected(done.error());
    return Json::object();
}

// A problem comes: what was known of it before this time, and the case.
Answer Books::meet(const Json& with) {
    const auto who   = with.value("who", std::string{});
    const auto print = with.at("print").get<std::string>();
    if (print.empty() || !one_line(print)) return refused("`print`", "names no problem");
    auto held = book(who);
    if (!held) return std::unexpected(held.error());
    const auto when = now();
    Json out {{"before", before(*held, print, when)}};
    luban::agentsys::met(*held, print, selves_.system().without_secrets(line_of(with.value("what", std::string{}), kLine)), when);
    if (const auto done = keep(who, *held); !done) return std::unexpected(done.error());
    return out;
}

Answer Books::note(const Json& with) {
    const auto who  = with.value("who", std::string{});
    const auto what = line_of(with.at("what").get<std::string>(), kLine);
    auto       held = book(who);
    if (!held) return std::unexpected(held.error());
    const auto noted = [&] { return std::ranges::fold_left(held->cases, 0uz, [](std::size_t n, const Case& c) { return n + c.did.size(); }); };
    const auto had   = noted();
    luban::agentsys::did(*held, what);
    if (noted() != had)
        if (const auto done = keep(who, *held); !done) return std::unexpected(done.error());
    return Json::object();
}

// The agent has nothing in hand: what it had, and whether something new among it was dealt with.
Answer Books::rest(const Json& with) {
    const auto who  = with.value("who", std::string{});
    auto       held = book(who);
    if (!held) return std::unexpected(held.error());
    Json prints = Json::array();
    for (const auto& c : held->cases)
        if (c.done == 0) prints.push_back(c.print);
    const bool fresh = luban::agentsys::rested(*held, now());
    if (!prints.empty())
        if (const auto done = keep(who, *held); !done) return std::unexpected(done.error());
    return Json{{"fresh", fresh}, {"prints", std::move(prints)}};
}

Answer Books::list(const Json& with) {
    const auto held = book(with.value("who", std::string{}));
    if (!held) return std::unexpected(held.error());
    Json       out  = Json::array();
    const auto when = now();
    for (const auto& c : held->cases) out.push_back(to_json(c, when));
    return out;
}

// How it went with what was done about problems, each told once: whoever keeps the skills hears of it so.
Answer Books::settle(const Json& with) {
    const auto who  = with.value("who", std::string{});
    auto       held = book(who);
    if (!held) return std::unexpected(held.error());
    Json out = Json::array();
    for (const auto& s : settled(*held, now())) out.push_back({{"print", s.print}, {"did", s.did}, {"solved", s.solved}});
    if (!out.empty())
        if (const auto done = keep(who, *held); !done) return std::unexpected(done.error());
    return out;
}

}  // namespace luban::agentsys
