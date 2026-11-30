/*----------------------------------------------------------------\
@ Embedded Controller by Young-Keun Kim - Handong Global University
Author           : Yu Chaeeun
Created          : 05-03-2021
Modified         : Oct-29-2026 
Language/ver     : C in VS Code

Description      : MCU timer interrupt .c
/----------------------------------------------------------------*/

#include "ecTIM2.h"

////////////////////////////////////////////////////////////////
/*						EXERCISE                             */
////////////////////////////////////////////////////////////////
/*
// Search for [YOUR CODE GOES HERE !!!!]  and fill in the code.
// Exercises are in these functions.
void TIM_init(TIM_TypeDef* TIMx, uint32_t msec); 
void TIM_init_us(TIM_TypeDef* TIMx, uint32_t usec); 
void TIM_period_us(TIM_TypeDef* TIMx, uint32_t usec);
*/




//////////////////////////////////////////////
/* Timer Update Interrupt Configuration     */
//////////////////////////////////////////////


void TIM_UI_init_ms(TIM_TypeDef* TIMx, uint32_t msec){
// 1. Initialize Timer	
	TIM_init_ms(TIMx,msec);

// 2. Enable Update Interrupt
	TIM_UI_enable(TIMx);	

// 3. NVIC Setting
	uint32_t IRQn_reg = get_TIM_IRQn(TIMx);
	NVIC_EnableIRQ(IRQn_reg);				
	NVIC_SetPriority(IRQn_reg,2);
}

void TIM_UI_init_us(TIM_TypeDef* TIMx, uint32_t usec){
// 1. Initialize Timer	
	TIM_init_us(TIMx,usec);
	
// 2. Enable Update Interrupt
	TIM_UI_enable(TIMx);
	
// 3. NVIC Setting
	uint32_t IRQn_reg = get_TIM_IRQn(TIMx);
	NVIC_EnableIRQ(IRQn_reg);				
	NVIC_SetPriority(IRQn_reg,2);
}


// Enable Timer Update Interrupt		
void TIM_UI_enable(TIM_TypeDef* TIMx){
	TIMx->SR = ~TIM_SR_UIF;
	TIMx->DIER |= TIM_DIER_UIE;				
}

// Disable Timer Update Interrupt
void TIM_UI_disable(TIM_TypeDef* TIMx){
	TIMx->DIER &= ~(TIM_DIER_UIE);					
}

uint32_t is_UIF(TIM_TypeDef *TIMx){
	return TIMx->SR & TIM_SR_UIF;
}
void clear_UIF(TIM_TypeDef *TIMx){
	TIMx->SR &= ~TIM_SR_UIF;
}




////////////////////////////////////////////////////////////////
/* Timer Counter Initialization                              */
////////////////////////////////////////////////////////////////


// Timer Counter Initialization
// Default : f_cnt =  10kHz, msec= 1 to 6,553 msec 
void TIM_init_ms(TIM_TypeDef* TIMx, uint32_t msec){ 
// 1. Enable Timer CLOCK
	TIM_clock_enable(TIMx);

// 2. Set CNT period
	TIM_period_ms(TIMx, msec); 			

// 3. COUNTER Direction
	// Up-Counter	
	TIMx->CR1 &= ~TIM_CR1_DIR;	
	// [YOUR CODE GOES HERE !!!!] -> completed
	
	// Down-Counter
	//TIMx->CR1 |= TIM_CR1_DIR;

// 4. Enable Timer Counter
	TIMx->CR1 |= TIM_CR1_CEN;		
}


// Timer Counter Initialization
// Default : f_cnt =  1 MHz, usec= 1 to 65,530 usec
void TIM_init_us(TIM_TypeDef* TIMx, uint32_t usec){ 
// 1. Enable Timer CLOCK
	TIM_clock_enable(TIMx);		// completed

// 2. Set CNT period
	TIM_period_us(TIMx, usec); 

// 3. CNT Direction
	TIMx->CR1 &= ~TIM_CR1_DIR; 		// up, completed

// 4. Enable Timer Counter
	TIMx->CR1 |= TIM_CR1_CEN;	// completed
}


