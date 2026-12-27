from pathlib import Path
import sys

filename = sys.argv[1] if len(sys.argv) > 1 else "smn-home-preview-480x800.ppm"
data = Path(filename).read_bytes()

header = data.split(b"\n", 3)
if len(header) != 4 or header[0] != b"P6":
    raise SystemExit("Invalid PPM file")

width, height = map(int, header[1].split())
pixels = header[3]

if len(pixels) != width * height * 3:
    raise SystemExit("Invalid pixel data")

cols = 60
rows = round(cols * height / width)
rows += rows % 2

def pixel(x, y):
    x = min(width - 1, x)
    y = min(height - 1, y)
    i = (y * width + x) * 3
    return tuple(pixels[i:i+3])

for cy in range(rows // 2):
    line = []

    for x in range(cols):
        sx = int(x * width / cols)
        top = pixel(sx, int(cy * 2 * height / rows))
        bottom = pixel(sx, int((cy * 2 + 1) * height / rows))

        line.append(
            f"\033[38;2;{top[0]};{top[1]};{top[2]}m"
            f"\033[48;2;{bottom[0]};{bottom[1]};{bottom[2]}m▀"
        )

    print("".join(line) + "\033[0m")

print(f"\nSMN Home preview: {width}x{height}")
