#include "power_control.hpp"

namespace amir::boot_hub {
// The service is intentionally a small hardware boundary. Timing, confirmation
// and wake-source setup live in the ESP-IDF adapter; host builds never touch GPIO.
}
