#include "Memories.h"
#include "Utils.h"
#include "Storage.h"
#include "KeyboardUtf8.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <mutex>
#include <freertos/semphr.h>

// All slot access and the derived index share the same lock. Never return
// pointers into memories: the web task can replace them while we draw.
static StaticSemaphore_t memoryMutexStorage;
static SemaphoreHandle_t memoryMutex;
static std::mutex memoryLabelMutex;

struct MemoryLock
{
  MemoryLock() { xSemaphoreTake(memoryMutex, portMAX_DELAY); }
  ~MemoryLock() { xSemaphoreGive(memoryMutex); }
};

static Memory *memories = nullptr;
static char (*memoryLabels)[49] = nullptr;
static uint8_t nameIndex[MEMORY_COUNT];
static int nameCount = 0;
static bool indexDirty = true;
static constexpr uint8_t MEMORY_LABELS_VERSION = 1;

// Called once during startup, before loading preferences or starting network tasks.
bool memoriesInit()
{
  memoryMutex = xSemaphoreCreateMutexStatic(&memoryMutexStorage);
  memories = static_cast<Memory *>(ps_calloc(MEMORY_COUNT, sizeof(Memory)));
  memoryLabels = static_cast<char (*)[49]>(ps_calloc(MEMORY_COUNT, sizeof(*memoryLabels)));
  return(memoryMutex != nullptr && memories != nullptr && memoryLabels != nullptr);
}

int getTotalMemories() { return(MEMORY_COUNT); }

bool memoriesLoadLabels()
{
  Preferences store;
  if(!store.begin("memlabels", true, STORAGE_PARTITION)) return false;
  const uint8_t version = store.getUChar("Version", MEMORY_LABELS_VERSION);
  if(version != MEMORY_LABELS_VERSION)
  {
    store.end();
    return false;
  }
  {
    MemoryLock lock;
    for(uint8_t slot = 0; slot < MEMORY_COUNT; ++slot)
    {
      char key[8];
      snprintf(key, sizeof(key), "L%02u", slot);
      size_t length = store.getString(key, memoryLabels[slot], sizeof(memoryLabels[slot]));
      if(length >= sizeof(memoryLabels[slot]) || !KeyboardUtf8::valid(memoryLabels[slot]))
        memoryLabels[slot][0] = '\0';
    }
    indexDirty = true;
  }
  store.end();
  return true;
}

bool getMemoryLabel(uint8_t slot, char (&label)[49])
{
  if(slot >= MEMORY_COUNT) return false;
  MemoryLock lock;
  if(memoryLabels[slot][0])
    memcpy(label, memoryLabels[slot], sizeof(memoryLabels[slot]));
  else
  {
    memcpy(label, memories[slot].name, sizeof(memories[slot].name));
    label[sizeof(memories[slot].name)] = '\0';
  }
  return true;
}

bool setMemoryLabel(uint8_t slot, const char *label, const Memory *expected)
{
  if(slot >= MEMORY_COUNT || !label) return false;
  const size_t length = strlen(label);
  if(length > 48 || !KeyboardUtf8::valid(label)) return false;

  // Serialize label persistence with slot replacement/identity changes.
  std::lock_guard<std::mutex> labelLock(memoryLabelMutex);
  {
    MemoryLock lock;
    const Memory &current = memories[slot];
    if(!current.freq) return false;
    // A name editor may remain open while another path replaces this slot.
    // Refuse to attach the old text to a different station identity.
    if(expected && (current.freq != expected->freq ||
                    current.mode != expected->mode ||
                    current.band != expected->band)) return false;
  }
  Preferences store;
  if(!store.begin("memlabels", false, STORAGE_PARTITION)) return false;
  store.putUChar("Version", MEMORY_LABELS_VERSION);
  char key[8];
  snprintf(key, sizeof(key), "L%02u", slot);
  bool saved = length ? store.putString(key, label) == length :
    (!store.isKey(key) || store.remove(key));
  store.end();
  if(!saved) return false;

  {
    MemoryLock lock;
    memset(memories[slot].name, 0, sizeof(memories[slot].name));
    if(length <= sizeof(memories[slot].name) - 1 && KeyboardUtf8::ascii(label))
      memcpy(memories[slot].name, label, length);
    memcpy(memoryLabels[slot], label, length + 1);
    indexDirty = true;
  }
  prefsRequestSave(SAVE_MEMORIES, true);
  return true;
}

Memory getMemory(uint8_t slot)
{
  // Public callers may originate from UI, storage or network-facing code.
  // Return an empty entry for an invalid slot instead of indexing past the array.
  if(slot >= MEMORY_COUNT || !memories || !memoryMutex) return {};
  MemoryLock lock;
  return(memories[slot]);
}

static bool memoryIdentityChanged(const Memory &left, const Memory &right)
{
  return(left.freq && (left.freq != right.freq || left.mode != right.mode ||
                       left.band != right.band || !right.freq));
}

