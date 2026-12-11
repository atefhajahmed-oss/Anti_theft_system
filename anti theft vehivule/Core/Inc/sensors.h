#ifndef SENSORS_H
#define SENSORS_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef struct {
    bool     dht_ok;        /* derniere lecture DHT11 valide (checksum OK, recente) */
    int8_t   temp_c;        /* temperature (deg C) */
    uint8_t  hum_pct;       /* humidite relative (%) */
    uint16_t smoke_raw;     /* MQ-2 : valeur ADC brute 0..4095 */
    bool     smoke;         /* smoke_raw >= SENS_SMOKE_THRESHOLD */
    bool     flame;         /* KY-026 actif */
    bool     shock;         /* SW-420 actif (memorise depuis la derniere publication) */
    bool     pir;           /* HC-SR501 actif (memorise depuis la derniere publication) */
} sensors_data_t;

/* bits d'evenements (fronts de detection) */
#define SENS_EVT_FLAME  0x01U
#define SENS_EVT_SMOKE  0x02U
#define SENS_EVT_SHOCK  0x04U
#define SENS_EVT_PIR    0x08U

void     sensors_init(void);
void     sensors_process(void);                 /* non bloquant, sauf lecture DHT11 (~5 ms / 3 s) */
void     sensors_get(sensors_data_t *out);
void     sensors_clear_latched(void);           /* remet a zero shock/pir memorises apres publication */
uint8_t  sensors_take_events(void);             /* rend puis efface les fronts detectes */
bool     sensors_format_json(char *out, size_t n, const sensors_data_t *d);
#endif
