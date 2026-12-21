#include "I2C.h"

// Wait until a requested I2C status flag appears.
// Returns 0 if the flag appears, or -1 if the device sends a NACK.
static int8_t I2C_WaitForFlag(I2C_TypeDef *I2Cx, uint32_t flag)
{
    while (1) {
        uint32_t status = I2Cx->ISR;	// Read the current I2C status flags.

        if (status & I2C_ISR_NACKF) {	// The device did not acknowledge.
            I2Cx->ICR = I2C_ICR_NACKCF | I2C_ICR_STOPCF;	// Clear NACK and STOP flags.
            return -1;
        }

        if (status & flag) {	// Check whether the requested flag is set.
            return 0;
        }
    }
}
// Wait until the I2C peripheral reports that the bus is idle.
// This loop waits indefinitely if the BUSY flag never clears.
void I2C_WaitForBusIdle(I2C_TypeDef *I2Cx)
{
	while ((I2Cx->ISR & I2C_ISR_BUSY) == I2C_ISR_BUSY);	// Keep waiting while BUSY is set.
}

// Configure GPIO pins for the selected I2C peripheral.
void I2C_GPIO_init(I2C_TypeDef *I2Cx)
{
    uint8_t SCL;
    uint8_t SDA;

    // Select the GPIO pins depending on the I2C peripheral.
    if (I2Cx == I2C1) {
        SCL = I2C1_SCL;    // PB8
        SDA = I2C1_SDA;    // PB9
    }
    else if (I2Cx == I2C2) {
        SCL = I2C2_SCL;    // PB10
        SDA = I2C2_SDA;    // PB11
    }
    else {
        return;           // Unsupported GPIO configuration
    }

    // Enable the GPIOB peripheral clock.
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;

    // Clear the mode bits for both pins.
    GPIOB->MODER &= ~((3U << (2 * SCL)) |
                      (3U << (2 * SDA)));

    // Set both pins to alternate-function mode (10).
    GPIOB->MODER |=  ((2U << (2 * SCL)) |
                      (2U << (2 * SDA)));

    // Clear previous alternate-function selection.
    GPIOB->AFR[1] &= ~((0xFU << (4 * (SCL - 8))) |
                       (0xFU << (4 * (SDA - 8))));

    // Select alternate function 4 (I2C).
    GPIOB->AFR[1] |= 4U << (4 * (SCL - 8));
    GPIOB->AFR[1] |= 4U << (4 * (SDA - 8));

    // Set both pins to very high output speed.
    GPIOB->OSPEEDR |= (3U << (2 * SCL)) |
                      (3U << (2 * SDA));

    // Disable internal pull-up and pull-down resistors.
    // External pull-up resistors are used instead.
    GPIOB->PUPDR &= ~((3U << (2 * SCL)) |
                      (3U << (2 * SDA)));

    // Configure both pins as open-drain outputs.
    GPIOB->OTYPER |= (1U << SCL) | (1U << SDA);
}

// Enable the selected I2C peripheral and set its timing.
void I2C_Initialization(I2C_TypeDef *I2Cx, uint32_t TimingConfig)
{
	// Enable the clock for the selected I2C peripheral
	// and select its clock source.
    if (I2Cx == I2C1) {
        RCC->APB1ENR1 |= RCC_APB1ENR1_I2C1EN;
        RCC->CCIPR &= ~RCC_CCIPR_I2C1SEL;
        RCC->CCIPR |= RCC_CCIPR_I2C1SEL_0;
    } else if (I2Cx == I2C2) {
        RCC->APB1ENR1 |= RCC_APB1ENR1_I2C2EN;
        RCC->CCIPR &= ~RCC_CCIPR_I2C2SEL;
        RCC->CCIPR |= RCC_CCIPR_I2C2SEL_0;
    } else if (I2Cx == I2C3) {
        RCC->APB1ENR1 |= RCC_APB1ENR1_I2C3EN;
        RCC->CCIPR &= ~RCC_CCIPR_I2C3SEL;
        RCC->CCIPR |= RCC_CCIPR_I2C3SEL_0;
    }

    I2Cx->CR1 &= ~I2C_CR1_PE;		 	// Disable I2C before changing its settings.
    I2Cx->TIMINGR = TimingConfig;		// Set the I2C clock timing.
    I2Cx->CR1 |= I2C_CR1_PE;			// Re-enable I2C.
}
// Configure and begin one I2C transaction.

