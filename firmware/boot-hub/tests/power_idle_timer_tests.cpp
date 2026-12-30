#include "power_control.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>

using amir::boot_hub::PowerIdleTimer;

int main() {
  PowerIdleTimer timer;
  assert(!timer.enabled());
  assert(timer.configure(5));
  assert(timer.enabled());
  assert(timer.timeoutMs() == 5000U);
  assert(!timer.tick(4999U));
  timer.notifyActivity();
  assert(!timer.tick(4999U));
  assert(timer.tick(1U));
  assert(!timer.enabled());
  assert(!timer.tick(10000U));
  assert(timer.configure(0));
  assert(!timer.enabled());
  assert(!timer.tick(100000U));
  assert(!timer.configure(86401U));
  std::cout << "BOOT HUB power idle timer tests passed\n";
  return 0;
}
