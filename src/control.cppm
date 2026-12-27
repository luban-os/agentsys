// luban.agentsys.control: what makes agents work: those that are always there are started when they are not, and are told what
// happens (luban.agentsys.sense); and whoever may says something to one that is at work. Luban has no loop of its own for an
// agent: its body is a program at a terminal, and is written to as a person writes.
//
// One that has nothing in hand may go to sleep, and one that is not there may be woken by what happens (luban.agentsys.wake):
// it is told then what that was.
//
// One that somebody stopped stays so until it is wanted again; one that ends by itself is started again, but not for ever.
export module luban.agentsys.control;

import std;
export import luban.agentsys.experience;
export import luban.agentsys.life;
export import luban.agentsys.identity;

export namespace luban::agentsys {

inline constexpr std::size_t kSaid = 4000;    // bytes that are said to an agent at once

class Control {
public:
    Control(Selves& selves, Experience& experience) : home_(selves.home()), system_(selves.system()), selves_(selves), experience_(experience), life_(selves) {}

    // Once in a while, by one thread. `news`: something happened since the last time.
    void look(bool news);
    // Looks at the runs now, so that every agent's history has what ran meanwhile.
    Result<void> catch_up();
    // Whether there is an agent this is to see to.
    bool stays();

    // It is to be there from now on, with the variables of whoever wants it; the run it is in.
    Result<RunId> want(const std::string& name, std::vector<std::string> variables);
    // It was said anew what it is: why it was not there holds no more.
    void changed(const std::string& name);
    // Why one that is to be there is not; empty where it is, or nobody wants it.
    std::string why_not(const std::string& name);
    // What an agent did about what it was told of is remembered with that.
    void did(const std::string& name, const std::string& what);
    // Writes a line at the terminal of an agent that is at work, with whose it is; one that sleeps is woken for it.
    Result<void> say(const Run& at, const Asker& who, std::string_view text);

private:
    using Clock = std::chrono::steady_clock;
    struct Kept {
        RunId                          run { 0 };
        std::shared_ptr<Terminal>      terminal;
        Clock::time_point              since {}, wrote {}, quiet {};    // its start; what it wrote last; the last thing it was told
        std::uint64_t                  told { 0 }, heard { 0 };        // up to which event it was told, and was looked at whether it wakes it
        unsigned                       in_vain { 0 };
        bool                           in_hand { false };               // it was told something, and may be at it
        bool                           waits { true };                  // there may be something it was not told yet
        bool                           woken { false };                 // it was not there, and is to hear why it is
        std::vector<std::string>       lines {};                       // that were said to it while it slept
        bool                           called { false };                // something happened that wakes it
        bool                           comes { false };                 // it is being started or woken now
        bool                           spent { false };                 // it was woken as often as it may be
        Clock::time_point              asks {}, tries {};               // whether it may sleep, or be woken again, is asked from then on; and whether it can be woken
        std::optional<State>           seen;                            // the system, when it was told of it last
        std::vector<Clock::time_point> failed;
        std::string                    why;
        std::vector<std::string>       variables {};                    // it is started with; none: those of the service
    };
    struct Defined {
        std::filesystem::file_time_type at;    // when it was written last
        std::optional<Identity>         is;    // nothing where it does not read
    };
    // One that is to be there now: started, or woken where it sleeps.
    struct Due {
        Identity                 agent;
        std::optional<Run>       before;       // its last run
        bool                     woken;        // by what happened, or by time; else it is to be there always
        std::vector<std::string> variables;
    };
    Result<RunId>                  start(const Identity& agent, bool goes_on, const std::vector<std::string>& variables);
    // Those that are due, many at once: the system says how many it can take.
    void                           bring(const std::vector<Due>& due);
    void                           come(const Due& due);
    void                           define();    // under the lock, as what follows
    void                           hear();
    Result<void>                   see();
    std::optional<Due>             attend_to(const Identity& agent, bool news);
    // It is in this run from now on; `told`: up to which event it was told, where that is known.
    void                           begins(Kept& kept, RunId run, std::optional<std::uint64_t> told = {});
    // One that sleeps, or is not there and is woken by what happens: whether it is to be there now.
    bool                           is_woken(const Identity& agent, Kept& kept);
    void                           may_sleep(const Identity& agent, Kept& kept);
    std::uint32_t                  today(const std::string& name);    // how often it was begun or woken within a day
    void                           converse(const Identity& agent, Kept& kept, bool news);
    void                           tell(Kept& kept, std::string text);
    const Run*                     latest(const std::string& name) const;    // of the runs that were looked at

