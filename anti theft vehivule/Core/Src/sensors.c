/* sensors.c : capteurs de la carte VEHICULE.
 *
 *   MQ-2   (fumee/gaz, analogique) : PC0 / ADC1_IN1     -> valeur brute 0..4095 + seuil
 *   KY-026 (flamme, DO)            : PC1                -> scrute + memorise
 *   SW-420 (vibration, DO)         : PC2 / EXTI2        -> impulsions courtes : interruption
 *   HC-SR501 (PIR, OUT)            : PC3                -> scrute + memorise
 *   DHT11  (temp./humidite, 1 fil) : PC4 open-drain     -> lecture toutes les SENS_DHT_PERIOD_MS
 *
 * Les broches, niveaux actifs et seuils sont dans app_config.h. Ce module configure lui-meme
 * ses GPIO et l'ADC : rien a ajouter dans CubeMX (ne PAS y activer PC0..PC4 / EXTI2 en plus).
 * Si FEATURE_SENSORS = 0, des remplacants vides sont compiles.
 */
#include "main.h"
#include "app_config.h"
#include "sensors.h"
#include <stdio.h>
#include <string.h>

#if FEATURE_SENSORS

_Static_assert(SENS_SHOCK_PIN == GPIO_PIN_2, "SW-420 : EXTI2_IRQHandler suppose la broche 2 (sinon adapter le handler)");

#define MQ2_WARMUP_MS      60000U   /* le MQ-2 chauffe : pas d'evenement fumee avant 1 min */
#define PIR_WARMUP_MS      30000U   /* le HC-SR501 se stabilise en ~30 s */
#define SMOKE_HYST         100U     /* hysteresis du seuil fumee */
#define ADC_PERIOD_MS      500U
#define DHT_START_LOW_MS   20U      /* impulsion de depart >= 18 ms */
#define DHT_MAX_AGE_MS     10000U

static ADC_HandleTypeDef s_adc;
static bool     s_adc_ok;
static sensors_data_t s_d;
static uint8_t  s_events;
static uint32_t s_last_evt[4];
static uint32_t s_t_adc, s_t_dht, s_t_dht_ok, s_t_boot;
static bool     s_dht_started;
static volatile bool s_shock_irq;
static bool     s_prev_flame, s_prev_pir;
static uint32_t s_dht_fail;

/* ---------- temporisation en microsecondes (compteur de cycles DWT) ---------- */
static void dwt_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;
}
static inline uint32_t cyc_per_us(void) { return SystemCoreClock / 1000000U; }

/* attend que la ligne DHT passe au niveau 'level' ; rend la duree en us ou -1 si delai depasse */
static int32_t dht_wait(GPIO_PinState level, uint32_t timeout_us)
{
    uint32_t t0 = DWT->CYCCNT, lim = timeout_us * cyc_per_us();
    while (HAL_GPIO_ReadPin(SENS_DHT_PORT, SENS_DHT_PIN) != level) {
        if (DWT->CYCCNT - t0 > lim) return -1;
    }
    return (int32_t)((DWT->CYCCNT - t0) / cyc_per_us());
}

/* lecture des 40 bits apres l'impulsion de depart. ~5 ms. */
static bool dht_read_bits(uint8_t b[5])
{
    bool ok = false;
    memset(b, 0, 5);
    HAL_NVIC_DisableIRQ(EXTI9_5_IRQn);              /* pas de lecture BLE (SPI) au milieu des bits */
    HAL_GPIO_WritePin(SENS_DHT_PORT, SENS_DHT_PIN, GPIO_PIN_SET);   /* relache la ligne */
    if (dht_wait(GPIO_PIN_SET,    60) < 0) goto out;               /* remontee par la resistance */
    if (dht_wait(GPIO_PIN_RESET, 100) < 0) goto out;               /* reponse : bas 80 us */
    if (dht_wait(GPIO_PIN_SET,   120) < 0) goto out;               /*           haut 80 us */
    if (dht_wait(GPIO_PIN_RESET, 120) < 0) goto out;
    for (int i = 0; i < 40; i++) {
        if (dht_wait(GPIO_PIN_SET, 80) < 0) goto out;              /* bas ~50 us */
        int32_t h = dht_wait(GPIO_PIN_RESET, 100);                 /* haut 26-28 us = 0, 70 us = 1 */
        if (h < 0) goto out;
        b[i / 8] = (uint8_t)((b[i / 8] << 1) | (h > 45 ? 1U : 0U));
    }
    ok = (uint8_t)(b[0] + b[1] + b[2] + b[3]) == b[4];
out:
    HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);
    return ok;
}

