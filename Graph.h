#ifndef GRAPH_H
#define GRAPH_H

#include <vector>
#include <list>
#include <algorithm>

/**
 * @file Graph.h
 * @brief Undirected adjacency-list graph for the interference graph.
 *
 * Based on the graph data structure from TP lectures, with modest additions
 * to support the register allocation workflow:
 *  - Node activation/deactivation (logical removal for graph coloring)
 *  - Degree queries over the active subgraph
 *  - Cloning for non-destructive coloring passes
 *
 * In this project:
 *   - Nodes correspond to webs (one-to-one with web IDs).
 *   - Edges are undirected and indicate interference between two webs.
 *   - The graph is initialised with a fixed node count; edges are added
 *     by the WebBuilder based on the interferesWith() predicate.
 */

// ─────────────────────────────────────────────
// Vertex
// ─────────────────────────────────────────────

/**
 * @brief A single vertex in the undirected graph.
 *
 * Holds the node's ID, its adjacency list (neighbour IDs), and an
 * "active" flag used during graph coloring to logically disable a
 * node without physically removing it from memory.
 */
struct Vertex {
    int id;                      ///< Vertex index (matches web ID)
    std::list<int> adj;          ///< Neighbour vertex IDs
    bool active;                 ///< False if node is logically removed (coloring/spilling)

    Vertex(int id_ = -1) : id(id_), active(true) {}
};

// ─────────────────────────────────────────────
// Graph
// ─────────────────────────────────────────────

/**
 * @brief Undirected graph used as the interference graph for register allocation.
 *
 * Storage: adjacency list (std::list<int> of neighbour IDs per vertex).
 * All operations distinguish between the full graph and the "active"
 * subgraph used during the coloring algorithm.
 *
 * Time complexity reference:
 *  - addEdge         : O(1) amortised (duplicate check is O(deg))
 *  - degree          : O(deg(v)) — counts only active neighbours
 *  - deactivate      : O(1)
 *  - reactivate      : O(1)
 *  - clone           : O(V + E)
 */
class Graph {
public:
    /**
     * @brief Construct a graph with @p n vertices and no edges.
     * @param n Number of vertices. Vertex IDs will be 0..n-1.
     */
    explicit Graph(int n = 0);

    /**
     * @brief Add an undirected edge between vertices @p u and @p v.
     *
     * Duplicate edges are silently rejected. Self-loops are rejected.
     * Assumes both @p u and @p v are valid indices.
     *
     * @param u First endpoint.
     * @param v Second endpoint.
     */
    void addEdge(int u, int v);

    /**
     * @brief Check whether an edge exists between @p u and @p v.
     *        Considers only the full graph (ignores the active flag).
     * @return true if edge (u,v) exists.
     */
    bool hasEdge(int u, int v) const;

    /**
     * @brief Degree of vertex @p v over the ACTIVE subgraph.
     *
     * Only neighbours that are currently active are counted. Used during
     * the coloring algorithm's "clear cliques" phase.
     *
     * @param v Vertex ID.
     * @return Number of active neighbours.
     */
    int degree(int v) const;

    /**
     * @brief Full degree of @p v (ignoring active flags).
     */
    int fullDegree(int v) const;

    /**
     * @brief Logically remove a vertex from the graph.
     *
     * The vertex is marked inactive but its adjacency entries remain.
     * Other vertices' active-degree calculations will skip it.
     */
    void deactivate(int v);

    /**
     * @brief Re-enable a previously deactivated vertex.
     */
    void reactivate(int v);

    /**
     * @brief Reactivate every vertex in the graph.
     *
     * Useful between coloring attempts with different parameters.
     */
    void reactivateAll();

    /**
     * @brief Is the vertex currently active?
     */
    bool isActive(int v) const;

    /**
     * @brief IDs of all vertices currently active.
     */
    std::vector<int> activeVertices() const;

    /**
     * @brief IDs of active neighbours of vertex @p v.
     */
    std::vector<int> activeNeighbors(int v) const;

    /**
     * @brief All neighbours of @p v (active or not).
     */
    std::vector<int> allNeighbors(int v) const;

    /**
     * @brief Number of vertices in the graph.
     */
    int numVertices() const { return static_cast<int>(vertices_.size()); }

    /**
     * @brief Number of currently active vertices.
     */
    int numActive() const;

    /**
     * @brief Total number of undirected edges in the full graph.
     */
    int numEdges() const;

    /**
     * @brief Deep copy of the graph.
     *
     * Used when the coloring algorithm wants to mutate a scratch
     * copy (e.g. for spilling simulation) without losing the original.
     */
    Graph clone() const;

private:
    std::vector<Vertex> vertices_;  ///< All vertices, indexed by ID
};

#endif // GRAPH_H