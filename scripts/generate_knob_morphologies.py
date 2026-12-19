#!/usr/bin/env python3
"""
Extract and normalize SVG path data from knob template SVGs into C++ data.

Parses individual SVG knob files, extracts multiple layers (body, detail,
indicator), normalizes coordinates to unit space (center at origin, outer
radius = 1.0), and outputs a C++ include file with string literals.

Usage:
    python3 generate_knob_morphologies.py <svg_dir> <output_file>

Example:
    python3 scripts/generate_knob_morphologies.py \
        /Users/oli/Desktop/SVGKnobTemplates/knobs/ \
        src/widgets/mgfx_knob_morphology_data.inc
"""

import math
import os
import re
import sys
import xml.etree.ElementTree as ET


# ---------------------------------------------------------------------------
# 2D Affine Transform
# ---------------------------------------------------------------------------

class AffineTransform:
    """2D affine transform as a 3x3 matrix [a c e; b d f; 0 0 1]."""

    def __init__(self, a=1, b=0, c=0, d=1, e=0, f=0):
        self.a, self.b, self.c, self.d, self.e, self.f = a, b, c, d, e, f

    @staticmethod
    def translate(tx, ty):
        return AffineTransform(1, 0, 0, 1, tx, ty)

    @staticmethod
    def scale(sx, sy=None):
        if sy is None:
            sy = sx
        return AffineTransform(sx, 0, 0, sy, 0, 0)

    @staticmethod
    def rotate(angle_deg):
        r = math.radians(angle_deg)
        c, s = math.cos(r), math.sin(r)
        return AffineTransform(c, s, -s, c, 0, 0)

    def compose(self, other):
        """Return self * other (apply other first, then self)."""
        return AffineTransform(
            self.a * other.a + self.c * other.b,
            self.b * other.a + self.d * other.b,
            self.a * other.c + self.c * other.d,
            self.b * other.c + self.d * other.d,
            self.a * other.e + self.c * other.f + self.e,
            self.b * other.e + self.d * other.f + self.f,
        )

    def apply(self, x, y):
        return (self.a * x + self.c * y + self.e,
                self.b * x + self.d * y + self.f)

    def apply_vector(self, dx, dy):
        """Transform a vector (no translation)."""
        return (self.a * dx + self.c * dy,
                self.b * dx + self.d * dy)

    def uniform_scale(self):
        """Approximate uniform scale factor."""
        return math.sqrt(abs(self.a * self.d - self.b * self.c))


def parse_transform(s):
    """Parse an SVG transform attribute into an AffineTransform."""
    if not s:
        return AffineTransform()

    result = AffineTransform()
    for match in re.finditer(r'(\w+)\s*\(([^)]+)\)', s):
        func = match.group(1)
        args = [float(x) for x in re.split(r'[\s,]+', match.group(2).strip())]

        if func == 'translate':
            tx = args[0]
            ty = args[1] if len(args) > 1 else 0
            result = result.compose(AffineTransform.translate(tx, ty))
        elif func == 'scale':
            sx = args[0]
            sy = args[1] if len(args) > 1 else sx
            result = result.compose(AffineTransform.scale(sx, sy))
        elif func == 'rotate':
            angle = args[0]
            if len(args) == 3:
                cx, cy = args[1], args[2]
                result = result.compose(AffineTransform.translate(cx, cy))
                result = result.compose(AffineTransform.rotate(angle))
                result = result.compose(AffineTransform.translate(-cx, -cy))
            else:
                result = result.compose(AffineTransform.rotate(angle))
        elif func == 'matrix':
            if len(args) == 6:
                result = result.compose(AffineTransform(*args))

    return result


# ---------------------------------------------------------------------------
# SVG Path Parser and Transformer
# ---------------------------------------------------------------------------

def tokenize_path(d):
    """Tokenize an SVG path d attribute into commands and numbers."""
    tokens = []
    for tok in re.findall(r'[a-zA-Z]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?', d):
        if re.match(r'[a-zA-Z]', tok):
            tokens.append(tok)
        else:
            tokens.append(float(tok))
    return tokens


