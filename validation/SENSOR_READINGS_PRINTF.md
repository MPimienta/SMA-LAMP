# Lecturas de sensores por printf

Rama: `feat/sensor-readings-printf`. PIC16F886 con cristal externo de
7,3728 MHz. Esta version muestra texto ASCII legible en un terminal serie:
`printf` utiliza `putch` y el transmisor USART. No implementa las tramas
binarias de SMA-COMP ni la recepcion de comandos.

## Conexion y terminal

Configurar el puerto COM a **9600 baudios, 8 bits, sin paridad, 1 bit de
parada y sin control de flujo**. Solo una aplicacion debe abrir el puerto.
El generador usa `BRG16=1`, `BRGH=1` y `SPBRGH:SPBRG=191`; la frecuencia
fisica del cristal debe coincidir con la configurada.

| Senal | Conector | PIC16F886 | Patilla DIP-28 |
| --- | --- | --- | --- |
| Salida analogica de ruido | J6.1 | RA0 / AN0 | 2 |
| Salida del LM35 | J6.2 | RA1 / AN1 | 3 |
| Salida del HIH-4000 | J6.3 | RA2 / AN2 | 4 |
| SDA de ambos sensores I2C | J4.1 | RC4 / SDA | 15 |
| SCL de ambos sensores I2C | J4.2 | RC3 / SCL | 14 |
| TX hacia el PC | J3.3 | RC6 / TX | 17 |
| RX desde el PC, sin uso en esta version | J3.2 | RC7 / RX | 18 |
| Masa de USART | J3.1 | GND | - |

Con el cable TTL-232R-RPi: amarillo (RX del cable) a J3.3, negro a J3.1;
naranja (TX del cable) corresponde a J3.2. Identificar el contacto 1 por el
esquema y el pad rectangular, no por una orientacion supuesta de la foto.

**J6 contiene tres senales, sin alimentacion ni masa. J4.3 es PWM/RC2,
no alimentacion ni masa.** Los sensores necesitan una masa comun y su
alimentacion correspondiente. El ADC usa VDD como referencia, nominalmente
5 V. El HIH-4000 debe compartir esa alimentacion para que la conversion
ratiometrica sea valida. Comprobar el patillaje del encapsulado del LM35.

VEML7700 e iAQ-Core necesitan alimentacion y niveles I2C de 3,3 V; no deben
alimentarse directamente a 5 V. El iAQ-Core requiere 3,3 V +/- 0,1 V. El PCB
inspeccionado no incorpora la fuente de 3,3 V ni los pull-up de estos sensores:
comprobar lo que aporta CA o el modulo utilizado y la adaptacion de nivel
con el PIC a 5 V.

## Lecturas y salida

- Ruido: muestreo nominal cada 10 ms y salida de la categoria maxima de
  cada segundo. Categorias: 0 para ADC 0..400, 1 para 401..900 y 2 para
  901..1023. No se imprimen las 100 muestras por segundo.
- Temperatura, humedad, luz y CO2 equivalente: lectura al arrancar y despues
  cada 5 s. Se imprimen valores con unidades y se indica cuando no hay una
  lectura valida. Las esperas I2C estan acotadas y permiten interrupciones.
- LM35: 10 mV/grado C, referencia ajustable con `ADC_REFERENCE_MV`.
  Las centesimas se presentan separando parte entera y decimal, sin `%f`.
  Dos decimales no implican exactitud de 0,01 C: con referencia de 5 V, el
  ADC de 10 bits equivale aproximadamente a 0,488 C por cuenta.
- HIH-4000: curva tipica y compensacion de temperatura, sin calibracion
  individual supuesta. Se muestra un porcentaje entero limitado a 0..100.
  Si la temperatura no es valida o esta fuera de 0..85 C, no se presenta
  humedad compensada como valida.
- VEML7700: direccion 0x10, ganancia 1/8 e integracion de 100 ms.
  Conversion de 0,4608 lx/cuenta y correccion polinomica segun la nota de
  aplicacion de 2019. El resultado se muestra en lux enteros.
- iAQ-Core: direccion 0x5A, lectura directa sin escritura de registro.
  Se muestran ppm de CO2 equivalente, no una medida directa de CO2.

Un timeout de ADC, error de bus, saturacion o lectura fuera de rango no
debe aparecer como una medida de cero. El iAQ-Core puede necesitar unos
cinco minutos de calentamiento: RUNIN (0x10) y BUSY (0x01) indican que aun
no hay un valor publicable. Solo el estado 0x00 valida su lectura. La luz
con resultado superior al limite de 65535 lx se marca como limitada
(`SENSOR_CLIPPED`); el ADC VEML saturado (0xFFFF) se descarta.

`LM35_MAX_CENTI_C` debe ajustarse al grado del LM35 instalado; por defecto
se usa el maximo de la familia, 150 C. El circuito con alimentacion positiva
no cubre temperaturas negativas. Los valores raw conservados en el depurador
pueden pertenecer a la ultima lectura correcta: comprobar siempre el estado.

## Validacion de esta rama

