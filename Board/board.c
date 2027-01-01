#include "board.h"
#include "stm32f4xx_hal.h"
#include <stdio.h>
#include <string.h>

static I2C_HandleTypeDef sensor_i2c;
static I2C_HandleTypeDef aux_i2c;
static ADC_HandleTypeDef pir_adc;
static SPI_HandleTypeDef panel_spi;
static UART_HandleTypeDef console_uart;
static UART_HandleTypeDef radio_uart;
static SPI_HandleTypeDef flash_spi;
static RTC_HandleTypeDef rtc;
static bool rtc_ready;
static volatile bool pir_irq;
static volatile bool button_irq;
typedef struct {
    uint8_t bytes[256];
    volatile uint8_t head, tail;
} UartInput;
static UartInput console_input, radio_input;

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
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_2, GPIO_PIN_RESET);
    GPIO_InitTypeDef output = {
        .Pin = GPIO_PIN_4 | GPIO_PIN_8,
        .Mode = GPIO_MODE_OUTPUT_PP,
        .Pull = GPIO_NOPULL,
        .Speed = GPIO_SPEED_FREQ_LOW
    };
    HAL_GPIO_Init(GPIOB, &output);
    output.Pin = GPIO_PIN_2;
    HAL_GPIO_Init(GPIOD, &output);

    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1 | GPIO_PIN_4, GPIO_PIN_RESET);
    output.Pin = GPIO_PIN_1 | GPIO_PIN_4;
    HAL_GPIO_Init(GPIOA, &output);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_4, GPIO_PIN_RESET);
    output.Pin = GPIO_PIN_4;
    HAL_GPIO_Init(GPIOC, &output);

    GPIO_InitTypeDef input = { .Pin = GPIO_PIN_3 | GPIO_PIN_5, .Mode = GPIO_MODE_ANALOG };
    HAL_GPIO_Init(GPIOC, &input);
    input.Pin = GPIO_PIN_13;
    HAL_GPIO_Init(GPIOB, &input);
    input.Pin = GPIO_PIN_7;
    HAL_GPIO_Init(GPIOA, &input);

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
    aux_i2c.Instance = I2C1;
    aux_i2c.Init = sensor_i2c.Init;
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
        HAL_I2C_Init(&aux_i2c) != HAL_OK ||
        HAL_SPI_Init(&panel_spi) != HAL_OK ||
        HAL_UART_Init(&console_uart) != HAL_OK) {
        return false;
    }

    pir_adc.Instance = ADC1;
    pir_adc.Init = (ADC_InitTypeDef){
        .ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV2, .Resolution = ADC_RESOLUTION_12B,
        .ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE,
        .ExternalTrigConv = ADC_SOFTWARE_START, .DataAlign = ADC_DATAALIGN_RIGHT,
        .NbrOfConversion = 1, .EOCSelection = ADC_EOC_SINGLE_CONV
    };
    ADC_ChannelConfTypeDef channel = { .Channel = ADC_CHANNEL_7, .Rank = 1,
                                       .SamplingTime = ADC_SAMPLETIME_84CYCLES };
    return HAL_ADC_Init(&pir_adc) == HAL_OK && HAL_ADC_ConfigChannel(&pir_adc, &channel) == HAL_OK;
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

static bool analog_read(uint32_t adc_channel, uint16_t *counts)
{
    ADC_ChannelConfTypeDef channel = { .Channel = adc_channel, .Rank = 1,
                                      .SamplingTime = ADC_SAMPLETIME_480CYCLES };
    if (HAL_ADC_ConfigChannel(&pir_adc, &channel) != HAL_OK) return false;
    if (HAL_ADC_Start(&pir_adc) != HAL_OK) return false;
    bool converted = HAL_ADC_PollForConversion(&pir_adc, 2) == HAL_OK;
    if (converted) *counts = (uint16_t)HAL_ADC_GetValue(&pir_adc);
    return HAL_ADC_Stop(&pir_adc) == HAL_OK && converted;
}

