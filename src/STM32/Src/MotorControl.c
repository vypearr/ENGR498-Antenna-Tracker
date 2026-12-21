#include "stm32l476xx.h"
#include "MotorControl.h"
#include "Encoder.h"

#define PA5  5
#define PA6  6
#define PA7  7
#define PA8  8

#define TIMER_CLOCK     100000
#define MOTOR_STEP      1.8f
#define MICROSTEP       8

#define AZIMUTH_GEAR    1.0f
#define ELEVATION_GEAR  50.0f

#define AZIMUTH_STEP    (MOTOR_STEP / MICROSTEP / AZIMUTH_GEAR)
#define ELEVATION_STEP  (MOTOR_STEP / MICROSTEP / ELEVATION_GEAR)

// Azimuth mechanical limits.
#define AZIMUTH_MIN     -45.0f
#define AZIMUTH_MAX      45.0f

// Elevation mechanical limits.
#define ELEVATION_MIN    -10.0f
#define ELEVATION_MAX    90.0f

// Safety margin before reaching the limits.
#define LIMIT_MARGIN      0.5f

static float Position[2] = {0, 0};

extern volatile uint32_t Toggle_Count;
extern volatile uint32_t Target_Toggles;

volatile uint32_t Elevation_Count = 0;
volatile uint32_t Elevation_Target = 0;

// Azimuth STEP - PA5
void configure_TIM2_pin(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;

    GPIOA->MODER &= ~(0b11 << (2 * PA5));
    GPIOA->MODER |=  (0b10 << (2 * PA5));

    // AF1: TIM2_CH1
    GPIOA->AFR[0] &= ~(0b1111 << (4 * PA5));
    GPIOA->AFR[0] |=  (0b0001 << (4 * PA5));

    GPIOA->OTYPER &= ~(1 << PA5);
    GPIOA->PUPDR &= ~(0b11 << (2 * PA5));
}


// Azimuth DIR - PA6
void configure_Azimuth_DIR_pin(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;

    GPIOA->MODER &= ~(0b11 << (2 * PA6));
    GPIOA->MODER |=  (0b01 << (2 * PA6));

    GPIOA->OTYPER &= ~(1 << PA6);
    GPIOA->PUPDR &= ~(0b11 << (2 * PA6));

    GPIOA->ODR &= ~(1 << PA6);
}


// Elevation STEP - PA7
void configure_TIM17_pin(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;

    GPIOA->MODER &= ~(0b11 << (2 * PA7));
    GPIOA->MODER |=  (0b10 << (2 * PA7));

    // AF14: TIM17_CH1
    GPIOA->AFR[0] &= ~(0b1111 << (4 * PA7));
    GPIOA->AFR[0] |=  (0b1110 << (4 * PA7));

    GPIOA->OTYPER &= ~(1 << PA7);
    GPIOA->PUPDR &= ~(0b11 << (2 * PA7));
}


// Elevation DIR - PA8
void configure_Elevation_DIR_pin(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;

    GPIOA->MODER &= ~(0b11 << (2 * PA8));
    GPIOA->MODER |=  (0b01 << (2 * PA8));

    GPIOA->OTYPER &= ~(1 << PA8);
    GPIOA->PUPDR &= ~(0b11 << (2 * PA8));

    GPIOA->ODR &= ~(1 << PA8);
}


// Azimuth motor timer
void TIM2_CH1_Init(void)
{
    // Enable TIM2 clock
    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM2EN;

    // Disable counter and configure upcounting
    TIM2->CR1 &= ~TIM_CR1_CEN;
    TIM2->CR1 &= ~TIM_CR1_DIR;

    // Counter clock = 100 kHz
    TIM2->PSC = 40 - 1;
    TIM2->ARR = 50 - 1;

    // Channel 1 as output
    TIM2->CCMR1 &= ~TIM_CCMR1_CC1S;

    // Toggle mode (0011)
    TIM2->CCMR1 &= ~TIM_CCMR1_OC1M;
    TIM2->CCMR1 |= TIM_CCMR1_OC1M_1 |
                   TIM_CCMR1_OC1M_0;

    TIM2->CCR1 = 0;

    // Enable Channel 1 output
    TIM2->CCER |= TIM_CCER_CC1E;

    // Load registers
    TIM2->EGR = TIM_EGR_UG;
    TIM2->SR = 0;
}


