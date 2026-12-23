// stuff for reading and parsing rows from the quotes csv
#pragma once

#include <string>

// Stores a single row from the quotes CSV and information about the row.
struct Row {
    std::string time       = "";
    std::string timestring = "";
    std::string quote      = "";
    std::string title      = "";
    std::string author     = "";
    int hour   = 0; // The hour stored in Row::time (0-23).
    int minute = 0; // The minute stored in Row::time (0-59).
    size_t lineNum = 0; // The line in the CSV that the row was read from.
    size_t timestringPos = std::string::npos; // Starting index of the first occurance of `timestring` in `quote` (case insensitive), or `npos` if it's missing.
};


// The result of attempting to parse a row from the quotes CSV. Any value
// other than `kParsed` means the row is invalid, for the reason
// given by that value.
enum class ParsedRowResult {
    kParsed              = 0, // The row was successfully parsed
    kInvalidColumnCount  = 1, // The row does not have exactly 5 columns.
    kInvalidTimeColumn   = 2, // The `Time` column is not in the 24-hour HH:MM format.
    kContainsEmptyString = 3, // One or more required columns contain an empty string.
};


// Validates and parses a row from the quotes CSV into a `Row` struct.
//
// Note: This function only validates an individual row's contents. Checks
// that depend on other columns (e.g., whether the rows are in order) must be
// done by the caller.
//
// `csvRow`: A row from the CSV.
// `lineNum`: The row's line number in the CSV.
// `includeCredits`: `true` if the quote's credits will be rendered. If
// `false`, the `title` and `author` columns may be empty.
// `outRow`: Output parameter. The `Row` struct to parse `csvRow's` data
// into. If the row is invalid, `outRow` is left untouched.
//
// Returns a value from `ParsedRowResult`; `kParsed` on success, or
// the reason the row is invalid otherwise.
ParsedRowResult ParseRow(const std::string& csvRow, const size_t& lineNum, const bool& includeCredits, Row& outRow);