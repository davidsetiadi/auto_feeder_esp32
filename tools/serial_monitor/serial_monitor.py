"""
Auto Feeder Serial Monitor
Aplikasi serial monitor standalone untuk ESP32 (dibangun jadi .exe dengan PyInstaller).

Fitur:
- Pilih port & baud, auto-reconnect saat board reset / dicabut
- Timestamp, autoscroll, filter teks, warna per tag ([WiFi], [FEED], error)
- Deteksi IP dari log "[WiFi] IP x.x.x.x" + tombol buka web UI
- Kirim perintah, reset board (RTS), simpan log ke file
"""
import queue
import re
import threading
import time
import webbrowser
from datetime import datetime
import tkinter as tk
from tkinter import ttk, filedialog, messagebox

import serial
import serial.tools.list_ports

APP_NAME = "Auto Feeder Serial Monitor"
BAUDS = ["9600", "19200", "38400", "57600", "115200", "230400", "460800", "921600"]
LINE_ENDINGS = {"Tanpa": "", "LF (\\n)": "\n", "CR (\\r)": "\r", "CR+LF": "\r\n"}
IP_RE = re.compile(r"\[WiFi\]\s+IP\s+(\d{1,3}(?:\.\d{1,3}){3})")
AP_RE = re.compile(r"\[WiFi\]\s+AP\s+(\S+).*?IP\s+(\d{1,3}(?:\.\d{1,3}){3})")
MAX_LINES = 5000

TAGS = [
    ("err", re.compile(r"error|gagal|tidak terdeteksi|fail|panic|guru meditation|abort", re.I), "#d64545"),
    ("wifi", re.compile(r"\[(WiFi|NTP)\]"), "#2f7fd8"),
    ("feed", re.compile(r"\[FEED\]"), "#0f9d6b"),
    ("rtc", re.compile(r"\[(RTC|READY)\]"), "#b07a10"),
]


def list_ports():
    ports = []
    for p in serial.tools.list_ports.comports():
        desc = p.description or ""
        ports.append((p.device, f"{p.device} - {desc}" if desc and desc != "n/a" else p.device))
    return ports


class SerialWorker:
    """Membaca serial di thread terpisah, mengirim event ke queue UI."""

    def __init__(self, out_q: queue.Queue):
        self.q = out_q
        self.ser = None
        self.port = None
        self.baud = 115200
        self.want_open = False
        self.thread = None
        self.lock = threading.Lock()

    def start(self, port, baud):
        self.stop()
        self.port, self.baud, self.want_open = port, baud, True
        self.thread = threading.Thread(target=self._run, daemon=True)
        self.thread.start()

    def stop(self):
        self.want_open = False
        self._close()
        if self.thread and self.thread.is_alive():
            self.thread.join(timeout=1.5)
        self.thread = None

    def _close(self):
        with self.lock:
            if self.ser:
                try:
                    self.ser.close()
                except Exception:
                    pass
                self.ser = None

    def _open(self):
        s = serial.Serial()
        s.port = self.port
        s.baudrate = self.baud
        s.timeout = 0.1
        # Jangan memicu reset/boot mode saat port dibuka (ESP32 USB CDC / CH340)
        s.dtr = False
        s.rts = False
        s.open()
        with self.lock:
            self.ser = s

    def _run(self):
        buf = b""
        announced_wait = False
        while self.want_open:
            if self.ser is None:
                try:
                    self._open()
                    self.q.put(("status", f"Terhubung {self.port} @ {self.baud}"))
                    self.q.put(("connected", True))
                    announced_wait = False
                except Exception as e:
                    if not announced_wait:
                        self.q.put(("status", f"Menunggu {self.port}... ({e.__class__.__name__})"))
                        self.q.put(("connected", False))
                        announced_wait = True
                    time.sleep(0.8)
                    continue
            try:
                data = self.ser.read(self.ser.in_waiting or 1)
            except Exception:
                self._close()
                self.q.put(("sys", f"--- {self.port} terputus, mencoba sambung ulang ---"))
                self.q.put(("connected", False))
                buf = b""
                continue
            if not data:
                if buf:  # kirim sisa baris yang tidak diakhiri newline
                    self.q.put(("line", buf.decode("utf-8", errors="replace")))
                    buf = b""
                continue
            buf += data
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                self.q.put(("line", line.rstrip(b"\r").decode("utf-8", errors="replace")))
            if len(buf) > 4096:
                self.q.put(("line", buf.decode("utf-8", errors="replace")))
                buf = b""
        self.q.put(("connected", False))

    def write(self, data: bytes):
        with self.lock:
            if not self.ser:
                return False
            try:
                self.ser.write(data)
                return True
            except Exception:
                return False

    def reset_board(self):
        """Pulse RTS -> EN (CH340/CP210x & USB-Serial/JTAG ESP32-C3)."""
        with self.lock:
            if not self.ser:
                return False
            try:
                self.ser.dtr = False
                self.ser.rts = True
                time.sleep(0.12)
                self.ser.rts = False
                return True
            except Exception:
                return False


