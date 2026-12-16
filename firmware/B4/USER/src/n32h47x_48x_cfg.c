/**
 * @file n32h47x_48x_cfg.c
 * @author N32cube
 */

 #include "n32h47x_48x_cfg.h"

/* NTFx CODE START */
__IO uint32_t mwTick;
void SysTick_Delayms(uint32_t Delayms)
{
    uint32_t tickstart = mwTick;
    uint32_t wait=Delayms;
    /* Add 1 to guarantee minimum wait */
    if (wait < 0xFFFFFFFFU)
    {
        wait +=1;
    }
    while ((mwTick - tickstart) < wait)
    {
    }
}
 /**
 *@name  DMA_SetPerMemAddr.
 *@brief Set peripher address and memory address of DMA
 *@param DMAChx (The input parameters must be the following values):
 *          - DMA1_CH1
 *          - DMA1_CH2
 *          - DMA1_CH3
 *          - DMA1_CH4
 *          - DMA1_CH5
 *          - DMA1_CH6
 *          - DMA1_CH7
 *          - DMA1_CH8
 *          - DMA2_CH1
 *          - DMA2_CH2
 *          - DMA2_CH3
 *          - DMA2_CH4
 *          - DMA2_CH5
 *          - DMA2_CH6
 *          - DMA2_CH7
 *          - DMA2_CH8
 *@param periphAddr   peripher address
 *@param memAddr   memory address
 *@param bufSize   buff size
 *@return status
 */
 void DMA_SetPerMemAddr(DMA_ChannelType* DMAChx, uint32_t periphAddr,uint32_t memAddr,uint32_t bufSize )
 {
     /* DMAy Channelx TXNUM Configuration */
    /* Write to DMAy Channelx TXNUM */
    DMAChx->TXNUM = bufSize;

    /* DMAy Channelx PADDR Configuration */
    /* Write to DMAy Channelx PADDR */
    DMAChx->PADDR = periphAddr;

    /* DMAy Channelx MADDR Configuration */
    /* Write to DMAy Channelx MADDR */
    DMAChx->MADDR = memAddr;
 }
 /**
 *@name    RCC_InitSHRTPLL.
 *@brief     Initialze the SHRTPLL clock source and multiplication factor.
 *@param   SHRTPLL_source(SHRTPLL entry clock source):
 *   		  - RCC_SHRTPLL_SRC_HSI         HSI oscillator clock selected as SHRTPLL clock entry
 *   		  - RCC_SHRTPLL_SRC_HSE         HSE oscillator clock selected as SHRTPLL clock entry
 *@param   CLKF(SHRTPLL Multiple coefficient)
 *@param   CLKR(SHRTPLL division coefficient)
 *@param   BWTRIM(Bandwidth adjustment)
 *@return  none: 
 *note    SHRTPLL = SHRTPLL_source*(CLKF[25:0]/16384)/(CLKR[5:0] +1)/4
 */
void RCC_InitSHRTPLL(uint32_t SHRTPLL_source, uint32_t CLKF, uint32_t CLKR, uint32_t BWTRIM)
{
    uint32_t temp_value1,temp_value2,temp_value3;  


    /* Enable SHRTPLL module power */
    RCC->SHRTPLLCTRL3 |= RCC_SHRTPLL_ENABLE;
    /* Select Clock Source */
    temp_value3 = RCC->SHRTPLLCTRL3;
    temp_value3 &= RCC_SHRTPLL_SRC_MASK;
    temp_value3 |= SHRTPLL_source;
    RCC->SHRTPLLCTRL3 = temp_value3;
    /* Configure the work mode to normal */
    RCC->SHRTPLLCTRL1 &= (~RCC_SHRTPLLMODE_PD);
    /* Enable Saturation and fraction accumulation function */
    RCC->SHRTPLLCTRL1 |= (RCC_SHRTPLL_SATEN|RCC_SHRTPLL_FRACEN);
    
    /* get the SHRTPLL value */
    temp_value1 = RCC->SHRTPLLCTRL1;
    temp_value2 = RCC->SHRTPLLCTRL2;
    temp_value3 = RCC->SHRTPLLCTRL3;

    /* Clear CLKF[25:0] bits */
    temp_value1 &= RCC_SHRTPLL_CLKF_MASK;
    /* Clear CLKR[5:0] bits */
    temp_value2 &= RCC_SHRTPLL_CLKR_MASK;
    /* Clear BWTRIM[11:0] bits */
    temp_value3 &= RCC_SHRTPLL_BWTRIM_MASK;

    /* Set CLKF[25:0] bits */
    temp_value1 |= (uint32_t)CLKF;
    /* Set CLKR[5:0] bits */
    temp_value2 |= ((uint32_t)CLKR<<26);
    /* Set BWTRIM[11:0] bits */
    temp_value3 |= ((uint32_t)BWTRIM<<12);

    /* Store the new value */
    RCC->SHRTPLLCTRL1  = temp_value1;
    RCC->SHRTPLLCTRL2  = temp_value2;
    RCC->SHRTPLLCTRL3  = temp_value3;
    
    /* Reset SHRTPLL */
    RCC_EnableAHBPeriphReset(RCC_AHB_PERIPHRST_SHRTPLL);

}
/* NTFx CODE END */

