"""Strict business-message parsing for the STM32 serial gateway."""
from datetime import datetime
import re

UINT32_MAX = 0xFFFFFFFF
_DECIMAL = re.compile(r"-?\d{1,3}\.\d")
_UNSIGNED = re.compile(r"\d{1,10}")
_DATE = re.compile(r"\d{4}-\d{2}-\d{2}")
_TIME = re.compile(r"\d{2}:\d{2}:\d{2}")
DHT_ERRORS = {"TIMEOUT", "PULSE", "CHECKSUM", "DEBUG_PAUSE"}


class ProtocolError(ValueError):
    pass


def _uint(value):
    if not _UNSIGNED.fullmatch(value) or int(value) > UINT32_MAX:
        raise ProtocolError("Invalid unsigned 32-bit integer")
    return int(value)


def _timestamp(date, weekday, clock):
    if not _DATE.fullmatch(date) or not _TIME.fullmatch(clock):
        raise ProtocolError("Invalid timestamp format")
    try:
        value = datetime.strptime(date + " " + clock, "%Y-%m-%d %H:%M:%S")
        week = int(weekday)
    except ValueError as exc:
        raise ProtocolError("Invalid timestamp") from exc
    if not (2000 <= value.year <= 2099 and weekday in "1234567" and len(weekday) == 1):
        raise ProtocolError("Timestamp or weekday out of range")
    # Basic firmware checks weekday range only, not its real calendar match.
    return value.strftime("%Y-%m-%d %H:%M:%S"), week


def parse_line(line):
    """Parse one complete ASCII line without its CR/LF terminator."""
    parts = line.split(",")
    kind = parts[0]
    if kind == "ENV" and len(parts) == 7:
        sequence = _uint(parts[1])
        if not _DECIMAL.fullmatch(parts[2]) or not _DECIMAL.fullmatch(parts[3]):
            raise ProtocolError("ENV requires one decimal place")
        temperature, humidity = float(parts[2]), float(parts[3])
        if not (-40 <= temperature <= 125 and 0 <= humidity <= 100):
            raise ProtocolError("ENV reading out of bounds")
        stamp, weekday = _timestamp(parts[4], parts[5], parts[6])
        return dict(kind="ENV", sequence=sequence, temperature=temperature,
                    humidity=humidity, board_time=stamp, weekday=weekday)
    if kind == "ACK" and len(parts) == 2:
        return dict(kind="ACK", count=_uint(parts[1]))
    if kind == "TIME" and len(parts) == 4:
        stamp, weekday = _timestamp(parts[1], parts[2], parts[3])
        return dict(kind="TIME", board_time=stamp, weekday=weekday)
    if kind == "ERR":
        if len(parts) == 4 and parts[1] == "DHT11" and parts[3] in DHT_ERRORS:
            return dict(kind="ERR", subsystem="DHT11", sequence=_uint(parts[2]), error=parts[3])
        if parts == ["ERR", "TIME", "INVALID_DATE"]:
            return dict(kind="ERR", subsystem="TIME", error="INVALID_DATE")
        if len(parts) == 3 and parts[1] == "UART" and parts[2] in {"OVERFLOW", "HARDWARE"}:
            return dict(kind="ERR", subsystem="UART", error=parts[2])
    raise ProtocolError("Unknown or malformed message")


class LineDecoder:
    """Bounded streaming parser: discards an oversized line through its newline."""
    def __init__(self, max_length=256):
        self.max_length = max_length
        self.buffer = bytearray()
        self.dropping = False
        self.errors = 0

    def feed(self, data):
        messages = []
        for byte in data:
            if self.dropping:
                if byte == 10:
                    self.dropping = False
                continue
            if byte == 10:
                line = bytes(self.buffer)
                self.buffer.clear()
                if line.endswith(b"\r"):
                    line = line[:-1]
                if not line:
                    continue
                try:
                    text = line.decode("ascii", errors="strict")
                    messages.append(parse_line(text))
                except (UnicodeError, ProtocolError):
                    self.errors += 1
                continue
            self.buffer.append(byte)
            if len(self.buffer) > self.max_length:
                self.buffer.clear()
                self.dropping = True
                self.errors += 1
        return messages


def make_packet(now):
    if not 2000 <= now.year <= 2099:
        raise ValueError("Protocol supports years 2000-2099")
    return bytes((now.year - 2000, now.month, now.day, now.isoweekday(),
                  now.hour, now.minute, now.second))

