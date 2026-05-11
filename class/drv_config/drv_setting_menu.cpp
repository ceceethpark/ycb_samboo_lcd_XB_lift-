#include "extern.h"
#include "drv_setting_menu.h"

/* ── 화면 레이아웃 (ILI9488 480×320) ── */
#define SM_TITLE_H      36
#define SM_TITLE_BG     ((uint16_t)0x0010)
#define SM_LIST_Y       (SM_TITLE_H + 8)
#define SM_ITEM_H       58
#define SM_LABEL_X      12
#define SM_VAL_X        280
#define SM_BAR_X        SM_VAL_X
#define SM_BAR_END_X    468
#define SM_BAR_W        (SM_BAR_END_X - SM_BAR_X)
#define SM_BAR_H        4
#define SM_HINT_Y       290

#define SM_TRI_X        0
#define SM_TRI_W        8

/* ── 항목 정의 ── */
const DrvMenuItem DrvSettingMenu::_items[DrvSettingMenu::ITEM_COUNT] = {
    /* label             min      max    step   isInt */
    {"총누적시간",     0.0f,   0.0f,  0.0f, true  },  /* idx=0: 특수 항목 */
    {"브레이크(ms)",  50.0f, 500.0f, 10.0f, true  },
    {"엑셀(sec)",      0.1f,   5.0f,  0.1f, false },
    {"디셀(sec)",      0.1f,   5.0f,  0.1f, false },
    {"Expo",          0.1f,   4.0f,  0.1f, false },
    {"FET임계(°C)",    50.0f, 120.0f,  5.0f, true  },
    {"모터임계(°C)",  50.0f, 120.0f,  5.0f, true  },
    {"과전류임계(A)", 10.0f, 100.0f,  5.0f, true  },
    {"모터1역방향",   0.0f,   1.0f,  1.0f, true  },
    {"모터2역방향",   0.0f,   1.0f,  1.0f, true  },
    {"크루즈속도",  100.0f,1000.0f, 50.0f, true  },
    {"전진비율(%)",       10.0f, 100.0f,  5.0f, true  },
    {"후진비율(%)",       10.0f, 100.0f,  5.0f, true  },
    {"리미터오프셋(%)",   0.0f, 100.0f,   5.0f, true  },
    {"충전경고전압(V)",  22.0f,  25.0f,   0.1f, false },
    {"저전압경보(sec)",  10.0f, 120.0f,  10.0f, true  },
};

DrvSettingMenu::DrvSettingMenu()
    : _cursor(0), _dirty(false), _exit(false), _saved(false), _initDone(false)
{}

void DrvSettingMenu::enter() {
    _edit      = pDataClass->drvCfg;   /* 현재 설정 복사 */
    _cursor    = 0;
    _scrollTop = 0;
    _dirty     = false;
    _exit      = false;
    _saved     = false;
    _initDone  = false;
}

/* ── 값 접근 헬퍼 ── */
float DrvSettingMenu::_getVal(int idx) const {
    switch (idx) {
        case 0:  return (float)pDataClass->totalDriveTimeSec; /* 누적시간(초) */
        case 1:  return (float)_edit.brake_delay_ms;
        case 2:  return _edit.accel_sec;
        case 3:  return _edit.decel_sec;
        case 4:  return _edit.expo;
        case 5:  return _edit.max_fet_temp;
        case 6:  return _edit.max_motor_temp;
        case 7:  return _edit.max_current;
        case 8:  return _edit.motor1_reverse;
        case 9:  return _edit.motor2_reverse;
        case 10: return _edit.cruise_speed;
        case 11: return _edit.fwd_ratio;
        case 12: return _edit.rev_ratio;
        case 13: return _edit.limiter_offset;
        case 14: return _edit.charge_warn_volt;
        case 15: return _edit.low_batt_alarm_sec;
        default: return 0.0f;
    }
}
void DrvSettingMenu::_setVal(int idx, float v) {
    switch (idx) {
        case 0:  /* 총누적시간: changeValue()에서 직접 처리 */ break;
        case 1:  _edit.brake_delay_ms = (uint16_t)(v + 0.5f); break;
        case 2:  _edit.accel_sec      = v; break;
        case 3:  _edit.decel_sec      = v; break;
        case 4:  _edit.expo           = v; break;
        case 5:  _edit.max_fet_temp   = v; break;
        case 6:  _edit.max_motor_temp = v; break;
        case 7:  _edit.max_current    = v; break;
        case 8:  _edit.motor1_reverse = v; break;
        case 9:  _edit.motor2_reverse = v; break;
        case 10: _edit.cruise_speed   = v; break;
        case 11: _edit.fwd_ratio          = v; break;
        case 12: _edit.rev_ratio          = v; break;
        case 13: _edit.limiter_offset     = v; break;
        case 14: _edit.charge_warn_volt   = v; break;
        case 15: _edit.low_batt_alarm_sec = v; break;
    }
}

