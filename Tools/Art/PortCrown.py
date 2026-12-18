"""Model Tideway Gym's Port Crown and bake Content/Runtime/Trophy.bin.

Run Blender in background with this file as its Python script. Set OMR_TROPHY
to override the destination. Dimensions below are millimetres. The game and
Blender both use Z up, metres and counterclockwise front faces. RoundSet.cpp
handles conversion to the Unreal coordinate system.
"""
import math
import os
import struct
from math import cos, sin, pi, tau
from pathlib import Path

import bpy
from mathutils import Matrix, Vector


# The gym entrance camera sees the trophy from the south-west. Work about
# local -Y so the dies for the engraving lie in an ordinary XZ plane.
TURN = Matrix.Rotation(math.radians(-25), 3, 'Z')
FRONT = Matrix.Rotation(pi / 2, 3, 'X')
METAL, BRASS, FABRIC, WOOD = 6, 7, 9, 12
finishes, materials, parts = [], [], []


def finish(name, rgb, surface, polish):
    """Display RGB for OMT1, scene-linear colour for the Blender material."""
    color = tuple(bytes.fromhex(rgb))
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*(pow(c / 255, 2.2) for c in color), 1)
    mat.roughness = .86 - .75 * polish
    mat.metallic = .9 if surface == BRASS else .22 + .7 * polish if surface == METAL else 0
    materials.append(mat)
    finishes.append((polish, 0., *color, surface))
    return len(finishes) - 1


gold = finish('Old gold', 'e4b058', BRASS, .78)
edge = finish('Burnished edge', 'ffe19a', BRASS, .91)
shade = finish('Ochre patina', 'aa682d', BRASS, .61)
recess = finish('Undercut', '714324', BRASS, .46)
bowl = finish('Raised flutes', 'f0c469', BRASS, .85)
well = finish('Brushed interior', 'ca9047', BRASS, .58)
plate = finish('Brushed plaque', 'edc877', METAL, .52)
black = finish('Sumi inlay', '15161c', 0, .36)
wood = finish('Rosewood', '4a201b', WOOD, .52)
dark = finish('Dark lacquer', '231918', WOOD, .76)
lip = finish('Worn lacquer', '673324', WOOD, .65)
indigo = finish('Midnight enamel', '122a32', 0, .72)
sun = finish('Vermilion', 'c63c21', 0, .67)
silk = finish('Madder silk', 'bc2532', FABRIC, .34)
fold = finish('Pleat', '831828', FABRIC, .22)
ivory = finish('Unbleached silk', 'f5e4c4', FABRIC, .25)
braid = finish('Metallic thread', 'e3ad4b', FABRIC, .56)


class Part:
    def __init__(self, name):
        self.name = name
        self.verts, self.faces, self.paint = [], [], []

    def row(self, points):
        start = len(self.verts)
        self.verts.extend(TURN @ (Vector(p) * .001) for p in points)
        return list(range(start, len(self.verts)))

    def face(self, ids, paint):
        self.faces.append(ids)
        self.paint.append(paint)

    def bridge(self, a, b, paint):
        for i in range(len(a)):
            j = (i + 1) % len(a)
            self.face((a[i], a[j], b[j], b[i]), paint)

    def solid(self, sections):
        last = None
        for ring, paint in sections:
            now = self.row(ring)
            if last is None:
                self.face(now[::-1], paint)
            else:
                self.bridge(last, now, paint)
            last = now
        self.face(last, paint)

    def turned(self, profile, sides, centre=(0, 0, 0), axis=None, flutes=0):
        """Follow the profile over the rolled lip and back into the bowl."""
        def point(i, r, z, depth):
            angle = tau * i / sides
            r -= depth * (.5 + .5 * cos(angle * flutes)) ** 1.4
            p = Vector((r * sin(angle), -r * cos(angle), z))
            return Vector(centre) + (axis @ p if axis is not None else p)
        rows = []
        for r, z, paint, *depth in profile:
            rows.append(([point(i, r, z, depth[0] if depth else 0)
                          for i in range(sides)], paint))
        self.solid(rows)

    def case(self, profile, centre=(0, 0, 0), axis=None):
        """Clipped-corner stock used for the plinth, the trim and the nameplate."""
        rows = []
        for w, d, cut, z, paint in profile:
            x, y = w / 2, d / 2
            ring = [(-x + cut, -y), (x - cut, -y), (x, cut - y), (x, y - cut),
                    (x - cut, y), (cut - x, y), (-x, y - cut), (-x, cut - y)]
            points = [Vector((u, v, z)) for u, v in ring]
            rows.append(([Vector(centre) + (axis @ p if axis is not None else p)
                          for p in points], paint))
        self.solid(rows)

    def build(self, smooth=False):
        mesh = bpy.data.meshes.new(self.name)
        mesh.from_pydata(self.verts, [], self.faces)
        if mesh.validate():
            raise ValueError('Invalid mesh in ' + self.name)
        for mat in materials:
            mesh.materials.append(mat)
        for face, paint in zip(mesh.polygons, self.paint, strict=True):
            face.material_index = paint
            face.use_smooth = smooth
        if smooth:
            mesh.set_sharp_from_angle(angle=math.radians(46))
        mesh.update()
        obj = bpy.data.objects.new(self.name, mesh)
        collection.objects.link(obj)
        parts.append(mesh)