int8_t I2C_Start(I2C_TypeDef *I2Cx, uint32_t DevAddress, uint8_t Size, uint8_t Direction)
{
	// Clear old NACK and STOP flags from the previous transaction.
    I2Cx->ICR = I2C_ICR_NACKCF | I2C_ICR_STOPCF;

    // Clear the address, byte-count, reload, and 10-bit-address fields.
    I2Cx->CR2 &= ~I2C_CR2_SADD;
    I2Cx->CR2 &= ~I2C_CR2_NBYTES;
    I2Cx->CR2 &= ~I2C_CR2_RELOAD;
    I2Cx->CR2 &= ~I2C_CR2_ADD10;

    I2Cx->CR2 |= I2C_CR2_AUTOEND;	// Have the peripheral end the transfer automatically.
    I2Cx->CR2 &= ~I2C_CR2_START;	// Clear any previous START request.
    I2Cx->CR2 &= ~I2C_CR2_STOP;		// Clear any previous STOP request.

    // Set the transfer direction.
    if (Direction == READ_FROM_PERIPHERAL) {
        I2Cx->CR2 |= I2C_CR2_RD_WRN;	// Master will read from the device.
    } else {
        I2Cx->CR2 &= ~I2C_CR2_RD_WRN;	// Master will write to the device.
    }
    // Set the device address and number of bytes to transfer.
    I2Cx->CR2 |= (DevAddress << 1) & I2C_CR2_SADD;
    I2Cx->CR2 |= ((uint32_t)Size << 16) & I2C_CR2_NBYTES;

    // Generate the I2C START condition.
    I2Cx->CR2 |= I2C_CR2_START;

    return 0;
}

int8_t I2C_SendData(I2C_TypeDef *I2Cx, uint8_t DeviceAddress, uint8_t *pData, uint8_t Size)
{
    uint8_t i;
    // Reject an empty transfer or a missing data buffer.
    if (Size == 0U || pData == NULL) {
        return -1;
    }
    I2C_WaitForBusIdle(I2Cx);	// Wait for any previous transaction to finish.

    // Start a write transaction.
    if (I2C_Start(I2Cx, DeviceAddress, Size, WRITE_TO_PERIPHERAL) < 0) {
        return -1;
    }

    // Send each byte, waiting until the peripheral is ready for it.
    for (i = 0; i < Size; i++) {
        if (I2C_WaitForFlag(I2Cx, I2C_ISR_TXIS) < 0) {
            return -1;
        }
        I2Cx->TXDR = pData[i] & I2C_TXDR_TXDATA;	// Put the next byte in the transmit register.
    }
    // Wait for the transaction to finish.
    if (I2C_WaitForFlag(I2Cx, I2C_ISR_STOPF) < 0) {
        return -1;
    }

    I2Cx->ICR = I2C_ICR_STOPCF;	// Clear the STOP flag.
    return 0;
}

int8_t I2C_ReceiveData(I2C_TypeDef *I2Cx, uint8_t DeviceAddress, uint8_t *pData, uint8_t Size)
{
    uint8_t i;
    // Reject an empty transfer or a missing data buffer.
    if (Size == 0U || pData == NULL) {
        return -1;
    }
    I2C_WaitForBusIdle(I2Cx);	// Wait for any previous transaction to finish.

    // Start a read transaction.
    if (I2C_Start(I2Cx, DeviceAddress, Size, READ_FROM_PERIPHERAL) < 0) {
        return -1;
    }
    // Receive each byte and store it in the caller's buffer.
    for (i = 0; i < Size; i++) {
        if (I2C_WaitForFlag(I2Cx, I2C_ISR_RXNE) < 0) {
            return -1;
        }
        pData[i] = I2Cx->RXDR & I2C_RXDR_RXDATA;// Keep the received 8-bit data.
    }
    // Wait for the transaction to finish.
    if (I2C_WaitForFlag(I2Cx, I2C_ISR_STOPF) < 0) {
        return -1;
    }

    I2Cx->ICR = I2C_ICR_STOPCF;	// Clear the STOP flag.
    return 0;
}
