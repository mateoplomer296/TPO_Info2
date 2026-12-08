/*
 * Sawosc.cpp
 *
 *  Created on: 4 ago. 2026
 *      Author: joaqu
 */

#include <SawOsc/Sawosc.h>

Sawosc::Sawosc(uint32_t freq_mHz, uint16_t amplitude):Oscilador(freq_mHz, amplitude)
{

}

uint16_t Sawosc::lookupShape(uint32_t phase, uint16_t amplitud)
{
	// Rampa con signo: -2^31 .. 2^31-1, escalada a -pico .. +pico y recentrada en 512
	int32_t pico = ((int32_t)amplitud * 511) >> 9;
	int32_t centered = (int32_t)(phase - 0x80000000u);
	return (uint16_t)(512 + (int32_t)(((int64_t)centered * pico) >> 31));
}

Sawosc::~Sawosc() {}

