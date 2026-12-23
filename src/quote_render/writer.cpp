#include "quote_render/writer.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cctype>
#include <limits>
#include <string>
#include <vector>

#define STB_TRUETYPE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_truetype.h"
#include "stb/stb_image_write.h"
#include "spdlog/spdlog.h"

#include "constants.hpp"
#include "quote_render/delimiter.hpp"
#include "utils.hpp"


ParsedRowResult Writer::ParseRow(const std::string& csvRow, const size_t& lineNum, const bool& includeCredits, Row& outRow)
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


InkExtent Writer::GetInkExtent(const Pen& pen, const std::string& text)
{
    Pen measuringPen = pen;
    ResetDelimCount();

    InkExtent ink;
    bool onFirstLine = true;
    const int noInk = std::numeric_limits<int>::min();
    int lineDescent = noInk; // stays noInk until a glyph on the current line is measured

    for (size_t i = 0; i < text.size(); )
    {
        int numBytes;
        int codepoint = decodeUTF8(text, i, numBytes);
        std::string currChar = text.substr(i, numBytes);
        i += numBytes;

        if (currChar == CharacterDelimiters().ENDOFLINE) {
            onFirstLine = false;
            lineDescent = noInk; // a new line starts
            continue;
        }

        // Text is split into lines and words before it's drawn, so spaces never reach FormatChar().
        if (currChar == " " || FormatChar(measuringPen, currChar).empty()) {
            continue;
        }

        BoundingBox glyphBox;
        stbtt_GetCodepointBitmapBox(measuringPen.font, codepoint, measuringPen.fontScale, measuringPen.fontScale, &glyphBox.topLeftX, &glyphBox.topLeftY, &glyphBox.bottomRightX, &glyphBox.bottomRightY);
        ink.ascent = std::max(ink.ascent, -glyphBox.topLeftY); // topLeftY is -n when the ink starts n px above the baseline
        ink.descent = std::max(ink.descent, glyphBox.bottomRightY); // bottomRightY is n when the ink ends n px below the baseline
        lineDescent = std::max(lineDescent, glyphBox.bottomRightY);
        if (onFirstLine) {
            ink.firstLineAscent = std::max(ink.firstLineAscent, -glyphBox.topLeftY);
        }
    }
    ink.lastLineDescent = (lineDescent == noInk) ? 0 : lineDescent; // can be negative, e.g. when the last line is only a dash

    ResetDelimCount();
    return ink;
}


int Writer::GetInkHeight(const Pen& pen, const std::string& wrappedLines)
{
    const InkExtent ink = GetInkExtent(pen, wrappedLines);
    const int lineCount = static_cast<int>(split(wrappedLines, '\n').size());


    // The first baseline is the first line's ink ascent below the top, and each line's baseline is one line height below the last.
    return ink.firstLineAscent + (lineCount - 1) * GetLineHeight(*pen.font, pen.fontScale) + ink.lastLineDescent;
}


WordExtent Writer::MeasureWord(Pen& pen, const std::string& word)
{
    WordExtent extent;
    for (size_t i = 0; i < word.size(); )
    {
        int numBytes;
        int codepoint = decodeUTF8(word, i, numBytes);
        std::string character = FormatChar(pen, word.substr(i, numBytes));
        i += numBytes;

        if (character.empty()) {
            continue;
        }

        BoundingBox glyphBox;
        stbtt_GetCodepointBitmapBox(pen.font, codepoint, pen.fontScale, pen.fontScale, &glyphBox.topLeftX, &glyphBox.topLeftY, &glyphBox.bottomRightX, &glyphBox.bottomRightY);

        // `DrawWord()` moves the pen right when a glyph's ink would start left of the bbox, which can only happen at the start of a line.
        const int drawX = static_cast<int>(std::lround(extent.advance)) + glyphBox.topLeftX;
        extent.inkLeftOverhang = std::max(extent.inkLeftOverhang, -drawX);

        extent.inkRight      = std::max(extent.inkRight, extent.advance + glyphBox.bottomRightX);
        extent.inkAscent     = std::max(extent.inkAscent, -glyphBox.topLeftY);
        extent.inkDescent    = std::max(extent.inkDescent, glyphBox.bottomRightY);
        extent.advance      += getAdvanceWidth(codepoint, *pen.font, pen.fontScale);
    }
    return extent;
}


