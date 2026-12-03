#!/usr/bin/env python3
"""rpitx-panel: bench instrument panel for rpitx-ui (Tkinter).

Does not modify the project: calls the same test*.sh scripts from easytest.sh
with the same arguments. Requires passwordless sudo (default on Raspberry Pi OS).
Optional (audio meter): sudo apt install python3-numpy python3-soundfile
"""
import glob, os, signal, queue, shutil, subprocess, threading, time
import tkinter as tk
from tkinter import filedialog, ttk

try:
    import numpy as np
    import soundfile as sf
except ImportError:
    np = sf = None

HERE = os.path.dirname(os.path.abspath(__file__))
RES = os.environ.get("RPITX_RESOURCES_LOCATION", "/usr/share/rpitx-ui")
BINS = ("piam pichirp pifmrds pifoxhunt pifsq pimorse pinfm piook piopera pipocsag "
        "pirfgen pirtty pispectrumpaint pissb pisstv pitune").split()
FMIN, FMAX = 50_000, 1_000_000_000  # original menu range: 50 kHz - 1 GHz
BG, PANEL, FG = "#14171a", "#1f2428", "#c8d0d8"
AMBER, DIM, GREEN, RED = "#ffb000", "#2b2308", "#39ff6a", "#ff3b30"
SEG = {0: "abcdef", 1: "bc", 2: "abged", 3: "abgcd", 4: "fgbc",
       5: "afgcd", 6: "afgedc", 7: "abc", 8: "abcdefg", 9: "abcdfg"}
DW, DH = 44, 86  # size of each digit

AUDEXT, IMGEXT = ("wav", "mp3", "flac", "aif", "aiff", "caf"), ("jpg", "jpeg")


def first_file(exts):
    for e in exts:
        f = sorted(glob.glob(os.path.join(RES, "*." + e)))
        if f:
            return f[0]
    return ""


PLAY = ("play", "Playback", "combo", "loop", ["loop", "once"])
AUDIO = ("file", "Audio file", "audio", first_file(AUDEXT), None)
IMAGE = ("file", "Image (.jpg)", "image", first_file(IMGEXT), None)
SSTV = ["martin-m1", "martin-m2", "scottie-s1", "scottie-s2", "robot-36",
        "robot-72", "pd-90", "pd-120", "pd-180"]

