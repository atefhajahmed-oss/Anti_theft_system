/* hci_tl_interface.c : transport HCI SPI du SPBTLE-RF sur B-L475E-IOT01A2.
 *
 * Adapte du modele ST X-CUBE-BLE1 (hci_tl_interface.c, SampleApp NUCLEO-L476RG) :
 *   - bus SPI3 de la carte (handle hspi3 de main.c) au lieu de BSP_SPI1 ;
 *   - broches CS PD13, IRQ PE6, RESET PA8 ;
 *   - SPI3 est partage avec le Wi-Fi ISM43362 (16 bits, 10 MHz). Avant chaque transaction BLE
 *     on remet la configuration BLE (8 bits, 5 MHz) et on restaure ensuite celle d'avant ;
 *   - dans le programme principal, l'IRQ BLE (EXTI9_5) est masquee pendant une transaction,
 *     pour que la lecture faite sous interruption ne coupe pas un envoi en cours.
 * L'interruption PE6 est configuree par MX_GPIO_Init (CubeMX) ; HAL_GPIO_EXTI_Callback (main.c)
 * appelle hci_tl_lowlevel_isr().
 */
#include "main.h"
#include "app_config.h"

#if FEATURE_BLE_REAL
#include "hci_tl.h"

extern SPI_HandleTypeDef hspi3;

#define HEADER_SIZE       5U
#define MAX_BUFFER_SIZE   255U
#define TIMEOUT_DURATION  15U

static uint32_t s_cr1_ble, s_cr2_ble;    /* configuration SPI3 voulue par le BLE */
static bool     s_cfg_saved;             /* memorisee UNE seule fois (voir HCI_TL_SPI_Init) */

/* ---------- partage du bus SPI3 ---------- */
typedef struct { uint32_t cr1, cr2; bool changed, masked; } bus_ctx_t;

static void bus_take(bus_ctx_t *c)
{
    c->masked = (__get_IPSR() == 0U);                 /* appel depuis le programme principal */
    if (c->masked) HAL_NVIC_DisableIRQ(HCI_TL_SPI_EXTI_IRQn);
    c->cr1 = SPI3->CR1;
    c->cr2 = SPI3->CR2;
    c->changed = ((c->cr1 & ~SPI_CR1_SPE) != s_cr1_ble) || (c->cr2 != s_cr2_ble);
    if (c->changed) {
        CLEAR_BIT(SPI3->CR1, SPI_CR1_SPE);
        SPI3->CR2 = s_cr2_ble;
        SPI3->CR1 = s_cr1_ble;                        /* SPE remis a 1 par la HAL */
    }
}

static void bus_give(const bus_ctx_t *c)
{
    if (c->changed) {
        CLEAR_BIT(SPI3->CR1, SPI_CR1_SPE);
        SPI3->CR2 = c->cr2;
        SPI3->CR1 = c->cr1;
    }
    if (c->masked) HAL_NVIC_EnableIRQ(HCI_TL_SPI_EXTI_IRQn);
}

static void spi_xfer(uint8_t *tx, uint8_t *rx, uint16_t n)
{
    (void)HAL_SPI_TransmitReceive(&hspi3, tx, rx, n, 10);
}

/* ---------- fonctions du transport ---------- */
int32_t HCI_TL_SPI_Init(void *pConf)
{
    (void)pConf;
    /* GPIO (CS, RESET, IRQ) deja configurees par MX_GPIO_Init ; on garde la config SPI3 BLE */
    /* Une seule fois : si l'init BLE est refaite plus tard (nouvel essai), SPI3 porte alors
       la configuration du Wi-Fi (16 bits, /8) et elle ne doit surtout pas devenir celle du BLE. */
    if (!s_cfg_saved) {
        s_cr1_ble = hspi3.Instance->CR1 & ~SPI_CR1_SPE;
        s_cr2_ble = hspi3.Instance->CR2;
        s_cfg_saved = true;
    }
    HAL_GPIO_WritePin(HCI_TL_SPI_CS_PORT, HCI_TL_SPI_CS_PIN, GPIO_PIN_SET);
    return 0;
}

int32_t HCI_TL_SPI_DeInit(void)
{
    return 0;      /* ne jamais faire HAL_SPI_DeInit : le bus est partage avec le Wi-Fi */
}

