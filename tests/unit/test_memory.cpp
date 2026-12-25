// What was learnt is found again by rules: how exactly it fits, whose word it is, whether it helped, how lately. A
// problem is known by its print, and whether it was solved is told by whether it came again. What is kept holds no
// secret, what is private stays with its agent, and what was learnt and forgotten is in the agent's history.
import std;
import luban.agentsys.base;
import luban.agentsys.books;
import luban.agentsys.home;
import luban.agentsys.memory;
import luban.agentsys.self;
import luban.agentsys.test;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace luban::agentsys;
namespace fs = std::filesystem;

namespace {
constexpr std::int64_t kHour = 3'600'000, kWeek = 7 * 24 * kHour, kNow = 1'000 * kWeek;
Lesson lesson(std::uint32_t id, std::vector<std::string> about, std::string how = "do it", bool owners = false) {
    return {.id = id, .about = std::move(about), .how = std::move(how), .why = {}, .by = "agent:dev", .owners = owners, .made = kNow};
}
std::vector<std::uint32_t> ids(std::span<const Lesson> all) { return all | std::views::transform(&Lesson::id) | std::ranges::to<std::vector>(); }

struct Kept {
    Home             home {temp_dir() / "books"};
    FakeSystem system;
    Selves           selves {home, system};
    Books            books {selves};

    Answer remember(Json with) { return books.ask("remember", with); }
    // The entries of dev's history after the one that says it was made, each as `what kind lesson`.
    std::vector<std::string> history() {
        const auto self = selves.of("dev");
        if (!self) return {text_of(self.error())};
        std::vector<std::string> out;
        for (const auto& e : self->history | std::views::drop(1))
            out.push_back(std::format("{} {} {}", e.what, e.kind == Entry::Kind::fact ? "fact" : "meaning", e.with.value("lesson", 0)));
        return out;
    }
};

std::string memory_of(const Home& home, std::string_view who = "dev") { return read_file(home.memory(who))->value_or("nothing"); }

using Words = std::vector<std::string>;
}  // namespace

UTest Memory__WhatFitsBestIsToldFirst{"Memory.WhatFitsBestIsToldFirst", tag{"self"}, clause{"AGENTS-MEMORY"}, [] {
    const std::vector<Lesson> all {lesson(1, {"runs"}), lesson(2, {"runs/7"}), lesson(3, {"problem-1"}), lesson(4, {"services"}), lesson(5, {"runs"}, "ask first", true)};
    expect(eq(ids(best(all, {.words = {}, .verb = "run.stop", .place = "runs/7", .print = "problem-1"}, kNow, 9)), (std::vector<std::uint32_t>{3, 2, 5, 1})));
    expect(eq(best(all, {.words = {}, .verb = {}, .place = "runs/7", .print = {}}, kNow, 1).size(), 1uz));
    // By words: every one of them, whatever is great and small.
    const std::vector<Lesson> words {lesson(1, {"git"}, "Fetch before a rebase"), lesson(2, {"git"}, "never force")};
    expect(eq(ids(best(words, {.words = {"REBASE", "git"}, .verb = {}, .place = {}, .print = {}}, kNow, 9)), (std::vector<std::uint32_t>{1})));
    expect(best(words, {.words = {"svn"}, .verb = {}, .place = {}, .print = {}}, kNow, 9).empty());
}};

UTest Memory__WhatHelpedComesUpAndWhatWasWrongGoesDown{"Memory.WhatHelpedComesUpAndWhatWasWrongGoesDown", tag{"self"}, clause{"AGENTS-MEMORY"}, [] {
    std::vector<Lesson> all {lesson(1, {"runs"}), lesson(2, {"runs"}), lesson(3, {"runs"}), lesson(4, {"runs"})};
    all[1].helped = 3;
    all[2].wrong  = 1;
    all[3].helped = 2;
    all[3].made   = kNow - 10 * kWeek;
    const Sought runs {.words = {}, .verb = {}, .place = "runs/1", .print = {}};
    expect(eq(ids(best(all, runs, kNow, 9)), (std::vector<std::uint32_t>{2, 1, 4}))) << "one not used for long sinks, one that was wrong is not told";
    all[3].used = kNow;
    expect(eq(ids(best(all, runs, kNow, 9)), (std::vector<std::uint32_t>{2, 4, 1})));
}};

