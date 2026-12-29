
<h1 style="font-size:64px;">W.I.P.</h1>
<br/>

# Speculator

DBJs "browser from scratch". Contrary to what you might think, the Latin word *speculator* means "scout" — one who observes and reports back. 

Speculator Browser was in parts continuing from project [Santra](https://github.com/7777Satish/Santra). Which I stumbled upon by accident.

## Why Speculator

Reasons behind not using "[lexbor](https://github.com/lexbor/lexbor)" are perhaps `speculator`s
 good and succinct reasoning description. It stays small, self confident, well maintained, usefull attempt to be an www browser. Not tiresome "real" browser with heavy baggage burdening the innocent user.  

**"Modern" browser is "getting in a way".**

## Why thisApplication  Architecture section?

**Why not just "architecture"? What exactly is "application architecture" is explained here: https://method.dbj.org/taxonomy/index.html**

Application [`architecture/`](architecture/) is where `design` happens before code does: every non-trivial change starts as an "AA decision record" (AADR), not as ad-hoc code edit under `src/`.

 Folder `architecture/feasible/` holds the work, one subfolder per DBJ Taxonomy abstraction level:

1. `concepts/` for a Conceptual Architecture Decision Records (CADR)

2.`logic/` for a Logical Architecture Decision Records (LADR), 

3. `application/` for an Application Architecture Decision Records (AADR) — usually a decision and its reasoning, a diagram, and a status (`tbd`/`doing`/`done`, defined in [`dbj_statuses.md`](architecture/dbj_statuses.md)). Status `done` means code changes can start.

`architecture/legacy/` holds point-in-time snapshots of the system as a whole, kept as the record of where it stood before a change.

## Licenses

(c) 2026 by [dbj@dbj.org](https://dbj.org/) & [Claude](https://claude.ai/) as apprentice| [MIT license](LICENSE) | The bundled [Poppins](https://www.1001fonts.com/poppins-font.html) and [Montserrat](https://www.1001fonts.com/montserrat-font.html) fonts use the SIL Open Font License. The bundled [Ubuntu](https://design.ubuntu.com/font) font uses the [Ubuntu Font Licence](assets/Ubuntu/LICENCE.txt).
