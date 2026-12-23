#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "spdlog/spdlog.h"
#include "stb/stb_truetype.h"

#include "delimiter.hpp"
#include "utils.hpp"


// How far some text's ink reaches above and below its baselines, in pixels.
struct InkExtent {
    int ascent = 0;             // The height of the tallest glyph's ink above its baseline.
    int descent = 0;            // The depth of the deepest glyph's ink below its baseline.
    int firstLineAscent = 0;    // The height of the tallest ink above the first line's baseline.
    int lastLineDescent = 0;    // The depth of the deepest ink below the last line's baseline (negative if it all ends above it).
};


// How much room a word takes up (in pixels) when it's drawn, measured from the pen's position before the word.
struct WordExtent {
    float advance = 0.0f;       // How far the pen moves after drawing the word (not counting a space after it).
    float inkRight = 0.0f;      // Where the word's ink ends on the right.
    int inkLeftOverhang = 0;    // How far the word's ink starts left of the pen (0 if it doesn't).
    int inkAscent = 0;          // The height of the word's tallest ink pixel above the baseline.
    int inkDescent = 0;         // The depth of the word's deepest ink pixel below the baseline.
};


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


// Defines a box to constrain where a string of text may be written on an image.
struct BoundingBox {
    int topLeftX = 0;
    int topLeftY = 0;
    int bottomRightX = 0;
    int bottomRightY = 0;
};


// Stores all of the fonts that may be used and their raw byte buffers.
struct Fonts {
    // The font used to draw non-timestring text in a quote.
    std::vector<unsigned char> regularBuf;
    stbtt_fontinfo regular;

    // The standard font with a bold weight.
    std::vector<unsigned char> boldBuf;
    stbtt_fontinfo bold;

    // The standard font with an italic weight.
    std::vector<unsigned char> italicBuf;
    stbtt_fontinfo italic;

    // The standard font with a italic-bold weight.
    std::vector<unsigned char> italicBoldBuf;
    stbtt_fontinfo italicBold;

    // The font to write a quote's credits with. 
    // Not used, but available if a different font should be used for a quote's
    // credits.
    std::vector<unsigned char> creditBuf;
    stbtt_fontinfo credit;
};


// Tells the pen if it is writing a quote or a quote's credits.
enum TextType {
    QUOTE,
    CREDITS // Author and book title
};

// Stores information used to write a glyph on an image. It tracks where on the
// image the glyph should be written, the font used to write the glyph, the
// font's scale, and the color of the glyph.
struct Pen {
    const stbtt_fontinfo* font = nullptr;
    float fontScale; // Value used to convert from font units to pixel units
    short int color = 128; // Grayscale value (0-255) to draw text with.
    float x = 0; // X coordinate of the pen's position on the image.
    int y = 0; // Y coordinate of the pen's position on the image.
    
    // TODO: make static and move to FormatChar
    bool pendingEscape = false; // Insert a backslash before a delimiter to treat it as a normal character.
};


class Writer {
  public:
    Writer() {
        try {
            InitFont(projectPath("/share/fonts/Bookerly.ttf"), fonts.regularBuf, fonts.regular);
            InitFont(projectPath("/share/fonts/Bookerly-Italic.ttf"), fonts.italicBuf, fonts.italic);
            InitFont(projectPath("/share/fonts/Bookerly-Bold.ttf"), fonts.boldBuf, fonts.bold);
            InitFont(projectPath("/share/fonts/Bookerly-Bold-Italic.ttf"), fonts.italicBoldBuf, fonts.italicBold);
        } catch (const std::runtime_error& e) {
            spdlog::critical("Failed to initialize a font: {}", e.what());
            exit(0);
        }
    }

    BoundingBox bbox; // An area that the pen must write inside of.
    Fonts fonts; // Stores all fonts that could be used to write a quote or its credits.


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
    static ParsedRowResult ParseRow(const std::string& csvRow, const size_t& lineNum, const bool& includeCredits, Row& outRow);


    // Renders a single quote into an image.
    //
    // row: A row from the CSV file.
    // includeCredits: `true` to write quote's author and title in the bottom
    // right of the image, `false` to discard.
    //
    // Returns an 8bpp bitmap of the image as a byte buffer.
    std::vector<unsigned char> RenderQuote(const Row& row, const bool& includeCredits);


