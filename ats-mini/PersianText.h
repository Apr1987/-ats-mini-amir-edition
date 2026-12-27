#ifndef PERSIAN_TEXT_H
#define PERSIAN_TEXT_H
#include <stddef.h>
namespace PersianText {
// Contextually shapes Arabic/Persian letters. Output remains logical-order UTF-8.
bool shape(const char *input, char *output, size_t outputSize);
// Reorders already-shaped text for a simple RTL paragraph, preserving LTR runs.
bool visualOrder(const char *input, char *output, size_t outputSize);
}
#endif
