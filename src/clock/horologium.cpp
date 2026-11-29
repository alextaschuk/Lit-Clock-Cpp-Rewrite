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

    std::string prevTime = "00:00";
    std::vector<Row> minRows = {}; // all rows for a given minute
    Row currRow;
    size_t lineNum = 1;
    size_t numCached = 0;

    while (std::getline(quoteFile, line))
    {
        lineNum++;
        std::vector<std::string> splitRow = split(line, '|');
        if (splitRow.size() != 5){
            spdlog::warn("Row {} was skipped because it is missing a column", lineNum);
            continue;
        }

        currRow.lineNum     = lineNum;
        currRow.time        = splitRow[0];
        currRow.timestring  = splitRow[1];
        currRow.quote       = splitRow[2];
        currRow.title       = splitRow[3];
        currRow.author      = splitRow[4];

        int prevMin = std::stoi(prevTime.substr(3));
        int prevHour = std::stoi(prevTime.substr(0, 2));
        int rowMin = std::stoi(currRow.time.substr(3));
        int rowHour = std::stoi(currRow.time.substr(0, 2));

        if(rowMin - 1 == prevMin)
        { /* Roll over to the next minute */
            quotes.push_back(minRows);
            minRows.clear();
            prevTime = prevTime.substr(0, 2) + ":" + currRow.time.substr(3);
        }
        else if (rowHour - 1 == prevHour)
        { /* Roll over to the next hour */
            quotes.push_back(minRows);
            minRows.clear();
            prevTime = currRow.time.substr(0, 2) + ":00";
        }
        minRows.push_back(currRow);
        numCached++;
    }
    
    quotes.push_back(minRows);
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

    for (int row = 0; row < Panel_Height; ++row)
    {
        for (int col = 0; col < Panel_Width; ++col)
        {
            const unsigned char pixel4bpp = image[row * Panel_Width + col] >> 4;
            const int outByteIdx = row * bytesPerRow + col / 2;

            // The even pixel goes in the low nibble, and the odd pixel goes in the even nibble.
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

    // Perform a full refresh at the top of every hour. This helps prevent pixel ghosting.
    if (clearScreen) {
        spdlog::info("An hour has passed. Performing a full refresh on the display.");
        EPD_IT8951_Clear_Refresh(Dev_Info, Init_Target_Memory_Addr, INIT_Mode);
    }

    std::uint8_t* nextImage = buffer.PopImage();
    EPD_IT8951_4bp_Load(nextImage, 0, 0, Panel_Width, Panel_Height, Init_Target_Memory_Addr, true);

    std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    spdlog::info("Uploaded the next quote to the screen in {:.2f} s.", elapsed.count());
}


void Horologium::ShowPreparedQuote()
{
    WakeScreen();
    EPD_IT8951_4bp_Show(0, 0, Panel_Width, Panel_Height, Init_Target_Memory_Addr);
    spdlog::info("Displayed a new quote.");
    RefreshBuffer(); // render the next image while the screen updates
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
    if (screenAwake)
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