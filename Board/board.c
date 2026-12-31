#include "board.h"
#include "stm32f4xx_hal.h"

static I2C_HandleTypeDef sensor_i2c;
static I2C_HandleTypeDef pir_i2c;
static ADC_HandleTypeDef pir_adc;
static bool pir_uses_i2c;
static SPI_HandleTypeDef panel_spi;
static UART_HandleTypeDef console_uart;

static bool clock_init(void)
{
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

    RCC_OscInitTypeDef oscillator = {
        .OscillatorType = RCC_OSCILLATORTYPE_HSI,
        .HSIState = RCC_HSI_ON,
        .HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT,
        .PLL = {
            .PLLState = RCC_PLL_ON,
            .PLLSource = RCC_PLLSOURCE_HSI,
            .PLLM = 8,
            .PLLN = 50,
            .PLLP = RCC_PLLP_DIV2,
            .PLLQ = 3
        }
    };
    RCC_ClkInitTypeDef clocks = {
        .ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
                     RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2,
        .SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK,
        .AHBCLKDivider = RCC_SYSCLK_DIV1,
        .APB1CLKDivider = RCC_HCLK_DIV1,
        .APB2CLKDivider = RCC_HCLK_DIV1
    };
    return HAL_RCC_OscConfig(&oscillator) == HAL_OK &&
           HAL_RCC_ClockConfig(&clocks, FLASH_LATENCY_1) == HAL_OK;
}

static void gpio_init(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();

    /* Establish the prototype's initial GPIO levels before enabling the rails. */
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_4, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_2, GPIO_PIN_RESET);
    GPIO_InitTypeDef output = {
        .Pin = GPIO_PIN_4,
        .Mode = GPIO_MODE_OUTPUT_PP,
        .Pull = GPIO_NOPULL,
        .Speed = GPIO_SPEED_FREQ_LOW
    };
    HAL_GPIO_Init(GPIOB, &output);
    output.Pin = GPIO_PIN_2;
    HAL_GPIO_Init(GPIOD, &output);

    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1 | GPIO_PIN_4, GPIO_PIN_SET);
    output.Pin = GPIO_PIN_1 | GPIO_PIN_4;
    HAL_GPIO_Init(GPIOA, &output);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_4, GPIO_PIN_RESET);
    output.Pin = GPIO_PIN_4;
    HAL_GPIO_Init(GPIOC, &output);

    GPIO_InitTypeDef input = { .Pin = GPIO_PIN_5, .Mode = GPIO_MODE_INPUT,
                               .Pull = GPIO_PULLUP };
    HAL_GPIO_Init(GPIOC, &input);

    input.Pin = GPIO_PIN_7;
    input.Mode = GPIO_MODE_ANALOG;
    input.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &input);

    GPIO_InitTypeDef spi = { .Pin = GPIO_PIN_13, .Mode = GPIO_MODE_AF_PP,
                             .Speed = GPIO_SPEED_FREQ_VERY_HIGH, .Alternate = GPIO_AF5_SPI2 };
    HAL_GPIO_Init(GPIOB, &spi);
    spi.Pin = GPIO_PIN_3;
    HAL_GPIO_Init(GPIOC, &spi);

    GPIO_InitTypeDef i2c = {
        .Pin = GPIO_PIN_10,
        .Mode = GPIO_MODE_AF_OD,
        .Pull = GPIO_NOPULL,
        .Speed = GPIO_SPEED_FREQ_VERY_HIGH,
        .Alternate = GPIO_AF4_I2C2
    };
    HAL_GPIO_Init(GPIOB, &i2c);
    i2c.Pin = GPIO_PIN_9;
    i2c.Alternate = GPIO_AF9_I2C2;
    HAL_GPIO_Init(GPIOB, &i2c);

    i2c.Pin = GPIO_PIN_6 | GPIO_PIN_7;
    i2c.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(GPIOB, &i2c);

    GPIO_InitTypeDef uart = {
        .Pin = GPIO_PIN_6 | GPIO_PIN_7,
        .Mode = GPIO_MODE_AF_PP,
        .Pull = GPIO_NOPULL,
        .Speed = GPIO_SPEED_FREQ_VERY_HIGH,
        .Alternate = GPIO_AF8_USART6
    };
    HAL_GPIO_Init(GPIOC, &uart);
}

