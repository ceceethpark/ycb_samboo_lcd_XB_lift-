/*
 * dataclass.cpp
 *
 *  Created on: Jul 19, 2024
 *      Author: thpark
 */
#include "extern.h"
#include "dataclass.h"
#include "math.h"

data_class *pDataClass;

data_class::data_class()
{
	gMAIN.fet_temp = 0;
	gMAIN.m2_fet_temp = 0;
	memset(&sysFlag, 0, sizeof(sysFlag));
	memset(&rcu_data, 0, sizeof(rcu_data));
	memset(&setup_data, 0,	sizeof(CONFIG_TOTAL));
	can_resp.BatteryVolt = 240;  /* CAN 수신 전 초기값: 24.0V (×10) */
	DrvCfg_Default(&drvCfg);   /* 기본값 우선, loadDrvConfig()로 덮어씀 */
}

/* ── DRV_CONFIG 로드 / 저장 / 초기화 ── */
void data_class::loadDrvConfig() {
    DrvCfg_Load(&drvCfg);
    DriveTime_Load(&totalDriveTimeSec);
}
void data_class::saveDrvConfig() { DrvCfg_Save(&drvCfg); }
void data_class::resetDrvConfig() {
    DrvCfg_Default(&drvCfg);
    DrvCfg_Save(&drvCfg);
    /* 공장 초기화 시 누적 주행시간도 0으로 리셋 */
    totalDriveTimeSec = 0;
    DriveTime_Save(0);
}
void data_class::resetSlew() {
    _slewLeft  = 0.0f;
    _slewRight = 0.0f;
    _lastSlewTick = 0;
}

data_class::~data_class()
{
}

