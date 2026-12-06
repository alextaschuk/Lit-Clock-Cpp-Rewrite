#pragma once

#include <chrono>
#include <cmath>
#include <cstdint>
#include <random>
#include <string>

extern "C" {
    #include "waveshare-IT8951/lib/e-Paper/EPD_IT8951.h"
}

#include "spdlog/spdlog.h" // logger

#include "constants.hpp"
#include "image_buffer.hpp"
#include "image_generator/writer.hpp"

// Determines which quote image should be displayed.
//
// This class contains all logic to ensure that the correct quote is
// displayed at each minute and information about the EPD that is necessary for
// Waveshare's libraries to display images. It is used in clock.cpp's main()
// function to continuously refresh the screen once every minute with a new
// quote.
class Horologium
{
    public:
        Horologium() {
            if (DEV_Module_Init()!= 0) {
                spdlog::critical("Error: Failed to initialize the BCM2835 hardware module.");
                std::exit(1);
            }

            std::uint16_t VCOM_Scaled = static_cast<std::uint16_t>(std::round(std::abs(VCOM) * 1000.0));

            Dev_Info = EPD_IT8951_Init(VCOM_Scaled);
            Panel_Width = Dev_Info.Panel_W; //TODO: use this instead of SCREEN WIDTH/ SCREEN HEIGHT 
            Panel_Height = Dev_Info.Panel_H;   
            Init_Target_Memory_Addr = Dev_Info.Memory_Addr_L | (Dev_Info.Memory_Addr_H << 16);

            EPD_IT8951_Clear_Refresh(Dev_Info, Init_Target_Memory_Addr, INIT_Mode);
            spdlog::info("Waveshare EPD initialized.");

            int numCachedQuotes = CacheQuotes();
            if (numCachedQuotes == -1) {
                std::string errMsg = "Failed to open CSV file containing clock's quotes. Exiting clock startup.";
                ClearAndExit(errMsg, true);
            } else if (numCachedQuotes == -2) {
                std::string errMsg = "The quotes CSV is missing one or more minutes (see above). Exiting clock startup.";
                ClearAndExit(errMsg, true);
            } else {
                spdlog::info("Cached {0:d} quotes.", numCachedQuotes);
            }
        }

        // What we use to render each quote.
        Writer writer;

        // A cache that contains a `Row` for each quote from a CSV file.
        std::vector<std::vector<Row>> quotes;

        // Ring buffer containing the next `MAX_IMAGES_TO_BUFFER` number of rendered quotes.
        ImageBuffer buffer;
        
        // The minute of the quote most recently pushed onto the buffer.
        std::chrono::system_clock::time_point bufferedTime;

        // true by default, because EPD_IT8951_Init() leaves the controller running
        bool screenAwake = true;

        // When the screen was last put to sleep. WakeScreen() waits at least 5
        // seconds past this point before it wakes the display.
        std::chrono::steady_clock::time_point lastSleep{};

        // Used to select a random row for times with >1 possible quotes.
        std::mt19937 rng{std::random_device{}()};

        IT8951_Dev_Info Dev_Info = {0, 0}; // Contains info about the screen for Waveshare's drivers.
        UWORD Panel_Width;  // width of the screen, in pixels
        UWORD Panel_Height; // height of the screen, in pixels
        UDOUBLE Init_Target_Memory_Addr; // The memory address on the IT8951 controller's onboard memory where pixel data should be written before a display refresh.

        ////////////////////////////////////////////////////////////

        // Refresh the screen with a new image.
        //
        // img: A flat buffer of a 4bpp image to display on the screen.
        void RefreshScreen(UBYTE* img);

        
        // Wakes the screen's controller. Call this before sending anything to the
        // screen (e.g. a refresh command to display an image).
        void WakeScreen();


        // Waits for the screen to finish refreshing, then puts its controller in
        // low-power mode.
        void SleepScreen();
        

