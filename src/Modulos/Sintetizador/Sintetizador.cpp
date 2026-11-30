/*
 * Sintetizador.cpp
 *
 *  Created on: 27 oct. 2026
 *      Author: joaqu
 */

#include <Sintetizador/Sintetizador.h>
#include <ModoRemoto/MaquinaEstadosUart.h>

// ---------------------------------------------------------------------
// Ratio 1..8 a partir del pote (0..4095), con histeresis.
// El rango se divide en 8 bandas iguales de 512 cuentas. Para cambiar de
// ratio el pote tiene que entrar RATIO_HIST cuentas dentro de la banda
// nueva; asi el ruido del ADC en el borde entre dos bandas no lo hace saltar.
// ---------------------------------------------------------------------
#define RATIO_BANDA  512
#define RATIO_HIST   60

static uint32_t ratioConHisteresis(uint16_t raw, uint32_t ratioActual)
{
	uint32_t nuevo = 1 + raw / RATIO_BANDA;          // 1..8
	if (nuevo > 8) nuevo = 8;

	if (nuevo > ratioActual)
	{
		uint32_t borde = (nuevo - 1) * RATIO_BANDA;   // inicio de la banda nueva
		if (raw < borde + RATIO_HIST)
			return ratioActual;                       // todavia muy cerca del borde
	}
	else if (nuevo < ratioActual)
	{
		uint32_t borde = nuevo * RATIO_BANDA;         // fin de la banda nueva
		if ((uint32_t)raw + RATIO_HIST > borde)
			return ratioActual;
	}
	return nuevo;
}

