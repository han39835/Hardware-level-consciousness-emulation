#!/usr/bin/env fish
set -l FIG8 ~/bin/figure8
cd $FIG8
set -e fish_glob
echo "=== CLEAN ==="
rm -f wave_*.ppm funnel_*.ppm angle_*.ppm *.spv left/*.spv
rm -f exhibit/wave_tiles.mkv exhibit/wave_funnel.mp4 exhibit/wave_sphere.mp4 exhibit/vlm_3page.png
echo "clean OK"

echo "=== COMPILE ==="
glslangValidator -V -o wave.comp.spv wave.comp; or begin; echo "wave.comp FAIL"; exit 1; end
glslangValidator -V -o wave_funnel.comp.spv wave_funnel.comp; or begin; echo "wave_funnel FAIL"; exit 1; end
glslangValidator -V -o left/left.comp.spv left/left.comp; or begin; echo "left FAIL"; exit 1; end
gcc -O2 -o left/left left/left.c -lvulkan; or begin; echo "left FAIL"; exit 1; end
gcc -O2 -o camera camera.c -lvulkan -lm; or begin; echo "camera FAIL"; exit 1; end
gcc -O2 -o fma_bench fma_bench.c -lpthread -lm; or begin; echo "fma_bench FAIL"; exit 1; end
echo "compile OK"

echo "=== COLLAPSE (7600) ==="
taskset -c 1,13 ./left/left; or begin; echo "left FAIL"; exit 1; end
cp left/plate_data.bin plate_data.bin
echo "collapse OK"

echo "=== RENDER 2D (6600) ==="
taskset -c 1,13 ./camera; or begin; echo "camera FAIL"; exit 1; end
ffmpeg -y -framerate 10 -i wave_%04d.ppm -c:v libx264 -pix_fmt yuv420p exhibit/wave_tiles.mkv 2>/dev/null
rm -f wave_*.ppm
echo "2D OK"

echo "=== RENDER SPHERE (6600) ==="
taskset -c 1,13 ./camera --mode funnel --az 0.785 --el 0.0; or begin; echo "sphere FAIL"; exit 1; end
ffmpeg -y -framerate 10 -i funnel_%04d.ppm -c:v libx264 -pix_fmt yuv420p exhibit/wave_funnel.mp4 2>/dev/null
rm -f funnel_*.ppm
echo "sphere OK"

echo "=== RENDER HALLWAY (6600) ==="
taskset -c 1,13 ./camera --mode funnel --el 0.5; or begin; echo "hallway FAIL"; exit 1; end
ffmpeg -y -framerate 10 -i funnel_%04d.ppm -c:v libx264 -pix_fmt yuv420p exhibit/wave_sphere.mp4 2>/dev/null
rm -f funnel_*.ppm
echo "hallway OK"

echo "=== VLM PANEL ==="
./camera --single --mode funnel --az 0.0 --el 0.0 --out angle_a.ppm
./camera --single --mode funnel --az 1.0 --el 0.0 --out angle_b.ppm
./camera --single --mode funnel --az 2.0 --el 0.0 --out angle_c.ppm
ffmpeg -y -i angle_a.ppm -i angle_b.ppm -i angle_c.ppm -filter_complex "[0:v]scale=1920:-1[a];[1:v]scale=1920:-1[b];[2:v]scale=1920:-1[c];[a][b][c]vstack=inputs=3" -update 1 exhibit/vlm_3page.png 2>/dev/null
rm -f angle_*.ppm
echo "panel OK"

echo "=== GUI ==="
python3 exhibit/gui.py   