    // Renders and saves all quotes to an `images/` directory.
    //
    // Note: This function is defined in save_images.cpp, not writer.cpp since
    // it's not shared by the clock's program.
    void SaveImages();


  private:  
    Pen pen;                     // The pen to write the text with.
    std::string text;            // The text that the pen is writing.
    TextType textType = QUOTE;   // Tells the writer if the current text is a quote or credits for a quote.
    bool reserveLineGap = false; // `true` while fitting a quote that has credits below it (see `WrapText()`).

    // An array of `Delimiters` that are used to format one or more characters in a text.
    std::array<Delimiter, static_cast<int>(DelimiterType::Count)> charDelimiters = { 
    Delimiter{DelimiterType::Italic, CharacterDelimiters().ITALIC},
    Delimiter{DelimiterType::Bold, CharacterDelimiters().BOLD},
    Delimiter{DelimiterType::Time, CharacterDelimiters().TIMESTR},
    Delimiter{DelimiterType::EndOfLine, CharacterDelimiters().ENDOFLINE},
    };
    
    
    // Initalizes a stb font.
    //
    // This function is used in `Writer`'s constructor to initialize the fonts
    // used to render quotes.
    //
    // fontPath: File path to a TrueType or OpenType file. These are stored at share/fonts/.
    // outBuf: output parameter. A byte buffer of the font file. 
    // outFont: output parameter. A font profile used for font-related tasks, such as drawing a glyph.
    void InitFont(const std::string& fontPath, std::vector<unsigned char>& outBuf, stbtt_fontinfo& outFont) {
        std::ifstream fontStream(fontPath, std::ios::binary); // read the entire font file into a buffer
        if (!fontStream) {
            throw std::runtime_error("Failed to open font file: " + fontPath);
        }

        outBuf = std::vector<unsigned char>(std::istreambuf_iterator<char>(fontStream), {});
        if (!stbtt_InitFont(&outFont, outBuf.data(), 0)) {
            throw std::runtime_error("stbtt_InitFont failed.");
        }
    }


    // Finds the font size and line wrapping for `Writer::text` inside `bbox`,
    // without drawing anything.
    //
    // Sets `pen.fontScale` to the size found. If the text is credits, also
    // shrinks `bbox` around their ink (see `ResizeCreditBbox()`). If the text
    // can't fit, `Writer::text` is replaced with an error message, which is laid
    // out instead.
    //
    // row: The row being drawn. Its timestring is used to find the time in a
    // quote.
    //
    // Returns the text, wrapped with newline delimiters.
    std::string LayoutInBBox(const Row& row);

    
    // A helper to `LayoutInBBox()` that wraps `Writer::text` with the timestring
    // delimiter, or replaces it with an error message if the timestring is not
    // found in the quote.
    //
    // `row`: A row from the CSV file.
    // `text`: output parameter. Wraps the quote's substring containing the
    // timestring with the timestring delim, and an error message otherwise.
    void WrapTimestring(const Row& row, std::string& text) {
        const size_t timestrBegin = row.timestringPos;
        if (timestrBegin == std::string::npos) {
            text = std::format("*Error*: Row {}'s timestring not found in quote starting with \"{}...\"", row.lineNum, row.quote.substr(0,50));
        } else {
            const size_t timestrEnd = timestrBegin + row.timestring.size();
            std::string delim = CharacterDelimiters().TIMESTR;
            text = row.quote.substr(0, timestrBegin);
            text += delim + row.quote.substr(timestrBegin, timestrEnd - timestrBegin) + delim;
            text += row.quote.substr(timestrEnd);
        }
    }


    // Draws text that `LayoutInBBox()` has laid out.
    //
    // image: Bitmap of the image to write on.
    // wrappedLines: The text to draw, as returned by `LayoutInBBox()`. It's drawn at `pen`'s current font scale.
    void DrawInBBox(std::vector<unsigned char>& image, const std::string& wrappedLines);


    // Draws a word onto the image, one character at a time.
    //
    // image: Bitmap of the image to write on.
    // word: The word to be written.
    // isLast: `true` if the word is the last word of a line (to skip adding a space after the last word in a line of text)
    void DrawWord(std::vector<unsigned char>& image, std::string word, bool isLast);