Sintetizador::Sintetizador(Teclado& t, ADCScanner& s,Lcd& lcd) :
	m_estado(STANDALONE), m_teclado(t), m_scanner(s), m_LCD(lcd),
    m_sine(440000, 512), m_square(440000, 512),
    m_saw(440000, 512),  m_tri(440000, 512),
    m_modOsc(880000, 512),
    m_onda(0), m_adsr(0), m_frecBase(440000),
	m_phaseIncBase(0), m_ratio(2), m_fmIndice(0), m_modo(0)
{
	m_ondas[0] = &m_sine;
	m_ondas[1] = &m_square;
	m_ondas[2] = &m_saw;
	m_ondas[3] = &m_tri;
	m_osc = m_ondas[0];
	m_lcdTicks = 0;
	m_lcdRefresh = 0;
	m_msgNombre = "";
	m_msgValor = 0;
	m_valoresListo = false;
	memset(m_potPrev, 0, sizeof(m_potPrev));
	memset(m_lcdPrev, 0, sizeof(m_lcdPrev));
	InstalarPerifericoTemporizado(this);
}
void Sintetizador::ejecutar()
{
	atenderTeclado();    // en cualquier estado se puede tocar

	switch(m_estado)
	{
		case STANDALONE: estadoStandalone(); break;
		case REMOTE:     estadoRemote();     break;
	}

	actualizarLCD();
}
//void Sintetizador::cambiarEstado(Estado nuevo)
//{
//	if(nuevo == m_estado) return;
//
//	// Acciones de entrada
//	if(nuevo == REMOTE)
//		/* avisar a Qt, desenganchar los pots */;
//
//
//	if(nuevo == STANDALONE)
//		/* desenganchar los pots para que no salten */;
//
//
//	m_estado = nuevo;
//}
void Sintetizador::atenderTeclado()
{
	  uint8_t tecla  = m_teclado.GetKey();
	  uint8_t teclaSuelta = m_teclado.GetKeyReleased();

	if(tecla != NO_KEY && tecla < 32)
		{
		  m_frecBase = NOTAS[tecla];
		  aplicarFrecuencia();
		  m_car.noteOn();
		  m_mod.noteOn();
		}

	if(teclaSuelta != NO_KEY)
		{
			m_car.noteOff();
			m_mod.noteOff();
		}
	if(tecla != NO_KEY && tecla >= 32 && tecla < 40) //botones
		{
		 	 atenderBotones(tecla);
		}
}
void Sintetizador::detectarCambio()
{
    static const char* const nombre[7] =
        { "Att", "Dec", "Sus", "Rel", "Ratio", "FM", "Vol" };

    for(uint8_t i = 0; i < 7; i++)
    {
        if(!m_valoresListo)
        {
            m_valoresPrev[i] = m_valores[i];
            continue;
        }

        uint16_t umbral = (i == 4) ? 1 : LCD_UMBRAL_POTE;

        int32_t d = (int32_t)m_valores[i] - (int32_t)m_valoresPrev[i];
        if(d >= (int32_t)umbral || d <= -(int32_t)umbral)
        {
            m_valoresPrev[i] = m_valores[i];
            m_msgNombre = nombre[i];
            m_msgValor  = m_valores[i];
            m_lcdTicks  = TICKS_LCD;
        }
    }
    m_valoresListo = true;
}
void Sintetizador::atenderBotones(uint8_t boton)
{
	switch(boton)
	{
	case 32: // siguiente forma de onda
		siguienteOnda();
		break;
	case 33: //Editar ADSR carrier/modulador
		m_adsr = (m_adsr + 1) % 2;
		break;
	case 34: //Preset anterior

		break;
	case 35: //Preset siguiente

		break;
	case 36: //Guardar preset actual

		break;
	case 37: //Modo Standalone/Remoto
		m_modo = (m_modo + 1) % 2;
		if(m_modo == 0)
		{
			m_valoresListo = false;
			m_estado = STANDALONE;
		}
		else
		{
			m_estado = REMOTE;
			iniciarRemoteUart();
		}
		break;

	case 38:
		break;
	case 39:
		break;
	}
}
void Sintetizador::estadoStandalone()//ignorar uart, valores adsr por pots
{
	if(m_adsr == 0)
	{
		m_car.setAttack(m_scanner.getParam(1));
		m_car.setDecay(m_scanner.getParam(2));
		m_car.setSustain(m_scanner.getParam(3));
		m_car.setRelease(m_scanner.getParam(4));
		m_car.setVolumen(m_scanner.getParam(5));
	}
	else
	{
		m_mod.setAttack(m_scanner.getParam(1));
		m_mod.setDecay(m_scanner.getParam(2));
		m_mod.setSustain(m_scanner.getParam(3));
		m_mod.setRelease(m_scanner.getParam(4));
		m_mod.setVolumen(m_scanner.getParam(5));
	}

	m_fmIndice = 500000 + (((uint32_t)m_scanner.getParam(6) * 1000000) / 4095);
	m_ratio = ratioConHisteresis(m_scanner.getParam(7), m_ratio); 	//ratio y fmindice se manejan siempre

	// valores para el LCD
	m_valores[0] = m_scanner.getParam(1);
	m_valores[1] = m_scanner.getParam(2);
	m_valores[2] = m_scanner.getParam(3);
	m_valores[3] = m_scanner.getParam(4);
	m_valores[4] = m_ratio;
	m_valores[5] = m_scanner.getParam(6);
	m_valores[6] = m_scanner.getParam(5);

	detectarCambio();
}
void Sintetizador::estadoRemote()//ignorar pots fisicos, manejado por uart
{
	MaquinaEstadosUart();
}
void Sintetizador::aplicarFrecuencia()
{
	m_osc->setFreq(m_frecBase);
	m_phaseIncBase = Oscilador::freqToPhaseInc(m_frecBase);
	m_modOsc.setFreq(m_frecBase * m_ratio);
}
void Sintetizador::siguienteOnda()
{
	m_onda = (m_onda + 1) % 4;
	m_osc  = m_ondas[m_onda];
	aplicarFrecuencia();   // la onda nueva arranca con la frecuencia actual
							//cada oscilador tiene su propio m_phaseInc
}
uint16_t Sintetizador::generarSample()
{
	m_car.update();
	m_mod.update();

	int32_t mod_sample = (int32_t)m_modOsc.nextSample(m_mod.getAmplitud()) - 512;
	int32_t desviacion = ((int32_t)((int64_t)mod_sample * (int32_t)m_fmIndice) >> 9);

	m_osc->setPhaseInc((uint32_t)((int32_t)m_phaseIncBase + desviacion));
	return m_osc->nextSample(m_car.getAmplitud());
}
void Sintetizador::ticksLCD()
{
    if(m_lcdTicks > 0)
        m_lcdTicks--;
    if(m_lcdRefresh > 0)
        m_lcdRefresh--;
}
/*
void Sintetizador::actualizarLCD()
{
	static const char* const onda[] = { "SEN", "CUA", "SIE", "TRI" };
	static const char* const modo[] = { "STANDALONE ", "REMOTE "};
	char l0[LCD_LINE_SIZE+1]; // linea 0
	char l1[LCD_LINE_SIZE+1]; // linea 1

	if(m_estado == STANDALONE)
	{
		snprintf(l0, LCD_LINE_SIZE, "%s %s", modo[0], onda[m_onda]);
		m_LCD.Set(l0, 0, 0);
	}
	else
	{
		snprintf(l0, LCD_LINE_SIZE, "%s %s", modo[1], onda[m_onda]);
		m_LCD.Set(l0, 0, 0);
	}

	if(m_lcdTicks > 0)
}
*/
void Sintetizador::actualizarLCD()
{
    static const char* const onda[] = { "SEN", "CUA", "SIE", "TRI" };
    static const char* const modo[] = { "STANDALONE", "REMOTE" };
    char l0[LCD_LINE_SIZE + 1];
    char l1[LCD_LINE_SIZE + 1];
    char tmp[LCD_LINE_SIZE + 1];

    // No escribir mas rapido de lo que el LCD puede sacar (1 nibble por ms)
    if(m_lcdRefresh > 0)
        return;

    snprintf(l0, sizeof(l0), "%-10s %-5s",
             modo[(m_estado == STANDALONE) ? 0 : 1], onda[m_onda]);

    // Siempre 16 caracteres, para que no queden restos del mensaje anterior
    if(m_lcdTicks > 0)
        snprintf(tmp, sizeof(tmp), "%s: %u", m_msgNombre, (unsigned)m_msgValor);
    else
        tmp[0] = '\0';
    snprintf(l1, sizeof(l1), "%-16s", tmp);

    // m_lcdPrev solo se actualiza si la linea realmente se encolo;
    // si el buffer estaba lleno se reintenta en el proximo refresco
    bool escribi = false;
    if(strcmp(l0, m_lcdPrev[0]) != 0 && m_LCD.Set(l0, 0, 0)) { strcpy(m_lcdPrev[0], l0); escribi = true; }
    if(strcmp(l1, m_lcdPrev[1]) != 0 && m_LCD.Set(l1, 1, 0)) { strcpy(m_lcdPrev[1], l1); escribi = true; }

    if(escribi)
        m_lcdRefresh = LCD_REFRESH_MS;
}
void Sintetizador::iniciarRemoteUart()
{
	MaquinaEstadosUart();
}

