# Prueba de compilacion y SPI

La seccion de resultados del 05/12/2026 y `production.stc` /
`verify_gpsim.py` corresponden al firmware anterior con mensajes de texto.
Para el firmware actual de sensores y tramas binarias, utilizar
[`SENSOR_TELEMETRY.md`](../SENSOR_TELEMETRY.md) y las instrucciones siguientes.

## Sensores y USART (10/12/2026)

Desde la raiz del repositorio, con un directorio de salida fuera del arbol
de fuentes y XC8 instalado:

```powershell
./validation/sim/build_sensor_tests.ps1 -OutputDirectory C:/Temp/SMA-LAMP-tests -Compiler 'C:/Program Files/Microchip/xc8/v2.50/bin/xc8-cc.exe'
```

El script compila tres ejecutables independientes y comprueba la profundidad
de pila calculada por XC8. El proyecto MPLAB X conserva XC8 v4.00; la
verificacion local usa v2.50. No se deben agregar los `main()` de pruebas
al proyecto de produccion.

En el directorio de salida, ejecutar gpsim en modo consola:

```text
gpsim -i -c sensors.stc > sensors.log 2>&1
gpsim -i -c sensors_integration.stc > sensors_integration.log 2>&1
python <repositorio>/validation/verify_sensor_telemetry.py . --unit-log sensors.log --output sensor_results.json
```

`sensors_smoke.c` sustituye el bus y la salida serie por mocks. Comprueba los
valores analogicos, las tramas binarias, las transacciones VEML/iAQ y los
errores. RAM 0x70 debe valer 1 y RAM 0x71 debe valer 0 (primer fallo, si existe).
La prueba de produccion utiliza el firmware completo y mantiene Timer0 activo
durante los fallos del bus. Consultar el comprobador
`../verify_sensor_telemetry.py` para verificar las trazas de esa ejecucion.

Resultado verificado el 10/12/2026, registrado en `sensor_results.json`:

- Produccion: 6034 palabras de programa (73,7 %), 151 bytes de RAM (41,0 %),
  profundidad maxima de pila calculada por XC8 de 6 niveles sobre 8.
- Mocks de sensores: PASS tras 10.000.000 ciclos; RAM 0x70=1, 0x71=0.
- Produccion durante 6 s, con AN0=3,0 V, AN1=0,25 V, AN2=2,35 V y SDA/SCL
  bloqueadas a cero: 599 muestras de ruido, dos de temperatura y dos de
  humedad. Nueve tramas: cinco de ruido (categoria 1), dos de 25 grados y
  dos de 50 %RH. Ninguna trama de luz/CO2 invalida.
- 600 recargas Timer0 incluyendo inicializacion; intervalos de 18457..18485
  ciclos (aproximadamente 10,014..10,029 ms). El bus bloqueado no detiene
  el muestreo. Son tiempos de simulacion, no medidas del prototipo.
- Regresion SPI: PASS, 64 flancos y `00 FF 80 01 AA 55 3C A5`.

gpsim no implementa breakpoints de pila para este modelo. La comprobacion
de sus ocho niveles procede del analisis enlazado de XC8, no de una
pretendida deteccion dinamica del simulador. Los datos I2C validos se prueban
con mocks; quedan pendientes los sensores fisicos y el receptor SMA-COMP.

`spi_smoke.c` es un ejecutable de prueba independiente para PIC16F886. No debe
anadirse a la lista de fuentes de `code/SMA-LAMP.X`, ni enlazarse con
`sma_lamp.c`: cada ejecutable tiene su propio `main()`.

## Compilacion

Comandos verificados con XC8 v2.50, desde `code/SMA-LAMP.X`. Sustituir
`<salida>` por un directorio existente. `xc8-cc` debe estar en PATH o invocarse
con su ruta completa. El proyecto compartido mantiene su seleccion XC8 v4.00.

Firmware de produccion:

```text
xc8-cc -mcpu=16F886 -std=c99 -O0 -gdwarf-3 -o <salida>/SMA-LAMP.elf sma_lamp.c usart_manager.c adc_manager.c i2c_control.c i2c_sensors.c sensor_values.c sma_protocol.c spi_manager.c pwm_manager.c eeprom_manager.c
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
