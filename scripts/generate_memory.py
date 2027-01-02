"""
Olvasható rádiócsatornákból előállítja a flashmemória nyers 32 bites tömbjét.

Az adatforrás minden sorában a csatorna sorszáma, frekvenciái, üzemmódja,
AGC-beállításai, hangolási lépése, sávszélessége és címkéje szerepel.
"""

from __future__ import annotations

import argparse
from ast import Import
import csv
import re
import struct
from pathlib import Path


MODE_NAMES = ("AM", "AMS", "LSB", "USB", "FM", "CW")
MODE_VALUES = {name: value for value, name in enumerate(MODE_NAMES)}
ERASED_WORD = 0xFFFFFFFF
CHANNEL_COUNT = 512
WORDS_PER_CHANNEL = 16


def parse_args() -> argparse.Namespace:
    """A parancssori forrás- és célútvonalakat értelmezi."""
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--import-existing",
        metavar="PATH",
        help="A régi nyers memory.cpp tömbből olvasható CSV-t készít.",
    )
    parser.add_argument(
        "--output",
        metavar="PATH",
        help="Az importált vagy előállított forrás célútvonala.",
    )
    return parser.parse_args()


def find_project_root() -> Path:
    """Megkeresi a PlatformIO projekt gyökerét a szkript szülőkönyvtárából."""
    try:
        project_dir = env["PROJECT_DIR"]
    except (NameError, KeyError):
        try:
            script_dir = Path(__file__).resolve().parent
        except NameError:
            script_dir = Path.cwd() / "scripts"
        return script_dir.parent
    return Path(str(project_dir))


def import_existing_memory(source_path: Path) -> list[list[str]]:
    """
    Felbontja a régi nyers tömböt olvasható csatornasorokra.

    @param source_path A régi memory.cpp elérési útja.
    @return Összesen 512 csatornasor, fejléccel együtt nem tartalmazza.
    """
    source = source_path.read_text(encoding="utf-8")
    row_matches = re.findall(r"\{([^{}]+)\}", source)
    if len(row_matches) != CHANNEL_COUNT:
        raise ValueError(
            f"A régi memóriafájlban {len(row_matches)} sor van; "
            f"várt csatornaszám: {CHANNEL_COUNT}"
        )

    channels: list[list[str]] = []
    for channel_number, row in enumerate(row_matches):
        words = [int(value.strip()) for value in row.replace("\n", " ").split(",")]
        if len(words) != WORDS_PER_CHANNEL:
            raise ValueError(
                f"A(z) {channel_number}. csatorna {len(words)} szót tartalmaz; "
                f"várt szószám: {WORDS_PER_CHANNEL}"
            )

        packed = words[3].to_bytes(4, "little")
        mode, agc_setting, agc_gain, step = packed
        bandwidth = words[4] & 0xFF

        label_bytes = b"".join(
            struct.pack("<I", word) for word in words[5:9]
        ).rstrip(b"\x00\xff ")
        label = label_bytes.decode("latin1")

        channels.append(
            [
                str(channel_number),
                str(words[0]),
                str(words[1]),
                str(words[2]),
                MODE_NAMES[mode] if mode < len(MODE_NAMES) else str(mode),
                str(agc_setting),
                str(agc_gain),
                str(step),
                str(bandwidth),
                label,
            ]
        )
    return channels


def read_channels(csv_path: Path) -> list[list[str]]:
    """
    Beolvassa és ellenőrzi a human-readable csatornaadatokat.

    @param csv_path Az olvasható CSV forrás elérési útja.
    @return Pontosan 512 ellenőrzött csatornasor.
    """
    with csv_path.open("r", encoding="utf-8", newline="") as csv_file:
        reader = csv.DictReader(csv_file)
        required_fields = [
            "index",
            "frequency",
            "max_frequency",
            "min_frequency",
            "mode",
            "agc_setting",
            "agc_gain",
            "step",
            "bandwidth",
            "label",
        ]
        if reader.fieldnames != required_fields:
            raise ValueError(
                "Érvénytelen CSV-fejléc. Várt oszlopok: "
                + ", ".join(required_fields)
            )

        channels: dict[int, list[str]] = {}
        for row in reader:
            index = int(row["index"])
            if index in channels:
                raise ValueError(f"A(z) {index}. csatorna többször szerepel.")
            if not 0 <= index < CHANNEL_COUNT:
                raise ValueError(f"A csatornaindex kívül esik a 0-511 tartományon: {index}")

            mode_text = row["mode"].upper()
            if mode_text not in MODE_VALUES:
                raise ValueError(
                    f"A(z) {index}. csatorna érvénytelen üzemmódja: {mode_text}"
                )

            label = row["label"]
            if len(label.encode("latin1")) > 16:
                raise ValueError(
                    f"A(z) {index}. csatorna címkéje hosszabb 16 bájtnál."
                )

            channels[index] = [
                str(index),
                row["frequency"],
                row["max_frequency"],
                row["min_frequency"],
                str(MODE_VALUES[mode_text]),
                row["agc_setting"],
                row["agc_gain"],
                row["step"],
                row["bandwidth"],
                label,
            ]

    if set(channels) != set(range(CHANNEL_COUNT)):
        missing = sorted(set(range(CHANNEL_COUNT)) - set(channels))
        raise ValueError(
            f"Hiányzó csatornaindexek: {missing[:16]}"
            + ("..." if len(missing) > 16 else "")
        )
    return [channels[index] for index in range(CHANNEL_COUNT)]