void data_class::CAN_PUT_CommandEvt(VCU_SERVICE_DATA_UNIT vcu_sdu)
{
	uint8_t buf[8] = {0};

	/* 브레이크 지연 / 배터리 전압: drvCfg 우선, 설정값 우선, 미설정 시 기본값 */
	uint8_t barkeDelay = (drvCfg.brake_delay_ms > 0) ?
	                     (uint8_t)(drvCfg.brake_delay_ms & 0xFF) :
	                     (setup_data.system_conf2.brake_delay > 0) ?
	                     (uint8_t)setup_data.system_conf2.brake_delay : MOTOR_BRAKE_DELAY;
	uint8_t useBatt    = (setup_data.system_conf1.battery_voltage > 0) ?
	                     (uint8_t)setup_data.system_conf1.battery_voltage : MOTOR_BATT_VOLTAGE;

	xMY_TOGGLE _my_toggle;
	xMY_BUTTON _my_button;
	_my_toggle.u8 = 0;
	_my_button.u8 = 0;
	_my_button.dual = 1;

	/* ── 1. 비상정지 / 비상 플래그 ─────────────────────────────── */
	bool emg = (gCurrentSwitch.emergency != 0) || (sysFlag.bisang != 0);
	if (emg) _my_button.emergency = 1;

	/* ── 2. 리프트 토글: 비상 시 중립 강제, 설정모드 시 차단 ── */
	bool settingMode = pSTM32_IO->inDrvSetting;
	if (emg || settingMode) {
		_my_button.lift_Xud = 0;   /* 중립 (비상 또는 설정모드) */
		_my_button.lift_Wud = 0;
	} else {
		_my_button.lift_Xud = gCurrentSwitch.x_lift;
		_my_button.lift_Wud = gCurrentSwitch.c_lift;
	}

	/* ── 3. 목표 속도 결정 (0~MOTOR_MAX_VELOCITY) ────────────── */
	/*  방향 스위치: 0=정지, 1=전진, 2=후진                         */
	uint8_t jenhujin = gCurrentSwitch.fnr;
	int16_t targetAbs = 0;

	if (!emg && (jenhujin != 0)) {
		if (gCurrentSwitch.cruse || gCurrentSwitch.leap) {
			/* 리미터 오프셋 매핑:
			 *  - 노브 ≤ 5%(≤51) → 속도 0 (데드존)
			 *  - 노브 5%~100% → [limiter_offset%, 100%] 선형 매핑
			 *  - limiter_offset=0 이면 일반 선형 매핑과 동일
			 */
			int16_t spd = limit_speed;
			if (spd < 0) spd = 0;

			const int16_t DEAD_ZONE = (int16_t)(LIMIT_MAX * 5 / 100);  /* 5% = 51 */
			if (spd <= DEAD_ZONE) {
				spd = 0;
			} else {
				float norm = (float)(spd - DEAD_ZONE) / (float)(LIMIT_MAX - DEAD_ZONE);
				if (norm > 1.0f) norm = 1.0f;
				float offset_ratio = drvCfg.limiter_offset / 100.0f;
				if (offset_ratio < 0.0f) offset_ratio = 0.0f;
				if (offset_ratio > 1.0f) offset_ratio = 1.0f;
				float out = offset_ratio + norm * (1.0f - offset_ratio);
				spd = (int16_t)(out * (float)MOTOR_MAX_VELOCITY + 0.5f);
				if (spd > MOTOR_MAX_VELOCITY) spd = MOTOR_MAX_VELOCITY;
			}

			/* Expo 커브 (1.0=선형, >1.0=속도 달성공간 확장) */
			if (spd > 0 && drvCfg.expo > 1.05f) {
				float norm = (float)spd / (float)MOTOR_MAX_VELOCITY;
				norm = powf(norm, drvCfg.expo);
				spd = (int16_t)(norm * (float)MOTOR_MAX_VELOCITY + 0.5f);
			}
			targetAbs = spd;
		}
		/* 트로틀 없음: cruise/leap 외에는 속도 = 0 */
	}

	/* 전진/후진 속도 비율 적용 */
	if (jenhujin == 1) {
		float ratio = (drvCfg.fwd_ratio > 0.0f) ? drvCfg.fwd_ratio : DEF_FWD_RATIO;
		targetAbs = (int16_t)((float)targetAbs * ratio / 100.0f + 0.5f);
	} else if (jenhujin == 2) {
		float ratio = (drvCfg.rev_ratio > 0.0f) ? drvCfg.rev_ratio : DEF_REV_RATIO;
		targetAbs = (int16_t)((float)targetAbs * ratio / 100.0f + 0.5f);
	}

	/* ── 4. 방향 부호 적용 ── 음수=후진, 양수=전진 ──────────── */
	float targetLeft  = (jenhujin == 1) ?  (float)targetAbs :
	                    (jenhujin == 2) ? -(float)targetAbs : 0.0f;
	float targetRight = targetLeft;   /* 지게차: 좌우 동일 */

	/* ── 5. 슬루레이트 (가속/감속 완화) ─────────────────────── */
	uint32_t now = HAL_GetTick();
	float dt = (float)(now - _lastSlewTick);
	if (_lastSlewTick == 0u || dt > 500.0f) dt = 1.0f;  /* 초기·래핑 방어 */
	_lastSlewTick = now;

	/* 단위: velocity/ms  →  dt ms 동안 최대 이동량 */
	float accelSec = (drvCfg.accel_sec > 0.1f) ? drvCfg.accel_sec : MOTOR_ACCEL_SEC;
	float decelSec = (drvCfg.decel_sec > 0.1f) ? drvCfg.decel_sec : MOTOR_DECEL_SEC;
	const float accelStep = ((float)MOTOR_MAX_VELOCITY / (accelSec * 1000.0f)) * dt;
	const float decelStep = ((float)MOTOR_MAX_VELOCITY / (decelSec * 1000.0f)) * dt;

	auto applySlew = [&](float cur, float tgt) -> float {
		float delta = tgt - cur;
		/* 같은 방향으로 빨라지는 경우만 가속, 그 외(감속·방향전환)는 감속율 */
		bool accel = (cur * tgt >= 0.0f) && (fabsf(tgt) > fabsf(cur));
		float step = accel ? accelStep : decelStep;
		if (fabsf(delta) <= step) return tgt;
		return cur + (delta > 0.0f ? step : -step);
	};

	_slewLeft  = applySlew(_slewLeft,  targetLeft);
	_slewRight = applySlew(_slewRight, targetRight);

	/* 모터 역방향 적용 (drvCfg.motor1/2_reverse: 1.0=역방향) */
	int16_t _LeftMotor_velocity  = (int16_t)((drvCfg.motor1_reverse >= 0.5f) ? -_slewLeft  : _slewLeft);
	int16_t _RightMotor_velocity = (int16_t)((drvCfg.motor2_reverse >= 0.5f) ? -_slewRight : _slewRight);

	/* ── 6. CAN 프레임 패킹 ─────────────────────────────────── */
	/* [0-1]: Left  모터 velocity (int16, 부호 있음, 음수=후진)  */
	/* [2]:   brake_delay                                         */
	/* [3]:   battery voltage type                                */
	/* [4-5]: Right 모터 velocity                                 */
	/* [6]:   xMY_TOGGLE                                          */
	/* [7]:   xMY_BUTTON                                          */
	buf[0] = HI_UINT16(_LeftMotor_velocity);
	buf[1] = LO_UINT16(_LeftMotor_velocity);
	buf[2] = barkeDelay;
	buf[3] = useBatt;
	buf[4] = HI_UINT16(_RightMotor_velocity);
	buf[5] = LO_UINT16(_RightMotor_velocity);
	buf[6] = _my_toggle.u8;
	buf[7] = _my_button.u8;

	pCAN->put_canTxd(CAN_TX_PUT_CMD, buf);

	/* ── PWM 전송값 시리얼 출력 (100ms 간격) ── */
	static uint32_t _dbg_tick = 0;
	if ((now - _dbg_tick) >= 100u) {
		_dbg_tick = now;
		const char* dirStr = (jenhujin==1)?"FF":(jenhujin==2)?"RR":"ST";
		printf("[CAN] %s tgt=%d L=%d R=%d cruse=%u leap=%u emg=%d tog=%02X btn=%02X gCurrentSwitch=%04X\r\n",
			dirStr, (int)targetAbs,
			(int)_LeftMotor_velocity, (int)_RightMotor_velocity,
			gCurrentSwitch.cruse, gCurrentSwitch.leap, (int)emg,
			_my_toggle.u8, _my_button.u8, gCurrentSwitch.u16);
	}
}

