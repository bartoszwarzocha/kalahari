#!/usr/bin/env python3
"""
add_theme_color.py - adds a main color of the themes in every place it needs.

A main color of the themes (Theme::Colors, the section "colors" of resources/themes/*.json)
is in these places, and the user changes it in Settings > Appearance > Theme, Advanced
Settings, UI Colors:

    include/kalahari/core/theme.h       the field of Theme::Colors
    src/core/theme.cpp                  read in readColors() (default: the dark color),
                                        written in Theme::toJson()
    src/core/theme_manager.cpp          MAIN_COLORS (keys of the color overrides), the
                                        fallback theme (the light color), the colors the
                                        user stores (applyStoredColors)
    resources/themes/Dark.json, Light.json
    src/gui/settings/appearance_pages.cpp   the row of the color in Settings

The script changes all of them or none: when one of the places is not found, it writes
nothing and says which place it is.

Usage:
    python scripts/add_theme_color.py <name> <dark> <light> --label LABEL --description TEXT

    name            camelCase name, the key in the theme files (e.g. "infoPrimary")
    dark, light     the color of the Dark and of the Light theme, #RRGGBB or #RGB
    --label         the name of the color in Settings (e.g. "Primary Info")
    --description   what the color is for: the comment of the field and the tooltip of
                    its row in Settings
    --root          the repository to change (default: the one of this script)

Example:
    python scripts/add_theme_color.py infoPrimary "#6B9BD2" "#3D6A99" \\
        --label "Primary Info" --description "Primary color of the information panels"

Afterwards: build, refresh the translations (target update_translations,
src/CMakeLists.txt), translate the label and the tooltip, and try the color in Settings.
"""

import argparse
import json
import re
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Dict, List, Tuple

THEME_H = "include/kalahari/core/theme.h"
THEME_CPP = "src/core/theme.cpp"
THEME_MANAGER_CPP = "src/core/theme_manager.cpp"
DARK_JSON = "resources/themes/Dark.json"
LIGHT_JSON = "resources/themes/Light.json"
APPEARANCE_PAGES_CPP = "src/gui/settings/appearance_pages.cpp"
ENCODING = "utf-8"  # of the files of the repository

CAMEL_CASE = re.compile(r"[a-z][a-zA-Z0-9]*")
HEX_COLOR = re.compile(r"#([0-9a-fA-F]{6}|[0-9a-fA-F]{3})")


class MissingPlace(Exception):
    """A place of a file the color goes to is not where the script looks for it."""


@dataclass(frozen=True)
class NewColor:
    name: str
    dark: str
    light: str
    label: str
    description: str


def normalized_color(color: str) -> str:
    """#RRGGBB in capitals; #RGB becomes #RRGGBB."""
    color = color.upper()
    if len(color) == 4:
        return "#" + "".join(digit * 2 for digit in color[1:])
    return color


def cpp_string(text: str) -> str:
    """The text as the contents of a C++ string literal."""
    return text.replace("\\", "\\\\").replace('"', '\\"')


def single_match(pattern: str, text: str, place: str) -> re.Match:
    """The one match of the pattern; MissingPlace when there is none or more than one."""
    matches = list(re.finditer(pattern, text, re.MULTILINE | re.DOTALL))
    if len(matches) != 1:
        raise MissingPlace(f"{place} ({len(matches)} found, 1 expected)")
    return matches[0]


def insert_at(text: str, position: int, addition: str) -> str:
    return text[:position] + addition + text[position:]


def grown_array(text: str, name: str, indent: str, entry: str) -> str:
    """The std::array of the pairs (key, field of Theme::Colors) called name, one entry longer.

    indent is the indentation of the line that closes the array.
    """
    match = single_match(r"(std::array<std::pair<const char\*, QColor Theme::Colors::\*>, )(\d+)"
                         r"(> " + name + r"\{\{\n.*?\n)(" + indent + r"\}\};)", text,
                         f"the array {name}")
    grown = (match.group(1) + str(int(match.group(2)) + 1) + match.group(3)
             + f"{indent}    {entry}\n" + match.group(4))
    return text[:match.start()] + grown + text[match.end():]


def add_field(text: str, color: NewColor) -> str:
    """The field of Theme::Colors, after the others."""
    end = single_match(r"^    \} colors;", text, "the end of struct Colors")
    return insert_at(text, end.start(),
                     f"        QColor {color.name}; ///< {color.description}\n")


def add_reading(text: str, color: NewColor) -> str:
    """readColors() reads the color, by default the dark one, as for the other colors."""
    end = single_match(r"^Theme::Colors readColors\(const nlohmann::json& colors\) \{\n.*?"
                       r"^(    return read;)", text, "return read; of readColors()")
    return insert_at(text, end.start(1), f'    read.{color.name} = parseColor(colors.value('
                                         f'"{color.name}", "{color.dark}"));\n')


def add_writing(text: str, color: NewColor) -> str:
    """Theme::toJson() writes the color, as the last of json["colors"]."""
    last = single_match(r'^    json\["colors"\] = \{\n.*?(\})\n    \};', text,
                        'the end of json["colors"] of Theme::toJson()')
    return insert_at(text, last.end(1),
                     f',\n        {{"{color.name}", colorToHex(colors.{color.name})}}')


def add_override_key(text: str, color: NewColor) -> str:
    """The key of the color in MAIN_COLORS, by which its overrides are set."""
    return grown_array(text, "MAIN_COLORS", "",
                       f'{{"{color.name}", &Theme::Colors::{color.name}}},')


