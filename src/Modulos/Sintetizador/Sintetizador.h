/*
 * Sintetizador.h
 *
 *  Created on: 27 oct. 2026
 *      Author: joaqu
 */

#ifndef MODULOS_SINTETIZADOR_SINTETIZADOR_H_
#define MODULOS_SINTETIZADOR_SINTETIZADOR_H_
#include "LPC845.h"
#include "teclado.h"
#include "Oscilador.h"
#include "Sineosc.h"
#include "Squareosc.h"
#include "Triosc.h"
#include "Sawosc.h"
#include "ADSR.h"
#include "AdcScanner.h"
#include "Lcd.h"
#include <cstdio>
#include <cstring>
#define TICKS_LCD 2000
#define LCD_REFRESH_MS 100   // cada ~34 ms en salir (1 nibble por ms)
#define LCD_UMBRAL_POTE  30

class Sintetizador : public PerifericoTemporizado{
public:
enum Estado{STANDALONE, REMOTE};
Sintetizador(Teclado& teclado, ADCScanner& scanner, Lcd& lcd);
void ejecutar();                    // se llama en el while del main
void cambiarEstado(Estado nuevo);
uint16_t generarSample();
void remoteTecla(uint8_t id, uint16_t valor);
void remotePote(uint8_t id, uint16_t valor);
virtual ~Sintetizador();
void HandlerDelPeriferico(void);


private:
	Estado m_estado;
	Teclado&    m_teclado;
	ADCScanner& m_scanner;
	Lcd& m_LCD;

	Sineosc   m_sine;
	Squareosc m_square;
	Sawosc    m_saw;
	Triosc    m_tri;
	Sineosc   m_modOsc;           // el modulador sigue siendo senoidal

	Oscilador* m_ondas[4];        // las 4 ondas, para recorrerlas
	Oscilador* m_osc;             // la activa
	uint8_t    m_onda;

	ADSR m_car;
	ADSR m_mod;
	uint8_t m_adsr; 	//para alternar config de pots car y mod

	uint32_t m_frecBase;
	uint32_t m_phaseIncBase;
	uint32_t m_ratio;
	int32_t  m_fmIndice;
	volatile int32_t m_fmProfundidad;	// factor de FM precalculado para la ISR de audio
	uint32_t m_valores[7]; // valores para el LCD
	uint32_t m_msgValor;
	volatile uint32_t m_lcdTicks;
	volatile uint32_t m_lcdRefresh;   // ms que faltan para poder volver a escribir el LCD
	uint32_t m_lcdPoteTicks;

	uint16_t m_valoresPrev[7];
	bool     m_valoresListo;
	const char* m_msgNombre;

	uint8_t m_modo; 	// para alternar standalone y remoto
	uint8_t m_teclaSonando;	// tecla fisica que esta sonando (NO_KEY si ninguna)
	int8_t   m_octava;		// desplazamiento de octava: OCTAVA_MIN..OCTAVA_MAX
	uint32_t m_notaBase;	// frecuencia de la ultima nota tocada, sin octava (mHz)
	uint32_t conOctava(uint32_t frec) const;

	uint16_t    m_potPrev[8];
	char        m_lcdPrev[2][LCD_LINE_SIZE + 1];

	const uint32_t NOTAS[32] =
			{
			    // Octava 3
			    174614,  // [5]  Fa 3
			    184997,  // [6]  Fa# 3
			    195998,  // [7]  Sol 3
			    207652,  // [8]  Sol# 3
			    220000,  // [9]  La 3
			    233082,  // [10] La# 3
			    246942,  // [11] Si 3

			    // Octava 4
			    261626,  // [12] Do 4 (Central)
			    277183,  // [13] Do# 4
			    293665,  // [14] Re 4
			    311127,  // [15] Re# 4
			    329628,  // [16] Mi 4
			    349228,  // [17] Fa 4
			    369994,  // [18] Fa# 4
			    391995,  // [19] Sol 4
			    415305,  // [20] Sol# 4
			    440000,  // [21] La 4
			    466164,  // [22] La# 4
			    493883,  // [23] Si 4

				//  Octava 5
				523251,  // [24] Do 5
				554365,  // [25] Do# 5
				587330,  // [26] Re 5
				622254,  // [27] Re# 5
				659255,  // [28] Mi 5
				698456,  // [29] Fa 5
				739989,  // [30] Fa# 5
				783991,   // [31] Sol 5
				830610, // [32] Sol# 5
				880000, // [33] La 5
				932330, // [34] La# 5
				987770, // [35] Si 5
				1046500, // [36] Do 6
			};
		uint16_t m_paramRemoto[8] = {0};


private:


	void atenderTeclado();     // notas, siempre activo
	void atenderBotones(uint8_t boton);     // eventos de función, siempre activo
	void actualizarProfundidadFM();         // precalcula el factor de FM para la ISR
	void estadoStandalone();   // los parámetros vienen de los pots
	void estadoRemote();       // los parámetros vienen de la UART
	void aplicarFrecuencia();
	void siguienteOnda();
	void iniciarRemoteUart();
	void ticksLCD();
	void actualizarLCD();
	void detectarCambio();




};

#endif /* MODULOS_SINTETIZADOR_SINTETIZADOR_H_ */
