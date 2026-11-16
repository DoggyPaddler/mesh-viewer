#!/usr/bin/env python3
"""Generate a coherent, tileable procedural PBR texture set.

Only NumPy and Python's standard library are required.  The generated set
contains standard PBR maps as well as the legacy names used by mesh-viewer.
"""

import argparse
import hashlib
import json
import re
import struct
import zlib
from pathlib import Path

import numpy as np


PRESETS = {
    "stone": {
        "colors": ((72, 67, 62), (168, 155, 137)),
        "roughness": (0.62, 0.94),
        "metallic": (0.0, 0.0),
        "normal_strength": 3.2,
    },
    "metal": {
        "colors": ((45, 48, 52), (150, 158, 166)),
        "roughness": (0.18, 0.58),
        "metallic": (0.82, 1.0),
        "normal_strength": 1.6,
    },
    "painted_metal": {
        "colors": ((28, 54, 76), (90, 156, 184)),
        "roughness": (0.28, 0.72),
        "metallic": (0.0, 0.95),
        "normal_strength": 2.1,
    },
    "fabric": {
        "colors": ((55, 26, 30), (174, 82, 91)),
        "roughness": (0.72, 0.98),
        "metallic": (0.0, 0.0),
        "normal_strength": 2.5,
    },
    "fur": {
        "colors": ((54, 38, 27), (176, 142, 104)),
        "roughness": (0.68, 0.92),
        "metallic": (0.0, 0.0),
        "normal_strength": 4.0,
    },
}

COLORS = {
    "black": (22, 24, 27), "黑": (22, 24, 27),
    "white": (225, 225, 218), "白": (225, 225, 218),
    "red": (166, 39, 43), "红": (166, 39, 43),
    "orange": (210, 99, 35), "橙": (210, 99, 35),
    "yellow": (218, 181, 48), "黄": (218, 181, 48),
    "green": (46, 126, 72), "绿": (46, 126, 72),
    "blue": (38, 88, 164), "蓝": (38, 88, 164),
    "purple": (104, 61, 142), "紫": (104, 61, 142),
    "pink": (205, 105, 139), "粉": (205, 105, 139),
    "brown": (105, 67, 43), "棕": (105, 67, 43), "褐": (105, 67, 43),
    "gray": (112, 116, 119), "grey": (112, 116, 119), "灰": (112, 116, 119),
    "gold": (190, 142, 45), "金色": (190, 142, 45),
    "silver": (174, 181, 185), "银色": (174, 181, 185),
    "copper": (157, 82, 48), "铜": (157, 82, 48),
}

PATTERN_KEYWORDS = {
    "floral": ("floral", "flower", "flowers", "花朵", "花卉", "花纹"),
    "stripes": ("stripe", "stripes", "striped", "条纹"),
    "checker": ("checker", "checkered", "plaid", "格子", "棋盘"),
    "dots": ("dots", "polka", "圆点", "波点"),
    "hexagon": ("hexagon", "honeycomb", "六边形", "蜂窝"),
    "scratches": ("scratch", "scratches", "scratched", "划痕", "拉丝"),
}


def contains_any(text, words):
    return any(word in text for word in words)


