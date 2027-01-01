#include "Common.h"
#include "Draw.h"
#include "Utils.h"
#include "EIBI.h"
#include "Button.h"

#include <HTTPClient.h>
#include <WiFi.h>
#include <LittleFS.h>
#include <FS.h>

#include <ctype.h>
#include <string.h>
#include <time.h>
#include <stdlib.h>

#define EIBI_PATH "/schedules.bin"
#define TEMP_PATH "/schedules.tmp"
#ifndef EIBI_URL
#define EIBI_URL  "http://eibispace.de/dx/eibi.txt"
#endif

extern ButtonTracker pb1;

const BandLabel bandLabels[] =
{
  {  472,   479,  "630m (CW)"     },
  {  500,   518,  "NAVTEX"        },
  {  525,  1705,  "MW Broadcast"  },
  { 1600,  1800,  "Top Band"      },
  { 2300,  2495,  "120m BC"       },
  { 3200,  3400,  "90m BC"        },
  { 3500,  3800,  "80m (Amateur)" },
  { 3700,  3800,  "80m (SSB)"     },
  { 3900,  4000,  "75m BC"        },
  { 4720,  4750,  "60m (Amateur)" },
  { 4750,  4995,  "60m BC"        },
  { 5900,  6200,  "49m BC"        },
  { 7000,  7040,  "40m (CW)"      },
  { 7040,  7100,  "40m (DIGI)"    },
  { 7100,  7200,  "40m (SSB)"     },
  { 7200,  7600,  "41m BC"        },
  { 9400,  9900,  "31m BC"        },
  {10100, 10140,  "30m (CW)"      },
  {10136, 10140,  "30m (FT8)"     },
  {10140, 10150,  "30m (DIGI)"    },
  {11600, 12100,  "25m BC"        },
  {14000, 14070,  "20m (CW)"      },
  {14070, 14100,  "20m (DIGI/FT8)"},
  {14100, 14350,  "20m (SSB)"     },
  {15100, 15800,  "19m BC"        },
  {18068, 18110,  "17m (CW)"      },
  {18100, 18110,  "17m (FT8)"     },
  {18110, 18168,  "17m (SSB)"     },
  {17480, 17900,  "16m BC"        },
  {21000, 21070,  "15m (CW)"      },
  {21070, 21100,  "15m (DIGI/FT8)"},
  {21100, 21450,  "15m (SSB)"     },
  {21450, 21850,  "13m BC"        },
  {24890, 24915,  "12m (CW)"      },
  {24915, 24925,  "12m (FT8)"     },
  {24925, 24990,  "12m (SSB)"     },
  {26960, 27410,  "11m (CB)"      },
  {25670, 26100,  "11m BC"        },
  {28000, 28120,  "10m (CW)"      },
  {28120, 28190,  "10m (DIGI/FT8)"},
  {28200, 29700,  "10m (SSB/FM)"  },
  {26100, 26500,  "11m BC"        },
  {29600, 30000,  "9m BC"         }
};

// FIXME: this might be slow
bool eibiAvailable()
{
  return(LittleFS.exists(EIBI_PATH));
}

static bool entryIsNow(const StationSchedule *entry, int now)
{
  // Check if entry applies to all hours
  if(entry->start_h < 0 || entry->end_h < 0) return(true);

  // These are starting/ending times in minutes
  int start = entry->start_h * 60 + entry->start_m;
  int end   = entry->end_h * 60 + entry->end_m;

  // Check for inclusive schedule
  if(start <= end && now >= start && now <= end) return(true);

  // Check for exclusive schedule
  if(start > end && (now >= start || now <= end)) return(true);

  // Nope
  return(false);
}

const StationSchedule *eibiNext(uint16_t freq, uint8_t hour, uint8_t minute, size_t *offset)
{
  // Will return this static entry
  static StationSchedule entry;

  // Must have valid offset
  if(!offset) return(NULL);

  // If no valid offset yet, find some
  if(*offset==(size_t)-1) eibiLookup(freq, hour, minute, offset);

  // Open file with EIBI data
  fs::File file = LittleFS.open(EIBI_PATH, "rb");
  if(!file) return(NULL);

  StationSchedule *result = NULL;
  int now = hour * 60 + minute;

  // Go to the starting offset
  if(!file.seek(*offset, fs::SeekSet))
  {
    file.close();
    return(NULL);
  }

  while(file.read((uint8_t*)&entry, sizeof(entry)) == sizeof(entry))
  {
    if((entry.freq>freq) && entryIsNow(&entry, now))
    {
      *offset = file.position() - sizeof(entry);
      result = &entry;
      break;
    }
  }

  file.close();
  return(result);
}

const StationSchedule *eibiPrev(uint16_t freq, uint8_t hour, uint8_t minute, size_t *offset)
{
  // Will return this static entry
  static StationSchedule entry;

  // Must have valid offset
  if(!offset) return(NULL);

  // If no valid offset yet, find some
  if(*offset==(size_t)-1) eibiLookup(freq, hour, minute, offset);

  // Open file with EIBI data
  fs::File file = LittleFS.open(EIBI_PATH, "rb");
  if(!file) return(NULL);

  StationSchedule *result = NULL;
  int now = hour * 60 + minute;

  for(size_t pos = *offset; file.seek(pos, fs::SeekSet);)
  {
    if(file.read((uint8_t*)&entry, sizeof(entry)) != sizeof(entry)) break;

    if((entry.freq<freq) && entryIsNow(&entry, now))
    {
      *offset = pos;
      result = &entry;
      break;
    }
    // Avoid unsigned underflow and an unnecessary seek to SIZE_MAX at the
    // beginning of the schedule file.
    if(pos < sizeof(entry)) break;
    pos -= sizeof(entry);
  }

  file.close();
  return(result);
}

