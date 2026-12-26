"""The game's view for Blender: an orthographic camera 30 degrees above the ground, its picture
on the original sprite's box. One Blender unit is one pixel of the original; the ground is z = 0.
A structure's sides run along the ground at 45 degrees to the view, 2:1 on the screen."""
import math
import bpy
from mathutils import Matrix, Vector

SIN, COS = 0.5, math.sqrt(3) / 2


def material(name, rgb, metal=0.0, rough=0.5, grime=0.25, scale=0.35, emit=0.0):
    """rgb as in the sprite (0-255, sRGB), worn by a noise that darkens it"""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    n, l = m.node_tree.nodes, m.node_tree.links
    b = n["Principled BSDF"]
    c = [((v / 255 + 0.055) / 1.055) ** 2.4 if v > 10 else v / 255 / 12.92 for v in rgb]
    co, noise, ramp, mix = (n.new("ShaderNode" + t) for t in ("TexCoord", "TexNoise", "ValToRGB", "MixRGB"))
    noise.inputs["Scale"].default_value = scale
    noise.inputs["Detail"].default_value = 6
    noise.inputs["Roughness"].default_value = 0.7
    ramp.color_ramp.elements[0].position, ramp.color_ramp.elements[1].position = 0.38, 0.62
    lo = 1 - grime
    ramp.color_ramp.elements[0].color = (lo, lo * 0.96, lo * 0.9, 1)
    mix.blend_type = "MULTIPLY"
    mix.inputs[0].default_value = 1
    mix.inputs[1].default_value = (*c, 1)
    l.new(co.outputs["Object"], noise.inputs["Vector"])
    l.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    l.new(ramp.outputs["Color"], mix.inputs[2])
    l.new(mix.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Metallic"].default_value, b.inputs["Roughness"].default_value = metal, rough
    if emit:
        b.inputs["Emission Color"].default_value = (*c, 1)
        b.inputs["Emission Strength"].default_value = emit
    return m


def finish(ob, mat, matrix, bevel=0.0, smooth=None):
    ob.data.materials.append(mat)
    ob.matrix_world = matrix @ ob.matrix_world
    if bevel:
        b = ob.modifiers.new("bevel", "BEVEL")
        b.width, b.segments, b.limit_method = bevel, 2, "ANGLE"
    if smooth is not None:
        for p in ob.data.polygons:
            p.use_smooth = True
        e = ob.modifiers.new("split", "EDGE_SPLIT")
        e.split_angle = math.radians(smooth)
    return ob


def mesh(name, verts, faces):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.validate()
    me.update()
    ob = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(ob)
    return ob


def lathe(profile, mat, matrix, a0=0.0, a1=360.0, seg=96, smooth=40):
    """a closed profile [(s, r)] turned about the local X axis; angles from the top (z), positive
    to the front (-y)"""
    full = a1 - a0 >= 360
    n = seg if full else max(2, int(seg * (a1 - a0) / 360) + 1)
    v = []
    for i in range(n):
        a = math.radians(a0 + (a1 - a0) * i / (n if full else n - 1))
        v += [(s, -r * math.sin(a), r * math.cos(a)) for s, r in profile]
    k, f = len(profile), []
    for i in range(n if full else n - 1):
        j = (i + 1) % n
        f += [(i * k + p, i * k + (p + 1) % k, j * k + (p + 1) % k, j * k + p) for p in range(k)]
    if not full:
        f += [tuple(range(k)), tuple(range((n - 1) * k, n * k))[::-1]]
    ob = mesh("lathe", v, f)
    bpy.context.view_layer.objects.active = ob
    ob.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    ob.select_set(False)
    return finish(ob, mat, matrix, smooth=smooth)


def box(lo, hi, mat, matrix, bevel=0.4):
    x0, y0, z0 = lo
    x1, y1, z1 = hi
    v = [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
    f = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    return finish(mesh("box", v, f), mat, matrix, bevel=bevel)


def ball(at, r, mat, matrix):
    bpy.ops.mesh.primitive_uv_sphere_add(radius=r, location=at, segments=32, ring_count=16)
    return finish(bpy.context.object, mat, matrix, smooth=60)


def along(ground_x, ground_y, z, degrees=45):
    """local axes at a ground point: x along the screen's up-right diagonal, -y to its down-right"""
    return Matrix.Translation((ground_x, ground_y, z)) @ Matrix.Rotation(math.radians(degrees), 4, "Z")


def view(w, h, px, py, z, scale, samples, out):
    """renders the box of a w x h sprite in which pixel (px, py) shows the point (0, 0, z)"""
    sc = bpy.context.scene
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    sc.collection.objects.link(cam)
    cam.data.type, cam.data.ortho_scale, cam.data.clip_end = "ORTHO", max(w, h), 5000
    right, up, back = Vector((1, 0, 0)), Vector((0, SIN, COS)), Vector((0, -COS, SIN))
    mid = Vector((0, 0, z)) + right * (w / 2 - px) - up * (h / 2 - py)
    cam.matrix_world = Matrix((right, up, back)).transposed().to_4x4()
    cam.location = mid + back * 1000
    sc.camera = cam
    sc.render.engine = "CYCLES"
    sc.cycles.samples, sc.cycles.use_denoising, sc.cycles.device = samples, False, "CPU"
    sc.cycles.max_bounces = 4
    sc.cycles.pixel_filter_type, sc.cycles.filter_width = "BLACKMAN_HARRIS", 1.1
    sc.render.film_transparent = True
    sc.render.resolution_x, sc.render.resolution_y, sc.render.resolution_percentage = scale * w, scale * h, 100
    sc.view_settings.view_transform = "Standard"
    sc.render.image_settings.file_format, sc.render.image_settings.color_mode = "PNG", "RGBA"
    sc.render.filepath = out
    bpy.ops.render.render(write_still=True)


def light(sun=(-0.62, -0.42, 0.66), power=3.6, sky=0.55, ground=True):
    """the sprites' light: high from the left, the shadow to the right. ground: a dark floor
    that reflects but isn't drawn"""
    ob = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    ob.data.energy, ob.data.angle = power, 0.03
    ob.rotation_euler = Vector(sun).to_track_quat("Z", "Y").to_euler()
    bpy.context.scene.collection.objects.link(ob)
    w = bpy.data.worlds.new("sky")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.75, 0.85, 1, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = sky
    bpy.context.scene.world = w


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)
