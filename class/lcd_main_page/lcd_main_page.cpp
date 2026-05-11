#include "extern.h"
#include "lcd_main_page.h"
#include <string>
#include <cstdarg>
//#include <format> //c++20에서만 지원
//#include <iostream>
//#include "iwdg.h"
#include "gpio.h"

using namespace std;

LCD_MAIN *pLCD_MAIN;

int voltage_table[6]={12, 24, 36, 48, 60, 72};

/* 알람 배너 깨바기 주기 (ms) — 클수록 느림, 최소 200 */
#define ALARM_BLINK_MS  1000u

/* ── 24V 납산 배터리 SOC 보간 (ESP32 동일 기준) ─────────────────────── */
static inline float _lerp(float x, float x0, float x1, float y0, float y1) {
    return y0 + (y1 - y0) * ((x - x0) / (x1 - x0));
}
static inline float _clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : (v > hi) ? hi : v;
}
static float soc_from_voltage_24v_leadacid(float v_batt, float temp_c = 25.0f) {
    float v25 = v_batt + (25.0f - temp_c) * 0.036f;
    static const float V[]   = {22.62f, 23.02f, 23.32f, 23.62f, 23.92f, 24.20f, 24.48f, 24.74f, 25.00f, 25.24f, 25.46f};
    static const float SOC[] = {  0.0f,  10.0f,  20.0f,  30.0f,  40.0f,  50.0f,  60.0f,  70.0f,  80.0f,  90.0f, 100.0f};
    if (v25 <= V[0])  return 0.0f;
    if (v25 >= V[10]) return 100.0f;
    for (int i = 0; i < 10; i++) {
        if (v25 >= V[i] && v25 < V[i+1])
            return _clampf(_lerp(v25, V[i], V[i+1], SOC[i], SOC[i+1]), 0.0f, 100.0f);
    }
    return 0.0f;
}

LCD_MAIN::LCD_MAIN()
{
	color_dd_blue=pIli9488->rgb888torgb565(34, 61, 132);
}

LCD_MAIN::~LCD_MAIN()
{

}


void LCD_MAIN::initPage(void)
{
	prev_limit_percent = -1;
	prev_leap_vol = -1;
	prev_alarm_idx = 0;
	prev_disp_speed10 = -1;
	prev_dir_state = 0xFF;
	prev_lift_state   = 0xFF;
	prev_caster_state = 0xFF;
	prev_batt_pct     = 0xFF;
	_prev_batt_volt10 = -1;
	_prev_drive_time_sec = 0xFFFFFFFFu;  /* 누적 시간 강제 재드로 */
	_gaugeLabelsDrawn = false;
	_prev_fet_temp    = -1;
	_prev_bad_packed = 0xFFFFFFFFu;
	Draw_Home();
//	pIli9488->ILI9488_DrawRGBImage(10,20,240,62,(uint8_t*)IMG_dd240x62);
//	pIli9488->ILI9488_DrawRGBImage(10,20,270,62,(uint8_t*)IMG_ycbrain_270x62);
}


//void LCD_MAIN::Update_Display_period(uint16_t Xpos, uint16_t Ypos, uint16_t period, uint16_t duration, uint16_t current)
//{
//
//}

void LCD_MAIN::Draw_graphic_battery_bar(uint8_t b1_cnt)
{

	uint8_t i;
	uint16_t bar_top=220;
	uint16_t bar_x0= GRAPHIC_BAR_X;
	uint16_t lbar_top=bar_top;
	uint16_t color;
	uint16_t batt_x0=bar_x0-20;
	lbar_top=bar_top+10;
//(1)BATTERY----------------------------------------------------


	for(i=0;i<4;i++){
		if(b1_cnt>i){
				color=LEVEL_NORMAL_COLOR;
		}
		else color=LEVEL_CLEAR_COLOR;
		pIli9488->ILI9488_Draw_Filled_Rectangle_Coord(batt_x0, lbar_top, batt_x0+GRAPHIC_BAR_WIDTH, lbar_top-GRAPHIC_BAR_PAINT_H, color);
		lbar_top-=GRAPHIC_BAR_TOTAL_H;
	}
}


void LCD_MAIN::Draw_graphic_JUHANG_bar(uint8_t b2_cnt, uint8_t b3_cnt, uint8_t jenhujin, uint8_t stop)
{

	uint8_t i;
	uint16_t bar_top=220;//-(GRAPHIC_BAR_TOTAL_H*4);
	uint16_t bar_x0= GRAPHIC_BAR_X;
	uint16_t bar_x1=bar_x0+80;
	uint16_t bar_x2=bar_x0+160;

	uint16_t lbar_top=bar_top;
	uint16_t color, lcolor, rcolor;

	color=LEVEL_CLEAR_COLOR;
	//lcolor=(pDataClass->can_resp.flg_state.motor_dir1) ? MINJI_RED:MINJI_GREEN;
	//rcolor=(pDataClass->can_resp.flg_state.motor_dir2) ? MINJI_RED:MINJI_GREEN;
	lcolor=MINJI_GREEN;//(pDataClass->can_resp.flg_state.motor_dir1) ? MINJI_RED:MINJI_GREEN;
	rcolor=MINJI_GREEN;//(pDataClass->can_resp.flg_state.motor_dir2) ? MINJI_RED:MINJI_GREEN;
//(Motor1)---------------------------------------------------
	lbar_top=bar_top;
	for(i=0;i<4;i++){
		if(b2_cnt>i){
				color=lcolor;
		}
		else color=LEVEL_CLEAR_COLOR;
		pIli9488->ILI9488_Draw_Filled_Rectangle_Coord(bar_x1, lbar_top, bar_x1+GRAPHIC_BAR_WIDTH, lbar_top-GRAPHIC_BAR_PAINT_H, color);
		lbar_top-=GRAPHIC_BAR_TOTAL_H;
	}
//(Motor2)---------------------------------------------------
//	lbar_top=bar_top;
//	for(i=0;i<4;i++){
//		if(b3_cnt>i){
//				color=rcolor;
//		}
//		else color=LEVEL_CLEAR_COLOR;
//		pIli9488->ILI9488_Draw_Filled_Rectangle_Coord(bar_x2, lbar_top, bar_x2+GRAPHIC_BAR_WIDTH, lbar_top-GRAPHIC_BAR_PAINT_H, color);
//		lbar_top-=GRAPHIC_BAR_TOTAL_H;
//	}
}


void LCD_MAIN::Draw_graphic_dd_bar(uint8_t max_cnt, uint8_t leap_cnt)
{

	uint8_t i;
	uint16_t bar_top=220;//-(GRAPHIC_BAR_TOTAL_H*4);

	//uint16_t bar_x0= GRAPHIC_BAR_X;
	uint16_t bar_x3=GRAPHIC_BAR_X+240;
	uint16_t bar_x4=GRAPHIC_BAR_X+320;

	uint16_t lbar_top=bar_top;
	uint16_t color;

//(4)------------------------------------------------------
	lbar_top=bar_top;
	for(i=0;i<4;i++){
		if(max_cnt>i){
				color=TFT_ORANGE;
		}
		else color=LEVEL_CLEAR_COLOR;
		pIli9488->ILI9488_Draw_Filled_Rectangle_Coord(bar_x3, lbar_top, bar_x3+GRAPHIC_BAR_WIDTH, lbar_top-GRAPHIC_BAR_PAINT_H, color);
		lbar_top-=GRAPHIC_BAR_TOTAL_H;
	}
//(5)------------------------------------------------------
	lbar_top=bar_top;
	for(i=0;i<4;i++){
		if(leap_cnt>i){
			color=TFT_PINK;//LEVEL_NORMAL_COLOR;
		}
		else color=LEVEL_CLEAR_COLOR;
		pIli9488->ILI9488_Draw_Filled_Rectangle_Coord(bar_x4, lbar_top, bar_x4+GRAPHIC_BAR_WIDTH, lbar_top-GRAPHIC_BAR_PAINT_H, color);
		lbar_top-=GRAPHIC_BAR_TOTAL_H;
	}
}


void LCD_MAIN::Draw_TopMenu_seljung(){
	pIli9488->ILI9488_Draw_Rectangle(MAIN_X, MAIN_Y, 480, 320, gBG_COLOR);
	Navi_Draw_Sub(0);
}

void LCD_MAIN::Draw_BattOutline(uint16_t xpos, uint16_t ypos){
	uint16_t bat_x, bat_y;
	bat_x=xpos;
	bat_y=ypos+40-10;
	pIli9488->ILI9488_Draw_HLineW(bat_x+20, bat_y-10, 38, 10, color_dd_blue);
	pIli9488->Draw_Hollow_Rectangle_Coord(bat_x, bat_y, bat_x+78, bat_y+68, color_dd_blue);
}

void LCD_MAIN::Draw_HBattOutline(uint16_t xpos, uint16_t ypos){
	uint16_t bat_x, bat_y;
	bat_x=xpos;
	bat_y=ypos+40-10;
	pIli9488->ILI9488_Draw_HLineW(bat_x+20, bat_y-10, 38, 10, color_dd_blue);
	pIli9488->Draw_Hollow_Rectangle_Coord(bat_x, bat_y, bat_x+78, bat_y+68, color_dd_blue);
}

void LCD_MAIN::Draw_TopMenu_Form()
{
	uint16_t xpos=0;
	xpos=GRAPHIC_BAR_X+220;
	/* Y=60 구분선 (로고 아래) */
	pIli9488->ILI9488_Draw_Rectangle(0, 0, 480, 60, TFT_WHITE);   /* 로고 영역 흰색 배경 */
	pIli9488->ILI9488_Draw_HLineW(0, 60, 480, 2, MINJI_GRAY);
	/* 삼보 로고 - 수평 중앙 정렬: (480-230)/2 = 125 */
	//pIli9488->ILI9488_DrawRGBImage(125, 2, 230, 53, (uint8_t*)samboo_230x53);
	pIli9488->ILI9488_DrawRGBImage(20, 4, 320, 50, (uint8_t*)IMG_samboo320x50);

	/* 버전 - 헤더 최하단 오른쪽 끝 정렬 (44+16=60)
	 * __DATE__ = "Mmm DD YYYY" → "YYYY/MM/DD" 로 변환 */
	{
		static const char* _mon[12] = {
			"Jan","Feb","Mar","Apr","May","Jun",
			"Jul","Aug","Sep","Oct","Nov","Dec"
		};
		uint8_t  mon_n = 0;
		for(uint8_t i = 0; i < 12; i++) {
			if(strncmp(__DATE__, _mon[i], 3) == 0) { mon_n = i + 1u; break; }
		}
		int day  = atoi(__DATE__ + 4);
		int year = atoi(__DATE__ + 7);
		char dbuf[11];
		snprintf(dbuf, sizeof(dbuf), "%04d/%02d/%02d", year, (int)mon_n, day);
		string str = format("V%.1f %s", (float)REV_NUM / 10.0f, dbuf);
		uint16_t rev_x = 480u - (uint16_t)(str.size() * 8u) - 4u;
		pIli9488->draw16_string(rev_x, 44, MINJI_GRAY, TFT_WHITE, (char*)str.c_str(), 1, 0);
	}
}

