---
version: 0.1
author: dbj@dbj.org
description: Conceptual Architecture Decision Record (CADR)
statuses:
# tbd == To Be Decided
  - tbd
  - doing
  - done
# "not started", or "skip it for now"
  - none
# This CADR
status: done
uid: 2026-12-30-top-level-browser-structures
---

Caveat Emptor: by done in here we mean: the concept is decided and presented. Various LADRs and AADRs are, and will be, how this concept becomes alive.

# Top level browser structures

- [Top level browser structures](#top-level-browser-structures)
  - [What is described, and decided](#what-is-described-and-decided)
  - [Conceptual Architecture](#conceptual-architecture)

## What is described, and decided

Primary purpose of this page is common vocabulary which is essential.

## Conceptual BrowserArchitecture

**The term "Conceptual Architecture" is defined in [DBJ Taxonomy](https://method.dbj.org/taxonomy/taxonomy_explained.html).**

1. Browser contains list of Tabs
   1. Each Tab contains one Page. Tab is also physical element of the Browser GUI
      1. Physical page is GUI rectangular area, with dimensions.
      2. Page View is visible part of the Logical Page projected on the Physical Page paer visible on Screen. 
   2. Physical Page contains hierarchical structure of "dom nodes" called DOM 
         1. HTML is derivative on an XML, it contains Entities. Visible and invisible.
            1. DOM is "in memory" presentation of an HTML text.
            2. DOM is result of "html parsing" after html text was fetched from remote origin , over a network.
        1. Layout is a hierarchycal in memory structure projecting DOM into the physical Page space
        2. Layout contains geometry of visible DOM entities to be drawn on the physical Page on screen.
        3. Each visible html entity is drawn on a page inside invisible bounded box.
           1. Bounded box has position and dimensions relative to the physical Page. 
        4. Layout changes dynamicaly because its Page host geometry can change due to browser end user actions.
        
![alt text](browser.png)
---
&copy; 2026 by dbj@dbj.org  