    Home                        home_;
    System&                     system_;
    Selves&                     selves_;
    Experience&                 experience_;
    Life                        life_;
    std::mutex                  lock_;    // of what follows
    std::condition_variable        came_;    // one that was started or woken
    std::map<std::string, Kept>    kept_;
    std::map<std::string, Defined> defined_;             // every agent there is, by its definition
    std::vector<Run>               all_;                 // every run, as it was when they were last looked at
    std::map<std::string, std::size_t> latest_;          // the last of each agent, in these
    std::vector<Event>             heard_;               // what happened last, up to `last_`, the oldest first
    std::uint64_t                  last_ { 0 };
    std::optional<Clock::time_point> looked_, read_, listened_;    // none: not yet, and no time is before all where a computer was just switched on
    bool                           stale_ { true };      // the runs are others by now
    bool                           stays_ { true };
};

}  // namespace luban::agentsys

module :private;

import luban.agentsys.body;
import luban.agentsys.sense;
import openas;

namespace luban::agentsys {

namespace {

using namespace std::chrono_literals;

constexpr auto kNothingInHand = 5s;     // it has written nothing for so long
constexpr auto kSoon          = 15s;    // one that ends sooner after its start has failed
constexpr auto kRecent        = 5min;
constexpr auto kAgain         = 5s;     // between looks at the runs, and at the definitions, where nothing was heard of them
constexpr std::size_t kHeard  = 1000;   // events that are kept to be looked at
constexpr std::size_t kAtOnce = 16;     // that are started or woken
constexpr std::size_t kFailures = 5;
constexpr auto kAsksAgain     = 1min;   // whether one may sleep that could not, or be woken that was as often as it may
constexpr auto kTriesAgain    = 10s;    // to wake one that could not be

// Up to which event an agent was told that is not always there: it is woken by what came after, also where whoever looks was
// ended meanwhile.
std::filesystem::path told_file(const Home& home, const std::string& name) { return home.agent(name) / "told"; }
std::optional<std::uint64_t> told_so_far(const Home& home, const std::string& name) {
    const auto text = read_file(told_file(home, name));
    std::uint64_t n = 0;
    if (!text || !*text || std::from_chars((*text)->data(), (*text)->data() + (*text)->size(), n).ec != std::errc{}) return std::nullopt;
    return n;
}

// As a person writes: the line, and then the key that sends it. A program takes what comes all at once for something
// pasted, and would wait for more. It is one line, whoever's words are in it: a key among them would send what comes
// before it, and what comes after would stand there as if the system said it.
void type(std::shared_ptr<Terminal> terminal, std::string_view text) {
    std::thread([terminal = std::move(terminal), text = in_one_line(text)] {
        if (!terminal->write(text)) return;
        std::this_thread::sleep_for(400ms);
        static_cast<void>(terminal->write("\r"));
    }).detach();
}

}  // namespace

// Whether what ran is the program that is its body: then it can go on with what it did.
bool is_body(const Run* before, const Identity& agent) { return before && called(before->path) == called(agent.program.front()); }

const Run* Control::latest(const std::string& name) const {
    const auto it = latest_.find(name);
    return it == latest_.end() ? nullptr : &all_[it->second];
}

Result<RunId> Control::start(const Identity& agent, bool goes_on, const std::vector<std::string>& variables) {
    return embodied(home_, system_, agent.name, {}, goes_on).and_then([&](Start start) {
        start.variables = variables;
        return system_.start(start);
    });
}

void Control::begins(Kept& k, RunId run, std::optional<std::uint64_t> told) {
    const auto up_to = told ? *told : system_.events(last_, {}).last;
    k = {.run = run, .since = Clock::now(), .wrote = Clock::now(), .quiet = Clock::now(), .told = up_to, .heard = up_to, .lines = std::move(k.lines), .failed = std::move(k.failed), .variables = std::move(k.variables)};
}

void Control::changed(const std::string& name) {
    const std::scoped_lock held{lock_};
    stale_ = true;
    read_.reset();
    const auto it = kept_.find(name);
    if (it == kept_.end()) return;
    it->second.why.clear();
    it->second.failed.clear();
}

bool Control::stays() {
    const std::scoped_lock held{lock_};
    return stays_;
}

Result<RunId> Control::want(const std::string& name, std::vector<std::string> variables) {
    const auto agent = identity_of(home_, name);
    if (!agent) return std::unexpected(agent.error());
    if (!*agent) return refused(std::format("agent {}", name), std::string{kNotThere}, std::format("luban agent new {}", name));
    if ((*agent)->program.empty()) return refused(std::format("agent {}", name), "has no program that is its body", std::format("luban agent set {} -- <program>", name));
    std::unique_lock held{lock_};
    came_.wait(held, [&] { return !kept_[name].comes; });
    stays_ = true;
    auto& k = kept_[name];
    k.failed.clear();
    k.why.clear();
    if (!variables.empty()) k.variables = std::move(variables);
    if (const auto seen = see(); !seen) return std::unexpected(seen.error());
    const auto* before = latest(name);
    if (before && before->active) return before->id;
    const auto started = start(**agent, is_body(before, **agent), k.variables);
    stale_ = true;
    if (started) begins(k, *started);
    return started;
}

std::string Control::why_not(const std::string& name) {
    const std::scoped_lock held{lock_};
    const auto it = kept_.find(name);
    return it == kept_.end() ? std::string{} : it->second.why;
}

void Control::did(const std::string& name, const std::string& what) {
    {
        const std::scoped_lock held{lock_};
        const auto it = kept_.find(name);
        if (it == kept_.end() || !it->second.in_hand) return;
    }
    experience_.did(name, what);
}

Result<void> Control::say(const Run& at, const Asker& who, std::string_view text) {
    const auto called = std::format("run {}", at.id);
    if (text.empty()) return refused("nothing", "was said");
    if (at.asleep) {
        const std::scoped_lock held{lock_};
        if (at.beside || !defined_.contains(at.who.name)) return refused(called, "sleeps", std::format("luban wake {}", at.id));
        kept_[at.who.name].lines.push_back(told_by(openas::short_form(who.who), text));
        stays_ = true;
        return {};
    }
    if (!at.terminal) return refused(called, "has no terminal that can be written to: it is at that of whoever started it", "luban run --detach");
    if (system_.attended(at.id)) return refused(called, "has a person at its terminal, who would be interrupted");
    auto line = told_by(openas::short_form(who.who), text);
    {
        const std::scoped_lock held{lock_};
        for (auto& k : kept_ | std::views::values)
            if (k.run == at.id && k.terminal && !k.terminal->ended()) return tell(k, std::move(line)), Result<void>{};
    }
    auto terminal = system_.terminal(at.id);
    if (!terminal) return refused(called, "cannot be reached at its terminal");
    type(std::move(terminal), line);
    return {};
}

// Under the lock. Where the runs cannot be told, all is as it was, and they are looked at again.
Result<void> Control::see() {
    auto all = system_.runs(true, {});
    if (!all) return stale_ = true, std::unexpected(all.error());
    all_    = std::move(*all);
    looked_ = Clock::now();
    stale_  = false;
    latest_.clear();
    for (std::size_t i = 0; i < all_.size(); ++i)
        if (all_[i].who.kind == openas::Kind::agent && !all_[i].beside) latest_[all_[i].who.name] = i;
    life_.saw(all_);
    experience_.saw(all_);
    return {};
}

Result<void> Control::catch_up() {
    const std::scoped_lock held{lock_};
    return see();
}

// Under the lock. A definition is read where it was written since.
void Control::define() {
    read_ = Clock::now();
    std::map<std::string, Defined> all;
    for (auto& name : agents_of(home_)) {
        std::error_code none;
        const auto      at = std::filesystem::last_write_time(home_.definition(name), none);
        auto            it = defined_.find(name);
        if (it == defined_.end() || it->second.at != at) {
            auto is = identity_of(home_, name);
            all.emplace(std::move(name), Defined{at, is ? std::move(*is) : std::nullopt});
        } else all.insert(defined_.extract(it));
    }
    defined_ = std::move(all);
    std::erase_if(kept_, [&](const auto& one) { return !one.second.comes && !defined_.contains(one.first); });
}

// Under the lock. Whatever happened is heard once for all of them.
void Control::hear() {
    listened_ = Clock::now();
    auto more = system_.events(last_, {});
    std::ranges::sort(more.events, {}, &Event::id);
    heard_.append_range(std::move(more.events));
    if (heard_.size() > kHeard) heard_.erase(heard_.begin(), heard_.end() - kHeard);
    last_ = std::max(last_, more.last);
}

void Control::look(bool news) {
    std::vector<Due> due;
    {
        const std::scoped_lock held{lock_};
        const auto past = [](const std::optional<Clock::time_point>& since) { return !since || Clock::now() - *since > kAgain; };
        if (past(read_)) define();
        if (news || past(listened_)) hear();
        const bool gone = std::ranges::any_of(kept_ | std::views::values, [](const Kept& k) { return k.terminal && k.terminal->ended(); });
        // What those did that are not always there is looked for as well: once at the beginning, and when something happened.
        if (stale_ || news || gone || (stays_ && past(looked_)))
            if (!see()) return;    // who is there is not known: nobody is started, and nothing is said of anybody
        stays_ = false;
        for (const auto& [name, defined] : defined_)
            if (defined.is && (defined.is->always || defined.is->wakes.any() || defined.is->wakes.idle || (kept_.contains(name) && !kept_[name].lines.empty())))
                if (auto one = attend_to(*defined.is, news)) kept_[name].comes = true, due.push_back(std::move(*one));
    }
    bring(due);
}

// Under the lock. What is to be done with it now; whether it is to be started or woken.
std::optional<Control::Due> Control::attend_to(const Identity& agent, bool news) {
    auto&       k   = kept_[agent.name];
    const auto* r   = latest(agent.name);
    const auto  due = [&](bool woken) { return Due{agent, r ? std::optional{*r} : std::nullopt, woken, k.variables}; };
    if (auto why = system_.kept_back(agent.name); !why.empty()) {
        stays_ = stays_ || agent.standby.has_value();
        k.why  = std::move(why);
        return std::nullopt;
    }
    if (r && r->active) {
        stays_ = true;
        if (k.run != r->id) begins(k, r->id, r->asleep ? std::optional{told_so_far(home_, agent.name).value_or(last_)} : std::nullopt);
        if (r->asleep) {
            k.terminal.reset();
            if (is_woken(agent, k)) return due(true);
        } else if (r->state == "running" && r->terminal) {
            k.why.clear();
            converse(agent, k, news);
            may_sleep(agent, k);
        }
        return std::nullopt;
    }
    if (!agent.always) {
        // It is there when something wakes it, and only then.
        if (agent.program.empty() || !agent.wakes.any() || (r && r->stopped)) return std::nullopt;
        stays_ = true;
        if (k.quiet == Clock::time_point{}) k.quiet = Clock::now(), k.told = k.heard = told_so_far(home_, agent.name).value_or(last_);
        return is_woken(agent, k) ? std::optional{due(true)} : std::nullopt;
    }
    if (agent.program.empty()) k.why = "has no program that is its body yet";
    else if (r && r->stopped) k.why = "was stopped";
    else if (k.failed.size() < kFailures) {
        stays_ = true;
        if (k.run != 0 && r && r->id == k.run) {
            std::erase_if(k.failed, [](auto at) { return Clock::now() - at > kRecent; });
            if (Clock::now() - k.since < kSoon) k.failed.push_back(Clock::now());
            if (k.failed.size() >= kFailures) {
                k.why = std::format("does not stay: it ended at once, time after time; luban run --as {} shows what it says", agent.name);
                system_.happened(Weight::now, "agent failed", std::format("{}/{}", at::agents, agent.name), std::format("agent {} {}", agent.name, k.why));
                return std::nullopt;
            }
        }
        return due(false);
    }
    return std::nullopt;
}

void Control::bring(const std::vector<Due>& due) {
    std::atomic<std::size_t> next {0};
    const auto               work = [&] { for (std::size_t i; (i = next++) < due.size();) come(due[i]); };
    std::vector<std::jthread> others;
    for (std::size_t i = 1; i < std::min(due.size(), kAtOnce); ++i) others.emplace_back(work);
    work();
}

// It takes as long as the system takes, and nothing is held meanwhile.
void Control::come(const Due& due) {
    const auto& agent  = due.agent;
    const bool  asleep = due.before && due.before->asleep;
    const auto  there  = !asleep ? start(agent, is_body(due.before ? &*due.before : nullptr, agent), due.variables)
                                 : embodied(home_, system_, agent.name, {}, true).and_then([&](Start as) {
                                       as.variables = due.variables;
                                       return system_.wake(due.before->id, as);
                                   }).transform([&] { return due.before->id; });
    if (asleep && there) static_cast<void>(selves_.add(agent.name, Entry::Kind::fact, "woke", {{"run", *there}}));
    const std::scoped_lock held{lock_};
    auto& k = kept_[agent.name];
    stale_  = true;
    k.comes = false;
    came_.notify_all();
    if (there) {
        begins(k, *there, due.woken ? std::optional{k.told} : std::nullopt);
        k.woken = due.woken;
        return;
    }
    k.why = std::format("cannot be {}: {}", asleep ? "woken" : "started", text_of(there.error()));
    if (due.woken) {
        k.tries = Clock::now() + kTriesAgain;
        return;
    }
    begins(k, 0);
    k.why = std::format("cannot be started: {}", text_of(there.error()));
    k.failed.push_back(Clock::now());
    if (k.failed.size() == kFailures) system_.happened(Weight::now, "agent failed", std::format("{}/{}", at::agents, agent.name), std::format("agent {} {}", agent.name, k.why));
}

std::uint32_t Control::today(const std::string& name) {
    constexpr std::int64_t kDay = std::chrono::milliseconds{std::chrono::days{1}}.count();
    const auto self = selves_.of(name);
    return !self ? 0 : static_cast<std::uint32_t>(std::ranges::count_if(self->history, [&](const Entry& e) { return (e.what == "began" || e.what == "woke") && std::abs(now() - e.when) < kDay; }));    // later ones are of a clock that was ahead
}

// Under the lock.
bool Control::is_woken(const Identity& agent, Kept& k) {
    const auto at = Clock::now();
    if (at < k.tries) return false;
    if (!k.lines.empty()) return true;    // somebody spoke to it, who may
    if (k.spent && at < k.asks) return false;
    if (!k.called && k.heard < last_) {
        // As itself: what it may not know of does not wake it.
        const Asker who {.run = {}, .who = {.kind = openas::Kind::agent, .name = agent.name, .via = {}}, .owner = {}, .owns = false};
        const auto  own = std::format("{}/{}", at::runs, k.run);
        k.called = std::ranges::any_of(std::ranges::upper_bound(heard_, k.heard, {}, &Event::id), heard_.end(), [&](const Event& e) {
            return calls(agent.wakes, agent.always, e) && !(k.run != 0 && e.place == own) && system_.sees(who, e.place);
        });
    }
    k.heard = last_;
    Away away {.quiet = std::chrono::duration_cast<std::chrono::seconds>(at - k.quiet), .today = 0, .always = agent.always, .looks = agent.tick};
    if (wakened(agent.wakes, away, k.called) == Wakened::no) return false;
    away.today = today(agent.name);
    if (wakened(agent.wakes, away, k.called) != Wakened::spent) return true;
    if (!std::exchange(k.spent, true)) system_.happened(Weight::soon, "agent spent", std::format("{}/{}", at::agents, agent.name), std::format("agent {} was woken {} times within a day, and is not again before one of those is a day ago", agent.name, away.today));
    k.why  = std::format("was woken {} times within a day: `limit` says no more", away.today);
    k.asks = at + kAsksAgain;
    return false;
}

// One that was told something is at it; one that wrote nothing for long enough, and was told nothing, has nothing in hand.
void Control::may_sleep(const Identity& agent, Kept& k) {
    const auto at = Clock::now();
    if (!agent.wakes.idle || k.in_hand || k.woken || !k.terminal || at < k.asks || at - std::max(k.wrote, k.quiet) < *agent.wakes.idle) return;
    // What it has not heard of yet is told to it first.
    if (k.waits && !system_.events(k.told, k.run).events.empty()) return;
    if (!system_.sleep(k.run)) return void(k.asks = at + kAsksAgain);
    static_cast<void>(write_file(told_file(home_, agent.name), std::format("{}\n", k.told)));
    k.terminal.reset();
    k.quiet = at;
    stale_  = true;
}

// Under the lock.
void Control::converse(const Identity& agent, Kept& k, bool news) {
    if (!k.terminal || k.terminal->ended()) {
        k.terminal = system_.terminal(k.run);
        k.wrote    = Clock::now();
        if (!k.terminal) return;
    }
    if (!k.seen) k.seen = system_.state();
    if (k.terminal->wrote()) k.wrote = Clock::now();
    const bool idle = Clock::now() - k.wrote > kNothingInHand;
    if (idle && k.in_hand) {
        // Not while a person is at its terminal: that is looked at again when it has been quiet for as long once more.
        if (system_.attended(k.run)) k.wrote = Clock::now();
        else if (k.in_hand = false; experience_.rested(agent.name))
            return tell(k, "[luban] that was new. If something was learnt, keep it in a line: luban remember <what to do> --about <the problem's print>.");
    }
    if (idle && !k.lines.empty()) {
        if (system_.attended(k.run)) return;
        const auto lines = std::exchange(k.lines, {});
        return tell(k, lines | std::views::join_with(' ') | std::ranges::to<std::string>());
    }
    // The manager is asked where there may be something to tell, and not each time.
    Moment is {.nothing_in_hand = idle, .alone = true, .tick = agent.tick, .quiet = std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - k.quiet), .in_vain = k.in_vain};
    k.waits = k.waits || news || k.woken;
    if (!k.waits && tells(is, {}) == Tells::nothing) return;
    auto happened = system_.events(k.told, k.run);
    // Not of itself, nor of what it did.
    std::erase_if(happened.events, [&](const Event& e) { return e.place == std::format("{}/{}", at::runs, k.run); });
    k.waits  = !happened.events.empty();
    is.alone = !system_.attended(k.run);
    // One that was woken hears why, whatever that weighs; and where it was only time, how the system is.
    const bool woken = k.woken && idle && is.alone;
    switch (woken ? happened.events.empty() ? Tells::system : Tells::events : tells(is, happened.events)) {
        case Tells::nothing: return;
        case Tells::events: {
            auto text = told(happened.events);
            for (const auto& known : experience_.known(agent.name, k.run, happened.events)) text += std::format(" Known: {}.", known);
            k.told    = happened.last;
            if (agent.wakes.any() || agent.wakes.idle) static_cast<void>(write_file(told_file(home_, agent.name), std::format("{}\n", k.told)));
            k.waits   = false;
            k.in_vain = 0;
            k.seen    = system_.state();
            system_.told_up_to(k.told);
            return tell(k, std::move(text));
        }
        case Tells::system: {
            const auto now   = system_.state();
            const auto other = agentsys::changed(*k.seen, now);
            k.in_vain = other.empty() ? k.in_vain + 1 : 0;
            k.seen    = now;
            return tell(k, told(now, other, is.quiet));
        }
    }
}

void Control::tell(Kept& k, std::string text) {
    k.quiet = k.wrote = Clock::now();
    k.in_hand = true;
    k.woken   = false;
    type(k.terminal, text);
}

}  // namespace luban::agentsys
