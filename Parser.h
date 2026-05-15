#ifndef PARSER_H
#define PARSER_H

#include "Types.h"
#include <string>
#include <vector>
#include <stdexcept>

/**
 * @file Parser.h
 * @brief Parses the ranges and registers input files.
 *
 * Expected formats (see project spec Figures 7 and 9):
 *
 * Ranges file:
 * @code
 * # comments allowed (lines starting with #)
 * sum: 7+,8,9,10-
 * i: 1+,2,3,4,5,6-
 * i: 9+,10,11,12-
 * i: 20+,11,12-
 * @endcode
 *
 * Registers file:
 * @code
 * # comment
 * registers: 3
 * algorithm: spilling, 2
 * @endcode
 */

/**
 * @brief Exception thrown on malformed input.
 */
class ParseError : public std::runtime_error {
public:
    explicit ParseError(const std::string& msg) : std::runtime_error(msg) {}
};

/**
 * @brief Static utility class bundling parsing routines.
 *
 * All methods are static — the parser keeps no state between calls.
 */
class Parser {
public:
    /**
     * @brief Parse a live-ranges input file into a flat list of LiveRange records.
     *
     * Each non-comment, non-empty line must have the form
     *   @c "varName: n1+,n2,...,nk-"
     * where exactly one line number carries the @c '+' marker (the def) and
     * exactly one carries the @c '-' marker (the last use). A range of a
     * single line (def and use at the same line) is valid and uses the form
     *   @c "res: 9+-"  or equivalently  @c "res: 9+,9-".
     *
     * Lines may contain any amount of whitespace, which is trimmed.
     * Comment lines start with @c '#'. Blank lines are ignored.
     *
     * Complexity: O(F) where F is the total file size in characters.
     *
     * @param path Path to the ranges file.
     * @return Vector of LiveRange records, one per non-comment line.
     * @throws ParseError if the file cannot be opened or is malformed.
     */
    static std::vector<LiveRange> parseRanges(const std::string& path);

    /**
     * @brief Parse a registers/algorithm configuration file.
     *
     * Expects at minimum a @c "registers: N" line and an @c "algorithm: ..."
     * line. The algorithm line may be one of:
     *   - @c "algorithm: basic"
     *   - @c "algorithm: spilling, K"
     *   - @c "algorithm: splitting, K"
     *   - @c "algorithm: free"
     *
     * Complexity: O(F).
     *
     * @param path Path to the registers file.
     * @return Config struct with numRegisters, algorithm, and algorithmParam.
     * @throws ParseError if the file cannot be opened, is incomplete, or has an unknown algorithm.
     */
    static Config parseConfig(const std::string& path);

private:
    /// Trim leading and trailing whitespace from a string.
    static std::string trim(const std::string& s);

    /// Returns true if the (already trimmed) line is empty or a comment.
    static bool isIgnorable(const std::string& line);

    /// Split a string on a delimiter. Does NOT trim pieces.
    static std::vector<std::string> split(const std::string& s, char delim);

    /// Parse a single "n1+,n2,...,nk-" live-range body into a LiveRange.
    /// @param varName  Variable name (already parsed from before the ':')
    /// @param body     Text after the ':', whitespace-trimmed
    static LiveRange parseRangeBody(const std::string& varName, const std::string& body);
};

#endif // PARSER_H