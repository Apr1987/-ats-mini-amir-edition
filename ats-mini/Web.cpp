#include "Web.h"
#include "Common.h"
#include "Storage.h"
#include "Themes.h"
#include "Utils.h"
#include "Menu.h"
#include "Memories.h"
#include "Draw.h"
#include "Splash.h"
#include "Screenshot.h"
#include "BleMode.h"
#include "Ota.h"
#include "History.h"
#include "EIBI.h"
#include "Patches.h"
#include "PageTemplate.h"
#include "PageCommon.h"
#include "PageStatus.h"
#include "PageMemory.h"
#include "PageConfig.h"
#include "PageWiFi.h"
#include "PageUpdate.h"
#include "PagePatches.h"

#include <new>
#include <stdio.h>
#include <mutex>
#include <atomic>
#include <cerrno>
#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <time.h>
#include <esp_heap_caps.h>


#define SPLASH_MAX_FILE_SIZE (512U * 1024U)

static String loginUsername = "";
static String loginPassword = "";
static std::mutex loginCredentialsMutex;
static AsyncWebServer server(80);

static void webSetConfig(AsyncWebServerRequest *request);
static void webSetWiFi(AsyncWebServerRequest *request);
static void webSetMemories(AsyncWebServerRequest *request);
static void webUploadSplash(AsyncWebServerRequest *request, const String &filename,
                            size_t index, uint8_t *data, size_t len, bool final);
static bool webIsAuthenticated(AsyncWebServerRequest *request);
static void webUploadFirmwareComplete(AsyncWebServerRequest *request);
static void webUpdatePage(AsyncWebServerRequest *request, const OtaStatus &status = otaStatus(), int code = 0);
static void webUploadFirmware(AsyncWebServerRequest *request, const String &filename,
                              size_t index, uint8_t *data, size_t len, bool final);
static void webPatchesPage(AsyncWebServerRequest *request);
static void webPatchesComplete(AsyncWebServerRequest *request);
static void webUploadPatch(AsyncWebServerRequest *request, const String &filename,
                           size_t index, uint8_t *data, size_t len, bool final);
static bool webParseUTCDateTime(const String &text, uint32_t *epoch);

static String webPage(const char *body, const char *title, std::initializer_list<PageValue> values,
                      std::initializer_list<PageFragment> fragments = {});
static const String webRadioPage();
static const String webMemoryPage();
static const String webConfigPage();
static const String webWiFiPage();

// Apply Config settings on the main task, alongside receiver controls.
static struct
{
  std::mutex mutex;
  bool pending = false;
  int layout, region, stereo, brightness, sleepTimer, sleepMode, offTimer;
  int usbMode, tcpMode, bleMode, rds, wifiPowerDbm, blePowerDbm;
  int utcOffset, themeIndex;
  bool clamp, reverseScroll, halfStep, acceleration, zoom, autoCapacitor;
  int pendingAmpClass = -1; // A form may omit the amplifier setting.
  float pendingBatteryFactor = 0; // Zero until a calibration or reset is requested.
  bool setClock;
  uint32_t epoch;
} configSettings;

static std::atomic<int> pendingWiFiMode{-1};
static std::atomic<uint32_t> pendingDxTuneHz{0};

// Async web requests run on a different task from the receiver control loop.
// Publish a coherent receiver snapshot instead of reading live globals there.
struct ReceiverSnapshot
{
  uint32_t frequencyHz = 0;
  uint8_t band = 0;
  uint8_t mode = 0;
  uint8_t rssi = 0;
  uint8_t snr = 0;
};
static std::mutex receiverSnapshotMutex;
static ReceiverSnapshot receiverSnapshot;

static void webUpdateReceiverSnapshot()
{
  const ReceiverSnapshot current = {
    currentFrequency, static_cast<uint8_t>(bandIdx >= 0 && bandIdx < getTotalBands() ? bandIdx : 0), currentMode, rssi, snr
  };
  std::lock_guard<std::mutex> lock(receiverSnapshotMutex);
  receiverSnapshot = current;
}

static ReceiverSnapshot webGetReceiverSnapshot()
{
  std::lock_guard<std::mutex> lock(receiverSnapshotMutex);
  return receiverSnapshot;
}

struct SplashUploadState
{
  bool incomplete;
  bool tooLarge;
};

static bool webIsAuthenticated(AsyncWebServerRequest *request)
{
  String username, password;
  {
    std::lock_guard<std::mutex> lock(loginCredentialsMutex);
    username = loginUsername;
    password = loginPassword;
  }
  return(username == "" || password == "" ||
         request->authenticate(username.c_str(), password.c_str()));
}

// One download owns the PSRAM buffer until completion, disconnect, or failure.
static struct
{
  enum State { Pending, Ready, Failed } state = Pending;
  std::mutex mutex;
  uint8_t *bmp = nullptr;
  char filename[sizeof("screenshot-yyyy-mm-dd-hh-mm-ss.bmp")];

  // Caller holds mutex, including on capture timeout or failure.
  void release()
  {
    free(bmp);
    bmp = nullptr;
  }
} screenshot;

