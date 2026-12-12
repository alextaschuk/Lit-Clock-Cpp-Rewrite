#pragma once

#include <algorithm>
#include <cctype>
#include <print>
#include <ranges>
#include <string>
#include <vector>

// Get a file's path from the root of this project.
inline std::string projectPath(const std::string &relativePath) {
    return std::string(PROJECT_ROOT) + "/" + relativePath;
}

// Convert all characters in a string to lowercase.
// Borrowed from https://stackoverflow.com/a/313990
inline std::string toLower(const std::string &text) {
    std::string loweredText = text;
    std::transform(loweredText.begin(), loweredText.end(), loweredText.begin(),
    [](unsigned char c){ return std::tolower(c); });
    return loweredText;
}

// Split a string into individual words using a delimiter.
// Borrowed from https://stackoverflow.com/a/14266139.
//
// s: The string to split from.
// delimiter: A substring of `s` to split the string with.
//
// Returns a vector of the split string.
inline auto split(const std::string &str, char delimiter) -> std::vector<std::string>
{
    return str
        | std::ranges::views::split(delimiter)
        | std::ranges::views::transform([](auto&& part) {
            return std::string(std::ranges::begin(part), std::ranges::end(part));
        })
        | std::ranges::to<std::vector<std::string>>();
}


// Decodes a single Unicode codepoint from a UTF-8 encoded string, starting at the given byte offset.
//
// s: The UTF-8-encoded string to decode from.
// byteOffset: the byte offset within s at which to begin decoding. Must point to the first byte of a valid UTF-8 sequence 
//      (not a continuation byte).
// numBytes: output parameter. Set to the number of bytes consumed by the decoded codepoint (1-4), so the caller can
//      advance their index by this amount. Any prior value is overwritten.
//
// Returns the decoded Unicode codepoint in base 10.
inline int decodeUTF8(const std::string &s, size_t byteOffset, int& numBytes)
{
    /**
     * `std::string` stores data as raw bytes in UTF-8 encoding, and it retrieves the
     * data 1 byte at a time. stb expects a unicode codepoint to know which character
     * is being used. Unicode characters use 1-4 bytes to encode their codepoint. For
     * example, the UTF-8 encoding for an em dash is 0xE2 0x80 0x94. Its codepoint
     * is U+2014. Therefore, an em dash is stored in a `std::string` as [0xE2, 0x80, 0x94].
     * So if we call something like `char c = s[0]`, `c` would store 0xE2 instead of the
     * entire encoding. 
     * 
     * Thus, this function has two purposes. First, it determines how many bytes are used
     * for a given character in a string. Then, it decodes the UTF-8 encoding of the character
     * and returns the character's codepoint (`numBytes` also holds the number of bytes that 
     * are used to encode the character so that we know how much to increment `i` by).
     */
    unsigned char c = s[byteOffset];

    // All ASCII characters are encoded with 1 byte and their codepoints match their UTF-8 encoding.
    if (c < 0x80) {
        numBytes = 1;
        return c;
    }

    /**
     * Characters where the 3 MSbs of their first byte in their UTF-8 encoding are 110
     * (110xxxxx) use 2 bytes for encoding. The last byte of all encodings with 2+ bytes is called the
     * continuation byte. The 2 MSbs of this byte are always 10 (10xxxxxx).
     * 
     * So, for this case, we have two bytes to work with: For the first byte (byte 0) we need to AND away
     * the 3 MSBs since they only tell us how many bytes make up the encoding and don't relate to data
     * of the codepoint's encoding. Then we shift the remaining bytes over to move room for the next byte
     * (byte 1/ continuation byte).
     * 
     * For the second byte, we AND away the 2 MSBs so that only the bits pertaining to encoding remain.
     * Lastly, we OR the two bytes together. What we are left with is the character's codepoint
     */ 
    else if ((c & 0xE0) == 0xC0)
    {
        numBytes = 2;
        int byteZero = (c & 0x1F) << 6;
        int byteOne = s[byteOffset + 1] & 0x3F;
        return byteZero | byteOne;
    }

    // Encodings where the 4 MSbs of their first byte are 1110 (1110xxxx) use 3 bytes for encoding.
    else if ((c & 0xF0) == 0xE0)
    {
        numBytes = 3;
        int byteZero = (c & 0x0F) << 12;
        int byteOne = (s[byteOffset+1] & 0x3F) << 6;
        int byteTwo = s[byteOffset+2] & 0x3F;
        return byteZero | byteOne | byteTwo;
    }

    // Encodings where the 4 MSbs of their first byte are 1110 (1110xxxx) use 3 bytes for encoding.
    else if ((c & 0xF8) == 0xF0)
    {
        numBytes = 4;
        int byteZero = ((c & 0x07) << 18);
        int byteOne = (s[byteOffset+1] & 0x3F) << 12;
        int byteTwo = (s[byteOffset+2] & 0x3F) << 6 ;
        int byteThree = s[byteOffset+3] & 0x3F;
        return byteZero | byteOne | byteTwo | byteThree;
    }

    numBytes = 1;
    std::println("Error: Malformed Byte: {:#x}", static_cast<int>(c));
    return c;
}