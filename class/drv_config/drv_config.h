#pragma once
#include "stm32f1xx_hal.h"
#include "typedef.h"
#include <stddef.h>
#include <stdio.h>

/* STM32F103RC: FLASH 256K, 마지막 페이지 주소 (2KB 페이지 × 128 = 0x0803F800) */
#define DRV_CFG_FLASH_ADDR   0x0803F800U
#define DRV_CFG_FLASH_PAGE   127u          /* 페이지 번호 */

bool     DrvCfg_Load(DRV_CONFIG* cfg);     /* 로드 성공 여부 반환 */
void     DrvCfg_Save(const DRV_CONFIG* cfg);
void     DrvCfg_Default(DRV_CONFIG* cfg);

bool     DriveTime_Load(uint32_t* outSec); /* 누적 주행시간 로드 */
void     DriveTime_Save(uint32_t sec);     /* 누적 주행시간 저장 */