uint8_t LCD_MAIN::bar_step_calcuration(uint16_t value)
{
	uint8_t step=0;
	if(value>800)step=4;
	else if(value>512)step=3;
	else if(value>256)step=2;
	else if(value>100)step=1;
	else step=0;
	return step;
}

BATTERY_SOC LCD_MAIN::battery_step_calcuration(uint16_t volt_inx,uint16_t value)
{
	uint8_t step=0;
	BATTERY_SOC soc;
	float fValue;
	int i=0;
	float batt_table[21]={
		BATTERY24_100,//0
		BATTERY24_095,//1
		BATTERY24_090,//2
		BATTERY24_085,//3
		BATTERY24_080,//4
		BATTERY24_075,//5
		BATTERY24_070,//6
		BATTERY24_065,//7
		BATTERY24_060,//8
		BATTERY24_055,//9
		BATTERY24_050,//10
		BATTERY24_045,//11
		BATTERY24_040,//12
		BATTERY24_035,//13
		BATTERY24_030,//14
		BATTERY24_025,//15
		BATTERY24_020,//16
		BATTERY24_015,//17
		BATTERY24_010,//18
		BATTERY24_005,//19
		BATTERY24_000//20
	};
	soc.step=0;
	soc.soc=0;

	//value=(BATTERY24_030*20)+1;

	fValue=value*(24.0f/voltage_table[volt_inx]);
	for(i=0;i<21;i++){
		if((fValue/10.0f)>batt_table[i]) break;
	}

	if(i>20)i=20;
	soc.soc=(20-i)*5;
	soc.step=soc.soc/25;//MAX 57.6V
	return soc;
}

BATTERY_SOC LCD_MAIN::nabsan_battery_step_calcuration(uint16_t value)
{
	//uint8_t step=0;
	BATTERY_SOC soc;
	int i=0;
	uint8_t percent[9]={100,90,75,60,50,40,25,10,0};
	uint8_t step[9]=   {  4, 4, 3, 3, 2, 2, 1, 1,0};
	float batt_table[9]={
	 BATTERY12_100, BATTERY12_090, BATTERY12_075, BATTERY12_060, BATTERY12_050, BATTERY12_040, BATTERY12_025, BATTERY12_010	, BATTERY12_000};
	soc.step=0;	soc.soc=0;
	for(i=0;i<9;i++){
		if((value/20.0f)>batt_table[i]) break;
	}
	if(i>=9){soc.step=0;soc.soc=0;}
	else{
		soc.soc=percent[i];
		soc.step=step[i];
	}
	return soc;
}

void LCD_MAIN::Update_Wheel_icon(uint8_t toggle_sw, uint8_t stop)
{
	uint16_t LxPos=370,RxPos=430,yPos=16,Xwidth=20, Ywidth=30;
	uint8_t lcor=0,rcor=0;
	uint16_t color_table[3]={TFT_DARKGREY, MINJI_GREEN, MINJI_RED};
	if(toggle_sw==0){
		lcor=rcor=0;
	}
	else{
		switch(stop){
		case 0://no stop
			switch(toggle_sw){
				case 1:	lcor=rcor=1; break;
				case 2:	lcor=rcor=2;break;
			}
			break;
		case 1://left stop
			switch(toggle_sw){
				case 1:	lcor=0;rcor=1; break;
				case 2:	lcor=0;rcor=2;break;
			}
			break;
		case 2://right stop
			switch(toggle_sw){
				case 1:	lcor=1;rcor=0; break;
				case 2:	lcor=2;rcor=0; break;
			}
			break;
		case 3://all stop
			lcor=rcor=0;
			break;
		default:break;
		}
	}
	pIli9488->ILI9488_Draw_Filled_Rectangle_Coord(LxPos, yPos, LxPos+Xwidth, yPos+Ywidth, color_table[lcor]);
	pIli9488->ILI9488_Draw_Filled_Rectangle_Coord(RxPos, yPos, RxPos+Xwidth, yPos+Ywidth, color_table[rcor]);
}

void LCD_MAIN::Draw_JenHujin_toggle(uint8_t toggle){

	uint16_t Xpos_str_JENHUJIN_SW=20;
	uint16_t Ypos_str_JENHUJIN_SW=108;
	uint16_t len,lcolor=0;
	string str="";
	string str_state[4]={"정지","전진","후진",	""};
	switch(toggle){
		case 0:
			lcolor=MINJI_GRAY;
			break;
		case 1:
			lcolor=MINJI_GREEN;
			break;
		case 2:
			lcolor=MINJI_RED;
			break;
	}
	len=pIli9488->draw16_string(Xpos_str_JENHUJIN_SW, Ypos_str_JENHUJIN_SW, lcolor,  gBG_COLOR, (char*)str_state[toggle].c_str(),2, 0);
	//str=format(" %d%%  ",calcu_percent(pDataClass->vcu_sdu.orgspeed));
	//pIli9488->draw16_string(Xpos_str_JENHUJIN_SW+len, Ypos_str_JENHUJIN_SW, MINJI_GRAY,  gBG_COLOR, (char*)str.c_str(),2, 0);
}

uint8_t  LCD_MAIN::calcu_percent(int value)
{
	uint8_t percent=0;
	percent=value/10;
	if(percent>99) percent=100;
	return percent;
}

void  LCD_MAIN::Draw_Information(uint16_t xpos, uint16_t ypos)
{
	uint16_t Ypos_str_info=ypos;
	{
		/* ── 240px 블록 (X=0..239)
		   좌측 아이콘 : ICO_CX=44 (삼각형 반밑변±22 → x=22..66)
		   우측 텍스트 : x=88~ (방향 문자)
		   ─────────────────────────────────────────────── */
		const int AREA_W = 240;
		/* 아이콘(2*TRI_HB) + 간격(6) + 텍스트(64) = 88px → AREA_W 센터 배치
		   start_x = (240-88)/2 = 76 → ICO_CX = 76+TRI_HB(9) = 85 */
		const int ICO_CX = 85;   /* 아이콘 중심 X — 아이콘+텍스트 그룹 센터 */

		/* ── 방향 아이콘: 정삼각형(▲전진) / 역삼각형(▼후진) / 원(●정지) ── */
		uint8_t cur_dir = gCurrentSwitch.fnr;
		if(cur_dir > 2) cur_dir = 0;

		if(cur_dir != prev_dir_state) {
			prev_dir_state = cur_dir;
			static const uint16_t col_tbl[3]  = {TFT_YELLOW, MINJI_GREEN, MINJI_RED};
			uint16_t dcolor = col_tbl[cur_dir];

			const int TRI_TOP = Ypos_str_info + 8;  /* 삼각형 꼭대기 Y (+4px 아래) */
			const int TRI_H   = 18;                 /* 아이콘 높이 */
			const int TRI_HB  = 9;                  /* 반-밑변     */

			/* 방향 아이콘+텍스트 영역 클리어 */
			pIli9488->ILI9488_Draw_Rectangle(0, Ypos_str_info, AREA_W, 36, gBG_COLOR);

			if(cur_dir == 0) {
				/* ● 정지: 채운 원 */
				pIli9488->Draw_Filled_Circle(ICO_CX, TRI_TOP + TRI_H / 2, TRI_H / 2, dcolor);
			} else if(cur_dir == 1) {
				/* ▲ 전진: 정삼각형 — 꼭짓점 위, 밑변 아래 */
				for(int r = 0; r < TRI_H; r++) {
					int hw = (r * TRI_HB) / (TRI_H - 1);
					pIli9488->ILI9488_Draw_HLineW(ICO_CX - hw, TRI_TOP + r,
					                               2*hw + 1, 1, dcolor);
				}
			} else {
				/* ▼ 후진: 역삼각형 */
				for(int r = 0; r < TRI_H; r++) {
					int hw = ((TRI_H - 1 - r) * TRI_HB) / (TRI_H - 1);
					pIli9488->ILI9488_Draw_HLineW(ICO_CX - hw, TRI_TOP + r,
					                               2*hw + 1, 1, dcolor);
				}
			}

			/* 방향 텍스트 — 아이콘 바로 우측 붙임, 수직 중앙 정렬 (size=2 → 32px 높이) */
			static const char* dir_str[3] = {"정지", "전진", "후진"};
			const int TXT_X = ICO_CX + TRI_HB + 6;  /* 아이콘 우측 바로 붙임 */
			const int TXT_Y = TRI_TOP + (TRI_H - 32) / 2;
			pIli9488->draw16_string(TXT_X, TXT_Y, dcolor, gBG_COLOR,
			                        (char*)dir_str[cur_dir], 2, 0);
			prev_disp_speed10 = -1;  /* 방향 변경 시 FND 강제 리드로 */
		}

		/* ── draw_speed_decimal 7세그먼트 속도 표시 ────────────────── */
		int16_t rpm1 = pDataClass->can_resp.motor_rpm1;
		float kmh = (rpm1 < 0 ? -rpm1 : rpm1) * 5.0f / (float)RPM_AT_5KMH;
		int16_t spd10 = (int16_t)(kmh * 10.0f + 0.5f);

		if(spd10 != prev_disp_speed10) {
			prev_disp_speed10 = spd10;

			/* cs=4 기준: digitWidth = 12*4+2 = 50px
			   총 너비 = 3*dw + 2*cs = 158px → X=(240-158)/2 = 41
			   높이 = (2*S3+2*S4+2) = (8+40+2)*1 = 16*cs+2 = 66px    */
			const uint16_t CS    = 4;
			const int      KMH_Y = Ypos_str_info + 41;        /* 109 - 방향정보 8px 아래 */
			const int      FND_Y = KMH_Y + 16 + 4 - 8;        /* 121 (8px 위로) */
			const int      DW    = 12 * CS + 2;               /* 50  */
			const int      FND_W = 3 * DW + 2 * CS;           /* 158 */
			const int      FND_H = 16 * CS + 2;               /* 66  */
			const int      FND_X = (AREA_W - FND_W) / 2 - 10; /* 31  */

			/* FND 영역 클리어 */
			pIli9488->ILI9488_Draw_Rectangle(0, FND_Y, AREA_W, FND_H + 8, gBG_COLOR);

			/* 7세그먼트 속도 출력 */
			pIli9488->draw_speed_decimal(kmh, (uint16_t)FND_X, (uint16_t)FND_Y,
			                             CS, MINJI_GREEN, gBG_COLOR);

			/* km/h 레이블 — FND 우측 하단 (FND 클리어 후 매번 재그리기) */
			{
				const int KMH_X = FND_X + FND_W + 4;           /* FND 우측 4px */
				const int KMH_Y = FND_Y + FND_H - 16;          /* FND 하단 정렬 */
				pIli9488->draw16_string(KMH_X, KMH_Y,
					TFT_DARKGREY, gBG_COLOR, (char*)"km/h", 1, 0);
			}
		}
	}
}

