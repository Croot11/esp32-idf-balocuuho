#include <stdio.h>
#include <string.h>
#include <math.h>
#include "driver/uart.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "ssd1306.h"
#include "cJSON.h"
#include "eg800k_vs2.h"

#define UART_PORT_NUM       UART_NUM_1
#define UART1_RX_PIN         7
#define UART1_TX_PIN         6
#define UART_BAUD_RATE      9600
#define BUF_SIZE            512


static const char *TAG = "UART_JSON";

SemaphoreHandle_t uart_mutex;

const char *url = "http://webhook.site/8e3cdc5d-0b09-4637-b865-758f21b8f273";
const char *url_data = "http://rescueguard-backpack.com/api/sensors/data";
const char *url_status = "http://rescueguard-backpack.com/api/sensors/status";


// Dữ liệu cảm biến
float temp, hum, co2, bpm, spo2, roll, pitch, yaw;
float latitude = 21.009594; 
float longitude = 105.795291;

// Biến toàn cục để theo dõi tư thế (fall detection)
float lastRoll = 0, lastPitch = 0, lastYaw = 0;
unsigned long lastFallChangeTime = 0;
bool possibleFall = false;

char json_buffer[BUF_SIZE];
char jsonStr_status[BUF_SIZE];



void uart_init(void);
void display_data(void);
void parse_json(char* json_str);
void post_http_data1(const char *url, const char *data);
void checkAllSensors(
    float temp, float hum, float co2,
    float bpmVal, float spo2,
    float roll, float pitch, float yaw,
    char *outBuffer, size_t bufferLen
);
double round2(double value);