int32_t HCI_TL_SPI_Reset(void)
{
    HAL_GPIO_WritePin(HCI_TL_SPI_CS_PORT, HCI_TL_SPI_CS_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(HCI_TL_RST_PORT, HCI_TL_RST_PIN, GPIO_PIN_RESET);
    HAL_Delay(5);
    HAL_GPIO_WritePin(HCI_TL_RST_PORT, HCI_TL_RST_PIN, GPIO_PIN_SET);
    HAL_Delay(5);
    return 0;
}

int32_t HCI_TL_SPI_Receive(uint8_t *buffer, uint16_t size)
{
    uint16_t byte_count;
    uint16_t len = 0;
    uint8_t  char_ff = 0xFF;
    uint8_t  read_char;
    uint8_t  header_master[HEADER_SIZE] = {0x0B, 0x00, 0x00, 0x00, 0x00};
    uint8_t  header_slave[HEADER_SIZE];
    bus_ctx_t c;

    bus_take(&c);
    HAL_GPIO_WritePin(HCI_TL_SPI_CS_PORT, HCI_TL_SPI_CS_PIN, GPIO_PIN_RESET);
    spi_xfer(header_master, header_slave, HEADER_SIZE);

    if (header_slave[0] == 0x02) {                      /* module pret */
        byte_count = (uint16_t)((header_slave[4] << 8) | header_slave[3]);
        if (byte_count > size) byte_count = size;
        for (len = 0; len < byte_count; len++) {
            spi_xfer(&char_ff, &read_char, 1);
            buffer[len] = read_char;
        }
    }
    HAL_GPIO_WritePin(HCI_TL_SPI_CS_PORT, HCI_TL_SPI_CS_PIN, GPIO_PIN_SET);
    bus_give(&c);
    return (int32_t)len;
}

int32_t HCI_TL_SPI_Send(uint8_t *buffer, uint16_t size)
{
    int32_t  result;
    uint8_t  header_master[HEADER_SIZE] = {0x0A, 0x00, 0x00, 0x00, 0x00};
    uint8_t  header_slave[HEADER_SIZE];
    static uint8_t read_char_buf[MAX_BUFFER_SIZE];
    uint32_t tickstart = HAL_GetTick();
    bus_ctx_t c;

    do {
        result = 0;
        bus_take(&c);
        HAL_GPIO_WritePin(HCI_TL_SPI_CS_PORT, HCI_TL_SPI_CS_PIN, GPIO_PIN_RESET);
        spi_xfer(header_master, header_slave, HEADER_SIZE);
        if (header_slave[0] == 0x02) {
            if (header_slave[1] >= size) spi_xfer(buffer, read_char_buf, size);
            else                         result = -2;   /* tampon du module trop petit */
        } else {
            result = -1;                                 /* module pas pret */
        }
        HAL_GPIO_WritePin(HCI_TL_SPI_CS_PORT, HCI_TL_SPI_CS_PIN, GPIO_PIN_SET);
        bus_give(&c);

        if ((HAL_GetTick() - tickstart) > TIMEOUT_DURATION) { result = -3; break; }
    } while (result < 0);

    return result;
}

static int32_t IsDataAvailable(void)
{
    return (HAL_GPIO_ReadPin(HCI_TL_SPI_EXTI_PORT, HCI_TL_SPI_EXTI_PIN) == GPIO_PIN_SET);
}

static int32_t get_tick(void) { return (int32_t)HAL_GetTick(); }

void hci_tl_lowlevel_init(void)
{
    tHciIO fops = {0};
    fops.Init   = HCI_TL_SPI_Init;
    fops.DeInit  = HCI_TL_SPI_DeInit;
    fops.Send    = HCI_TL_SPI_Send;
    fops.Receive = HCI_TL_SPI_Receive;
    fops.Reset   = HCI_TL_SPI_Reset;
    fops.GetTick = get_tick;
    hci_register_io_bus(&fops);
}

void hci_tl_lowlevel_isr(void)
{
    while (IsDataAvailable()) {
        if (hci_notify_asynch_evt(NULL)) return;      /* plus de tampon libre : on reviendra */
    }
}

#endif /* FEATURE_BLE_REAL */
