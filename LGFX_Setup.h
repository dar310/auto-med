#define LGFX_USE_V1
#include <LovyanGFX.hpp>

// Create a class that inherits from LGFX_Device
class LGFX : public lgfx::LGFX_Device
{
  lgfx::Panel_ST7796  _panel_instance;
  lgfx::Bus_SPI       _bus_instance;
  lgfx::Light_PWM     _light_instance;
  lgfx::Touch_XPT2046 _touch_instance; // Use lgfx::Touch_GT911 for capacitive

public:
  LGFX(void)
  {
    {
      auto cfg = _bus_instance.config();

      // SPI Bus Settings
      cfg.spi_host = SPI2_HOST;  // Use SPI2 for ESP32-S3
      cfg.spi_mode = 0;          // SPI Mode 0
      cfg.freq_write = 40000000; // 40MHz is generally safe for ST7796
      cfg.freq_read  = 16000000;
      cfg.spi_3wire  = true;     // Set true if MOSI shares pin with MISO (rare), usually false
      cfg.use_lock   = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;

      // Pin Definitions
      cfg.pin_sclk = 12;  // SCK
      cfg.pin_mosi = 11;  // MOSI
      cfg.pin_miso = 13;  // MISO (Required for touch read)
      cfg.pin_dc   = 9;   // DC

      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }

    {
      auto cfg = _panel_instance.config();

      cfg.pin_cs           = 10;  // CS
      cfg.pin_rst          = 14;  // RST
      cfg.pin_busy         = -1;  // Not used

      cfg.panel_width      = 320; // Actual width
      cfg.panel_height     = 480; // Actual height
      cfg.offset_x         = 0;
      cfg.offset_y         = 0;
      cfg.offset_rotation  = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits  = 1;
      cfg.readable         = true; // If you want to read pixels back
      cfg.invert           = false;
      cfg.rgb_order        = false;
      cfg.dlen_16bit       = false;
      cfg.bus_shared       = true; // Share SPI with Touch

      _panel_instance.config(cfg);
    }

    // Backlight Settings
    {
      auto cfg = _light_instance.config();
      cfg.pin_bl = 21;      // Backlight Pin
      cfg.invert = false;
      cfg.freq   = 44100;
      cfg.pwm_channel = 7;

      _light_instance.config(cfg);
      _panel_instance.setLight(&_light_instance);
    }

    // Touch Settings (XPT2046)
    {
      auto cfg = _touch_instance.config();

      cfg.x_min      = 0;
      cfg.x_max      = 319;
      cfg.y_min      = 0;
      cfg.y_max      = 479;
      cfg.pin_int    = -1;   // IRQ
      cfg.bus_shared = true; // Sharing SPI with screen
      cfg.offset_rotation = 0;

      // SPI Connection for Touch
      cfg.spi_host = SPI2_HOST;
      cfg.freq = 1000000; // Touch is slower (1MHz)
      cfg.pin_sclk = 12;  
      cfg.pin_mosi = 11;
      cfg.pin_miso = 13;
      cfg.pin_cs   = 1;   // Touch CS

      _touch_instance.config(cfg);
      _panel_instance.setTouch(&_touch_instance);
    }

    setPanel(&_panel_instance);
  }
};

// Create an instance of the class
LGFX tft;