#ifndef SPLASH_H
#define SPLASH_H

#include <Arduino.h>

#ifdef AMIR_DIAMOND_SAFE_SLOT
// Keep the secondary receiver's splash asset separate from Diamond's shared boot image.
#define SPLASH_PATH      "/amir-splash.png"
#define SPLASH_TEMP_PATH "/amir-splash.png.tmp"
#else
#define SPLASH_PATH      "/splash.png"
#define SPLASH_TEMP_PATH "/splash.png.tmp"
#endif

bool splashDraw();
String splashValidate();

#endif // SPLASH_H