/* NTFx CODE START */
/**
 *@brief Initializes the clock tree
 *@param null
 *@return status
 */
bool RCC_Configuration(void)
{
    ErrorStatus ClockStatus;
    RCC_DeInit();
     
    RCC_EnableHsi(ENABLE);
    /* Wait till HSI is ready */
    ClockStatus = RCC_WaitHsiStable();
    if (ClockStatus != SUCCESS) return false;
     
    RCC_ConfigHse(RCC_HSE_ENABLE);
    /* Wait till HSE is ready */
    ClockStatus = RCC_WaitHseStable();
    if (ClockStatus != SUCCESS) return false;
     
    RCC_ConfigPll(RCC_PLL_SRC_HSE,RCC_PLL_PRE_1,RCC_PLL_MUL_30,RCC_PLLOUT_DIV_1);
    /* Enable PLL */
    RCC_EnablePll(ENABLE);
    /* Wait till PLL is ready */
    while (RCC_GetFlagStatus(RCC_FLAG_PLLRDF) != SET);
    RCC_ConfigHclk(RCC_SYSCLK_DIV1);
    RCC_ConfigPclk2(RCC_HCLK_DIV2);
    RCC_ConfigPclk1(RCC_HCLK_DIV2);
     
    /* Disable Prefetch Buffer */
    FLASH_PrefetchBufSet(FLASH_PrefetchBuf_DIS);
    FLASH_iCacheCmd(FLASH_iCache_EN);
    /* Flash wait state */
    FLASH_SetLatency(FLASH_LATENCY_5);
     
    /*selsect HSI as RCC ADC1M CLK Source*/
    RCC_ConfigAdc1mClk(RCC_ADC1MCLK_SRC_HSI, RCC_ADC1MCLK_DIV8);  
    RCC_ConfigAdcPllClk(RCC_ADCPLLCLK_SRC_PLL, RCC_ADCPLLCLK_DIV1, RCC_ADCPLLCLK_DISABLE);
    RCC_ConfigAdcHclk(RCC_ADCHCLK_DIV4);
     
    /*config RNG clock*/
    RCC_ConfigTrng1mClk(RCC_TRNG1MCLK_SRC_HSI, RCC_TRNG1MCLK_DIV8);
    RCC_EnableTrng1mClk(ENABLE);
    RCC_ConfigRngcClk(RCC_RNGCCLK_SYSCLK_DIV1);
    /*config ATIM1/2/3 clock*/
    RCC_ConfigATimClk(RCC_ATIM_CLKSRC_HCLK);
    /*config TRACE clock*/
    RCC_ConfigTraceClk(RCC_TRACECLK_DIV1);
     
    /* Select PLL as system clock source */
    RCC_ConfigSysclk(RCC_SYSCLK_SRC_PLL);
    /* Wait till PLL is used as system clock source */
    while (RCC_GetSysclkSrc() != RCC_CFG_SCLKSTS_PLL) ;
    /*  Configure the SysTick to have interrupt in 1ms time basis*/
    SysTick_Config(240000);
/* NTFx CODE END */
    return true;
}
/* NTFx CODE START */
/**
 *@brief Initializes the GPIO
 *@param null
 *@return status
 */
