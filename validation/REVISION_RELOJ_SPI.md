# Revision del reloj y de los pines SPI

Fecha: 05/12/2026.
Base de la correccion del reloj: `39537a2815a240b50e1eed30c83a2ee7f52a2bd7`.
Base de la reparacion de compilacion: `7154dbc3d94635b9021be0b55d9511b2ee8e9568`.

## Configuracion

- Cristal externo: **Fosc = 7,3728 MHz**; ciclo de instruccion: **Fcy = 1,8432 MHz**.
- `system.h` ya define `_XTAL_FREQ` como `7372800` y el programa selecciona `FOSC = HS`.
- Se actualizan las dos propiedades `oscillator.frequency` del proyecto MPLAB X a `7.3728`, con unidad `Mega`.
- Se actualiza el resultado esperado de `T-SW-Init!D4` en la hoja de pruebas, junto con las expectativas de frecuencia I2C en `T-SW-Init!B20/D20` y `T-SW-Modules!B35/D35`. No se rellenan resultados de pruebas no realizadas.
- Los nombres de las fuentes asiaticas de respaldo del tema del XLSX se expresan mediante sus nombres ingleses equivalentes. No cambian los valores de las pruebas, las fuentes utilizadas en las celdas ni la distribucion de las hojas.
- La USART conserva `BRG16 = 1`, `BRGH = 1` y `SPBRGH:SPBRG = 191`: 9600 baudios nominales.
- Timer0 conserva el preescalador 1:128 y la precarga 112: 144 cuentas equivalen nominalmente a 10 ms. La latencia de interrupcion y la recarga deben medirse en simulacion o sobre el prototipo.
- I2C conserva `SSPADD = 18`: aproximadamente 97,011 kHz. El ADC conserva Fosc/32: TAD aproximadamente 4,340 us.

## Correspondencia con el hardware final

Se han contrastado las conexiones del esquema, las redes de los pads y las pistas del PCB en `KiCAD/ki.kicad_sch` y `KiCAD/ki.kicad_pcb`.

| Senal de la tira SK9822 | PIC16F886 | Red del PCB | Conector |
| --- | --- | --- | --- |
| Reloj CI | RC0, patilla 11 de U1 | `Net-(J5-Pin_2)` | J5.2 |
| Datos DI | RC5, patilla 16 de U1 | `Net-(J5-Pin_1)` | J5.1 |

`spi_manager.h` respeta esta correspondencia. RC3 y RC4 siguen reservados para I2C.

## Reparacion de compilacion

- Se sustituye el segundo `main()` de la plantilla `spi_manager.c` por `spi_init()` y `spi_write_read()`.
- El controlador envia ocho bits por byte, primero el mas significativo, con reloj en reposo a cero y muestreo en el flanco ascendente. Se conservan las interrupciones y el periferico MSSP dedicado a I2C.
- La conexion SK9822 no tiene MISO. `spi_write_read()` conserva la interfaz existente y devuelve cero; no lee RA5 sin conexion.
- Se declaran `pwm_init()` y `pwm_update_duty_cycle()` con las mismas firmas que sus definiciones. La cabecera usa la guarda propia `PWM_MANAGER_H` y conserva la licencia original.

## Compilacion completa

Se ha ejecutado XC8 **v2.50**, disponible en el equipo de verificacion, para PIC16F886, con C99, optimizacion O0 e informacion de depuracion DWARF-3. El proyecto original indica XC8 v4.00; no se ha cambiado esa seleccion compartida ni las rutas locales de otros integrantes.

Comando, desde `code/SMA-LAMP.X`, con un directorio de salida existente:

```text
xc8-cc -mcpu=16F886 -std=c99 -O0 -gdwarf-3 -o <salida>/SMA-LAMP.elf sma_lamp.c usart_manager.c adc_manager.c i2c_control.c spi_manager.c pwm_manager.c eeprom_manager.c
```

Resultado: **compilacion y enlace correctos**, codigo de salida 0. Se generan ELF y HEX con los siete archivos de produccion, sin excluir modulos.

- Memoria de programa: 581 palabras de 8192 (7,1 %).
- Memoria de datos: 89 bytes de 368 (24,2 %).
- Han desaparecido los errores de `main` duplicado y de declaracion de `pwm_init`.
- Quedan 19 avisos de funciones todavia no utilizadas y el aviso informativo sobre el tamano de la biblioteca C99.

Tambien compila el programa independiente `validation/sim/spi_smoke.c`, enlazado con los controladores SPI, I2C y ADC: 273 palabras de programa y 12 bytes de datos. No se incluye este programa de prueba en el proyecto de produccion, que conserva un unico `main()`.

## Simulacion

**Ejecutada con gpsim 0.32.1**, PIC16F886 a 7.372.800 Hz. Se ha utilizado una copia portable extraida del paquete oficial, sin instalar MPLAB X ni conectar un programador al prototipo.

- Firmware completo: 11.059.200 ciclos de instruccion, equivalentes a 6 s. Se observan cinco mensajes `Hola_1s` y un mensaje `HOLA_5S` mediante escrituras a TXREG.
- Timer0: 600 recargas, incluida la inicial. Entre recargas se miden 18.448 ciclos, **10,00868056 ms**. La diferencia respecto a los 10 ms nominales procede de la latencia y de la recarga en la rutina de interrupcion; no se ha modificado esa rutina en esta reparacion.
- SPI: 20.000 ciclos de prueba. `test_result` en RAM `0x70` termina en 1, con las comprobaciones de inicializacion, retorno, GIE y conservacion de TRISC/ANSEL/SSPCON/SSPADD superadas.
- La traza de PORTC contiene **64 flancos ascendentes en RC0**. Al leer RC5 en cada flanco se reconstruyen exactamente `00 FF 80 01 AA 55 3C A5`.
- Ambas ejecuciones terminan en sus limites de ciclos y con codigo de salida 0. gpsim muestra un aviso GLib durante el cierre; no impide generar las trazas ni superar su comprobacion.

Los scripts, el programa independiente, el comprobador de trazas y el resumen JSON estan en [`validation/sim`](sim/README.md). La comprobacion USART observa escrituras a TXREG, no una captura fisica de la senal serie. La simulacion no incluye modelos externos de los sensores ni la tira LED completa.

## Alcance y trabajo pendiente

La reparacion de las declaraciones PWM no completa el generador PWM: sus dos funciones siguen siendo las implementaciones pendientes del proyecto original. Tambien quedan pendientes la recepcion USART, las conversiones de sensores, la configuracion EEPROM, la trama completa de la tira LED y la integracion de la maquina de estados. Compilar no demuestra que esas funciones esten terminadas.

Los sensores, actuadores y temporizaciones electricas requieren validacion adicional sobre el prototipo. No se han rellenado resultados de pruebas de hardware no ejecutadas.

## Referencias tecnicas

- [PIC16F886: PORTC y TRISC, pagina 54](https://www.microchip.com/content/dam/mchp/documents/OTH/ProductDocuments/DataSheets/40001291H.pdf).
- [SK9822: protocolo serie](https://www.normandled.com/upload/201909/SK9822%20LED%20Datasheet.pdf).
