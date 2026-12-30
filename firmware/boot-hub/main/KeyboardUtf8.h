#ifndef KEYBOARD_UTF8_H
#define KEYBOARD_UTF8_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Small allocation-free UTF-8 helpers used by the on-device text editor.
// They preserve code-point boundaries; they do not perform Arabic shaping.
namespace KeyboardUtf8
{
inline size_t sequenceLength(uint8_t lead)
{
  if(lead < 0x80) return 1;
  if(lead >= 0xC2 && lead <= 0xDF) return 2;
  if(lead >= 0xE0 && lead <= 0xEF) return 3;
  if(lead >= 0xF0 && lead <= 0xF4) return 4;
  return 0;
}

inline bool validSequence(const char *text, size_t offset, size_t length)
{
  const uint8_t lead = (uint8_t)text[offset];
  const size_t count = sequenceLength(lead);
  if(!count || offset + count > length) return false;
  for(size_t i = 1; i < count; ++i)
    if(((uint8_t)text[offset + i] & 0xC0) != 0x80) return false;
  if(count == 3)
  {
    const uint8_t second = (uint8_t)text[offset + 1];
    if((lead == 0xE0 && second < 0xA0) || (lead == 0xED && second >= 0xA0)) return false;
  }
  if(count == 4)
  {
    const uint8_t second = (uint8_t)text[offset + 1];
    if((lead == 0xF0 && second < 0x90) || (lead == 0xF4 && second >= 0x90)) return false;
  }
  return true;
}

inline size_t next(const char *text, size_t offset)
{
  const size_t length = strlen(text);
  if(offset >= length) return length;
  const size_t count = sequenceLength((uint8_t)text[offset]);
  if(!count || !validSequence(text, offset, length)) return offset + 1;
  return offset + count;
}

inline size_t previous(const char *text, size_t offset)
{
  const size_t length = strlen(text);
  if(offset > length) offset = length;
  if(!offset) return 0;
  size_t candidate = offset - 1;
  while(candidate && (((uint8_t)text[candidate] & 0xC0) == 0x80)) --candidate;
  return candidate;
}

inline size_t safePrefix(const char *text, size_t maxBytes)
{
  const size_t length = strlen(text);
  size_t offset = 0;
  while(offset < length)
  {
    if(!validSequence(text, offset, length)) break;
    const size_t end = next(text, offset);
    if(end > maxBytes) break;
    offset = end;
  }
  return offset;
}

inline size_t count(const char *text)
{
  const size_t length = strlen(text);
  size_t total = 0;
  for(size_t offset = 0; offset < length; offset = next(text, offset)) ++total;
  return total;
}

inline bool ascii(const char *text)
{
  for(const unsigned char *p = (const unsigned char *)text; *p; ++p)
    if(*p > 0x7E) return false;
  return true;
}

inline bool valid(const char *text)
{
  const size_t length = strlen(text);
  for(size_t offset = 0; offset < length;)
  {
    if(!validSequence(text, offset, length)) return false;
    offset += sequenceLength((uint8_t)text[offset]);
  }
  return true;
}
}

#endif // KEYBOARD_UTF8_H
