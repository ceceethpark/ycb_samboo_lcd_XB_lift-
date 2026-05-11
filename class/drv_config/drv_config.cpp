#include "drv_config.h"
#include "stm32f1xx_hal.h"
#include "string.h"

/* ── 누적 주행시간 체크섬 ── */
static uint16_t _dt_checksum(const DRIVE_TIME_RECORD* r) {
    const uint8_t* p = (const uint8_t*)r;
    uint32_t sum = 0;
    for (size_t i = 0; i < offsetof(DRIVE_TIME_RECORD, checksum); i++)
        sum += p[i];
    return (uint16_t)(sum & 0xFFFFu);
}

/* ── 누적 주행시간 로드 ── */
bool DriveTime_Load(uint32_t* outSec) {
    const DRIVE_TIME_RECORD* src = (const DRIVE_TIME_RECORD*)DRTIME_FLASH_ADDR;
    DRIVE_TIME_RECORD rec;
    memcpy(&rec, src, sizeof(DRIVE_TIME_RECORD));
    if (rec.magic != DRTIME_MAGIC || _dt_checksum(&rec) != rec.checksum) {
        *outSec = 0;
        return false;
    }
    *outSec = ((uint32_t)rec.totalDriveSecHi << 16) | rec.totalDriveSecLo;
    printf("[DriveTime] 로드 OK: %lu초 (%lu시간)\r\n",
           (unsigned long)*outSec, (unsigned long)(*outSec / 3600u));
    return true;
}

/* ── 누적 주행시간 저장 ── */
void DriveTime_Save(uint32_t sec) {
    DRIVE_TIME_RECORD rec = {0};
    rec.magic            = DRTIME_MAGIC;
    rec.totalDriveSecHi  = (uint16_t)(sec >> 16);
    rec.totalDriveSecLo  = (uint16_t)(sec & 0xFFFFu);
    rec.checksum         = _dt_checksum(&rec);

    HAL_FLASH_Unlock();
    FLASH_EraseInitTypeDef erase = {0};
    erase.TypeErase   = FLASH_TYPEERASE_PAGES;
    erase.PageAddress = DRTIME_FLASH_ADDR;
    erase.NbPages     = 1u;
    uint32_t pageErr  = 0;
    HAL_FLASHEx_Erase(&erase, &pageErr);

    const uint16_t* pSrc = (const uint16_t*)&rec;
    size_t          nHW  = sizeof(DRIVE_TIME_RECORD) / 2u;  /* =4 */
    uint32_t        addr = DRTIME_FLASH_ADDR;
    for (size_t i = 0; i < nHW; i++, addr += 2u)
        HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, addr, pSrc[i]);
    HAL_FLASH_Lock();
    printf("[DriveTime] 저장: %lu초\r\n", (unsigned long)sec);
}

/* ── 체크섬 계산 ── */
static uint16_t _calc_checksum(const DRV_CONFIG* cfg) {
    const uint8_t* p = (const uint8_t*)cfg;
    uint32_t sum = 0;
    /* checksum 필드 전까지만 합산 */
    for (size_t i = 0; i < offsetof(DRV_CONFIG, checksum); i++)
        sum += p[i];
    return (uint16_t)(sum & 0xFFFFu);
}