const StationSchedule *eibiAtSameFreq(uint8_t hour, uint8_t minute, size_t *offset, bool same)
{
  // Will return this static entry
  static StationSchedule entry;

  // Must have valid offset
  if(!offset) return(NULL);

  // Open file with EIBI data
  fs::File file = LittleFS.open(EIBI_PATH, "rb");
  if(!file) return(NULL);

  // Read current entry to get frequency
  StationSchedule e0;
  if(!file.seek(*offset, fs::SeekSet) || file.read((uint8_t*)&e0, sizeof(e0)) != sizeof(e0))
  {
    file.close();
    return(NULL);
  }

  StationSchedule *result = NULL;
  int now = hour * 60 + minute;

  if(same && entryIsNow(&e0, now))
  {
    entry = e0;
    result = &entry;
    file.close();
    return(result);
  }

  while(file.read((uint8_t*)&entry, sizeof(entry)) == sizeof(entry))
  {
    if(entry.freq != e0.freq)
      break;
    else if(entryIsNow(&entry, now))
    {
      *offset = file.position() - sizeof(entry);
      result = &entry;
      break;
    }
  }

  file.close();
  return(result);
}

const StationSchedule *eibiLookup(uint16_t freq, uint8_t hour, uint8_t minute, size_t *offset)
{
  // Will return this static entry
  static StationSchedule entry;

  // Open file with EIBI data
  fs::File file = LittleFS.open(EIBI_PATH, "rb");
  if(!file) return(NULL);

  // Set up binary search
  const ssize_t total = file.size() / sizeof(entry);
  if(total <= 0)
  {
    file.close();
    if(offset) *offset = static_cast<size_t>(-1);
    return(NULL);
  }
  ssize_t left = 0;
  ssize_t right = total - 1;
  ssize_t match = -1;
  ssize_t mid;

  // Search for the frequency
  while(left <= right)
  {
    // Go to the middle entry
    mid = (left + right) / 2;

    // Save current offset, correcting for file size
    if(offset) *offset = (mid<0? 0 : mid>=total? total-1 : mid) * sizeof(entry);

    // Go to the middle entry
    if(!file.seek(mid * sizeof(entry), fs::SeekSet))
    {
      file.close();
      return(NULL);
    }

    // Read middle entry
    if(file.read((uint8_t*)&entry, sizeof(entry)) != sizeof(entry))
    {
      file.close();
      return(NULL);
    }

    // Compare frequency
    if(entry.freq < freq)
      left = mid + 1;
    else if(entry.freq > freq)
      right = mid - 1;
    else
    {
      match = mid;
      right = mid - 1;
    }
  }

  // Drop out if not found
  if(match < 0)
  {
    file.close();
    return(NULL);
  }

  // If found entry is not the same as the last read entry...
  if(match != mid)
  {
    // Read the right entry
    if(file.seek(match * sizeof(entry), fs::SeekSet))
      if(file.read((uint8_t*)&entry, sizeof(entry)) == sizeof(entry))
        mid = match;

    // Drop out if failed to read
    if(match != mid)
    {
      file.close();
      return(NULL);
    }
  }

  // This is our current time in minutes
  int now = hour * 60 + minute;

  // Keep reading entries from file
  do
  {
    // Report offset within the file
    if(offset) *offset = file.position() - sizeof(entry);

    // Match frequency
    if(entry.freq != freq) break;

    // Match time
    if(entryIsNow(&entry, now))
    {
      file.close();
      return(&entry);
    }
  }
  while(file.read((uint8_t*)&entry, sizeof(entry)) == sizeof(entry));

  // Not found
  file.close();
  return(NULL);
}

char replace_accented_char(char c)
{
  switch((unsigned char)c)
  {
    // Lowercase vowels with accents
    case 0xE1: case 0xE0: case 0xE2: case 0xE3: case 0xE4: return 'a'; // á, à, â, ã, ä
    case 0xE9: case 0xE8: case 0xEA: case 0xEB: return 'e';             // é, è, ê, ë
    case 0xED: case 0xEC: case 0xEE: case 0xEF: return 'i';            // í, ì, î, ï
    case 0xF3: case 0xF2: case 0xF4: case 0xF5: case 0xF6: return 'o';  // ó, ò, ô, õ, ö
    case 0xFA: case 0xF9: case 0xFB: case 0xFC: return 'u';             // ú, ù, û, ü
    // Uppercase vowels with accents
    case 0xC1: case 0xC0: case 0xC2: case 0xC3: case 0xC4: return 'A';  // Á, À, Â, Ã, Ä
    case 0xC9: case 0xC8: case 0xCA: case 0xCB: return 'E';             // É, È, Ê, Ë
    case 0xCD: case 0xCC: case 0xCE: case 0xCF: return 'I';             // Í, Ì, Î, Ï
    case 0xD3: case 0xD2: case 0xD4: case 0xD5: case 0xD6: return 'O';  // Ó, Ò, Ô, Õ, Ö
    case 0xDA: case 0xD9: case 0xDB: case 0xDC: return 'U';             // Ú, Ù, Û, Ü
    // Other special chars
    case 0xF1: return 'n';  // ñ
    case 0xD1: return 'N';  // Ñ
    case 0xE7: return 'c';  // ç
    case 0xC7: return 'C';  // Ç
    default: return c;      // No change
  }
}