bool board_pir_read(uint16_t *counts) { return analog_read(ADC_CHANNEL_7, counts); }

const char *board_pir_source(void)
{
    return "input AN_PIR PA7";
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

static void panel_power(bool on)
{
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_8, on ? GPIO_PIN_RESET : GPIO_PIN_SET);
    if (!on) {
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1 | GPIO_PIN_4, GPIO_PIN_RESET);
        HAL_GPIO_WritePin(GPIOC, GPIO_PIN_4, GPIO_PIN_RESET);
        GPIO_InitTypeDef gpio = { .Pin = GPIO_PIN_13, .Mode = GPIO_MODE_ANALOG };
        HAL_GPIO_Init(GPIOB, &gpio);
        gpio.Pin = GPIO_PIN_3 | GPIO_PIN_5;
        HAL_GPIO_Init(GPIOC, &gpio);
    } else {
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
        GPIO_InitTypeDef gpio = { .Pin = GPIO_PIN_13, .Mode = GPIO_MODE_AF_PP,
                                  .Speed = GPIO_SPEED_FREQ_HIGH, .Alternate = GPIO_AF5_SPI2 };
        HAL_GPIO_Init(GPIOB, &gpio);
        gpio.Pin = GPIO_PIN_3;
        HAL_GPIO_Init(GPIOC, &gpio);
        gpio.Pin = GPIO_PIN_5;
        gpio.Mode = GPIO_MODE_INPUT;
        HAL_GPIO_Init(GPIOC, &gpio);
    }
}

PanelPort board_panel_port(void)
{
    return (PanelPort){ .write = panel_write, .reset = panel_reset, .busy = panel_busy,
                        .power = panel_power };
}

static void alternate(GPIO_TypeDef *port, uint16_t pins, uint32_t af)
{
    GPIO_InitTypeDef gpio = { .Pin = pins, .Mode = GPIO_MODE_AF_PP,
                             .Speed = GPIO_SPEED_FREQ_HIGH, .Alternate = af };
    HAL_GPIO_Init(port, &gpio);
}

static void output(GPIO_TypeDef *port, uint16_t pins, GPIO_PinState initial)
{
    HAL_GPIO_WritePin(port, pins, initial);
    GPIO_InitTypeDef gpio = { .Pin = pins, .Mode = GPIO_MODE_OUTPUT_PP };
    HAL_GPIO_Init(port, &gpio);
}

static bool rtc_init(void)
{
    HAL_PWR_EnableBkUpAccess();
    RCC_OscInitTypeDef osc = { .OscillatorType = RCC_OSCILLATORTYPE_LSI,
                              .LSIState = RCC_LSI_ON };
    if ((RCC->BDCR & RCC_BDCR_RTCSEL) != RCC_RTCCLKSOURCE_LSI) {
        osc.OscillatorType = RCC_OSCILLATORTYPE_LSE;
        osc.LSEState = RCC_LSE_ON;
    }
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) {
        if ((RCC->BDCR & RCC_BDCR_RTCSEL) == RCC_RTCCLKSOURCE_LSE) return false;
        osc.OscillatorType = RCC_OSCILLATORTYPE_LSI;
        if (HAL_RCC_OscConfig(&osc) != HAL_OK) return false;
    }
    bool lse = (RCC->BDCR & RCC_BDCR_LSERDY) != 0 &&
               (RCC->BDCR & RCC_BDCR_RTCSEL) != RCC_RTCCLKSOURCE_LSI;
    __HAL_RCC_RTC_CONFIG(lse ? RCC_RTCCLKSOURCE_LSE : RCC_RTCCLKSOURCE_LSI);
    __HAL_RCC_RTC_ENABLE();
    rtc.Instance = RTC;
    rtc.Init = (RTC_InitTypeDef){ .HourFormat = RTC_HOURFORMAT_24, .AsynchPrediv = 127,
                                 .SynchPrediv = lse ? 255 : 249 };
    if (HAL_RTC_Init(&rtc) != HAL_OK || HAL_RTCEx_DeactivateWakeUpTimer(&rtc) != HAL_OK) return false;
    HAL_NVIC_SetPriority(RTC_WKUP_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(RTC_WKUP_IRQn);
    return HAL_RTCEx_SetWakeUpTimer_IT(&rtc, 0, RTC_WAKEUPCLOCK_CK_SPRE_16BITS) == HAL_OK;
}