    // Finds the maximum possible pixel height that can be used for a given
    // bounding box and determines how the text should be wrapped to fit in the
    // bbox horizontally.
    //
    // wrappedLines: output parameter. Stores the text broken up with newline
    // delimiters to fit in the bbox horizontally. If the text cannot fit (the
    // optimal font scale is < `MIN_PIXEL_HEIGHT`), this stores an empty string.
    //
    // Returns the optimal font scale that is found, or -1 if the text cannot fit.
    float FindOptimalPixelHeight(std::string& wrappedLines);


    // A helper to `FindOptimalPixelHeight()` that wraps text using a given font scale such that the text's ink doesn't
    // overflow past the bbox's right or bottom edge.
    //
    // The fit is measured by ink, the same way `DrawInBBox()` places the text: the first line's baseline is that line's
    // ink ascent below the bbox's top, each line's baseline is one `GetLineHeight()` below the last, and the text ends
    // where the last line's ink ends. When `reserveLineGap` is `true`, the last baseline must also be at least one
    // `GetCreditGap()` above the bbox's bottom, leaving room for the credits below it.
    //
    // pen: A temporary pen that is created and destroyed in `FindOptimalPixelHeight()`.
    // 
    // Returns the text to be written with newline delimiters if it fits. Otherwise, an empty string is returned.
    std::string WrapText(Pen& pen);


    // Determines which font and color should be used to write a character.
    //
    // pen: A pen to track changes to the character's font and color.
    // character: output parameter. The character whose formatting is to be
    // checked. `pendingEscape` should be true (since it is only true for escaping
    // delimiters).
    //
    // Returns an empty string if `character` is a `CharacterDelimiter` or the
    // escape character ("\\"). Otherwise `character` is returned.
    std::string FormatChar(Pen& pen, std::string character);


    // A helper to `WrapText()` that checks if a word needs to be moved onto a new
    // line, either due to text wrapping (it doesn't fit on the current line) or
    // custom formatting (contains one or more "\n").
    //
    // pen: A temporary pen that is created and destroyed in `FindOptimalPixelHeight()`.
    // word: The word to be formatted. lines: The text to be written onto an image.
    // wordLength: How far right of the pen the word's ink ends, in pixels.
    void FormatWord(Pen& pen, std::string word, std::string& lines, float wordLength);


    // Retrieves a Delimiter from `charDelimiters` using the passed in type.
    Delimiter& GetDelimiter(DelimiterType type) {
        return charDelimiters[static_cast<size_t>(type)];
    }


    // Finds which delimiter a character represents. If the character is not a delimiter,
    // a nullptr is returned.
    Delimiter* FindDelimiter(const std::string& character) {
        for (auto& delim : charDelimiters) {
            if (delim.character == character) {
                return &delim;
            }
        }
        return nullptr;
    }


    // Sets the count values in all delimiters to 0.
    void ResetDelimCount() {
        for (Delimiter& d : charDelimiters) { d.count = 0; }
    }


    // Moves the pen to some (x,y) coordinate.
    void MovePen (int x_pos, int y_pos) {
        pen.x = x_pos;
        pen.y = y_pos;
    }


    // Calculates a glyph's advance width at a given font scale.
    //
    // codepoint: A decoded Unicode codepoint in base 10.
    // font: The font that a pen uses (pen.font) to draw glyphs.
    // fontScale: A pen's font scale (pen.fontScale) to convert from font units to pixel units
    float getAdvanceWidth( const int& codepoint, const stbtt_fontinfo& font, const float& fontScale)
    {
        int advanceWidth = 0;
        stbtt_GetCodepointHMetrics(&font, codepoint, &advanceWidth, 0); 
        return advanceWidth * fontScale;
    }
    

    // The first line's ascent is used to place its baseline so that its ink
    // starts at the top of the bbox. Only glyphs that `Writer::DrawWord()`
    // draws are measured, each in the font it's drawn in, so formatting
    // delimiters, escape characters, spaces and newlines are skipped.
    // Delimiter counts are reset before and after measuring.
    //
    // pen: The pen to measure with.
    //
    // text: The text to measure. It can span several lines (e.g. the output of
    // `WrapText()`).
    //
    // Returns the text's `InkExtent`. A value is 0 if no glyph has ink on that
    // side of its baseline.
    InkExtent GetInkExtent(const Pen& pen, const std::string& text);


