#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// ============================================================================
// DISPLAY MODE SELECTION
// ============================================================================
// 0: Full Screen Landscape (400x300) - Positive Light Theme (White BG, Black Text)
// 1: Broken Screen Right-Half Mode (X: 150..299 on 300x400 Portrait)
#define BROKEN_SCREEN_MODE   0

#if BROKEN_SCREEN_MODE == 1
  #define SCREEN_WIDTH       300
  #define SCREEN_HEIGHT      400
  #define ACTIVE_X_OFFSET    150
  #define ACTIVE_X_WIDTH     150
  #define ACTIVE_Y_HEIGHT    400
#else
  #define SCREEN_WIDTH       400
  #define SCREEN_HEIGHT      300
  #define ACTIVE_X_OFFSET    0
  #define ACTIVE_X_WIDTH     400
  #define ACTIVE_Y_HEIGHT    300
#endif

// Positive Screen Theme Colors
#define COLOR_BG             1   // White Background
#define COLOR_FG             0   // Black Text & Graphics

// ST7305 RLCD SPI Pins (From Waveshare Hardware Diagram)
#define PIN_LCD_DC           5   // RLCD_DS (Data/Command)
#define PIN_LCD_TE           6   // RLCD_TE
#define PIN_LCD_SCLK         11  // RLCD_SCK (SPI Clock)
#define PIN_LCD_MOSI         12  // RLCD_DIN (SPI MOSI Data)
#define PIN_LCD_CS           40  // RLCD_CS (Chip Select)
#define PIN_LCD_RST          41  // RLCD_RESET

// ============================================================================
// BUTTON CONFIGURATION
// ============================================================================
#define PIN_BTN_PREV         0   // BOOT Button: Single Click = Prev, Double Click = Vol Down
#define PIN_BTN_PAUSE        1   // POWER / Middle Button: Play/Pause Toggle
#define PIN_BTN_NEXT         18  // KEY Button: Single Click = Next, Double Click = Vol Up

#define BUTTON_DEBOUNCE_MS   25
#define DOUBLE_CLICK_MS      240 // Double click window threshold

// ============================================================================
// SDMMC CARD CONFIGURATION (1-Bit Mode)
// ============================================================================
#define PIN_SDMMC_CMD        21  // SDMMC_CMD
#define PIN_SDMMC_CLK        38  // SDMMC_CLK
#define PIN_SDMMC_D0         39  // SDMMC_DATA (D0)

// ============================================================================
// AUDIO CODEC CONFIGURATION (ES8311 & I2S)
// ============================================================================
#define PIN_I2C_SDA          13  // Shared I2C SDA (ES8311)
#define PIN_I2C_SCL          14  // Shared I2C SCL (ES8311)
#define ES8311_I2C_ADDR      0x18

#define PIN_I2S_DOUT         8   // I2S_DSDIN (DAC Output Data to ES8311)
#define PIN_I2S_BCLK         9   // I2S_SCLK (Bit Clock)
#define PIN_I2S_DIN          10  // I2S_ASOUT (Mic ADC Input)
#define PIN_I2S_MCLK         16  // I2S_MCLK (Master Clock)
#define PIN_I2S_LRCK         45  // I2S_LRCK (WS / Word Select Clock)
#define PIN_PA_CTRL          46  // Speaker Power Amplifier Enable Pin (HIGH = ON)

// Default Volume (0 to 100)
#define DEFAULT_VOLUME       85

#endif // CONFIG_H
