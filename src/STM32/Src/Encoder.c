#include "stm32l476xx.h"
#include "Encoder.h"
#include "I2C.h"

// I2C configuration
#define I2C_TIMING_CONFIG       0x00100D14
#define AS5600_ADDRESS          0x36

// AS5600 register addresses
#define RAW_ANGLE_REG           0x0C
#define STATUS_REG              0x0B

// Independent zero-offset calibration for each encoder
#define AZIMUTH_ZERO_OFFSET     3246
#define ELEVATION_ZERO_OFFSET   2968

// Azimuth encoder variables - I2C1
volatile uint8_t  Azimuth_Encoder_Status = 0;
volatile uint16_t Azimuth_Raw_Angle = 0;
volatile float Azimuth_Encoder_Angle = 0;

// Elevation encoder variables - I2C2
volatile uint8_t  Elevation_Encoder_Status = 0;
volatile uint16_t Elevation_Raw_Angle = 0;
volatile float Elevation_Encoder_Angle = 0;


// Enable the floating-point unit for angle calculations.
void FPU_Enable(void)
{
    SCB->CPACR |= ((3UL << 20U) | (3UL << 22U));

    __DSB();
    __ISB();
}


// Initialize both I2C peripherals.
void Encoder_Init(void)
{
    // Azimuth encoder: PB8 (SCL), PB9 (SDA)
    I2C_GPIO_init(I2C1);
    I2C_Initialization(I2C1, I2C_TIMING_CONFIG);

    // Elevation encoder: PB10 (SCL), PB11 (SDA)
    I2C_GPIO_init(I2C2);
    I2C_Initialization(I2C2, I2C_TIMING_CONFIG);
}


// Read the angular position of the selected encoder.
// Returns 0 on success or -1 on failure.
int8_t Encoder_Read(I2C_TypeDef *I2Cx)
{
    uint8_t Command_Send = RAW_ANGLE_REG;
    uint8_t Data[2];
    uint16_t Raw_Angle;

    // Reject unsupported I2C peripherals.
    if (I2Cx != I2C1 && I2Cx != I2C2)
        return -1;

    // Select the raw angle register.
    if (I2C_SendData(I2Cx, AS5600_ADDRESS,
                     &Command_Send, 1) != 0)
        return -1;

    // Read the two bytes containing the raw angle.
    if (I2C_ReceiveData(I2Cx, AS5600_ADDRESS,
                        Data, 2) != 0)
        return -1;

    // Combine the two bytes into a 12-bit angle.
    Raw_Angle = ((Data[0] & 0x0F) << 8) | Data[1];

    // Update the azimuth encoder variables.
    if (I2Cx == I2C1)
    {
        Azimuth_Raw_Angle = Raw_Angle;

        // Apply zero offset and convert to degrees.
        Azimuth_Encoder_Angle =
            ((Raw_Angle - AZIMUTH_ZERO_OFFSET + 4096) % 4096)
            * 360.0f / 4096.0f;
    }

    // Update the elevation encoder variables.
    else if (I2Cx == I2C2)
    {
        Elevation_Raw_Angle = Raw_Angle;

        // Apply zero offset and convert to degrees.
        Elevation_Encoder_Angle =
            ((Raw_Angle - ELEVATION_ZERO_OFFSET + 4096) % 4096)
            * 360.0f / 4096.0f;
    }

    return 0;
}


// Read the magnet status register of the selected encoder.
// Returns 0 on success or -1 on failure.
int8_t Encoder_CheckStatus(I2C_TypeDef *I2Cx)
{
    uint8_t Command_Send = STATUS_REG;
    uint8_t Data;

    // Reject unsupported I2C peripherals.
    if (I2Cx != I2C1 && I2Cx != I2C2)
        return -1;

    // Select the magnet status register.
    if (I2C_SendData(I2Cx, AS5600_ADDRESS,
                     &Command_Send, 1) != 0)
        return -1;

    // Read the 8-bit status register.
    if (I2C_ReceiveData(I2Cx, AS5600_ADDRESS,
                        &Data, 1) != 0)
        return -1;

    // Store the status of the corresponding encoder.
    if (I2Cx == I2C1)
        Azimuth_Encoder_Status = Data;

    else if (I2Cx == I2C2)
        Elevation_Encoder_Status = Data;

    return 0;
}
