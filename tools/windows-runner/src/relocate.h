#pragma once
#include <stdint.h>
#include <string.h>

// PE32+ TLS directory addresses are ordinary DIR64 relocation targets. Apply
// the directory once, while sections (including .rdata) are still writable.
static int pe_relocate(uint8_t *base, uint32_t size, uint64_t preferred,
                       uint32_t rva, uint32_t bytes)
{
    uint64_t delta = (uintptr_t)base - preferred;
    if (!delta) return 0;
    if (!bytes || rva > size || bytes > size - rva) return -1;
    int count = 0;
    while (bytes) {
        if (bytes < 8) return -1;
        uint32_t page, block;
        memcpy(&page, base + rva, 4);
        memcpy(&block, base + rva + 4, 4);
        if (block < 8 || block > bytes || block % 2) return -1;
        for (uint32_t i = 8; i < block; i += 2) {
            uint16_t entry;
            memcpy(&entry, base + rva + i, 2);
            if (!(entry >> 12)) continue; // ABSOLUTE padding
            uint64_t offset = (uint64_t)page + (entry & 0xfff);
            if ((entry >> 12) != 10 || offset + 8 > size) return -1;
            uint64_t address;
            memcpy(&address, base + offset, 8);
            address += delta;
            memcpy(base + offset, &address, 8);
            ++count;
        }
        rva += block;
        bytes -= block;
    }
    return count;
}
