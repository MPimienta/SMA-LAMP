"""Verify production sensor telemetry from sensors_integration.stc traces.

Run with the directory containing sensors_integration.log,
sensors_integration_trace.log and the production SMA-LAMP.hex. This checks
ideal ADC inputs and an I2C bus held low; it is not an external sensor model.
"""

import argparse
import hashlib
import json
import re
from collections import Counter
from pathlib import Path

FOSC_HZ = 7_372_800
FCY_HZ = FOSC_HZ / 4
RUN_CYCLES = 11_059_200
PAYLOAD_SIZES = {0x00: 1, 0x01: 2, 0x02: 2, 0x03: 2, 0x06: 1}
COMMAND_NAMES = {0: "noise", 1: "light", 2: "co2", 3: "humidity", 6: "temperature"}


def require(condition, message):
    if not condition:
        raise SystemExit("FAIL: " + message)


def read_text(path):
    raw = path.read_bytes()
    if raw.startswith((b"\xff\xfe", b"\xfe\xff")):
        return raw.decode("utf-16")
    return raw.decode("utf-8-sig", errors="replace")


def register_events(path):
    """Return ordered (cycle, operation, register, value, old_value) tuples."""
    cycle = None
    result = []
    for line in read_text(path).splitlines():
        match = re.match(r"^0x([0-9A-Fa-f]+)\s", line)
        if match:
            cycle = int(match.group(1), 16)
        match = re.search(
            r"Wrote: 0x([0-9A-Fa-f]+) to (\w+)\(0x[0-9A-Fa-f]+\)"
            r" was 0x([0-9A-Fa-f]+)", line)
        if match and cycle is not None:
            result.append((cycle, "write", match.group(2).lower(),
                           int(match.group(1), 16), int(match.group(3), 16)))
            continue
        match = re.search(r"Read: 0x([0-9A-Fa-f]+) from (\w+)\(0x[0-9A-Fa-f]+\)", line)
        if match and cycle is not None:
            result.append((cycle, "read", match.group(2).lower(),
                           int(match.group(1), 16), None))
    return result


def decode_frames(tx, payload_length):
    """Decode by the command's specified size; an AA data byte is not a delimiter."""
    frames = []
    index = 0
    while index < len(tx):
        require(len(tx) - index >= 3, "Incomplete UART frame header")
        require(tx[index][1] == 0xAA, "Unexpected byte outside a UART frame")
        command = tx[index + 2][1]
        require(command in PAYLOAD_SIZES, f"Unexpected command 0x{command:02X}")
        data_size = PAYLOAD_SIZES[command]
        total_size = data_size + 5
        require(index + total_size <= len(tx), "Incomplete UART frame")
        data = bytes(value for _, value in tx[index:index + total_size])
        expected_length = data_size if payload_length else total_size
        require(data[1] == expected_length, "UART length field differs from selected convention")
        require(data[-2:] == b"\x00\x00", "Expected the specified two zero CRC bytes")
        frames.append({
            "command": command,
            "sensor": COMMAND_NAMES[command],
            "value": int.from_bytes(data[3:-2], "big"),
            "start_cycle": tx[index][0],
            "start_seconds": tx[index][0] / FCY_HZ,
            "hex": data.hex(" ").upper(),
        })
        index += total_size
    return frames


def adc_observations(events):
    channel = None
    high = None
    samples = []
    starts = []
    for cycle, operation, register, value, old in events:
        if operation == "write" and register == "adcon0":
            channel = (value >> 2) & 0x0F
            if value & 2 and not old & 2:
                starts.append((cycle, channel))
                high = None
        elif operation == "read" and register == "adresh":
            high = value
        elif operation == "read" and register == "adresl":
            require(channel is not None and high is not None,
                    "ADC result read without a selected channel or high byte")
            samples.append((cycle, channel, (high << 8) | value))
            high = None
    return starts, samples


def interval_summary(cycles):
    intervals = [b - a for a, b in zip(cycles, cycles[1:])]
    require(bool(intervals), "Insufficient observations for a period check")
    return {
        "count": len(cycles),
        "min_cycles": min(intervals),
        "max_cycles": max(intervals),
        "min_ms": min(intervals) / FCY_HZ * 1000,
        "max_ms": max(intervals) / FCY_HZ * 1000,
    }


def check_unit_harness(log_path):
    console = read_text(log_path)
    require("cycle break: 0x989680 = 10000000" in console,
            "Mocked sensor harness did not reach its bounded cycle limit")
    match = re.search(r"^0070:\s+([0-9a-fA-F]{2})\s+([0-9a-fA-F]{2})\b",
                      console, re.MULTILINE)
    require(match is not None, "Missing unit harness RAM result")
    result, failed_check = (int(value, 16) for value in match.groups())
    require(result == 1 and failed_check == 0,
            f"Mocked sensor harness failed: result={result}, check={failed_check}")
    return {
        "status": "PASS",
        "cycles": 10_000_000,
        "result_ram_0x70": result,
        "failed_check_ram_0x71": failed_check,
        "scope": "Analog conversions, mocked I2C transactions and binary USART encoding",
    }