bool GPIO_Configuration(void)
{
    GPIO_InitType GPIO_InitStructure;
    EXTI_InitType EXTI_InitStructure;
    GPIO_InitStruct(&GPIO_InitStructure);
    EXTI_InitStruct(&EXTI_InitStructure);
     
    /* Enable the GPIO clock*/
    RCC_EnableAHB1PeriphClk(RCC_AHB_PERIPHEN_GPIOB | RCC_AHB_PERIPHEN_GPIOA | RCC_AHB_PERIPHEN_GPIOH | RCC_AHB_PERIPHEN_GPIOC, ENABLE);
    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_AFIO,ENABLE);
    
     
    GPIO_ResetBits(GPIOB,GPIO_PIN_10 | GPIO_PIN_6);
    GPIO_ResetBits(GPIOC,GPIO_PIN_4 | GPIO_PIN_6);
     
     
    /*********Initialize Output GPIO function *********/
    /********PB10->PB10.Output********/
    /********PC4->PC4.Output********/
    /********PC6->PC6.Output********/
    /********PB6->PB6.Output********/
    /*Initialize Out_PP GPIO */
    GPIO_InitStructure.GPIO_Mode      = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.GPIO_Pull      = GPIO_NO_PULL;
    GPIO_InitStructure.GPIO_Slew_Rate = GPIO_SLEW_RATE_SLOW;
    GPIO_InitStructure.GPIO_Current   = GPIO_DS_2mA;
    GPIO_InitStructure.GPIO_Alternate = GPIO_NO_AF;
    GPIO_InitStructure.Pin            = GPIO_PIN_10 | GPIO_PIN_6;
    GPIO_InitPeripheral(GPIOB,&GPIO_InitStructure);
     
    GPIO_InitStructure.Pin            = GPIO_PIN_4 | GPIO_PIN_6;
    GPIO_InitPeripheral(GPIOC,&GPIO_InitStructure);
     
     
    /*********Initialize Input GPIO function *********/
    /********PB7->PB7.Input********/
    /********PB11->PB11.Input********/
    /********PA6->PA6.Input********/
    /********PA7->PA7.Input********/
    /********PB0->PB0.Input********/
    /*Initialize input GPIO */
    GPIO_InitStructure.GPIO_Mode      = GPIO_MODE_INPUT;
    GPIO_InitStructure.GPIO_Pull      = GPIO_PULL_UP;
    GPIO_InitStructure.GPIO_Alternate = GPIO_NO_AF;
    GPIO_InitStructure.Pin            = GPIO_PIN_7 | GPIO_PIN_11;
    GPIO_InitPeripheral(GPIOB,&GPIO_InitStructure);
     
    GPIO_InitStructure.GPIO_Pull      = GPIO_PULL_DOWN;
    GPIO_InitStructure.GPIO_Alternate = GPIO_NO_AF;
    GPIO_InitStructure.Pin            = GPIO_PIN_6 | GPIO_PIN_7;
    GPIO_InitPeripheral(GPIOA,&GPIO_InitStructure);
     
    GPIO_InitStructure.Pin            = GPIO_PIN_0;
    GPIO_InitPeripheral(GPIOB,&GPIO_InitStructure);
     
     
    /*********Initialize ADC1 GPIO function *********/
    /********PA0->ADC1.IN3********/
    /********PA1->ADC1.IN4********/
    /********PB1->ADC1.IN12********/
    /*Initialize analog GPIO */
    GPIO_InitStructure.GPIO_Mode      = GPIO_MODE_ANALOG;
    GPIO_InitStructure.GPIO_Alternate = GPIO_NO_AF;
    GPIO_InitStructure.Pin            = GPIO_PIN_0 | GPIO_PIN_1;
    GPIO_InitPeripheral(GPIOA,&GPIO_InitStructure);
     
    GPIO_InitStructure.Pin            = GPIO_PIN_1;
    GPIO_InitPeripheral(GPIOB,&GPIO_InitStructure);
     
     
    /*********Initialize ADC2 GPIO function *********/
    /********PA4->ADC2.IN17********/
    /********PA5->ADC2.IN13********/
    /********PB2->ADC2.IN12********/
    /*Initialize analog GPIO */
    GPIO_InitStructure.GPIO_Mode      = GPIO_MODE_ANALOG;
    GPIO_InitStructure.GPIO_Alternate = GPIO_NO_AF;
    GPIO_InitStructure.Pin            = GPIO_PIN_4 | GPIO_PIN_5;
    GPIO_InitPeripheral(GPIOA,&GPIO_InitStructure);
     
    GPIO_InitStructure.Pin            = GPIO_PIN_2;
    GPIO_InitPeripheral(GPIOB,&GPIO_InitStructure);
     
     
    /*********Initialize ATIM1 GPIO function *********/
    /********PA8->ATIM1.CH1********/
    /********PB13->ATIM1.CH1N********/
    /********PA9->ATIM1.CH2********/
    /********PB14->ATIM1.CH2N********/
    /********PA10->ATIM1.CH3********/
    /********PB15->ATIM1.CH3N********/
    /********PB12->ATIM1.BKIN********/
    /*Initialize AF_PP GPIO */
    GPIO_InitStructure.GPIO_Mode      = GPIO_MODE_AF_PP;
    GPIO_InitStructure.GPIO_Pull      = GPIO_NO_PULL;
    GPIO_InitStructure.GPIO_Slew_Rate = GPIO_SLEW_RATE_FAST;
    GPIO_InitStructure.GPIO_Current   = GPIO_DS_8mA;
    GPIO_InitStructure.GPIO_Alternate = GPIO_AF3;
    GPIO_InitStructure.Pin            = GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10;
    GPIO_InitPeripheral(GPIOA,&GPIO_InitStructure);
     
    GPIO_InitStructure.GPIO_Alternate = GPIO_AF5;
    GPIO_InitStructure.Pin            = GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15;
    GPIO_InitPeripheral(GPIOB,&GPIO_InitStructure);
     
    /*Initialize input GPIO */
    GPIO_InitStructure.GPIO_Mode      = GPIO_MODE_INPUT;
    GPIO_InitStructure.GPIO_Pull      = GPIO_PULL_UP;
    GPIO_InitStructure.GPIO_Alternate = GPIO_AF5;
    GPIO_InitStructure.Pin            = GPIO_PIN_12;
    GPIO_InitPeripheral(GPIOB,&GPIO_InitStructure);
     
     
    /*********Initialize GTIM3 GPIO function *********/
    /********PA11->GTIM3.CH1********/
    /********PA12->GTIM3.CH2********/
    /*Initialize input GPIO */
    GPIO_InitStructure.GPIO_Mode      = GPIO_MODE_INPUT;
    GPIO_InitStructure.GPIO_Pull      = GPIO_PULL_UP;
    GPIO_InitStructure.GPIO_Alternate = GPIO_AF2;
    GPIO_InitStructure.Pin            = GPIO_PIN_11 | GPIO_PIN_12;
    GPIO_InitPeripheral(GPIOA,&GPIO_InitStructure);
     
     
    /*********Initialize USART2 GPIO function *********/
    /********PA2->USART2.TX********/
    /********PA3->USART2.RX********/
    /*Initialize AF_PP GPIO */
    GPIO_InitStructure.GPIO_Mode      = GPIO_MODE_AF_PP;
    GPIO_InitStructure.GPIO_Pull      = GPIO_PULL_UP;
    GPIO_InitStructure.GPIO_Slew_Rate = GPIO_SLEW_RATE_SLOW;
    GPIO_InitStructure.GPIO_Current   = GPIO_DS_4mA;
    GPIO_InitStructure.GPIO_Alternate = GPIO_AF5;
    GPIO_InitStructure.Pin            = GPIO_PIN_2 | GPIO_PIN_3;
    GPIO_InitPeripheral(GPIOA,&GPIO_InitStructure);
     
     
    /*********Initialize EXTI GPIO function *********/
    /********PC13->PC13.EXTI13********/
    GPIO_InitStructure.GPIO_Slew_Rate = GPIO_SLEW_RATE_FAST;
    GPIO_InitStructure.GPIO_Mode      = GPIO_MODE_INPUT;
    GPIO_InitStructure.GPIO_Current   = GPIO_DS_8mA;
    GPIO_InitStructure.GPIO_Alternate = GPIO_NO_AF;
    GPIO_InitStructure.GPIO_Pull      = GPIO_PULL_DOWN;
    GPIO_InitStructure.Pin            = GPIO_PIN_13;
    GPIO_InitPeripheral(GPIOC,&GPIO_InitStructure);
     
     
    EXTI_InitStructure.EXTI_LineCmd = ENABLE;
    EXTI_InitStructure.EXTI_Mode    = EXTI_Mode_Interrupt;
    EXTI_InitStructure.EXTI_Trigger = EXTI_Trigger_Rising;
    EXTI_InitStructure.EXTI_Line    = EXTI_LINE13;
    /*config the EXTI13-PC13*/
    EXTI_InitPeripheral(&EXTI_InitStructure);
    GPIO_ConfigEXTILine(EXTI_LINE_SOURCE13,GPIOC_PORT_SOURCE,GPIO_PIN_SOURCE13 );
     
    GPIO_ConfigPinRemap(0,0,GPIO_RMP_SWJ_SWD);
    
     
