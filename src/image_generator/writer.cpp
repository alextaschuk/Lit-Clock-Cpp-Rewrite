#include "image_generator/writer.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cctype>
#include <string>
#include <vector>

#define STB_TRUETYPE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_truetype.h"
#include "stb/stb_image_write.h"
#include "spdlog/spdlog.h"

#include "constants.hpp"
#include "image_generator/delimiter.hpp"
#include "utils.hpp"


int Writer::SerializeRow(const std::string& csvRow, const size_t& lineNum, Row& outRow)
{
    std::string line = csvRow;
    std::erase(line, '\r'); // remove carriage return from the end of the row

    // validate that the row has exactly 5 columns
    std::vector<std::string> splitRow = split(line, '|');
    if (splitRow.size() != 5) {
        spdlog::warn("Row {} was skipped because it has {} columns instead of 5.", lineNum, splitRow.size());
        return 1;
    }

    // validate that every column stores a non-empty string
    static constexpr const char* columnNames[] = {"time","timestring", "quote", "title", "author"};
    std::string missing;
    for (size_t i = 1; i < splitRow.size(); ++i)
    {
        if (splitRow[i].empty())
            missing += (missing.empty() ? "" : ", ") + std::string(columnNames[i]);
    }
    if (!missing.empty()) {
        spdlog::warn("Row {} was skipped because it is missing values for {}.", lineNum, missing);
        return 3;
    }

    // validate that the time column is in the 24-hour HH:MM format (between 00:00-23:59)
    const std::string& time = splitRow[0];
    auto isDigit = [](char c) { return c >= '0' && c <= '9'; };
    const bool isHHMM = time.size() == 5 && time[2] == ':' && isDigit(time[0]) && isDigit(time[1]) && isDigit(time[3]) && isDigit(time[4]);
    const int hour = isHHMM ? (time[0] - '0') * 10 + (time[1] - '0') : -1;
    const int minute = isHHMM ? (time[3] - '0') * 10 + (time[4] - '0') : -1;

    if (!isHHMM || hour > 23 || minute > 59) {
        spdlog::warn("Row {} was skipped because its time \"{}\" isn't a valid HH:MM time.", lineNum, time);
        return 2;
    }

    outRow.lineNum     = lineNum;
    outRow.hour        = hour;
    outRow.minute      = minute;
    outRow.time        = std::move(splitRow[0]);
    outRow.timestring  = std::move(splitRow[1]);
    outRow.quote       = std::move(splitRow[2]);
    outRow.title       = std::move(splitRow[3]);
    outRow.author      = std::move(splitRow[4]);

    return 0;
}


int Writer::GetInkAscent(const std::string& text)
{
    Pen measuringPen = pen;
    ResetDelimCount();

    int ascent = 0;
    for (size_t i = 0; i < text.size(); )
    {
        int numBytes;
        int codepoint = decodeUTF8(text, i, numBytes);
        std::string currChar = text.substr(i, numBytes);
        i += numBytes;

        // Text is split into lines and words before it's drawn, so spaces and newlines never reach FormatChar().
        if (currChar == " " || currChar == CharacterDelimiters().ENDOFLINE)
            continue;

        if (FormatChar(measuringPen, currChar).empty())
            continue; // a delimiter or escape character, which isn't drawn

        BoundingBox glyphBox;
        stbtt_GetCodepointBitmapBox(measuringPen.font, codepoint, measuringPen.fontScale, measuringPen.fontScale, &glyphBox.topLeftX, &glyphBox.topLeftY, &glyphBox.bottomRightX, &glyphBox.bottomRightY);
        ascent = std::max(ascent, -glyphBox.topLeftY); // topLeftY is -n when the ink starts n px above the baseline
    }

    ResetDelimCount();
    return ascent;
}


