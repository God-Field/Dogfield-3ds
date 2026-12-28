#!/usr/bin/env python3
"""The moving banner of the HOME Menu: cards that orbit the logo at 45 degrees.

A wrong banner freezes the HOME Menu as soon as somebody selects the game, also when an emulator shows it. check() refuses
what is known to do that. The rules come from people who tried banners on consoles:

- The model and its skeletal animation are called COMMON, in a CGFX file of at most 512 KB.
- Pictures start at a multiple of 128 bytes, like in the banners of bannertool. (Those at 32, 48 and 112 froze.)
- At most 3 bones move, and each of them has a mesh. No skinning.
- Every mesh names its bone, and every name can be found by the search trees.
- No see-through surfaces: holes are cut by an alpha test. Nothing shrinks to zero. Normals stay, also without light.
- The HOME Menu turns the whole banner clockwise (seen from above) once in 10 seconds, starting with the animation. The logo
  always faces the viewer. The ring leans to another side all the time, so that it seems to lean to the same side.
- Only what is between the bars of the HOME Menu can be seen.

See https://github.com/skyfloogle/pycgfx/issues/2, whose library is in third_party/cgfx, and the notes about banners in
https://github.com/ankushKun/3dsDL and https://github.com/GabeSud0/pokeplatinum-3ds.
"""
import math
import struct
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "third_party"))

from cgfx import swizzler
from cgfx.animation import AnimationGroupMember, AnimationGroupMemberType, GraphicsAnimationGroup
from cgfx.canm import CANM, CANMBoneTransform, FloatAnimationCurve, FloatSegment, InterpolationType, QuantizationType, RepeatMethod, StepLinear64Key
from cgfx.cenv import CENV, CENVLight, CENVLightSet
from cgfx.cflt import CFLT
from cgfx.cgfx import CGFX
from cgfx.cmdl import CMDLWithSkeleton
from cgfx.luts import LUTS, LutTable
from cgfx.mtob import MTOB, BlendFunction, FragmentLightingFlags, LightingLookupTable, MTOBFlag, TexInfo
from cgfx.primitives import DataType, IndexStream, Primitive, PrimitiveSet, VertexAttributeUsage, VertexStream
from cgfx.shared import StringTable, Vector3
from cgfx.sobj import BillboardMode, Bone, BoneFlag, SOBJMesh, SOBJShape, SOBJSkeleton
from cgfx.txob import ReferenceTexture, TextureFormat

IMAGES = ROOT / "vendor" / "Dogfield" / "public" / "images"
CARDS = ["weapons/holy-sword", "armor/angel-shield", "weapons/leaf-shuriken", "armor/pluto-ring",
         "weapons/fire-dragon-s-horn", "armor/god-shield", "sundries/smile-flower", "weapons/rain-deity-s-saber"]
FPS = 60
LOOP = 10 * FPS # a turn of the HOME Menu
STEP = 15 # frames between two keys of a swinging movement
MAX_SIZE, MAX_MOVING, MAX_TRIANGLES, ALIGNMENT = 0x80000, 3, 2000, 128

# The camera of the HOME Menu is at (0, 1, 44.786) and sees 30 degrees from top to bottom: 24 units at the logo, of which
# its bars cover the upper 4 and the lower 3.
RING_RADIUS, RING_HEIGHT, RING_TILT = 8.6, 0.6, math.radians(45)
CARD_SIZE, CARD_RADIUS = 3.8, 0.6
LOGO_WIDTH, LOGO_HEIGHT = 21.0, 0.6


class Part:
    """A bone with its pictures and its movement, which is a list of values from the first to the last frame."""

    def __init__(self, name, parent=None, position=(0, 0, 0), faces=(), material=None, moves=None, is_facing=False):
        self.name, self.parent, self.position, self.is_facing = name, parent, position, is_facing
        self.faces, self.material, self.moves = faces, material, moves or {}


def swing(center, amount, times, phase=0.0):
    return [center + amount * math.sin(2 * math.pi * (times * frame / LOOP + phase)) for frame in range(0, LOOP + 1, STEP)]


def orbit(steps):
    """The rotations (first x, then y, then z) of the ring. With the turn of the HOME Menu, the ring leans to the same side all
    the time, and the cards in front of the logo go from left to right."""
    c, s = math.cos(RING_TILT), math.sin(RING_TILT)
    axes = [], [], []
    for i in range(steps + 1):
        x, z = math.sin(2 * math.pi * i / steps), math.cos(2 * math.pi * i / steps)
        angles = math.atan2(s * x, z * z - c * x * x), math.asin((1 + c) * x * z), math.atan2(s * z, c * z * z - x * x)
        for values, angle in zip(axes, angles): # the short way from the one before
            values.append(angle + 2 * math.pi * round((values[-1] - angle) / (2 * math.pi)) if values else angle)
    return dict(zip(("rot_x", "rot_y", "rot_z"), axes))