/* NTFx CODE END */
    return true;
}
/* NTFx CODE START */
/**
 *@brief Initializes the NVIC
 *@param null
 *@return status
 */
bool NVIC_Configuration(void)
{
    NVIC_InitType NVIC_InitStructure;
    /*Configure the preemption priority and subpriority:
    - 4 bits for pre-emption priority: possible value are 0..15
    - 0 bits for subpriority: possible value are 0
    - Lower values gives higher priority
    */
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);
    NVIC_SetPriority(SysTick_IRQn,NVIC_EncodePriority(3,15,0));
    
    /*Set ADC1_2_IRQ  interrupt priority*/
    NVIC_InitStructure.NVIC_IRQChannel                   =ADC1_2_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority =1;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        =0;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);
    
    /*Set ATIM1_BRK_IRQ  interrupt priority*/
    NVIC_InitStructure.NVIC_IRQChannel                   =ATIM1_BRK_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority =0;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        =0;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);
    
    /*Set USART2_IRQ  interrupt priority*/
    NVIC_InitStructure.NVIC_IRQChannel                   =USART2_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority =4;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        =0;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);
    
    /*Set EXTI15_10_IRQ  interrupt priority*/
    NVIC_InitStructure.NVIC_IRQChannel                   =EXTI15_10_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority =2;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        =0;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);