def parse_prompt(prompt):
    """Convert a Chinese/English description into deterministic material controls."""
    text = (prompt or "").strip().lower()
    result = {
        "preset": None,
        "base_color": None,
        "pattern_color": None,
        "pattern": "none",
        "roughness": None,
        "metallic": None,
        "wear": 0.0,
        "rust": 0.0,
        "fur_length": 0.5,
    }
    if not text:
        return result

    if contains_any(text, ("animal fur", "furry", "fur", "pelt", "毛皮", "皮草", "绒毛", "毛绒", "兽毛")):
        result["preset"] = "fur"
    elif contains_any(text, ("fabric", "cloth", "cotton", "linen", "sweater", "布料", "织物", "棉", "麻布", "毛衣")):
        result["preset"] = "fabric"
    elif contains_any(text, ("painted metal", "painted steel", "喷漆金属", "涂漆金属", "烤漆金属")):
        result["preset"] = "painted_metal"
    elif contains_any(text, ("metal", "steel", "iron", "aluminum", "铜", "金属", "钢", "铁", "铝")):
        result["preset"] = "metal"
    elif contains_any(text, ("stone", "rock", "concrete", "marble", "granite", "石头", "石材", "岩石", "混凝土", "大理石", "花岗岩")):
        result["preset"] = "stone"

    color_matches = []
    for word, rgb in COLORS.items():
        position = text.find(word)
        if position >= 0:
            color_matches.append((position, -len(word), word, rgb))
    color_matches.sort()
    found_colors = []
    found_color_words = []
    for position, unused_length, word, rgb in color_matches:
        if rgb not in found_colors:
            found_colors.append(rgb)
            found_color_words.append((position, word))
    if found_colors:
        base = np.asarray(found_colors[0], dtype=np.float64)
        position, word = found_color_words[0]
        prefix = text[max(0, position - 5):position]
        if contains_any(prefix, ("dark", "deep", "深", "暗")):
            base *= 0.62
        elif contains_any(prefix, ("light", "pale", "浅", "淡")):
            base = base * 0.62 + 255.0 * 0.38
        result["base_color"] = tuple(int(value) for value in np.clip(base, 0, 255))
    if len(found_colors) > 1:
        result["pattern_color"] = found_colors[1]

    for pattern, words in PATTERN_KEYWORDS.items():
        if contains_any(text, words):
            result["pattern"] = pattern
            break

    if contains_any(text, ("matte", "rough", "frosted", "磨砂", "哑光", "粗糙")):
        result["roughness"] = 0.82
    elif contains_any(text, ("glossy", "polished", "smooth", "shiny", "高光", "抛光", "光滑", "光亮")):
        result["roughness"] = 0.22

    if contains_any(text, ("non-metal", "nonmetal", "非金属")):
        result["metallic"] = 0.0
    elif contains_any(text, ("metallic", "金属感", "金属质感")):
        result["metallic"] = 0.92

    if contains_any(text, ("very worn", "heavily worn", "严重磨损", "非常旧")):
        result["wear"] = 0.85
    elif contains_any(text, ("worn", "weathered", "old", "distressed", "磨损", "做旧", "旧的", "陈旧")):
        result["wear"] = 0.48
    if contains_any(text, ("rusty", "rusted", "rust", "生锈", "锈蚀", "铁锈")):
        result["rust"] = 0.62
    if contains_any(text, ("long fur", "long hair", "长毛", "长绒")):
        result["fur_length"] = 0.85
    elif contains_any(text, ("short fur", "short hair", "短毛", "短绒")):
        result["fur_length"] = 0.20

    # Optional numeric controls, e.g. "roughness 0.65" or "粗糙度 0.65".
    for key, words in (("roughness", ("roughness", "粗糙度")),
                       ("metallic", ("metallic", "金属度")),
                       ("wear", ("wear", "磨损度")),
                       ("rust", ("rust", "锈蚀度"))):
        for word in words:
            match = re.search(re.escape(word) + r"\s*[:=]?\s*(0(?:\.\d+)?|1(?:\.0+)?)", text)
            if match:
                result[key] = float(match.group(1))
                break
    return result


def write_png(path, pixels):
    """Write an 8-bit grayscale or RGB NumPy array as a PNG."""
    image = np.asarray(np.clip(pixels, 0, 255), dtype=np.uint8)
    if image.ndim == 2:
        color_type = 0
    elif image.ndim == 3 and image.shape[2] == 3:
        color_type = 2
    else:
        raise ValueError("PNG data must be HxW or HxWx3")

    height, width = image.shape[:2]
    scanlines = b"".join(b"\x00" + image[y].tobytes() for y in range(height))

    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data +
                struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF))

    signature = b"\x89PNG\r\n\x1a\n"
    header = struct.pack(">IIBBBBB", width, height, 8, color_type, 0, 0, 0)
    path.write_bytes(signature + chunk(b"IHDR", header) +
                     chunk(b"IDAT", zlib.compress(scanlines, 9)) +
                     chunk(b"IEND", b""))


