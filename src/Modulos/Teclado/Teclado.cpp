/*******************************************************************************************************************************//**
 *
 * @file		teclado.cpp
 * @brief		Descripcion del modulo
 * @date		24 jul. 2022
 * @author		Ing. Marcelo Trujillo
 *
 **********************************************************************************************************************************/

/***********************************************************************************************************************************
 *** INCLUDES
 **********************************************************************************************************************************/
#include "Teclado.h"

/***********************************************************************************************************************************
 *** DEFINES PRIVADOS AL MODULO
 **********************************************************************************************************************************/

/***********************************************************************************************************************************
 *** MACROS PRIVADAS AL MODULO
 **********************************************************************************************************************************/

/***********************************************************************************************************************************
 *** TIPOS DE DATOS PRIVADOS AL MODULO
 **********************************************************************************************************************************/

/***********************************************************************************************************************************
 *** TABLAS PRIVADAS AL MODULO
 **********************************************************************************************************************************/

/***********************************************************************************************************************************
 *** VARIABLES GLOBALES PUBLICAS
 **********************************************************************************************************************************/

/***********************************************************************************************************************************
 *** VARIABLES GLOBALES PRIVADAS AL MODULO
 **********************************************************************************************************************************/

/***********************************************************************************************************************************
 *** IMPLEMENTACION DE LOS METODODS DE LA CLASE
 **********************************************************************************************************************************/

Teclado::Teclado ( Gpio **r , Gpio **s  ):m_ret(r),m_scn(s)
{

	m_TeclaEstadoInicial = 0 ;
	m_ContadorRelease = 0;
	m_TeclaCantidadDeRebotes  = NO_KEY;
	m_BufferTeclado = NO_KEY;
	m_BufferTecladoSuelto = NO_KEY;
	m_TeclaConfirmada = NO_KEY;
	m_UltimaTecla = NO_KEY;
	m_MaxRebotes = 4 ;
	uint8_t i;
	if ( m_scn )
	{
		for (i = 0 ; m_scn[i]; i++);
		m_MaxScans = i ;
	}

	for (i = 0 ; m_ret[i]; i++);
	m_MaxReturns = i;

	InstalarPerifericoTemporizado(this);
}


Teclado::~Teclado() {}
///***********************************************************************************************************************************
// *** TABLAS PRIVADAS AL MODULO
// **********************************************************************************************************************************/
// ---- DEBUG TEMPORAL: mirar en la vista Expressions del debugger ----
volatile uint8_t  g_dbgTeclaHW      = NO_KEY;	// ultima lectura cruda distinta de NO_KEY
volatile uint32_t g_dbgDetecciones  = 0;		// cuantos ticks se leyo alguna tecla
volatile uint32_t g_dbgTicks        = 0;		// cuantas veces corrio el handler
volatile uint32_t g_dbgPin0Reposo   = 0;		// GPIO->PIN[0] con todas las columnas en reposo
volatile uint32_t g_dbgPin1Reposo   = 0;		// GPIO->PIN[1] con todas las columnas en reposo
volatile uint8_t  g_dbgConfirmada   = NO_KEY;	// ultima tecla confirmada por el antirrebote
volatile uint32_t g_dbgPin0Col[5];				// GPIO->PIN[0] con la columna i activa
volatile uint32_t g_dbgPin1Col[5];				// GPIO->PIN[1] con la columna i activa
volatile uint32_t g_dbgDir0, g_dbgDir1;			// GPIO->DIR[0] y GPIO->DIR[1]
volatile uint8_t  g_dbgMascara[5];			// rets en bajo (bit j) con la columna i activa
volatile uint8_t  g_dbgTrabados;				// rets en bajo con todas las columnas liberadas

void Teclado::HandlerDelPeriferico ( void )
{
	uint8_t  tecla;
	g_dbgTicks++;
	tecla = TecladoHW ( );
	g_dbgPin0Reposo = GPIO->PIN[0];		// TecladoHW deja las columnas en reposo
	g_dbgPin1Reposo = GPIO->PIN[1];
	if ( tecla != NO_KEY )
	{
		g_dbgTeclaHW = tecla;
		g_dbgDetecciones++;
	}
	TecladoSW ( tecla );
	if ( m_TeclaConfirmada != NO_KEY )
		g_dbgConfirmada = m_TeclaConfirmada;
}

