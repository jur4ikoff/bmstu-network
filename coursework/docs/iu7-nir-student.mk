
.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

LATEXMK ?= latexmk
LATEXFLAGS ?= -pdf -interaction=nonstopmode -halt-on-error -file-line-error
GS ?= gs

NIR_MAKEFILE := $(lastword $(MAKEFILE_LIST))
NIR_DIR := $(dir $(abspath $(NIR_MAKEFILE)))
BUILD_DIR := $(NIR_DIR).build
RELEASE_DIR := $(NIR_DIR)release
REPORT_DIR := $(NIR_DIR)report

REPORT_SOURCES := $(wildcard $(REPORT_DIR)/*.tex $(REPORT_DIR)/*.bib $(REPORT_DIR)/*.bst $(REPORT_DIR)/img/*)
REPORT_LISTING_SOURCES := $(NIR_DIR)../src/server/http_server.cpp \
	$(NIR_DIR)../src/server/worker.cpp $(NIR_DIR)../src/http/http_handler.cpp

.PHONY: all report clean
all: report

report: $(RELEASE_DIR)/report.pdf

$(RELEASE_DIR)/report.pdf: $(REPORT_SOURCES) $(REPORT_LISTING_SOURCES) $(NIR_MAKEFILE)
	mkdir -p "$(BUILD_DIR)/release" "$(RELEASE_DIR)"
	cd "$(REPORT_DIR)" && TEXMFVAR="$(BUILD_DIR)/texmf-var" \
		$(LATEXMK) $(LATEXFLAGS) -outdir="$(BUILD_DIR)" report.tex

	$(GS) -q -dBATCH -dNOPAUSE -sDEVICE=pdfwrite -dCompatibilityLevel=1.4 \
		-dPreserveAnnots=true -dDetectDuplicateImages=true -dMaxInlineImageSize=0 \
		-dAutoFilterColorImages=false -dColorImageFilter=/FlateEncode \
		-dAutoFilterGrayImages=false -dGrayImageFilter=/FlateEncode \
		-dDownsampleColorImages=false -dDownsampleGrayImages=false -dDownsampleMonoImages=false \
		-sOutputFile="$(BUILD_DIR)/release/report.pdf" "$(BUILD_DIR)/report.pdf"

	@original="$(BUILD_DIR)/report.pdf"; compressed="$(BUILD_DIR)/release/report.pdf"; \
		test -s "$$compressed" || exit 1; \
		original_size=$$(wc -c < "$$original"); compressed_size=$$(wc -c < "$$compressed"); \
		if [ "$$((compressed_size * 100))" -lt "$$((original_size * 90))" ]; then \
			cp "$$compressed" "$@"; \
		else \
			cp "$$original" "$@"; \
		fi

clean:
	rm -rf "$(BUILD_DIR)"
	rm -f "$(RELEASE_DIR)/report.pdf"
