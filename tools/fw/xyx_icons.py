"""XYX slot 50 uses <width,height,offset> entries and one index per pixel into slot 51."""
import struct

from PIL import Image, ImageDraw

INK, SLATE, WHITE, GOLD, MINT, GREEN, RED = 29, 3, 11, 247, 13, 1, 8
SIZES = ([(14, 14)]*7 + [(24, 24)]*2 + [(32, 32)]*10 + [(132, 104)]*2 +
         [(32, 32)]*6 + [(40, 24)]*2 + [(32, 32), (40, 24), (32, 32), (32, 32)])


def sprites(data):
    start = 12 * len(SIZES)
    for i, (w, h) in enumerate(SIZES):
        if struct.unpack_from("<III", data, 12*i) != (w, h, start):
            raise ValueError(f"Wrong XYX icon layout at {i}")
        yield i, start, w, h
        start += w*h
    if start != len(data):
        raise ValueError("Wrong XYX icon bank size")


def symbol(i, w, h):
    tile = Image.new("L", (w, h))
    d = ImageDraw.Draw(tile)
    rect, oval = d.rounded_rectangle, d.ellipse
    # Opaque outlines survive bright skies, white details survive dark interiors.
    if i in (7, 8, 15, 25):
        n = w//2
        rect((1, 1, w-2, h-2), n if i != 25 else 6, INK, WHITE, 2)
        if i == 7:
            for x in (7, 14):
                d.rectangle((x, 7, x+2, 16), GOLD)
        else:
            d.polygon([(n-3, 6), (w-6, n), (n-3, h-6)], GOLD)
    elif 9 <= i <= 14:
        d.rectangle((28, 12, 31, 19), INK)
        d.rectangle((29, 13, 30, 18), WHITE)
        rect((0, 6, 29, 25), 4, INK)
        rect((1, 7, 28, 24), 3, INK, RED if i == 9 else WHITE, 2)
        if i == 9:
            d.rectangle((5, 11, 7, 20), RED)
        elif i == 14:
            d.polygon([(16, 5), (9, 17), (14, 17), (12, 26), (21, 14), (16, 14)], GOLD)
        else:
            for j in range(i-10):
                rect((5+7*j, 11, 10+7*j, 20), 1, GOLD if i == 11 else GREEN)
    elif i == 16:
        rect((9, 3, 22, 12), 3, GOLD, INK, 2)
        rect((1, 7, 30, 27), 4, WHITE, INK, 2)
        oval((8, 9, 23, 24), SLATE, INK, 2)
        oval((12, 13, 19, 20), MINT)
        oval((13, 13, 15, 15), WHITE)
        d.rectangle((24, 11, 27, 13), RED)
    elif i in (17, 18, 24):
        for j in (6, 3, 0):
            rect((1+j, 3+j, 24+j, 21+j), 3, WHITE, INK, 2)
        d.polygon([(4, 18), (10, 10), (14, 15), (17, 12), (22, 18)], SLATE)
        oval((15, 6, 19, 10), GOLD)
        if i != 17:
            rect((16, 15, 31, 30), 4, INK)
            digits(d, "5" if i == 18 else "5S", 24, 23)
    elif i in (19, 20):
        for x, dx in ((0, 1), (w-1, -1)):
            for y, dy in ((0, 1), (h-1, -1)):
                points = [(x+dx*17, y+dy*2), (x+dx*2, y+dy*2), (x+dx*2, y+dy*17)]
                d.line(points, INK, 5)
                d.line(points, RED if i == 19 else GOLD, 3)
    elif 21 <= i <= 23:
        rect((11, 0, 20, 6), 2, GOLD, INK)
        oval((2, 3, 29, 30), INK, WHITE, 2)
        d.arc((5, 6, 26, 27), 268, 343, GOLD, 2)
        digits(d, ("10", "2", "5")[i-21], 16, 17)
    elif i == 26:
        d.polygon([(18, 13), (30, 6), (30, 26), (18, 19)], INK)
        d.polygon([(21, 14), (28, 10), (28, 22), (21, 18)], GOLD)
        rect((1, 6, 22, 26), 4, WHITE, INK, 2)
        oval((6, 11, 16, 21), RED, INK)
    elif i == 29:
        oval((5, 5, 26, 26), WHITE, INK, 2)
        oval((9, 9, 22, 22), RED)
    elif i in (27, 28, 30):
        rect((0, 2, 39, 21), 5, INK, WHITE)
        digits(d, {27: "1080P", 28: "720P", 30: "VGA"}[i], 20, 12)
    elif i == 31:
        d.polygon([(4, 11), (13, 2), (27, 2), (27, 29), (4, 29)], INK)
        d.line([(6, 12), (14, 4), (25, 4), (25, 27), (6, 27), (6, 12)], WHITE, 2)
        for x in (14, 18, 22):
            d.rectangle((x, 6, x+1, 11), GOLD)
        digits(d, "SD", 16, 20)
    else:
        raise ValueError(f"Unsupported status icon {i}")
    return tile


def digits(draw, text, x, y):
    # Three-pixel glyphs at 2x, independent of host fonts.
    rows = {"0": "75557", "1": "26227", "2": "71747", "5": "74717", "7": "71122",
            "8": "75757", "P": "75744", "V": "55552", "G": "74557", "A": "25755",
            "S": "74316", "D": "65556"}
    step = 7 if len(text) == 5 else 8
    x -= (step*(len(text)-1)+6)//2
    for char in text:
        for j, row in enumerate(rows[char]):
            for k in range(3):
                if int(row) & (4 >> k):
                    draw.rectangle((x+k*2, y-5+j*2, x+k*2+1, y-4+j*2), GOLD)
        x += step


def restyle(stock, palette):
    result = bytearray(stock)
    for i, start, w, h in sprites(stock):
        if 7 <= i <= 31:
            pixels = symbol(i, w, h).tobytes()
            if any(palette[4*p+2] != (31 if p else 0) for p in set(pixels)):
                raise ValueError(f"Unexpected XYX palette for icon {i}")
            result[start:start+w*h] = pixels
    return bytes(result)


def preview(data, palette):
    sheet = Image.new("RGB", (480, 480), "#526475")
    colors = []
    for rgb, alpha in struct.iter_unpack("<HH", palette):
        colors.append(((rgb>>11)*255//31, ((rgb>>5)&63)*255//63, (rgb&31)*255//31, alpha*255//31))
    for i, start, w, h in sprites(data):
        if 7 <= i <= 31:
            tile = Image.new("RGBA", (w, h))
            tile.putdata([colors[p] for p in data[start:start+w*h]])
            tile.thumbnail((88, 88))
            if w <= 40:
                tile = tile.resize((w*2, h*2), Image.Resampling.NEAREST)
            x = (i-7)%5*96 + (96-tile.width)//2
            y = (i-7)//5*96 + (96-tile.height)//2
            sheet.paste(tile, (x, y), tile)
    return sheet
