// Tests to validate that the quotes CSV file is formatted properly and isn't
// missing any info.

#include <format>
#include <fstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "spdlog/spdlog.h"

#include "quote_render/writer.hpp"
#include "utils.hpp"


namespace {

constexpr const char* CSV_PATH = "share/quotes.csv"; // relative path to the CSV.
constexpr const char* EXPECTED_HEADER = "time|timestring|quote|title|author";
constexpr size_t EXPECTED_COLUMNS = 5;
constexpr const char* COLUMN_NAMES[] = {"time", "timestring", "quote", "title", "author"};


// Stores a line from the CSV and info needed to test its validity against
// itself and other rows.
struct CsvLine {
    std::string text;   // The full row from the CSV.
    size_t lineNum = 0; // The line in the CSV that the row was read from
    Row parsedLine;     // The parsed version of the line.
    ParsedRowResult result = ParsedRowResult::kParsed; // Stores whether or not the line could be parsed.
};


// Removes the carriage return character (`'\r'`) that is present at the end of
// every line in the CSV.
std::string RemoveCarriageReturn(std::string text)
{
    std::erase(text, '\r');
    return text;
}

} // namespace


// Reads the CSV once and populates a `CsvLine` struct for each line in the CSV.
class QuotesCsv : public ::testing::Test {
protected:
    static void SetUpTestSuite()
    {
        // These tests report invalid rows, but `ParseRow()` also logs a warning for
        // each invalid row, which we don't need here.
        spdlog::set_level(spdlog::level::off);

        path = projectPath(CSV_PATH);
        std::ifstream file(path);
        opened = file.is_open();
        if (!opened) {
            return;
        }

        std::string text;
        hasHeader = static_cast<bool>(std::getline(file, text));
        header = RemoveCarriageReturn(text);

        size_t lineNum = 1;
        while (std::getline(file, text))
        {
            CsvLine line;
            line.lineNum = ++lineNum;
            line.text = RemoveCarriageReturn(text);
            line.result = Writer::ParseRow(line.text, line.lineNum, line.parsedLine);
            lines.push_back(std::move(line));
        }
    }

    // Validates that the CSV could be opened and has a valid header.
    void SetUp() override
    {
        ASSERT_TRUE(opened) << "Could not open the CSV at " << path << ".";
        ASSERT_TRUE(hasHeader) << "CSV file at " << path << " is empty or missing its header.";
    }

    static inline std::string path;
    static inline bool opened = false;
    static inline bool hasHeader = false;
    static inline std::string header;
    static inline std::vector<CsvLine> lines;
};


// Verify that the first line is the header.
TEST_F(QuotesCsv, HeaderIsCorrect)
{
    EXPECT_EQ(header, EXPECTED_HEADER) << "The CSV's first line should be its header.";
}


// Verify that all rows have the same number of columns as the header.
TEST_F(QuotesCsv, NumberOfColumns)
{
    for (const CsvLine& line : lines)
    {
        if (line.result == ParsedRowResult::kInvalidColumnCount) {
            ADD_FAILURE() << "Row " << line.lineNum << " has " << split(line.text, '|').size() << " columns. Expected " << EXPECTED_COLUMNS << ".";
        }
    }
}


// Verify that every row has a non-empty string in the `timestring`, `quote`, `title`, and `author` columns.
//
// Note: The format of the string in the `time` column is validated in a separate test.
TEST_F(QuotesCsv, NoMissingValues)
{
    for (const CsvLine& line : lines)
    {
        if (line.result == ParsedRowResult::kContainsEmptyString) {
            const std::vector<std::string> columns = split(line.text, '|');
            std::string missing;
            for (size_t i = 1; i < columns.size(); ++i)
            {
                if (columns[i].empty()) {
                    missing += (missing.empty() ? "" : ", ") + std::string(COLUMN_NAMES[i]);
                }
            }
            ADD_FAILURE() << "Row " << line.lineNum << " is missing values for " << missing << ".";
        }
    }
}


// Verify that all strings in the `time` column use the exact 24-hour HH:MM format (00:00–23:59).
TEST_F(QuotesCsv, TimeFormat)
{
    for (const CsvLine& line : lines)
    {
        if (line.result == ParsedRowResult::kInvalidTimeColumn) {
            ADD_FAILURE() << "Row " << line.lineNum << "'s time column \"" << split(line.text, '|')[0] << "\" is not in the expected 24-hour \"HH:MM\" format.";
        }
    }
}


// Verify that every minute of the day has at least one quote.
TEST_F(QuotesCsv, EveryMinuteHasAQuote)
{
    std::vector<bool> hasQuote(24 * 60, false); // indexed by (hour * 60 + minute)
    for (const CsvLine& line : lines)
    {
        if (line.result == ParsedRowResult::kParsed) {
            hasQuote[line.parsedLine.hour * 60 + line.parsedLine.minute] = true;
        }
    }

    std::string missing;
    for (size_t minute = 0; minute < hasQuote.size(); ++minute)
    {
        if (!hasQuote[minute]) {
            missing += std::format("{}{:02}:{:02}", missing.empty() ? "" : ", ", minute / 60, minute % 60);
        }
    }

    if (!missing.empty()) {
        ADD_FAILURE() << "Minutes without a quote: " << missing;
    }
}


// Verify that the each row's time is the same as the previous row's time or the next minute.
TEST_F(QuotesCsv, TimesInOrder)
{
    const CsvLine* previousLine = nullptr;

    for (const CsvLine& line : lines)
    {
        // Invalid rows are tested separately. Skip them to avoid cascading errors.
        if (line.result != ParsedRowResult::kParsed) {
            previousLine = nullptr;
            continue;
        }

        if (previousLine != nullptr) {
            const int previousMinute = previousLine->parsedLine.hour * 60 + previousLine->parsedLine.minute;
            const int currentMinute = line.parsedLine.hour * 60 + line.parsedLine.minute;

            if (currentMinute != previousMinute && currentMinute != previousMinute + 1) {
                ADD_FAILURE() << "Row " << line.lineNum << "has an invalid time: " << line.parsedLine.time << " is not the same as or the next minute after " << previousLine->parsedLine.time;
            }
        }

        previousLine = &line;
    }
}


// Verify that each timestring is a case-insensitive substring of its quote.
TEST_F(QuotesCsv, TimestringInQuote)
{
    for (const CsvLine& line : lines)
    {
        if (line.result != ParsedRowResult::kParsed) {
            continue; // invalid rows are tested separately
        }

        if (line.parsedLine.timestringPos == std::string::npos) {
            ADD_FAILURE() << "Row " << line.lineNum << " has a missing or mismatched timestring. " << "Expected to find: \"" << line.parsedLine.timestring << "\"";
        }
    }
}
