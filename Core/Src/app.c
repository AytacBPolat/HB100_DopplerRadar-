/**
 * app.c - HB100 Doppler radar hiz olcer (Nucleo-F072RB)
 *
 * Akis: HB100 -> LM358 yukselteç modulu -> PA0 (ADC) -> frekans olcumu -> hiz -> 1602A LCD
 * main.c bu dosyadan yalnizca App_Init() ve App_Loop() cagirir.
 */
#include "app.h"
#include "main.h"
#include <stdio.h>

extern ADC_HandleTypeDef hadc;
extern TIM_HandleTypeDef htim6;

#define SAMPLE_US    100          /* 10 kHz ornekleme */
#define N_SAMPLES    5000         /* 0,5 s olcum penceresi */
#define MIN_CROSSING 4            /* gecerli olcum icin en az periyot sayisi */
#define HB100_HZ_PER_KMH_X100 1949  /* 19,49 Hz per km/h, x100 */

/* LM358 modulu icin otomatik esik:
 * esik = onceki pencerenin tepeden tepeye genliginin 1/4'u, bu iki sinirin icinde */
#define HYST_MIN     15           /* ~12 mV: bunun altinda gurultu */
#define HYST_MAX     400          /* ~320 mV */
/* Pencerede tepeden tepeye genlik bundan kucukse "hareket yok" sayilir */
#define NOISE_P2P    40           /* ~32 mV */

/* ---------- LCD (paralel, 4 bit) ----------
 * RS=PB4(D5)  E=PB5(D4)  D4=PB10(D6)  D5=PA8(D7)  D6=PA9(D8)  D7=PC7(D9)
 * RW pini GND'ye baglanir. */
typedef struct { GPIO_TypeDef *port; uint16_t pin; } LcdPin;

static const LcdPin LCD_RS = { GPIOB, GPIO_PIN_4 };
static const LcdPin LCD_E  = { GPIOB, GPIO_PIN_5 };
static const LcdPin LCD_D[4] = {
    { GPIOB, GPIO_PIN_10 },  /* D4 */
    { GPIOA, GPIO_PIN_8  },  /* D5 */
    { GPIOA, GPIO_PIN_9  },  /* D6 */
    { GPIOC, GPIO_PIN_7  },  /* D7 */
};

static void pin_write(LcdPin p, uint8_t v)
{
    HAL_GPIO_WritePin(p.port, p.pin, v ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/* TIM6 1 MHz sayar (App_Init'te baslatilir) */
static void delay_us(uint16_t us)
{
    uint16_t t = __HAL_TIM_GET_COUNTER(&htim6);
    while ((uint16_t)(__HAL_TIM_GET_COUNTER(&htim6) - t) < us) { }
}

static void lcd_gpio_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    GPIO_InitTypeDef g = {0};
    g.Mode  = GPIO_MODE_OUTPUT_PP;
    g.Pull  = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;

    const LcdPin all[6] = { LCD_RS, LCD_E, LCD_D[0], LCD_D[1], LCD_D[2], LCD_D[3] };
    for (int i = 0; i < 6; i++) {
        g.Pin = all[i].pin;
        HAL_GPIO_Init(all[i].port, &g);
        pin_write(all[i], 0);
    }
}

static void lcd_write4(uint8_t n)
{
    for (int i = 0; i < 4; i++)
        pin_write(LCD_D[i], (n >> i) & 1);
    pin_write(LCD_E, 1);
    delay_us(2);
    pin_write(LCD_E, 0);
    delay_us(2);
}

static void lcd_byte(uint8_t b, uint8_t rs)
{
    pin_write(LCD_RS, rs);
    lcd_write4(b >> 4);
    lcd_write4(b & 0x0F);
    delay_us(50);
}

static void lcd_init(void)
{
    lcd_gpio_init();
    HAL_Delay(50);
    pin_write(LCD_RS, 0);
    lcd_write4(0x3); HAL_Delay(5);
    lcd_write4(0x3); delay_us(150);
    lcd_write4(0x3); delay_us(150);
    lcd_write4(0x2); delay_us(150);   /* 4 bit mod */
    lcd_byte(0x28, 0);                /* 4 bit, 2 satir, 5x8 */
    lcd_byte(0x0C, 0);                /* ekran acik, imlec kapali */
    lcd_byte(0x06, 0);                /* yazdikca saga ilerle */
    lcd_byte(0x01, 0); HAL_Delay(2);  /* temizle */
}

static void lcd_line(uint8_t row, const char *s)
{
    lcd_byte(row ? 0xC0 : 0x80, 0);
    for (int i = 0; i < 16; i++)
        lcd_byte(*s ? *s++ : ' ', 1);
}

/* ---------- Olcum ---------- */
static uint16_t adc_read(void)
{
    HAL_ADC_Start(&hadc);
    HAL_ADC_PollForConversion(&hadc, 2);
    return (uint16_t)HAL_ADC_GetValue(&hadc);
}

/* Doppler frekansini Hz x 100 olarak dondurur, hareket/sinyal yoksa 0 */
static uint32_t measure_frequency(void)
{
    static int32_t  mid = 2048;       /* sinyalin ortalamasi (onceki pencere) */
    static uint16_t thr = HYST_MIN;   /* esik (onceki pencereden) */

    uint32_t sum = 0, count = 0, first = 0, last = 0;
    uint16_t vmin = 4095, vmax = 0;
    uint8_t  high = 1;   /* ilk gecis icin once alt esik gorulmeli */
    uint16_t t = __HAL_TIM_GET_COUNTER(&htim6);

    for (uint32_t i = 0; i < N_SAMPLES; i++) {
        while ((uint16_t)(__HAL_TIM_GET_COUNTER(&htim6) - t) < SAMPLE_US) { }
        t += SAMPLE_US;

        uint16_t v = adc_read();
        sum += v;
        if (v < vmin) vmin = v;
        if (v > vmax) vmax = v;

        if (!high && v > mid + thr) {
            high = 1;
            if (count == 0) first = i;
            last = i;
            count++;
        } else if (high && v < mid - thr) {
            high = 0;
        }
    }

    /* sonraki pencere icin ortalama ve esigi guncelle */
    uint16_t p2p = vmax - vmin;
    mid = sum / N_SAMPLES;
    thr = p2p / 4;
    if (thr < HYST_MIN) thr = HYST_MIN;
    if (thr > HYST_MAX) thr = HYST_MAX;

    if (p2p < NOISE_P2P || count < MIN_CROSSING) return 0;
    return (count - 1) * (1000000UL / SAMPLE_US * 100UL) / (last - first);
}

void App_Init(void)
{
    HAL_ADCEx_Calibration_Start(&hadc);
    HAL_TIM_Base_Start(&htim6);   /* 1 MHz sayac: ornekleme ve LCD gecikmeleri */
    lcd_init();
}

void App_Loop(void)
{
    char line[24];

    uint32_t f = measure_frequency();     /* Hz x 100 */
    uint32_t v = f * 10 / HB100_HZ_PER_KMH_X100;   /* km/h x 10 */

    snprintf(line, sizeof line, "Hiz: %lu.%lu km/h",
             (unsigned long)(v / 10), (unsigned long)(v % 10));
    lcd_line(0, line);

    snprintf(line, sizeof line, "Frekans: %lu Hz",
             (unsigned long)(f / 100));
    lcd_line(1, line);
}