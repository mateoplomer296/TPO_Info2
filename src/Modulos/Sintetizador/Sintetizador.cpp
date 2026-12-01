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

// ---------------------------------------------------------------------
// Indice de modulacion FM a partir del pote (0..4095) -> 0.0 .. FM_INDICE_MAX
// en punto fijo Q8 (256 = indice 1.0). Con el pote en 0 la FM se apaga y
// queda la onda pura; indices de 1 a 5 ya cambian mucho el timbre.
// ---------------------------------------------------------------------
#define FM_INDICE_MAX  8

#define OCTAVA_MIN    -2
#define OCTAVA_MAX     2
#define FREC_MOD_MAX   11000000   // mHz: tope del modulador, justo debajo de Nyquist

// Canal del ADC (getParam) de cada pote. Para reordenar los potes fisicos
// alcanza con cambiar estos numeros.
#define POT_ATTACK     3
#define POT_DECAY      2
#define POT_SUSTAIN    1
#define POT_RELEASE    4
#define POT_VOLUMEN    5
#define POT_FM         6
#define POT_RATIO      7

static int32_t indiceFM(uint16_t pot)
{
	return (int32_t)(((uint32_t)pot * (FM_INDICE_MAX * 256)) / 4095);
}

Sintetizador::Sintetizador(Teclado& t, ADCScanner& s,Lcd& lcd) :
	m_estado(STANDALONE), m_teclado(t), m_scanner(s), m_LCD(lcd),
    m_sine(440000, 512), m_square(440000, 512),
    m_saw(440000, 512),  m_tri(440000, 512),
    m_modOsc(880000, 512),
    m_onda(0), m_adsr(0), m_frecBase(440000),
	m_phaseIncBase(0), m_ratio(2), m_fmIndice(0), m_fmProfundidad(0), m_modo(0)
{
	m_ondas[0] = &m_sine;
	m_ondas[1] = &m_square;
	m_ondas[2] = &m_saw;
	m_ondas[3] = &m_tri;
	m_osc = m_ondas[0];
	m_teclaSonando = NO_KEY;
	m_octava = 0;
	m_notaBase = 440000;
	m_lcdTicks = 0;
	m_lcdRefresh = 0;
	m_msgNombre = "";
	m_msgValor = 0;
	m_valoresListo = false;
	memset(m_potPrev, 0, sizeof(m_potPrev));
	memset(m_lcdPrev, 0, sizeof(m_lcdPrev));
	// Envolvente del modulador con valores utiles de arranque. Si no, queda con
	// los defaults del ADSR (incremento 1 por sample = ~23 s de attack) y la
	// FM no se oye hasta que alguien edite la envolvente MOD con los potes.
	m_mod.setAttack(0);      // 10 ms
	m_mod.setDecay(0);       // 10 ms
	m_mod.setSustain(4095);  // 100 %
	m_mod.setRelease(400);   // ~500 ms
	m_mod.setVolumen(4095);  // 100 %

	InstalarPerifericoTemporizado(this);
}
// ---------------------------------------------------------------------
// FM: desviacion de frecuencia = indice * frecuencia del modulador * mod(t)
//   desviacion = mod_sample/512 * (m_fmIndice/256) * phaseIncMod
//              = mod_sample * (m_fmIndice * phaseIncMod) / 2^17
// Se precalcula m_fmProfundidad = (m_fmIndice * phaseIncMod) >> 24 (64 bits,
// aca en el loop principal) y en la ISR queda mod_sample * m_fmProfundidad << 7.
// Maximo: 2048 * 1,6e9 >> 24 = ~190000 -> mod_sample * eso entra en 32 bits.
// ---------------------------------------------------------------------
void Sintetizador::actualizarProfundidadFM()
{
	m_fmProfundidad = (int32_t)(((uint64_t)(uint32_t)m_fmIndice * m_modOsc.getPhaseInc()) >> 24);
}

void Sintetizador::ejecutar()
{
	atenderTeclado();    // en cualquier estado se puede tocar

	switch(m_estado)
	{
		case STANDALONE: estadoStandalone(); break;
		case REMOTE:     estadoRemote();     break;
	}

	actualizarProfundidadFM();   // indice o frecuencia del modulador pueden haber cambiado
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

	// Primero el release y despues el press: si llegan los dos en la misma pasada
	// (se paso de una tecla a otra) la nota nueva no se tiene que cortar.
	// Ademas solo se apaga si se solto la tecla que esta sonando.
	if(teclaSuelta != NO_KEY && teclaSuelta == m_teclaSonando)
		{
			m_car.noteOff();
			m_mod.noteOff();
			m_teclaSonando = NO_KEY;
		}

	if(tecla != NO_KEY && tecla < 32)
		{
		  m_notaBase = NOTAS[tecla];
		  m_frecBase = conOctava(m_notaBase);
		  aplicarFrecuencia();
		  m_car.noteOn();
		  m_mod.noteOn();
		  m_teclaSonando = tecla;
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
	case 34: //Modo Standalone/Remoto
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
	case 35: //Preset anterior

		break;
	case 36: //Preset siguiente

		break;
	case 37:  //Guardar preset actual

		break;

	case 38: // octava abajo
	case 39: // octava arriba
		if(boton == 38 && m_octava > OCTAVA_MIN) m_octava--;
		if(boton == 39 && m_octava < OCTAVA_MAX) m_octava++;
		// si hay una nota sonando, cambia de octava en el momento
		m_frecBase = conOctava(m_notaBase);
		aplicarFrecuencia();
		break;
	}
}