void data_class::CAN_SaveConfigEvent()
{
	printf("CAN_SaveConfigEvent\r\n");
	//CAN_TX_SAVE_CMD
	uint8_t buf[64];
	uint8_t i,sum=0;
	setup_data.system_conf2.checkSum=0x00;
	memcpy(buf, &setup_data, sizeof(setup_data));
	for(i=0;i<38;i++)sum=sum+buf[i];
	sum= sum &0xff;
	buf[38]=sum;
	//for(i=0;i<40;i++)printf("[%02d][%03d]\r\n",i, buf[i]);
	//printf("battery_voltage[%d]", setup_data.system_conf1.battery_voltage);
	//printf("brake_delay[%d]", setup_data.system_conf2.brake_delay);
	for(i=0;i<5;i++) {
		pCAN->put_canTxd(CAN_TX_SAVE_CMD+i, buf+(i*8));
		HAL_Delay(5);
	 }
}

static inline int16_t bit12_to_rpm(uint16_t enc) {
  enc &= 0x0FFF;
  // rpm = enc * 7200 / 4095 - 3600
  return (int16_t)(((int32_t)enc * 7200L) / 4095L - 3600L);
}
void data_class::unpack7(const uint8_t in[7], int16_t &rpm1, int16_t &rpm2, uint8_t &current, uint16_t &batt10, uint8_t &motor_temp7, uint8_t &fet_temp7)
{
  // ---- [0..3] rpm/current ----
  uint16_t enc1 = ((uint16_t)in[0] << 4) | ((in[1] >> 4) & 0x0F);
  uint16_t enc2 = ((uint16_t)(in[1] & 0x0F) << 8) | (uint16_t)in[2];

  current = in[3];

  rpm1 = bit12_to_rpm(enc1);
  rpm2 = bit12_to_rpm(enc2);

  // ---- [4..6] batt/temp ----
  batt10 = ((uint16_t)in[4] << 2) | ((in[5] >> 6) & 0x03);

  motor_temp7 = (uint8_t)(((in[5] & 0x3F) << 1) | ((in[6] >> 7) & 0x01));
  motor_temp7 &= 0x7F;
  fet_temp7 = (uint8_t)(in[6] & 0x7F);
}

