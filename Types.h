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
 * is needed. It starts at a definition (write, marked with '+') and ends
 * at a last use (read, marked with '-'). The lines in between are
 * intermediate program points where the value is still live.
 *
 * Example input line:  i: 9+,10,11,12-
 *   varName  = "i"
 *   lines    = {9, 10, 11, 12}
 *   defLine  = 9
 *   useLine  = 12
 *
 * Note: lines are NOT always contiguous — a range like 20+,11,12-
 * is valid (loop back-edge). The set handles this correctly.
 */
struct LiveRange {
    std::string varName;   ///< Variable name (e.g. "i", "sum", "t0")
    std::set<int> lines;   ///< All program lines where this range is alive
    int defLine;           ///< Line where variable is defined (the '+' line)
    int useLine;           ///< Line of last use (the '-' line)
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
    int defLine;                     ///< Earliest definition line across all ranges
    int useLine;                     ///< Latest use line across all ranges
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
     * with the exception: if one starts (def) at line X and the other
     * ends (use) at line X, they do NOT interfere — the register is
     * freed by the use before the def needs it.
     *
     * @param other The other web to check interference with.
     */
    bool interferesWith(const Web& other) const {
        for (int line : lines) {
            if (other.lines.count(line)) {
                // Def-use subtlety: if THIS web starts at this line (def)
                // and OTHER web ends at this line (use) — no interference.
                if (line == defLine && line == other.useLine) continue;
                // Symmetric: if OTHER web starts here and THIS ends here — no interference.
                if (line == other.defLine && line == useLine) continue;
                return true;
            }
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