void Sintetizador::remoteTecla(uint8_t id, uint16_t valor)
{
	if(m_estado != REMOTE)
		return;
	if(valor != 0 && id < 32)// la tecla esta presionada valor =1
	{
		m_frecBase = NOTAS[id];
		aplicarFrecuencia();
		m_car.noteOn();
		m_mod.noteOn();
	}
	else // la tecla esta suelta valor = 0
	{
		m_car.noteOff();
		m_mod.noteOff();
	}
}
void Sintetizador::remotePote(uint8_t id, uint16_t valor)
{
	if(m_estado != REMOTE)
		return;
	switch(id)
	{
		case 0: // attack
			m_car.setAttack(valor);
			m_mod.setAttack(valor);
			break;
		case 1: // decay
			m_car.setDecay(valor);
			m_mod.setDecay(valor);
			break;
		case 2: // sustain
			m_car.setSustain(valor);
			m_mod.setSustain(valor);
			break;
		case 3: // release
			m_car.setRelease(valor);
			m_mod.setRelease(valor);
			break;
		case 4: // Mod Freq
			m_ratio = 1 + ((valor * 7) / 4095);
			aplicarFrecuencia();
			break;
		case 5: // FM
			m_fmIndice = 500000 + (((uint32_t)valor * 1000000) / 4095);
			break;
		case 6: // Volumen
			m_car.setVolumen(valor);
			m_mod.setVolumen(valor);
			break;
	}

}

void Sintetizador::HandlerDelPeriferico(void)
{
    ticksLCD();
}

Sintetizador::~Sintetizador() {
	// TODO Auto-generated destructor stub
}
