#!/usr/bin/env python3
"""The moving banner of the HOME Menu: cards that circle around the logo.

The HOME Menu plays the skeletal animation "COMMON" of the model "COMMON" in a CGFX file of at most 512 KB. Everything here
hangs on plain bones, without skinning: skinned banners are known to freeze some consoles. The structure follows the
converter of pycgfx, whose library is in third_party/cgfx.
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
from cgfx.canm import CANM, CANMBoneTransform, FloatAnimationCurve, FloatSegment, InterpolationType, QuantizationType, StepLinear64Key
from cgfx.cenv import CENV, CENVLight, CENVLightSet
from cgfx.cflt import CFLT
from cgfx.cgfx import CGFX
from cgfx.cmdl import CMDLWithSkeleton
from cgfx.luts import LUTS, LutTable
from cgfx.mtob import MTOB, BlendFunction, DepthFlag, FragmentLightingFlags, LightingLookupTable, MTOBFlag, TexInfo
from cgfx.primitives import DataType, IndexStream, Primitive, PrimitiveSet, VertexAttributeUsage, VertexStream
from cgfx.shared import StringTable, Vector3
from cgfx.sobj import Bone, BoneFlag, SOBJMesh, SOBJShape, SOBJSkeleton
from cgfx.txob import ReferenceTexture, TextureFormat

IMAGES = ROOT / "vendor" / "Dogfield" / "public" / "images"
CARDS = ["weapons/holy-sword", "armor/angel-shield", "weapons/leaf-shuriken", "armor/pluto-ring",
         "weapons/fire-dragon-s-horn", "armor/god-shield", "sundries/smile-flower", "weapons/rain-deity-s-saber"]
FPS = 60
LOOP = 16 * FPS # one turn of the ring
STEP = 15 # frames between two keys of a swinging movement
MAX_SIZE = 0x80000

# The camera of the HOME Menu is at (0, 1, 44.786) and sees 30 degrees from top to bottom: 24 units at the logo.
RING_RADIUS, RING_TILT, RING_HEIGHT = 11.5, math.radians(22), 0.6
CARD_SIZE, CARD_RADIUS = 4.4, 0.7
LOGO_WIDTH = 23.0


class Part:
    """A bone with its pictures and its movement, which is a list of values for frames that are STEP apart, or two for a straight line."""

    def __init__(self, name, parent=None, position=(0, 0, 0), rotation=(0, 0, 0), faces=(), material=None, moves=None):
        self.name, self.parent, self.position, self.rotation = name, parent, position, rotation
        self.faces, self.material, self.moves = faces, material, moves or {}


def swing(center, amount, times, phase=0.0):
    return [center + amount * math.sin(2 * math.pi * (times * frame / LOOP + phase)) for frame in range(0, LOOP + 1, STEP)]


def face(width, height, uv, is_back=False, radius=0.0, steps=6):
    """The outline of a picture, counterclockwise from where it is seen. Backs show the same picture, readable from behind."""
    u0, v0, u1, v1 = uv
    points = []
    for x, y, start in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
        for i in range(steps + 1 if radius else 1):
            angle = math.radians(start + 90 * i / steps)
            points.append((x * (width / 2 - radius) + radius * math.cos(angle), y * (height / 2 - radius) + radius * math.sin(angle)))
    return [((-x if is_back else x, y, 0), (0, 0, -1 if is_back else 1), (u0 + (x / width + 0.5) * (u1 - u0), v0 + (y / height + 0.5) * (v1 - v0))) for x, y in points]


def make_parts(logo_box):
    count = len(CARDS)
    cards = []
    for i in range(count):
        angle = 2 * math.pi * i / count
        column, row = i % 4, i // 4
        inset = 0.5 / 64
        uv = ((column + inset) / 4, 1 - (row + 1 - inset) / 2, (column + 1 - inset) / 4, 1 - (row + inset) / 2)
        cards.append(Part(f"Card{i}", "Ring", (RING_RADIUS * math.sin(angle), 0, RING_RADIUS * math.cos(angle)), (0, angle, 0),
                          [face(CARD_SIZE, CARD_SIZE, uv, is_back, CARD_RADIUS) for is_back in (False, True)], "Cards",
                          {"pos_y": swing(0, 0.35, 2, i / count * 2)}))
    left, top, right, bottom = logo_box
    height = LOGO_WIDTH * (bottom - top) / (right - left)
    return [
        Part("Tilt", None, (0, RING_HEIGHT, 0), (RING_TILT, 0, 0)),
        Part("Ring", "Tilt", moves={"rot_y": [0, -2 * math.pi]}),
        *cards,
        Part("Logo", None, (0, 1, 0), (0, 0, 0), [face(LOGO_WIDTH, height, (left / 256, 1 - bottom / 128, right / 256, 1 - top / 128))], "Logo",
             {"rot_y": swing(0, math.radians(13), 2), "rot_x": swing(0, math.radians(4), 1, 0.25), "pos_y": swing(1, 0.35, 2, 0.25)}),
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


def make_material(name, texture, luts, is_blended):
    material = MTOB()
    material.name = name
    blend = material.fragment_operations.blend_operation
    blend.src_color = blend.src_alpha = BlendFunction.SrcAlpha if is_blended else BlendFunction.One
    blend.dst_color = blend.dst_alpha = BlendFunction.InvSrcAlpha if is_blended else BlendFunction.Zero
    if is_blended:
        material.fragment_operations.depth_operation.flags = DepthFlag.TestEnabled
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


def add_shape(model, part, bone_id):
    mesh, shape = SOBJMesh(model), SOBJShape()
    mesh.name = shape.name = f"{part.name}_{part.material}"
    mesh.mesh_node_visibility_index = 65535
    mesh.material_index = model.materials.get_index(part.material)
    mesh.shape_index = len(model.shapes)
    model.meshes.add(mesh)
    model.shapes.add(shape)
    primitives, primitive, indices = PrimitiveSet(), Primitive(), IndexStream()
    shape.primitive_sets.add(primitives)
    primitives.related_bones.add(bone_id)
    primitives.primitives.add(primitive)
    indices.data_type = DataType.UByte
    first, numbers = 0, []
    for outline in part.faces:
        for i in range(1, len(outline) - 1): # a fan from its first corner
            numbers += [first, first + i, first + i + 1]
        first += len(outline)
    indices.face_data = bytes(numbers)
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
        bone.position, bone.rotation = Vector3(*part.position), Vector3(*part.rotation)
        bone.flags = BoneFlag.IsNeedRendering | BoneFlag.IsLocalMatrixCalculate | BoneFlag.IsWorldMatrixCalculate | BoneFlag.IsScaleOne | BoneFlag.IsUniformScale
        # Shortcuts of the console, for what stays at zero
        if not any(part.position) and not any(key.startswith("pos") for key in part.moves):
            bone.flags |= BoneFlag.IsTranslateZero
        if not any(part.rotation) and not any(key.startswith("rot") for key in part.moves):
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
    # In this order, so that the logo lies over the cards behind it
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
            # A moving place or turn needs all three of its values.
            for kind, still in (("pos", part.position), ("rot", part.rotation)):
                if any(key.startswith(kind) for key in part.moves):
                    for axis, value in zip("xyz", still):
                        key = f"{kind}_{axis}"
                        setattr(transform, key, make_curve(part.moves.get(key, [value, value])))
            animation.member_animations_data.add(part.name, transform)
    return cgfx


def serialize(cgfx):
    strings, images = StringTable(), StringTable()
    offset = strings.prepare(cgfx.prepare(0, strings, images))
    cgfx.data.section_size = offset - cgfx.data.offset
    cgfx.header.nr_blocks = 2
    cgfx.header.file_size = images.prepare(offset + 8)
    data = cgfx.write(strings, images) + strings.write()
    data += b"IMAG" + images.size().to_bytes(4, "little") + images.write()
    if len(data) > MAX_SIZE or len(data) != cgfx.header.file_size:
        raise SystemExit(f"The banner has {len(data)} bytes, more than {MAX_SIZE} or not {cgfx.header.file_size}")
    return data


def build(path):
    cards, logo, box = make_pictures()
    data = serialize(make_cgfx(make_parts(box), cards, logo))
    Path(path).write_bytes(data)
    print(f"Generated {path} ({len(data) // 1024} KB)")


if __name__ == "__main__":
    build(sys.argv[1] if len(sys.argv) > 1 else ROOT / "meta" / "banner.cgfx")
