/**
 * @file n32h47x_48x_it.c
 * @author N32cube
 */

/* NTFx CODE START */
#include "n32h47x_48x_it.h"
/* NTFx CODE END */
#include "foc_app.h"

/* NTFx CODE START */
extern __IO uint32_t mwTick;
/**
 * @brief  This function handles NMI exception.
 */
void NMI_Handler(void)
{
/* NTFx CODE END */

}
/* NTFx CODE START */
/**
 * @brief  This function handles Hard Fault exception.
 */
void HardFault_Handler(void)
{
    /* Go to infinite loop when Hard Fault exception occurs */
    while (1)
    {
    /* NTFx CODE END */

    }
}
/* NTFx CODE START */
/**
 * @brief  This function handles Memory Manage exception.
 */
void MemManage_Handler(void)
{
    /* Go to infinite loop when Memory Manage exception occurs */
    while (1)
    {
/* NTFx CODE END */

    }
}
/* NTFx CODE START */
/**
 * @brief  This function handles Bus Fault exception.
 */
void BusFault_Handler(void)
{
    /* Go to infinite loop when Bus Fault exception occurs */
    while (1)
    {
/* NTFx CODE END */

    }
}
/* NTFx CODE START */
/**
 * @brief  This function handles Usage Fault exception.
 */
void UsageFault_Handler(void)
{
    /* Go to infinite loop when Usage Fault exception occurs */
    while (1)
    {
/* NTFx CODE END */

    }
}
/* NTFx CODE START */
/**
 * @brief  This function handles SVCall exception.
 */
void SVC_Handler(void)
{
/* NTFx CODE END */

}
/* NTFx CODE START */
/**
 * @brief  This function handles Debug Monitor exception.
 */
void DebugMon_Handler(void)
{
/* NTFx CODE END */

}
/* NTFx CODE START */
/**
 * @brief  This function handles SysTick Handler.
 */
void SysTick_Handler(void)
{
    mwTick++;
/* NTFx CODE END */

}
/* NTFx CODE START(ADC1_2_IRQHandler)*/
/**
    * @brief  This function handles ADC1_2_IRQHandler.
    */
void ADC1_2_IRQHandler(void)
{
/* NTFx CODE END */

/* NTFx CODE START */
    if (ADC_GetIntStatus(ADC1, ADC_INT_JENDC))
    {
        /*clear IT flag*/
        ADC_ClearIntPendingBit(ADC1, ADC_INT_JENDC);
/* NTFx CODE END */
        app_adc_isr();
    }
/* NTFx CODE START */
    if (ADC_GetIntStatus(ADC2, ADC_INT_JENDC))
    {
        /*clear IT flag*/
        ADC_ClearIntPendingBit(ADC2, ADC_INT_JENDC);
/* NTFx CODE END */

    }
    
/* NTFx CODE START */
}
/* NTFx CODE END(ADC1_2_IRQHandler)*/

/* NTFx CODE START(ATIM1_BRK_IRQHandler)*/
/**
    * @brief  This function handles ATIM1_BRK_IRQHandler.
    */
void ATIM1_BRK_IRQHandler(void)
{
/* NTFx CODE END */

/* NTFx CODE START */
    if (TIM_GetIntStatus(ATIM1, TIM_INT_BREAK))
    {
        /*clear IT flag*/
        TIM_ClrIntPendingBit(ATIM1, TIM_INT_BREAK);
/* NTFx CODE END */
        app_break_isr();
    }
/* NTFx CODE START */
    if (TIM_GetIntStatus(ATIM1, TIM_INT_SYS_BREAK))
    {
        /*clear IT flag*/
        TIM_ClrIntPendingBit(ATIM1, TIM_INT_SYS_BREAK);
/* NTFx CODE END */

    }
/* NTFx CODE START */
    if (TIM_GetIntStatus(ATIM1, TIM_INT_BREAK2))
    {
        /*clear IT flag*/
        TIM_ClrIntPendingBit(ATIM1, TIM_INT_BREAK2);
/* NTFx CODE END */

    }
    
/* NTFx CODE START */
}
/* NTFx CODE END(ATIM1_BRK_IRQHandler)*/

/* NTFx CODE START(USART2_IRQHandler)*/
/**
    * @brief  This function handles USART2_IRQHandler.
    */
void USART2_IRQHandler(void)
{
/* NTFx CODE END */

/* NTFx CODE START */
    if (USART_GetFlagStatus(USART2, USART_FLAG_RXDNE))
    {
/* NTFx CODE END */
        app_usart_rx_isr();
    }
/* NTFx CODE START */
    if (USART_GetFlagStatus(USART2, USART_FLAG_OREF)||
        USART_GetFlagStatus(USART2, USART_FLAG_NEF)||
        USART_GetFlagStatus(USART2, USART_FLAG_FEF)||
        USART_GetFlagStatus(USART2, USART_FLAG_PEF))
    {
        /*clear IT flag*/
        /*Read the sts register first,and the read the DAT register to clear the all error flag*/
        (void)USART2->STS;
        (void)USART2->DAT;
/* NTFx CODE END */

    }
    
/* NTFx CODE START */
}
/* NTFx CODE END(USART2_IRQHandler)*/

/* NTFx CODE START(EXTI15_10_IRQHandler)*/
/**
    * @brief  This function handles EXTI15_10_IRQHandler.
    */
void EXTI15_10_IRQHandler(void)
{
/* NTFx CODE END */

/* NTFx CODE START */
    if (EXTI_GetITStatus(EXTI_LINE13))
    {
        /*clear IT flag*/
        EXTI_ClrITPendBit(EXTI_LINE13);
/* NTFx CODE END */

    }
    
/* NTFx CODE START */
}
/* NTFx CODE END(EXTI15_10_IRQHandler)*/

