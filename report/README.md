# How to build the things

LaTeX source for the report and presentation slides (**Internship 1**).

## Prerequisites

- **GNU Make**
- **TeX Live** (with `lualatex`, `latexmk`, `bibtex`, and standard packages including `svg`, `beamer`, `metropolis`, `siunitx`, `cleveref`, `appendixnumberbeamer`)
  - Note: `latexmk` uses `-auxdir=artifact`, which requires a recent version of `latexmk`.
- **Inkscape** available on `PATH` (required by the `svg` package to convert diagrams under `graphics/`)

## Building

All builds run `latexmk -pdflua -shell-escape -auxdir=artifact`, placing intermediate files in `artifact/` and outputs in the project root.

| Command | Action |
| :--- | :--- |
| `make` or `make report` | Build `report.pdf` from `report.tex` |
| `make slide` | Build `slide.pdf` from `slide.tex` |
| `make clean` | Clean auxiliary files and remove `artifact/` (keeps compiled PDFs and `svg-inkscape/` cache) |

Example:

```bash
make report
make slide
make clean
```

To build without `make`:

```bash
latexmk -pdflua -shell-escape -auxdir=artifact report.tex
latexmk -pdflua -shell-escape -auxdir=artifact slide.tex
```

To also remove the compiled PDFs and cached SVG conversions:

```bash
make clean
rm -rf report.pdf slide.pdf svg-inkscape
```

## Project Layout

```text
.
├── Makefile
├── report.tex          # Report entry point (uses hcmut-report, codespace)
├── slide.tex           # Presentation slides (Beamer + metropolis)
├── chapters/           # Report sections (00_abstract .. 04_conclusion_future_direction)
├── graphics/           # SVG diagrams and PDF/PNG benchmark plots (copy from the generated graphic of the root directory)
├── refs/refs.bib       # Bibliography (IEEEtranN)
├── artifact/           # Generated auxiliary files (gitignored)
└── svg-inkscape/       # Generated Inkscape PDF cache (gitignored)
```
