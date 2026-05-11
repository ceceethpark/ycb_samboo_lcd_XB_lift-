#pragma once
#include "drv_config.h"

/* ── 설정 메뉴 항목 ── */
struct DrvMenuItem {
    const char* label;
    float       minVal;
    float       maxVal;
    float       step;
    bool        isInt;   /* true: uint16_t, false: float */
};

class DrvSettingMenu {
public:
    static constexpr int ITEM_COUNT    = 16;
    static constexpr int VISIBLE_COUNT = 4;  /* 한 화면에 표시할 항목 수 */

    DrvSettingMenu();

    /* 진입 (drvCfg 복사 → 편집 버퍼) */
    void enter();

    /* 주기 그리기 (2ms 루프에서 호출) */
    void draw();

    /* 커서 이동: +1 아래 / -1 위 */
    void moveCursor(int dir);

    /* 값 변경: +1 증가 / -1 감소 */
    void changeValue(int dir);

    /* 저장 후 종료 플래그 세트 */
    void save();

    /* 공장 초기화 + 저장 후 종료 플래그 세트 */
    void resetToDefault();

    bool needsExit()        const { return _exit; }
    bool isSaved()          const { return _saved; }

private:
    int   _cursor;
    int   _scrollTop;  /* 첫 번째 표시 항목 인덱스 (스크롤) */
    bool  _dirty;      /* 재그리기 필요 */
    bool  _exit;
    bool  _saved;
    bool  _initDone;
    DRV_CONFIG _edit;  /* 편집 중 버퍼 */

    static const DrvMenuItem _items[ITEM_COUNT];

    void _drawFull();
    void _drawItem(int idx, bool selected);
    void _drawItemVal(int idx);
    float _getVal(int idx) const;
    void  _setVal(int idx, float v);
};