def pedestal():
    p = Part('Tapered rosewood stand')
    p.case([
        (575, 412, 48, 0, black), (575, 412, 48, 14, dark),
        (617, 450, 56, 21, wood), (628, 461, 60, 29, lip),
        (628, 461, 60, 61, dark), (620, 453, 57, 68, lip),
        (598, 431, 56, 73, wood), (592, 425, 56, 76, gold),
        (592, 425, 56, 82, shade), (589, 422, 55, 85, edge),
        (575, 408, 52, 85, dark), (550, 390, 45, 119, wood),
        (537, 377, 44, 125, lip), (495, 335, 37, 125, dark),
        (495, 335, 37, 143, shade), (480, 320, 35, 147, gold),
        (462, 302, 33, 147, dark), (442, 282, 33, 685, wood),
        (465, 305, 36, 685, dark), (471, 311, 38, 690, gold),
        (471, 311, 38, 699, shade), (520, 360, 42, 721, wood),
        (532, 372, 47, 728, lip), (532, 372, 47, 738, dark),
        (553, 393, 48, 738, shade), (559, 399, 50, 742, gold),
        (559, 399, 50, 747, edge), (584, 424, 54, 747, dark),
        (592, 432, 56, 753, wood), (592, 432, 56, 788, dark),
        (582, 422, 53, 795, lip), (550, 390, 49, 800, dark)])
    # Deep, nearly black raised panels leave a narrow reveal in the red wood.
    for side in (1, -1):
        p.case([(364, 487, 21, 0, dark), (355, 478, 20, 6, lip),
                (346, 469, 17, 8, dark)], (0, -side * 146, 415),
               Matrix.Rotation(pi * (side < 0), 3, 'Z') @ FRONT @ Matrix.Rotation(-.0186, 3, 'X'))
        p.case([(199, 487, 18, 0, dark), (191, 479, 18, 6, lip),
                (182, 470, 15, 8, dark)], (side * 226, 0, 415),
               Matrix.Rotation(side * pi / 2, 3, 'Z') @ FRONT @ Matrix.Rotation(-.0186, 3, 'X'))
    p.build()

    p = Part('Four brass ferrules and reeded stiles')
    for a in (-1, 1):
        for b in (-1, 1):
            p.turned([(27, 124, dark), (27, 140, shade), (24, 145, edge),
                      (22, 151, dark), (22, 166, gold), (19, 172, edge),
                      (15, 177, lip), (15, 653, dark), (20, 658, gold),
                      (21, 665, edge), (21, 676, shade), (25, 682, edge),
                      (25, 700, shade)], 12, (210 * a, 131 * b, 0))
    p.build(True)


