//#include "keypad_adc.h"
#include "extern.h"
#include "adc.h"
#include "tim.h"
//#include "sub_menu_string.h"

#define MAX_CTRL_STEP 3
#define SENSOR_NUM 3

//#define KEY_UP 			0x01
//#define KEY_DN     		0x02
#define KEY_DETAIL     	0x04
#define KEY_HOME_MENU   0x10
#define KEY_SETUP_NEXT  0x20
#define KEY_ITEM        0x40
#define LONG_PRESS_ON_CNT    30
#define LONG_PRESS_OFF_CNT   10

//extern RTC_API *pRTC_API;
//extern DATA_CLASS *pDataClass;

STM32_IO *pSTM32_IO;

extern uint8_t sub_item_cnt_arry[4][8][4];

bool buttonState();

STM32_IO::STM32_IO() {
	STM32_IO_init();

}

STM32_IO::~STM32_IO() {
}

void STM32_IO::STM32_IO_init(){
	memset(&navi_state, 0, sizeof(navi_state));
	vKEY_BUFFER.clear();
	//vRELAY_CONTROL_EVENT.clear();
}

void STM32_IO::BEEP_ON(void){
	buzzer_cnt = 0;
	HAL_GPIO_WritePin(pRY5_GPIO_Port, pRY5_Pin, GPIO_PIN_SET);
}
void STM32_IO::BEEP_OFF(void) {
	HAL_GPIO_WritePin(pRY5_GPIO_Port, pRY5_Pin, GPIO_PIN_RESET);
}

/* 저전압 경보 부저: 1초 주기 200ms ON / 800ms OFF */
void STM32_IO::Buzzer_Update(bool active) {
	if (inDrvSetting) { BEEP_OFF(); return; }  /* 설정모드 중 부저 금지 */
	bool on = active && ((HAL_GetTick() % 1000u) < 200u);
	if (on) BEEP_ON(); else BEEP_OFF();
}

#define LEAP_KEY_TIMEOUT 5

