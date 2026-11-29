<h1 align="center">Literary Quote Clock (C++ Rewrite)</h1>

<p align="center">
    <img src="share/examples/demo.png" alt="A quote from \"Dune\" by Frank Herbert for 12:00 that reads \"The man crawled across a dune top. He was a mote caught in the glare of the noon sun\"" height="300"/>
</p>

This is a C++ rewrite of my [Literary Quote Clock](https://github.com/alextaschuk/Literary-Quote-Clock), which was originally written in Python. It has all of the Python clock's features and includes some improvements as well. The clock was written for Waveshare's 6-inch e-paper display, but is compatible with most of their IT8951 EPDs (thought, it will only work with an EPD connected to a Raspberry Pi).

- For developer information (e.g. how to manually build the clock), see [dev.md](/dev.md).

- The frame for this clock is a WIP.

## Table of Contents
<details>
<summary>Click to View</summary>

1. [How to Set up the Clock](#how-to-set-up-the-clock)
    1. [Materials](#materials)
    2. [How to Install the Clock](#how-to-install-the-clock)
    3. [How to Uninstall the Clock](#how-to-uninstall-the-clock)

2. [Functionality Improvements and Changes](#functionality-improvements-and-changes)
    1. [Improved Vertical Text Spacing](#improved-vertical-text-spacing)

</details>


## How to Set up the Clock

### Materials
- [Raspberry Pi](https://www.raspberrypi.com/products/)
- [Waveshare 6-inch E-ink Display & HAT](https://www.waveshare.com/6inch-hd-e-paper-hat.htm)

### How to Install the Clock

For documentation on how to manually build and install the clock, refer to the [Creating a Build Manually](/dev.md#creating-a-build-manually) section of [dev.md](/dev.md).

1. Complete steps 1, 2, and 4 on the [Working with Raspberry Pi (SPI)](https://www.waveshare.com/wiki/6inch_HD_e-Paper_HAT#Working_with_Raspberry_Pi_.28SPI.29) section of Waveshare's wiki page:
    1. Ensure the screen is properly connected to the RPi.
    2. Set the DIP switch to SPI mode on the IT8951 Driver HAT.
    3. Enable the SPI interface and restart the RPi.

    - _Note_: If you're installing the clock on an RPi 5 or higher, **prior** to restarting the RPi, you'll also need to follow the optional step to modify `config.txt` (see "If you use lg or gpiod library, you need to execute the following commands:" on the wiki).

2. After the RPi has restarted, download the clock's install script:

    ```sh
    curl -fsSLO https://raw.githubusercontent.com/alextaschuk/Lit-Clock-Cpp-Rewrite/main/scripts/install_clock.sh
    ```

    - _Note_: Once this script clones the repo, it will be deleted and replaced by the install script in the local repo, so it doesn't matter where it is downloaded to.

3. Run the install script. It clones this repository into a `Lit-Clock-Cpp-Rewrite/` folder and completes the clock's install process:

    - To clone the repository into the current working directory:

    ```sh
    bash install_clock.sh
    ```

    - To clone the repository into a specific directory, pass in the directory's path (the directory is created if it doesn't exist):

    ```sh
    bash install_clock.sh /path/to/directory
    ```


#### Installing From an Existing Clone, or Manually Cloning and Installing

The repo must be cloned recursively (necessary to enable logger functions via spdlog). If you have already cloned the repository, run the install script from existing repository:

```sh
git clone --recursive https://github.com/alextaschuk/Lit-Clock-Cpp-Rewrite.git
bash Lit-Clock-Cpp-Rewrite/scripts/install_clock.sh
```

- _Note_: If you forgot the `--recursive` flag, run `git submodule update --init` to clone the logging library locally before running the install script.


### How to Uninstall the Clock

1. Run the uninstall script:

    ```sh
    bash scripts/uninstall_clock.sh
    ```

    - _Note_: Though this is a destructive script, if the install script did not install a GPIO library (i.e., it was already installed on the RPi), the system-wide installation is not modified.


## Functionality Improvements and Changes

Writing this project in C++ gave me a lot more freedom in the way that quotes are converted to images.

### Improved Vertical Text Spacing

A drawback to the quote-to-image program I originally wrote in Python is that when creating a new `ImageFont.truetype` object from Pillow a `size` argument must be passed, which is the font's size, in pixels (i.e., the size of the font, already scaled to px units). I had to manually implement a lot of the the text writing functionality that Pillow provides via `ImageDraw.Draw.text`.

The most significant improvement is how lines of text are vertically spaced apart. Pillow doesn't expose a TrueType font's linegap, so the spacing between two lines of text in my Python program is calculated with:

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
