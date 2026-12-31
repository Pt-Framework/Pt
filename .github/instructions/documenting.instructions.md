---
applyTo: "include/**/*.h,doc/pages/**/*.md"
description: "API Documentation"
---

# Layers of Documentation

Documentation is built in four layers. Each layer has its own
formatting, content, structure, and style. Later layers assemble or
link earlier ones; they do not rewrite them.

1. **API declaration comments** — Doxygen comments on member functions,
   parameters, enumerators, and similar declarations. Compact reference.
2. **Group and class detailed descriptions** — the chapters. Textbook
   prose in group files and on class declarations.
3. **Pages** — one required module page that copies the chapters; guide pages cover documentation outside API module chapters.
4. **Website** — Doxygen generates the whole site from pages, header,
   footer, and CSS. `doc/website/` is output only.

Every API module has exactly one module page (see Pages).

Write for a reader who uses the public API, not for its implementer.
Compact wording belongs in API declaration comments. Group and class
detailed descriptions are textbook chapters.

The chat convention of code and bullets, and the coding-guideline
preference for short comments, do not apply to Doxygen comments and
documentation.

# API Declaration Comments

Doxygen comments on public declarations are the foundation. Every later
layer depends on them.

## Formatting

- Use `/** ... */` block comments. Place the closing `*/` on the next
  line. Do not use leading asterisks on intermediate lines.
- Place `@brief` on the first line. After a blank line, indent further
  text to align with `@brief` (4 spaces from `/**`).
- Separate later Doxygen commands (`@param`, `@return`, `@throw`,
  `@ingroup`) from the brief or detailed text with a blank line.
- Refer to parameters with `@a <name>`.
- Escape class names, namespace-qualified names, and function names in
  prose with `%` unless an explicit Doxygen link is desired
  (`%MyClass`, `%MyClass::begin()`).
- Use `@related <ClassName>` for operators and free functions when
  appropriate.
- Do not use `@class` when the context is already clear to Doxygen.
- Do not document forward declarations.

## Content

Document every public namespace, class, function, enum, and public
member in the public header, not in a `.cpp` file. Internal helpers in
`.cpp` files may use brief comments but do not need Doxygen markup.

A one-line `@brief` without details is enough when the declaration and brief
suffice. Add detail, `@param`, and `@return` only for non-obvious behavior,
contracts, errors, or complex usage. Document ownership, lifetime, side
effects, errors, and ordering only when they are not evident from the
declaration.

Do not narrate internal execution steps. Do not walk through other
members the brief already covers.

## Structure

These comments live next to the declaration they document, in the
public header. Assign the API to a group with `@ingroup` when it has a
meaningful role in that group's reader task. An API may belong to more
than one group. Do not assign an API to a group solely to classify it;
it may remain outside a feature group.

## Style

Compact and precise. A reader scans these comments. They are not
chapters. Brief-style rules apply only here; they do not apply to group
or class detailed descriptions.

Name the result or effect first. Use "Returns ..." for queries,
"Sets ..." or "Changes ..." for mutators, and "Creates ..." or
"Adds ..." for factory and registration operations. Do not begin a
brief with "This function" or repeat the method name in prose.

```cpp
/** @brief Divides @a value by @a divisor.

    @throw %std::invalid_argument if @a divisor is 0.
*/
float divide(float value, float divisor);

/** @brief Returns the application-unique ID of this live widget.
*/
std:size_t id() const;
```

# Group and Class Detailed Descriptions

These texts are the chapters. The group comment is the feature chapter.
The class comment is the type chapter. Pages copy them; the website
links to them. Write the chapters here, not on the page.

## Formatting

Same Doxygen block layout as API declaration comments (see above).

The module group header (`Api-<Module>.h`) declares groups with
`@defgroup`. Each feature file `Api-<Feature>.h` is one `@addtogroup`
block with that feature's chapter. A class chapter is the detailed
description on the class declaration, with `@ingroup` for each group
in which the type has a role.

