#include "clock/horologium.hpp"

#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <ctime>
#include <string>
#include <thread>
#include <vector>

#include "spdlog/spdlog.h"
#include "waveshare-IT8951/lib/Config/DEV_Config.h"
#include "image_generator/writer.hpp"

#include "constants.hpp"
#include "utils.hpp"

int Horologium::CacheQuotes()
{    
    std::ifstream quoteFile(projectPath(QUOTES_PATH));
    if (!quoteFile.is_open())
        return -1;

    std::string line;
    std::getline(quoteFile, line); // skip the header row

    quotes.assign(24 * 60, {}); // quotes are indexed by (hour * 60 + minute)
    Row currRow;
    size_t lineNum = 1;
    size_t numCached = 0;

    while (std::getline(quoteFile, line))
    {
        lineNum++;
        if (Writer::SerializeRow(line, lineNum, currRow) != 0)
            continue;
        quotes[currRow.hour * 60 + currRow.minute].push_back(currRow);
        numCached++;
    }

    // GetImage() picks one of a minute's rows, so every minute needs at least one.
    bool missingMinute = false;
    for (size_t i = 0; i < quotes.size(); i++) {
        if (quotes[i].empty()) {
            spdlog::critical("The quotes CSV has no usable row for {:02}:{:02}.", i / 60, i % 60);
            missingMinute = true;
        }
    }
    if (missingMinute)
        return -2;
    return static_cast<int>(numCached);
}


std::vector<unsigned char> Horologium::GetImage(const size_t& quoteHour, const size_t& quoteMin)
{
    std::string minute = (quoteMin < 10) ? "0" + std::to_string(quoteMin) : std::to_string((quoteMin));
    std::string hour = (quoteHour < 10) ? "0" + std::to_string(quoteHour) : std::to_string(quoteHour);
    bool includeCredits = INCLUDE_CREDITS;

    int rowsIdx = quoteHour * 60 + quoteMin;
    const std::vector<Row>& usableRows = quotes[rowsIdx];
    std::uniform_int_distribution<size_t> distr(0, usableRows.size() - 1);
    const Row& selectedRow = usableRows[distr(rng)];

    spdlog::info("Generating image for {}:{}, start of quote: \"{}...\"", hour, minute, selectedRow.quote.substr(0,50));
    return writer.GenerateQuoteImage(selectedRow, includeCredits);
}


std::vector<unsigned char> Horologium::ConvertTo4Bpp(const std::vector<unsigned char>& image)
{
    const int bytesPerRow = (Panel_Width + 1) / 2;
    std::vector<unsigned char> packed(bytesPerRow * Panel_Height, 0);

    for (int row = 0; row < Panel_Height; ++row) {
        for (int col = 0; col < Panel_Width; ++col) {
            const unsigned char pixel4bpp = image[row * Panel_Width + col] >> 4;
            const int outByteIdx = row * bytesPerRow + col / 2;

            // The even pixel goes in the low nibble, and the odd pixel goes in the
            // even nibble.
            // See https://www.waveshare.com/wiki/6inch_HD_e-Paper_HAT#About_bpp
            packed[outByteIdx] |= ((col & 1) == 0) ? pixel4bpp : pixel4bpp << 4;
        }
    }
    return packed;
}


void Horologium::RefreshScreen(UBYTE* img)
{
    WakeScreen();
    EPD_IT8951_4bp_Refresh(img, 0, 0, Panel_Width, Panel_Height, false, Init_Target_Memory_Addr, true);
    SleepScreen();
}


void Horologium::BufferImage(size_t hour, size_t minute)
{
    std::vector<unsigned char> packed4bpp = ConvertTo4Bpp(GetImage(hour, minute));
    buffer.PushImage(packed4bpp);
}


std::pair<size_t, size_t> Horologium::LocalHourMinute(std::chrono::system_clock::time_point moment)
{
    std::time_t t = std::chrono::system_clock::to_time_t(moment);
    std::tm local{};
    localtime_r(&t, &local);
    return {static_cast<size_t>(local.tm_hour), static_cast<size_t>(local.tm_min)};
}