/* NTFx CODE END */
    return true;
}
/* NTFx CODE START */
/**
 *@brief Initializes the ADC
 *@param null
 *@return status
 */
bool ADC_Configuration(void)
{
    ADC_InitType ADC_InitStructure;
    RCC_EnableAHB1PeriphClk(RCC_AHB_PERIPHEN_ADC1 ,ENABLE);
    ADC_EnableCH1PositiveEndConnetPGA_P(ADC1,DISABLE);
    ADC_EnableCH1NegtiveEndConnetPGA_N(ADC1,DISABLE);
    ADC_EnableCH2PositiveEndConnetPGA_N(ADC1,DISABLE);
    
    ADC_InitStruct(&ADC_InitStructure);
    ADC_InitStructure.WorkMode = ADC_WORKMODE_INDEPENDENT;
    ADC_InitStructure.MultiChEn = ENABLE;
    ADC_InitStructure.ContinueConvEn = DISABLE;
    ADC_InitStructure.ExtTrigSelect = ADC_EXT_TRIG_REG_CONV_SOFTWARE;
    ADC_InitStructure.DatAlign = ADC_DAT_ALIGN_R;
    ADC_InitStructure.Resolution = ADC_DATA_RES_12BIT;
    ADC_Init(ADC1, &ADC_InitStructure);
    ADC_SelectClockMode(ADC1,ADC_CLOCK_MODE_AHB);
    /* Config ADC1  injected channels */
    ADC_ConfigInjectedSequencerLength(ADC1,3);
    ADC_ConfigInjectedChannel(ADC1,ADC_CH_3,1,ADC_SAMP_TIME_CYCLES_41_5);
    ADC_ConfigInjectedChannel(ADC1,ADC_CH_4,2,ADC_SAMP_TIME_CYCLES_41_5);
    ADC_ConfigInjectedChannel(ADC1,ADC_CH_12,3,ADC_SAMP_TIME_CYCLES_41_5);
    ADC_ConfigExternalTrigInjectedConv(ADC1,ADC_EXT_TRIG_INJ_CONV_ATIM1_TRGO);
    ADC_SetInjectTriggerEdge(ADC1,ADC_INJ_TRIG_EXT_RISING);
    ADC_ConfigInt(ADC1,ADC_INT_JENDC,ENABLE);
    /* Enable ADC1 */
    ADC_Enable(ADC1, ENABLE);
    /* Check ADC Ready */
    while(ADC_GetFlagStatus(ADC1,ADC_FLAG_RDY) == RESET)
        ;
    /* Start ADC1 calibration */
    ADC_CalibrationOperation(ADC1,ADC_CALIBRATION_SINGLE_MODE);
    /* Check the end of ADC1 calibration */
    while (ADC_GetCalibrationStatus(ADC1,ADC_CALIBRATION_SINGLE_MODE))
        ;
    RCC_EnableAHB1PeriphClk(RCC_AHB_PERIPHEN_ADC2 ,ENABLE);
    ADC_EnableCH1PositiveEndConnetPGA_P(ADC2,DISABLE);
    ADC_EnableCH1NegtiveEndConnetPGA_N(ADC2,DISABLE);
    ADC_EnableCH2PositiveEndConnetPGA_N(ADC2,DISABLE);
    
    ADC_InitStruct(&ADC_InitStructure);
    ADC_InitStructure.WorkMode = ADC_WORKMODE_INDEPENDENT;
    ADC_InitStructure.MultiChEn = ENABLE;
    ADC_InitStructure.ContinueConvEn = DISABLE;
    ADC_InitStructure.ExtTrigSelect = ADC_EXT_TRIG_REG_CONV_SOFTWARE;
    ADC_InitStructure.DatAlign = ADC_DAT_ALIGN_R;
    ADC_InitStructure.Resolution = ADC_DATA_RES_12BIT;
    ADC_Init(ADC2, &ADC_InitStructure);
    ADC_SelectClockMode(ADC2,ADC_CLOCK_MODE_AHB);
    /* Config ADC2  injected channels */
    ADC_ConfigInjectedSequencerLength(ADC2,3);
    ADC_ConfigInjectedChannel(ADC2,ADC_CH_17,1,ADC_SAMP_TIME_CYCLES_41_5);
    ADC_ConfigInjectedChannel(ADC2,ADC_CH_13,2,ADC_SAMP_TIME_CYCLES_41_5);
    ADC_ConfigInjectedChannel(ADC2,ADC_CH_12,3,ADC_SAMP_TIME_CYCLES_41_5);
    ADC_ConfigExternalTrigInjectedConv(ADC2,ADC_EXT_TRIG_INJ_CONV_ATIM1_TRGO);
    ADC_SetInjectTriggerEdge(ADC2,ADC_INJ_TRIG_EXT_RISING);
    ADC_ConfigInt(ADC2,ADC_INT_JENDC,ENABLE);
    /* Enable ADC2 */
    ADC_Enable(ADC2, ENABLE);
    /* Check ADC Ready */
    while(ADC_GetFlagStatus(ADC2,ADC_FLAG_RDY) == RESET)
        ;
    /* Start ADC2 calibration */
    ADC_CalibrationOperation(ADC2,ADC_CALIBRATION_SINGLE_MODE);
    /* Check the end of ADC2 calibration */
    while (ADC_GetCalibrationStatus(ADC2,ADC_CALIBRATION_SINGLE_MODE))
        ;
/* NTFx CODE END */
    return true;
}
/* NTFx CODE START */
/**
 *@brief Initializes the DMA
 *@param null
 *@return status
 */
