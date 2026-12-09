/*****************************************************************************
* | File      	:   DEV_Config.h
* | Author      :   Waveshare team
* | Function    :   Hardware underlying interface
* | Info        :
*                Used to shield the underlying layers of each master
*                and enhance portability
*----------------
* |	This version:   V2.0
* | Date        :   2018-10-30
* | Info        :
* 1.add:
*   UBYTE\UWORD\UDOUBLE
* 2.Change:
*   EPD_RST -> EPD_RST_PIN
*   EPD_DC -> EPD_DC_PIN
*   EPD_CS -> EPD_CS_PIN
*   EPD_BUSY -> EPD_BUSY_PIN
* 3.Remote:
*   EPD_RST_1\EPD_RST_0
*   EPD_DC_1\EPD_DC_0
*   EPD_CS_1\EPD_CS_0
*   EPD_BUSY_1\EPD_BUSY_0
* 3.add:
*   #define DEV_Digital_Write(_pin, _value) bcm2835_GPIOI_write(_pin, _value)
*   #define DEV_Digital_Read(_pin) bcm2835_GPIOI_lev(_pin)
*   #define DEV_SPI_WriteByte(__value) bcm2835_spi_transfer(__value)
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documnetation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to  whom the Software is
# furished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS OR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
# THE SOFTWARE.
#
******************************************************************************/
#ifndef _DEV_CONFIG_H_
#define _DEV_CONFIG_H_

#include "Debug.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef BCM
#include <bcm2835.h>
#elif LGPIO
#include <lgpio.h>
#define LFLAGS 0
#define NUM_MAXBUF 4
#elif GPIOD
#include "RPI_gpiod.h"
#include "dev_hardware_SPI.h"
#endif


/**
 * Terminology because there's a lot of confusing shit.
 *
 * "The IT8951" / "Display Controller ": The IT8951 chip on the HAT. It stores images in
 * its own SDRAM memory and drives the EPD's waveforms (the electrical signals to display
 * images onto the screen).
 *
 * "RPi" / "Host": The board that sends commands to the IT8951. It drives the SPI clock
 * (SCLK), chip select (CS) and data (MOSI) lines, drives the IT8951's reset line (RST),
 * and reads its ready line (HRDY).
 *
 * "SPI Controller": The SPI harware in the RPi's processor.
 *
 * "The Driver": Waveshare's code; the display driver.
*/


/**
 * GPIO pins
 */
#define EPD_RST_PIN 17  // Reset
#define EPD_CS_PIN 8    // Chip Select
#define EPD_BUSY_PIN 24 // Host Ready (HRDY)

/**
 * GPIO input values
 */
#define LOW 0x0     // Set CS pin to active (selected)
#define HIGH 0x1    // Set CS pin to inactive (deselected)

/**
 * Unsigned int aliases
 **/
#define UBYTE uint8_t // 8-bit
#define UWORD uint16_t // 16-bit
#define UDOUBLE uint32_t // 32-bit (1 word)


// spidev's default limit for one transfer
// defined in /sys/module/spidev/parameters/bufsiz
#define DEV_SPI_MAX_TRANSFER 4096


/**
 * Sets a GPIO pin's output level.
 *
 * Waveshare's display driver uses this to control the IT8951's CS and RST pins.
 * The pin must already be set as an output pin (`DEV_GPIO_Init()` does for both
 * of those pins).
 *
 * Pin: The pin's BCM GPIO number (not its physical pin number on the RPi's header).
 * Value: `HIGH` to deselect or `LOW` to select.
 */
void DEV_Digital_Write(UWORD Pin, UBYTE Value);


/**
 * Reads a GPIO pin's input level.
 *
 * Waveshare's display driver uses this to poll the IT8951's HRDY pin.
 *
 * Pin: The pin's BCM GPIO number (not its physical pin number on the RPi's header).
 *
 * Returns 1 if the pin is HIGH, or 0 if it's LOW.
 */
UBYTE DEV_Digital_Read(UWORD Pin);


/**
 * Sends one byte over SPI to the IT8951 controller.
 * 
 * This doesn't change the CS pin's value. The caller must set `EPD_CS_PIN` to LOW`
 * before the first byte of a command or its data, and `HIGH` after the last byte.
 * 
 * It is recommended to instead use `DEV_SPI_Write_nByte()` if more than a few are
 * being sent. Every call to this function is an SPI transaction, so sending many bytes
 * over this function way is slow (especially with lg because it uses syscalls to send
 * data over SPI).
 * 
 * Value: the byte to send.
 */
void DEV_SPI_WriteByte(UBYTE Value);


/**
 * Sends a buffer of bytes over SPI in as few calls as the GPIO library allows.
 * 
 * Buf: The bytes to send, in order.
 * Len: The number of bytes to send.
 */
void DEV_SPI_Write_nByte(const UBYTE *Buf, UDOUBLE Len);


/**
 * Reads one byte over SPI.
 *
 * The IT8951 sends a dummy word before the data of every read, which
 * Waveshare's display driver reads and discards (see `EPD_IT8951_ReadData()`).
 *
 * Returns the byte that the controller sent.
 */
UBYTE DEV_SPI_ReadByte();


/**
 * Pauses the calling thread for at least xms milliseconds.
 * 
 * xms: the number of milliseconds to wait.
 */
void DEV_Delay_ms(UDOUBLE xms);


/**
 * Pauses the calling thread for at least xus microseconds.
 * 
 * xus: the number of microseconds to wait.
*/
void DEV_Delay_us(UDOUBLE xus);


/**
 * Starts the GPIO library, sets up SPI and the GPIO pins, and deselects the
 * IT8951 controller. Call this once, before any other function in the display 
 * driver.
 * 
 * @note: According to Waveshare support, this function will clear the controller's
 * SDRAM.
 * 
 * Returns 0 on success, or a non-zero value if the GPIO library couldn't be started.
 */
UBYTE DEV_Module_Init(void);


/**
 * Selects the CS and RST pins, closes SPI, and shuts down the GPIO library. When
 * exiting the clock, call this last after putting the IT8951 controller to sleep
 * with `EPD_IT8951_Sleep()`.
 */
void DEV_Module_Exit(void);

#endif
