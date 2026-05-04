/* =============================================================
 * Лабораторна робота №7. Сас Євгеній, ІО-31
 * Дисципліна: Архітектура комп'ютерів 3
 * Завдання: Відтворення мелодії через CS43L22 DAC (I2C + I2S)
 *           з синхронним миганням LED
 *
 * Плата: STM32F4-Discovery (STM32F407VGTx)
 * DAC:   CS43L22 — I2C адреса 0x94
 *   I2C1: PB6 (SCL), PB9 (SDA)
 *   I2S3: PC10 (CK), PC12 (SD), PA4 (WS), PC7 (MCK)
 *   RESET: PD4
 *
 * PLLI2S: N=88, R=4 → I2S_CLK ≈ 22 MHz → fs=8kHz з MCLK
 * DMA:    SPI3_TX Circular (для безперервного MCLK)
 *
 * LED:
 *   LD4 Green  — PD12
 *   LD3 Orange — PD13
 *   LD5 Red    — PD14
 *   LD6 Blue   — PD15
 *
 * Мелодія: "Twinkle Twinkle Little Star" × 3
 * Генератор: CS43L22 Beep Generator (регістри 0x1C–0x1E)
 * =============================================================
 */

#include "main.h"

/* Дескриптори периферії */
I2C_HandleTypeDef hi2c1;
I2S_HandleTypeDef hi2s3;
DMA_HandleTypeDef hdma_spi3_tx;

/* USER CODE BEGIN PV */

/* CS43L22 I2C адреса (7-bit адреса 0x4A зсунута вліво → 0x94) */
#define CS43L22_ADDR   0x94

/* Затримка між нотами (мс) — одна доля */
#define BEAT  280

/* Коди частот CS43L22 Beep Generator (BEEP_FREQ[3:0] → reg 0x1C bits 7:4) */
#define NOTE_C5  0x1   /* 521 Hz  — До 5-ї октави  */
#define NOTE_D5  0x2   /* 585 Hz  — Ре 5-ї октави  */
#define NOTE_E5  0x3   /* 666 Hz  — Мі 5-ї октави  */
#define NOTE_F5  0x4   /* 705 Hz  — Фа 5-ї октави  */
#define NOTE_G5  0x5   /* 774 Hz  — Соль 5-ї октави */
#define NOTE_A5  0x6   /* 888 Hz  — Ля 5-ї октави  */
#define NOTE_B5  0x7   /* 1000 Hz — Сі 5-ї октави  */

/* Піни LED у порядку PD12 → PD13 → PD14 → PD15 */
static const uint16_t LED_PINS[4] = {
    GPIO_PIN_12,  /* LD4 Green  */
    GPIO_PIN_13,  /* LD3 Orange */
    GPIO_PIN_14,  /* LD5 Red    */
    GPIO_PIN_15   /* LD6 Blue   */
};

/* -------------------------------------------------------
 * Мелодія: "Twinkle Twinkle Little Star" (До мажор, 5 октава)
 * Довжина: 42 ноти (6 фраз × 7 нот)
 * ------------------------------------------------------- */
#define MELODY_LEN  42

static const uint8_t melody[MELODY_LEN] = {
    /* Twinkle twinkle little star */
    NOTE_C5, NOTE_C5, NOTE_G5, NOTE_G5, NOTE_A5, NOTE_A5, NOTE_G5,
    /* How I wonder what you are */
    NOTE_F5, NOTE_F5, NOTE_E5, NOTE_E5, NOTE_D5, NOTE_D5, NOTE_C5,
    /* Up above the world so high */
    NOTE_G5, NOTE_G5, NOTE_F5, NOTE_F5, NOTE_E5, NOTE_E5, NOTE_D5,
    /* Like a diamond in the sky */
    NOTE_G5, NOTE_G5, NOTE_F5, NOTE_F5, NOTE_E5, NOTE_E5, NOTE_D5,
    /* Twinkle twinkle little star */
    NOTE_C5, NOTE_C5, NOTE_G5, NOTE_G5, NOTE_A5, NOTE_A5, NOTE_G5,
    /* How I wonder what you are */
    NOTE_F5, NOTE_F5, NOTE_E5, NOTE_E5, NOTE_D5, NOTE_D5, NOTE_C5,
};

