# agentsys

The agents of a system: who they are, what they lived through, which program is their body, how they are started, told what happens, and what they learn.

A part of [Luban OS](https://github.com/luban-os/luban). A C++23 module library: it gives mechanisms and thinks for nobody. What it needs of the system it is in — to start a program, to judge who may, to hear what happens — is one interface, which that system implements.

> **Status: in development.** Interfaces may change.

## Model

| | |
|---|---|
| **identity** | a name, what it is for, what it was let; whoever starts an agent says which it is, and no program of itself |
| **self** | where it comes from, its history, what it knows and can do: only ever longer, never two of one |
| **body** | an agent program with a model: one at a time, and another tomorrow |

The agent that looks after the system (`admin`) is an identity like any other.

What a self is, and when one copy of it may replace another: [docs/self.md](docs/self.md).

## License

Apache-2.0.
