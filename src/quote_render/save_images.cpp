// Saves all rendered quotes to an images/ folder.
#include "quote_render/writer.hpp"

#include <chrono>
#include <filesystem>
#include <format>
#include <iostream>
#include <string>

#include "spdlog/spdlog.h"
#include "stb/stb_image_write.h"

#include "constants.hpp"
#include "utils.hpp"

void Writer::SaveImages()
{
    std::ifstream quoteFile(projectPath(QUOTES_PATH));
    if (!quoteFile.is_open()) {
        spdlog::critical("Failed to open CSV file at {}.", QUOTES_PATH);
        return;
    }

    try { // make an images/ directory if one doesn't exist yet
        std::filesystem::create_directories(projectPath("images"));
    } catch (const std::filesystem::filesystem_error& e) {
        spdlog::critical("Failed to make an images/ directory. {}", e.what());
        return;
    }
    
    int imgNum = -1; // appended to the end of an image file
    int prevTotal = -1; // the previous row's time as the number of minutes since 00:00
    std::string strRow;
    std::getline(quoteFile, strRow); // skip the header row
    size_t lineNum = 1;
    Row row;

    while (std::getline(quoteFile, strRow))
    {
        lineNum++;
        if (ParseRow(strRow, lineNum, INCLUDE_CREDITS, row) != ParsedRowResult::kParsed)
            continue;

        int currTotal = row.hour * 60 + row.minute;
        if (currTotal == prevTotal)
            imgNum++;
        else {
            int expectedTotal = (prevTotal + 1) % 1440;
            if (currTotal != expectedTotal) {
                std::string expectedTime = std::format("{:02}:{:02}", expectedTotal / 60, expectedTotal % 60);
                spdlog::warn("Row {}'s time is out-of-order (expected a quote for {}, got {}).", lineNum, expectedTime, row.time);
            }

            imgNum = 0;
            prevTotal = currTotal;
        }

        std::string filename = std::format("{:02}{:02}_{}.{}", row.hour, row.minute, imgNum, IMAGE_FORMAT); // e.g. 1357_2.png for 13:57's 3rd quote
        std::string filepath = projectPath(IMAGE_PATH + filename);

        std::vector<unsigned char> imgOut = RenderQuote(row, INCLUDE_CREDITS);
        if (IMAGE_FORMAT == "bmp")
            stbi_write_bmp(filepath.c_str(), SCREEN_WIDTH, SCREEN_HEIGHT, 1, imgOut.data());
        else if (IMAGE_FORMAT == "png")
            stbi_write_png(filepath.c_str(), SCREEN_WIDTH, SCREEN_HEIGHT, 1, imgOut.data(), SCREEN_WIDTH);
        else {
            spdlog::error("{} is an invalid image type (must be \"png\" or \"bmp\").", IMAGE_FORMAT);
            return;
        }

        std::string progressBar = "Creating images... " + std::to_string(lineNum);
        std::cout << progressBar << '\r' << std::flush;
    }
    quoteFile.close();
}

int main()
{
    auto start = std::chrono::high_resolution_clock::now();

    Writer writer;
    writer.SaveImages();

    auto end = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double> elapsed = end - start;
    std::cout << "Elapsed: " << elapsed.count() << " seconds" << std::endl;
    return 0;
}