int Writer::GetLineInkWidth(Pen& pen, const std::string& line)
{
    float x = 0.0f; // the pen's position, relative to the bbox's left edge
    int inkRight = 0;
    for (size_t i = 0; i < line.size(); )
    {
        int numBytes;
        int codepoint = decodeUTF8(line, i, numBytes);
        std::string character = FormatChar(pen, line.substr(i, numBytes));
        i += numBytes;

        if (character.empty()) {
            continue;
        }

        BoundingBox glyphBox;
        stbtt_GetCodepointBitmapBox(pen.font, codepoint, pen.fontScale, pen.fontScale, &glyphBox.topLeftX, &glyphBox.topLeftY, &glyphBox.bottomRightX, &glyphBox.bottomRightY);
        int drawX = static_cast<int>(std::lround(x)) + glyphBox.topLeftX;
        if (drawX < 0) {
            x -= drawX;
            drawX = 0;
        }

        inkRight = std::max(inkRight, drawX + (glyphBox.bottomRightX - glyphBox.topLeftX));
        x += getAdvanceWidth(codepoint, *pen.font, pen.fontScale);
    }
    return std::max(inkRight, static_cast<int>(std::ceil(x)));
}


void Writer::ResizeCreditBbox(const std::string& wrappedLines)
{
    const int inkHeight = GetInkHeight(pen, wrappedLines); // (also resets the delimiter counts)

    int longestLineWidth = 0;
    for (const std::string& line : split(wrappedLines, '\n'))
    {
        longestLineWidth = std::max(longestLineWidth, GetLineInkWidth(pen, line));
    }

    ResetDelimCount();
    
    bbox.topLeftX = bbox.bottomRightX - longestLineWidth;
    bbox.topLeftY = bbox.bottomRightY - inkHeight;
}


std::string Writer::FormatChar(Pen& pen, std::string character)
{
    if (pen.pendingEscape) {
        pen.pendingEscape = false;
    } else if (character == CharacterDelimiters().ENDOFLINE) {
        return ""; // \n dealt with in Writer::FormatWord()
    } else if (character == "\\") {
        pen.pendingEscape = true;
        character = "";
    } else if (auto* delim = FindDelimiter(character)) {
        ++delim->count;
        character = "";
    }

    const bool italicActive = GetDelimiter(DelimiterType::Italic).count % 2 == 1;
    const bool boldActive = GetDelimiter(DelimiterType::Bold).count % 2 == 1;
    const bool timeActive = GetDelimiter(DelimiterType::Time).count % 2 == 1;

    if (italicActive) {
        pen.font = boldActive || timeActive ? &fonts.italicBold : &fonts.italic;
        pen.color = timeActive || textType == CREDITS ? TIME_COLOR : QUOTE_COLOR;
    } else if (boldActive) {
        pen.font = &fonts.bold;
        pen.color = timeActive ? TIME_COLOR : QUOTE_COLOR;
    } else if (timeActive) { // TODO: make this the first check since it's the 2nd most likely option (1st is the last else branch. this is like 0.0001% faster)
        pen.font = &fonts.bold;
        pen.color = TIME_COLOR;
    } else {
        pen.font = &fonts.regular;
        pen.color = (textType == CREDITS) ? TIME_COLOR : QUOTE_COLOR;
    }
    
    return character;
}


void Writer::FormatWord(Pen& pen, std::string word, std::string& lines, float wordLength)
{
    size_t pos = 0;
    size_t newlineCount = 0;
    static const std::string& eolDelim = CharacterDelimiters().ENDOFLINE;

    // replace literal "\" and "n" strings from the CSV with a proper EOL character (U+000A).
    while ((pos = word.find("\\n", pos)) != std::string::npos)
    {
        word.replace(pos, 2, eolDelim);
        ++pos;
    }
    
    pos = 0;
    while ((pos = word.find(eolDelim, pos)) != std::string::npos)
    {
        pos += eolDelim.size();
        ++newlineCount;
    }
 
    if (newlineCount > 0) {
        pen.x = bbox.topLeftX;
        for (size_t i = 0; i < newlineCount; ++i)
        {
            pen.y += GetLineHeight(*pen.font, pen.fontScale);
        }
    }
    
    if (pen.x + wordLength > bbox.bottomRightX) {
        pen.x = bbox.topLeftX;
        pen.y += GetLineHeight(*pen.font, pen.fontScale);
        lines += eolDelim + word;
    } else {
        lines += (!lines.empty()) ? " " + word : word;
    }
}


