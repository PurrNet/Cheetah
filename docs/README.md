# The developer documentation
One set of pages for every engine: what a developer reads to make a game, its explanations written once and each
example a tab an engine. `tools/docs.mjs` checks it, writes each engine's own pages where its package ships them
(`docsDir` in `frontends/registry.json`: Unity's `Documentation~`, Godot's `addons/purr/docs`, Godot C#'s
`addons/purr/csharp/docs`, the web's `@purrnet/cheetah` `docs`, Unreal's plugin's `Docs`) and builds the site, where a picker
shows one engine throughout. The engines are the registry's frontends with a `docsDir`. Knowledge carries from one engine to another: a concept has one name and one explanation, and only
its spelling changes.

These are the developer's pages: what a developer types and what it does, never how it is built.

## A page
`docs/pages/<slug>.md`, listed in a section of `docs/site.json` (the menu's sections and order; the first page is the
site's front page):

````md
---
title: What only this machine shows
features: [views-separation, events-local-verified]
---

Explanation shared by every engine, with a word that each spells its own way: a {{local-field}}.

```csharp unity
public class Knight : SimulatedIdentity { ... }
```

```gdscript godot
extends SimulatedIdentity
```

```ts web
export class Knight extends Simulated { ... }
```

:::godot
What only Godot's reader needs.
:::
````

- **`features`**: the ids of `frontends/catalog.json` the page is about. An engine where one isn't built (the
  registry's status isn't `done` or `partial`) reads "Not in <engine> yet" and the registry's reason; a `partial` one
  reads its reason too. The registry says what is built, the page never does.
- **`engines`** (rarely): the engines a page is for, when its whole subject is one engine's (a Unity editor tool).
  Only theirs ship it and see it in the menu, and a link to it is in their part. A concept another engine has under
  another name is written for both, not limited.
- **An example** is code blocks one after another, `` ```<language> <engine> ``, a tab each. Every engine where the
  page's features are built has its tab: a group missing one is an error, unless it is in an engine's part (`:::unity`).
- **An engine's part**, `:::<engine> [<engine>...]` to `:::`: text and examples only those engines' readers have (a
  Unity menu, a Godot setting, a concept one engine doesn't have).
- **A term**, `{{name}}`: a word of `docs/terms.json`, each engine's spelling of one concept. Prose says the concept
  and the term gives the spelling, so a sentence is written once.
- **Links** are to another page by its file (`views.md`) or a full URL: a page ships inside each engine's package,
  where the repository isn't.

## Examples are compiled
Each example is a whole file and is lowered by its engine's front end, with no problem allowed: what a page shows is
what compiles. A page's examples of one engine are one project (one game); a block can say otherwise:

| Word after the engine | Meaning |
|---|---|
| `fragment` | Not compiled: a few lines out of a file, an error shown on purpose |
| `support` | Compiled, not shown: what the example needs and isn't its point (a plain script it calls) |
| `project=<name>` | Compiled with the page's other blocks of that name, apart from the rest |
| `file=<name>` | The file's name (`hud.gd`, `ui.ts`): where its name matters, as another file imports it |
| `allow=<codes>` | C#: hints the example shows on purpose (`allow=PCS0920,PCS0921`), each of which must still be said of it |

A GDScript example marks its functions and fields with attributes (`#@simulate`, `#@on(damaged)`), as the page on simulated
scripts says. The calls they replace (`Simulated.on(tick, _move)` in `_ready`) are obsolete, and `purr_docs_godot` refuses
an example that has one. Show them only as what to change, in a `fragment`.

A Godot example that spawns a scene has that scene beside it, hidden: `` ```tscn godot support file=player.tscn ``, as
Godot saves it, its scripts named by the page's `file=`. A `main.tscn` is the project's main scene. Such a page is lowered
in a Godot project of its own, imported with its files, so its scenes load as the build reads them.

An Unreal example is a header or a `.cpp`, named by its `file=`. One that includes nothing gets `#pragma once`,
`CoreMinimal.h` and `Simulated.h`. One with includes of its own is saved whole
by its reader: it starts with `#pragma once`, and its last include is its own `.generated.h`.

Unity's examples get `using PurrNet.Cheetah;`, `using UnityEngine;` and `using static PurrNet.Cheetah.Match;`
where they don't write them (Godot C#'s, `using Godot;` for the second). A walkthrough's C# file
(`getting-started`, `shooter`: `WHOLE_FILE_PAGES` in `tools/docs.mjs`) is saved whole by its reader, so it writes its
own usings and is compiled with nothing added. A TypeScript example writes its imports.

## Commands

| Command | What it does |
|---|---|
| `node tools/docs.mjs --check` | The pages' form, every engine's tab, terms, links; no old tag of Unity's package, Consensus Sprint's PurrNet version; each engine's pages current (`purr_docs_check`) |
| `node tools/docs.mjs --write` | Writes each engine's pages from the source (after editing a page) |
| `node tools/docs.mjs --site` | The site in `build/docs/site` (`index.html`), its examples coloured as it is built (`tools/docs_highlight.mjs`) |
| `node tools/docs.mjs --check-unity --purr-cs <dll> --purrc <purrc>` | Unity's examples lowered and compiled (`purr_docs_unity`) |
| `node tools/docs.mjs --check-web [--purr <purr>]` | The web's examples lowered (and built by purr) (`purr_docs_web`) |
| `node tools/docs.mjs --check-godot-csharp --purr-cs <dll> --purrc <purrc>` | Godot C#'s examples lowered and compiled (`purr_docs_godot_csharp`) |
| `node tools/docs.mjs --check-unreal --purr <purr> --purrc <purrc>` | Unreal's examples lowered and compiled (`purr_docs_unreal`) |
| `node unreal/tests/docs.mjs --unreal <engine> --work <folder>` | Unreal's examples by its own header tool and MSVC, after `purr_unreal_editor` built in that folder (`purr_docs_unreal_editor`, Windows) |
| `node tools/docs.mjs --snippets godot <folder>` | Godot's examples as scripts, which `purr_docs_godot` lowers in a Godot |
| `node tools/reference.mjs --write <PurrDocs folder>` | purrnet.dev's API reference of every engine, from the comments in the code. A release runs it (`.github/workflows/reference.yml`), so a change to a page goes in the code's comment |

The checks of examples and `--snippets` take `--pages <slug,...>`, those pages' examples alone, and the checks take
`--out <folder>` to keep the generated examples. Choose a separate scratch folder for each run because
the check clears it first. By default, each web check uses its own folder under `web/tests/.docs/` so
concurrent presets can run together. A successful web check removes its default folder.

A problem is said at the page's line, also one an engine's front end finds in an example.

## Every page is written from here
Every Markdown file in an engine's `docsDir` is written by the tool from a page here, with a line on top saying so.
`--check` refuses a file there written by hand (move it here) and one whose page was taken away (`--write` deletes it).

The site is public at https://purrnet.github.io/Cheetah/, published by `.github/workflows/docs.yml` when a push to dev
changes the pages (or `gh workflow run docs.yml`).
