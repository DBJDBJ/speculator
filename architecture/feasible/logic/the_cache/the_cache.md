---
version: 0.1
author: dbj@dbj.org
description: Logical Architecture Decision Record (LADR)
statuses:
# tbd == To Be Decided
  - tbd
  - doing
  - done
# "not started", or "skip it for now"
  - none
# This LADR
status: done
uid: 2026-12-30-the-cache
---

Caveat Emptor: by done in here we mean: Logical architecture is decided and presented. Various other AADR's are , and will be, implementation of this LADR.

# The Cache

- [The Cache](#the-cache)
  - [What is described](#what-is-described)
  - [Logical Architecture](#logical-architecture)
    - [Where it belongs](#where-it-belongs)
    - [What is kept](#what-is-kept)
    - [Three possible answers](#three-possible-answers)
    - [What the user does decides](#what-the-user-does-decides)
    - [Rules](#rules)
  - [Decided](#decided)
  - [Not part of this](#not-part-of-this)
  - [Implementations](#implementations)

## What is described

The cache keeps copies of what was already downloaded, so that the same thing is not downloaded again without need.

Today nothing is kept. Going back, reloading, or opening the same page in a second tab downloads everything again.

## Logical Architecture

**The term "Logical Architecture" is defined in [DBJ Taxonomy](https://method.dbj.org/taxonomy/taxonomy_explained.html).**

> Diagramming spec to be used: https://method.dbj.org/adoption/dbj_diagrams.html
> Diagramming tool to be used: drawio

![An address is needed, so the cache is looked at first. With no copy, the site is asked for it and a copy is kept. A copy that is still good is used at once. For a copy that may be old, the site is asked whether it changed: if not, the copy is used; if so, the new one replaces it. Every way ends with raw bytes for stage 2.](the_cache.drawio.png)

Diagram source: [the_cache.drawio](the_cache.drawio)

### Where it belongs

The cache is inside stage 1 of [the pipeline](../the_pipeline/the_pipeline.md#stages), network fetch. That stage still takes an address and produces raw bytes. Stages 2 to 6 cannot tell whether the bytes came from the site or from the cache.

There is one cache for the whole browser. All tabs share it.

### What is kept

Raw bytes, exactly as they arrived: pages, stylesheets, pictures and fonts. Each copy is found by its full address.

Not kept:

- anything the site says must not be kept
- failed, cancelled or incomplete downloads, and error pages
- local files, which are already on this computer

### Three possible answers

| Answer | Meaning | What happens |
|---|---|---|
| No copy | never downloaded, or already dropped | download it, keep a copy |
| Still good | the site said how long it stays good, and that time has not passed | use the copy, the site is not contacted |
| May be old | that time has passed, or the site gave none | ask the site whether it changed; download again only if it did |

### What the user does decides

| The user | The cache |
|---|---|
| follows a link or types an address | gives one of the three answers above |
| goes back or forward | uses the copy whatever its age: the user wants what was there before |
| reloads | treats every copy as "may be old": the user wants what is there now |

### Rules

- The cache has a fixed size limit. When it is full, whatever was unused the longest is dropped first.
- The cache is never required. If it is empty, damaged or switched off, pages load as they do today, only slower.
- A copy is complete or it does not exist.
- If a copy may be old and the site cannot be reached, the user gets the error page, as today. An old copy is never passed off as the current page.

## Decided

Agreed on 2026-12-30.

| # | Question | Answer | Why |
|---|---|---|---|
| 1 | Are copies kept after the browser is closed? | Yes | The first page of the day, often the home page, gains too |
| 2 | Can the user empty the cache? | Yes | The copies show which sites were visited |
| 3 | Do back and forward use an old copy without asking the site? | Yes, as in the table above | It is quick and expected; reload is there for the current version |

## Not part of this

- Where copies are stored, and the size of the limit. That is for the AADR.
- Keeping finished pages, already parsed and laid out, so that going back is instant. It is a different thing to keep, and can follow later.

## Implementations

| Implementation | Status | Described in |
|---|---|---|
| Copies kept as files, with an index in SQLite, in a small library | in use; asking the site about old copies, the size limit and emptying are still to come | [cache_storage.md](../../application/cache_storage/cache_storage.md) |

---

(c) 2026 by dbj@dbj.org | MIT license
