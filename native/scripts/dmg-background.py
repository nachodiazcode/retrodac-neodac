#!/usr/bin/env python3
"""Genera el fondo de la ventana del instalador DMG de Nostalgic (1x y 2x)."""
import random
import sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

W, H = 660, 420
CREAM, MUTED, ACCENT, AMBER = "#f3ead6", "#9c9a88", "#d7f4a1", "#e9b872"
DIDOT = "/System/Library/Fonts/Supplemental/Didot.ttc"
AVENIR = "/System/Library/Fonts/Avenir Next.ttc"
# Centros de los iconos; deben coincidir con make-dmg.sh.
APP_X, APPS_X, ICON_Y = 165, 495, 215


def render(scale):
    s = lambda v: int(round(v * scale))
    size = (s(W), s(H))

    # Fondo: degradado cálido de arriba a abajo.
    img = Image.new("RGB", size)
    top, bottom = (24, 21, 16), (11, 15, 12)
    grad = ImageDraw.Draw(img)
    for y in range(size[1]):
        t = y / size[1]
        grad.line((0, y, size[0], y), fill=tuple(int(a + (b - a) * t) for a, b in zip(top, bottom)))

    # Halos de luz: ámbar arriba a la izquierda, menta abajo a la derecha.
    glow = Image.new("RGB", size, (0, 0, 0))
    g = ImageDraw.Draw(glow)
    g.ellipse((s(-120), s(-200), s(320), s(160)), fill=(70, 50, 22))
    g.ellipse((s(420), s(250), s(820), s(560)), fill=(34, 52, 30))
    img = ImageChops.add(img, glow.filter(ImageFilter.GaussianBlur(s(110))))

    # Grano de película muy sutil.
    rnd = random.Random(7)
    noise = Image.new("L", size)
    noise.putdata([rnd.randint(0, 255) for _ in range(size[0] * size[1])])
    noise = noise.filter(ImageFilter.GaussianBlur(0.4 * scale))
    img = Image.blend(img, Image.merge("RGB", (noise, noise, noise)), 0.035)

    # Viñeta.
    mask = Image.new("L", size, 0)
    ImageDraw.Draw(mask).rounded_rectangle((s(-40), s(-40), s(W + 40), s(H + 40)), radius=s(200), fill=255)
    mask = mask.filter(ImageFilter.GaussianBlur(s(70)))
    img = Image.composite(img, Image.new("RGB", size, (6, 8, 6)), mask)

    d = ImageDraw.Draw(img)
    eyebrow = ImageFont.truetype(AVENIR, s(9.5), index=2)
    title = ImageFont.truetype(DIDOT, s(44), index=1)
    body = ImageFont.truetype(AVENIR, s(12), index=5)
    note = ImageFont.truetype(AVENIR, s(10.5), index=7)

    d.text((s(W / 2), s(34)), "   ".join("REPRODUCTOR PARA MAC"), font=eyebrow, fill=AMBER, anchor="mm")
    d.text((s(W / 2), s(74)), "Nostalgic", font=title, fill=CREAM, anchor="mm")
    # Ornamento bajo el título.
    for x0, x1 in ((W / 2 - 70, W / 2 - 12), (W / 2 + 12, W / 2 + 70)):
        d.line((s(x0), s(108), s(x1), s(108)), fill="#5b5440", width=max(1, s(1)))
    d.ellipse((s(W / 2 - 3), s(105), s(W / 2 + 3), s(111)), fill=AMBER)

    # Tarjetas color papel con sombra suave; Finder dibuja las etiquetas en negro.
    shadow = Image.new("L", size, 0)
    sd = ImageDraw.Draw(shadow)
    cards = [(cx - 96, 136, cx + 96, 316) for cx in (APP_X, APPS_X)]
    for x0, y0, x1, y1 in cards:
        sd.rounded_rectangle((s(x0), s(y0 + 10), s(x1), s(y1 + 14)), radius=s(22), fill=170)
    shadow = shadow.filter(ImageFilter.GaussianBlur(s(14)))
    img = Image.composite(Image.new("RGB", size, (0, 0, 0)), img, shadow)
    d = ImageDraw.Draw(img)
    for x0, y0, x1, y1 in cards:
        d.rounded_rectangle((s(x0), s(y0), s(x1), s(y1)), radius=s(22), fill="#efe7d3")
        d.rounded_rectangle((s(x0 + 5), s(y0 + 5), s(x1 - 5), s(y1 - 5)), radius=s(18),
                            outline="#d9ceb4", width=max(1, s(1)))

    # Flecha: puntos que crecen hacia Aplicaciones y punta fina.
    y = s(ICON_Y)
    xs = [281 + i * 13 for i in range(7)]
    for i, x in enumerate(xs):
        r = 1.6 + i * 0.35
        d.ellipse((s(x - r), y - s(r), s(x + r), y + s(r)), fill=ACCENT)
    tip = 386
    d.line((s(tip - 12), s(ICON_Y - 9), s(tip), s(ICON_Y)), fill=ACCENT, width=s(2.6), joint="curve")
    d.line((s(tip - 12), s(ICON_Y + 9), s(tip), s(ICON_Y)), fill=ACCENT, width=s(2.6), joint="curve")

    d.text((s(W / 2), s(358)), "Arrastra Nostalgic a la carpeta Aplicaciones", font=body, fill=CREAM, anchor="mm")
    d.text((s(W / 2), s(380)), "Después ábrela desde Aplicaciones o Launchpad", font=note, fill=MUTED, anchor="mm")
    return img


out = sys.argv[1] if len(sys.argv) > 1 else "background"
render(1).save(f"{out}.png", dpi=(72, 72))
render(2).save(f"{out}@2x.png", dpi=(144, 144))
