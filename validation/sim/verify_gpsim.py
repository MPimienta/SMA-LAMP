"""Check gpsim 0.32.1 register traces from the production and SPI smoke runs."""

import argparse
import json
import re
from pathlib import Path

FCY = 7372800 / 4
PATTERNS = [0x00, 0xFF, 0x80, 0x01, 0xAA, 0x55, 0x3C, 0xA5]


def read_text(path):
    raw = path.read_bytes()
    if raw.startswith((b"\xff\xfe", b"\xfe\xff")):
        return raw.decode("utf-16")
    return raw.decode("utf-8-sig", errors="replace")


def register_writes(path):
    cycle = None
    result = []
    for line in read_text(path).splitlines():
        match = re.match(r"^0x([0-9A-Fa-f]+)\s", line)
        if match:
            cycle = int(match.group(1), 16)
        match = re.search(
            r"Wrote: 0x([0-9A-Fa-f]+) to (\w+)\(0x[0-9A-Fa-f]+\) was 0x([0-9A-Fa-f]+)",
            line,
        )
        if match and cycle is not None:
            result.append((cycle, match.group(2).lower(), int(match.group(1), 16), int(match.group(3), 16)))
    return result


def require(condition, message):
    if not condition:
        raise SystemExit("FAIL: " + message)


def check(log_dir):
    writes = register_writes(log_dir / "spi_trace.log")
    rises = [(cycle, (new >> 5) & 1) for cycle, reg, new, old in writes
             if reg == "portc" and not (old & 1) and (new & 1)]
    require(len(rises) == 64, "Expected 64 rising clock edges")
    decoded = []
    for start in range(0, len(rises), 8):
        value = 0
        for _, bit in rises[start:start + 8]:
            value = (value << 1) | bit
        decoded.append(value)
    require(decoded == PATTERNS, "SPI byte order or data bits differ")
    spi_console = read_text(log_dir / "spi.log")
    match = re.search(r"^0070:\s+([0-9a-fA-F]{2})\b", spi_console, re.MULTILINE)
    require(match is not None and int(match.group(1), 16) == 1,
            "Harness result at RAM 0x70 is not PASS")
    require("cycle break: 0x4e20 = 20000" in spi_console,
            "SPI run did not reach its bounded cycle limit")

    writes = register_writes(log_dir / "production_trace.log")
    tx = [(cycle, new) for cycle, reg, new, _ in writes if reg == "txreg"]
    text = bytes(value for _, value in tx).decode("ascii")
    expected_text = "Hola_1s\r\n" * 5 + "HOLA_5S\r\n"
    require(text == expected_text, "Unexpected production TXREG output during the 6-second run")
    production_console = read_text(log_dir / "production.log")
    require("cycle break: 0xa8c000 = 11059200" in production_console,
            "Production run did not reach 6 seconds")
    reloads = [cycle for cycle, reg, new, _ in writes if reg == "tmr0" and new == 112]
    require(len(reloads) > 500, "Insufficient Timer0 reloads")
    intervals = [b - a for a, b in zip(reloads, reloads[1:])]
    require(all(18432 <= interval <= 18500 for interval in intervals),
            "Timer0 reload interval outside the expected nominal period plus ISR latency")
    starts = [tx[index][0] / FCY for index, (_, value) in enumerate(tx)
              if index == 0 or tx[index - 1][1] == 10]
    require(len(starts) == 6, "Expected six UART line starts")
    require(all(abs(actual - expected) < 0.02
                for actual, expected in zip(starts[:5], range(1, 6))),
            "UART one-second messages are not periodic within the latency allowance")
    require(abs(starts[5] - 5.0) < 0.03,
            "UART five-second message is outside the latency allowance")
    return {
        "status": "PASS",
        "simulator": "gpsim 0.32.1",
        "device": "PIC16F886",
        "oscillator_hz": 7372800,
        "production_cycles": 11059200,
        "production_seconds": 6,
        "production_uart_txreg_text": text,
        "production_uart_line_start_seconds": starts,
        "timer0_reload_count_including_initialization": len(reloads),
        "timer0_reload_period_cycles_min": min(intervals),
        "timer0_reload_period_cycles_max": max(intervals),
        "timer0_reload_period_ms_min": min(intervals) / FCY * 1000,
        "timer0_reload_period_ms_max": max(intervals) / FCY * 1000,
        "spi_cycles": 20000,
        "spi_result_ram_0x70": 1,
        "spi_rising_edges_rc0": len(rises),
        "spi_decoded_rc5_bytes_hex": [f"{value:02X}" for value in decoded],
        "limitations": [
            "Register-level CPU simulation; no physical board or external sensor models.",
            "UART verification observes TXREG writes, not an external serial waveform.",
            "Timer0 reload includes ISR latency and is slightly longer than the nominal 10 ms.",
            "PWM function bodies and application TODOs remain unimplemented.",
            "No complete SK9822 frame or LED hardware validation.",
        ],
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log_dir", type=Path, help="Directory containing both trace and console logs")
    parser.add_argument("--output", type=Path, help="Optional JSON result path")
    args = parser.parse_args()
    result = json.dumps(check(args.log_dir), indent=2) + "\n"
    if args.output:
        args.output.write_text(result, encoding="utf-8")
    print(result, end="")