static bool eibiParseLine(const char *line, StationSchedule &entry)
{
  char nameStr[sizeof(entry.name) + 1] = {0};
  char freqStr[15] = {0};
  char timeStr[10] = {0};
  char tmpCol[12]  = {0};
  char *p, *t;

  // Scan line for data
  if(sscanf(line, "%14c%9c%11c%24c", freqStr, timeStr, tmpCol, nameStr) != 4)
    return(false);

  // Terminate found data
  freqStr[14] = '\0';
  timeStr[9] = '\0';
  nameStr[24] = '\0';

  // Parse frequency
  entry.freq = (uint16_t)atof(freqStr);
  if(!entry.freq) return(false);

  // Parse time
  int sh, sm, eh, em;
  if(sscanf(timeStr, "%2d%2d-%2d%2d", &sh, &sm, &eh, &em) != 4) return(false);
  entry.start_h = sh;
  entry.start_m = sm;
  entry.end_h   = eh;
  entry.end_m   = em;

  // Remove jammers
  if(strstr(nameStr, "Jammer")) return(false);

  // Remove leading and trailing white space from name
  for(p = nameStr ; *p==' ' || *p=='\t' ; ++p);
  size_t nameLength = strlen(p);
  while(nameLength && (p[nameLength - 1] == ' ' || p[nameLength - 1] == '\t'))
    p[--nameLength] = '\0';

  if(!*p) return false;

  // Replace accented characters
  for (t = p; *t != '\0'; t++) {
    *t = replace_accented_char(*t);
  }

  // Copy name
  strncpy(entry.name, p, sizeof(entry.name) - 1);
  entry.name[sizeof(entry.name)-1] = '\0';

  // Done
  return(true);
}

static bool eibiWriteLegacyLine(char *line, size_t length, fs::File &file,
                                  int &lineCount, int byteCount, const char *message)
{
  // Trim without forming a pointer before the start of an empty line.
  size_t first = 0;
  while(first < length && (unsigned char)line[first] <= ' ') ++first;
  while(length > first && (unsigned char)line[length - 1] <= ' ') --length;
  line[length] = '\\0';

  if(first == length || !isdigit((unsigned char)line[first])) return true;
  StationSchedule entry;
  if(!eibiParseLine(line + first, entry)) return true;
  if(file.write((const uint8_t*)&entry, sizeof(entry)) != sizeof(entry)) return false;
  ++lineCount;
  if(!(lineCount & 31))
  {
    char statusMessage[64];
    snprintf(statusMessage, sizeof(statusMessage), "... %d bytes, %d entries ...", byteCount, lineCount);
    statusShow(message, statusMessage, 0);
    drawScreen();
  }
  return true;
}

bool eibiLoadSchedule()
{
  static const char *eibiMessage = "Loading EiBi Schedule";
  HTTPClient http;

  // Need to be connected to the network
  consumeAbortPending();
  if(getWiFiStatus() < 2)
    return(false);

  statusShow(eibiMessage, "Connecting...", 0);
  drawScreen();

  // Open HTTP connection to EiBi site
  http.setUserAgent(getUserAgent());
  http.begin(EIBI_URL);
  if(http.GET() != HTTP_CODE_OK)
  {
    statusShow(eibiMessage, "Failed connecting to EiBi!");
    http.end();
    return(false);
  }

  // Open file in the local flash file system
  fs::File file = LittleFS.open(TEMP_PATH, "wb");
  if(!file)
  {
    statusShow(eibiMessage, "Failed opening local storage!");
    http.end();
    return(false);
  }

  // Start loading data
  WiFiClient *stream = http.getStreamPtr();
  int totalLen = http.getSize();
  int byteCnt = 0, lineCnt = 0, charCnt = 0;
  char charBuf[200];
  bool lineOverflow = false;
  bool readFailed = false;
  uint32_t lastDataAt = millis();
  if(!stream) { file.close(); http.end(); LittleFS.remove(TEMP_PATH); return false; }

  for(byteCnt = charCnt = lineCnt = 0 ; (http.connected() || stream->available()) && (totalLen<0 || byteCnt<totalLen) ; )
  {
    if(consumeAbortPending())
    {
      file.close();
      http.end();
      LittleFS.remove(TEMP_PATH);
      statusShow(eibiMessage, "CANCELED!");
      return(false);
    }

    size_t room = sizeof(charBuf) - charCnt;
    if(totalLen>=0 && room>size_t(totalLen-byteCnt)) room = totalLen-byteCnt;
    int count = stream->read((uint8_t *)charBuf + charCnt, room);
    if(count<=0)
    {
      if(!http.connected() && !stream->available()) break;
      if(millis() - lastDataAt > 15000UL) { readFailed = true; break; }
      delay(1);
      continue;
    }
    lastDataAt = millis();

    const int end = charCnt + count;
    for(int pos = charCnt ; pos<end ; ++pos)
    {
      const char c = charBuf[pos];
      ++byteCnt;
      if(c == '\\n')
      {
        if(!lineOverflow && !eibiWriteLegacyLine(charBuf, (size_t)charCnt, file, lineCnt, byteCnt, eibiMessage))
        {
          file.close(); http.end(); LittleFS.remove(TEMP_PATH);
          statusShow(eibiMessage, "Storage write failed; old schedule kept");
          return false;
        }
        charCnt = 0;
        lineOverflow = false;
      }
      else if(!lineOverflow)
      {
        if(charCnt < (int)sizeof(charBuf) - 1)
          charBuf[charCnt++] = c;
        else
          lineOverflow = true;
      }
    }
  }

  // Only accept an unterminated final record when the server supplied a
  // Content-Length and every advertised byte arrived.
  if(lineOverflow || (charCnt && (totalLen < 0 || byteCnt != totalLen)))
    readFailed = true;
  else if(charCnt && !eibiWriteLegacyLine(charBuf, (size_t)charCnt, file, lineCnt, byteCnt, eibiMessage))
  {
    file.close(); http.end(); LittleFS.remove(TEMP_PATH);
    statusShow(eibiMessage, "Storage write failed; old schedule kept");
    return false;
  }

  // Done with file and HTTP connection. Reject truncated or empty downloads.
  // Unknown-length streams can end cleanly only at a record boundary; an
  // overlong final record is always rejected. A valid final unterminated line
  // has already been parsed above.
  file.close();
  http.end();
  fs::File completed = LittleFS.open(TEMP_PATH, "rb");
  const size_t completedSize = completed ? completed.size() : 0;
  if(completed) completed.close();
  if(readFailed || !lineCnt || completedSize != (size_t)lineCnt * sizeof(StationSchedule) ||
     (totalLen >= 0 && byteCnt != totalLen))
  {
    LittleFS.remove(TEMP_PATH);
    statusShow(eibiMessage, "Invalid download; old schedule kept");
    return false;
  }
  LittleFS.remove("/schedules.bak");
  const bool hadOld = LittleFS.exists(EIBI_PATH);
  if(hadOld && !LittleFS.rename(EIBI_PATH, "/schedules.bak"))
  { LittleFS.remove(TEMP_PATH); statusShow(eibiMessage, "Could not protect old schedule"); return false; }
  if(!LittleFS.rename(TEMP_PATH, EIBI_PATH))
  {
    const bool restored = !hadOld || LittleFS.rename("/schedules.bak", EIBI_PATH);
    statusShow(eibiMessage, restored ? "Activation failed; old schedule restored" : "Activation failed; backup retained");
    return false;
  }
  LittleFS.remove("/schedules.bak");

  // Success
  identifyFrequency(currentFrequency);
  statusShow(eibiMessage, "DONE!");
  return(true);
}


