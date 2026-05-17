#include "Allocator.h"
#include "WebBuilder.h"
#include <algorithm>
#include <stack>
#include <set>
#include <vector>

/**
 * @file Allocator.cpp
 * @brief Implementation of the four register allocation strategies.
 */

// ─────────────────────────────────────────────
// Core greedy coloring (Fig. 8 from spec)
// ─────────────────────────────────────────────

AllocResult Allocator::greedyColor(const std::vector<Web>& webs,
                                   Graph g,
                                   int N) {
    const int V = static_cast<int>(webs.size());
    AllocResult result;
    result.feasible = true;
    result.registersUsed = 0;
    result.allocs.resize(V);
    for (int i = 0; i < V; ++i) {
        result.allocs[i] = {i, false, -1};
    }

    if (V == 0) return result;

    // Phase 1: peel nodes of degree < N onto a stack, spilling when stuck.
    std::stack<int> stk;
    std::vector<bool> spilled(V, false);

    while (g.numActive() > 0) {
        // Find a node with active-degree < N.
        int chosen = -1;
        for (int v : g.activeVertices()) {
            if (g.degree(v) < N) { chosen = v; break; }
        }

        if (chosen != -1) {
            // Remove it and push onto stack.
            g.deactivate(chosen);
            stk.push(chosen);
        } else {
            // Stuck: all active nodes have degree >= N. Spill the highest-degree one.
            int spillCandidate = -1;
            int maxDeg = -1;
            for (int v : g.activeVertices()) {
                int d = g.degree(v);
                if (d > maxDeg) { maxDeg = d; spillCandidate = v; }
            }
            if (spillCandidate == -1) break;       // defensive
            spilled[spillCandidate] = true;
            g.deactivate(spillCandidate);
            // NOTE: not pushed onto the stack — it gets no color.
        }
    }

    // Phase 2: pop the stack and assign a color to each node that differs
    // from its neighbors' colors. We re-check the ORIGINAL graph for
    // neighbor colors (not the deactivated-during-phase-1 state).
    //
    // Since `g` was mutated in phase 1 (all deactivated), we need the
    // adjacency *structure* which is still intact — only activity flags
    // changed. For each popped node, look at ALL its neighbors in the
    // adjacency list and avoid their assigned colors.
    while (!stk.empty()) {
        int v = stk.top(); stk.pop();

        std::set<int> forbidden;
        for (int nb : g.allNeighbors(v)) {
            if (!spilled[nb] && result.allocs[nb].reg >= 0) {
                forbidden.insert(result.allocs[nb].reg);
            }
        }

        // Pick the smallest register not in forbidden.
        int color = 0;
        while (forbidden.count(color)) ++color;

        // The algorithm guarantees color < N when v had degree < N at removal time.
        // If somehow color >= N, we must spill v (shouldn't happen with correct phase 1).
        if (color >= N) {
            spilled[v] = true;
            continue;
        }

        result.allocs[v].reg = color;
        result.allocs[v].spilled = false;
    }

    // Mark spilled webs.
    int usedCount = 0;
    std::set<int> distinctRegs;
    for (int i = 0; i < V; ++i) {
        if (spilled[i]) {
            result.allocs[i].spilled = true;
            result.allocs[i].reg = -1;
        } else if (result.allocs[i].reg >= 0) {
            distinctRegs.insert(result.allocs[i].reg);
        }
    }
    usedCount = static_cast<int>(distinctRegs.size());
    result.registersUsed = usedCount;

    // Feasibility: "feasible" means we got at least one allocation without all spills.
    // The spec (Figure 11) treats the all-spilled case as "registers: 0" and emits a warning.
    bool anyAssigned = false;
    for (const auto& a : result.allocs) if (!a.spilled) { anyAssigned = true; break; }
    result.feasible = anyAssigned;

    return result;
}

// ─────────────────────────────────────────────
// T2.1 — basic
// ─────────────────────────────────────────────

AllocResult Allocator::allocateBasic(const std::vector<Web>& webs,
                                     const Graph& g,
                                     int N) {
    return greedyColor(webs, g.clone(), N);
}

// ─────────────────────────────────────────────
// T2.2 — spilling with up to K webs committed to memory
// ─────────────────────────────────────────────

int Allocator::pickSpillCandidate(const Graph& g,
                                  const std::vector<Web>& webs,
                                  const std::vector<bool>& alreadySpilled) {
    int best = -1;
    int bestDeg = -1;
    const int V = static_cast<int>(webs.size());
    for (int v = 0; v < V; ++v) {
        if (alreadySpilled[v]) continue;
        int d = g.fullDegree(v);
        // Among non-spilled webs, pick the one with the most raw interference
        // edges. Break ties by preferring longer-lived webs (larger line set),
        // on the theory that they're more likely to conflict with future webs.
        if (d > bestDeg ||
            (d == bestDeg && best != -1 && webs[v].lines.size() > webs[best].lines.size())) {
            bestDeg = d;
            best = v;
        }
    }
    return best;
}

