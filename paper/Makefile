# OSDI 2027 submission build. Do not add geometry/vspace hacks here.
#
# Usage (from this directory):
#   make          # build main.pdf (latexmk + bibtex, reruns as needed)
#   make pages    # build and print page count
#   make clean    # remove auxiliary files and main.pdf
#
LATEX := latexmk
FLAGS := -pdf -interaction=nonstopmode -halt-on-error
MAIN  := main.tex
SUPP  := supplementary.tex

.PHONY: all clean pages help rebuild figures supplementary

.DEFAULT_GOAL := all

all:
	$(LATEX) $(FLAGS) $(MAIN)

rebuild:
	$(LATEX) $(FLAGS) -g $(MAIN)

# Render from frozen aggregate CSVs only; this never launches experiments.
figures:
	OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 MKL_NUM_THREADS=1 python3 tools/plot_candidate.py
	OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 MKL_NUM_THREADS=1 python3 tools/plot_load.py
	OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1 MKL_NUM_THREADS=1 python3 tools/plot_t2i1m_evidence.py

pages: all
	@pdfinfo main.pdf 2>/dev/null | awk '/Pages:/ {print}'
	@echo "Body must be <= 12 pages including all figures/tables; only references may follow (visual check)."

# Stand-alone supplementary material; two passes for internal references.
supplementary:
	pdflatex -interaction=nonstopmode $(SUPP)
	pdflatex -interaction=nonstopmode $(SUPP)

clean:
	$(LATEX) -C $(MAIN)
	rm -f supplementary.pdf supplementary.aux supplementary.log supplementary.out

help:
	@echo "Targets:"
	@echo "  make            Build paper/main.pdf (skip if up-to-date)"
	@echo "  make rebuild    Force full recompile"
	@echo "  make figures    Regenerate manuscript plots from bundled CSVs"
	@echo "  make supplementary  Build stand-alone supplementary.pdf (two passes)"
	@echo "  make pages      Build and show page count"
	@echo "  make clean      Remove build artifacts"
	@echo "  make help       Show this message"