def parse_path_segments(d):
    """Parse SVG path d into list of (command, [args...]) segments."""
    tokens = tokenize_path(d)
    segments = []
    i = 0
    current_cmd = None

    while i < len(tokens):
        if isinstance(tokens[i], str):
            current_cmd = tokens[i]
            i += 1
        elif current_cmd is None:
            break

        cmd = current_cmd
        args = []

        arg_counts = {
            'M': 2, 'm': 2, 'L': 2, 'l': 2, 'H': 1, 'h': 1, 'V': 1, 'v': 1,
            'C': 6, 'c': 6, 'S': 4, 's': 4, 'Q': 4, 'q': 4, 'T': 2, 't': 2,
            'A': 7, 'a': 7, 'Z': 0, 'z': 0,
        }

        n = arg_counts.get(cmd, 0)
        if n == 0:
            segments.append((cmd, []))
        else:
            while i < len(tokens) and isinstance(tokens[i], (int, float)):
                for _ in range(n):
                    if i < len(tokens) and isinstance(tokens[i], (int, float)):
                        args.append(tokens[i])
                        i += 1
                if len(args) >= n:
                    segments.append((cmd, args[:n]))
                    args = args[n:]
                    if cmd == 'M':
                        cmd = 'L'
                    elif cmd == 'm':
                        cmd = 'l'
                else:
                    break

    return segments


def transform_path_segments(segments, transform):
    """Apply an affine transform to parsed path segments, converting all to absolute."""
    result = []
    cx, cy = 0.0, 0.0
    sx, sy = 0.0, 0.0

    for cmd, args in segments:
        if cmd == 'M':
            x, y = transform.apply(args[0], args[1])
            result.append(('M', [x, y]))
            cx, cy = args[0], args[1]
            sx, sy = cx, cy
        elif cmd == 'm':
            ax, ay = cx + args[0], cy + args[1]
            x, y = transform.apply(ax, ay)
            result.append(('M', [x, y]))
            cx, cy = ax, ay
            sx, sy = cx, cy
        elif cmd == 'L':
            x, y = transform.apply(args[0], args[1])
            result.append(('L', [x, y]))
            cx, cy = args[0], args[1]
        elif cmd == 'l':
            ax, ay = cx + args[0], cy + args[1]
            x, y = transform.apply(ax, ay)
            result.append(('L', [x, y]))
            cx, cy = ax, ay
        elif cmd == 'H':
            x, y = transform.apply(args[0], cy)
            result.append(('L', [x, y]))
            cx = args[0]
        elif cmd == 'h':
            ax = cx + args[0]
            x, y = transform.apply(ax, cy)
            result.append(('L', [x, y]))
            cx = ax
        elif cmd == 'V':
            x, y = transform.apply(cx, args[0])
            result.append(('L', [x, y]))
            cy = args[0]
        elif cmd == 'v':
            ay = cy + args[0]
            x, y = transform.apply(cx, ay)
            result.append(('L', [x, y]))
            cy = ay
        elif cmd == 'C':
            x1, y1 = transform.apply(args[0], args[1])
            x2, y2 = transform.apply(args[2], args[3])
            x, y = transform.apply(args[4], args[5])
            result.append(('C', [x1, y1, x2, y2, x, y]))
            cx, cy = args[4], args[5]
        elif cmd == 'c':
            ax1, ay1 = cx + args[0], cy + args[1]
            ax2, ay2 = cx + args[2], cy + args[3]
            ax, ay = cx + args[4], cy + args[5]
            x1, y1 = transform.apply(ax1, ay1)
            x2, y2 = transform.apply(ax2, ay2)
            x, y = transform.apply(ax, ay)
            result.append(('C', [x1, y1, x2, y2, x, y]))
            cx, cy = ax, ay
        elif cmd == 'S':
            x2, y2 = transform.apply(args[0], args[1])
            x, y = transform.apply(args[2], args[3])
            result.append(('S', [x2, y2, x, y]))
            cx, cy = args[2], args[3]
        elif cmd == 's':
            ax2, ay2 = cx + args[0], cy + args[1]
            ax, ay = cx + args[2], cy + args[3]
            x2, y2 = transform.apply(ax2, ay2)
            x, y = transform.apply(ax, ay)
            result.append(('S', [x2, y2, x, y]))
            cx, cy = ax, ay
        elif cmd == 'Q':
            x1, y1 = transform.apply(args[0], args[1])
            x, y = transform.apply(args[2], args[3])
            result.append(('Q', [x1, y1, x, y]))
            cx, cy = args[2], args[3]
        elif cmd == 'q':
            ax1, ay1 = cx + args[0], cy + args[1]
            ax, ay = cx + args[2], cy + args[3]
            x1, y1 = transform.apply(ax1, ay1)
            x, y = transform.apply(ax, ay)
            result.append(('Q', [x1, y1, x, y]))
            cx, cy = ax, ay
        elif cmd == 'T':
            x, y = transform.apply(args[0], args[1])
            result.append(('T', [x, y]))
            cx, cy = args[0], args[1]
        elif cmd == 't':
            ax, ay = cx + args[0], cy + args[1]
            x, y = transform.apply(ax, ay)
            result.append(('T', [x, y]))
            cx, cy = ax, ay
        elif cmd == 'A':
            rx, ry = args[0], args[1]
            rot = args[2]
            la, sw = args[3], args[4]
            ex, ey = args[5], args[6]
            tex, tey = transform.apply(ex, ey)
            sc = transform.uniform_scale()
            trx, try_ = rx * sc, ry * sc
            result.append(('A', [trx, try_, rot, la, sw, tex, tey]))
            cx, cy = ex, ey
        elif cmd == 'a':
            rx, ry = args[0], args[1]
            rot = args[2]
            la, sw = args[3], args[4]
            dx, dy = args[5], args[6]
            ex, ey = cx + dx, cy + dy
            tex, tey = transform.apply(ex, ey)
            sc = transform.uniform_scale()
            trx, try_ = rx * sc, ry * sc
            result.append(('A', [trx, try_, rot, la, sw, tex, tey]))
            cx, cy = ex, ey
        elif cmd in ('Z', 'z'):
            result.append(('Z', []))
            cx, cy = sx, sy

    return result