    // Measures how tall wrapped text is when drawn, from the top of the first
    // line's ink to the bottom of the last line's ink, in pixels.
    //
    // pen: The pen to measure with.
    // wrappedLines: The text, wrapped with newline delimiters.
    int GetInkHeight(const Pen& pen, const std::string& wrappedLines);


    // Calculates the blank space between two lines of text: from the bottom of
    // the deepest ink on one line to the top of the tallest ink on the next.
    //
    // pen: The pen the text is drawn with.
    // ink: The text's ink, measured by `GetInkExtent()` at the same font scale.
    int GetLineGap(const Pen& pen, const InkExtent& ink) {
        return std::max(0, GetLineHeight(*pen.font, pen.fontScale) - ink.ascent - ink.descent);
    }


    // Calculates how far below the quote's last baseline the top of the credits'
    // ink must be: one `GetLineGap()` below the quote's deepest descender, which
    // is where the tallest ink of another line of the quote would start.
    //
    // The distance is measured from the baseline rather than from the last
    // line's own ink, so a last line without descenders (e.g. "...inside.")
    // isn't crowded by the credits.
    //
    // pen: The pen the quote is drawn with. Its font scale is used.
    // ink: The quote's ink, measured by `GetInkExtent()` at the same font scale.
    int GetCreditGap(const Pen& pen, const InkExtent& ink) {
        return GetLineGap(pen, ink) + ink.descent;
    }


    // Calculates a font's recommended distance between two lines of text (the
    // vertical distance from one line's baseline to the next line's baseline) in
    // pixels, at a given font scale.
    //
    // Note: Bookerly has a linegap of 0, so you could just use `pen.fontScale`,
    // instead, but this function would be necessary for any fonts that actually
    // have a linegap value.
    //
    // font: The font whose line spacing is being measured.
    // fontScale: The font's scale to convert the spacing units from font to
    // pixel.
    //
    // Returns the font's recommended pixel distance to increase the pen's Y
    // coordinate by to move to the next line.
    int GetLineHeight(const stbtt_fontinfo& font, const float& fontScale)
    {
        int ascent, descent, lineGap;
        stbtt_GetFontVMetrics(&font, &ascent, &descent, &lineGap);
        // (ascent - descent) is the height of the font's tallest glyph.
        // lineGap is the font's recommended spacing between the bottom of one row's
        // descent and the top of the next row's ascent.
        return static_cast<int>((ascent - descent + lineGap) * fontScale);
    }


    // Measures how much room a word takes up when drawn: how far it moves the
    // pen, and where its ink starts and ends relative to the pen.
    //
    // pen: A temporary pen that is created and destroyed in FindOptimalPixelHeight().
    //
    // Its font changes as delimiters are found.
    // word: A single word.
    WordExtent MeasureWord(Pen& pen, const std::string& word);


    // Calculates how wide a line of text is when drawn (in whole pixels) from the
    // left edge of the first glyph's ink to the right edge of the last glyph's
    // ink or the pen's final position, whichever is further right.
    //
    // This can be wider than the line's advance width because some glyphs (e.g. an
    // italic "e") draw ink past their advance width.
    //
    // pen: The pen to measure with. Its font changes as delimiters are found, as
    // in `MeasureWord()`.
    // line: A single line of text, one or more words long.
    int GetLineInkWidth(Pen& pen, const std::string& line);


    // Shrinks the credits bbox to fit tightly around its text, allowing the quote bbox to be enlarged and fill the blank space.
    //
    // Should be called after the optimal font scale for the credits text has been applied to `pen`, and after that text has been
    // wrapped (see `FindOptimalPixelHeight` / `WrapText`). Measures the ink width & height of `wrappedLines` (see
    // `GetLineInkWidth()` and `GetInkHeight()`) at the credits font scale and uses it to move the top-left corner of the
    // credits bbox's inward so that the bbox's width and height match the credits text's ink.
    //
    // wrappedLines: The credits text, already wrapped with newline delimiters, measured at `pen`'s current font and font scale.
    //
    // Mutates: `bbox.topLeftX` and `bbox.topLeftY`, in place, on the calling Writer.
    void ResizeCreditBbox(const std::string& wrappedLines);
};