// Elevation motor timer
void TIM17_CH1_Init(void)
{
    // 1. Enable TIM17 clock
    RCC->APB2ENR |= RCC_APB2ENR_TIM17EN;

    // 2. Disable counter
    TIM17->CR1 &= ~TIM_CR1_CEN;

    // 3. Configure initial frequency of 100 Hz
    TIM17->PSC = 40 - 1;
    TIM17->ARR = 1000 - 1;
    TIM17->CCR1 = 500;

    // 4. Configure Channel 1 as output
    TIM17->CCMR1 &= ~TIM_CCMR1_CC1S;

    // 5. Configure PWM Mode 2 (0111)
    TIM17->CCMR1 &= ~TIM_CCMR1_OC1M;
    TIM17->CCMR1 |= TIM_CCMR1_OC1M_0 |
                    TIM_CCMR1_OC1M_1 |
                    TIM_CCMR1_OC1M_2;

    // 6. Enable Channel 1 output
    TIM17->CCER |= TIM_CCER_CC1E;

    // 7. Enable main output
    TIM17->BDTR |= TIM_BDTR_MOE;

    // 8. Load timer registers
    TIM17->EGR = TIM_EGR_UG;
    TIM17->SR = 0;

    // Timer remains stopped
}


void Motor_Init(void)
{
    // GPIO initialization
    configure_TIM2_pin();
    configure_Azimuth_DIR_pin();

    configure_TIM17_pin();
    configure_Elevation_DIR_pin();

    // Timer initialization
    TIM2_CH1_Init();
    TIM17_CH1_Init();
}

// ================= SPEED CONTROL =================

void Motor_Speed(uint8_t Motor, uint32_t Frequency)
{
    if (Frequency < 2 || Frequency > 10000)
        return;

    if (Motor == AZIMUTH)
    {
        TIM2->ARR = (100000 / (2 * Frequency)) - 1;
    }
    else if (Motor == ELEVATION)
    {
        TIM17->ARR = (100000 / Frequency) - 1;
        TIM17->CCR1 = (TIM17->ARR + 1) / 2;
    }
}


// ================= DIRECTION CONTROL =================

void Motor_Direction(uint8_t Motor, uint8_t Direction)
{
    Motor_Stop(Motor);

    if (Motor == AZIMUTH)
    {
        if (Direction)
            GPIOA->ODR |= (1 << PA6);
        else
            GPIOA->ODR &= ~(1 << PA6);
    }
    else if (Motor == ELEVATION)
    {
        if (Direction)
            GPIOA->ODR |= (1 << PA8);
        else
            GPIOA->ODR &= ~(1 << PA8);
    }
}


// ================= START MOTOR =================

void Motor_Start(uint8_t Motor)
{
    if (Motor == AZIMUTH)
    {
        TIM2->CR1 &= ~TIM_CR1_OPM;
        TIM2->CR1 |= TIM_CR1_CEN;
    }
    else if (Motor == ELEVATION)
    {
        TIM17->CR1 &= ~TIM_CR1_OPM;
        TIM17->CR1 |= TIM_CR1_CEN;
    }
}


// ================= STOP MOTOR =================

void Motor_Stop(uint8_t Motor)
{
    if (Motor == AZIMUTH)
    {
        TIM2->CR1 &= ~TIM_CR1_CEN;
        TIM2->CNT = 0;
    }
    else if (Motor == ELEVATION)
    {
        TIM17->CR1 &= ~TIM_CR1_CEN;
        TIM17->CNT = 0;
    }
}


// ================= POSITION CONTROL =================

