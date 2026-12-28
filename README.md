
<h1 style="font-size:64px;">W.I.P.</h1>
<br/>

# Speculator

DBJ "browser from scratch" experiment. Contrary to what you might think, the Latin *speculator* means "scout" — one who observes and reports back. 

Speculator Browser is was continuing on from project [Santra](https://github.com/7777Satish/Santra). Which I stumbled upon by accident. I think very little has left inside. 

## Why?

Reasons behind not using "[lexbor](https://github.com/lexbor/lexbor)" are perhaps `speculator`s good succinct description. It stays small, self confident, well maintained, usefull www browser. Not tiresome "real" browser with heavy baggage burdening the innocent user.  

**"Modern" browser is "getting in a way".**

## Why this huge Application  Architecture section?

**Why not just "architecture"? What exactly is "application architecture" is explained here: https://method.dbj.org/taxonomy/index.html**

Application [`architecture/`](architecture/) is where `design` happens before code does: every non-trivial change starts as a "AA decision record" there (AADR), not as a ad-hoc code edit under `src/`. Folder `architecture/feasible/` holds the active ones, one subfolder per DBJ Taxonomy abstraction level: `concepts/` for a Conceptual Architecture Decision Record (CADR), `logic/` for a Logical Architecture Decision Record (LADR), `application/` for an Application Architecture Decision Record (AADR) — usually a decision and its reasoning, a diagram, and a status (`tbd`/`doing`/`done`, defined in [`dbj_statuses.md`](architecture/dbj_statuses.md)). Status `done` means code changes can start. [`to_dom_direct/the_plan.md`](architecture/feasible/application/to_dom_direct/the_plan.md) is a recent AADR example: a staged, row-by-row rollout complex plan for one such decision. `architecture/legacy/` holds point-in-time snapshots of the system as a whole, kept as the record of where it stood before a change that large.

## Licenses

(c) 2026 by [dbj@dbj.org](https://dbj.org/) & [Claude](https://claude.ai/) as apprentice| [MIT license](LICENSE) | The bundled [Poppins](https://www.1001fonts.com/poppins-font.html) and [Montserrat](https://www.1001fonts.com/montserrat-font.html) fonts use the SIL Open Font License. The bundled [Ubuntu](https://design.ubuntu.com/font) font uses the [Ubuntu Font Licence](assets/Ubuntu/LICENCE.txt).
