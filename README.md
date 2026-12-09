<h1 align="center">Literary Quote Clock (C++ Rewrite)</h1>

<p align="center">
    <img src="share/examples/demo.png" alt="A quote from \"Dune\" by Frank Herbert for 12:00 that reads \"The man crawled across a dune top. He was a mote caught in the glare of the noon sun\"" height="300"/>
</p>

This is a C++ rewrite of my [Literary Quote Clock](https://github.com/alextaschuk/Literary-Quote-Clock), which was written in Python originally. It has all of the Python clock's features, and even improves upon some of them. The clock was written for Waveshare's 6-inch e-paper display (EPD), but is compatible with all of their EPDs that have an IT8951 RPi HAT. For developer information (e.g. how to manually build the clock), see [dev.md](/dev.md).

- The frame for this clock is a WIP.

<details>
<summary>Table of Contents</summary>

1. [How to Install/Uninstall the Clock](#how-to-installuninstall-the-clock)
    1. [Clock Materials](#clock-materials)
    2. [Installing the Clock](#installing-the-clock)
    3. [Uninstalling the Clock](#uninstalling-the-clock)
2. [Improvements and Changes](#improvements-and-changes)
    1. [Improving the Vertical Spacing of Text](#improving-the-vertical-spacing-of-text)
    2. [Optimizing Waveshare's Display Driver](#optimizing-waveshares-display-driver)

</details>


## How to Install/Uninstall the Clock

### Clock Materials
- [Raspberry Pi](https://www.raspberrypi.com/products/)
- [Waveshare 6-inch E-ink Display & HAT](https://www.waveshare.com/6inch-hd-e-paper-hat.htm)

### Installing the Clock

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


### Uninstalling the Clock

1. Run the uninstall script:

    ```sh
    bash scripts/uninstall_clock.sh
    ```

    - _Note_: Though this is a destructive script, if the install script did not install a GPIO library (i.e., it was already installed on the RPi), the system-wide installation is not modified.


## Improvements and Changes

### Improving the Vertical Spacing of Text

A drawback to my original image rendering program in Python is that instantiating a new Pillow `ImageFont.truetype` object requires a `size` argument to be passed, which is the font's size, in pixels (i.e., the size of the font, already scaled to px units). Pillow doesn't expose a TrueType font's linegap, so the spacing between two lines of text in my Python program isn't exact. It's calculated with:


```Python
linegap = int(pen.font.getbbox("A")[3] + 4)
```

- For a more in-depth explanation about Pillow's reasoning for this workaround, read this: [comment](https://github.com/python-pillow/Pillow/issues/6469#issuecomment-1203036583).

Since `stb_truetype.h` _does_ expose a TT font's linegap, it's possible to calculate the font's intended vertical spacing between lines of text (scaled for px units):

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


### Optimizing Waveshare's Display Driver

**TL;DR**: I fixed a bug in Waveshare's display driver and improved their `EPD_IT8951_WriteMultiData()` function. See the PR [here](https://github.com/alextaschuk/Lit-Clock-Cpp-Rewrite/pull/10).
- The bug prevented packed writes from being used, so images had to be sent one word at a time.
- My improvement to `EPD_IT8951_WriteMultiData()` reduced SPI library write calls for a single 4 bpp image from ~776,000 single-byte calls down to ~190 calls (for BCM2835 and lg only) containing 4 KB each.

#### Bug Fix

The bug was in `EPD_IT8951_HostAreaPackedPixelWrite_1bp()`, `_2bp()`, and `_4bp()`. Each has a local `Source_Buffer_Length` variable that holds the number of 16-bit words to send when `Packed_Write=true`,  which sends the whole image to the IT8951 controller in a single SPI transaction. `Source_Buffer_Length` was a `UWORD`, which holds at most 65,535. At 4 bpp, each word holds 4 pixels, so the clock's 1,448 x 1,072 display (1,552,256 pixels) needs 388,064 words. Stored in 16 bits, the value stored in `Source_Buffer_Length` wrapped around to 60,384, so only about 16% of each image was uploaded. Even at 1 bpp (16 pixels per word), any screen with more than 1,048,560 pixels overflowed. I changed `Source_Buffer_Length` to a `UDOUBLE`, which holds at most 4,294,967,295.

#### Optimizing `EPD_IT8951_WriteMultiData()`

The `EPD_IT8951_WriteMultiData()` sent data to the IT8951 controller one byte per SPI write call. At 4bpp, each byte holds two pixels, so a 1,448 x 1,072 (1,552,256 pixels) is 776,128 bytes, which meant 776,128 SPI write calls per image.

I created `void DEV_SPI_Write_nByte(const UBYTE* Buf, UDOUBLE Len)`, which sends all of `Buf`in one SPI write call, and changed `EPD_IT8951_WriteMultiData()` to copy the image into 4 KB blocks and send each block with it. This reduced the 776,128 SPI write calls down to ~190 (189 4 KB blocks + 1 block of 1,984 leftover bytes).
- This only applies when BCM2835 or lg is used. gpiod doesn't have a multi-byte write function, so `DEV_SPI_Write_nByte()` still writes one byte per call for it.

#### Benchmarking the Changes

The table below shows the average timings to upload 10 4bpp images to the  IT8951 controller, before and after optimizing `EPD_IT8951_WriteMultiData()`.
- Both versions use packed writes, so the only difference is the number of SPI write calls.

| Library  | SPI clock (w/ 400 MHz core clock) | Before (one byte per call) | After (4 KB per call) | Speedup |
| ------------ | --------- | -------------------------- | --------------------- | ------- |
| bcm2835 | 12.5 MHz (divider 32, for RPi 4 according to Waveshare) | 1.04 s | 0.57 s | 1.8x |
| bcm2835 | 25 MHz (divider 16, for RPi 3/3B/3B+ according to Waveshare) | 0.78 s | 0.29 s | 2.7x |
| lg | 12.5 MHz (Waveshare default in [DEV_Config.c](/extern/waveshare-IT8951/lib/Config/DEV_Config.c#288)) | 4.07 s | 0.51 s | 8.0x |
| lg | 25 MHz | 3.80 s | 0.26 s | 14.6x |

- After the change, lg becomes slightly faster than bcm2835 because the kernel sends each 4 KB block via DMA, while bcm2835 has to use the CPU.
- The upload speed can't be faster than the time it takes to send 776,128 bytes over SPI (~0.50 seconds at 12.5 MHz, ~0.25 seconds at 25 MHz). The 4 KB writes come within 0.01–0.07 s of this, so the primary limiting factor is now the RPi's SPI clock.
- The before vs. after speedup for lg would _probably_ be even larger on an RPi 5 since it has better hardware, but I wouldn't generalize the lg results because the SPI hardware is different compared to an RPi 3. That said, I don't own an RPi 5, so I can't check.


### Image Rendering Speed