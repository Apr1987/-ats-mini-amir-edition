#include "PersianText.h"
#include <stdint.h>
#include <string.h>
namespace {
struct Form { uint32_t cp; uint16_t iso, fin, ini, med; bool prev, next; };
static const Form f[] = {
{0x0621,0xFE80,0,0,0,false,false},{0x0622,0xFE81,0xFE82,0,0,true,false},
{0x0623,0xFE83,0xFE84,0,0,true,false},{0x0624,0xFE85,0xFE86,0,0,true,false},
{0x0625,0xFE87,0xFE88,0,0,true,false},{0x0626,0xFE89,0xFE8A,0xFE8B,0xFE8C,true,true},
{0x0627,0xFE8D,0xFE8E,0,0,true,false},{0x0628,0xFE8F,0xFE90,0xFE91,0xFE92,true,true},
{0x0629,0xFE93,0xFE94,0,0,true,false},{0x062A,0xFE95,0xFE96,0xFE97,0xFE98,true,true},
{0x062B,0xFE99,0xFE9A,0xFE9B,0xFE9C,true,true},{0x062C,0xFE9D,0xFE9E,0xFE9F,0xFEA0,true,true},
{0x062D,0xFEA1,0xFEA2,0xFEA3,0xFEA4,true,true},{0x062E,0xFEA5,0xFEA6,0xFEA7,0xFEA8,true,true},
{0x062F,0xFEA9,0xFEAA,0,0,true,false},{0x0630,0xFEAB,0xFEAC,0,0,true,false},
{0x0631,0xFEAD,0xFEAE,0,0,true,false},{0x0632,0xFEAF,0xFEB0,0,0,true,false},
{0x0633,0xFEB1,0xFEB2,0xFEB3,0xFEB4,true,true},{0x0634,0xFEB5,0xFEB6,0xFEB7,0xFEB8,true,true},
{0x0635,0xFEB9,0xFEBA,0xFEBB,0xFEBC,true,true},{0x0636,0xFEBD,0xFEBE,0xFEBF,0xFEC0,true,true},
{0x0637,0xFEC1,0xFEC2,0xFEC3,0xFEC4,true,true},{0x0638,0xFEC5,0xFEC6,0xFEC7,0xFEC8,true,true},
{0x0639,0xFEC9,0xFECA,0xFECB,0xFECC,true,true},{0x063A,0xFECD,0xFECE,0xFECF,0xFED0,true,true},
{0x0641,0xFED1,0xFED2,0xFED3,0xFED4,true,true},{0x0642,0xFED5,0xFED6,0xFED7,0xFED8,true,true},
{0x0643,0xFED9,0xFEDA,0xFEDB,0xFEDC,true,true},{0x0644,0xFEDD,0xFEDE,0xFEDF,0xFEE0,true,true},
{0x0645,0xFEE1,0xFEE2,0xFEE3,0xFEE4,true,true},{0x0646,0xFEE5,0xFEE6,0xFEE7,0xFEE8,true,true},
{0x0647,0xFEE9,0xFEEA,0xFEEB,0xFEEC,true,true},{0x0648,0xFEED,0xFEEE,0,0,true,false},
{0x0649,0xFEEF,0xFEF0,0,0,true,false},{0x064A,0xFEF1,0xFEF2,0xFEF3,0xFEF4,true,true},
{0x067E,0xFB56,0xFB57,0xFB58,0xFB59,true,true},{0x0686,0xFB7A,0xFB7B,0xFB7C,0xFB7D,true,true},
{0x0698,0xFB8A,0xFB8B,0,0,true,false},{0x06A9,0xFB8E,0xFB8F,0xFB90,0xFB91,true,true},
{0x06AF,0xFB92,0xFB93,0xFB94,0xFB95,true,true},{0x06C0,0xFBA4,0xFBA5,0,0,true,false},
#if defined(AMIR_PERSIAN_TEXT_BOOT_HUB_GLYPHS)
{0x06CC,0xFBFC,0xFBFD,0xFBFE,0xFBFF,true,true}
#else
{0x06CC,0xFEF1,0xFEF2,0xFEF3,0xFEF4,true,true}
#endif
};
static const Form *find(uint32_t c){for(size_t i=0;i<sizeof(f)/sizeof(f[0]);++i)if(f[i].cp==c)return &f[i];return nullptr;}
static bool mark(uint32_t c){return (c>=0x064B&&c<=0x065F)||c==0x0670;}
static bool readcp(const char *s, size_t n, size_t &p, uint32_t &c)
{
  if(p >= n) return false;
  const uint8_t a = (uint8_t)s[p++];
  if(a < 128) { c = a; return true; }

  unsigned k;
  if(a >= 0xC2 && a <= 0xDF) { c = a & 31; k = 1; }
  else if(a >= 0xE0 && a <= 0xEF) { c = a & 15; k = 2; }
  else if(a >= 0xF0 && a <= 0xF4) { c = a & 7; k = 3; }
  else return false;

  if(p + k > n) return false;
  for(unsigned i = 0; i < k; ++i)
  {
    const uint8_t b = (uint8_t)s[p++];
    if((b & 0xC0) != 0x80) return false;
    c = (c << 6) | (b & 63);
  }
  return !((k == 2 && c < 0x800) || (k == 3 && c < 0x10000) ||
           (c >= 0xD800 && c <= 0xDFFF) || c > 0x10FFFF);
}
static size_t writecp(uint32_t c,char*out){
 if(c<0x80){out[0]=c;return 1;} if(c<0x800){out[0]=0xC0|(c>>6);out[1]=0x80|(c&63);return 2;}
 if(c<0x10000){out[0]=0xE0|(c>>12);out[1]=0x80|((c>>6)&63);out[2]=0x80|(c&63);return 3;}
 out[0]=0xF0|(c>>18);out[1]=0x80|((c>>12)&63);out[2]=0x80|((c>>6)&63);out[3]=0x80|(c&63);return 4;
}
}
#if defined(AMIR_PERSIAN_TEXT_LOW_STACK)
// Keep the legacy buffered path only for overlapping input/output buffers.
// Normal renderer calls use distinct buffers and take the streaming path below.
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static bool shapeBuffered(const char *in, char *out, size_t cap, size_t len)
{
  uint32_t cp[256];
  size_t n = 0, p = 0;
  while (p < len) {
    if (n == 256 || !readcp(in, len, p, cp[n])) {
      out[0] = 0;
      return false;
    }
    ++n;
  }

  size_t used = 0;
  for (size_t i = 0; i < n; ++i) {
    uint32_t v = cp[i];
    const uint32_t original = v;
    const Form *cur = find(original);
    if (cur) {
      size_t a = i;
      while (a && mark(cp[a - 1])) --a;
      const Form *pr = a ? find(cp[a - 1]) : nullptr;
      size_t b = i + 1;
      while (b < n && mark(cp[b])) ++b;
      const Form *nx = b < n ? find(cp[b]) : nullptr;
      const bool jp = pr && pr->next && cur->prev;
      const bool jn = nx && cur->next && nx->prev;
      if (jp && jn && cur->med) v = cur->med;
      else if (jp && cur->fin) v = cur->fin;
      else if (jn && cur->ini) v = cur->ini;
      else v = cur->iso;
    }
    char tmp[4];
    const size_t z = writecp(v, tmp);
    if (z >= cap - used) {
      out[0] = 0;
      return false;
    }
    memcpy(out + used, tmp, z);
    used += z;
  }
  out[used] = 0;
  return true;
}