# nome: (script, parâmetros [(chave, rótulo, tipo, padrão, opções)], args extras)
MODES = {
    "Tune": ("testtune.sh", [], lambda v: []),
    "Chirp": ("testchirp.sh", [], lambda v: []),
    "Spectrum": ("testspectrum.sh", [IMAGE, PLAY], lambda v: [v["file"], v["play"]]),
    "RfMyFace": ("snap2spectrum.sh", [], lambda v: []),
    "WFM+RDS": ("testfmrds.sh", [AUDIO, PLAY,
                ("pi", "RDS PI (hex)", "text", "0x1234", None),
                ("ps", "RDS PS (8 car.)", "text", "rpitx-ui", None),
                ("rt", "RDS RadioText", "text", "rpitx-ui Broadcast WFM with RDS", None),
                ("pe", "Pre-emphasis (us)", "combo", "50", ["50", "75"])],
                lambda v: [v["file"], v["play"], v["pi"], v["ps"], v["rt"], v["pe"]]),
    "NFM": ("testnfm.sh", [AUDIO, PLAY, ("m", "Deviation", "combo", "wide", ["wide", "narrow"])],
            lambda v: [v["file"], v["play"], v["m"]]),
    "SSB": ("testssb.sh", [AUDIO, PLAY, ("m", "Sideband", "combo", "usb", ["usb", "lsb"])],
            lambda v: [v["file"], v["play"], v["m"]]),
    "AM": ("testam.sh", [AUDIO, PLAY], lambda v: [v["file"], v["play"]]),
    "SSTV": ("testsstv.sh", [IMAGE, PLAY, ("m", "SSTV mode", "combo", "martin-m1", SSTV)],
             lambda v: [v["file"], v["play"], v["m"]]),
    "POCSAG": ("testpocsag.sh", [
        ("addr", "Address (RIC)", "text", "1234567", None),
        ("t", "Type", "combo", "alphanumeric", ["alphanumeric", "numeric", "tone-only"]),
        ("msg", "Message", "text", "Hello world from rpitx-ui", None),
        ("mode", "Rate (bit/s)", "combo", "512", ["512", "1200", "2400"]),
        ("fn", "Function", "combo", "d", ["a", "b", "c", "d"])],
        lambda v: [v["addr"], "" if v["t"] == "tone-only" else v["msg"], v["t"], v["mode"], v["fn"]]),
    "Opera": ("testopera.sh", [
        ("call", "Callsign", "text", "Q0CAL", None),
        ("m", "Mode", "combo", "op05", ["op05", "op1", "op2", "op4", "op8", "op16", "op32"])],
        lambda v: [v["call"], v["m"]]),
    "RTTY": ("testrtty.sh", [
        ("msg", "Message", "text", "HELLO WORLD FROM RPITX", None),
        ("m", "Baud", "combo", "45", ["45", "50", "75"])],
        lambda v: [v["msg"], v["m"]]),
    "CW": ("testmorse.sh", [
        ("msg", "Message", "text", "CQ CQ DE RPITX", None),
        ("wpm", "WPM (1-200)", "text", "5", None)],
        lambda v: [v["wpm"], v["msg"]]),
    "RFgen": ("testrfgen.sh", [
        ("m", "Generator", "combo", "noise", ["noise", "sweep", "multitone"]),
        ("bw", "Bandwidth (Hz)", "text", "200000", None),
        ("tones", "Tones (multitone)", "text", "8", None)],
        lambda v: [v["bw"], "500000", v["m"], v["tones"]]),
    "Foxhunt": ("testfoxhunt.sh", [
        ("code", "Fox transmitter", "combo", "MO", ["MO", "MOE", "MOI", "MOS", "MOH", "MO5"]),
        ("m", "Emission", "combo", "A1A", ["A1A", "A2A"]),
        ("wpm", "WPM (8-15)", "text", "8", None),
        ("opt", "Callsign (optional)", "text", "", None)],
        lambda v: [v["code"], v["m"], v["wpm"], v["opt"]]),
    "FSQ": ("testfsq.sh", [
        ("call", "Your callsign", "text", "q0cal", None),
        ("t", "Type", "combo", "directed", ["directed", "undirected"]),
        ("dest", "Destination", "text", "allcall", None),
        ("msg", "Message", "text", "hello world from rpitx-ui", None),
        ("m", "Mode", "combo", "2", ["2", "3", "4.5", "6"])],
        lambda v: [v["call"], v["msg"], v["m"], v["t"], v["dest"] if v["t"] == "directed" else ""]),
    "OOK": ("testook.sh", [
        ("t", "Type", "combo", "symbols", ["symbols", "timings"]),
        ("msg", "Sequence", "text", "1010101001010101", None),
        ("sym", "Symbol time (us)", "text", "500", None),
        ("rep", "Repetitions (1-100)", "text", "1", None),
        ("pause", "Pause (us)", "text", "0", None)],
        lambda v: [v["msg"], v["t"], v["sym"] if v["t"] == "symbols" else "", v["rep"], v["pause"]]),
}
OPTIONAL = {"opt"}


