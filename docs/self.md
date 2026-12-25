# openself 0.1

A *self* is what stays the same agent while its program, model, machine or name changes. This document defines it,
and when one copy of it replaces another. `luban.agentsys.self` implements it.

## Required parts

1. **Number.** 128 random bits, written as 32 lowercase hexadecimal digits. It is chosen once and never changes.
2. **Origin.** `made` (new), `forked` (from another self) or `brought` (made for what was carried over from
   elsewhere), with who made it and when. A forked self states its parent's number and the parent's tip at the fork.
3. **History.** A sequence of entries that is only ever appended to, each naming its predecessor by digest.
4. **Tip.** The SHA-256 of the last line of the history. A self has one tip at any time.

Memory, skills and a purpose are optional. A self without them is the same self.

## Format

`self.json` is one JSON object. It is written when the self is made and never again.

| member | value |
|---|---|
| `openself` | `"0.1"` |
| `number` | the number |
| `origin` | `"made"`, `"forked"` or `"brought"` |
| `by` | who made it |
| `when` | milliseconds since 1970-01-01 UTC |
| `parent` | of a forked self only: `{"number": …, "tip": …}` |

`history` is a text of lines, each one JSON object followed by a line feed.

| member | value |
|---|---|
| `n` | 1 in the first line, and one more in each that follows |
| `before` | SHA-256 of the previous line without its line feed; in the first line, of the canonical `self.json` |
| `when` | milliseconds since 1970 |
| `kind` | `"fact"` (the system saw it) or `"meaning"` (the agent made it so) |
| `what` | a word |
| `with` | an object |

Digests are written as 64 lowercase hexadecimal digits. The canonical `self.json` is its value in UTF-8 with the
members of every object in ascending order of their names, no white space, and only the escapes JSON requires.

A history has at least one line. A last part without a line feed was never written: a reader ignores it, and a writer
removes it before it appends. A line that does not follow, or is no entry, makes the self invalid, and nothing is
appended to it. Lines removed from the end are not seen in the self alone; the rule of going on sees them.

## Entries

| `what` | `kind` | `with` |
|---|---|---|
| `made` | fact | `name`; in a fork also `from`, the parent's name |
| `renamed` | fact | `name`, `was`, `by` |
| `forked` | fact | `name` and `number` of the new self |
| `brought` | fact | `by`; numbers of runs in earlier entries are another system's |
| `began` | fact | `run`, `program`, `at` |
| `ended` | fact | `run`, `at`, and `status` or `how` |
| `learnt`, `forgot` | meaning; fact where the owner or the bound of the memory did it | `lesson`, its number |
| `skill` | meaning where it was made or removed; fact where its standing changed | `name`, `standing` |

`standing` is `draft`, `tried`, `trusted`, `reflex` or `gone`. Other words may be used. The name of a self is the
`name` of its last `made` or `renamed` entry. An entry says that something changed, by number or name, and not what
was said or done. How often a lesson or a skill was used is not recorded. Every string of an entry passes the secret
filter of the system before it is written.

## Going on

A copy of a self replaces the one a system holds only if the tip held there is the digest of a line of the copy's
history, and not of its last: the copy went on from it. A copy whose tip is the digest of a line that is held is a
beginning of what is held, the last line included: the self is there already, nothing of the copy is taken, its memory
and skills neither, and the answer says so. This holds however many lines were added since, those of the system that
received it (`renamed`, `brought`) among them. Any other copy has gone its own way, and is refused. A system holds a
number under one name.

Another self is obtained by forking. It has a new number; its origin names the parent and the parent's tip; the
parent's history has a `forked` entry. It takes the lessons and skills that are chosen (none unless said), never a
private lesson, and no right.

## A self as a directory

| file | content |
|---|---|
| `self.json`, `history` | byte for byte, without an unfinished last line |
| `memory.json` | the memory, if any |
| `skills/<name>/` | the files of each skill |
| `left-out.json` | `{"skills": [<name>, …]}`: the skills that were left out, if any |
| `agent.toml` | the definition of the agent, if any |

`memory.json` and `agent.toml` are texts: they pass the secret filter when they are written. A skill is a program,
which a mark in place of a secret would break: it is given as it is or not at all. One in which anything looks like a
secret is left out, whoever asked is told the skill, the file and the line, and `left-out.json` names it. All else of a
self is given, private lessons included.
`self.json` is written last: a directory without it is no self.

A receiver reads all of it and checks the whole history before it changes anything, and follows no link in it. What
somebody is asked about is what was read, by its digest. A number it does not hold is put under the name of the self, or
another; a name that another self holds is refused. A number it holds is replaced by the rule of going on, part by part
and the self last: one that is ended between two parts holds the self it had, and brings the rest when it is brought
again. A part that what is brought does not have is replaced by an empty one. Where two names cannot be exchanged in one
step, the old part is moved aside before the new one is moved in; a receiver that was ended between the two moves the new
one in, or the old one back where the new one is not whole, before it does anything else with that agent.

A skill that is there and does not come was removed, and is there no more, unless `left-out.json` names it: then it
stays. Whoever brings a self is told which skills it came without. The names of those that the receiver has not are kept
with the self, and are named again when it is given from there.

A definition that is already there stays, and so do the files of the body. Of one that is brought the receiver takes
what the agent is for, its program, and how often it looks around. Where it runs, what it is given there, and that it is
always there, are said on the system it comes to. The self of an agent that looks after a system looks after another only
where that is said, and with the program that is chosen there.

## What does not belong to a self

Keys and secrets; rights; the model, the agent program and its sessions; the home and working directories of the body;
shared memory and skills; and how a skill stands in a system, which each system tells from what it has seen of it.