def segments_to_string(segments):
    """Convert parsed segments back to SVG path d string."""
    parts = []
    for cmd, args in segments:
        if not args:
            parts.append(cmd)
        else:
            formatted = ' '.join(f'{v:.6g}' for v in args)
            parts.append(f'{cmd}{formatted}')
    return ' '.join(parts)


def path_bounds(segments):
    """Compute approximate bounds from path segment endpoints."""
    xs, ys = [], []
    for cmd, args in segments:
        if cmd in ('M', 'L', 'T'):
            xs.append(args[0])
            ys.append(args[1])
        elif cmd == 'C':
            xs.extend(args[0::2])
            ys.extend(args[1::2])
        elif cmd in ('S', 'Q'):
            xs.extend(args[0::2])
            ys.extend(args[1::2])
        elif cmd == 'A':
            xs.append(args[5])
            ys.append(args[6])

    if not xs or not ys:
        return 0, 0, 0, 0
    return min(xs), min(ys), max(xs), max(ys)


def normalize_segments(segments, center_x, center_y, radius):
    """Translate and scale segments so center is at origin and outer extent = 1.0."""
    if radius < 1e-6:
        return segments

    scale = 1.0 / radius
    t = AffineTransform.translate(-center_x, -center_y)
    full = AffineTransform.scale(scale).compose(t)

    result = []
    for cmd, args in segments:
        if cmd in ('M', 'L', 'T'):
            x, y = full.apply(args[0], args[1])
            result.append((cmd, [x, y]))
        elif cmd == 'C':
            x1, y1 = full.apply(args[0], args[1])
            x2, y2 = full.apply(args[2], args[3])
            x, y = full.apply(args[4], args[5])
            result.append((cmd, [x1, y1, x2, y2, x, y]))
        elif cmd == 'S':
            x2, y2 = full.apply(args[0], args[1])
            x, y = full.apply(args[2], args[3])
            result.append((cmd, [x2, y2, x, y]))
        elif cmd == 'Q':
            x1, y1 = full.apply(args[0], args[1])
            x, y = full.apply(args[2], args[3])
            result.append((cmd, [x1, y1, x, y]))
        elif cmd == 'A':
            rx, ry = args[0] * scale, args[1] * scale
            x, y = full.apply(args[5], args[6])
            result.append(('A', [rx, ry, args[2], args[3], args[4], x, y]))
        elif cmd == 'Z':
            result.append(('Z', []))
        else:
            result.append((cmd, args))
    return result