bool DMA_Configuration(void)
{
/* NTFx CODE END */
    return true;
}
/* NTFx CODE START */
/**
 *@brief Initializes the TIM
 *@param null
 *@return status
 */
bool TIM_Configuration(void)
{
    TIM_TimeBaseInitType TIM_TimeBaseStructure;
    OCInitType TIM_OCInitStructure;
    TIM_BDTRInitType TIM_BDTRInitStructure;
    TIM_ICInitType TIM_ICInitStructure;
    /* ATIM1 configuration */
    RCC_EnableAHBPeriphClk(RCC_AHB_PERIPHEN_ATIM1, ENABLE);
    /* ATIM1 base configuration */
    TIM_InitTimBaseStruct(&TIM_TimeBaseStructure);
    TIM_TimeBaseStructure.Period = 5999;
    TIM_TimeBaseStructure.Prescaler = 0;
    TIM_TimeBaseStructure.ClkDiv = TIM_CLK_DIV1;
    TIM_TimeBaseStructure.CounterMode = TIM_CNT_MODE_CENTER_ALIGN1;
    TIM_TimeBaseStructure.RepetCnt = 1;
    TIM_InitTimeBase(ATIM1, &TIM_TimeBaseStructure);
    TIM_ConfigArPreload(ATIM1,ENABLE);
    /* config  ATIM1 CH 1 Output Mode */
    TIM_InitOcStruct(&TIM_OCInitStructure);
    TIM_OCInitStructure.OCMode = TIM_OCMODE_PWM1;
    TIM_OCInitStructure.OutputState = TIM_OUTPUT_STATE_ENABLE;
    TIM_OCInitStructure.OutputNState = TIM_OUTPUT_NSTATE_ENABLE;
    TIM_OCInitStructure.Pulse = 0;
    TIM_InitOc1(ATIM1,&TIM_OCInitStructure);
    TIM_ConfigOc1Preload(ATIM1,TIM_OC_PRE_LOAD_ENABLE);
    /* config  ATIM1 CH 2 Output Mode */
    TIM_InitOcStruct(&TIM_OCInitStructure);
    TIM_OCInitStructure.OCMode = TIM_OCMODE_PWM1;
    TIM_OCInitStructure.OutputState = TIM_OUTPUT_STATE_ENABLE;
    TIM_OCInitStructure.OutputNState = TIM_OUTPUT_NSTATE_ENABLE;
    TIM_OCInitStructure.Pulse = 0;
    TIM_InitOc2(ATIM1,&TIM_OCInitStructure);
    TIM_ConfigOc2Preload(ATIM1,TIM_OC_PRE_LOAD_ENABLE);
    /* config  ATIM1 CH 3 Output Mode */
    TIM_InitOcStruct(&TIM_OCInitStructure);
    TIM_OCInitStructure.OCMode = TIM_OCMODE_PWM1;
    TIM_OCInitStructure.OutputState = TIM_OUTPUT_STATE_ENABLE;
    TIM_OCInitStructure.OutputNState = TIM_OUTPUT_NSTATE_ENABLE;
    TIM_OCInitStructure.Pulse = 0;
    TIM_InitOc3(ATIM1,&TIM_OCInitStructure);
    TIM_ConfigOc3Preload(ATIM1,TIM_OC_PRE_LOAD_ENABLE);
    /* Events on the trigger input (TRGI) are deferred to allow perfect synchronization between the current timer (via TRGO) and its slave timers. */
    TIM_SelectMasterSlaveMode(ATIM1,TIM_MASTER_SLAVE_MODE_DISABLE);
    TIM_SelectOutputTrig(ATIM1,TIM_TRGO_SRC_UPDATE);
    TIM_SelectOutputTrig2(ATIM1,TIM_TRGO2_SRC_RESET);
    /* Break Time Config */
    TIM_BreakInputSourceEnable(ATIM1,TIM_BREAK_IOM,TIM_BREAK_SOURCE_POLARITY_NONINVERT,ENABLE);
    TIM_InitBkdtStruct(&TIM_BDTRInitStructure);
    TIM_BDTRInitStructure.OSSRState = TIM_OSSR_STATE_ENABLE;
    TIM_BDTRInitStructure.OSSIState = TIM_OSSI_STATE_ENABLE;
    TIM_BDTRInitStructure.DeadTime = 184;
    TIM_BDTRInitStructure.Break = TIM_BREAK_IN_ENABLE;
    TIM_BDTRInitStructure.BreakPolarity = TIM_BREAK_POLARITY_HIGH;
    TIM_ConfigBkdt(ATIM1,&TIM_BDTRInitStructure);
    TIM_EnableCtrlPwmOutputs(ATIM1,ENABLE);
    /* Clear ATIM1 interrupt flag*/
    TIM_ClearFlag(ATIM1,TIM_FLAG_BREAK | TIM_FLAG_BREAK2 | TIM_FLAG_SYS_BREAK );
    /* Enable ATIM1 interrupt*/
    TIM_ConfigInt(ATIM1,TIM_INT_BREAK | TIM_INT_BREAK2 | TIM_INT_SYS_BREAK ,ENABLE);
     
    /* ATIM1 enable counter */
    TIM_Enable(ATIM1, ENABLE);
    /* GTIM3 configuration */
    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_GTIM3, ENABLE);
    /* GTIM3 base configuration */
    TIM_InitTimBaseStruct(&TIM_TimeBaseStructure);
    TIM_TimeBaseStructure.Period = 65535;
    TIM_TimeBaseStructure.Prescaler = 0;
    TIM_TimeBaseStructure.ClkDiv = TIM_CLK_DIV1;
    TIM_TimeBaseStructure.CounterMode = TIM_CNT_MODE_UP;
    TIM_TimeBaseStructure.RepetCnt = 0;
    TIM_InitTimeBase(GTIM3, &TIM_TimeBaseStructure);
    TIM_ConfigArPreload(GTIM3,DISABLE);
    /* Config  GTIM3 Channel 1 Input Mode */
    TIM_InitIcStruct(&TIM_ICInitStructure);
    TIM_ICInitStructure.Channel = TIM_CH_1;
    TIM_ICInitStructure.ICPolarity = TIM_IC_POLARITY_RISING;
    TIM_ICInitStructure.ICSelection = TIM_IC_SELECTION_DIRECTTI;
    TIM_ICInitStructure.ICPrescaler = TIM_IC_PSC_DIV1;
    TIM_ICInitStructure.ICFilter = 4;
    TIM_ICInit(GTIM3, &TIM_ICInitStructure);
    /* Config  GTIM3 Channel 2 Input Mode */
    TIM_InitIcStruct(&TIM_ICInitStructure);
    TIM_ICInitStructure.Channel = TIM_CH_2;
    TIM_ICInitStructure.ICPolarity = TIM_IC_POLARITY_RISING;
    TIM_ICInitStructure.ICSelection = TIM_IC_SELECTION_DIRECTTI;
    TIM_ICInitStructure.ICPrescaler = TIM_IC_PSC_DIV1;
    TIM_ICInitStructure.ICFilter = 4;
    TIM_ICInit(GTIM3, &TIM_ICInitStructure);
    /* config GTIM3 Encoder Interface*/
    TIM_ConfigEncoderInterface(GTIM3,TIM_ENCODE_QUA_MODE_TI12,TIM_IC_POLARITY_RISING,TIM_IC_POLARITY_RISING);
     
    /* Events on the trigger input (TRGI) are deferred to allow perfect synchronization between the current timer (via TRGO) and its slave timers. */
    TIM_SelectMasterSlaveMode(GTIM3,TIM_MASTER_SLAVE_MODE_DISABLE);
    TIM_SelectOutputTrig(GTIM3,TIM_TRGO_SRC_RESET);
    TIM_SelectOutputTrig2(GTIM3,TIM_TRGO2_SRC_RESET);
    /* GTIM3 enable counter */
    TIM_Enable(GTIM3, ENABLE);