// Limits    : 16-bit ARR -> f_cnt =  10kHz, msec= 1 to 6,553 msec (ARR < 0xFFFF)
void TIM_period_ms(TIM_TypeDef* TIMx, uint32_t msec){		
	// initialize
	uint32_t Sys_CLK = 0;		uint32_t PSCval = 0;
	uint32_t f_cnt = 0;			uint32_t ARRval = 0;

	Sys_CLK = EC_SYSCLK;					// 84MHz (PLL) or 16MHz (HSI)

	// Counter Frequency (f_cnt) 
	f_cnt   =  10000UL;					// 16-bit CNT: f_cnt=10kHz (default)
	
	// Prescaler Value
	PSCval = Sys_CLK / f_cnt;				// 84MHz -> 10 kHz (PSC=8400)
	TIMx->PSC = PSCval - 1;

	// Reload Value (ARR) for msec unit
	ARRval = (f_cnt / 1000UL) * msec;		// Reload values needed for msec 	요 msec=T_uve, // 주기가 1ms일 때 타이머가 몇을 세나
	TIMx->ARR = ARRval - 1;
}


// Limits    : 16-bit ARR -> f_cnt =  1 MHz, usec= 1 to 65,530 usec (ARR < 0xFFFF)
void TIM_period_us(TIM_TypeDef* TIMx, uint32_t usec){
	// initialize
	uint32_t Sys_CLK = 0;		uint32_t PSCval = 0;
	uint32_t f_cnt = 0;			uint32_t ARRval = 0;

	Sys_CLK = EC_SYSCLK;					// 84MHz (PLL) or 16MHz (HSI)
	ARRval=0;

	// Counter Frequency (f_cnt) 
	f_cnt   =  1000000UL;					// 16-bit CNT: f_cnt=1MHz (default)
	
	// Prescaler Value
	PSCval = Sys_CLK / f_cnt;				// 84MHz -> 1 MHz (PSC=84) -> "how much time is it per 1 tick"
	TIMx->PSC = PSCval - 1;					
	//  --- completed

	// Reload Value (ARR) for usec unit
	ARRval = (f_cnt / 1000000UL) * usec;			
	// 	--- completed
	TIMx->ARR = ARRval - 1;
}

// new one: TIM_period_tick(TIM3, tick_us, pwm_period);
void TIM_period_tick(TIM_TypeDef* TIMx, uint32_t tick_us, uint32_t period_us){
    // initialize
	uint32_t PSCval = 0;
	uint32_t ARRval = 0;

    // 2. PSC
    PSCval = (EC_SYSCLK / 1000000UL) * tick_us;   // clocks per tick;
    TIMx->PSC = PSCval - 1 ;

    // 3. ARR : period 안에 tick이 몇 개 들어가나?
    ARRval = period_us / tick_us;       		 // ticks per period ;
    TIMx->ARR = ARRval - 1 ;
}


void TIM_clock_enable(TIM_TypeDef* TIMx){ 
	if(TIMx ==TIM1) RCC->APB2ENR |= RCC_APB2ENR_TIM1EN;
	else if(TIMx ==TIM2) RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;
	else if(TIMx ==TIM3) RCC->APB1ENR |= RCC_APB1ENR_TIM3EN;
	else if(TIMx ==TIM4) RCC->APB1ENR |= RCC_APB1ENR_TIM4EN;
	else if(TIMx ==TIM5) RCC->APB1ENR |= RCC_APB1ENR_TIM5EN;
	else if(TIMx ==TIM9) RCC->APB2ENR |= RCC_APB2ENR_TIM9EN;
	else if(TIMx ==TIM10) RCC->APB2ENR |= RCC_APB2ENR_TIM10EN;
	else if(TIMx ==TIM11) RCC->APB2ENR |= RCC_APB2ENR_TIM11EN;	
}



uint32_t get_TIM_IRQn(TIM_TypeDef* TIMx){
	uint32_t IRQn_reg = 0x00000000;
	if(TIMx == TIM1)       IRQn_reg = TIM1_UP_TIM10_IRQn;
	else if(TIMx == TIM2)  IRQn_reg = TIM2_IRQn;
	else if(TIMx == TIM3)  IRQn_reg = TIM3_IRQn;
	else if(TIMx == TIM4)  IRQn_reg = TIM4_IRQn;
	else if(TIMx == TIM5)  IRQn_reg = TIM5_IRQn;
	else if(TIMx == TIM9)  IRQn_reg = TIM1_BRK_TIM9_IRQn;
	else if(TIMx == TIM10) IRQn_reg = TIM1_UP_TIM10_IRQn;
	else if(TIMx == TIM11) IRQn_reg = TIM1_TRG_COM_TIM11_IRQn;
	return IRQn_reg;	
}