/* ── 기본값 적용 ── */
void DrvCfg_Default(DRV_CONFIG* cfg) {
    cfg->magic          = DRV_CFG_MAGIC;
    cfg->brake_delay_ms = (uint16_t)MOTOR_BRAKE_DELAY;
    cfg->accel_sec      = MOTOR_ACCEL_SEC;
    cfg->decel_sec      = MOTOR_DECEL_SEC;
    cfg->expo           = 1.0f;
    cfg->max_fet_temp   = DEF_MAX_FET_TEMP;
    cfg->max_motor_temp = DEF_MAX_MOTOR_TEMP;
    cfg->max_current    = DEF_MAX_CURRENT;
    cfg->motor1_reverse = DEF_MOTOR1_REVERSE;
    cfg->motor2_reverse = DEF_MOTOR2_REVERSE;
    cfg->cruise_speed   = DEF_CRUISE_SPEED;
    cfg->fwd_ratio      = DEF_FWD_RATIO;
    cfg->rev_ratio      = DEF_REV_RATIO;
    cfg->limiter_offset    = 0.0f;
    cfg->charge_warn_volt  = 23.6f;   /* 현재 코드와 동일 (23.62V → 0.1V 스텝 23.6V) */
    cfg->low_batt_alarm_sec= 30.0f;   /* 경보 유지 30초 기본 */
    cfg->checksum          = _calc_checksum(cfg);
}

/* ── FLASH 로드 ── */
bool DrvCfg_Load(DRV_CONFIG* cfg) {
    const DRV_CONFIG* src = (const DRV_CONFIG*)DRV_CFG_FLASH_ADDR;
    memcpy(cfg, src, sizeof(DRV_CONFIG));
    if (cfg->magic != DRV_CFG_MAGIC) {
        printf("[DrvCfg] magic mismatch → 기본값\r\n");
        DrvCfg_Default(cfg);
        return false;
    }
    uint16_t cs = _calc_checksum(cfg);
    if (cs != cfg->checksum) {
        printf("[DrvCfg] checksum error → 기본값\r\n");
        DrvCfg_Default(cfg);
        return false;
    }
    printf("[DrvCfg] 로드 OK  brk=%u acc=%.1f dec=%.1f expo=%.1f fetT=%.0f mT=%.0f cur=%.0f m1r=%.0f m2r=%.0f crz=%.0f fwd=%.0f rev=%.0f\r\n",
           cfg->brake_delay_ms, cfg->accel_sec, cfg->decel_sec, cfg->expo,
           cfg->max_fet_temp, cfg->max_motor_temp, cfg->max_current,
           cfg->motor1_reverse, cfg->motor2_reverse,
           cfg->cruise_speed, cfg->fwd_ratio, cfg->rev_ratio);
    return true;
}

/* ── FLASH 저장 ── */
void DrvCfg_Save(const DRV_CONFIG* cfg) {
    DRV_CONFIG tmp;
    memcpy(&tmp, cfg, sizeof(DRV_CONFIG));
    tmp.checksum = _calc_checksum(&tmp);

    HAL_FLASH_Unlock();

    /* 페이지 지우기 */
    FLASH_EraseInitTypeDef erase = {0};
    erase.TypeErase   = FLASH_TYPEERASE_PAGES;
    erase.PageAddress = DRV_CFG_FLASH_ADDR;
    erase.NbPages     = 1u;
    uint32_t pageErr  = 0;
    HAL_FLASHEx_Erase(&erase, &pageErr);

    /* 16-bit(halfword) 단위 쓰기 */
    const uint16_t* pSrc = (const uint16_t*)&tmp;
    size_t          nHW  = (sizeof(DRV_CONFIG) + 1u) / 2u;
    uint32_t        addr = DRV_CFG_FLASH_ADDR;
    for (size_t i = 0; i < nHW; i++, addr += 2u)
        HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, addr, pSrc[i]);

    HAL_FLASH_Lock();
    printf("[DrvCfg] 저장 완료  brk=%u acc=%.1f dec=%.1f expo=%.1f fetT=%.0f mT=%.0f cur=%.0f m1r=%.0f m2r=%.0f crz=%.0f fwd=%.0f rev=%.0f\r\n",
           tmp.brake_delay_ms, tmp.accel_sec, tmp.decel_sec, tmp.expo,
           tmp.max_fet_temp, tmp.max_motor_temp, tmp.max_current,
           tmp.motor1_reverse, tmp.motor2_reverse,
           tmp.cruise_speed, tmp.fwd_ratio, tmp.rev_ratio);
}
