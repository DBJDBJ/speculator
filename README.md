
<h1 style="font-size:64px;">W.I.P.</h1>
<br/>

# Speculator

DBJ "browser from scratch" experiment. Contrary to what you might think, the Latin *speculator* means "scout" — one who observes and reports back. 

Speculator Browser is continuing on from **[Santra](https://github.com/7777Satish/Santra)**. 

## Architecture

[`architecture/`](architecture/) is where design happens before code does: every non-trivial change starts as an Architecture Decision Record there, not as an edit to `src/`. `architecture/feasible/` holds the active ones — a decision and its reasoning, a diagram, and a status (`tbd`/`doing`/`done`, per [`dbj_statuses.md`](architecture/dbj_statuses.md)) tracked to done before the code changes. [`to_dom_direct/the_plan.md`](architecture/feasible/to_dom_direct/the_plan.md) is a recent example: a staged, row-by-row rollout plan for one such decision. `architecture/legacy/` holds point-in-time snapshots of the system as a whole, kept as the record of where it stood before a change that large, not updated afterward.

## License

(c) 2026 by [dbj@dbj.org](https://dbj.org/) & [Claude](https://claude.ai/) as apprentice| [MIT license](LICENSE) | The bundled [Poppins](https://www.1001fonts.com/poppins-font.html) and [Montserrat](https://www.1001fonts.com/montserrat-font.html) fonts use the SIL Open Font License.
