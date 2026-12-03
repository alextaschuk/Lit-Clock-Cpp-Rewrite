/*****************************************************************************
* | File      	:   DEV_Config.c
* | Author      :   Waveshare team
* | Function    :   Hardware underlying interface
* | Info        :
*----------------
* |	This version:   V3.0
* | Date        :   2019-09-17
* | Info        :   
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documnetation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of theex Software, and to permit persons to  whom the Software is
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
#include "DEV_Config.h"
#include <fcntl.h>

#if LGPIO
int GPIO_Handle;
int SPI_Handle;
#endif


void DEV_Digital_Write(UWORD Pin, UBYTE Value)
{
#ifdef BCM
	bcm2835_gpio_write(Pin, Value);
#elif  LGPIO  
    lgGpioWrite(GPIO_Handle, Pin, Value);
#elif GPIOD
    GPIOD_Write(Pin, Value);
#endif
}


UBYTE DEV_Digital_Read(UWORD Pin)
{
	UBYTE Read_Value = 0;
#ifdef BCM
	Read_Value = bcm2835_gpio_lev(Pin);
#elif  LGPIO  
    Read_Value = lgGpioRead(GPIO_Handle,Pin);
#elif GPIOD
    Read_Value = GPIOD_Read(Pin);
#endif
	return Read_Value;
}


void DEV_SPI_WriteByte(UBYTE Value)
{
#ifdef BCM
	bcm2835_spi_transfer(Value);
#elif  LGPIO 
    lgSpiWrite(SPI_Handle,(char*)&Value, 1);
#elif GPIOD
	DEV_HARDWARE_SPI_TransferByte(Value);
#endif
}


void DEV_SPI_Write_nByte(const UBYTE* Buf, UDOUBLE Len)
{
#ifdef BCM
	bcm2835_spi_writenb((char*)Buf, Len); // send the buffer in one call
#elif  LGPIO
	// send the buffer in chunks of at most 4 KB (spidev rejects larger transfers by default)
    while (Len > 0)
	{
        int Count = (Len > DEV_SPI_MAX_TRANSFER) ? DEV_SPI_MAX_TRANSFER : (int)Len;
        int Sent = lgSpiWrite(SPI_Handle, (char*)Buf, Count);

        if (Sent != Count) {
            Debug("lgSpiWrite failed: sent %d of %d bytes\r\n", Sent, Count);
            return;
        }

        Buf += Count;
        Len -= Count;
    }
#elif GPIOD
	// gpiod has no bulk write function, so send one byte per call
	for (UDOUBLE i = 0; i < Len; i++)
		DEV_HARDWARE_SPI_TransferByte(Buf[i]);
#endif
}


UBYTE DEV_SPI_ReadByte()
{
	UBYTE Read_Value = 0x00;
#ifdef BCM
	Read_Value = bcm2835_spi_transfer(0x00);
#elif  LGPIO 
    lgSpiRead(SPI_Handle, (char*)&Read_Value, 1);
#elif GPIOD
	Read_Value = DEV_HARDWARE_SPI_TransferByte(0x00);
#endif
	return Read_Value;
}


void DEV_Delay_ms(UDOUBLE xms)
{
#ifdef BCM
	bcm2835_delay(xms);
#elif  LGPIO  
    lguSleep(xms/1000.0);
#elif GPIOD
	UDOUBLE i;
	for(i=0; i < xms; i++) {
		usleep(1000);
	}
#endif
}


void DEV_Delay_us(UDOUBLE xus)
{
#ifdef BCM
	bcm2835_delayMicroseconds(xus);
#elif  LGPIO 
    lguSleep(xus/1000000.0);
#elif GPIOD
	usleep(xus);
#endif
}


/**
 * Sets a GPIO pin as an input or an output.
 *
 * Pin: the pin's BCM GPIO number.
 * Mode: 0 for input, or any other value for output.
 * 
 * @note: The GPIO libraries have their own input and output constants,
 * so we use those for `Mode`.
 */
static void DEV_GPIO_Mode(UWORD Pin, UWORD Mode)
{
#ifdef BCM
	if(Mode == 0 || Mode == BCM2835_GPIO_FSEL_INPT)
		bcm2835_gpio_fsel(Pin, BCM2835_GPIO_FSEL_INPT);
	else
		bcm2835_gpio_fsel(Pin, BCM2835_GPIO_FSEL_OUTP);
#elif  LGPIO
	// lg claims the pin, so another program can't use it 
	// until DEV_Module_Exit() releases it
    if(Mode == 0 || Mode == LG_SET_INPUT)
        lgGpioClaimInput(GPIO_Handle,LFLAGS,Pin);
    else
        lgGpioClaimOutput(GPIO_Handle, LFLAGS, Pin, LG_LOW); // output pin starts LOW
#elif GPIOD
	if(Mode == 0 || Mode == GPIOD_IN)
		GPIOD_Direction(Pin, GPIOD_IN);
	else
		GPIOD_Direction(Pin, GPIOD_OUT);
#endif

// Debug("IN Pin = %d\r\n",Pin);
// Debug("OUT Pin = %d\r\n",Pin);
}