def cup():
    p = Part('Turned foot and knopped stem')
    p.turned([
        (158, 799, dark), (166, 804, lip), (166, 823, dark),
        (161, 828, lip), (149, 828, shade), (149, 835, gold),
        (146, 838, edge), (139, 838, recess), (138, 852, dark),
        (131, 860, wood), (124, 863, dark), (121, 867, gold),
        (121, 873, edge), (114, 875, shade), (112, 882, gold),
        (94, 892, bowl), (70, 900, gold), (59, 912, gold),
        (52, 928, edge), (49, 937, shade), (54, 940, edge),
        (54, 945, gold), (40, 949, recess), (40, 962, indigo),
        (48, 965, edge), (55, 977, gold), (58, 988, bowl),
        (58, 994, edge), (53, 1009, gold), (44, 1017, shade),
        (35, 1022, gold), (34, 1032, recess), (37, 1035, edge),
        (35, 1052, gold), (39, 1074, bowl), (52, 1096, gold),
        (81, 1115, gold), (84, 1121, edge), (83, 1128, shade),
        (75, 1132, recess)], 36)
    p.build(True)

    p = Part('Repousse cup with sixteen flutes and a hollow rolled rim')
    p.turned([
        (61, 1127, shade), (93, 1133, gold, 2), (126, 1148, bowl, 6),
        (157, 1176, gold, 10), (183, 1217, bowl, 12),
        (205, 1269, bowl, 13), (220, 1321, bowl, 12),
        (226, 1366, bowl, 7), (226, 1380, gold, 3),
        (225, 1386, shade), (231, 1390, edge), (233, 1398, gold),
        (230, 1403, edge), (226, 1404, recess), (226, 1410, shade),
        (226, 1415, edge), (229, 1506, gold), (230, 1510, edge),
        (231, 1515, shade), (236, 1517, edge), (237, 1524, gold),
        (234, 1528, recess), (237, 1543, gold), (244, 1561, bowl),
        (259, 1585, gold), (267, 1589, shade), (273, 1593, edge),
        (274, 1599, gold), (270, 1604, bowl), (262, 1606, edge),
        (255, 1602, edge), (253, 1595, shade), (240, 1569, gold),
        (227, 1543, well), (219, 1507, well), (216, 1401, well),
        # Keep at least 6 mm of metal behind the deepest flutes.
        (201, 1322, well), (181, 1261, well), (158, 1208, well),
        (131, 1170, shade), (92, 1151, shade), (53, 1146, recess)
    ], 96, flutes=16)
    p.build(True)


def handles():
    p = Part('Paired cast scrolls')
    for side in (-1, 1):
        # A section flattened across the handle catches a broad highlight.
        # Width varies along the scroll, from the lower shoe to the thumb rest.
        def sweep(path, facets=12, round_over=(), *, side=side):
            # Only subdivide the silhouette of the thumb rest.
            knots = [Vector(p) for p in path]
            path = []
            for i, v in enumerate(knots):
                path.append(v)
                if i in round_over:
                    path.append((9 * (v + knots[i + 1]) - knots[i - 1] - knots[i + 2]) / 16)
            sections = []
            for i, (x, z, w) in enumerate(path):
                before = path[max(0, i - 1)]
                after = path[min(i + 1, len(path) - 1)]
                t = Vector(((after[0] - before[0]) * side, 0, after[1] - before[1])).normalized()
                right = Vector((t.z, 0, -t.x))
                mid = Vector((side * x, 0, z))
                ring = []
                for j in range(facets):
                    angle = tau * j / facets
                    ring.append(mid + right * (w * cos(angle)) + Vector((0, w * 1.42 * sin(angle), 0)))
                sections.append((ring, gold))
            p.solid(sections)

        sweep([(175, 1231, 23), (202, 1247, 23), (218, 1264, 17),
               (238, 1276, 13), (267, 1284, 12), (301, 1294, 12),
               (329, 1313, 13), (351, 1338, 14), (369, 1377, 14),
               (382, 1420, 13), (391, 1463, 12), (400, 1510, 12),
               (408, 1552, 14), (411, 1582, 15), (406, 1607, 16),
               (396, 1627, 17), (378, 1643, 18), (357, 1651, 19),
               (333, 1652, 19), (310, 1646, 17), (291, 1632, 16),
               (282, 1613, 14), (281, 1593, 13), (290, 1575, 12),
               (304, 1563, 11), (322, 1561, 9), (337, 1568, 9),
               (344, 1580, 10), (341, 1591, 11), (331, 1599, 10),
               (325, 1600, 8), (321, 1600, 4)], round_over=range(13, 23))
        sweep([(216, 1484, 24), (237, 1484, 23), (255, 1491, 15),
               (271, 1506, 12), (285, 1535, 10), (302, 1566, 9)])
        sweep([(341, 1328, 9), (330, 1357, 8), (307, 1375, 7),
               (285, 1379, 7), (268, 1372, 7), (259, 1359, 6),
               (261, 1345, 6), (271, 1338, 6), (283, 1341, 8), (288, 1346, 5)], 8)
        axis = Matrix.Rotation(side * pi / 2, 3, 'Y')
        for x, z, r in ((224, 1484, 37), (192, 1243, 31)):
            p.turned([(r, -13, recess), (r, 4, gold), (r - 3, 7, edge),
                      (r - 8, 8, shade)], 20, (x * side, 0, z), axis)
    p.build(True)


