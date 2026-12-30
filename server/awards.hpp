#pragma once
#include <initializer_list>

namespace sa {
// Bit positions follow SA2GFxHUD_KillEvent.PlayKillEventFinal. Wall Shot
// belongs to the description but has no PlayIndex in the supplied movie.
struct KillAwards {
    enum Index {
        None, Head, Knife, Double, Multi, Ultra, Great, Fantastic, Unbelievable,
        Crazy, GodSend, Laugh, First, Revenge, FlashZoom, ComeBack
    };
    static constexpr unsigned wall = 1;
    static constexpr unsigned bit(Index index) { return index == None ? 0 : 1u << index; }
    static Index choose(unsigned flags) {
        for (Index index : {First, Laugh, GodSend, Crazy, Unbelievable, Fantastic, Great, Ultra,
                            Multi, Double, Revenge, FlashZoom, ComeBack, Knife, Head})
            if (flags & bit(index))
                return index;
        return None;
    }
    static Index combo(int count, bool alternate) {
        if (count >= 8)
            return Laugh;
        if (count == 7)
            return alternate ? Crazy : GodSend;
        if (count == 6)
            return alternate ? Fantastic : Unbelievable;
        return count >= 2 ? Index(count + 1) : None;
    }
    int count = 0, last = 0, deaths = 0, revenge = -1;
    void died() {
        ++deaths;
        count = 0;
        revenge = -1;
    }
    unsigned score(int tick, int victim, bool first, bool head, bool knife, bool through, bool alternate) {
        count = tick - last < 180 ? count + 1 : 1;
        last = tick;
        unsigned flags = bit(combo(count, alternate));
        if (first)
            flags |= bit(First);
        if (revenge == victim) {
            flags |= bit(Revenge);
            revenge = -1;
        }
        if (through)
            flags |= wall;
        if (head)
            flags |= bit(Head) | (knife ? bit(Knife) : 0);
        if (deaths >= 3)
            flags |= bit(ComeBack);
        deaths = 0;
        return flags;
    }
};
} // namespace sa