void data_class::handleResponseMessage(uint8_t *buf) {
  //  printf("espCan: VCU 응답 메시지 수신 (0x5B8)\r\n");
  BIT_SYSTEM_FLAG can_recvFlag;
  uint8_t pwm1=0, pwm2=0, pwmx=0;
  //can_timeout=CANLIVE_TIMEOUT;

  //if (message.data_length_code >= 8) {

    int16_t rpm1,rpm2;
    uint8_t current, motor_temp7, fet_temp7;
    uint16_t batt10;
    uint8_t in[7];
    memcpy(in, buf, 7);
    unpack7(in, rpm1, rpm2, current, batt10, motor_temp7, fet_temp7);
    //printf("###@@@ batt10[%d] fet_temp7[%d] rpm1[%d]\r\n",batt10 , fet_temp7, rpm1);
    can_resp.BatteryVolt=batt10+4;//Batt 전압보정
    can_resp.current    = current;
    can_resp.fet_temp   = fet_temp7;
    can_resp.motor_temp = motor_temp7;
    can_resp.flg_state.u8=buf[7];
    sysFlag.bisang=can_resp.flg_state.bisang;
    /* 온도 알람: drvCfg 임계값 기준 (미설정 시 DEF_MAX 사용) */
    float fetLim = (drvCfg.max_fet_temp   > 0.0f) ? drvCfg.max_fet_temp   : DEF_MAX_FET_TEMP;
    float mtrLim = (drvCfg.max_motor_temp > 0.0f) ? drvCfg.max_motor_temp : DEF_MAX_MOTOR_TEMP;
    over_heating = (can_resp.fet_temp   >= (uint8_t)fetLim ||
                    can_resp.motor_temp >= (uint8_t)mtrLim) ? 1u : 0u;
    /* 과전류 알람: 설정된 max_current 기준 */
    over_current = (drvCfg.max_current > 0.0f &&
                    (float)can_resp.current >= drvCfg.max_current) ? 1u : 0u;

    /* 전자 브레이크(emb) 활성 시 rpm=0 → 속도계 0 표시 */
    if(can_resp.flg_state.emb){
        can_resp.motor_rpm1=0;
        can_resp.motor_rpm2=0;
    } else {
        can_resp.motor_rpm1=rpm1;
        can_resp.motor_rpm2=rpm2;
    }
    //printf("###@@@ batt10[%d] fet_temp7[%d] rpm1[%d] bisang[%d] buf[%0x]\r\n",batt10 , fet_temp7, rpm1, sysFlag.bisang, buf[7]);
    //gMainBatteryInfo.v_now =  batt10/10.0f;//BUILD_UINT16(message.data[3], message.data[2]) / 10.0f;  // 현재 배터리 전압 (V);
    //gVehicleStatus.vehicleStatus.motor_temperature = motor_temp7;
    //gVehicleStatus.vehicleStatus.fet_temperature = fet_temp7;
    //gVehicleStatus.vehicleStatus.main_current = current;

    //gSpeedInfo.rpm1= rpm1;
    //gSpeedInfo.rpm2= rpm2;
    //can_recvFlag.u8 = message.data[7];
    //float avg_rpm = (fabsf((float)gSpeedInfo.rpm1) + fabsf((float)gSpeedInfo.rpm2)) * 0.5f;
    //float v = avg_rpm * (float)M_PI * gCfg.wheelDiameter / gCfg.gearRatio * 60.0f / 1000.0f;
    //printf("@@@gSpeedInfo.velocity[%.2f]\r\n", v);
    //gSystemFlag.emb = can_recvFlag.emb;
    //gSystemFlag.bisang = can_recvFlag.bisang;
    //gSystemFlag.emb_error = can_recvFlag.emb_error;
    //if(gSystemFlag.emb) v=0;
    //gSpeedInfo.velocity = v;
    //pLED->blinkRed(2);
    // printf("espCan: VCU 상태 - rpm[%d^%d], BatteryVolt=%.1f, fet_temp=%d, motor_temp=%d, emb=%d bisang=%d [0x%02X]\r\n", rpm1, rpm2, gMainBatteryInfo.v_now , fet_temp7, motor_temp7,gSystemFlag.emb, gSystemFlag.bisang, can_recvFlag.u8);
   //}
}
void data_class::CAN_Response(uint8_t *buf)
{

	handleResponseMessage(buf);
	//can_resp.ex_pwm1=buf[0];
	//can_resp.ex_pwm2=buf[1];
	//can_resp.BatteryVolt=BUILD_UINT16(buf[3], buf[2]);
	//can_resp.fet_temp=buf[4];
	//can_resp.motor_temp=buf[5];
	//can_resp.motor_rpm=buf[6];
	//can_resp.flg_state.u8=buf[7];
	//recv_can_emergency=can_resp.flg_state.bisang;
}

