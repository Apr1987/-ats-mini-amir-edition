#ifndef KEYBOARD_H
#define KEYBOARD_H

#include <stdint.h>

using KeyboardDone = void (*)(const char *text);

bool keyboardActive();
void keyboardStartText(const char *title, const char *initial, uint8_t maxLength, KeyboardDone done, bool secret = false);
void keyboardOpenWiFiManager();
void keyboardOpenMemoryName(uint8_t slot);
void keyboardRotate(int16_t delta);
void keyboardClick(bool shortPress);
void drawKeyboard();

#endif // KEYBOARD_H