/* NTFx CODE END */
    return true;
}
/* NTFx CODE START */
/**
 *@brief Initializes the USART
 *@param null
 *@return status
 */
bool USART_Configuration(void)
{
    USART_InitType USART_InitStructure;
    USART_StructInit(&USART_InitStructure);
    /* Enable USART2 clock */
    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_USART2,ENABLE);
     
     
    /*********initialize the USART2************/
    USART_DeInit(USART2);
    USART_InitStructure.BaudRate            = 115200;
    USART_InitStructure.WordLength          = USART_WL_8B;
    USART_InitStructure.StopBits            = USART_STPB_1;
    USART_InitStructure.Parity              = USART_PE_NO; 
    USART_InitStructure.HardwareFlowControl = USART_HFCTRL_NONE; 
    USART_InitStructure.Mode                = USART_MODE_RX | USART_MODE_TX; 
    USART_InitStructure.OverSampling        = USART_16OVER ; 
    /* Configure USART2 */
    USART_Init(USART2, &USART_InitStructure);
     
     
    /* Clear USART2RXDNE  interrupt flag*/
    USART_ClrFlag(USART2,USART_FLAG_RXDNE );
    /* Enable USART2RXDNE  interrupt*/
    USART_ConfigInt(USART2,USART_INT_RXDNE ,ENABLE);
    /* Enable the USART2 */
    USART_Enable(USART2, ENABLE);
/* NTFx CODE END */
    return true;
}
