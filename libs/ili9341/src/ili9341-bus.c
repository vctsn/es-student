#include "ili9341/ili9341-bus.h"

static bool begin_command(const ili9341_bus_t *bus, uint8_t command, bool keep_cs)
{
    bus->cs->set(bus->cs->context, false);
    bus->dc->set(bus->dc->context, false);
    bool ok = bus->spi->write(bus->spi->context, &command, 1) == 1;
    if (!ok || !keep_cs)
    {
        bus->cs->set(bus->cs->context, true);
    }
    return ok;
}

bool ili9341_bus_begin_write(const ili9341_bus_t *bus, uint8_t command)
{
    if (!begin_command(bus, command, true))
    {
        return false;
    }
    bus->dc->set(bus->dc->context, true);
    return true;
}

bool ili9341_bus_write_data(const ili9341_bus_t *bus, const uint8_t *data, size_t size)
{
    if (size == 0)
    {
        return true;
    }
    return bus->spi->write(bus->spi->context, data, size) == size;
}

void ili9341_bus_end(const ili9341_bus_t *bus)
{
    bus->cs->set(bus->cs->context, true);
}

bool ili9341_bus_write_command(const ili9341_bus_t *bus, uint8_t command,
                               const uint8_t *data, size_t size)
{
    if (size == 0)
    {
        return begin_command(bus, command, false);
    }

    if (!ili9341_bus_begin_write(bus, command))
    {
        return false;
    }

    bool ok = ili9341_bus_write_data(bus, data, size);
    ili9341_bus_end(bus);
    return ok;
}

bool ili9341_bus_read_command(const ili9341_bus_t *bus, uint8_t command,
                              uint8_t *buffer, size_t length)
{
    if (!begin_command(bus, command, true))
    {
        return false;
    }

    bus->dc->set(bus->dc->context, true);
    size_t read = bus->spi->read(bus->spi->context, buffer, length);
    ili9341_bus_end(bus);
    return read == length;
}