Use `@code{.cpp}` for C++ examples (an explicit language suffix keeps
syntax highlighting active when `@copydetails` embeds the block into a
Markdown module page). Use `@par` to title a subtopic in a long
chapter (ownership, geometry, events). Do not use `@section` or
`@subsection` inside a group or class comment; those commands belong on
pages.

## Content

Write a chapter the reader can learn from without scanning every member.
Explain what the feature or type is for, how this API maps its subject,
how the types work together, how a caller uses them, ownership, lifetime,
errors, ordering, practical advantages that follow from the design, and the
distinctions that prevent mistakes. Include the context needed to use the
API correctly, including an API technique that is part of the contract (C
linkage of an export, a cast the platform requires, matching allocators).

Include the background knowledge the API assumes, not only the API's own
mechanics. When a type or feature encodes an external concept - a wire
protocol, a binary layout, an encoding, an algorithm - explain that concept
well enough that a reader unfamiliar with it can use the API correctly.
Name the concrete domain terms (request/reply, planar, packed, subsampling,
endianness, opcode) so the reader can connect the API to outside
literature and other implementations.

A restatement of members in declaration order is not a chapter; fold
member facts into the model and leave compact wording to the briefs. A
chapter is unfinished if it only names a format or protocol without
explaining what distinguishes it, only names capabilities instead of
folding them into the model.

### Groups

The group detailed description is the essential, coherent chapter of the
feature: what it is for, then the object model in reading order. Tell the
shared model once at this level. Shared concepts and shared contracts belong
once, in the group or on the first type that owns the mechanism. Local
concepts belong on the owning class.

When a workflow spans several classes, explain the workflow in the
narrowest group that contains all of them. The group owns its shared
concepts, choices, examples, and cross-type contracts. Class chapters
refer to that model and add only the constraints specific to the class.

Use subgroups when a feature contains distinct reader tasks, workflows, or
vocabularies. The parent group introduces the common model; each subgroup
develops one of those tasks. Use `@par` to structure a long group or class
chapter when a separate subgroup would be too small or would not have its
own reader task.

Do not write one flat sequence of paragraphs when the feature contains
distinct workflows. Give those workflows visible structure through
subgroups or `@par` headings so that the chapter can be read without
scanning every paragraph for a change of subject.

Module-level concepts belong in the `@namespace` comment in the module's
`Api.h`.

### Classes

Each class chapter answers what this type is in the model the group
told. Open with a hinge that places the type in that model, then develop
this type: its role, its distinct contracts, how a caller uses it, and
the mistakes that are specific to it.

A class chapter must stand alone when opened directly, without turning
the module page into a second copy of the group chapter. Open with a
brief hinge that names the type's role and references the group model,
then develop only the contracts, defaults, lifecycle rules, and failure
cases owned by this type. When a rule or workflow already lives in the
group chapter, link or summarize it in one sentence instead of restating
it.

Do not shrink the class to a brief because the group exists; keep a
type to a brief only when it really adds no question of its own - a
small helper, a pure alias, or a type whose whole meaning is already
the group's.

## Structure

Organize groups around reader tasks, concepts, and public mechanisms,
not inventories of headers or types. A feature may have one parent group
and several subgroups. A subgroup declares its parent with
`@ingroup <ParentGroup>` and has its own reader task or vocabulary. Do
not create, merge, or flatten subgroups merely because their documentation
is short.

- Group IDs replace `::` with `-`: `Ns::` -> `Ns-<Feature>`,
  `Ns::Sub::` -> `Ns-Sub-<Feature>`.
- The module group header (`Api-<Module>.h`) owns `@defgroup`. It
  contains the module chapter, then one `@defgroup`
  stub per child with `@ingroup <ModuleGroup>`, in the order those
  children should appear in Doxygen's Modules tree. That order is the
  reason `@defgroup` lives here and not in the feature files.
- Feature chapters live in `Api-<Feature>.h` in the module's public
  include directory. Each file contains one `@addtogroup` block, wrapped
  in include guards (`#ifndef <PROJECT>[_MODULE]_API_FEATURE_H`). Do not
  put `@defgroup` in `Api-<Feature>.h`; that would lose the order
  declared in the module group header.
