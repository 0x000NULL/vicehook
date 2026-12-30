// How long the picture stood still, from the times of the Present calls (vhtest's radiotime part; selftest checks it offline)
#pragma once
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

// AT: the time of each Present in ms, oldest first. FROM and TO: the start and end of the call that may hold the game up.
// The normal gap is the middle one of the gaps between two Presents that both came before FROM. The picture froze when a
// gap that touches the call, or begins within 100 ms after it (the picture is a frame or two behind the script), is over
// three normal gaps and over 50 ms, and over twice the longest gap before the call. One that is over the first two only
// can't be told from the stutter there was already: not measured. Nor is one over the first two that begins later, up to
// 1 s after the call: it can't be told if the call did that.
struct PresentGaps {
    enum Verdict { NotMeasured, NoFreeze, Froze } verdict = NotMeasured;
    double normal = 0, longestBefore = 0, during = 0, lead = 0, tail = 0, after = 0;  // ms; lead, tail: the parts of DURING before and after the call; after: gaps that began later, to 1 s after the call
    int before = 0;                                               // gaps before the call
    std::string says;
};
// Whether the picture is calm enough to time a call now: over the last 3 s of Presents, and 40 gaps at least, no gap over one
// and a half normal ones (or 40 ms, one missed frame at 60 a second). At a normal gap of 27 ms or more, twice the longest gap
// before the call is then no more than three normal ones, so presentGaps can't say the picture stuttered as much before it.
struct PresentCalm {
    bool calm = false;
    int first = 0;  // where those last Presents begin in AT
    double normal = 0, longest = 0;
};
inline PresentCalm presentCalm(const double* at, int n) {
    PresentCalm c;
    c.first = n - 41;
    while (c.first > 0 && at[n - 1] - at[c.first] < 3000) c.first--;
    if (c.first < 0 || at[n - 1] - at[c.first] < 3000) return c.first = 0, c;
    std::vector<double> gaps;
    for (int i = c.first + 1; i < n; i++) gaps.push_back(at[i] - at[i - 1]);
    std::sort(gaps.begin(), gaps.end());
    c.normal = gaps[gaps.size() / 2], c.longest = gaps.back();
    c.calm = c.longest <= std::max(40.0, 1.5 * c.normal);
    return c;
}
inline PresentGaps presentGaps(const std::vector<double>& at, double from, double to) {
    PresentGaps g;
    std::vector<double> calm;
    for (size_t i = 1; i < at.size(); i++) {
        const double a = at[i - 1], b = at[i], gap = b - a;
        if (b <= from) calm.push_back(gap);
        else if (a <= to + 100) {
            if (gap > g.during) g.during = gap, g.lead = std::max(0.0, from - a), g.tail = std::max(0.0, b - to);
        }
        else if (a <= to + 1000) g.after = std::max(g.after, gap);
    }
    g.before = static_cast<int>(calm.size());
    if (!calm.empty()) {
        std::sort(calm.begin(), calm.end());
        g.normal = calm[calm.size() / 2], g.longestBefore = calm.back();
    }
    const double limit = std::max(50.0, 3 * g.normal);
    char b[520];
    if (g.before < 20) snprintf(b, sizeof(b), "not measured: only %d gaps between Presents before the call", g.before);
    else if (at.back() < to + 1000) snprintf(b, sizeof(b), "not measured: no Present came 1 s or more after the call");
    else if (g.during > limit && g.during <= 2 * g.longestBefore) snprintf(b, sizeof(b), "not measured: the picture stuttered as much before the call");
    else if (g.during > limit) g.verdict = PresentGaps::Froze, snprintf(b, sizeof(b), "the picture froze for %.1f ms", g.during);
    else if (g.after > limit) snprintf(b, sizeof(b), "not measured: the picture stood still for %.1f ms later in the second after the call, over the %.1f ms allowed", g.after, limit);
    else g.verdict = PresentGaps::NoFreeze, snprintf(b, sizeof(b), "no gap over %.1f ms", limit);
    g.says = b;
    snprintf(b, sizeof(b), "; the call took %.1f ms; longest gap between two Presents %.1f ms during it (%.1f ms before the call began, %.1f ms after it ended), %.1f ms later in the second after it; before it %.1f ms normally, %.1f ms at most, over %d gaps; a freeze is over %.1f ms",
             to - from, g.during, g.lead, g.tail, g.after, g.normal, g.longestBefore, g.before, std::max(limit, 2 * g.longestBefore));
    g.says += b;
    return g;
}
