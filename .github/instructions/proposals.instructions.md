---
applyTo: "doc/proposals/**/*.md"
description: "Design proposals that lead implementation"
---

# Overview

A proposal is a set of proposal files with one index file. It lets
architecture and concrete API design run ahead of implementation. A
proposal may refer to one or more implementation-neutral concepts in
`doc/concepts/` (see `.github/instructions/concepts.instructions.md`).
It is not API documentation and not a second source of truth for an
implemented surface (see
`.github/instructions/documenting.instructions.md`).

The proposal records the concrete target design and the implementation
state against that design. Revise it whenever that design is no longer
the best understanding of the model: a new insight, a gap or error in
the design, or a problem the implementation reveals that the model
does not yet cover.

# Layout

All proposal files live directly in `doc/proposals/` (no subdirectories).

A proposal is a set of proposal files headed by an index file (for
example `websocket.md`). The index is the entry point. It stays thin
and contains:

- a Documents section that lists the other proposal files of this
  proposal and any concepts,
- an Open Tasks section. Each item links to a heading in a proposal file and
  states the implementation task,
- an optional Priority section that orders those tasks.

From the index:

- concepts live only in `doc/concepts/`. A concept is recognized by its
  location and by being linked from the index. Several indexes may link
  the same concept,
- the other proposal files of the set also live flat in `doc/proposals/`.

File names are lowercase with hyphens. ASCII only.

The index has no frontmatter. Its Open Tasks section records implementation
work. Proposal files carry frontmatter that names
the proposal they belong to:

```yaml
---
proposal: websocket.md
---
```

# Contents

The set records the current state of the implementation against the
model.

The index lists that state. Each item in Open Tasks is one implementation task
the code does not follow yet. It links to the heading that states the
model and says what to implement.

A proposal file holds one concrete design topic: target public surface
(types, signatures, defaults, status codes, errors), ownership,
lifetime, failure handling, rules, staged plans, and internal design
sketches where needed. Where the implementation still differs, a
Baseline section states that behavior.

Stable, implementation-neutral models belong in `doc/concepts/` and
follow `.github/instructions/concepts.instructions.md`. Do not put
`Baseline`, `Current state`, staged plans, or `Open Tasks` in a
concept.

# Workflow

- Search `doc/proposals/` and `doc/concepts/` before creating an index,
  a proposal file, or a concept. Extend the matching set.
- Add a proposal file in `doc/proposals/` for a coherent design topic,
  set its `proposal` frontmatter, and link it from the index Documents
  section. Keep it focused on the design (public surface, ownership,
  lifetime, failure handling, rules, etc...). Do not let it grow into a
  task narrative.
- When a stable, implementation-neutral model is worth keeping beyond
  the proposal, write or update a concept in `doc/concepts/` according
  to `.github/instructions/concepts.instructions.md` and link it from
  the index.
- Record an implementation task as an item in the index Open Tasks section.
  Link it to the heading that states the design.
- Load the index first, then only the linked concepts and the proposal
  files the task needs.
- When a concept exists, prefer it over a local minimal change that
  would weaken the model.
- Revise the proposal when new understanding appears or when a
  problem in the design or the implementation becomes visible.
  The set always records the current target design and the current
  implementation state against it.
- When an Open task is implemented, remove the item from the index and
  remove any Baseline once the implementation matches it. Graduate each
  part to its proper home instead of copying concrete proposal details
  into a concept:
  - Move concrete public rules (signatures, defaults, error codes,
    contracts, usage rules) into the matching class chapter, group
    chapter, or guide page (`.github/instructions/documenting.instructions.md`).
  - Fold only durable, implementation-neutral architectural insights or
    future boundaries into `doc/concepts/` (`.github/instructions/concepts.instructions.md`).
- When a proposal has no remaining open tasks, verify that its public
  rules live in the API documentation and its durable model lives in
  `doc/concepts/` if needed, then delete the proposal files and index.
  Any concepts stay.
- While Open tasks remain, the proposal states the work. Instruction
  files and Doxygen chapters state the current surface.
- Do not copy behavior that already matches the target design. A
  Baseline states only behavior an Open task still changes.