def face(width, height, uv, is_back=False, radius=0.0, steps=5):
    """The outline of a picture, counterclockwise from where it is seen. Backs show the same picture, readable from behind."""
    left, top, right, bottom = uv # counted from the upper left corner
    points = []
    for x, y, start in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
        for i in range(steps + 1 if radius else 1):
            angle = math.radians(start + 90 * i / steps)
            points.append((x * (width / 2 - radius) + radius * math.cos(angle), y * (height / 2 - radius) + radius * math.sin(angle)))
    return [((-x if is_back else x, y, 0), (0, 0, -1 if is_back else 1),
             (left + (x / width + 0.5) * (right - left), bottom + (y / height + 0.5) * (top - bottom))) for x, y in points]


def roll(outline, angle):
    return [((x * math.cos(angle) - y * math.sin(angle), x * math.sin(angle) + y * math.cos(angle), z), normal, uv)
            for (x, y, z), normal, uv in outline]


def on_ring(outline, angle):
    def turn(x, z):
        return x * math.cos(angle) + z * math.sin(angle), z * math.cos(angle) - x * math.sin(angle)

    out = []
    for (x, y, z), (normal_x, normal_y, normal_z), uv in outline:
        (x, z), (normal_x, normal_z) = turn(x, z + RING_RADIUS), turn(normal_x, normal_z)
        out.append(((x, y, z), (normal_x, normal_y, normal_z), uv))
    return out