def normalize(field):
    low = float(field.min())
    high = float(field.max())
    return (field - low) / max(high - low, 1e-8)


def periodic_blur(noise, radius):
    """Gaussian blur with periodic boundaries, which keeps maps tileable."""
    height, width = noise.shape
    fy = np.fft.fftfreq(height)[:, None]
    fx = np.fft.fftfreq(width)[None, :]
    gaussian = np.exp(-2.0 * np.pi ** 2 * radius ** 2 * (fx * fx + fy * fy))
    return np.fft.ifft2(np.fft.fft2(noise) * gaussian).real


def fractal_noise(rng, size, octaves=6):
    field = np.zeros((size, size), dtype=np.float64)
    total = 0.0
    for octave in range(octaves):
        weight = 0.56 ** octave
        radius = max(size / float(8 * (2 ** octave)), 0.65)
        field += periodic_blur(rng.standard_normal((size, size)), radius) * weight
        total += weight
    return normalize(field / total)


def normal_from_height(height, strength):
    dx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * strength
    dy = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * strength
    normal = np.dstack((-dx, -dy, np.ones_like(height)))
    normal /= np.maximum(np.linalg.norm(normal, axis=2, keepdims=True), 1e-8)
    return (normal * 0.5 + 0.5) * 255.0


def make_pattern(size, pattern, detail):
    """Return a seamless 0..1 mask for a printed or embossed pattern."""
    yy, xx = np.mgrid[0:size, 0:size]
    u = xx / float(size)
    v = yy / float(size)
    if pattern == "stripes":
        return (0.5 + 0.5 * np.sin(2.0 * np.pi * (u * 8.0 + v * 1.5)) > 0.50).astype(float)
    if pattern == "checker":
        return ((np.floor(u * 10.0) + np.floor(v * 10.0)) % 2.0).astype(float)
    if pattern == "dots":
        cell_u = np.mod(u * 10.0, 1.0) - 0.5
        cell_v = np.mod(v * 10.0, 1.0) - 0.5
        return np.clip((0.26 - np.sqrt(cell_u ** 2 + cell_v ** 2)) * 30.0, 0.0, 1.0)
    if pattern == "hexagon":
        # Three crossing line families form a stable seamless honeycomb print.
        a = np.abs(np.sin(2.0 * np.pi * (u * 6.0)))
        b = np.abs(np.sin(2.0 * np.pi * ((0.5 * u + 0.8660254 * v) * 6.0)))
        c = np.abs(np.sin(2.0 * np.pi * ((0.5 * u - 0.8660254 * v) * 6.0)))
        return np.clip((0.16 - np.minimum(np.minimum(a, b), c)) * 12.0, 0.0, 1.0)
    if pattern == "floral":
        cell_u = np.mod(u * 6.0, 1.0) - 0.5
        cell_v = np.mod(v * 6.0, 1.0) - 0.5
        radius = np.sqrt(cell_u ** 2 + cell_v ** 2)
        angle = np.arctan2(cell_v, cell_u)
        petals = 0.22 + 0.08 * np.cos(angle * 6.0)
        return np.clip((petals - radius) * 28.0, 0.0, 1.0)
    if pattern == "scratches":
        directional = periodic_blur(detail, max(size / 160.0, 0.65))
        streaks = normalize(np.roll(directional, 5, axis=1) - directional)
        return np.clip((streaks - 0.74) * 5.0, 0.0, 1.0)
    return np.zeros((size, size), dtype=np.float64)


def color_variants(rgb):
    base = np.asarray(rgb, dtype=np.float64)
    return np.clip(base * 0.52, 0, 255), np.clip(base * 1.18 + 8.0, 0, 255)


