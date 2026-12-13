#pragma once
#include <algorithm>
#include <cstddef>
#include <span>

#include <diagnostics/assert.hpp>
#include <search/core/search_constants.hpp>
#include <system/platform.hpp>

// The positions a search can repeat: the game's before its root and its own line since. One per search thread for one go.
struct RepetitionHistory {
    // The line is the root, pushed at ply 1, and one position per move or null move made, each pushed by a node that
    // searches its child a ply deeper. So a node at ply p finds p positions here, and none makes a move from ply
    // c_maxSearchDepth - 1 on, where alphaBeta stops at its gate. Quiescence makes moves but pushes nothing, the
    // singular and the null move verification searches run at their node's own ply. That leaves the last entry spare.
    static constexpr size_t c_capacity = c_maxSearchDepth;

private:
    // the game's earlier positions, read only & shared by every thread of a search.
    std::span<const u64> gameHashes;
    // this thread's root and the line searched to here, the first recentCount entries. A fixed array, pushed and popped
    // at every node; the rest is left uninitialised so a thread's context stays cheap to construct.
    u64 recentHashes[c_capacity];
    size_t recentCount = 0;

public:
    void setGameHashes(std::span<const u64> hashes) {
        gameHashes = hashes;
    }

    void push(u64 hash) {
        ASSERT_MSG(recentCount < c_capacity, "the searched line is longer than the search's ply limit allows.");
        recentHashes[recentCount++] = hash;
    }
    void pop() {
        if (recentCount > 0) {
            --recentCount;
        }
    }

    // Threefold repetition of the last pushed position, hashKey. A capture or pawn move can't be undone, so only the
    // positions since the last one (halfmoveClock half moves back) can repeat it, and of those only the ones with the
    // same side to move, every second one.
    bool isRepetition(u64 hashKey, u16 halfmoveClock) const {
        ASSERT_MSG(recentCount > 0 && recentHashes[recentCount - 1] == hashKey,
                   "the position checked has to be the last pushed.");
        const size_t lineLast = recentCount - 1;
        const size_t gameCount = gameHashes.size();
        const size_t window = std::min<size_t>(halfmoveClock, gameCount + lineLast);

        int occurrences = 1;  // the position itself
        size_t back = 2;
        for (; back <= std::min(window, lineLast); back += 2) {
            if (recentHashes[lineLast - back] == hashKey && ++occurrences >= 3)
                return true;
        }
        // only when the fifty move counter reaches past the root.
        for (; back <= window; back += 2) {
            if (gameHashes[gameCount + lineLast - back] == hashKey && ++occurrences >= 3)
                return true;
        }
        return false;
    }
};
