#ifndef PAGE_UPDATE_H
#define PAGE_UPDATE_H

#include <Arduino.h>

static const char pageUpdateTitle[] PROGMEM = "ATS-Mini Update";

static const char pageUpdate[] PROGMEM = R"HTML(<H1>{{title}}</H1>
{{{navigation}}}
<TABLE COLUMNS="1">
  <TR><TD CLASS="CENTER"><STRONG>OTA is temporarily disabled.</STRONG></TD></TR>
  <TR><TD CLASS="CENTER">AMIR EDITION is running under Diamond Dual Boot. Use Diamond's slot installer to update the selected firmware slot safely.</TD></TR>
</TABLE>
)HTML";

static const char pageUpdateBusy[] PROGMEM = "";
static const char pageUpdateComplete[] PROGMEM = "";

#endif // PAGE_UPDATE_H