// ================== TASK UART READ ==================
void uart_read_task(void *arg) {
    uint8_t data[BUF_SIZE];
    int len = 0;

    while (1) {
        len = 0;
        if (xSemaphoreTake(uart_mutex, portMAX_DELAY))
        {
            len = uart_read_bytes(UART_PORT_NUM, data, BUF_SIZE - 1, pdMS_TO_TICKS(1000));
            xSemaphoreGive(uart_mutex);       
        }

        if (len > 0) {
            data[len] = '\0';
            ESP_LOGI(TAG, "Received: %s", data);

            // copy sang biến toàn cục
            strncpy(json_buffer, (char *)data, BUF_SIZE-1);
            json_buffer[BUF_SIZE-1] = '\0';

            parse_json((char*)data);
            checkAllSensors(temp, hum, co2,
                            bpm, spo2,
                            roll, pitch, yaw,
                            jsonStr_status, sizeof(jsonStr_status)
                        );
            printf("%s\n", jsonStr_status);
            display_data();
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }    
}

// ================== TASK POST DATA ==================
void post_http_task(void *arg)
{
    while(1){
        post_http_data1(url_data, json_buffer);
        vTaskDelay(500 / portTICK_PERIOD_MS);
        post_http_data1(url_status, jsonStr_status);

        vTaskDelay(pdMS_TO_TICKS(25000));
    }
}


// ================== MAIN ==================
void app_main(void)
{
    uart_cfg_n uart_eg800k = UART_DEFAULT_CONFIG;
    init_uart(&uart_eg800k);

    uart_mutex = xSemaphoreCreateMutex();

    vTaskDelay(2000 / portTICK_PERIOD_MS);

    send_and_print("AT\r\n", 500);
    send_and_print("AT+CPIN?\r\n", 500);
    vTaskDelay(1000 / portTICK_PERIOD_MS);
    send_and_print("AT+CSQ\r\n", 500);

    send_and_print("AT+QHTTPCFG=\"contenttype\",4\r\n", 500);
    //send_and_print("AT+QIACT?\r\n", 1000);
    send_and_print("AT+QICSGP=1,1,\"v-internet\",\"\",\"\",1\r\n", 500);
    vTaskDelay(1000 / portTICK_PERIOD_MS);
    
    send_and_print("AT+QIACT=1\r\n", 3000);
    vTaskDelay(3000 / portTICK_PERIOD_MS);
    send_and_print("AT+QIACT?\r\n", 5000);

    uart_init();

    init_ssd1306();

    // --- Tạo task UART ---
    xTaskCreate(uart_read_task, "uart_read_task", 4096, NULL, 5, NULL);
    xTaskCreate(post_http_task, "post_http_task", 4096, NULL, 4, NULL);
}

// ================== UART INIT ==================
void uart_init(void) {
    const uart_config_t uart_config = {
        .baud_rate = UART_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE
    };
    uart_driver_install(UART_PORT_NUM, BUF_SIZE * 2, 0, 0, NULL, 0);
    uart_param_config(UART_PORT_NUM, &uart_config);
    uart_set_pin(UART_PORT_NUM, UART1_TX_PIN, UART1_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
}

// ================== HIỂN THỊ OLED ==================
void display_data(void) {
    char line[32];

    oled_clear();

    snprintf(line, sizeof(line), "T:%.1fC H:%.1f%%", temp, hum);
    ssd1306_print_str(0, 0, line, false);

    snprintf(line, sizeof(line), "CO2:%.0fppm", co2);
    ssd1306_print_str(0, 16, line, false);

    snprintf(line, sizeof(line), "BPM:%.0f SpO2:%.0f%%", bpm, spo2);
    ssd1306_print_str(0, 32, line, false);

    snprintf(line, sizeof(line), "R/P/Y:%.0f/%.0f/%.0f", roll, pitch, yaw);
    ssd1306_print_str(0, 48, line, false);

    ssd1306_display();
}

// ================== PARSE JSON ==================
void parse_json(char* json_str) {
    cJSON *root_in = cJSON_Parse(json_str);
    if (!root_in) {
        ESP_LOGE("UART_JSON", "JSON Parse Failed!");
        return;
    }

    cJSON *t = cJSON_GetObjectItem(root_in, "temp");
    cJSON *h = cJSON_GetObjectItem(root_in, "hum");
    cJSON *c = cJSON_GetObjectItem(root_in, "co2");
    cJSON *r = cJSON_GetObjectItem(root_in, "roll");
    cJSON *p = cJSON_GetObjectItem(root_in, "pitch");
    cJSON *y = cJSON_GetObjectItem(root_in, "yaw");
    cJSON *b = cJSON_GetObjectItem(root_in, "bpm");
    cJSON *s = cJSON_GetObjectItem(root_in, "spo2");

    temp  = t ? t->valuedouble : 0;
    hum   = h ? h->valuedouble : 0;
    co2   = c ? c->valuedouble : 0;
    roll  = r ? r->valuedouble : 0;
    pitch = p ? p->valuedouble : 0;
    yaw   = y ? y->valuedouble : 0;
    bpm   = b ? b->valuedouble : 0;
    spo2  = s ? s->valuedouble : 0;

    cJSON_Delete(root_in);

    cJSON *root_out = cJSON_CreateObject();
    // GPS
    cJSON *gps = cJSON_CreateObject();
    cJSON_AddNumberToObject(gps, "lat", latitude);
    cJSON_AddNumberToObject(gps, "lon", longitude);
    cJSON_AddItemToObject(root_out, "gps", gps);

    // MPU
    cJSON *mpu = cJSON_CreateObject();
    cJSON_AddNumberToObject(mpu, "x", round2(roll));
    cJSON_AddNumberToObject(mpu, "y", round2(pitch));
    cJSON_AddNumberToObject(mpu, "z", round2(yaw));
    cJSON_AddItemToObject(root_out, "mpu", mpu);

    // Các trường còn lại
    cJSON_AddNumberToObject(root_out, "heartrate", round2(bpm));
    cJSON_AddNumberToObject(root_out, "spo2", round2(spo2));
    cJSON_AddNumberToObject(root_out, "temperature", round2(temp));
    cJSON_AddNumberToObject(root_out, "humidity", round2(hum));
    cJSON_AddNumberToObject(root_out, "CO2", round2(co2));

    // Xuất JSON hoàn chỉnh ra json_buffer
    char *final_json = cJSON_PrintUnformatted(root_out);
    if (final_json) {
        strncpy(json_buffer, final_json, BUF_SIZE - 1);
        json_buffer[BUF_SIZE - 1] = '\0';
        ESP_LOGI("UART_JSON", "Final JSON: %s", json_buffer);
        free(final_json);
    }

    cJSON_Delete(root_out);
}

void post_http_data1(const char *url, const char *data)
{
    if (xSemaphoreTake(uart_mutex, portMAX_DELAY))
    {
        int url_len = strlen(url);
        int post_len = strlen(data);
        char cmd[64];

        // --- Gửi URL ---
        sprintf(cmd, "AT+QHTTPURL=%d,80\r\n", url_len);
        send_and_print(cmd, 1000);
        vTaskDelay(200 / portTICK_PERIOD_MS);
        uart_send_link(url, url_len);
        vTaskDelay(500 / portTICK_PERIOD_MS);

        // --- Gửi dữ liệu POST ---
        sprintf(cmd, "AT+QHTTPPOST=%d,80,80\r\n", post_len);
        send_and_print(cmd, 2000);

        // Chờ CONNECT từ module
        vTaskDelay(300 / portTICK_PERIOD_MS);

        // Gửi nội dung JSON
        uart_send_link(data, post_len);
        vTaskDelay(300 / portTICK_PERIOD_MS);

        // Đọc kết quả POST
        char *resp = uart_send_cmd("AT+QHTTPREAD\r\n", 3000);

        if (resp)
        {
            if (strstr(resp, "+QHTTPREAD: 0"))
                ESP_LOGI("HTTP", "POST thành công");
            else
                ESP_LOGE("HTTP", "POST thất bại, phản hồi: %s", resp);
            free(resp);
        }
        else
        {
            ESP_LOGE("HTTP", "Không nhận được phản hồi từ module");
        }

        xSemaphoreGive(uart_mutex);
    }
    else
    {
        ESP_LOGE("HTTP", "Không thể lấy quyền UART");
    }
}

// =======================================================
void checkAllSensors(
    float temp, float hum, float co2,
    float bpmVal, float spo2,
    float roll, float pitch, float yaw,
    char *outBuffer, size_t bufferLen
) {
    // --- Kiểm tra ngã ---
    float dRoll = fabs(roll - lastRoll);
    float dPitch = fabs(pitch - lastPitch);
    float dYaw = fabs(yaw - lastYaw);

    lastRoll = roll;
    lastPitch = pitch;
    lastYaw = yaw;

    unsigned long now = esp_timer_get_time() / 1000; // ms
    const char *fallStatus = "0";

    if (dRoll > 40 || dPitch > 40 || dYaw > 60) {
        possibleFall = 1;
        lastFallChangeTime = now;
    }

    if (possibleFall && (now - lastFallChangeTime > 1000)) {
        float totalChange = dRoll + dPitch + dYaw;
        if (totalChange < 10) {
            fallStatus = "1";
        }
        possibleFall = 0;
    }

    // --- Chuẩn bị JSON ---
    const char *tempStatus  = (temp > 37) ? "2" : (temp < 15 ? "1" : "0");
    const char *humStatus   = (hum > 70) ? "2" : (hum < 30 ? "1" : "0");
    const char *co2Status   = (co2 > 1000) ? "1" : "0";
    const char *bpmStatus   = ((bpmVal > 120 || bpmVal < 50) && bpmVal != 0) ? "1" : "0";
    const char *spo2Status  = (spo2 < 94 && spo2 != 0) ? "1" : "0";

    // --- Gộp tất cả vào buffer ---
    snprintf(outBuffer, bufferLen,
        "{\"mpu\":\"%s\",\"max30100\":\"%s\",\"temperature\":\"%s\",\"humidity\":\"%s\",\"co2\":\"%s\"}",
        fallStatus, bpmStatus, tempStatus, humStatus, co2Status
    );
    
}

double round2(double value) {
    return ((int)(value * 100 + 0.5)) / 100.0;  
}