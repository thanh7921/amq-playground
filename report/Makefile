TEXFILE = report.tex
AUXDIR  = artifact

.PHONY: all clean

all:
	latexmk -pdflua -shell-escape -auxdir=$(AUXDIR) $(TEXFILE)

clean:
	latexmk -pdflua -shell-escape -auxdir=$(AUXDIR) -c $(TEXFILE)
	rm -rf $(AUXDIR)
