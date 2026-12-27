import math

W, H = 540, 960
pixels = bytearray()

def glow(x, y, cx, cy, sx, sy):
    dx = (x - cx) / sx
    dy = (y - cy) / sy
    return math.exp(-1.6 * (dx * dx + dy * dy))

for py in range(H):
    y = py / (H - 1)

    for px in range(W):
        x = px / (W - 1)

        r = 3.0 + 5.0 * y
        g = 7.0 + 7.0 * y
        b = 25.0 + 18.0 * y

        a = glow(x, y, 0.78, 0.25, 0.34, 0.35)
        r += 4 * a
        g += 38 * a
        b += 130 * a

        a = glow(x, y, 0.83, 0.78, 0.35, 0.30)
        r += 52 * a
        g += 15 * a
        b += 105 * a

        a = glow(x, y, 0.12, 0.75, 0.30, 0.30)
        r += 3 * a
        g += 35 * a
        b += 105 * a

        curves = [
            (0.14 + 0.52*x + 0.12*math.sin(x*5.0 + 0.4),
             0.052, (10, 95, 245)),
            (0.56 + 0.20*x + 0.11*math.sin(x*5.4 + 2.0),
             0.044, (0, 135, 255)),
            (0.89 - 0.30*x + 0.08*math.sin(x*5.8 + 1.0),
             0.047, (135, 65, 255)),
        ]

        for curve, width, color in curves:
            d = abs(y - curve)

            broad = math.exp(-((d / width) ** 2)) * 0.42
            edge = math.exp(-(((d - 0.018) / 0.009) ** 2)) * 0.60
            strength = broad + edge

            r += color[0] * strength
            g += color[1] * strength
            b += color[2] * strength

        noise = (((px * 73856093) ^ (py * 19349663)) & 255)
        noise = (noise - 128) / 500.0

        values = (r + noise, g + noise, b + noise)

        pixels.extend(
            max(0, min(255, int(v)))
            for v in values
        )

with open("smn-wallpaper.ppm", "wb") as f:
    f.write(f"P6\n{W} {H}\n255\n".encode())
    f.write(pixels)

print(f"SMN AURORA WALLPAPER: {W}x{H}")
print(f"Size: {len(pixels)} bytes")
