#include "KeyboardUtf8.h"
#include <assert.h>
#include <string.h>

int main()
{
  const char persian[] = "سلام";
  assert(KeyboardUtf8::valid(persian));
  assert(KeyboardUtf8::count(persian) == 4);

  size_t cursor = strlen(persian);
  for(int i = 0; i < 4; ++i) cursor = KeyboardUtf8::previous(persian, cursor);
  assert(cursor == 0);

  cursor = KeyboardUtf8::next(persian, 0);
  assert(cursor == 2);
  assert(KeyboardUtf8::previous(persian, cursor) == 0);

  const char mixed[] = "DX سلام 123";
  assert(KeyboardUtf8::valid(mixed));
  assert(KeyboardUtf8::safePrefix(mixed, 5) == 5);

  const char truncated[] = {char(0xD8), char(0xB3), char(0xD9), 0};
  assert(!KeyboardUtf8::valid(truncated));
  assert(KeyboardUtf8::safePrefix(truncated, 3) == 2);

  const char continuation[] = {char(0x80), 0};
  assert(!KeyboardUtf8::valid(continuation));
  assert(KeyboardUtf8::ascii("DX Station 123"));
  assert(!KeyboardUtf8::ascii("ایستگاه"));
  return 0;
}
