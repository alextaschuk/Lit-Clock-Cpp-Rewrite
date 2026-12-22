# Developer Info
All documentation about adding and editing quotes (criteria to add a quote, text formatting, etc.) can be found on the repo's [wiki](https://github.com/alextaschuk/Lit-Clock-Cpp-Rewrite/wiki#).

## Table of Contents
<details open>
<summary>Click to View</summary>

1. [Creating a Build Manually](#creating-a-build-manually)
    1. [Build Flags](#build-flags)
    2. [Configuring a Build](#configuring-a-build)
    3. [Running an Executable](#running-an-executable)
2. [Testing the Quotes CSV](#testing-the-quotes-csv)
3. [The Clock's Scripts](#the-clocks-scripts)

</details>

## Creating a Build Manually

Step 1 of [How to Install the Clock](/README.md#how-to-install-the-clock) **must** be completed before the clock can be built.

There are two executable programs in this project: `save_images`, which renders each quote from the CSV into an image file, and `clock`, which generates and displays quotes for each minute. Both executables use the text-rendering pipeline (`src/quote_render`) to render the images.

The `save_images` executable can be built and ran independently on any device (this is useful for previewing images and debugging). The `clock` executable will only work on an RPi with an IT8951 HAT for the EPD.

- _Note_: The `clock` executable can only be built on an RPi because the display's driver needs BCM2835 or lg for GPIO operations. Compiling the  `clock` executable will always compile `save_images` too.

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

**`-DBUILD_TESTS=ON/OFF`** (*Optional*): Determine if the quotes CSV's tests should be compiled (see [Testing the Quotes CSV](#testing-the-quotes-csv)).
- `OFF` (_Default_): The tests aren't compiled, and GoogleTest isn't downloaded.
- `ON`: Downloads GoogleTest (the first time the build is configured) and compiles the `test_csv` executable.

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


### Configuring a Build

#### Configuring and Compiling Only `save_images`

If you're compiling on a non-RPi system or only want to compile the image saver, configuring and compiling a build it pretty straight forward: add the `-DBUILD_CLOCK=OFF` flag to your cmake configure command.

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DBUILD_CLOCK=OFF
cmake --build build-debug
```

#### Configuring and Compiling `clock` (RPi Only)

The easiest way to configure and compile either a `Debug` or a `Release` build of the clock on an RPi, even if you don't plan on running it immediately, is to run the install script (see [How to Install the Clock](/README.md#how-to-install-the-clock)). The script will automatically download and configure everything required compile the clock, such as a GPIO library.

Once the script finishes, you can simply stop the clock with `sudo systemctl stop CPP_clock.service`. Since the script configures a `Release` script by default, if you want a `Debug` build instead, all you would need to do is:

```sh
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Release -DGPIO_BACKEND=BCM2835
cmake --build build-debug
```

You can use `cmake --build build-debug` / `cmake --build build-release` to recompile after making changes.

#### Configuring and Compiling `clock` Without the Install Script

More manual work is required to compile the clock without running the install script:

1. Install a GPIO library: BCM2835 for RPi <= 4, lg for RPi 5.
    - See Step 3 of the "Working with Raspberry Pi (SPI)" on [Waveshare's Wiki](https://www.waveshare.com/wiki/6inch_HD_e-Paper_HAT#Working_with_Raspberry_Pi_.28SPI.29) for install instructions.

2. Modify the following variables in [`constants.hpp`](/include/constants.hpp):

    - `inline constexpr size_t SCREEN_WIDTH` / `inline constexpr size_t SCREEN_HEIGHT` (*optional*): These should match the pixel dimensions of your screen. By default, they are configured for the 6-inch 1448×1072 EPD.

    - `inline constexpr double VCOM` (*Required*): Set to the VCOM value on the screen's FPC.

    - `inline constexpr bool INCLUDE_CREDITS` (*Optional*, `true` by default): Change to `false` if you don't want the book title and author of each quote to be printed underneath it on the display (this gives the quotes more room on the display, so they will be bigger).

    - _Note_: There are other global variables that can be modified to make further changes for the clock (e.g., if you want to change the background color of the clock to black, set `BG_COLOR=0`).

3. Configure the clock (also configures `save_images`):

    ```sh
    cmake -S . -B build-<debug/release> <flags>
    ```

4. Compile the clock:

    ```sh
    cmake --build build-<debug/release>
    ```

5. See the next section for how to run the executables.

### Running an Executable

The clock and image generation programs have their own executable files. They live in a generated build directory.

- To run the clock's executable:

    ```sh
    sudo ./build-folder/clock
    ```

- To generate and save images of the quotes to an `images/` directory, run the following:

    ```sh
    ./build-folder/save_images
    ```

## Validating the Quotes CSV

The clock caches all of the quotes from the CSV during its startup by parsing each row into a `Row` struct and storing them in  in `horologium::quotes`, grouped by minute. Quotes are indexed by (hour * 60 + minute), so if a minute of the day is missing any quotes the clock will always grab the wrong quote. Further, if a quote's `time` value is out of order, it'll be added to the wrong location of the cache and be displayed at an incorrect time.

[`tests/test_csv.cpp`](/tests/test_csv.cpp) checks that [`share/quotes.csv`](/share/quotes.csv) is formatted correctly and isn't missing any info. The tests checks each row against itself (e.g., that the value in the `time` column is in a valid 24-hour `"HH:MM"` format), and against the other rows (e.g., that the minute value in the `time` column is either equal to or no greater than 1 minute ahead of the previous row's `time` column).

- _Note_: `Writer::ParseRow()` also validates every row against itself, which isn't _technically_ necessary because of these tests, but is still present as a backup check.

To configure, compile, and run the tests:

```sh
cmake -S . -B build-test -DBUILD_TESTS=ON
cmake --build build-test --target validate_csv
ctest --test-dir build-test --output-on-failure
```

- `ctest` only shows each test's output when it fails. To see every test's results, run the executable directly: `./build-test/tests/validate_csv`.

## The Clock's Scripts

Scripts are used for 4 different features:

- Installing the clock ([install_clock.sh](/scripts/install_clock.sh)).
- Uninstalling the clock ([uninstall_clock.sh](/scripts/uninstall_clock.sh)).
- Automatically starting the clock on boot ([`scripts/systemd/`](/scripts/systemd/)).
- Automatically updating the clock when there are changes to the remote repository ([update_clock.sh](/scripts/update_clock.sh)).

---

The clock uses two service scripts to start when the Pi is powered on (or reset): [CPP_clock_build.service](/scripts//systemd/CPP_clock_build.service) rebuilds the clock's executable, and [CPP_clock.service](/scripts/systemd/CPP_clock.service) runs the executable.

- To view the top (start) of the clock's logs:

    ```sh
    journalctl -u CPP_clock.service
    ```

- To view the clock's most recent logs:

    ```sh
    journalctl -e -u CPP_clock.service
    ```

---

The install script configures a cron job which runs the update script daily at 04:00. The script pulls any changes from the clock's remote repo and restarts the Pi if anything changed.

- The update script's logs are stored at `Lit-Clock-Cpp-Rewrite/scripts/update_clock.log`.