// Full EiBi CSV cache. Kept separately from the compact legacy lookup file so
// the existing on-frequency station identification remains backward compatible.
#define EIBI_FULL_PATH "/eibi-full.bin"
#define EIBI_FULL_TEMP "/eibi-full.tmp"
#define EIBI_FULL_BACKUP "/eibi-full.bak"
#define EIBI_FULL_MAX_BYTES 1500000UL

bool eibiFullAvailable()
{
  fs::File file = LittleFS.open(EIBI_FULL_PATH, "rb");
  if(!file) return false;
  const size_t size = file.size();
  bool valid = size >= sizeof(EiBiEntry) && size % sizeof(EiBiEntry) == 0;
  file.close();
  return valid;
}

size_t eibiFullCount()
{
  fs::File file = LittleFS.open(EIBI_FULL_PATH, "rb");
  if(!file) return 0;
  const size_t size = file.size();
  size_t count = (size >= sizeof(EiBiEntry) && size % sizeof(EiBiEntry) == 0)
                   ? size / sizeof(EiBiEntry) : 0;
  file.close();
  return count;
}

bool eibiFullRead(size_t index, EiBiEntry *entry)
{
  if(!entry) return false;
  fs::File file = LittleFS.open(EIBI_FULL_PATH, "rb");
  if(!file) return false;
  const size_t size = file.size();
  const size_t entrySize = sizeof(EiBiEntry);
  const size_t count = (size >= entrySize && size % entrySize == 0) ? size / entrySize : 0;
  bool ok = index < count;
  if(ok)
  {
    const size_t offset = index * entrySize;
    ok = file.seek(offset, fs::SeekSet) &&
         file.read((uint8_t*)entry, entrySize) == entrySize;
  }
  file.close();
  return ok;
}

static void eibiCopyField(char *dst, size_t size, const char *src)
{
  if(!size) return;
  while(*src==' ' || *src=='\t') ++src;
  size_t len = strlen(src);
  while(len && (src[len-1]==' ' || src[len-1]=='\t' || src[len-1]=='\r')) --len;
  if(len >= size) len = size - 1;
  memcpy(dst, src, len);
  dst[len] = '\0';
}

// EiBi CSV uses semicolons. Quoted fields and doubled quotes are accepted.
static uint8_t eibiSplitCsv(char *line, char fields[][80], uint8_t capacity)
{
  uint8_t count = 0;
  char *p = line;
  while(count < capacity)
  {
    char *out = fields[count];
    size_t used = 0;
    bool quoted = *p == '"';
    bool quoteClosed = !quoted;
    if(quoted) ++p;
    while(*p)
    {
      if(quoted && *p == '"')
      {
        if(p[1] == '"')
        {
          if(used >= 79) return 0;
          out[used++] = '"';
          p += 2;
          continue;
        }
        ++p;
        quoteClosed = true;
        while(*p == ' ' || *p == '\t') ++p;
        if(*p && *p != ';') return 0;
        break;
      }
      if(!quoted && *p == ';') break;
      if(used >= 79) return 0; // Reject rather than silently truncate a field.
      out[used++] = *p++;
    }
    if(!quoteClosed) return 0;
    out[used] = '\0';
    ++count;
    if(*p == ';') { ++p; continue; }
    if(*p) return 0;
    break;
  }
  return count;
}

