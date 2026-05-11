#ifndef KEYPAD_ADC_H
#define KEYPAD_ADC_H

#include "../../class/drv_config/drv_setting_menu.h"

#define KEY_ACTION_DELAY 10 //1000ms delay after key

class STM32_IO
{
  private:
	uint8_t ex_key=0;
	/* 소폭 스위치 상태 머신: 0=IDLE, 1=RUNNING_HELD, 2=LATCHED, 3=STOP_ARMED */
	uint8_t  leapState       = 0;
	bool     leapWasDown     = false;
	uint32_t leapPressStart  = 0;
	bool     leapIgnoreUntilRelease = false;
	/* 전원 투입 시 스위치 안전 점검 인터록 */
	bool     _startupChecked = false;  /* 최초 점검 완료 여부 */
	bool     _startupLocked  = false;  /* 불안전 상태로 전원 투입 → 재부팅 전까지 잠금 */

  public:

	NAVI_BIT navi_state;
	bool     inDrvSetting = false;   /* 드라이브 설정 메뉴 활성 */
	DrvSettingMenu drvMenu;          /* 설정 메뉴 인스턴스 */
	uint8_t beep=0;
	uint8_t cancel_key=0;
	uint8_t on_item_drawing=0;
	uint8_t on_KeyEvent = 0;
	uint8_t off_KeyEvent = 0;
	uint16_t ENCODER_CNT = 0;
	vector<uint8_t> vKEY_BUFFER;
	uint16_t buzzer_cnt;
    STM32_IO();
    virtual ~STM32_IO();
    void STM32_IO_init();
    void BEEP_ON(void);
    void BEEP_OFF(void);
    void Buzzer_Update(bool active); /* 저전압 경보 부저: 1초 1회 */
    bool isStartupLocked() const { return _startupLocked; } /* 전원 투입 안전 잠금 여부 */


    void kpad_init(void);
    void Get_AdcData();
    void Push_Key();
    uint8_t Get_Key_Buffer();
    //void RelayEventVector_Process();
    //void PutRelayEventVector(RELAY relay, uint8_t on, uint16_t count);

////++
    void Clear_Key_Buffer();
    void SYSTEM_MENU(void);
    void SYSTEM_SELJUNG(void);
    void LEFT_RIGHT_KeyProcess(uint8_t left, uint8_t plus);
    void UPDN_KeyProcess(uint8_t up, uint8_t plus);
////--
    void FACTORY_INIT();
    void Main_IRQ_KEY_Process();
};

#endif
