#ifndef TYPES_H
#define TYPES_H

#include <string>
#include <set>
#include <vector>
#include <map>

/**
 * @file Types.h
 * @brief Core data structures for the compiler register allocation tool.
 *
 * Pipeline:
 *   input file → LiveRange → Web → InterferenceGraph → AllocResult
 */

// ─────────────────────────────────────────────
// Live Range
// ─────────────────────────────────────────────

/**
 * @brief One live range for a variable, as parsed from the input file.
 *
 * A live range is a set of program lines over which a variable's value
 * is needed. Lines carrying a '+' marker are definitions (LHS writes);
 * lines carrying a '-' marker are uses (RHS reads, typically last-use).
 *
 * Multiple def or use markers may appear in a single input line — this
 * happens whenever a variable has several defs or several possible
 * last-uses (e.g. control-flow joins). A segment with no markers at all
 * is a continuation that connects to other segments of the same variable
 * via shared program lines.
 *
 * Example input lines:
 *   i: 9+,10,11,12-          → lines={9,10,11,12} defs={9}    uses={12}
 *   i: 1+,2,3,4,5,6-,9-,12-  → lines={1..6,9,12}  defs={1}    uses={6,9,12}
 *   x: 7,8                   → lines={7,8}        defs={}     uses={}     (continuation)
 *   res: 9+-                 → lines={9}          defs={9}    uses={9}
 */
struct LiveRange {
    std::string varName;       ///< Variable name (e.g. "i", "sum", "t0")
    std::set<int> lines;       ///< All program lines where this range is alive
    std::set<int> defLines;    ///< Lines marked with '+' (definitions)
    std::set<int> useLines;    ///< Lines marked with '-' (uses)
};

// ─────────────────────────────────────────────
// Web
// ─────────────────────────────────────────────

/**
 * @brief A web is the union of one or more live ranges of the same variable
 *        that overlap at any program point.
 *
 * Webs are the fundamental unit of register allocation — each web maps
 * to exactly one register (or memory if spilled). Two live ranges of the
 * same variable are merged into the same web if their line sets intersect.
 *
 * A web that is never merged stays as a single live range.
 */
struct Web {
    int id;                          ///< Unique web ID (0-indexed, used as graph node)
    std::string varName;             ///< Variable this web belongs to
    std::set<int> lines;             ///< Union of all constituent live range lines
    std::set<int> defLines;          ///< Union of all constituent ranges' '+' lines
    std::set<int> useLines;          ///< Union of all constituent ranges' '-' lines
    std::vector<LiveRange> ranges;   ///< Original constituent live ranges (for output formatting)

    /**
     * @brief Returns true if this web is alive at the given program line.
     */
    bool aliveAt(int line) const {
        return lines.count(line) > 0;
    }

    /**
     * @brief Returns true if this web interferes with another web.
     *
     * Two webs interfere if they are co-alive at any program point,
     * with one exception (spec section 2.5): at a shared line L, if one
     * web has a def at L AND the other has a use at L, they do NOT
     * interfere — the use frees the register before the def needs it.
     *
     * Crucially, this check uses *all* def and use points across every
     * constituent range, not just the boundaries of the merged web.
     */
    bool interferesWith(const Web& other) const {
        for (int line : lines) {
            if (!other.lines.count(line)) continue;
            // Def-use exception: this defines AND other uses at this line.
            if (defLines.count(line) && other.useLines.count(line)) continue;
            // Symmetric.
            if (other.defLines.count(line) && useLines.count(line)) continue;
            return true;
        }
        return false;
    }
};

// ─────────────────────────────────────────────
// Config (parsed from registers file)
// ─────────────────────────────────────────────

/**
 * @brief Algorithm variants supported by the allocator.
 */
enum class AlgorithmType {
    BASIC,     ///< Basic greedy coloring, no fallback
    SPILLING,  ///< Greedy coloring with web spilling (up to K webs)
    SPLITTING, ///< Greedy coloring with web splitting (up to K webs)
    FREE       ///< Custom algorithm (DSatur-based)
};

/**
 * @brief Configuration parsed from the registers input file.
 *
 * Example registers file:
 * @code
 * registers: 3
 * algorithm: spilling, 2
 * @endcode
 */
struct Config {
    int numRegisters = 0;              ///< Number of physical registers available (N)
    AlgorithmType algorithm = AlgorithmType::BASIC;
    int algorithmParam = 0;            ///< K parameter for spilling/splitting (0 if unused)
};

// ─────────────────────────────────────────────
// Allocation Result
// ─────────────────────────────────────────────

/**
 * @brief The result of register allocation for a single web.
 */
struct WebAlloc {
    int webId;          ///< Which web this result is for
    bool spilled;       ///< True if this web was spilled to memory (gets "M")
    int reg;            ///< Register index assigned (0-based: 0=r0, 1=r1, ...). -1 if spilled.
};

/**
 * @brief Full allocation result for all webs.
 */
struct AllocResult {
    std::vector<WebAlloc> allocs;  ///< One entry per web
    int registersUsed;             ///< Actual number of distinct registers used
    bool feasible;                 ///< False if allocation was impossible (all spilled)
};

#endif // TYPES_H