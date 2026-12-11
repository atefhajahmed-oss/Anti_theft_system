#include "main.h"
#include "app_config.h"
#include "gps.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

bool gps_format_json(char *out, size_t n, const gps_fix_t *f)
{
    int32_t la = f->lat_udeg, lo = f->lon_udeg;
    const char *sa = la < 0 ? "-" : "", *so = lo < 0 ? "-" : "";
    if (la < 0) la = -la;
    if (lo < 0) lo = -lo;
    int r = snprintf(out, n, "{\"lat\":%s%ld.%06ld,\"lon\":%s%ld.%06ld,\"sats\":%u,\"fix\":1}",
                     sa, (long)(la / 1000000), (long)(la % 1000000),
                     so, (long)(lo / 1000000), (long)(lo % 1000000), (unsigned)f->sats);
    return r > 0 && (size_t)r < n;
}

#if FEATURE_GPS_SIM
/* ===== Simulation : Tunis, avec une derive lente (~1 m / 5 s) pour voir la position bouger ===== */
void gps_init(void)    { printf("[GPS-SIM] fausses coordonnees (Tunis)\r\n"); }
void gps_process(void) {}
void gps_rx_cplt(UART_HandleTypeDef *h)  { (void)h; }
void gps_rx_error(UART_HandleTypeDef *h) { (void)h; }
bool gps_get_fix(gps_fix_t *out)
{
    uint32_t step = HAL_GetTick() / 5000U;
    out->lat_udeg = 36806389 + (int32_t)(step * 9U);
    out->lon_udeg = 10181667 + (int32_t)(step * 9U);
    out->sats = 8;
    return true;
}
uint32_t gps_nmea_count(void) { return 0; }
uint32_t gps_bad_count(void)  { return 0; }

#else
/* ===== Vrai GPS : UART4 (PA0 TX, PA1 RX), reception par interruption + tampon circulaire ===== */
extern UART_HandleTypeDef huart4;

#define RB_SIZE 256U                         /* puissance de 2 */
static volatile uint8_t  rb[RB_SIZE];
static volatile uint16_t rb_head, rb_tail;
static uint8_t           rx_byte;

static char      line[100];
static uint8_t   idx;
static bool      in_sentence;
static gps_fix_t s_fix;
static uint32_t  s_fix_ms;
static bool      s_have_fix;
static uint32_t  s_nmea, s_bad;

void gps_rx_cplt(UART_HandleTypeDef *huart)
{
    if (huart->Instance == UART4) {
        uint16_t next = (uint16_t)((rb_head + 1U) & (RB_SIZE - 1U));
        if (next != rb_tail) { rb[rb_head] = rx_byte; rb_head = next; }
        HAL_UART_Receive_IT(&huart4, &rx_byte, 1);
    }
}

void gps_rx_error(UART_HandleTypeDef *huart)      /* overrun, bruit... : on re-arme */
{
    if (huart->Instance == UART4) HAL_UART_Receive_IT(&huart4, &rx_byte, 1);
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static bool checksum_ok(const char *s)          /* s = apres '$', ex: "GPRMC,...*6A" */
{
    uint8_t x = 0;
    const char *p = s;
    while (*p && *p != '*') x ^= (uint8_t)*p++;
    if (*p != '*') return false;
    int h = hexval(p[1]), l = hexval(p[2]);
    if (h < 0 || l < 0) return false;
    return x == (uint8_t)((h << 4) | l);
}

/* "ddmm.mmmm" + hemisphere -> micro-degres (entiers uniquement, pas de float) */
static bool parse_coord(const char *s, char hemi, int32_t *out)
{
    if (!s || !*s) return false;
    const char *dot = strchr(s, '.');
    int ip = dot ? (int)(dot - s) : (int)strlen(s);
    if (ip < 3) return false;
    int32_t deg = 0, mm = 0, frac = 0, scale = 100000;
    for (int i = 0; i < ip - 2; i++) {
        if (s[i] < '0' || s[i] > '9') return false;
        deg = deg * 10 + (s[i] - '0');
    }
    for (int i = ip - 2; i < ip; i++) {
        if (s[i] < '0' || s[i] > '9') return false;
        mm = mm * 10 + (s[i] - '0');
    }
    if (dot) for (const char *p = dot + 1; *p >= '0' && *p <= '9' && scale > 0; p++) {
        frac += (*p - '0') * scale; scale /= 10;
    }
    int32_t v = deg * 1000000 + (mm * 1000000 + frac) / 60;     /* minutes -> degres */
    if (hemi == 'S' || hemi == 'W') v = -v;
    *out = v;
    return true;
}

static void parse_line(char *s)
{
    if (!checksum_ok(s)) { s_bad++; return; }
    *strchr(s, '*') = 0;
    s_nmea++;

    char *f[16]; int n = 0;
    f[n++] = s;
    for (char *p = s; *p && n < 16; p++) if (*p == ',') { *p = 0; f[n++] = p + 1; }
    if (strlen(f[0]) != 5) return;

    int32_t la, lo;
    if (strcmp(f[0] + 2, "RMC") == 0 && n >= 7 && f[2][0] == 'A') {
        if (parse_coord(f[3], f[4][0], &la) && parse_coord(f[5], f[6][0], &lo)) {
            s_fix.lat_udeg = la; s_fix.lon_udeg = lo; s_fix_ms = HAL_GetTick(); s_have_fix = true;
        }
    } else if (strcmp(f[0] + 2, "GGA") == 0 && n >= 8 && f[6][0] > '0') {
        if (parse_coord(f[2], f[3][0], &la) && parse_coord(f[4], f[5][0], &lo)) {
            s_fix.lat_udeg = la; s_fix.lon_udeg = lo; s_fix.sats = (uint8_t)atoi(f[7]);
            s_fix_ms = HAL_GetTick(); s_have_fix = true;
        }
    }
}

void gps_init(void)
{
    printf("[GPS] UART4 baud=%lu BRR=%lu (attendu 9600 / 8333)\r\n",
           (unsigned long)huart4.Init.BaudRate, (unsigned long)huart4.Instance->BRR);
    HAL_UART_Receive_IT(&huart4, &rx_byte, 1);
}

void gps_process(void)
{
    while (rb_tail != rb_head) {
        char c = (char)rb[rb_tail];
        rb_tail = (uint16_t)((rb_tail + 1U) & (RB_SIZE - 1U));
        if (c == '$') { idx = 0; in_sentence = true; continue; }
        if (!in_sentence) continue;
        if (c == '\r' || c == '\n') {
            line[idx] = 0; in_sentence = false;
            if (idx > 8) parse_line(line);
            continue;
        }
        if (idx < sizeof line - 1U) line[idx++] = c; else in_sentence = false;
    }
}

bool gps_get_fix(gps_fix_t *out)
{
    if (!s_have_fix || HAL_GetTick() - s_fix_ms > GPS_FIX_MAX_AGE_MS) return false;
    *out = s_fix;
    return true;
}
uint32_t gps_nmea_count(void) { return s_nmea; }
uint32_t gps_bad_count(void)  { return s_bad; }
#endif