class App(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title(APP_NAME)
        self.geometry("1040x660")
        self.minsize(720, 420)
        self.q = queue.Queue()
        self.worker = SerialWorker(self.q)
        self.connected = False
        self.all_lines = []  # (ts, text)
        self.device_ip = None
        self.port_map = {}

        self.var_port = tk.StringVar()
        self.var_baud = tk.StringVar(value="115200")
        self.var_ts = tk.BooleanVar(value=True)
        self.var_auto = tk.BooleanVar(value=True)
        self.var_filter = tk.StringVar()
        self.var_send = tk.StringVar()
        self.var_eol = tk.StringVar(value="LF (\\n)")
        self.var_status = tk.StringVar(value="Belum terhubung")
        self.var_ip = tk.StringVar(value="IP perangkat: -")

        self._build_ui()
        self.refresh_ports(select_first=True)
        self.after(50, self._poll)
        self.after(2000, self._auto_refresh_ports)
        self.protocol("WM_DELETE_WINDOW", self.on_close)

    # ---------- UI ----------
    def _build_ui(self):
        style = ttk.Style(self)
        try:
            style.theme_use("vista")
        except tk.TclError:
            style.theme_use("clam")

        top = ttk.Frame(self, padding=(10, 8))
        top.pack(fill="x")
        ttk.Label(top, text="Port").pack(side="left")
        self.cb_port = ttk.Combobox(top, textvariable=self.var_port, width=34)
        self.cb_port.pack(side="left", padx=(4, 4))
        ttk.Button(top, text="↻", width=3, command=self.refresh_ports).pack(side="left")
        ttk.Label(top, text="Baud").pack(side="left", padx=(12, 0))
        ttk.Combobox(top, textvariable=self.var_baud, values=BAUDS, width=9).pack(side="left", padx=4)
        self.btn_conn = ttk.Button(top, text="Hubungkan", command=self.toggle_connect)
        self.btn_conn.pack(side="left", padx=(10, 4))
        ttk.Button(top, text="Reset board", command=self.reset_board).pack(side="left", padx=4)


        opt = ttk.Frame(self, padding=(10, 0, 10, 6))
        opt.pack(fill="x")
        # widget kanan dipack lebih dulu supaya tidak terpotong saat jendela sempit
        self.btn_web = ttk.Button(opt, text="Buka web UI", command=self.open_web, state="disabled")
        self.btn_web.pack(side="right")
        ttk.Button(opt, text="Salin IP", command=self.copy_ip).pack(side="right", padx=4)
        ttk.Label(opt, textvariable=self.var_ip, font=("Segoe UI", 10, "bold")).pack(side="right", padx=8)
        ttk.Checkbutton(opt, text="Timestamp", variable=self.var_ts, command=self.redraw).pack(side="left")
        ttk.Checkbutton(opt, text="Autoscroll", variable=self.var_auto).pack(side="left", padx=10)
        ttk.Label(opt, text="Filter").pack(side="left", padx=(10, 4))
        ent_f = ttk.Entry(opt, textvariable=self.var_filter, width=20)
        ent_f.pack(side="left")
        self.var_filter.trace_add("write", lambda *_: self.redraw())
        ttk.Button(opt, text="×", width=3, command=lambda: self.var_filter.set("")).pack(side="left", padx=2)


        mid = ttk.Frame(self, padding=(10, 0))
        mid.pack(fill="both", expand=True)
        self.txt = tk.Text(mid, wrap="none", font=("Consolas", 10), bg="#14181d", fg="#dfe4ea",
                           insertbackground="#dfe4ea", relief="flat", padx=8, pady=6, undo=False)
        ys = ttk.Scrollbar(mid, orient="vertical", command=self.txt.yview)
        xs = ttk.Scrollbar(mid, orient="horizontal", command=self.txt.xview)
        self.txt.configure(yscrollcommand=ys.set, xscrollcommand=xs.set, state="disabled")
        self.txt.grid(row=0, column=0, sticky="nsew")
        ys.grid(row=0, column=1, sticky="ns")
        xs.grid(row=1, column=0, sticky="ew")
        mid.rowconfigure(0, weight=1)
        mid.columnconfigure(0, weight=1)
        self.txt.tag_configure("ts", foreground="#7d8794")
        self.txt.tag_configure("sys", foreground="#9b8cff")
        self.txt.tag_configure("sent", foreground="#e0a050")
        for name, _, color in TAGS:
            self.txt.tag_configure(name, foreground=color)

        bot = ttk.Frame(self, padding=(10, 6))
        bot.pack(fill="x")
        ent = ttk.Entry(bot, textvariable=self.var_send)
        ent.pack(side="left", fill="x", expand=True)
        ent.bind("<Return>", lambda e: self.send())
        ttk.Combobox(bot, textvariable=self.var_eol, values=list(LINE_ENDINGS), width=9, state="readonly").pack(side="left", padx=6)
        ttk.Button(bot, text="Kirim", command=self.send).pack(side="left")

        sb = ttk.Frame(self, padding=(10, 0, 10, 6))
        sb.pack(fill="x")
        self.lbl_dot = tk.Label(sb, text="●", fg="#888", font=("Segoe UI", 11))
        self.lbl_dot.pack(side="left")
        ttk.Label(sb, textvariable=self.var_status).pack(side="left", padx=4)
        self.var_count = tk.StringVar(value="0 baris")
        ttk.Button(sb, text="Simpan log", command=self.save_log).pack(side="right", padx=(4, 0))
        ttk.Button(sb, text="Bersihkan", command=self.clear).pack(side="right", padx=4)
        ttk.Label(sb, textvariable=self.var_count).pack(side="right", padx=8)

    # ---------- Port ----------
    def refresh_ports(self, select_first=False):
        ports = list_ports()
        self.port_map = {label: dev for dev, label in ports}
        labels = [label for _, label in ports]
        self.cb_port["values"] = labels
        cur = self.var_port.get()
        if (select_first or not cur) and labels:
            # utamakan port USB (ESP32 / CH340 / CP210x)
            pref = [l for l in labels if re.search(r"USB|CH34|CP21|JTAG|ESP", l, re.I)]
            self.var_port.set((pref or labels)[0])

    def _auto_refresh_ports(self):
        if not self.connected:
            self.refresh_ports()
        self.after(2000, self._auto_refresh_ports)

    def _port_device(self):
        v = self.var_port.get().strip()
        return self.port_map.get(v, v.split(" - ")[0])

    def toggle_connect(self):
        if self.worker.want_open:
            self.worker.stop()
            self.btn_conn.config(text="Hubungkan")
            self._set_connected(False)
            self.var_status.set("Terputus")
            self.add_sys("--- koneksi ditutup ---")
            return
        dev = self._port_device()
        if not dev:
            messagebox.showwarning(APP_NAME, "Pilih port dulu.")
            return
        try:
            baud = int(self.var_baud.get())
        except ValueError:
            messagebox.showwarning(APP_NAME, "Baud rate tidak valid.")
            return
        self.worker.start(dev, baud)
        self.btn_conn.config(text="Putuskan")
        self.add_sys(f"--- membuka {dev} @ {baud} ---")

    def reset_board(self):
        if self.worker.reset_board():
            self.add_sys("--- reset board ---")
        else:
            self.add_sys("--- belum terhubung, tidak bisa reset ---")

    def send(self):
        text = self.var_send.get()
        if not text:
            return
        data = (text + LINE_ENDINGS[self.var_eol.get()]).encode("utf-8")
        if self.worker.write(data):
            self._append(datetime.now(), "> " + text, forced_tag="sent")
            self.var_send.set("")
        else:
            self.add_sys("--- gagal kirim (belum terhubung) ---")

    # ---------- IP ----------
    def open_web(self):
        if self.device_ip:
            webbrowser.open(f"http://{self.device_ip}/")

    def copy_ip(self):
        if self.device_ip:
            self.clipboard_clear()
            self.clipboard_append(self.device_ip)
            self.var_status.set(f"IP {self.device_ip} disalin")

    def _check_ip(self, text):
        m = IP_RE.search(text)
        ap = AP_RE.search(text)
        if m:
            self.device_ip = m.group(1)
            self.var_ip.set(f"IP perangkat: {self.device_ip}")
        elif ap:
            self.device_ip = ap.group(2)
            self.var_ip.set(f"Mode AP {ap.group(1)}: {self.device_ip}")
        else:
            return
        self.btn_web.config(state="normal")

    # ---------- Log ----------
    def _tag_for(self, text):
        for name, rx, _ in TAGS:
            if rx.search(text):
                return name
        return None

    def _visible(self, text):
        f = self.var_filter.get().strip().lower()
        return not f or f in text.lower()

    def _append(self, ts, text, forced_tag=None, store=True):
        if store:
            self.all_lines.append((ts, text, forced_tag))
            if len(self.all_lines) > MAX_LINES:
                del self.all_lines[: len(self.all_lines) - MAX_LINES]
        if not self._visible(text):
            return
        self.txt.configure(state="normal")
        if self.var_ts.get():
            self.txt.insert("end", ts.strftime("%H:%M:%S.%f")[:-3] + "  ", "ts")
        tag = forced_tag or self._tag_for(text)
        self.txt.insert("end", text + "\n", tag or ())
        n = int(self.txt.index("end-1c").split(".")[0])
        if n > MAX_LINES + 200:
            self.txt.delete("1.0", f"{n - MAX_LINES}.0")
        self.txt.configure(state="disabled")
        if self.var_auto.get():
            self.txt.see("end")

    def add_sys(self, text):
        self._append(datetime.now(), text, forced_tag="sys")

    def redraw(self):
        self.txt.configure(state="normal")
        self.txt.delete("1.0", "end")
        self.txt.configure(state="disabled")
        for ts, text, tag in self.all_lines:
            self._append(ts, text, forced_tag=tag, store=False)

    def clear(self):
        self.all_lines.clear()
        self.redraw()
        self.var_count.set("0 baris")

    def save_log(self):
        if not self.all_lines:
            messagebox.showinfo(APP_NAME, "Log masih kosong.")
            return
        name = datetime.now().strftime("autofeeder_log_%Y%m%d_%H%M%S.txt")
        path = filedialog.asksaveasfilename(defaultextension=".txt", initialfile=name,
                                            filetypes=[("Text", "*.txt"), ("Semua", "*.*")])
        if not path:
            return
        with open(path, "w", encoding="utf-8") as f:
            for ts, text, _ in self.all_lines:
                f.write(ts.strftime("%Y-%m-%d %H:%M:%S.%f")[:-3] + "  " + text + "\n")
        self.var_status.set(f"Log disimpan: {path}")

    # ---------- Loop ----------
    def _set_connected(self, on):
        self.connected = on
        self.lbl_dot.config(fg="#2fc192" if on else "#888")

    def _poll(self):
        n = 0
        try:
            while n < 500:
                kind, val = self.q.get_nowait()
                n += 1
                if kind == "line":
                    self._append(datetime.now(), val)
                    self._check_ip(val)
                elif kind == "sys":
                    self.add_sys(val)
                elif kind == "status":
                    self.var_status.set(val)
                elif kind == "connected":
                    self._set_connected(val)
        except queue.Empty:
            pass
        if n:
            self.var_count.set(f"{len(self.all_lines)} baris")
        self.after(30 if n else 60, self._poll)

    def on_close(self):
        self.worker.stop()
        self.destroy()


if __name__ == "__main__":
    App().mainloop()
