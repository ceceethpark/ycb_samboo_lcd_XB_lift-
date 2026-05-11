/*
 * dataclass.h
 *
 *  Created on: Jul 19, 2024
 *      Author: thpark
 */

#ifndef DATA_CLASS_DATACLASS_H_
#define DATA_CLASS_DATACLASS_H_

#include "../../class/drv_config/drv_config.h"

typedef union _xMY_TOGGLE {
  struct {
    uint8_t jenhujin : 2;
    uint8_t t_sw : 2;
    uint8_t Llight : 1;
    uint8_t Rlight : 1;
    uint8_t Lembrake : 1;
    uint8_t Rembrake : 1;
  };
  uint8_t u8;
}xMY_TOGGLE;

typedef union _xMY_BUTTON {
  struct {
    uint8_t x0_release_break : 1;
    uint8_t x1 : 1;
    uint8_t lift_Xud : 2;
    uint8_t lift_Wud : 2;
    uint8_t dual : 1;
    uint8_t emergency : 1;
  };
  uint8_t u8;
}xMY_BUTTON;

class data_class
{
private:

	int8_t wait_time_out=5;
	int16_t FormSensorMnt_CalCPUTemp(uint16_t value);
	int16_t get_ntc_temperature(uint16_t adc);
	void Get_AdcData();
	void Light_Ctrl();
	uint16_t get_voltage(uint16_t value);
	uint16_t get_m1_filter(uint16_t adc);
	uint16_t get_m2_filter(uint16_t adc);
	uint16_t get_m3_filter(uint16_t adc);
	uint16_t get_m4_filter(uint16_t adc);

	void CAN_Publish(uint32_t id);
	void CAN_PUT_COMAND_EVT();
	void unpack7(const uint8_t in[7], int16_t &rpm1, int16_t &rpm2, uint8_t &current, uint16_t &batt10, uint8_t &motor_temp7, uint8_t &fet_temp7);
	void handleResponseMessage(uint8_t *buf);

	uint8_t battery_check_timeout=BATTERY_CHECK_TIME_OUT;
	uint8_t cruise_Flag=0;
	uint8_t Leap_Flag=0;
	uint16_t UI_TimeOut=3;
	uint8_t Leap_key_debounce_cnt=5;
	uint8_t cruise_key_debounce_cnt=5;
	VCU_SERVICE_DATA_UNIT MakeVCU_Data();
	void CAN_PUT_CommandEvt(VCU_SERVICE_DATA_UNIT vcu_sdu);
	uint16_t BattVoltage, exBattVoltage;

	/* ── 모터 슬루레이트 상태 ──────────────────────────────────── */
	float    _slewLeft    = 0.0f;   /* 왼쪽 모터 현재 슬루 속도 */
	float    _slewRight   = 0.0f;   /* 오른쪽 모터 현재 슬루 속도 */
	uint32_t _lastSlewTick = 0;      /* 마지막 슬루 업데이트 틱 */
	bool     _wasMotorOn   = false;  /* 직전 틱 모터 작동 여부 (DriveTime 누적용) */
public:
	MAIN_MAIN gMAIN;
	VCU_SERVICE_DATA_UNIT vcu_sdu;
	CONFIG_TOTAL setup_data;
	SYSTEM_CONF1 system_conf1;
	SYSTEM_CONF1 system_conf2;
	CAN_RESPONSE can_resp;
	MY_TOGGLE my_toggle;
	MY_BUTTON my_button;
	BIT_SYSTEM_FLAG sysFlag;

	int16_t org_speed, cruise_speed;
	int16_t leap_time;
	uint16_t Leap_TimeOut=0;

	uint8_t state=0;
	uint8_t toggle=0;
	uint8_t ex_state=0xFF;
	uint8_t fet_teperature=0;
	uint8_t motor_teperature=0;
	uint8_t over_heating=0;
	uint8_t over_current=0;    /* 모터 과전류 알람 */
	uint32_t totalDriveTimeSec = 0;  /* 누적 주행시간 (초), 모터 출력 >10 구간 */

///For RCU_LCD++
	RCU_DATA_STRUCTURE rcu_data;
	DCU_DATA_STRUCTURE dcu_data;
	VCU_CAN_TX_RUN can_tx_run;
	VCU_CAN_TX_SET can_tx_set;

	uint16_t ladcValue[9];
	int16_t limit_speed=0;
	uint8_t recv_can_emergency=0;
	//int16_t trottle_percent=0;
	//uint8_t setting_mode=0;
///For RCU_LCD--

	data_class();
	virtual ~data_class();
	void SYSTEM_POWER(uint8_t on);
	void loadDrvConfig();   /* 부팅 시 FLASH에서 DRV_CONFIG 로드 */
	void saveDrvConfig();   /* 설정 메뉴에서 저장 */
	void resetDrvConfig();  /* 공장 초기화 */
	void resetSlew();       /* 슬루레이트 상태 리셋 */
	DRV_CONFIG drvCfg;      /* 현재 드라이브 설정값 */
	void GET_SystemConfig();
	void one_millisec_routine();
	void ten_millisec_routine();
	void hnd_millisec_routine();

	void onesec_routine();
	void change_direction();
	uint8_t get_state();
	void change_subroutine(uint8_t state);
	void CAN_Response(uint8_t *buf);
	void CAN_SaveConfigEvent();
	uint16_t get_battery_filter(uint16_t adc);
};

#endif /* DATA_CLASS_DATACLASS_H_ */
