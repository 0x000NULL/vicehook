// How long the picture stood still, from the times of the Present calls (vhtest's radiorow part; selftest checks it offline)
#pragma once
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

// AT: the time of each Present in ms, oldest first. FROM and TO: the start and end of the call that may hold the game up.
// The normal gap is the middle one of the gaps between two Presents that both came before FROM. The picture froze when a
// gap that touches the call, or begins within 100 ms after it (the picture is a frame or two behind the script), is over three normal gaps and over 50 ms, and over twice the longest gap before the call. One
// that is over the first two only can't be told from the stutter there was already: not measured.
struct PresentGaps {
    enum Verdict { NotMeasured, NoFreeze, Froze } verdict = NotMeasured;
    double normal = 0, longestBefore = 0, during = 0, after = 0;  // ms; after: gaps that began later, to 1 s after the call
    int before = 0;                                               // gaps before the call
    std::string says;
};
inline PresentGaps presentGaps(const std::vector<double>& at, double from, double to) {
    PresentGaps g;
    std::vector<double> calm;
    for (size_t i = 1; i < at.size(); i++) {
        const double a = at[i - 1], b = at[i], gap = b - a;
        if (b <= from) calm.push_back(gap);
        else if (a <= to + 100) g.during = std::max(g.during, gap);
        else if (a <= to + 1000) g.after = std::max(g.after, gap);
    }
    g.before = static_cast<int>(calm.size());
    if (!calm.empty()) {
        std::sort(calm.begin(), calm.end());
        g.normal = calm[calm.size() / 2], g.longestBefore = calm.back();
    }
    const double limit = std::max(50.0, 3 * g.normal);
    char b[420];
    if (g.before < 20) snprintf(b, sizeof(b), "not measured: only %d gaps between Presents before the add", g.before);
    else if (at.back() < to + 1000) snprintf(b, sizeof(b), "not measured: no Present came 1 s or more after the add");
    else if (g.during > limit && g.during <= 2 * g.longestBefore) snprintf(b, sizeof(b), "not measured: the picture stuttered as much before the add");
    else if (g.during > limit) g.verdict = PresentGaps::Froze, snprintf(b, sizeof(b), "the picture froze for %.1f ms", g.during);
    else g.verdict = PresentGaps::NoFreeze, snprintf(b, sizeof(b), "no freeze over %.1f ms", limit);
    g.says = b;
    snprintf(b, sizeof(b), "; the add took %.1f ms; longest gap between two Presents %.1f ms during it, %.1f ms later in the second after it; before it %.1f ms normally, %.1f ms at most, over %d gaps; a freeze is over %.1f ms",
             to - from, g.during, g.after, g.normal, g.longestBefore, g.before, std::max(limit, 2 * g.longestBefore));
    g.says += b;
    return g;
}
