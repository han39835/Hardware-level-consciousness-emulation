#!/usr/bin/env python3
import tkinter as tk
from tkinter import scrolledtext, filedialog
import subprocess, threading, os
import os
os.environ["OPENCV_LOG_LEVEL"] = "ERROR"
import cv2
import shutil

EX = os.path.dirname(os.path.abspath(__file__))
FIG8 = os.path.dirname(EX)
MODELS_DIR = os.path.join(EX, "models")
VIDEO_TILES = os.path.join(EX, "wave_tiles.mkv")
VIDEO_FUNNEL = os.path.join(EX, "wave_sphere.mp4")
VIDEO_SPHERE = os.path.join(EX, "wave_funnel.mp4")
IMAGE = os.path.join(EX, "vlm_3page.png")
VIDEO = os.path.join(EX, "wave_teardrop.mkv")
WAVE_STACKED = os.path.join(FIG8, "funnel", "funnel_3d.png")

def _find_llama():
    p = shutil.which("llama-cli")
    if p:
        return p
    local = os.path.join(EX, "llama-cli")
    if os.path.isfile(local) and os.access(local, os.X_OK):
        return local
    return None

def _find_model():
    if os.path.isdir(MODELS_DIR):
        for f in os.listdir(MODELS_DIR):
            if f.endswith(".gguf") and "mmproj" not in f:
                model = os.path.join(MODELS_DIR, f)
                mp = None
                for g in os.listdir(MODELS_DIR):
                    if g.startswith("mmproj") and g.endswith(".gguf"):
                        mp = os.path.join(MODELS_DIR, g)
                        break
                print(f"[gui] model:  {model}")
                print(f"[gui] mmproj: {mp}")
                return model, mp
    m = os.environ.get("VLM_MODEL")
    mp = os.environ.get("VLM_MMPROJ")
    if m and os.path.isfile(m):
        print(f"[gui] model:  {m} (env)")
        print(f"[gui] mmproj: {mp} (env)")
        return m, mp
    print("[gui] NO GGUF FOUND.")
    print(f"[gui] Put your .gguf + mmproj in: {MODELS_DIR}/")
    return None, None

LLAMA = _find_llama()
MODEL, MMPROJ = _find_model()

VIDS = {"tiles": VIDEO_TILES, "funnel": VIDEO_FUNNEL, "angles": VIDEO_SPHERE}

def run_pipeline():
    import glob
    for f in glob.glob(os.path.join(EX, "frames", "wave_*.ppm")):
        os.remove(f)
    for f in glob.glob(os.path.join(EX, "frames", "funnel_*.ppm")):
        os.remove(f)
    for f in [VIDEO_TILES, VIDEO_FUNNEL, VIDEO_SPHERE, IMAGE]:
        if os.path.isfile(f):
            os.remove(f)

    cmds = [
        f"cd {FIG8} && rm -f wave_*.ppm funnel_*.ppm angle_*.ppm",

        # TILES: non-funnel (pos<1 = single clean frame)
        f"cd {FIG8} && ./camera",
        f"cd {FIG8} && ffmpeg -y -framerate 10 -i wave_%04d.ppm -c:v libx264 -pix_fmt yuv420p {VIDEO_TILES}",
        f"cd {FIG8} && rm -f wave_*.ppm",

        # SPHERE: funnel orbit at el=0.0 (circle)
        f"cd {FIG8} && ./camera --mode funnel --az 0.785 --el 0.0",
        f"cd {FIG8} && ffmpeg -y -framerate 10 -i funnel_%04d.ppm -c:v libx264 -pix_fmt yuv420p {VIDEO_SPHERE}",
        f"cd {FIG8} && rm -f funnel_*.ppm",

        # HALLWAY: funnel orbit at el=0.5
        f"cd {FIG8} && ./camera --mode funnel --el 0.5",
        f"cd {FIG8} && ffmpeg -y -framerate 10 -i funnel_%04d.ppm -c:v libx264 -pix_fmt yuv420p {VIDEO_FUNNEL}",
        f"cd {FIG8} && rm -f funnel_*.ppm",

        # 3-panel static for VLM (el=0.0, three az values)
        f"cd {FIG8} && ./camera --single --mode funnel --az 0.0 --el 0.0 --out angle_a.ppm",
        f"cd {FIG8} && ./camera --single --mode funnel --az 1.0 --el 0.0 --out angle_b.ppm",
        f"cd {FIG8} && ./camera --single --mode funnel --az 2.0 --el 0.0 --out angle_c.ppm",
        f"cd {FIG8} && ffmpeg -y -i angle_a.ppm -i angle_b.ppm -i angle_c.ppm "
        f"-filter_complex \"[0:v]scale=1920:-1[a];[1:v]scale=1920:-1[b];[2:v]scale=1920:-1[c];"
        f"[a][b][c]vstack=inputs=3\" -update 1 {IMAGE}",
        f"cd {FIG8} && rm -f angle_*.ppm",
    ]
    for c in cmds:
        subprocess.run(c, shell=True, capture_output=True)

