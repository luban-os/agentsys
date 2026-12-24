// luban.agentsys.control: what makes agents work: those that are always there are started when they are not, and are told what
// happens (luban.agentsys.sense); and whoever may says something to one that is at work. Luban has no loop of its own for an
// agent: its body is a program at a terminal, and is written to as a person writes.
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
    Control(Selves& selves, Experience& experience) : home_(selves.home()), system_(selves.system()), experience_(experience), life_(selves) {}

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
    // Writes a line at the terminal of an agent that is at work, with whose it is.
    Result<void> say(const Run& at, const Asker& who, std::string_view text);

private:
    using Clock = std::chrono::steady_clock;
    struct Kept {
        RunId                          run { 0 };
        std::shared_ptr<Terminal>      terminal;
        Clock::time_point              since {}, wrote {}, quiet {};    // its start; what it wrote last; the last thing it was told
        std::uint64_t                  told { 0 };
        unsigned                       in_vain { 0 };
        bool                           in_hand { false };               // it was told something, and may be at it
        bool                           waits { true };                  // there may be something it was not told yet
        State                          seen;
        std::vector<Clock::time_point> failed;
        std::string                    why;
        std::vector<std::string>       variables {};                    // it is started with; none: those of the service
    };
    Result<RunId>                  start(const Identity& agent, bool goes_on, const std::vector<std::string>& variables);
    Result<void>                   see();    // under the lock, as what follows
    // It is in this run from now on.
    void                           begins(Kept& kept, RunId run);
    void                           converse(const Identity& agent, Kept& kept, bool news);
    void                           tell(Kept& kept, std::string text);
    std::optional<Run>             latest(const std::string& name) const;    // of the runs that were looked at

    Home                        home_;
    System&                     system_;
    Experience&                 experience_;
    Life                        life_;
    std::mutex                  lock_;    // of what follows
    std::map<std::string, Kept> kept_;
    std::vector<Run>            all_;                 // every run, as it was when they were last looked at
    Clock::time_point           looked_ {};
    bool                        stale_ { true };      // they are others by now
    bool                        stays_ { true };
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
constexpr auto kAgain         = 5s;     // between looks at the runs where nothing was heard of them
constexpr std::size_t kFailures = 5;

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
bool is_body(const std::optional<Run>& before, const Identity& agent) { return before && called(before->path) == called(agent.program.front()); }

std::optional<Run> Control::latest(const std::string& name) const {
    for (const auto& r : all_ | std::views::reverse)
        if (r.who.kind == openas::Kind::agent && r.who.name == name && !r.beside) return r;
    return std::nullopt;
}

Result<RunId> Control::start(const Identity& agent, bool goes_on, const std::vector<std::string>& variables) {
    stale_ = true;
    return embodied(home_, system_, agent.name, {}, goes_on).and_then([&](Start start) {
        start.variables = variables;
        return system_.start(start);
    });
}

void Control::begins(Kept& k, RunId run) {
    k = {.run = run, .since = Clock::now(), .wrote = Clock::now(), .quiet = Clock::now(), .told = system_.events(0, {}).last, .seen = system_.state(), .failed = std::move(k.failed), .variables = std::move(k.variables)};
}

void Control::changed(const std::string& name) {
    const std::scoped_lock held{lock_};
    stale_ = true;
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
    const std::scoped_lock held{lock_};
    stays_ = true;
    auto& k = kept_[name];
    k.failed.clear();
    k.why.clear();
    if (!variables.empty()) k.variables = std::move(variables);
    auto all = system_.runs(true, {});
    if (!all) return std::unexpected(all.error());
    all_ = std::move(*all);
    const auto before = latest(name);
    if (before && before->active) return before->id;
    const auto started = start(**agent, is_body(before, **agent), k.variables);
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
    life_.saw(all_);
    experience_.saw(all_);
    return {};
}

Result<void> Control::catch_up() {
    const std::scoped_lock held{lock_};
    return see();
}

