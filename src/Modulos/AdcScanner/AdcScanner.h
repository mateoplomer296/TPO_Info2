/*
 * AdcScanner.h
 *
 *  Created on: 20 ago. 2026
 *      Author: joaqu
 */

#ifndef MODULOS_ADCSCANNER_ADCSCANNER_H_
#define MODULOS_ADCSCANNER_ADCSCANNER_H_

#include "PerifericoTemporizado.h"

#define ADC_CANALES      7
#define ADC_FILTRO_SHIFT 4   // filtro pasa bajos: constante de tiempo ~16 ticks (16 ms)
#define ADC_ZONA_MUERTA  8   // la salida solo cambia si el pote se movio al menos esto

class ADCScanner:public PerifericoTemporizado {

	 	uint8_t  m_canalActual;   // que canal toca ahora
	    bool     m_primerTick;    // ignorar primer resultado
	    bool     m_filtroListo;   // el filtro ya se inicializo con la primera lectura
	    uint32_t m_filtro[ADC_CANALES];  // acumulador del filtro (valor << ADC_FILTRO_SHIFT)
	    uint16_t m_params[ADC_CANALES];  // resultados filtrados y con zona muerta

	    uint16_t leerCrudo(uint8_t index);

public:
	ADCScanner();
	 void HandlerDelPeriferico();  // se engancha al SysTick automático
	 uint16_t getParam(uint8_t index);  // única forma de leer params (index 1..7)
	virtual ~ADCScanner(){};
};

#endif /* MODULOS_ADCSCANNER_ADCSCANNER_H_ */
