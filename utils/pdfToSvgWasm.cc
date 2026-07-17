#include "config.h"

#include <cstdio>
#include <memory>
#include <optional>

#include "goo/GooString.h"
#include "poppler/CairoOutputDev.h"
#include "poppler/GlobalParams.h"
#include "poppler/PDFDoc.h"
#include "poppler/PDFDocFactory.h"

#include <cairo.h>
#include <cairo-svg.h>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#define WASM_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define WASM_EXPORT
#endif

namespace {

constexpr const char *INPUT_PATH = "/input.pdf";
constexpr const char *OUTPUT_PATH = "/input.svg";

int convertFirstPageToSvg(
    const char *inputPath,
    const char *outputPath
) {
    // Modern Poppler owns globalParams through std::unique_ptr.
    if (!globalParams) {
        globalParams = std::make_unique<GlobalParams>();
    }

    const GooString inputFile(inputPath);

    std::unique_ptr<PDFDoc> document =
        PDFDocFactory().createPDFDoc(
            inputFile,
            std::nullopt,
            std::nullopt
        );

    if (!document) {
        std::fprintf(
            stderr,
            "Failed to create PDF document\n"
        );
        return 1;
    }

    if (!document->isOk()) {
        std::fprintf(
            stderr,
            "Failed to open PDF: %s\n",
            inputPath
        );
        return 2;
    }

    if (document->getNumPages() < 1) {
        std::fprintf(
            stderr,
            "PDF contains no pages\n"
        );
        return 3;
    }

    constexpr int pageNumber = 1;

    // Match pdftocairo's normal SVG behavior by using CropBox.
    const double width =
        document->getPageCropWidth(pageNumber);

    const double height =
        document->getPageCropHeight(pageNumber);

    if (width <= 0.0 || height <= 0.0) {
        std::fprintf(
            stderr,
            "Invalid page size: %.2f x %.2f\n",
            width,
            height
        );
        return 4;
    }

    cairo_surface_t *surface =
        cairo_svg_surface_create(
            outputPath,
            width,
            height
        );

    if (!surface) {
        std::fprintf(
            stderr,
            "Failed to allocate Cairo SVG surface\n"
        );
        return 5;
    }

    cairo_status_t surfaceStatus =
        cairo_surface_status(surface);

    if (surfaceStatus != CAIRO_STATUS_SUCCESS) {
        std::fprintf(
            stderr,
            "Failed to create SVG surface: %s\n",
            cairo_status_to_string(surfaceStatus)
        );

        cairo_surface_destroy(surface);
        return 5;
    }

    cairo_svg_surface_restrict_to_version(
        surface,
        CAIRO_SVG_VERSION_1_2
    );

    cairo_t *context = cairo_create(surface);

    if (!context) {
        std::fprintf(
            stderr,
            "Failed to allocate Cairo context\n"
        );

        cairo_surface_destroy(surface);
        return 6;
    }

    const cairo_status_t initialContextStatus =
        cairo_status(context);

    if (initialContextStatus != CAIRO_STATUS_SUCCESS) {
        std::fprintf(
            stderr,
            "Failed to create Cairo context: %s\n",
            cairo_status_to_string(initialContextStatus)
        );

        cairo_destroy(context);
        cairo_surface_destroy(surface);
        return 6;
    }

    CairoOutputDev outputDevice;

    outputDevice.startDoc(document.get());
    outputDevice.setCairo(context);
    outputDevice.setPrinting(true);

    /*
     * Render at 72 DPI:
     * one PDF point becomes one SVG user unit.
     *
     * useMediaBox = false means use the CropBox.
     */
    document->displayPageSlice(
        &outputDevice,
        pageNumber,
        72.0,
        72.0,
        0,      // rotation
        false,  // useMediaBox
        false,  // crop
        true,   // printing
        -1,
        -1,
        -1,
        -1
    );

    /*
     * CairoOutputDev takes a reference to the Cairo context.
     * Clear it before destroying our reference.
     */
    outputDevice.setCairo(nullptr);

    const cairo_status_t renderStatus =
        cairo_status(context);

    cairo_destroy(context);

    // Force Cairo to write all SVG content to /input.svg.
    cairo_surface_finish(surface);

    surfaceStatus = cairo_surface_status(surface);

    cairo_surface_destroy(surface);

    if (renderStatus != CAIRO_STATUS_SUCCESS) {
        std::fprintf(
            stderr,
            "Cairo rendering failed: %s\n",
            cairo_status_to_string(renderStatus)
        );
        return 7;
    }

    if (surfaceStatus != CAIRO_STATUS_SUCCESS) {
        std::fprintf(
            stderr,
            "SVG output failed: %s\n",
            cairo_status_to_string(surfaceStatus)
        );
        return 8;
    }

    return 0;
}

} // namespace

extern "C" {

WASM_EXPORT
int convertPdfToSvg() {
    return convertFirstPageToSvg(
        INPUT_PATH,
        OUTPUT_PATH
    );
}

}