void Horologium::RefreshBuffer()
{
    bufferedTime += std::chrono::minutes(1);
    auto [hour, minute] = LocalHourMinute(bufferedTime);
    BufferImage(hour, minute);
    spdlog::info("Refreshed the buffer with a new image");
}


void Horologium::ResetBuffer(std::chrono::system_clock::time_point thisMinute)
{
    buffer.Clear();
    bufferedTime = thisMinute;
    for (int i = 0; i < MAX_IMAGES_TO_BUFFER; i++)
        RefreshBuffer();
}


void Horologium::PrepareNextQuote(bool clearScreen)
{
    auto start = std::chrono::steady_clock::now();
    WakeScreen();

    // Perform a full refresh at the top of every hour, which helps prevent
    // ghosting.
    if (clearScreen) {
        spdlog::info("Performing a full refresh on the display at the top of the hour.");
        EPD_IT8951_Clear_Refresh(Dev_Info, Init_Target_Memory_Addr, INIT_Mode);
    }

    EPD_IT8951_4bp_Load(buffer.PopImage(), 0, 0, Panel_Width, Panel_Height, Init_Target_Memory_Addr, true);
    std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    //spdlog::debug("Uploaded the next quote to the screen in {:.2f} s.", elapsed.count());
}


void Horologium::ShowPreparedQuote()
{
    WakeScreen();

    if (PAGE_TURN)
        PageTurn();
    else
        EPD_IT8951_4bp_Show(0, 0, Panel_Width, Panel_Height, Init_Target_Memory_Addr, GC16_Mode);

    spdlog::info("Displayed a new quote.");
    RefreshBuffer(); // render the next image while the screen updates
}

void Horologium::PageTurn()
{
    // The x coordinate of the left edge of strip `i`, counting strips from the
    // left. Edges are rounded down to a multiple of 8 pixels (4 bytes of the 4bpp
    // image) so that no strip starts partway through a packed byte or word.
    auto stripLeftEdge = [this](int i) -> UWORD {
        if (i >= PAGE_TURN_STRIPS)
            return Panel_Width;
        return static_cast<UWORD>((Panel_Width * i / PAGE_TURN_STRIPS) & ~7);
    };

    // A page turns from right to left, so start with the rightmost strip.
    for (int i = PAGE_TURN_STRIPS - 1; i >= 0; --i)
    {
        UWORD left = stripLeftEdge(i);
        UWORD width = stripLeftEdge(i + 1) - left;
        EPD_IT8951_4bp_Show(left, 0, width, Panel_Height, Init_Target_Memory_Addr, PAGE_TURN_MODE);

        if (i > 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(PAGE_TURN_STRIP_DELAY_MS));
    }
}


void Horologium::WakeScreen()
{
    if (screenAwake)
        return;

    // Waking the controller within a couple of seconds of putting it to sleep
    // causes the clock to hang. Waveshare's examples wait for at least 5 seconds,
    // so this ensure the controller is asleep for a minimum of five seconds
    // before waking.
    std::this_thread::sleep_until(lastSleep + std::chrono::seconds(5));
    EPD_IT8951_SystemRun();
    screenAwake = true;
}


void Horologium::SleepScreen()
{
    if (!screenAwake)
        return;

    EPD_IT8951_WaitForDisplayReady();
    EPD_IT8951_Sleep();
    screenAwake = false;
    lastSleep = std::chrono::steady_clock::now();
}


void Horologium::ClearAndExit(const std::string& shutdownMsg, bool isCritical) {
    isCritical ? spdlog::critical(shutdownMsg) : spdlog::info(shutdownMsg);
    
    WakeScreen();
    EPD_IT8951_Clear_Refresh(Dev_Info, Init_Target_Memory_Addr, INIT_Mode);
    EPD_IT8951_WaitForDisplayReady();

    spdlog::info("Cleared the screen.");
    EPD_IT8951_Sleep();
    DEV_Module_Exit();
    exit(isCritical ? 1 : 0);
}