def make_material(rng, size, preset_name, controls=None):
    controls = controls or {}
    settings = PRESETS[preset_name]
    broad = fractal_noise(rng, size, 5)
    detail = fractal_noise(rng, size, 7)
    height = normalize(0.72 * broad + 0.28 * detail)

    if preset_name == "fabric":
        yy, xx = np.mgrid[0:size, 0:size]
        weave = 0.5 + 0.25 * np.sin(xx * 2.0 * np.pi / 8.0)
        weave += 0.25 * np.sin(yy * 2.0 * np.pi / 8.0 + np.pi / 2.0)
        height = normalize(0.48 * height + 0.52 * weave)
    elif preset_name == "fur":
        # Directional, slightly wandering fibers. Long fur uses wider strands;
        # short fur has a denser, finer normal pattern.
        yy, xx = np.mgrid[0:size, 0:size]
        u = xx / float(size)
        v = yy / float(size)
        fur_length = float(controls.get("fur_length", 0.5))
        fiber_count = 150.0 - 90.0 * fur_length
        flow = 0.30 * np.sin(2.0 * np.pi * v * 3.0)
        flow += 0.16 * np.sin(2.0 * np.pi * v * 7.0 + 1.7)
        flow += (periodic_blur(detail, max(size / 90.0, 0.65)) - 0.5) * 1.8
        fibers = 0.5 + 0.5 * np.sin(2.0 * np.pi * (u * fiber_count + flow))
        fibers = np.power(np.clip(fibers, 0.0, 1.0), 5.0)
        soft_clumps = periodic_blur(detail, max(size / 45.0, 1.0))
        height = normalize(0.30 * height + 0.52 * fibers + 0.18 * soft_clumps)

    if controls.get("base_color") is not None:
        color_a, color_b = color_variants(controls["base_color"])
    else:
        color_a = np.array(settings["colors"][0], dtype=np.float64)
        color_b = np.array(settings["colors"][1], dtype=np.float64)
    tint = np.clip(0.16 + 0.78 * height + 0.08 * (detail - 0.5), 0.0, 1.0)
    base_color = color_a + (color_b - color_a) * tint[:, :, None]

    rough_min, rough_max = settings["roughness"]
    roughness = rough_min + (rough_max - rough_min) * normalize(
        0.62 * (1.0 - broad) + 0.38 * detail)
    if controls.get("roughness") is not None:
        target = float(controls["roughness"])
        roughness = np.clip(target + (detail - 0.5) * 0.16, 0.04, 1.0)

    metal_min, metal_max = settings["metallic"]
    wear = float(controls.get("wear", 0.0))
    if preset_name == "painted_metal":
        chip_percentile = 87.0 - wear * 28.0
        chips = detail > np.percentile(detail, chip_percentile)
        metallic = np.where(chips, metal_max, metal_min)
        base_color[chips] = np.array((115, 120, 124), dtype=np.float64)
        roughness[chips] *= 0.62
    else:
        metallic = metal_min + (metal_max - metal_min) * normalize(broad)
    if controls.get("metallic") is not None:
        metallic = np.clip(float(controls["metallic"]) + (broad - 0.5) * 0.08, 0.0, 1.0)

    pattern_name = controls.get("pattern", "none")
    pattern = make_pattern(size, pattern_name, detail)
    if pattern_name != "none":
        pattern_color = controls.get("pattern_color")
        if pattern_color is None:
            pattern_color = (218, 181, 48) if preset_name in ("metal", "painted_metal") else (225, 225, 218)
        ink = np.asarray(pattern_color, dtype=np.float64)
        base_color = base_color * (1.0 - pattern[:, :, None] * 0.82) + ink * pattern[:, :, None] * 0.82
        roughness = np.clip(roughness - pattern * 0.10, 0.04, 1.0)
        height = normalize(height + pattern * 0.035)

    rust_amount = float(controls.get("rust", 0.0))
    if rust_amount > 0.0:
        rust_field = normalize(0.7 * broad + 0.3 * detail)
        threshold = 0.86 - rust_amount * 0.48
        rust_mask = np.clip((rust_field - threshold) * 8.0, 0.0, 1.0)
        rust_color = np.array((118, 52, 24), dtype=np.float64)
        base_color = base_color * (1.0 - rust_mask[:, :, None]) + rust_color * rust_mask[:, :, None]
        metallic = metallic * (1.0 - rust_mask)
        roughness = np.maximum(roughness, rust_mask * 0.92)
        height = normalize(height + rust_mask * 0.08)

    local_average = periodic_blur(height, max(size / 80.0, 1.0))
    cavities = np.maximum(local_average - height, 0.0)
    ambient_occlusion = np.clip(1.0 - cavities * 3.2, 0.35, 1.0)

    return {
        "base_color": base_color,
        "normal": normal_from_height(height, settings["normal_strength"]),
        "roughness": roughness * 255.0,
        "metallic": metallic * 255.0,
        "ambient_occlusion": ambient_occlusion * 255.0,
        "height": height * 255.0,
    }