void LCD_MAIN::Update_Display_status()
{
	/* ── EMA 전압 필터 + 납산 SOC 계산 — 알람 조건 판단보다 먼저 실행 ── */
	BattVoltage = pDataClass->can_resp.BatteryVolt;
	{
		float v_now = BattVoltage / 10.0f;          /* batt10 → V */
		if (v_now < 1.0f) {
			_batt_v_display = 0.0f;
		} else if (_batt_v_display < 1.0f) {
			_batt_v_display = v_now;                /* 첫 유효값: 즉시 */
		} else {
			_batt_v_display = 0.95f * _batt_v_display + 0.05f * v_now; /* EMA α=0.95 */
		}
		const float v_for_soc = (_batt_v_display > 1.0f) ? _batt_v_display : v_now;
		_batt_soc_pct = soc_from_voltage_24v_leadacid(v_for_soc);
		batt_soc.soc = (uint8_t)(_batt_soc_pct + 0.5f);
		exBattVoltage = BattVoltage;
	}

	/* 알람 배너 항상 처리 (깜박임 + 해제 포함) — 위에서 갱신된 최신 값 사용 */
	Draw_AlarmBanner();

	/* 누적 주행시간: 알람과 무관하게 항상 갱신 (Y=292는 알람박스 바깥) */
	Update_DriveTime();

	/* 알람 오버레이 활성 중이면 하층 UI 갱신 생략 */
	if(prev_alarm_idx != 0) return;

	int16_t limit_speed;
	int16_t limit_percent;
	string str="";

	limit_speed=pDataClass->limit_speed;
	limit_percent=calcu_percent(limit_speed);

	/* ── ESP32 스타일 수평 배터리 세그먼트 게이지 ───────────────────── */
	/* SOC는 5% 단위 스냅(세그먼트 경계), 전압은 0.1V 단위 스냅 */
	uint8_t  snap_soc    = (uint8_t)(((int)(_batt_soc_pct + 2.5f) / 5) * 5); /* 0,5,10…100 */
	int16_t  snap_volt10 = (int16_t)(_batt_v_display * 10.0f + 0.5f);        /* 0.1V 단위 정수 */

	bool soc_changed  = (snap_soc   != prev_batt_pct);
	bool volt_changed = (snap_volt10 != _prev_batt_volt10);

	/* ── 고정 레이블 (1회만 그리기) ─────────────────────────────────── */
	/* "배터리" / "FET:" / "°C " / "모터:" / "°C" — 값이 바뀌어도 유지 */
	if (!_gaugeLabelsDrawn) {
		_gaugeLabelsDrawn = true;
		pIli9488->draw16_string(GL_X_BATT,      GL_Y, TFT_DARKGREY, gBG_COLOR, (char*)"배터리",       1, 0);
		pIli9488->draw16_string(GL_X_FET,       GL_Y, TFT_DARKGREY, gBG_COLOR, (char*)"FET:",         1, 0);
		pIli9488->draw16_string(GL_X_FET_UNIT,  GL_Y, TFT_DARKGREY, gBG_COLOR, (char*)"\xc2\xb0""C ", 1, 0);
		pIli9488->draw16_string(GL_X_BAD,       GL_Y, TFT_DARKGREY, gBG_COLOR, (char*)"DAD:",         1, 0);
	}

	/* ── SOC% · 전압 (변경 시만) ─────────────────────────────────── */
	if(soc_changed || volt_changed)
	{
		prev_batt_pct     = snap_soc;
		_prev_batt_volt10 = snap_volt10;
		float pct   = (float)snap_soc;
		float voltF = snap_volt10 / 10.0f;

		uint16_t fillColor = (pct > 60.0f) ? MINJI_GREEN
		                   : (pct > 30.0f) ? TFT_YELLOW
		                                   : MINJI_RED;

		const int GAUGE_Y = TOP_SELJUNG_POS_Y + 26;    /* 260 */
		const int GAUGE_H = 28;

		/* SOC%·전압 숫자 영역만 클리어 후 재그리기 (레이블 "배터리" 유지) */
		pIli9488->ILI9488_Draw_Rectangle(GL_X_SOC, GL_Y, GL_X_FET - GL_X_SOC, 16, gBG_COLOR);
		str = format("%d%%  %.1fV", (int)pct, voltF);
		pIli9488->draw16_string(GL_X_SOC, GL_Y, fillColor, gBG_COLOR, (char*)str.c_str(), 1, 0);

		/* 세그먼트 게이지: SOC(바 레벨)가 바뀔 때만 재드로우 */
		if(soc_changed)
		{
			const int numSegs  = 20;
			const int gaugeX   = 9;
			const int gaugeW   = 462;
			const int segW     = (gaugeW - (numSegs - 1)) / numSegs;  /* ≈22px */
			const int segGap   = 1;
			const uint16_t emptyColor = 0x4228;
			int filledSegs = (int)(pct / 100.0f * numSegs + 0.5f);
			if(filledSegs > numSegs) filledSegs = numSegs;

			pIli9488->ILI9488_Draw_Rectangle(gaugeX - 2, GAUGE_Y - 2, gaugeW + 4, GAUGE_H + 4, 0x2945);
			for(int i = 0; i < numSegs; i++) {
				int sx = gaugeX + i * (segW + segGap);
				uint16_t c = (i < filledSegs) ? fillColor : emptyColor;
				pIli9488->TFT_fillRoundRect(sx, GAUGE_Y, segW, GAUGE_H, 2, c);
			}
		}
	}

	/* ── FET 온도 (변경 시만) ──────────────────────────────────────── */
	{
		int8_t cur_fet = (int8_t)pDataClass->can_resp.fet_temp;
		if (cur_fet != _prev_fet_temp) {
			_prev_fet_temp = cur_fet;
			char tmp[4]; snprintf(tmp, sizeof(tmp), "%2d", (int)cur_fet);
			pIli9488->ILI9488_Draw_Rectangle(GL_X_FET_VAL, GL_Y, 16, 16, gBG_COLOR);
			pIli9488->draw16_string(GL_X_FET_VAL, GL_Y, TFT_DARKGREY, gBG_COLOR, tmp, 1, 0);
		}
	}

	/* ── 브레이크딜레이/Accel/Decel (변경 시만, "300/2.0/1.5" 형식) ────── */
	{
		uint16_t brk = pDataClass->drvCfg.brake_delay_ms;
		uint8_t  ac  = (uint8_t)(pDataClass->drvCfg.accel_sec * 10.0f + 0.5f);
		uint8_t  dc  = (uint8_t)(pDataClass->drvCfg.decel_sec * 10.0f + 0.5f);
		uint32_t packed = ((uint32_t)brk << 16) | ((uint32_t)ac << 8) | dc;
		if (packed != _prev_bad_packed) {
			_prev_bad_packed = packed;
			char tmp[14]; snprintf(tmp, sizeof(tmp), "%03d/%.1f/%.1f",
				(int)brk,
				pDataClass->drvCfg.accel_sec,
				pDataClass->drvCfg.decel_sec);
			pIli9488->ILI9488_Draw_Rectangle(GL_X_BAD_VAL, GL_Y, GL_X_BAD_W, 16, gBG_COLOR);
			pIli9488->draw16_string(GL_X_BAD_VAL, GL_Y, TFT_DARKGREY, gBG_COLOR, tmp, 1, 0);
		}
	}

	/* Max 속도 프로그레스바 — 왼쪽 영역(X=0..239), 소폭과 동일 스타일 */
	{
		const uint16_t pb_y    = 208;
		const uint16_t pb_w    = 160;
		const uint16_t pb_h    = 20;
		const int      lbl_pad = 4;
		const int      gap     = 4;
		const int      lbl_tw  = pIli9488->draw16_length((char*)"제한", 1); /* 32px */
		const int      lbl_bw  = lbl_tw + lbl_pad * 2;                     /* 40px */
		const int      total_w = lbl_bw + gap + (int)pb_w;                 /* 204px */
		const uint16_t pb_x    = (uint16_t)((240 - total_w) / 2);          /* 18 — 중앙 */
		const uint16_t bar_left = (uint16_t)(pb_x + lbl_bw + gap);

		/* "제한" 레이블 박스 — 바 갱신시마다 재그리기 (info_idx 클리어 대응) */
		if(limit_percent != prev_limit_percent)
		{
			prev_limit_percent = limit_percent;
			/* 레이블 박스 */
			pIli9488->ILI9488_Draw_Rectangle(pb_x, pb_y, lbl_bw, pb_h, TFT_DARKGREY);
			pIli9488->draw16_string(pb_x + lbl_pad, pb_y + (pb_h - 16) / 2,
			                        TFT_WHITE, TFT_DARKGREY, (char*)"속도"
			                        		"", 1, 0);
			/* 프로그레스바 */
			uint16_t bar_color;
			if(limit_percent <= 33)      bar_color = MINJI_GREEN;
			else if(limit_percent <= 66) bar_color = TFT_YELLOW;
			else                         bar_color = MINJI_RED;
			uint16_t fill_w = (uint16_t)((pb_w * limit_percent) / 100);
			if(fill_w > pb_w) fill_w = pb_w;
			if(fill_w > 0)
				pIli9488->ILI9488_Draw_HLineW(bar_left, pb_y, fill_w, pb_h, bar_color);
			if(fill_w < pb_w)
				pIli9488->ILI9488_Draw_HLineW(bar_left + fill_w, pb_y, pb_w - fill_w, pb_h, TFT_DARKGREY);
			/* 텍스트 오버레이 */
			str = format("%d%%", (int)limit_percent);
			int txt_w = pIli9488->draw16_length((char*)str.c_str(), 1);
			int txt_x = (int)bar_left + ((int)pb_w - txt_w) / 2;
			int txt_y = (int)pb_y + ((int)pb_h - 16) / 2;
			bool txt_in_fill = (txt_x + txt_w / 2) < (int)(bar_left + fill_w);
			uint16_t txt_bg = txt_in_fill ? bar_color : TFT_DARKGREY;
			uint16_t txt_fg = (txt_bg == TFT_YELLOW) ? TFT_BLACK : TFT_WHITE;
			pIli9488->draw16_string(txt_x, txt_y, txt_fg, txt_bg, (char*)str.c_str(), 1, 0);
		}
	}

	/* 소폭 프로그레스바 - 오른쪽 영역(X=240~479) 중앙 배치 */
	{
		const uint16_t pb_y    = 208;
		const uint16_t pb_w    = 160;
		const uint16_t pb_h    = 20;
		const int      lbl_pad = 4;
		const int      gap     = 4;
		const int      lbl_tw  = pIli9488->draw16_length((char*)"소폭", 1); /* 32px */
		const int      lbl_bw  = lbl_tw + lbl_pad * 2;                     /* 40px */
		const int      total_w = lbl_bw + gap + (int)pb_w;                 /* 204px */
		const uint16_t pb_x    = (uint16_t)(240 + (240 - total_w) / 2);   /* 258 — 중앙 */
		const uint16_t bar_left = (uint16_t)(pb_x + lbl_bw + gap);

		/* "소폭" 레이블 박스 — prev_leap_vol 리셋 시마다 재그리기 */
		static bool lbl_drawn = false;
		if(!lbl_drawn || prev_leap_vol == -1)
		{
			lbl_drawn = true;
			pIli9488->ILI9488_Draw_Rectangle(pb_x, pb_y, lbl_bw, pb_h, TFT_DARKGREY);
			pIli9488->draw16_string(pb_x + lbl_pad, pb_y + (pb_h - 16) / 2,
			                        TFT_WHITE, TFT_DARKGREY, (char*)"소폭", 1, 0);
		}

		int16_t leap_vol = pDataClass->leap_time;
		const int16_t LEAP_DISPLAY_MAX = 99;
		if(leap_vol > LEAP_DISPLAY_MAX) leap_vol = LEAP_DISPLAY_MAX;
		if(leap_vol != prev_leap_vol)
		{
			prev_leap_vol = leap_vol;
			uint8_t leap_percent = (uint8_t)((int32_t)leap_vol * 100 / LEAP_DISPLAY_MAX);
			if(leap_percent > 100) leap_percent = 100;
			uint16_t bar_color;
			if(leap_percent <= 33)      bar_color = MINJI_GREEN;
			else if(leap_percent <= 66) bar_color = TFT_YELLOW;
			else                        bar_color = MINJI_RED;
			uint16_t fill_w = (uint16_t)((pb_w * leap_percent) / 100);
			if(fill_w > pb_w) fill_w = pb_w;
			/* 프로그레스바 — fill | 나머지 분할 그리기 (겹침 없음 → 계단 방지) */
			if(fill_w > 0)
				pIli9488->ILI9488_Draw_HLineW(bar_left, pb_y, fill_w, pb_h, bar_color);
			if(fill_w < pb_w)
				pIli9488->ILI9488_Draw_HLineW(bar_left + fill_w, pb_y, pb_w - fill_w, pb_h, TFT_DARKGREY);
			/* 텍스트: 중심 위치 기준 배경색 선택 (nobg=0, solid bg로 RAMWR 깨짐 방지) */
			str = format("%.1f\xec\xb4\x88", leap_vol / 10.0f);  /* "X.X초" */
			int txt_w = pIli9488->draw16_length((char*)str.c_str(), 1);
			int txt_x = (int)bar_left + ((int)pb_w - txt_w) / 2;
			int txt_y = (int)pb_y + ((int)pb_h - 16) / 2;  /* pb_h=20 → +2 (수직 중앙) */
			bool txt_in_fill = (txt_x + txt_w / 2) < (int)(bar_left + fill_w);
			uint16_t txt_bg = txt_in_fill ? bar_color : TFT_DARKGREY;
			uint16_t txt_fg = (txt_bg == TFT_YELLOW) ? TFT_BLACK : TFT_WHITE;
			pIli9488->draw16_string(txt_x, txt_y, txt_fg, txt_bg, (char*)str.c_str(), 1, 0);
		}
	}

	/* 리프트·캐스터 아이콘: ▲ 라벨박스 ▼  (오른쪽 240px 영역) */
	{
		/* 공통 레이아웃 상수 */
		const int ICO_Y0  = 100;                          /* ▲ 상단 Y */
		const int TRI_H   = 33;                           /* 삼각형 높이 */
		const int TRI_HB  = 29;                           /* 삼각형 반폭 */
		const int TRI_GAP = 20;                           /* ▲/▼ 사이 간격 (텍스트 16px + 상하 2px) */
		const int LBL_Y   = ICO_Y0 + TRI_H + (TRI_GAP - 16) / 2; /* 텍스트 Y (수직 중앙) */
		const int TRI2_Y  = ICO_Y0 + TRI_H + TRI_GAP;   /* 153 */
		const int LCX     = 310;                          /* 리프트 중심 X */
		const int RCX     = 410;                          /* 캐스터 중심 X */

		/* ── 리프트 열 (중심 CX=310) ── */
		uint8_t cur_lift = gCurrentSwitch.x_lift;
		if(cur_lift > 2) cur_lift = 0;
		if(cur_lift != prev_lift_state) {
			prev_lift_state = cur_lift;
			pIli9488->ILI9488_Draw_Rectangle(LCX - TRI_HB - 4, ICO_Y0, 2*(TRI_HB+4), TRI_H*2 + TRI_GAP + 4, gBG_COLOR);

			uint16_t up_col = (cur_lift == 1) ? MINJI_GREEN : TFT_DARKGREY;
			uint16_t dn_col = (cur_lift == 2) ? MINJI_GREEN : TFT_DARKGREY;

			/* ▲ 위 삼각형 */
			for(int r = 0; r < TRI_H; r++) {
				int hw = (r * TRI_HB) / (TRI_H - 1);
				pIli9488->ILI9488_Draw_HLineW(LCX - hw, ICO_Y0 + r, 2*hw+1, 1, up_col);
			}
			/* 중앙 텍스트 — 박스 없이 배경색으로 */
			{
				int lw = pIli9488->draw16_length((char*)"리프트", 1);
				pIli9488->draw16_string(LCX - lw/2, LBL_Y, TFT_WHITE, gBG_COLOR, (char*)"리프트", 1, 0);
			}
			/* ▼ 아래 삼각형 */
			for(int r = 0; r < TRI_H; r++) {
				int hw = ((TRI_H-1-r) * TRI_HB) / (TRI_H-1);
				pIli9488->ILI9488_Draw_HLineW(LCX - hw, TRI2_Y + r, 2*hw+1, 1, dn_col);
			}
		}

		/* ── 캐스터 열 (중심 CX=410) ── */
		uint8_t cur_caster = gCurrentSwitch.c_lift;
		if(cur_caster > 2) cur_caster = 0;
		if(cur_caster != prev_caster_state) {
			prev_caster_state = cur_caster;
			pIli9488->ILI9488_Draw_Rectangle(RCX - TRI_HB - 4, ICO_Y0, 2*(TRI_HB+4), TRI_H*2 + TRI_GAP + 4, gBG_COLOR);

			uint16_t up_col = (cur_caster == 1) ? MINJI_GREEN : TFT_DARKGREY;
			uint16_t dn_col = (cur_caster == 2) ? MINJI_GREEN : TFT_DARKGREY;

			/* ▲ 위 삼각형 */
			for(int r = 0; r < TRI_H; r++) {
				int hw = (r * TRI_HB) / (TRI_H - 1);
				pIli9488->ILI9488_Draw_HLineW(RCX - hw, ICO_Y0 + r, 2*hw+1, 1, up_col);
			}
			/* 중앙 텍스트 — 박스 없이 배경색으로 */
			{
				int cw = pIli9488->draw16_length((char*)"캐스터", 1);
				pIli9488->draw16_string(RCX - cw/2, LBL_Y, TFT_WHITE, gBG_COLOR, (char*)"캐스터", 1, 0);
			}
			/* ▼ 아래 삼각형 */
			for(int r = 0; r < TRI_H; r++) {
				int hw = ((TRI_H-1-r) * TRI_HB) / (TRI_H-1);
				pIli9488->ILI9488_Draw_HLineW(RCX - hw, TRI2_Y + r, 2*hw+1, 1, dn_col);
			}
		}
	}
//===============================
	Draw_Information(20, 68);
}


