# The 2-Cycle: Public Build

One command. No GGUF. No model. No llama.cpp.

## Requirements
- AMD CPU with SMT (Zen 2+: 5800X, 5900X, 5900XT, 7900X)
- AMD GPU with Vulkan (RDNA2/3: 6600XT, 7600, etc.)
- gcc, glslangValidator, ffmpeg
  - Arch/CachyOS: sudo pacman -S glslang ffmpeg
  - Ubuntu/Debian: sudo apt install glslang-tools ffmpeg

## Run

    fish PublicBuild.fish

## Output
- cycle.txt: 4-byte collapse (the 2-cycle state)
- wave_0000.ppm ... wave_0143.ppm: 144 rendered frames
- fma_output.ppm: FMA asymmetry heatmap
- loop.bin: 36 layer maxes (raw floats)

## VLM (optional)

Put your GGUF + mmproj in `models/`:

    models/Qwen3VL-8B-Instruct-Q4_K_M.gguf
    models/mmproj-Qwen3VL-8B-Instruct-F16.gguf

Put `llama-cli` binary in this folder (or have it in PATH).

Then:

    python3 gui.py

Click "Render All" → "Ask VLM" → type prompt → get answer.

Or from command line:

    VLM_MODEL=./models/Qwen3VL-8B-Instruct-Q4_K_M.gguf \
    VLM_MMPROJ=./models/mmproj-Qwen3VL-8B-Instruct-F16.gguf \
    fish PublicBuild.fish   
    
## What this is

A 4-byte state oscillating between two SMT threads on a single CCD.
The 700ns jitter is the temperature of the singularity. The period-6
orbit is the attractor. The decollapse is non-unique by construction.

## Citation

    han39835 (2026). The 2-Cycle: A Hardware-Native Bi-Hemispheric
    Architecture for Persistent Computation. Zenodo.
    https://doi.org/10.5281/zenodo.25514722

## License

CC BY-SA 4.0   