def make_parts(logo_box):
    cards, inset = [], 0.5 / 64
    for i in range(len(CARDS)):
        column, row = i % 4, i // 4
        uv = ((column + inset) / 4, (row + inset) / 2, (column + 1 - inset) / 4, (row + 1 - inset) / 2)
        for is_back in (False, True): # upright in front of the logo, and also behind it, where the other side is seen
            card = roll(face(CARD_SIZE, CARD_SIZE, uv, is_back, CARD_RADIUS), RING_TILT if is_back else -RING_TILT)
            cards.append(on_ring(card, 2 * math.pi * i / len(CARDS)))
    left, top, right, bottom = logo_box
    height = LOGO_WIDTH * (bottom - top) / (right - left)
    return [
        Part("Ring", None, (0, RING_HEIGHT, 0), cards, "Cards", orbit(LOOP // 5)),
        Part("Logo", None, (0, LOGO_HEIGHT, 0), [face(LOGO_WIDTH, height, (left / 256, top / 128, right / 256, bottom / 128))], "Logo",
             {"pos_y": swing(LOGO_HEIGHT, 0.35, 2)}, is_facing=True),
    ]


def make_pictures():
    cards = Image.new("RGB", (256, 128))
    for i, name in enumerate(CARDS):
        with Image.open(IMAGES / "items" / f"{name}.webp") as image:
            card = Image.new("RGBA", (64, 64), "white")
            card.alpha_composite(image.convert("RGBA").resize((64, 64), Image.Resampling.LANCZOS))
        cards.paste(card.convert("RGB"), (i % 4 * 64, i // 4 * 64))
    logo = Image.new("RGBA", (256, 128))
    with Image.open(IMAGES / "logo.webp") as image:
        image = image.convert("RGBA")
        image = image.crop(image.getchannel("A").getbbox())
        small = image.resize((252, round(252 * image.height / image.width)), Image.Resampling.LANCZOS)
    left, top = 2, (128 - small.height) // 2
    logo.paste(small, (left, top))
    return cards, logo, (left, top, left + small.width, top + small.height)


def dither(image, bits=4):
    """RGBA4 has 16 steps per colour, which show in soft shades. The 32 bit format does not work in the HOME Menu."""
    pattern = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5]
    step = 255 / (2 ** bits - 1)
    out = image.copy()
    pixels = out.load()
    for y in range(out.height):
        for x in range(out.width):
            r, g, b, a = pixels[x, y]
            offset = (pattern[(y % 4) * 4 + x % 4] + 0.5) / 16
            pixels[x, y] = tuple(round(min(255, int(value / step + offset) * step)) for value in (r, g, b)) + (a,)
    return out


def add_texture(cgfx, name, image, texture_format):
    texture = swizzler.to_txob(image.convert("RGBA").transpose(Image.Transpose.FLIP_TOP_BOTTOM), texture_format)
    texture.name = name
    cgfx.data.textures.add(name, texture)
    return texture


def make_material(name, texture, luts, is_cut_out):
    material = MTOB()
    material.name = name
    blend = material.fragment_operations.blend_operation
    blend.src_color = blend.src_alpha = BlendFunction.One
    blend.dst_color = blend.dst_alpha = BlendFunction.Zero
    material.fragment_shader.alpha_test.enabled = is_cut_out
    # The picture as it is. The light stays configured like in every converted model, but adds nothing.
    combiner = material.fragment_shader.texture_combiners[0]
    combiner.src_rgb = combiner.src_alpha = 0x003
    combiner.combine_rgb = combiner.combine_alpha = 0
    material.flags = MTOBFlag.FragmentLight
    lighting = material.fragment_shader
    lighting.fragment_lighting.flags = FragmentLightingFlags.UseDistribution0
    table = lighting.fragment_lighting_table.distribution_0_sampler = LightingLookupTable()
    table.sampler.binary_path, table.sampler.table_name = luts.name, name
    luts.tables.add(name, LutTable.phong(8))
    mapper = TexInfo(ReferenceTexture(texture))
    mapper.commands[2].head |= 3 # smooth when bigger and smaller, and no repetition
    material.texture_mappers[0] = mapper
    material.used_texture_coordinates_count = 1
    return material


UNSIGNED_SHORT = 0x1403


def add_shape(model, part, bone_id):
    mesh, shape = SOBJMesh(model), SOBJShape()
    mesh.name = shape.name = f"{part.name}_{part.material}"
    mesh.mesh_node_name = part.name
    mesh.mesh_node_visibility_index = 65535
    mesh.material_index = model.materials.get_index(part.material)
    mesh.shape_index = len(model.shapes)
    model.meshes.add(mesh)
    model.shapes.add(shape)
    primitives, primitive, indices = PrimitiveSet(), Primitive(), IndexStream()
    shape.primitive_sets.add(primitives)
    primitives.related_bones.add(bone_id)
    primitives.primitives.add(primitive)
    indices.data_type = UNSIGNED_SHORT
    first, numbers = 0, []
    for outline in part.faces:
        for i in range(1, len(outline) - 1): # a fan from its first corner
            numbers += [first, first + i, first + i + 1]
        first += len(outline)
    indices.face_data = struct.pack(f"<{len(numbers)}H", *numbers)
    primitive.index_streams.add(indices)
    primitive.buffer_objects.add(0)
    corners = [corner for outline in part.faces for corner in outline]
    usages = (VertexAttributeUsage.Position, VertexAttributeUsage.Normal, VertexAttributeUsage.TextureCoordinate0)
    for index, usage in enumerate(usages):
        stream = VertexStream()
        stream.usage = usage
        stream.components_count = len(corners[0][index])
        stream.format_type = DataType.Float
        stream.vertex_stream_data = b"".join(struct.pack(f"<{len(corner[index])}f", *corner[index]) for corner in corners)
        shape.vertex_attributes.add(stream)


def make_curve(values):
    curve, segment = FloatAnimationCurve(), FloatSegment()
    curve.start_frame = segment.start_frame = 0.0
    curve.end_frame = segment.end_frame = float(LOOP)
    segment.interpolation, segment.quantization = InterpolationType.Linear, QuantizationType.StepLinear64
    curve.pre_repeat_method = curve.post_repeat_method = RepeatMethod.Repeat
    segment.keys = [StepLinear64Key(LOOP * i / (len(values) - 1), value) for i, value in enumerate(values)]
    curve.segments.append(segment)
    return curve


def add_bones(model, parts):
    skeleton = model.skeleton = SOBJSkeleton()
    root = skeleton.root_bone = Bone()
    root.name, root.flags = "Scene root", BoneFlag.IsIdentity | BoneFlag.IsNeedRendering
    skeleton.bones.add(root.name, root)
    bones = {None: root}
    for part in parts:
        bone = bones[part.name] = Bone()
        bone.name = part.name
        bone.position = Vector3(*part.position)
        bone.rotation = Vector3(*(part.moves.get(f"rot_{axis}", [0])[0] for axis in "xyz"))
        bone.billboard_mode = BillboardMode.YAxial if part.is_facing else BillboardMode.Off
        bone.flags = (BoneFlag.IsNeedRendering | BoneFlag.IsLocalMatrixCalculate | BoneFlag.IsWorldMatrixCalculate
                      | BoneFlag.IsScaleOne | BoneFlag.IsUniformScale)
        if not any(f"rot_{axis}" in part.moves for axis in "xyz"):
            bone.flags |= BoneFlag.IsRotateZero
        skeleton.bones.add(bone.name, bone)
        bone.joint_id = skeleton.bones.get_index(bone.name)
        parent = bone.parent = bones[part.parent]
        bone.parent_id = parent.joint_id
        if parent.child is None:
            parent.child = bone
        else:
            last = parent.child
            while last.next_sibling:
                last = last.next_sibling
            last.next_sibling, bone.previous_sibling = bone, last
    return bones


def add_animation_groups(model):
    """What animations can change in the model."""

    def group(name, member_type, operations, timing=0):
        found = GraphicsAnimationGroup()
        found.name, found.member_type, found.evalution_timing = name, member_type, timing
        for operation in operations:
            found.blend_operations.add(operation)
        model.animation_group_descriptions.add(name, found)
        return found

    visibility = group("VisibilityAnimation", 3, [0])
    member = AnimationGroupMember()
    member.object_type, member.path = AnimationGroupMemberType.Model, "IsVisible"
    member.value_offset, member.value_size, member.field_type, member.value_index = 212, 1, 6, 1
    visibility.members.add(member.path, member)
    for i in range(len(model.meshes)):
        member = AnimationGroupMember()
        member.object_type, member.path, member.member = AnimationGroupMemberType.Mesh, f"Meshes[{i}].IsVisible", str(i)
        member.value_offset, member.value_size, member.field_type, member.parent_index = 36, 1, 7, i
        visibility.members.add(member.path, member)

    # Nothing here changes a material, but every banner lists what could: kind, path, block, offset, size, unknown, type, value.
    kinds = AnimationGroupMemberType
    colors = ["Emission", "Ambient", "Diffuse", "Specular0", "Specular1", *(f"Constant{i}" for i in range(6))]
    fields = [(kinds.MaterialColor, f"MaterialColor.{color}", "MaterialColor", 16 * i, 16, 0, 1, i) for i, color in enumerate(colors)]
    fields += [
        (kinds.TextureMapper, "TextureMappers[0].Texture", "TextureMappers[0]", 8, 4, 1, 3, 0),
        (kinds.TextureCoordinator, "TextureCoordinators[0].Scale", "TextureCoordinators[0]", 16, 8, 2, 5, 0),
        (kinds.TextureCoordinator, "TextureCoordinators[0].Rotate", "TextureCoordinators[0]", 24, 4, 3, 5, 1),
        (kinds.TextureCoordinator, "TextureCoordinators[0].Translate", "TextureCoordinators[0]", 28, 8, 2, 5, 2),
        (kinds.BlendOperation, "FragmentOperation.BlendOperation.BlendColor", "FragmentOperation.BlendOperation", 4, 16, 0, 4, 0),
    ]
    materials = group("MaterialAnimation", 2, [3, 7, 5, 2], 1)
    for name in model.materials:
        for kind, path, block, offset, size, unknown, field_type, value_index in fields:
            member = AnimationGroupMember()
            member.object_type, member.member, member.parent_name = kind, name, name
            member.path = f'Materials["{name}"].' + ("FragmentOperation." if kind == kinds.TextureCoordinator else "") + path
            member.blend_operation_index, member.value_offset, member.value_size = block, offset, size
            member.unknown, member.field_type, member.value_index = unknown, field_type, value_index
            materials.members.add(f'Materials["{name}"].{path}', member)

    skeletal = group("SkeletalAnimation", 1, [8], 1)
    skeletal.flags = 1
    for name in model.skeleton.bones:
        member = AnimationGroupMember()
        member.object_type, member.field_type = AnimationGroupMemberType.Bone, 0
        member.path = member.member = member.parent_name = name
        skeletal.members.add(name, member)


def make_cgfx(parts, cards, logo):
    cgfx = CGFX()
    luts = LUTS()
    luts.name = "LutSet"
    cgfx.data.lookup_tables.add(luts.name, luts)
    model = CMDLWithSkeleton()
    model.name = "COMMON"
    cgfx.data.models.add(model.name, model)
    bones = add_bones(model, parts)
    model.materials.add("Cards", make_material("Cards", add_texture(cgfx, "cards", cards, TextureFormat.RGB565), luts, False))
    model.materials.add("Logo", make_material("Logo", add_texture(cgfx, "logo", dither(logo), TextureFormat.RGBA4), luts, True))
    for part in parts:
        if part.faces:
            add_shape(model, part, bones[part.name].joint_id)
    add_animation_groups(model)

    scene, lights, light, source = CENV(), CENVLightSet(), CENVLight(), CFLT()
    scene.name, light.name, source.name = "Scene", "TheLight", "TheLight"
    cgfx.data.scenes.add(scene.name, scene)
    scene.light_sets.add(lights)
    lights.lights.add(light)
    cgfx.data.lights.add(source.name, source)

    animation = CANM()
    animation.name, animation.target_animation_group_name, animation.frame_size = "COMMON", "SkeletalAnimation", float(LOOP)
    cgfx.data.skeletal_animations.add(animation.name, animation)
    for part in parts:
        if part.moves:
            transform = CANMBoneTransform()
            transform.bone_path = part.name
            for axis, value in zip("xyz", part.position): # all three, also those that stay
                key = f"pos_{axis}"
                setattr(transform, key, make_curve(part.moves.get(key, [value, value])))
                if f"rot_{axis}" in part.moves:
                    setattr(transform, f"rot_{axis}", make_curve(part.moves[f"rot_{axis}"]))
            animation.member_animations_data.add(part.name, transform)
    return cgfx


class Pictures(StringTable):
    """The library only aligns to 16 bytes."""

    @staticmethod
    def correct(data):
        return data + bytes(-len(data) % ALIGNMENT)


def can_find(table):
    """Whether a search from the root ends at every name, going the way of the console."""
    nodes = table.dict.nodes
    for entry in nodes[1:]:
        name = entry.name.encode()
        before, here = 0, nodes[0].left_index
        while before == 0 or nodes[before].refbit > nodes[here].refbit:
            if here == 0:
                break
            before, bit = here, nodes[here].refbit
            is_set = bit // 8 < len(name) and name[bit // 8] >> (bit & 7) & 1
            here = nodes[here].right_index if is_set else nodes[here].left_index
        if nodes[here] is not entry:
            return False
    return True


def check(cgfx, data, images):
    model = cgfx.data.models["COMMON"]
    meshes, shapes = model.meshes.data.contents, model.shapes.data.contents
    moving = set(cgfx.data.skeletal_animations["COMMON"].member_animations_data)
    triangles = sum(len(shape.primitive_sets.data.contents[0].primitives.data.contents[0].index_streams.data.contents[0].face_data) // 6 for shape in shapes)
    tables = [model.skeleton.bones, model.materials, model.animation_group_descriptions, cgfx.data.textures, cgfx.data.lookup_tables,
              *(model.animation_group_descriptions[name].members for name in model.animation_group_descriptions)]
    starts = [images.get(cgfx.data.textures[name].pixel_based_image.data) for name in cgfx.data.textures]
    rules = {
        "its size": len(data) == cgfx.header.file_size and len(data) <= MAX_SIZE,
        "the place of its pictures": all(start % ALIGNMENT == 0 for start in starts)
            and all(data[start:start + 64] == cgfx.data.textures[name].pixel_based_image.data[:64] for start, name in zip(starts, cgfx.data.textures)),
        "its moving bones": len(moving) <= MAX_MOVING and moving <= {mesh.mesh_node_name for mesh in meshes},
        "the bones of its meshes": all(mesh.mesh_node_name in list(model.skeleton.bones) for mesh in meshes),
        "its triangles": triangles <= MAX_TRIANGLES,
        "its names": all(can_find(table) for table in tables),
    }
    for rule, is_kept in rules.items():
        if not is_kept:
            raise SystemExit(f"This banner could freeze the HOME Menu because of {rule}.")


def serialize(cgfx):
    strings, images = StringTable(), Pictures()
    offset = strings.prepare(cgfx.prepare(0, strings, images))
    extra = -(offset + 8) % ALIGNMENT # the header of the pictures has 8 bytes
    strings.padding += extra
    offset += extra
    cgfx.data.section_size = offset - cgfx.data.offset
    cgfx.header.nr_blocks = 2
    cgfx.header.file_size = images.prepare(offset + 8)
    data = cgfx.write(strings, images) + strings.write()
    data += b"IMAG" + images.size().to_bytes(4, "little") + images.write()
    check(cgfx, data, images)
    return data


def build(path):
    cards, logo, box = make_pictures()
    data = serialize(make_cgfx(make_parts(box), cards, logo))
    Path(path).write_bytes(data)
    print(f"Generated {path} ({len(data) // 1024} KB)")


if __name__ == "__main__":
    build(sys.argv[1] if len(sys.argv) > 1 else ROOT / "meta" / "banner.cgfx")
