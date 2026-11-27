/* =======================================================================
 * FILE: Kernel/Include/generell_io.h
 * DESCRIPTION: Agnostisk lavnivå x86 maskinvare-I/O porter (HAL).
 * ======================================================================= */
#ifndef GENERELL_IO_H
#define GENERELL_IO_H

#include <stdint.h>

/**
 * @brief Skriver en 8-bit byte til en spesifisert maskinvareport.
 */
static inline void outb(uint16_t port, uint8_t val) {
    asm volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

/**
 * @brief Leser en 8-bit byte fra en spesifisert maskinvareport.
 */
static inline uint8_t inb(uint16_t port) {
    uint8_t ret;
    asm volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/**
 * @brief Skriver et 16-bit ord (word) til en spesifisert maskinvareport.
 */
static inline void outw(uint16_t port, uint16_t val) {
    asm volatile ("outw %0, %1" : : "a"(val), "Nd"(port));
}

/**
 * @brief Leser et 16-bit ord (word) fra en spesifisert maskinvareport.
 */
static inline uint16_t inw(uint16_t port) {
    uint16_t ret;
    asm volatile ("inw %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}


/**
 * @brief Skriver et 32-bit dobbeltord (dword) til en spesifisert maskinvareport.
 */
static inline void outl(uint16_t port, uint32_t val) {
    asm volatile ("outl %0, %1" : : "a"(val), "Nd"(port));
}

/**
 * @brief Leser et 32-bit dobbeltord (dword) fra en spesifisert maskinvareport.
 */
static inline uint32_t inl(uint16_t port) {
    uint32_t ret;
    asm volatile ("inl %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

#endif /* GENERELL_IO_H */