bool board_product_init(void)
{
    output(GPIOB, GPIO_PIN_8, GPIO_PIN_SET);
    panel_power(false);
    GPIO_InitTypeDef gpio = { .Pin = GPIO_PIN_3, .Mode = GPIO_MODE_ANALOG };
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio = (GPIO_InitTypeDef){ .Pin = GPIO_PIN_13, .Mode = GPIO_MODE_IT_RISING_FALLING,
                              .Pull = GPIO_PULLUP };
    HAL_GPIO_Init(GPIOC, &gpio);
    HAL_NVIC_SetPriority(EXTI15_10_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
    HAL_NVIC_SetPriority(ADC_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(ADC_IRQn);

    __HAL_RCC_TIM2_CLK_ENABLE();
    TIM2->PSC = SystemCoreClock / 10000u - 1u;
    TIM2->ARR = 999;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR2 = TIM_CR2_MMS_1;

    __HAL_RCC_TIM3_CLK_ENABLE();
    alternate(GPIOC, GPIO_PIN_8 | GPIO_PIN_9, GPIO_AF2_TIM3);
    TIM3->PSC = SystemCoreClock / 100000u - 1u;
    TIM3->ARR = 999;
    TIM3->CCMR2 = TIM_CCMR2_OC3M_1 | TIM_CCMR2_OC3M_2 |
                  TIM_CCMR2_OC4M_1 | TIM_CCMR2_OC4M_2;
    TIM3->CCER = TIM_CCER_CC3E | TIM_CCER_CC4E;
    TIM3->EGR = TIM_EGR_UG;
    TIM3->CR1 = TIM_CR1_CEN;

    __HAL_RCC_USART1_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);
    gpio = (GPIO_InitTypeDef){ .Pin = GPIO_PIN_8, .Mode = GPIO_MODE_OUTPUT_OD,
                              .Pull = GPIO_PULLUP };
    HAL_GPIO_Init(GPIOA, &gpio);
    alternate(GPIOA, GPIO_PIN_9, GPIO_AF7_USART1);
    alternate(GPIOB, GPIO_PIN_3, GPIO_AF7_USART1);
    radio_uart.Instance = USART1;
    radio_uart.Init = console_uart.Init;
    radio_uart.Init.BaudRate = 9600;
    HAL_UART_Init(&radio_uart);
    USART1->CR1 |= USART_CR1_RXNEIE;
    USART6->CR1 |= USART_CR1_RXNEIE;
    HAL_NVIC_EnableIRQ(USART1_IRQn);
    HAL_NVIC_EnableIRQ(USART6_IRQn);

    output(GPIOA, GPIO_PIN_10, GPIO_PIN_SET);
    output(GPIOC, GPIO_PIN_10, GPIO_PIN_SET);
    output(GPIOA, GPIO_PIN_15, GPIO_PIN_SET);
    __HAL_RCC_SPI3_CLK_ENABLE();
    alternate(GPIOB, GPIO_PIN_12, GPIO_AF7_SPI3);
    alternate(GPIOC, GPIO_PIN_11 | GPIO_PIN_12, GPIO_AF6_SPI3);
    flash_spi.Instance = SPI3;
    flash_spi.Init = panel_spi.Init;
    HAL_SPI_Init(&flash_spi);

    rtc_ready = rtc_init();
    return rtc_ready;
}

void board_sensor_power(bool enabled)
{
    if (enabled) {
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_4, GPIO_PIN_SET);
    } else {
        sensor_power(NULL, false);
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_4, GPIO_PIN_RESET);
    }
}

void board_co2_power_on(void) { sensor_power(NULL, true); }

