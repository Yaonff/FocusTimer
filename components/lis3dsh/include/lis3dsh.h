#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

#define LIS3DSH_WHO_AM_I_VALUE 0x3F
typedef struct
{
    int16_t x;
    int16_t y;
    int16_t z;
}lis3dsh_sample_t;
esp_err_t lis3dsh_configure(i2c_master_dev_handle_t device);
esp_err_t lis3dsh_start(i2c_master_dev_handle_t device);
esp_err_t lis3dsh_read_id(i2c_master_dev_handle_t device, uint8_t *id);

/*
 * 仅在任务上下文调用。
 * ESP_OK：成功取得一组数据。
 * ESP_ERR_NOT_FINISHED：当前没有新数据。
 * 其他返回值：参数或通信错误。
 */
esp_err_t lis3dsh_read_sample(i2c_master_dev_handle_t device,lis3dsh_sample_t *sample);