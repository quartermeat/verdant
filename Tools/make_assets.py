"""Generate Verdant's materials. Run inside Unreal through `make assets`."""
import unreal

lib = unreal.MaterialEditingLibrary
P = unreal.MaterialProperty
FOLDER = "/Game/Verdant"


def material(name, **props):
    path = f"{FOLDER}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
        lib.delete_all_material_expressions(mat)
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    for key, value in props.items():
        mat.set_editor_property(key, value)
    return mat


def node(mat, kind, **props):
    made = lib.create_material_expression(mat, getattr(unreal, "MaterialExpression" + kind))
    for key, value in props.items():
        made.set_editor_property(key, value)
    return made


def pin_named(name):
    pin = unreal.CustomInput()
    pin.set_editor_property("input_name", name)
    return pin


def custom(mat, code, inputs, width=3):
    made = node(mat, "Custom", code=code, output_type=getattr(unreal.CustomMaterialOutputType, f"CMOT_FLOAT{width}"),
                inputs=[pin_named(n) for n in inputs])
    for name, (source, pin) in inputs.items():
        assert lib.connect_material_expressions(source, pin, made, name), f"{mat.get_name()}: cannot connect {name}"
    return made


def out(source, prop, pin=""):
    assert lib.connect_material_property(source, pin, prop), f"cannot connect {prop}"


def finish(mat):
    lib.recompile_material(mat)
    assert unreal.EditorAssetLibrary.save_loaded_asset(mat, False), mat.get_name()
    unreal.log(f"Verdant asset ready: {mat.get_name()}")


def constant(mat, value):
    return node(mat, "Constant", r=value)


def world(mat):
    return node(mat, "WorldPosition", world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)


NOISE = """
struct N { static float h(float2 p){ return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
static float n(float2 p){ float2 i=floor(p), f=frac(p); f=f*f*(3-2*f);
return lerp(lerp(h(i),h(i+float2(1,0)),f.x), lerp(h(i+float2(0,1)),h(i+1),f.x), f.y); } };
"""


def wind(mat):
    return custom(mat, """
float gust = 0.6 + 0.4 * sin(T * 0.35 + W.x * 0.0004);
float a = sin(T * 1.3 + W.x * 0.004 + W.y * 0.003), b = sin(T * 3.1 + W.x * 0.02 + W.z * 0.013);
return float3(a + b * 0.3, a * 0.6 - b * 0.3, b * 0.2) * UV.y * 11 * gust;""",
                  {"T": (node(mat, "Time"), ""), "W": (world(mat), ""), "UV": (node(mat, "TextureCoordinate"), "")})


ground = material("M_Ground", used_with_instanced_static_meshes=True)
out(custom(ground, NOISE + "float2 p = W.xy + W.z * 0.7; return C.rgb * (0.62 + 0.3 * N::n(p * 0.012) + 0.25 * N::n(p * 0.05) + 0.2 * N::n(p * 0.23));",
           {"C": (node(ground, "VertexColor"), ""), "W": (world(ground), "")}), P.MP_BASE_COLOR)
out(constant(ground, 0.92), P.MP_ROUGHNESS)
finish(ground)

foliage = material("M_Foliage", two_sided=True, used_with_instanced_static_meshes=True,
                   shading_model=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
tint = custom(foliage, "return C.rgb * lerp(float3(0.72, 0.85, 1.05), float3(1.3, 1.12, 0.75), R);",
              {"C": (node(foliage, "VertexColor"), ""), "R": (node(foliage, "PerInstanceRandom"), "")})
out(tint, P.MP_BASE_COLOR)
out(custom(foliage, "return C * 0.7;", {"C": (tint, "")}), P.MP_SUBSURFACE_COLOR)
out(constant(foliage, 0.6), P.MP_ROUGHNESS)
out(constant(foliage, 0.25), P.MP_SPECULAR)
out(wind(foliage), P.MP_WORLD_POSITION_OFFSET)
finish(foliage)

glow = material("M_Glow", two_sided=True, used_with_instanced_static_meshes=True)
color = node(glow, "VertexColor")
pulse = custom(glow, "return C.rgb * A * (2.2 + 0.8 * sin(T * 0.9 + R * 6.28));",
               {"C": (color, ""), "A": (color, "A"), "T": (node(glow, "Time"), ""), "R": (node(glow, "PerInstanceRandom"), "")})
out(color, P.MP_BASE_COLOR)
out(pulse, P.MP_EMISSIVE_COLOR)
out(constant(glow, 0.45), P.MP_ROUGHNESS)
out(wind(glow), P.MP_WORLD_POSITION_OFFSET)
finish(glow)

water = material("M_Water", tangent_space_normal=False)
out(node(water, "VectorParameter", parameter_name="Color"), P.MP_BASE_COLOR)
out(constant(water, 0.04), P.MP_ROUGHNESS)
out(custom(water, NOISE + """
float2 p = W.xy * 0.004; float2 e = float2(0.05, 0);
#define H(q) (N::n((q) + T * float2(0.25, 0.18)) + 0.5 * N::n((q) * 2.3 - T * float2(0.3, 0.1)) + 0.25 * N::n((q) * 5.1 + T * 0.4))
float2 g = float2(H(p + e.xy) - H(p - e.xy), H(p + e.yx) - H(p - e.yx)) / 0.1;
#undef H
return normalize(float3(-g * 0.09, 1));""", {"W": (world(water), ""), "T": (node(water, "Time"), "")}), P.MP_NORMAL)
finish(water)

giant = material("M_Giant", shading_model=unreal.MaterialShadingModel.MSM_UNLIT)
out(custom(giant, """
float v = UV.y * 26 + sin(UV.x * 25 + UV.y * 40) * 0.25;
float3 c = lerp(A.rgb, B.rgb, smoothstep(-0.6, 0.8, sin(v) + 0.5 * sin(v * 2.7)));
return c * saturate(dot(Nrm, L) * 1.3 + 0.15) * 2.5;""",
           {"UV": (node(giant, "TextureCoordinate"), ""), "A": (node(giant, "VectorParameter", parameter_name="Color"), ""),
            "B": (node(giant, "VectorParameter", parameter_name="Band"), ""), "Nrm": (node(giant, "VertexNormalWS"), ""),
            "L": (node(giant, "SkyAtmosphereLightDirection"), "")}), P.MP_EMISSIVE_COLOR)
finish(giant)

rings = material("M_Rings", shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True, blend_mode=unreal.BlendMode.BLEND_ADDITIVE)
out(custom(rings, "return C.rgb * 0.8;", {"C": (node(rings, "VertexColor"), "")}), P.MP_EMISSIVE_COLOR)
finish(rings)

tool = material("M_Tool")
shell = node(tool, "VertexColor")
out(shell, P.MP_BASE_COLOR)
out(custom(tool, "return C.rgb * A * 6;", {"C": (shell, ""), "A": (shell, "A")}), P.MP_EMISSIVE_COLOR)
out(constant(tool, 0.8), P.MP_METALLIC)
out(constant(tool, 0.35), P.MP_ROUGHNESS)
finish(tool)

beam = material("M_Beam", shading_model=unreal.MaterialShadingModel.MSM_UNLIT, blend_mode=unreal.BlendMode.BLEND_ADDITIVE, two_sided=True)
out(custom(beam, "return C.rgb * (9 + 4 * sin(W.x * 0.09 + W.y * 0.09 + W.z * 0.09 - T * 30));",
           {"C": (node(beam, "VectorParameter", parameter_name="Color"), ""), "W": (world(beam), ""), "T": (node(beam, "Time"), "")}), P.MP_EMISSIVE_COLOR)
finish(beam)