bool board_init(void)
{
    if (HAL_Init() != HAL_OK || !clock_init()) {
        return false;
    }

    gpio_init();
    __HAL_RCC_I2C2_CLK_ENABLE();
    __HAL_RCC_I2C1_CLK_ENABLE();
    __HAL_RCC_SPI2_CLK_ENABLE();
    __HAL_RCC_ADC1_CLK_ENABLE();
    __HAL_RCC_USART6_CLK_ENABLE();

    sensor_i2c.Instance = I2C2;
    sensor_i2c.Init = (I2C_InitTypeDef){
        .ClockSpeed = 100000,
        .DutyCycle = I2C_DUTYCYCLE_2,
        .AddressingMode = I2C_ADDRESSINGMODE_7BIT
    };
    pir_i2c.Instance = I2C1;
    pir_i2c.Init = sensor_i2c.Init;
    panel_spi.Instance = SPI2;
    panel_spi.Init = (SPI_InitTypeDef){
        .Mode = SPI_MODE_MASTER, .Direction = SPI_DIRECTION_2LINES,
        .DataSize = SPI_DATASIZE_8BIT, .CLKPolarity = SPI_POLARITY_LOW,
        .CLKPhase = SPI_PHASE_1EDGE, .NSS = SPI_NSS_SOFT,
        .BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16, .FirstBit = SPI_FIRSTBIT_MSB
    };
    console_uart.Instance = USART6;
    console_uart.Init = (UART_InitTypeDef){
        .BaudRate = 115200,
        .WordLength = UART_WORDLENGTH_8B,
        .StopBits = UART_STOPBITS_1,
        .Parity = UART_PARITY_NONE,
        .Mode = UART_MODE_TX_RX,
        .HwFlowCtl = UART_HWCONTROL_NONE,
        .OverSampling = UART_OVERSAMPLING_16
    };
    if (HAL_I2C_Init(&sensor_i2c) != HAL_OK ||
        HAL_I2C_Init(&pir_i2c) != HAL_OK ||
        HAL_SPI_Init(&panel_spi) != HAL_OK ||
        HAL_UART_Init(&console_uart) != HAL_OK) {
        return false;
    }

    /* Preserve the prototype's powered I2C2 configuration during bring-up. */
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_4, GPIO_PIN_SET);
    pir_uses_i2c = HAL_I2C_IsDeviceReady(&pir_i2c, 0x4d << 1, 2, 5) == HAL_OK;
    if (!pir_uses_i2c) {
        pir_adc.Instance = ADC1;
        pir_adc.Init = (ADC_InitTypeDef){
            .ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV2, .Resolution = ADC_RESOLUTION_12B,
            .ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE,
            .ExternalTrigConv = ADC_SOFTWARE_START, .DataAlign = ADC_DATAALIGN_RIGHT,
            .NbrOfConversion = 1, .EOCSelection = ADC_EOC_SINGLE_CONV
        };
        ADC_ChannelConfTypeDef channel = { .Channel = ADC_CHANNEL_7, .Rank = 1,
                                            .SamplingTime = ADC_SAMPLETIME_84CYCLES };
        if (HAL_ADC_Init(&pir_adc) != HAL_OK || HAL_ADC_ConfigChannel(&pir_adc, &channel) != HAL_OK) {
            return false;
        }
    }
    return true;
}

uint32_t board_now_ms(void *context)
{
    (void)context;
    return HAL_GetTick();
}

void SysTick_Handler(void)
{
    HAL_IncTick();
}

void board_idle(void)
{
    __WFI();
}

static void sensor_power(void *context, bool enabled)
{
    (void)context;
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_2, enabled ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static SensorFault sensor_io_result(I2C_HandleTypeDef *i2c, HAL_StatusTypeDef status)
{
    if (status == HAL_OK) {
        return SENSOR_OK;
    }
    if (status == HAL_ERROR && (HAL_I2C_GetError(i2c) & HAL_I2C_ERROR_AF) != 0) {
        return SENSOR_NACK;
    }
    if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_9) == GPIO_PIN_RESET ||
        HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_10) == GPIO_PIN_RESET) {
        return SENSOR_BUS_LOW;
    }
    return SENSOR_IO_ERROR;
}

static SensorFault sensor_write(void *context, uint8_t address,
                                  const uint8_t *data, size_t length)
{
    I2C_HandleTypeDef *i2c = context;
    HAL_StatusTypeDef status = HAL_I2C_Master_Transmit(
        i2c, (uint16_t)address << 1, (uint8_t *)data, (uint16_t)length, 10);
    return sensor_io_result(i2c, status);
}

static SensorFault sensor_read(void *context, uint8_t address, uint8_t *data,
                                 size_t length)
{
    I2C_HandleTypeDef *i2c = context;
    HAL_StatusTypeDef status = HAL_I2C_Master_Receive(
        i2c, (uint16_t)address << 1, data, (uint16_t)length, 10);
    return sensor_io_result(i2c, status);
}

SensirionBus board_sensor_bus(void)
{
    return (SensirionBus){
        .context = &sensor_i2c,
        .now_ms = board_now_ms,
        .write = sensor_write,
        .read = sensor_read
    };
}

Scd4xPort board_scd4x_port(void)
{
    return (Scd4xPort){ .bus = board_sensor_bus(), .power = sensor_power };
}

static bool serial_write(void *context, const char *data, size_t length)
{
    /* The main loop is the sole caller. Each writer submits a complete record. */
    return HAL_UART_Transmit(context, (const uint8_t *)data,
                             (uint16_t)length, 25) == HAL_OK;
}

SerialOutput board_serial_output(void)
{
    return (SerialOutput){ .context = &console_uart, .write = serial_write };
}

bool board_pir_read(uint16_t *counts)
{
    if (!pir_uses_i2c) {
        if (HAL_ADC_Start(&pir_adc) != HAL_OK) {
            return false;
        }
        bool converted = HAL_ADC_PollForConversion(&pir_adc, 2) == HAL_OK;
        if (converted) {
            *counts = (uint16_t)HAL_ADC_GetValue(&pir_adc);
        }
        return HAL_ADC_Stop(&pir_adc) == HAL_OK && converted;
    }

    uint8_t bytes[2];
    if (HAL_I2C_Master_Receive(&pir_i2c, 0x4d << 1, bytes, 2, 5) != HAL_OK) {
        return false;
    }
    *counts = (uint16_t)(((bytes[0] & 0x0fu) << 8) | bytes[1]);
    return true;
}

const char *board_pir_source(void)
{
    return pir_uses_i2c ? "input MCP3221" : "input AN_PIR PA7";
}

static bool panel_write(bool data, const uint8_t *bytes, size_t length)
{
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_4, data ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
    HAL_StatusTypeDef status = HAL_SPI_Transmit(&panel_spi, (uint8_t *)bytes,
                                                (uint16_t)length, 100);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
    return status == HAL_OK;
}

static void panel_reset(bool released)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, released ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static bool panel_busy(void)
{
    return HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_5) == GPIO_PIN_RESET;
}

PanelPort board_panel_port(void)
{
    return (PanelPort){ .write = panel_write, .reset = panel_reset, .busy = panel_busy };
}