static const char *webScreenshotAcquire()
{
  std::unique_lock<std::mutex> lock(screenshot.mutex);
  if(screenshot.bmp) return "A screenshot download is already in progress.";
  screenshot.bmp = (uint8_t *)heap_caps_malloc(BMP_FILE_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if(!screenshot.bmp) return "Unable to allocate screenshot buffer.";
  screenshot.state = screenshot.Pending;

  // Yield to the main loop, but do not hold up the async web task indefinitely.
  uint32_t started = millis();
  while(screenshot.state == screenshot.Pending && millis() - started < 1000)
  {
    lock.unlock();
    delay(1);
    lock.lock();
  }
  if(screenshot.state == screenshot.Ready) return nullptr;
  screenshot.release();
  return screenshot.state == screenshot.Pending ? "Receiver is busy. Try again." : "Unable to capture screenshot.";
}

static void webScreenshotRelease()
{
  std::lock_guard<std::mutex> lock(screenshot.mutex);
  screenshot.release();
}

void webScreenshotTick()
{
  // Capture between redraws. A timeout cancels pending work; once ready,
  // the buffer stays unchanged until the download ends.
  std::lock_guard<std::mutex> lock(screenshot.mutex);
  if(screenshot.bmp && screenshot.state == screenshot.Pending)
  {
    strcpy(screenshot.filename, "screenshot.bmp");
    if(clockGetDate(nullptr, nullptr, nullptr, nullptr))
    {
      time_t now = time(NULL) + getCurrentUTCOffset() * 15 * 60;
      struct tm fields;
      gmtime_r(&now, &fields);
      strftime(screenshot.filename, sizeof(screenshot.filename), "screenshot-%Y-%m-%d-%H-%M-%S.bmp", &fields);
    }
    screenshot.state = screenshotCaptureBmp(screenshot.bmp) ? screenshot.Ready : screenshot.Failed;
  }
}

// Apply queued web operations on the main task. Screenshot capture runs earlier
// in the loop so these potentially blocking operations cannot delay it.
bool webTick()
{
  otaTick();
  bool redraw = patchesTick();
  std::unique_lock<std::mutex> lock(configSettings.mutex);
  if(configSettings.pending)
  {
    utcOffsetIdx = configSettings.utcOffset;
    if(rdsModeIdx != configSettings.rds)
      doRDSMode(configSettings.rds - rdsModeIdx);
    if(configSettings.setClock) clockSetEpoch(configSettings.epoch);
    themeIdx = configSettings.themeIndex;
    scrollDirection = configSettings.reverseScroll? -1 : 1;
    zoomMenu = configSettings.zoom;
    setEncoderHalfStep(configSettings.halfStep);
    encoderAcceleration = configSettings.acceleration;
    uiLayoutIdx = configSettings.layout;
    if(FmRegionIdx != configSettings.region)
      doFmRegion(configSettings.region - FmRegionIdx);
    if(fmStereoIdx != configSettings.stereo)
      doFmStereo(configSettings.stereo - fmStereoIdx);
    if(configSettings.pendingBatteryFactor)
    {
      batteryFactor = configSettings.pendingBatteryFactor;
      configSettings.pendingBatteryFactor = 0;
    }
    currentBrt = configSettings.brightness;
    doBrt(0);
    currentSleep = configSettings.sleepTimer;
    sleepModeIdx = configSettings.sleepMode;
    if(offTimerMinutes != configSettings.offTimer)
    {
      offTimerMinutes = configSettings.offTimer;
      offTimerRestart();
    }
    if(wifiPowerDbm != configSettings.wifiPowerDbm)
    {
      int8_t previousPowerDbm = wifiPowerDbm.load();
      wifiPowerDbm = configSettings.wifiPowerDbm;
      if(!wifiApplyPower())
      {
        wifiPowerDbm = previousPowerDbm;
        wifiApplyPower();
        statusShow("Wi-Fi power failed", "Previous setting kept");
      }
    }
    if(blePowerDbm != configSettings.blePowerDbm)
    {
      blePowerDbm = configSettings.blePowerDbm;
      bleApplyPower();
    }
    usbModeIdx = configSettings.usbMode;
    tcpModeIdx = configSettings.tcpMode;
    if(configSettings.bleMode == BLE_UNPAIR_ALL || bleModeIdx != configSettings.bleMode)
    {
      bleModeIdx = configSettings.bleMode;
      bleInit(bleModeIdx);
    }
    if(audioClamp != configSettings.clamp)
    {
      audioClamp = configSettings.clamp;
      // Switch hardware mute methods if the receiver is currently muted.
      if(AUDIO_MUTE >= 0 && muteOn(MUTE_FORCE)) muteOn(MUTE_FORCE, true);
    }
    if(configSettings.pendingAmpClass >= 0)
      setAmpClassD(configSettings.pendingAmpClass == 1);
    configSettings.pendingAmpClass = -1;
    if(autoAntennaCapacitor != configSettings.autoCapacitor)
    {
      autoAntennaCapacitor = configSettings.autoCapacitor;
      if(currentMode != FM) selectBand(bandIdx, false);
    }
    prefsRequestSave(SAVE_SETTINGS, true);
    configSettings.pending = false;
    redraw = true;
  }
  lock.unlock();

  uint32_t dxFrequency = pendingDxTuneHz.exchange(0);
  if(dxFrequency)
  {
    if(tuneAMFrequency(dxFrequency))
    {
      currentCmd = CMD_NONE;
      prefsRequestSave(SAVE_SETTINGS | SAVE_BANDS);
      statusShow("DX frequency selected", "AM shortwave tuning");
    }
    else
      statusShow("DX tune failed", "Frequency not supported");
    redraw = true;
  }

  int wifiMode = pendingWiFiMode.exchange(-1);
  if(wifiMode >= 0)
  {
    wifiModeIdx = wifiMode;
    prefsRequestSave(SAVE_SETTINGS, true);
    netInit(wifiModeIdx);
    redraw = true;
  }
  webUpdateReceiverSnapshot();
  return redraw;
}

//
// Initialize internal web server
//
void webInit()
{
  // Reload authentication on each network initialization, but register routes once.
  prefs.begin("network", true, STORAGE_PARTITION);
  String username = prefs.getString("loginusername", "");
  String password = prefs.getString("loginpassword", "");
  prefs.end();
  {
    std::lock_guard<std::mutex> lock(loginCredentialsMutex);
    loginUsername = username;
    loginPassword = password;
  }

  static bool initialized = false;
  if(initialized) return;
  initialized = true;

  server.on("/", HTTP_ANY, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    request->send(200, "text/html", webRadioPage());
  });

  server.on("/memory", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    request->send(200, "text/html", webMemoryPage());
  });
  server.on("/memory", HTTP_POST, webSetMemories);

  // Antenna Assistant live snapshot. Measurements are captured only on explicit user action.
  server.on("/antenna/live.json", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    const ReceiverSnapshot snapshot = webGetReceiverSnapshot();
    char json[96];
    const int jsonLength = snprintf(
      json, sizeof(json),
      "{\"frequency_hz\":%lu,\"band\":%u,\"mode\":%u,\"rssi\":%u,\"snr\":%u}",
      (unsigned long)snapshot.frequencyHz,
      (unsigned)snapshot.band,
      (unsigned)snapshot.mode,
      (unsigned)snapshot.rssi,
      (unsigned)snapshot.snr);
    if(jsonLength < 0 || (size_t)jsonLength >= sizeof(json))
      return request->send(500, "text/plain", "Snapshot serialization failed");
    AsyncWebServerResponse *response = request->beginResponse(
      200, "application/json; charset=utf-8", String(json));
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
  });

  // Read-only heap telemetry for repeatable resource profiling.
  server.on("/system/resources.json", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    const uint32_t internalCaps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    const uint32_t psramCaps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    char json[256];
    const int jsonLength = snprintf(
      json, sizeof(json),
      "{\"internal_total\":%lu,\"internal_free\":%lu,\"internal_largest\":%lu,\"internal_min_free\":%lu,\"psram_total\":%lu,\"psram_free\":%lu,\"psram_largest\":%lu,\"psram_min_free\":%lu}",
      (unsigned long)heap_caps_get_total_size(internalCaps),
      (unsigned long)heap_caps_get_free_size(internalCaps),
      (unsigned long)heap_caps_get_largest_free_block(internalCaps),
      (unsigned long)heap_caps_get_minimum_free_size(internalCaps),
      (unsigned long)heap_caps_get_total_size(psramCaps),
      (unsigned long)heap_caps_get_free_size(psramCaps),
      (unsigned long)heap_caps_get_largest_free_block(psramCaps),
      (unsigned long)heap_caps_get_minimum_free_size(psramCaps));
    if(jsonLength < 0 || (size_t)jsonLength >= sizeof(json))
      return request->send(500, "text/plain", "Resource serialization failed");
    AsyncWebServerResponse *response = request->beginResponse(
      200, "application/json; charset=utf-8", String(json));
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
  });

  server.on("/quick", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    request->send(200, "text/html; charset=utf-8", R"HTML(
<!doctype html><html lang="fa" dir="rtl"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>AMIR EDITION | Quick Access</title>
<style>
:root{color-scheme:dark;font-family:system-ui,sans-serif;background:#101820;color:#edf3f7}
*{box-sizing:border-box}body{margin:0;padding:16px;max-width:1000px;margin-inline:auto}
h1{font-size:1.35rem;margin:0}p{color:#b8c6cf;line-height:1.7}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(190px,1fr));gap:10px;margin-top:14px}
.card{background:#182630;border:1px solid #304451;border-radius:12px;padding:13px;display:flex;flex-direction:column;gap:8px}
a,button{background:#243746;color:#fff;border:1px solid #496174;border-radius:9px;padding:9px 12px;text-decoration:none;font:inherit;cursor:pointer}
a:hover,button:hover{background:#315064}.card a{display:block;text-align:center}.pin{align-self:flex-start}.pinned{border-color:#2b9b8d}
#status{color:#b9d9eb}.nav{display:flex;gap:8px;flex-wrap:wrap;margin:12px 0}
</style></head><body>
<h1>دسترسی سریع | Quick Access</h1>
<p>میان‌برهای پرکاربرد را سنجاق کن تا در بخش دسترسی سریع خودت نمایش داده شوند. انتخاب‌ها فقط در همین مرورگر ذخیره می‌شوند.</p>
<div class="nav"><a href="/">صفحه اصلی رادیو</a><a href="/quick">دسترسی سریع</a><a href="/profiles">پروفایل‌های کاربری</a></div>
<p id="status" role="status" aria-live="polite"></p>
<h2>میان‌برهای سنجاق‌شده</h2><div id="pinned" class="grid"></div>
<h2>همه امکانات</h2><div id="all" class="grid"></div>
<script>
const KEY='amirEdition.quickAccess.v1';
const items=[
 {id:'radio',name:'صفحه اصلی رادیو',desc:'کنترل و وضعیت گیرنده',url:'/'},
 {id:'memory',name:'مدیریت حافظه',desc:'ذخیره و بازیابی فرکانس‌ها',url:'/memory'},
 {id:'antenna',name:'دستیار آنتن',desc:'آزمایش و مقایسه آنتن‌ها',url:'/antenna'},
 {id:'history',name:'تاریخچه دریافت',desc:'رکوردها، فیلترها و روند کیفیت',url:'/history'},
 {id:'dx',name:'کشف DX',desc:'ایستگاه‌ها، برنامه پخش و علاقه‌مندی‌ها',url:'/dx'},
 {id:'learn',name:'آموزش رادیو',desc:'درس‌ها و آزمون‌های کوتاه',url:'/learn'},
 {id:'config',name:'تنظیمات',desc:'پیکربندی گیرنده',url:'/config'},
 {id:'wifi',name:'مدیریت Wi-Fi',desc:'شبکه و اتصال بی‌سیم',url:'/wifi'}
];
function load(){try{const x=JSON.parse(localStorage.getItem(KEY)||'[]');return Array.isArray(x)?x.filter(id=>items.some(item=>item.id===id)):['radio','antenna','history','dx'];}catch(_){return ['radio','antenna','history','dx'];}}
let pinned=load();
function save(){try{localStorage.setItem(KEY,JSON.stringify(pinned));return true;}catch(_){return false;}}
function card(item,isPinned){
 const box=document.createElement('section');box.className='card'+(isPinned?' pinned':'');
 const title=document.createElement('strong');title.textContent=item.name;box.appendChild(title);
 const desc=document.createElement('small');desc.textContent=item.desc;box.appendChild(desc);
 const link=document.createElement('a');link.href=item.url;link.textContent='باز کردن';box.appendChild(link);
 const button=document.createElement('button');button.type='button';button.className='pin';button.textContent=isPinned?'حذف از دسترسی سریع':'سنجاق به دسترسی سریع';
 button.addEventListener('click',()=>{if(isPinned)pinned=pinned.filter(id=>id!==item.id);else if(!pinned.includes(item.id))pinned.push(item.id);const ok=save();render();document.getElementById('status').textContent=ok?'میان‌برها ذخیره شدند.':'ذخیره در مرورگر ناموفق بود.';});
 box.appendChild(button);return box;
}
function render(){
 const top=document.getElementById('pinned'),all=document.getElementById('all');top.replaceChildren();all.replaceChildren();
 items.filter(x=>pinned.includes(x.id)).forEach(x=>top.appendChild(card(x,true)));
 items.filter(x=>!pinned.includes(x.id)).forEach(x=>all.appendChild(card(x,false)));
 if(!top.children.length){const empty=document.createElement('p');empty.textContent='هنوز میان‌بری سنجاق نشده است.';top.appendChild(empty);}
}
render();
</script></body></html>
)HTML");
  });

  server.on("/antenna", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    request->send(200, "text/html; charset=utf-8", R"HTML(
<!doctype html>
<html lang="fa" dir="rtl">
<head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>AMIR EDITION | Smart Antenna Assistant</title>
<style>
:root{color-scheme:dark;font-family:system-ui,sans-serif;background:#101820;color:#edf3f7}
*{box-sizing:border-box}body{margin:0;padding:16px;max-width:1050px;margin-inline:auto}
header{display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap}
h1{font-size:1.35rem;margin:0}.sub,p{line-height:1.7;color:#b8c6cf}
.actions{display:flex;gap:8px;flex-wrap:wrap;margin:12px 0}
a,button{background:#243746;color:#fff;border:1px solid #496174;border-radius:9px;padding:9px 13px;text-decoration:none;font:inherit;cursor:pointer}
a:hover,button:hover{background:#315064}button:disabled{opacity:.45;cursor:not-allowed}
.panel{background:#182630;border:1px solid #304451;border-radius:12px;padding:14px;margin-top:12px}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(145px,1fr));gap:9px}
.metric{background:#20313d;border-radius:9px;padding:12px}.metric small{display:block;color:#aab8c3}
.metric strong{font-size:1.35rem;display:block;margin-top:5px;font-variant-numeric:tabular-nums}
select,input{background:#101820;color:#edf3f7;border:1px solid #496174;border-radius:8px;padding:10px;font:inherit;max-width:100%}
label{display:block;margin:8px 0}table{width:100%;border-collapse:collapse;white-space:nowrap}
td,th{text-align:right;padding:9px;border-bottom:1px solid #304451}
.wrap{overflow-x:auto;margin-top:10px}.note{background:#20313d;border-right:3px solid #76a9c7;padding:10px 12px;border-radius:6px}
input{background:#101820;color:#edf3f7;border:1px solid #496174;border-radius:8px;padding:9px;font:inherit;max-width:100%}
#status{color:#b9d9eb}.good{color:#a8d7b5}.warn{color:#f0c987}
@media(max-width:600px){body{padding:11px}.panel{padding:11px}td,th{font-size:.82rem;padding:7px}}
</style></head>
<body>
<header><h1>دستیار هوشمند آنتن | Smart Antenna Assistant</h1><small id="status">در حال اتصال...</small></header>
<p class="sub">اندازه‌گیری زنده از خود گیرنده و مقایسه‌ی کنترل‌شده‌ی آنتن‌ها. نتیجه فقط برای شرایط ثبت‌شده معتبر است.</p>
<div class="actions"><a href="/">رادیو</a><a href="/quick">دسترسی سریع</a><a href="/history">تاریخچه</a><a href="/dx">DX</a><a href="/learn">آموزش</a></div>
<section class="panel">
<strong>وضعیت فعلی گیرنده</strong>
<div class="grid" style="margin-top:10px">
<div class="metric"><small>فرکانس (Hz)</small><strong id="freq">—</strong></div>
<div class="metric"><small>مد</small><strong id="mode">—</strong></div>
<div class="metric"><small>RSSI</small><strong id="rssi">—</strong></div>
<div class="metric"><small>SNR</small><strong id="snr">—</strong></div>
</div>
<p class="note">قبل از ثبت هر نمونه، روی همان فرکانس و همان مد بمان. پس از جابه‌جایی آنتن چند لحظه برای پایدار شدن دریافت صبر کن، سپس «ثبت نمونه» را بزن.</p>
</section>
<section class="panel">
<strong>ثبت آزمایش آنتن</strong>
<label for="antenna">آنتن مورد آزمایش</label>
<select id="antenna">
<option value="تلسکوپی">تلسکوپی | Telescopic</option>
<option value="دوناتی">دوناتی پسیو | Passive donut</option>
<option value="سیم ۵ متری">سیم ۵ متری | 5 m wire</option>
<option value="سفارشی">نام دلخواه | Custom</option>
</select>
<label for="custom" id="customWrap" hidden>نام آنتن دلخواه</label>
<input id="custom" maxlength="24" placeholder="مثلاً سیم ۳ متری" hidden>
<div class="panel">
<strong>پروفایل‌های آنتن | Antenna Profiles</strong>
<p class="sub">نام و نوع آنتن‌های خودت را ذخیره کن تا برای آزمایش‌های بعدی سریع انتخاب شوند. اطلاعات فقط در همین مرورگر نگهداری می‌شود.</p>
<div class="actions">
<select id="profileSelect" aria-label="پروفایل آنتن"><option value="">انتخاب پروفایل ذخیره‌شده</option></select>
<button id="saveProfile" type="button">ذخیره پروفایل فعلی</button>
<button id="loadProfile" type="button">بارگذاری</button>
<button id="deleteProfile" type="button">حذف پروفایل</button>
</div>
<small id="profileStatus">هنوز پروفایلی ذخیره نشده است.</small>
</div>
<div class="panel">
<strong>هشدار کیفیت سیگنال | Signal Watch</strong>
<p class="sub">وقتی RSSI و SNR هر دو به آستانه‌های تعیین‌شده برسند، هشدار دیداری نمایش داده می‌شود. این قابلیت فقط پایش محلی است و تنظیم گیرنده را تغییر نمی‌دهد.</p>
<div class="actions">
<label>حداقل RSSI <input id="alertRssi" type="number" min="0" max="127" value="35" style="width:90px"></label>
<label>حداقل SNR <input id="alertSnr" type="number" min="0" max="127" value="8" style="width:90px"></label>
<button id="saveAlert" type="button">ذخیره آستانه‌ها</button>
</div>
<p id="signalAlert" class="note" role="status" aria-live="polite">پایش سیگنال خاموش است.</p>
</div>
<div class="actions"><button id="capture" onclick="captureSample()" disabled>ثبت یک نوبت آزمایش (۵ نمونه)</button><button onclick="exportCsv()">خروجی CSV</button><button onclick="clearData()">پاک‌کردن داده‌های این مرورگر</button></div>
<small id="captureHelp">برای هر آنتن حداقل ۳ نوبت ثبت کن. هر نوبت شامل ۵ خوانش است؛ آنتن‌ها را متناوب آزمایش کن.</small>
</section>
<section class="panel">
<strong>مقایسه‌ی منصفانه</strong>
<p>فقط نمونه‌هایی کنار هم قرار می‌گیرند که فرکانس، باند و مدشان دقیقاً یکسان باشد. برای هر آنتن تعداد نوبت‌ها و میانگین و بازه‌ی میانگین‌های هر نوبت نمایش داده می‌شود. پنج خوانش یک نوبت، پنج آزمایش مستقل محسوب نمی‌شوند. برای نتیجه بهتر، محل گیرنده، جهت آنتن، ساعت آزمایش، پهنای باند و تنظیمات AGC را ثابت نگه دار.</p>
<div class="wrap"><table><thead><tr><th>فرکانس</th><th>آنتن</th><th>تعداد نوبت</th><th>میانگین RSSI</th><th>بازه RSSI</th><th>میانگین SNR</th><th>بازه SNR</th></tr></thead><tbody id="results"></tbody></table></div>
<p id="compareNote" class="note">هنوز نمونه‌ای ثبت نشده است.</p>
</section>
<section class="panel">
<strong>نمونه‌های ثبت‌شده</strong>
<div class="wrap"><table><thead><tr><th>زمان</th><th>آنتن</th><th>فرکانس</th><th>مد</th><th>RSSI</th><th>SNR</th></tr></thead><tbody id="samples"></tbody></table></div>
</section>
<p class="sub">داده‌های این صفحه در حافظه‌ی مرورگر همین دستگاه ذخیره می‌شوند، نه در حافظه‌ی رادیو. با پاک‌کردن داده‌های سایت یا مرورگر ممکن است از بین بروند. خروجی CSV برای نگهداری نسخه‌ی پشتیبان است.</p>
<script>
const KEY='amirEdition.antennaTests.v1';
const PROFILE_KEY='amirEdition.antennaProfiles.v1';
const ALERT_KEY='amirEdition.signalWatch.v1';
const $=id=>document.getElementById(id);
const modes=['FM','LSB','USB','AM'];
let live=null, capturing=false, samples=loadSaved();
function loadSaved(){try{const x=JSON.parse(localStorage.getItem(KEY)||'[]');return Array.isArray(x)?x.filter(v=>v&&typeof v.antenna==='string'&&Number.isFinite(v.frequency_hz)&&Number.isFinite(v.rssi)&&Number.isFinite(v.snr)):[];}catch(_){return[];}}
function save(){try{localStorage.setItem(KEY,JSON.stringify(samples));return true;}catch(_){$('status').textContent='حافظه مرورگر پر یا غیرفعال است؛ داده‌ها فقط در حافظه موقت صفحه‌اند. CSV بگیر.';return false;}}
function antennaName(){return $('antenna').value==='سفارشی'?$('custom').value.trim():$('antenna').value;}
function loadProfiles(){try{const p=JSON.parse(localStorage.getItem(PROFILE_KEY)||'[]');return Array.isArray(p)?p.filter(x=>x&&typeof x.name==='string'&&typeof x.antenna==='string').slice(0,40):[];}catch(_){return[];}}
let profiles=loadProfiles();
function renderProfiles(){
 const select=$('profileSelect');select.replaceChildren();
 const empty=document.createElement('option');empty.value='';empty.textContent='انتخاب پروفایل ذخیره‌شده';select.appendChild(empty);
 profiles.forEach((p,i)=>{const option=document.createElement('option');option.value=String(i);option.textContent=p.name+' | '+p.antenna;select.appendChild(option);});
 $('profileStatus').textContent=profiles.length?'تعداد پروفایل‌های ذخیره‌شده: '+profiles.length+'/40':'هنوز پروفایلی ذخیره نشده است.';
}
function saveProfiles(){try{localStorage.setItem(PROFILE_KEY,JSON.stringify(profiles));return true;}catch(_){$('profileStatus').textContent='ذخیره‌سازی مرورگر در دسترس نیست.';return false;}}
$('saveProfile').addEventListener('click',()=>{
 const antenna=antennaName();if(!antenna){$('profileStatus').textContent='ابتدا نوع یا نام آنتن را مشخص کن.';return;}
 const name=prompt('نامی برای این پروفایل آنتن وارد کن:',antenna);if(!name||!name.trim())return;
 const clean=name.trim().slice(0,32),existing=profiles.findIndex(p=>p.name.toLowerCase()===clean.toLowerCase());
 if(existing>=0&&!confirm('پروفایلی با این نام وجود دارد. جایگزین شود؟'))return;
 const item={name:clean,antenna,updated_at:Date.now()};
 if(existing>=0)profiles[existing]=item;else if(profiles.length<40)profiles.push(item);else{$('profileStatus').textContent='ظرفیت ۴۰ پروفایل تکمیل است.';return;}
 if(saveProfiles()){renderProfiles();$('profileSelect').value=String(profiles.findIndex(p=>p.name===clean));$('profileStatus').textContent='پروفایل «'+clean+'» ذخیره شد.';}
});
$('loadProfile').addEventListener('click',()=>{
 const i=Number($('profileSelect').value);if(!Number.isInteger(i)||!profiles[i])return;
 const value=profiles[i].antenna,known=[...$('antenna').options].some(o=>o.value===value);
 if(known){$('antenna').value=value;$('custom').value='';}
 else{$('antenna').value='سفارشی';$('custom').value=value;}
 const custom=$('antenna').value==='سفارشی';$('custom').hidden=!custom;$('customWrap').hidden=!custom;
 $('capture').disabled=capturing||!live||!antennaName();$('profileStatus').textContent='پروفایل «'+profiles[i].name+'» بارگذاری شد.';
});
$('deleteProfile').addEventListener('click',()=>{
 const i=Number($('profileSelect').value);if(!Number.isInteger(i)||!profiles[i])return;
 if(!confirm('پروفایل «'+profiles[i].name+'» حذف شود؟'))return;
 profiles.splice(i,1);saveProfiles();renderProfiles();
});
let alertConfig={rssi:35,snr:8};
try{const saved=JSON.parse(localStorage.getItem(ALERT_KEY)||'null');if(saved&&Number.isFinite(saved.rssi)&&Number.isFinite(saved.snr)){alertConfig={rssi:Math.max(0,Math.min(127,saved.rssi)),snr:Math.max(0,Math.min(127,saved.snr))};}}catch(_){}
$('alertRssi').value=alertConfig.rssi;$('alertSnr').value=alertConfig.snr;
$('saveAlert').addEventListener('click',()=>{
 const rssi=Number($('alertRssi').value),snr=Number($('alertSnr').value);
 if(!Number.isInteger(rssi)||!Number.isInteger(snr)||rssi<0||rssi>127||snr<0||snr>127){$('signalAlert').textContent='آستانه‌ها باید عدد صحیح بین ۰ تا ۱۲۷ باشند.';return;}
 alertConfig={rssi,snr};try{localStorage.setItem(ALERT_KEY,JSON.stringify(alertConfig));$('signalAlert').textContent='پایش فعال است: هشدار در RSSI ≥ '+rssi+' و SNR ≥ '+snr+'.';}catch(_){$('signalAlert').textContent='ذخیره آستانه‌ها در مرورگر ناموفق بود.';}
});
function updateSignalAlert(){
 if(!live){$('signalAlert').textContent='در انتظار داده زنده گیرنده...';return;}
 const hit=Number(live.rssi)>=alertConfig.rssi&&Number(live.snr)>=alertConfig.snr;
 $('signalAlert').textContent=hit?'★ سیگنال مطلوب شناسایی شد: RSSI '+live.rssi+' / SNR '+live.snr+' (آستانه‌ها برآورده شدند).':'پایش فعال: RSSI '+live.rssi+' / SNR '+live.snr+'؛ منتظر رسیدن هر دو مقدار به آستانه هستیم.';
 $('signalAlert').className=hit?'note good':'note';
}
$('antenna').addEventListener('change',()=>{const custom=$('antenna').value==='سفارشی';$('custom').hidden=!custom;$('customWrap').hidden=!custom;$('capture').disabled=capturing||!live||!antennaName();});
$('custom').addEventListener('input',()=>$('capture').disabled=capturing||!live||!antennaName());
async function poll(){
 try{
  const response=await fetch('/antenna/live.json',{cache:'no-store'});if(!response.ok)throw Error('HTTP '+response.status);
  live=await response.json();
  $('freq').textContent=Number(live.frequency_hz).toLocaleString('en-US');
  $('mode').textContent=modes[live.mode]||('Mode '+live.mode);
  $('rssi').textContent=live.rssi;$('snr').textContent=live.snr;
  $('status').textContent='اتصال زنده برقرار است';
  updateSignalAlert();
  $('capture').disabled=capturing||!antennaName();
 }catch(e){$('status').textContent='دریافت داده زنده ناموفق: '+e.message;$('capture').disabled=true;}
}
async function captureSample(){
 if(!live||!antennaName()||capturing)return;
 const antenna=antennaName(), baseline={frequency_hz:Number(live.frequency_hz),band:Number(live.band),mode:Number(live.mode)};
 if(!Number.isFinite(baseline.frequency_hz))return;
 capturing=true;$('capture').disabled=true;
 $('captureHelp').textContent='در حال ثبت ۵ نمونه با فاصله‌ی ۱٫۵ ثانیه؛ لطفاً فرکانس و تنظیمات رادیو را تغییر نده...';
 const batch=[], batchId=Date.now();
 try{
  for(let i=0;i<5;i++){
   const response=await fetch('/antenna/live.json',{cache:'no-store'});if(!response.ok)throw Error('HTTP '+response.status);
   const reading=await response.json();
   if(Number(reading.frequency_hz)!==baseline.frequency_hz||Number(reading.band)!==baseline.band||Number(reading.mode)!==baseline.mode)throw Error('فرکانس، باند یا مد در میانه‌ی آزمایش تغییر کرد؛ این نوبت ذخیره نشد.');
   const item={time:Math.floor(Date.now()/1000),batch_id:batchId,antenna,frequency_hz:baseline.frequency_hz,band:baseline.band,mode:baseline.mode,rssi:Number(reading.rssi),snr:Number(reading.snr)};
   if(!Number.isFinite(item.rssi)||!Number.isFinite(item.snr))throw Error('داده‌ی RSSI/SNR معتبر نبود.');
   batch.push(item);$('captureHelp').textContent='نمونه '+(i+1)+' از ۵ دریافت شد...';
   if(i<4)await new Promise(resolve=>setTimeout(resolve,1500));
  }
  samples.push(...batch);const persisted=save();render();
  $('captureHelp').textContent=persisted?'۵ نمونه در حافظه مرورگر ذخیره شد. تعداد کل نمونه‌ها: '+samples.length+'. برای آنتن بعدی همین آزمایش را تکرار کن.':'۵ نمونه فقط در حافظه موقت این صفحه باقی ماند؛ برای نگهداری، همین حالا خروجی CSV بگیر.';
 }catch(e){$('captureHelp').textContent='آزمایش کامل نشد: '+e.message;}
 finally{capturing=false;$('capture').disabled=!live||!antennaName();}
}
function render(){
 const body=$('samples');body.replaceChildren();
 [...samples].slice().reverse().slice(0,100).forEach(x=>{
  const tr=document.createElement('tr');
  [new Date(x.time*1000).toLocaleString(),x.antenna,x.frequency_hz,modes[x.mode]||x.mode,x.rssi,x.snr].forEach(v=>{const td=document.createElement('td');td.textContent=String(v);tr.appendChild(td);});
  body.appendChild(tr);
 });
 const groups=new Map();
 for(const x of samples){const key=[x.frequency_hz,x.band,x.mode].join('|');if(!groups.has(key))groups.set(key,[]);groups.get(key).push(x);}
 const result=$('results');result.replaceChildren();let comparable=0;
 for(const [key,items] of groups){
  const byAntenna=new Map();for(const x of items){if(!byAntenna.has(x.antenna))byAntenna.set(x.antenna,[]);byAntenna.get(x.antenna).push(x);}
  if(byAntenna.size>1)comparable++;
  const summaries=[];
  for(const [name,list] of byAntenna){
   const batches=new Map();
   list.forEach((x,index)=>{const id=x.batch_id===undefined?'legacy':String(x.batch_id);if(!batches.has(id))batches.set(id,[]);batches.get(id).push(x);});
   const batchMeans=[...batches.values()].map(batch=>({
    rssi:batch.reduce((s,x)=>s+x.rssi,0)/batch.length,
    snr:batch.reduce((s,x)=>s+x.snr,0)/batch.length
   }));
   const mean=k=>batchMeans.reduce((s,x)=>s+x[k],0)/batchMeans.length;
   const rssis=batchMeans.map(x=>x.rssi),snrs=batchMeans.map(x=>x.snr);
   const summary={name,batches:batchMeans.length,rssi:mean('rssi'),snr:mean('snr'),minSnr:Math.min(...snrs),maxSnr:Math.max(...snrs)};
   summaries.push(summary);
   const tr=document.createElement('tr');
   [Number(key.split('|')[0]).toLocaleString('en-US'),name,summary.batches,summary.rssi.toFixed(1),Math.min(...rssis).toFixed(1)+'–'+Math.max(...rssis).toFixed(1),summary.snr.toFixed(1),summary.minSnr.toFixed(1)+'–'+summary.maxSnr.toFixed(1)].forEach(v=>{const td=document.createElement('td');td.textContent=String(v);tr.appendChild(td);});
   result.appendChild(tr);
  }
  if(summaries.length>=2){
   summaries.sort((a,b)=>b.snr-a.snr);
   const best=summaries[0], second=summaries[1], delta=best.snr-second.snr;
   let verdict='داده کافی نیست: برای هر آنتن حداقل ۳ نوبت آزمایش لازم است.';
   if(best.batches>=3&&second.batches>=3){
    const separated=best.minSnr>second.maxSnr||second.minSnr>best.maxSnr;
    verdict=delta>=2&&separated?'برتری اولیه برای '+best.name+' در SNR مشاهده شد ('+delta.toFixed(1)+' واحد). نتیجه را با تکرار A/B تأیید کن.':'نتیجه قطعی نیست: بازه نوبت‌ها هم‌پوشانی دارد یا اختلاف میانگین SNR کمتر از ۲ واحد است.';
   }
   const note=document.createElement('tr'),cell=document.createElement('td');cell.colSpan=7;cell.className='note';cell.textContent=Number(key.split('|')[0]).toLocaleString('en-US')+': '+verdict;note.appendChild(cell);result.appendChild(note);
  }
 }
}
function exportCsv(){
 const rows=[['timestamp_utc','batch_id','antenna','frequency_hz','band','mode','rssi','snr'],...samples.map(x=>[new Date(x.time*1000).toISOString(),x.batch_id||'',x.antenna,x.frequency_hz,x.band,modes[x.mode]||x.mode,x.rssi,x.snr])];
 const csv=rows.map(row=>row.map(v=>{let value=String(v);if(/^\s*[=+@\-]/.test(value))value="'"+value;return '"'+value.replace(/"/g,'""')+'"';}).join(',')).join('\r\n');
 const url=URL.createObjectURL(new Blob(['\uFEFF'+csv],{type:'text/csv;charset=utf-8'}));
 const a=document.createElement('a');a.href=url;a.download='amir-antenna-tests.csv';a.click();URL.revokeObjectURL(url);
}
function clearData(){if(!confirm('همه نمونه‌های ذخیره‌شده در این مرورگر پاک شوند؟'))return;samples=[];const persisted=save();render();if(!persisted)$('captureHelp').textContent='فهرست داخل صفحه پاک شد، اما پاک‌سازی حافظه مرورگر ناموفق بود.';}
renderProfiles();render();poll();setInterval(poll,1500);
</script></body></html>
)HTML");
  });


  // Queue a schedule selection for execution on the receiver's main loop.
  server.on("/dx/tune", HTTP_POST, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    if(!request->hasParam("frequency_khz", true))
      return request->send(400, "application/json; charset=utf-8", "{\"queued\":false,\"reason\":\"frequency\"}");

    const String value = request->getParam("frequency_khz", true)->value();
    if(!value.length() || value.length() > 5)
      return request->send(400, "application/json; charset=utf-8", "{\"queued\":false,\"reason\":\"frequency\"}");

    uint32_t frequencyKHz = 0;
    for(size_t i = 0; i < value.length(); ++i)
    {
      if(value[i] < '0' || value[i] > '9')
        return request->send(400, "application/json; charset=utf-8", "{\"queued\":false,\"reason\":\"frequency\"}");
      frequencyKHz = frequencyKHz * 10 + value[i] - '0';
    }
    if(String(frequencyKHz) != value || frequencyKHz < 2300 || frequencyKHz > 30000)
      return request->send(400, "application/json; charset=utf-8", "{\"queued\":false,\"reason\":\"range\"}");

    uint32_t expected = 0;
    if(!pendingDxTuneHz.compare_exchange_strong(expected, frequencyKHz * 1000))
      return request->send(409, "application/json; charset=utf-8", "{\"queued\":false,\"reason\":\"busy\"}");

    AsyncWebServerResponse *response = request->beginResponse(202, "application/json; charset=utf-8", "{\"queued\":true}");
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
  });

  // Current EiBi shortwave broadcast schedule for the DX web assistant.
  server.on("/dx/schedule.json", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    if(!clockAvailable())
      return request->send(503, "application/json; charset=utf-8", "{\"available\":false,\"reason\":\"clock\"}");
    if(!eibiAvailable())
      return request->send(503, "application/json; charset=utf-8", "{\"available\":false,\"reason\":\"schedule\"}");

    uint8_t hour = 0, minute = 0;
    if(!clockGetHM(&hour, &minute))
      return request->send(503, "application/json; charset=utf-8", "{\"available\":false,\"reason\":\"clock\"}");

    String json;
    json.reserve(2400);
    json = "{\"available\":true,\"utc_hour\":";
    json += String(hour);
    json += ",\"utc_minute\":";
    json += String(minute);
    json += ",\"records\":[";
    size_t offset = (size_t)-1;
    uint16_t afterFrequency = 0;
    uint8_t count = 0;
    uint16_t scannedFrequencies = 0;
    while(count < 40 && scannedFrequencies < 512)
    {
      const StationSchedule *entry = eibiNext(afterFrequency, hour, minute, &offset);
      if(!entry) break;
      const uint16_t scheduledFrequency = entry->freq;
      if(scheduledFrequency > 30000) break;
      afterFrequency = scheduledFrequency;
      ++scannedFrequencies;

      // EiBi contains more than one station entry on some shared frequencies.
      // Keep every currently active entry at this frequency before advancing.
      const StationSchedule *same = eibiAtSameFreq(hour, minute, &offset, true);
      while(same && count < 40)
      {
        if(same->freq >= 2300 && same->freq <= 30000)
        {
          if(count) json += ',';
          json += "{\"frequency_khz\":";
          json += String(same->freq);
          json += ",\"start_h\":";
          json += String(same->start_h);
          json += ",\"start_m\":";
          json += String(same->start_m);
          json += ",\"end_h\":";
          json += String(same->end_h);
          json += ",\"end_m\":";
          json += String(same->end_m);
          json += ",\"name\":\"";
          for(const char *p = same->name; *p; ++p)
          {
            if(*p == '"' || *p == '\\') json += '\\';
            if((uint8_t)*p >= 0x20) json += *p;
          }
          json += "\"}";
          ++count;
        }
        same = eibiAtSameFreq(hour, minute, &offset, false);
      }
    }
    json += "]}";
    AsyncWebServerResponse *response = request->beginResponse(200, "application/json; charset=utf-8", json);
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
  });

  server.on("/dx", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    request->send(200, "text/html; charset=utf-8", R"HTML(
<!doctype html>
<html lang="fa" dir="rtl">
<head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>AMIR EDITION | DX Discovery</title>
<style>
:root{color-scheme:dark;font-family:system-ui,sans-serif;background:#101820;color:#edf3f7}
*{box-sizing:border-box}body{margin:0;padding:18px;max-width:1000px;margin-inline:auto}
header{display:flex;justify-content:space-between;align-items:center;gap:12px;flex-wrap:wrap}
h1{font-size:1.35rem;margin:0}p{line-height:1.7;color:#b8c6cf}
.actions{display:flex;gap:8px;flex-wrap:wrap;margin:12px 0}
a,button{background:#243746;color:#fff;border:1px solid #496174;border-radius:9px;padding:9px 13px;text-decoration:none;font:inherit;cursor:pointer}
a:hover,button:hover{background:#315064}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(210px,1fr));gap:10px}
.card{background:#182630;border:1px solid #304451;border-radius:12px;padding:14px}
.card strong{display:block;color:#b9d9eb;font-size:1.1rem;margin-bottom:6px}
small{color:#aab8c3}.wrap{overflow-x:auto;margin-top:12px}
table{width:100%;border-collapse:collapse;white-space:nowrap}td,th{text-align:right;padding:10px;border-bottom:1px solid #304451}
.note{background:#20313d;border-right:3px solid #76a9c7;padding:10px 12px;border-radius:6px}
</style></head>
<body>
<header><h1>کشف دریافت‌های دوربرد | DX Discovery</h1><small id="status">در حال بارگذاری...</small></header>
<p>این صفحه فقط داده‌های واقعی ثبت‌شده در تاریخچه رادیو را تحلیل می‌کند. پیش‌بینی قطعی انتشار، شناسایی ایستگاه یا تضمین دریافت انجام نمی‌دهد.</p>
<div class="actions"><button onclick="load()">به‌روزرسانی</button><a href="/history">تاریخچه</a><a href="/learn">آموزش رادیو</a></div>
<section class="grid">
<div class="card"><small>بهترین SNR ثبت‌شده</small><strong id="bestSnr">—</strong><span id="bestSnrMeta"></span></div>
<div class="card"><small>بیشترین RSSI ثبت‌شده</small><strong id="bestRssi">—</strong><span id="bestRssiMeta"></span></div>
<div class="card"><small>گروه‌های سیگنال تکرارشونده</small><strong id="repeatCount">—</strong><span>بیش از یک ثبت در تاریخچه</span></div>
</section>
<section class="card" style="margin-top:12px"><strong>DX Favorites | ایستگاه‌ها و فرکانس‌های محبوب</strong><p>این فهرست مستقل از تاریخچه رادیو و جدول برنامه‌های فعال است و فقط در همین مرورگر ذخیره می‌شود. می‌توانی فرکانس موج کوتاه را دستی اضافه کنی یا از جدول EiBi ستاره بزنی. تنظیم سریع در نسخه فعلی فقط برای AM موج کوتاه بین ۲۳۰۰ تا ۳۰۰۰۰ کیلوهرتز انجام می‌شود. کشور، زبان و یادداشت را می‌توانی دستی تکمیل کنی. بهترین فرکانس هر نام بر اساس میانه SNR ثبت‌شده در تاریخچه AM نمایش داده می‌شود و پیش‌بینی انتشار نیست.</p><div class="actions"><input id="favoriteFrequency" type="number" min="2300" max="30000" step="1" placeholder="فرکانس kHz"><input id="favoriteName" type="text" maxlength="64" placeholder="نام ایستگاه (اختیاری)"><button id="addFavorite" type="button">افزودن به علاقه‌مندی‌ها</button></div><div class="actions"><button id="exportFavorites" type="button">خروجی پشتیبان JSON</button><button id="importFavorites" type="button">بازیابی / ادغام JSON</button><input id="favoriteFile" type="file" accept=".json,application/json" hidden><input id="favoriteSearch" type="search" placeholder="جست‌وجوی ایستگاه، کشور، زبان یا فرکانس"></div><div class="wrap"><table><thead><tr><th>فرکانس (kHz)</th><th>ایستگاه / برچسب</th><th>منبع</th><th>کشور</th><th>زبان</th><th>یادداشت</th><th>میانه SNR ثبت‌شده</th><th>مدیریت</th><th>تنظیم سریع</th><th>حذف</th></tr></thead><tbody id="favoriteRows"></tbody></table></div><p id="favoriteNote" class="note">علاقه‌مندی‌ها در این مرورگر نگهداری می‌شوند؛ سقف فهرست ۱۰۰ مورد است.</p><strong style="display:block;margin-top:12px">نمای کلی ایستگاه‌ها | Station groups</strong><p class="note">فرکانس‌های متعدد با نام یکسان در یک گروه نمایش داده می‌شوند. این گروه‌بندی بر اساس نام واردشده است و تطبیق هویت پخش‌کننده را تضمین نمی‌کند.</p><div class="wrap"><table><thead><tr><th>ایستگاه</th><th>کشور</th><th>زبان</th><th>فرکانس‌های ذخیره‌شده (kHz)</th><th>بهترین فرکانس مشاهده‌شده</th><th>میانه SNR</th><th>تعداد</th></tr></thead><tbody id="stationGroupRows"></tbody></table></div></section>
<section class="card" style="margin-top:12px"><strong>زمان‌بند هوشمند DX | پخش‌های فعال اکنون</strong><p>برنامه‌ی پخش از جدول EiBi ذخیره‌شده در رادیو خوانده می‌شود. در صورت وجود تاریخچه‌ی دقیق همان فرکانس، کیفیت قبلی SNR نیز کنار آن می‌آید. ساعت جدول UTC است.</p><div class="wrap"><table><thead><tr><th>فرکانس (kHz)</th><th>ایستگاه</th><th>پایان برنامه UTC</th><th>تاریخچه SNR</th><th>تعداد نمونه</th><th>علاقه‌مندی</th><th>تنظیم گیرنده</th></tr></thead><tbody id="scheduleRows"></tbody></table></div><p id="scheduleNote" class="note">در حال بررسی ساعت و جدول پخش...</p></section>
<section class="card" style="margin-top:12px"><strong>الگوهای دریافت تکرارشونده</strong><p>ترکیب‌های دقیق فرکانس، باند و مد که در چند نوبت در تاریخچه ثبت شده‌اند. تکرار دریافت به‌تنهایی به معنی DX یا شناسایی ایستگاه نیست.</p><div class="wrap"><table><thead><tr><th>فرکانس (Hz)</th><th>باند</th><th>مد</th><th>تعداد ثبت</th><th>میانه SNR</th><th>بیشترین SNR</th><th>میانگین RSSI</th><th>روزهای UTC</th></tr></thead><tbody id="repeatRows"></tbody></table></div></section>
<section class="card" style="margin-top:12px"><strong>پنجره‌های زمانی امیدوارکننده</strong><p>ساعت‌ها بر اساس منطقه‌ی زمانی همین مرورگر محاسبه می‌شوند: <b id="localZone">—</b>. فقط ساعت‌هایی نمایش داده می‌شوند که دست‌کم ۳ ثبت در حداقل ۲ روز محلی داشته باشند. مقایسه فقط درون همان فرکانس، باند و مد انجام می‌شود.</p><div class="wrap"><table><thead><tr><th>فرکانس (Hz)</th><th>باند</th><th>مد</th><th>ساعت محلی</th><th>تعداد ثبت</th><th>میانه SNR</th><th>روزهای مشاهده</th></tr></thead><tbody id="timeRows"></tbody></table></div><p id="timeNote" class="note">برای تحلیل ساعت دریافت، تاریخچه‌ی بیشتری لازم است.</p></section>
<section class="card" style="margin-top:12px"><strong>بهترین کیفیت‌های ثبت‌شده</strong><div class="wrap"><table><thead><tr><th>زمان UTC</th><th>فرکانس (Hz)</th><th>RSSI</th><th>SNR</th><th>مد</th></tr></thead><tbody id="qualityRows"></tbody></table></div></section>
<p class="note">راهنمای تفسیر: SNR بالاتر در اندازه‌گیری‌های همین گیرنده معمولاً نشان‌دهنده وضوح بهتر نسبت به نویز است. RSSI فقط شاخص قدرت دریافتی است. برای تأیید DX، صدای ایستگاه، شناسه پخش و اطلاعات برنامه را جداگانه بررسی کن.</p>
<script>
const DX_FAVORITES_KEY='amirEdition.dxFavorites.v1',MAX_DX_FAVORITES=100;
function loadDxFavorites(){try{const value=JSON.parse(localStorage.getItem(DX_FAVORITES_KEY)||'[]');return Array.isArray(value)?value.filter(x=>x&&Number.isInteger(Number(x.frequency_khz))&&Number(x.frequency_khz)>=2300&&Number(x.frequency_khz)<=30000&&typeof x.name==='string').slice(0,MAX_DX_FAVORITES).map(x=>({frequency_khz:Number(x.frequency_khz),name:x.name.slice(0,64),source:x.source==='EiBi'?'EiBi':'Manual',country:typeof x.country==='string'?x.country.slice(0,48):'',language:typeof x.language==='string'?x.language.slice(0,32):'',notes:typeof x.notes==='string'?x.notes.slice(0,180):''})):[];}catch(_){return[];}}
let dxFavorites=loadDxFavorites();
let dxFavoriteQuality={};
function dxFavoriteKey(item){return Number(item.frequency_khz)+'|'+String(item.name||'').trim().toLocaleLowerCase();}
function saveDxFavorites(){try{localStorage.setItem(DX_FAVORITES_KEY,JSON.stringify(dxFavorites));return true;}catch(_){document.getElementById('favoriteNote').textContent='ذخیره در حافظه مرورگر انجام نشد؛ فضای ذخیره‌سازی را بررسی کن.';return false;}}
function persistDxFavorites(next){const previous=dxFavorites;dxFavorites=next;if(saveDxFavorites())return true;dxFavorites=previous;return false;}
function renderDxFavorites(){
 const rows=document.getElementById('favoriteRows');if(!rows)return;rows.replaceChildren();
 const query=(document.getElementById('favoriteSearch').value||'').trim().toLocaleLowerCase();
 const visibleFavorites=dxFavorites.filter(item=>!query||[item.frequency_khz,item.name,item.country,item.language,item.notes].some(value=>String(value||'').toLocaleLowerCase().includes(query)));
 for(const item of visibleFavorites){
  const tr=document.createElement('tr');
  [Number(item.frequency_khz).toLocaleString('en-US'),item.name||'بدون نام',item.source==='EiBi'?'EiBi':'دستی'].forEach(value=>{const td=document.createElement('td');td.textContent=String(value);tr.appendChild(td);});
  const countryCell=document.createElement('td'),country=document.createElement('input');country.type='text';country.maxLength=48;country.placeholder='کشور';country.value=item.country||'';countryCell.appendChild(country);tr.appendChild(countryCell);
  const languageCell=document.createElement('td'),language=document.createElement('input');language.type='text';language.maxLength=32;language.placeholder='زبان';language.value=item.language||'';languageCell.appendChild(language);tr.appendChild(languageCell);
  const notesCell=document.createElement('td'),notes=document.createElement('input');notes.type='text';notes.maxLength=180;notes.placeholder='یادداشت کوتاه';notes.value=item.notes||'';notesCell.appendChild(notes);tr.appendChild(notesCell);
  const qualityCell=document.createElement('td'),quality=dxFavoriteQuality[String(item.frequency_khz)];qualityCell.textContent=quality?quality.median.toFixed(1)+' (n='+quality.count+')':'بدون داده';tr.appendChild(qualityCell);
  const manageCell=document.createElement('td'),save=document.createElement('button');save.type='button';save.textContent='ذخیره مشخصات';save.addEventListener('click',()=>{const previous={country:item.country||'',language:item.language||'',notes:item.notes||''};item.country=country.value.trim();item.language=language.value.trim();item.notes=notes.value.trim();if(saveDxFavorites()){renderDxFavorites();document.getElementById('favoriteNote').textContent='مشخصات '+(item.name||item.frequency_khz+' kHz')+' ذخیره شد.';}else Object.assign(item,previous);});manageCell.appendChild(save);tr.appendChild(manageCell);
  const tuneCell=document.createElement('td'),tune=document.createElement('button');tune.type='button';tune.textContent='تنظیم AM';tune.addEventListener('click',()=>tuneDxFavorite(item,tune));tuneCell.appendChild(tune);tr.appendChild(tuneCell);
  const removeCell=document.createElement('td'),remove=document.createElement('button');remove.type='button';remove.textContent='حذف';remove.addEventListener('click',()=>{const next=dxFavorites.filter(x=>dxFavoriteKey(x)!==dxFavoriteKey(item));if(persistDxFavorites(next))renderDxFavorites();});removeCell.appendChild(remove);tr.appendChild(removeCell);
  rows.appendChild(tr);
 }
 const groups={};dxFavorites.forEach(item=>{const name=String(item.name||'').trim();if(!name)return;const key=name.toLocaleLowerCase();if(!groups[key])groups[key]={name:name,countries:new Set(),languages:new Set(),frequencies:new Set()};if(item.country)groups[key].countries.add(item.country);if(item.language)groups[key].languages.add(item.language);groups[key].frequencies.add(Number(item.frequency_khz));});
 const groupRows=document.getElementById('stationGroupRows');if(groupRows){groupRows.replaceChildren();Object.values(groups).sort((a,b)=>a.name.localeCompare(b.name)).forEach(group=>{const tr=document.createElement('tr');const ranked=[...group.frequencies].map(freq=>({freq,quality:dxFavoriteQuality[String(freq)]})).filter(x=>x.quality&&x.quality.count>=3).sort((a,b)=>b.quality.median-a.quality.median);const best=ranked[0];const values=[group.name,group.countries.size===1?[...group.countries][0]:group.countries.size>1?'چندگانه':'—',group.languages.size===1?[...group.languages][0]:group.languages.size>1?'چندگانه':'—',[...group.frequencies].sort((a,b)=>a-b).join(', '),best?best.freq.toLocaleString('en-US'):'بدون داده',best?best.quality.median.toFixed(1)+' (n='+best.quality.count+')':'بدون داده',group.frequencies.size];values.forEach(value=>{const td=document.createElement('td');td.textContent=String(value);tr.appendChild(td);});groupRows.appendChild(tr);});}
 const names=new Set(dxFavorites.map(x=>String(x.name||'').trim().toLocaleLowerCase()).filter(Boolean));
 const freqCounts={};dxFavorites.forEach(x=>{freqCounts[x.frequency_khz]=(freqCounts[x.frequency_khz]||0)+1;});
 const repeated=Object.values(freqCounts).filter(n=>n>1).length;
 document.getElementById('favoriteNote').textContent='نمایش: '+visibleFavorites.length+' از '+dxFavorites.length+' | ایستگاه‌های نام‌گذاری‌شده: '+names.size+' | فرکانس‌های مشترک بین چند ورودی: '+repeated+' | سقف فهرست: '+MAX_DX_FAVORITES+'. مشخصات در همین مرورگر ذخیره می‌شوند.';
}
function toggleDxFavorite(item){const key=dxFavoriteKey(item);let next;if(dxFavorites.some(x=>dxFavoriteKey(x)===key)){next=dxFavorites.filter(x=>dxFavoriteKey(x)!==key);}else{if(dxFavorites.length>=MAX_DX_FAVORITES){document.getElementById('favoriteNote').textContent='فهرست پر است؛ ابتدا یک مورد را حذف کن.';return;}next=[...dxFavorites,{frequency_khz:Number(item.frequency_khz),name:String(item.name||'').trim().slice(0,64),source:item.source==='EiBi'?'EiBi':'Manual',country:'',language:'',notes:''}];}if(persistDxFavorites(next))renderDxFavorites();}
async function tuneDxFavorite(item,button){const note=document.getElementById('favoriteNote');button.disabled=true;try{const body=new URLSearchParams({frequency_khz:String(item.frequency_khz)});const response=await fetch('/dx/tune',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});const result=await response.json().catch(()=>({}));if(!response.ok)throw Error(result.reason==='busy'?'فرمان دیگری در صف است.':result.reason==='range'?'فرکانس خارج از محدوده است.':'فرمان تنظیم پذیرفته نشد ('+response.status+').');note.textContent='فرمان پذیرفته شد؛ رادیو در حال تنظیم '+item.frequency_khz+' kHz در مد AM است.';}catch(error){note.textContent='تنظیم انجام نشد: '+error.message;}finally{button.disabled=false;}}
function exportDxFavorites(){
 const payload={format:'amir-edition-dx-favorites',version:2,exported_at:new Date().toISOString(),favorites:dxFavorites.map(x=>({frequency_khz:Number(x.frequency_khz),name:String(x.name||''),source:x.source==='EiBi'?'EiBi':'Manual',country:String(x.country||''),language:String(x.language||''),notes:String(x.notes||'')}))};
 const blob=new Blob([JSON.stringify(payload,null,2)],{type:'application/json;charset=utf-8'});
 const url=URL.createObjectURL(blob),link=document.createElement('a');
 link.href=url;link.download='amir-edition-dx-favorites.json';document.body.appendChild(link);link.click();link.remove();setTimeout(()=>URL.revokeObjectURL(url),1000);
 document.getElementById('favoriteNote').textContent='فایل پشتیبان JSON با '+dxFavorites.length+' مورد آماده شد.';
}
function importDxFavorites(file){
 const note=document.getElementById('favoriteNote');
 if(!file){note.textContent='فایلی انتخاب نشده است.';return;}
 if(file.size>65536){note.textContent='فایل بیش از حد بزرگ است؛ حداکثر اندازه ۶۴ کیلوبایت است.';return;}
 const reader=new FileReader();
 reader.onload=()=>{
  try{
   const payload=JSON.parse(String(reader.result||''));
   if(!payload||payload.format!=='amir-edition-dx-favorites'||![1,2].includes(payload.version)||!Array.isArray(payload.favorites))throw Error('ساختار یا نسخه فایل پشتیبان معتبر نیست.');
   if(payload.favorites.length>MAX_DX_FAVORITES)throw Error('فایل بیش از ۱۰۰ مورد دارد.');
   const incoming=[];
   for(let i=0;i<payload.favorites.length;i++){
    const item=payload.favorites[i];
    if(!item||!Number.isInteger(item.frequency_khz)||item.frequency_khz<2300||item.frequency_khz>30000||typeof item.name!=='string'||item.name.length>64||!['EiBi','Manual'].includes(item.source)||(item.country!==undefined&&(typeof item.country!=='string'||item.country.length>48))||(item.language!==undefined&&(typeof item.language!=='string'||item.language.length>32))||(item.notes!==undefined&&(typeof item.notes!=='string'||item.notes.length>180)))throw Error('اطلاعات مورد شماره '+(i+1)+' معتبر نیست؛ هیچ تغییری اعمال نشد.');
    const clean={frequency_khz:item.frequency_khz,name:item.name.trim(),source:item.source,country:String(item.country||'').trim(),language:String(item.language||'').trim(),notes:String(item.notes||'').trim()};
    if(!incoming.some(x=>dxFavoriteKey(x)===dxFavoriteKey(clean)))incoming.push(clean);
   }
   const merged=[...dxFavorites];
   for(const item of incoming)if(!merged.some(x=>dxFavoriteKey(x)===dxFavoriteKey(item)))merged.push(item);
   if(merged.length>MAX_DX_FAVORITES)throw Error('با ادغام، تعداد موارد از سقف ۱۰۰ بیشتر می‌شود. ابتدا چند مورد را حذف کن.');
   const previous=dxFavorites;dxFavorites=merged;
   if(!saveDxFavorites()){dxFavorites=previous;throw Error('ذخیره‌سازی در مرورگر ناموفق بود؛ فهرست قبلی حفظ شد.');}
   renderDxFavorites();note.textContent=incoming.length+' مورد معتبر بررسی شد؛ '+(dxFavorites.length-previous.length)+' مورد جدید اضافه شد. موارد تکراری نادیده گرفته شدند.';
  }catch(error){note.textContent='بازیابی انجام نشد: '+error.message;}
 };
 reader.onerror=()=>{note.textContent='خواندن فایل با خطا روبه‌رو شد.';};
 reader.readAsText(file);
}
renderDxFavorites();
document.getElementById('exportFavorites').addEventListener('click',exportDxFavorites);
document.getElementById('importFavorites').addEventListener('click',()=>document.getElementById('favoriteFile').click());
document.getElementById('favoriteFile').addEventListener('change',event=>{const file=event.target.files&&event.target.files[0];importDxFavorites(file);event.target.value='';});
document.getElementById('favoriteSearch').addEventListener('input',renderDxFavorites);
document.getElementById('addFavorite').addEventListener('click',()=>{const frequency=Number(document.getElementById('favoriteFrequency').value),name=document.getElementById('favoriteName').value.trim();if(!Number.isInteger(frequency)||frequency<2300||frequency>30000){document.getElementById('favoriteNote').textContent='فرکانس را به‌صورت عدد صحیح بین ۲۳۰۰ تا ۳۰۰۰۰ کیلوهرتز وارد کن.';return;}const item={frequency_khz:frequency,name,source:'Manual',country:'',language:'',notes:''};if(dxFavorites.some(x=>dxFavoriteKey(x)===dxFavoriteKey(item))){document.getElementById('favoriteNote').textContent='این مورد از قبل در فهرست علاقه‌مندی‌ها وجود دارد.';return;}if(dxFavorites.length>=MAX_DX_FAVORITES){document.getElementById('favoriteNote').textContent='فهرست پر است؛ ابتدا یک مورد را حذف کن.';return;}if(persistDxFavorites([...dxFavorites,item])){renderDxFavorites();document.getElementById('favoriteFrequency').value='';document.getElementById('favoriteName').value='';}});
async function load(){
 const status=document.getElementById('status');status.textContent='در حال تحلیل تاریخچه...';
 try{
  const response=await fetch('/history.json',{cache:'no-store'});if(!response.ok)throw new Error('HTTP '+response.status);
  const data=await response.json(), records=(data.records||[]).filter(r=>Number.isFinite(Number(r.frequency_hz))&&Number.isFinite(Number(r.band))&&Number.isFinite(Number(r.mode))&&Number.isFinite(Number(r.rssi))&&Number.isFinite(Number(r.snr))&&Number.isFinite(Number(r.time))&&Number(r.time)>0);
  const modeName=['FM','LSB','USB','AM'];
  const median=values=>{
   const sorted=[...values].sort((a,b)=>a-b),mid=Math.floor(sorted.length/2);
   return sorted.length%2?sorted[mid]:(sorted[mid-1]+sorted[mid])/2;
  };
  dxFavoriteQuality={};const favoriteSnrValues={};for(const r of records){if(Number(r.mode)!==3)continue;const key=String(Math.round(Number(r.frequency_hz)/1000));if(!favoriteSnrValues[key])favoriteSnrValues[key]=[];favoriteSnrValues[key].push(Number(r.snr));}Object.keys(favoriteSnrValues).forEach(key=>{dxFavoriteQuality[key]={median:median(favoriteSnrValues[key]),count:favoriteSnrValues[key].length};});renderDxFavorites();
  const bySignal=new Map();
  for(const r of records){
   const key=[r.frequency_hz,r.band,r.mode].join('|');
   if(!bySignal.has(key))bySignal.set(key,[]);
   bySignal.get(key).push(r);
  }
  const repeats=[...bySignal.entries()].filter(x=>x[1].length>1).map(([key,items])=>{
   const [freq,band,mode]=key.split('|').map(Number);
   const snrs=items.map(x=>Number(x.snr));
   const days=new Set(items.map(x=>new Date(Number(x.time)*1000).toISOString().slice(0,10)));
   return {freq,band,mode,count:items.length,medianSnr:median(snrs),maxSnr:Math.max(...snrs),avgRssi:items.reduce((s,x)=>s+Number(x.rssi),0)/items.length,days:days.size};
  }).sort((a,b)=>b.days-a.days||b.count-a.count||b.medianSnr-a.medianSnr);
  const timeWindows=[];
  for(const [key,items] of bySignal){
   const [freq,band,mode]=key.split('|').map(Number),hours=new Map();
   for(const r of items){
    const date=new Date(Number(r.time)*1000),hour=date.getHours(),day=[date.getFullYear(),date.getMonth(),date.getDate()].join('-');
    if(!hours.has(hour))hours.set(hour,[]);
    hours.get(hour).push({snr:Number(r.snr),day});
   }
   for(const [hour,observations] of hours){
    const days=new Set(observations.map(x=>x.day));
    if(observations.length>=3&&days.size>=2){
     timeWindows.push({freq,band,mode,hour,count:observations.length,medianSnr:median(observations.map(x=>x.snr)),days:days.size});
    }
   }
  }
  timeWindows.sort((a,b)=>b.medianSnr-a.medianSnr||b.days-a.days||b.count-a.count);
  const scheduleRows=document.getElementById('scheduleRows');scheduleRows.replaceChildren();
  const scheduleNote=document.getElementById('scheduleNote');
  try{
   const scheduleResponse=await fetch('/dx/schedule.json',{cache:'no-store'});
   if(!scheduleResponse.ok){
    let reason='خطا در دریافت جدول پخش.';
    if(scheduleResponse.status===503){
     const unavailable=await scheduleResponse.json().catch(()=>({}));
     reason=unavailable.reason==='clock'?'ساعت UTC رادیو هنوز همگام نشده است.':
       unavailable.reason==='schedule'?'جدول EiBi روی رادیو بارگذاری نشده است.':
       'زمان یا جدول پخش در دسترس نیست.';
    }
    scheduleNote.textContent=reason;
   }else{
    const schedule=await scheduleResponse.json();
    const historical=new Map();
    for(const r of records){
     if(Number(r.mode)!==3)continue;
     const key=String(Math.round(Number(r.frequency_hz)/1000));
     if(!historical.has(key))historical.set(key,[]);
     historical.get(key).push(Number(r.snr));
    }
    const items=(schedule.records||[]).map(x=>{
     const values=historical.get(String(x.frequency_khz))||[];
     return {...x,historyCount:values.length,historyMedian:values.length?median(values):null};
    }).sort((a,b)=>(b.historyMedian??-1)-(a.historyMedian??-1));
    for(const x of items){
     const tr=document.createElement('tr');
     const end=(x.end_h<0?'—':String(x.end_h).padStart(2,'0')+':'+String(x.end_m).padStart(2,'0'));
     [Number(x.frequency_khz).toLocaleString('en-US'),x.name||'—',end,x.historyMedian===null?'بدون داده':x.historyMedian.toFixed(1),x.historyCount].forEach(v=>{const td=document.createElement('td');td.textContent=String(v);tr.appendChild(td);});
     const favoriteCell=document.createElement('td'),favoriteButton=document.createElement('button');
     const scheduledFavorite={frequency_khz:Number(x.frequency_khz),name:String(x.name||''),source:'EiBi'};
     favoriteButton.type='button';favoriteButton.textContent=dxFavorites.some(item=>dxFavoriteKey(item)===dxFavoriteKey(scheduledFavorite))?'★ ذخیره‌شده':'☆ افزودن';
     favoriteButton.addEventListener('click',()=>{toggleDxFavorite(scheduledFavorite);favoriteButton.textContent=dxFavorites.some(item=>dxFavoriteKey(item)===dxFavoriteKey(scheduledFavorite))?'★ ذخیره‌شده':'☆ افزودن';});
     favoriteCell.appendChild(favoriteButton);tr.appendChild(favoriteCell);
     const actionCell=document.createElement('td'),tuneButton=document.createElement('button');
     tuneButton.type='button';tuneButton.textContent='تنظیم روی این فرکانس';
     tuneButton.addEventListener('click',async()=>{
      tuneButton.disabled=true;
      try{
       const body=new URLSearchParams({frequency_khz:String(x.frequency_khz)});
       const tuneResponse=await fetch('/dx/tune',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});
       const result=await tuneResponse.json().catch(()=>({}));
       if(!tuneResponse.ok)throw Error(result.reason==='busy'?'فرمان دیگری در صف است.': 'فرمان تنظیم پذیرفته نشد ('+tuneResponse.status+').');
       scheduleNote.textContent='فرمان تنظیم پذیرفته شد؛ رادیو در حال رفتن به '+x.frequency_khz+' kHz در مد AM است.';
      }catch(error){scheduleNote.textContent='تنظیم انجام نشد: '+error.message;}
      finally{tuneButton.disabled=false;}
     });
     actionCell.appendChild(tuneButton);tr.appendChild(actionCell);
     scheduleRows.appendChild(tr);
    }
    scheduleNote.textContent=items.length?'برنامه‌های فعال طبق جدول EiBi: '+items.length+'. مرتب‌سازی با سابقه SNR همان فرکانس انجام شده؛ این رتبه‌بندی پیش‌بینی دریافت نیست.':'در این دقیقه برنامه‌ی فعالی در جدول EiBi پیدا نشد.';
   }
  }catch(scheduleError){scheduleNote.textContent='جدول پخش در دسترس نیست: '+scheduleError.message;}
  const bestSnr=[...records].sort((a,b)=>Number(b.snr)-Number(a.snr))[0];
  const bestRssi=[...records].sort((a,b)=>Number(b.rssi)-Number(a.rssi))[0];
  document.getElementById('bestSnr').textContent=bestSnr?bestSnr.snr:'—';
  document.getElementById('bestSnrMeta').textContent=bestSnr?Number(bestSnr.frequency_hz).toLocaleString('en-US')+' Hz · '+(modeName[bestSnr.mode]||'Mode '+bestSnr.mode):'بدون داده';
  document.getElementById('bestRssi').textContent=bestRssi?bestRssi.rssi:'—';
  document.getElementById('bestRssiMeta').textContent=bestRssi?Number(bestRssi.frequency_hz).toLocaleString('en-US')+' Hz':'بدون داده';
  document.getElementById('repeatCount').textContent=repeats.length;
  const rr=document.getElementById('repeatRows');rr.replaceChildren();
  for(const x of repeats.slice(0,12)){
   const tr=document.createElement('tr');
   [Number(x.freq).toLocaleString('en-US'),x.band,modeName[x.mode]||('Mode '+x.mode),x.count,x.medianSnr.toFixed(1),x.maxSnr,x.avgRssi.toFixed(1),x.days].forEach(v=>{const td=document.createElement('td');td.textContent=String(v);tr.appendChild(td);});
   rr.appendChild(tr);
  }
  document.getElementById('localZone').textContent=Intl.DateTimeFormat().resolvedOptions().timeZone||'زمان محلی دستگاه';
  const timeRows=document.getElementById('timeRows');timeRows.replaceChildren();
  for(const x of timeWindows.slice(0,15)){
   const tr=document.createElement('tr'),hour=String(x.hour).padStart(2,'0');
   [Number(x.freq).toLocaleString('en-US'),x.band,modeName[x.mode]||('Mode '+x.mode),hour+':00–'+hour+':59',x.count,x.medianSnr.toFixed(1),x.days].forEach(v=>{const td=document.createElement('td');td.textContent=String(v);tr.appendChild(td);});
   timeRows.appendChild(tr);
  }
  document.getElementById('timeNote').textContent=timeWindows.length?'پنجره‌های واجد حداقل داده: '+timeWindows.length+'. مرتب‌سازی بر اساس میانه SNR است؛ این فقط یک الگوی تاریخی است، نه پیش‌بینی قطعی انتشار.':'هنوز داده‌ی کافی وجود ندارد. برای هر ساعت، حداقل ۳ ثبت در دست‌کم ۲ روز متفاوت لازم است.';
  const qr=document.getElementById('qualityRows');qr.replaceChildren();
  for(const x of [...records].sort((a,b)=>Number(b.snr)-Number(a.snr)).slice(0,12)){
   const tr=document.createElement('tr');
   [new Date(Number(x.time)*1000).toISOString().replace('T',' ').replace('.000Z',' UTC'),Number(x.frequency_hz).toLocaleString('en-US'),x.rssi,x.snr,modeName[x.mode]||('Mode '+x.mode)].forEach(v=>{const td=document.createElement('td');td.textContent=String(v);tr.appendChild(td);});
   qr.appendChild(tr);
  }
  status.textContent='رکوردهای معتبر تحلیل‌شده: '+records.length;
  if(!records.length)status.textContent+=' | هنوز داده‌ی معتبری ثبت نشده است.';
 }catch(error){status.textContent='خطا در خواندن تاریخچه: '+error.message;}
}
load();
</script></body></html>
)HTML");
  });

  server.on("/learn", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    request->send(200, "text/html; charset=utf-8", R"HTML(
<!doctype html>
<html lang="fa" dir="rtl">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>AMIR EDITION | Radio Learning</title>
<style>
:root{color-scheme:dark;font-family:system-ui,sans-serif;background:#101820;color:#edf3f7}
*{box-sizing:border-box}body{margin:0;padding:18px;max-width:1000px;margin-inline:auto}
header{display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap}
h1{font-size:1.35rem;margin:0}.sub{color:#aab8c3;margin:.45rem 0 1rem}
button{background:#243746;color:#fff;border:1px solid #496174;border-radius:9px;padding:9px 13px;font:inherit;cursor:pointer}
button:hover,button.active{background:#315064;border-color:#76a9c7}
.nav{display:flex;gap:7px;flex-wrap:wrap;margin:12px 0}
.nav button{font-size:.9rem}.panel{background:#182630;border:1px solid #304451;border-radius:12px;padding:16px;margin-top:12px}
h2{font-size:1.15rem;margin:0 0 10px;color:#b9d9eb}
p{line-height:1.75;margin:.55rem 0}.hint{border-right:3px solid #76a9c7;padding:8px 12px;background:#20313d;border-radius:6px;margin-top:12px}
small{color:#aab8c3}.actions{display:flex;gap:8px;flex-wrap:wrap}
#lessonNo{color:#aab8c3}.quiz{margin-top:14px;padding-top:12px;border-top:1px solid #304451}
.quiz button{margin:4px}.result{min-height:1.5em;color:#a8d7b5}
@media(max-width:600px){body{padding:12px}.panel{padding:12px}}
</style>
</head>
<body>
<header><h1>آموزش هوشمند رادیو | Radio Learning</h1>
<div class="actions"><button id="lang" onclick="toggleLanguage()">English</button><a href="/history" style="color:#b9d9eb">تاریخچه دریافت</a><a href="/learn" style="color:#b9d9eb">آموزش رادیو</a><a href="/dx" style="color:#b9d9eb">DX</a></div></header>
<p class="sub" id="intro">راهنمای عملی برای بهتر شنیدن، نه فقط حفظ کردن اصطلاحات.</p>
<nav class="nav" id="nav"></nav>
<section class="panel"><small id="lessonNo"></small><h2 id="title"></h2><div id="body"></div><div class="hint" id="tip"></div>
<div class="quiz"><strong id="quizTitle">خودت را امتحان کن</strong><p id="question"></p><div id="answers"></div><div class="result" id="result"></div></div></section>
<div class="actions" style="justify-content:space-between;margin-top:12px"><button onclick="move(-1)" id="prev">قبلی</button><button onclick="move(1)" id="next">بعدی</button></div>
<script>
const lessons=[
{fa:{title:'۱. انتخاب باند مناسب',body:'<p><b>موج کوتاه (SW)</b> برای دریافت ایستگاه‌های دوردست کاربرد دارد. بازتاب امواج از لایه‌های یون‌سپهر می‌تواند مسیرهای طولانی ایجاد کند، اما شرایط آن با ساعت، فصل و فعالیت خورشیدی تغییر می‌کند.</p><p><b>موج متوسط (MW)</b> معمولاً برای پخش منطقه‌ای و شبانه‌گاهی مناسب است. <b>FM</b> صدای باکیفیت‌تری دارد، اما عموماً به دید مستقیم و پوشش محلی وابسته‌تر است.</p>',tip:'برای شروع جست‌وجوی ایستگاه‌های بین‌المللی، باند SW را انتخاب کن و از محدوده‌های پخش بین‌المللی شروع کن.',q:'برای جست‌وجوی ایستگاه‌های بین‌المللی دوردست، کدام باند نقطه شروع بهتری است؟',a:['FM','SW','فقط MW'],correct:1,why:'SW به دلیل انتشار دوربرد و بازتاب یون‌سپهر، انتخاب معمول برای پخش بین‌المللی است.'},en:{title:'1. Choose the right band',body:'<p><b>Shortwave (SW)</b> is useful for distant stations. Ionospheric propagation can carry signals over long paths, but conditions vary with time, season, and solar activity.</p><p><b>Mediumwave (MW)</b> is often used for regional and nighttime coverage. <b>FM</b> offers higher audio quality but is generally more local and line-of-sight dependent.</p>',tip:'For international broadcasting, start with the SW band and known broadcast segments.',q:'Which band is the usual starting point for distant international broadcasts?',a:['FM','SW','MW only'],correct:1,why:'Shortwave can cover long distances through ionospheric propagation.'}},
{fa:{title:'۲. تفاوت AM، FM، USB و LSB',body:'<p><b>AM</b> دامنه موج حامل را تغییر می‌دهد و مد رایج پخش موج کوتاه است. <b>FM</b> فرکانس موج حامل را تغییر می‌دهد و برای پخش محلی با کیفیت بالاتر به کار می‌رود.</p><p><b>SSB</b> نوعی AM با حذف حامل و یکی از باندهای جانبی است. <b>USB</b> باند جانبی بالایی و <b>LSB</b> باند جانبی پایینی است. SSB بیشتر برای ارتباطات صوتی دوطرفه و برخی سرویس‌ها کاربرد دارد، نه پخش معمول موسیقی.</p>',tip:'اگر صدای ایستگاه پخش معمولی موج کوتاه را می‌خواهی، ابتدا AM را انتخاب کن. برای سیگنال SSB باید USB یا LSB مناسب را پیدا کنی.',q:'برای پخش معمولی موج کوتاه، معمولاً کدام مد مناسب است؟',a:['AM','USB','LSB'],correct:0,why:'پخش رادیویی موج کوتاه عموماً با AM انجام می‌شود.'},en:{title:'2. AM, FM, USB and LSB',body:'<p><b>AM</b> varies carrier amplitude and is common for shortwave broadcasting. <b>FM</b> varies carrier frequency and is widely used for higher-fidelity local broadcasting.</p><p><b>SSB</b> is a form of AM that suppresses the carrier and one sideband. <b>USB</b> is the upper sideband; <b>LSB</b> is the lower sideband. SSB is common in two-way voice communications, not ordinary music broadcasts.</p>',tip:'For ordinary shortwave broadcast audio, begin with AM. For an SSB signal, select the correct sideband.',q:'Which mode is normally used for ordinary shortwave broadcast stations?',a:['AM','USB','LSB'],correct:0,why:'Ordinary shortwave broadcasting generally uses AM.'}},
{fa:{title:'۳. RSSI و SNR را درست بخوان',body:'<p><b>RSSI</b> شاخص قدرت سیگنال دریافتی است. <b>SNR</b> نسبت سیگنال به نویز را نشان می‌دهد. سیگنال قوی الزاماً صدای تمیزتری ندارد: ممکن است RSSI بالا باشد اما نویز و تداخل هم زیاد باشد.</p><p>برای شنیدن بهتر، فقط دنبال بیشترین RSSI نباش؛ SNR و کیفیت واقعی صدا را هم مقایسه کن. اعداد نمایش‌داده‌شده به کالیبراسیون گیرنده وابسته‌اند.</p>',tip:'دو فرکانس را با صدای یکسان مقایسه کن: فرکانسی که SNR و وضوح گفتار بهتری دارد معمولاً انتخاب بهتری است، حتی اگر RSSI آن کمی کمتر باشد.',q:'کدام شاخص بیشتر به نسبت سیگنال مفید به نویز مربوط است؟',a:['RSSI','SNR','درصد باتری'],correct:1,why:'SNR نسبت سیگنال به نویز را بیان می‌کند.'},en:{title:'3. Read RSSI and SNR correctly',body:'<p><b>RSSI</b> indicates received signal strength. <b>SNR</b> describes the signal-to-noise ratio. A strong signal does not always sound clean: interference and noise may also be high.</p><p>Do not chase the highest RSSI alone. Compare SNR and actual audio clarity. Displayed values depend on receiver calibration.</p>',tip:'Compare two frequencies at similar volume. The one with clearer speech and better SNR may be preferable even with slightly lower RSSI.',q:'Which metric describes signal relative to noise?',a:['RSSI','SNR','Battery percent'],correct:1,why:'SNR is the signal-to-noise ratio.'}},
{fa:{title:'۴. پهنای باند و فیلتر',body:'<p>پهنای باند تعیین می‌کند چه محدوده‌ای از فرکانس‌های صوتی اطراف سیگنال عبور کنند. پهنای بیشتر می‌تواند صدا را طبیعی‌تر کند، اما نویز و ایستگاه‌های مجاور را هم وارد کند. پهنای کمتر معمولاً دریافت را انتخابی‌تر می‌کند، ولی صدا ممکن است خفه شود.</p><p>برای ایستگاه AM، اگر تداخل کانال مجاور داری، پهنای باند را یک مرحله کمتر کن و نتیجه را با گوش مقایسه کن.</p>',tip:'تغییر را مرحله‌ای انجام بده. باریک‌ترین فیلتر همیشه بهترین فیلتر نیست.',q:'وقتی ایستگاه مجاور مزاحم دریافت است، اولین آزمایش منطقی چیست؟',a:['افزایش صدای بلندگو','کاهش یک‌مرحله‌ای پهنای باند','تغییر تصادفی همه تنظیمات'],correct:1,why:'کاهش تدریجی پهنای باند می‌تواند بخشی از تداخل مجاور را حذف کند.'},en:{title:'4. Bandwidth and filtering',body:'<p>Bandwidth controls how much of the signal spectrum passes through. Wider filters can sound more natural but may admit more noise and adjacent-channel interference. Narrower filters improve selectivity but can make audio sound muffled.</p><p>For AM stations with adjacent-channel interference, try reducing bandwidth one step and compare by ear.</p>',tip:'Change one step at a time. The narrowest filter is not always the best one.',q:'What is a sensible first test when an adjacent station interferes?',a:['Turn up speaker volume','Reduce bandwidth by one step','Change every setting randomly'],correct:1,why:'A narrower filter may reject some adjacent-channel energy.'}},
{fa:{title:'۵. آنتن و محل نصب',body:'<p>برای موج کوتاه، طول و محل آنتن اهمیت زیادی دارد. یک سیم بلندِ مناسب می‌تواند از آنتن تلسکوپی کوتاه بهتر عمل کند، اما نصب داخل ساختمان و نزدیک کابل برق، شارژر و منابع نویز ممکن است نتیجه را خراب کند.</p><p>سیم آنتن را از سیم‌کشی برق و تجهیزات سوئیچینگ دور نگه دار. اتصال آنتن خارجی باید مطابق ورودی و طراحی خود دستگاه باشد؛ سیم بلند را به پایه‌های نامشخص یا مدار داخلی وصل نکن.</p>',tip:'برای مقایسه منصفانه، یک فرکانس ثابت را با آنتن تلسکوپی و سپس سیمی، در یک زمان و مکان یکسان آزمایش کن.',q:'برای کاهش نویز دریافتی، کدام کار معمولاً مفیدتر است؟',a:['قرار دادن آنتن کنار شارژر','دور کردن آنتن از منابع نویز','پیچاندن سیم دور کابل برق'],correct:1,why:'فاصله از منابع نویز سوئیچینگ و سیم‌کشی برق می‌تواند تداخل را کم کند.'},en:{title:'5. Antennas and placement',body:'<p>Shortwave reception depends strongly on antenna length and placement. A suitable longer wire can outperform a short telescopic antenna, but indoor wiring, chargers, and switching supplies can raise the noise floor.</p><p>Keep the antenna away from mains wiring and noisy electronics. Connect external antennas only through the receiver input and method intended by the device; never attach a long wire to unidentified internal pins.</p>',tip:'For a fair comparison, test the same frequency with each antenna at the same place and time.',q:'What usually helps reduce received interference?',a:['Place the antenna beside a charger','Move the antenna away from noise sources','Wrap the antenna around a mains cable'],correct:1,why:'Distance from switching electronics and mains wiring can reduce interference.'}},
{fa:{title:'۶. عیب‌یابی دریافت ضعیف',body:'<p>اگر ایستگاه ضعیف است، قبل از تغییر چندین تنظیم، این ترتیب را امتحان کن: ۱) فرکانس و زمان پخش را بررسی کن. ۲) مد AM/SSB درست را انتخاب کن. ۳) آنتن و محل آن را تغییر بده. ۴) پهنای باند را یک مرحله تنظیم کن. ۵) RSSI، SNR و صدای واقعی را مقایسه کن.</p><p>در موج کوتاه، ممکن است ایستگاه در زمان دیگری بهتر شنیده شود. همیشه مشکل را به گیرنده یا آنتن نسبت نده؛ انتشار رادیویی متغیر است.</p>',tip:'هر بار فقط یک متغیر را تغییر بده و نتیجه را یادداشت کن. این روش جلوی آزمون‌وخطای بی‌هدف را می‌گیرد.',q:'برای عیب‌یابی علمی، بهترین روش کدام است؟',a:['تغییر هم‌زمان چند تنظیم','تغییر یک عامل و مقایسه نتیجه','بالا بردن صدا تا آخر'],correct:1,why:'تغییر یک عامل در هر مرحله نشان می‌دهد کدام تنظیم واقعاً مؤثر بوده است.'},en:{title:'6. Troubleshoot weak reception',body:'<p>If a station is weak, avoid changing many settings at once. Try this order: 1) verify frequency and broadcast time; 2) select the correct AM/SSB mode; 3) adjust antenna and placement; 4) change bandwidth one step; 5) compare RSSI, SNR, and actual audio.</p><p>Shortwave propagation changes over time. A weak signal is not automatically a receiver or antenna fault.</p>',tip:'Change one variable at a time and record the result. This replaces random trial and error with a repeatable test.',q:'What is the best troubleshooting method?',a:['Change several settings together','Change one factor and compare','Turn volume all the way up'],correct:1,why:'Changing one factor at a time reveals which adjustment made a difference.'}}
,
{fa:{title:'۷. تنظیم و شنیدن SSB',body:'<p>در SSB حامل اصلی حذف شده و گیرنده باید باند جانبی درست را انتخاب کند. برای صدای نامفهوم، ابتدا بین USB و LSB جابه‌جا شو و ببین کدام حالت گفتار طبیعی‌تری می‌دهد.</p><p>سپس فرکانس را با گام‌های کوچک تنظیم کن تا زیر و بمی صدا طبیعی‌تر شود. اگر دستگاه گزینه BFO یا تنظیم دقیق SSB دارد، آن را آرام و کم‌کم تغییر بده. پهنای باند بیش از حد باریک هم می‌تواند وضوح صدا را کم کند.</p>',tip:'برای هر سیگنال فقط یک تغییر انجام بده: اول USB/LSB، بعد تنظیم دقیق فرکانس، سپس پهنای باند.',q:'اگر صدای SSB شبیه صدای رباتی یا نامفهوم است، اولین بررسی چیست؟',a:['انتخاب USB یا LSB درست','افزایش نور نمایشگر','تغییر آنتن بدون بررسی مد'],correct:0,why:'انتخاب باند جانبی نادرست می‌تواند صدای SSB را نامفهوم کند.'},en:{title:'7. Tune and listen to SSB',body:'<p>SSB suppresses the carrier, so the receiver must select the correct sideband. If speech sounds unnatural, compare USB and LSB and choose the one that makes voices intelligible.</p><p>Then tune in small steps until the voice pitch sounds natural. If the receiver offers BFO or fine SSB tuning, adjust it gently. An excessively narrow bandwidth can also reduce clarity.</p>',tip:'Change one variable at a time: sideband first, fine tuning second, bandwidth last.',q:'If SSB speech sounds robotic or unintelligible, what should you check first?',a:['Correct USB or LSB selection','Display brightness','Change antenna without checking mode'],correct:0,why:'The wrong sideband can make an SSB signal unintelligible.'}},
{fa:{title:'۸. زمان‌بندی و شکار DX',body:'<p>برنامه پخش ایستگاه‌های بین‌المللی معمولاً با ساعت UTC منتشر می‌شود. ساعت محلی تو ممکن است با UTC چند ساعت اختلاف داشته باشد. هنگام بررسی جدول پخش، هم فرکانس و هم بازه زمانی را تطبیق بده.</p><p>فعال بودن یک برنامه در جدول، تضمین نمی‌کند که سیگنال در محل تو شنیده شود. انتشار موج کوتاه به زمان، فصل، شرایط یون‌سپهر، آنتن و نویز محیط وابسته است.</p>',tip:'زمان UTC جدول را با منطقه زمانی خودت تبدیل کن و چند دقیقه قبل و بعد از شروع برنامه هم گوش بده.',q:'برای تطبیق برنامه پخش EiBi، کدام دو مورد ضروری‌اند؟',a:['فقط نام ایستگاه','فرکانس و زمان UTC','فقط قدرت صدا'],correct:1,why:'فرکانس و بازه زمانی UTC مشخص می‌کنند برنامه در چه کانالی و چه زمانی پخش می‌شود.'},en:{title:'8. Schedule and DX hunting',body:'<p>International broadcast schedules are commonly published in UTC. Your local clock may differ by several hours. Match both the frequency and the time window when checking a schedule.</p><p>An active schedule entry does not guarantee reception at your location. Shortwave propagation depends on time, season, ionospheric conditions, antenna, and local noise.</p>',tip:'Convert schedule UTC to your local time and listen a few minutes before and after the listed start.',q:'Which two details are essential when matching an EiBi schedule?',a:['Station name only','Frequency and UTC time','Speaker volume only'],correct:1,why:'Frequency and UTC time identify the channel and broadcast window.'}},
{fa:{title:'۹. حافظه و تاریخچه دریافت',body:'<p>فرکانس‌های مفید را در حافظه ذخیره کن تا مجبور نباشی هر بار از نو جست‌وجو کنی. برای هر دریافت مهم، فرکانس، مد، زمان، قدرت سیگنال و کیفیت صدا را یادداشت کن.</p><p>چند ثبت در روزهای مختلف می‌تواند الگوی دریافت را نشان دهد، اما به‌تنهایی هویت ایستگاه یا دوربرد بودن آن را ثابت نمی‌کند. برای شناسایی، محتوای برنامه، شناسه ایستگاه و منابع مستقل را هم بررسی کن.</p>',tip:'یک دفترچه DX خوب فقط فهرست فرکانس نیست؛ زمان، مد، کیفیت و نشانه‌های شناسایی را هم ثبت می‌کند.',q:'تکرار دریافت یک فرکانس در چند روز، به‌تنهایی چه چیزی را ثابت نمی‌کند؟',a:['اینکه چند مشاهده ثبت شده','هویت قطعی ایستگاه','اینکه تاریخچه داده دارد'],correct:1,why:'تکرار مشاهده، بدون شناسه و شواهد مستقل، هویت ایستگاه را اثبات نمی‌کند.'},en:{title:'9. Memories and reception history',body:'<p>Save useful frequencies in memory so you do not have to search from scratch every time. For important receptions, record frequency, mode, time, signal readings, and audio clarity.</p><p>Repeated observations across different days can reveal reception patterns, but they do not prove station identity or long-distance reception by themselves. Check program content, station IDs, and independent references as well.</p>',tip:'A useful DX log records more than frequencies: include time, mode, quality, and identification clues.',q:'What does hearing the same frequency on several days not prove by itself?',a:['That observations were recorded','The station identity with certainty','That history data exists'],correct:1,why:'Repeated observations without station IDs and independent evidence do not establish identity.'}},
{fa:{title:'۱۰. کاهش نویز محیطی',body:'<p>شارژرهای سوئیچینگ، چراغ‌های LED، کابل USB، نمایشگرها و رایانه‌ها می‌توانند نویز رادیویی ایجاد کنند. اگر دریافت ضعیف یا پر از خش است، گیرنده را موقتاً با باتری و آنتن را دور از تجهیزات برقی امتحان کن.</p><p>منبع نویز را با خاموش‌کردن یک وسیله در هر مرحله پیدا کن. تغییر هم‌زمان چند وسیله یا تنظیم، علت را مبهم می‌کند. هنگام آزمایش، سیم آنتن را از برق شهر و کابل‌های برق دور نگه دار.</p>',tip:'یک آزمایش ساده: گیرنده را با باتری روشن کن، شارژرها را دور کن و سپس وسایل را یکی‌یکی به مدار برگردان.',q:'برای پیدا کردن منبع نویز، کدام روش بهتر است؟',a:['خاموش‌کردن یک وسیله در هر مرحله','تغییر همه کابل‌ها هم‌زمان','بالا بردن صدای بلندگو'],correct:0,why:'آزمایش تک‌متغیره کمک می‌کند وسیله ایجادکننده نویز را پیدا کنی.'},en:{title:'10. Reduce local electrical noise',body:'<p>Switching chargers, LED lamps, USB cables, displays, and computers can create radio noise. If reception is weak or noisy, try the receiver on battery power and move the antenna away from electrical equipment.</p><p>Find the noise source by switching off one device at a time. Changing several devices or settings together makes the cause difficult to identify. Keep the antenna wire away from mains wiring.</p>',tip:'A simple test: run the receiver on battery, move chargers away, then reconnect devices one by one.',q:'What is the best way to identify a local noise source?',a:['Switch off one device at a time','Change all cables together','Turn up speaker volume'],correct:0,why:'One-variable-at-a-time testing helps isolate the noisy device.'}}];
let index=0,english=false;
const $=id=>document.getElementById(id);
const LEARN_PROGRESS_KEY='amirEdition.learningProgress.v1';
function loadLearningProgress(){try{const data=JSON.parse(localStorage.getItem(LEARN_PROGRESS_KEY)||'{}');return Array.isArray(data.completed)?data.completed.filter(n=>Number.isInteger(n)&&n>=0&&n<lessons.length):[];}catch(_){return[];}}
const completedLessons=new Set(loadLearningProgress());
function saveLearningProgress(){try{localStorage.setItem(LEARN_PROGRESS_KEY,JSON.stringify({version:1,completed:[...completedLessons]}));return true;}catch(_){return false;}}
function render(){
 const item=lessons[index][english?'en':'fa'];
 document.documentElement.lang=english?'en':'fa';document.documentElement.dir=english?'ltr':'rtl';
 $('intro').textContent=english?'Practical guidance for better listening, not just memorizing terms.':'راهنمای عملی برای بهتر شنیدن، نه فقط حفظ کردن اصطلاحات.';
 $('lang').textContent=english?'فارسی':'English';$('lessonNo').textContent=(english?'LESSON ':'درس ')+(index+1)+' / '+lessons.length+' | '+(english?'Completed ':'تکمیل‌شده ')+completedLessons.size+'/'+lessons.length;
 $('title').textContent=item.title;$('body').innerHTML=item.body;$('tip').textContent=item.tip;
 $('quizTitle').textContent=english?'Quick check':'خودت را امتحان کن';$('question').textContent=item.q;$('result').textContent='';
 $('answers').replaceChildren();item.a.forEach((answer,i)=>{const b=document.createElement('button');b.textContent=answer;b.onclick=()=>{if(i===item.correct){completedLessons.add(index);const saved=saveLearningProgress();const navButton=$('nav').children[index];if(navButton&&!navButton.textContent.startsWith('✓ '))navButton.textContent='✓ '+navButton.textContent;$('result').textContent=(english?'Correct. Lesson marked complete. ':'درست گفتی. این درس تکمیل شد. ')+item.why+(saved?'':(english?' Progress could not be saved in this browser.':' پیشرفت در مرورگر ذخیره نشد.'));}else $('result').textContent=(english?'Not quite. ':'این یکی نه. ')+item.why;$('lessonNo').textContent=(english?'LESSON ':'درس ')+(index+1)+' / '+lessons.length+' | '+(english?'Completed ':'تکمیل‌شده ')+completedLessons.size+'/'+lessons.length;};$('answers').appendChild(b);});
 $('prev').textContent=english?'Previous':'قبلی';$('next').textContent=english?'Next':'بعدی';
 $('nav').replaceChildren();lessons.forEach((lesson,i)=>{const b=document.createElement('button');b.textContent=(completedLessons.has(i)?'✓ ':'')+(i+1)+'. '+(english?lesson.en.title.replace(/^\d+\.\s*/,''):lesson.fa.title.replace(/^\d+\.\s*/,''));if(i===index)b.classList.add('active');b.onclick=()=>{index=i;render();};$('nav').appendChild(b);});
}
function move(delta){index=(index+delta+lessons.length)%lessons.length;render();}
function toggleLanguage(){english=!english;render();}
render();
</script>
</body></html>
)HTML");
  });

  server.on("/history", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    request->send(200, "text/html; charset=utf-8", R"HTML(
<!doctype html>
<html lang="fa" dir="rtl">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>AMIR EDITION | Reception History</title>
<style>
:root{color-scheme:dark;font-family:system-ui,sans-serif;background:#101820;color:#edf3f7}
body{margin:0;padding:20px;max-width:1000px;margin-inline:auto}
header{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:12px}
h1{font-size:1.35rem;margin:0}.sub{color:#aab8c3;margin:.4rem 0 1.2rem}
.actions{display:flex;gap:8px;flex-wrap:wrap}
a,button{background:#243746;color:#fff;border:1px solid #496174;border-radius:8px;padding:9px 13px;text-decoration:none;font:inherit;cursor:pointer}
a:hover,button:hover{background:#315064}
.panel{background:#182630;border:1px solid #304451;border-radius:12px;padding:14px;margin-top:14px}
table{width:100%;border-collapse:collapse;font-size:.92rem}
th,td{text-align:right;padding:10px 8px;border-bottom:1px solid #304451;white-space:nowrap}
th{color:#a9c5d5}
.wrap{overflow-x:auto}
.filters{display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:9px;align-items:end;margin:12px 0}
.filters label{display:block;color:#a9c5d5;font-size:.88rem}
.filters input,.filters select{box-sizing:border-box;width:100%;margin-top:5px;background:#101820;color:#edf3f7;border:1px solid #496174;border-radius:8px;padding:9px;font:inherit}
#status{color:#b9c9d3}canvas{display:block;width:100%;height:auto;max-height:180px;background:#101820;border:1px solid #304451;border-radius:8px;margin:6px 0 14px}
@media(max-width:600px){body{padding:12px}th,td{padding:8px 6px;font-size:.82rem}}
</style>
</head>
<body>
<header><h1>تاریخچه دریافت | Reception History</h1>
<div class="actions"><button onclick="loadHistory()">به‌روزرسانی / Refresh</button><button onclick="exportHistoryCsv()">CSV همراه یادداشت‌ها</button><a href="/history.csv">CSV خام رادیو</a><a href="/history.json">JSON</a></div></header>
<p class="sub">آخرین دریافت‌های ثبت‌شده در رادیو | Latest logged receptions</p>
<p class="sub">یادداشت‌ها فقط در همین مرورگر ذخیره می‌شوند؛ برای نگهداری یا انتقال، خروجی CSV همراه یادداشت‌ها را بگیر.</p>
<section class="panel">
<div id="status">در حال بارگذاری...</div>
<div class="filters">
<label for="freqFilter">جست‌وجوی فرکانس (Hz / kHz / MHz)</label><input id="freqFilter" type="search" maxlength="24" placeholder="مثلاً 7100 یا 7.1">
<label for="modeFilter">مد دریافت</label><select id="modeFilter"><option value="">همه مدها</option><option value="0">FM</option><option value="1">LSB</option><option value="2">USB</option><option value="3">AM</option></select>
<label for="snrFilter">حداقل SNR</label><input id="snrFilter" type="number" min="0" max="99" step="1" value="0">
<label for="sortFilter">مرتب‌سازی</label><select id="sortFilter"><option value="newest">جدیدترین ابتدا</option><option value="snr">بالاترین SNR</option><option value="frequency">فرکانس صعودی</option></select>
<label for="favoriteFilter">علاقه‌مندی‌ها</label><select id="favoriteFilter"><option value="all">همه رکوردها</option><option value="only">فقط علاقه‌مندی‌ها</option></select>
<button type="button" onclick="resetHistoryFilters()">پاک‌کردن فیلترها</button>
</div>
<section class="panel">
<strong>روند کیفیت دریافت | Signal Quality Trend</strong>
<p class="sub">روند آخرین ۶۴ رکورد ثبت‌شده؛ RSSI و SNR در نمودارهای جداگانه با مقیاس مستقل نمایش داده می‌شوند.</p>
<label for="trendRssi">RSSI</label><canvas id="trendRssi" width="920" height="150" role="img" aria-label="نمودار روند RSSI"></canvas>
<label for="trendSnr">SNR</label><canvas id="trendSnr" width="920" height="150" role="img" aria-label="نمودار روند SNR"></canvas>
<small id="trendSummary">پس از ثبت دریافت‌ها، روند کیفیت در این قسمت نمایش داده می‌شود.</small>
</section>
<div class="wrap"><table><thead><tr><th>زمان / Time</th><th>فرکانس (Hz)</th><th>مد / Mode</th><th>RSSI</th><th>SNR</th><th>Band</th><th>علاقه‌مندی</th><th>یادداشت / Note</th></tr></thead><tbody id="rows"></tbody></table></div>
</section>
<script>
const NOTE_KEY='amirEdition.historyNotes.v1';
const FAVORITE_KEY='amirEdition.historyFavorites.v1';
const MAX_HISTORY_FAVORITES=128;
let historyRecords=[];
function loadNotes(){try{const value=JSON.parse(localStorage.getItem(NOTE_KEY)||'{}');return value&&typeof value==='object'&&!Array.isArray(value)?value:{};}catch(_){return{};}}
let historyNotes=loadNotes();
function loadFavorites(){try{const value=JSON.parse(localStorage.getItem(FAVORITE_KEY)||'[]');return Array.isArray(value)?new Set(value.filter(x=>typeof x==='string')):new Set();}catch(_){return new Set();}}
let historyFavorites=loadFavorites();
function historyKey(item){return [item.time,item.frequency_hz,item.band,item.mode].join('|');}
function isFavorite(item){return historyFavorites.has(historyKey(item));}
function saveFavorites(){try{localStorage.setItem(FAVORITE_KEY,JSON.stringify([...historyFavorites]));return true;}catch(_){return false;}}
function toggleFavorite(item){const key=historyKey(item);if(historyFavorites.has(key))historyFavorites.delete(key);else{if(historyFavorites.size>=MAX_HISTORY_FAVORITES){document.getElementById('status').textContent='حداکثر ۱۲۸ علاقه‌مندی قابل ذخیره است؛ ابتدا یکی را حذف کن.';return;}historyFavorites.add(key);}if(!saveFavorites())document.getElementById('status').textContent='ذخیره علاقه‌مندی در مرورگر ناموفق بود.';renderHistoryRows();}
function saveHistoryNotes(){try{localStorage.setItem(NOTE_KEY,JSON.stringify(historyNotes));return true;}catch(_){return false;}}
function editNote(item){
 const key=historyKey(item), current=historyNotes[key]||'';
 const value=prompt('یادداشت این دریافت (حداکثر ۱۲۰ نویسه):',current);
 if(value===null)return;
 const note=value.trim().slice(0,120);
 if(note)historyNotes[key]=note;else delete historyNotes[key];
 if(!saveHistoryNotes())document.getElementById('status').textContent='ذخیره‌سازی مرورگر ناموفق بود؛ فضای ذخیره‌سازی را بررسی کن.';
 loadHistory(false);
}
function csvCell(value){let text=String(value??'');if(/^\s*[=+@\-]/.test(text))text="'"+text;return '"'+text.replace(/"/g,'""')+'"';}
function exportHistoryCsv(){
 const rows=[['timestamp_utc','frequency_hz','band','mode','rssi','snr','favorite','user_note'],
 ...historyRecords.map(item=>[new Date(item.time*1000).toISOString(),item.frequency_hz,item.band,['FM','LSB','USB','AM'][item.mode]||item.mode,item.rssi,item.snr,isFavorite(item)?'yes':'no',historyNotes[historyKey(item)]||''])];
 const csv=rows.map(row=>row.map(csvCell).join(',')).join('\r\n');
 const url=URL.createObjectURL(new Blob(['\uFEFF'+csv],{type:'text/csv;charset=utf-8'}));
 const a=document.createElement('a');a.href=url;a.download='amir-radio-history-with-notes.csv';a.click();URL.revokeObjectURL(url);
}
function resetHistoryFilters(){
 document.getElementById('freqFilter').value='';
 document.getElementById('modeFilter').value='';
 document.getElementById('snrFilter').value='0';
 document.getElementById('sortFilter').value='newest';
 document.getElementById('favoriteFilter').value='all';
 renderHistoryRows();
}
function drawHistoryTrend(canvasId,items,key){
 const canvas=document.getElementById(canvasId);if(!canvas)return;
 const ctx=canvas.getContext('2d');if(!ctx)return;
 const width=canvas.width,height=canvas.height,pad=24;
 ctx.clearRect(0,0,width,height);
 const values=items.map(x=>Number(x[key])).filter(Number.isFinite);
 if(values.length<2){ctx.fillStyle='#aab8c3';ctx.font='16px system-ui';ctx.fillText('برای نمایش روند، حداقل دو رکورد لازم است.',pad,height/2);return;}
 const min=Math.min(...values),max=Math.max(...values),range=Math.max(1,max-min);
 ctx.strokeStyle='#304451';ctx.lineWidth=1;
 for(let i=0;i<4;i++){const y=pad+(height-pad*2)*i/3;ctx.beginPath();ctx.moveTo(pad,y);ctx.lineTo(width-pad,y);ctx.stroke();}
 ctx.strokeStyle=key==='rssi'?'#38bdf8':'#34d399';ctx.lineWidth=2.5;ctx.beginPath();
 values.forEach((v,i)=>{const x=pad+(width-pad*2)*i/(values.length-1),y=height-pad-(v-min)/range*(height-pad*2);if(i===0)ctx.moveTo(x,y);else ctx.lineTo(x,y);});
 ctx.stroke();ctx.fillStyle='#aab8c3';ctx.font='12px system-ui';ctx.fillText(max.toFixed(1),pad,14);ctx.fillText(min.toFixed(1),pad,height-5);
}
function renderHistoryTrend(){
 const recent=historyRecords.slice().sort((a,b)=>Number(a.time)-Number(b.time)).slice(-64);
 drawHistoryTrend('trendRssi',recent,'rssi');drawHistoryTrend('trendSnr',recent,'snr');
 document.getElementById('trendSummary').textContent=recent.length+' رکورد آخر، از قدیمی به جدید؛ مقیاس هر نمودار مستقل است.';
}
function renderHistoryRows(){
 const rows=document.getElementById('rows'),status=document.getElementById('status');
 rows.replaceChildren();
 const query=document.getElementById('freqFilter').value.trim().toLowerCase().replace(/,/g,'');
 const selectedMode=document.getElementById('modeFilter').value;
 const minimumSnr=Number(document.getElementById('snrFilter').value)||0;
 const sort=document.getElementById('sortFilter').value;
 const favoriteOnly=document.getElementById('favoriteFilter').value==='only';
 const filtered=historyRecords.filter(item=>{
  const hz=Number(item.frequency_hz),khz=hz/1000,mhz=hz/1000000;
  const frequencyMatch=!query||[String(hz),String(khz),khz.toFixed(1),khz.toFixed(2),String(mhz),mhz.toFixed(3)].some(v=>v.includes(query));
  return frequencyMatch&&(selectedMode===''||Number(item.mode)===Number(selectedMode))&&Number(item.snr)>=minimumSnr&&(!favoriteOnly||isFavorite(item));
 });
 if(sort==='snr')filtered.sort((a,b)=>Number(b.snr)-Number(a.snr)||Number(b.time)-Number(a.time));
 else if(sort==='frequency')filtered.sort((a,b)=>Number(a.frequency_hz)-Number(b.frequency_hz)||Number(b.time)-Number(a.time));
 else filtered.sort((a,b)=>Number(b.time)-Number(a.time));
 for(const item of filtered){
  const tr=document.createElement('tr');
  const mode=['FM','LSB','USB','AM'][item.mode]||('Mode '+item.mode);
  const values=[new Date(item.time*1000).toLocaleString(),item.frequency_hz,mode,item.rssi,item.snr,item.band];
  for(const value of values){const td=document.createElement('td');td.textContent=String(value);tr.appendChild(td);}
  const favoriteCell=document.createElement('td'),favoriteButton=document.createElement('button');
  favoriteButton.type='button';favoriteButton.textContent=isFavorite(item)?'★ ذخیره‌شده':'☆ افزودن';
  favoriteButton.setAttribute('aria-pressed',isFavorite(item)?'true':'false');
  favoriteButton.addEventListener('click',()=>toggleFavorite(item));
  favoriteCell.appendChild(favoriteButton);tr.appendChild(favoriteCell);
  const noteCell=document.createElement('td'),note=historyNotes[historyKey(item)]||'';
  noteCell.textContent=note||'بدون یادداشت';
  const edit=document.createElement('button');edit.type='button';edit.textContent=note?'ویرایش':'افزودن';edit.addEventListener('click',()=>editNote(item));
  noteCell.appendChild(document.createTextNode(' '));noteCell.appendChild(edit);tr.appendChild(noteCell);
  rows.appendChild(tr);
 }
 renderHistoryTrend();
 status.textContent='نمایش '+filtered.length+' از '+historyRecords.length+' رکورد';
 if(!historyRecords.length)status.textContent+=' | هنوز رکوردی ثبت نشده است.';
 else if(!filtered.length)status.textContent+=' | نتیجه‌ای با این فیلترها پیدا نشد.';
}
async function loadHistory(showLoading=true){
 const status=document.getElementById('status');
 if(showLoading)status.textContent='در حال دریافت اطلاعات...';
 try{
  const response=await fetch('/history.json',{cache:'no-store'});
  if(!response.ok) throw new Error('HTTP '+response.status);
  const data=await response.json();historyRecords=Array.isArray(data.records)?data.records:[];
  renderHistoryRows();
 }catch(error){status.textContent='خطا در خواندن تاریخچه: '+error.message;}
}
for(const id of ['freqFilter','modeFilter','snrFilter','sortFilter','favoriteFilter']){
 document.getElementById(id).addEventListener(id==='freqFilter'?'input':'change',renderHistoryRows);
}
loadHistory();
</script>
</body></html>
)HTML");
  });

  // Export a consistent snapshot of the reception history. Both endpoints
  // require the same web authentication as the memory/config pages.
  server.on("/history.json", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    HistoryEntry entries[128];
    const uint16_t count = historyReadRecent(entries, 128);
    String json;
    json.reserve(32 + (size_t)count * 112);
    json = "{\"count\":";
    json += String(count);
    json += ",\"records\":[";
    for(uint16_t i = 0; i < count; ++i)
    {
      if(i) json += ',';
      const HistoryEntry &entry = entries[i];
      json += "{\"time\":";
      json += String(entry.timestamp);
      json += ",\"frequency_hz\":";
      json += String(entry.frequency);
      json += ",\"band\":";
      json += String(entry.band);
      json += ",\"mode\":";
      json += String(entry.mode);
      json += ",\"rssi\":";
      json += String(entry.rssi);
      json += ",\"snr\":";
      json += String(entry.snr);
      json += '}';
    }
    json += "]}";
    AsyncWebServerResponse *response = request->beginResponse(200, "application/json; charset=utf-8", json);
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
  });

  server.on("/history.csv", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    HistoryEntry entries[128];
    const uint16_t count = historyReadRecent(entries, 128);
    String csv;
    csv.reserve(64 + (size_t)count * 64);
    csv = "timestamp_utc,frequency_hz,band,mode,rssi,snr\r\n";
    for(uint16_t i = 0; i < count; ++i)
    {
      const HistoryEntry &entry = entries[i];
      csv += String(entry.timestamp) + "," + String(entry.frequency) + "," +
             String(entry.band) + "," + String(entry.mode) + "," +
             String(entry.rssi) + "," + String(entry.snr) + "\r\n";
    }
    AsyncWebServerResponse *response = request->beginResponse(200, "text/csv; charset=utf-8", csv);
    response->addHeader("Content-Disposition", "attachment; filename=amir-radio-history.csv");
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
  });

  server.on("/config", HTTP_ANY, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    request->send(200, "text/html", webConfigPage());
  });

  server.on("/wifi", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    request->send(200, "text/html", webWiFiPage());
  });
  server.on("/wifi", HTTP_POST, webSetWiFi);

  server.on("/screenshot.bmp", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    if(const char *error = webScreenshotAcquire())
      return request->send(503, "text/plain", error);
    AsyncWebServerResponse *response = request->beginResponse(200, "image/bmp", screenshot.bmp, BMP_FILE_SIZE);
    if(!response)
    {
      webScreenshotRelease();
      return request->send(503, "text/plain", "Unable to start screenshot download.");
    }
    // The server closes the connection after the response; aborts release it too.
    request->onDisconnect(webScreenshotRelease);
    response->addHeader("Content-Disposition", String("attachment; filename=\"") + screenshot.filename + "\"");
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
  });

  server.on("/splash.png", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!LittleFS.exists(SPLASH_PATH))
      return request->send(404, "text/plain", "Not found");
    request->send(LittleFS, SPLASH_PATH, "image/png");
  });

  // Browser-local user profiles. These isolate web UI preferences without
  // changing receiver hardware settings or credentials stored on the device.
  server.on("/profiles", HTTP_GET, [] (AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    request->send(200, "text/html; charset=utf-8", R"HTML(
<!doctype html><html lang="fa" dir="rtl"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>AMIR EDITION | User Profiles</title>
<style>
:root{color-scheme:dark;font-family:system-ui,sans-serif;background:#101820;color:#edf3f7}
*{box-sizing:border-box}body{margin:0;padding:16px;max-width:900px;margin-inline:auto}
h1{font-size:1.35rem}p{color:#b8c6cf;line-height:1.7}
.panel,.item{background:#182630;border:1px solid #304451;border-radius:12px;padding:14px;margin:12px 0}
input,button,a{font:inherit;border:1px solid #496174;border-radius:9px;padding:9px 12px}
input{background:#101820;color:#fff;min-width:0;max-width:100%}
button,a{background:#243746;color:#fff;text-decoration:none;cursor:pointer}
button:hover,a:hover{background:#315064}.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
.item{display:flex;justify-content:space-between;align-items:center;gap:10px;flex-wrap:wrap}
small{color:#9db0bd}#status{min-height:1.5em;color:#9bd8ce}
</style></head><body>
<h1>پروفایل‌های کاربری</h1>
<p>هر پروفایل، میان‌برها، پروفایل‌های آنتن و هشدار سیگنال همین مرورگر را جداگانه نگه می‌دارد. تنظیمات سخت‌افزاری رادیو و اطلاعات ورود دستگاه تغییر نمی‌کنند.</p>
<div class="panel"><div class="row"><input id="name" maxlength="24" placeholder="نام پروفایل، مثلاً شخصی"><button id="save" type="button">ذخیره وضعیت فعلی به‌عنوان پروفایل</button></div><p id="status" role="status" aria-live="polite"></p><small>حداکثر ۸ پروفایل، فقط در حافظه محلی همین مرورگر.</small></div>
<div id="list"></div>
<div class="row"><a href="/quick">دسترسی سریع</a><a href="/">صفحه اصلی رادیو</a></div>
<script>
const STORE='amirEdition.userProfiles.v1';
const KEYS=['amirEdition.antennaProfiles.v1','amirEdition.signalWatch.v1','amirEdition.quickAccess.v1'];
const $=id=>document.getElementById(id);
function read(){try{const p=JSON.parse(localStorage.getItem(STORE)||'[]');return Array.isArray(p)?p.filter(x=>x&&typeof x.id==='string'&&typeof x.name==='string'&&x.data&&typeof x.data==='object').slice(0,8):[];}catch(_){return [];}}
let profiles=read();
function snapshot(){const data={};KEYS.forEach(k=>{const v=localStorage.getItem(k);if(v!==null)data[k]=v;});return data;}
function safeName(v){return String(v||'').trim().replace(/[<>]/g,'').slice(0,24);}
function persist(){try{localStorage.setItem(STORE,JSON.stringify(profiles));return true;}catch(_){return false;}}
function render(){const root=$('list');root.replaceChildren();if(!profiles.length){const p=document.createElement('p');p.textContent='هنوز پروفایلی ساخته نشده است.';root.appendChild(p);return;}
profiles.forEach(profile=>{const item=document.createElement('section');item.className='item';const info=document.createElement('div');const name=document.createElement('strong');name.textContent=profile.name;info.appendChild(name);const meta=document.createElement('div');meta.appendChild(document.createElement('br'));const small=document.createElement('small');small.textContent='ذخیره‌شده در همین مرورگر';meta.appendChild(small);info.appendChild(meta);item.appendChild(info);
const actions=document.createElement('div');actions.className='row';
const apply=document.createElement('button');apply.type='button';apply.textContent='فعال‌سازی';apply.addEventListener('click',()=>{KEYS.forEach(k=>{if(Object.prototype.hasOwnProperty.call(profile.data,k))localStorage.setItem(k,profile.data[k]);else localStorage.removeItem(k);});$('status').textContent='پروفایل فعال شد؛ صفحه برای اعمال تنظیمات بازخوانی می‌شود.';location.reload();});
const update=document.createElement('button');update.type='button';update.textContent='به‌روزرسانی با وضعیت فعلی';update.addEventListener('click',()=>{profile.data=snapshot();$('status').textContent=persist()?'پروفایل به‌روزرسانی شد.':'ذخیره‌سازی ناموفق بود.';});
const del=document.createElement('button');del.type='button';del.textContent='حذف';del.addEventListener('click',()=>{if(!confirm('این پروفایل حذف شود؟'))return;profiles=profiles.filter(x=>x.id!==profile.id);$('status').textContent=persist()?'پروفایل حذف شد.':'ذخیره‌سازی ناموفق بود.';render();});
actions.append(apply,update,del);item.appendChild(actions);root.appendChild(item);});}
$('save').addEventListener('click',()=>{const name=safeName($('name').value);if(!name){$('status').textContent='ابتدا نام پروفایل را وارد کن.';return;}if(profiles.length>=8){$('status').textContent='ظرفیت ۸ پروفایل تکمیل است؛ ابتدا یکی را حذف کن.';return;}profiles.push({id:'p'+Date.now().toString(36),name,data:snapshot()});$('status').textContent=persist()?'پروفایل ذخیره شد.':'ذخیره‌سازی ناموفق بود.';render();});
render();
</script></body></html>
)HTML");
  });

  server.onNotFound([] (AsyncWebServerRequest *request) {
    request->send(404, "text/plain", "Not found");
  });

  // This method saves configuration form contents
  server.on("/setconfig", HTTP_POST, webSetConfig, webUploadSplash);

  // Register subpaths first: the server also matches /update to /update/... .
  server.on("/update/upload", HTTP_POST, webUploadFirmwareComplete, webUploadFirmware);
  server.on("/update", HTTP_GET, [](AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
    webUpdatePage(request, otaStatus(), 200);
  });
  server.on("/update", HTTP_POST, [](AsyncWebServerRequest *request) {
    if(!webIsAuthenticated(request)) return request->requestAuthentication();
#ifdef AMIR_DIAMOND_SAFE_SLOT
    return webUpdatePage(request, {OTA_FAILED, "Use Diamond Dual Boot to update this slot."}, 403);
#else
    if(!otaRequestLatest(request->hasParam("action", true) && request->getParam("action", true)->value() == "install"))
      return webUpdatePage(request, {OTA_FAILED, "An update is already in progress."}, 409);
    request->redirect("/update");
#endif
  });

  server.on("/patches", HTTP_GET, webPatchesPage);
  server.on("/patches", HTTP_POST, webPatchesComplete, webUploadPatch);

  // Start web server
  server.begin();
}

static void webUploadFirmware(AsyncWebServerRequest *request, const String &filename,
                              size_t index, uint8_t *data, size_t len, bool)
{
  if(!webIsAuthenticated(request) || request->getResponse()) return;

#ifdef AMIR_DIAMOND_SAFE_SLOT
  // Reject direct multipart uploads explicitly; Diamond owns slot updates.
  return webUpdatePage(request, {OTA_FAILED, "Use Diamond Dual Boot to update this slot."}, 403);
#endif

  if(!index)
  {
    if(!filename.endsWith(".bin"))
      return webUpdatePage(request, {OTA_FAILED, "Select a firmware .bin file."});
    const auto *param = request->getParam("size", true);
    if(!param) return webUpdatePage(request, {OTA_FAILED, "Invalid firmware size."});
    size_t imageSize = strtoul(param->value().c_str(), nullptr, 10);
    // Round-trip the number to reject signs, whitespace, suffixes, and overflow.
    if(!imageSize || imageSize > request->contentLength() || String(imageSize) != param->value())
      return webUpdatePage(request, {OTA_FAILED, "Invalid firmware size."});
    if(!otaBegin(imageSize))
      return webUpdatePage(request, {OTA_FAILED, "An update is already in progress."}, 409);
    request->client()->setRxTimeout(15);
    request->onDisconnect([]() { otaEndUpload(); });
  }

  if(!otaWrite(data, len)) return webUpdatePage(request);
}

static void webUploadFirmwareComplete(AsyncWebServerRequest *request)
{
  if(!webIsAuthenticated(request)) return request->requestAuthentication();
  if(request->getResponse()) return; // Preserve an upload error queued above.
  if(!request->hasParam("firmware", true, true))
    return webUpdatePage(request, {OTA_FAILED, "No complete firmware uploaded."});
  otaFinish();
  webUpdatePage(request);
}

static void webUploadSplash(AsyncWebServerRequest *request, const String &filename,
                            size_t index, uint8_t *data, size_t len, bool final)
{
  if(!webIsAuthenticated(request)) return;

  if(index == 0)
  {
    LittleFS.remove(SPLASH_TEMP_PATH);

    SplashUploadState *state = static_cast<SplashUploadState *>(calloc(1, sizeof(SplashUploadState)));
    if(!state) return;

    request->_tempObject = state;
    request->onDisconnect([request, state]() {
      if(state->incomplete)
        request->_tempFile.close();

      // Discard an upload that was not installed by webSetConfig().
      LittleFS.remove(SPLASH_TEMP_PATH);
    });

    // The browser filter is only advisory, so enforce the extension here too.
    if(filename.endsWith(".png"))
    {
      request->_tempFile = LittleFS.open(SPLASH_TEMP_PATH, "w");
      state->incomplete = request->_tempFile;
    }
  }

  SplashUploadState *state = static_cast<SplashUploadState *>(request->_tempObject);

  if(request->_tempFile && len)
  {
    if((index + len) > SPLASH_MAX_FILE_SIZE)
    {
      state->tooLarge = true;
      state->incomplete = false;
      request->_tempFile.close();
      LittleFS.remove(SPLASH_TEMP_PATH);
    }
    else if(request->_tempFile.write(data, len) != len)
    {
      state->incomplete = false;
      request->_tempFile.close();
      LittleFS.remove(SPLASH_TEMP_PATH);
    }
  }

  if(final && request->_tempFile)
    request->_tempFile.close();

  if(final && state)
    state->incomplete = false;
}

static bool webConfigNumber(AsyncWebServerRequest *request, const char *name, int &value,
                            int minimum, int maximum, int step = 1)
{
  if(!request->hasParam(name, true)) return false;
  const String &text = request->getParam(name, true)->value();
  if(!text.length()) return false;
  int number = 0;
  for(size_t i = 0; i < text.length(); i++)
  {
    if(text[i] < '0' || text[i] > '9') return false;
    number = number * 10 + text[i] - '0';
    if(number > maximum) return false;
  }
  if(number < minimum || (number - minimum) % step) return false;
  value = number;
  return true;
}

// Accept only canonical integer strings and supported power values.
static bool webConfigPower(AsyncWebServerRequest *request, const char *name, int &value,
                           bool (*isValid)(int))
{
  if(!request->hasParam(name, true)) return false;
  const String &text = request->getParam(name, true)->value();
  if(!text.length() || text.length() > 4) return false;
  int power = text.toInt();
  if(text != String(power) || !isValid(power)) return false;
  value = power;
  return true;
}

void webSetConfig(AsyncWebServerRequest *request)
{
  if(!webIsAuthenticated(request)) return request->requestAuthentication();

  int layout, region, stereo, brightness, sleepTimer, sleepMode, offTimer;
  int usbMode, tcpMode, bleMode, rds, wifiPowerDbm, blePowerDbm;
  int utcOffset, themeIndex;
  int ampClass = -1;
  if(request->hasParam("ampclass", true) && !webConfigNumber(request, "ampclass", ampClass, ampClassFixedD ? 1 : 0, 1))
    return request->send(400, "text/plain", "Invalid amplifier class.");

  if(!webConfigNumber(request, "uilayout", layout, 0, getTotalUILayouts() - 1) ||
     !webConfigNumber(request, "fmregion", region, 0, getTotalFMRegions() - 1) ||
     !webConfigNumber(request, "fmstereo", stereo, 0, getTotalFMStereoModes() - 1) ||
     !webConfigNumber(request, "brightness", brightness, 10, 255, 5) ||
     !webConfigNumber(request, "sleeptimer", sleepTimer, 0, 255, 5) ||
     !webConfigNumber(request, "sleepmode", sleepMode, 0, getTotalSleepModes() - 1) ||
     !webConfigNumber(request, "offtimer", offTimer, 0, 240, 5) ||
     !webConfigNumber(request, "usbmode", usbMode, 0, getTotalUSBModes() - 1) ||
     !webConfigNumber(request, "tcpmode", tcpMode, 0, getTotalTCPModes() - 1) ||
     !webConfigPower(request, "wifipower", wifiPowerDbm, wifiPowerValid) ||
     !webConfigPower(request, "blepower", blePowerDbm, blePowerValid) ||
     !webConfigNumber(request, "blemode", bleMode, 0, getTotalBluetoothModes() - 1) ||
     !webConfigNumber(request, "rds", rds, 0, getTotalRDSModes() - 1) ||
     !webConfigNumber(request, "utcoffset", utcOffset, 0, getTotalUTCOffsets() - 1) ||
     !webConfigNumber(request, "theme", themeIndex, 0, getTotalThemes() - 1))
    return request->send(400, "text/plain", "Invalid configuration value. Reload the Config page and try again.");

  auto *nameParam = request->getParam("receivername", true);
  if(nameParam && !receiverNameValid(nameParam->value()))
    return request->send(400, "text/plain", "Use up to 16 ASCII letters, digits, spaces or hyphens for the receiver name. Start and end with a letter or digit.");

  float factor = 0; // Preserve the current or pending factor on an ordinary save.
  if(request->hasParam("batteryvoltage", true))
  {
    const String &value = request->getParam("batteryvoltage", true)->value();
    if(value.length())
    {
      char *end;
      errno = 0;
      double volts = strtod(value.c_str(), &end);
      if(errno == ERANGE || end != value.c_str() + value.length() ||
         !(volts == 0 || (volts >= 3.0 && volts <= 4.2)))
        return request->send(400, "text/plain", "Enter 3.00 to 4.20 V to calibrate or 0 to restore the default.");
      factor = volts == 0 ? DEFAULT_BATTERY_FACTOR : batteryCalibrationFactor(volts);
      if(!factor)
        return request->send(400, "text/plain", "Battery ADC reading is out of range.");
    }
  }

  uint32_t epoch;
  bool setClock = false;

  if(request->hasParam("datetime", true))
  {
    String dateTime = request->getParam("datetime", true)->value();
    if(dateTime != "")
    {
      if(!webParseUTCDateTime(dateTime, &epoch))
        return request->send(400, "text/plain", "Date/time must use the YYYY-mm-dd HH:MM:SS format and contain a valid UTC date and time.");
      setClock = true;
    }
  }

  bool deleteSplash = request->hasParam("deletesplash", true);
  auto *upload = request->getParam("splash", true, true);
  bool installSplash = !deleteSplash && upload && !upload->value().isEmpty();
  if(installSplash)
  {
    SplashUploadState *state = static_cast<SplashUploadState *>(request->_tempObject);
    if(state && state->tooLarge)
      return request->send(413, "text/plain", "The splash image must not exceed 512 KB.");

    if(!upload->value().endsWith(".png"))
      return request->send(400, "text/plain", "The splash image filename must end in .png.");

    if(!LittleFS.exists(SPLASH_TEMP_PATH))
      return request->send(500, "text/plain", "The splash image could not be stored.");

    String error = splashValidate();
    if(!error.isEmpty())
      return request->send(400, "text/plain", error);
  }

  if(nameParam && !prefsSaveReceiverName(nameParam->value()))
    return request->send(500, "text/plain", "Could not save the receiver name.");

  if((deleteSplash && LittleFS.exists(SPLASH_PATH) && !LittleFS.remove(SPLASH_PATH)) ||
     (installSplash && !LittleFS.rename(SPLASH_TEMP_PATH, SPLASH_PATH)))
  {
    String error = deleteSplash? "The splash image could not be deleted." : "The splash image could not be installed.";
    if(nameParam) error += " The receiver name was saved.";
    error += " Other settings were not applied.";
    return request->send(500, "text/plain", error);
  }

  {
    std::lock_guard<std::mutex> lock(configSettings.mutex);
    configSettings.utcOffset = utcOffset;
    configSettings.themeIndex = themeIndex;
    configSettings.reverseScroll = request->hasParam("scroll", true);
    configSettings.zoom = request->hasParam("zoom", true);
    configSettings.halfStep = request->hasParam("encoderhalfstep", true);
    configSettings.acceleration = request->hasParam("encoderacceleration", true);
    configSettings.rds = rds;
    configSettings.setClock = setClock;
    configSettings.epoch = setClock? epoch : 0;
    configSettings.layout = layout;
    configSettings.region = region;
    configSettings.stereo = stereo;
    if(factor) configSettings.pendingBatteryFactor = factor;
    configSettings.brightness = brightness;
    configSettings.sleepTimer = sleepTimer;
    configSettings.sleepMode = sleepMode;
    configSettings.offTimer = offTimer;
    configSettings.usbMode = usbMode;
    configSettings.tcpMode = tcpMode;
    configSettings.bleMode = bleMode;
    configSettings.wifiPowerDbm = wifiPowerDbm;
    configSettings.blePowerDbm = blePowerDbm;
    if(ampClass >= 0) configSettings.pendingAmpClass = ampClass;
    configSettings.clamp = request->hasParam("audioclamp", true);
    configSettings.autoCapacitor = request->hasParam("autoantcap", true);
    configSettings.pending = true;
  }

  // Show config page again
  request->redirect("/config");
}

static void webSetWiFi(AsyncWebServerRequest *request)
{
  if(!webIsAuthenticated(request)) return request->requestAuthentication();

  int wifiMode;
  if(!webConfigNumber(request, "wifimode", wifiMode, 0, getTotalWiFiModes() - 1))
    return request->send(400, "text/plain", "Invalid Wi-Fi mode.");

  prefs.begin("network", false, STORAGE_PARTITION);

  // Save user name and password
  if(request->hasParam("username", true) && request->hasParam("password", true))
  {
    const String username = request->getParam("username", true)->value();
    const String password = request->getParam("password", true)->value();
    {
      std::lock_guard<std::mutex> lock(loginCredentialsMutex);
      loginUsername = username;
      loginPassword = password;
    }
    prefs.putString("loginusername", username);
    prefs.putString("loginpassword", password);
  }

  // Save SSIDs and their passwords
  bool haveSSID = false;
  for(int j=0 ; j<3 ; j++)
  {
    char nameSSID[16], namePASS[16];

    sprintf(nameSSID, "wifissid%d", j+1);
    sprintf(namePASS, "wifipass%d", j+1);

    if(request->hasParam(nameSSID, true) && request->hasParam(namePASS, true))
    {
      String ssid = request->getParam(nameSSID, true)->value();
      String pass = request->getParam(namePASS, true)->value();
      prefs.putString(nameSSID, ssid);
      prefs.putString(namePASS, pass);
      haveSSID |= ssid != "" && pass != "";
    }
  }

  // Save hidden SSID scanning preference
  bool wifiScanHidden = request->hasParam("wifiscanhidden", true);
  netSetScanHidden(wifiScanHidden);
  prefs.putBool("wifiscanhidden", wifiScanHidden);

  prefs.end();

  if(wifiMode != wifiModeIdx)
  {
    // Finish the response before switching off or reconfiguring its network.
    AsyncWebServerResponse *response = request->beginResponse(200, "text/plain",
      "Settings saved. Wi-Fi mode is changing. Reconnect to the receiver if needed. "
      "Off and Sync Only do not provide a web interface.");
    response->addHeader("Connection", "close");
    request->onDisconnect([wifiMode]() { pendingWiFiMode.store(wifiMode); });
    request->send(response);
    return;
  }

  request->redirect("/wifi");

  // If we are currently in AP mode, and infrastructure mode requested,
  // and there is at least one SSID / PASS pair, request network connection
  if(haveSSID && (wifiModeIdx>NET_AP_ONLY) && (WiFi.status()!=WL_CONNECTED))
    netRequestConnect();
}

static bool webParseUTCDateTime(const String &text, uint32_t *epoch)
{
  int year, month, day, hour, minute, second;
  return(epoch && text.length() == 19 &&
         sscanf(text.c_str(), "%4d-%2d-%2d %2d:%2d:%2d",
                &year, &month, &day, &hour, &minute, &second) == 6 &&
         clockUTCDateTimeToEpoch(year, month, day, hour, minute, second, epoch));
}

static String webPage(const char *body, const char *title, std::initializer_list<PageValue> values,
                      std::initializer_list<PageFragment> fragments)
{
  String page;
  pageReserve(page, sizeof(pageStart) + strlen(title) + strlen(body) + sizeof(pageEnd) + 64);
  pageAppend(page, pageStart, {{"title", title}});
  pageAppend(page, body, values, fragments);
  pageReserve(page, sizeof(pageEnd) + 64);
  // Snapshot after allocating the page, before the HTTP response copies it.
  multi_heap_info_t heap, psram;
  heap_caps_get_info(&heap, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  heap_caps_get_info(&psram, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  pageAppend(page, pageEnd, {
    {"heap_used", String(heap.total_allocated_bytes / 1024.0, 1)},
    {"heap_free", String(heap.total_free_bytes / 1024.0, 1)},
    {"psram_used", String(psram.total_allocated_bytes / 1024.0, 1)},
    {"psram_free", String(psram.total_free_bytes / 1024.0, 1)}
  });
  return page;
}

static float webBatteryVoltage()
{
  float factor;
  {
    std::lock_guard<std::mutex> lock(configSettings.mutex);
    factor = configSettings.pendingBatteryFactor ? configSettings.pendingBatteryFactor : batteryFactor;
  }
  return batteryMonitor(factor);
}

static const String webRadioPage()
{
  String ip = "";
  String ssid = "";
  String receiverTime = "Not synchronized";
  int offsetMinutes = getCurrentUTCOffset() * 15;
  int offsetMagnitude = abs(offsetMinutes);
  char utcOffset[10];
  snprintf(utcOffset, sizeof(utcOffset), "UTC%c%02d:%02d",
           offsetMinutes < 0? '-' : '+', offsetMagnitude / 60, offsetMagnitude % 60);
  const ReceiverSnapshot snapshot = webGetReceiverSnapshot();
  const uint8_t mode = snapshot.mode < getTotalModes()? snapshot.mode : 0;
  const uint8_t band = snapshot.band < getTotalBands()? snapshot.band : 0;
  String freq = mode == FM?
    String(snapshot.frequencyHz / 1000000.0) + "MHz "
  : String(snapshot.frequencyHz / 1000.0) + "kHz ";

  if(clockAvailable())
  {
    time_t localTime = time(NULL) + offsetMinutes * 60;
    struct tm fields;
    gmtime_r(&localTime, &fields);
    char text[20];

    strftime(text, sizeof(text),
             clockGetDate(NULL, NULL, NULL, NULL)? "%Y-%m-%d %H:%M:%S" : "%H:%M:%S",
             &fields);

    receiverTime = text;
  }

  receiverTime += " (" + String(utcOffset) + ")";

  if(WiFi.status()==WL_CONNECTED)
  {
    ip = WiFi.localIP().toString();
    ssid = WiFi.SSID();
  }
  else
  {
    ip = WiFi.softAPIP().toString();
    ssid = receiverName;
  }

  return webPage(pageStatus, pageStatusTitle, {
    {"title", pageStatusTitle},
    {"ip", ip}, {"ssid", ssid},
    {"mac", String(getMACAddress())}, {"version", String(getVersion(true))},
    {"time", receiverTime}, {"band", bands[band].bandName},
    {"frequency", freq}, {"mode", bandModeDesc[mode]},
    {"rssi", String(snapshot.rssi)}, {"snr", String(snapshot.snr)}, {"battery", String(webBatteryVoltage())}
  }, {
    {"navigation", [](String &out) { webNavigation(out, "/"); }}
  });
}

static void webSetMemories(AsyncWebServerRequest *request)
{
  if(!webIsAuthenticated(request)) return request->requestAuthentication();

  // Validate a complete replacement before modifying any live slots.
  Memory *pending = static_cast<Memory *>(ps_calloc(getTotalMemories(), sizeof(Memory)));
  if(!pending) return request->send(503, "text/plain", "Not enough memory to save the slots.");
  const char *error = nullptr;
  int slot = 0;
  for(; slot<getTotalMemories() ; slot++)
  {
    String suffix(slot);
    const auto *name = request->getParam("name" + suffix, true);
    const auto *band = request->getParam("band" + suffix, true);
    const auto *freq = request->getParam("freq" + suffix, true);
    const auto *mode = request->getParam("mode" + suffix, true);
    if(!name || !band || !freq || !mode)
    {
      error = "Missing slot fields.";
      break;
    }

    Memory &mem = pending[slot];
    const String &label = name->value();
    if(label.length() >= sizeof(mem.name)) error = "Names must be at most 9 characters.";
    for(size_t i=0 ; !error && i<label.length() ; i++)
      if((uint8_t)label[i]<0x20 || (uint8_t)label[i]>0x7e)
        error = "Names must contain printable ASCII characters.";
    if(error) break;
    memcpy(mem.name, label.c_str(), label.length());

    const String &number = freq->value();
    if(!number.length() || number.length()>10) error = "Invalid frequency in Hz.";
    uint64_t hz = 0;
    for(size_t i=0 ; !error && i<number.length() ; i++)
    {
      if(number[i]<'0' || number[i]>'9') error = "Invalid frequency in Hz.";
      else hz = hz * 10 + number[i] - '0';
    }
    if(hz>UINT32_MAX) error = "Frequency is out of range.";
    if(error) break;
    mem.freq = hz;

    mem.mode = AM;
    if(mode->value().length() || mem.freq)
    {
      mem.mode = 0xff;
      for(int i=0 ; i<getTotalModes() ; i++)
        if(mode->value() == bandModeDesc[i]) mem.mode = i;
      if(mem.mode == 0xff)
      {
        error = "Unknown mode.";
        break;
      }
    }

    mem.band = 0xff;
    for(int i=0 ; i<getTotalBands() ; i++)
    {
      if(band->value() != bands[i].bandName) continue;
      // Resolve duplicate band names using the frequency and mode.
      if(mem.freq && !isMemoryInBand(&bands[i], &mem)) continue;
      mem.band = i;
      break;
    }
    if(mem.band == 0xff)
    {
      if(!mem.freq && !band->value().length()) mem.band = 0;
      else
      {
        error = "Frequency or mode does not match the band.";
        break;
      }
    }
  }

  if(error)
  {
    free(pending);
    return request->send(400, "text/html", webPage(pageMemoryError, pageMemoryTitle, {
      {"title", pageMemoryTitle},
      {"slot", String(slot + 1)}, {"error", error}
    }));
  }

  setMemories(pending);
  free(pending);
  prefsRequestSave(SAVE_MEMORIES, true);
  request->redirect("/memory");
}

static const String webMemoryPage()
{
  return webPage(pageMemory, pageMemoryTitle, {
    {"title", pageMemoryTitle}, {"toolbar", pageMemoryToolbar}
  }, {
    {"navigation", [](String &out) { webNavigation(out, "/memory"); }},
    {"rows", [](String &out) {
      for(int j=0 ; j<MEMORY_COUNT ; j++)
      {
        const Memory mem = getMemory(j);
        const char *band = mem.freq && mem.band<getTotalBands()? bands[mem.band].bandName : "";
        char slot[4];
        snprintf(slot, sizeof(slot), "%02d", j+1);
        pageAppend(out, pageMemoryRow, {
          {"index", String(j)}, {"slot", slot}, {"name", mem.name}, {"frequency", String(mem.freq)},
          {"up_disabled", j==0? "DISABLED" : ""},
          {"down_disabled", j==getTotalMemories()-1? "DISABLED" : ""}
        }, {
          {"bands", [&](String &out) {
            for(int i=0 ; i<getTotalBands() ; i++)
            {
              bool duplicate = false;
              for(int k=0 ; k<i ; k++)
                if(!strcmp(bands[k].bandName, bands[i].bandName)) duplicate = true;
              if(duplicate) continue;
              pageAppend(out, pageMemoryOption, {
                {"value", bands[i].bandName}, {"selected", !strcmp(band, bands[i].bandName)? "SELECTED" : ""}
              });
            }
          }},
          {"modes", [&](String &out) {
            for(int i=0 ; i<getTotalModes() ; i++)
              pageAppend(out, pageMemoryOption, {
                {"value", bandModeDesc[i]}, {"selected", mem.freq && mem.mode==i? "SELECTED" : ""}
              });
          }}
        });
      }
    }}
  });
}

static void webConfigOptions(String &out, const char *const *labels, int count, int selected)
{
  for(int index = 0; index < count; index++)
  {
    pageAppend(out, pageConfigThemeOption, {
      {"value", String(index)}, {"selected", index==selected? "SELECTED" : ""}, {"label", labels[index]}
    });
  }
}

const String webConfigPage()
{
  int layout, region, stereo, brightness, sleepTimer, sleepMode, offTimer;
  int usbMode, tcpMode, bleMode, rds, wifiPowerDbm, blePowerDbm;
  int utcOffset, themeIndex;
  bool clamp, classD, reverseScroll, halfStep, acceleration, zoom, autoCapacitor;
  {
    // A redirect may arrive before the main task has applied the saved values.
    std::lock_guard<std::mutex> lock(configSettings.mutex);
    utcOffset = configSettings.pending ? configSettings.utcOffset : utcOffsetIdx;
    themeIndex = configSettings.pending ? configSettings.themeIndex : themeIdx;
    reverseScroll = configSettings.pending ? configSettings.reverseScroll : scrollDirection < 0;
    zoom = configSettings.pending ? configSettings.zoom : zoomMenu;
    halfStep = configSettings.pending ? configSettings.halfStep : encoderHalfStep;
    acceleration = configSettings.pending ? configSettings.acceleration : encoderAcceleration;
    rds = configSettings.pending ? configSettings.rds : rdsModeIdx;
    layout = configSettings.pending ? configSettings.layout : uiLayoutIdx;
    region = configSettings.pending ? configSettings.region : FmRegionIdx;
    stereo = configSettings.pending ? configSettings.stereo : fmStereoIdx;
    brightness = configSettings.pending ? configSettings.brightness : currentBrt;
    sleepTimer = configSettings.pending ? configSettings.sleepTimer : currentSleep;
    sleepMode = configSettings.pending ? configSettings.sleepMode : sleepModeIdx;
    offTimer = configSettings.pending ? configSettings.offTimer : offTimerMinutes;
    usbMode = configSettings.pending ? configSettings.usbMode : usbModeIdx;
    tcpMode = configSettings.pending ? configSettings.tcpMode : tcpModeIdx;
    bleMode = configSettings.pending ? configSettings.bleMode : bleModeIdx;
    if(bleMode == BLE_UNPAIR_ALL) bleMode = BLE_OFF;
    wifiPowerDbm = configSettings.pending ? configSettings.wifiPowerDbm : ::wifiPowerDbm.load();
    blePowerDbm = configSettings.pending ? configSettings.blePowerDbm : ::blePowerDbm;
    classD = configSettings.pendingAmpClass >= 0 ? configSettings.pendingAmpClass == 1 : ampClassD.load();
    clamp = configSettings.pending ? configSettings.clamp : audioClamp;
    autoCapacitor = configSettings.pending ? configSettings.autoCapacitor : autoAntennaCapacitor;
  }
  String splashResolution = String(spr.width()) + "x" + String(spr.height());

  String savedName = prefsReceiverName();
  String nextName = savedName.isEmpty()? String(RECEIVER_NAME) : savedName;
  String nameNotice;
  if(nextName != receiverName)
  {
    nameNotice = "After restart, open " + receiverHostname(nextName) + ".local.";
    if(wifiModeIdx == NET_AP_ONLY || wifiModeIdx == NET_AP_CONNECT)
      nameNotice += " Wi-Fi access point: " + nextName + ".";
  }

  return webPage(pageConfig, pageConfigTitle, {
    {"title", pageConfigTitle}, {"receiver_name", savedName}, {"name_notice", nameNotice},
    {"default_name", RECEIVER_NAME}, {"name_max", String(RECEIVER_NAME_MAX)},
    {"battery_voltage", String(webBatteryVoltage(), 2)},
    {"brightness", String(brightness)}, {"sleep_timer", String(sleepTimer)},
    {"off_timer", String(offTimer)}, {"audio_clamp", clamp? "CHECKED" : ""},
    {"amp_disabled", ampClassFixedD? "DISABLED" : ""},
    {"amp_d", classD? "SELECTED" : ""},
    {"auto_ant_cap", autoCapacitor? "CHECKED" : ""},
    {"scroll", reverseScroll? "CHECKED" : ""},
    {"encoder_acceleration", acceleration? "CHECKED" : ""},
    {"half_step", halfStep? "CHECKED" : ""}, {"zoom", zoom? "CHECKED" : ""},
    {"resolution", splashResolution}
  }, {
    {"navigation", [](String &out) { webNavigation(out, "/config"); }},
    {"usb_options", [&](String &out) { webConfigOptions(out, usbModeDesc, getTotalUSBModes(), usbMode); }},
    {"tcp_options", [&](String &out) { webConfigOptions(out, tcpModeDesc, getTotalTCPModes(), tcpMode); }},
    {"wifi_power_options", [&](String &out) {
      for(size_t i = 0; i < wifiPowerCount; i++)
      {
        int8_t powerDbm = wifiPowerOptions[i];
        pageAppend(out, pageConfigThemeOption, {
          {"value", String(powerDbm)}, {"selected", wifiPowerDbm==powerDbm? "SELECTED" : ""},
          {"label", String(powerDbm) + " dBm"}
        });
      }
    }},
    {"ble_power_options", [&](String &out) {
      for(size_t i = 0; i < blePowerCount; i++)
      {
        int8_t powerDbm = blePowerOptions[i].dbm;
        pageAppend(out, pageConfigThemeOption, {
          {"value", String(powerDbm)}, {"selected", blePowerDbm==powerDbm? "SELECTED" : ""},
          {"label", String(powerDbm) + " dBm"}
        });
      }
    }},
    {"ble_options", [&](String &out) { webConfigOptions(out, bleModeDesc, getTotalBluetoothModes(), bleMode); }},
    {"layout_options", [&](String &out) { webConfigOptions(out, uiLayoutDesc, getTotalUILayouts(), layout); }},
    {"rds_options", [&](String &out) {
      for(int i=0 ; i<getTotalRDSModes(); i++)
        pageAppend(out, pageConfigThemeOption, {
          {"value", String(i)}, {"selected", rds==i? "SELECTED" : ""}, {"label", rdsMode[i].desc}
        });
    }},
    {"region_options", [&](String &out) {
      for(int i=0 ; i<getTotalFMRegions(); i++)
        pageAppend(out, pageConfigThemeOption, {
          {"value", String(i)}, {"selected", region==i? "SELECTED" : ""}, {"label", fmRegions[i].desc}
        });
    }},
    {"stereo_options", [&](String &out) { webConfigOptions(out, fmStereoDesc, getTotalFMStereoModes(), stereo); }},
    {"sleep_options", [&](String &out) { webConfigOptions(out, sleepModeDesc, getTotalSleepModes(), sleepMode); }},
    {"utc_options", [&](String &out) {
      for(int i=0 ; i<getTotalUTCOffsets(); i++)
        pageAppend(out, pageConfigUtcOption, {
          {"value", String(i)}, {"minutes", String(utcOffsets[i].offset * 15)},
          {"selected", utcOffset==i? "SELECTED" : ""}, {"label", utcOffsets[i].desc}
        });
    }},
    {"theme_options", [&](String &out) {
      for(int i=0 ; i<getTotalThemes(); i++)
        pageAppend(out, pageConfigThemeOption, {
          {"value", String(i)}, {"selected", themeIndex==i? "SELECTED" : ""}, {"label", theme[i].name}
        });
    }},
    {"splash", [](String &out) {
      if(LittleFS.exists(SPLASH_PATH)) pageAppend(out, pageSplash, {{"version", String(millis())}});
      else out += "Not installed";
    }}
  });
}

static const String webWiFiPage()
{
  prefs.begin("network", true, STORAGE_PARTITION);
  String ssid1 = prefs.getString("wifissid1", "");
  String pass1 = prefs.getString("wifipass1", "");
  String ssid2 = prefs.getString("wifissid2", "");
  String pass2 = prefs.getString("wifipass2", "");
  String ssid3 = prefs.getString("wifissid3", "");
  String pass3 = prefs.getString("wifipass3", "");
  bool scanHidden = prefs.getBool("wifiscanhidden", false);
  prefs.end();

  String username, password;
  {
    std::lock_guard<std::mutex> lock(loginCredentialsMutex);
    username = loginUsername;
    password = loginPassword;
  }

  return webPage(pageWiFi, pageWiFiTitle, {
    {"title", pageWiFiTitle},
    {"username", username}, {"password", password},
    {"ssid1", ssid1}, {"pass1", pass1}, {"ssid2", ssid2}, {"pass2", pass2},
    {"ssid3", ssid3}, {"pass3", pass3}, {"scan_hidden", scanHidden? "CHECKED" : ""}
  }, {
    {"navigation", [](String &out) { webNavigation(out, "/wifi"); }},
    {"wifi_options", [](String &out) {
      webConfigOptions(out, wifiModeDesc, getTotalWiFiModes(), wifiModeIdx);
    }}
  });
}

// Explicit request errors leave the active operation's status unchanged.
static void webUpdatePage(AsyncWebServerRequest *request, const OtaStatus &status, int code)
{
  const bool busy = status.phase == OTA_CHECK_QUEUED || status.phase == OTA_QUEUED ||
                    status.phase == OTA_CONNECTING || status.phase == OTA_WRITING;
  const bool complete = status.phase == OTA_COMPLETE || status.phase == OTA_REBOOT_PENDING;
  const bool available = status.phase == OTA_AVAILABLE;
  const char *refresh = complete? pageUpdateComplete : busy? pageUpdateBusy : "";
  const String page = webPage(pageUpdate, pageUpdateTitle, {
    {"title", pageUpdateTitle},
    {"message", status.message},
    {"action", available? "install" : "check"}, {"disabled", busy || complete? "DISABLED" : ""},
    {"button", available? "Update" : "Check for updates"}, {"refresh", refresh}
  }, {
    {"navigation", [](String &out) { webNavigation(out, "/update"); }}
  });
  if(!code) code = status.phase == OTA_FAILED? 400 : 200;
  AsyncWebServerResponse *response = request->beginResponse(code, "text/html", page);
  response->addHeader("Cache-Control", "no-store");
  response->addHeader("Connection", "close");
  request->send(response);
}

static PatchUpload *webPatchBegin(AsyncWebServerRequest *request)
{
  if(request->_tempObject) return static_cast<PatchUpload *>(request->_tempObject);
  PatchUpload *state = new(std::nothrow) PatchUpload();
  if(!state) return nullptr;
  request->_tempObject = state;
  request->onDisconnect([request, state]() {
    // Destroy the C++ upload context before the server frees _tempObject.
    request->_tempObject = nullptr;
    delete state;
  });
  if(!request->hasParam("slot", true) || !request->hasParam("action", true))
  {
    state->error = "Missing patch slot or action.";
    return state;
  }
  String slot = request->getParam("slot", true)->value();
  String action = request->getParam("action", true)->value();
  if(slot.length() != 1 || slot[0] < '0' || slot[0] > '3' ||
     action != "upload")
  {
    state->error = "Invalid patch slot or action.";
    return state;
  }
  uint8_t mode = PATCH_MODE_COUNT;
  if(request->hasParam("mode", true))
    for(uint8_t i = 0; i < PATCH_MODE_COUNT; i++)
      if(request->getParam("mode", true)->value() == patchModeNames[i]) mode = i;
  state->begin(slot[0] - '0', static_cast<PatchMode>(mode));
  return state;
}

static void webUploadPatch(AsyncWebServerRequest *request, const String &filename,
                           size_t index, uint8_t *data, size_t len, bool final)
{
  if(!webIsAuthenticated(request) || request->getResponse()) return;
  if(filename.isEmpty() && index == 0 && len == 0 && final) return;
  PatchUpload *state = webPatchBegin(request);
  if(!state) return request->send(503, "text/plain", "Not enough memory to process the patch set.");
  if(state->error) return;
  if(index == 0)
  {
    String extension = filename;
    extension.toLowerCase();
    if(!extension.endsWith(".bin"))
    {
      state->error = "Upload exactly one .bin patch file.";
      return;
    }
  }

  state->write(index, data, len, final);
}

static void webPatchesComplete(AsyncWebServerRequest *request)
{
  if(!webIsAuthenticated(request)) return request->requestAuthentication();
  if(request->getResponse()) return;
  if(request->hasParam("delete", true))
  {
    PatchUpload *state = static_cast<PatchUpload *>(request->_tempObject);
    if(state)
    {
      // Discard any uploaded file and release its reservation before deletion.
      state->error = "Upload discarded.";
      state->finish();
    }
    const char *error = nullptr;
    String slot = request->hasParam("slot", true)? request->getParam("slot", true)->value() : "";
    if(slot.length() != 1 || slot[0] < '1' || slot[0] > '3') error = "Invalid patch slot.";
    else patchesDelete(slot[0] - '0', error);
    if(error) return request->send(400, "text/plain", error);
    return request->redirect("/patches");
  }
  if(!request->_tempObject)
  {
    if(!request->hasParam("slot", true) || !request->hasParam("action", true))
      return request->send(400, "text/plain", "Missing patch slot or action.");
    String slot = request->getParam("slot", true)->value();
    String action = request->getParam("action", true)->value();
    const char *error = nullptr;
    if(slot.length() != 1 || slot[0] < '0' || slot[0] > '3') error = "Invalid patch slot.";
    else if(action == "select") patchesRequestSelection(slot[0] - '0', error);
    else error = "Upload one complete .bin patch.";
    if(error) return request->send(400, "text/plain", error);
    return request->redirect("/patches");
  }
  PatchUpload *state = static_cast<PatchUpload *>(request->_tempObject);
  state->finish();
  if(state->error)
    return request->send(400, "text/plain", state->error);
  request->redirect("/patches");
}

static void webPatchesPage(AsyncWebServerRequest *request)
{
  if(!webIsAuthenticated(request)) return request->requestAuthentication();
  bool busy;
  uint8_t selected;
  patchesSnapshot(selected, busy);
  const String page = webPage(pagePatches, pagePatchesTitle, {
    {"title", pagePatchesTitle}, {"busy", busy? pagePatchesBusy : ""},
    {"disabled", busy? "DISABLED" : ""}
  }, {
    {"navigation", [](String &out) { webNavigation(out, "/patches"); }},
    {"options", [&](String &out) {
      for(uint8_t slot = 0; slot <= PATCH_SET_COUNT; slot++)
      {
        if(slot && !patchesModes(slot)) continue;
        pageAppend(out, pagePatchOption, {
          {"value", String(slot)}, {"selected", slot == selected? "SELECTED" : ""}, {"label", patchSetNames[slot]}
        });
      }
    }},
    {"sets", [&](String &out) {
      for(uint8_t slot = 1; slot <= PATCH_SET_COUNT; slot++)
      {
        const char *disabled = busy || selected == slot? "DISABLED" : "";
        uint8_t modes = patchesModes(slot);
        String installed;
        for(uint8_t mode = 0; mode < PATCH_MODE_COUNT; mode++)
        {
          if(mode) installed += " · ";
          installed += patchModeNames[mode];
          installed += (modes & (1U << mode))? ": uploaded" : ": Default";
        }
        pageAppend(out, pagePatchSet, {
          {"slot", String(slot)}, {"name", patchSetNames[slot]}, {"installed", installed}, {"disabled", disabled}
        }, {
          {"options", [](String &out) {
            for(uint8_t mode = 0; mode < PATCH_MODE_COUNT; mode++)
              pageAppend(out, pagePatchOption, {
                {"value", patchModeNames[mode]}, {"selected", ""}, {"label", patchModeNames[mode]}
              });
          }},
          {"delete", [&](String &out) {
            if(modes) pageAppend(out, pagePatchDelete, {{"slot", String(slot)}, {"disabled", disabled}});
          }}
        });
      }
    }}
  });
  AsyncWebServerResponse *response = request->beginResponse(200, "text/html", page);
  response->addHeader("Cache-Control", "no-store");
  if(busy) response->addHeader("Refresh", "2; url=/patches");
  request->send(response);
}
