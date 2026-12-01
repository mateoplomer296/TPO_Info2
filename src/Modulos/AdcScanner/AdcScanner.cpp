/*
 * AdcScanner.cpp
 *
 *  Created on: 20 ago. 2026
 *      Author: joaqu
 */

#include <AdcScanner/AdcScanner.h>

ADCScanner::ADCScanner()
{
	InstalarPerifericoTemporizado(this);
	m_primerTick = true;
	m_filtroListo = false;
	m_canalActual = 1;
	for(uint8_t i = 0; i < ADC_CANALES; i++)
	{
		m_filtro[i] = 0;
		m_params[i] = 0;
	}
}

void ADCScanner::HandlerDelPeriferico()
{
	if(!m_primerTick) //ignoro el primer tick
	{
		for(uint8_t i = 0; i < ADC_CANALES; i++)
		{
			uint16_t crudo = leerCrudo(i + 1);

			if(!m_filtroListo)
			{
				// Arranco el filtro en la primera lectura para no subir desde 0
				m_filtro[i] = (uint32_t)crudo << ADC_FILTRO_SHIFT;
				m_params[i] = crudo;
				continue;
			}

			// Pasa bajos (promedio exponencial): filtro += crudo - filtro/16
			m_filtro[i] = m_filtro[i] - (m_filtro[i] >> ADC_FILTRO_SHIFT) + crudo;
			uint16_t filtrado = (uint16_t)(m_filtro[i] >> ADC_FILTRO_SHIFT);

			// Zona muerta: el valor publicado solo cambia si el pote realmente se
			// movio. Los extremos (0 y 4095) se alcanzan igual.
			int32_t d = (int32_t)filtrado - (int32_t)m_params[i];
			if(d >= ADC_ZONA_MUERTA || d <= -ADC_ZONA_MUERTA ||
			   (filtrado <= ADC_ZONA_MUERTA && m_params[i] != 0 && filtrado < m_params[i]) ||
			   (filtrado >= 4095 - ADC_ZONA_MUERTA && filtrado > m_params[i]))
			{
				m_params[i] = filtrado;
			}
		}
		m_filtroListo = true;
	}
	m_primerTick = false;
	ADC0->SEQ_CTRL[0] |= (1 << 26); //start
}

uint16_t ADCScanner::leerCrudo(uint8_t index)
{
	return ((ADC0->DAT[index]) >> 4 ) & 0x0FFF;
}

uint16_t ADCScanner::getParam(uint8_t index)
{
	if(index < 1 || index > ADC_CANALES)
		return 0;
	return m_params[index - 1];
}