void LCD_MAIN::Footer_Message(char *msg, int x, int y, int width, uint16_t color)
{
/*	int str_len=pIli9488->draw16_length((char*)msg, 2);
	pIli9488->ILI9488_Draw_HLineW(x+20+str_len, y-5, width-str_len, 32, FOOTER_BG_COLOR);//앞지우기//FOOTER_BG_COLOR//TFT_YELLOW
	pIli9488->draw16_string(x+20, y-5, color, FOOTER_BG_COLOR, (char*)msg, 2, 0);*/
}


// ── 통합 경보 배너 (Y=302, 18px) ────────────────────────────────
// 우선순위: 비상정지 > 과열 > 저전압 (하나만 표시)
// ============================================================
// ── 누적 주행시간 레이블 (화면 초기화 시 1회) ─────────────────
// ── "총 누적운행시간" CYAN + 단위 레이블(년/개월/일/시간/분/초) CYAN
// ============================================================
void LCD_MAIN::Draw_DriveTimeLabels() {
	/* 메인 메뉴에서는 누적 주행시간 미표시 */
	return;
	pIli9488->ILI9488_Draw_Rectangle(0, DT_ROW_Y, 480, 16, gBG_COLOR);
	/* 메인 레이블 */
	pIli9488->draw16_string(8,        DT_ROW_Y, TFT_CYAN, gBG_COLOR, (char*)"총 누적운행시간", 1, 0);
	/* 단위 레이블 — 초기 1회만 그림 */
	pIli9488->draw16_string(DT_X_LYY, DT_ROW_Y, TFT_WHITE, gBG_COLOR, (char*)"년",   1, 0);
	pIli9488->draw16_string(DT_X_LMO, DT_ROW_Y, TFT_WHITE, gBG_COLOR, (char*)"개월", 1, 0);
	pIli9488->draw16_string(DT_X_LDD, DT_ROW_Y, TFT_WHITE, gBG_COLOR, (char*)"일",   1, 0);
	pIli9488->draw16_string(DT_X_LHH, DT_ROW_Y, TFT_WHITE, gBG_COLOR, (char*)"시간", 1, 0);
	pIli9488->draw16_string(DT_X_LMM, DT_ROW_Y, TFT_WHITE, gBG_COLOR, (char*)"분",   1, 0);
	pIli9488->draw16_string(DT_X_LSS, DT_ROW_Y, TFT_WHITE, gBG_COLOR, (char*)"초",   1, 0);
	_prev_drive_time_sec = 0xFFFFFFFFu;  /* 다음 Update_DriveTime() 에서 숫자 강제 갱신 */
}

