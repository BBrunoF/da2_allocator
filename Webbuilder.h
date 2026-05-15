#ifndef WEB_BUILDER_H
#define WEB_BUILDER_H

#include "Types.h"
#include "Graph.h"
#include <vector>

/**
 * @file WebBuilder.h
 * @brief Builds webs from live ranges and constructs the interference graph.
 *
 * Two-stage pipeline:
 *   1. @ref buildWebs — merge overlapping live ranges of the same variable into webs.
 *   2. @ref buildInterferenceGraph — create an undirected graph with one node per
 *      web and an edge between any two webs that are co-alive at some program point
 *      (respecting the def-use subtlety from the spec).
 */

/**
 * @brief Static utility class for web construction and interference analysis.
 */
class WebBuilder {
public:
    /**
     * @brief Merge live ranges into webs.
     *
     * Two live ranges merge into the same web if and only if:
     *   - they belong to the same variable, AND
     *   - their line sets share at least one common program line.
     *
     * Transitive merging is handled via union-find: if A overlaps B and B
     * overlaps C, then A, B, C all end up in the same web even if A and C
     * share no line directly.
     *
     * The merged web's @c lines set is the union of all its constituent ranges.
     * Its @c defLine is the minimum defLine across constituents, its @c useLine
     * the maximum useLine. Web IDs are assigned sequentially (0, 1, 2, ...)
     * in a deterministic order (variable name then defLine).
     *
     * Complexity: O(R² · L) worst case, where R is the number of live ranges
     * and L the average line-set size. Acceptable given the small inputs
     * expected in this project.
     *
     * @param ranges The flat list of live ranges produced by the parser.
     * @return Vector of webs, ordered by (varName asc, defLine asc).
     */
    static std::vector<Web> buildWebs(const std::vector<LiveRange>& ranges);

    /**
     * @brief Construct the interference graph for a set of webs.
     *
     * Creates a Graph with one vertex per web (vertex ID == web ID). For every
     * pair of webs (i, j) with i < j, adds an undirected edge iff
     * @c webs[i].interferesWith(webs[j]) is true.
     *
     * The def-use subtlety is handled inside @ref Web::interferesWith:
     * when one web's defLine coincides with the other web's useLine at the
     * same program line, no edge is added.
     *
     * Complexity: O(W² · L) where W = webs.size() and L the average web
     * line-set size.
     *
     * @param webs The webs produced by @ref buildWebs.
     * @return An undirected Graph of size @c webs.size() with interference edges.
     */
    static Graph buildInterferenceGraph(const std::vector<Web>& webs);

private:
    /**
     * @brief Union-find "find" with path compression.
     * @param parent Parent pointer array (mutated for path compression).
     * @param i Element to find the root of.
     * @return Root of the set containing @p i.
     */
    static int findRoot(std::vector<int>& parent, int i);

    /**
     * @brief Union-find "union" by index.
     * @param parent Parent pointer array.
     * @param a First element.
     * @param b Second element.
     */
    static void unionSets(std::vector<int>& parent, int a, int b);
};

#endif // WEB_BUILDER_H