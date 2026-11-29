# Developer Info



## Table of Contents
<details>
<summary>Click to View</summary>

1. [Creating a Build Manually](#creating-a-build-manually)
    1. [Build Flags](#build-flags)
    2. [Manually Configuring a Build](#manually-configuring-a-build)
    3. 
2. [Scripts](#scripts)
3. [Adding Quotes and Text Formatting](#adding-quotes-and-text-formatting)
    1. [_Italic Text_](#italic-_-u005f-low-lineunderscore)
    2. [**Bold Text**](#bold--u002a-asterisk)
    3. [***Italic and Bold Text***](#italic-and-bold)
    4. [Move Text to a New Line](#move-text-to-a-new-line-n-u000a-end-of-line)
    5. [Escape Character](#escape-character--u005c-reverse-solidusbackslash)

</details>

## Creating a Build Manually

There are two executable programs in this project: `save_images`, which renders each quote from the CSV into an image file, and `clock`, which generates and displays quotes for each minute. Both executables use the text-rendering pipeline (`src/image_generator`) to render the images.

The image-saving program can be built and ran independently on any device (this is useful for debugging and previewing images), but the clock will only work on an RPi with an EPD that uses Waveshare's IT8951 HAT. Additionally, compiling the `clock` executable will always compile `save_images` too.

- The clock's executable can only be built on an RPi, because Waveshare's display driver needs bcm2835 or lg for GPIO operations. When the clock's executable is built, the 

There are two build types that the clock and image-saving executables can be built with: `Debug` and `Release`. The clock's install script creates a `Release` build by default. 


### Build Flags

When you build one or both of the programs, there are some flags that can be added (some are required, depending on the device) to the build's configure command:

**`-DCMAKE_BUILD_TYPE=Debug/Release`** (*Optional*): Set the build type.
- `Debug` (_Default_): Useful for... debugging.
- `Release`: An optimized version of the build. This is the build type the install script uses.

**`-DBUILD_CLOCK=ON/OFF`** (*Optional*): Determine if the clock should be compiled.
- `ON` (_Default_, if compiling on an RPi): Compiles the image generator _and_ the clock.
- `OFF` (_Default_, if compiling on a non-RPi system): Compiles only the image generator.

**`-DGPIO_BACKEND=BCM2835/LGPIO`** (*Optional*): Define which GPIO library the display driver should be built against. This flag is *Required* only when compiling on an RPi with `-DBUILD_CLOCK=ON` (which it is, by default, on an RPi).
- `BCM2835` if you are building on an RPi 4 or below. 
- `LGPIO` if you are building on an RPi 5 or above.

_Note_: These flags are remembered per build directory, so re-running a build's configure command with an existing directory will reuse the earlier flags. Any new flags that are passed in when the command is re-ran will be saved in the build's cache.

Examples:

- Configure and compile a debug build on a non-RPi system:

    ```sh
    cmake -S . -B build-debug
    cmake --build build-debug
    ```

- Configure and compile a release build on an RPi 3:

    ```sh
    cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DGPIO_BACKEND=BCM2835
    cmake --build build-release
    ```


### Manually Configuring a Build

#### Configuring and Compiling Only `save_images`

If you're compiling on a non-RPi system or only want to compile the image saver, configuring and compiling a build it pretty straight forward: add the `-DBUILD_CLOCK=OFF` flag to your cmake configure command.

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DBUILD_CLOCK=OFF
cmake --build build-debug
```

#### Configuring and Compiling `clock` (RPi Only)

The easiest way to configure and compile either a `Debug` or a `Release` build of the clock on an RPi, even if you don't plan on running it immediately, is to run the install script (see [How to Install the Clock](/README.md#how-to-install-the-clock)). The script will automatically download and configure everything required compile the clock, such as a GPIO library. Once the script finishes, you can simply stop the clock with `sudo systemctl stop CPP_clock.service`. Since the script configures a `Release` script by default, if you want a `Debug` build instead, all you would need to do is:

```sh
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Release -DGPIO_BACKEND=BCM2835
cmake --build build-debug
```

You can use `cmake --build build-debug` / `cmake --build build-release` to recompile after making changes.

#### Configuring and Compiling `clock` Without the Install Script

More manual work is required to compile the clock without running the install script:

1. Install a GPIO library: bcm2835 for RPi <= 4, lg for RPi 5. See Step 3 of the "Working with Raspberry Pi (SPI)" on [Waveshare's Wiki](https://www.waveshare.com/wiki/6inch_HD_e-Paper_HAT#Working_with_Raspberry_Pi_.28SPI.29) for install instructions.

2. Modify the following variables in [`constants.hpp`](/include/constants.hpp):

    - `double VCOM` (*Required*): Set to the VCOM value on the screen's FPC.

    - `bool INCLUDE_CREDITS` (*Optional*, `true` by default): Change to `false` if you don't want the book title and author of each quote to be printed underneath it on the display (this gives the quotes more room on the display, so they will be bigger).

    - `size_t SCREEN_WIDTH` / `size_t SCREEN_HEIGHT` (*optional*): These should match the pixel dimensions of your screen. By default, they are configured for the 6-inch 1448 x 1072 EPD.

    - `std::string IMAGE_PATH` (*optional*): A path to the directory that images of rendered quotes should be stored in when the `save_images` executable is ran. By default, they are saved to an `images/` folder in the root of the project.

3. Download [`quotes.csv`](https://github.com/alextaschuk/Literary-Quote-Clock/blob/main/quotes.csv) from the Python Clock's repository.

4. Configure the clock (also configures `save_images`):

    ```sh
    cmake -S . -B build-<debug/release> <flags>
    ```

5. Compile the clock:

    ```sh
    cmake --build build-<debug/release>
    ```

6. See the next section for how to run the executables.

### Manually Running an Executable

The clock and image generation programs have their own executable files. They live in a generated build directory.

- To run the clock's executable:

    ```sh
    sudo ./build-folder/clock
    ```

- To generate and save images of the quotes to an `images/` directory, run the following:

    ```sh
    ./build-folder/save_images
    ```

## Scripts

Scripts are used for 4 different features:

- Installing the clock ([`install_clock.sh`](/scripts/install_clock.sh)).
- Uninstalling the clock ([`uninstall_clock.sh`](/scripts/uninstall_clock.sh)).
- Automatically starting the clock on boot ([`scripts/systemd/`](/scripts/systemd/)).
- Automatically updating the clock when there are changes to the remote repository or quotes CSV file ([`update_clock.sh`](/scripts/update_clock.sh)).

---

The clock uses two service scripts to start when the Pi is powered on (or reset): [`CPP_clock_build.service`](/scripts//systemd/CPP_clock_build.service) rebuilds the clock's executable, and [`CPP_clock.service`](/scripts/systemd/CPP_clock.service) runs the executable.

- To view the top (start) of the clock's logs:

    ```sh
    journalctl -u CPP_clock.service
    ```

- To view the clock's most recent logs:

    ```sh
    journalctl -e -u CPP_clock.service
    ```

---

A cron job runs the update script daily at 04:00. It pulls any changes from the clock's remote repo and updates the CSV file containing all of the clock's quotes when necessary (which is stored in the Python Clock's repo.) 

- The update script's logs are stored at `Lit-Clock-Cpp-Rewrite/scripts/update_clock.log`.


## Adding Quotes and Text Formatting

In some instances, it may be worth preserving some or all of a quote's original formatting. One or more characters in a string of text can be wrapped with a delimiter to have the formatting be applied to the text.

### Italic `_` (U+005F, Low Line/Underscore)

Wrap text with this character to _italicize_ it. This may be combined with the bold delimiter to make the text ***italic and bold***.

For example, a `quote` column in the CSV stores:

> Henry held out his hand for the note, which Victoria gave over in exchange for a Sweet Caporal. There were only four words: \_Tomorrow morning. 2 o’clock\_.

Which will be formatted as:

<p align="center">
    <img src="share/examples/italic-formatting.png" height="400"/>
</p>

### Bold `*` (U+002A, Asterisk)

Wrap text with this character to **bold** it. This may be combined with the bold delimiter to make the text ***italic and bold***.

There aren't any quotes yet where the bold delimiter has been needed, but I have added it as an option for future quotes. It is also used when an error message is printed to the screen.

Here's an example: 

> This is an example of \*bold\* text.

<p align="center">
    <img src="share/examples/bold-formatting.png" height="400"/>
</p>

### Italic and Bold

Text can be wrapped with both the italic and bold delimiters to make it ***italic and bold***.

There aren't any quotes yet where the bold delimiter has been needed, but I have added it as an option for future quotes.

Here's an example:

> This is an example of \_\*italic and bold\*\_ text.

<p align="center">
    <img src="share/examples/italic-bold-formatting.png" height="400"/>
</p>

### Move Text to a New Line `\n` (U+000A, End of Line)

Any succeeding characters in a word after this character are put on a new line.

For example, a `quote` column in the CSV stores:

> He smiled to himself and went to his office and waited for the telephone call that he knew would come. \nIt came at two o’clock that afternoon.

<p align="center">
    <img src="share/examples/newline-comparison.png" height="400"/>
</p>

This delimiter can be used in succession of itself to add white space between lines of text.

For example, a `quote` column in the CSV stores:

> A full one hundred meters down the slope, Kazuo Kiriyama didn't look back. Instead, he glanced down at his watch. \n\nThe second hand had just made its seventh click past five.

<p align="center">
    <img src="share/examples/double-newline-comparison.png" height="400"/>
</p>

### Escape Character `\` (U+005C, Reverse Solidus/Backslash)

Add this character before a formatting delimiter to have the string literal version of the delimiter printed on the image.

For example, a `quote` column in the CSV stores:

> “I will be a sonofa\\\*\\\*\\\*\\\*h if he ain’t in here at eleven-thirty at night, fartin’ around in the dark with a pair of scissors and a paper sack.”

Which will be formatted as:

<p align="center">
    <img src="share/examples/escape-formatting.png" height="400"/>
</p>


## Miscellaneous

- [`constants.hpp`](/include/constants.hpp) has global variables that can be modified to make further changes for the clock (e.g., if you want to change the background color of the clock to black, set `BG_COLOR=0`).