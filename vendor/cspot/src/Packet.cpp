#include "Packet.h"

Packet::Packet(uint8_t command, const std::vector<uint8_t> &data)
    : command(command), data(data) {}

Packet::Packet(uint8_t command, std::vector<uint8_t> &&data)
    : command(command), data(std::move(data)) {}