def add_fallback(text: str, color: NewColor) -> str:
    """The color of the fallback theme (the light one), after the other main colors."""
    matches = list(re.finditer(r'^    m_currentTheme\.colors\.\w+ = QColor\("#[0-9A-Fa-f]{6}"\);\n',
                               text, re.MULTILINE))
    if not matches:
        raise MissingPlace("the main colors of the fallback theme in ThemeManager()")
    return insert_at(text, matches[-1].end(),
                     f'    m_currentTheme.colors.{color.name} = QColor("{color.light}");\n')


def add_stored_color(text: str, color: NewColor) -> str:
    """The color the user changes in Settings is read back from the settings."""
    return grown_array(text, "panelColors", "    ",
                       f'{{"{color.name}", &Theme::Colors::{color.name}}},')


def add_settings_row(text: str, color: NewColor) -> str:
    """The row of the color in UI Colors, after the last main color there."""
    # [^;]: within one call, whose first semicolon is the one in its lambda
    matches = list(re.finditer(r'^    addColor\(ui, [^;]*\[\]\(const Theme& t\) '
                               r'\{ return t\.colors\.\w+; \}\);\n', text, re.MULTILINE))
    if not matches:
        raise MissingPlace("the rows of the main colors in UI Colors")
    return insert_at(text, matches[-1].end(),
                     f'    addColor(ui, tr("{cpp_string(color.label)}"), '
                     f'tr("{cpp_string(color.description)}"),\n'
                     f'             "themes.", ".colors.{color.name}",\n'
                     f'             [](const Theme& t) {{ return t.colors.{color.name}; }});\n')


def theme_file_with(value: Callable[[NewColor], str]) -> Callable[[str, NewColor], str]:
    """An edit of a theme file: the color, of the given value, as the last of "colors"."""
    def edit(text: str, color: NewColor) -> str:
        theme = json.loads(text)
        if "colors" not in theme:
            raise MissingPlace('the section "colors"')
        theme["colors"][color.name] = value(color)
        return json.dumps(theme, indent=2, ensure_ascii=False) + ("\n" if text.endswith("\n")
                                                                   else "")
    return edit


EDITS: List[Tuple[str, List[Callable[[str, NewColor], str]]]] = [
    (THEME_H, [add_field]),
    (THEME_CPP, [add_reading, add_writing]),
    (THEME_MANAGER_CPP, [add_override_key, add_fallback, add_stored_color]),
    (DARK_JSON, [theme_file_with(lambda color: color.dark)]),
    (LIGHT_JSON, [theme_file_with(lambda color: color.light)]),
    (APPEARANCE_PAGES_CPP, [add_settings_row]),
]


def changed_files(root: Path, color: NewColor) -> Tuple[Dict[Path, str], List[str]]:
    """({file: its new text}, the places not found); nothing is written."""
    texts: Dict[Path, str] = {}
    missing: List[str] = []
    for relative, edits in EDITS:
        path = root / relative
        if not path.exists():
            missing.append(f"{relative}: the file")
            continue
        text = path.read_text(encoding=ENCODING)
        for edit in edits:
            try:
                text = edit(text, color)
            except MissingPlace as place:
                missing.append(f"{relative}: {place}")
        texts[path] = text
    return texts, missing


def already_there(root: Path, name: str) -> bool:
    """Whether Theme::Colors has a field of the name already."""
    header = root / THEME_H
    return header.exists() and re.search(rf"^        QColor {name};", header.read_text(
        encoding=ENCODING), re.MULTILINE) is not None


def parse_arguments() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Adds a main color of the themes")
    parser.add_argument("name", help='camelCase name, e.g. "infoPrimary"')
    parser.add_argument("dark", help="the color of the Dark theme, #RRGGBB or #RGB")
    parser.add_argument("light", help="the color of the Light theme, #RRGGBB or #RGB")
    parser.add_argument("--label", required=True, help="the name of the color in Settings")
    parser.add_argument("--description", required=True,
                        help="what the color is for (comment of the field, tooltip)")
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parent.parent,
                        help="the repository to change")
    return parser.parse_args()


def new_color(args: argparse.Namespace) -> NewColor:
    """The color of the arguments; exits when one of them is wrong."""
    wrong = [f"{args.name} is not a camelCase name"] if not CAMEL_CASE.fullmatch(args.name) else []
    wrong += [f"{value} is not a color #RRGGBB or #RGB" for value in (args.dark, args.light)
              if not HEX_COLOR.fullmatch(value)]
    if already_there(args.root, args.name):
        wrong.append(f"the themes have the color {args.name} already")
    if wrong:
        sys.exit("[FAIL] " + "; ".join(wrong))
    return NewColor(args.name, normalized_color(args.dark), normalized_color(args.light),
                    args.label, args.description)


def main() -> None:
    args = parse_arguments()
    color = new_color(args)
    texts, missing = changed_files(args.root, color)
    if missing:
        print("[FAIL] Nothing was changed; these places were not found:", file=sys.stderr)
        for place in missing:
            print(f"  {place}", file=sys.stderr)
        sys.exit(1)
    for path, text in texts.items():
        path.write_text(text, encoding=ENCODING)
        print(f"[OK] {path.relative_to(args.root).as_posix()}")
    print(f"Added the color {color.name} (Dark {color.dark}, Light {color.light}). Next: build, "
          f"refresh and fill in the translations (target update_translations), try it in "
          f"Settings > Appearance > Theme.")


if __name__ == "__main__":
    main()