static void clearStoredMemoryLabel(uint8_t slot)
{
  Preferences store;
  if(!store.begin("memlabels", false, STORAGE_PARTITION)) return;
  char key[8];
  snprintf(key, sizeof(key), "L%02u", slot);
  if(store.isKey(key)) store.remove(key);
  store.end();
}

void setMemory(uint8_t slot, const Memory &memory)
{
  if(slot >= MEMORY_COUNT) return;
  std::lock_guard<std::mutex> labelLock(memoryLabelMutex);
  bool clearLabel = false;
  {
    MemoryLock lock;
    clearLabel = memoryIdentityChanged(memories[slot], memory);
    memories[slot] = memory;
    if(clearLabel) memoryLabels[slot][0] = '\0';
    indexDirty = true;
  }
  if(clearLabel) clearStoredMemoryLabel(slot);
}

void setMemories(const Memory *replacement)
{
  if(!replacement) return;
  std::lock_guard<std::mutex> labelLock(memoryLabelMutex);
  bool clearLabels[MEMORY_COUNT] = {};
  {
    MemoryLock lock;
    for(uint8_t slot = 0; slot < MEMORY_COUNT; ++slot)
    {
      clearLabels[slot] = memoryIdentityChanged(memories[slot], replacement[slot]);
      if(clearLabels[slot]) memoryLabels[slot][0] = '\0';
    }
    memcpy(memories, replacement, MEMORY_COUNT * sizeof(Memory));
    indexDirty = true;
  }

  bool any = false;
  for(bool clear : clearLabels) any |= clear;
  if(any)
  {
    Preferences store;
    if(store.begin("memlabels", false, STORAGE_PARTITION))
    {
      for(uint8_t slot = 0; slot < MEMORY_COUNT; ++slot)
      {
        if(!clearLabels[slot]) continue;
        char key[8];
        snprintf(key, sizeof(key), "L%02u", slot);
        if(store.isKey(key)) store.remove(key);
      }
      store.end();
    }
  }
}

static bool hasLegacyMemoryName(const char (&name)[10])
{
  for(size_t i = 0; i < sizeof(name); ++i)
    if(name[i] && name[i] != ' ') return true;
  return false;
}

static bool hasMemoryName(uint8_t slot)
{
  return(memories[slot].freq && (memoryLabels[slot][0] || hasLegacyMemoryName(memories[slot].name)));
}

bool findMemoryName(uint32_t freq, uint8_t mode, uint8_t band, uint8_t preferred, char (&name)[49])
{
  MemoryLock lock;
  name[0] = '\0';
  if(preferred<MEMORY_COUNT)
  {
    const Memory &memory = memories[preferred];
    if(memory.freq==freq && memory.mode==mode && hasMemoryName(preferred))
    {
      if(memoryLabels[preferred][0])
        memcpy(name, memoryLabels[preferred], sizeof(memoryLabels[preferred]));
      else
      {
        memcpy(name, memory.name, sizeof(memory.name));
        name[sizeof(memory.name)] = '\0';
      }
      return(true);
    }
  }

  // Rebuild lazily so a complete preferences load sorts only once.
  if(indexDirty)
  {
    nameCount = 0;
    for(int i=0 ; i<MEMORY_COUNT ; i++)
      if(hasMemoryName(i)) nameIndex[nameCount++] = i;
    std::sort(nameIndex, nameIndex + nameCount, [](uint8_t a, uint8_t b) {
      const Memory &left = memories[a], &right = memories[b];
      if(left.freq != right.freq) return(left.freq < right.freq);
      if(left.mode != right.mode) return(left.mode < right.mode);
      return(a < b);
    });
    indexDirty = false;
  }

  const auto *first = std::lower_bound(nameIndex, nameIndex + nameCount, freq, [mode](uint8_t slot, uint32_t hz) {
    const Memory &memory = memories[slot];
    return(memory.freq<hz || (memory.freq==hz && memory.mode<mode));
  });

  int match = -1;
  for(const auto *entry=first ; entry<nameIndex + nameCount ; entry++)
  {
    int slot = *entry;
    const Memory &memory = memories[slot];
    if(memory.freq!=freq || memory.mode!=mode) break;
    // Matches are in slot order; keep the first unless this band matches.
    if(match<0 || memory.band==band) match = slot;
    if(memory.band==band) break;
  }
  if(match<0) return(false);
  if(memoryLabels[match][0])
    memcpy(name, memoryLabels[match], sizeof(memoryLabels[match]));
  else
  {
    memcpy(name, memories[match].name, sizeof(memories[match].name));
    name[sizeof(memories[match].name)] = '\0';
  }
  return(true);
}

//
// Check if given memory entry belongs to given band
//
bool isMemoryInBand(const Band *band, const Memory *memory)
{
  // Validate Hz before conversion can truncate or wrap the frequency.
  if(!isFreqInBand(band, memory->freq)) return(false);
  if(memory->mode==FM && band->bandMode!=FM) return(false);
  if(memory->mode!=FM && band->bandMode==FM) return(false);
  return(true);
}
