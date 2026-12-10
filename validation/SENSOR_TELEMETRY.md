# Lecturas de sensores y envio a SMA-COMP

Fecha: 10/12/2026. PIC16F886, cristal externo de 7,3728 MHz.

## Conexiones del PCB

Correspondencia comprobada en el esquema, en las redes de los pads de
`KiCAD/ki.kicad_pcb` y en `docs/SysML/IBD.PNG`:

| Senal | Conector del PCB | PIC16F886 | Patilla DIP-28 |
| --- | --- | --- | --- |
| Salida analogica de ruido | J6.1 | RA0 / AN0 | 2 |
| Salida del LM35 | J6.2 | RA1 / AN1 | 3 |
| Salida del HIH-4000 | J6.3 | RA2 / AN2 | 4 |
| SDA, VEML7700 e iAQ-Core | J4.1 | RC4 / SDA | 15 |
| SCL, VEML7700 e iAQ-Core | J4.2 | RC3 / SCL | 14 |
| USART hacia el PC | J3.3 | RC6 / TX | 17 |
| USART desde el PC | J3.2 | RC7 / RX | 18 |
| Masa de USART | J3.1 | GND | - |

**Los tres contactos de J6 son entradas de senal; ninguno es alimentacion ni
masa. J4.3 es la salida PWM RC2, no es masa.** Identificar el pad 1 por el
esquema y el pad rectangular, no por una orientacion supuesta de la fotografia.
El orden de J6 no es el orden del conector de ocho senales del componente CA
descrito en el enunciado.

Los sensores analogicos necesitan su alimentacion y una masa comun. La
conversion usa VDD como referencia del ADC, nominalmente 5 V; el HIH-4000 debe
compartir esa alimentacion para que sea valida la conversion ratiometrica.
Comprobar el patillaje del encapsulado antes de conectar un sensor suelto.

Si se conectan directamente los dispositivos I2C, el VEML7700 y el iAQ-Core
necesitan alimentacion de 3,3 V y niveles compatibles en SDA/SCL. El PCB
inspeccionado no incorpora la fuente de 3,3 V ni las resistencias de pull-up
de estos sensores. Verificar lo que proporciona CA o el modulo utilizado y
la adaptacion de nivel entre el PIC a 5 V y el bus a 3,3 V; no alimentar los
sensores I2C a 5 V. El iAQ-Core requiere 3,3 V +/- 0,1 V y admite clock stretching.

En el cable TTL-232R-RPi: amarillo (RX del cable) a J3.3, naranja (TX del cable)
a J3.2 y negro a J3.1. Esta revision implementa la transmision al PC; la
recepcion de comandos de actuadores sigue pendiente.

## Adquisicion y conversiones

- Ruido: Timer0 toma una muestra nominal cada 10 ms y transmite la categoria
  maxima de cada segundo: 0 para ADC 0..400, 1 para 401..900 y 2 para 901..1023.
  La latencia de interrupcion introduce un pequeno error de periodo que se
  mide en la simulacion. Las esperas USART/I2C mantienen las interrupciones.
- Temperatura, humedad, luz y CO2 equivalente: lectura al arrancar y despues
  cada 5 s. Solo se transmiten lecturas validas.
- LM35: 10 mV/grado C. Se conserva precision de centesimas para compensar la
  humedad y se redondea a grados enteros para el comando 0x06.
- HIH-4000: `RHsensor = (Vout/Vs - 0.16) / 0.0062`;
  `RH = RHsensor / (1.0546 - 0.00216*T)`. Se redondea a porcentaje entero y se
  limita a 0..100. Se utiliza la curva tipica, sin inventar una calibracion
  individual. Si la temperatura no es valida, se omite tambien la humedad.
- VEML7700: direccion de 7 bits 0x10, ganancia 1/8, integracion 100 ms,
  ahorro de energia desactivado; 0,4608 lx/cuenta segun la nota de aplicacion
  de Vishay de 2019. Se aplica su correccion polinomica por encima de 1000 lx.
  Los registros del sensor son little-endian, aunque la trama USART es
  big-endian. Se descarta el ADC saturado (0xFFFF); un resultado convertido
  mayor de 65535 lx se limita al maximo representable y queda marcado CLIPPED.