// ============================================================
// ── 누적 주행시간 숫자만 갱신 (변경된 자리만 리드로우) ───────────
// ============================================================
void LCD_MAIN::Update_DriveTime() {
	/* 메인 메뉴에서는 누적 주행시간 미표시 */
	return;
	/* 리미터 볼륨 0%일 때만 누적 시간 표시 */
	bool limitZero = (pDataClass->limit_speed <= 0);
	static bool _prevLimitZero = true;
	if (limitZero != _prevLimitZero) {
		_prevLimitZero = limitZero;
		if (!limitZero) {
			pIli9488->ILI9488_Draw_Rectangle(0, DT_ROW_Y, 480, 16, gBG_COLOR);
			_prev_drive_time_sec = 0xFFFFFFFFu;
			return;
		}
		Draw_DriveTimeLabels();
	}
	if (!limitZero) return;

	uint32_t total = pDataClass->totalDriveTimeSec;
	if (total == _prev_drive_time_sec) return;

	bool forceAll = (_prev_drive_time_sec == 0xFFFFFFFFu);
	_prev_drive_time_sec = total;

	uint32_t t  = total;
	uint32_t ss = t % 60;  t /= 60;
	uint32_t mm = t % 60;  t /= 60;
	uint32_t hh = t % 24;  t /= 24;
	uint32_t dd = t % 30;  t /= 30;
	uint32_t mo = t % 12;  t /= 12;
	uint32_t yy = t;

	static uint32_t _pyy = 0xFFFFFFFFu, _pmo = 0xFFFFFFFFu, _pdd = 0xFFFFFFFFu;
	static uint32_t _phh = 0xFFFFFFFFu, _pmm = 0xFFFFFFFFu, _pss = 0xFFFFFFFFu;
	if (forceAll) { _pyy = _pmo = _pdd = _phh = _pmm = _pss = 0xFFFFFFFFu; }

	char num[4];
	auto drawNum = [&](int x, uint32_t v, uint32_t& prev) {
		if (v == prev) return;
		prev = v;
		snprintf(num, sizeof(num), "%02lu", (unsigned long)v);
		pIli9488->ILI9488_Draw_Rectangle(x, DT_ROW_Y, DT_NUM_W, 16, gBG_COLOR);
		pIli9488->draw16_string(x, DT_ROW_Y, TFT_CYAN,  gBG_COLOR, num, 1, 0);
	};

	drawNum(DT_X_YY, yy, _pyy);
	drawNum(DT_X_MO, mo, _pmo);
	drawNum(DT_X_DD, dd, _pdd);
	drawNum(DT_X_HH, hh, _phh);
	drawNum(DT_X_MM, mm, _pmm);
	drawNum(DT_X_SS, ss, _pss);
}

void LCD_MAIN::Draw_AlarmBanner()
{
	/* 오버레이 박스 스펙: 260×140, 화면 중앙 */
	const int BOX_W  = 260;
	const int BOX_H  = 140;
	const int BOX_X  = (480 - BOX_W) / 2;   /* 110 */
	const int BOX_Y  = (320 - BOX_H) / 2;   /* 90 */
	const int BORDER = 3;                    /* 테두리 두께 */

	int8_t alarm_idx = 0;
	/* 저전압 경보
	 * 1) 부팅 후 holdSec 동안 감시 억제 (초기 안정화)
	 * 2) 감시 후 전압<=warnV(또는 SOC<=30%)가 holdSec초 연속 지속 -> 경보 ON
	 * 3) 감시 중 정상 전압 복구 -> 카운터 리셋
	 * 4) 경보 중 전압 회복 -> 즉시 경보 해제 */
	{
		static uint32_t _low_batt_start_ms = 0u;
		static bool     _low_batt_alarm    = false;

		float warnV   = (pDataClass->drvCfg.charge_warn_volt > 0.0f)
		                ? pDataClass->drvCfg.charge_warn_volt : 23.6f;
		float holdSec = (pDataClass->drvCfg.low_batt_alarm_sec > 0.0f)
		                ? pDataClass->drvCfg.low_batt_alarm_sec : 30.0f;

		uint32_t now_ms    = HAL_GetTick();
		uint32_t bootDelay = (uint32_t)(holdSec * 1000.0f);

		if (now_ms < bootDelay || _batt_v_display < 1.0f) {
			_low_batt_start_ms = 0u;
			_low_batt_alarm    = false;
		} else {
			bool lowCond = (_batt_soc_pct <= 30.0f || _batt_v_display <= warnV);
			if (_low_batt_alarm) {
				if (!lowCond) { _low_batt_alarm = false; _low_batt_start_ms = 0u; }	} else {
				if (lowCond) {
					if (_low_batt_start_ms == 0u) _low_batt_start_ms = now_ms;
					else if ((now_ms - _low_batt_start_ms) >= bootDelay) _low_batt_alarm = true;
				} else { _low_batt_start_ms = 0u; }
			}
		}
		if (_low_batt_alarm) alarm_idx = 1;
	}
	if(pDataClass->over_heating)                                     alarm_idx = 2;
	if(pDataClass->over_current)                                     alarm_idx = 3;
	if(pDataClass->recv_can_emergency || pDataClass->sysFlag.bisang) alarm_idx = 4;
	/* 전원 투입 시 스위치 불안전 → 최우선 (전원 재투입 전까지 해제 불가) */
	if(pSTM32_IO->isStartupLocked())                                 alarm_idx = 5;

	/* 모든 알람 시 부저 업데이트 (alarm_idx 결정 직후, 항상 실행) */
	/* 전원 기동 인터록(5): 빠른 단속음(100ms ON/200ms OFF) 구분 */
	if (alarm_idx == 5) {
		bool on = (HAL_GetTick() % 300u) < 100u;
		if (on) pSTM32_IO->BEEP_ON(); else pSTM32_IO->BEEP_OFF();
	} else {
		pSTM32_IO->Buzzer_Update(alarm_idx != 0);
	}

	/* 알람 해제 시: 박스 지우고 아래 UI 강제 재드로우 */
	if(alarm_idx == 0) {
		if(prev_alarm_idx != 0) {
			pIli9488->ILI9488_Draw_Rectangle(BOX_X, BOX_Y, BOX_W, BOX_H, gBG_COLOR);
			/* prev 변수 초기화 → 다음 사이클에 전체 UI 재그리기 */
			prev_alarm_idx    = 0;
			prev_blink_on     = -1;
			prev_dir_state    = 0xFF;
			prev_disp_speed10 = -1;
			prev_limit_percent= -1;
			prev_leap_vol     = -1;
			prev_batt_pct     = 0xFF;
			_prev_batt_volt10 = -1;
			prev_lift_state   = 0xFF;
			prev_caster_state = 0xFF;
			_prev_drive_time_sec = 0xFFFFFFFFu;  /* 누적 시간 강제 재드로 */
			_gaugeLabelsDrawn = false;           /* 고정 레이블 재그리기 */
			_prev_fet_temp    = -1;
			_prev_bad_packed  = 0xFFFFFFFFu;
		}
		return;
	}

	bool blink_on = (bool)((HAL_GetTick() / ALARM_BLINK_MS) & 1u);

	/* alarm_idx도 blink_on도 이전과 같으면 재그리기 생략 */
	if(alarm_idx == prev_alarm_idx && (int8_t)blink_on == prev_blink_on)
		return;

	prev_alarm_idx = alarm_idx;
	prev_blink_on  = (int8_t)blink_on;

	uint16_t border_color, bg_color, fg_color;
	const char* title;
	const char* sub1;
	const char* sub2;
	const char* sub3 = nullptr;

	switch(alarm_idx) {
	case 1:
		border_color = TFT_RED;
		bg_color     = TFT_BLACK;
		fg_color     = blink_on ? TFT_RED : TFT_DARKGREY;
		title        = "!! 경 고 !!";
		sub1         = "배터리 부족";
		sub2         = "충전 하세요";
		break;
	case 2:
		border_color = TFT_YELLOW;
		bg_color     = TFT_BLACK;
		fg_color     = blink_on ? TFT_YELLOW : TFT_DARKGREY;
		title        = "!! 경 고 !!";
		sub1         = "모터 과열";
		sub2         = "운행 중지";
		break;
	case 3:
		border_color = TFT_ORANGE;
		bg_color     = TFT_BLACK;
		fg_color     = blink_on ? TFT_ORANGE : TFT_DARKGREY;
		title        = "!! 경 고 !!";
		sub1         = "모터 과전류";
		sub2         = "운행 중지";
		break;
	case 4:
		border_color = TFT_RED;
		bg_color     = TFT_CYAN;
		fg_color     = blink_on ? TFT_RED : TFT_DARKGREY;
		title        = "!! 비상정지 !!";
		sub1         = "EMERGENCY STOP";
		sub2         = "비상스위치 확인하세요";
		sub3         = nullptr;
		break;
	default: /* 5: 전원 투입 기동 인터록 */
		border_color = TFT_YELLOW;
		bg_color     = TFT_BLACK;
		fg_color     = blink_on ? TFT_YELLOW : TFT_DARKGREY;
		title        = "!! 기동 불가 !!";
		sub1         = "스위치 중립후 재기동";
		sub2         = "FNR=중립 / RUN=OFF";
		sub3         = nullptr;
		break;
	}

	/* ── 박스 배경 + 테두리 ── */
	pIli9488->ILI9488_Draw_Rectangle(BOX_X, BOX_Y, BOX_W, BOX_H, bg_color);
	/* 외곽 테두리: BORDER 두께만큼 겹쳐 그리기 */
	for(int i = 0; i < BORDER; i++) {
		pIli9488->Draw_Hollow_Rectangle_Coord(
			BOX_X + i, BOX_Y + i,
			BOX_X + BOX_W - 1 - i, BOX_Y + BOX_H - 1 - i,
			blink_on ? border_color : TFT_DARKGREY);
	}

	/* ── 타이틀 텍스트 (×2 크기, 중앙) ── */
	int tw = pIli9488->draw16_length((char*)title, 2);
	int tx = BOX_X + (BOX_W - tw) / 2;
	pIli9488->draw16_string(tx, BOX_Y + 8, fg_color, bg_color, (char*)title, 2, 0);

	/* ── 구분선 (타이틀 아래 — 타이틀 이후 그려야 덮이지 않음) ── */
	const int SEP_Y = BOX_Y + 38;
	pIli9488->ILI9488_Draw_Horizontal_Line(BOX_X + BORDER, SEP_Y,
	                                        BOX_W - BORDER*2,
	                                        blink_on ? border_color : TFT_DARKGREY);

	/* ── 정보 라인 1 (×1 크기, 중앙) ── */
	tw = pIli9488->draw16_length((char*)sub1, 1);
	tx = BOX_X + (BOX_W - tw) / 2;
	pIli9488->draw16_string(tx, SEP_Y + 10, fg_color, bg_color, (char*)sub1, 1, 0);

	/* ── 정보 라인 2 (×1 크기, 중앙) ── */
	tw = pIli9488->draw16_length((char*)sub2, 1);
	tx = BOX_X + (BOX_W - tw) / 2;
	pIli9488->draw16_string(tx, SEP_Y + 34, fg_color, bg_color, (char*)sub2, 1, 0);

	/* ── 정보 라인 3 (선택, ×1 크기, 중앙) ── */
	if (sub3 != nullptr) {
		tw = pIli9488->draw16_length((char*)sub3, 1);
		tx = BOX_X + (BOX_W - tw) / 2;
		pIli9488->draw16_string(tx, SEP_Y + 54, fg_color, bg_color, (char*)sub3, 1, 0);
	}

	/* ── 하단: 알람 인덱스/VCU 상태 표시 ── */
	char info_buf[24];
	snprintf(info_buf, sizeof(info_buf), "CODE: %02d", (int)alarm_idx);
	tw = pIli9488->draw16_length(info_buf, 1);
	tx = BOX_X + (BOX_W - tw) / 2;
	pIli9488->draw16_string(tx, SEP_Y + 60, TFT_LIGHTGREY, bg_color, info_buf, 1, 0);
}

