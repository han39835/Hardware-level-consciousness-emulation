#!/usr/bin/env fish
# PublicBuild.fish
# The 2-Cycle: reproducible 4-byte collapse on AMD SMT + Vulkan
#
# What this does:
#   1. Checks you have the right tools
#   2. Compiles 3 programs (one per component)
#   3. Runs them on the SMT pair
#   4. Prints the 4-byte result
#
# What you need:
#   - AMD CPU with SMT (Zen 2 or newer: 5800X, 5900X, 5900XT, 7900X, etc.)
#   - AMD GPU with Vulkan (any RDNA2 or RDNA3: 6600XT, 7600, etc.)
#   - gcc, glslangValidator, ffmpeg
#     Arch/CachyOS:  sudo pacman -S glslang ffmpeg
#     Ubuntu/Debian: sudo apt install glslang-tools ffmpeg
#
# No GGUF. No model. No llama.cpp. Just the plate and the silicon.
#
# Run:  fish PublicBuild.fish

# ─────────────────────────────────────────────
# 0. FIND OURSELVES
# ─────────────────────────────────────────────
set DIR (dirname (status -f))
cd $DIR

echo ""
echo "═══ 0. CHECK ═══"

# Make sure the tools exist
for dep in gcc glslangValidator ffmpeg
    if not command -q $dep
        echo "MISSING: $dep"
        echo "  Arch:     sudo pacman -S (string replace -e 'glslang' 'glslang' $dep)"
        echo "  Ubuntu:   sudo apt install (string replace -e 'glslangValidator' 'glslang-tools' $dep)"
        exit 1
    end
end

# Make sure plate_data.bin exists (the input)
if not test -f plate_data.bin
    echo "MISSING: plate_data.bin (590 KB, the input plate)"
    exit 1
end

# Make sure we have an AMD GPU
vulkaninfo --summary 2>/dev/null | grep -i "amd" > /dev/null
if test $status -ne 0
    echo "WARNING: No AMD GPU detected. Vulkan may not work."
end

echo "deps ok"
echo ""

# ─────────────────────────────────────────────
# 1. COMPILE (all on core 1 — P21: build at half step)
# ─────────────────────────────────────────────
echo "═══ 1. COMPILE ═══"

# 1a. Right hemisphere shader (the wave renderer)
taskset -c 1 glslangValidator -V -o wave.comp.spv wave.comp
echo "  wave.comp.spv ✓"

# 1b. Right hemisphere binary (renders 144 frames on the GPU)
taskset -c 1 gcc -O2 -o camera camera.c -lvulkan -lm
echo "  camera ✓"

# 1c. Left hemisphere shader (the collapse compute)
taskset -c 1 glslangValidator -V -o left/left.comp.spv left/left.comp
echo "  left/left.comp.spv ✓"

# 1d. Left hemisphere binary (the 4-byte collapse)
taskset -c 1 gcc -O2 -o left/left left/left.c -lvulkan
echo "  left/left ✓"

# 1e. FMA bench (measures the 700ns asymmetry)
taskset -c 1 gcc -O2 -o fma_bench fma_bench.c -lpthread -lm
echo "  fma_bench ✓"

# 1f. Copy shader where left.c looks for it
cp left/left.comp.spv .

echo "compile done"
echo ""

# ─────────────────────────────────────────────
# 2. RUN (all on SMT pair 1,13 — the 5050)
# ─────────────────────────────────────────────
echo "═══ 2. RUN ═══"
echo ""
echo "  Left hemisphere (collapse → 4-byte):"
taskset -c 1,13 ./left/left
echo ""

echo "  Right hemisphere (render → 144 frames):"
taskset -c 1,13 ./camera
echo ""

echo "  FMA bench (700ns measurement):"
taskset -c 1,13 ./fma_bench
echo ""

# ─────────────────────────────────────────────
# 3. RESULTS
# ─────────────────────────────────────────────
echo "═══ 3. RESULTS ═══"
echo ""
echo "  4-byte collapse:  (xxd -p cycle.txt)"
echo "  36 layer maxes:   loop.bin (raw floats)"
echo "  144 frames:       wave_0000.ppm ... wave_0143.ppm"
echo "  FMA heatmap:      fma_output.ppm"
echo ""

# ─────────────────────────────────────────────
# 4. VLM (optional — only if you have a GGUF)
# ─────────────────────────────────────────────
echo "═══ 4. VLM (optional) ═══"

if set -q VLM_MODEL
    if test -f $VLM_MODEL
        set mmproj (find (dirname $VLM_MODEL) -name "mmproj*" | head -1)
        if test -n $mmproj
            # Stack 144 frames into one 12x12 image
            ffmpeg -y -i wave_%04d.ppm -vf "scale=320:180,tile=12x12" wave_stacked.png 2>/dev/null
            echo "  wave_stacked.png created (12x12, 144 frames)"
            echo ""
            echo "  Asking VLM: 'What shape does the brightness trace form?'"
            echo ""
            # Find llama-cli (user's build)
            set llama (find ~/bin -name "llama-cli" -type f 2>/dev/null | head -1)
            if test -n $llama
                $llama -m $VLM_MODEL --mmproj $mmproj \
                    -ngl 0 -t 2 \
                    --image wave_stacked.png \
                    -p "Ignore the tiles. What shape does the BRIGHTNESS TRACE across all tiles form? One word." \
                    -n 37 --temp 0
            else
                echo "  llama-cli not found. Install llama.cpp with Vulkan."
            end
        else
            echo "  No mmproj found next to model. Skipping VLM."
        end
    else
        echo "  VLM_MODEL not found: $VLM_MODEL"
    end
else
    echo "  Skipped. To enable:"
    echo "    VLM_MODEL=/path/to/Qwen3VL-8B.gguf fish PublicBuild.fish"
end

echo ""
echo "═══ DONE ═══"
echo ""
echo "  The 4-byte is in cycle.txt."
echo "  The 144 frames are in wave_*.ppm."
echo "  The FMA number is in fma_output.ppm."
echo ""
echo "  DOI: 10.5281/zenodo.25574610"
echo "  Repo: github.com/han39835/Hardware-level-consciousness-emulation"
echo "  License: CC BY-SA 4.0"
echo ""