bool PersianText::shape(const char *in, char *out, size_t cap)
{
  if (!in || !out || !cap) return false;
  const size_t len = strlen(in);

  // Preserve the previous in-place/overlap behavior without charging the
  // normal non-overlapping renderer path for a 256-code-point stack buffer.
  const uintptr_t in_begin = reinterpret_cast<uintptr_t>(in);
  const uintptr_t out_begin = reinterpret_cast<uintptr_t>(out);
  const size_t in_size = len + 1;
  const bool overlaps = out_begin <= in_begin
      ? (in_begin - out_begin) < cap
      : (out_begin - in_begin) < in_size;
  if (overlaps) return shapeBuffered(in, out, cap, len);
  out[0] = 0;

  // Validate and enforce the historical 256-code-point limit before writing.
  size_t p = 0, count = 0;
  while (p < len) {
    uint32_t cp = 0;
    if (count == 256 || !readcp(in, len, p, cp)) return false;
    ++count;
  }

  p = 0;
  size_t used = 0;
  uint32_t previous = 0;
  bool have_previous = false;
  while (p < len) {
    uint32_t v = 0;
    if (!readcp(in, len, p, v)) {
      out[0] = 0;
      return false;
    }

    const uint32_t original = v;
    const Form *cur = find(original);
    if (cur) {
      // Look ahead over combining marks to the next base code point.
      size_t look = p;
      uint32_t next = 0;
      bool have_next = false;
      while (look < len) {
        if (!readcp(in, len, look, next)) {
          out[0] = 0;
          return false;
        }
        if (!mark(next)) {
          have_next = true;
          break;
        }
      }

      const Form *pr = have_previous ? find(previous) : nullptr;
      const Form *nx = have_next ? find(next) : nullptr;
      const bool jp = pr && pr->next && cur->prev;
      const bool jn = nx && cur->next && nx->prev;
      if (jp && jn && cur->med) v = cur->med;
      else if (jp && cur->fin) v = cur->fin;
      else if (jn && cur->ini) v = cur->ini;
      else v = cur->iso;
    }

    char tmp[4];
    const size_t z = writecp(v, tmp);
    if (z >= cap - used) {
      out[0] = 0;
      return false;
    }
    memcpy(out + used, tmp, z);
    used += z;

    if (!mark(original)) {
      previous = original;
      have_previous = true;
    }
  }
  out[used] = 0;
  return true;
}


