#!/usr/bin/env python3

# This file is part of PadOS.
#
# Copyright (c) 2026 Kurt Skauen
#
# SPDX-License-Identifier: Apache-2.0
###############################################################################

"""Render rounded frame PNG skins from their theme palettes using only stdlib."""

import argparse
from pathlib import Path
import xml.etree.ElementTree as ET

from generate_text_box_skins import parse_color, render_frame, write_png


FRAMES = (("Recessed", False, 0.2), ("Raised", True, 0.2), ("Flat", False, 0.0))


def main():
    default_directory = Path(__file__).resolve().parents[1] / "SDCard/GUI/Styles/Skinned"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--styles-dir", type=Path, default=default_directory)
    arguments = parser.parse_args()
    for theme in ("Normal", "Dark"):
        directory = arguments.styles_dir / theme
        palette = ET.parse(directory / "Style.xml").getroot()
        border = parse_color(palette.attrib["color_frame_border"])
        fill = parse_color(palette.attrib["color_background"])
        for frame, raised, depth in FRAMES:
            pixels = render_frame(fill, border, 1.0, depth, raised)
            write_png(directory / "Frames" / f"{frame}.png", pixels)


if __name__ == "__main__":
    main()