class Panel(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("rpitx-panel")
        self.configure(bg=BG)
        self.geometry("1230x720")
        self.freq, self.mode = 434_000_000, "Tune"
        self.proc, self.t0, self.env, self.loop = None, 0.0, None, True
        self.q, self.vars, self.dpos = queue.Queue(), {}, {}
        st = ttk.Style(self)
        st.theme_use("clam")
        st.configure(
            "TCombobox",
            fieldbackground="#0a0c0d",
            background=PANEL,
            foreground=AMBER,
            arrowcolor=AMBER,
            bordercolor="#3a4148",
            lightcolor="#3a4148",
            darkcolor="#3a4148"
        )
        st.map(
            "TCombobox",
            fieldbackground=[("readonly", "#0a0c0d")],
            foreground=[("readonly", AMBER)],
            selectbackground=[("readonly", "#2b2308")],
            selectforeground=[("readonly", AMBER)]
        )
        self.build_ui()
        self.select_mode("Tune")
        self.draw_freq()
        self.bind("<Escape>", lambda e: self.stop())
        self.bind("<F11>", lambda e: self.attributes("-fullscreen", not self.attributes("-fullscreen")))
        self.protocol("WM_DELETE_WINDOW", self.on_close)
        self.after(100, self.tick)

    # ---------- interface ----------
    def build_ui(self):
        top = tk.Frame(self, bg=BG)
        top.pack(fill="x", padx=12, pady=(12, 6))
        left = tk.Frame(top, bg=BG)
        left.pack(side="left")
        self.fc = tk.Canvas(left, width=660, height=130, bg="#0a0c0d",
                            highlightthickness=2, highlightbackground="#3a4148")
        self.fc.pack()
        self.fc.bind("<Button-1>", self.fclick)
        self.fc.bind("<Button-4>", lambda e: self.fclick(e, 1))
        self.fc.bind("<Button-5>", lambda e: self.fclick(e, -1))
        self.fc.bind("<MouseWheel>", lambda e: self.fclick(e, 1 if e.delta > 0 else -1))
        row = tk.Frame(left, bg=BG)
        row.pack(fill="x", pady=4)
        tk.Label(row, text="Click above/below the digit or use the wheel  |  Type (MHz):",
                 bg=BG, fg="#7d8790").pack(side="left")
        self.fe = tk.Entry(row, width=12, bg="#0a0c0d", fg=AMBER, insertbackground=AMBER)
        self.fe.pack(side="left", padx=6)
        self.fe.bind("<Return>", lambda e: self.set_mhz())
        tk.Button(row, text="Set", command=self.set_mhz).pack(side="left")

        right = tk.Frame(top, bg=PANEL, padx=14, pady=10)
        right.pack(side="left", fill="both", expand=True, padx=(12, 0))
        self.led = tk.Canvas(right, width=34, height=34, bg=PANEL, highlightthickness=0)
        self.led.grid(row=0, column=0)
        self.state = tk.Label(right, text="STANDBY", bg=PANEL, fg="#7d8790", font=("TkFixedFont", 20, "bold"))
        self.state.grid(row=0, column=1, sticky="w", padx=8)
        self.timer = tk.Label(right, text="00:00", bg=PANEL, fg=GREEN, font=("TkFixedFont", 20))
        self.timer.grid(row=1, column=0, columnspan=2, sticky="w", pady=4)
        bf = tk.Frame(right, bg=PANEL)
        bf.grid(row=2, column=0, columnspan=2, sticky="we")
        self.btx = tk.Button(bf, text="TX", bg="#1b6b2f", fg="white", font=("TkDefaultFont", 18, "bold"),
                             width=7, height=2, command=self.start)
        self.btx.pack(side="left", padx=(0, 8))
        tk.Button(bf, text="STOP (Esc)", bg="#8a1f17", fg="white", font=("TkDefaultFont", 18, "bold"),
                  width=10, height=2, command=self.stop).pack(side="left")

        mf = tk.LabelFrame(self, text=" MODE ", bg=BG, fg="#7d8790")
        mf.pack(fill="x", padx=12, pady=6)
        self.mb = {}
        for i, name in enumerate(MODES):
            b = tk.Button(mf, text=name, width=11, command=lambda n=name: self.select_mode(n))
            b.grid(row=i // 9, column=i % 9, padx=3, pady=3)
            self.mb[name] = b

        self.pf = tk.LabelFrame(self, text=" PARAMETERS ", bg=BG, fg="#7d8790")
        self.pf.pack(fill="x", padx=12, pady=6)

        bot = tk.Frame(self, bg=BG)
        bot.pack(fill="both", expand=True, padx=12, pady=6)
        self.mc = tk.Canvas(bot, width=560, height=190, bg="#06100a",
                            highlightthickness=2, highlightbackground="#3a4148")
        self.mc.pack(side="left")
        lf = tk.Frame(bot, bg=BG)
        lf.pack(side="left", fill="both", expand=True, padx=(12, 0))
        self.log = tk.Text(lf, height=8, bg="#0a0c0d", fg="#9fb0bf", state="disabled")
        sb = tk.Scrollbar(lf, command=self.log.yview)
        self.log.configure(yscrollcommand=sb.set)
        sb.pack(side="right", fill="y")
        self.log.pack(fill="both", expand=True)
        tk.Label(self, bg=BG, fg="#6a737b", text="Meter = level of the audio file being played "
                 "(rpitx does not measure RF output).").pack(pady=(0, 6))

    # ---------- frequency ----------
    def draw_freq(self):
        c = self.fc
        c.delete("all")
        s = f"{self.freq:010d}"
        first = next(i for i, ch in enumerate(s) if ch != "0")
        x = 24
        # group start/end x positions for unit labels (GHz / MHz / kHz / Hz)
        groups = {0: None, 1: None, 4: None, 7: None}  # start x of each group
        for i, ch in enumerate(s):
            if i in (1, 4, 7):
                c.create_oval(x + 3, 24 + DH - 2, x + 9, 24 + DH + 4, fill=AMBER, outline="")
                x += 18
            if i in groups:
                groups[i] = x
            self.dpos[i] = x
            self.draw_digit(x, 24, int(ch), i >= first)
            x += DW + 10

        # place unit labels centered under each digit group
        label_y = 118
        # GHz (single digit 0)
        gx = groups[0] + DW / 2
        c.create_text(gx, label_y, text="GHz", fill="#7d8790", anchor="n", font=("TkDefaultFont", 9))
        # MHz / kHz / Hz (groups of 3 digits) – geometric center of the group
        def group_center(start):
            return start + (2 * (DW + 10) + DW) / 2
        c.create_text(group_center(groups[1]), label_y, text="MHz", fill="#7d8790", anchor="n", font=("TkDefaultFont", 9))
        c.create_text(group_center(groups[4]), label_y, text="kHz", fill="#7d8790", anchor="n", font=("TkDefaultFont", 9))
        c.create_text(group_center(groups[7]), label_y, text="Hz",  fill="#7d8790", anchor="n", font=("TkDefaultFont", 9))

    def draw_digit(self, x, y, d, lit):
        m = DH // 2
        g = {"a": (x + 6, y, x + DW - 6, y), "b": (x + DW, y + 6, x + DW, y + m - 6),
             "c": (x + DW, y + m + 6, x + DW, y + DH - 6), "d": (x + 6, y + DH, x + DW - 6, y + DH),
             "e": (x, y + m + 6, x, y + DH - 6), "f": (x, y + 6, x, y + m - 6),
             "g": (x + 6, y + m, x + DW - 6, y + m)}
        for k, co in g.items():
            self.fc.create_line(*co, width=7, capstyle="round", fill=AMBER if lit and k in SEG[d] else DIM)

    def fclick(self, e, direction=None):
        if self.proc:
            return
        for i, x in self.dpos.items():
            if x - 6 <= e.x <= x + DW + 6:
                if direction is None:
                    direction = 1 if e.y < 24 + DH / 2 else -1
                self.freq = max(FMIN, min(FMAX, self.freq + direction * 10 ** (9 - i)))
                self.draw_freq()
                return

    def set_mhz(self):
        try:
            hz = round(float(self.fe.get().replace(",", ".")) * 1e6)
        except ValueError:
            return self.say("Invalid frequency (enter MHz, e.g. 145.5)")
        if not FMIN <= hz <= FMAX:
            return self.say("Out of range: 0.05 to 1000 MHz")
        self.freq = hz
        self.draw_freq()

    # ---------- modes and parameters ----------
    def select_mode(self, name):
        if self.proc:
            return
        self.mode = name
        for n, b in self.mb.items():
            b.configure(bg=AMBER if n == name else "#2a3138", fg="black" if n == name else FG)
        for w in self.pf.winfo_children():
            w.destroy()
        params = MODES[name][1]
        store = self.vars.setdefault(name, {})
        if not params:
            tk.Label(self.pf, text="No parameters: use frequency and TX.", bg=BG, fg=FG).grid(padx=8, pady=6)
        for r, (k, lab, kind, default, opts) in enumerate(params):
            v = store.setdefault(k, tk.StringVar(value=default))
            tk.Label(self.pf, text=lab, bg=BG, fg=FG, anchor="e", width=22).grid(row=r, column=0, padx=6, pady=2)
            if kind == "combo":
                ttk.Combobox(self.pf, textvariable=v, values=opts, state="readonly", width=24).grid(row=r, column=1, sticky="w")
            else:
                tk.Entry(self.pf, textvariable=v, width=60, bg="#0a0c0d", fg=AMBER,
                         insertbackground=AMBER).grid(row=r, column=1, sticky="w")
                if kind in ("audio", "image"):
                    tk.Button(self.pf, text="Browse…", command=lambda v=v, kd=kind: self.browse(v, kd)).grid(row=r, column=2, padx=6)

    def browse(self, var, kind):
        ex = AUDEXT if kind == "audio" else IMGEXT
        f = filedialog.askopenfilename(initialdir=RES if os.path.isdir(RES) else HERE,
                                       filetypes=[(kind, " ".join("*." + e for e in ex))])
        if f:
            var.set(f)

    # ---------- transmissão ----------
    def start(self):
        if self.proc:
            return
        script, params, build = MODES[self.mode]
        v = {k: s.get().strip() for k, s in self.vars.get(self.mode, {}).items()}
        for k, lab, kind, _, _ in params:
            if not v[k] and k not in OPTIONAL and not (k == "msg" and v.get("t") == "tone-only"):
                return self.say(f"Empty field: {lab}")
            if kind in ("audio", "image") and not os.path.isfile(v[k]):
                return self.say(f"File not found: {v[k]}")
        path = shutil.which(script) or os.path.join(HERE, "scripts", script)
        if not os.path.isfile(path):
            return self.say(f"Script {script} not found (run ./install.sh or place the panel in the project folder)")
        cmd = ["bash", path, str(self.freq)] + [str(a) for a in build(v)]
        try:
            self.proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                         text=True, start_new_session=True)
        except OSError as ex:
            return self.say(f"Failed to start: {ex}")
        threading.Thread(target=self.reader, args=(self.proc,), daemon=True).start()
        self.say("$ " + " ".join(cmd[1:]))
        self.t0, self.env, self.loop = time.time(), None, v.get("play") != "once"
        if sf and any(p[2] == "audio" for p in params):
            threading.Thread(target=self.load_env, args=(v["file"],), daemon=True).start()
        self.btx.configure(state="disabled")

    def stop(self):
        if self.proc is None:
            return

        process = self.proc
        process_group = process.pid

        try:
            try:
                os.killpg(process_group, signal.SIGTERM)
            except ProcessLookupError:
                pass

            try:
                process.wait(timeout=2)
            except subprocess.TimeoutExpired:
                pass

            try:
                os.killpg(process_group, signal.SIGKILL)
            except ProcessLookupError:
                pass

            process.wait()

        finally:
            self.proc = None
            self.btx.configure(state="normal")

    def reader(self, p):
        for line in p.stdout:
            self.q.put(line)

    def load_env(self, path):
        try:
            d, sr = sf.read(path, always_2d=True)
            m, hop = d.mean(axis=1), max(1, int(sr * 0.05))
            n = len(m) // hop
            e = np.sqrt((m[:n * hop].reshape(n, hop) ** 2).mean(axis=1))
            self.env = [float(x) for x in e] or None
        except Exception as ex:
            self.q.put(f"[panel] meter unavailable: {ex}\n")

    def say(self, text):
        self.q.put(text.rstrip("\n") + "\n")

    def on_close(self):
        self.stop()
        self.destroy()

    # ---------- update loop ----------
    def tick(self):
        try:
            while True:
                line = self.q.get_nowait()
                self.log.configure(state="normal")
                self.log.insert("end", line)
                if int(self.log.index("end-1c").split(".")[0]) > 500:
                    self.log.delete("1.0", "100.0")
                self.log.configure(state="disabled")
                self.log.see("end")
        except queue.Empty:
            pass
        if self.proc and self.proc.poll() is not None:
            self.say(f"[panel] process finished (exit code {self.proc.returncode})")
            self.proc = None
            self.btx.configure(state="normal")
        tx = self.proc is not None
        self.led.delete("all")
        self.led.create_oval(4, 4, 30, 30, fill=RED if tx else "#3a1512", outline="#555")
        self.state.configure(text="ON AIR" if tx else "STANDBY", fg=RED if tx else "#7d8790")
        t = int(time.time() - self.t0) if tx else 0
        self.timer.configure(text=f"{t // 60:02d}:{t % 60:02d}")
        self.draw_meter(tx)
        self.after(100, self.tick)

    def draw_meter(self, tx):
        c, W, H = self.mc, 560, 190
        c.delete("all")
        for i in range(1, 4):
            c.create_line(0, 40 * i, W, 40 * i, fill="#143018")
        for i in range(1, 10):
            c.create_line(W / 10 * i, 0, W / 10 * i, 160, fill="#143018")
        if not tx or not self.env:
            msg = "STANDBY" if not tx else ("meter: install python3-soundfile" if not sf else "no audio in this mode")
            return c.create_text(W / 2, 80, text=msg, fill="#2f6b3a", font=("TkFixedFont", 14))
        n, idx = len(self.env), int((time.time() - self.t0) / 0.05)

        def lvl(j):
            if self.loop:
                x = self.env[j % n]
            else:
                x = self.env[j] if 0 <= j < n else 0.0
            if x <= 1e-5:
                return 0.0
            return max(0.0, min(1.0, 1 + (20 * np.log10(x)) / 50))  # -50..0 dBFS

        pts = []
        for k in range(120):
            pts += [k * W / 119, 160 - 150 * lvl(idx - 119 + k)]
        c.create_line(*pts, fill=GREEN, width=2)
        cur = lvl(idx)
        for s in range(30):
            col = GREEN if s < 20 else ("#ffd000" if s < 26 else RED)
            on = s < cur * 30
            c.create_rectangle(10 + s * 18, 168, 24 + s * 18, 184, fill=col if on else "#1a2a1d", outline="")


if __name__ == "__main__":
    Panel().mainloop()
