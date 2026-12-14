#include "lis3dsh.h"
#include <stddef.h>
esp_err_t lis3dsh_read_id(i2c_master_dev_handle_t device, uint8_t *id)
{
    if (device == NULL || id == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    const uint8_t reg=0x0F;
    return i2c_master_transmit_receive(device,
         &reg, 1,// 发送一个字节：寄存器地址
         id, 1,// 接收一个字节：寄存器内容
         100// 超时时间，单位毫秒
        );
}
esp_err_t lis3dsh_read_sample(i2c_master_dev_handle_t device,lis3dsh_sample_t *sample)
{
    if (device==NULL||sample==NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }
    const uint8_t status_reg=0x27;
    uint8_t status=0;
    esp_err_t err=i2c_master_transmit_receive(device,&status_reg,1,&status,1,100);
    if(err!= ESP_OK)
    {
        return err;
    }
    if ((status&0x08u)==0)
    {
        return ESP_ERR_NOT_FINISHED;
    }
    const uint8_t data_reg=0x28;
    uint8_t raw[6]={0};
    err=i2c_master_transmit_receive(device,&data_reg,1,raw,sizeof(raw),100);
    if(err!=ESP_OK)
    {
        return err;
    }
     sample->x = (int16_t)(
        (uint16_t)raw[0] | ((uint16_t)raw[1] << 8)
    );
    sample->y = (int16_t)(
        (uint16_t)raw[2] | ((uint16_t)raw[3] << 8)
    );
    sample->z = (int16_t)(
        (uint16_t)raw[4] | ((uint16_t)raw[5] << 8)
    );

    return ESP_OK;
    
    
}
static esp_err_t lis3dsh_write_reg(i2c_master_dev_handle_t device,uint8_t reg,uint8_t value)
{
    if (device==NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }
    const uint8_t command[]={reg,value};
    return i2c_master_transmit(device,command,sizeof(command),100);
}
esp_err_t lis3dsh_configure(i2c_master_dev_handle_t device)
{
    if (device == NULL) {
    return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err=lis3dsh_write_reg(device,0x23,0x00);
    if (err!=ESP_OK)
    {
        return err;
    }
        

    err = lis3dsh_write_reg(device, 0x20, 0x00);
    if (err != ESP_OK) {
    return err;
    }
    
    err=lis3dsh_write_reg(device,0x24,0xC0);
    if(err!=ESP_OK){
        return err;
    }

    err=lis3dsh_write_reg(device,0x25,0x10);
    if (err!=ESP_OK)
    {
        return err;
    }
    return ESP_OK;
}
esp_err_t lis3dsh_start(i2c_master_dev_handle_t device)
{
    if (device == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err=lis3dsh_write_reg(device,0x20,0x6F);
    if(err!=ESP_OK)
    {
        return err;
    }
    err=lis3dsh_write_reg(device,0x23,0xC8);
    if(err!=ESP_OK)
    {
        return err;
    }
    return ESP_OK;
}