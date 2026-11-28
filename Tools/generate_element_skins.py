#!/usr/bin/env python3

# This file is part of PadOS.
#
# Copyright (c) 2026 Kurt Skauen
#
# SPDX-License-Identifier: Apache-2.0
###############################################################################

"""Render rounded element PNG skins from their theme palettes using only stdlib."""

import argparse
from pathlib import Path
import xml.etree.ElementTree as ET

from generate_text_box_skins import parse_color, render_frame, write_png


ELEMENTS = (("Panel", "l1", False), ("Item", "l2", True))
STATES = (
    ("Normal", None),
    ("Hovered", "hovered"),
    ("Pressed", "pressed"),
    ("Selected", "selected"),
    ("SelectedHovered", "selected_hovered"),
    ("SelectedPressed", "selected_pressed"),
)


def main():
    default_directory = Path(__file__).resolve().parents[1] / "SDCard/GUI/Styles/Skinned"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--styles-dir", type=Path, default=default_directory)
    arguments = parser.parse_args()
    for theme in ("Normal", "Dark"):
        directory = arguments.styles_dir / theme
        palette = ET.parse(directory / "Style.xml").getroot()
        border = parse_color(palette.attrib["color_element_border"])
        for element, level, raised in ELEMENTS:
            for state, attribute in STATES:
                fill = parse_color(palette.attrib[f"color_background_{attribute or level}"])
                pixels = render_frame(fill, border, 1.0, 0.2, raised and "Pressed" not in state)
                write_png(directory / "Elements" / f"{element}{state}.png", pixels)


if __name__ == "__main__":
    main()
