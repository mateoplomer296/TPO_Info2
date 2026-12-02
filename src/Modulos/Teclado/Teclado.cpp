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


void Teclado::HandlerDelPeriferico ( void )
{
	uint8_t  tecla;
	tecla = TecladoHW ( );
	TecladoSW ( tecla );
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

		// 2) Escaneo COMPLETO: para cada columna guardo que rets ve en bajo
		//    (bit j = ret j en bajo).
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
