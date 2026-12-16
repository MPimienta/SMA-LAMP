# Prueba de compilacion y SPI

Este documento conserva las pruebas historicas del 05/12/2026 sobre el
firmware de master. No se han ejecutado simulaciones en la rama
`feat/sensor-readings-printf`. Su compilacion y alcance se describen en
[`SENSOR_READINGS_PRINTF.md`](../SENSOR_READINGS_PRINTF.md).

`spi_smoke.c` es un ejecutable de prueba independiente para PIC16F886. No debe
anadirse a la lista de fuentes de `code/SMA-LAMP.X`, ni enlazarse con
`sma_lamp.c`: cada ejecutable tiene su propio `main()`.

## Compilacion

Comandos verificados con XC8 v2.50, desde `code/SMA-LAMP.X`. Sustituir
`<salida>` por un directorio existente. `xc8-cc` debe estar en PATH o invocarse
con su ruta completa. El proyecto compartido mantiene su seleccion XC8 v4.00.

Firmware de produccion:

```text
xc8-cc -mcpu=16F886 -std=c99 -O0 -gdwarf-3 -o <salida>/SMA-LAMP.elf sma_lamp.c usart_manager.c adc_manager.c i2c_control.c spi_manager.c pwm_manager.c eeprom_manager.c
```

Prueba independiente:

```text
xc8-cc -mcpu=16F886 -std=c99 -O0 -gdwarf-3 -I. -o <salida>/spi_smoke.elf ../../validation/sim/spi_smoke.c spi_manager.c i2c_control.c adc_manager.c
```

XC8 genera tambien los archivos `.hex`. Los binarios y archivos intermedios
son productos locales de compilacion y no forman parte de esta revision.

## Criterios de la prueba SPI

Se transmiten `00 FF 80 01 AA 55 3C A5`. La comprobacion externa de la traza debe
encontrar 64 flancos ascendentes en RC0 y reconstruir esos ocho bytes tomando
RC5 en cada flanco, primero el bit mas significativo.

La variable `test_result` ocupa la direccion RAM `0x70`:

| Valor | Significado |
| --- | --- |
| 0 | Ejecucion no terminada |
| 1 | Comprobaciones internas superadas |
| 2 | Direccion o nivel inicial de RC0/RC5 incorrecto |
| 3 | Retorno inesperado de `spi_write_read()` |
| 4 | GIE modificado o nivel final de RC0/RC5 incorrecto |
| 5 | Modificacion de otros bits de TRISC |
| 6 | Modificacion de ANSEL, SSPCON o SSPADD |

El valor 1 por si solo no valida el orden de bits; hay que comprobar tambien
la traza. La prueba no verifica la trama completa SK9822 ni el funcionamiento
del actuador PWM, cuyos cuerpos de funcion siguen pendientes.

## Ejecucion con gpsim

Se ha utilizado [gpsim 0.32.1](https://gpsim.sourceforge.net/) en modo consola.
Colocar `SMA-LAMP.hex`, `spi_smoke.hex`, `production.stc` y `spi.stc` en un
mismo directorio de trabajo. Desde ese directorio:

```text
gpsim -i -c production.stc > production.log 2>&1
gpsim -i -c spi.stc > spi.log 2>&1
python <repositorio>/validation/sim/verify_gpsim.py . --output simulation_results.json
```

El comprobador necesita los dos registros de consola y las dos trazas
`production_trace.log` y `spi_trace.log` que genera gpsim. No requiere paquetes
Python adicionales. Termina con error si no coinciden los bytes SPI, el numero
de flancos, el resultado del programa de prueba, los limites de ciclos, los
mensajes escritos a TXREG o el intervalo de Timer0 previsto con latencia.

## Resultado registrado el 05/12/2026

El archivo `simulation_results.json` contiene el resultado observado, no una
prevision: **PASS** para el alcance de estas pruebas.

- Firmware: 6 s, cinco lineas `Hola_1s` y una linea `HOLA_5S` en TXREG.
- Timer0: periodo entre recargas de 18.448 ciclos, equivalente a 10,00868056 ms.
  La latencia de interrupcion hace que el periodo real sea algo mayor que los
  10 ms nominales calculados a partir de la precarga.
- SPI: 64 flancos ascendentes y los ocho bytes esperados; RAM `0x70 = 1`.

SHA-256 de los HEX verificados:

```text
SMA-LAMP.hex  cc94cf383d745fec37b1f63ddc7a8bc395eb316b8872a79927ffd4dc87e3829d
spi_smoke.hex acd024b03c74fcf3ccca20203fc9f41ee4e4146ba01214d416598d6850815fae
```

Es una simulacion de CPU y registros. No sustituye una medida electrica,
una captura de UART en el prototipo ni pruebas con sensores o la tira LED.
La version de gpsim utilizada emite un aviso GLib al cerrar; ambas ejecuciones
terminaron con codigo 0 y produjeron trazas verificables. No se conecto ni se
programo ningun dispositivo fisico.
