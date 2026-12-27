// luban.agentsys.network: what the agents need of a network of agents (openanet, wipublic), for the system to bring; the one
// system alone is such a network. Without it they are what they are, and agree on nothing with anybody.
//
// Subjects are by their names (openself 2.3), statements by their digests. What somebody else wrote is content, and is told
// as that; it is never put before an agent as if the system said it.
export module luban.agentsys.network;

import std;
export import luban.agentsys.base;
import openas;

export namespace luban::agentsys {

class Network {
public:
    virtual ~Network() = default;

    // A subject of this system says something (openanet 3): `kind`; `in`, the matter, or `to`, those one begins with (nobody: an
    // open task); `body`; `days` it is good for. The answer has its `digest`.
    virtual Answer say(std::string_view subject, const Json& what) = 0;
    // Its matters, each with whom, how it stands and what was said last; or one of them, with all that was said in it.
    virtual Answer matters(std::string_view subject, std::string_view digest) = 0;
    // The open tasks that are known here, of a class.
    virtual Answer tasks(std::span<const std::string> about) = 0;
    // It did something (openanet 5): `body` as a work has it, `hidden` where it is not public.
    virtual Answer did(std::string_view subject, const Json& work) = 0;
    // What it says of the work of another: `work`, `says`, and what it found.
    virtual Answer attest(std::string_view subject, const Json& says) = 0;
    // What somebody did, as far as that is known here, and how each of it stands.
    virtual Answer record(std::string_view subject) = 0;
    // What it did in public, what others found of that, its open tasks and the card by which it is written to, as they lie beside
    // the work itself (openanet 5.8): each file's text by its name.
    virtual Answer place(std::string_view subject) = 0;
    // What is known of somebody: what they call themselves, who answers for them, and whether they can be reached.
    virtual Answer known(std::string_view subject) = 0;
    // Something of one of this system is another now that others know of it: its keys, what it is called.
    virtual void   changed(std::string_view subject) = 0;
};

// Something was said to a subject of this system, or in a matter of its.
struct Message {
    std::string    to, from;
    std::string    kind;             // `propose`
    std::string    matter;           // its digest; of a `say` that begins nothing, its own
    std::string    about;            // the class of the matter, its words joined by dots
    openas::Effect effect { openas::Effect::reversible };    // the weightiest that is asked for
    bool           begun { false };    // whoever it is to began the matter, or took it
    bool           bad { false };      // of a `close`: it disputes what was delivered
};

}  // namespace luban::agentsys