def encode_channel(row: list[str]) -> list[int]:
    """
    Egy olvasható csatornasort 16 darab 32 bites flashszóvá alakít.

    @param row Az indexet és a csatornaadatokat tartalmazó CSV-sor.
    @return Pontosan 16 32 bites flashszó.
    """
    _, frequency, max_frequency, min_frequency, mode, agc_setting, agc_gain, step, bandwidth, label = row
    mode_value = int(mode)
    agc_setting_value = int(agc_setting)
    agc_gain_value = int(agc_gain)
    step_value = int(step)
    bandwidth_value = int(bandwidth)

    words = [
        int(frequency),
        int(max_frequency),
        int(min_frequency),
        struct.unpack("<I", bytes(
            [mode_value, agc_setting_value, agc_gain_value, step_value]
        ))[0],
        bandwidth_value,
    ]

    label_bytes = label.encode("latin1")
    label_bytes = label_bytes.ljust(16, b"\x20")
    for offset in range(0, 16, 4):
        words.append(struct.unpack("<I", label_bytes[offset:offset + 4])[0])

    while len(words) < WORDS_PER_CHANNEL:
        words.append(ERASED_WORD)
    return words


def write_csv(output_path: Path, channels: list[list[str]]) -> None:
    """Az importált csatornaadatokat olvasható CSV formában írja ki."""
    fieldnames = [
        "index",
        "frequency",
        "max_frequency",
        "min_frequency",
        "mode",
        "agc_setting",
        "agc_gain",
        "step",
        "bandwidth",
        "label",
    ]
    output_path.parent.mkdir(parents=True, exist_ok=True)
    with output_path.open("w", encoding="utf-8", newline="") as csv_file:
        writer = csv.writer(csv_file, lineterminator="\n")
        writer.writerow(fieldnames)
        writer.writerows(channels)


def write_memory_cpp(output_path: Path, channels: list[list[str]]) -> None:
    """
    A CSV sorokból előállítja a flashcímre illeszkedő memory-generated.cpp tömböt.

    @param output_path A generált C++ forrás elérési útja.
    @param channels Pontosan ellenőrzött olvasható csatornasorok.
    """
    lines = [
        "/**",
        " * @file memory-generated.cpp",
        " *",
        " * @brief A build során a data/memory_channels.csv fájlból generált rádió csatorna memória.",
        " * @note A csatornalista buildtime generált kód, nem kézzel szerkesztendő!!",
        " */",
        "",
        "#include <pico.h>",
        "",
        '#include "memory.h"',
        "",
        "const uint32_t __in_flash() __attribute__((aligned(4096))) "
        "RADIO_MEMORY[512][16] = {",
    ]

    for row in channels:
        words = encode_channel(row)
        words_text = ", ".join(str(word) for word in words)
        lines.append(f"    {{{words_text}}},")

    lines[-1] = lines[-1].rstrip(",")
    lines.append("};")
    lines.append("")
    output_path.write_text("\n".join(lines), encoding="utf-8")


def main() -> None:
    """Importál vagy generál, a parancssori működéstől függően."""
    args = parse_args()
    project_root = find_project_root()

    if args.import_existing:
        source_path = Path(args.import_existing)
        if not source_path.is_absolute():
            source_path = project_root / source_path
        output_path = Path(args.output) if args.output else project_root / "data" / "memory_channels.csv"
        if not output_path.is_absolute():
            output_path = project_root / output_path
        write_csv(output_path, import_existing_memory(source_path))
        return

    csv_path = project_root / "data" / "memory_channels.csv"
    output_path = project_root / "src" / "settings" / "memory-generated.cpp"
    write_memory_cpp(output_path, read_channels(csv_path))


try:
    Import("env")
except NameError:
    if __name__ == "__main__":
        main()
else:
    project_root = find_project_root()
    csv_path = project_root / "data" / "memory_channels.csv"
    output_path = project_root / "src" / "settings" / "memory-generated.cpp"
    write_memory_cpp(output_path, read_channels(csv_path))
