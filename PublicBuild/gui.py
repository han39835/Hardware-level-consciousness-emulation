#!/usr/bin/env python3
import tkinter as tk
from tkinter import scrolledtext, filedialog
import subprocess, threading, os
import cv2

import shutil

EX = os.path.dirname(os.path.abspath(__file__))
FIG8 = os.path.dirname(EX)
MODELS_DIR = os.path.join(EX, "models")

def _find_llama():
    """Find llama-cli. PATH first, then local."""
    p = shutil.which("llama-cli")
    if p:
        return p
    local = os.path.join(EX, "llama-cli")
    if os.path.isfile(local) and os.access(local, os.X_OK):
        return local
    return None

def _find_model():
    """Find GGUF + mmproj. Repo models/ dir first, then env, then common paths."""
    # 1. ./models/ (the repo path — "I can only see the repo")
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
    # 2. Env var
    m = os.environ.get("VLM_MODEL")
    mp = os.environ.get("VLM_MMPROJ")
    if m and os.path.isfile(m):
        print(f"[gui] model:  {m} (env)")
        print(f"[gui] mmproj: {mp} (env)")
        return m, mp
    # 3. Not found
    print("[gui] NO GGUF FOUND.")
    print(f"[gui] Put your .gguf + mmproj in: {MODELS_DIR}/")
    print("[gui] Or set: VLM_MODEL=/path/to/model.gguf VLM_MMPROJ=/path/to/mmproj.gguf")
    return None, None

LLAMA = _find_llama()
MODEL, MMPROJ = _find_model()
IMAGE = os.path.join(EX, "vlm_3page.png")
VIDEO = os.path.join(EX, "wave_teardrop.mkv")
WAVE_STACKED = os.path.join(EX, "wave_stacked.png")

def run_pipeline():
    """Render + package (camera + ffmpeg)"""
    cmds = [
        f"cd {FIG8} && ./camera",
        f"cd {FIG8} && ffmpeg -y -framerate 10 -i wave_%04d.ppm -c:v ffv1 {VIDEO}",
        f"cd {FIG8} && ffmpeg -y -i wave_%04d.ppm -vf \"select='not(mod(n,5))',crop=180:180:70:0,scale=128:128,tile=29x1\" -update 1 {os.path.join(EX,'exhibit_center.png')}",
        f"cd {FIG8} && ffmpeg -y -i {os.path.join(EX,'exhibit_center.png')} -i {os.path.join(EX,'frames/wave_0036.ppm')} -i {os.path.join(EX,'frames/wave_0072.ppm')} -filter_complex \"[0:v]scale=1920:-1[a];[1:v]scale=1920:-1[b];[2:v]scale=1920:-1[c];[a][b][c]vstack=inputs=3\" -update 1 {IMAGE}",
        f"cd {FIG8} && ffmpeg -y -framerate 10 -i wave_%04d.ppm -vf \"scale=960:-1:flags=lanczos,split[a][b];[a]palettegen[p];[b][p]paletteuse\" -loop 0 {os.path.join(EX,'flipbook.gif')}",
        f"cd {FIG8} && ffmpeg -y -i wave_%04d.ppm -vf \"scale=320:180,tile=12x12\" {WAVE_STACKED}",
        f"cd {FIG8} && mv wave_*.ppm {os.path.join(EX,'frames')}/",
    ]
    for c in cmds:
        subprocess.run(c, shell=True, capture_output=True)
        pass


"""Run llama-cli with the prompt, return response text"""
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
    # Find the response: it's everything after the last "> " line
    # and before the "[ Prompt:" stats line
    idx_prompt = out.rfind("[ Prompt:")
    if idx_prompt > 0:
        out = out[:idx_prompt]
    # Find the last "> " (the user's prompt echo)
    idx_last_prompt = out.rfind("\n> ")
    if idx_last_prompt > 0:
        out = out[idx_last_prompt+3:]
    return out.strip()