static bool eibiParseCsvLine(char *line, EiBiEntry &entry)
{
  if((uint8_t)line[0] == 0xEF && (uint8_t)line[1] == 0xBB && (uint8_t)line[2] == 0xBF)
    line += 3;
  char fields[11][80] = {};
  if(eibiSplitCsv(line, fields, 11) < 8) return false;

  char *end = NULL;
  const double frequency = strtod(fields[0], &end);
  while(end && (*end == ' ' || *end == '\t')) ++end;
  if(end == fields[0] || (end && *end) || frequency <= 0.0 || frequency > 30000.0) return false;

  int sh, sm, eh, em;
  if(strlen(fields[1]) != 9 || sscanf(fields[1], "%2d%2d-%2d%2d", &sh, &sm, &eh, &em) != 4) return false;
  if(sh < 0 || sh > 24 || eh < 0 || eh > 24 ||
     sm < 0 || sm > 59 || em < 0 || em > 59 ||
     (sh == 24 && sm) || (eh == 24 && em)) return false;

  memset(&entry, 0, sizeof(entry));
  entry.freq10 = (uint32_t)(frequency * 10.0 + 0.5);
  entry.startMinute = sh * 60 + sm;
  entry.endMinute = eh * 60 + em;
  eibiCopyField(entry.days, sizeof(entry.days), fields[2]);
  eibiCopyField(entry.country, sizeof(entry.country), fields[3]);
  eibiCopyField(entry.station, sizeof(entry.station), fields[4]);
  eibiCopyField(entry.language, sizeof(entry.language), fields[5]);
  eibiCopyField(entry.target, sizeof(entry.target), fields[6]);
  eibiCopyField(entry.txSite, sizeof(entry.txSite), fields[7]);
  if(fields[8][0]) eibiCopyField(entry.persistence, sizeof(entry.persistence), fields[8]);
  if(fields[9][0]) eibiCopyField(entry.startDate, sizeof(entry.startDate), fields[9]);
  if(fields[10][0]) eibiCopyField(entry.stopDate, sizeof(entry.stopDate), fields[10]);
  return entry.station[0] != '\0';
}

static uint8_t eibiDayNumber(const char *text)
{
  static const char *const names[] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
  for(uint8_t i = 0; i < 7; ++i)
    if(strstr(text, names[i])) return i;
  return 7;
}

static uint8_t eibiDaysMask(const char *days)
{
  if(!days[0] || !strcmp(days, "-") || strstr(days, "irr") || strstr(days, "alt"))
    return 0x7f;

  // EiBi also uses compact weekday digits: 1=Mon ... 7=Sun (e.g. 1245).
  bool numericDays = true;
  uint8_t numericMask = 0;
  for(const char *digit = days; *digit; ++digit)
  {
    if(*digit < '1' || *digit > '7') { numericDays = false; break; }
    numericMask |= (1U << (*digit - '1'));
  }
  if(numericDays && numericMask) return numericMask;

  uint8_t mask = 0;
  const char *p = days;
  while(*p)
  {
    uint8_t first = eibiDayNumber(p);
    if(first < 7)
    {
      uint8_t last = first;
      const char *dash = strchr(p + 2, '-');
      if(dash && dash < p + 7)
      {
        uint8_t parsed = eibiDayNumber(dash + 1);
        if(parsed < 7) last = parsed;
      }
      for(uint8_t day = first, guard = 0; guard < 7; day = (day + 1) % 7, ++guard)
      {
        mask |= (1U << day);
        if(day == last) break;
      }
      p += 2;
    }
    else ++p;
  }
  // Unknown/irregular EiBi notation is shown permissively rather than hidden.
  return mask ? mask : 0x7f;
}

bool eibiFullIsOnAir(const EiBiEntry *entry)
{
  if(!entry) return false;
  uint8_t hour = 0, minute = 0;
  if(!clockGetHM(&hour, &minute)) return false;
  const time_t nowEpoch = time(NULL);
  struct tm date = {};
  if(!gmtime_r(&nowEpoch, &date)) return false;
  const uint8_t today = (date.tm_wday + 6) % 7; // EiBi: Monday = bit 0
  const uint16_t now = hour * 60 + minute;
  const uint16_t start = entry->startMinute;
  const uint16_t finish = entry->endMinute;

  // Persistence code 8 marks inactive records. "alt" and "irr" are not
  // reliable scheduled transmissions and must never produce a green state.
  if(atoi(entry->persistence) == 8 || strstr(entry->days, "alt") || strstr(entry->days, "irr"))
    return false;

  // EiBi persistence code 6 carries a DDMM start/stop date range.
  if(atoi(entry->persistence) == 6)
  {
    auto parseDayMonth = [](const char *value, uint16_t *dayMonth) -> bool
    {
      uint8_t digits[4], count = 0;
      for(const char *p = value; *p; ++p)
        if(*p >= '0' && *p <= '9')
        {
          if(count >= 4) return false;
          digits[count++] = *p - '0';
        }
      if(count != 4) return false;
      const uint8_t day = digits[0] * 10 + digits[1];
      const uint8_t month = digits[2] * 10 + digits[3];
      if(day < 1 || day > 31 || month < 1 || month > 12) return false;
      *dayMonth = month * 100 + day;
      return true;
    };
    uint16_t first = 0, last = 0;
    if(parseDayMonth(entry->startDate, &first) && parseDayMonth(entry->stopDate, &last))
    {
      const uint16_t current = (date.tm_mon + 1) * 100 + date.tm_mday;
      const bool inRange = first <= last
        ? current >= first && current <= last
        : current >= first || current <= last;
      if(!inRange) return false;
    }
  }

  // Monthly weekday notation (e.g. 1.Sa = first Saturday) for any weekday.
  bool hasMonthlyRule = false;
  bool matchesMonthlyRule = false;
  for(const char *p = entry->days; p[0] && p[1] && p[2] && p[3]; ++p)
  {
    if(p[0] < '1' || p[0] > '5' || p[1] != '.') continue;
    const uint8_t weekday = eibiDayNumber(p + 2);
    if(weekday >= 7) continue;
    hasMonthlyRule = true;
    const uint8_t ordinal = p[0] - '0';
    if(today == weekday && (uint8_t)((date.tm_mday - 1) / 7 + 1) == ordinal)
      matchesMonthlyRule = true;
  }
  if(hasMonthlyRule && !matchesMonthlyRule) return false;

  const uint8_t mask = eibiDaysMask(entry->days);

  if(start == finish || (start == 0 && finish == 1440))
    return (mask & (1U << today)) != 0;
  if(start < finish)
    return now >= start && now < finish && (mask & (1U << today));
  if(now >= start) return (mask & (1U << today)) != 0;
  const uint8_t previous = (today + 6) % 7;
  return now < finish && (mask & (1U << previous));
}