bool board_sensor_bus_recover(void)
{
    const uint16_t sda = GPIO_PIN_9, scl = GPIO_PIN_10;
    HAL_I2C_DeInit(&sensor_i2c);
    if (HAL_GPIO_ReadPin(GPIOB, sda) == GPIO_PIN_RESET &&
        HAL_GPIO_ReadPin(GPIOB, scl) == GPIO_PIN_SET) {
        HAL_GPIO_WritePin(GPIOB, sda | scl, GPIO_PIN_SET);
        GPIO_InitTypeDef gpio = { .Pin = sda | scl, .Mode = GPIO_MODE_OUTPUT_OD,
                                  .Speed = GPIO_SPEED_FREQ_LOW };
        HAL_GPIO_Init(GPIOB, &gpio);
        for (unsigned pulses = 0; pulses < 9 && HAL_GPIO_ReadPin(GPIOB, sda) == GPIO_PIN_RESET;
             ++pulses) {
            HAL_GPIO_WritePin(GPIOB, scl, GPIO_PIN_RESET);
            HAL_Delay(1);
            HAL_GPIO_WritePin(GPIOB, scl, GPIO_PIN_SET);
            HAL_Delay(1);
            if (HAL_GPIO_ReadPin(GPIOB, scl) == GPIO_PIN_RESET) break;
        }
        HAL_GPIO_WritePin(GPIOB, scl | sda, GPIO_PIN_RESET);
        HAL_Delay(1);
        HAL_GPIO_WritePin(GPIOB, scl, GPIO_PIN_SET);
        HAL_Delay(1);
        HAL_GPIO_WritePin(GPIOB, sda, GPIO_PIN_SET);
    }
    GPIO_InitTypeDef i2c = { .Pin = scl, .Mode = GPIO_MODE_AF_OD, .Speed = GPIO_SPEED_FREQ_HIGH,
                             .Alternate = GPIO_AF4_I2C2 };
    HAL_GPIO_Init(GPIOB, &i2c);
    i2c.Pin = sda;
    i2c.Alternate = GPIO_AF9_I2C2;
    HAL_GPIO_Init(GPIOB, &i2c);
    __HAL_RCC_I2C2_FORCE_RESET();
    __HAL_RCC_I2C2_RELEASE_RESET();
    return HAL_I2C_Init(&sensor_i2c) == HAL_OK && (GPIOB->IDR & (sda | scl)) == (sda | scl);
}

bool board_aux_write(uint8_t address, const uint8_t *data, size_t length)
{
    return HAL_I2C_Master_Transmit(&aux_i2c, address << 1, (uint8_t *)data, length, 8) == HAL_OK;
}

bool board_aux_read(uint8_t address, uint8_t *data, size_t length)
{
    return HAL_I2C_Master_Receive(&aux_i2c, address << 1, data, length, 8) == HAL_OK;
}

bool board_aux_reg(uint8_t address, uint8_t reg, uint8_t *data, size_t length)
{
    return HAL_I2C_Mem_Read(&aux_i2c, address << 1, reg, I2C_MEMADD_SIZE_8BIT,
                           data, length, 8) == HAL_OK;
}

uint16_t board_battery_mv(void)
{
    uint16_t counts, vref;
    if (!analog_read(ADC_CHANNEL_VREFINT, &vref) || vref == 0 ||
        !analog_read(ADC_CHANNEL_3, &counts) || !analog_read(ADC_CHANNEL_3, &counts)) return 0;
    uint32_t vdda = 3300u * *(const uint16_t *)0x1fff7a2au / vref;
    return (uint16_t)((uint64_t)counts * vdda * 430u / (4095u * 330u));
}

bool board_button(void)
{
    button_irq = false;
    return HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_13) == GPIO_PIN_RESET;
}

void board_indicators(bool green, bool red)
{
    TIM3->CCR3 = red ? 300 : 0;
    TIM3->CCR4 = green ? 300 : 0;
}