Compilacion y enlace correctos con XC8 v2.50, C99 y -O0 el 10/12/2026:
7918 palabras de programa (96,7 %), 212 bytes de RAM (57,6 %) y profundidad
maxima calculada de 8 niveles, incluida la interrupcion, de los 8 del PIC.
Estas cifras corresponden a la revision con diagnostico I2C. La pila esta
en su limite: cualquier nueva llamada anidada necesita volver a comprobarse.
No aparece el aviso de desbordamiento de pila. Quedan avisos de funciones
no utilizadas de interfaces y modulos pendientes. El proyecto MPLAB X
conserva su seleccion de XC8 v4.00; la compilacion comprobada es la v2.50.

Para mantener la pila dentro de ese limite, los valores se convierten a
texto decimal en buffers de 8 bytes y se entregan al printf estandar con
`%s`. No se utiliza `%f` ni la biblioteca C90 antigua. El muestreo de ruido
se expande dentro de la interrupcion sin anadir una llamada de funcion.

Comando desde `code/SMA-LAMP.X`, con el directorio de salida ya creado:

```text
xc8-cc -mcpu=16F886 -std=c99 -O0 -gdwarf-3 -o <salida>/SMA-LAMP-printf.elf sma_lamp.c usart_manager.c adc_manager.c i2c_control.c i2c_sensors.c sensor_values.c spi_manager.c pwm_manager.c eeprom_manager.c
```

Ejemplo ilustrativo de salida, no una captura del prototipo:

```text
temperature: 24.90 C
humidity: 50 %RH
luminosity: 500 lx
co2_eq: 600 ppm
noise: 1 (category, max 1 s)
```

En los mensajes `unavailable (status=...)`, 1 significa error de bus, 2
sensor no preparado, 3 datos no validos y 4 saturacion. El estado 5 se
presenta como valor de luz limitado (`clipped`). El calentamiento y la
ocupacion temporal del iAQ aparecen como `warming up` y `busy`.

No se han ejecutado simulaciones en esta rama, por indicacion del equipo. Las pruebas o registros
de otras ramas no acreditan esta version. Queda pendiente comprobar sobre
el prototipo la salida del terminal, las alimentaciones y cada sensor real.

## Diagnostico de unavailable (status=1)

El estado 1 de un sensor es un error de transaccion I2C. No es el estado
interno del iAQ-Core ni indica falta de luz. La revision de direcciones,
registros y secuencias no ha identificado una causa confirmada del fallo
observado en el prototipo. Esta revision agrega diagnostico; no acredita
que el problema de comunicacion haya quedado resuelto.

Tras el mensaje de cada sensor se imprime el primer fallo de su transaccion.
Se captura antes de reiniciar MSSP y se conserva aunque el STOP posterior
tambien falle. El siguiente START inicia un diagnostico nuevo. Ejemplo
ilustrativo, no medido en vuestra placa:

```text
luminosity: unavailable (status=1)
  I2C error=TIMEOUT op=START phase=LINES tx=0x00 SCL=0 SDA=1 SSPSTAT=0x80 SSPCON2=0x00
```

| Mensaje | Interpretacion |
| --- | --- |
| TIMEOUT, START, LINES | El PIC no ha observado ambas entradas en alto antes del START. Puede haber una linea retenida, falta de pull-up o niveles incompatibles. |
| NACK, WRITE, ACK, tx=0x20 | El VEML7700 no ha confirmado su direccion de escritura. |
| NACK, WRITE, ACK, tx=0x21 | El VEML7700 no ha confirmado su direccion de lectura. |
| NACK, WRITE, ACK, tx=0xB5 | El iAQ-Core no ha confirmado su direccion de lectura. |
| NACK con otro tx | No se ha confirmado un byte de registro o de datos. |
| TIMEOUT, EVENT | No ha terminado una operacion MSSP dentro de la espera acotada; revisar tambien op y los registros. |
| TIMEOUT, IDLE | MSSP seguia ocupado antes de comenzar la operacion indicada. |
| COLLISION / OVERFLOW | MSSP ha indicado una colision o un desbordamiento de recepcion. |

`tx` conserva el byte de la escritura actual o mas reciente; si el fallo
ocurre en IDLE, ese byte puede no haber llegado a transmitirse. En START
vale 0x00 y no representa una direccion. `SSPSTAT` y `SSPCON2` son capturas
anteriores al reinicio de MSSP.

SCL y SDA son lecturas digitales de RC3 y RC4, no medidas de tension. Solo
START/LINES permite interpretarlas como comprobacion de bus libre; en una
transaccion activa es normal que una linea este baja en algunos instantes.
La captura ayuda a localizar el fallo sin multimetro, pero no determina la
tension de las resistencias pull-up ni confirma la adaptacion de niveles de CA.

Segun el conector CA del enunciado: CA.2 (SCL) corresponde a J4.2 y CA.3
(SDA) a J4.1. No conectar J4.3 como masa: corresponde a PWM. No se ha
cambiado el cableado, el reloj ni las conversiones en esta revision.

Para probar: programar el HEX de esta revision, abrir el terminal a
9600 8N1 y copiar el bloque completo de lecturas con sus dos lineas I2C.
No se envia un barrido de direcciones ni una escritura al iAQ-Core.
