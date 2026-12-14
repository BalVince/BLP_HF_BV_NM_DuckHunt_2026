/*
 * vcom_uart.c
 *
 *  Created on: 2026. dec. 14.
 *      Author: Vince
 */

#include "vcom_uart.h"

#include "em_cmu.h"
#include "em_device.h"
#include "em_gpio.h"
#include "em_usart.h"

#if defined(SL_COMPONENT_CATALOG_PRESENT)
#include "sl_component_catalog.h"
#endif
#if defined(SL_CATALOG_POWER_MANAGER_PRESENT)
#include "sl_power_manager.h"
#endif

/* STK3700 VCOM pin mapping: UART0 Location 1 + Board Controller enable */
#define VCOM_TX_PORT        gpioPortE
#define VCOM_TX_PIN         0U
#define VCOM_RX_PORT        gpioPortE
#define VCOM_RX_PIN         1U
#define VCOM_ENABLE_PORT    gpioPortF
#define VCOM_ENABLE_PIN     7U

/* Power-of-two ring buffer size for fast wrap-around masking */
#define VCOM_RX_BUF_SIZE    128U
#define VCOM_RX_BUF_MASK    (VCOM_RX_BUF_SIZE - 1U)

static volatile uint8_t rxBuf[VCOM_RX_BUF_SIZE];
static volatile uint8_t rxHead = 0U; /* Modified only in UART0_RX_IRQHandler */
static volatile uint8_t rxTail = 0U; /* Modified only in main context */

#if defined(SL_CATALOG_POWER_MANAGER_PRESENT)
static bool em1RequirementAdded = false;
#endif

void VcomUart_Init(uint32_t baudrate)
{
  /* Enable peripheral clocks */
  CMU_ClockEnable(cmuClock_HFPER, true);
  CMU_ClockEnable(cmuClock_GPIO, true);
  CMU_ClockEnable(cmuClock_UART0, true);

  /* Enable STK3700 onboard USB VCOM transceiver (EFM_BC_EN = PF7) */
  GPIO_PinModeSet(VCOM_ENABLE_PORT, VCOM_ENABLE_PIN, gpioModePushPull, 1U);

  /* Configure TX idle-high before routing to avoid a startup glitch */
  GPIO_PinModeSet(VCOM_TX_PORT, VCOM_TX_PIN, gpioModePushPull, 1U);
  GPIO_PinModeSet(VCOM_RX_PORT, VCOM_RX_PIN, gpioModeInput, 0U);

  /* Reset ring buffer indices */
  rxHead = 0U;
  rxTail = 0U;

  /* Configure UART0 in 8N1 asynchronous mode */
  USART_InitAsync_TypeDef init = USART_INITASYNC_DEFAULT;
  init.baudrate = baudrate;
  USART_InitAsync(UART0, &init);

  /* Route UART0 TX/RX to Location 1 (PE0/PE1) */
  UART0->ROUTE = UART_ROUTE_RXPEN | UART_ROUTE_TXPEN | UART_ROUTE_LOCATION_LOC1;

  /* Enable RX data-valid interrupt */
  USART_IntClear(UART0, _USART_IF_MASK);
  USART_IntEnable(UART0, USART_IEN_RXDATAV);
  NVIC_ClearPendingIRQ(UART0_RX_IRQn);
  NVIC_EnableIRQ(UART0_RX_IRQn);

#if defined(SL_CATALOG_POWER_MANAGER_PRESENT)
  /* Prevent EM2 sleep from gating HFPER/UART0 while waiting for serial RX */
  if (!em1RequirementAdded) {
    sl_power_manager_add_em_requirement(SL_POWER_MANAGER_EM1);
    em1RequirementAdded = true;
  }
#endif
}

bool VcomUart_ReadByte(uint8_t *outByte)
{
  if (outByte == NULL || rxTail == rxHead) {
    return false;
  }

  *outByte = rxBuf[rxTail];
  rxTail = (uint8_t)((rxTail + 1U) & VCOM_RX_BUF_MASK);
  return true;
}

void VcomUart_Write(const void *data, size_t len)
{
  if (data == NULL || len == 0U) {
    return;
  }

  const uint8_t *bytes = (const uint8_t *)data;
  for (size_t i = 0U; i < len; i++) {
    USART_Tx(UART0, bytes[i]);
  }
}

void UART0_RX_IRQHandler(void)
{
  while ((UART0->STATUS & USART_STATUS_RXDATAV) != 0U) {
    uint8_t byte = (uint8_t)UART0->RXDATA;
    uint8_t nextHead = (uint8_t)((rxHead + 1U) & VCOM_RX_BUF_MASK);

    if (nextHead != rxTail) {
      rxBuf[rxHead] = byte;
      rxHead = nextHead;
    }
  }
}
