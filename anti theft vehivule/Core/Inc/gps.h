#ifndef GPS_H
#define GPS_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef struct {
    int32_t  lat_udeg;     /* latitude  en micro-degres (negatif = Sud)  */
    int32_t  lon_udeg;     /* longitude en micro-degres (negatif = Ouest) */
    uint8_t  sats;
} gps_fix_t;

void     gps_init(void);
void     gps_process(void);                     /* non bloquant */
bool     gps_get_fix(gps_fix_t *out);           /* true si fix recent */
bool     gps_format_json(char *out, size_t n, const gps_fix_t *f);  /* {"lat":..,"lon":..,"sats":..,"fix":1} */
uint32_t gps_nmea_count(void);                  /* phrases NMEA valides recues */
uint32_t gps_bad_count(void);                   /* phrases au checksum faux */
#endif