void data_class::GET_SystemConfig(){

	uint8_t buf[8];
	uint8_t i=0;
	string str="";
	TX_COMAND_BYTE cmd;
	memset(buf,0,8);
	cmd.b.retreve=1;
	buf[0]=0XAA;
	buf[1]=cmd.u8;
	buf[7]='@';

	pCAN->CAN_BUF_IDX=0;
	pCAN->put_canTxd(CAN_TX_GET_CONFIG, buf);
	HAL_Delay(10);
	for(;;){
		if(pCAN->CAN_BUF_IDX==0x3F){
			sysFlag.canReady=1;
			pCAN->CAN_BUF_IDX=0;
			break;
		}
		i++;
		i %=100;
		str=format("연결중....[%02X][%02d]",pCAN->CAN_BUF_IDX, i);
		pIli9488->draw16_string(100, 60, TFT_BLACK,  gBG_COLOR, (char*)str.c_str(),2, 0);
		pCAN->put_canTxd(CAN_TX_GET_CONFIG, buf);
		__HAL_IWDG_RELOAD_COUNTER(&hiwdg);
		HAL_Delay(200);
	}
	HAL_Delay(10);
	printf("(2)read config OKK~~ canReady[%d] sz[%d]\r\n",sysFlag.canReady, sizeof(CONFIG_TOTAL));
#if 1
	//test
	if(sysFlag.canReady){
		memcpy(&setup_data, &pCAN->CAN_RX_BUF, sizeof(setup_data));
		//memcpy(&pData1, &setup_data.system_conf1, sizeof(SYSTEM_CONF1));
		//memcpy(&pData2, &setup_data.system_conf2, sizeof(SYSTEM_CONF2));
		//for(i=0;i<10;i++) printf("pData1[%02d][%04x]\r\n",i,pData1[i]);
		//for(i=0;i<10;i++) printf("pData2[%02d][%04x]\r\n",i,pData2[i]);
	}
#endif
	//for(i=0;i<8;i++) printf("rd_buf[%d] : [%02X][%02X][%02X][%02X][%02X][%02X][%02X][%02X]\r\n", i,rd_buf[i][0],rd_buf[i][1],rd_buf[i][2],rd_buf[i][3],rd_buf[i][4],rd_buf[i][5],rd_buf[i][6],rd_buf[i][7] );
}

void data_class::SYSTEM_POWER(uint8_t on)
{
	//data_init();
	pIli9488->ILI9488_DRV_Init();
	//rcu_data = pZIGBEE->zigbee_init_rcuData(rcu_data);
	if (on)
	{
		printf("##POWER(ON)\r\n");
		pIli9488->ILI9488_Draw_Rectangle(MAIN_X, MAIN_Y, 480, 320, gBG_COLOR);
		pIli9488->LCD_BACK_LIGHT(ON);
		//GET_SystemConfig(); /* [임시] CAN 없이 테스트 시 skip */

		pLCD_MAIN->initPage();

		gMAIN.relay.MC1 = 1;
		gMAIN.relay.MC2 = 1;
		gMAIN.relay.BRAKE = 0;
		gMAIN.relay.FAN1 = 0;
		gMAIN.relay.FAN2 = 0;
	}
	else
	{ //power off
		printf("##POWER(OFF)\r\n");
		pIli9488->LCD_BACK_LIGHT(OFF);
		gMAIN.relay.MC1 = 0;
		gMAIN.relay.MC2 = 0;
		gMAIN.relay.BRAKE = 1;
		gMAIN.relay.FAN1 = 0;
		gMAIN.relay.FAN2 = 0;
	}
}


void data_class::Light_Ctrl()
{
//	if (gMAIN.relay.LLIGHT)
//		HAL_GPIO_WritePin(pRY1_GPIO_Port, pRY1_Pin, GPIO_PIN_RESET);
//	else
//		HAL_GPIO_WritePin(pRY1_GPIO_Port, pRY1_Pin, GPIO_PIN_SET);
//
//	if (gMAIN.relay.RLIGHT)
//		HAL_GPIO_WritePin(pRY2_GPIO_Port, pRY2_Pin, GPIO_PIN_RESET);
//	else
//		HAL_GPIO_WritePin(pRY2_GPIO_Port, pRY2_Pin, GPIO_PIN_SET);
}


void data_class::CAN_Publish(uint32_t id)
{
	uint8_t buf[8] ={0, };
	TX_COMAND_BYTE cmd;
	cmd.b.retreve=1;
	buf[0]=cmd.u8;
	pCAN->put_canTxd(id, buf);
}