void LCD_MAIN::Draw_Home()
{
	printf("+++++++Draw_Home+++++++++++\r\n");
	pIli9488->ILI9488_Draw_Rectangle(MAIN_X, MAIN_Y, 480, 320, gBG_COLOR);
	if(pSTM32_IO->navi_state.system_setup) Draw_TopMenu_seljung();
	else Draw_TopMenu_Form();
	/* 메인 메뉴에서는 누적 주행시간 미표시 — Draw_DriveTimeLabels() 호출 제거 */
}


//순차적으로 디스플레이 에러 메세지
void LCD_MAIN::Update_StatusMessage(){
	return;
/*	typedef struct _STATUS
	{
		string  str_id;
		uint16_t color_id;
	}STATUS;
	vector<STATUS> vStatusStr;
	STATUS mStatus;
	uint16_t color;
	//-----------      0          1               2             3            4            5             6         7	         8	      9		  10         11            12        13
	string str[14] =
			{ "경농산업", "히터가동", "이상고온오류", "이상저온오류", "항온동작중", "센서통신이상", "문열림",
					"HTC이상", "OCR이상", "경농산업","제상중","콤프전류이상","팬전류이상","히터전류이상"};
	vStatusStr.clear();

	//if(pDataClass->reg.relay[HEATER_RY].LED)		   { mStatus.str_id=str[1]; mStatus.color_id=TFT_YELLOW;vStatusStr.push_back(mStatus);}
	if(pDataClass->reg.sysFlag.b.HIGH_TEMPER_ALARM_ON) { mStatus.str_id=str[2]; mStatus.color_id=TFT_YELLOW;vStatusStr.push_back(mStatus);}
	if(pDataClass->reg.sysFlag.b.LOW_TEMPER_ALARM_ON)  { mStatus.str_id=str[3]; mStatus.color_id=TFT_WHITE;vStatusStr.push_back(mStatus);}
	if(pDataClass->reg.sysFlag.b.SUPER_COOL_HANGON)    { mStatus.str_id=str[4]; mStatus.color_id=TFT_YELLOW;vStatusStr.push_back(mStatus);}
	if(pDataClass->reg.sysFlag.b.SENSOR_COMM_ERROR)    { mStatus.str_id=str[5]; mStatus.color_id=TFT_RED;vStatusStr.push_back(mStatus);}
	if(pDataClass->reg.sysFlag.b.CHANGGO_OPEN_DOOR)    { mStatus.str_id=str[6]; mStatus.color_id=TFT_WHITE;vStatusStr.push_back(mStatus);}
	if(pDataClass->bGPIO_HTC)			               { mStatus.str_id=str[7]; mStatus.color_id=TFT_WHITE;vStatusStr.push_back(mStatus);}
	if(pDataClass->bOCR_ERROR)						   { mStatus.str_id=str[8]; mStatus.color_id=TFT_WHITE;vStatusStr.push_back(mStatus);}

	if(pDataClass->reg.relay[COMP_RY].error)       	   { mStatus.str_id=str[11]; mStatus.color_id=TFT_WHITE;vStatusStr.push_back(mStatus);}
	if(pDataClass->reg.relay[EVAFAN_RY].error)         { mStatus.str_id=str[12]; mStatus.color_id=TFT_WHITE;vStatusStr.push_back(mStatus);}
	if(pDataClass->reg.relay[HEATER_RY].error)         { mStatus.str_id=str[13]; mStatus.color_id=TFT_WHITE;vStatusStr.push_back(mStatus);}

	//printf("@@@@@[0]vStatusStr.size()[%d]\r\n",vStatusStr.size());
	//printf("\r\n@@@@@[0]vStatusStr.size()[%d]\r\n",vStatusStr.size());
	if(vStatusStr.size()==0){
		mStatus.str_id=str[0]; mStatus.color_id=TFT_GREEN;vStatusStr.push_back(mStatus);
	}
	Update_StatusMessage_cnt %= vStatusStr.size();
	string dis_str=vStatusStr[Update_StatusMessage_cnt].str_id;
	color=vStatusStr[Update_StatusMessage_cnt].color_id;//ALARM_STRING_NORMAL_COLOR;
	Footer_Message((char*)dis_str.c_str(), 15, 280, 210, color);
	Update_StatusMessage_cnt++;*/
}

//void LCD_MAIN::Update_StateMark()
//{
//	//uint16_t modem_state_color=TFT_LIGHTGREY;
//	uint16_t zigbee_state_color=TFT_LIGHTGREY;
//	int len,xpos;
//	char buf[32]={0,};
//	//printf("Build: %s %s\n", __DATE__, __TIME__);
//	sprintf(buf,"Rev %.1f %s %s",(float)REV_NUM/10.0f,  __DATE__, __TIME__);
//	if(pZIGBEE->zigbee_remain) zigbee_state_color=MINJI_GREEN;
//	pIli9488->Draw_Filled_Circle(300, 10, 5, zigbee_state_color);
//	len=pIli9488->draw16_string(300+12, 2, MINJI_GRAY, MAIN_BG_COLOR, (char*)buf, 1, 0);
//
//}

ITEM_DISPLAY_STRING LCD_MAIN::Navi_MENU_updn_make_string(uint8_t sub, uint8_t item)
{
	ITEM_DISPLAY_STRING dis_str;
	MENU_ITEM_STRING menu_string;

	//MENU_DATA menu_value;
	uint16_t menu_value[16];

	int posA, posB, posC, iA,iB,iC;
	int sub_menu_cnt = UI_Info.sub_menu_cnt[sub];
	posA = (item > 0) ? item - 1 : sub_menu_cnt - 1; //
	posB = item;
	posC = ((item + 1) >= sub_menu_cnt) ? 0 : item + 1; //

	dis_str=mk_Item_string(sub, posA,posB, posC);

	memcpy(&menu_string,&UI_Info.value_arry[sub],sizeof(menu_string));
	if(sub==0)	memcpy(menu_value,&pDataClass->setup_data.system_conf1, sizeof(SYSTEM_CONF1));
	else if(sub==1)	memcpy(menu_value,&pDataClass->setup_data.system_conf2,sizeof(SYSTEM_CONF2));

	if(sub==0){//battery voltage display
		menu_value[1]=voltage_table[menu_value[1]];
	}

	iA=	menu_value[posA];
	iB=	menu_value[posB];
	iC=	menu_value[posC];

	sprintf(dis_str.A_val, menu_string.str[posA],iA);
	sprintf(dis_str.B_val, menu_string.str[posB],iB);
	sprintf(dis_str.C_val, menu_string.str[posC],iC);

#if 0
 	printf("item[%d] ##POS A:%d B:%d C:%d\r\n",item, posA, posB, posC);
	printf("item[%d] ##STR A:%s B:%s C:%s\r\n",item, dis_str.A_str, dis_str.B_str, dis_str.C_str);
	printf("item[%d] VALUE A:%s B:%s C:%s\r\n",item, dis_str.A_val, dis_str.B_val, dis_str.C_val);
#endif
	return dis_str;
}