float Writer::GetLineWidth(Pen& pen, const std::string& line)
{
    if (line.size() == 0)
        return 0;

    float lineWidth = 0.0f;
    for (size_t i = 0; i < line.size(); )
    {
        int numBytes;
        int codepoint = decodeUTF8(line, i, numBytes);
        std::string currChar = line.substr(i, numBytes);
        std::string character = ""; // TODO: change currChar to output param in FormatChar

        character = FormatChar(pen, currChar);
        i += numBytes;

        if (character.empty())
            continue;

        lineWidth += getAdvanceWidth(codepoint, *pen.font, pen.fontScale);
    }
    return lineWidth;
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

        if (character.empty())
            continue;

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
    int linesHeight = 0, longestLineWidth = 0;
    for (const std::string& line : split(wrappedLines, '\n'))
    {
        linesHeight += GetLineHeight(*pen.font, pen.fontScale);
        longestLineWidth = std::max(longestLineWidth, GetLineInkWidth(pen, line));
    }
    
    bbox.topLeftX = bbox.bottomRightX - longestLineWidth;
    bbox.topLeftY = bbox.bottomRightY - linesHeight;
}


std::string Writer::FormatChar(Pen& pen, std::string character)
{
    if (pen.pendingEscape)
        pen.pendingEscape = false;
    else if (character == CharacterDelimiters().ENDOFLINE)
        return ""; // \n dealt with in Writer::FormatWord()
    else if (character == "\\")
    {
        pen.pendingEscape = true;
        character = "";
    }
    else if (auto* delim = FindDelimiter(character))
    {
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
    } else if (timeActive) {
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
 
    if (newlineCount > 0)
    {
        pen.x = bbox.topLeftX;
        for (size_t i = 0; i < newlineCount; ++i) 
            pen.y += GetLineHeight(*pen.font, pen.fontScale);
    }
    
    if (pen.x + wordLength > bbox.bottomRightX) {
        pen.x = bbox.topLeftX;
        pen.y += GetLineHeight(*pen.font, pen.fontScale);
        lines += eolDelim + word;
    } else
        lines += (!lines.empty()) ? " " + word : word;
}


std::string Writer::WrapText(Pen& pen)
{
    std::string wrapped_lines = "";
    std::vector<std::string> words = split(text, ' ');

    for (size_t i = 0; i < words.size(); ++i)
    {
        const std::string& currWord= words[i];
        float currWordLength = GetLineWidth(pen, currWord);

        // A single word cannot be longer than the bbox's width.
        if (currWordLength >= bbox.bottomRightX - bbox.topLeftX)
        {
            pen.x = bbox.topLeftX;
            pen.y = bbox.topLeftY;
            return "";
        }

        if (i != words.size() - 1) // Add the length of a space after each word (except for the last)
            currWordLength += getAdvanceWidth(' ', *pen.font, pen.fontScale);

        FormatWord(pen, currWord, wrapped_lines, currWordLength);
        pen.x += currWordLength;

        int lineHeight = GetLineHeight(*pen.font, pen.fontScale);
        if (pen.y + lineHeight > bbox.bottomRightY)
        { // Current wrapping writes past text's bbox. Need to reduce font size.
            pen.x = bbox.topLeftX;
            pen.y = bbox.topLeftY;
            return "";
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
        if (!wrappedText.empty()) { // Text fits, try a larger font scale
            optimalPixelHeight = mid;
            min = mid + 1;
            wrappedLines = wrappedText;
        } else
            max = mid - 1; // Text didn't fit
    }

    if (optimalPixelHeight > 0 && wrappedLines.size() > 0)
        return optimalPixelHeight;
    
    return 0; // text doesn't fit in bbox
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
        if (currCharacter.empty())
            continue;
        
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
        if (drawX < bbox.topLeftX)
        {
            int shiftX = bbox.topLeftX - drawX;
            pen.x += shiftX; // move the pen right so that the glyph fits.
            drawX += shiftX;
        }

        if (drawY < bbox.topLeftY)
        {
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
        
    if (!isLast) // Add the length of a space after each word (except for the last)
        pen.x += getAdvanceWidth(' ', *pen.font, pen.fontScale);

    for (Delimiter &delim : charDelimiters)
    { // Reset delimiters whose wrapping is complete.
        if (delim.count == 2) {
            delim.count = 0;
            pen.font = &fonts.regular;
        }
    }
}


void Writer::WriteInBBox(std::vector<unsigned char>& image, const Row& row)
{
    // Wrap the timestring with "|" so that it can be found again when writing the quote.
    // If the timestring isn't found, write an error message instead.
    if (textType == QUOTE)
        WrapTimestring(row, text);

    std::string wrappedLines;
    float optimalPixelHeight = FindOptimalPixelHeight(wrappedLines);
    if (optimalPixelHeight == 0)
    {
        const std::string errMsg = std::format("Text starting with \"{}...\" cannot fit inside of its bbox.", text.substr(0,50));
        spdlog::warn("{}", errMsg);
        text = std::format("*Error*: {}", errMsg);
        optimalPixelHeight = FindOptimalPixelHeight(wrappedLines);
    }
    pen.fontScale = stbtt_ScaleForPixelHeight(&fonts.regular, optimalPixelHeight);

    if (textType == CREDITS)
        ResizeCreditBbox(wrappedLines); // Resize the credit bbox to optimize the quote bbox's size.

    ResetPen(bbox.topLeftX, bbox.topLeftY); // move the pen to its starting position.
    ResetDelimCount();

    pen.y += GetInkAscent(wrappedLines);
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

    ResetPen(bbox.topLeftX, bbox.topLeftY);
    ResetDelimCount();
}


std::vector<unsigned char> Writer::GenerateQuoteImage(const Row& row, const bool& includeCredits)
{
    std::vector<unsigned char> image(SCREEN_WIDTH * SCREEN_HEIGHT, BG_COLOR);
    pen.font = &fonts.regular;

    // Leave some room around the screen so that text isn't written right up to its edges.
    const float SCALE_MULTIPLIER = 0.99f;
    BoundingBox quoteBBox;
    quoteBBox.topLeftX      =  static_cast<int>(std::floor(SCREEN_WIDTH - SCREEN_WIDTH * SCALE_MULTIPLIER));
    quoteBBox.topLeftY      = static_cast<int>(std::floor(SCREEN_HEIGHT - SCREEN_HEIGHT * SCALE_MULTIPLIER));
    quoteBBox.bottomRightX  = static_cast<int>(std::floor(SCREEN_WIDTH * SCALE_MULTIPLIER));
    quoteBBox.bottomRightY  = static_cast<int>(std::floor(SCREEN_HEIGHT * SCALE_MULTIPLIER));

    if (includeCredits)
    { // draw the title of the quote's book and its author
        textType            = CREDITS;
        pen.color           = CREDIT_COLOR;
        text                = "_" + row.title + "_, " + "\n" + row.author; // e.g. "_Dune_, \nFrank Herbert"
        bbox.topLeftX       = static_cast<int>(std::floor(SCREEN_WIDTH * 0.45)); // scale credit's bbox down to bottom right of screen
        bbox.topLeftY       = static_cast<int>(std::floor(SCREEN_HEIGHT * 0.85));
        bbox.bottomRightX   = static_cast<int>(std::floor(SCREEN_WIDTH * SCALE_MULTIPLIER));
        bbox.bottomRightY   = static_cast<int>(std::floor(SCREEN_HEIGHT * SCALE_MULTIPLIER));
        
        WriteInBBox(image, row);
        quoteBBox.bottomRightY = static_cast<int>(std::floor(bbox.topLeftY * SCALE_MULTIPLIER));
    }

    textType    = QUOTE;
    pen.color   = QUOTE_COLOR;
    text        = row.quote;
    bbox        = quoteBBox;

    WriteInBBox(image, row);
    return image;
}