void STM32_IO::Push_Key(){
	uint8_t xx=0;
	static uint8_t btn_timeout=LEAP_KEY_TIMEOUT;
	if(btn_timeout>0)btn_timeout--;

	/* ── 1. 방향/리프트 스위치 (하드웨어 raw → gCurrentSwitch) ── */
	if(!navi_state.system_setup) {
		xx=0;
		if(!!(HAL_GPIO_ReadPin(pIO_AN_GPIO_Port, pIO_AN_Pin))==0) xx=1;
		else if(!!(HAL_GPIO_ReadPin(pIO_AP_GPIO_Port, pIO_AP_Pin))==0) xx=2;
		gCurrentSwitch.fnr=xx;

		xx=0;
		if(!!(HAL_GPIO_ReadPin(pIO_BN_GPIO_Port, pIO_BN_Pin))==0) xx=1;
		else if(!!(HAL_GPIO_ReadPin(pIO_BP_GPIO_Port, pIO_BP_Pin))==0) xx=2;
		gCurrentSwitch.x_lift=xx;

		xx=0;
		if(!!(HAL_GPIO_ReadPin(pIO_CN_GPIO_Port, pIO_CN_Pin))==0) xx=1;
		else if(!!(HAL_GPIO_ReadPin(pIO_CP_GPIO_Port, pIO_CP_Pin))==0) xx=2;
		gCurrentSwitch.c_lift=xx;
	}

	/* ── 2. Run(cruse) 버튼 - 1P (momentary) ── */
	gCurrentSwitch.cruse = (!!(HAL_GPIO_ReadPin(pIO_1P_GPIO_Port, pIO_1P_Pin))==0) ? 1u : 0u;

	/* ── 3. Emergency 버튼 - 2P ── */
	gCurrentSwitch.emergency = (!!(HAL_GPIO_ReadPin(pIO_2P_GPIO_Port, pIO_2P_Pin))==0) ? 1u : 0u;

	/* ── 3b. 전원 투입 시 최초 1회 안전 점검 ── */
	if (!_startupChecked) {
		_startupChecked = true;
		if (gCurrentSwitch.fnr != 0 || gCurrentSwitch.cruse != 0) {
			_startupLocked = true;
			printf("[SAFETY] 전원 투입 시 스위치 불안전 상태! fnr=%d cruse=%d → 잠금\r\n",
				gCurrentSwitch.fnr, gCurrentSwitch.cruse);
		}
	}

	/* ── 3c. 시작 잠금 중: 모든 구동 입력 차단 ── */
	if (_startupLocked) {
		if (gCurrentSwitch.fnr == 0 && gCurrentSwitch.cruse == 0) {
			_startupLocked = false;
			printf("[SAFETY] switch neutral -> lock released\r\n");
		} else {
			gCurrentSwitch.fnr   = 0;
			gCurrentSwitch.cruse = 0;
			gCurrentSwitch.leap  = 0;
			pDataClass->Leap_TimeOut = 0;
			leapState = 0;
			return;
		}
	}

	/* ── 4. FNR 중립 시 cruse/leap 강제 해제 ── */
	if(gCurrentSwitch.fnr==0){
		gCurrentSwitch.cruse = 0;
		gCurrentSwitch.leap  = 0;
		pDataClass->Leap_TimeOut = 0;
		leapState = 0;   /* 소폭 상태 머신 리셋 */
	}

	/* ── 4b. 크루즈(1P) 눌리면 소폭 강제 해제 (배타 관계) ── */
	if(gCurrentSwitch.cruse && gCurrentSwitch.leap){
		gCurrentSwitch.leap = 0;
		pDataClass->Leap_TimeOut = 0;
		leapState = 0;
	}

	/* ── 5. Leap 버튼 UX (1N) ──────────────────────────────────────────
	 *  상태머신 (leapState):
	 *    0 IDLE        : 소폭 꺼짐
	 *    1 RUNNING_HELD: 누르는 동안 구동 → 뗄 때 LATCHED 전환
	 *    2 LATCHED     : 발 떼도 자동 구동 → 다시 누르면 STOP_ARMED
	 *    3 STOP_ARMED  : LATCHED 중 눌림 → 뗄 때 정지(IDLE)
	 * ─────────────────────────────────────────────────────────────── */
	{
		bool leapNow = (!!(HAL_GPIO_ReadPin(pIO_1N_GPIO_Port, pIO_1N_Pin))==0);

		/* 설정 메뉴 진입 후 버튼 뗄 때까지 전체 무시 */
		if (leapIgnoreUntilRelease) {
			if (!leapNow) {
				leapIgnoreUntilRelease = false;
				leapWasDown = false;
			}
			return;
		}

		/* Leap_TimeOut 만료 → 강제 IDLE */
		if (leapState != 0 && pDataClass->Leap_TimeOut == 0) {
			leapState = 0;
			gCurrentSwitch.leap = 0;
			printf("[LEAP] 타임아웃 → 정지\r\n");
		}

		bool risingEdge  = (leapNow  && !leapWasDown);
		bool fallingEdge = (!leapNow && leapWasDown);

		/* ─── 누름 유지 중: 설정 메뉴 진입 조건 검사 ─── */
		if (leapNow && leapWasDown) {
			uint32_t held = HAL_GetTick() - leapPressStart;
			if (!inDrvSetting && gCurrentSwitch.emergency && held >= 5000u) {
				leapIgnoreUntilRelease = true;
				leapState = 0;
				gCurrentSwitch.leap = 0;
				pDataClass->Leap_TimeOut = 0;
				inDrvSetting = true;
				BEEP_OFF();   /* 설정 진입 시 부저 즉시 OFF */
				drvMenu.enter();
				printf("[DrvMenu] 설정 메뉴 진입\r\n");
				leapWasDown = leapNow;
				return;
			}
			if (inDrvSetting && held >= 10000u) {
				leapIgnoreUntilRelease = true;
				printf("[DrvMenu] 공장 초기화\r\n");
				drvMenu.resetToDefault();
				leapWasDown = leapNow;
				return;
			}
		}

		/* ─── 상승 엣지 (누름 시작) ─── */
		if (risingEdge) {
			leapPressStart = HAL_GetTick();
			if (inDrvSetting) {
				/* 설정 메뉴 중: 상승 엣지 무시, 뗄 때 처리 */
			} else if (!gCurrentSwitch.emergency && !gCurrentSwitch.cruse && gCurrentSwitch.fnr != 0) {
				switch (leapState) {
					case 0: /* IDLE → RUNNING_HELD: 소폭 즉시 시작 */
						leapState = 1;
						gCurrentSwitch.leap      = 1;
						pDataClass->Leap_TimeOut = pDataClass->leap_time;
						printf("[LEAP] 누름→구동 t=%d\r\n", pDataClass->leap_time);
						break;
					case 2: /* LATCHED → STOP_ARMED: 정지 예약 */
						leapState = 3;
						printf("[LEAP] 눌림→정지 대기\r\n");
						break;
					default: break;
				}
			}
		}
		/* ─── 하강 엣지 (뗌) ─── */
		else if (fallingEdge) {
			uint32_t held = HAL_GetTick() - leapPressStart;
			/* 설정 메뉴 중 KEY_LEAP 이벤트 */
			if (inDrvSetting && held >= 20u && held < 10000u && btn_timeout == 0) {
				btn_timeout = LEAP_KEY_TIMEOUT;
				vKEY_BUFFER.push_back(KEY_LEAP);
				leapWasDown = leapNow;
				return;
			}
			switch (leapState) {
				case 1: /* RUNNING_HELD → LATCHED: 뗐지만 계속 구동 */
					leapState = 2;
					printf("[LEAP] 뗌→래치(자동구동)\r\n");
					break;
				case 3: /* STOP_ARMED → IDLE: 정지 */
					leapState = 0;
					gCurrentSwitch.leap      = 0;
					pDataClass->Leap_TimeOut = 0;
					printf("[LEAP] 뗌→정지\r\n");
					break;
				default: break;
			}
		}

		leapWasDown = leapNow;
	}

	/* ── 키/방향 상태 변화 시 시리얼 출력 ── */
	static uint8_t _prev_fnr   = 0xFF;
	static uint8_t _prev_cruse = 0xFF;
	static uint8_t _prev_emg   = 0xFF;
	static uint8_t _prev_leap  = 0xFF;
	static uint8_t _prev_xlift = 0xFF;
	static uint8_t _prev_clift = 0xFF;

	if (gCurrentSwitch.fnr   != _prev_fnr   || gCurrentSwitch.cruse != _prev_cruse ||
	    gCurrentSwitch.emergency != _prev_emg || gCurrentSwitch.leap != _prev_leap  ||
	    gCurrentSwitch.x_lift != _prev_xlift || gCurrentSwitch.c_lift != _prev_clift)
	{
		const char* dirStr = (gCurrentSwitch.fnr==1)?"전진":(gCurrentSwitch.fnr==2)?"후진":"정지";
		printf("[KEY] dir=%s(%u) run=%u emg=%u leap=%u xlift=%u clift=%u\r\n",
			dirStr, gCurrentSwitch.fnr, gCurrentSwitch.cruse, gCurrentSwitch.emergency,
			gCurrentSwitch.leap, gCurrentSwitch.x_lift, gCurrentSwitch.c_lift);
		_prev_fnr   = gCurrentSwitch.fnr;
		_prev_cruse = gCurrentSwitch.cruse;
		_prev_emg   = gCurrentSwitch.emergency;
		_prev_leap  = gCurrentSwitch.leap;
		_prev_xlift = gCurrentSwitch.x_lift;
		_prev_clift = gCurrentSwitch.c_lift;
	}
}

