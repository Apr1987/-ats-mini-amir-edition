#include "ui_controller.hpp"
#include "board_profile.hpp"

extern "C" void app_main(void) {
  // Hardware startup is deliberately not enabled in this scaffold.
  // The next integration step will initialize the ATS Mini display,
  // encoder and persistent storage behind tested interfaces.
  static amir::boot_hub::UiController ui(
#if defined(AMIR_BOARD_OSPI)
      amir::boot_hub::BoardVariant::Ospi
#else
      amir::boot_hub::BoardVariant::Qspi
#endif
  );
  (void)ui;
}