VCU_SERVICE_DATA_UNIT data_class::MakeVCU_Data()
{
	VCU_SERVICE_DATA_UNIT lsdu;
	uint8_t jenhujin=0,sum,cruise_key=0,stop_key=0, leap_key=0;

	int16_t speed1, speed2,limit,leap;
	float fTottle;// = (ladcValue[0] / 4096.0f);//0~1.0f
	float fLimit =  (ladcValue[0] / 4096.0f);//0~1.0f
	float fLeap =   (ladcValue[1] / 4096.0f);//0~1.0f

	fTottle = gCurrentSwitch.cruse ? 1.0f : 0.0f;

	org_speed=speed1=speed2= (int16_t)(fTottle*TROTTLE_MAX);
	limit_speed=limit= (int16_t)( fLimit*LIMIT_MAX);
	leap_time=leap = (int16_t)(fLeap*LEAP_TIME_MAX);

	if(leap>=LEAP_TIME_MAX)leap=LEAP_TIME_MAX-1;
	else if(leap<5)leap=0;

	//leap++
	if(gCurrentSwitch.leap){
	  org_speed=1000;
//	  limit=limit_speed;
	}
	//leap--

	jenhujin=(uint8_t)gCurrentSwitch.fnr;
	stop_key=my_toggle.b.stop_lr;
	//if(pDataClass->setup_data.system_conf1.cart_type)stop_key=0;
	//printf("my_toggle[%02X][%02X][%02X] my_button[%02X]\r\n",my_toggle.b.jenhujin, my_toggle.b.stop_lr,  my_toggle.b.lift1_ud, my_button.u8);

#if 0
//stop++
	//rcu_data.btn1.b.stopBtn_lr=current_stopKey;

	if(fnr==0){//Spin condition: 중립, 쓰로틀값이 유효, 좌우 스톱인 경우 스핀동작
		switch(stop_key)
		{
			case 0:	//no press stop
				speed1=0;//org_speed;
				speed2=0;//org_speed;
				break;
			case 1:
				speed1=0;
				speed2=org_speed;
				break;
			case 2:
				speed1=org_speed;
				speed2=0;
				break;
			case 3:
				speed1=0;
				speed2=0;
				break;
		}
	}
	else if(fnr==1){
		switch(stop_key)
		{
			case 0:	//no press stop
				speed1=org_speed;
				speed2=org_speed;
				break;
			case 1:
				speed1=0;
				speed2=org_speed;
				break;
			case 2:
				speed1=org_speed;
				speed2=0;
				break;
			case 3:
				speed1=0;
				speed2=0;
				break;
		}
	}
	else if(fnr==2){
		switch(stop_key)
		{
			case 0:	//no press stop
				speed1=org_speed;
				speed2=org_speed;
				break;
			case 1:
				speed1=0;
				speed2=org_speed;
				break;
			case 2:
				speed1=org_speed;
				speed2=0;
				break;
			case 3:
				speed1=0;
				speed2=0;
				break;
		}
	}

//	printf("(1)state[%d]-[%d][%d] spin_key[%d] lock_key[%d]\r\n",JuhangState, rcu_data.btn1.b.jenhujin, rcu_data.btn1.b.stopBtn_lr,spin_key,lock_key);
//stop--
#endif
	if(jenhujin==0){
		speed1=speed2=0;
		limit=0;
	}
	if(sysFlag.bisang){
		jenhujin=0;
		org_speed=0;
		limit=0;
	}
	lsdu.orgspeed=org_speed;
	lsdu.speed1=speed1;
	lsdu.speed2=speed2;
	lsdu.limit=limit;
	lsdu.toggle.b.fnr=jenhujin;
	lsdu.toggle.b.stop_lr= 3;//my_toggle.b.stop_lr;//stop_key;
	lsdu.toggle.b.lift1_ud= gCurrentSwitch.x_lift;
	lsdu.toggle.b.lift2_ud= gCurrentSwitch.c_lift;
	lsdu.btn.b.emergency = sysFlag.bisang;//my_button.b.emergency;
#if 0
	memset(pBuf, 0, 16);
	memcpy(pBuf, &rcu_data, 16);
	sum=0;
	for(i=0;i<14;i++)sum=sum+pBuf[i];
	sum=sum&0xFF;
	printf("sum[%x] pBuf[%x] rcu_data.checksum[%x]\r\n", sum, pBuf[14], rcu_data.checksum);
	printf("sum[%x] pBuf[%x] [%02X][%02X][%02X][%02X]-[%02X][%02X][%02X][%02X]-[%02X][%02X][%02X][%02X]-[%02X][%02X][%02X][%02X]\r\n",
			sum, pBuf[14], pBuf[0],pBuf[1],pBuf[2],pBuf[3],pBuf[4],pBuf[5],pBuf[6],pBuf[7],pBuf[8],pBuf[9],pBuf[10],pBuf[11],pBuf[12],pBuf[13],pBuf[14],pBuf[15]);
	//printf("speed[%d] limit[%d]\r\n",rcu_data.speed, rcu_data.limit);
#endif
	//printf("@@@@JuhangState[%d] speed[%d][%d] jenhujin[%d] stopBtn_lr[%d]\r\n",JuhangState, rcu_data.speed,rcu_data.limit, jenhujin,rcu_data.btn1.b.stopBtn_lr);
	return lsdu;
}
void data_class::ten_millisec_routine()
{
	Get_AdcData();
	//read_in_port();
}

