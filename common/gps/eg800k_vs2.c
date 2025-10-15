#include "eg800k_vs2.h"

static const char *TAG = "UART_EG800K";
static QueueHandle_t uart_queues[UART_NUM_MAX] = {0};



esp_err_t init_uart(const uart_cfg_n *cfg){
	
	const uart_config_t uart_config = {
		.baud_rate = cfg->baud_rate,
		.data_bits = cfg->data_bits,
		.parity = cfg->parity,
		.stop_bits = cfg->stop_bits,
		.flow_ctrl = cfg->flow_ctrl,
		.rx_flow_ctrl_thresh = 0,
#if SOC_UART_SUPPORT_REF_TICK
		.source_clk = cfg->use_ref_tick ? UART_SCLK_REF_TICK : UART_SCLK_APB
#else 
		.source_clk = UART_SCLK_APB
#endif
	};
	
	esp_err_t ret = uart_driver_install(cfg->uart_num, cfg->tx_buffer_size, cfg->rx_buffer_size, cfg->pattern_queue_size, NULL, 0);
	if(ret != ESP_OK) return ret;
	
	ret = uart_param_config(cfg->uart_num, &uart_config);
	if(ret != ESP_OK) return ret;
	
	ret = uart_set_pin(cfg->uart_num, cfg->tx_pin, cfg->rx_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
	if(ret != ESP_OK) return ret;
	
	ESP_LOGI("UART_INIT", "UART%d initialized (TX=%d, RX=%d, baud=%d)", cfg->uart_num, cfg->tx_pin, cfg->rx_pin, cfg->baud_rate);
	return ESP_OK;
}

void disconnect_uarts()
{
    uart_set_pin(UART_NUM, 17, 16, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
}

//send 1 char
bool uart_send_char(char c)
{
    int sent = uart_write_bytes(UART_NUM, &c, 1);
    return (sent == 1);  
}

/*send string*/
int uart_send_link(const char* c, uint16_t length){
    if(c == NULL || length == 0){
        printf("Invalid data to send.\n");
        return ERROR_NODATA;
    }
    int sent = uart_write_bytes(UART_NUM, c, length);
    if(sent == length){
        printf("TRANSIT UART SUCCESS.\n");
        return SUCCESS;
    } else {
        printf("ERROR TRANSIT UART.\n");
        return ERROR_UART;
    }
}

/*send cmd
NOTE: call free() after use
*/
char* uart_send_cmd(const char* cmd, uint32_t timeout_ms){
    if(cmd == NULL){
        ESP_LOGE(TAG, "Null command.");
        return NULL;
    }
    char buf[BUF_CMD];
    
    int len = 0;

    //wait 0 data
    do{
        len = uart_read_bytes(UART_NUM, buf, sizeof(buf) - 1, timeout_ms / portTICK_PERIOD_MS);
    } while (  len > 0);

    if(len == -1){
        goto end;
    }

    //send cmd
    if(uart_write_bytes(UART_NUM, cmd, strlen(cmd)) < 0){
        ESP_LOGE(TAG, "UART write failed");
        goto end;
    }

    //read response
    len = uart_read_bytes(UART_NUM, buf, sizeof(buf) - 1, timeout_ms / portTICK_PERIOD_MS);
    if(len <= 0){
        goto end;
    }

    buf[len] = '\0';

    //dynamic memory allocation
    char* result = malloc(len + 1);
    if(!result) {
        goto end;
    }
    strcpy(result, buf);
    ESP_LOGI(TAG, "Receive: %s", buf);

    return result;
end:
    /*erro uart*/
    disconnect_uarts();
    printf("Result: errors uart2 eg800k\n");
    return NULL;
}

//send cmd and print 
void send_and_print(const char* cmd, uint32_t timeout_ms){
    char* response = uart_send_cmd(cmd, timeout_ms);
    if(response){
        printf("Response to %s %s\n", cmd, response);
        SAFE_FREE(response);
    } else {
        printf("Error sending %s\n", cmd);
    }
    vTaskDelay(500 / portTICK_PERIOD_MS);
}

//convert value gps
float convert_value(const char* coord, char direction){
    int deg = 0;
    float minutes = 0.0;
    if(strlen(coord) < 4) return 0;

    if(direction == 'N' || direction == 'S'){
        sscanf(coord, "%2d%f", &deg, &minutes);
    } else {
        sscanf(coord, "%3d%f", &deg, &minutes);
    }

    float decimal = deg + (minutes / 60.0);
    if(direction == 'S' || direction == 'W') decimal *= -1;

    return decimal;
}

bool parse_gps_data(const char* gps, float* lat, float* lon){
    const char* data = strchr(gps, ':');
    if(!data) return false;

    data++;

    char buf[128];
    strncpy(buf, data, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    char* token;
    int field = 0;
    char latitude[16];
    char longitude[16];
    char lat_dir = 'N', lon_dir = 'E';

    token = strtok(buf, ",");
    while(token != NULL){
        field++;

        if(field == 2){
            lat_dir = token[strlen(token) - 1];
            token[strlen(token) - 1] = '\0';
            memset(latitude, 0, sizeof(latitude));
            strncpy(latitude, token, sizeof(latitude) - 1);
        } else if(field == 3){
            lon_dir = token[strlen(token) - 1];
            token[strlen(token) - 1] = '\0';
            strncpy(longitude, token, sizeof(longitude) - 1);
            break;
        }

        token = strtok(NULL, ",");
    }

    *lat = convert_value(latitude, lat_dir);
    *lon = convert_value(longitude, lon_dir);

    return true;
}