// Aplica el desplazamiento de octava: cada octava duplica (o divide a la mitad) la frecuencia
uint32_t Sintetizador::conOctava(uint32_t frec) const
{
	if(m_octava >= 0)
		return frec << m_octava;
	return frec >> (-m_octava);
}
void Sintetizador::estadoStandalone()//ignorar uart, valores adsr por pots
{
	if(m_adsr == 0)
	{
		m_car.setAttack(m_scanner.getParam(POT_ATTACK));
		m_car.setDecay(m_scanner.getParam(POT_DECAY));
		m_car.setSustain(m_scanner.getParam(POT_SUSTAIN));
		m_car.setRelease(m_scanner.getParam(POT_RELEASE));
		m_car.setVolumen(m_scanner.getParam(POT_VOLUMEN));
	}
	else
	{
		m_mod.setAttack(m_scanner.getParam(POT_ATTACK));
		m_mod.setDecay(m_scanner.getParam(POT_DECAY));
		m_mod.setSustain(m_scanner.getParam(POT_SUSTAIN));
		m_mod.setRelease(m_scanner.getParam(POT_RELEASE));
		m_mod.setVolumen(m_scanner.getParam(POT_VOLUMEN));
	}

	m_fmIndice = indiceFM(m_scanner.getParam(POT_FM));
	uint32_t ratio = ratioConHisteresis(m_scanner.getParam(POT_RATIO), m_ratio); 	//ratio y fmindice se manejan siempre
	if(ratio != m_ratio)
	{
		m_ratio = ratio;
		aplicarFrecuencia();   // el modulador cambia de frecuencia en el momento, no recien en la proxima nota
	}

	// valores para el LCD
	m_valores[0] = m_scanner.getParam(POT_ATTACK);
	m_valores[1] = m_scanner.getParam(POT_DECAY);
	m_valores[2] = m_scanner.getParam(POT_SUSTAIN);
	m_valores[3] = m_scanner.getParam(POT_RELEASE);
	m_valores[4] = m_ratio;
	m_valores[5] = m_scanner.getParam(POT_FM);
	m_valores[6] = m_scanner.getParam(POT_VOLUMEN);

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
	// El modulador no puede pasar de Nyquist (11025 Hz): con octava +2 y ratio 8
	// llegaria a ~33 kHz y el phaseInc no entra en 32 bits
	uint32_t frecMod = m_frecBase * m_ratio;
	if(frecMod > FREC_MOD_MAX)
		frecMod = FREC_MOD_MAX;
	m_modOsc.setFreq(frecMod);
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

	// FM: desviacion = mod_sample * m_fmProfundidad << 7   (ver actualizarProfundidadFM)
	// Solo aritmetica de 32 bits: esto corre en la ISR de audio a 22 kHz.
	// La cuenta se hace en uint32 a proposito: el acumulador de fase es modulo 2^32.
	int32_t mod_sample = (int32_t)m_modOsc.nextSample(m_mod.getAmplitud()) - 512;
	uint32_t desviacion = (uint32_t)(mod_sample * m_fmProfundidad) << 7;

	m_osc->setPhaseInc(m_phaseIncBase + desviacion);
	return m_osc->nextSample(m_car.getAmplitud());
}
void Sintetizador::ticksLCD()
{
    if(m_lcdTicks > 0)
        m_lcdTicks--;
    if(m_lcdRefresh > 0)
        m_lcdRefresh--;
}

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
    // Linea 1: mensaje del pote a la izquierda (12 caracteres) y, fijo a la
    // derecha, que envolvente estan editando los potes: CAR o MOD
    // Linea 1 (16 caracteres): "Att: 4095 +1 CAR"
    //   mensaje del pote (9) + octava (2) + envolvente que se edita (3)
    snprintf(l1, sizeof(l1), "%-9.9s %+d %s", tmp, (int)m_octava, (m_adsr == 0) ? "CAR" : "MOD");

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
		m_notaBase = NOTAS[id];
		m_frecBase = conOctava(m_notaBase);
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
			m_fmIndice = indiceFM(valor);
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