def check(log_dir, payload_length=False):
    console = read_text(log_dir / "sensors_integration.log")
    require(f"cycle break: 0xa8c000 = {RUN_CYCLES}" in console,
            "Production run did not reach its six-second cycle limit")
    require(not re.search(r"syntax error|stack overflow|stack underflow", console, re.I),
            "Simulator syntax or runtime error")
    registers = dict((name, int(value, 16)) for name, value in
                     re.findall(r"\b(\w+) = 0x([0-9a-fA-F]+)", console))
    require(registers.get("spbrg") == 191 and registers.get("spbrgh") == 0,
            "Incorrect USART divider for 9600 baud")
    require(registers.get("baudctl", 0) & 8 and registers.get("txsta", 0) & 4,
            "Expected BRG16=1 and BRGH=1")
    require(registers.get("sspadd") == 18, "Incorrect I2C clock divider")
    require(registers.get("portc", 0xFF) & 0x18 == 0,
            "SCL/SDA are not low in the intended I2C fault scenario")

    events = register_events(log_dir / "sensors_integration_trace.log")
    tx = [(cycle, value) for cycle, operation, register, value, _ in events
          if operation == "write" and register == "txreg"]
    frames = decode_frames(tx, payload_length)
    require(Counter(frame["command"] for frame in frames) == {0: 5, 3: 2, 6: 2},
            "Expected five noise frames and two temperature/humidity pairs, with no I2C frames")
    require([frame["command"] for frame in frames] == [6, 3, 0, 0, 0, 0, 0, 6, 3],
            "Unexpected startup or periodic telemetry order")
    expected_values = {0: 1, 3: 50, 6: 25}
    require(all(frame["value"] == expected_values[frame["command"]] for frame in frames),
            "Telemetry does not match the known ideal analog inputs")
    noise = [frame for frame in frames if frame["command"] == 0]
    require(all(abs(frame["start_seconds"] - expected) < 0.03
                for expected, frame in enumerate(noise, 1)),
            "Noise reports do not follow the expected one-second windows")
    require(all(0 <= frame["start_seconds"] < 0.3 for frame in frames[:2]),
            "Startup analog telemetry was delayed excessively by the I2C fault")
    require(all(abs(frame["start_seconds"] - 5) < 0.1 for frame in frames[-2:]),
            "Five-second analog telemetry is missing or delayed excessively")

    reloads = [cycle for cycle, operation, register, value, _ in events
               if operation == "write" and register == "tmr0" and value == 112]
    timer = interval_summary(reloads)
    require(590 <= timer["count"] <= 601, "Timer0 sampling stopped or ran at an unexpected rate")
    require(18432 <= timer["min_cycles"] <= timer["max_cycles"] <= 18700,
            "Timer0 period differs excessively from 10 ms plus interrupt latency")
    starts, samples = adc_observations(events)
    noise_starts = [cycle for cycle, channel in starts if channel == 0]
    noise_period = interval_summary(noise_starts)
    require(len(noise_starts) == len(reloads) - 1,
            "Each Timer0 interrupt must initiate exactly one noise conversion")
    require(18432 <= noise_period["min_cycles"] <= noise_period["max_cycles"] <= 18700,
            "Noise ADC sampling stalled during I2C timeouts")
    counts = Counter(channel for _, channel, _ in samples)
    require(counts == {0: len(noise_starts), 1: 2, 2: 2},
            "Expected completed noise samples plus startup/five-second AN1 and AN2 conversions")
    expected_adc = {0: 614, 1: 51, 2: 481}
    require(all(raw == expected_adc[channel] for _, channel, raw in samples),
            "ADC results do not match the 3.0 V, 0.25 V and 2.35 V stimuli")
    hex_path = log_dir / "SMA-LAMP.hex"
    return {
        "status": "PASS",
        "simulator": "gpsim 0.32.1",
        "device": "PIC16F886",
        "oscillator_hz": FOSC_HZ,
        "cycles": RUN_CYCLES,
        "seconds": RUN_CYCLES / FCY_HZ,
        "production_hex_sha256": hashlib.sha256(hex_path.read_bytes()).hexdigest(),
        "scenario": "Ideal analog inputs; I2C SCL and SDA held at 0 V; no sensor models",
        "analog_stimuli_volts": {"AN0_noise": 3.0, "AN1_LM35": 0.25, "AN2_HIH4000": 2.35},
        "observed_adc_raw": expected_adc,
        "adc_result_counts": dict(counts),
        "timer0_reload_period": timer,
        "noise_adc_start_period": noise_period,
        "uart_txreg_byte_count": len(tx),
        "uart_length_convention": "payload" if payload_length else "total frame",
        "uart_frames": frames,
        "limitations": [
            "Register-level CPU simulation with ideal voltage sources, not physical measurements.",
            "UART verification observes TXREG writes, not an external waveform or SMA-COMP parser.",
            "The I2C scenario validates a bounded stuck-low timeout, not ACK/clock-stretching bus models.",
            "Valid VEML7700/iAQ-Core results are covered by the separate mocked sensor unit harness.",
            "The gpsim PIC16F886 model has no stack breakpoints; check the linked XC8 call depth separately.",
            "Timer0 and ADC sampling include a small interrupt/reload latency beyond nominal 10 ms.",
        ],
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log_dir", type=Path)
    parser.add_argument("--payload-length", action="store_true",
                        help="For a firmware built with SMA_LENGTH_INCLUDES_ENVELOPE=0")
    parser.add_argument("--unit-log", type=Path,
                        help="Also check the separate sensors.stc mocked harness console log")
    parser.add_argument("--output", type=Path, help="Optional JSON result path")
    args = parser.parse_args()
    checks = check(args.log_dir, args.payload_length)
    if args.unit_log:
        checks["mocked_sensor_unit_harness"] = check_unit_harness(args.unit_log)
    result = json.dumps(checks, indent=2) + "\n"
    if args.output:
        args.output.write_text(result, encoding="utf-8")
    print(result, end="")
