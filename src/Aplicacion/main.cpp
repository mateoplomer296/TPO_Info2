#include "Inicializar.h"


void CallbackAudio()
{
	DacWrite(Synth.generarSample());
}

int main(void) {
CTimer_SetHandler( CallbackAudio );
Inicializar();
InicializarTimerAudio();

    while(1)
    {
    	 Synth.ejecutar();
    }
    return 0 ;
}





