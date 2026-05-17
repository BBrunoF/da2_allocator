/**
 * @file main.cpp
 * @brief CLI entry point for the DA2 compiler register allocation tool.
 *
 * Two modes of operation:
 *
 *   1. Interactive menu: run with no arguments. The user is walked through
 *      loading a ranges file, a config file, running allocation, and
 *      writing output.
 *
 *   2. Batch mode: @c "myProg -b ranges.txt registers.txt output.txt" runs
 *      the full pipeline non-interactively and writes the result.
 *
 * Error messages go to stderr; the success path prints to stdout (or the
 * specified output file).
 *
 * @mainpage DA2 — Compiler Register Allocation
 *
 * This tool maps program variable live ranges to physical registers using
 * graph coloring. The pipeline is:
 *
 *   Input file → Parser → LiveRange → WebBuilder → Web + Graph → Allocator → Output
 *
 * Four allocation algorithms are supported via the config file:
 *   - @c basic           (T2.1) — Greedy coloring from spec Figure 8.
 *   - @c spilling,K      (T2.2) — Greedy + up to K webs committed to memory.
 *   - @c splitting,K     (T2.3) — Greedy + up to K webs split into halves.
 *   - @c free            (T2.4) — DSatur (saturation-degree) coloring.
 *
 * See @ref Parser, @ref WebBuilder, and @ref Allocator for details.
 */

#include "Types.h"
#include "Parser.h"
#include "WebBuilder.h"
#include "Allocator.h"

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#endif

// ─────────────────────────────────────────────
// Output formatter
// ─────────────────────────────────────────────

/**
 * @brief Format a single live range as "n1[+|-],n2,...,nk[+|-]".
 *
 * '+' is appended to every line in @c r.defLines and '-' to every line
 * in @c r.useLines. A line that is both def and use prints as @c "n+-".
 * Lines are output in ascending order.
 */
static std::string formatRange(const LiveRange& r) {
    std::vector<int> sorted(r.lines.begin(), r.lines.end());
    std::sort(sorted.begin(), sorted.end());

    std::ostringstream oss;
    for (size_t i = 0; i < sorted.size(); ++i) {
        if (i > 0) oss << ",";
        oss << sorted[i];
        if (r.defLines.count(sorted[i])) oss << "+";
        if (r.useLines.count(sorted[i])) oss << "-";
    }
    return oss.str();
}

/**
 * @brief Write the allocation result in the format specified by Figures 10 and 11.
 *
 * Each constituent live range of a web is printed on its own line with the
 * same web ID, matching the spec's Figure 10 format exactly.
 *
 * @param out   Output stream.
 * @param webs  All webs (post-splitting if applicable).
 * @param res   The allocation result.
 */
static void writeOutput(std::ostream& out,
                        const std::vector<Web>& webs,
                        const AllocResult& res) {
    // Header: webs section.
    out << "# Total number of webs followed by the listing of the program points of each one\n";
    out << "# program points in each web are sorted in ascending order\n";
    out << "webs: " << webs.size() << "\n";
    for (const auto& w : webs) {
        // Print one line per constituent range, same web ID repeated.
        for (const auto& r : w.ranges) {
            out << "web" << w.id << ": " << formatRange(r) << "\n";
        }
    }

    // Footer: registers section.
    out << "# Total number of registers used, followed by assignment to webs\n";
    out << "registers: " << res.registersUsed << "\n";
    for (const auto& a : res.allocs) {
        if (a.spilled) {
            out << "M: web" << a.webId << "\n";
        } else {
            out << "r" << a.reg << ": web" << a.webId << "\n";
        }
    }
}

// ─────────────────────────────────────────────
// Pipeline runner
// ─────────────────────────────────────────────

/**
 * @brief Run the full allocation pipeline and write output.
 *
 * @param rangesPath    Path to the live-ranges file.
 * @param configPath    Path to the registers/algorithm file.
 * @param outputPath    Path to write the output file.
 * @return 0 on success, nonzero on error.
 */
