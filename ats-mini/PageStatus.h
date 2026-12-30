#ifndef PAGE_STATUS_H
#define PAGE_STATUS_H

#include <Arduino.h>

static const char pageStatusTitle[] PROGMEM = "AMIR EDITION | Receiver";

static const char pageStatus[] PROGMEM = R"HTML(<H1>{{title}}</H1>
{{{navigation}}}
<SECTION CLASS="STATUS-GRID" aria-label="Receiver status">
  <DIV CLASS="STATUS-CARD"><SPAN CLASS="K">Frequency</SPAN><SPAN CLASS="V">{{frequency}}</SPAN></DIV>
  <DIV CLASS="STATUS-CARD"><SPAN CLASS="K">Band / Mode</SPAN><SPAN CLASS="V">{{band}}{{mode}}</SPAN></DIV>
  <DIV CLASS="STATUS-CARD"><SPAN CLASS="K">Signal strength</SPAN><SPAN CLASS="V">{{rssi}} dBµV</SPAN></DIV>
  <DIV CLASS="STATUS-CARD"><SPAN CLASS="K">Signal to noise</SPAN><SPAN CLASS="V">{{snr}} dB</SPAN></DIV>
  <DIV CLASS="STATUS-CARD"><SPAN CLASS="K">Battery</SPAN><SPAN CLASS="V">{{battery}} V</SPAN></DIV>
  <DIV CLASS="STATUS-CARD"><SPAN CLASS="K">Firmware</SPAN><SPAN CLASS="V">{{version}}</SPAN></DIV>
</SECTION>
<TABLE COLUMNS="2">
  <TR><TH COLSPAN="2" CLASS="HEADING">Device and network</TH></TR>
  <TR><TD CLASS="LABEL">IP Address</TD><TD><A HREF="http://{{ip}}">{{ip}}</A> ({{ssid}})</TD></TR>
  <TR><TD CLASS="LABEL">MAC Address</TD><TD>{{mac}}</TD></TR>
  <TR><TD CLASS="LABEL">Date / Time</TD><TD>{{time}}</TD></TR>
</TABLE>
<P CLASS="CENTER"><A HREF="/screenshot.bmp">Download display screenshot</A></P>
)HTML";

#endif // PAGE_STATUS_H
