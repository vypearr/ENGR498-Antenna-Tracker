#include "stm32l476xx.h"
#include "MotorControl.h"
#include "Encoder.h"
#include "PushButton.h"
#include "USART.h"

volatile uint32_t Toggle_Count = 0;
volatile uint32_t Target_Toggles = 0;

volatile float Elevation_Before = 0;
volatile float Elevation_After = 0;
volatile float Elevation_Difference = 0;
volatile int8_t Elevation_Read_Result = -1;

// Geographical heading of the tracker at mechanical zero.
#define BASE_HEADING 0.0f


int main(void)
{
	// Communication between pi and stm32
    FPU_Enable();
    USART2_Init();


    //	Azimuth Motor control & encoder
    configure_TIM2_pin();
    configure_Azimuth_DIR_pin();
    TIM2_CH1_Init();

    // Initialize both encoders
    Encoder_Init();
    PushButton_Init();




    Motor_Speed(AZIMUTH, 50);
    Azimuth_Zero();
    //Azimuth_Angle(0);

    //	Elevation Motor control & encoder

    configure_TIM17_pin();
    configure_Elevation_DIR_pin();
    TIM17_CH1_Init();


    Motor_Speed(ELEVATION, 500);
    Elevation_Zero();
    //Elevation_Angle(0);

    Motor_Direction(AZIMUTH, 0);
    Motor_Direction(ELEVATION, 1);

    USART2_SendString("ANTENNA TRACKER READY\r\n");


    while (1)
    {
        // Process UART commands.
        USART_Update();

        // Execute a received command once.
        if (target_valid == 1)
        {
            target_valid = 0;

            Azimuth_Angle(target_azimuth / 100);
            Elevation_Angle(target_elevation / 100);
        }

        // Update both encoders.
        Encoder_Read(I2C1);
        Encoder_CheckStatus(I2C1);

        Encoder_Read(I2C2);
        Encoder_CheckStatus(I2C2);
    }

}
