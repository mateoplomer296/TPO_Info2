/*
 * Squareosc.cpp
 *
 *  Created on: 3 ago. 2026
 *      Author: joaqu
 */

#include "Squareosc.h"

Squareosc::Squareosc(uint32_t freq_hz, uint16_t amplitude):Oscilador(freq_hz, amplitude)
{

}

uint16_t Squareosc::lookupShape(uint32_t phase, uint16_t amplitud)
{
	// Centrada en 512: primera mitad del ciclo arriba, segunda mitad abajo.
	// pico = amplitud*511/512 -> con amplitud 512 va de 1 a 1023 (igual que la senoidal)
	int32_t pico = ((int32_t)amplitud * 511) >> 9;
	return (uint16_t)((phase & 0x80000000) ? (512 - pico) : (512 + pico));
}

Squareosc::~Squareosc() {}

