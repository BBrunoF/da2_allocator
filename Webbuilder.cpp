#include "WebBuilder.h"
#include <algorithm>
#include <map>

/**
 * @file WebBuilder.cpp
 * @brief Implementation of live-range merging and interference graph construction.
 */

// ─────────────────────────────────────────────
// Union-find helpers
// ─────────────────────────────────────────────

int WebBuilder::findRoot(std::vector<int>& parent, int i) {
    while (parent[i] != i) {
        parent[i] = parent[parent[i]];       // path compression (halving)
        i = parent[i];
    }
    return i;
}

void WebBuilder::unionSets(std::vector<int>& parent, int a, int b) {
    int ra = findRoot(parent, a);
    int rb = findRoot(parent, b);
    if (ra != rb) parent[ra] = rb;
}

// ─────────────────────────────────────────────
// Web building
// ─────────────────────────────────────────────

std::vector<Web> WebBuilder::buildWebs(const std::vector<LiveRange>& ranges) {
    const int R = static_cast<int>(ranges.size());
    if (R == 0) return {};

    // Union-find over range indices. Two ranges are unioned iff they belong
    // to the same variable AND their line sets share at least one line.
    std::vector<int> parent(R);
    for (int i = 0; i < R; ++i) parent[i] = i;

    for (int i = 0; i < R; ++i) {
        for (int j = i + 1; j < R; ++j) {
            if (ranges[i].varName != ranges[j].varName) continue;

            // Check line-set intersection.
            bool overlap = false;
            const auto& a = ranges[i].lines;
            const auto& b = ranges[j].lines;
            // Walk the smaller set, probe the larger with count().
            const auto& small = (a.size() <= b.size()) ? a : b;
            const auto& large = (a.size() <= b.size()) ? b : a;
            for (int ln : small) {
                if (large.count(ln)) { overlap = true; break; }
            }
            if (overlap) unionSets(parent, i, j);
        }
    }

    // Group range indices by their union-find root.
    std::map<int, std::vector<int>> groups;
    for (int i = 0; i < R; ++i) {
        groups[findRoot(parent, i)].push_back(i);
    }

    // Build one Web per group. Sort by (varName, earliest line) for deterministic IDs.
    std::vector<Web> webs;
    webs.reserve(groups.size());

    for (auto& kv : groups) {
        const auto& members = kv.second;
        Web w;
        w.id = -1;                             // assigned after sorting
        w.varName = ranges[members.front()].varName;

        for (int idx : members) {
            const auto& r = ranges[idx];
            w.lines.insert(r.lines.begin(), r.lines.end());
            w.defLines.insert(r.defLines.begin(), r.defLines.end());
            w.useLines.insert(r.useLines.begin(), r.useLines.end());
            w.ranges.push_back(r);
        }
        webs.push_back(std::move(w));
    }

    // Deterministic ordering: by varName asc, then earliest line asc.
    std::sort(webs.begin(), webs.end(), [](const Web& a, const Web& b) {
        if (a.varName != b.varName) return a.varName < b.varName;
        int aFirst = a.lines.empty() ? 0 : *a.lines.begin();
        int bFirst = b.lines.empty() ? 0 : *b.lines.begin();
        return aFirst < bFirst;
    });

    // Assign sequential IDs.
    for (int i = 0; i < static_cast<int>(webs.size()); ++i) {
        webs[i].id = i;
    }
    return webs;
}

// ─────────────────────────────────────────────
// Interference graph
// ─────────────────────────────────────────────

Graph WebBuilder::buildInterferenceGraph(const std::vector<Web>& webs) {
    const int W = static_cast<int>(webs.size());
    Graph g(W);

    for (int i = 0; i < W; ++i) {
        for (int j = i + 1; j < W; ++j) {
            if (webs[i].interferesWith(webs[j])) {
                g.addEdge(webs[i].id, webs[j].id);
            }
        }
    }
    return g;
}