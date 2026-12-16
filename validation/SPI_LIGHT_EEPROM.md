# Luz SPI y configuracion EEPROM

Rama: `feat/spi-light-eeprom-master`.
Base: `master`, commit `b216bae0388dbd2ba73f163b158d708b5fa11eb3`.
PIC16F886, cristal de 7,3728 MHz.

## Alcance

Esta entrega implementa el encendido uniforme de la tira SK9822 por SPI y
la restauracion de sus valores desde EEPROM. La base master todavia contiene
los mensajes Hola_1s / HOLA_5S y las conversiones de sensores pendientes.
No se han incorporado las ramas de lecturas printf ni de diagnostico I2C.
Tampoco se implementan aqui comandos binarios SMA-COMP ni regulacion PWM
del ventilador. Su salida RC2 se mantiene baja; su campo EEPROM se conserva
para la futura integracion, pero un valor PWM guardado no se aplica aun.

## Arranque

1. Inicializar los perifericos con interrupciones deshabilitadas.
2. Leer y validar los dos registros EEPROM; elegir el mas reciente valido.
3. Si no hay ninguno valido, usar RGB 255/255/255, brillo global 16/31 y
   campo PWM 0. Guardar esta configuracion y verificar la escritura.
4. Enviar por SPI el color restaurado o predeterminado.
5. Iniciar Timer0 y habilitar interrupciones despues de esa primera trama.

Estos numeros corresponden al blanco intermedio definido en la memoria de
diseno, apartado 5.8, que concreta ENC-30 de `docs/requisitos-v-0-4.pdf`.
Una configuracion EEPROM valida tiene prioridad, incluso si representa
apagado (brillo 0 o RGB 0/0/0). No se sobrescribe con blanco en cada arranque.
Si falla el guardado inicial, se aplica blanco y se informa del fallo por USART.

Terminal a 9600 baudios, 8N1, sin control de flujo. Mensajes posibles:

```text
LEDs: restored EEPROM configuration
LEDs: default white, brightness 16; saved to EEPROM
LEDs: default white, brightness 16; EEPROM save failed
```

## Conexion y trama

| Senal | PIC16F886 DIP-28 | PCB | Modulo CA |
| --- | --- | --- | --- |
| Reloj / CKI | RC0, patilla 11 | J5.2 | CA.7 |
| Datos / SDI | RC5, patilla 16 | J5.1 | CA.8 |

J5 contiene senales, no masa ni alimentacion. Se mantiene la alimentacion
y masa comun del montaje CA. Conectar al extremo de entrada de la tira.
El SPI es por software; no cambia el MSSP, reservado para I2C.

Cada LED consume un bloque de 32 bits y reenvia los siguientes. Por tanto,
conectar solo al primer LED no elimina la necesidad de enviar un bloque
por LED. Como no se ha indicado la longitud fisica, `SPI_LED_FRAME_COUNT`
vale 255: cubre tiras de hasta 255 LED con el mismo color. Los bloques
sobrantes salen por el final de una tira mas corta. Se puede reducir esta
constante al numero real (1..255) para acortar la transmision.

Formato MSB primero y muestreo en flanco ascendente:

- 4 bytes cero de inicio.
- Por cada LED: `0xE0 | brillo`, azul, verde, rojo.
- 4 bytes cero para actualizar el SK9822.
- `ceil(SPI_LED_FRAME_COUNT / 16)` bytes cero adicionales para propagar
  el cierre por la cadena.