bool eibiFullIsReceived(const EiBiEntry *entry)
{
  extern uint32_t currentFrequency;
  extern uint8_t currentMode;
  extern uint8_t signalQualityCurrentRssi, signalQualityCurrentSnr;
  extern uint32_t signalQualitySampleAt, signalQualityStableSince;
  extern uint32_t signalQualitySampleFrequency;
  extern uint8_t signalQualitySampleMode;
  if(!entry || !eibiFullIsOnAir(entry) || currentMode != AM) return false;

  const uint32_t now = millis();
  if(!signalQualitySampleAt || now - signalQualitySampleAt > 2500UL ||
     now - signalQualityStableSince < 1200UL ||
     signalQualitySampleMode != AM ||
     signalQualitySampleFrequency != currentFrequency) return false;

  const uint32_t scheduledHz = entry->freq10 * 100UL;
  const uint32_t difference = currentFrequency > scheduledHz
    ? currentFrequency - scheduledHz : scheduledHz - currentFrequency;
  return difference <= 1000UL && signalQualityCurrentRssi >= 20 && signalQualityCurrentSnr >= 4;
}

static uint8_t eibiWeekday(uint16_t year, uint8_t month, uint8_t day)
{
  // Gregorian weekday calculation, Sunday=0. Independent of local timezone/DST.
  static const uint8_t offsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if(month < 3) --year;
  return (year + year / 4 - year / 100 + year / 400 +
          offsets[month - 1] + day) % 7;
}

static uint8_t eibiLastSunday(uint16_t year, uint8_t month)
{
  static const uint8_t monthDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  uint8_t lastDay = monthDays[month - 1];
  if(month == 2 && (!(year % 4) && ((year % 100) || !(year % 400)))) ++lastDay;
  return lastDay - eibiWeekday(year, month, lastDay);
}

static void eibiCurrentSeason(char *url, size_t size)
{
  const time_t nowEpoch = time(NULL);
  struct tm utc = {};
  if(!gmtime_r(&nowEpoch, &utc)) { snprintf(url, size, "http://www.eibispace.de/dx/eibi.txt"); return; }
  const uint16_t year = utc.tm_year + 1900;
  const uint8_t month = utc.tm_mon + 1;
  const uint8_t day = utc.tm_mday;

  const uint8_t marchSunday = eibiLastSunday(year, 3);
  const uint8_t octoberSunday = eibiLastSunday(year, 10);
  char season;
  uint16_t seasonYear;
  if(month > 3 && month < 10 ||
     (month == 3 && day >= marchSunday) ||
     (month == 10 && day < octoberSunday))
  {
    season = 'a';
    seasonYear = year;
  }
  else
  {
    season = 'b';
    seasonYear = (month < 3 || (month == 3 && day < marchSunday)) ? year - 1 : year;
  }
  snprintf(url, size, "http://www.eibispace.de/dx/sked-%c%02u.csv",
           season, (unsigned)(seasonYear % 100));
}