/* Тривалості нот (мс): 1 доля = BEAT, 2 долі = 2*BEAT */
static const uint32_t durations[MELODY_LEN] = {
    BEAT, BEAT, BEAT, BEAT, BEAT, BEAT, 2*BEAT,
    BEAT, BEAT, BEAT, BEAT, BEAT, BEAT, 2*BEAT,
    BEAT, BEAT, BEAT, BEAT, BEAT, BEAT, 2*BEAT,
    BEAT, BEAT, BEAT, BEAT, BEAT, BEAT, 2*BEAT,
    BEAT, BEAT, BEAT, BEAT, BEAT, BEAT, 2*BEAT,
    BEAT, BEAT, BEAT, BEAT, BEAT, BEAT, 2*BEAT,
};

/* USER CODE END PV */

/* Буфер тиші для DMA (нулі = тиша, але MCLK продовжує тактуватись) */
static uint16_t i2s_buf[256] = {0};

/* Прототипи функцій */
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_DMA_Init(void);
static void MX_I2C1_Init(void);
static void MX_I2S3_Init(void);
static void CS43L22_WriteReg(uint8_t reg, uint8_t value);
static void CS43L22_Init(void);
static void CS43L22_PlayNote(uint8_t freq_code, uint32_t duration_ms);

int main(void)
{
    /* Ініціалізація HAL */
    HAL_Init();

    /* Налаштування тактування (включно з PLLI2S N=88, R=4) */
    SystemClock_Config();

    /* Ініціалізація периферії */
    MX_GPIO_Init();
    MX_DMA_Init();
    MX_I2C1_Init();
    MX_I2S3_Init();

    /* USER CODE BEGIN 2 */

    /* Запуск DMA у Circular режимі — забезпечує безперервний MCLK для CS43L22
     * Без цього CS43L22 не отримає тактування і Beep Generator не працюватиме */
    HAL_I2S_Transmit_DMA(&hi2s3, i2s_buf, 256);
    HAL_Delay(100);

    /* Ініціалізація CS43L22 через I2C */
    CS43L22_Init();
    HAL_Delay(100);

    /* Відтворення мелодії 3 рази з миганням LED */
    for (int repeat = 0; repeat < 3; repeat++) {
        for (int n = 0; n < MELODY_LEN; n++) {
            CS43L22_PlayNote(melody[n], durations[n]);
        }
        HAL_Delay(500); /* пауза між повтореннями */
    }

    /* Вимкнути всі LED після завершення мелодії */
    for (int i = 0; i < 4; i++)
        HAL_GPIO_WritePin(GPIOD, LED_PINS[i], GPIO_PIN_RESET);

    /* USER CODE END 2 */

    /* Нескінченний цикл */
    while (1) {}
}

/**
  * @brief  Запис регістру CS43L22 через I2C1
  * @param  reg   — адреса регістру
  * @param  value — значення для запису
  */
static void CS43L22_WriteReg(uint8_t reg, uint8_t value)
{
    HAL_I2C_Mem_Write(&hi2c1, CS43L22_ADDR, reg,
                      I2C_MEMADD_SIZE_8BIT, &value, 1, HAL_MAX_DELAY);
}

/**
  * @brief  Ініціалізація CS43L22 з обов'язковою "магічною" послідовністю
  *         (CS43L22 datasheet, розділ 4.9 — без неї чіп не запускається)
  */
static void CS43L22_Init(void)
{
    /* Апаратний скид через пін PD4 */
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_4, GPIO_PIN_RESET);
    HAL_Delay(10);
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_4, GPIO_PIN_SET);
    HAL_Delay(10);

    CS43L22_WriteReg(0x02, 0x01); /* Power down (конфігурація перед увімкненням) */
    CS43L22_WriteReg(0x04, 0xAF); /* HP-A та HP-B увімкнено                      */
    CS43L22_WriteReg(0x05, 0x81); /* Автоматичне визначення тактування            */
    CS43L22_WriteReg(0x06, 0x04); /* I2S 16-bit Slave mode                        */
    CS43L22_WriteReg(0x0A, 0x00); /* PCM вимкнено                                */
    CS43L22_WriteReg(0x27, 0x00); /* Limiter вимкнено                            */
    CS43L22_WriteReg(0x22, 0x00); /* HP-A гучність 0 dB                          */
    CS43L22_WriteReg(0x23, 0x00); /* HP-B гучність 0 dB                          */
    CS43L22_WriteReg(0x20, 0x00); /* Master-A 0 dB                               */
    CS43L22_WriteReg(0x21, 0x00); /* Master-B 0 dB                               */

    /* Обов'язкова "магічна" послідовність (CS43L22 datasheet) */
    CS43L22_WriteReg(0x00, 0x99);
    CS43L22_WriteReg(0x47, 0x80);
    CS43L22_WriteReg(0x32, 0xBB);
    CS43L22_WriteReg(0x32, 0x3B);
    CS43L22_WriteReg(0x00, 0x00);

    CS43L22_WriteReg(0x1D, 0xE0); /* Beep гучність: максимальна (bits 7:5 = 111)  */
    CS43L22_WriteReg(0x02, 0x9E); /* Power up                                     */
}

