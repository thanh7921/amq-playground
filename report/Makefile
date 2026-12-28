REPORT  = report.tex
SLIDE   = slide.tex
AUXDIR  = artifact
LATEXMK = latexmk -pdflua -shell-escape -auxdir=$(AUXDIR)

.PHONY: all report slide clean

all: report

report:
	$(LATEXMK) $(REPORT)

slide:
	$(LATEXMK) $(SLIDE)

clean:
ifneq ($(wildcard $(REPORT) $(SLIDE)),)
	$(LATEXMK) -c $(wildcard $(REPORT) $(SLIDE))
endif
	rm -rf $(AUXDIR)
