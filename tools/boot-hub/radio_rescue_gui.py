from __future__ import annotations

import subprocess
import sys
import threading
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, messagebox, ttk


FROZEN = bool(getattr(sys, "frozen", False))
ROOT = Path(sys.executable).resolve().parent if FROZEN else Path(__file__).resolve().parent
CORE = ROOT / ("radio_rescue.exe" if FROZEN else "radio_rescue.py")


class RadioRescueApp:
    def __init__(self, root: tk.Tk) -> None:
        self.root = root
        root.title("AMIR RADIO RESCUE")
        root.geometry("900x650")
        root.minsize(780, 560)
        self.port = tk.StringVar()
        self.status = tk.StringVar(value="Connect ATS Mini V4 with a USB data cable, then detect the port.")
        self._busy = False

        frame = ttk.Frame(root, padding=18)
        frame.pack(fill="both", expand=True)
        ttk.Label(frame, text="AMIR RADIO RESCUE", font=("Segoe UI", 22, "bold")).pack(anchor="w")
        ttk.Label(frame, text="ابزار پشتیبان‌گیری و بازیابی ATS Mini V4", font=("Segoe UI", 11)).pack(anchor="w", pady=(2, 4))
        ttk.Label(
            frame,
            text="ATS Mini V4 • Full Flash Backup • Verification • Recovery",
            font=("Segoe UI", 10),
        ).pack(anchor="w", pady=(0, 16))

        port_row = ttk.Frame(frame)
        port_row.pack(fill="x", pady=5)
        ttk.Label(port_row, text="USB / COM port:").pack(side="left")
        self.port_box = ttk.Combobox(port_row, textvariable=self.port, width=18, state="readonly")
        self.port_box.pack(side="left", padx=8)
        ttk.Button(port_row, text="Detect ports", command=self.refresh_ports).pack(side="left")
        ttk.Button(port_row, text="Read-only diagnostics", command=self.run_diagnostics).pack(side="left", padx=8)

        actions = ttk.LabelFrame(frame, text="Radio operations", padding=12)
        actions.pack(fill="x", pady=12)
        ttk.Button(actions, text="1. Full backup (16 MiB)", command=self.backup).grid(row=0, column=0, sticky="ew", padx=5, pady=6)
        ttk.Button(actions, text="2. Verify backup", command=self.verify).grid(row=0, column=1, sticky="ew", padx=5, pady=6)
        ttk.Button(actions, text="3. Restore full Flash", command=self.restore).grid(row=1, column=0, sticky="ew", padx=5, pady=6)
        ttk.Button(actions, text="4. Install BOOT HUB", command=self.install).grid(row=1, column=1, sticky="ew", padx=5, pady=6)
        actions.columnconfigure(0, weight=1)
        actions.columnconfigure(1, weight=1)

        warning = (
            "SAFETY: Full restore overwrites the entire 16 MiB Flash, including bootloader, "
            "partition table, firmware and settings. Verify the backup before restoring.\n"
            "BOOT HUB installation is currently blocked because the production partition layout "
            "and recovery-capable release are not yet approved."
        )
        ttk.Label(frame, text=warning, wraplength=700, foreground="#9b3b20").pack(anchor="w", pady=(4, 12))

        self.log = tk.Text(frame, height=10, wrap="word", state="disabled", font=("Consolas", 9))
        self.log.pack(fill="both", expand=True)
        ttk.Label(frame, textvariable=self.status, relief="sunken", anchor="w").pack(fill="x", pady=(10, 0))
        self.refresh_ports()

    def append(self, text: str) -> None:
        self.log.configure(state="normal")
        self.log.insert("end", text.rstrip() + "\n")
        self.log.see("end")
        self.log.configure(state="disabled")

    def refresh_ports(self) -> None:
        try:
            from serial.tools import list_ports
            ports = [item.device for item in list_ports.comports()]
        except ImportError:
            ports = []
            self.append("pyserial is not installed. Run: python -m pip install pyserial")
        self.port_box["values"] = ports
        if ports and self.port.get() not in ports:
            self.port.set(ports[0])
        self.status.set(f"Found {len(ports)} serial port(s)." if ports else "No serial ports detected.")

    def selected_port(self) -> str | None:
        value = self.port.get().strip()
        if not value:
            messagebox.showwarning("No radio port", "Select the COM port connected to the radio.")
            return None
        return value

    def execute(self, args: list[str], label: str) -> None:
        if self._busy:
            return
        self._busy = True
        self.status.set(label + " ...")
        self.append("> " + " ".join(args))

        def worker() -> None:
            try:
                result = subprocess.run(
                    ([str(CORE), *args] if FROZEN else [sys.executable, str(CORE), *args]),
                    cwd=str(ROOT), text=True, stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT, timeout=1200,
                )
                output = result.stdout or "(no output)"
                ok = result.returncode == 0
            except Exception as exc:
                output, ok = str(exc), False
            self.root.after(0, lambda: self.finish(label, output, ok))

        threading.Thread(target=worker, daemon=True).start()

    def finish(self, label: str, output: str, ok: bool) -> None:
        self.append(output)
        self.status.set(label + (" completed." if ok else " failed. See log."))
        self._busy = False
        if not ok:
            messagebox.showerror("Operation failed", output[-1800:])

    def run_diagnostics(self) -> None:
        port = self.selected_port()
        if port:
            self.execute(["--port", port, "diagnose"], "Read-only diagnostics")

    def backup(self) -> None:
        port = self.selected_port()
        if not port:
            return
        path = filedialog.asksaveasfilename(
            title="Save full radio backup", defaultextension=".bin",
            filetypes=[("Raw Flash image", "*.bin")], initialfile="ats-mini-v4-full-backup.bin",
        )
        if path:
            self.execute(["--port", port, "backup", "--output", path], "Full Flash backup")

    def verify(self) -> None:
        path = filedialog.askopenfilename(
            title="Select backup image", filetypes=[("Raw Flash image", "*.bin")],
        )
        if path:
            self.execute(["verify", "--image", path], "Backup verification")

    def restore(self) -> None:
        port = self.selected_port()
        if not port:
            return
        path = filedialog.askopenfilename(
            title="Select verified full backup", filetypes=[("Raw Flash image", "*.bin")],
        )
        if not path:
            return
        if not messagebox.askyesno(
            "DESTRUCTIVE FULL-FLASH RESTORE",
            "This will overwrite all 16 MiB of radio Flash.\n\n"
            "Continue only if this is the correct radio and you have independently verified "
            "the matching backup image and its .bin.json manifest.\n\nProceed?",
            icon="warning",
        ):
            return
        self.execute([
            "--port", port, "restore", "--image", path,
            "--confirm-full-flash-restore",
        ], "Full Flash recovery")

    def install(self) -> None:
        messagebox.showwarning(
            "Installation blocked for safety",
            "The current receiver partition table has no BOOT HUB boot-control or project-pool "
            "partitions. A production layout and recovery-capable release package have not been "
            "validated. The installer will remain blocked rather than risk the only working radio.",
        )


if __name__ == "__main__":
    window = tk.Tk()
    RadioRescueApp(window)
    window.mainloop()
