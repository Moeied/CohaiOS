#ifndef KEYBOARD_H
#define KEYBOARD_H

#include <stdint.h>

// Norsk x86 set-1 scancodes (Normal-modus)
static const char scancode_ascii_base[] = {
  0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '+', '\\', '\b',
  '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', 'a', '^', '\n',
  0,  'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', 'o', 'a', '|',   0,
  '\'', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '-',   0,   '*',   0,
  ' ',   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
  0,   0, '<',  0,   0,   0
};

// Norsk Shift-modus: Store bokstaver og symboler (inkl. ':' pa Shift+. og '/' pa Shift+7)
static const char scancode_ascii_shift[] = {
  0,  27, '!', '"', '#', '$', '%', '&', '/', '(', ')', '=', '?', '`', '\b',
  '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', 'A', '~', '\n',
  0,  'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', 'O', 'A', '*',   0,
  '*',  'Z', 'X', 'C', 'V', 'B', 'N', 'M', ';', ':', '_',   0,   '*',   0,
  ' ',   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
  0,   0, '>',  0,   0,   0
};

#endif /* KEYBOARD_H */