def save_material(output, maps, metadata):
    output.mkdir(parents=True, exist_ok=True)
    for name, pixels in maps.items():
        write_png(output / (name + ".png"), pixels)

    # Names consumed by the current mesh-viewer texture loader.
    write_png(output / "diffuse.png", maps["base_color"])
    write_png(output / "glossiness.png", 255.0 - maps["roughness"])
    # PBR F0: dielectrics have a neutral ~4% reflection, while metals inherit
    # their colored reflectance from the base color.  The previous grayscale
    # conversion discarded this physically important metal tint.
    metallic = np.clip(maps["metallic"] / 255.0, 0.0, 1.0)[:, :, None]
    dielectric_f0 = np.full_like(maps["base_color"], 0.04 * 255.0)
    specular_color = dielectric_f0 * (1.0 - metallic) + maps["base_color"] * metallic
    write_png(output / "specular.png", specular_color)
    (output / "material.json").write_text(
        json.dumps(metadata, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def parse_args():
    parser = argparse.ArgumentParser(description="Generate a tileable procedural PBR material")
    parser.add_argument("--output", type=Path, help="Output folder (default: textures/generated_<seed>)")
    parser.add_argument("--size", type=int, default=1024, help="Square texture size in pixels")
    parser.add_argument("--seed", type=int, help="Seed for reproducible output")
    parser.add_argument("--preset", choices=["random"] + sorted(PRESETS),
                        help="Explicit material preset; overrides the type inferred from --prompt")
    parser.add_argument("--prompt", help="Chinese or English procedural material description")
    parser.add_argument("--pattern", choices=["none"] + sorted(PATTERN_KEYWORDS),
                        help="Explicit pattern; overrides the pattern inferred from --prompt")
    return parser.parse_args()


def main():
    args = parse_args()
    if args.size < 32 or args.size > 8192:
        raise SystemExit("--size must be between 32 and 8192")

    controls = parse_prompt(args.prompt)
    if args.pattern is not None:
        controls["pattern"] = args.pattern

    # A prompt gets a stable default seed, while --seed can still request a variation.
    prompt_seed = None
    if args.prompt:
        digest = hashlib.sha256(args.prompt.encode("utf-8")).digest()
        prompt_seed = struct.unpack(">I", digest[:4])[0] & 0x7FFFFFFF
    seed = args.seed if args.seed is not None else (
        prompt_seed if prompt_seed is not None else int(np.random.randint(0, 2 ** 31 - 1)))
    rng = np.random.RandomState(seed)
    if args.preset and args.preset != "random":
        preset = args.preset
    elif controls.get("preset"):
        preset = controls["preset"]
    else:
        preset = rng.choice(sorted(PRESETS))
    output = args.output or Path("textures") / ("generated_%d" % seed)

    maps = make_material(rng, args.size, preset, controls)
    metadata = {
        "seed": seed, "preset": preset, "size": args.size, "tileable": True,
        "prompt": args.prompt or "", "controls": controls,
    }
    save_material(output, maps, metadata)
    print("Generated %s PBR material in %s (seed=%d)" % (preset, output, seed))


if __name__ == "__main__":
    main()