void RTC_WKUP_IRQHandler(void) { HAL_RTCEx_WakeUpTimerIRQHandler(&rtc); }
void EXTI15_10_IRQHandler(void)
{
    button_irq = true;
    HAL_GPIO_EXTI_IRQHandler(GPIO_PIN_13);
}
void ADC_IRQHandler(void)
{
    ADC1->CR1 &= ~ADC_CR1_AWDIE;
    ADC1->SR &= ~ADC_SR_AWD;
    pir_irq = true;
}

bool board_pir_interrupt(void)
{
    bool pending = pir_irq;
    pir_irq = false;
    return pending;
}

static uint32_t rtc_day_ms(void)
{
    RTC_TimeTypeDef time;
    RTC_DateTypeDef date;
    HAL_RTC_GetTime(&rtc, &time, RTC_FORMAT_BIN);
    HAL_RTC_GetDate(&rtc, &date, RTC_FORMAT_BIN);
    return (time.Hours * 3600u + time.Minutes * 60u + time.Seconds) * 1000u +
           (time.SecondFraction - time.SubSeconds) * 1000u / (time.SecondFraction + 1u);
}

void board_product_sleep(bool pir_watch)
{
    if (!rtc_ready) {
        board_idle();
        return;
    }
    if (pir_watch) {
        ADC_ChannelConfTypeDef channel = { .Channel = ADC_CHANNEL_7, .Rank = 1,
                                           .SamplingTime = ADC_SAMPLETIME_480CYCLES };
        if (HAL_ADC_ConfigChannel(&pir_adc, &channel) != HAL_OK) return;
        ADC1->HTR = 1700;
        ADC1->LTR = 0;
        ADC1->CR2 = (ADC1->CR2 & ~(ADC_CR2_EXTSEL | ADC_CR2_EXTEN)) |
                    ADC_EXTERNALTRIGCONV_T2_TRGO | ADC_EXTERNALTRIGCONVEDGE_RISING;
        ADC1->SR &= ~ADC_SR_AWD;
        ADC1->CR1 |= ADC_CR1_AWDSGL | ADC_CR1_AWDEN | ADC_CR1_AWDIE | 7u;
        HAL_ADC_Start(&pir_adc);
        TIM2->CNT = 0;
        TIM2->CR1 = TIM_CR1_CEN;
    }
    uint32_t before = rtc_day_ms();
    HAL_SuspendTick();
    __disable_irq();
    if (!pir_irq && !button_irq && console_input.head == console_input.tail) __WFI();
    __enable_irq();
    uint32_t after = rtc_day_ms();
    uwTick += (after + 86400000u - before) % 86400000u;
    HAL_ResumeTick();
    if (pir_watch) {
        TIM2->CR1 = 0;
        ADC1->CR1 &= ~(ADC_CR1_AWDSGL | ADC_CR1_AWDEN | ADC_CR1_AWDIE | ADC_CR1_AWDCH);
        HAL_ADC_Stop(&pir_adc);
        ADC1->CR2 &= ~(ADC_CR2_EXTSEL | ADC_CR2_EXTEN);
    }
}

static unsigned days_in_month(unsigned year, unsigned month)
{
    static const uint8_t days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    return days[month - 1] + (month == 2 && year % 4 == 0);
}

bool board_rtc_set(unsigned year, unsigned month, unsigned day, unsigned hour, unsigned minute,
                   unsigned second)
{
    if (!rtc_ready || year < 2000 || year > 2099 || month < 1 || month > 12 ||
        day < 1 || day > days_in_month(year, month) || hour > 23 || minute > 59 ||
        second > 59) return false;
    unsigned days = 0;
    for (unsigned y = 2000; y < year; ++y) days += 365 + (y % 4 == 0);
    for (unsigned m = 1; m < month; ++m) days += days_in_month(year, m);
    RTC_DateTypeDef date = { .Year = year - 2000, .Month = month, .Date = day,
                            .WeekDay = (days + day + 4) % 7 + 1 };
    RTC_TimeTypeDef time = { .Hours = hour, .Minutes = minute, .Seconds = second };
    if (HAL_RTC_SetDate(&rtc, &date, RTC_FORMAT_BIN) != HAL_OK ||
        HAL_RTC_SetTime(&rtc, &time, RTC_FORMAT_BIN) != HAL_OK) return false;
    HAL_RTCEx_BKUPWrite(&rtc, RTC_BKP_DR0, 0x41514d31u);
    return true;
}