# ---------------------------------------------------------------------------
# SVG File Parser
# ---------------------------------------------------------------------------

NS = {'svg': 'http://www.w3.org/2000/svg'}

# Layer roles
ROLE_BODY = 0
ROLE_DETAIL = 1


def find_elements(root):
    """Find all circle, ellipse, path, and rect elements with accumulated transforms.
    Skips elements inside <defs> blocks (masks, clip definitions).
    Inherits fill from parent <g> elements."""
    results = []

    def walk(el, parent_transform, inherited_fill='', in_defs=False):
        t_attr = el.get('transform', '')
        local_t = parse_transform(t_attr)
        current_t = parent_transform.compose(local_t)

        tag = el.tag.split('}')[-1] if '}' in el.tag else el.tag

        if tag == 'defs':
            in_defs = True

        # Inherit fill: use element's own fill if set, otherwise inherit from parent
        own_fill = el.get('fill', '')
        effective_fill = own_fill if own_fill else inherited_fill

        if not in_defs:
            if tag == 'circle':
                cx = float(el.get('cx', 0))
                cy = float(el.get('cy', 0))
                r = float(el.get('r', 0))
                tx, ty = current_t.apply(cx, cy)
                tr = r * current_t.uniform_scale()
                results.append(('circle', {'cx': tx, 'cy': ty, 'r': tr,
                                           'fill': effective_fill,
                                           'id': el.get('id', '')}))

            elif tag == 'ellipse':
                cx = float(el.get('cx', 0))
                cy = float(el.get('cy', 0))
                rx = float(el.get('rx', 0))
                ry = float(el.get('ry', 0))
                tx, ty = current_t.apply(cx, cy)
                sc = current_t.uniform_scale()
                results.append(('circle', {'cx': tx, 'cy': ty, 'r': max(rx, ry) * sc,
                                           'fill': effective_fill,
                                           'id': el.get('id', '')}))

            elif tag == 'path':
                d = el.get('d', '')
                if d:
                    results.append(('path', {'d': d, 'transform': current_t,
                                             'fill': effective_fill,
                                             'id': el.get('id', ''),
                                             'mask': el.get('mask', '')}))

            elif tag == 'rect':
                x = float(el.get('x', 0))
                y = float(el.get('y', 0))
                w = float(el.get('width', 0))
                h = float(el.get('height', 0))
                if w > 0 and h > 0:
                    results.append(('rect', {'x': x, 'y': y, 'w': w, 'h': h,
                                             'transform': current_t,
                                             'fill': effective_fill,
                                             'id': el.get('id', '')}))

        for child in el:
            walk(child, current_t, effective_fill, in_defs)

    walk(root, AffineTransform())
    return results


def is_dark_fill(fill):
    """Returns True if the fill color is dark/black."""
    if not fill:
        return False
    fill = fill.strip().lower()
    if fill in ('#000000', '#000', 'black', '#000400'):
        return True
    return False


def is_light_fill(fill):
    """Returns True if the fill color is light/white."""
    if not fill:
        return False
    fill = fill.strip().lower()
    if fill in ('#ffffff', '#fff', 'white'):
        return True
    return False


def circle_to_path_segments(cx, cy, r):
    """Convert a circle to arc path segments for normalization."""
    # Circle as two arcs
    return [
        ('M', [cx + r, cy]),
        ('A', [r, r, 0, 1, 1, cx - r, cy]),
        ('A', [r, r, 0, 1, 1, cx + r, cy]),
        ('Z', []),
    ]


def path_area_estimate(segments):
    """Estimate the area of a path from its bounding box."""
    bx0, by0, bx1, by1 = path_bounds(segments)
    return (bx1 - bx0) * (by1 - by0)