- Class chapters live on the class in the public header. For typedefs or
  template specializations that Doxygen documents poorly, put class
  documentation in `Api-<ClassName>.h` next to the real header.

## Style

Use textbook prose when the subject needs explanation. Prefer natural,
direct technical writing over exhaustive member-by-member summaries.
Explain the model and its important workflows; leave routine details to
the member briefs. "Returns ..." openings and other API-declaration style
rules do not apply here.

Write developed paragraphs. A paragraph may name several types,
relations, or rules when they belong to the same explanation.
Prefer active voice and present tense. Use precise nouns instead of
ambiguous references such as "this", "it", or "there are". Combine
related facts, but prefer direct sentences over dense clause chains.

A chapter is complete when a reader who has not opened the header can
use the API correctly from its description. Its length follows from the
subject, not from a minimum amount of prose.

```cpp
/** @defgroup Ns-MyModule Module Name

    @brief Module chapter.

    ...
*/

/** @defgroup Ns-MyFeature Feature Name

    @ingroup Ns-MyModule
*/

/** @addtogroup Ns-MyFeature

    @brief Feature chapter.

    ...

    @code{.cpp}
    ...
    @endcode
*/

/** @brief Type chapter.

    ...

    @par ...

    ...

    @ingroup Ns-MyFeature
*/
class MyClass
{
};
```

## Examples

Use a focused `@code{.cpp}` example when it helps a reader understand a
workflow, an ownership rule, ordering, error handling, or another
non-obvious contract. Put the example before the prose it supports.

Place each example once, at the level that owns the workflow it
demonstrates. A multi-class setup belongs in the group chapter, not
repeated in each participating class. A class chapter adds an example
only when it shows a distinct class-specific task, such as deriving a
hook or overriding a policy.

An opening paragraph may name important types and functions when that
makes the model clearer. Brief-only helpers, simple value types, enums,
aliases, and types whose use is evident from their declaration do not
require an example. Their declaration documentation remains compact.

# Pages

Each module has one module page. That page sorts the whole module: the
main group, every subgroup, and the types that deepen those groups.
Write each page in Doxygen page syntax, in Markdown, or as an `\htmlonly`
body.

## Formatting

- Module pages start with `@page <id> Title` at column 0. Write the
  Doxygen-command body at column 0.
- Module pages assemble group and class chapters with `@copydetails`,
  not `@copydoc`.
- Use `@section` for subgroups and direct main-group chapters. Use
  `@subsection` for types below a subgroup. When a feature has nested
  subgroups (module -> feature -> subfeature), either promote the
  subfeatures to `@section` with self-explanatory titles that carry the
  parent feature name, or place the subfeatures under `@subsection` and
  their types under `@subsubsection`.
- Reference a group from elsewhere with the section anchor that holds it
  (`@ref <Page>-<Section>`), not a group-only page ID.
- A guide page uses one of these forms:
  - Doxygen page syntax, as on a module page: `@page`, `@section`,
    `@code` for commands, `@verbatim` for directory trees and URLs.
    Wrap HTML in `\htmlonly` ... `\endhtmlonly` when the content is
    HTML.
  - Markdown: `# Title {#id}`, `##` / `###` headings, fenced code.
    `{#id}` is the page ID.
- Do not mix Doxygen page syntax with Markdown headings in one file.

## Content

Module pages are assembly only. They may contain a table of contents,
section headings, links, `@copydetails`, and short bridge sentences, but
they do not author API concepts, contracts, usage rules, or examples.
Those belong in group, subgroup, or class chapters. If a bridge sentence
would have to teach a concept, put that concept in the corresponding
chapter instead.

Open with a short table of contents naming the main sections that follow.
Name each `@section` after its reader-facing role so that the title
remains clear on its own in the page table of contents and in the `docs`
inventory. Keep `@subsection` titles consistent within a page (either
public type names or short reader-facing titles).

