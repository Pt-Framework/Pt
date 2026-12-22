---
applyTo: "doc/concepts/**/*.md"
description: "Stable, implementation-neutral framework concepts"
---

# Overview

A concept is a durable, implementation-neutral model of a framework
domain, capability, or architectural boundary. It states what the
model is, why its boundaries exist, and which invariants must hold
across implementations, platforms, and future evolutions.

A concept is neither a design proposal nor API documentation.
Proposals lead concrete upcoming changes (see
`.github/instructions/proposals.instructions.md`). Public headers and
pages document the implemented API (see
`.github/instructions/documenting.instructions.md`).

# Layout

- All concept files live directly in `doc/concepts/` (no subdirectories).
- File names are lowercase with hyphens, ASCII only (for example
  `websocket.md`, `io-duplex.md`).
- Concepts carry no frontmatter.
- Link direction is one-way: proposals in `doc/proposals/` may link to
  concepts (`../concepts/<name>.md`), and a concept may reference
  other concepts, but a concept must not link to or depend on active
  proposals.

# Contents

A concept holds the stable model that outlives individual
implementations:

- purpose and problem boundary,
- roles, responsibilities, and ownership boundaries,
- core abstractions and invariants,
- lifecycle, concurrency, and failure principles,
- cross-cutting constraints and design trade-offs,
- deliberate non-goals and future extension points (such as future
  transports or optional layers).

Keep concepts implementation-neutral:

- Do not include C++ class declarations, exact method signatures, or
  member inventories.
- Do not include exhaustive default values, HTTP status-code matrices,
  exception lists, or wire-level edge cases that belong in API
  documentation.
- Do not include `Baseline`, `Current state`, `Open Tasks`,
  `Priority`, or staged implementation plans (`Stage 0..N`). Those
  belong in `doc/proposals/`.
- Do not include internal implementation sketches (helper classes,
  buffers, mutexes, or private state machines).
- Exception: when a concept specifies a non-API artifact that has no
  public header or guide page (such as website visual tokens in
  `doc/concepts/website.md`), stable design constants may live in the
  concept.

Use this test for any paragraph:

- If a statement remains true when a method is renamed or a default
  timeout changes, it belongs in `doc/concepts/`.
- If it specifies a concrete unimplemented API surface, a delta
  against current code, or implementation steps, it belongs in
  `doc/proposals/`.
- If it specifies implemented public behavior an API caller must rely
  on, it belongs in public headers or `doc/pages/`.

# Workflow

- Search `doc/concepts/` before creating a new concept; extend an
  existing concept when the topic fits.
- Create a concept only when the model is expected to outlive a single
  proposal or guide multiple proposals and implementations.
- Update a concept when the architectural model, invariants, or future
  boundaries change, not for routine signature or default changes.
- When a proposal finishes and graduates its rules, fold only durable,
  implementation-neutral architectural insights into `doc/concepts/`.
  Move concrete public contracts into Doxygen headers or guide pages,
  not into the concept.
- Concepts stay when proposals that reference them are removed.