- iAQ-Core: direccion de 7 bits 0x5A; lectura directa con byte 0xB5, sin
  escritura de puntero de registro. Se leen CO2 equivalente MSB/LSB y estado.
  Solo estado 0x00 produce una trama; RUNIN (0x10), BUSY (0x01) y errores no
  sustituyen la lectura anterior por cero. El calentamiento puede durar
  aproximadamente cinco minutos; no bloquea la adquisicion de otros sensores.

`ADC_REFERENCE_MV` permite ajustar la referencia a la tension medida.
`LM35_MAX_CENTI_C` debe ajustarse al grado del LM35 instalado; por defecto se
usa el limite de la familia, 150 grados. El circuito con alimentacion positiva
no cubre temperaturas negativas. La compensacion HIH acepta 0..85 grados.

## Tramas USART

9600 baudios, 8 bits, sin paridad, un bit de parada; `BRG16=1`, `BRGH=1`,
`SPBRGH:SPBRG=191`. No se envian textos de depuracion ni numeros ASCII.

`AA | longitud | comando | datos | 00 00`

| Comando | Magnitud | Datos |
| --- | --- | --- |
| 00 | Categoria de ruido | 1 byte: 0, 1 o 2 |
| 01 | Iluminancia, lx | 2 bytes, MSB primero |
| 02 | CO2 equivalente, ppm | 2 bytes, MSB primero |
| 03 | Humedad relativa, % | 2 bytes, MSB primero |
| 06 | Temperatura, grados C enteros | 1 byte |

El orden MSB primero ha sido confirmado por el equipo. PC-10 define los
campos, pero no define expresamente si el byte de longitud incluye la
cabecera, el propio byte de longitud y el CRC. **Esta implementacion adopta
la longitud total: 6 bytes para ruido/temperatura y 7 para las otras lecturas.**
Por ejemplo, 25 grados: `AA 06 06 19 00 00`; 500 ppm:
`AA 07 02 01 F4 00 00`. Si la implementacion de SMA-COMP cuenta solo los datos,
compilar con `SMA_LENGTH_INCLUDES_ENVELOPE=0` (longitudes 1/2). No cambiar
este ajuste sin contrastarlo con el receptor o una captura conocida.

El enunciado no define una trama de estado para indicar calentamiento o
fallo. No se inventa un comando ni un valor numerico reservado: se omiten las
medidas invalidas. La indicacion visual de sensor arrancando en SMA-COMP
requiere acordar ese mecanismo con la aplicacion del PC.

## Diagnosticos y alcance

El controlador I2C devuelve NACK, timeout, colision y desbordamiento de forma
separada, con esperas acotadas y reinicializacion MSSP tras fallos. Los
sondeos de espera no dependen de Timer1 ni deshabilitan las interrupciones.
El siguiente sondeo reintenta configurar el VEML tras un fallo de bus.

El depurador permite observar `last_adc_noise`, `last_adc_temperature`,
`last_adc_humidity`, `sensor_valid_mask`, `noise_adc_errors`,
`noise_windows_merged`, `light_status`, `air_status`, `iaq_status`,
`light_raw`, `air_raw` e `i2c_get_error()`. La mascara de validez usa bits
0/1/2/3 para temperatura/humedad/luz/aire respectivamente. Un cero medido es
valido; un fallo no genera una trama de valor cero.

Las pruebas con mocks verifican conversiones, secuencias de bus, estados,
errores y bytes de las tramas. La simulacion de produccion verifica CPU,
interrupciones y registros; no demuestra la compatibilidad electrica, el
funcionamiento de sensores reales ni la aceptacion de tramas por SMA-COMP.
Quedan pendientes esas comprobaciones sobre el prototipo. Tampoco se
completan aqui PWM, comandos recibidos, EEPROM ni toda la maquina de estados.

Referencias: `docs/requisitos-v-0-4.pdf` (MO-10..40, PC-10..50), hojas tecnicas
LM35, HIH-4000, VEML7700, iAQ-Core y nota de aplicacion `Designing the VEML7700
Into an Application` suministradas por el equipo.