AllocResult Allocator::allocateSpilling(const std::vector<Web>& webs,
                                        const Graph& g,
                                        int N,
                                        int maxSpills) {
    // Strategy: try basic first. If it spills 0 webs and colored everything, done.
    // Otherwise incrementally pre-spill 1..K highest-degree webs before coloring,
    // taking the first result where the remaining graph colors cleanly.

    // Start with 0 forced spills.
    AllocResult best = allocateBasic(webs, g, N);

    // Count how many webs got spilled in the basic attempt.
    auto countSpills = [](const AllocResult& r) {
        int s = 0;
        for (const auto& a : r.allocs) if (a.spilled) ++s;
        return s;
    };

    if (countSpills(best) == 0) return best;       // basic succeeded, nothing to do

    // Try preemptively spilling 1, 2, ..., maxSpills highest-degree webs.
    const int V = static_cast<int>(webs.size());
    std::vector<bool> forcedSpill(V, false);

    for (int attempt = 1; attempt <= maxSpills; ++attempt) {
        // Pick the next highest-degree web not yet forced.
        int candidate = pickSpillCandidate(g, webs, forcedSpill);
        if (candidate == -1) break;
        forcedSpill[candidate] = true;

        // Build a reduced graph with forced-spill webs removed.
        Graph reduced = g.clone();
        for (int v = 0; v < V; ++v) {
            if (forcedSpill[v]) reduced.deactivate(v);
        }

        // Color the reduced graph. We pass the ORIGINAL web list but the
        // reduced graph — greedyColor only visits active vertices.
        //
        // Simpler approach: color the reduced graph directly, then merge in
        // the forced spills as "M" entries.
        AllocResult attemptResult = greedyColor(webs, reduced, N);
        for (int v = 0; v < V; ++v) {
            if (forcedSpill[v]) {
                attemptResult.allocs[v].spilled = true;
                attemptResult.allocs[v].reg = -1;
            }
        }

        // Recompute registersUsed and feasibility.
        std::set<int> regs;
        bool anyAssigned = false;
        for (const auto& a : attemptResult.allocs) {
            if (!a.spilled && a.reg >= 0) { regs.insert(a.reg); anyAssigned = true; }
        }
        attemptResult.registersUsed = static_cast<int>(regs.size());
        attemptResult.feasible = anyAssigned;

        // Prefer the result with the fewest total spills.
        if (countSpills(attemptResult) < countSpills(best)) {
            best = attemptResult;
        }

        // Early exit: zero non-forced spills means we cleanly colored the rest.
        int forcedCount = 0;
        for (bool b : forcedSpill) if (b) ++forcedCount;
        if (countSpills(attemptResult) == forcedCount) return attemptResult;
    }

    return best;
}

// ─────────────────────────────────────────────
// T2.3 — splitting
// ─────────────────────────────────────────────

int Allocator::pickSplitCandidate(const Graph& g,
                                  const std::vector<Web>& webs,
                                  const std::vector<bool>& alreadySplit) {
    int best = -1;
    int bestDeg = -1;
    const int V = static_cast<int>(webs.size());
    for (int v = 0; v < V; ++v) {
        if (alreadySplit[v]) continue;
        if (webs[v].lines.size() < 2) continue;    // can't split a single-line web
        int d = g.fullDegree(v);
        if (d > bestDeg) { bestDeg = d; best = v; }
    }
    return best;
}

std::pair<Web, Web> Allocator::splitWeb(const Web& w) {
    // Sort the lines and split at the median.
    std::vector<int> sorted(w.lines.begin(), w.lines.end());
    std::sort(sorted.begin(), sorted.end());
    size_t mid = sorted.size() / 2;

    auto carveDefsUses = [&](Web& half) {
        // Preserve any original defs/uses that fall in this half's line range.
        for (int d : w.defLines) if (half.lines.count(d)) half.defLines.insert(d);
        for (int u : w.useLines) if (half.lines.count(u)) half.useLines.insert(u);
    };

    Web lower;
    lower.id = w.id;                               // keeps original ID
    lower.varName = w.varName;
    for (size_t i = 0; i < mid; ++i) lower.lines.insert(sorted[i]);
    carveDefsUses(lower);
    // Synthetic boundary use: at the split point we'd insert a store-to-memory.
    lower.useLines.insert(*lower.lines.rbegin());
    // Synthetic def at the first line if no real def fell in this half.
    if (lower.defLines.empty()) lower.defLines.insert(*lower.lines.begin());

    Web upper;
    upper.id = -1;                                 // caller assigns
    upper.varName = w.varName;
    for (size_t i = mid; i < sorted.size(); ++i) upper.lines.insert(sorted[i]);
    carveDefsUses(upper);
    // Synthetic boundary def: at the upper half's start we'd insert a load.
    upper.defLines.insert(*upper.lines.begin());
    if (upper.useLines.empty()) upper.useLines.insert(*upper.lines.rbegin());

    // Synthesize one constituent LiveRange per half so the writer can emit them.
    auto makeRange = [](const Web& half) {
        LiveRange r;
        r.varName  = half.varName;
        r.lines    = half.lines;
        r.defLines = half.defLines;
        r.useLines = half.useLines;
        return r;
    };
    lower.ranges.push_back(makeRange(lower));
    upper.ranges.push_back(makeRange(upper));

    return {lower, upper};
}

