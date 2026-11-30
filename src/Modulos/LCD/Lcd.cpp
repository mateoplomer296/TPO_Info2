/*
 * lcd.cpp
 *
 *  Created on: 11 jul. 2023
 *      Author: Marcelo
 */

#include <Lcd.h>

// Demora corta para el pulso de EN (el HD44780 pide E en alto >= 450 ns).
// volatile para que el optimizador no la elimine.
static inline void lcdDelayCorto(void)
{
	for (volatile uint32_t d = 0; d < 20; d++);
}

Lcd::~Lcd() {
	// TODO Auto-generated destructor stub
}

bool Lcd::Set( const char *string , uint8_t line , uint8_t pos )
{
	uint8_t i ;

	// Nibbles necesarios: 2 por el comando de posicion + 2 por caracter
	uint32_t largo = 0;
	while ( string[ largo ] != '\0' )
		largo++;
	uint32_t necesarios = 2 * ( 1 + largo );

	// Lugar libre en el buffer circular. Se deja siempre al menos 2 nibbles
	// vacios para que InxIn nunca alcance a InxOut (eso se veria como vacio).
	uint32_t usados = ( m_lcdInxIn + LCD_BUFFER_SIZE - m_lcdInxOut ) % LCD_BUFFER_SIZE;
	if ( necesarios + 2 > LCD_BUFFER_SIZE - usados )
		return false;	// no entra: no escribo nada para no pisar lo encolado

	switch( line )
	{
		case 0:
			Push( pos + ( 0x80 | LINE_1_ADDRESS ), LCD_CONTROL );
			break;
		case 1:
			Push( pos + ( 0x80 | LINE_2_ADDRESS ), LCD_CONTROL );
			break;
	}
	for(i = 0; string[ i ] != '\0'; i++ )
		Push( string[ i ], LCD_DATA );

	return true;
}

Lcd::Lcd( Gpio** bus):m_bus( bus )
{
	uint8_t i;
	m_lcdInxIn = 0;
	m_lcdInxOut = 0;;
	m_lcdDataCount = 0;
	m_lcdEspera = 0;
	InstalarPerifericoTemporizado(this);

	m_bus[LCD_EN]->ClrPin();		// EN = 0

	// Demora
	for (volatile uint32_t i = 0 ; i < 1000000 ; i++);

	// Ponemos el dato en el bus

	for( i = 0 ; i < 3 ; i++ )
	{
		m_bus[LCD_D4]->SetPin();	// Configuracion en 8 bits
		m_bus[LCD_D5]->SetPin();
		m_bus[LCD_D6]->ClrPin();
		m_bus[LCD_D7]->ClrPin();

		m_bus[LCD_RS]->ClrPin();	// RS = 0 => comando
		lcdDelayCorto();
		m_bus[LCD_EN]->SetPin();	// EN = 1 => Habilito => entreo el dato
		lcdDelayCorto();
		m_bus[LCD_EN]->ClrPin();	// EN = 0

		// Demora
		for (volatile uint32_t i = 0 ; i < 10000 ; i++);
	}

	// Configuracion en 4 bits
	m_bus[LCD_D4]->ClrPin();
	m_bus[LCD_D5]->SetPin();
	m_bus[LCD_D6]->ClrPin();
	m_bus[LCD_D7]->ClrPin();

	m_bus[LCD_RS]->ClrPin();
	lcdDelayCorto();
	m_bus[LCD_EN]->SetPin();
	lcdDelayCorto();
	m_bus[LCD_EN]->ClrPin();

	// Demora
	for (volatile uint32_t i = 0 ; i < 10000 ; i++);

	// A partir de aca el LCD pasa a 4 bits !!!
	// DL = 0: 4 bits de datos
	// N  = 1 : 2 lineas
	// F  = 0 : 5x7 puntos
	Push( 0x28 , LCD_CONTROL );
	// D = 0 : display OFF
	// C = 0 : Cursor OFF
	// B = 0 : Blink OFF
	Push( 0x08 , LCD_CONTROL);
	// I/D = 1 : Incrementa puntero
	// S   = 0 : NO Shift Display
	Push( 0x06 , LCD_CONTROL);
	// Activo el LCD y listo para usar !
	// D = 1 : display ON
	// C = 0 : Cursor OFF
	// B = 0 : Blink OFF
	Push( 0x0C , LCD_CONTROL);
	// clear display
	Push( 0x01 , LCD_CONTROL);
}


int8_t Lcd::Push( uint8_t data , uint8_t control )
{
	m_lcdBuffer [ m_lcdInxIn ] = ( data >> 4 ) & 0x0f;
	if ( control == LCD_CONTROL )
		m_lcdBuffer [ m_lcdInxIn ] |= 0x80;	// Conrol

	m_lcdInxIn ++;

	m_lcdBuffer [ m_lcdInxIn ] = data & 0x0f;
	if ( control == LCD_CONTROL )
	{
		m_lcdBuffer [ m_lcdInxIn ] |= 0x80; // Conrol
		// Clear display (0x01) y Return home (0x02/0x03) tardan ~1.5 ms:
		// marco el ultimo nibble para que el handler espere antes del siguiente
		if ( data >= 0x01 && data <= 0x03 )
			m_lcdBuffer [ m_lcdInxIn ] |= 0x40;
	}

	m_lcdDataCount += 2;

	m_lcdInxIn ++;
	m_lcdInxIn %= LCD_BUFFER_SIZE;

	return 0;
}


int16_t Lcd::Pop( void )
{
	uint8_t dato;

	if ( m_lcdInxOut == m_lcdInxIn )
		return -1;

	dato = m_lcdBuffer [ m_lcdInxOut ] ;

	m_lcdDataCount --;

	m_lcdInxOut ++;
	m_lcdInxOut %= LCD_BUFFER_SIZE;

	return dato;
}


void Lcd::HandlerDelPeriferico( void )
{
	int16_t data;

	// Esperando que el LCD termine un comando lento
	if ( m_lcdEspera > 0 )
	{
		m_lcdEspera--;
		return;
	}

	if ( ( data = Pop( ) ) == -1 )
		return;

	for (uint8_t i = 0 ; i < 4 ; i++ )
	{
		if ( ( ((uint8_t) data) >> i ) & 0x01 )
			m_bus[i]->SetPin();
		else
			m_bus[i]->ClrPin();
	}

	if( ( (uint8_t) data ) & 0x80 )
		m_bus[LCD_RS]->ClrPin();		// Control
	else
		m_bus[LCD_RS]->SetPin();		// Dato

	lcdDelayCorto();                 // setup de RS/datos antes de subir E
	m_bus[LCD_EN]->SetPin();
	lcdDelayCorto();                 // E en alto >= 450 ns
	m_bus[LCD_EN]->ClrPin();
	lcdDelayCorto();                 // hold

	if ( ( (uint8_t) data ) & 0x40 )
		m_lcdEspera = 3;             // 3 ms extra (el clear pide ~1.5 ms)
}