uint8_t STM32_IO::Get_Key_Buffer(){
	uint8_t key=0;
	if(vKEY_BUFFER.size()){
		key=vKEY_BUFFER[0];
		vKEY_BUFFER.erase(vKEY_BUFFER.begin());
	}
	return key;
}

void STM32_IO::Clear_Key_Buffer(){
	vKEY_BUFFER.clear();
}


void STM32_IO::SYSTEM_MENU(void) {
	MENU_DRAW_EVENT draw_event;
#if 1
	printf("[SYSTEM_MENU] MENU_KeyProcess navi_state.system_setup[%d]\r\n", navi_state.system_setup);
#endif
	draw_event=KEY_CANCEL_EVENT;
	draw_event=KEY_HOME_SETUP_EVENT;
	memset(&navi_state, 0, sizeof(navi_state));
	navi_state.system_setup = 0;
	//navi_state.depth=0;
	//pDataClass->SYSTEM_ChangeToNormal();
	pLCD_MAIN->NAVI_ChangeMode(navi_state, draw_event, 0);
	return;
}

void STM32_IO::LEFT_RIGHT_KeyProcess(uint8_t left, uint8_t plus) {

	MENU_DRAW_EVENT draw_event;
//	int page_cnt=0;
	int lplus;
	uint8_t sub=navi_state.sub;

	lplus=(left)? plus*(-1): plus;
	printf("(1)[LEFT_RIGHT_KeyProcess] sub[%d] item[%d]\r\n", sub, navi_state.item);

	draw_event=KEY_CANCEL_EVENT;
	//if(navi_state.item==0)
	if(navi_state.system_setup){
		if(navi_state.item==0){
			draw_event=KEY_TOP_MODE_SETUP_NEXT_EVENT;
			sub=sub+lplus; sub%=2;
			navi_state.sub =sub;
		}
		else{
			draw_event= KEY_ITEM_VALUE_UPDN_EVENT;
		}
		printf("(2)[LEFT_RIGHT_KeyProcess] draw_event[%d] navi_state.sub[%d] item[%d]\r\n",draw_event, navi_state.sub, navi_state.item);
		pLCD_MAIN->NAVI_ChangeMode(navi_state, draw_event, lplus);
	}
	return;
}


