#include "encoder_decoder.hpp"

#include <cassert>
#include <iostream>

using namespace amir::boot_hub;

int main() {
  EncoderDecoder decoder;
  decoder.reset(false, false, false, 0);

  assert(decoder.updateQuadrature(true, false) == 0);
  assert(decoder.updateQuadrature(true, true) == 0);
  assert(decoder.updateQuadrature(false, true) == 0);
  assert(decoder.updateQuadrature(false, false) == 1);

  assert(decoder.updateQuadrature(false, true) == 0);
  assert(decoder.updateQuadrature(true, true) == 0);
  assert(decoder.updateQuadrature(true, false) == 0);
  assert(decoder.updateQuadrature(false, false) == -1);

  bool short_press = false;
  bool long_press = false;
  decoder.updateButton(true, 100000, short_press, long_press);
  decoder.updateButton(true, 125000, short_press, long_press);
  assert(!short_press && !long_press);
  decoder.updateButton(false, 300000, short_press, long_press);
  decoder.updateButton(false, 325000, short_press, long_press);
  assert(short_press && !long_press);

  decoder.updateButton(true, 400000, short_press, long_press);
  decoder.updateButton(true, 425000, short_press, long_press);
  decoder.updateButton(false, 1200000, short_press, long_press);
  decoder.updateButton(false, 1225000, short_press, long_press);
  assert(!short_press && long_press);

  std::cout << "BOOT HUB encoder decoder tests passed\n";
}