void data_class::hnd_millisec_routine()
{
	//HAL_GPIO_TogglePin(pRY4_GPIO_Port, pRY4_Pin);//for test timer
	//leap timeout++
	if(gCurrentSwitch.leap){
		if(Leap_TimeOut)Leap_TimeOut--;
		if(Leap_TimeOut==0)gCurrentSwitch.leap=0;
	}
	//leap timeout--

	if(pCAN->canAliveTimeOut>0)pCAN->canAliveTimeOut--;
	if(UI_TimeOut>0)UI_TimeOut--;
	//if(HOLD_TimeOut>0)HOLD_TimeOut--;	//hold timeOut
	if(UI_TimeOut==0){
		UI_TimeOut=2;
		draw_UI_flag=1;
	}
	vcu_sdu=MakeVCU_Data();
	CAN_PUT_CommandEvt(vcu_sdu);
	//CAN_Publish();
	//pZIGBEE->zigbee_send();
	//if(pZIGBEE->zigbee_remain>0)pZIGBEE->zigbee_remain--;
}

void data_class::onesec_routine()
{
	toggle ^= 1;
	int16_t voltage;
	if (wait_time_out > 0)	wait_time_out--;
	printf("\r\n==onesec_routine==wait_time_out[%d]\r\n", wait_time_out );
//battery voltage++
	if(battery_check_timeout>0)battery_check_timeout--;
	BattVoltage=get_voltage(get_battery_filter(ladcValue[5]));
	if(BattVoltage<exBattVoltage)gMAIN.InstantaneousVoltage =BattVoltage;
	else if(BattVoltage>(exBattVoltage+10))gMAIN.InstantaneousVoltage =BattVoltage;
	else gMAIN.InstantaneousVoltage =exBattVoltage;
//battery voltage--
	//gMAIN.InstantaneousVoltage = get_voltage(get_battery_filter(ladcValue[5]));
	//gMAIN.InstantaneousVoltage=get_voltage(ladcValue[5]);
	if(battery_check_timeout){
		//gMAIN.battery_voltage = voltage;
	}
	if(pSTM32_IO->navi_state.system_setup==0 && !pSTM32_IO->inDrvSetting)
		pLCD_MAIN->update_DrawMainMenu(1);

	/* ── 누적 주행시간: 모터 출력 >10 구간에서 1초씩 누적 ──────── */
	{
		/* 모터 동작 판정: slew 또는 cruse/leap 활성 */
		bool motorOnSlew = ((_slewLeft > 10.0f) || (_slewLeft < -10.0f) ||
		                    (_slewRight > 10.0f) || (_slewRight < -10.0f));
		bool motorOnKey  = (gCurrentSwitch.fnr != 0) &&
		                   (gCurrentSwitch.cruse || gCurrentSwitch.leap);
		bool motorOn = motorOnSlew || motorOnKey;
		if (motorOn) {
			totalDriveTimeSec++;
		} else {
			if (_wasMotorOn) {
				/* 모터 정지 순간에만 FLASH 저장 (빈번한 erase 방지) */
				DriveTime_Save(totalDriveTimeSec);
			}
		}
		_wasMotorOn = motorOn;
	}

#if 1
	//printf("\r\nDCU=================== zigbee_remain[%d]\r\n", pZIGBEE->zigbee_remain);
	printf("rpm[%04d] expwm1[%04d][%04d] fT[%03d] mT[%03d] flg_state[%02X]\r\n",can_resp.motor_rpm1, can_resp.ex_pwm1,can_resp.ex_pwm2, can_resp.fet_temp, can_resp.motor_temp, can_resp.flg_state.u8);
#endif

//	printf("ladcValue[%04d][%04d][%04d][%04d]-[[%04d][%04d][[%04d]\r\n",
//			ladcValue[0], ladcValue[1], ladcValue[2], ladcValue[3],
//			ladcValue[4], ladcValue[5], ladcValue[6]);
}


