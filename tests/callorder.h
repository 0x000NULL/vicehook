// The rule for the phonecall part of ViceHookTest: the two ways a dialed call may go, written before the run. Header only, so
// tests/selftest.cpp tries it on made-up calls without the game. Include the SDK's main.h first.
//   no call object:  dialing, then ended, not answered. The handle is 0 all the way.
//   a call object:   dialing (the object may come late), talking, then ended after it was answered (heard to the end or hung
//                    up). The handle is not 0 from the first object to the end.
// Every step has the dialed contact and says outgoing. Any other order is wrong.
// Unclear is a run that can't say: a read that failed before the end, or a call the game ended before anyone answered.
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

struct CallStep {
    int answer;  // what phoneCall returned
    VhPhoneCall call;
};

enum class CallOrder { Right, Wrong, StillTalking, Unclear };  // StillTalking: right so far, but the end wasn't seen

// STEPS is each change of the call since the dial, oldest first. WHY says which way it went, or what is wrong.
inline CallOrder judgeCall(const std::vector<CallStep>& steps, uint32_t contact, std::string& why) {
    const auto wrong = [&](size_t step, const char* what) {
        char s[160];
        snprintf(s, sizeof(s), "step %zu of %zu: %s", step + 1, steps.size(), what);
        why = s;
        return CallOrder::Wrong;
    };
    if (steps.empty()) return why = "no step was seen", CallOrder::Wrong;
    bool object = false, talked = false, ended = false, unread = false, stopped = false;
    int state = 0;
    for (size_t i = 0; i < steps.size(); i++) {
        const VhPhoneCall& c = steps[i].call;
        if (steps[i].answer < 0) {
            if (ended) continue;  // the call is over, the part asks for a readable answer after this
            unread = true;
            continue;
        }
        if (c.contact != contact) return wrong(i, "another contact");
        if (c.direction != VH_CALL_OUTGOING) return wrong(i, "not outgoing");
        if (c.state != VH_CALL_DIALING && c.state != VH_CALL_TALKING && c.state != VH_CALL_ENDED) return wrong(i, "neither dialing, talking nor ended");
        if (!i && c.state != VH_CALL_DIALING) return wrong(i, "it didn't begin with dialing");
        if (c.state < state) return wrong(i, "it went back to an earlier state");
        state = c.state;
        if (steps[i].answer != (state == VH_CALL_ENDED ? 0 : 1)) return wrong(i, "the answer doesn't fit the state");
        if (object && !c.handle) return wrong(i, "the handle went back to 0");
        if (ended && !object && c.handle) return wrong(i, "a call object showed up after the end");
        object = object || c.handle != 0;
        if (state == VH_CALL_TALKING) {
            if (!object) return wrong(i, "talking without a call object");
            talked = true;
        }
        if (state != VH_CALL_ENDED) {
            if (c.end) return wrong(i, "it says how it ended before the end");
            continue;
        }
        ended = true;
        if (object && !talked && c.end == VH_CALL_NOT_ANSWERED) {
            stopped = true;
            continue;
        }
        if (object && !talked) return wrong(i, "a call object, but it ended without talking");
        if (object ? c.end != VH_CALL_HEARD && c.end != VH_CALL_HUNG_UP : c.end != VH_CALL_NOT_ANSWERED)
            return wrong(i, object ? "answered, but the end doesn't say so" : "nobody answered, but the end doesn't say so");
    }
    if (unread) return why = "phoneCall couldn't read the call before its end", CallOrder::Unclear;
    if (stopped) return why = "a call object, but the call ended before anyone answered", CallOrder::Unclear;
    if (!ended && talked) return why = "still talking", CallOrder::StillTalking;
    if (!ended) return wrong(steps.size() - 1, "it never ended");
    why = object ? "a call object: dialing, talking, ended after it was answered" : "no call object: dialing, ended, not answered";
    return CallOrder::Right;
}