/* ── 커서 이동 ── */
void DrvSettingMenu::moveCursor(int dir) {
    int prev = _cursor;
    _cursor += dir;
    if (_cursor < 0)            _cursor = ITEM_COUNT - 1;
    if (_cursor >= ITEM_COUNT)  _cursor = 0;
    if (_cursor == prev) return;

    /* 스크롤 조정 */
    int prevScrollTop = _scrollTop;
    if (_cursor < _scrollTop)
        _scrollTop = _cursor;
    else if (_cursor >= _scrollTop + VISIBLE_COUNT)
        _scrollTop = _cursor - VISIBLE_COUNT + 1;

    if (_scrollTop != prevScrollTop) {
        /* 스크롤 변경 → 전체 목록 재그리기 */
        for (int i = _scrollTop; i < _scrollTop + VISIBLE_COUNT && i < ITEM_COUNT; i++)
            _drawItem(i, i == _cursor);
    } else {
        /* 스크롤 유지 → 이전/현재 항목만 갱신 */
        if (prev >= _scrollTop && prev < _scrollTop + VISIBLE_COUNT)
            _drawItem(prev, false);
        _drawItem(_cursor, true);
    }
}

/* ── 값 변경 ── */
void DrvSettingMenu::changeValue(int dir) {
    if (_cursor == 0) {
        /* 총누적시간: ▼(dir=-1)만 리셋 */
        if (dir < 0) {
            pDataClass->totalDriveTimeSec = 0;
            DriveTime_Save(0);
            pIli9488->ILI9488_Draw_Rectangle(60, 130, 360, 60, (uint16_t)0x0410);
            pIli9488->draw16_string(80, 148, TFT_WHITE, (uint16_t)0x0410, (char*)"누적시간 초기화!", 2, 0);
            HAL_Delay(800);
            _drawFull();
        }
        return;
    }
    const DrvMenuItem& it = _items[_cursor];
    float v = _getVal(_cursor) + it.step * (float)dir;
    if (v < it.minVal) v = it.minVal;
    if (v > it.maxVal) v = it.maxVal;
    _setVal(_cursor, v);
    _drawItemVal(_cursor);
}

/* ── 저장 ── */
void DrvSettingMenu::save() {
    pDataClass->drvCfg = _edit;
    pDataClass->saveDrvConfig();
    /* 확인 메시지 */
    pIli9488->ILI9488_Draw_Rectangle(110, 130, 260, 60, (uint16_t)0x0410);
    pIli9488->draw16_string(130, 148, TFT_WHITE, (uint16_t)0x0410, (char*)"저장 완료!", 2, 0);
    HAL_Delay(800);
    _exit  = true;
    _saved = true;
}

/* ── 공장 초기화 ── */
void DrvSettingMenu::resetToDefault() {
    pDataClass->resetDrvConfig();
    _edit = pDataClass->drvCfg;
    /* 확인 메시지 */
    pIli9488->ILI9488_Draw_Rectangle(60, 130, 360, 60, (uint16_t)0x8000);
    pIli9488->draw16_string(90, 148, TFT_WHITE, (uint16_t)0x8000, (char*)"공장 초기화!", 2, 0);
    HAL_Delay(1000);
    _exit = true;
    _saved = true;
}

/* ── 항목 1개 그리기 ── */
void DrvSettingMenu::_drawItem(int idx, bool selected) {
    int visIdx = idx - _scrollTop;   /* 가시 구역 내 위치 */
    if (visIdx < 0 || visIdx >= VISIBLE_COUNT) return;
    int y = SM_LIST_Y + visIdx * SM_ITEM_H;
    /* 배경 */
    pIli9488->ILI9488_Draw_Rectangle(0, y, 480, SM_ITEM_H - 1, gBG_COLOR);
    /* 삼각형 선택 마커 */
    if (selected) {
        int ty = y + SM_ITEM_H / 2;
        for (int r = 0; r < 6; r++) {
            int hw = r;
            pIli9488->ILI9488_Draw_HLineW(SM_TRI_X, ty - r, hw * 2 + 1, 1, TFT_CYAN);
        }
    }
    /* 레이블 */
    pIli9488->draw16_string(SM_LABEL_X + SM_TRI_W + 2, y + 8,
                            TFT_WHITE, gBG_COLOR,
                            (char*)_items[idx].label, 2, 0);
    /* 값 + 바 */
    _drawItemVal(idx);
}