UTest Memory__TheSameProblemHasTheSamePrint{"Memory.TheSameProblemHasTheSamePrint", tag{"self"}, clause{"AGENTS-LEARNING"}, [] {
    const auto one = print_of("run failed", "runs/7", "make", "cannot open /tmp/a1 after 30 s");
    expect(eq(one, print_of("run failed", "runs/12", "make", "Cannot open /tmp/b2 after 45 s")));
    expect(ne(one, print_of("run failed", "runs/7", "ninja", "cannot open /tmp/a1 after 30 s")) && ne(one, print_of("run failed", "runs/7", "make", "no room on /tmp")));
}};

UTest Memory__WhetherItWasSolvedIsToldByWhatHappens{"Memory.WhetherItWasSolvedIsToldByWhatHappens", tag{"self"}, clause{"AGENTS-LEARNING"}, [] {
    Book book;
    expect(before(book, "p", kNow).empty());
    static_cast<void>(met(book, "p", "the bus failed", kNow));
    expect(before(book, "p", kNow).empty()) << "in hand, and nothing is known yet";
    did(book, "service.restart services/bus");
    did(book, "service.restart services/bus");
    expect(eq(&met(book, "p", "the bus failed", kNow + 1000), &book.cases.front())) << "told again while it is in hand";
    expect(rested(book, kNow + 60'000)) << "new, and something was done: a lesson is worth a word";
    // It comes again soon: that was not it.
    static_cast<void>(met(book, "p", "the bus failed", kNow + 120'000));
    expect(before(book, "p", kNow + 120'000).contains("solved 0") && before(book, "p", kNow + 120'000).contains("what was tried: service.restart services/bus"));
    did(book, "run.stop runs/7");
    static_cast<void>(rested(book, kNow + 300'000));
    // And not for a day after that.
    const auto known = before(book, "p", kNow + 24 * kHour);
    expect(known.contains("met 2 times before, solved 1") && known.contains("what solved it: run.stop runs/7, in 3 min")) << known;
    book.lessons.push_back(lesson(9, {"p"}, "run 7 eats the memory"));
    expect(before(book, "p", kNow + 24 * kHour).contains("learnt (9): run 7 eats the memory"));
    static_cast<void>(met(book, "p", "the bus failed", kNow + 24 * kHour));
    expect(!rested(book, kNow + 25 * kHour)) << "it has its lesson";
    const auto read = parse_book(written(book));
    expect(fatal(read.has_value()));
    expect(eq(read->cases.size(), 3uz) && eq(read->lessons.size(), 1uz) && read->cases.front().again && eq(read->last, book.last));
    // Of one that does not read in one place nothing is taken: the rest would be written over it as if it were all.
    expect(!read_book(Json::parse("{\"lessons\": [1]}")) && !parse_book("{\"lessons\": [{\"how\": \"a\"}, {\"how\": 1}, {\"how\": \"b\"}]}") && !parse_book("[]").has_value() && !parse_book("{").has_value());
}};

UTest Books__WhatIsLearntIsKeptAndItsHistoryToldOfIt{"Books.WhatIsLearntIsKeptAndItsHistoryToldOfIt", tag{"self"}, clause{"AGENTS-MEMORY"}, [] {
    Kept k;
    const auto first = k.remember({{"who", "dev"}, {"how", "fetch first"}, {"about", {"git"}}, {"by", "agent:dev"}});
    expect(fatal(first.has_value()));
    expect(eq((*first)["id"].get<int>(), 1) && eq((*first)["of"].get<std::string>(), "dev"));
    expect(k.remember({{"who", "dev"}, {"how", "ask before force"}, {"owners", true}}).has_value());
    expect(k.remember({{"who", "dev"}, {"how", "shared"}, {"shared", true}}).has_value());
    expect(k.books.ask("judge", {{"who", "dev"}, {"id", 1}, {"helped", true}}).has_value());
    expect(k.books.ask("forget", {{"who", "dev"}, {"id", 1}}).has_value());
    expect(!k.books.ask("forget", {{"who", "dev"}, {"id", 1}}).has_value());
    // What is shared is nobody's own, and how often something helped is no part of a history.
    expect(eq(k.history(), (Words{"learnt meaning 1", "learnt fact 2", "forgot meaning 1"})));
    // Another that opens the same books finds what was kept.
    Books again {k.selves};
    const auto told = again.ask("recall", {{"who", "dev"}});
    expect(fatal(told.has_value()));
    expect(eq(told->size(), 2uz) && !memory_of(k.home).contains("fetch first") && memory_of(k.home, "").contains("shared"));
}};

UTest Books__WhatIsPrivateStaysWithItsAgent{"Books.WhatIsPrivateStaysWithItsAgent", tag{"self"}, clause{"AGENTS-MEMORY"}, [] {
    Kept k;
    const auto said = k.remember({{"who", "dev"}, {"how", "the drawer's key"}, {"private", true}});
    expect(fatal(said.has_value()));
    expect((*said)["private"].get<bool>() && memory_of(k.home).contains("\"private\":true"));
    const auto book = parse_book(memory_of(k.home));
    expect(book.has_value() && book->lessons.front().is_private);
    expect(!k.remember({{"who", "dev"}, {"how", "x"}, {"private", true}, {"shared", true}}).has_value());
    expect(!k.remember({{"how", "x"}, {"private", true}}).has_value()) << "nobody's own is shared";
    const auto other = k.books.ask("recall", {{"who", "eve"}});
    expect(fatal(other.has_value()));
    expect(other->empty() && memory_of(k.home, "") == "nothing");
}};

UTest Books__NothingSecretIsKept{"Books.NothingSecretIsKept", tag{"self"}, clause{"AGENTS-MEMORY"}, [] {
    Kept k;
    expect(k.remember({{"who", "dev"}, {"how", "use sk-0123456789"}, {"why", "sk-abcdefghij works"}}).has_value());
    expect(k.books.ask("met", {{"who", "dev"}, {"print", "problem-1"}, {"what", "refused sk-klmnopqrst"}}).has_value());
    const auto history = read_file(k.home.self("dev") / "history")->value_or("");
    expect(!memory_of(k.home).contains("sk-") && !history.contains("sk-")) << memory_of(k.home) << history;
    expect(memory_of(k.home).contains("use <secret>"));
}};

UTest Books__WhatDoesNotReadIsNeverWrittenOver{"Books.WhatDoesNotReadIsNeverWrittenOver", tag{"self"}, clause{"AGENTS-MEMORY"}, [] {
    Kept k;
    expect(write_file(k.home.memory("dev"), "not a book").has_value());
    expect(!k.remember({{"who", "dev"}, {"how", "x"}}).has_value() && !k.books.ask("recall", {{"who", "dev"}}).has_value());
    expect(eq(memory_of(k.home), "not a book"));
    expect(!k.books.ask("eat", Json::object()).has_value() && !k.books.ask("judge", Json::object()).has_value());
    expect(!k.remember({{"who", "../up"}, {"how", "x"}}).has_value() && !k.remember({{"who", "dev"}}).has_value());
    expect(!k.remember({{"who", "eve"}, {"how", "two\nlines"}}).has_value());
}};

UTest Books__TheOldestMakeRoomAndThatIsSaid{"Books.TheOldestMakeRoomAndThatIsSaid", tag{"self"}, clause{"AGENTS-MEMORY"}, [] {
    Kept k;
    Book full;
    for (std::uint32_t id = 1; id <= 500; ++id) full.lessons.push_back(lesson(id, {"x"}));
    full.last = 500;
    expect(fatal(write_file(k.home.memory("dev"), written(full)).has_value()));
    expect(k.remember({{"who", "dev"}, {"how", "one more"}}).has_value());
    const auto book = parse_book(memory_of(k.home));
    expect(fatal(book.has_value()));
    expect(eq(book->lessons.size(), 500uz) && eq(book->lessons.front().id, 2u) && eq(book->lessons.back().id, 501u));
    expect(eq(k.history(), (Words{"learnt meaning 501", "forgot fact 1"}))) << "the bound is the system's";
}};
