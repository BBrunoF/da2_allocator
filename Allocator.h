#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include "Types.h"
#include "Graph.h"
#include <vector>

/**
 * @file Allocator.h
 * @brief Register allocation via graph coloring — all four algorithm variants.
 *
 * Implements the greedy coloring algorithm from Figure 8 of the spec, plus
 * three fallback strategies when N registers isn't enough:
 *   - @ref allocateBasic     — no fallback, spill remainder if stuck (T2.1)
 *   - @ref allocateSpilling  — remove up to K webs to memory and retry (T2.2)
 *   - @ref allocateSplitting — cut up to K webs in half and retry (T2.3)
 *   - @ref allocateFree      — DSatur-based coloring heuristic (T2.4)
 *
 * The basic coloring procedure is shared by all variants — the differences
 * are in the pre-processing (which webs to remove/split) and the retry strategy.
 */

/**
 * @brief Static utility class bundling all allocation strategies.
 */
class Allocator {
public:
    /**
     * @brief T2.1 — Basic register allocation via greedy graph coloring (Fig. 8).
     *
     * Algorithm:
     *   1. Repeatedly remove nodes of active-degree < N from the graph,
     *      pushing them onto a stack.
     *   2. If all remaining active nodes have degree >= N, select one to
     *      spill (highest-degree heuristic) and remove it WITHOUT pushing.
     *   3. Once the graph is empty, pop nodes off the stack and assign each
     *      a color that differs from its already-colored neighbors.
     *
     * Webs that were spilled in step 2 receive no register (M).
     *
     * Complexity: O(V·(V + E)) worst case. Each iteration of the outer loop
     * reduces active node count by at least 1, and each iteration scans all
     * active nodes and their neighbors.
     *
     * @param webs The webs produced by WebBuilder.
     * @param g    The interference graph.
     * @param N    Number of available registers.
     * @return AllocResult with per-web assignment.
     */
    static AllocResult allocateBasic(const std::vector<Web>& webs,
                                     const Graph& g,
                                     int N);

    /**
     * @brief T2.2 — Basic allocation with web spilling.
     *
     * Tries @ref allocateBasic first. If it spills more than @p maxSpills webs,
     * or allocation is infeasible, progressively selects more webs to spill
     * (highest-degree first, limited to @p maxSpills). The removed webs are
     * committed to memory ("M" in the output); their nodes are removed from
     * the graph before coloring is retried.
     *
     * Rationale for "highest degree first": removing the highest-degree node
     * removes the most edges, maximally simplifying the graph. This gives
     * the greedy coloring the best chance of succeeding with N colors.
     *
     * Complexity: O(maxSpills · V · (V + E)).
     *
     * @param webs      Input webs.
     * @param g         Interference graph.
     * @param N         Register count.
     * @param maxSpills Maximum number of webs allowed to be spilled (K parameter).
     * @return AllocResult.
     */
    static AllocResult allocateSpilling(const std::vector<Web>& webs,
                                        const Graph& g,
                                        int N,
                                        int maxSpills);

    /**
     * @brief T2.3 — Basic allocation with web splitting.
     *
     * Tries @ref allocateBasic first. If it cannot color with N, picks a
     * high-degree web and splits it into two derived webs at its "waist"
     * (the median line number in its line set). The two halves replace the
     * original in both @p webs and @p g before retrying.
     *
     * A split is only productive if the new halves have strictly smaller
     * interference degree than the original. Up to @p maxSplits splits are
     * attempted, one per retry.
     *
     * Rationale: splitting a web at its midpoint typically reduces its
     * connectivity — each half only interferes with webs alive in its half
     * of the original line span. When the original was the bottleneck node
     * (highest degree), splitting it may unblock the entire graph.
     *
     * Complexity: O(maxSplits · V · (V + E)).
     *
     * @param webs      Input webs.
     * @param g         Interference graph.
     * @param N         Register count.
     * @param maxSplits Maximum number of splits allowed (K parameter).
     * @return AllocResult. Note: if splits occurred, the returned allocation
     *         references web IDs that may exceed the original webs.size() —
     *         the caller should use @ref getSplitWebs to retrieve the full
     *         list including split halves.
     */
    static AllocResult allocateSplitting(std::vector<Web> webs,
                                         Graph g,
                                         int N,
                                         int maxSplits,
                                         std::vector<Web>* outWebs = nullptr);

    /**
     * @brief T2.4 — Custom algorithm (DSatur-based saturation-degree coloring).
     *
     * DSatur (Brélaz, 1979) colors nodes in order of decreasing *saturation
     * degree* — the number of distinct colors already used by its neighbors.
     * Ties are broken by uncolored-degree (number of uncolored neighbors).
     *
     * This is a stronger heuristic than plain greedy for general graphs,
     * particularly for graphs with irregular structure. If it cannot color
     * with N colors, it spills the worst offender (highest saturation at the
     * point of failure) and continues.
     *
     * Complexity: O(V² · log V) with a priority queue-style scan.
     *
     * @param webs Input webs.
     * @param g    Interference graph.
     * @param N    Register count.
     * @return AllocResult.
     */
    static AllocResult allocateFree(const std::vector<Web>& webs,
                                    const Graph& g,
                                    int N);

private:
    /**
     * @brief Core greedy coloring routine shared by allocateBasic.
     *
     * Operates on a mutable clone of the graph so the original is preserved.
     * Returns both the register assignment per web and the list of webs
     * that had to be spilled.
     */
    static AllocResult greedyColor(const std::vector<Web>& webs,
                                   Graph g,
                                   int N);

    /**
     * @brief Pick the best web to spill: highest current active-degree in g.
     *        Used by allocateSpilling as the spill-selection heuristic.
     */
    static int pickSpillCandidate(const Graph& g,
                                  const std::vector<Web>& webs,
                                  const std::vector<bool>& alreadySpilled);

    /**
     * @brief Pick the best web to split: highest-degree web with at least
     *        2 distinct lines so splitting actually produces two halves.
     */
    static int pickSplitCandidate(const Graph& g,
                                  const std::vector<Web>& webs,
                                  const std::vector<bool>& alreadySplit);

    /**
     * @brief Split a web into two halves at the median line.
     *
     * The lower half keeps the original's defLine; the upper half's defLine
     * is the first line it owns. Both halves share the same variable name.
     * The split point is chosen as the median of the sorted line set so
     * the two halves are roughly equal in size.
     *
     * @return Pair of (lowerHalf, upperHalf). lowerHalf.id is set to the
     *         original's id for convenience; upperHalf.id is left at -1 and
     *         must be assigned by the caller.
     */
    static std::pair<Web, Web> splitWeb(const Web& w);
};

#endif // ALLOCATOR_H