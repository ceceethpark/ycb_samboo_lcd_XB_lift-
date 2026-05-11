p = r'c:\Users\thpark\SynologyDrive\6k2jvr_work\prj-stm32ide\vcu\samboo\ycb_samboo_lcd_XB_lift\class\lcd_main_page\lcd_main_page.cpp'
with open(p, 'r', encoding='utf-8') as f:
    c = f.read()

# 단위 레이블(년/개월/일/시간/분/초): CYAN -> WHITE
units = [
    ('DT_X_LYY', '\xeb\x85\x84'),
    ('DT_X_LMO', '\xea\xb0\x9c\xec\x9b\x94'),
    ('DT_X_LDD', '\xec\x9d\xbc'),
    ('DT_X_LHH', '\xec\x8b\x9c\xea\xb0\x84'),
    ('DT_X_LMM', '\xeb\xb6\x84'),
    ('DT_X_LSS', '\xec\xb4\x88'),
]
for xvar, label in units:
    old = f'draw16_string({xvar}, DT_ROW_Y, TFT_CYAN, gBG_COLOR, (char*)"{label}"'
    new = f'draw16_string({xvar}, DT_ROW_Y, TFT_WHITE, gBG_COLOR, (char*)"{label}"'
    c = c.replace(old, new)

# 숫자: TFT_WHITE -> TFT_CYAN (drawNum 람다 안)
c = c.replace(
    'draw16_string(x, DT_ROW_Y, TFT_WHITE, gBG_COLOR, num, 1, 0);',
    'draw16_string(x, DT_ROW_Y, TFT_CYAN,  gBG_COLOR, num, 1, 0);'
)

with open(p, 'w', encoding='utf-8') as f:
    f.write(c)
print('DONE')
