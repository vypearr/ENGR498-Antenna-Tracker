#include "USART.h"
#include <stdio.h>

#define RX_BUFFER_SIZE 64

static char rx_buffer[RX_BUFFER_SIZE];
static volatile int rx_index = 0;
static volatile int line_ready = 0;
static volatile int discard_line = 0;

int32_t target_azimuth = 0;
int32_t target_elevation = 0;
uint8_t target_valid = 0;


// Initialize USART2
void USART2_Init(void)
{
    // Enable clocks
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_USART2EN;

    // PA2 = TX, PA3 = RX
    // Alternate function mode
    GPIOA->MODER &= ~((3U << 4) | (3U << 6));
    GPIOA->MODER |=  ((2U << 4) | (2U << 6));

    // AF7 for USART2
    GPIOA->AFR[0] &= ~((0xFU << 8) | (0xFU << 12));
    GPIOA->AFR[0] |=  ((7U << 8) | (7U << 12));

    // Push-pull
    GPIOA->OTYPER &= ~((1U << 2) | (1U << 3));

    // Configure USART2: 8N1, oversampling by 16
    USART2->CR1 = 0;
    USART2->CR2 = 0;
    USART2->CR3 = 0;

    // Select PCLK1
    RCC->CCIPR &= ~RCC_CCIPR_USART2SEL;

    // 9600 baud @ 4 MHz
    USART2->BRR = 417;

    // Enable transmitter, receiver and RX interrupt
    USART2->CR1 |= USART_CR1_TE |
                   USART_CR1_RE |
                   USART_CR1_RXNEIE;

    USART2->CR1 |= USART_CR1_UE;

    NVIC_EnableIRQ(USART2_IRQn);
}


// Receive characters using interrupt
void USART2_IRQHandler(void)
{
    if (USART2->ISR & USART_ISR_ORE)
    {
        USART2->ICR = USART_ICR_ORECF;
        discard_line = 1;
    }

    if (USART2->ISR & USART_ISR_RXNE)
    {
        char c = USART2->RDR;

        if (c == '\n' || c == '\r')
        {
            if (discard_line)
            {
                discard_line = 0;

                if (!line_ready)
                    rx_index = 0;
            }
            else if (rx_index > 0 && !line_ready)
            {
                rx_buffer[rx_index] = '\0';
                line_ready = 1;
            }
        }
        else if (line_ready || discard_line)
        {
            discard_line = 1;
        }
        else if (rx_index < RX_BUFFER_SIZE - 1)
        {
            rx_buffer[rx_index++] = c;
        }
        else
        {
            discard_line = 1;
        }
    }
}


// Send string using polling
void USART2_SendString(const char *str)
{
    while (*str)
    {
        while (!(USART2->ISR & USART_ISR_TXE));

        USART2->TDR = *str;
        str++;
    }
}


// Process received target
void USART_Update(void)
{
    int az, el;
    char extra;
    char response[100];

    if (!line_ready)
        return;

    // Extract target angles
    if (sscanf(rx_buffer, "TARGET,%6d,%6d%c",
               &az, &el, &extra) == 2)
    {
        // Validate angles
        if (az >= 0 && az <= 36000 &&
            el >= 0 && el <= 9000)
        {
            target_azimuth = az;
            target_elevation = el;
            target_valid = 1;

            sprintf(response,
                    "\r\nACK\r\n"
                    "Azimuth: %d.%02d deg\r\n"
                    "Elevation: %d.%02d deg\r\n> ",
                    az / 100, az % 100,
                    el / 100, el % 100);

            USART2_SendString(response);
        }
        else
        {
            USART2_SendString("\r\nOUT_OF_RANGE\r\n> ");
        }
    }
    else
    {
        USART2_SendString("\r\nERROR\r\n> ");
    }

    // Reset buffer for next command
    rx_index = 0;
    line_ready = 0;
}