std::string Writer::WrapText(Pen& pen)
{
    std::string wrapped_lines = "";
    std::vector<std::string> words = split(text, ' ');

    // pen.y tracks the top of the current line. As in `DrawInBBox()`, each line's baseline is the first
    // line's ink ascent below that, so the first line's ink starts right at the bbox's top.
    // With credits below, the last baseline must stay one `GetCreditGap()` above the bbox's bottom.
    const int creditGap = reserveLineGap ? GetCreditGap(pen, GetInkExtent(pen, text)) : 0;
    int firstLineAscent = 0; // the tallest ink above the first line's baseline, so far
    int lineDescent = 0; // the deepest ink below the current line's baseline


    for (size_t i = 0; i < words.size(); ++i)
    {
        const std::string& currWord = words[i];
        const WordExtent wordInk = MeasureWord(pen, currWord);

        // A single word's ink cannot be wider than the bbox.
        if (bbox.topLeftX + wordInk.inkLeftOverhang + wordInk.inkRight > bbox.bottomRightX) {
            pen.x = bbox.topLeftX;
            pen.y = bbox.topLeftY;
            return "";
        }

        // Move the word to a new line if its ink would pass the bbox's right edge.
        const int lineTop = pen.y;
        FormatWord(pen, currWord, wrapped_lines, wordInk.inkRight);
        if (pen.y != lineTop) {
            lineDescent = 0;
        }

        if (pen.x == bbox.topLeftX) {
            pen.x += wordInk.inkLeftOverhang; // as `DrawWord()` does when a line's first glyph's ink starts left of the bbox
        }

        // Reduce font size if the current line's ink reaches past the bottom of the bbox
        if (pen.y == bbox.topLeftY) {
            firstLineAscent = std::max(firstLineAscent, wordInk.inkAscent);
        }
        lineDescent = std::max(lineDescent, wordInk.inkDescent);
        if (pen.y + firstLineAscent + std::max(lineDescent, creditGap) > bbox.bottomRightY) {
            pen.x = bbox.topLeftX;
            pen.y = bbox.topLeftY;
            return "";
        }

        pen.x += wordInk.advance;

        // Add the length of a space after each word (except for the last)
        if (i != words.size() - 1) {
            pen.x += getAdvanceWidth(' ', *pen.font, pen.fontScale);
        }
    }

    return wrapped_lines;
}


float Writer::FindOptimalPixelHeight(std::string& wrappedLines)
{
    float min = MIN_PIXEL_HEIGHT, max = MAX_PIXEL_HEIGHT;
    float optimalPixelHeight = 0.0f;
    Pen tempPen = this->pen;
    tempPen.font = &fonts.regular;

    // Binary search to find the most optimal font scale.
    while (min <= max)
    {
        ResetDelimCount();
        tempPen.x = bbox.topLeftX;
        tempPen.y = bbox.topLeftY;
        float mid = std::floor(min + (max - min) / 2);
        tempPen.fontScale = stbtt_ScaleForPixelHeight(&fonts.regular, mid);
        
        std::string wrappedText = WrapText(tempPen);
        if (!wrappedText.empty()) {
            // Text fits; try a larger font scale
            optimalPixelHeight = mid;
            min = mid + 1;
            wrappedLines = wrappedText;
        } else {
            max = mid - 1; // Text didn't fit
        }
    }

    if (optimalPixelHeight > 0 && wrappedLines.size() > 0) {
        return optimalPixelHeight;
    }
    
    return 0; // text can't fit in the bbox, error message should be printed
}


