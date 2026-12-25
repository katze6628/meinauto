"""logo.png -> icon.png, the home screen icon. layout.py takes the round logo for the top of the app from here too."""
import os
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__))
CX, CY, R = 613, 588, 545      # the ring in logo.png


def crop(r): return Image.open(os.path.join(HERE, 'logo.png')).convert('RGB').crop((CX - r, CY - r, CX + r, CY + r))


def icon(size=512): return crop(575).resize((size, size), Image.LANCZOS)


def badge(size=512):           # the ring and what's in it, nothing around it
    im = crop(R).convert('RGBA'); m = Image.new('L', im.size, 0); ImageDraw.Draw(m).ellipse((4, 4, 2 * R - 5, 2 * R - 5), fill=255)
    im.putalpha(m); return im.resize((size, size), Image.LANCZOS)


if __name__ == '__main__': icon().save(os.path.join(HERE, 'icon.png'))