/* ---------- ADC (MQ-2) ---------- */
static void adc_init(void)
{
    RCC_PeriphCLKInitTypeDef pc = {0};
    GPIO_InitTypeDef g = {0};
    ADC_ChannelConfTypeDef ch = {0};

    pc.PeriphClockSelection = RCC_PERIPHCLK_ADC;
    pc.AdcClockSelection    = RCC_ADCCLKSOURCE_SYSCLK;
    if (HAL_RCCEx_PeriphCLKConfig(&pc) != HAL_OK) return;
    __HAL_RCC_ADC_CLK_ENABLE();

    g.Pin  = SENS_MQ2_PIN;
    g.Mode = GPIO_MODE_ANALOG_ADC_CONTROL;
    g.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(SENS_MQ2_PORT, &g);

    s_adc.Instance                   = ADC1;
    s_adc.Init.ClockPrescaler        = ADC_CLOCK_ASYNC_DIV4;      /* 80 / 4 = 20 MHz */
    s_adc.Init.Resolution            = ADC_RESOLUTION_12B;
    s_adc.Init.DataAlign             = ADC_DATAALIGN_RIGHT;
    s_adc.Init.ScanConvMode          = ADC_SCAN_DISABLE;
    s_adc.Init.EOCSelection          = ADC_EOC_SINGLE_CONV;
    s_adc.Init.LowPowerAutoWait      = DISABLE;
    s_adc.Init.ContinuousConvMode    = DISABLE;
    s_adc.Init.NbrOfConversion       = 1;
    s_adc.Init.DiscontinuousConvMode = DISABLE;
    s_adc.Init.ExternalTrigConv      = ADC_SOFTWARE_START;
    s_adc.Init.ExternalTrigConvEdge  = ADC_EXTERNALTRIGCONVEDGE_NONE;
    s_adc.Init.DMAContinuousRequests = DISABLE;
    s_adc.Init.Overrun               = ADC_OVR_DATA_OVERWRITTEN;
    s_adc.Init.OversamplingMode      = DISABLE;
    if (HAL_ADC_Init(&s_adc) != HAL_OK) return;

    ch.Channel      = SENS_MQ2_ADC_CH;
    ch.Rank         = ADC_REGULAR_RANK_1;
    ch.SamplingTime = ADC_SAMPLETIME_247CYCLES_5;
    ch.SingleDiff   = ADC_SINGLE_ENDED;
    ch.OffsetNumber = ADC_OFFSET_NONE;
    ch.Offset       = 0;
    if (HAL_ADC_ConfigChannel(&s_adc, &ch) != HAL_OK) return;
    (void)HAL_ADCEx_Calibration_Start(&s_adc, ADC_SINGLE_ENDED);
    s_adc_ok = true;
}

static bool adc_read(uint16_t *out)
{
    uint32_t sum = 0;
    if (!s_adc_ok) return false;
    for (int i = 0; i < 8; i++) {
        if (HAL_ADC_Start(&s_adc) != HAL_OK) return false;
        if (HAL_ADC_PollForConversion(&s_adc, 5) != HAL_OK) { HAL_ADC_Stop(&s_adc); return false; }
        sum += HAL_ADC_GetValue(&s_adc);
        HAL_ADC_Stop(&s_adc);
    }
    *out = (uint16_t)(sum / 8U);
    return true;
}

/* ---------- SW-420 : interruption EXTI2 ---------- */
void EXTI2_IRQHandler(void)
{
    if (__HAL_GPIO_EXTI_GET_IT(SENS_SHOCK_PIN) != 0U) {
        __HAL_GPIO_EXTI_CLEAR_IT(SENS_SHOCK_PIN);
        s_shock_irq = true;
    }
}

static bool din(GPIO_TypeDef *port, uint16_t pin, int active)
{
    return (HAL_GPIO_ReadPin(port, pin) == GPIO_PIN_SET) == (active != 0);
}

static void raise(uint8_t bit, int idx, uint32_t now)
{
    if (now - s_last_evt[idx] >= SENS_EVENT_HOLDOFF_MS || s_last_evt[idx] == 0U) {
        s_last_evt[idx] = now ? now : 1U;
        s_events |= bit;
    }
}

