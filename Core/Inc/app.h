#ifndef APP_H
#define APP_H

#ifdef __cplusplus
extern "C" {
#endif

/** ADC kalibrasyonu, TIM6 ve LCD baslatma. main()'de bir kez cagrilir. */
void App_Init(void);

/** Bir olcum penceresi (0,5 s) olcer ve LCD'yi gunceller. while(1) icinde cagrilir. */
void App_Loop(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_H */