/**
 * Sets up the RST, CS, and HRDY (BUSY) pins that the display driver controls
 * directly, then deselects the IT8951.
 * 
 * The RST and CS pins become outputs, and HRDY becomes an input.
 *
 * @note: `EPD_CS_PIN` is GPIO 8. When SPI is enabled, this pin normally belongs to the
 * RPi's SPI controller as its CS pin (CE0), and the SPI controller sets it LOW at the
 * start of every SPI call and HIGH at the end. The IT8951 treats everything sent while CS
 * is `LOW` as one message (e.g., a command and its data) takes many SPI calls, so GPIO 8
 * is made a plain output pin instead, and the driver sets it `LOW` and `HIGH` itself with
 * `DEV_Digital_Write()`.
 * 
 * @note: When using bcm2835, this function must be called after `bcm2835_spi_begin()`
 * (called in `DEV_Module_Init()`), which hands GPIO 8 back to the SPI controller.
 */
static void DEV_GPIO_Init(void)
{
#ifdef BCM
	DEV_GPIO_Mode(EPD_RST_PIN, BCM2835_GPIO_FSEL_OUTP);
	DEV_GPIO_Mode(EPD_CS_PIN, BCM2835_GPIO_FSEL_OUTP);
	DEV_GPIO_Mode(EPD_BUSY_PIN, BCM2835_GPIO_FSEL_INPT);

	DEV_Digital_Write(EPD_CS_PIN, HIGH); // IT8951 ignores SPI bus until 1st command.

#elif LGPIO || GPIOD
	DEV_GPIO_Mode(EPD_BUSY_PIN, LOW);
	DEV_GPIO_Mode(EPD_RST_PIN, HIGH);
    DEV_GPIO_Mode(EPD_CS_PIN, HIGH);

    DEV_Digital_Write(EPD_CS_PIN, HIGH);
#endif
	
}


UBYTE DEV_Module_Init(void)
{
    Debug("/***********************************/ \r\n");

#ifdef BCM
	if(!bcm2835_init())
	{
		Debug("bcm2835 init failed  !!! \r\n");
		return 1;
	}
	else
	{
		Debug("bcm2835 init success !!! \r\n");
	}

	bcm2835_spi_begin();                                    	//Start spi interface, set spi pin for the reuse function
	bcm2835_spi_setBitOrder(BCM2835_SPI_BIT_ORDER_MSBFIRST);	//High first transmission
	bcm2835_spi_setDataMode(BCM2835_SPI_MODE0);             	//spi mode 0

	/*SPI clock reference link: http://www.airspayce.com/mikem/bcm2835/group__constants.html#gaf2e0ca069b8caef24602a02e8a00884e*/
	//bcm2835_spi_setClockDivider(BCM2835_SPI_CLOCK_DIVIDER_16);   //For RPi3/3B/3B+
	bcm2835_spi_setClockDivider(BCM2835_SPI_CLOCK_DIVIDER_32);   //For RPi 4

    //GPIO Config
	DEV_GPIO_Init();

#elif USE_WIRINGPI_LIB
	//if(wiringPiSetup() < 0)	//use wiringpi Pin number table
	if(wiringPiSetupGpio() < 0) //use BCM2835 Pin number table
	{
		printf("set wiringPi lib failed	!!! \r\n");
		return 1;
	}
	else
	{
		printf("set wiringPi lib success !!! \r\n");
	}

	// GPIO Config
	DEV_GPIO_Init();
	wiringPiSPISetup(0,10000000);
	// wiringPiSPISetupMode(0, 32000000, 0);

#elif  LGPIO
    char buffer[NUM_MAXBUF];
    FILE *fp;

    fp = popen("cat /proc/cpuinfo | grep 'Raspberry Pi 5'", "r");
    if (fp == NULL)
	{
        Debug("It is not possible to determine the model of the Raspberry PI\n");
        return -1;
    }

    if(fgets(buffer, sizeof(buffer), fp) != NULL)
    {
        GPIO_Handle = lgGpiochipOpen(4);
        if (GPIO_Handle < 0)
        {
            Debug( "gpiochip4 Export Failed\n");
            return -1;
        }
    }
    else
    {
        GPIO_Handle = lgGpiochipOpen(0);
        if (GPIO_Handle < 0)
        {
            Debug( "gpiochip0 Export Failed\n");
            return -1;
        }
    }

    SPI_Handle = lgSpiOpen(0, 0, 12500000, 0);
    DEV_GPIO_Init();

#elif GPIOD
	printf("Write and read /dev/spidev0.0 \r\n");
    GPIOD_Export();
	DEV_GPIO_Init();
	DEV_HARDWARE_SPI_begin("/dev/spidev0.0");
    DEV_HARDWARE_SPI_setSpeed(12500000);
#endif

    Debug("/***********************************/ \r\n");
	return 0;
}


void DEV_Module_Exit(void)
{
#ifdef BCM
	DEV_Digital_Write(EPD_CS_PIN, LOW);
	DEV_Digital_Write(EPD_RST_PIN, LOW);

	bcm2835_spi_end();
	bcm2835_close();
#elif LGPIO 
    DEV_Digital_Write(EPD_CS_PIN, 0);
	DEV_Digital_Write(EPD_RST_PIN, 0);
    lgSpiClose(SPI_Handle);
    lgGpiochipClose(GPIO_Handle);
#elif GPIOD
	DEV_HARDWARE_SPI_end();
	DEV_Digital_Write(EPD_CS_PIN, 0);
	DEV_Digital_Write(EPD_RST_PIN, 0);
    GPIOD_Unexport(EPD_RST_PIN);
    GPIOD_Unexport(EPD_BUSY_PIN);
    GPIOD_Unexport_GPIO();
#endif
}
