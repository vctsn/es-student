#include "ili9341/ili9341-driver.h"

#define ILI9341_RDDMADCTL 0x0B
#define ILI9341_MADCTL 0x36
#define ILI9341_RDID4 0xD3
#define ILI9341_READ_INDEX 0xD9
#define ILI9341_ID_FIRST_INDEX 0x12

void ili9341_init(ili9341_driver_t *driver, display_mif_t *display_mif,
                  spi_pif_t *spi, gpio_pif_t *cs, gpio_pif_t *dc,
                  gpio_pif_t *reset, gpio_pif_t *backlight, time_pif_t *time)
{
    driver->bus.spi = spi;
    driver->bus.cs = cs;
    driver->bus.dc = dc;

    driver->reset = reset;
    driver->backlight = backlight;
    driver->time = time;

    (void)display_mif;
}

static void ili9341_reset(const ili9341_driver_t *driver)
{
    driver->reset->set(driver->reset->context, false);
    driver->time->delay_ms(driver->time->context, 20);
    driver->reset->set(driver->reset->context, true);
    driver->time->delay_ms(driver->time->context, 150);
}

bool ili9341_start(const ili9341_driver_t *driver)
{
    ili9341_reset(driver);
    return true;
}

bool ili9341_read_id(const ili9341_driver_t *driver, uint16_t *id)
{
    uint8_t reply[2];
    for (size_t i = 0; i < sizeof reply; ++i)
    {
        uint8_t index = (uint8_t)(ILI9341_ID_FIRST_INDEX + i);
        if (!ili9341_write_command(driver, ILI9341_READ_INDEX, &index, 1) ||
            !ili9341_read_command(driver, ILI9341_RDID4, &reply[i], 1))
            return false;
    }

    uint16_t value = (uint16_t)((uint16_t)reply[0] << 8) | reply[1];
    if (value == 0 || value == UINT16_MAX)
        return false;

    *id = value;
    return true;
}

void ili9341_set_backlight(const ili9341_driver_t *driver, bool enabled)
{
    driver->backlight->set(driver->backlight->context, enabled);
}

bool ili9341_write_command(const ili9341_driver_t *driver, uint8_t command,
                           const uint8_t *data, size_t size)
{
    return ili9341_bus_write_command(&driver->bus, command, data, size);
}

bool ili9341_read_command(const ili9341_driver_t *driver, uint8_t command,
                          uint8_t *buffer, size_t length)
{
    return ili9341_bus_read_command(&driver->bus, command, buffer, length);
}

bool ili9341_bus_test(const ili9341_driver_t *driver)
{
    uint8_t initial = 0;
    if (!ili9341_read_command(driver, ILI9341_RDDMADCTL, &initial, 1))
        return false;

    const uint8_t patterns[] = {0x48, 0xA8};
    bool ok = true;

    for (size_t i = 0; i < 2; i++)
    {
        uint8_t val = patterns[i];
        uint8_t read_back = 0;
        if (!ili9341_write_command(driver, ILI9341_MADCTL, &val, 1) ||
            !ili9341_read_command(driver, ILI9341_RDDMADCTL, &read_back, 1) ||
            read_back != val)
        {
            ok = false;
            break;
        }
    }

    uint8_t restored = 0;
    if (!ili9341_write_command(driver, ILI9341_MADCTL, &initial, 1) ||
        !ili9341_read_command(driver, ILI9341_RDDMADCTL, &restored, 1) ||
        restored != initial)
    {
        ok = false;
    }

    return ok;
}

bool ili9341_display_write(void *context, uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                           const uint32_t *pixels)
{
    (void)context; (void)x; (void)y; (void)width; (void)height; (void)pixels;
    return false;
}

bool ili9341_display_fill(void *context, uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                          uint32_t color)
{
    (void)context; (void)x; (void)y; (void)width; (void)height; (void)color;
    return false;
}
