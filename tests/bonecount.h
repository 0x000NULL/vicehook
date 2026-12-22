// Counts free bone slots of ViceHook (src/bonetable.h): it sets a turn of 0, 0, 0 on up to 64 bones, counts the ones that were taken and
// gives each of those back. A turn of 0, 0, 0 takes a slot and moves nothing. The game part "luakept" (tests/vhtest.cpp) and the offline
// test (tests/bonetest.cpp) both run this code. Limit: it can't see a turn left on one of its own bones, since that turn shares the slot. So the
// bone under test must not be in the list. The table has more slots than one ped has bones, so the caller first takes kFill of them on other
// peds and keeps them. Then 64 are left.
#pragma once
#include "../src/bonetable.h"

#include <vector>

namespace bonecount {

constexpr int kSlots = 64;                  // what the counter counts up to
constexpr int kFill = kMaxBones - kSlots;  // the slots the caller takes first

// Bones of the male story skeleton. Never put tag 0 here (SKEL_ROOT): clearing it clears every bone of the ped. The forearm the test
// itself turns (53675, 0xD1AB) is not here either. There are more than 64, so a bone the ped lacks is passed over.
constexpr int kTags[] = {
    21030, 45369, 55120, 30226, 8622, 41403, 41404, 41405, 41324, 41325, 41326, 41308, 41309, 41310, 41356, 41357, 41358,  // head, left side
    41340, 41341, 41342, 45454, 34606, 59777, 65478, 53081, 11440, 11456, 37873,
    14283, 14284, 14285, 56200,  // neck, pelvis
    37177, 43312, 54802, 20430, 16827, 16828, 16829, 16748, 16749, 16750, 16732, 16733, 16734, 16780, 16781, 16782,  // right side
    16764, 16765, 16766, 33646, 54187, 22798, 59265, 6884, 41273, 18013, 18029, 46065,
    14410, 14411, 14414, 14415, 14416, 11569,  // spine
    13150, 7186, 7187, 7188, 49802, 49803, 49804, 56132, 56133, 56134,  // helper bones: left, then right
    15364, 42610, 42611, 42612, 48266, 48267, 48268, 58692, 58693, 58694};

// The bones among TAGS that took a turn, 64 at most. SET(tag) puts a turn of 0, 0, 0 on and says if it was taken, CLEAR(tag) gives it back.
// Nothing here waits, so no frame is drawn with the turns on.
template <class Tags, class Set, class Clear>
std::vector<int> taken(const Tags& tags, Set set, Clear clear) {
    std::vector<int> worked;
    for (const int tag : tags)
        if (static_cast<int>(worked.size()) < kSlots && set(tag)) worked.push_back(tag);
    for (const int tag : worked) clear(tag);
    return worked;
}

}  // namespace bonecount