void LCD_MAIN::Navi_Draw_Item_ValueUpdate(NAVI_BIT navi, int16_t position)
{

	uint8_t sub, item;
	int value,lvalue;
	uint16_t menu_value[16];
	ITEM_DISPLAY_STRING dis_str;
	int ypos;
	sub = navi.sub;
	item = navi.item;   //타이틀 건너뛰고
	ypos = Navi_Item_Ypos(item);   //item 0 --> 1에 그림

	if(sub==0)	memcpy(menu_value,&pDataClass->setup_data.system_conf1, sizeof(SYSTEM_CONF1));
	else memcpy(menu_value,&pDataClass->setup_data.system_conf2, sizeof(SYSTEM_CONF2));
	value = menu_value[item];
	//value = pDataClass->setup_data.data_arry[sub].idata[item];
	value=value+position;
	//if(abs(position)>1)value=(value/10)*10;

	printf("(xxxx)>>>Navi_Draw_Item sub[%d] item[%d] value[%d] position[%d]\r\n",	sub, item, value, position);

	switch (item)
	{
	case 0:
		break;
	case 1:
		switch(sub){
		case 0://Battery voltage
			if (value<0)value = 0;
			else if (value > 5)value = 5;
			break;
		case 1://tottle offset
			if (value<0)value = 0;
			else if (value > 500)value = 500;
			break;
		}
		//UI_Data.data_arry[sub].idata[item] = value;
	case 2:
		switch(sub){
		case 0://Limit Current
			if (value<0)value = 0;
			else if (value > 300)value = 300;
			break;
		case 1://tottle inflection
			if (value<0)value = 0;
			else if (value > 1000)value = 1000;
			break;
		}
		//UI_Data.data_arry[sub].idata[item] = value;
		//printf("(zzzzz)>>>Navi_Draw_Item sub[%d] item[%d] value[%d] position[%d]\r\n",	sub, item, value, position);
		break;
	case 3://트로틀옵셋
		switch(sub){
		case 0://Limit Motor temperature
			if (value<0)value = 0;
			else if (value > 150)value = 150;
			break;
		case 1://forward
			if (value<0)value = 0;
			else if (value > 100)value = 100;
			break;
		}
		//UI_Data.data_arry[sub].idata[item] = value;
		break;
	case 4://Accel
		switch(sub){
		case 0://Limit FETr temperature
			if (value<0)value = 0;
			else if (value > 150)value = 150;
			break;
		case 1://backward
			if (value<0)value = 0;
			else if (value > 100)value = 100;
			break;
		}
		//UI_Data.data_arry[sub].idata[item] = value;
	case 5:	//Decel
		switch(sub){
		case 0://Low Battery
			if (value<0)value = 0;
			else if (value > 80)value = 80;
			break;
		case 1://Accel
			if (value<0)value = 0;
			else if (value > 100)value = 100;
			break;
		}
		//UI_Data.data_arry[sub].idata[item] = value;
		break;
	case 6:
		switch(sub){
		case 0://cart type 0:궤도 1:바퀴
			if (value<0)value = 0;
			else if (value > 1)value = 1;
		case 1://Decel
			if (value<0)value = 0;
			else if (value > 100)value = 100;
			break;
		}
		//UI_Data.data_arry[sub].idata[item] = value;
		break;

	case 7:
		switch(sub){
		case 0://Motor1 Polarity
			if (value<0)value = 0;
			else if (value > 1)value = 1;
			break;
		case 1://Brake delay
			if (value<0)value = 0;
			else if (value > 600)value = 600;
			break;
		}
		//UI_Data.data_arry[sub].idata[item] = value;
		break;
	case 8: //브레이크지연(ms)
		switch(sub){
		case 0://Motor2 Polarity
			if (value<0)value = 0;
			else if (value > 1)value = 1;
			break;
		case 1://Brake rate
			if (value<0)value = 0;
			else if (value > 10)value = 10;
			break;
		}
		//UI_Data.data_arry[sub].idata[item] = value;
	default:
		break;
	}

	menu_value[item]=value;
	if(sub==0)	memcpy(&pDataClass->setup_data.system_conf1, menu_value, sizeof(SYSTEM_CONF1));
	else memcpy(&pDataClass->setup_data.system_conf2, menu_value, sizeof(SYSTEM_CONF2));

	//pDataClass->setup_data.data_arry[sub].idata[item] = value;
	dis_str = Navi_MENU_updn_make_string(sub, item);
	pIli9488->ILI9488_Draw_Filled_Rectangle_Coord(SET_VALUE_REF_X, ypos, 480,	ypos + 30, ITEM_BG_COLOR);
	pIli9488->draw16_string(SET_VALUE_REF_X, ypos, ITEM_SELECTED_COLOR, ITEM_BG_COLOR, (char*) dis_str.B_val, 2, 0);

}


void LCD_MAIN::NAVI_Draw_TopMode(NAVI_BIT navi)
{
	//DRAW_MUTEX = 1;
	//if (navi.system_setup==0) Draw_Home();
	//else Navi_Draw_Sub(navi);
	//DRAW_MUTEX = 0;
	Draw_Home();
}

void LCD_MAIN::Draw_Key_Event()
{
	NAVI_BIT navi=uiEvent.navi;
	MENU_DRAW_EVENT draw_event=uiEvent.draw_event;
	int16_t position=uiEvent.position;
	uiEvent.event_flag=0;

	switch (draw_event)
	{
	case KEY_HOME_SETUP_EVENT: //top_mode change
		//pFlashClass->SPI_FLASH_UPDATE_SELJUNG();//ppp 23.02.03
		NAVI_Draw_TopMode(navi);
		break;
	case KEY_TOP_MODE_SETUP_NEXT_EVENT: //change sub
		Navi_Draw_Sub(navi.sub);
		break;
	case KEY_TOP_MODE_ITEM_EVENT: //change sub
		Navi_Draw_Item(navi.sub, navi.item, 1, 1);
		break;
	case KEY_ITEM_VALUE_UPDN_EVENT:
		Navi_Draw_Item_ValueUpdate(navi, position);
		break;
	case KEY_SELJUNG_UPDN_EVENT: //SetTemperature
		//Update_Display_Seljung((TOP_MENU) navi.top_title);
		//pFlashClass->SPI_FLASH_UPDATE_SELJUNG();//ppp 23.02.03
		break;
	case KEY_TOP_MENU_CHANGE_EVENT:
		//Draw_Home((TOP_MENU) navi.top_title);
		//pFlashClass->SPI_FLASH_UPDATE_SELJUNG();//ppp 23.02.03
		break;
	default:
		break;

	}
	//pFlashClass->SPI_FLASH_UPDATE_SELJUNG(); //ppp 23.02.03
}

void LCD_MAIN::NAVI_ChangeMode(NAVI_BIT navi, MENU_DRAW_EVENT draw_event, int16_t position)
{
	uiEvent.navi=navi;
	uiEvent.draw_event=draw_event;
	uiEvent.position=position;
	uiEvent.event_flag=1;
}

void LCD_MAIN::update_DrawMainMenu(uint8_t update)
{
	/* 드라이브 설정 메뉴 활성 중이면 설정 화면만 그리기 */
	if (pSTM32_IO->inDrvSetting) {
		pSTM32_IO->drvMenu.draw();
		return;
	}

	switch(update){
	case 0:
		Update_Display_status();
		break;
	case 1:
#ifdef SENSOR
		Update_Display_measured();
#endif
		break;

	}

//	if (update == 0)
//	{
//		//Update_Icon((TOP_MENU) pSTM32_IO->navi_state.top_title);
//		Update_StatusMessage();
//		//Draw_nick_name();
//	}

}


unsigned int LCD_MAIN::draw7Number(long n, unsigned int xLoc, unsigned int yLoc, char cS, unsigned int fC, unsigned int bC, char nD, uint8_t dash) {
	unsigned int num = abs(n), i, s, t, w, col, h, x, y, si = 0, j = 1, d = 0;
	unsigned int S2 = 5 * cS;                     // width of horizontal segments   5 times the cS
	unsigned int S3 = 2 * cS;                     // thickness of a segment 2 times the cs
	unsigned int S4 = 5 * cS;                     // height of vertical segments 7 times the cS
	unsigned int x1 = cS + 1;                     // starting x location of horizontal segments
	unsigned int x2 = S3 + S2 + 1;                // starting x location of right side segments
	unsigned int y1 = yLoc + x1;                  // starting y location of top side segments
	unsigned int y3 = yLoc + S3 + S4 + 1;         // starting y location of bottom side segments
	// actual x,y locations and direction of all 7 segments
	unsigned int seg[7][2] = {{x1, yLoc}, {x2, y1}, {x2, y3 + x1}, {x1, (2 * y3) - yLoc}, {0, y3 + x1}, {0, y1}, {x1, y3}};
	// segment defintions for all 10 numbers plus blank and minus sign bit mapped as typical segment labels (*,g,f,e,d,c,b,a)
	static const unsigned char nums[12] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x67, 0x00, 0x40};
	unsigned char c, cnt, lcnt;
	unsigned int lfC,lbC;

	c = abs(cS);                                  // get character size between 1 and 10 ignoring sign
	if (c>10) c= 10;
	if (c<1) c = 1;

	cnt = abs(nD);                                // get number of digits between 1 and 10 ignoring sign
	lcnt=cnt;
	if (cnt > 10) cnt = 10;
	if (cnt < 1) cnt = 1;

	d = S2+(3*S3)+2+cS;                              // width of one number
	xLoc += (cnt-1) * d;                          // set starting x at last digit location

	while( cnt > 0) {                             // for cnt number of places
		--cnt;
		lfC=fC; lbC=bC;
		if (num > 9) i = num%10;                    // get the last digit
		else if (!cnt && n<0) i = 11;               // show minus sign if 1st position and negative number
		else if (nD < 0 && !num) i = 10;            // show blanks if remaining number is zero
		else i = num;

		num = num/10;                               // trim this digit from the number
		if(dash>0)i=11;
//printf("lcnt[%d] cnt[%d] i[%d]\r\n",lcnt,cnt, i);
//if(wozero){	if(lcnt>1 && cnt==0 && i==0) lfC=lbC;}
		for (j = 0; j < 7; ++j) {                   // draw all seven segments

			if (nums[i] & (1 << j)) col = lfC;         // if segment is On use foreground color
			else col = lbC;                            // else use background color

			if (j==0 || j==3 || j==6) {

				w = S2;                                 // Starting width of segment (side)
				x = xLoc + seg[j][0] + cS;              // starting x location
				y = seg[j][1];                          // starting y location
				t = y + S3;                             // maximum thickness of segment
				h = y + S3/2;                           // half way point thickness of segment


				while (y < h) {                         // until y location = half way
					pIli9488->ILI9488_Draw_Horizontal_Line(x, y, w, col);      // Draw a horizontal segment top
					++y;                                  // move the y position by 1
					--x;                                  // move the x position by -1
					w += 2;                               // make the line wider by 2
				}

				while (y < t) {                         //finish drawing horizontal bottom
					pIli9488->ILI9488_Draw_Horizontal_Line(x, y, w, col);      // Draw Horizonal segment bottom
					++y;                                  // keep moving the y or y draw position until t
					++x;                                  // move the length or height starting position back the other way.
					w -= 2;                               // move the length or height back the other way
				}

			} else {

				w = S4;                                 // Starting height of segment (side)
				x = xLoc + seg[j][0];                   // starting x location
				y = seg[j][1] + cS;                     // starting y location
				t = x + S3;                             // maximum thickness of segment
				h = x + S3/2;                           // half way point thickness of segment

				while (x < h) {                         // until x location = half way
					pIli9488->ILI9488_Draw_Vertical_Line(x, y, w, col);      // Draw a vertical line right side
					++x;                                  // move the x position by 1
					--y;                                  // move the y position by -1
					w += 2;                               // make the line wider by 2
				}
				while (x < t) {
					pIli9488->ILI9488_Draw_Vertical_Line(x, y, w, col);      // Draw a vertical line right side
					++x;                                  // move the x position by 1
					++y;                                  // move the length or height starting position back the other way.
					w -= 2;                               // move the length or height back the other way
				}
			}
		}
		xLoc -=d;                                   // move to next digit position
	}
	return (d*nD);
}

