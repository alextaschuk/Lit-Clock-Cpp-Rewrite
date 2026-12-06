// All global constant variables for configuring image and screen properties
// are stored here.
#pragma once

#include <cstddef>
#include <string>

inline constexpr size_t SCREEN_WIDTH = 1448;
inline constexpr size_t SCREEN_HEIGHT = 1072;

// The number of bits used for a single pixel on an image.
inline constexpr size_t BITS_PER_PIXEL = 4;

// An image's size, in bytes, where each pixel takes up 4 bits.
inline constexpr int IMAGE_SIZE_4BPP = (SCREEN_WIDTH + 1) / 2 * SCREEN_HEIGHT;

// set to VCOM value that's on the screen's FPC
inline constexpr double VCOM = -2.79;

inline constexpr int BG_COLOR = 255;    // The background color of rendered quotes.
inline constexpr int QUOTE_COLOR = 128; // The color of non-timestring & non-credit text.
inline constexpr int TIME_COLOR = 0;    // The color of timestring text.
inline constexpr int CREDIT_COLOR = 0;  // The color of credit text.

inline const std::string QUOTES_PATH = "share/quotes.csv";
//inline const std::string QUOTES_PATH = "test.csv";

// Directory to save rendered quotes to for save_images.
inline const std::string IMAGE_PATH = "images/";

// File type of rendered images. Must be "png" or "bmp".
inline const std::string IMAGE_FORMAT = "png";

// True to render the book title and author of each quote underneath the quote.
inline constexpr bool INCLUDE_CREDITS = true;

inline constexpr float MIN_PIXEL_HEIGHT = 12.0f;
inline constexpr float MAX_PIXEL_HEIGHT = 500.0f;

inline constexpr int MAX_IMAGES_TO_BUFFER = 3; // Buffer 3 images at a time.

// Total number of bytes needed to hold MAX_IMAGES_TO_BUFFER in the buffer.
inline constexpr int BUFFER_SIZE = IMAGE_SIZE_4BPP * MAX_IMAGES_TO_BUFFER;

// True to reveal each new quote with a page-turn wipe that moves from the right
// edge of the screen to the left, instead of updating the whole screen at once.
inline constexpr bool PAGE_TURN = true;

// The number of vertical strips that the page turn updates, one after another.
// More strips make a smoother wipe, but every strip is a separate update.
inline constexpr int PAGE_TURN_STRIPS = 8;

// Milliseconds between the start of one strip's update and the start of the
// next. Shorter delays make the wipe faster.
inline constexpr int PAGE_TURN_STRIP_DELAY_MS = 60;

// The waveform mode that the page turn updates each strip with. 3 is GL16,
// which updates grayscale text on a white background without flashing. Mode
// numbers depend on the panel's waveform, so check them against Waveshare's
// wiki for the 6" HD HAT. Set to 2 (GC16) to see the wipe with each strip
// flashing.
inline constexpr int PAGE_TURN_MODE = 3;