/* ── 값/바 영역만 갱신 ── */
void DrvSettingMenu::_drawItemVal(int idx) {
    int visIdx = idx - _scrollTop;
    if (visIdx < 0 || visIdx >= VISIBLE_COUNT) return;
    int y = SM_LIST_Y + visIdx * SM_ITEM_H;

    if (idx == 0) {
        /* 총누적시간: HH:MM:SS 형식 */
        uint32_t sec = pDataClass->totalDriveTimeSec;
        uint32_t hh = sec / 3600u;
        uint32_t mm = (sec % 3600u) / 60u;
        uint32_t ss = sec % 60u;
        char buf[24];
        snprintf(buf, sizeof(buf), "%u:%02u:%02u", (unsigned)hh, (unsigned)mm, (unsigned)ss);
        pIli9488->ILI9488_Draw_Rectangle(SM_VAL_X, y + 4, 480 - SM_VAL_X, 36, gBG_COLOR);
        pIli9488->draw16_string(SM_VAL_X, y + 6, TFT_YELLOW, gBG_COLOR, buf, 2, 0);
        pIli9488->draw16_string(SM_VAL_X, y + 34, TFT_WHITE, gBG_COLOR, (char*)"[dn=reset]", 1, 0);
        int barY = y + SM_ITEM_H - SM_BAR_H - 6;
        pIli9488->ILI9488_Draw_HLineW(SM_BAR_X, barY, SM_BAR_W, SM_BAR_H, gBG_COLOR);
        return;
    }

    const DrvMenuItem& it = _items[idx];
    float val = _getVal(idx);

    /* 값 문자열 */
    char buf[16];
    if (it.isInt)
        snprintf(buf, sizeof(buf), "%d", (int)(val + 0.5f));
    else
        snprintf(buf, sizeof(buf), "%.1f", val);

    /* 값 텍스트 지우고 쓰기 */
    pIli9488->ILI9488_Draw_Rectangle(SM_VAL_X, y + 8, 480 - SM_VAL_X, 18, gBG_COLOR);
    pIli9488->draw16_string(SM_VAL_X, y + 8, TFT_YELLOW, gBG_COLOR, buf, 2, 0);

    /* 프로그레스 바 */
    int barY = y + SM_ITEM_H - SM_BAR_H - 6;
    float ratio = (it.maxVal > it.minVal) ? (val - it.minVal) / (it.maxVal - it.minVal) : 0.0f;
    if (ratio < 0.0f) ratio = 0.0f;
    if (ratio > 1.0f) ratio = 1.0f;
    int fillW = (int)(SM_BAR_W * ratio);
    pIli9488->ILI9488_Draw_HLineW(SM_BAR_X, barY, SM_BAR_W, SM_BAR_H, (uint16_t)0x4228);
    if (fillW > 0)
        pIli9488->ILI9488_Draw_HLineW(SM_BAR_X, barY, fillW, SM_BAR_H, TFT_CYAN);
}

/* ── 전체 화면 초기 그리기 ── */
void DrvSettingMenu::_drawFull() {
    pIli9488->ILI9488_Draw_Rectangle(0, 0, 480, 320, gBG_COLOR);

    /* 타이틀 바 */
    pIli9488->ILI9488_Draw_Rectangle(0, 0, 480, SM_TITLE_H, SM_TITLE_BG);
    pIli9488->draw16_string(10, 8, TFT_WHITE, SM_TITLE_BG,
                            (char*)"Drive Settings", 2, 0);
    pIli9488->draw16_string(330, 8, (uint16_t)0x7BEF, SM_TITLE_BG,
                            (char*)"[EMG+LEAP]", 1, 0);

    /* 구분선 */
    pIli9488->ILI9488_Draw_Horizontal_Line(0, SM_TITLE_H, 480, (uint16_t)0x2945);

    /* 항목들 (가시 범위만) */
    for (int i = _scrollTop; i < _scrollTop + VISIBLE_COUNT && i < ITEM_COUNT; i++)
        _drawItem(i, i == _cursor);

    /* 항목 구분선 */
    int visibleEnd = _scrollTop + VISIBLE_COUNT;
    if (visibleEnd > ITEM_COUNT) visibleEnd = ITEM_COUNT;
    for (int i = _scrollTop + 1; i < visibleEnd; i++) {
        int hy = SM_LIST_Y + (i - _scrollTop) * SM_ITEM_H - 1;
        pIli9488->ILI9488_Draw_Horizontal_Line(0, hy, 480, (uint16_t)0x2945);
    }

    /* 하단 힌트 */
    pIli9488->ILI9488_Draw_Horizontal_Line(0, SM_HINT_Y - 1, 480, (uint16_t)0x2945);
    pIli9488->ILI9488_Draw_Rectangle(0, SM_HINT_Y, 480, 320 - SM_HINT_Y, gBG_COLOR);
    pIli9488->draw16_string(8, SM_HINT_Y + 6, TFT_WHITE, gBG_COLOR,
                            (char*)"캐스터:이동  리프트:값변경  소폭:저장  소폭 10s:초기화", 1, 0);

    _initDone = true;
}

/* ── 주기 갱신 ── */
void DrvSettingMenu::draw() {
    if (!_initDone) { _drawFull(); return; }
    if (_dirty) {
        _dirty = false;
        for (int i = _scrollTop; i < _scrollTop + VISIBLE_COUNT && i < ITEM_COUNT; i++)
            _drawItemVal(i);
    }
}