def ask_vlm(prompt, max_tokens=1024, use_video=False):
    cmd = [LLAMA, "-m", MODEL, "--mmproj", MMPROJ,
        "--image", IMAGE,
        "--image", os.path.join(EX, "exhibit_center.png"),
        "--image", WAVE_STACKED]
    if use_video:
        cmd += ["--video", VIDEO]
    cmd += ["-p", prompt, "-n", str(max_tokens), "--temp", "0"]
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
    out = r.stdout
    idx_prompt = out.rfind("[ Prompt:")
    if idx_prompt > 0:
        out = out[:idx_prompt]
    idx_last_prompt = out.rfind("\n> ")
    if idx_last_prompt > 0:
        out = out[idx_last_prompt+3:]
    return out.strip()

class App:
    def __init__(self):
        self.root = tk.Tk()
        self.root.title("FIGURE8 — Archaeologist")
        self.root.geometry("1920x1080")

        self.prompt = tk.Entry(self.root, font=("monospace", 11))
        self.prompt.pack(side=tk.TOP, fill=tk.X, padx=5, pady=2)
        self.prompt.insert(0, "Describe the 3 panels. What shape does the ring trace?")

        btns = tk.Frame(self.root)
        btns.pack(side=tk.TOP, fill=tk.X, padx=5, pady=2)
        tk.Button(btns, text="Render All", command=self.on_render).pack(side=tk.LEFT, padx=2)
        tk.Button(btns, text="Ask VLM", command=self.on_ask).pack(side=tk.LEFT, padx=2)
        tk.Button(btns, text="Clear", command=lambda: self.response.delete("1.0", tk.END)).pack(side=tk.LEFT, padx=2)
        tk.Button(btns, text="Kill", command=self.on_kill).pack(side=tk.LEFT, padx=2)
        tk.Button(btns, text="Reset View", command=self._reset_view).pack(side=tk.LEFT, padx=2)
        tk.Label(btns, text="Tokens:").pack(side=tk.LEFT, padx=(10,2))
        self.max_tokens = tk.IntVar(value=2048)
        tk.Spinbox(btns, from_=256, to=8192, increment=256, textvariable=self.max_tokens, width=6).pack(side=tk.LEFT, padx=2)
        self.mode = tk.StringVar(value="funnel")
        mode_frame = tk.Frame(btns)
        mode_frame.pack(side=tk.LEFT, padx=(10, 2))
        tk.Radiobutton(mode_frame, text="2D", variable=self.mode, value="tiles", command=self.refresh_image).pack(side=tk.LEFT)
        tk.Radiobutton(mode_frame, text="Hallway", variable=self.mode, value="funnel", command=self.refresh_image).pack(side=tk.LEFT)
        tk.Radiobutton(mode_frame, text="Sphere", variable=self.mode, value="angles", command=self.refresh_image).pack(side=tk.LEFT)
        self.status = tk.Label(self.root, font=("monospace", 9), fg="gray", anchor="w")
        self.status.pack(side=tk.TOP, fill=tk.X, padx=5)
        self.update_status()
        self.checksum = tk.Label(self.root, font=("monospace", 8), fg="gray")
        self.checksum.pack(side=tk.TOP, fill=tk.X)
        self.update_checksum()

        self.pane = tk.PanedWindow(self.root, orient=tk.VERTICAL)
        self.pane.pack(side=tk.TOP, fill=tk.BOTH, expand=True, padx=5, pady=5)
        self.img_label = tk.Label(self.pane)
        self.pane.add(self.img_label, stretch="always")
        self.strip_label = tk.Label(self.pane)
        self.pane.add(self.strip_label, stretch="never")
        self.response = scrolledtext.ScrolledText(self.pane, height=8, font=("monospace", 10))
        self.pane.add(self.response, stretch="never")

        self.cam_az = 0.785
        self.cam_el = 0.0
        self._drag_x = 0
        self._drag_y = 0
        self.img_label.bind("<ButtonPress-1>", self._orbit_start)
        self.img_label.bind("<B1-Motion>", self._orbit_drag)
        self.img_label.bind("<ButtonRelease-1>", self._orbit_snap)
        self.refresh_image()

    def update_status(self):
        import hashlib
        try:
            img_h = hashlib.md5(open(IMAGE, 'rb').read()).hexdigest()[:8]
            vid_h = hashlib.md5(open(VIDEO_FUNNEL, 'rb').read()).hexdigest()[:8]
            self.status.config(text=f"image: {os.path.basename(IMAGE)} [{img_h}]  |  video: {os.path.basename(VIDEO_FUNNEL)} [{vid_h}]")
        except FileNotFoundError:
            self.status.config(text="no assets yet — click Render All")

    def update_checksum(self):
        import hashlib
        try:
            h1 = hashlib.md5(open(IMAGE, 'rb').read()).hexdigest()
            h2 = hashlib.md5(open(VIDEO_FUNNEL, 'rb').read()).hexdigest()
            self.checksum.config(text=f"PNG: {h1}  |  MKV: {h2}")
        except FileNotFoundError:
            self.checksum.config(text="no assets yet")

    def refresh_image(self):
        mode = self.mode.get()
        self.playing = False
        vid = VIDS.get(mode, VIDEO_FUNNEL)
        if not os.path.isfile(vid):
            self.img_label.config(text="Click Render All first")
            return
        self.cap = cv2.VideoCapture(vid)
        self.playing = True
        self._show_frame()

    def _show_frame(self):
        if not self.playing:
            return
        vid = VIDS.get(self.mode.get(), VIDEO_FUNNEL)
        if not hasattr(self, '_cur_vid') or self._cur_vid != vid:
            self.cap = cv2.VideoCapture(vid)
            self._cur_vid = vid
        ret, frame = self.cap.read()
        if not ret:
            self.cap = cv2.VideoCapture(vid)
            ret, frame = self.cap.read()
            if not ret:
                return
        frame = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
        if self.mode.get() == "tiles":
            # Crop the actual rendered region and scale to fill
            frame = frame[:180, :320]
        w = self.img_label.winfo_width() or 1920
        h = self.img_label.winfo_height() or 1080
        frame = cv2.resize(frame, (w, h))
        from PIL import Image, ImageTk
        img = Image.fromarray(frame)
        self.photo = ImageTk.PhotoImage(img)
        self.img_label.config(image=self.photo)
        self.root.after(100, self._show_frame)

    def _orbit_start(self, e):
        if self.mode.get() != "funnel":
            return
        self.playing = False
        self._drag_x = e.x
        self._drag_y = e.y

    def _orbit_drag(self, e):
        if self.mode.get() != "funnel":
            return
        self.cam_az += (e.x - self._drag_x) * 0.01
        self.cam_el += (e.y - self._drag_y) * 0.01
        self.cam_el = max(-1.5, min(1.5, self.cam_el))
        self._drag_x = e.x
        self._drag_y = e.y
        subprocess.run([
            f"{FIG8}/camera", "--single", "--mode", "funnel",
            "--az", str(self.cam_az),
            "--el", str(self.cam_el),
            "--out", f"{EX}/orbit.ppm"
        ], capture_output=True, cwd=FIG8)
        self._show_orbit()

    def _orbit_snap(self, e):
        if os.path.isfile(f"{EX}/orbit.ppm"):
            shutil.copy(f"{EX}/orbit.ppm", f"{EX}/vlm_snapshot.png")

    def _show_orbit(self):
        from PIL import Image, ImageTk
        img = Image.open(f"{EX}/orbit.ppm")
        img = img.resize((960, 540), Image.LANCZOS)
        self.photo = ImageTk.PhotoImage(img)
        self.img_label.config(image=self.photo)

    def on_render(self):
        self.root.after(0, lambda: self.status.config(text="RENDER: WORKING...", fg="orange"))
        self.response.insert(tk.END, "[RENDER] Starting...\n")
        self.response.see(tk.END)
        threading.Thread(target=self.do_render, daemon=True).start()

    def do_render(self):
        run_pipeline()
        self.root.after(0, self._render_done)

    def _render_done(self):
        self.root.after(0, lambda: self.status.config(text="RENDER: DONE", fg="green"))
        self.response.insert(tk.END, "[RENDER] Complete.\n")
        self.refresh_image()

    def on_ask(self):
        prompt = self.prompt.get()
        self.response.insert(tk.END, f"\n> {prompt}\n\n")
        self.response.see(tk.END)
        threading.Thread(target=self.do_ask, args=(prompt,), daemon=True).start()

    def do_ask(self, prompt):
        if not MODEL or not LLAMA:
            msg = "\n[ERROR] "
            if not LLAMA: msg += "llama-cli not found. "
            if not MODEL: msg += "No GGUF. "
            self.root.after(0, lambda: self.response.insert(tk.END, msg + "\n"))
            return
        self.root.after(0, lambda: self.status.config(text="VLM: RUNNING...", fg="orange"))
        self.root.after(0, lambda: self.response.insert(tk.END, f"\n$ llama-cli --image ... -p \"{prompt[:60]}...\"\n\n"))
        threading.Thread(target=self._stream_vlm, args=(prompt,), daemon=True).start()

    def _stream_vlm(self, prompt):
        snap = os.path.join(EX, "vlm_snapshot.png")
        img = snap if os.path.isfile(snap) else IMAGE
        inner = (f"{LLAMA} -m {MODEL} --mmproj {MMPROJ} "
                 f"--image {img} "
                 f"--image {os.path.join(EX, 'exhibit_center.png')} "
                 f"--image {WAVE_STACKED} "
                 f"-p \"{prompt}\" -n {self.max_tokens.get()} --temp 0")
        self.proc = subprocess.Popen(["script", "-qfc", inner, "/dev/null"],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        while True:
            line = self.proc.stdout.readline()
            if not line:
                break
            self.root.after(0, lambda l=line: self.response.insert(tk.END, l))
            self.root.after(0, lambda: self.response.see(tk.END))
            if "[ Prompt:" in line:
                break
        self.proc.kill()
        self.proc.wait()
        self.root.after(0, lambda: self.status.config(text="VLM: DONE", fg="green"))

    def on_kill(self):
        if hasattr(self, 'proc') and self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()
            self.root.after(0, lambda: self.status.config(text="VLM: KILLED", fg="red"))
            self.root.after(0, lambda: self.response.insert(tk.END, "\n[KILLED]\n"))

    def _reset_view(self):
        if os.path.isfile(f"{EX}/orbit.ppm"):
            os.remove(f"{EX}/orbit.ppm")
        self.cam_az = 0.785
        self.cam_el = 0.0
        self.refresh_image()

    def run(self):
        self.root.mainloop()

if __name__ == "__main__":
    App().run()
