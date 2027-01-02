// luban.agentsys.system: what the agents need of the system they are in. A system implements it once, and decides by it
// what its agents can reach: which programs run, who may do what, and what happens is known there and nowhere here.
//
// Whatever is asked for somebody is asked as them (`Asker`, or the run `as`): what they may not see is not there.
export module luban.agentsys.system;

import std;
export import luban.agentsys.base;
export import luban.oself;
import openas;

export namespace luban::agentsys {

using RunId = std::uint64_t;
using As    = std::optional<RunId>;    // in the place of a run; nothing: outside of all of them

// Who asked, as the system knows them and not as they say.
struct Asker {
    As            run;
    openas::Actor who;
    openas::Actor owner;             // whose system this is
    bool          owns { false };    // it is theirs
    std::string   agent() const;     // the name of the agent they are; empty where they are none that has one
};

// What somebody would do, for the system to judge.
struct Would {
    std::string_view verb;             // `agent.new`
    std::string      place;            // `agents/dev`; beneath that, as a digest, what else was asked: an answer lets just that
    bool             own { false };    // it is their own
    bool             within { false };    // it is within what this one allows whoever it is with, which somebody said or which was earned
    As               of {};            // it is about this run, which may be theirs
    std::string      named;            // what they call it, where they are told that it is not there
    std::string      what;             // all that would be done, for whoever answers a question about it: how long one may be
                                       // is the system's to say
};

// A program that runs, or ran.
struct Run {
    RunId                       id { 0 };
    openas::Actor               who;
    std::string                 path;                    // of the program
    std::vector<std::string>    arguments;
    std::string                 in;                      // the environment it is in
    std::string                 state;                   // `running`
    bool                        active { false }, paused { false };
    bool                        asleep { false };        // it is there, and nothing executes it until it is woken
    bool                        beside { false };        // it is held in another's place, and does nothing of its own
    bool                        terminal { false };      // it has one of its own, which can be written to
    bool                        stopped { false };       // somebody ended it, who meant that
    std::optional<int>          status;                  // that it returned
    std::int64_t                began { 0 }, ended { 0 };    // milliseconds since 1970; 0: it has not
};

// The terminal of a run.
class Terminal {
public:
    virtual ~Terminal() = default;
    virtual bool wrote() = 0;                             // since this was asked last
    virtual bool write(std::string_view text) = 0;
    virtual bool ended() const = 0;
};

// How a program is the body of an agent: the arguments by which it is told who it is, `{}` in place of the text; those by
// which it goes on with what it did before; and the directory it writes all its sessions in, `~` the home it has, or
// `private`: nobody else is told.
struct Manner {
    std::vector<std::string> told, again;
    std::string              sessions;
    bool operator==(const Manner&) const = default;
};

// What is to run as an agent that has a name.
struct Start {
    std::string              agent;
    std::vector<std::string> arguments;                   // the program first
    std::string              description;                 // what its definition says of the run, in the system's words (TOML)
    std::string              otherwise;                   // what holds where that says nothing: no person's word (TOML)
    std::string              work;
    std::vector<std::string> variables;                   // `NAME=value`; none: those the system has
    std::vector<std::string> again {};                    // all of `arguments` where it goes on with what it did before; none: it cannot be told to
};

enum class Weight : std::uint8_t {
    later,    // with the next that is told
    soon,     // when the agent has nothing in hand
    now       // at once
};
struct Event {
    std::uint64_t id { 0 };
    Weight        weight { Weight::later };
    std::string   kind;            // `run failed`
    std::string   place;           // `runs/12`
    std::string   what;            // in a line
    std::uint32_t times { 1 };
    std::string   problem;         // the print of the problem it is, where the system knows that better than its words say: of a crash, by where it was
};
struct Happened {
    std::uint64_t      last { 0 };    // the number of the last there is
    std::vector<Event> events;        // the weightiest first
};
// The end of a file.
struct Tail {
    std::string text;
    bool        whole { false };    // it is all there is
};
// How the system is, in a line and by name: two of one name that differ are a change.
struct State {
    std::string                                      line;
    std::vector<std::pair<std::string, std::string>> facts;
};

class System {
public:
    virtual ~System() = default;

    // Whether somebody may; else why not, or the question that waits for an answer now.
    virtual Result<void> judge(const Asker& who, const Would& would) = 0;
    virtual bool         sees(const Asker& who, std::string_view place) = 0;

    // Those that run, and with `ended` those that ran; that they cannot be told is not that there are none.
    virtual Result<std::vector<Run>>  runs(bool ended, As as) = 0;
    virtual Result<RunId>             start(const Start& start) = 0;                       // by the system's own word
    // A run that has nothing in hand needs no process: it is what it was, and goes on when it is woken, with a body that is
    // started so. Refused where it could not go on, or somebody is at its terminal, or runs of its own go on.
    virtual Result<void>              sleep(RunId run) = 0;
    virtual Result<void>              wake(RunId run, const Start& as) = 0;
    // Why an agent is not to act here now, as where another system went on with it; nothing: it may.
    virtual std::string               kept_back(std::string_view) { return {}; }
    virtual bool                      attended(RunId run) = 0;                             // a person is at its terminal
    virtual std::shared_ptr<Terminal> terminal(RunId run) = 0;                             // nothing: it cannot be reached
    // A program of a skill, in the place of `as`; and one whose every change is thrown away, until it returned.
    virtual Result<RunId>             run_skill(const std::filesystem::path& program, const std::filesystem::path& work, As as) = 0;
    virtual Result<int>               try_apart(const std::filesystem::path& program, const Json& with, As as) = 0;

    // What people here wrote of agent programs, by their names: it comes before what is known of them.
    virtual std::map<std::string, Manner> manners() = 0;

    virtual State    state() = 0;
    virtual Happened events(std::uint64_t since, As as) = 0;
    virtual void     told_up_to(std::uint64_t id) = 0;                                     // what happens again from here is another
    virtual void     happened(Weight weight, std::string_view kind, std::string place, std::string what) = 0;
    virtual void     note(Json what) = 0;                                                  // in the system's own record

    // The end of a file beneath a directory, at most so long; nothing where there is none. What is beneath an agent may write
    // in, while it is read as well: no link there is followed, whenever it is put there.
    virtual std::optional<Tail> end_of(const std::filesystem::path& directory, std::string_view beneath, std::size_t most) = 0;
    // A text as it may be kept and told: with nothing secret in it.
    virtual std::string without_secrets(std::string_view text) = 0;

    // The keys of the agents are the system's to keep, and nobody else has them (openself 2). A new subject, whose inception says
    // `more`, by what it is called here: its key line. Its next key: the key line with that. What a subject says, signed by its
    // current key; nothing where its keys are not here.
    virtual Result<std::string>             new_subject(openself::Subject subject, std::string_view called, const Json& more) = 0;
    virtual Result<std::string>             next_key(std::string_view keys, std::span<const std::string> holds) = 0;
    virtual std::optional<oself::Statement> sign(std::string_view subject, oself::Statement what) = 0;
    // Its agent was removed: nothing is said by it any more.
    virtual void                            forget_subject(std::string_view) {}
};

}  // namespace luban::agentsys

module :private;

import luban.agentsys.home;

namespace luban::agentsys {

std::string Asker::agent() const { return who.kind == openas::Kind::agent && is_agents_name(who.name) ? who.name : std::string{}; }

}  // namespace luban::agentsys