class App:
    def __init__(self):
        self.root = tk.Tk()
        self.root.title("FIGURE8 — Archaeologist")
        self.root.geometry("1920x1080")

        # prompt entry (top)
        self.prompt = tk.Entry(self.root, font=("monospace", 11))
        self.prompt.pack(side=tk.TOP, fill=tk.X, padx=5, pady=2)
        self.prompt.insert(0, "Describe the 3 panels. What shape does the ring trace?")

        # buttons
        btns = tk.Frame(self.root)
        btns.pack(side=tk.TOP, fill=tk.X, padx=5, pady=2)
        tk.Button(btns, text="Render All", command=self.on_render).pack(side=tk.LEFT, padx=2)
        tk.Button(btns, text="Ask VLM", command=self.on_ask).pack(side=tk.LEFT, padx=2)
        tk.Button(btns, text="Clear", command=lambda: self.response.delete("1.0", tk.END)).pack(side=tk.LEFT, padx=2)
        tk.Button(btns, text="Kill", command=self.on_kill).pack(side=tk.LEFT, padx=2)
        tk.Label(btns, text="Tokens:").pack(side=tk.LEFT, padx=(10,2))
        self.max_tokens = tk.IntVar(value=2048)
        tk.Spinbox(btns, from_=256, to=8192, increment=256, textvariable=self.max_tokens, width=6).pack(side=tk.LEFT, padx=2)
        self.use_video = tk.BooleanVar(value=False)
        tk.Checkbutton(btns, text="Use Video", variable=self.use_video).pack(side=tk.LEFT, padx=5)
        self.view_mode = tk.BooleanVar(value=True)
        tk.Checkbutton(btns, text="View Media", variable=self.view_mode, command=self.refresh_image).pack(side=tk.LEFT, padx=5)
        self.status = tk.Label(self.root, font=("monospace", 9), fg="gray", anchor="w")
        self.status.pack(side=tk.TOP, fill=tk.X, padx=5)
        self.update_status()
        # checksum label
        self.checksum = tk.Label(self.root, font=("monospace", 8), fg="gray")
        self.checksum.pack(side=tk.TOP, fill=tk.X)
        self.update_checksum()

        # paned window (draggable divider)
        self.pane = tk.PanedWindow(self.root, orient=tk.VERTICAL)
        self.pane.pack(side=tk.TOP, fill=tk.BOTH, expand=True, padx=5, pady=5)

        # image (top pane) — video
        self.img_label = tk.Label(self.pane)
        self.pane.add(self.img_label, stretch="always")

        # strip (side view) — static
        self.strip_label = tk.Label(self.pane)
        self.pane.add(self.strip_label, stretch="never")

        # response (bottom pane)
        self.response = scrolledtext.ScrolledText(self.pane, height=8, font=("monospace", 10))
        self.pane.add(self.response, stretch="never")

        self.refresh_image()

    def update_status(self):
        import hashlib
        img_h = hashlib.md5(open(IMAGE, 'rb').read()).hexdigest()[:8]
        vid_h = hashlib.md5(open(VIDEO, 'rb').read()).hexdigest()[:8]
        self.status.config(text=f"image: {os.path.basename(IMAGE)} [{img_h}]  |  video: {os.path.basename(VIDEO)} [{vid_h}]")

    def update_checksum(self):
        import hashlib
        h1 = hashlib.md5(open(IMAGE, 'rb').read()).hexdigest()
        h2 = hashlib.md5(open(VIDEO, 'rb').read()).hexdigest()
        self.checksum.config(text=f"PNG: {h1}  |  MKV: {h2}")

    def refresh_image(self):
        from PIL import Image, ImageTk
        if self.view_mode.get():
            # video mode
            self.cap = cv2.VideoCapture(VIDEO)
            self.playing = True
            self._show_frame()
        else:
            # image mode: show the EXACT file the VLM reads
            self.playing = False
            img = Image.open(IMAGE)
            w = self.img_label.winfo_width() or 1180
            if img.width > w and w > 10:
                scale = img.width // w
                img = img.resize((max(1, img.width // scale), max(1, img.height // scale)), Image.LANCZOS)
            self.photo = ImageTk.PhotoImage(img)
            self.img_label.config(image=self.photo)

    def _show_frame(self):
        if not self.playing:
            return
        ret, frame = self.cap.read()
        if not ret:
            self.cap = cv2.VideoCapture(VIDEO)
            ret, frame = self.cap.read()
            if not ret:
                return
        frame = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)
        frame = cv2.resize(frame, (960, 540))
        from PIL import Image, ImageTk
        img = Image.fromarray(frame)
        self.photo = ImageTk.PhotoImage(img)
        self.img_label.config(image=self.photo)
        self.root.after(100, self._show_frame)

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
            if not LLAMA: msg += "llama-cli not found. Install llama.cpp or put the binary in this folder. "
            if not MODEL: msg += "No GGUF. Put it in ./models/ or set VLM_MODEL. "
            self.root.after(0, lambda: self.response.insert(tk.END, msg + "\n"))
            return
        if not MODEL:
            self.root.after(0, lambda: self.response.insert(tk.END, "\n[ERROR] No GGUF found. See console output above.\n"))
            return
        self.root.after(0, lambda: self.status.config(text="VLM: RUNNING...", fg="orange"))
        self.root.after(0, lambda: self.response.insert(tk.END, f"\n$ llama-cli --image ... -p \"{prompt[:60]}...\"\n\n"))
        threading.Thread(target=self._stream_vlm, args=(prompt,), daemon=True).start()

    def _stream_vlm(self, prompt):
        inner = f"{LLAMA} -m {MODEL} --mmproj {MMPROJ} --image {IMAGE} --image {os.path.join(EX, 'exhibit_center.png')} --image {WAVE_STACKED} -p \"{prompt}\" -n {self.max_tokens.get()} --temp 0"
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

    def run(self):
        self.root.mainloop()

if __name__ == "__main__":
    App().run()
