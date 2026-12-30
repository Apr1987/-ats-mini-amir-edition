from __future__ import annotations

import json
import queue
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, ttk
from pathlib import Path

try:
    from serial.tools import list_ports
except ImportError:
    list_ports = None

from usb_backup_client import _serial, download_backup, upload_backup, validate_backup_file


class BackupHubApp:
    def __init__(self, root: tk.Tk) -> None:
        self.root = root
        root.title("AMIR BOOT HUB | USB Project Backup")
        root.geometry("720x520")
        root.minsize(620, 460)
        self.events: queue.Queue[tuple[str, object]] = queue.Queue()
        self.busy = False
        self.port = tk.StringVar()
        self.project_id = tk.StringVar(value="radio")
        self.timeout = tk.StringVar(value="30")
        self.status = tk.StringVar(value="آماده اتصال")
        self._build()
        self.refresh_ports()
        self.root.after(120, self._poll_events)

    def _build(self) -> None:
        style = ttk.Style()
        try:
            style.theme_use("clam")
        except tk.TclError:
            pass
        outer = ttk.Frame(self.root, padding=18)
        outer.pack(fill="both", expand=True)
        ttk.Label(outer, text="AMIR BOOT HUB", font=("Segoe UI", 19, "bold")).pack(anchor="w")
        ttk.Label(outer, text="پشتیبان‌گیری و بازیابی تصویر پروژه از طریق USB Serial/JTAG",
                  font=("Segoe UI", 10)).pack(anchor="w", pady=(0, 14))

        connection = ttk.LabelFrame(outer, text="اتصال دستگاه", padding=12)
        connection.pack(fill="x")
        row = ttk.Frame(connection)
        row.pack(fill="x")
        ttk.Label(row, text="درگاه COM:").pack(side="left")
        self.ports = ttk.Combobox(row, textvariable=self.port, state="readonly", width=22)
        self.ports.pack(side="left", padx=8)
        ttk.Button(row, text="بازخوانی", command=self.refresh_ports).pack(side="left")
        ttk.Button(row, text="اطلاعات اتصال", command=self.show_connection_info).pack(side="left", padx=8)
        ttk.Label(row, text="مهلت هر فریم (ثانیه):").pack(side="left", padx=(18, 4))
        ttk.Entry(row, textvariable=self.timeout, width=6).pack(side="left")

        backup = ttk.LabelFrame(outer, text="پشتیبان‌گیری پروژه نصب‌شده", padding=12)
        backup.pack(fill="x", pady=(12, 0))
        row = ttk.Frame(backup)
        row.pack(fill="x")
        ttk.Label(row, text="شناسه پروژه:").pack(side="left")
        ttk.Entry(row, textvariable=self.project_id, width=24).pack(side="left", padx=8)
        ttk.Button(backup, text="انتخاب محل ذخیره و دریافت بکاپ",
                   command=self.backup).pack(anchor="w", pady=(10, 0))

        restore = ttk.LabelFrame(outer, text="بازیابی پروژه", padding=12)
        restore.pack(fill="x", pady=(12, 0))
        ttk.Label(restore,
                  text=("فایل AMIRBKP1 ابتدا از نظر ساختار و SHA-256 بررسی می‌شود؛ سپس خود دستگاه "
                        "باید همان نسخه را با کاتالوگ امضاشده فعلی تطبیق دهد. بازیابی، نصب پروژه را تغییر می‌دهد."),
                  justify="left", wraplength=650).pack(anchor="w")
        ttk.Button(restore, text="انتخاب فایل و بازیابی پروژه",
                   command=self.restore).pack(anchor="w", pady=(10, 0))

        progress_frame = ttk.Frame(outer)
        progress_frame.pack(fill="x", pady=(18, 4))
        self.progress = ttk.Progressbar(progress_frame, mode="indeterminate")
        self.progress.pack(fill="x")
        ttk.Label(outer, textvariable=self.status, wraplength=660).pack(anchor="w", pady=5)
        ttk.Label(outer,
                  text="محدودیت: فقط تصویر پروژه، نه بکاپ کامل Flash. بازیابی فیزیکی و قطع‌وبرق هنوز روی سخت‌افزار تأیید نشده است.",
                  foreground="#9a4b16", wraplength=670).pack(anchor="w", pady=(12, 0))

    def refresh_ports(self) -> None:
        if list_ports is None:
            messagebox.showerror("نیازمندی", "pyserial نصب نیست. دستور زیر را اجرا کن:\npython -m pip install pyserial")
            return
        found = [item.device for item in list_ports.comports()]
        self.ports["values"] = found
        if self.port.get() not in found:
            self.port.set(found[0] if found else "")
        if not found:
            self.status.set("هیچ درگاه سریالی پیدا نشد. کابل داده و درایور را بررسی کن.")

    def show_connection_info(self) -> None:
        selected = self.port.get().strip()
        if not selected:
            messagebox.showwarning("اطلاعات اتصال", "ابتدا یک درگاه COM انتخاب کن.")
            return
        if list_ports is None:
            messagebox.showerror("اطلاعات اتصال", "اطلاعات پورت در دسترس نیست؛ pyserial در بسته اجرا بارگذاری نشده است.")
            return
        item = next((p for p in list_ports.comports() if p.device == selected), None)
        if item is None:
            messagebox.showwarning("اطلاعات اتصال", "این پورت دیگر در فهرست ویندوز دیده نمی‌شود. فهرست را بازخوانی کن.")
            return
        def display(value) -> str:
            return str(value) if value not in (None, "") else "گزارش نشده"
        vid = "گزارش نشده" if item.vid is None else "0x%04X" % item.vid
        pid = "گزارش نشده" if item.pid is None else "0x%04X" % item.pid
        details = "\n".join([
            "درگاه: " + display(item.device),
            "توضیحات ویندوز: " + display(item.description),
            "شناسه سخت‌افزاری: " + display(item.hwid),
            "VID: " + vid,
            "PID: " + pid,
            "شماره سریال: " + display(item.serial_number),
            "سازنده: " + display(item.manufacturer),
            "محصول: " + display(item.product),
            "موقعیت: " + display(item.location),
            "",
            "این اطلاعات فقط از فهرست پورت‌های ویندوز خوانده شده است. هیچ داده‌ای به دستگاه ارسال نشده و این نتیجه، اجرای AMIR BOOT HUB یا فعال بودن پروتکل Backup را تأیید نمی‌کند.",
        ])
        messagebox.showinfo("اطلاعات اتصال USB", details)

    def _start(self, operation: str, path: Path, project: str = "") -> None:
        if self.busy:
            return
        selected = self.port.get().strip()
        if not selected:
            messagebox.showwarning("درگاه USB", "ابتدا درگاه COM دستگاه را انتخاب کن.")
            return
        try:
            timeout = float(self.timeout.get())
            if timeout <= 0 or timeout > 600:
                raise ValueError
        except ValueError:
            messagebox.showwarning("مهلت نامعتبر", "مهلت باید عددی بین 0 تا 600 ثانیه باشد.")
            return
        self.busy = True
        self.progress.start(10)
        self.status.set("در حال انتقال... کابل USB و تغذیه را جدا نکن.")
        self._set_buttons(False)

        def work() -> None:
            try:
                with _serial(selected, 115200, timeout) as serial_port:
                    if operation == "backup":
                        count = download_backup(serial_port, project, path)
                        result = f"پشتیبان‌گیری کامل شد: {count:,} بایت\n{path}"
                    else:
                        count = upload_backup(serial_port, path)
                        result = (f"دستگاه بازیابی را تأیید کرد: {count:,} بایت. "
                                  "نصب تراکنشی و تطبیق کاتالوگ امضاشده موفق گزارش شد.")
                self.events.put(("ok", result))
            except Exception as exc:
                self.events.put(("error", f"{type(exc).__name__}: {exc}"))

        threading.Thread(target=work, daemon=True).start()

    def backup(self) -> None:
        project = self.project_id.get().strip()
        if not project:
            messagebox.showwarning("شناسه پروژه", "شناسه پروژه را وارد کن.")
            return
        path = filedialog.asksaveasfilename(
            title="ذخیره بکاپ پروژه", defaultextension=".amirbkp",
            initialfile=f"{project}.amirbkp",
            filetypes=[("AMIR BOOT HUB backup", "*.amirbkp"), ("All files", "*.*")]
        )
        if path:
            self._start("backup", Path(path), project)

    def restore(self) -> None:
        path = filedialog.askopenfilename(
            title="انتخاب بکاپ پروژه",
            filetypes=[("AMIR BOOT HUB backup", "*.amirbkp"), ("All files", "*.*")]
        )
        if not path:
            return
        source = Path(path)
        try:
            validate_backup_file(source)
            with source.open("rb") as stream:
                stream.read(12)
                header_size = int.from_bytes(source.read_bytes()[8:12], "big")
                metadata = json.loads(stream.read(header_size).decode("utf-8"))
        except Exception as exc:
            messagebox.showerror("بکاپ نامعتبر", f"فایل قبل از اتصال به دستگاه رد شد:\n{exc}")
            return
        details = (f"پروژه: {metadata['project_id']}\nنسخه: {metadata['version']}\n"
                   f"برد: {metadata['board_variant']}\nحجم تصویر: {metadata['image_size_bytes']:,} بایت\n\n"
                   "دستگاه فقط در صورت تطبیق با کاتالوگ امضاشده فعلی اجازه نصب می‌دهد. "
                   "این کار نسخه نصب‌شده همان پروژه را تغییر می‌دهد. ادامه می‌دهی؟")
        if messagebox.askyesno("تأیید بازیابی پروژه", details, icon="warning"):
            self._start("restore", source)

    def _set_buttons(self, enabled: bool) -> None:
        state = "normal" if enabled else "disabled"
        for child in self.root.winfo_children():
            self._walk_state(child, state)

    def _walk_state(self, widget, state: str) -> None:
        for child in widget.winfo_children():
            if isinstance(child, (ttk.Button, ttk.Entry, ttk.Combobox)):
                try:
                    child.configure(state=state)
                except tk.TclError:
                    pass
            self._walk_state(child, state)

    def _poll_events(self) -> None:
        try:
            kind, value = self.events.get_nowait()
        except queue.Empty:
            self.root.after(120, self._poll_events)
            return
        self.progress.stop()
        self.busy = False
        self._set_buttons(True)
        self.status.set(str(value))
        if kind == "ok":
            messagebox.showinfo("عملیات پایان یافت", str(value))
        else:
            messagebox.showerror("عملیات ناموفق", str(value))
        self.root.after(120, self._poll_events)


def main() -> None:
    root = tk.Tk()
    BackupHubApp(root)
    root.mainloop()


if __name__ == "__main__":
    main()
