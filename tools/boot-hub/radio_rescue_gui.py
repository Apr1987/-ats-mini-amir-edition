from __future__ import annotations

import os
import subprocess
import sys
import threading
import tkinter as tk
import webbrowser
from pathlib import Path
from tkinter import filedialog, messagebox

import customtkinter as ctk

FROZEN = bool(getattr(sys, "frozen", False))
ROOT = Path(sys.executable).resolve().parent if FROZEN else Path(__file__).resolve().parent
BUNDLE_ROOT = Path(getattr(sys, "_MEIPASS", ROOT))
CORE = BUNDLE_ROOT / ("radio_rescue.exe" if FROZEN else "radio_rescue.py")
DRIVER_ROOT = ROOT / "drivers"
VENDOR_URLS = {
    "CP210": "https://www.silabs.com/software-and-tools/usb-to-uart-bridge-vcp-drivers",
    "CH340": "https://www.wch-ic.com/downloads/CH341SER_EXE.html",
    "FTDI": "https://ftdichip.com/drivers/vcp-drivers/",
}


class RadioRescueApp:
    def __init__(self, root: ctk.CTk) -> None:
        self.root = root
        self.root.title("AMIR RADIO RESCUE  |  Professional")
        self.root.geometry("1120x760")
        self.root.minsize(980, 680)
        self.root.configure(fg_color="#0b1020")
        self.port = tk.StringVar()
        self.status = tk.StringVar(value="آماده اتصال | رادیو را با کابل USB دیتا متصل کن.")
        self._busy = False
        self._build_ui()
        self.refresh_ports()
        self.scan_usb_devices()

    def _build_ui(self) -> None:
        ctk.set_appearance_mode("dark")
        ctk.set_default_color_theme("blue")
        shell = ctk.CTkFrame(self.root, fg_color="transparent")
        shell.pack(fill="both", expand=True, padx=22, pady=20)

        header = ctk.CTkFrame(shell, fg_color="#121b31", corner_radius=18)
        header.pack(fill="x", pady=(0, 16))
        brand = ctk.CTkFrame(header, fg_color="transparent")
        brand.pack(side="left", padx=22, pady=18)
        ctk.CTkLabel(brand, text="AMIR", font=("Segoe UI", 13, "bold"),
                     text_color="#42a5ff").pack(anchor="w")
        ctk.CTkLabel(brand, text="RADIO RESCUE", font=("Segoe UI", 27, "bold"),
                     text_color="#f2f6ff").pack(anchor="w")
        ctk.CTkLabel(brand, text="PROFESSIONAL EDITION  •  ATS MINI V4",
                     font=("Segoe UI", 10), text_color="#91a4c4").pack(anchor="w", pady=(3, 0))
        self.connection_badge = ctk.CTkLabel(header, text="●  DISCONNECTED",
                     font=("Segoe UI", 12, "bold"), text_color="#f0ad4e",
                     fg_color="#26334b", corner_radius=12, padx=16, pady=10)
        self.connection_badge.pack(side="right", padx=22, pady=26)

        toolbar = ctk.CTkFrame(shell, fg_color="#121b31", corner_radius=14)
        toolbar.pack(fill="x", pady=(0, 14))
        ctk.CTkLabel(toolbar, text="اتصال رادیو", font=("Segoe UI", 13, "bold"),
                     text_color="#dce8ff").pack(side="left", padx=(16, 8), pady=14)
        self.port_box = ctk.CTkComboBox(toolbar, variable=self.port, values=[],
                                        width=150, state="readonly")
        self.port_box.pack(side="left", padx=6, pady=10)
        ctk.CTkButton(toolbar, text="اسکن پورت‌ها", width=120,
                      command=self.refresh_ports).pack(side="left", padx=6)
        ctk.CTkButton(toolbar, text="عیب‌یابی فقط‌خواندنی", width=175,
                      fg_color="#1767b1", hover_color="#2485d8",
                      command=self.run_diagnostics).pack(side="left", padx=6)

        body = ctk.CTkFrame(shell, fg_color="transparent")
        body.pack(fill="both", expand=True)
        left = ctk.CTkFrame(body, fg_color="#121b31", corner_radius=16, width=270)
        left.pack(side="left", fill="y", padx=(0, 14))
        left.pack_propagate(False)
        ctk.CTkLabel(left, text="مرکز عملیات", font=("Segoe UI", 17, "bold"),
                     text_color="#f2f6ff").pack(anchor="w", padx=18, pady=(18, 12))
        self._action(left, "◈  پشتیبان‌گیری کامل 16 MiB", self.backup, "#1767b1")
        self._action(left, "✓  بررسی سلامت بکاپ", self.verify, "#1767b1")
        self._action(left, "▤  بررسی نقشه پارتیشن", self.inspect_partition_table, "#1767b1")
        self._action(left, "↻  بازیابی کامل Flash", self.restore, "#9a5720")
        self._action(left, "⬡  نصب BOOT HUB", self.install, "#39465e")
        self._action(left, "USB  بررسی درایورها", self.driver_page, "#39465e")
        ctk.CTkLabel(left, text="حفاظت از دستگاه فعال است", font=("Segoe UI", 10),
                     text_color="#67d6a3").pack(side="bottom", pady=18)

        right = ctk.CTkFrame(body, fg_color="#121b31", corner_radius=16)
        right.pack(side="left", fill="both", expand=True)
        info_header = ctk.CTkFrame(right, fg_color="transparent")
        info_header.pack(fill="x", padx=18, pady=(18, 8))
        ctk.CTkLabel(info_header, text="وضعیت و گزارش عملیات",
                     font=("Segoe UI", 17, "bold"), text_color="#f2f6ff",
                     anchor="e", justify="right").pack(side="right")
        ctk.CTkButton(info_header, text="کپی متن اطلاعات", width=132, height=30,
                      command=self.copy_log).pack(side="left")
        self.progress = ctk.CTkProgressBar(right, height=8, progress_color="#2495ff")
        self.progress.pack(fill="x", padx=18, pady=(0, 12))
        self.progress.set(0)
        self.log = ctk.CTkTextbox(right, corner_radius=10, fg_color="#080d19",
                                  text_color="#c9d8f2", font=("Cascadia Mono", 11),
                                  wrap="word")
        self.log.pack(fill="both", expand=True, padx=18, pady=(0, 14))
        # Align Persian log content to the right and keep it selectable/copyable.
        self.log._textbox.tag_configure("rtl", justify="right")
        self.log.insert("end", "AMIR RADIO RESCUE آماده است.\n", "rtl")
        self.log.insert("end", "ابتدا پورت رادیو را انتخاب و عیب‌یابی فقط‌خواندنی را اجرا کن.\n", "rtl")
        self.log.bind("<Button-3>", self.show_log_context_menu)
        self.log.configure(state="disabled")

        safety = ctk.CTkFrame(shell, fg_color="#2b1d1b", corner_radius=12)
        safety.pack(fill="x", pady=(14, 0))
        ctk.CTkLabel(safety,
            text="هشدار ایمنی: بازیابی کامل تمام 16 MiB حافظه را بازنویسی می‌کند. "
                 "نصب BOOT HUB تا تأیید نقشه پارتیشن و بسته بازیابی مسدود است.",
            font=("Segoe UI", 10), text_color="#ffc9a9",
            wraplength=950, justify="left").pack(anchor="w", padx=14, pady=11)
        ctk.CTkLabel(shell, textvariable=self.status, anchor="w",
                     text_color="#8ea4c8", font=("Segoe UI", 10),
                     justify="right").pack(fill="x", pady=(10, 0), anchor="e")

    def _action(self, parent, label, command, color):
        ctk.CTkButton(parent, text=label, command=command, height=44,
                      anchor="w", fg_color=color, hover_color="#287fca",
                      font=("Segoe UI", 12, "bold")).pack(fill="x", padx=14, pady=6)

    def append(self, text: str) -> None:
        self.log.configure(state="normal")
        self.log.insert("end", text.rstrip() + "\n", "rtl")
        self.log.see("end")
        self.log.configure(state="disabled")

    def copy_log(self) -> None:
        """Copy the complete information log to the Windows clipboard."""
        try:
            content = self.log.get("1.0", "end-1c")
            self.root.clipboard_clear()
            self.root.clipboard_append(content)
            self.root.update()
            self.status.set("متن کامل گزارش در حافظه موقت کپی شد.")
        except tk.TclError as exc:
            messagebox.showerror("خطای کپی", f"کپی متن انجام نشد: {exc}")

    def show_log_context_menu(self, event) -> None:
        menu = tk.Menu(self.root, tearoff=0)
        menu.add_command(label="کپی همه اطلاعات", command=self.copy_log)
        menu.add_command(label="انتخاب همه", command=lambda: self._select_all_log())
        menu.tk_popup(event.x_root, event.y_root)

    def _select_all_log(self) -> None:
        self.log.configure(state="normal")
        self.log.tag_add("sel", "1.0", "end-1c")
        self.log.configure(state="disabled")

    def refresh_ports(self) -> None:
        try:
            from serial.tools import list_ports
            ports = [p.device for p in list_ports.comports()]
        except Exception as exc:
            ports = []
            self.append(f"خطا در خواندن پورت‌ها: {exc}")
        self.port_box.configure(values=ports)
        if ports:
            self.port.set(ports[0])
            self.connection_badge.configure(text="●  SERIAL PORT FOUND", text_color="#67d6a3")
            self.status.set(f"{len(ports)} پورت سریال شناسایی شد.")
        else:
            self.port.set("")
            self.connection_badge.configure(text="●  DISCONNECTED", text_color="#f0ad4e")
            self.status.set("پورت سریال پیدا نشد. کابل، درایور و Device Manager را بررسی کن.")

    def scan_usb_devices(self) -> None:
        script = "Get-PnpDevice -PresentOnly | Where-Object { $_.InstanceId -match 'USB\\VID_' } | Select-Object -ExpandProperty FriendlyName"
        try:
            p = subprocess.run(["powershell", "-NoProfile", "-Command", script],
                               capture_output=True, text=True, timeout=12)
            names = p.stdout.strip()
            self.append("دستگاه‌های USB:" + ("\n" + names if names else " موردی گزارش نشد."))
        except Exception as exc:
            self.append(f"اسکن USB در دسترس نبود: {exc}")

    def selected_port(self):
        value = self.port.get().strip()
        if not value:
            messagebox.showwarning("پورت انتخاب نشده", "ابتدا پورت COM رادیو را انتخاب کن.")
            return None
        return value

    def execute(self, args: list[str], label: str) -> None:
        if self._busy:
            return
        self._busy = True
        self.progress.start()
        self.status.set(label + " در حال اجرا...")
        self.append("> " + " ".join(args))
        def worker():
            try:
                cmd = [str(CORE), *args] if FROZEN else [sys.executable, str(CORE), *args]
                result = subprocess.run(cmd, cwd=str(ROOT), text=True,
                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=1800)
                output, ok = result.stdout or "(بدون خروجی)", result.returncode == 0
            except Exception as exc:
                output, ok = str(exc), False
            self.root.after(0, lambda: self.finish(label, output, ok))
        threading.Thread(target=worker, daemon=True).start()

    def finish(self, label, output, ok):
        self.progress.stop()
        self.progress.set(1 if ok else 0)
        self.append(output)
        self.status.set(label + (" با موفقیت پایان یافت." if ok else " ناموفق بود. گزارش را بررسی کن."))
        self._busy = False
        if ok:
            self.root.after(1800, lambda: self.progress.set(0))
        else:
            messagebox.showerror("خطا", output[-1800:])

    def run_diagnostics(self):
        port = self.selected_port()
        if port: self.execute(["--port", port, "diagnose"], "عیب‌یابی")

    def backup(self):
        port = self.selected_port()
        if not port: return
        path = filedialog.asksaveasfilename(defaultextension=".bin",
            initialfile="ats-mini-v4-full-backup.bin",
            filetypes=[("Flash image", "*.bin")])
        if path: self.execute(["--port", port, "backup", "--output", path], "پشتیبان‌گیری")

    def verify(self):
        path = filedialog.askopenfilename(filetypes=[("Flash image", "*.bin")])
        if path: self.execute(["verify", "--image", path], "بررسی بکاپ")

    def inspect_partition_table(self):
        path = filedialog.askopenfilename(filetypes=[("Flash image", "*.bin")])
        if path:
            self.execute(["inspect", "--image", path], "بررسی نقشه پارتیشن")

    def restore(self):
        port = self.selected_port()
        if not port: return
        path = filedialog.askopenfilename(filetypes=[("Flash image", "*.bin")])
        if not path: return
        if messagebox.askyesno("بازیابی مخرب",
            "تمام حافظه Flash شانزده مگابایتی بازنویسی می‌شود و اطلاعات فعلی دستگاه از بین می‌رود.\n"
            "فقط بکاپ تأییدشده همین رادیو را انتخاب کن. برنامه شناسه MAC و ظرفیت Flash را بررسی می‌کند.\n"
            "در تمام مدت بازیابی، کابل USB و تغذیه رادیو را جدا نکن. ادامه می‌دهی؟",
            icon="warning"):
            self.execute(["--port", port, "restore", "--image", path,
                          "--confirm-full-flash-restore"], "بازیابی Flash")

    def install(self):
        messagebox.showwarning("فعلاً غیرفعال",
            "نصب BOOT HUB تا آماده‌شدن نقشه پارتیشن تأییدشده و بسته بازیابی امن غیرفعال است.")

    def driver_page(self):
        win = ctk.CTkToplevel(self.root)
        win.title("USB Driver Center")
        win.geometry("650x440")
        win.configure(fg_color="#0b1020")
        ctk.CTkLabel(win, text="USB DRIVER CENTER", font=("Segoe UI", 21, "bold"),
                     text_color="#f2f6ff").pack(anchor="w", padx=22, pady=(22, 6))
        ctk.CTkLabel(win, text="درایورهای رایج مبدل USB به سریال",
                     text_color="#9eb2d2").pack(anchor="w", padx=22, pady=(0, 12))
        self._driver_button(win, "Silicon Labs CP210x", VENDOR_URLS["CP210"])
        self._driver_button(win, "WCH CH340 / CH341", VENDOR_URLS["CH340"])
        self._driver_button(win, "FTDI VCP", VENDOR_URLS["FTDI"])
        ctk.CTkLabel(win,
            text="نصب خودکار فقط برای بسته‌های رسمیِ امضاشده‌ای فعال می‌شود که در پوشه drivers همراه برنامه قرار گرفته باشند. "
                 "در این بیلد هنوز فایل نصبیِ تأییدشده‌ای در بسته تعبیه نشده؛ بنابراین چیزی بی‌اجازه یا از منبع نامطمئن نصب نمی‌شود.",
            wraplength=590, justify="right", anchor="e",
            text_color="#ffc9a9").pack(padx=22, pady=18, anchor="e")
        ctk.CTkButton(win, text="بازخوانی پورت‌های COM",
                      command=self.refresh_ports).pack(anchor="w", padx=22, pady=8)

    def _driver_button(self, parent, label, url):
        ctk.CTkButton(parent, text="دریافت رسمی  |  " + label,
                      command=lambda: webbrowser.open(url),
                      fg_color="#1767b1", hover_color="#2485d8",
                      height=38).pack(fill="x", padx=22, pady=5)


if __name__ == "__main__":
    app = ctk.CTk()
    RadioRescueApp(app)
    app.mainloop()