bool eibiLoadFullSchedule()
{
  if(getWiFiStatus() < 2) return false;

  char url[96];
  eibiCurrentSeason(url, sizeof(url));
  HTTPClient http;
  http.setUserAgent(getUserAgent());
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  statusShow("Loading EiBi database", "Connecting...", 0);
  drawScreen();

  bool started = http.begin(url);
  int responseCode = started ? http.GET() : -1;
  if(responseCode != HTTP_CODE_OK)
  {
    http.end();
    // A season file may not have been published yet. Try the immediately
    // preceding season before declaring the update unavailable.
    const char *slash = strrchr(url, '/');
    const char *name = slash ? slash + 1 : NULL;
    const char season = name ? name[5] : '\0'; // sked-b26.csv
    const char yearTens = name ? name[6] : '\0';
    const char yearOnes = name ? name[7] : '\0';
    if(name && !strncmp(name, "sked-", 5) && season == 'b' &&
       yearTens >= '0' && yearTens <= '9' && yearOnes >= '0' && yearOnes <= '9')
    {
      snprintf(url, sizeof(url), "http://www.eibispace.de/dx/sked-a%c%c.csv", yearTens, yearOnes);
    }
    else if(name && !strncmp(name, "sked-", 5) && season == 'a' &&
            yearTens >= '0' && yearTens <= '9' && yearOnes >= '0' && yearOnes <= '9')
    {
      const uint8_t year = (uint8_t)(((yearTens - '0') * 10 + (yearOnes - '0') + 99) % 100);
      snprintf(url, sizeof(url), "http://www.eibispace.de/dx/sked-b%02u.csv", year);
    }
    else
    {
      statusShow("EiBi database", "Download failed; cache kept", 5000);
      return false;
    }
    started = http.begin(url);
    responseCode = started ? http.GET() : -1;
    if(responseCode != HTTP_CODE_OK)
    {
      http.end();
      statusShow("EiBi database", "Current and previous season unavailable", 5000);
      return false;
    }
  }

  const int contentLength = http.getSize();
  WiFiClient *stream = http.getStreamPtr();
  if(!stream || contentLength > (int)EIBI_FULL_MAX_BYTES)
  { http.end(); statusShow("EiBi database", "Invalid response stream or size", 5000); return false; }

  fs::File file = LittleFS.open(EIBI_FULL_TEMP, "wb");
  if(!file)
  {
    http.end();
    statusShow("EiBi database", "Storage unavailable", 5000);
    return false;
  }

  char line[512];
  size_t used = 0, bytes = 0, entries = 0;
  bool overflow = false;
  uint32_t lastProgress = 0;
  uint32_t lastDataAt = millis();
  bool readFailed = false;
  while(http.connected() || stream->available())
  {
    if(consumeAbortPending())
    {
      file.close(); http.end(); LittleFS.remove(EIBI_FULL_TEMP);
      statusShow("EiBi database", "Canceled; cache kept", 4000);
      return false;
    }
    int c = stream->read();
    if(c < 0)
    {
      if(!http.connected() && !stream->available()) break;
      if(millis() - lastDataAt > 15000UL) { readFailed = true; break; }
      delay(1); continue;
    }
    lastDataAt = millis();
    ++bytes;
    if(bytes > EIBI_FULL_MAX_BYTES)
    {
      file.close(); http.end(); LittleFS.remove(EIBI_FULL_TEMP);
      statusShow("EiBi database", "File exceeds safe size", 5000);
      return false;
    }
    if(c == '\n')
    {
      line[used] = '\0';
      if(!overflow)
      {
        EiBiEntry entry;
        if(eibiParseCsvLine(line, entry))
        {
          if(file.write((const uint8_t*)&entry, sizeof(entry)) != sizeof(entry))
          {
            file.close(); http.end(); LittleFS.remove(EIBI_FULL_TEMP);
            statusShow("EiBi database", "Storage full; cache kept", 5000);
            return false;
          }
          ++entries;
        }
      }
      used = 0;
      overflow = false;
      if(entries - lastProgress >= 256)
      {
        lastProgress = entries;
        char progress[48];
        snprintf(progress, sizeof(progress), "%u entries", (unsigned)entries);
        statusShow("Loading EiBi database", progress, 0);
        drawScreen();
      }
    }
    else if(c != '\r')
    {
      if(used < sizeof(line) - 1) line[used++] = (char)c;
      else overflow = true;
    }
  }
  if(used && !overflow)
  {
    line[used] = '\0';
    EiBiEntry entry;
    if(eibiParseCsvLine(line, entry))
    {
      if(file.write((const uint8_t*)&entry, sizeof(entry)) == sizeof(entry)) ++entries;
      else readFailed = true;
    }
  }

  file.close();
  http.end();
  fs::File completed = LittleFS.open(EIBI_FULL_TEMP, "rb");
  const size_t completedSize = completed ? completed.size() : 0;
  if(completed) completed.close();
  if(readFailed || entries < 20 || completedSize != entries * sizeof(EiBiEntry) ||
     (contentLength >= 0 && bytes != (size_t)contentLength))
  {
    LittleFS.remove(EIBI_FULL_TEMP);
    statusShow("EiBi database", "Invalid or incomplete data", 5000);
    return false;
  }

  // Keep the last known-good database until the new file is safely activated.
  LittleFS.remove(EIBI_FULL_BACKUP);
  const bool hadPrevious = LittleFS.exists(EIBI_FULL_PATH);
  if(hadPrevious && !LittleFS.rename(EIBI_FULL_PATH, EIBI_FULL_BACKUP))
  {
    LittleFS.remove(EIBI_FULL_TEMP);
    statusShow("EiBi database", "Could not protect old cache", 5000);
    return false;
  }
  if(!LittleFS.rename(EIBI_FULL_TEMP, EIBI_FULL_PATH))
  {
    const bool restored = !hadPrevious || LittleFS.rename(EIBI_FULL_BACKUP, EIBI_FULL_PATH);
    LittleFS.remove(EIBI_FULL_TEMP);
    statusShow("EiBi database", restored ? "Activation failed; old cache restored" : "Activation failed; backup retained", 5000);
    return false;
  }
  LittleFS.remove(EIBI_FULL_BACKUP);

  char summary[48];
  snprintf(summary, sizeof(summary), "%u entries ready", (unsigned)entries);
  statusShow("EiBi database updated", summary, 4000);
  return true;
}


// Filter queries are independent and combined with AND semantics. The All-fields
// query is an additional global text condition. A sparse match index bounds flash
// reads while keeping RAM use fixed and small.
#define EIBI_FILTER_CHECKPOINT_STRIDE 32
#define EIBI_FILTER_CHECKPOINT_CAPACITY 512

struct EiBiFilterCheckpoint
{
  uint32_t fileOffset;
  uint32_t matchIndex;
};

static char eibiFilterText[EIBI_FILTER_COUNT][40] = {};
static uint8_t eibiFilterUiField = EIBI_FILTER_ALL;
static size_t eibiFilteredEntries = 0;
static EiBiFilterCheckpoint eibiFilterCheckpoints[EIBI_FILTER_CHECKPOINT_CAPACITY];
static uint16_t eibiFilterCheckpointCount = 0;

static bool eibiContainsIgnoreCase(const char *text, const char *query)
{
  if(!query || !query[0]) return true;
  if(!text) return false;
  const size_t n = strlen(query);
  for(; *text; ++text)
  {
    size_t i = 0;
    while(i < n && text[i] &&
          tolower((unsigned char)text[i]) == tolower((unsigned char)query[i])) ++i;
    if(i == n) return true;
  }
  return false;
}

