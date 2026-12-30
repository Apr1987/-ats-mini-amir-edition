#ifndef PAGE_COMMON_H
#define PAGE_COMMON_H

#include "PageTemplate.h"

// Lightweight shared design system. No external assets, scripts or web fonts:
// the ESP32 serves a self-contained, cache-friendly responsive interface.
static const char pageStart[] PROGMEM = R"HTML(<!DOCTYPE HTML>
<HTML lang="en">
<HEAD>
  <META CHARSET="UTF-8">
  <META NAME="viewport" CONTENT="width=device-width, initial-scale=1.0">
  <META NAME="color-scheme" CONTENT="dark">
  <TITLE>{{title}}</TITLE>
  <STYLE>
    :root {
      color-scheme: dark;
      --bg: #07111f;
      --surface: #0d1b2b;
      --surface-raised: #12243a;
      --surface-soft: #172c43;
      --line: #24405a;
      --text: #e7f1fb;
      --muted: #91a8bc;
      --accent: #38d6cf;
      --accent-strong: #00b8b0;
      --good: #71e0a1;
      --warn: #ffb86b;
      --danger: #ff7777;
      --radius: 12px;
      --content: 920px;
    }
    * { box-sizing: border-box; }
    html { min-height: 100%; background: var(--bg); }
    body {
      margin: 0; padding: 18px 14px 28px;
      color: var(--text); background:
        radial-gradient(ellipse at 50% -18%, rgba(32,112,137,.22), transparent 58%),
        var(--bg);
      font: 15px/1.55 system-ui, -apple-system, "Segoe UI", sans-serif;
      -webkit-text-size-adjust: 100%;
    }
    H1 {
      max-width: var(--content); margin: 8px auto 16px;
      color: var(--text); text-align: left; font-size: clamp(1.35rem, 4vw, 1.85rem);
      line-height: 1.2; letter-spacing: -.025em;
    }
    H1:before {
      content: ""; display: inline-block; width: 5px; height: 1.05em;
      margin: 0 10px 0 0; vertical-align: -.12em; border-radius: 4px;
      background: var(--accent);
    }
    P { max-width: var(--content); margin: 1em auto; color: var(--muted); }
    A { color: var(--accent); text-decoration: none; text-underline-offset: 3px; }
    A:hover, A:focus-visible { color: #a4fff7; text-decoration: underline; }
    A:focus-visible, BUTTON:focus-visible, INPUT:focus-visible, SELECT:focus-visible {
      outline: 2px solid var(--accent); outline-offset: 2px;
    }
    .APP-NAV {
      display: flex; flex-wrap: wrap; align-items: center; justify-content: center;
      gap: 7px; max-width: var(--content); margin: 0 auto 18px; padding: 9px;
      border: 1px solid var(--line); border-radius: var(--radius);
      background: rgba(13,27,43,.88);
    }
    .APP-NAV A, .APP-NAV .ACTIVE {
      display: inline-flex; align-items: center; justify-content: center;
      min-height: 35px; padding: 6px 11px; border-radius: 8px;
      color: var(--muted); font-size: .88rem; font-weight: 600;
    }
    .APP-NAV A:hover { color: var(--text); background: var(--surface-soft); text-decoration: none; }
    .APP-NAV .ACTIVE {
      color: #041a20; background: var(--accent); box-shadow: 0 2px 12px rgba(56,214,207,.14);
    }
    TABLE {
      width: 100%; max-width: var(--content); margin: 0 auto 18px;
      border: 1px solid var(--line); border-spacing: 0; border-collapse: separate;
      overflow: hidden; border-radius: var(--radius); background: var(--surface);
    }
    TH, TD { padding: .72em .85em; border-bottom: 1px solid rgba(36,64,90,.72); text-align: left; }
    TR:last-child > TH, TR:last-child > TD { border-bottom: 0; }
    TH { color: var(--accent); font-size: .82rem; font-weight: 700; letter-spacing: .035em; }
    TD { color: var(--text); overflow-wrap: anywhere; }
    TD.LABEL { width: 34%; color: var(--muted); text-align: left; font-size: .9rem; }
    .HEADING {
      padding: .8em 1em; color: var(--accent); background: var(--surface-raised);
      text-align: left; font-size: .82rem; letter-spacing: .055em; text-transform: uppercase;
    }
    TR:nth-child(even) TD { background: rgba(255,255,255,.018); }
    INPUT[type=text], INPUT[type=password], INPUT[type=number], SELECT {
      width: 100%; min-width: 0; min-height: 40px; padding: .55em .7em;
      border: 1px solid var(--line); border-radius: 8px;
      color: var(--text); background: #091625; font: inherit;
    }
    INPUT[type=checkbox] { width: 18px; height: 18px; accent-color: var(--accent-strong); vertical-align: middle; }
    INPUT[type=file] { max-width: 100%; color: var(--muted); }
    INPUT[type=submit], BUTTON {
      min-height: 40px; padding: .55em 1.1em; border: 1px solid var(--accent-strong);
      border-radius: 8px; color: #041a20; background: var(--accent);
      font: inherit; font-weight: 700; cursor: pointer;
    }
    INPUT[type=submit]:hover, BUTTON:hover { background: #80f3e8; }
    BUTTON:disabled { opacity: .4; cursor: not-allowed; }
    SMALL { color: var(--muted); line-height: 1.45; }\n    DETAILS { max-width: var(--content); margin: 12px auto; padding: 12px 14px; border: 1px solid var(--line); border-radius: 10px; background: var(--surface); }\n    SUMMARY { color: var(--accent); font-weight: 700; cursor: pointer; }\n    CODE { padding: .12em .35em; border-radius: 5px; color: #a4fff7; background: #102b3b; }\n    HR { max-width: var(--content); border: 0; border-top: 1px solid var(--line); }
    .CENTER { text-align: center; }
    .HEAP {
      max-width: var(--content); margin: 24px auto 0; padding: 12px;
      border-top: 1px solid var(--line); color: var(--muted);
      font-size: .75rem; text-align: center;
    }
    .STATUS-GRID {
      display: grid; grid-template-columns: repeat(auto-fit, minmax(145px, 1fr));
      gap: 10px; max-width: var(--content); margin: 0 auto 14px;
    }
    .STATUS-CARD {
      min-width: 0; padding: 13px 14px; border: 1px solid var(--line);
      border-radius: 10px; background: linear-gradient(145deg,var(--surface-raised),var(--surface));
    }
    .STATUS-CARD .K { display:block; color:var(--muted); font-size:.75rem; }
    .STATUS-CARD .V { display:block; margin-top:3px; color:var(--text); font-size:1.08rem; font-weight:700; overflow-wrap:anywhere; font-variant-numeric:tabular-nums; }
    @media (max-width: 600px) {
      body { padding: 12px 9px 22px; font-size: 14px; }
      .APP-NAV { justify-content: flex-start; gap: 4px; padding: 6px; }
      .APP-NAV A, .APP-NAV .ACTIVE { min-height: 34px; padding: 5px 8px; font-size: .82rem; }
      TH, TD { padding: .62em .55em; }
      TD.LABEL { width: 38%; }
      .STATUS-GRID { grid-template-columns: repeat(2,minmax(0,1fr)); gap: 7px; }
    }
    @media (prefers-reduced-motion: reduce) {
      *, *:before, *:after { scroll-behavior: auto !important; transition: none !important; animation: none !important; }
    }
  </STYLE>
</HEAD>
<BODY>
)HTML";

static const char pageEnd[] PROGMEM = R"HTML(
<FOOTER CLASS="HEAP">
  Internal heap: {{heap_used}} KiB used / {{heap_free}} KiB free &middot;
  PSRAM: {{psram_used}} KiB used / {{psram_free}} KiB free (at page render)
</FOOTER>
</BODY>
</HTML>
)HTML";

static void webNavigation(String &out, const char *activePage)
{
  static const struct { const char *name; const char *path; } pages[] =
  {
    {"Status", "/"}, {"Memory", "/memory"}, {"Antenna", "/antenna"},
    {"History", "/history"}, {"DX", "/dx"}, {"Learn", "/learn"},
    {"Config", "/config"}, {"Wi-Fi", "/wifi"}, {"Update", "/update"},
    {"Patches", "/patches"},
  };
  out += R"HTML(<NAV CLASS="APP-NAV" ARIA-LABEL="Main navigation">)HTML";
  for(size_t i = 0; i < sizeof(pages) / sizeof(pages[0]); i++)
  {
    if(!strcmp(activePage, pages[i].path))
      pageAppend(out, R"HTML(<SPAN CLASS="ACTIVE" aria-current="page">{{label}}</SPAN>)HTML",
                 {{"label", pages[i].name}});
    else
      pageAppend(out, R"HTML(<A HREF="{{path}}">{{label}}</A>)HTML",
                 {{"path", pages[i].path}, {"label", pages[i].name}});
  }
  out += "</NAV>";
}

#endif // PAGE_COMMON_H