void sensors_init(void)
{
    GPIO_InitTypeDef g = {0};
    __HAL_RCC_GPIOC_CLK_ENABLE();
    dwt_init();

    /* entrees numeriques : la sortie des modules est poussee (LM393 + resistance de tirage) */
    g.Mode = GPIO_MODE_INPUT; g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_LOW;
    g.Pin = SENS_FLAME_PIN; HAL_GPIO_Init(SENS_FLAME_PORT, &g);
    g.Pin = SENS_PIR_PIN;   HAL_GPIO_Init(SENS_PIR_PORT, &g);

    /* SW-420 : interruption sur le front qui signale une vibration */
    g.Pin  = SENS_SHOCK_PIN;
    g.Mode = SENS_SHOCK_ACTIVE ? GPIO_MODE_IT_RISING : GPIO_MODE_IT_FALLING;
    HAL_GPIO_Init(SENS_SHOCK_PORT, &g);
    HAL_NVIC_SetPriority(EXTI2_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(EXTI2_IRQn);

    /* DHT11 : sortie open-drain + tirage interne (ajouter 4,7-10 kOhm externe vers 3V3) */
    HAL_GPIO_WritePin(SENS_DHT_PORT, SENS_DHT_PIN, GPIO_PIN_SET);
    g.Pin = SENS_DHT_PIN; g.Mode = GPIO_MODE_OUTPUT_OD; g.Pull = GPIO_PULLUP; g.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(SENS_DHT_PORT, &g);

    adc_init();
    s_t_boot = HAL_GetTick();
    s_t_dht  = s_t_boot;               /* 1re lecture DHT apres SENS_DHT_PERIOD_MS (mise sous tension) */
    printf("[SENS] init : ADC %s, MQ-2 PC0, flamme PC1, choc PC2 (EXTI2), PIR PC3, DHT11 PC4\r\n",
           s_adc_ok ? "OK" : "ERREUR");
}

void sensors_process(void)
{
    uint32_t now = HAL_GetTick();
    uint32_t up  = now - s_t_boot;

    /* --- entrees numeriques --- */
    bool flame = din(SENS_FLAME_PORT, SENS_FLAME_PIN, SENS_FLAME_ACTIVE);
    bool pir   = (up >= PIR_WARMUP_MS) && din(SENS_PIR_PORT, SENS_PIR_PIN, SENS_PIR_ACTIVE);
    s_d.flame = flame;
    if (flame && !s_prev_flame) raise(SENS_EVT_FLAME, 0, now);
    s_prev_flame = flame;
    if (pir) s_d.pir = true;                                   /* memorise jusqu'a la publication */
    if (pir && !s_prev_pir) raise(SENS_EVT_PIR, 3, now);
    s_prev_pir = pir;
    if (s_shock_irq) {
        s_shock_irq = false;
        s_d.shock = true;
        raise(SENS_EVT_SHOCK, 2, now);
    }

    /* --- MQ-2 --- */
    if (now - s_t_adc >= ADC_PERIOD_MS) {
        uint16_t v;
        s_t_adc = now;
        if (adc_read(&v)) {
            bool was = s_d.smoke;
            s_d.smoke_raw = v;
            if (up >= MQ2_WARMUP_MS) {
                if (!was && v >= SENS_SMOKE_THRESHOLD) { s_d.smoke = true; raise(SENS_EVT_SMOKE, 1, now); }
                else if (was && v + SMOKE_HYST < SENS_SMOKE_THRESHOLD) s_d.smoke = false;
            }
        }
    }

    /* --- DHT11 : impulsion de depart (non bloquante) puis lecture --- */
    if (!s_dht_started && now - s_t_dht >= SENS_DHT_PERIOD_MS) {
        HAL_GPIO_WritePin(SENS_DHT_PORT, SENS_DHT_PIN, GPIO_PIN_RESET);
        s_dht_started = true;
        s_t_dht = now;
    } else if (s_dht_started && now - s_t_dht >= DHT_START_LOW_MS) {
        uint8_t b[5];
        s_dht_started = false;
        s_t_dht = now;
        if (dht_read_bits(b) && b[2] <= 60U && b[0] <= 100U) {
            s_d.hum_pct = b[0];
            s_d.temp_c  = (int8_t)b[2];
            s_t_dht_ok  = now;
            s_dht_fail  = 0;
        } else if (++s_dht_fail == 3U) {
            printf("[SENS] DHT11 ne repond pas (cablage PC4, resistance de tirage, 3V3 ?)\r\n");
        }
    }
    s_d.dht_ok = (s_t_dht_ok != 0U) && (now - s_t_dht_ok < DHT_MAX_AGE_MS);
}

void sensors_get(sensors_data_t *out) { *out = s_d; }

void sensors_clear_latched(void)
{
    s_d.shock = false;
    s_d.pir   = false;
}

uint8_t sensors_take_events(void)
{
    uint8_t e = s_events;
    s_events = 0;
    return e;
}

bool sensors_format_json(char *out, size_t n, const sensors_data_t *d)
{
    int r;
    if (d->dht_ok)
        r = snprintf(out, n, "{\"temp\":%d,\"hum\":%u,\"smoke\":%u,\"smoke_alarm\":%d,\"flame\":%d,\"shock\":%d,\"pir\":%d}",
                     (int)d->temp_c, (unsigned)d->hum_pct, (unsigned)d->smoke_raw, (int)d->smoke,
                     (int)d->flame, (int)d->shock, (int)d->pir);
    else
        r = snprintf(out, n, "{\"temp\":null,\"hum\":null,\"smoke\":%u,\"smoke_alarm\":%d,\"flame\":%d,\"shock\":%d,\"pir\":%d}",
                     (unsigned)d->smoke_raw, (int)d->smoke, (int)d->flame, (int)d->shock, (int)d->pir);
    return r > 0 && (size_t)r < n;
}

#else  /* FEATURE_SENSORS = 0 */
void     sensors_init(void)    { printf("[SENS] capteurs desactives (FEATURE_SENSORS = 0)\r\n"); }
void     sensors_process(void) {}
void     sensors_get(sensors_data_t *out) { memset(out, 0, sizeof *out); }
void     sensors_clear_latched(void) {}
uint8_t  sensors_take_events(void) { return 0; }
bool     sensors_format_json(char *out, size_t n, const sensors_data_t *d) { (void)out; (void)n; (void)d; return false; }
#endif