static int runPipeline(const std::string& rangesPath,
                       const std::string& configPath,
                       const std::string& outputPath) {
    try {
        auto ranges = Parser::parseRanges(rangesPath);
        auto config = Parser::parseConfig(configPath);

        auto webs = WebBuilder::buildWebs(ranges);
        Graph g = WebBuilder::buildInterferenceGraph(webs);

        AllocResult res;
        std::vector<Web> finalWebs = webs;

        switch (config.algorithm) {
            case AlgorithmType::BASIC:
                res = Allocator::allocateBasic(webs, g, config.numRegisters);
                break;
            case AlgorithmType::SPILLING:
                res = Allocator::allocateSpilling(webs, g, config.numRegisters,
                                                  config.algorithmParam);
                break;
            case AlgorithmType::SPLITTING:
                res = Allocator::allocateSplitting(webs, g, config.numRegisters,
                                                   config.algorithmParam, &finalWebs);
                break;
            case AlgorithmType::FREE:
                res = Allocator::allocateFree(webs, g, config.numRegisters);
                break;
        }

        // Warn if allocation is fully infeasible (spec section 3.5, Figure 11).
        if (!res.feasible) {
            std::cerr << "warning: register allocation was not possible with "
                      << config.numRegisters << " registers — all webs committed to memory\n";
            res.registersUsed = 0;
        }

        // Write output.
        std::ofstream out(outputPath);
        if (!out.is_open()) {
            std::cerr << "error: cannot open output file: " << outputPath << "\n";
            return 2;
        }
        writeOutput(out, finalWebs, res);
        return 0;

    } catch (const ParseError& e) {
        std::cerr << "parse error: " << e.what() << "\n";
        return 3;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return 4;
    }
}

// ─────────────────────────────────────────────
// Interactive menu
// ─────────────────────────────────────────────

/**
 * @brief Read a line of user input, trimmed.
 */
static std::string readLine(const std::string& prompt) {
    std::cout << prompt;
    std::cout.flush();
    std::string line;
    if (!std::getline(std::cin, line)) return "";
    // Trim whitespace.
    size_t start = 0;
    while (start < line.size() && std::isspace(static_cast<unsigned char>(line[start]))) ++start;
    size_t end = line.size();
    while (end > start && std::isspace(static_cast<unsigned char>(line[end - 1]))) --end;
    return line.substr(start, end - start);
}

/**
 * @brief Print a summary of the allocation result to the console.
 */
static void printSummary(const std::vector<Web>& webs, const AllocResult& res) {
    std::cout << "\n── allocation summary ──\n";
    std::cout << "webs:            " << webs.size() << "\n";
    std::cout << "registers used:  " << res.registersUsed << "\n";

    int spillCount = 0;
    for (const auto& a : res.allocs) if (a.spilled) ++spillCount;
    std::cout << "webs spilled:    " << spillCount << "\n";
    std::cout << "feasible:        " << (res.feasible ? "yes" : "NO") << "\n\n";

    std::cout << "── web assignments ──\n";
    for (const auto& w : webs) {
        std::cout << "  web" << w.id << " (" << w.varName << "): lines ";
        for (size_t i = 0; i < w.ranges.size(); ++i) {
            if (i > 0) std::cout << " | ";
            std::cout << formatRange(w.ranges[i]);
        }
        std::cout << " → ";
        const auto& a = res.allocs[w.id];
        if (a.spilled) std::cout << "M (memory)";
        else           std::cout << "r" << a.reg;
        std::cout << "\n";
    }
    std::cout << "\n";
}

/**
 * @brief Run the interactive menu loop.
 */