Guide pages contain original prose for documentation outside API module
chapters, such as build-system, contribution, or deployment guides. Do not
repeat API reference or content from another page; point to it with `@ref`
instead. Do not create an additional feature-specific guide page for API
documentation; an API feature belongs in its groups, subgroups, classes,
and required module page.

## Structure

A page is a Markdown file in `doc/pages/`. One page per file. File names
are lowercase with a `.md` extension. A module page ID uses a `-Page` suffix
(`Ns-MyModule` -> `Ns-MyModule-Page`). Section anchors use the page ID as
prefix (`Ns-MyModule-Page-MyFeature`).

Site entry pages (home, documentation inventory, download) list modules
and guides. They do not copy group or class chapters. Use an `\htmlonly`
body when the layout is HTML. Keep existing page IDs so generated file
names stay stable.

Copy the main group first, then subgroups, in reader order. The page
defines that order. Put the central type of the object model or reader
task where the reading order needs it, even if that is not inheritance
or `main()` order.

Place every feature of the module on the module page as a subgroup or a
main-group chapter. Do not give an API feature an additional guide page
because it is short, long, or could ship separately.

Copy a type with `@copydetails` when it deepens that section's model.
Prefer copying the central types of a reader task. A brief-only class
that adds no chapter of its own is not copied. Do not create a page
section or subsection solely for a small value type, enum, status,
identifier, fixture, or other supporting type; document those types
normally in their public headers and let Doxygen expose them through
the class reference. A supporting type may appear in an example or
prose on the module page when it is necessary to understand the
central workflow, without receiving its own `@subsection`.

Verify that adjacent `@copydetails` blocks on a module page read as one
continuous chapter without repeating rules or examples. When a section
centers on a single class, do not copy a full group chapter and a full
class chapter back to back: either copy the class directly under
`@section` with no separate group chapter, or keep the group chapter to
a brief framing introduction while the class carries the details and
example.

```
@page Ns-MyModule-Page Module Name

@copydetails Ns-MyModule

This chapter covers:

- @ref Ns-MyModule-Page-MyFeature

@section Ns-MyModule-Page-MyFeature Feature Name
@copydetails Ns-MyFeature

@subsection Ns-MyModule-Page-MyClass MyClass
@copydetails Ns::MyClass
```

```
@page user-guide User Guide

@section user-guide-setup Setup
...

@page license License

\htmlonly
...
\endhtmlonly
```

```
# User Guide {#user-guide}

## Setup {#user-guide-setup}
...
```

# Website

The website is the Doxygen HTML output. It is not a place to write
API chapters. Do not edit generated files.

## Formatting

Doxygen writes HTML into `doc/website/` (`OUTPUT_DIRECTORY` there,
`HTML_OUTPUT = .`). Page ID `<id>` becomes `<id>.html` at that root.
`@defgroup <id>` becomes `group__<id>.html`. The modules index is
`topics.html`.

Chrome is the files named by `HTML_HEADER`, `HTML_FOOTER`, and
`HTML_EXTRA_STYLESHEET`. `HTML_EXTRA_FILES` is for assets only, not
content.

## Content

- The mainpage (`USE_MDFILE_AS_MAINPAGE`) produces `index.html`. Module
  cards: title plus one line, link to the module page.
- The documentation inventory (`\page docs`) produces `docs.html`.
  Module tiles: name plus chapter links into the module page.
- Other site pages (`\page <id>`) produce `<id>.html`.

When adding or changing a documented module, update the home cards and
the documentation-inventory tiles. Keep the inventory page ID `docs`.

## Structure

Sources live in `doc/pages/` and in the chrome files next to the
Doxyfile. Generated files live in `doc/website/`.

Change header, footer, or CSS only when site navigation or layout
changes. Module inventory belongs on the home and documentation
inventory pages, not in the header menu.

## Style

Navigation labels match the reader-facing names used on pages. Do not
introduce new API explanations on the website; the chapters already
live in groups, classes, and pages.

# Agent Instruction Files

One `.instructions.md` file per high-level feature set, covering one or
more related groups. These files map features and tasks to the relevant
headers and `Api-<Feature>.h` group files. They do not contain
documentation or explanations; those belong in headers and group files.