/**
  * @brief  Відтворити одну ноту через CS43L22 Beep Generator
  *         з одночасним миганням LED
  * @param  freq_code   — код частоти BEEP_FREQ[3:0] (0x0..0xF)
  * @param  duration_ms — тривалість ноти в мілісекундах
  */
static void CS43L22_PlayNote(uint8_t freq_code, uint32_t duration_ms)
{
    static uint8_t led_idx = 0;  /* індекс поточного LED (0..3, циклічно) */

    /* Увімкнути поточний LED */
    HAL_GPIO_WritePin(GPIOD, LED_PINS[led_idx], GPIO_PIN_SET);

    /* Reg 0x1C: BEEP_FREQ[3:0] у bits 7:4, BEEP_ON_TIME = 0xF (max) */
    CS43L22_WriteReg(0x1C, (freq_code << 4) | 0x0F);
    /* Reg 0x1E: BEEP_EN (bit7=1) + Multiple Beep mode (bit6=1) */
    CS43L22_WriteReg(0x1E, 0xC0);

    HAL_Delay(duration_ms);

    /* Вимкнути Beep Generator */
    CS43L22_WriteReg(0x1E, 0x00);

    /* Вимкнути поточний LED */
    HAL_GPIO_WritePin(GPIOD, LED_PINS[led_idx], GPIO_PIN_RESET);

    /* Перейти до наступного LED */
    led_idx = (led_idx + 1) % 4;

    HAL_Delay(30); /* коротка пауза між нотами */
}

/**
  * @brief  Налаштування системного тактування
  *         SYSCLK = HSI 16 MHz (без PLL)
  *         PLLI2S: N=88, R=4 → VCO = 176 MHz → I2S_CLK = 44 MHz / 2 = 22 MHz
  */
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

    /* Використовуємо внутрішній RC-генератор HSI (16 MHz) */
    RCC_OscInitStruct.OscillatorType      = RCC_OSCILLATORTYPE_HSI;
    RCC_OscInitStruct.HSIState            = RCC_HSI_ON;
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    RCC_OscInitStruct.PLL.PLLState        = RCC_PLL_NONE;
    HAL_RCC_OscConfig(&RCC_OscInitStruct);

    RCC_ClkInitStruct.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                     | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_HSI;
    RCC_ClkInitStruct.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
    HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0);

    /* USER CODE BEGIN SysInit */
    /* Налаштування PLLI2S для тактування I2S3 (обов'язково!) */
    RCC_PeriphCLKInitTypeDef PeriphClkInitStruct = {0};
    PeriphClkInitStruct.PeriphClockSelection = RCC_PERIPHCLK_I2S;
    PeriphClkInitStruct.PLLI2S.PLLI2SN       = 88;  /* VCO = 16/8 * 88 = 176 MHz */
    PeriphClkInitStruct.PLLI2S.PLLI2SR       = 4;   /* I2S_CLK = 176/4 = 44 MHz  */
    HAL_RCCEx_PeriphCLKConfig(&PeriphClkInitStruct);
    /* USER CODE END SysInit */
}

/**
  * @brief  Ініціалізація GPIO
  *         PD4       — CS43L22 RESET (Output PP)
  *         PD12-PD15 — LED (Output PP)
  *         PB6       — I2C1_SCL (AF4, Open-Drain)
  *         PB9       — I2C1_SDA (AF4, Open-Drain)
  *         PA4       — I2S3_WS  (AF6, Push-Pull)
  *         PC7       — I2S3_MCK (AF6, Push-Pull)
  *         PC10      — I2S3_CK  (AF6, Push-Pull)
  *         PC12      — I2S3_SD  (AF6, Push-Pull)
  */
