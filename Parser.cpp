#include "Parser.h"
#include <fstream>
#include <sstream>
#include <cctype>
#include <algorithm>

/**
 * @file Parser.cpp
 * @brief Implementation of the ranges and config file parsers.
 */

// ─────────────────────────────────────────────
// Helpers
// ─────────────────────────────────────────────

std::string Parser::trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

bool Parser::isIgnorable(const std::string& line) {
    return line.empty() || line[0] == '#';
}

std::vector<std::string> Parser::split(const std::string& s, char delim) {
    std::vector<std::string> out;
    std::string token;
    std::istringstream iss(s);
    while (std::getline(iss, token, delim)) {
        out.push_back(token);
    }
    return out;
}

// ─────────────────────────────────────────────
// Live range body
// ─────────────────────────────────────────────

LiveRange Parser::parseRangeBody(const std::string& varName, const std::string& body) {
    LiveRange lr;
    lr.varName = varName;
    lr.defLine = -1;
    lr.useLine = -1;

    // Split on comma: each token is a line number, possibly with '+' or '-' suffix.
    std::vector<std::string> tokens = split(body, ',');
    if (tokens.empty()) {
        throw ParseError("empty range body for variable '" + varName + "'");
    }

    for (auto raw : tokens) {
        std::string tok = trim(raw);
        if (tok.empty()) {
            throw ParseError("empty token in range for '" + varName + "'");
        }

        bool isDef = false;
        bool isUse = false;

        // Handle the compact single-line form "9+-"
        if (tok.size() >= 2 && tok.back() == '-' && tok[tok.size() - 2] == '+') {
            isDef = true;
            isUse = true;
            tok = tok.substr(0, tok.size() - 2);
        } else if (tok.back() == '+') {
            isDef = true;
            tok = tok.substr(0, tok.size() - 1);
        } else if (tok.back() == '-') {
            isUse = true;
            tok = tok.substr(0, tok.size() - 1);
        }

        // What remains must be a positive integer.
        if (tok.empty() || !std::all_of(tok.begin(), tok.end(),
                [](char c){ return std::isdigit(static_cast<unsigned char>(c)); })) {
            throw ParseError("invalid line number '" + raw + "' for variable '" + varName + "'");
        }

        int line = std::stoi(tok);
        lr.lines.insert(line);

        if (isDef) {
            if (lr.defLine != -1) {
                throw ParseError("multiple '+' markers in range for '" + varName + "'");
            }
            lr.defLine = line;
        }
        if (isUse) {
            if (lr.useLine != -1) {
                throw ParseError("multiple '-' markers in range for '" + varName + "'");
            }
            lr.useLine = line;
        }
    }

    if (lr.defLine == -1) {
        throw ParseError("no '+' marker in range for '" + varName + "'");
    }
    if (lr.useLine == -1) {
        throw ParseError("no '-' marker in range for '" + varName + "'");
    }
    return lr;
}

// ─────────────────────────────────────────────
// Ranges file
// ─────────────────────────────────────────────

std::vector<LiveRange> Parser::parseRanges(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        throw ParseError("cannot open ranges file: " + path);
    }

    std::vector<LiveRange> ranges;
    std::string line;
    int lineNo = 0;

    while (std::getline(in, line)) {
        ++lineNo;
        std::string t = trim(line);
        if (isIgnorable(t)) continue;

        // Expect "varName: body"
        auto colonPos = t.find(':');
        if (colonPos == std::string::npos) {
            throw ParseError("missing ':' on line " + std::to_string(lineNo));
        }

        std::string varName = trim(t.substr(0, colonPos));
        std::string body    = trim(t.substr(colonPos + 1));

        if (varName.empty()) {
            throw ParseError("empty variable name on line " + std::to_string(lineNo));
        }
        if (body.empty()) {
            throw ParseError("empty range body on line " + std::to_string(lineNo));
        }

        try {
            ranges.push_back(parseRangeBody(varName, body));
        } catch (const ParseError& e) {
            throw ParseError("line " + std::to_string(lineNo) + ": " + e.what());
        }
    }

    if (ranges.empty()) {
        throw ParseError("ranges file contains no live ranges");
    }
    return ranges;
}

// ─────────────────────────────────────────────
// Registers / algorithm file
// ─────────────────────────────────────────────

Config Parser::parseConfig(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        throw ParseError("cannot open registers file: " + path);
    }

    Config cfg;
    bool sawRegisters = false;
    bool sawAlgorithm = false;

    std::string line;
    int lineNo = 0;

    while (std::getline(in, line)) {
        ++lineNo;
        std::string t = trim(line);
        if (isIgnorable(t)) continue;

        auto colonPos = t.find(':');
        if (colonPos == std::string::npos) {
            throw ParseError("missing ':' on line " + std::to_string(lineNo));
        }

        std::string key  = trim(t.substr(0, colonPos));
        std::string body = trim(t.substr(colonPos + 1));

        if (key == "registers") {
            if (body.empty() || !std::all_of(body.begin(), body.end(),
                    [](char c){ return std::isdigit(static_cast<unsigned char>(c)); })) {
                throw ParseError("invalid register count on line " + std::to_string(lineNo));
            }
            cfg.numRegisters = std::stoi(body);
            if (cfg.numRegisters <= 0) {
                throw ParseError("register count must be positive (line " + std::to_string(lineNo) + ")");
            }
            sawRegisters = true;
        }
        else if (key == "algorithm") {
            // Body may be "basic", "free", or "spilling, K" / "splitting, K".
            auto commaPos = body.find(',');
            std::string name = trim(body.substr(0, commaPos));
            std::string paramStr;
            if (commaPos != std::string::npos) {
                paramStr = trim(body.substr(commaPos + 1));
            }

            if (name == "basic") {
                cfg.algorithm = AlgorithmType::BASIC;
                cfg.algorithmParam = 0;
            } else if (name == "free") {
                cfg.algorithm = AlgorithmType::FREE;
                cfg.algorithmParam = 0;
            } else if (name == "spilling" || name == "splitting") {
                if (paramStr.empty()) {
                    throw ParseError("'" + name + "' requires a numeric parameter (line " +
                                     std::to_string(lineNo) + ")");
                }
                if (!std::all_of(paramStr.begin(), paramStr.end(),
                        [](char c){ return std::isdigit(static_cast<unsigned char>(c)); })) {
                    throw ParseError("invalid '" + name + "' parameter on line " + std::to_string(lineNo));
                }
                cfg.algorithm = (name == "spilling") ? AlgorithmType::SPILLING
                                                     : AlgorithmType::SPLITTING;
                cfg.algorithmParam = std::stoi(paramStr);
                if (cfg.algorithmParam <= 0) {
                    throw ParseError("'" + name + "' parameter must be positive (line " +
                                     std::to_string(lineNo) + ")");
                }
            } else {
                throw ParseError("unknown algorithm '" + name + "' on line " + std::to_string(lineNo));
            }
            sawAlgorithm = true;
        }
        else {
            throw ParseError("unknown key '" + key + "' on line " + std::to_string(lineNo));
        }
    }

    if (!sawRegisters) throw ParseError("config missing 'registers: N' line");
    if (!sawAlgorithm) throw ParseError("config missing 'algorithm: ...' line");
    return cfg;
}