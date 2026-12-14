.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

LATEXMK ?= latexmk
LATEXFLAGS ?= -pdf -interaction=nonstopmode -halt-on-error -file-line-error
GS ?= gs

NIR_MAKEFILE := $(lastword $(MAKEFILE_LIST))
NIR_DIR := $(dir $(NIR_MAKEFILE))
BUILD_DIR := $(NIR_DIR).build
RELEASE_DIR := $(NIR_DIR)release
REPORT_DIR := $(NIR_DIR)report
SLIDES_DIR := $(NIR_DIR)slides

REPORT_SOURCES := $(NIR_DIR)assignment_draft.pdf $(wildcard $(REPORT_DIR)/*.tex $(REPORT_DIR)/*.bib $(REPORT_DIR)/*.bst $(REPORT_DIR)/img/*)
SLIDES_SOURCES := $(wildcard $(SLIDES_DIR)/*.tex $(SLIDES_DIR)/img/*.png $(SLIDES_DIR)/img/*.pdf)

.PHONY: all report slides clean
all: report slides

report: $(RELEASE_DIR)/report.pdf
slides: $(RELEASE_DIR)/slides.pdf

$(RELEASE_DIR)/report.pdf: $(REPORT_SOURCES)
$(RELEASE_DIR)/slides.pdf: $(SLIDES_SOURCES)

$(RELEASE_DIR)/report.pdf $(RELEASE_DIR)/slides.pdf: $(RELEASE_DIR)/%.pdf: $(NIR_MAKEFILE)
	mkdir -p "$(BUILD_DIR)/$*/release" "$(@D)"
	cd "$(NIR_DIR)$*" && TEXMFVAR="$(abspath $(BUILD_DIR)/$*/texmf-var)" \
		$(LATEXMK) $(LATEXFLAGS) -outdir=../.build/$* "$*.tex"
	$(GS) -q -dBATCH -dNOPAUSE -sDEVICE=pdfwrite -dCompatibilityLevel=1.4 \
		-dPreserveAnnots=true -dDetectDuplicateImages=true -dMaxInlineImageSize=0 \
		-dAutoFilterColorImages=false -dColorImageFilter=/FlateEncode \
		-dAutoFilterGrayImages=false -dGrayImageFilter=/FlateEncode \
		-dDownsampleColorImages=false -dDownsampleGrayImages=false -dDownsampleMonoImages=false \
		-sOutputFile="$(BUILD_DIR)/$*/release/$*.pdf" "$(BUILD_DIR)/$*/$*.pdf"
	@original="$(BUILD_DIR)/$*/$*.pdf"; compressed="$(BUILD_DIR)/$*/release/$*.pdf"; \
		test -s "$$compressed" || exit 1; \
		original_size=$$(wc -c < "$$original"); compressed_size=$$(wc -c < "$$compressed"); \
		if [ "$$((compressed_size * 100))" -lt "$$((original_size * 90))" ]; then \
			cp "$$compressed" "$@"; \
		else \
			cp "$$original" "$@"; \
		fi

clean:
	rm -rf "$(BUILD_DIR)"
	rm -f "$(RELEASE_DIR)/report.pdf" "$(RELEASE_DIR)/slides.pdf"