void Writer::DrawWord(std::vector<unsigned char>& image, std::string word, bool isLast)
{
    for (size_t i = 0; i < word.length(); )
    {
        int numBytes;
        int codepoint = decodeUTF8(word, i, numBytes);
        std::string currChar = word.substr(i, numBytes);
        std::string currCharacter = FormatChar(pen, currChar);

        i += numBytes; 
        if (currCharacter.empty()) {
            continue;
        }
        
        // We get a bbox around a glyph's rendered ink, relative to the its origin
        // (which is the pen's x and y coord). pen.x/pen.y track where the cursor is
        // on the image. Specifically, pen.y tracks where the glyph's baseline is on
        // the image. Example for glyph 'A':
        //  glyphBox.topLeftX  = 1      // ink starts 1px right of the origin
        //  glyphBox.topLeftY  = -18    // ink starts 18px above the baseline
        //  glyphBox.bottomRightX = 15
        //  glyphBox.bottomRightY = 0   // ink ends right at the baseline (for
        //  something like 'j' this would be negative.)
        BoundingBox glyphBox;
        stbtt_GetCodepointBitmapBox(pen.font, codepoint, pen.fontScale, pen.fontScale, &glyphBox.topLeftX, &glyphBox.topLeftY, &glyphBox.bottomRightX, &glyphBox.bottomRightY); // rasterize glyph c

        // (drawX, drawY) is the coordinate on the image where the top-left of the glyph's bbox should be placed.
        int drawX = static_cast<int>(std::lround(pen.x)) + glyphBox.topLeftX;
        int drawY = pen.y + glyphBox.topLeftY;

        // Handle the case when a glyph's ink starts outside the left of or above the image's bounding box.
        // Necessary since glyphWidth and glyphHeight can be negative.
        if (drawX < bbox.topLeftX) {
            int shiftX = bbox.topLeftX - drawX;
            pen.x += shiftX; // move the pen right so that the glyph fits.
            drawX += shiftX;
        }

        if (drawY < bbox.topLeftY) {
            int shiftY = bbox.topLeftY - drawY;
            pen.y += shiftY; // move the pen down so that the glyph fits.
            drawY += shiftY;
        }

        // Make a temporary buffer for the rasterized glyph, then copy it onto the image (aka blitting).
        int glyphWidth = glyphBox.bottomRightX - glyphBox.topLeftX;
        int glyphHeight = glyphBox.bottomRightY - glyphBox.topLeftY;
        std::vector<unsigned char> glyphBuf(glyphWidth * glyphHeight, 0);
        stbtt_MakeCodepointBitmap(pen.font, glyphBuf.data(), glyphWidth, glyphHeight, glyphWidth, pen.fontScale, pen.fontScale, codepoint);

        // Clip the glyph to its bbox
        const int colStart = std::max(0, bbox.topLeftX - drawX);
        const int colEnd   = std::min(glyphWidth, bbox.bottomRightX - drawX);
        const int rowStart = std::max(0, bbox.topLeftY - drawY);
        const int rowEnd   = std::min(glyphHeight, bbox.bottomRightY - drawY);
        const int color    = pen.color;

        for (int row = rowStart; row < rowEnd; ++row)
        {
            const unsigned char* glyphRow = glyphBuf.data() + row * glyphWidth; // this row of the glyph
            unsigned char* imageRow = image.data() + (drawY + row) * SCREEN_WIDTH + drawX; // where `glyphRow` lands on the image

            for (int col = colStart; col < colEnd; ++col)
            {
                // use linear interpolation between two colors, weighted by an alpha value to determine the pixel's color.
                // Alpha compositing is generally: result = foreground * alpha + background * (1 - alpha)
                // alpha is usually normalized to [0, 1] but we are using 8-bit space here (reduced to 4-bit when the image is
                // displayed to an EPD), so we use a range of [0, 255] instead. 
                // glyphPixel (0-255) plays the role of alpha * 255.
                // (255 - glyphPixel) plays the role of (1 - alpha) * 255
                // dividing the sum by 255 at the end normalizes it to [0, 255].
                const int glyphPixel = glyphRow[col];
                imageRow[col] = static_cast<unsigned char>((color * glyphPixel + imageRow[col] * (255 - glyphPixel)) / 255);
            }
        }

        pen.x += getAdvanceWidth(codepoint, *pen.font, pen.fontScale);
    }
        
    // Add the length of a space after each word (except for the last)
    if (!isLast) {
        pen.x += getAdvanceWidth(' ', *pen.font, pen.fontScale);
    }

    // Reset delimiters whose wrapping is complete.
    for (Delimiter &delim : charDelimiters)
    {
        if (delim.count == 2) {
            delim.count = 0;
            pen.font = &fonts.regular;
        }
    }
}


std::string Writer::LayoutInBBox(const Row& row)
{
    // wrap the timestring with "|" so that it can be found again when writing the quote.
    if (textType == QUOTE) {
        WrapTimestring(row, text);
    }

    std::string wrappedLines;
    float optimalPixelHeight = FindOptimalPixelHeight(wrappedLines);
    if (optimalPixelHeight == 0) {
        const std::string errMsg = std::format("Text starting with \"{}...\" cannot fit inside of its bbox.", text.substr(0,50));
        spdlog::warn("{}", errMsg);
        text = std::format("*Error*: {}", errMsg);
        optimalPixelHeight = FindOptimalPixelHeight(wrappedLines);
    }
    pen.fontScale = stbtt_ScaleForPixelHeight(&fonts.regular, optimalPixelHeight);

    // Shrink credit bbox around credit text to maximize quote bbox's size.
    if (textType == CREDITS) {
        ResizeCreditBbox(wrappedLines);
    }

    return wrappedLines;
}