void Control::look(bool news) {
    std::vector<Identity> always;
    for (const auto& name : agents_of(home_))
        if (auto agent = identity_of(home_, name); agent && *agent && (*agent)->always) always.push_back(std::move(**agent));
    const std::scoped_lock held{lock_};
    const bool gone = std::ranges::any_of(kept_ | std::views::values, [](const Kept& k) { return k.terminal && k.terminal->ended(); });
    // What those did that are not always there is looked for as well: once at the beginning, and when something happened.
    if (stale_ || news || gone || (stays_ && Clock::now() - looked_ > kAgain))
        if (!see()) return;    // who is there is not known: nobody is started, and nothing is said of anybody
    stays_ = false;
    for (const auto& agent : always) {
        auto&      k = kept_[agent.name];
        const auto r = latest(agent.name);
        if (r && r->active) {
            stays_ = true;
            if (k.run != r->id) begins(k, r->id);
            k.why.clear();
            if (r->state == "running" && r->terminal) converse(agent, k, news);
            continue;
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
                    continue;
                }
            }
            const auto started = start(agent, is_body(r, agent), k.variables);
            begins(k, started.value_or(0));
            if (!started) {
                k.why = std::format("cannot be started: {}", text_of(started.error()));
                k.failed.push_back(Clock::now());
                if (k.failed.size() == kFailures) system_.happened(Weight::now, "agent failed", std::format("{}/{}", at::agents, agent.name), std::format("agent {} {}", agent.name, k.why));
            }
        }
    }
}

// Under the lock.
void Control::converse(const Identity& agent, Kept& k, bool news) {
    if (!k.terminal || k.terminal->ended()) {
        k.terminal = system_.terminal(k.run);
        k.wrote    = Clock::now();
        if (!k.terminal) return;
    }
    if (k.terminal->wrote()) k.wrote = Clock::now();
    const bool idle = Clock::now() - k.wrote > kNothingInHand;
    if (idle && k.in_hand) {
        // Not while a person is at its terminal: that is looked at again when it has been quiet for as long once more.
        if (system_.attended(k.run)) k.wrote = Clock::now();
        else if (k.in_hand = false; experience_.rested(agent.name))
            return tell(k, "[luban] that was new. If something was learnt, keep it in a line: luban remember <what to do> --about <the problem's print>.");
    }
    // The manager is asked where there may be something to tell, and not each time.
    Moment is {.nothing_in_hand = idle, .alone = true, .tick = agent.tick, .quiet = std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - k.quiet), .in_vain = k.in_vain};
    k.waits = k.waits || news;
    if (!k.waits && tells(is, {}) == Tells::nothing) return;
    auto happened = system_.events(k.told, k.run);
    // Not of itself, nor of what it did.
    std::erase_if(happened.events, [&](const Event& e) { return e.place == std::format("{}/{}", at::runs, k.run); });
    k.waits  = !happened.events.empty();
    is.alone = !system_.attended(k.run);
    switch (tells(is, happened.events)) {
        case Tells::nothing: return;
        case Tells::events: {
            auto text = told(happened.events);
            for (const auto& known : experience_.known(agent.name, k.run, happened.events)) text += std::format(" Known: {}.", known);
            k.told    = happened.last;
            k.waits   = false;
            k.in_vain = 0;
            k.seen    = system_.state();
            system_.told_up_to(k.told);
            return tell(k, std::move(text));
        }
        case Tells::system: {
            const auto now   = system_.state();
            const auto other = agentsys::changed(k.seen, now);
            k.in_vain = other.empty() ? k.in_vain + 1 : 0;
            k.seen    = now;
            return tell(k, told(now, other, is.quiet));
        }
    }
}

void Control::tell(Kept& k, std::string text) {
    k.quiet = k.wrote = Clock::now();
    k.in_hand = true;
    type(k.terminal, text);
}

}  // namespace luban::agentsys