static void MX_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();

    /* Початковий стан: PD4 (RESET) та всі LED — LOW */
    HAL_GPIO_WritePin(GPIOD,
        GPIO_PIN_4 | GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15,
        GPIO_PIN_RESET);

    /* PD4 (RESET CS43L22), PD12-PD15 (LED) */
    GPIO_InitStruct.Pin   = GPIO_PIN_4 | GPIO_PIN_12 | GPIO_PIN_13
                          | GPIO_PIN_14 | GPIO_PIN_15;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull  = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

    /* PB6 (SCL), PB9 (SDA) — I2C1, Alternate Function 4, Open-Drain */
    GPIO_InitStruct.Pin       = GPIO_PIN_6 | GPIO_PIN_9;
    GPIO_InitStruct.Mode      = GPIO_MODE_AF_OD;
    GPIO_InitStruct.Pull      = GPIO_NOPULL;
    GPIO_InitStruct.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    /* PA4 (I2S3_WS) — Alternate Function 6 */
    GPIO_InitStruct.Pin       = GPIO_PIN_4;
    GPIO_InitStruct.Mode      = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull      = GPIO_NOPULL;
    GPIO_InitStruct.Speed     = GPIO_SPEED_FREQ_LOW;
    GPIO_InitStruct.Alternate = GPIO_AF6_SPI3;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* PC7 (MCK), PC10 (CK), PC12 (SD) — Alternate Function 6 */
    GPIO_InitStruct.Pin       = GPIO_PIN_7 | GPIO_PIN_10 | GPIO_PIN_12;
    GPIO_InitStruct.Mode      = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull      = GPIO_NOPULL;
    GPIO_InitStruct.Speed     = GPIO_SPEED_FREQ_LOW;
    GPIO_InitStruct.Alternate = GPIO_AF6_SPI3;
    HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);
}

/**
  * @brief  Ініціалізація DMA
  *         DMA1 Stream5 Channel0 → SPI3_TX (I2S3)
  *         Circular режим — потік не зупиняється → MCLK безперервний
  */
static void MX_DMA_Init(void)
{
    __HAL_RCC_DMA1_CLK_ENABLE();

    hdma_spi3_tx.Instance                 = DMA1_Stream5;
    hdma_spi3_tx.Init.Channel             = DMA_CHANNEL_0;
    hdma_spi3_tx.Init.Direction           = DMA_MEMORY_TO_PERIPH;
    hdma_spi3_tx.Init.PeriphInc           = DMA_PINC_DISABLE;
    hdma_spi3_tx.Init.MemInc              = DMA_MINC_ENABLE;
    hdma_spi3_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    hdma_spi3_tx.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD;
    hdma_spi3_tx.Init.Mode                = DMA_CIRCULAR;  /* КРИТИЧНО: Circular */
    hdma_spi3_tx.Init.Priority            = DMA_PRIORITY_LOW;
    hdma_spi3_tx.Init.FIFOMode            = DMA_FIFOMODE_DISABLE;
    HAL_DMA_Init(&hdma_spi3_tx);

    /* Зв'язати DMA дескриптор з I2S3 */
    __HAL_LINKDMA(&hi2s3, hdmatx, hdma_spi3_tx);
}

/**
  * @brief  Ініціалізація I2C1
  *         Standard Mode 100 kHz, 7-bit адресація
  */
static void MX_I2C1_Init(void)
{
    __HAL_RCC_I2C1_CLK_ENABLE();

    hi2c1.Instance             = I2C1;
    hi2c1.Init.ClockSpeed      = 100000;           /* 100 kHz */
    hi2c1.Init.DutyCycle       = I2C_DUTYCYCLE_2;
    hi2c1.Init.OwnAddress1     = 0;
    hi2c1.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE;
    HAL_I2C_Init(&hi2c1);
}

/**
  * @brief  Ініціалізація I2S3
  *         Half-Duplex Master TX, Philips standard, 16-bit, 8 kHz, з MCLK
  *         Тактування від PLLI2S (налаштований у SystemClock_Config)
  */
static void MX_I2S3_Init(void)
{
    __HAL_RCC_SPI3_CLK_ENABLE();

    hi2s3.Instance              = SPI3;
    hi2s3.Init.Mode             = I2S_MODE_MASTER_TX;
    hi2s3.Init.Standard         = I2S_STANDARD_PHILIPS;
    hi2s3.Init.DataFormat       = I2S_DATAFORMAT_16B;
    hi2s3.Init.MCLKOutput       = I2S_MCLKOUTPUT_ENABLE;  /* MCLK на PC7 */
    hi2s3.Init.AudioFreq        = I2S_AUDIOFREQ_8K;       /* 8 kHz */
    hi2s3.Init.CPOL             = I2S_CPOL_LOW;
    hi2s3.Init.ClockSource      = I2S_CLOCK_PLL;          /* від PLLI2S */
    hi2s3.Init.FullDuplexMode   = I2S_FULLDUPLEXMODE_DISABLE;
    HAL_I2S_Init(&hi2s3);
}