void Writer::DrawInBBox(std::vector<unsigned char>& image, const std::string& wrappedLines)
{

    ResetDelimCount();
    MovePen(bbox.topLeftX, bbox.topLeftY);
    pen.y += GetInkExtent(pen, wrappedLines).firstLineAscent;

    for (const std::string& line : split(wrappedLines, '\n'))
    {
        pen.x = bbox.topLeftX;
        std::vector<std::string> words = split(line, ' ');

        for (size_t i = 0; i < words.size(); ++i)
        {
            bool isLastWord = (i == words.size() - 1);
            DrawWord(image, words[i], isLastWord);
        }
        
        pen.y += GetLineHeight(*pen.font, pen.fontScale); // move to the next line and continue drawing
    }

    MovePen(bbox.topLeftX, bbox.topLeftY);
    ResetDelimCount();
}


std::vector<unsigned char> Writer::RenderQuote(const Row& row, const bool& includeCredits)
{
    std::vector<unsigned char> image(SCREEN_WIDTH * SCREEN_HEIGHT, BG_COLOR);
    pen.font = &fonts.regular;

    // Leave some room around the screen so that text isn't written right up to its edges.
    const float SCALE_MULTIPLIER = 0.99f;
    BoundingBox quoteBBox;
    quoteBBox.topLeftX      = static_cast<int>(std::floor(SCREEN_WIDTH - SCREEN_WIDTH * SCALE_MULTIPLIER));
    quoteBBox.topLeftY      = static_cast<int>(std::floor(SCREEN_HEIGHT - SCREEN_HEIGHT * SCALE_MULTIPLIER));
    quoteBBox.bottomRightX  = static_cast<int>(std::floor(SCREEN_WIDTH * SCALE_MULTIPLIER));
    quoteBBox.bottomRightY  = static_cast<int>(std::floor(SCREEN_HEIGHT * SCALE_MULTIPLIER));

    // Lay out the title of the quote's book and its author in the bottom right corner. They're drawn
    // after the quote, once the quote has been centered vertically in the space above them.
    BoundingBox creditBBox;
    std::string creditText, creditLines;
    float creditFontScale = 0.0f;

    if (includeCredits) {
        textType            = CREDITS;
        pen.color           = CREDIT_COLOR;
        text                = "_" + row.title + "_, " + "\n" + row.author; // e.g. "_Dune_, \nFrank Herbert"
        bbox.topLeftX       = static_cast<int>(std::floor(SCREEN_WIDTH * 0.45)); // scale credit's bbox down to bottom right of screen
        bbox.topLeftY       = static_cast<int>(std::floor(SCREEN_HEIGHT * 0.85));
        bbox.bottomRightX   = static_cast<int>(std::floor(SCREEN_WIDTH * SCALE_MULTIPLIER));
        bbox.bottomRightY   = static_cast<int>(std::floor(SCREEN_HEIGHT * SCALE_MULTIPLIER));
        
        creditLines            = LayoutInBBox(row);
        creditText             = text; // `LayoutInBBox()` may have replaced it with an error message
        creditBBox             = bbox;
        creditFontScale        = pen.fontScale;
        quoteBBox.bottomRightY = creditBBox.topLeftY; // the quote's fit leaves one GetCreditGap() above the credits
    }

    textType        = QUOTE;
    pen.color       = QUOTE_COLOR;
    text            = row.quote;
    bbox            = quoteBBox;
    reserveLineGap  = includeCredits;

    const std::string quoteLines = LayoutInBBox(row);
    reserveLineGap = false;

    // Shrink the quote's bbox to its ink, then find how much space is left below it: down to one
    // GetCreditGap() below its last baseline when there are credits, or to the bottom of the screen.
    const InkExtent quoteInk = GetInkExtent(pen, quoteLines);
    bbox.bottomRightY = bbox.topLeftY + GetInkHeight(pen, quoteLines);
    const int lastBaseline = bbox.bottomRightY - quoteInk.lastLineDescent;
    const int spareHeight = std::max(0, includeCredits ? creditBBox.topLeftY - GetCreditGap(pen, quoteInk) - lastBaseline : quoteBBox.bottomRightY - bbox.bottomRightY);

    // Center the quote vertically in the space above the credits by splitting the spare space evenly
    // above and below it. The credits stay in the bottom right corner.
    const int quoteShift = spareHeight / 2;
    bbox.topLeftY += quoteShift;
    bbox.bottomRightY += quoteShift;
    DrawInBBox(image, quoteLines);

    if (includeCredits) {
        textType                = CREDITS;
        pen.color               = CREDIT_COLOR;
        text                    = creditText;
        bbox                    = creditBBox;
        pen.fontScale           = creditFontScale;

        DrawInBBox(image, creditLines);
    }

    return image;
}