void Motor_Pulses(uint32_t Pulses)
{
    Toggle_Count = 0;
    Target_Toggles = Pulses * 2;

    TIM2->SR = 0;
    NVIC_ClearPendingIRQ(TIM2_IRQn);

    TIM2->DIER |= TIM_DIER_CC1IE;
    NVIC_EnableIRQ(TIM2_IRQn);

    Motor_Start(AZIMUTH);
}

void Azimuth_Angle(uint32_t Angle)
{
    // Do not accept a command while moving.
    if (TIM2->CR1 & TIM_CR1_CEN)
        return;

    // Read the current azimuth encoder position.
    if (Encoder_Read(I2C1) != 0)
        return;

    float Current = Azimuth_Encoder_Angle;

    // Convert encoder angle from 0-360 to -180/+180.
    if (Current > 180.0f)
        Current -= 360.0f;

    // Read the current direction from PA6.
    uint8_t Direction = (GPIOA->ODR >> PA6) & 1U;

    // Calculate how much movement remains.
    float Remaining;

    if (Direction == 0)
        Remaining = AZIMUTH_MAX - Current;
    else
        Remaining = Current - AZIMUTH_MIN;

    // Apply the safety margin.
    Remaining -= LIMIT_MARGIN;

    // Stop if the limit has been reached.
    if (Remaining <= 0.0f)
        return;

    // Calculate the maximum allowed pulses.
    uint32_t Max_Pulses =
        (uint32_t)(Remaining / AZIMUTH_STEP);

    // Calculate the requested movement in pulses.
    uint32_t Pulses =
        (uint32_t)((float)Angle / AZIMUTH_STEP + 0.5f);

    // Restrict the requested movement.
    if (Pulses > Max_Pulses)
        Pulses = Max_Pulses;

    // Use the original pulse generation function.
    if (Pulses > 0)
        Motor_Pulses(Pulses);
}
void Azimuth_Zero(void)
{
    // Allow up to 5 position corrections
    for (int i = 0; i < 5; i++)
    {
    	if (Encoder_Read(I2C1) != 0)
            return;

    	float Error = -Azimuth_Encoder_Angle;

        // Find shortest path to zero
        if (Error < -180.0f)
            Error += 360.0f;

        // Stop if within 0.5 degrees of zero
        if (Error >= -0.5f && Error <= 0.5f)
            return;

        // Set direction
        if (Error > 0)
            Motor_Direction(AZIMUTH, 0);
        else
        {
            Motor_Direction(AZIMUTH, 1);
            Error = -Error;
        }

        // Calculate required pulses
        uint32_t Pulses = (uint32_t)(Error / AZIMUTH_STEP + 0.5f);

        Motor_Pulses(Pulses);

        // Wait for interrupt to stop the motor
        while (TIM2->CR1 & TIM_CR1_CEN);

        // Allow motor to settle
        for (volatile int j = 0; j < 50000; j++);
    }

    Encoder_Read(I2C1);
}

void Elevation_Zero(void)
{
    // Do not start homing if the motor is already moving.
    if (TIM17->CR1 & TIM_CR1_CEN)
        return;

    // Allow up to 5 position corrections.
    for (int i = 0; i < 5; i++)
    {
        // Read the elevation encoder through I2C2.
        if (Encoder_Read(I2C2) != 0)
            return;

        // Calculate the error relative to zero.
        float Error = -Elevation_Encoder_Angle;

        // Find the shortest path to zero.
        if (Error < -180.0f)
            Error += 360.0f;

        // Stop if within 0.5 degrees of motor shaft zero.
        if (Error >= -0.5f && Error <= 0.5f)
            return;

        // Set the direction of rotation.
        if (Error > 0)
            Motor_Direction(ELEVATION, 1);
        else
        {
            Motor_Direction(ELEVATION, 0);
            Error = -Error;
        }

        // Calculate required motor shaft STEP pulses.
        // Do not include the 50:1 gear reduction because
        // Calculate pulses accounting for the 50:1 gearbox.
        Elevation_Target =
            (uint32_t)(Error / ELEVATION_STEP + 0.5f);


        // Reset the elevation pulse counter.
        Elevation_Count = 0;

        // Clear pending timer flags and interrupts.
        TIM17->SR = 0;
        NVIC_ClearPendingIRQ(TIM1_TRG_COM_TIM17_IRQn);

        // Enable the TIM17 update interrupt.
        TIM17->DIER |= TIM_DIER_UIE;
        NVIC_EnableIRQ(TIM1_TRG_COM_TIM17_IRQn);

        // Start the elevation motor.
        Motor_Start(ELEVATION);

        // Wait for the interrupt to stop the motor.
        while (TIM17->CR1 & TIM_CR1_CEN);

        // Allow the motor and encoder to settle.
        for (volatile int j = 0; j < 50000; j++);
    }

    // Update the final encoder reading.
    Encoder_Read(I2C2);
    //Direction CCW after reaching 0
    Motor_Direction(ELEVATION, 1);
}