static int runInteractive() {
    std::cout << "\n═══════════════════════════════════════════════════════\n";
    std::cout << "  DA2 — Compiler Register Allocation Tool\n";
    std::cout << "═══════════════════════════════════════════════════════\n\n";

    std::string rangesPath, configPath, outputPath;
    std::vector<LiveRange> ranges;
    std::vector<Web> webs;
    Graph g;
    Config config;
    bool rangesLoaded = false, configLoaded = false;

    while (true) {
        std::cout << "── menu ──\n";
        std::cout << "  1. Load ranges file        " << (rangesLoaded ? "[loaded]" : "") << "\n";
        std::cout << "  2. Load registers/config   " << (configLoaded ? "[loaded]" : "") << "\n";
        std::cout << "  3. Show parsed webs\n";
        std::cout << "  4. Show interference graph\n";
        std::cout << "  5. Run allocation\n";
        std::cout << "  6. Run allocation + write output file\n";
        std::cout << "  0. Exit\n";

        std::string choice = readLine("choice> ");

        if (choice == "0" || choice == "exit" || choice == "quit") {
            return 0;
        }
        else if (choice == "1") {
            rangesPath = readLine("  path to ranges file: ");
            try {
                ranges = Parser::parseRanges(rangesPath);
                webs = WebBuilder::buildWebs(ranges);
                g = WebBuilder::buildInterferenceGraph(webs);
                rangesLoaded = true;
                std::cout << "  loaded " << ranges.size() << " ranges → "
                          << webs.size() << " webs → "
                          << g.numEdges() << " interference edges\n\n";
            } catch (const ParseError& e) {
                std::cerr << "  parse error: " << e.what() << "\n\n";
            }
        }
        else if (choice == "2") {
            configPath = readLine("  path to config file: ");
            try {
                config = Parser::parseConfig(configPath);
                configLoaded = true;
                const char* algName = "?";
                switch (config.algorithm) {
                    case AlgorithmType::BASIC:     algName = "basic"; break;
                    case AlgorithmType::SPILLING:  algName = "spilling"; break;
                    case AlgorithmType::SPLITTING: algName = "splitting"; break;
                    case AlgorithmType::FREE:      algName = "free"; break;
                }
                std::cout << "  registers: " << config.numRegisters
                          << ", algorithm: " << algName;
                if (config.algorithm == AlgorithmType::SPILLING ||
                    config.algorithm == AlgorithmType::SPLITTING) {
                    std::cout << ", K=" << config.algorithmParam;
                }
                std::cout << "\n\n";
            } catch (const ParseError& e) {
                std::cerr << "  parse error: " << e.what() << "\n\n";
            }
        }
        else if (choice == "3") {
            if (!rangesLoaded) {
                std::cerr << "  (load ranges first)\n\n";
                continue;
            }
            std::cout << "\n  " << webs.size() << " webs:\n";
            for (const auto& w : webs) {
                std::cout << "    web" << w.id << " (" << w.varName << "):";
                for (const auto& r : w.ranges) {
                    std::cout << " " << formatRange(r);
                }
                std::cout << "\n";
            }
            std::cout << "\n";
        }
        else if (choice == "4") {
            if (!rangesLoaded) {
                std::cerr << "  (load ranges first)\n\n";
                continue;
            }
            std::cout << "\n  interference edges (" << g.numEdges() << "):\n";
            for (int u = 0; u < g.numVertices(); ++u) {
                for (int v : g.allNeighbors(u)) {
                    if (v > u) {
                        std::cout << "    web" << u << " — web" << v << "\n";
                    }
                }
            }
            std::cout << "\n";
        }
        else if (choice == "5" || choice == "6") {
            if (!rangesLoaded || !configLoaded) {
                std::cerr << "  (load both ranges and config first)\n\n";
                continue;
            }

            AllocResult res;
            std::vector<Web> finalWebs = webs;
            switch (config.algorithm) {
                case AlgorithmType::BASIC:
                    res = Allocator::allocateBasic(webs, g, config.numRegisters); break;
                case AlgorithmType::SPILLING:
                    res = Allocator::allocateSpilling(webs, g, config.numRegisters,
                                                      config.algorithmParam); break;
                case AlgorithmType::SPLITTING:
                    res = Allocator::allocateSplitting(webs, g, config.numRegisters,
                                                       config.algorithmParam, &finalWebs); break;
                case AlgorithmType::FREE:
                    res = Allocator::allocateFree(webs, g, config.numRegisters); break;
            }

            if (!res.feasible) {
                std::cerr << "  warning: allocation not possible with "
                          << config.numRegisters << " registers\n";
                res.registersUsed = 0;
            }

            printSummary(finalWebs, res);

            if (choice == "6") {
                outputPath = readLine("  output file path: ");
                std::ofstream out(outputPath);
                if (!out.is_open()) {
                    std::cerr << "  cannot open output file\n\n";
                } else {
                    writeOutput(out, finalWebs, res);
                    std::cout << "  wrote " << outputPath << "\n\n";
                }
            }
        }
        else {
            std::cerr << "  unknown choice\n\n";
        }
    }
}

// ─────────────────────────────────────────────
// main
// ─────────────────────────────────────────────

/**
 * @brief Program entry.
 *
 * Usage:
 *   - Interactive:  @c myProg
 *   - Batch:        @c myProg -b ranges.txt registers.txt output.txt
 */
int main(int argc, char** argv) {
#ifdef _WIN32
    // The interactive menu and summary use UTF-8 box-drawing characters.
    // Windows consoles default to the OEM code page (e.g. CP437/CP1252) and
    // render those bytes as mojibake — switch the console to UTF-8.
    SetConsoleOutputCP(CP_UTF8);
#endif

    if (argc == 5 && std::string(argv[1]) == "-b") {
        return runPipeline(argv[2], argv[3], argv[4]);
    }
    if (argc == 1) {
        return runInteractive();
    }

    std::cerr << "usage:\n";
    std::cerr << "  " << argv[0] << "                                     (interactive menu)\n";
    std::cerr << "  " << argv[0] << " -b ranges.txt registers.txt out.txt  (batch mode)\n";
    return 1;
}