def stroke(part, centre, axis, path, width, paint, cap_height=None):
    """An inlaid strip on a die face with mitred joins and optional loop."""
    closed = path[-1] == path[0]
    pts = [Vector(p) for p in (path[:-1] if closed else path)]
    edges = [(b - a).normalized() for a, b in zip(pts, pts[1:] + pts[:1], strict=True)]
    rows = []
    for i, pos in enumerate(pts):
        a = edges[i - 1] if closed or i else edges[0]
        b = edges[i] if closed or i < len(pts) - 1 else edges[i - 1]
        mid = (a + b).normalized()
        side = Vector((-mid.y, mid.x)) * (.5 * width / max(.38, mid.dot(a)))
        pair = (pos - side, pos + side)
        if cap_height is not None:
            for pt in pair:
                pt.y = max(-width / 2, min(cap_height + width / 2, pt.y))
        rows.append(part.row(Vector(centre) + axis @ p.to_3d() for p in pair))
    if closed:
        rows.append(rows[0])
    for a, b in zip(rows, rows[1:], strict=False):
        part.face((a[0], b[0], b[1], a[1]), paint)


def medal():
    p = Part('Bay Arena seven-ray badge')
    centre = (0, -225, 1448)
    p.turned([(68, -18, recess), (79, -3, shade), (80, 4, gold),
              (78, 9, edge), (74, 10, gold), (71, 8, recess),
              (68, 9, edge), (66, 8, shade), (65, 6, indigo)], 44, centre, FRONT)
    p.turned([(24, 5, recess), (24, 8, edge), (22, 9, sun),
              (19, 10, sun)], 28, (0, -225, 1447), FRONT)
    p.build(True)

    p = Part('Port Crown sunrise and harbour ripples')
    def bar(x, z, length, angle, height):
        basis = FRONT @ Matrix.Rotation(angle, 3, 'Z')
        corners = [(-length, -2.5), (length, -2.5), (length, 2.5), (-length, 2.5)]
        p.solid([([Vector((x, -225, 1447 + z)) + basis @ Vector((u, v, d))
                   for u, v in corners], paint) for d, paint in [(5, shade), (height, edge)]])

    for i in range(-3, 4):
        # Match the seven rays and spacing of the Port Crown sign in Harbor.cpp.
        a = i * .379
        bar(43 * sin(a), 43 * cos(a), 13, pi / 2 - a, 8)
    for length, z in ((55, -3), (44, -14), (32, -26), (17, -38)):
        bar(0, z, length, 0, 11 if z >= -26 else 8)
    p.build()