static bool rtc_calendar(RTC_DateTypeDef *date, RTC_TimeTypeDef *time)
{
    if (!rtc_ready || HAL_RTCEx_BKUPRead(&rtc, RTC_BKP_DR0) != 0x41514d31u) return false;
    if (HAL_RTC_GetTime(&rtc, time, RTC_FORMAT_BIN) != HAL_OK ||
        HAL_RTC_GetDate(&rtc, date, RTC_FORMAT_BIN) != HAL_OK) return false;
    return date->Year <= 99 && date->Month >= 1 && date->Month <= 12 &&
           date->Date >= 1 && date->Date <= days_in_month(2000u + date->Year, date->Month) &&
           time->Hours <= 23 && time->Minutes <= 59 && time->Seconds <= 59;
}

bool board_rtc_read(char timestamp[20])
{
    RTC_TimeTypeDef time;
    RTC_DateTypeDef date;
    if (!rtc_calendar(&date, &time)) return false;
    snprintf(timestamp, 20, "%04u-%02u-%02u %02u:%02u:%02u",
             2000u + date.Year, date.Month % 100u, date.Date % 100u,
             time.Hours % 100u, time.Minutes % 100u, time.Seconds % 100u);
    return true;
}

uint32_t board_calendar_minutes(char date_text[11], char time_text[6])
{
    RTC_TimeTypeDef time;
    RTC_DateTypeDef date;
    if (!rtc_calendar(&date, &time)) {
        strcpy(date_text, "Set clock");
        strcpy(time_text, "--:--");
        return 0;
    }
    unsigned year = 2000u + date.Year;
    snprintf(date_text, 11, "%04u-%02u-%02u", year, date.Month % 100u, date.Date % 100u);
    snprintf(time_text, 6, "%02u:%02u", time.Hours % 100u, time.Minutes % 100u);
    unsigned days = date.Date;
    for (unsigned y = 2000; y < year; ++y) days += 365 + (y % 4 == 0);
    for (unsigned m = 1; m < date.Month; ++m) days += days_in_month(year, m);
    return days * 1440u + time.Hours * 60u + time.Minutes;
}

static void uart_rx(USART_TypeDef *uart, UartInput *input)
{
    uint32_t status = uart->SR;
    if (!(status & (USART_SR_RXNE | USART_SR_ORE | USART_SR_FE))) return;
    uint8_t byte = (uint8_t)uart->DR;
    uint8_t next = input->head + 1;
    if ((status & USART_SR_RXNE) && next != input->tail) {
        input->bytes[input->head] = byte;
        input->head = next;
    }
}

void USART1_IRQHandler(void) { uart_rx(USART1, &radio_input); }
void USART6_IRQHandler(void) { uart_rx(USART6, &console_input); }

static bool uart_byte(UartInput *input, uint8_t *byte)
{
    if (input->head == input->tail) return false;
    *byte = input->bytes[input->tail++];
    return true;
}

bool board_console_byte(uint8_t *byte) { return uart_byte(&console_input, byte); }
bool board_radio_byte(uint8_t *byte) { return uart_byte(&radio_input, byte); }

bool board_radio_send(const char *command)
{
    return HAL_UART_Transmit(&radio_uart, (const uint8_t *)command, strlen(command), 50) == HAL_OK;
}

void board_flash_select(bool selected)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_10, selected ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

uint8_t board_flash_byte(uint8_t byte)
{
    uint8_t received;
    return HAL_SPI_TransmitReceive(&flash_spi, &byte, &received, 1, 2) == HAL_OK ? received : 0xff;
}
