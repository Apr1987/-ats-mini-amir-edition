#ifndef PERSIAN_TEXT_H
#define PERSIAN_TEXT_H
#include <stddef.h>
namespace PersianText {
// Contextually shapes Arabic/Persian letters. Output remains logical-order UTF-8.
bool shape(const char *input, char *output, size_t outputSize);
}
#endif