def process_svg(filepath):
    """Extract multi-layer morphology data from an SVG knob file.

    Returns dict with: name, layers (list of {svg_path, role}), inner_radius_ratio
    or None if extraction fails.
    """
    try:
        tree = ET.parse(filepath)
    except ET.ParseError as e:
        print(f"  XML parse error: {e}", file=sys.stderr)
        return None

    root = tree.getroot()
    elements = find_elements(root)

    circles = [e for e in elements if e[0] == 'circle']
    paths = [e for e in elements if e[0] == 'path']

    if not paths and not circles:
        return None

    # Find outer and inner circles
    outer_circle = None
    inner_circle = None

    if circles:
        circles_sorted = sorted(circles, key=lambda c: c[1]['r'], reverse=True)
        outer_circle = circles_sorted[0]
        if len(circles_sorted) >= 2:
            for c in circles_sorted[1:]:
                if c[1]['r'] < outer_circle[1]['r'] * 0.95:
                    inner_circle = c
                    break

    # Compute bounds for each path in absolute coordinates (before normalization)
    path_infos = []
    for p in paths:
        d = p[1]['d']
        segments = parse_path_segments(d)
        complexity = len(segments)
        abs_segments = transform_path_segments(segments, p[1]['transform'])
        bx0, by0, bx1, by1 = path_bounds(abs_segments)
        w = bx1 - bx0
        h = by1 - by0
        path_infos.append({
            'path': p,
            'abs_segments': abs_segments,
            'complexity': complexity,
            'fill': p[1]['fill'],
            'is_dark': is_dark_fill(p[1]['fill']),
            'is_light': is_light_fill(p[1]['fill']),
            'bounds': (bx0, by0, bx1, by1),
            'width': w,
            'height': h,
            'area': w * h,
        })

    # Determine center and radius
    if outer_circle:
        center_x = outer_circle[1]['cx']
        center_y = outer_circle[1]['cy']
        outer_r = outer_circle[1]['r']
    elif path_infos:
        # No circle: use bounds of the largest-area path
        best = max(path_infos, key=lambda p: p['area'])
        bx0, by0, bx1, by1 = best['bounds']
        center_x = (bx0 + bx1) / 2
        center_y = (by0 + by1) / 2
        outer_r = max(bx1 - bx0, by1 - by0) / 2
    else:
        return None

    # Check which paths have circular masks (masked to a circle in the SVG)
    for pi in path_infos:
        pi['has_circle_mask'] = bool(pi['path'][1].get('mask', ''))

    # Determine if we should use circle-as-body.
    # Conditions: (a) all paths are small, OR (b) dark circle + light masked paths,
    # OR (c) dark circle + all light paths are smaller than the circle
    circle_diameter = outer_r * 2
    max_path_dim = max((max(pi['width'], pi['height']) for pi in path_infos),
                       default=0) if path_infos else 0
    paths_are_small = path_infos and max_path_dim < circle_diameter * 0.5

    # Check for masked paths (paths clipped to a circle mask in the SVG).
    # When all paths have mask attributes, the visible result is clipped to the circle.
    all_masked = path_infos and all(pi['has_circle_mask'] for pi in path_infos)

    use_circle_as_body = (paths_are_small or all_masked) and outer_circle is not None

    # Find the best body path candidate among paths (when not using circle-as-body)
    body_path_info = None
    if path_infos and not use_circle_as_body:
        candidates = sorted(path_infos, key=lambda p: (p['area'], p['complexity']),
                            reverse=True)
        body_path_info = candidates[0]
        # Only prefer light-colored path when there's a circle background
        if outer_circle:
            for c in candidates:
                if c['is_light'] and c['area'] >= candidates[0]['area'] * 0.4:
                    body_path_info = c
                    break

    # If the body path extends beyond the circle, use path bounds for normalization
    # Check max distance from circle center to each path edge (asymmetric check)
    if body_path_info and outer_circle:
        bx0, by0, bx1, by1 = body_path_info['bounds']
        max_edge_dist = max(abs(bx0 - center_x), abs(bx1 - center_x),
                            abs(by0 - center_y), abs(by1 - center_y))
        if max_edge_dist > outer_r * 1.1:
            path_cx = (bx0 + bx1) / 2
            path_cy = (by0 + by1) / 2
            offset = math.sqrt((path_cx - center_x)**2 + (path_cy - center_y)**2)
            if offset > outer_r * 0.15:
                center_x = path_cx
                center_y = path_cy
            outer_r = max(bx1 - bx0, by1 - by0) / 2
            print(f"  Using path bounds for normalization (r={outer_r:.1f})",
                  file=sys.stderr)

    # Inner radius ratio
    inner_ratio = 0.75
    if inner_circle and outer_circle:
        inner_ratio = inner_circle[1]['r'] / outer_r
        inner_ratio = max(0.3, min(0.95, inner_ratio))

    # Identify indicator dots: small circles near the edge, not the outer/inner circles
    indicator_circles = []
    if outer_circle:
        for c in circles:
            if c is outer_circle or c is inner_circle:
                continue
            r = c[1]['r']
            if r < outer_circle[1]['r'] * 0.15:
                indicator_circles.append(c)

    # Normalize all path segments
    for pi in path_infos:
        norm_segments = normalize_segments(pi['abs_segments'], center_x, center_y,
                                           outer_r)
        pi['svg'] = segments_to_string(norm_segments)

    # Build layers
    layers = []

    if use_circle_as_body:
        # Circle-as-body: convert the outer circle (or a visible circle) to a path
        # Use the largest circle as body; for light SVGs, prefer white/inner circle if visible
        body_circle = outer_circle
        if inner_circle and is_light_fill(inner_circle[1]['fill']):
            body_circle = inner_circle
        elif is_dark_fill(outer_circle[1]['fill']) and inner_circle:
            body_circle = inner_circle

        segs = circle_to_path_segments(body_circle[1]['cx'], body_circle[1]['cy'],
                                        body_circle[1]['r'])
        norm = normalize_segments(segs, center_x, center_y, outer_r)
        layers.append({'svg': segments_to_string(norm), 'role': ROLE_BODY})
        print(f"  Circle-as-body (r={body_circle[1]['r']:.1f})", file=sys.stderr)

        # All paths become detail
        for pi in sorted(path_infos, key=lambda p: p['complexity'], reverse=True):
            if pi['complexity'] < 3:
                continue
            layers.append({'svg': pi['svg'], 'role': ROLE_DETAIL})
    elif path_infos:
        # Normal case: paths contain the body
        if len(path_infos) == 1:
            layers.append({'svg': path_infos[0]['svg'], 'role': ROLE_BODY})
        else:
            layers.append({'svg': body_path_info['svg'], 'role': ROLE_BODY})
            for pi in sorted(path_infos, key=lambda p: p['complexity'], reverse=True):
                if pi is body_path_info:
                    continue
                if pi['complexity'] < 3:
                    continue
                layers.append({'svg': pi['svg'], 'role': ROLE_DETAIL})

    # Add indicator circles as detail layers
    for c in indicator_circles:
        segs = circle_to_path_segments(c[1]['cx'], c[1]['cy'], c[1]['r'])
        norm = normalize_segments(segs, center_x, center_y, outer_r)
        layers.append({'svg': segments_to_string(norm), 'role': ROLE_DETAIL})

    if not layers:
        return None

    # Validate body path bounds
    body_segs = parse_path_segments(layers[0]['svg'])
    bx0, by0, bx1, by1 = path_bounds(body_segs)
    max_extent = max(abs(bx0), abs(by0), abs(bx1), abs(by1))
    if max_extent > 1.5:
        print(f"  Warning: normalized body path extent {max_extent:.2f} > 1.5",
              file=sys.stderr)

    # Derive name
    basename = os.path.splitext(os.path.basename(filepath))[0]
    name = re.sub(r'-(dark|light)$', '', basename)
    name = re.sub(r'-unmarked$', '', name)
    cpp_name = re.sub(r'[^a-zA-Z0-9]', '',
                      name.title().replace('-', ' ').replace('_', ' '))
    if cpp_name and cpp_name[0].isdigit():
        cpp_name = '_' + cpp_name

    return {
        'name': cpp_name,
        'display_name': name,
        'layers': layers,
        'inner_radius_ratio': inner_ratio,
    }


