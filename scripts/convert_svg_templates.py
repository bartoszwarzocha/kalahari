#!/usr/bin/env python3
"""
Convert SVG icons to template format with color placeholders.

This script processes SVG files and replaces fill colors with placeholders:
- Elements with opacity > 0.5 (or no opacity) -> {COLOR_PRIMARY}
- Elements with opacity <= 0.5 -> {COLOR_SECONDARY}

After assigning colors, opacity attributes are REMOVED so the user
has full control over the final color appearance.

Usage:
    python convert_svg_templates.py [directory]

If no directory specified, processes resources/icons/twotone/
"""

import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


# Register SVG namespace to preserve it in output
ET.register_namespace('', 'http://www.w3.org/2000/svg')
ET.register_namespace('xlink', 'http://www.w3.org/1999/xlink')

SHAPE_TAGS = ('circle', 'rect', 'polygon', 'polyline', 'ellipse', 'line')
# The elements that get a colour: paths, shapes and the groups around them
PROCESSED_TAGS = ('path', *SHAPE_TAGS, 'g')
PRIMARY = '{COLOR_PRIMARY}'
SECONDARY = '{COLOR_SECONDARY}'


def get_opacity(element):
    """Get opacity value from element, defaulting to 1.0."""
    # Check both opacity and fill-opacity
    opacity_str = element.get('opacity', element.get('fill-opacity', '1.0'))
    try:
        return float(opacity_str)
    except ValueError:
        return 1.0


def inherits_no_fill(element, parents):
    """Whether the nearest ancestor that sets a fill sets fill="none"."""
    ancestor = parents.get(element)
    while ancestor is not None:
        fill = ancestor.get('fill')
        if fill is not None:
            return fill == 'none'
        ancestor = parents.get(ancestor)
    return False


def has_placeholder(svg_content):
    """Check if SVG already has color placeholders."""
    return PRIMARY in svg_content or SECONDARY in svg_content


def local_name_of(element):
    """The tag of an element without its namespace."""
    return element.tag.split('}')[-1]


def removed_opacity(element):
    """Removes the opacity attributes of an element; whether it had any."""
    had_opacity = False
    for name in ('opacity', 'fill-opacity'):
        if name in element.attrib:
            del element.attrib[name]
            had_opacity = True
    return had_opacity


def needs_new_fill(element, parents):
    """Whether an element without a fill gets one: it draws (path data or a shape), it is not a
    group, and no group above it keeps it invisible with fill="none"."""
    name = local_name_of(element)
    if name == 'g' or inherits_no_fill(element, parents):
        return False
    return bool(element.get('d')) or name in SHAPE_TAGS


def template_element(element, parents):
    """Gives one element its colour placeholder, chosen by the opacity it had, and removes the
    opacity; whether the element changed."""
    opacity = get_opacity(element)   # read before the attributes go
    changed = removed_opacity(element)
    fill = element.get('fill', '')
    if fill == 'none' or fill.startswith('{COLOR_'):
        return changed
    if fill or needs_new_fill(element, parents):
        element.set('fill', SECONDARY if opacity <= 0.5 else PRIMARY)
        return True
    return changed


def svg_text(root):
    """The SVG of a tree, without the namespace prefixes ElementTree adds."""
    output = ET.tostring(root, encoding='unicode')
    output = output.replace('ns0:', '').replace(':ns0', '')
    output = re.sub(r'\s+xmlns:ns\d+="[^"]*"', '', output)
    if 'xmlns=' not in output:
        output = output.replace('<svg', '<svg xmlns="http://www.w3.org/2000/svg"', 1)
    return output


def convert_svg_to_template(svg_path):
    """
    Convert SVG file to template format with color placeholders.

    Returns:
        tuple: (success: bool, message: str)
    """
    try:
        with open(svg_path, 'r', encoding='utf-8') as f:
            original_content = f.read()

        # Placeholders and no opacity left to remove ("fill-opacity=" contains "opacity=")
        if has_placeholder(original_content) and 'opacity=' not in original_content:
            return True, "Already converted (no opacity to remove)"

        try:
            root = ET.fromstring(original_content)
        except ET.ParseError as e:
            return False, f"XML parse error: {e}"

        # The parent of every element, for the fill a group gives its shapes
        parents = {child: parent for parent in root.iter() for child in parent}
        changes = [template_element(element, parents) for element in root.iter()
                   if local_name_of(element) in PROCESSED_TAGS]
        if not any(changes):
            return True, "No changes needed"

        with open(svg_path, 'w', encoding='utf-8') as f:
            f.write(svg_text(root))

        return True, "Converted successfully"

    except Exception as e:
        return False, f"Error: {e}"


def process_directory(dir_path):
    """Process all SVG files in directory."""
    dir_path = Path(dir_path)

    if not dir_path.exists():
        print(f"Error: Directory '{dir_path}' does not exist")
        return

    svg_files = list(dir_path.glob('*.svg'))

    if not svg_files:
        print(f"No SVG files found in '{dir_path}'")
        return

    print(f"Processing {len(svg_files)} SVG files in '{dir_path}'...")
    print("=" * 60)

    converted = 0
    skipped = 0
    failed = 0

    for svg_file in sorted(svg_files):
        success, message = convert_svg_to_template(svg_file)

        if success:
            if "Already" in message or "No changes" in message:
                print(f"  [SKIP] {svg_file.name}: {message}")
                skipped += 1
            else:
                print(f"  [OK]   {svg_file.name}: {message}")
                converted += 1
        else:
            print(f"  [FAIL] {svg_file.name}: {message}")
            failed += 1

    print("=" * 60)
    print(f"Results: {converted} converted, {skipped} skipped, {failed} failed")
    print(f"Total: {len(svg_files)} files processed")


def main():
    # Default directory
    default_dir = "resources/icons/twotone"

    # Get directory from command line or use default
    if len(sys.argv) > 1:
        target_dir = sys.argv[1]
    else:
        # Try to find project root
        script_dir = Path(__file__).parent
        project_root = script_dir.parent
        target_dir = project_root / default_dir

    process_directory(target_dir)


if __name__ == "__main__":
    main()
