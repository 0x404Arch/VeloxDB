#!/usr/bin/env python3
"""Format a VeloxDB append-only file (AOF) for humans.

VeloxDB stores one command per line in the readable format:

    # VeloxDB AOF v2
    SET user:1 alice
    DEL temp
    EXPIRE user:1 1000

Older VeloxDB versions wrote the same commands as raw RESP:

    *3
    $3
    SET
    $6
    user:1
    $5
    alice

This script detects that legacy format and converts it in place. Already
readable files are left as-is (a header is added when missing).

Usage:
    python3 scripts/format_aof.py [path] [--stdout]
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

HEADER = "# VeloxDB AOF v2"


def read_legacy_resp(text: str) -> list[list[str]]:
    """Parse a legacy RESP-encoded AOF into a list of command parts."""
    pos = 0
    size = len(text)
    commands: list[list[str]] = []

    def read_line() -> str:
        nonlocal pos
        end = text.find("\r\n", pos)
        if end == -1:
            raise ValueError(f"unterminated line at byte {pos}")
        line = text[pos:end]
        pos = end + 2
        return line

    while pos < size:
        while pos < size and text[pos] in " \t\r\n":
            pos += 1
        if pos >= size:
            break

        header = read_line()
        if not header.startswith("*"):
            raise ValueError(f"expected array at byte {pos}, got {header!r}")

        try:
            count = int(header[1:])
        except ValueError as exc:
            raise ValueError(f"invalid array length: {header!r}") from exc

        parts: list[str] = []
        for _ in range(count):
            bulk = read_line()
            if not bulk.startswith("$"):
                raise ValueError(f"expected bulk string, got {bulk!r}")

            try:
                length = int(bulk[1:])
            except ValueError as exc:
                raise ValueError(f"invalid bulk length: {bulk!r}") from exc

            value = text[pos : pos + length]
            if len(value) != length:
                raise ValueError("truncated bulk string")

            pos += length
            if text[pos : pos + 2] != "\r\n":
                raise ValueError("bulk string is not terminated by CRLF")
            pos += 2
            parts.append(value)

        commands.append(parts)

    return commands


def needs_quotes(value: str) -> bool:
    """Return True when an argument cannot be written as a bare token."""
    if not value or value.startswith("#"):
        return True

    for char in value:
        code = ord(char)
        if not (0x20 <= code <= 0x7E) or char in '"\\' or char.isspace():
            return True

    return False


def escape_arg(value: str) -> str:
    """Escape a value using the same rules as the C++ AOF writer."""
    out: list[str] = []

    for char in value:
        if char == "\\":
            out.append("\\\\")
        elif char == '"':
            out.append('\\"')
        elif char == "\n":
            out.append("\\n")
        elif char == "\r":
            out.append("\\r")
        elif char == "\t":
            out.append("\\t")
        elif 0x20 <= ord(char) <= 0x7E:
            out.append(char)
        else:
            out.append(f"\\x{ord(char):02X}")

    return "".join(out)


def format_command(parts: list[str]) -> str:
    """Render one command as a readable line."""
    if not parts:
        return ""

    rendered = [parts[0].upper()]
    for arg in parts[1:]:
        if needs_quotes(arg):
            rendered.append(f'"{escape_arg(arg)}"')
        else:
            rendered.append(arg)

    return " ".join(rendered)


def convert_legacy(text: str) -> str:
    """Convert a legacy RESP AOF to the readable one-command-per-line format."""
    commands = read_legacy_resp(text)
    lines = [HEADER]
    lines.extend(format_command(parts) for parts in commands)
    return "\n".join(lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Convert/format a VeloxDB append-only file."
    )
    parser.add_argument(
        "path",
        nargs="?",
        default="data/appendonly.aof",
        help="AOF file to format (default: data/appendonly.aof)",
    )
    parser.add_argument(
        "--stdout",
        action="store_true",
        help="write the formatted AOF to stdout instead of updating the file",
    )
    args = parser.parse_args()

    path = Path(args.path)

    if not path.exists():
        print(f"{path}: file not found", file=sys.stderr)
        return 1

    # Read bytes so CRLF line endings in legacy RESP files are preserved.
    # surrogateescape keeps arbitrary bytes intact if a value is not UTF-8.
    text = path.read_bytes().decode("utf-8", errors="surrogateescape")

    if text.lstrip().startswith("*"):
        output = convert_legacy(text)
        action = "converted from legacy RESP"
    else:
        output = text
        if not output.startswith(HEADER):
            output = HEADER + "\n" + output
        action = "already readable"

    if args.stdout:
        sys.stdout.write(output)
        return 0

    path.write_bytes(output.encode("utf-8", errors="surrogateescape"))
    print(f"{path}: {action}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