        // Parses the CSV of quotes and stores them in `Horologium::quotes`, grouped by
        // minute.
        //
        // The rows don't need to be in order, but every minute of the day needs at
        // least one valid row. Invalid rows are skipped (see
        // `Writer::SerializeRow()`).
        //
        // Returns the number of cached quotes, -1 if the CSV file cannot be opened,
        // or -2 if any minute has 0 valid rows.
        int CacheQuotes();

        
        // Preempts the next image by popping the image at the front of the buffer and
        // uploading it to the IT8951 controller's memory. The controller is left
        // awake.
        //
        // clearScreen: true to clear the screen before uploading (done once an hour
        // to prevent ghosting). Clearing overwrites the controller's memory, so it
        // must happen before the upload, not after.
        void PrepareNextQuote(bool clearScreen);
 

        // Refreshes the display with the uploaded image in `PrepareNextQuote()`. The
        // controller is left awake.
        // 
        // If `PAGE_TURN` is true, the image is revealed with `PageTurn()`.
        // Otherwise the whole screen is updated at once in GC16 mode, which flashes.
        //
        // Call this at the exact start of the minute, after `PrepareNextQuote()`.
        void ShowPreparedQuote();


        // Reveals the image uploaded in `PrepareNextQuote()` like a turning page.
        //
        // The screen is updated in `PAGE_TURN_STRIPS` vertical strips, starting at
        // the right edge and moving left, using the `PAGE_TURN_MODE` waveform. The
        // whole image is already in the controller's memory, so each strip is only
        // a display command and nothing is uploaded again.
        //
        // A new strip is started every `PAGE_TURN_STRIP_DELAY_MS` without waiting
        // for the previous strip to finish. The strips don't overlap, so the
        // IT8951 can run their updates at the same time, which makes the strips
        // blend into one moving edge. If the controller can only run one update
        // at a time, the strips run one after another instead, which still looks
        // like a wipe, just a slower one.
        //
        // Returns as soon as the last strip has started. `SleepScreen()` waits for
        // every strip to finish.
        void PageTurn();


        // Renders the image for the given time (hour:minute), converts it to 4bpp,
        // and pushes it onto the buffer.
        //
        // hour: The hour (0-23) of the quote to render.
        // minute: The minute (0-60) of the quote to render.
        void BufferImage(size_t hour, size_t minute);

        
        // Renders and buffers the image for the minute after quote that the buffer's
        // `tail` is pointing to.
        void RefreshBuffer();


        // Empties the buffer and refills it with the quotes for the minutes *after* `thisMinute`.
        void ResetBuffer(std::chrono::system_clock::time_point thisMinute);

        
        // Converts an 8bpp image buffer to a 4bpp buffer and returns the
        // new 4bpp buffer.
        //
        // `Writer::GenerateQuoteImage()` returns a buffer for an image where each
        // byte represents one pixel (thus, the image has a grayscale range of 0-255).
        // Waveshare recommends using 4bpp for refreshing (grayscale range of 0-15)
        // because "the amount of transmitted data is reduced by half, the
        // transmission speed is twice as fast, and there is no difference in display
        // effect."
        //
        // image: A flat buffer of an 8bpp image to convert to 4bpp
        std::vector<unsigned char> ConvertTo4Bpp(const std::vector<unsigned char>& image);


        // Returns an the image buffer of an 8bpp (bits per pixel) rendered image of
        // random row from the quote cache for the given time (hour:minute).
        //
        // quoteHour: The hour (0-23) of the quote to render.
        // quoteMin: The minute (0-59) of the quote to render.
        //
        // Returns a bitmap of the rendered image.
        std::vector<unsigned char> GetImage(const size_t& quoteHour, const size_t& quoteMin);


        // Returns the hour (0-23) and minute (0-59), local to the RPi's system clock,
        // of a moment in time.
        //
        // moment: The time which the local hour and minute is returned for.
        static std::pair<size_t, size_t> LocalHourMinute(std::chrono::system_clock::time_point moment);


        // Clears the screen, deactivates it, and shuts the clock down.
        //
        // shutdownMsg: The reason for the shutdown to log.
        // isCritical: true to print errMsg via spdlog::critical(), or false to print via spdlog::info().
        void ClearAndExit(const std::string& shutdownMsg, bool isCritical);
};