#else
bool PersianText::shape(const char *in, char *out, size_t cap)
{
 if(!in || !out || !cap) return false;
 out[0] = 0;
 uint32_t cp[256];
 size_t n = 0, p = 0, len = strlen(in);
 while(p<len){if(n==256||!readcp(in,len,p,cp[n]))return false;++n;}
 size_t used=0;
 for(size_t i=0;i<n;++i){uint32_t v=cp[i];const Form*cur=find(v);if(cur){
 size_t a=i;while(a&&mark(cp[a-1]))--a;const Form*pr=a?find(cp[a-1]):nullptr;
 size_t b=i+1;while(b<n&&mark(cp[b]))++b;const Form*nx=b<n?find(cp[b]):nullptr;
 bool jp=pr&&pr->next&&cur->prev, jn=nx&&cur->next&&nx->prev;
 if(jp&&jn&&cur->med)v=cur->med;else if(jp&&cur->fin)v=cur->fin;else if(jn&&cur->ini)v=cur->ini;else v=cur->iso;
 }
 char tmp[4];size_t z=writecp(v,tmp);if(z>=cap-used){out[0]=0;return false;}memcpy(out+used,tmp,z);used+=z;
 }out[used]=0;return true;
}


#endif

static bool rtl(uint32_t c)
{
  if(c == 0x060C || c == 0x061B || c == 0x061F) return false;
  return (c >= 0x0600 && c <= 0x08FF) ||
         (c >= 0xFB50 && c <= 0xFDFF) ||
         (c >= 0xFE70 && c <= 0xFEFF);
}
static bool ltr(uint32_t c)
{
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
         (c >= '0' && c <= '9') || (c >= 0x00C0 && c <= 0x02AF) ||
         (c >= 0x0660 && c <= 0x0669) || (c >= 0x06F0 && c <= 0x06F9);
}
bool PersianText::visualOrder(const char*in,char*out,size_t cap)
{
  if(!in||!out||!cap)return false;
  out[0]=0;
  uint32_t cp[256];
#if defined(AMIR_PERSIAN_TEXT_LOW_STACK)
  // Two packed bitmaps replace the 256-byte direction array. The strong bit
  // distinguishes unresolved neutrals; the RTL bit stores the resolved run.
  uint8_t strong_bits[32]{};
  uint8_t rtl_bits[32]{};
#else
  int8_t dir[256];
#endif
  size_t n=0,p=0,len=strlen(in);
  while(p<len){
    if(n==256||!readcp(in,len,p,cp[n]))return false;
#if defined(AMIR_PERSIAN_TEXT_LOW_STACK)
    const bool is_ltr=ltr(cp[n]);
    const bool is_rtl=!is_ltr&&rtl(cp[n]);
    if(is_rtl||is_ltr)strong_bits[n>>3]|=static_cast<uint8_t>(1U<<(n&7));
    if(is_rtl)rtl_bits[n>>3]|=static_cast<uint8_t>(1U<<(n&7));
#else
    dir[n]=ltr(cp[n])?-1:(rtl(cp[n])?1:0);
#endif
    ++n;
  }
#if defined(AMIR_PERSIAN_TEXT_LOW_STACK)
  // Resolve neutrals in input order. Earlier neutrals are already marked
  // strong, while later neutrals remain unresolved, matching the original
  // directional inheritance rule without a byte per code point.
  for(size_t i=0;i<n;++i){
    const uint8_t mask=static_cast<uint8_t>(1U<<(i&7));
    if((strong_bits[i>>3]&mask)==0){
      int8_t before=0,after=0;
      for(size_t j=i;j>0;){
        --j;const uint8_t m=static_cast<uint8_t>(1U<<(j&7));
        if(strong_bits[j>>3]&m){before=(rtl_bits[j>>3]&m)?1:-1;break;}
      }
      for(size_t j=i+1;j<n;++j){
        const uint8_t m=static_cast<uint8_t>(1U<<(j&7));
        if(strong_bits[j>>3]&m){after=(rtl_bits[j>>3]&m)?1:-1;break;}
      }
      const int8_t resolved=before?before:(after?after:-1);
      strong_bits[i>>3]|=mask;
      if(resolved==1)rtl_bits[i>>3]|=mask;
    }
  }
#else
  // Resolve neutral punctuation/spacing toward the preceding strong run,
  // falling forward when the paragraph begins with a neutral.
  for(size_t i=0;i<n;++i)if(dir[i]==0){
    int8_t before=0,after=0;
    for(size_t j=i;j>0;){--j;if(dir[j]){before=dir[j];break;}}
    for(size_t j=i+1;j<n;++j)if(dir[j]){after=dir[j];break;}
    dir[i]=before?before:(after?after:-1);
  }
#endif
#if defined(AMIR_PERSIAN_TEXT_LOW_STACK)
  // Walk directional runs backward instead of storing start/end arrays.
  // This keeps the renderer's main-task stack use bounded on the ESP32-S3.
  size_t used=0;
  size_t end=n;
  while(end>0){
    size_t start=end-1;
    const bool run_is_rtl=(rtl_bits[start>>3]&(1U<<(start&7)))!=0;
    while(start>0){
      const size_t previous=start-1;
      const bool previous_is_rtl=(rtl_bits[previous>>3]&(1U<<(previous&7)))!=0;
      if(previous_is_rtl!=run_is_rtl)break;
      --start;
    }
    if(run_is_rtl){
      // Reverse grapheme-like clusters, not individual code points. Arabic
      // combining marks must remain after the base letter they decorate.
      size_t cluster_end=end;
      while(cluster_end>start){
        size_t cluster_start=cluster_end-1;
        while(cluster_start>start && mark(cp[cluster_start])) --cluster_start;
        for(size_t i=cluster_start;i<cluster_end;++i){
          char tmp[4];size_t z=writecp(cp[i],tmp);
          if(z>=cap-used){out[0]=0;return false;}
          memcpy(out+used,tmp,z);used+=z;
        }
        cluster_end=cluster_start;
      }
    }else{
      for(size_t i=start;i<end;++i){
        char tmp[4];size_t z=writecp(cp[i],tmp);
        if(z>=cap-used){out[0]=0;return false;}
        memcpy(out+used,tmp,z);used+=z;
      }
    }
    end=start;
  }
  out[used]=0;
  return true;
#else
  size_t starts[256],ends[256],runs=0;
  for(size_t i=0;i<n;){
    size_t j=i+1;while(j<n&&dir[j]==dir[i])++j;
    starts[runs]=i;ends[runs]=j;++runs;i=j;
  }
  size_t used=0;
  for(size_t r=runs;r>0;--r){
    size_t a=starts[r-1],b=ends[r-1];
    if(dir[a]==1){
      // Reverse grapheme-like clusters, not individual code points. Arabic
      // combining marks must remain after the base letter they decorate.
      size_t end=b;
      while(end>a){
        size_t start=end-1;
        while(start>a && mark(cp[start])) --start;
        for(size_t i=start;i<end;++i){
          char tmp[4];size_t z=writecp(cp[i],tmp);
          if(z>=cap-used){out[0]=0;return false;}
          memcpy(out+used,tmp,z);used+=z;
        }
        end=start;
      }
    }else{
      for(size_t i=a;i<b;++i){char tmp[4];size_t z=writecp(cp[i],tmp);if(z>=cap-used){out[0]=0;return false;}memcpy(out+used,tmp,z);used+=z;}
    }
  }
  out[used]=0;
  return true;
#endif
}