void data_class::Get_AdcData()
{
	uint8_t i;
	uint16_t buf[7];
	for (i = 0; i < 7; i++)
	{
		HAL_ADC_Start(&hadc1);
		HAL_ADC_PollForConversion(&hadc1, HAL_MAX_DELAY);
		buf[i] = HAL_ADC_GetValue(&hadc1);
	}
	//ladcValue[0] = get_m1_filter(buf[0]);
	ladcValue[0] =buf[0];
	//ladcValue[1] = get_m2_filter(buf[1]);
	ladcValue[1] = buf[1];
	ladcValue[2] = get_m3_filter(buf[2]);
	//ladcValue[3] = get_m4_filter(buf[3]);
	ladcValue[3] = buf[3];
//--------------------------------------
	for (i = 4; i < 7; i++)
	{
		ladcValue[i] = buf[i];
	}
	gMAIN.battery_voltage = get_voltage(get_battery_filter(ladcValue[5]));
}

uint16_t data_class::get_voltage(uint16_t value)
{
	uint16_t voltage;
	float t;
	t = (float) value * 3.3f / 0xfff; // 읽은 센서값을 전압으로 변경
	t = t * 520; //51K 1K x10
	voltage = (uint16_t) t;
	//printf("1)value[%d] voltage[%.2f]\r\n", value , t);
	return voltage;
}

int16_t data_class::FormSensorMnt_CalCPUTemp(uint16_t value)
{
	float t;
	static int16_t bf[10] =
	{ 0 };
	static uint8_t i = 0;
	uint8_t j;
	int16_t sum = 0;

	t = (float) value * 3.3f / 0xfff; // 읽은 센서값을 전압으로 변경
	// printf("1)value[%d] voltage[%.2f]\r\n", value , t);
	t = (1.43 - t) / 0.0043 + 25.0; // 슬로프오 오프셋을 계산
	//printf("2)value[%d] voltage[%.2f]\r\n", value , t);
	bf[i] = (int16_t) t; // 이동평균 계산을 위한 버퍼에 저장
	i++;
	i %= 10;
	sum = 0;
	for (j = 0; j < 10; j++) // 이동 평균 계산.
	{
		sum += bf[j];
	}
	sum /= 10;
	return sum;
}
uint16_t data_class::get_m1_filter(uint16_t adc)
{
	static float m1_value;
	m1_value = (m1_value * (1 - ADC_SENSITIVITY)) + (adc * ADC_SENSITIVITY);
	return (uint16_t) m1_value;
}

uint16_t data_class::get_m2_filter(uint16_t adc)
{
	static float m2_value;
	m2_value = (m2_value * (1 - ADC_SENSITIVITY)) + (adc * ADC_SENSITIVITY);
	return (uint16_t) m2_value;
}

uint16_t data_class::get_m3_filter(uint16_t adc)
{
	static float m3_value;
	float sesityity=0.05f;
	m3_value = (m3_value * (1 - sesityity)) + (adc * sesityity);
	return (uint16_t) m3_value;
}

uint16_t data_class::get_m4_filter(uint16_t adc)
{
	static float m4_value;
	m4_value = (m4_value * (1 - ADC_SENSITIVITY)) + (adc * ADC_SENSITIVITY);
	return (uint16_t) m4_value;
}

uint16_t data_class::get_battery_filter(uint16_t adc)
{
	static float bat_value;
	bat_value = (bat_value * (1 - ADC_SENSITIVITY)) + (adc * ADC_SENSITIVITY);
	return (uint16_t) bat_value;
}

int16_t data_class::get_ntc_temperature(uint16_t adc)
{
#define ADC_FULL_SCALE 330 //3.3V
#define PARAMETER_BETA 3435.0f
#define RES25oC        10000.0f  //25도 써미스트값
#define R10_RES        10000.0f  //ohm 10k 1%

	float ohm;
	int16_t temperaure;
	float fV, tempC;

	fV = adc * (ADC_FULL_SCALE / 4096.0f); //12bit
	ohm = ((ADC_FULL_SCALE / fV) - 1) * R10_RES; //ohm
	tempC = (PARAMETER_BETA
			/ (log(ohm / RES25oC) + (PARAMETER_BETA / (273.15f + 25.0f))))
			- 273.15f;
	temperaure = (int16_t) tempC;
#if 1
	printf("adc[%d] fVx100[%.2f] ohm[%.1f] temp[%.2f] temperaure[%d]\r\n", adc,
			fV, ohm, tempC, temperaure);
#endif

	return temperaure;
}