uint16_t LCD_MAIN::draw_humidity_2FND(int n, uint16_t x, uint16_t y, uint16_t cs, uint16_t fc,  uint16_t bc){
	uint16_t xpos, ypos;
	n= n/10;
	if(n<0)n=0;
	else if(n>99)n=99;
	xpos=x+(7*cs);
	ypos=y+(7*cs);
	draw7Number(n, xpos, y, cs, fc, bc, 2, 0);
	xpos=x+(7*cs)+(11*cs*2);
	return xpos;
}

uint16_t LCD_MAIN::draw_3FND(int n, int x, uint16_t y, uint16_t cs, uint16_t fc,  uint16_t bc, uint8_t dash){
	//n=-17;
	uint8_t digit;
	uint8_t adj_cs=cs/2;
	uint16_t xpos, ypos,len;
	uint8_t minus_flag=(n<0)?1:0;
	int dot_pos0,dot_pos1;
	dot_pos0=x+(18*cs);
	dot_pos1=x+(30*cs);
	n=abs(n);
	xpos=x+(7*cs);
	ypos=y+(7*cs);
	digit=(n>99)?3:2;
//clear+++
	len=draw7Number(888, xpos, y, cs, bc, bc, 3, dash);
	if(!minus_flag) pIli9488->ILI9488_Draw_HLineW(x, ypos, 5*cs, 2*cs, bc);
	pIli9488->Draw_Filled_Circle( dot_pos0, y+(15*cs), cs, bc);
	pIli9488->Draw_Filled_Circle( dot_pos1, y+(15*cs), cs, bc);
//clear---
	digit=(n>99)?3:2;
	len=draw7Number(n, xpos, y, cs, fc, bc, digit, dash);
	xpos+=len;
	if(digit==2)pIli9488->Draw_Filled_Circle( dot_pos0, y+(15*cs), cs, fc);
	else pIli9488->Draw_Filled_Circle( dot_pos1, y+(15*cs), cs, fc);
	if(minus_flag)	{
		pIli9488->ILI9488_Draw_HLineW(x, ypos, 5*cs, 2*cs, fc);
	}
	return xpos;
}

uint16_t LCD_MAIN::draw_3FND_dd(int n, int x, uint16_t y, uint16_t cs, uint16_t fc,  uint16_t bc, uint8_t dash){
	//n=-17;
	uint8_t digit;
	//uint8_t adj_cs=cs/2;
	uint16_t xpos, ypos,len;
	uint8_t minus_flag=(n<0)?1:0;
	int dot_pos0,dot_pos1;
	dot_pos0=x+(18*cs)+3;
	dot_pos1=x+(30*cs)+3;
	n=abs(n);
	xpos=x+(7*cs);
	ypos=y+(7*cs);
	digit=(n>99)?3:2;
//clear+++
	len=draw7Number(888, xpos, y, cs, bc, bc, 3, dash);
	if(!minus_flag) pIli9488->ILI9488_Draw_HLineW(x, ypos, 5*cs, 2*cs, bc);
	pIli9488->Draw_Filled_Circle( dot_pos0, y+(15*cs), cs, bc);
	pIli9488->Draw_Filled_Circle( dot_pos1, y+(15*cs), cs, bc);
//clear---
	digit=(n>99)?3:2;
	len=draw7Number(n, xpos, y, cs, fc, bc, digit, dash);
	xpos+=len;
	if(digit==2)pIli9488->Draw_Filled_Circle( dot_pos0, y+(15*cs), cs, fc);
	else pIli9488->Draw_Filled_Circle( dot_pos1, y+(15*cs), cs, fc);
	if(minus_flag)	{
		pIli9488->ILI9488_Draw_HLineW(x, ypos, 5*cs, 2*cs, fc);
	}
	return xpos;
}


uint16_t LCD_MAIN::draw_4FND(int n1, int n2, uint16_t x, uint16_t y, uint16_t cs, uint16_t fc,  uint16_t bc){
	uint16_t xpos,len;
	len=draw7Number(n1, x, y, cs, fc, bc, 2,1);
	xpos=x+len;
	pIli9488->Draw_Filled_Circle( xpos+(1*cs), y+(4*cs), cs, fc);
	pIli9488->Draw_Filled_Circle( xpos+(1*cs), y+(11*cs), cs, fc);
	len=draw7Number(n2,xpos+(4*cs), y, cs,fc,bc,2,0);
	xpos+=len;
	return xpos;
}

void LCD_MAIN::Navi_Draw_Sub(uint8_t sub)
{
	int i, sub_menu_cnt;
	sub_menu_cnt = UI_Info.sub_menu_cnt[sub];
//draw sub title++
	pIli9488->ILI9488_Draw_Filled_Rectangle_Coord(0, 0, 480, 320, TFT_WHITE);
//draw sub title--
//	pSTM32_IO->on_item_drawing = 1;
//	pSTM32_IO->cancel_key = 0;
	for (i = 0; i < sub_menu_cnt; i++)
	{
		//printf("Navi_Draw_Sub[%d]\r\n",i);
		if (i == 0) Navi_Draw_Item(sub, 0, 1, 0);
		else Navi_Draw_Item(sub, i, 0, 0);
	}
//	pSTM32_IO->on_item_drawing = 0;
}
uint16_t LCD_MAIN::Navi_Item_Ypos(uint8_t item)
{
	uint16_t item_pos;
	uint16_t ypos = 0;
	item_pos = item;
	ypos = ITEM_START_Y + (item_pos * ITEM_HEIGHT);
	return ypos;
}


ITEM_DISPLAY_STRING LCD_MAIN::mk_Item_string(uint8_t sub, int posA, int posB, int posC){
	ITEM_DISPLAY_STRING dis_str;
	sprintf(dis_str.A_str, "%s",UI_Info.item_num_arry[sub].str[posA]);
	sprintf(dis_str.B_str, "%s",UI_Info.item_num_arry[sub].str[posB]);
	sprintf(dis_str.C_str, "%s",UI_Info.item_num_arry[sub].str[posC]);
	return dis_str;
}



void LCD_MAIN::Navi_Draw_Item( uint8_t sub, uint8_t item, uint8_t selected,	uint8_t renewal)
{
	ITEM_DISPLAY_STRING dis_str;
	//uint8_t sub = 0;//navi.sub;
	uint16_t select_color=TFT_BLUE_SKY;//ITEM_SELECTED_COLOR

	int xpos = ITEM_START_X;
	int sub_menu_cnt = 9;//UI_Info.sub_menu_cnt[sub];
	int A_pos = (item > 0) ? item - 1 : sub_menu_cnt - 1; //
	int B_pos = item;
	int C_pos = ((item + 1) >= sub_menu_cnt) ? 0 : item + 1; //

	int A_Ypos = ITEM_START_Y + (A_pos * ITEM_HEIGHT);
	int B_Ypos = ITEM_START_Y + (B_pos * ITEM_HEIGHT);
	int C_Ypos = ITEM_START_Y + (C_pos * ITEM_HEIGHT);

	printf("11111>>>Navi_Draw_Item sub[%d] item[%d] \r\n",sub, item);

	//dis_str = Navi_MENU(sub, item);
	dis_str=Navi_MENU_updn_make_string(sub, item);

	if (selected)
	{
		if (renewal)
		{
			//이전거 지우기
			pIli9488->draw16_string(xpos, A_Ypos, TFT_BLACK, ITEM_BG_COLOR,(char*) dis_str.A_str, 2, 0);
			pIli9488->draw16_string(SET_VALUE_REF_X, A_Ypos, TFT_BLACK,ITEM_BG_COLOR, (char*) dis_str.A_val, 2, 0);
			pIli9488->draw16_string(xpos, C_Ypos, TFT_BLACK, ITEM_BG_COLOR,(char*) dis_str.C_str, 2, 0);
			pIli9488->draw16_string(SET_VALUE_REF_X, C_Ypos, TFT_BLACK,ITEM_BG_COLOR, (char*) dis_str.C_val, 2, 0);
		}
		//현재거 쓰기
		pIli9488->draw16_string(xpos, B_Ypos, select_color,ITEM_BG_COLOR, (char*) dis_str.B_str, 2, 0);
		pIli9488->draw16_string(SET_VALUE_REF_X, B_Ypos, select_color,	ITEM_BG_COLOR, (char*) dis_str.B_val, 2, 0);//[1/6]
	}
	else
	{
		pIli9488->draw16_string(xpos, B_Ypos, TFT_BLACK, ITEM_BG_COLOR,(char*) dis_str.B_str,2, 0);
		pIli9488->draw16_string(SET_VALUE_REF_X, B_Ypos, TFT_BLACK,ITEM_BG_COLOR, (char*) dis_str.B_val,2, 0);
	}
//DrawFontTTF16Asc
}