uint8_t Teclado::TecladoHW ( void )
{
	if ( m_scn )
	{
		// 1) Rets con TODAS las columnas liberadas: si alguno esta en bajo,
		//    no lo baja ninguna columna ("ret trabado")
		uint32_t retTrabados = 0;
		for ( uint8_t k = 0 ; k < m_MaxScans ; k++ )
			m_scn[k]->SetPin() ;
		for ( volatile uint8_t d = 0 ; d < 20 ; d++ );
		for ( uint8_t j = 0 ; j < m_MaxReturns ; j++ )
			if ( m_ret[j]->GetPin( ) )
				retTrabados |= ( 1u << j );
		g_dbgTrabados = retTrabados;

		// 2) Escaneo COMPLETO: para cada columna guardo que rets ve en bajo
		//    (bit j = ret j en bajo). No corto en la primera tecla, asi en el
		//    debugger se ve todo lo que lee el teclado al apretar fuerte.
		uint32_t mascara[8];
		for ( uint8_t i = 0 ; i < m_MaxScans ; i++)
		{
			for ( uint8_t k = 0 ; k < m_MaxScans ; k++ )
				m_scn[k]->SetPin() ;
			m_scn[i]->ClrPin();
			for ( volatile uint8_t d = 0 ; d < 20 ; d++ );

			mascara[i] = 0;
			for ( uint8_t j = 0 ; j < m_MaxReturns ; j++)
				if ( m_ret[j]->GetPin( ) )
					mascara[i] |= ( 1u << j );

			if ( i < 5 )
			{
				g_dbgMascara[i] = mascara[i];		// DEBUG TEMPORAL
				g_dbgPin0Col[i] = GPIO->PIN[0];
				g_dbgPin1Col[i] = GPIO->PIN[1];
			}
		}
		// Dejo todas las columnas en reposo
		for ( uint8_t k = 0 ; k < m_MaxScans ; k++ )
			m_scn[k]->SetPin() ;

		// 3) Decision (igual que antes): primera columna, primer ret en bajo,
		//    ignorando los rets trabados
		for ( uint8_t i = 0 ; i < m_MaxScans ; i++)
			for ( uint8_t j = 0 ; j < m_MaxReturns ; j++)
				if ( ( mascara[i] & ~retTrabados ) & ( 1u << j ) )
				{
					m_UltimaTecla = j + i * m_MaxReturns ;
					return m_UltimaTecla ;
				}

		// Si la ultima tecla leida tiene su ret trabado, la sigo reportando
		if ( m_UltimaTecla != NO_KEY &&
			 ( retTrabados & ( 1u << ( m_UltimaTecla % m_MaxReturns ) ) ) )
			return m_UltimaTecla ;

		m_UltimaTecla = NO_KEY ;
	}
	else
	{
		for ( uint8_t j = 0 ; j < m_MaxReturns ; j++)
		{
			if ( m_ret[j]->GetPin( ) )
				return j  ;
		}
	}
	return NO_KEY;
}




void Teclado::TecladoSW ( uint8_t TeclaEstadoActual )
{
	if ( TeclaEstadoActual == NO_KEY )
	{
		// Si había una tecla confirmada y ahora no hay ninguna -> release
		if(m_TeclaConfirmada != NO_KEY)
		{
			m_ContadorRelease++;
				if ( m_ContadorRelease >= m_MaxRebotes )
				{
					m_BufferTecladoSuelto = m_TeclaConfirmada;
					m_TeclaConfirmada = NO_KEY;
					m_ContadorRelease = 0;
				}

			m_TeclaCantidadDeRebotes = 0;
			m_TeclaEstadoInicial = NO_KEY;
			return;
		}

		// NoFue presionada o esta rebotando
		m_TeclaCantidadDeRebotes = 0;
		m_TeclaEstadoInicial = NO_KEY;
		return ;
	}
	if ( TeclaEstadoActual == m_TeclaConfirmada )
	{
	    m_ContadorRelease = 0;
	}

	if ( m_TeclaCantidadDeRebotes == 0 )
	{
		m_TeclaEstadoInicial = TeclaEstadoActual;
		m_TeclaCantidadDeRebotes ++;
		return;
	}

	if ( TeclaEstadoActual == m_TeclaEstadoInicial )
	{
		if ( m_TeclaCantidadDeRebotes < m_MaxRebotes )
		{
			m_TeclaCantidadDeRebotes ++;
			return;
		}

		if (m_TeclaCantidadDeRebotes == m_MaxRebotes )
		{
			m_BufferTecladoSuelto = m_TeclaConfirmada; // release de la anterior
			m_BufferTeclado = TeclaEstadoActual;	// press de la nueva
			m_TeclaConfirmada = TeclaEstadoActual;
			m_TeclaCantidadDeRebotes ++;
		}
	}
	else
	{
		m_TeclaCantidadDeRebotes = 0;
		m_TeclaEstadoInicial = NO_KEY;
	}
	return ;
}




uint8_t	Teclado::GetKey( void )
{
	 uint8_t key = m_BufferTeclado;
	m_BufferTeclado = NO_KEY;
	return key;
}

uint8_t Teclado::GetKeyReleased(void)
{
    uint8_t key = m_BufferTecladoSuelto;
    m_BufferTecladoSuelto = NO_KEY;
    return key;
}