void STM32_IO::UPDN_KeyProcess(uint8_t up, uint8_t plus) {

	MENU_DRAW_EVENT draw_event;
	int total_item_cnt=0, item_cnt;
	int plus_value= (up)? plus:plus*(-1);
	int disp_value=0;
	//if(plus>1)plus_value=(plus_value/10)*10;
#if 1
	draw_event=KEY_CANCEL_EVENT;
	if(navi_state.system_setup){
			//if(navi_state.sub>5)return;
			total_item_cnt =UI_Info.sub_menu_cnt[0];
			item_cnt=navi_state.item;
			if(up)item_cnt--;
			else item_cnt++;
			if(item_cnt<0)item_cnt=0;
			item_cnt %= total_item_cnt;
			printf("UPDN_KeyProcess[%d/%d] \r\n", item_cnt, total_item_cnt);
			navi_state.item=item_cnt;
			draw_event= KEY_TOP_MODE_ITEM_EVENT;
			pLCD_MAIN->NAVI_ChangeMode(navi_state, draw_event, 0);
	}
#endif
}

void STM32_IO::SYSTEM_SELJUNG(void) {
	MENU_DRAW_EVENT draw_event;
#if 1
	printf("[SYSTEM_SELJUNG] system_setup[%d] sub[%d] \r\n", navi_state.system_setup, navi_state.sub);
#endif
	draw_event=KEY_CANCEL_EVENT;
	if (navi_state.system_setup == 0) {
		draw_event=KEY_TOP_MODE_SETUP_NEXT_EVENT;
		memset(&navi_state, 0, sizeof(navi_state));
		navi_state.system_setup=1;
		navi_state.sub=0;
		//navi_state.depth=2;
		pLCD_MAIN->NAVI_ChangeMode(navi_state, draw_event,0);
	}
	return;
}


void STM32_IO::FACTORY_INIT(){
	printf("============Factory init====================\r\n");
	//memcpy(&pLCD_MAIN->UI_Data.data_arry, &init_data, sizeof(init_data));
	//memcpy(&pLCD_MAIN->UI_Data.target, &init_system_target, sizeof(init_system_target));
	//pDataClass->vRec.clear();
}


