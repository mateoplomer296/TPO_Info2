/*
 * Triosc.cpp
 *
 *  Created on: 4 ago. 2026
 *      Author: joaqu
 */

#include <TriOsc/Triosc.h>

Triosc::Triosc(uint32_t freq_hz, uint16_t amplitude):Oscilador(freq_hz, amplitude) {
	// TODO Auto-generated constructor stub

}
uint16_t Triosc::lookupShape(uint32_t phase, uint16_t amplitud)
{
	uint32_t triangle_phase = (phase & 0x80000000) ? ~phase : phase;

	// triangle_phase va de 0 a 0x7FFFFFFF (31 bits).
	// Le restamos 2^30 para centrarlo en 0 (-2^30 .. 2^30), lo escalamos
	// a -pico .. +pico y lo recentramos en 512.
	int32_t pico = ((int32_t)amplitud * 511) >> 9;
	int32_t centered = (int32_t)triangle_phase - 0x40000000;
	return (uint16_t)(512 + (int32_t)(((int64_t)centered * pico) >> 30));
}
Triosc::~Triosc() {
	// TODO Auto-generated destructor stub
}

