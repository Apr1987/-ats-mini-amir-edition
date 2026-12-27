#ifndef AMIR_LANGUAGE_H
#define AMIR_LANGUAGE_H
#include <stdint.h>
extern uint8_t uiLanguageIdx;
const char *languageText(const char *english);
void languageSelect(int16_t delta);
#endif
