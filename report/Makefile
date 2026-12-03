LATEX ?= pdflatex
FLAGS = -interaction=nonstopmode -halt-on-error -file-line-error
SOURCES = report.tex preamble.tex titlepage.tex \
          inc/controller.strace inc/output.txt \
          ../demo.txt ../src/controller.c ../src/controller.h \
          ../src/controller_tree.c ../src/controller_requests.c ../src/controller_process.c \
          ../src/worker.c ../src/protocol.h ../src/transport.c ../src/transport.h \
          ../src/common.c ../src/common.h ../CMakeLists.txt ../CMakePresets.json \
          Makefile Dockerfile

report.pdf: $(SOURCES)
	$(LATEX) $(FLAGS) report.tex
	$(LATEX) $(FLAGS) report.tex

xelatex:
	$(MAKE) -B LATEX=xelatex report.pdf

draft:
	pdflatex -draftmode $(FLAGS) report.tex
	pdflatex -draftmode $(FLAGS) report.tex

clean:
	rm -f report.aux report.log report.out report.lol

.PHONY: xelatex draft clean
