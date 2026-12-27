# agentsys

The agents of a system: who they are, what they lived through, which program is their body, how they are started, woken and
told what happens, what they learn, and what they make of others.

A part of [Luban OS](https://github.com/luban-os/luban), its agent subsystem. C++23 modules over
[openkal](https://github.com/openkal-org/openkal): one image runs on Linux, macOS and Windows.

> **Status: in development.** Interfaces may change.

```cpp
class Mine : public luban::agentsys::System { /* start a program, judge who may, say what happens */ };

luban::agentsys::Agents agents {{.root = "/var/lib/mine"}, mine};       // import luban.agentsys;
agents.answer("agent-new", {{"name", "dev"}, {"purpose", "to write the tests"}}, who_asks);
agents.answer("recall", {{"words", {"release"}}}, who_asks);
agents.look(news);                                                      // from time to time: starts, tells, looks after
```

| Module | What it holds |
|---|---|
| `identity`, `body` | who an agent is; which program does its work, and how that is told and goes on |
| `self`, `memory`, `skills` | what it lived through, learnt and can do, and the name it signs by; what a fork takes along |
| `roster`, `control`, `sense`, `wake` | which there are; what keeps them there, or wakes them; what they are told, and when |
| `relations`, `network` | whom it knows and how far it goes with each; what a network of agents is to them, one interface |
| `notices`, `sessions` | what their owner should know; what agent programs wrote down |

## What it is not

- Not an agent and not a model: it thinks for nobody. A body is an agent program that exists already.
- Not a judge: whether somebody may is asked of the system it is in, by one interface ([system.cppm](src/system.cppm)).
- Not a keeper of keys and not a carrier: the system signs, and brings the network, or none ([network.cppm](src/network.cppm)).
- Not a witness of itself: what an agent says of itself is content, never a fact.

## Documents

[Architecture](docs/architecture.md) | [the self of an agent, as it is kept and carried](docs/self.md)

## Build and test

```bash
xlings install                          # the tools of xlings.toml
mcpp test                               # natively
mcpp test --target x86_64-openkal       # the same tests as an ok image
```

## License

Apache-2.0.