static bool eibiMatchesField(const EiBiEntry &entry, uint8_t field, const char *query)
{
  if(!query || !query[0]) return true;
  char frequency[16];
  if(field == EIBI_FILTER_FREQUENCY)
    snprintf(frequency, sizeof(frequency), "%lu.%lu",
             (unsigned long)(entry.freq10 / 10),
             (unsigned long)(entry.freq10 % 10));
  switch(field)
  {
    case EIBI_FILTER_STATION: return eibiContainsIgnoreCase(entry.station, query);
    case EIBI_FILTER_COUNTRY: return eibiContainsIgnoreCase(entry.country, query);
    case EIBI_FILTER_LANGUAGE: return eibiContainsIgnoreCase(entry.language, query);
    case EIBI_FILTER_TARGET: return eibiContainsIgnoreCase(entry.target, query);
    case EIBI_FILTER_DAYS: return eibiContainsIgnoreCase(entry.days, query);
    case EIBI_FILTER_TX_SITE: return eibiContainsIgnoreCase(entry.txSite, query);
    case EIBI_FILTER_PERSISTENCE: return eibiContainsIgnoreCase(entry.persistence, query);
    case EIBI_FILTER_FREQUENCY: return eibiContainsIgnoreCase(frequency, query);
    default:
      return eibiContainsIgnoreCase(entry.station, query) ||
             eibiContainsIgnoreCase(entry.country, query) ||
             eibiContainsIgnoreCase(entry.language, query) ||
             eibiContainsIgnoreCase(entry.target, query) ||
             eibiContainsIgnoreCase(entry.days, query) ||
             eibiContainsIgnoreCase(entry.txSite, query) ||
             eibiContainsIgnoreCase(entry.persistence, query) ||
             eibiContainsIgnoreCase(frequency, query);
  }
}

static bool eibiEntryMatches(const EiBiEntry &entry)
{
  for(uint8_t field = 0; field < EIBI_FILTER_COUNT; ++field)
    if(!eibiMatchesField(entry, field, eibiFilterText[field])) return false;
  return true;
}

static void eibiRebuildFilterIndex()
{
  eibiFilteredEntries = 0;
  eibiFilterCheckpointCount = 0;
  fs::File file = LittleFS.open(EIBI_FULL_PATH, "rb");
  if(!file) return;

  EiBiEntry entry;
  while(true)
  {
    const uint32_t offset = (uint32_t)file.position();
    if(file.read((uint8_t*)&entry, sizeof(entry)) != sizeof(entry)) break;
    if(!eibiEntryMatches(entry)) continue;

    if((eibiFilteredEntries % EIBI_FILTER_CHECKPOINT_STRIDE) == 0 &&
       eibiFilterCheckpointCount < EIBI_FILTER_CHECKPOINT_CAPACITY)
    {
      EiBiFilterCheckpoint &checkpoint = eibiFilterCheckpoints[eibiFilterCheckpointCount++];
      checkpoint.fileOffset = offset;
      checkpoint.matchIndex = (uint32_t)eibiFilteredEntries;
    }
    ++eibiFilteredEntries;
  }
  file.close();
}

void eibiFullClearFilters()
{
  memset(eibiFilterText, 0, sizeof(eibiFilterText));
  eibiFilterUiField = EIBI_FILTER_ALL;
  eibiRebuildFilterIndex();
}

void eibiFullSetFilter(uint8_t field, const char *query)
{
  if(field >= EIBI_FILTER_COUNT) field = EIBI_FILTER_ALL;
  eibiFilterUiField = field;
  if(!query) query = "";
  if(field == EIBI_FILTER_ALL && !query[0])
    memset(eibiFilterText, 0, sizeof(eibiFilterText)); // Empty All-fields search is the clear-all action.
  else
  {
    strncpy(eibiFilterText[field], query, sizeof(eibiFilterText[field]) - 1);
    eibiFilterText[field][sizeof(eibiFilterText[field]) - 1] = '\0';
  }
  eibiRebuildFilterIndex();
}

const char *eibiFullFilterQuery() { return eibiFilterText[eibiFilterUiField]; }
const char *eibiFullFilterQueryForField(uint8_t field)
{
  return eibiFilterText[field < EIBI_FILTER_COUNT ? field : EIBI_FILTER_ALL];
}
uint8_t eibiFullFilterField() { return eibiFilterUiField; }
uint8_t eibiFullActiveFilterCount()
{
  uint8_t count = 0;
  for(uint8_t i = 0; i < EIBI_FILTER_COUNT; ++i)
    if(eibiFilterText[i][0]) ++count;
  return count;
}
size_t eibiFullFilteredCount() { return eibiFilteredEntries; }

bool eibiFullFilteredRead(size_t position, EiBiEntry *entry)
{
  if(!entry || position >= eibiFilteredEntries) return false;
  fs::File file = LittleFS.open(EIBI_FULL_PATH, "rb");
  if(!file) return false;

  uint32_t offset = 0;
  uint32_t found = 0;
  for(uint16_t i = 0; i < eibiFilterCheckpointCount; ++i)
  {
    const EiBiFilterCheckpoint &checkpoint = eibiFilterCheckpoints[i];
    if(checkpoint.matchIndex > position) break;
    offset = checkpoint.fileOffset;
    found = checkpoint.matchIndex;
  }

  if(!file.seek(offset, fs::SeekSet))
  {
    file.close();
    return false;
  }

  EiBiEntry candidate;
  bool result = false;
  while(file.read((uint8_t*)&candidate, sizeof(candidate)) == sizeof(candidate))
  {
    if(!eibiEntryMatches(candidate)) continue;
    if(found++ == position)
    {
      *entry = candidate;
      result = true;
      break;
    }
  }
  file.close();
  return result;
}
