"""Animated preview of the LED matrix, rendered with the firmware's font
(text_layout.h via tools/textbits) and the icon art from src/pages.cpp.

Usage:
  g++ -std=c++17 -O2 tools/textbits.cpp -o tools/textbits
  python3 tools/matrix_gif.py docs/images/matrix-vorschau.gif /tmp/matrix-still.png
"""
import colorsys, os, re, subprocess, sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, '..', 'src')
TEXTBITS = os.path.join(HERE, 'textbits')
W, H, S = 32, 8, 14          # matrix size, pixel pitch in the image
FRAME_MS = 30
TEXT = (255, 245, 190)       # default text colour of the clock

pages = open(f'{SRC}/pages.cpp').read()
icons = {}
for name, rows, main, accent in re.findall(r'/\* (\w+) \*/ \{\{(.*?)\}, (0x[0-9A-Fa-f]+|0), (0x[0-9A-Fa-f]+|0)\}', pages):
    icons[name] = (re.findall(r'"([^"]*)"', rows), int(main, 16), int(accent, 16))
wx = open(f'{SRC}/weather_icons.h').read()
def weather_icon(name):
    body = re.search(name + r'\[\] PROGMEM = \{(.*?)\};', wx, re.S).group(1)
    vals = [int(v, 16) for v in re.findall(r'0x[0-9A-Fa-f]{6}', body)]
    return [vals[r * 9:(r + 1) * 9] for r in range(8)]

def rgb(v): return ((v >> 16) & 255, (v >> 8) & 255, v & 255)

def text_bits(text, small=False):
    out = subprocess.run([TEXTBITS], input=('S ' if small else 'L ') + text + '\n',
                         capture_output=True, text=True).stdout.split('\n')
    width = int(out[0].split()[1])
    return width, out[1:9]

def icon_pixels(name, color=None):
    rows, main, accent = icons[name]
    px = {}
    for y, row in enumerate(rows):
        for x, c in enumerate(row):
            if c == '#': px[(x, y)] = rgb(color or main)
            elif c == '+' and accent: px[(x, y)] = rgb(accent)
    return px

def hsv(h, s, v): return tuple(int(c * 255) for c in colorsys.hsv_to_rgb(h / 255, s / 255, v / 255))

def confetti(t_ms):
    frame = t_ms // 90
    out = {}
    for i in range(6):
        h = ((frame + i * 977) * 2654435761) & 0xFFFFFFFF
        out[((h >> 8) % W, (h >> 16) % H)] = hsv((h >> 24) & 255, 200, 150)
    return out

def scene(text, icon=None, icon_px=None, color=TEXT, small=False, rainbow=False, sparkle=False,
          speed=7, static_ms=1800):
    """Yields frames (dict of lit pixels) like the firmware's message player."""
    width, rows = text_bits(text, small)
    left = 10 if (icon or icon_px) else 0
    area = W - left
    ipx = icon_px or (icon_pixels(*icon) if icon else {})
    y0 = 0
    pps = 6 + speed * 4
    scrolling = width > area
    total = int((area + width) * 1000 / pps) if scrolling else static_ms
    t = 0
    while t < total:
        px = dict(confetti(t)) if sparkle else {}
        px.update(ipx)
        x0 = W - int(t * pps / 1000) if scrolling else left + (area - width) // 2
        hue = (t // 40) & 255
        for y in range(8):
            for x in range(width):
                if rows[y][x] == '1':
                    X = x0 + x
                    if left <= X < W:
                        px[(X, y + y0)] = hsv((hue + X * 8) & 255, 230, 255) if rainbow else color
        yield px
        t += FRAME_MS

def led_image(px):
    img = Image.new('RGB', (W * S + 2 * S, H * S + 2 * S), (12, 12, 14))
    d = ImageDraw.Draw(img)
    for y in range(H):
        for x in range(W):
            c = px.get((x, y))
            cx, cy = S + x * S, S + y * S
            if c:
                glow = tuple(int(v * 0.35) for v in c)
                d.rounded_rectangle([cx, cy, cx + S - 2, cy + S - 2], radius=3, fill=glow)
                d.rounded_rectangle([cx + 2, cy + 2, cx + S - 4, cy + S - 4], radius=2, fill=c)
            else:
                d.rounded_rectangle([cx + 2, cy + 2, cx + S - 4, cy + S - 4], radius=2, fill=(30, 30, 34))
    return img

scenes = [
    scene('Noch 10 Tage bis Weihnachten', icon=('HOURGLASS',)),
    scene('Heute hat Anna Geburtstag! (40)', icon=('CAKE',), sparkle=True),
    scene('Morgen Abholung: Gelbe Tonne', icon=('TRASH', 0xFFD000)),
    scene('Schönen Feierabend!', rainbow=True),
    scene('KW 51', icon=('CALENDAR', 0x50B4FF), small=True),
    scene('Leicht bewölkt · 5°C · gefühlt 2°C · Regen 20 %',
          icon_px={(x, y): rgb(v) for y, r in enumerate(weather_icon('icon_partly_day')) for x, v in enumerate(r) if v}),
]
frames = [led_image(px) for sc in scenes for px in sc]
frames[0].save(sys.argv[1], save_all=True, append_images=frames[1:], duration=FRAME_MS, loop=0,
               optimize=False, disposal=1)
# A still for places where GIFs do not move (first second of the birthday).
stills = list(scene('Heute hat Anna Geburtstag! (40)', icon=('CAKE',), sparkle=True))
led_image(stills[12]).save(sys.argv[2])
print(len(frames), 'frames')
