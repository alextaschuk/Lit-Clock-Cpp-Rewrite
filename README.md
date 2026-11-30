<h1 align="center">Literary Quote Clock (C++ Rewrite)</h1>

<p align="center">
    <img src="share/examples/demo.png" alt="A quote from \"Dune\" by Frank Herbert for 12:00 that reads \"The man crawled across a dune top. He was a mote caught in the glare of the noon sun\"" height="300"/>
</p>

This is a C++ rewrite of my [Literary Quote Clock](https://github.com/alextaschuk/Literary-Quote-Clock), which was written in Python originally. It has all of the Python clock's features, and even improves upon some of them. The clock was written for Waveshare's 6-inch e-paper display (EPD), but is compatible with all of their EPDs that have an IT8951 RPi HAT.

- For developer information (e.g. how to manually build the clock), see [dev.md](/dev.md).

- The frame for this clock is a WIP.

## Table of Contents
<details open>
<summary>Click to View</summary>

1. [How to Install the Clock](#how-to-install-the-clock)
2. [How to Uninstall the Clock](#how-to-uninstall-the-clock)
3. [Functionality Improvements and Changes](#functionality-improvements-and-changes)
    1. [Improved Vertical Text Spacing](#improved-vertical-text-spacing)

</details>


## How to Install the Clock

### Clock Materials
- [Raspberry Pi](https://www.raspberrypi.com/products/)
- [Waveshare 6-inch E-ink Display & HAT](https://www.waveshare.com/6inch-hd-e-paper-hat.htm)

### Install Script 

For documentation on how to manually build and install the image saver and/or clock, refer to the [Creating a Build Manually](/dev.md#creating-a-build-manually) section of [dev.md](/dev.md). Step 1 of this section must to be completed before the clock can be built.

1. Complete steps 1, 2, and 4 on the [Working with Raspberry Pi (SPI)](https://www.waveshare.com/wiki/6inch_HD_e-Paper_HAT#Working_with_Raspberry_Pi_.28SPI.29) section of Waveshare's wiki page:
    1. Ensure the screen is properly connected to the RPi.
    2. Set the DIP switch to SPI mode on the IT8951 Driver HAT.
    3. Enable the SPI interface and restart the RPi.

    - _Note_: If you're installing the clock on an RPi 5 or higher, **prior** to restarting the RPi, you'll also need to follow the optional step to modify `config.txt` (see "If you use lg or gpiod library, you need to execute the following commands:" on the wiki).

2. Download the clock's install script:

    ```sh
    curl -fsSLO https://raw.githubusercontent.com/alextaschuk/Lit-Clock-Cpp-Rewrite/main/scripts/install_clock.sh
    ```

    - _Note_: It doesn't matter where the script is downloaded to or ran from.

3. Run the install script. It clones this repository into a `Lit-Clock-Cpp-Rewrite/` folder and completes the clock's install process:

    - To clone the repository into the current working directory:

    ```sh
    bash install_clock.sh
    ```

    - To clone the repository into a specific directory, pass in the directory's path (the directory is created if it doesn't exist):

    ```sh
    bash install_clock.sh /path/to/directory
    ```


## How to Uninstall the Clock

1. Run the uninstall script:

    ```sh
    bash scripts/uninstall_clock.sh
    ```

    - _Note_: Though this is a destructive script, if the install script did not install a GPIO library (i.e., it was already installed on the RPi), the system-wide installation is not modified.


## Functionality Improvements and Changes

### Improved Vertical Text Spacing

Writing this project in C++ gave me a lot more freedom in the way that quotes are converted to images. A drawback to my original image rendering program in Python is that instantiating a new Pillow `ImageFont.truetype` object requires a `size` argument to be passed, which is the font's size, in pixels (i.e., the size of the font, already scaled to px units). I had to manually implement a lot of the the text writing functionality that Pillow provides via `ImageDraw.Draw.text`.

Pillow doesn't expose a TrueType font's linegap, so the spacing between two lines of text in my Python program is calculated with:

```Python
linegap = int(pen.font.getbbox("A")[3] + 4)
```

- For a more in-depth explanation about Pillow's reasoning for this workaround, read this [comment](https://github.com/python-pillow/Pillow/issues/6469#issuecomment-1203036583).

Since `stb_truetype.h` _does_ expose a TT font's linegap, it is much easier to calculate the font's intended vertical spacing between lines of text (scaled for px units):

```C++
int GetLineHeight(const stbtt_fontinfo& font, const float& fontScale)
{
    int ascent, descent, lineGap;
    stbtt_GetFontVMetrics(&font, &ascent, &descent, &lineGap);
    return static_cast<int>((ascent - descent + lineGap) * fontScale);
}
```

This improves the readability of text, especially for quotes that are several lines long:

<p align="center">
    <img src="share/examples/vertical-spacing-comparison.png" height="400"/>
</p>


### Optimized Waveshare's Display Driver

#### TL;DR
I fixed a bug in Waveshare's display driver and improved their `EPD_IT8951_WriteMuitiData()` function. 

|                               | Before Any Changes                                                      | After Bug Fix                    | After Optimizing `EPD_IT8951_WriteMuitiData()` |
| ----------------------------- | ------------------------------------------------------------------- | -------------------------------- | ---------------------------------------------- |
| **SPI transactions for a single 4 bpp image**    | ~388,000 total (1 per word )                                         | 1                                | 1                                              |
| **SPI library calls for a single 4 bpp image**   | ~1.55 million individual single-byte WRITE calls, plus several GPIO calls for each 16-bit word | ~776,000 WRITE calls, each containing 1 byte | ~190 WRITE calls, each containing a 4 KB block                     |
| **Bytes the IT8951 controller receives** | ~1.55 MB                                                            | ~776 KB                          | ~776 KB                                        |

#### Bug Fix

The bug was in `EPD_IT8951_HostAreaPackedPixelWrite_1bp()`, `2bp()`, and `_4bp()`. Each has a local `Source_Buffer_Length` variable that holds the number of 16-bit words to send when `Packed_Write` is `true`, which sends the whole image to the IT8951 controller in a single SPI transaction. The variable was a `UWORD`, which holds at most 65,535. At 4 bpp, each word holds 4 pixels, so the clock's 1,448 x 1,072 display (1,552,256 pixels) needs 388,096 words. Stored in 16 bits, that silently wrapped around to 60,416, so only about 16% of each image was uploaded. Even at 1 bpp (16 pixels per word), any screen with more than 1,048,560 pixels overflowed. I changed `Source_Buffer_Length` to a `UDOUBLE`, which holds at most 4,294,967,295.

#### Optimizing `EPD_IT8951_WriteMuitiData()`

The `EPD_IT8951_WriteMuitiData()` wrote a buffer of data to the IT8951 controller in a single SPI transaction one byte at a time. This meant writing a single 4 bpp image took 776,128 SPI WRITE calls (display dimensions = 1448 x 1072 pixels = 1,552,256 / 2 since image is 4bpp, so 2 pixels per WRITE call = 776,128 bytes). I created `DEV_SPI_Write_nByte()`, which writes up to 2,048 words (4 KB) per SPI WRITE call, then modified `EPD_IT8951_WriteMuitiData()` to use `Write_nByte()` to write an image to the IT8951 controller. This reduced the ~776,000 SPI WRITE calls down to ~190 4 KB WRITE calls.

### Image Rendering Speed