#pragma once
#include <stddef.h>
#include <stdint.h>

// CRC-32 (IEEE 802.3, reflected, polynomial 0xEDB88320).
uint32_t crc32(const uint8_t* data, size_t len);

// Continues a CRC over more data. Start with seed 0.
uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len);