def main():
    if len(sys.argv) < 3:
        print(f"Usage: {sys.argv[0]} <svg_dir> <output_file>", file=sys.stderr)
        sys.exit(1)

    svg_dir = sys.argv[1]
    output_file = sys.argv[2]

    if not os.path.isdir(svg_dir):
        print(f"Error: {svg_dir} is not a directory", file=sys.stderr)
        sys.exit(1)

    svg_files = sorted(f for f in os.listdir(svg_dir) if f.endswith('-light.svg'))
    if not svg_files:
        svg_files = sorted(f for f in os.listdir(svg_dir) if f.endswith('.svg'))

    print(f"Found {len(svg_files)} SVG files to process")

    morphologies = {}
    for filename in svg_files:
        filepath = os.path.join(svg_dir, filename)
        print(f"Processing: {filename}...")

        result = process_svg(filepath)
        if result is None:
            print(f"  Skipped (could not extract morphology)")
            continue

        name = result['name']
        if name in morphologies:
            print(f"  Duplicate name '{name}', skipping")
            continue

        morphologies[name] = result
        n_layers = len(result['layers'])
        n_detail = sum(1 for l in result['layers'] if l['role'] == ROLE_DETAIL)
        detail_str = f", {n_detail} detail" if n_detail else ""
        print(f"  -> {name} ({n_layers} layers{detail_str}, "
              f"inner ratio: {result['inner_radius_ratio']:.3f})")

    print(f"\nExtracted {len(morphologies)} unique morphologies")

    sorted_morphs = sorted(morphologies.values(), key=lambda m: m['name'])

    # Count stats
    multi_layer = sum(1 for m in sorted_morphs if len(m['layers']) > 1)
    print(f"Multi-layer morphologies: {multi_layer}")

    # Generate data output
    # Format: {"Name", numLayers, "body_path", "detail1_path", ..., innerRadiusRatio}
    # We use a max of 4 layers per morphology
    MAX_LAYERS = 4

    lines = []
    lines.append("// Auto-generated by scripts/generate_knob_morphologies.py")
    lines.append("// Do not edit manually.")
    lines.append("")
    lines.append("// clang-format off")
    lines.append("")

    for m in sorted_morphs:
        name = m['name']
        layers = m['layers'][:MAX_LAYERS]
        n = len(layers)
        ratio = m['inner_radius_ratio']

        # Emit: {"Name", numLayers, {{"path", role}, ...}, ratio}
        layer_strs = []
        for layer in layers:
            path_str = layer['svg'].replace('"', '\\"')
            layer_strs.append(f'{{"{path_str}", {layer["role"]}}}')
        # Pad to MAX_LAYERS
        while len(layer_strs) < MAX_LAYERS:
            layer_strs.append('{"", -1}')

        layers_block = ', '.join(layer_strs)
        lines.append(f'{{"{name}", {n}, {{{layers_block}}}, {ratio:.4f}f}},')

    lines.append("")
    lines.append("// clang-format on")

    # Generate enum
    enum_lines = []
    for m in sorted_morphs:
        enum_lines.append(f"{m['name']},")
    enum_lines.append("Count")

    os.makedirs(os.path.dirname(os.path.abspath(output_file)), exist_ok=True)
    with open(output_file, 'w') as f:
        f.write('\n'.join(lines))
        f.write('\n')

    enum_file = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'include', 'mgfx', 'mgfx_knob_morphology_enum.inc')
    with open(enum_file, 'w') as f:
        f.write("// Auto-generated by scripts/generate_knob_morphologies.py\n")
        f.write("// Do not edit manually.\n")
        f.write("// clang-format off\n")
        for line in enum_lines:
            f.write(line + "\n")
        f.write("// clang-format on\n")

    print(f"Written: {output_file}")
    print(f"Written: {enum_file}")
    print(f"Total presets: {len(sorted_morphs)}")


if __name__ == '__main__':
    main()
