#include "Graph.h"

/**
 * @file Graph.cpp
 * @brief Implementation of the undirected adjacency-list graph.
 */

Graph::Graph(int n) {
    vertices_.reserve(n);
    for (int i = 0; i < n; ++i) {
        vertices_.emplace_back(i);
    }
}

void Graph::addEdge(int u, int v) {
    if (u == v) return;                          // no self-loops
    if (u < 0 || v < 0) return;
    if (u >= numVertices() || v >= numVertices()) return;
    if (hasEdge(u, v)) return;                   // no duplicates

    vertices_[u].adj.push_back(v);
    vertices_[v].adj.push_back(u);
}

bool Graph::hasEdge(int u, int v) const {
    if (u < 0 || u >= numVertices()) return false;
    for (int nb : vertices_[u].adj) {
        if (nb == v) return true;
    }
    return false;
}

int Graph::degree(int v) const {
    if (v < 0 || v >= numVertices()) return 0;
    if (!vertices_[v].active) return 0;

    int d = 0;
    for (int nb : vertices_[v].adj) {
        if (vertices_[nb].active) ++d;
    }
    return d;
}

int Graph::fullDegree(int v) const {
    if (v < 0 || v >= numVertices()) return 0;
    return static_cast<int>(vertices_[v].adj.size());
}

void Graph::deactivate(int v) {
    if (v < 0 || v >= numVertices()) return;
    vertices_[v].active = false;
}

void Graph::reactivate(int v) {
    if (v < 0 || v >= numVertices()) return;
    vertices_[v].active = true;
}

void Graph::reactivateAll() {
    for (auto& vx : vertices_) vx.active = true;
}

bool Graph::isActive(int v) const {
    if (v < 0 || v >= numVertices()) return false;
    return vertices_[v].active;
}

std::vector<int> Graph::activeVertices() const {
    std::vector<int> out;
    for (const auto& vx : vertices_) {
        if (vx.active) out.push_back(vx.id);
    }
    return out;
}

std::vector<int> Graph::activeNeighbors(int v) const {
    std::vector<int> out;
    if (v < 0 || v >= numVertices()) return out;
    for (int nb : vertices_[v].adj) {
        if (vertices_[nb].active) out.push_back(nb);
    }
    return out;
}

std::vector<int> Graph::allNeighbors(int v) const {
    std::vector<int> out;
    if (v < 0 || v >= numVertices()) return out;
    for (int nb : vertices_[v].adj) out.push_back(nb);
    return out;
}

int Graph::numActive() const {
    int n = 0;
    for (const auto& vx : vertices_) if (vx.active) ++n;
    return n;
}

int Graph::numEdges() const {
    int total = 0;
    for (const auto& vx : vertices_) total += static_cast<int>(vx.adj.size());
    return total / 2;                            // undirected: each edge counted twice
}

Graph Graph::clone() const {
    Graph g;
    g.vertices_ = vertices_;                     // deep copy via std::vector + std::list
    return g;
}