void STM32_IO::Main_IRQ_KEY_Process()
{
	eButtonEvent key;
	Push_Key();

	/* ── 전원 투입 안전 잠금: 모든 키 처리 차단 ── */
	if (_startupLocked) {
		Clear_Key_Buffer();
		return;
	}

	/* ── 드라이브 설정 메뉴 활성 중: FNR→커서, x_lift→값변경 ── */
	if (inDrvSetting) {
		/* 설정 메뉴 종료 감지 */
		if (drvMenu.needsExit()) {
			inDrvSetting = false;
			pDataClass->resetSlew();   /* 슬루 리셋 */
			pLCD_MAIN->initPage();     /* prev_* 플래그 리셋 + 메인화면 완전 재구축 */
			Clear_Key_Buffer();
			return;
		}
		static uint8_t _prev_clift_m = 0xFF;
		static uint8_t _prev_xlift_m = 0xFF;

		/* c_lift: 올림(1)=위(커서업), 내림(2)=아래(커서다운) */
		if (gCurrentSwitch.c_lift != _prev_clift_m) {
			_prev_clift_m = gCurrentSwitch.c_lift;
			if      (gCurrentSwitch.c_lift == 1) drvMenu.moveCursor(-1);
			else if (gCurrentSwitch.c_lift == 2) drvMenu.moveCursor(+1);
		}
		/* x_lift: 올림(1)=증가, 내림(2)=감소 */
		if (gCurrentSwitch.x_lift != _prev_xlift_m) {
			_prev_xlift_m = gCurrentSwitch.x_lift;
			if      (gCurrentSwitch.x_lift == 1) drvMenu.changeValue(+1);
			else if (gCurrentSwitch.x_lift == 2) drvMenu.changeValue(-1);
		}
		/* KEY_LEAP만 처리 (저장) */
		key = (eButtonEvent) Get_Key_Buffer();
		if (key == KEY_LEAP) {
			printf("[DrvMenu] 저장 후 종료\r\n");
			drvMenu.save();
		}
		Clear_Key_Buffer();
		return;
	}

	key = (eButtonEvent) Get_Key_Buffer();
	if(key==0) return;

	printf("[GET] Main_IRQ_KEY_Process[%d] \r\n",key);

	switch ((uint8_t)key)
	{
		case NO_PRESS:	break;
		case KEY_UP: UPDN_KeyProcess(1, 1);	break;
		case KEY_DN: UPDN_KeyProcess(0, 1);	break;
		case KEY_LEFT:	LEFT_RIGHT_KeyProcess(1,1);	break;
		case KEY_RIGHT:	LEFT_RIGHT_KeyProcess(0,1);	break;
		case KEY_SETING: SYSTEM_SELJUNG();	break;
		case KEY_BISANG:
				//pDataClass->sysFlag.bisang=1;
				if(navi_state.system_setup){
					printf("[KEY_BISANG]saving set_up\r\n");
					pDataClass->CAN_SaveConfigEvent();
					navi_state.system_setup = 0;
					SYSTEM_MENU();
				}
				break;
		case KEY_CRUISE:
				/* 방향 스위치가 중립이면 크루즈 불가 */
				if (gCurrentSwitch.cruse) {
					gCurrentSwitch.cruse = 0;   /* 크루즈 해제 */
				} else if (gCurrentSwitch.fnr != 0) {
					gCurrentSwitch.cruse = 1;   /* 크루즈 활성 */
					gCurrentSwitch.leap  = 0;   /* 소폭과 배타 */
					pDataClass->Leap_TimeOut = 0;
				}
				break;
		case KEY_LEAP:
				/* 설정 메뉴 저장 (inDrvSetting 블록에서 이미 처리됨, 여기는 도달 안 함) */
				/* 일반 모드: 풋 스위치 원샷은 Push_Key() 상승 엣지에서 직접 처리 */
				break;
		case KEY_LIFT_UP:
		case KEY_LIFT_DN:
		case KEY_LEFT_STOP:
		case KEY_RIGHT_STOP:
			break;
	}
	//key_action_delay = KEY_ACTION_DELAY;
	Clear_Key_Buffer();
	key = NO_PRESS;
}