# Original single-line dies in a ten-unit cap height, no font dependency.
DIES = {
    'P': [[(0, 0), (0, 10), (4.6, 10), (6, 8.6), (6, 6.1), (4.5, 4.8), (0, 4.8)]],
    'O': [[(1.5, 0), (4.5, 0), (6, 1.5), (6, 8.5), (4.5, 10), (1.5, 10),
           (0, 8.5), (0, 1.5), (1.5, 0)]],
    'T': [[(0, 10), (6, 10)], [(3, 10), (3, 0)]],
    'C': [[(6, 7.5), (6, 8.5), (4.5, 10), (1.5, 10), (0, 8.5),
           (0, 1.5), (1.5, 0), (4.5, 0), (6, 1.5), (6, 2.5)]],
    'W': [[(0, 10), (1.5, 0), (4, 6.5), (6.5, 0), (8, 10)]],
    'N': [[(0, 0), (0, 10), (6, 0), (6, 10)]],
    'D': [[(0, 0), (4, 0), (6, 2), (6, 8), (4, 10), (0, 10), (0, 0)]],
    'A': [[(0, 0), (3, 10), (6, 0)], [(.9, 3), (5.1, 3)]],
    'I': [[(0, 0), (0, 10)]],
    'G': [[(6, 7.5), (6, 8.5), (4.5, 10), (1.5, 10), (0, 8.5),
           (0, 1.5), (1.5, 0), (4.5, 0), (6, 1.5), (6, 4.5), (3, 4.5)]],
    'M': [[(0, 0), (0, 10), (4, 3), (8, 10), (8, 0)]],
    '2': [[(0, 7.5), (0, 8.5), (1.5, 10), (4.5, 10), (6, 8.5),
           (6, 6.5), (0, 1.7), (0, 0), (6.5, 0)]],
    '1': [[(0, 8), (2.5, 10), (2.5, 0)], [(0, 0), (5, 0)]],
}
DIES['0'] = DIES['O']
DIES['R'] = DIES['P'] + [[(2.5, 4.8), (6, 0)]]


def nameplate():
    p = Part('Championship nameplate')
    anchor = Vector((0, -155, 386))
    face = FRONT @ Matrix.Rotation(-.0186, 3, 'X')
    def at(x, z, depth):
        return anchor + face @ Vector((x, z, depth))

    p.case([(338, 219, 14, -3, dark), (338, 219, 14, 3, recess),
            (332, 213, 12, 6, edge), (325, 206, 11, 6, shade),
            (319, 200, 9, 7, plate)], anchor, face)

    def stamp(text, z, h, width, weight):
        spans = [max((pt[0] for line in DIES.get(c, []) for pt in line), default=1.6)
                 for c in text]
        scale = width / (sum(spans) + 3.4 * (len(text) - 1))
        x = -width * .5
        for c, span in zip(text, spans, strict=True):
            for line in DIES.get(c, []):
                path = [(u * scale, v * .1 * h) for u, v in line]
                stroke(p, at(x, z, 7.6), face, path, weight, black, h)
            x += scale * (span + 3.4)

    stamp('PORT CROWN', 39, 29, 238, 4.9)
    stamp('DAIGO MORI', -22, 38, 267, 6)
    # The four dated Tideway pennants in SirajWorld.cpp include 2012.
    stamp('2012', -72, 23, 80, 4.2)
    for side in (-1, 1):
        stroke(p, at(0, 0, 7.6), face, [(55 * side, -61), (117 * side, -61)], 2.1, shade)
        for upper in (-1, 1):
            x, z = side * 140, upper * 80
            p.turned([(6, 7, shade), (5, 9, edge), (4, 10, gold)], 10, at(x, z, 0), face)
            stroke(p, at(x, z, 10.3), face, [(-3, -1), (3, 1)], 1.2, recess)
    p.build()

    # A pair of little brass mitts hung by the laces, knuckles down.
    p = Part('Hanging boxing gloves')
    for side in (-1, 1):
        matrix = face @ Matrix.Rotation(side * .29, 3, 'Z')
        mid = at(side * 36, 163 - side * 4, .3)
        def offset(x, z, depth, *, mid=mid, matrix=matrix, side=side):
            return mid + matrix @ Vector((x * side, z, depth))
        p.case([(53, 56, 13, -1, shade), (57, 58, 15, 5, gold),
                (52, 55, 14, 9, edge), (37, 44, 9, 13, gold)], mid, matrix)
        p.case([(37, 22, 3, -1, recess), (38, 22, 3, 6, gold),
                (34, 19, 3, 8, shade)], offset(0, 35, 0), matrix)
        p.case([(16, 32, 7, -1, shade), (21, 30, 8, 5, edge),
                (14, 25, 6, 8, gold)], offset(-22, 7, 5), matrix)
        stroke(p, offset(0, 36, 8.3), matrix, [(-15, 0), (15, 0)], 3.3, edge)
        stroke(p, offset(0, 0, 13.25), matrix, [(-11, -8), (0, -6), (11, -8)], 1.9, shade)
        stroke(p, at(0, 0, .7), face, [(25 * side, 201 - side * 4),
               (17 * side, 219), (0, 237)], 3, gold)
    p.turned([(5, 0, shade), (6, 2, gold), (5, 5, edge)], 10, at(0, 237, 0), face)
    p.build()


