#ifndef VPT_PRESENTATION_H
#define VPT_PRESENTATION_H

#include <string>

// ACG.exe --presentation: renders every image used in the slides and computes the numbers of
// the validation tests and of the transmittance table, all into one folder with RESULTS.md.
struct PresentationOptions
{
    std::string outDir = "presentation_renders";
    double sppScale = 1.0;     // < 1: quick dry run (e.g. 0.0625 to estimate the full run time)
};

int runPresentation(const PresentationOptions& opts);

#endif // VPT_PRESENTATION_H