AllocResult Allocator::allocateSplitting(std::vector<Web> webs,
                                         Graph g,
                                         int N,
                                         int maxSplits,
                                         std::vector<Web>* outWebs) {
    AllocResult best = allocateBasic(webs, g, N);
    // The webs list must always match the AllocResult — if we keep an
    // earlier result, we must also keep the webs snapshot that produced it.
    std::vector<Web> bestWebs = webs;

    auto countSpills = [](const AllocResult& r) {
        int s = 0;
        for (const auto& a : r.allocs) if (a.spilled) ++s;
        return s;
    };

    if (countSpills(best) == 0) {
        if (outWebs) *outWebs = bestWebs;
        return best;
    }

    std::vector<bool> alreadySplit(webs.size(), false);

    for (int attempt = 0; attempt < maxSplits; ++attempt) {
        int candidate = pickSplitCandidate(g, webs, alreadySplit);
        if (candidate == -1) break;
        alreadySplit[candidate] = true;

        // Split the web.
        auto [lower, upper] = splitWeb(webs[candidate]);
        webs[candidate] = lower;
        upper.id = static_cast<int>(webs.size());
        webs.push_back(upper);
        alreadySplit.push_back(true);

        g = WebBuilder::buildInterferenceGraph(webs);

        AllocResult attemptResult = allocateBasic(webs, g, N);
        if (countSpills(attemptResult) < countSpills(best)) {
            best = attemptResult;
            bestWebs = webs;
        }
        if (countSpills(attemptResult) == 0) {
            if (outWebs) *outWebs = webs;
            return attemptResult;
        }
    }

    if (outWebs) *outWebs = bestWebs;
    return best;
}

// ─────────────────────────────────────────────
// T2.4 — DSatur (free algorithm)
// ─────────────────────────────────────────────

AllocResult Allocator::allocateFree(const std::vector<Web>& webs,
                                    const Graph& g,
                                    int N) {
    const int V = static_cast<int>(webs.size());
    AllocResult result;
    result.allocs.resize(V);
    for (int i = 0; i < V; ++i) result.allocs[i] = {i, false, -1};

    if (V == 0) { result.feasible = true; result.registersUsed = 0; return result; }

    // DSatur: at each step, pick the uncolored vertex with the highest
    // saturation degree (number of distinct colors among its colored
    // neighbors). Ties broken by uncolored-degree (edges to uncolored).
    std::vector<std::set<int>> satColors(V);       // distinct colors used by neighbors
    std::vector<bool> colored(V, false);
    std::vector<bool> spilled(V, false);

    for (int step = 0; step < V; ++step) {
        // Pick next vertex.
        int chosen = -1;
        int bestSat = -1;
        int bestUncoloredDeg = -1;

        for (int v = 0; v < V; ++v) {
            if (colored[v] || spilled[v]) continue;
            int sat = static_cast<int>(satColors[v].size());
            int uncolDeg = 0;
            for (int nb : g.allNeighbors(v)) {
                if (!colored[nb] && !spilled[nb]) ++uncolDeg;
            }
            if (sat > bestSat ||
                (sat == bestSat && uncolDeg > bestUncoloredDeg)) {
                bestSat = sat;
                bestUncoloredDeg = uncolDeg;
                chosen = v;
            }
        }
        if (chosen == -1) break;

        // Assign the smallest available color not in satColors[chosen].
        int color = 0;
        while (satColors[chosen].count(color)) ++color;

        if (color >= N) {
            // No color fits — spill this web.
            spilled[chosen] = true;
            result.allocs[chosen].spilled = true;
            result.allocs[chosen].reg = -1;
        } else {
            colored[chosen] = true;
            result.allocs[chosen].reg = color;
            result.allocs[chosen].spilled = false;
            // Propagate: all uncolored neighbors gain this color in their saturation set.
            for (int nb : g.allNeighbors(chosen)) {
                if (!colored[nb] && !spilled[nb]) {
                    satColors[nb].insert(color);
                }
            }
        }
    }

    // Summarize.
    std::set<int> distinct;
    bool anyAssigned = false;
    for (const auto& a : result.allocs) {
        if (!a.spilled && a.reg >= 0) { distinct.insert(a.reg); anyAssigned = true; }
    }
    result.registersUsed = static_cast<int>(distinct.size());
    result.feasible = anyAssigned;
    return result;
}