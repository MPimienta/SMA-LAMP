# Revision del reloj y de los pines SPI

Fecha: 05/12/2026.
Base revisada: `39537a2815a240b50e1eed30c83a2ee7f52a2bd7`.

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

`spi_manager.h` se corrige para respetar esta correspondencia. RC3 y RC4 siguen reservados para I2C. Esta correccion no implementa el controlador SPI pendiente.

## Intento de compilacion

Se ha ejecutado XC8 **v2.50**, disponible en el equipo de verificacion, para PIC16F886, con C99, optimizacion O0 e informacion de depuracion DWARF-3. El proyecto original indica XC8 v4.00; no se ha cambiado esa seleccion compartida ni las rutas locales de otros integrantes.

Comando, desde `code/SMA-LAMP.X`, con un directorio de salida existente:

```text
xc8-cc -mcpu=16F886 -std=c99 -O0 -gdwarf-3 -o <salida>/SMA-LAMP.elf sma_lamp.c usart_manager.c adc_manager.c i2c_control.c spi_manager.c pwm_manager.c eeprom_manager.c
```

Resultado: **compilacion fallida**, codigo de salida 1.

Diagnosticos del compilador:

```text
sma_lamp.c:90: warning: implicit declaration of function 'pwm_init' is invalid in C99
spi_manager.c:11: error: (237) function "_main" redefined
pwm_manager.c:6: error: (1098) conflicting declarations for variable "_pwm_init"
```

El archivo `spi_manager.c` aun contiene una plantilla con otro `main()` y no define `spi_init()` ni `spi_write_read()`. `pwm_manager.h` tampoco declara las funciones de su modulo. Son bloqueos previos a esta revision; no se han ocultado excluyendo archivos ni introduciendo implementaciones vacias para obtener un enlace aparente.

## Simulacion

**No ejecutada.** No se ha generado un ejecutable del sistema completo y no se ha encontrado MPLAB X/MDB en el equipo de verificacion. La correccion de la frecuencia del proyecto no constituye un resultado de simulacion.

Para continuar: completar las interfaces y el controlador SPI, resolver los errores de compilacion, generar el ELF y verificarlo en MPLAB X Simulator a 7,3728 MHz. Medir el periodo de Timer0, comprobar la salida USART a 9600 baudios y observar RC0/RC5 durante una transferencia SPI. Los sensores y actuadores externos requieren estimulos o validacion adicional sobre el prototipo.