def ribbons():
    p = Part('Paired silk streamers')
    for side in (-1, 1):
        # These strips share the game's two-sided fabric shader. Fine gold
        # selvedges and a folded centre are part of the mesh, not a texture.
        for rear in (False, True):
            length = (324 if rear else 420) + side * (24 if rear else -18)
            width = 39 if rear else 53
            columns = [-.5, -.424, -.34, -.10, .12, .34, .425, .5]
            body = ivory if rear else silk
            palette = [body, braid, body, ivory if not rear else silk, body, braid, body]
            rows = []
            for j in range(15):
                t = j / 14
                x = side * (390 + (-101 if rear else 9) * t + 14 * sin(6 * t) * t)
                y = (-6 if rear else -36) - 12 * t + 18 * sin(8 * t + side) * t
                roll = side * (.3 + .49 * sin(6 * t + side * 1.25)) + (.5 if rear else 0)
                w = width * (.58 + .42 * min(1, t * 7))
                ring = []
                for u in columns:
                    z = 1462 - length * t + (1 - 2 * abs(u)) * 20 * t ** 8
                    pleat = 3.4 * sin(8 * u + t * 5) * (1 - t * .52)
                    ring.append((x + w * u * cos(roll), y + w * u * sin(roll) + pleat, z))
                rows.append(p.row(ring))
            for a, b in zip(rows, rows[1:], strict=False):
                for i, paint in enumerate(palette):
                    p.face((a[i], b[i], b[i + 1], a[i + 1]), paint)

        axis = Matrix.Rotation(side * .17, 3, 'Y')
        p.turned([(16, -26, fold), (22, -23, silk), (24, -20, ivory), (23, -11, silk),
                  (21, -3, fold), (25, 4, silk), (24, 17, silk),
                  (22, 20, ivory), (16, 22, silk)], 12, (391 * side, 0, 1463), axis)
        p.turned([(12, -19, fold), (19, -9, silk), (18, 9, silk),
                  (12, 18, fold)], 10, (391 * side, -25, 1462), axis)
    p.build(True)


def export(destination):
    vertex = struct.Struct('<8f4B')
    data = bytearray()
    for mesh in parts:
        mesh.calc_loop_triangles()
        normals = mesh.corner_normals
        for tri in mesh.loop_triangles:
            if tri.area < 1e-11:
                raise ValueError('Degenerate triangle in ' + mesh.name)
            for i in tri.loops:
                pos = mesh.vertices[mesh.loops[i].vertex_index].co
                normal = normals[i].vector
                if not (abs(pos.x) <= .43 and abs(pos.y) <= .37 and 0 <= pos.z <= 1.75):
                    raise ValueError(f'{mesh.name} outside gym collider at {pos!r}')
                if not (.999 < normal.length < 1.001 and normal.dot(tri.normal) > 0):
                    raise ValueError(f'Check winding on {mesh.name} triangle {tri.index}')
                data.extend(vertex.pack(*pos, *normal, *finishes[tri.material_index]))
        print(mesh.name, len(mesh.loop_triangles))
    n = len(data) // vertex.size
    if n > 60000:
        raise ValueError(f'Exceeded 20k triangles with {n // 3}')
    destination.write_bytes(struct.pack('<4sI', b'OMT1', n) + data)
    print(f'Saved {n // 3} triangles to {destination}')


if __name__ == '__main__':
    collection = bpy.data.collections.new('Port Crown 2012')
    bpy.context.scene.collection.children.link(collection)
    pedestal()
    cup()
    handles()
    ribbons()
    medal()
    nameplate()
    runtime = Path(__file__).resolve().parents[2] / 'Content' / 'Runtime' / 'Trophy.bin'
    export(Path(os.environ.get('OMR_TROPHY', runtime)))
