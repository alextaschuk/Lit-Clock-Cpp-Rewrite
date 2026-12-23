#include "quote_render/row.hpp"

#include "spdlog/spdlog.h"

#include "utils.hpp"


ParsedRowResult ParseRow(const std::string& csvRow, const size_t& lineNum, const bool& includeCredits, Row& outRow)
{
    std::string line = csvRow;
    std::erase(line, '\r'); // every row has a carriage return at the end of it

    // validate that the row has exactly 5 columns
    std::vector<std::string> splitRow = split(line, '|');
    if (splitRow.size() != 5) {
        spdlog::warn("Row {} was skipped because it has {} columns instead of 5.", lineNum, splitRow.size());
        return ParsedRowResult::kInvalidColumnCount;
    }

    // validate that every column stores a non-empty string
    static constexpr const char* columnNames[] = {"time","timestring", "quote", "title", "author"};
    const size_t numCols = splitRow.size();
    const size_t numColumnsToCheck = includeCredits ? numCols : numCols - 2; // title and author can be empty if includeCredits is false
    std::string missing;
    for (size_t i = 1; i < numColumnsToCheck; ++i)
    {
        if (splitRow[i].empty()) {
            missing += (missing.empty() ? "" : ", ") + std::string(columnNames[i]);
        }
    }
    if (!missing.empty()) {
        spdlog::warn("Row {} was skipped because it is missing values for {}.", lineNum, missing);
        return ParsedRowResult::kContainsEmptyString;
    }

    // validate that the time column is in the 24-hour HH:MM format (00:00-23:59)
    const std::string& time = splitRow[0];
    auto isDigit = [](char c) { return c >= '0' && c <= '9'; };
    const bool isHHMM = time.size() == 5 && time[2] == ':' && isDigit(time[0]) && isDigit(time[1]) && isDigit(time[3]) && isDigit(time[4]);
    const int hour = isHHMM ? (time[0] - '0') * 10 + (time[1] - '0') : -1;
    const int minute = isHHMM ? (time[3] - '0') * 10 + (time[4] - '0') : -1;

    if (!isHHMM || hour > 23 || minute > 59) {
        spdlog::warn("Row {} was skipped because its time \"{}\" isn't a valid 24-hour HH:MM time.", lineNum, time);
        return ParsedRowResult::kInvalidTimeColumn;
    }

    // search for the timestring in the quote.
    const size_t timestringPos = toLower(splitRow[2]).find(toLower(splitRow[1]));
    if (timestringPos == std::string::npos) {
        spdlog::warn("Row {}'s timestring \"{}\" not found in quote. An error message will be rendered instead.", lineNum, splitRow[1]);
    }

    outRow.lineNum       = lineNum;
    outRow.hour          = hour;
    outRow.minute        = minute;
    outRow.time          = std::move(splitRow[0]);
    outRow.timestring    = std::move(splitRow[1]);
    outRow.quote         = std::move(splitRow[2]);
    outRow.title         = std::move(splitRow[3]);
    outRow.author        = std::move(splitRow[4]);
    outRow.timestringPos = timestringPos;

    return ParsedRowResult::kParsed;
}