void Elevation_Angle(uint32_t Angle)
{
    // Do not accept a command while moving.
    if (TIM17->CR1 & TIM_CR1_CEN)
        return;

    // Read the current elevation encoder position.
    if (Encoder_Read(I2C2) != 0)
        return;

    float Current = Elevation_Encoder_Angle;

    // Account for encoder wraparound near zero.
    if (Current > 180.0f)
        Current -= 360.0f;

    // Read the current direction from PA8.
    uint8_t Direction = (GPIOA->ODR >> PA8) & 1U;

    // Calculate how much movement remains.
    float Remaining;

    if (Direction == 1)
        Remaining = ELEVATION_MAX - Current;
    else
        Remaining = Current - ELEVATION_MIN;

    // Apply the safety margin.
    Remaining -= LIMIT_MARGIN;

    // Stop if the limit has been reached.
    if (Remaining <= 0.0f)
        return;

    // Calculate the maximum allowed pulses.
    uint32_t Max_Pulses =
        (uint32_t)(Remaining / ELEVATION_STEP);

    // Calculate the requested movement in pulses.
    uint32_t Pulses =
        (uint32_t)((float)Angle / ELEVATION_STEP + 0.5f);

    // Restrict the requested movement.
    if (Pulses > Max_Pulses)
        Pulses = Max_Pulses;

    if (Pulses == 0)
        return;

    // Set the number of pulses.
    Elevation_Target = Pulses;
    Elevation_Count = 0;

    // Clear pending timer flags.
    TIM17->SR = 0;
    NVIC_ClearPendingIRQ(TIM1_TRG_COM_TIM17_IRQn);

    // Enable update interrupt.
    TIM17->DIER |= TIM_DIER_UIE;
    NVIC_EnableIRQ(TIM1_TRG_COM_TIM17_IRQn);

    // Start the elevation motor.
    Motor_Start(ELEVATION);
}

// ================= GET POSITION =================

float Motor_GetPosition(uint8_t Motor)
{
    if (Motor > ELEVATION)
        return 0;

    return Position[Motor];
}


void TIM2_IRQHandler(void)
{
    if (TIM2->SR & TIM_SR_CC1IF)
    {
        TIM2->SR = ~TIM_SR_CC1IF;

        Toggle_Count++;

        if (Toggle_Count >= Target_Toggles)
        {
            TIM2->DIER &= ~TIM_DIER_CC1IE;

            Motor_Stop(AZIMUTH);

            TIM2->SR = ~TIM_SR_CC1IF;
            NVIC_ClearPendingIRQ(TIM2_IRQn);
        }
    }
}

void TIM1_TRG_COM_TIM17_IRQHandler(void)
{
    if (TIM17->SR & TIM_SR_UIF)
    {
        TIM17->SR = ~TIM_SR_UIF;

        Elevation_Count++;

        if (Elevation_Count >= Elevation_Target)
        {
            TIM17->DIER &= ~TIM_DIER_UIE;

            Motor_Stop(ELEVATION);

            TIM17->SR = ~TIM_SR_UIF;
            NVIC_ClearPendingIRQ(TIM1_TRG_COM_TIM17_IRQn);
        }
    }
}
