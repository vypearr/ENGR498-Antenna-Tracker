#include "stm32l476xx.h"
#include "PushButton.h"
#include "MotorControl.h"

#define PC13 13

uint8_t Previous_Button;
uint8_t Button;

void PushButton_Init(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOCEN;

    GPIOC->MODER &= ~(0b11 << (2 * PC13));
    GPIOC->PUPDR &= ~(0b11 << (2 * PC13));

    Previous_Button = 1;
}

void PushButton_Update(void)
{
    Button = (GPIOC->IDR >> 13) & 1;

    if (Button != Previous_Button)
    {
        // Debounce the push button.
        for (volatile int i = 0; i < 20000; i++);

        Button = (GPIOC->IDR >> 13) & 1;

        // Detect a falling edge (button pressed).
        if (Previous_Button == 1 && Button == 0)
        {
            // Make sure both motors are stopped.
            if (!(TIM2->CR1 & TIM_CR1_CEN) &&
                !(TIM17->CR1 & TIM_CR1_CEN))
            {
                // Command both motors to move.
                Azimuth_Angle(10);
                Elevation_Angle(90);
            }
        }

        // Save the current button state.
        Previous_Button = Button;
    }
}