Con 255 bloques son 1044 bytes (8352 pulsos de reloj), sin reservar un
buffer de pixeles en RAM. Se usa el cierre de ceros descrito para la
[compatibilidad SK9822/APA102](https://cpldcpu.com/2016/12/13/sk9822-a-clone-of-the-apa102/),
para que la primera trama se aplique sin esperar otra actualizacion.
No se ha comprobado fisicamente el comportamiento de vuestra tira.

`spi_set_all_leds(r,g,b,brillo)` rechaza brillo mayor de 31 antes de emitir
nada. Un retorno true significa que se ha enviado la trama, no que la tira
la haya confirmado: no hay linea de respuesta.

## Persistencia

Se sigue el formato de la memoria de diseno, apartado 5.8:

| Offset | Contenido |
| --- | --- |
| 0 | Marca valida 0xA5 |
| 1 | Version 1 |
| 2..3 | Secuencia de 16 bits, byte bajo primero |
| 4..6 | Rojo, verde, azul |
| 7 | Brillo 0..31 |
| 8 | PWM 0..100 |
| 9 | Negativo de la suma de bytes 1..8, modulo 256 |

Registro A: 0x00..0x09. Registro B: 0x10..0x19. El resto de EEPROM queda
intacto. Validacion de marca, version, rangos y suma. Secuencia modular;
A gana si empatan o la distancia es exactamente 0x8000.

Cada guardado distinto invalida el registro alternativo, escribe y verifica
su contenido y escribe la marca valida al final. El registro anterior se
conserva. Una configuracion sin cambios no provoca ninguna escritura.
Las esperas estan acotadas; el desbloqueo 0x55/0xAA/WR protege y restaura
GIE. Solo este modulo puede acceder a EEPROM; no llamarlo desde una ISR.
BOREN sigue deshabilitado como en master: el registro doble no constituye
una garantia contra cualquier ejecucion erratica durante una caida de tension.

Orden de API: `init_EEPROM()` -> `load_last_config(...)` ->
`save_config(pwm,r,g,b,brillo)` cuando proceda.
`update_LEDs(...)` y `update_PWM(...)` devuelven bool y solo guardan datos;
aplicar las salidas es responsabilidad del llamador. No hay un comando
serie nuevo para editar estos valores en esta entrega.

## Verificacion

Compilacion y enlace XC8 v2.50, C99, -O0, 10/12/2026:

- 1742/8192 palabras de programa (21,3 %).
- 126/368 bytes de RAM (34,2 %).
- Profundidad maxima calculada: 8/8 niveles, incluida la interrupcion.
- Sin errores ni aviso de desbordamiento de pila; avisos de funciones
  no utilizadas de los modulos pendientes de master.
- Inspeccion del ensamblador: desbloqueo EEPROM 55/AA/WR consecutivo;
  latches RC0/RC5 borrados mediante una unica operacion AND antes de
  habilitar las salidas, evitando releer un pin flotante entre dos borrados.

La pila esta en su limite calculado: comprobarla de nuevo al anadir llamadas.
El proyecto MPLAB X conserva XC8 v4.00; la compilacion comprobada usa v2.50.
No se han ejecutado simulaciones. Falta la validacion fisica de SPI y de
persistencia en vuestro prototipo.

Comando, desde `code/SMA-LAMP.X`, con la carpeta de salida creada:

```text
xc8-cc -mcpu=16F886 -std=c99 -O0 -gdwarf-3 -o <salida>/SMA-LAMP-spi-eeprom.elf sma_lamp.c usart_manager.c adc_manager.c i2c_control.c spi_manager.c pwm_manager.c eeprom_manager.c
```

## Comprobacion en la placa

1. Programar el HEX y abrir el terminal. Con EEPROM sin datos validos,
   comprobar blanco intermedio y el mensaje de valores predeterminados guardados.
2. Apagar y volver a encender sin reprogramar. Comprobar el mismo blanco y
   el mensaje de configuracion restaurada. Si ya existia otro registro valido,
   se restaurara ese registro en ambos arranques.
3. Para verificar otro color, usar las API o preparar un registro valido
   desde el programador. La EEPROM A inicial para blanco es:
   `A5 01 00 00 FF FF FF 10 00 F2`.
   Para rojo con brillo 16: `A5 01 00 00 FF 00 00 10 00 F0`.
   Al preparar manualmente A, comprobar que B no contenga una secuencia mas reciente.
4. Comprobar primero y ultimo LED, colores R/G/B, brillo 0/16/31 y reinicio.
   Registrar el resultado real; estas comprobaciones todavia no se han realizado.

El HEX no precarga ni fuerza datos EEPROM. La herramienta de programacion
puede borrarlos segun sus opciones: comprobar persistencia con un reinicio
o corte de alimentacion, sin volver a grabar el microcontrolador.
