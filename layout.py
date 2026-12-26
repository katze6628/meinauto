#!/usr/bin/env python3
"""Mein Auto: the logo, a status line and one list, filled by app.c."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(os.environ.get('FB') or os.path.join(HERE, '../FruitBasket'), 'sdk/layout'), HERE]
import icon, odd
from phonekit import App, look, ui
from phonekit.ui import LP, bind_text, image, label, list_view, stack

ODD = odd.load(); N = sum(len(v) for _, v in ODD)
app = App(name='Mein Auto', slug='meinauto', glyph='APP_ICON_MAP_SMALL', icon='icon.png', game='01.002.001', version='0.2.1',
          author=os.environ.get('APP_AUTHOR', ''), description='The oddest vehicles in Leonida, delivered in front of you', **look.app_args())
look.use(app, {0: 'Mein Auto', 1: 'Mein Auto'})
status, title = app.text('status'), app.text('title')
LOGO = app.picture(icon.badge(256), 256)


def state(rows, s, t): return {'rows': len(rows), 'texts': {status: s, title: t, **{k: v for i, (a, b) in enumerate(rows) for k, v in ((ui.RowPaths(i).title, a), (ui.RowPaths(i).subtitle, b))}}}
HOME = [('Surprise me', "One you haven't had yet, if there is one"), ('The same again', 'Donk Boomazoom')] + [(g, "%d, you've had %d" % (len(v), (i * 3) % 5)) for i, (g, v) in enumerate(ODD)] + [
    ('Favorites', '4. Press Left on a vehicle to add it'), ('Search', ' '), ('Make it your own', "Register the vehicle you're in. Experimental"), ('Take the last one away', ' '), ('What works on this console', '18 of %d worked so far' % N), ('Get in right away', 'Off'), ('Take the last one away for a new one', 'On'), ('Credits', ' ')]
CARTS = [(v[0], ('Favorite. ' if i == 4 else '') + ('Works. ' if i in (2, 4) else '') + v[1]) for i, v in enumerate(ODD[1][1])]
TRY = [('Stop', '23 tried, 21 of them worked'), ('Works', '21 of %d' % N), ("Didn't work", '2. Press to see which'), ('Forget these results', 'Your favorites stay')]
PREVIEW_STATES = {'home': state(HOME, 'Donk Boomazoom is just ahead of you', 'What shall it be?'), 'list': state(CARTS, 'Bringing Celebration Caddy...', 'Golf carts (%d)' % len(CARTS)),
                  'try': state(TRY, 'Flamingo Bobcat: works', 'What works on this console')}


def menu(logo):
    line = lambda name, text, color, size, m: label(name, ' ', 'WIDGET_SUBHEADER_TEXT', LP(ha='HALIGN_CENTER', m=m), color=color, size=size, binding=bind_text(text))
    return stack('STACK_Menu', [
        image('IMG_Logo', LOGO, LP(logo, logo, ha='HALIGN_CENTER', m=(0, 0, 0, 6)), fill=True),
        line('TXT_Status', status, 'COLOR_PURE_WHITE', look.pt(14), (0, 4, 0, 6)),
        line('TXT_ListTitle', title, look.GRAY, look.pt(13), (0, 0, 0, 14)),
        list_view('LIST_Main', rows=24, row_h=112, chevron=False, adjust=True, sub_color='COLOR_TEXT_LIGHT_EMPHASIS_MEDIUM'),
    ], LP(), padding=0)


@app.screen
def home(): return menu(250)


@app.page(1)        # the same again: Circle on it goes to page 0 (app.c)
def sub(): return menu(250)


if __name__ == '__main__': app.main()
