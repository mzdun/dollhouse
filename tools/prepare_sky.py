#!/usr/bin/env python3
# Copyright (c) 2026 Marcin Zdun
# This code is licensed under MIT license (see LICENSE for details)

"""
Turns an equirectangular Radiance HDR image into the sky of the scene
shader: a cube map, whose mip levels are the reflections of surfaces of a
growing roughness, and the spherical harmonics of the light it casts on a
diffuse surface.

    python tools/prepare_sky.py <image.hdr> <output.bin> [<rotation-in-deg>]

The rotation turns the image about the vertical axis (+Y), 0 by default.
Unturned, the middle of the image lies along -Z, behind a model seen from
its front. A positive angle turns the image from +Z towards +X,
counter-clockwise seen from above, as the yaw of the sun in Inspector does,
and brings the part of the image that many degrees to the right of its
middle behind the model; a negative angle, the part to the left of it.

Needs numpy.

The radiance is scaled so its average over the whole sphere is 1; the scene
multiplies it by the ambient illuminance / pi, so a sky of 1 everywhere
lights a surface as the old, uniform ambient light did.

The output, little-endian (read by pyxel::read_sky_map):

    char[4]   "SKY1"
    u32       size of the faces of the first level
    u32       levels
    f32       the median luminance, by solid angle: what most of the sky
              is like, without the few bright lights, which make up most
              of the average; the background is shown relative to it
    f32[9][4] the irradiance, as spherical harmonics: the coefficients of
              the real basis, in the order 00, 1-1, 10, 11, 2-2, 2-1, 20,
              21, 22, with the convolution with the cosine in them; RGB and
              a 0
    u32[]     the texels as R11G11B10_UFLOAT (red in the low bits), level
              by level, face by face (+X, -X, +Y, -Y, +Z, -Z, as the cube
              maps of D3D and Vulkan have them), row by row; level n is
              size >> n wide, and is the reflection of a surface of a
              perceptual roughness n / (levels - 1)
"""

import math
import struct
import sys
import time

import numpy as np

SIZE = 512
LEVELS = 6
# the cube the levels are filtered from, and its pyramid
SOURCE_SIZE = 512
SAMPLES = 512


def read_hdr(path):
    with open(path, "rb") as file:
        data = file.read()
    offset = 0

    def line():
        nonlocal offset
        end = data.index(b"\n", offset)
        text = data[offset:end].decode("ascii", "replace")
        offset = end + 1
        return text

    if not line().startswith("#?"):
        raise ValueError(f"{path}: not a Radiance HDR file")
    while True:
        text = line()
        if text == "":
            break
        if text.startswith("FORMAT=") and text != "FORMAT=32-bit_rle_rgbe":
            raise ValueError(f"{path}: {text} is not supported")
    sizes = line().split()
    if len(sizes) != 4 or sizes[0] != "-Y" or sizes[2] != "+X":
        raise ValueError(f"{path}: {' '.join(sizes)} is not supported")
    height, width = int(sizes[1]), int(sizes[3])

    rgbe = np.empty((height, width, 4), dtype=np.uint8)
    for row in range(height):
        if (
            data[offset] != 2
            or data[offset + 1] != 2
            or (data[offset + 2] << 8 | data[offset + 3]) != width
        ):
            raise ValueError(
                f"{path}: only the run-length encoded scanlines are supported"
            )
        offset += 4
        for channel in range(4):
            target = rgbe[row, :, channel]
            column = 0
            while column < width:
                count = data[offset]
                offset += 1
                if count > 128:
                    count -= 128
                    target[column : column + count] = data[offset]
                    offset += 1
                else:
                    target[column : column + count] = np.frombuffer(
                        data, np.uint8, count, offset
                    )
                    offset += count
                column += count

    exponent = rgbe[:, :, 3].astype(np.int32)
    scale = np.where(exponent == 0, 0.0, np.ldexp(1.0, exponent - 136))
    return (rgbe[:, :, :3].astype(np.float64) + 0.5) * scale[:, :, None]


def face_directions(size):
    """Unit directions of the texel centres of the six faces, (6, size, size, 3)."""
    coords = (np.arange(size) + 0.5) / size * 2.0 - 1.0
    t, s = np.meshgrid(coords, coords, indexing="ij")
    one = np.ones_like(s)
    faces = [
        (one, -t, -s),  # +X
        (-one, -t, s),  # -X
        (s, one, t),  # +Y
        (s, -one, -t),  # -Y
        (s, -t, one),  # +Z
        (-s, -t, -one),  # -Z
    ]
    result = np.stack([np.stack(face, axis=-1) for face in faces])
    return result / np.linalg.norm(result, axis=-1, keepdims=True)


def texel_solid_angles(size):
    coords = (np.arange(size) + 0.5) / size * 2.0 - 1.0
    t, s = np.meshgrid(coords, coords, indexing="ij")
    angle = (2.0 / size) ** 2 / (1.0 + s * s + t * t) ** 1.5
    return np.broadcast_to(angle, (6, size, size))


def sample_equirect(image, directions):
    height, width, _ = image.shape
    x, y, z = directions[..., 0], directions[..., 1], directions[..., 2]
    u = 0.5 + np.arctan2(x, -z) / (2.0 * math.pi)
    v = np.arccos(np.clip(y, -1.0, 1.0)) / math.pi
    fx = u * width - 0.5
    fy = np.clip(v * height - 0.5, 0.0, height - 1.0)
    x0 = np.floor(fx).astype(np.int64)
    y0 = np.floor(fy).astype(np.int64)
    ax = (fx - x0)[..., None]
    ay = (fy - y0)[..., None]
    x1 = (x0 + 1) % width
    x0 %= width
    y1 = np.minimum(y0 + 1, height - 1)
    top = image[y0, x0] * (1 - ax) + image[y0, x1] * ax
    bottom = image[y1, x0] * (1 - ax) + image[y1, x1] * ax
    return top * (1 - ay) + bottom * ay


def downsample(cube):
    faces, size, _, channels = cube.shape
    return cube.reshape(faces, size // 2, 2, size // 2, 2, channels).mean(axis=(2, 4))


def sample_cube(pyramid, directions, lod):
    """Bilinear within a face (no filtering across the seams), linear between levels."""
    x, y, z = directions[:, 0], directions[:, 1], directions[:, 2]
    ax, ay, az = np.abs(x), np.abs(y), np.abs(z)
    face = np.where(
        (ax >= ay) & (ax >= az),
        np.where(x > 0, 0, 1),
        np.where(ay >= az, np.where(y > 0, 2, 3), np.where(z > 0, 4, 5)),
    )
    major = np.choose(face, [ax, ax, ay, ay, az, az])
    sc = np.choose(face, [-z, z, x, x, x, -x]) / major
    tc = np.choose(face, [-y, -y, z, -z, -y, -y]) / major
    s = (sc + 1.0) * 0.5
    t = (tc + 1.0) * 0.5

    lod = np.clip(lod, 0.0, len(pyramid) - 1.0)
    low = np.floor(lod).astype(np.int64)
    result = np.zeros((directions.shape[0], 3))
    for level in np.unique(low):
        chosen = low == level
        fraction = (lod[chosen] - level)[:, None]
        here = bilinear_at(pyramid, level, face[chosen], s[chosen], t[chosen])
        if level + 1 < len(pyramid):
            above = bilinear_at(pyramid, level + 1, face[chosen], s[chosen], t[chosen])
            here = here * (1 - fraction) + above * fraction
        result[chosen] = here
    return result


def bilinear_at(pyramid, level, face, s, t):
    cube = pyramid[level]
    size = cube.shape[1]
    fs = np.clip(s * size - 0.5, 0.0, size - 1.0)
    ft = np.clip(t * size - 0.5, 0.0, size - 1.0)
    s0 = np.floor(fs).astype(np.int64)
    t0 = np.floor(ft).astype(np.int64)
    s1 = np.minimum(s0 + 1, size - 1)
    t1 = np.minimum(t0 + 1, size - 1)
    a = (fs - s0)[:, None]
    b = (ft - t0)[:, None]
    top = cube[face, t0, s0] * (1 - a) + cube[face, t0, s1] * a
    bottom = cube[face, t1, s0] * (1 - a) + cube[face, t1, s1] * a
    return top * (1 - b) + bottom * b


def hammersley(count):
    index = np.arange(count, dtype=np.uint32)
    bits = index.copy()
    bits = ((bits << 16) | (bits >> 16)) & 0xFFFFFFFF
    bits = ((bits & 0x55555555) << 1) | ((bits & 0xAAAAAAAA) >> 1)
    bits = ((bits & 0x33333333) << 2) | ((bits & 0xCCCCCCCC) >> 2)
    bits = ((bits & 0x0F0F0F0F) << 4) | ((bits & 0xF0F0F0F0) >> 4)
    bits = ((bits & 0x00FF00FF) << 8) | ((bits & 0xFF00FF00) >> 8)
    return index / count, bits.astype(np.float64) / 2.0**32


def prefilter(pyramid, size, roughness):
    """The GGX lobe of `roughness` around each texel, with N = V = R (the split sum)."""
    normals = face_directions(size).reshape(-1, 3)
    alpha = roughness * roughness
    alpha2 = alpha * alpha
    # a tangent frame for each normal
    up = np.where(np.abs(normals[:, 2:3]) < 0.999, [[0.0, 0.0, 1.0]], [[1.0, 0.0, 0.0]])
    tangent = np.cross(up, normals)
    tangent /= np.linalg.norm(tangent, axis=1, keepdims=True)
    bitangent = np.cross(normals, tangent)

    source_texel = 4.0 * math.pi / (6.0 * SOURCE_SIZE * SOURCE_SIZE)
    total = np.zeros((normals.shape[0], 3))
    weight = np.zeros((normals.shape[0], 1))
    for u1, u2 in zip(*hammersley(SAMPLES)):
        phi = 2.0 * math.pi * u1
        cos_theta = math.sqrt((1.0 - u2) / (1.0 + (alpha2 - 1.0) * u2))
        sin_theta = math.sqrt(1.0 - cos_theta * cos_theta)
        half = (
            tangent * (sin_theta * math.cos(phi))
            + bitangent * (sin_theta * math.sin(phi))
            + normals * cos_theta
        )
        # N = V: the light comes from the mirror of the normal over the half vector
        light = 2.0 * cos_theta * half - normals
        n_dot_l = 2.0 * cos_theta * cos_theta - 1.0
        if n_dot_l <= 0.0:
            continue
        # pdf of the light direction, with N = V = H's partner: D / 4
        d = alpha2 / (math.pi * (cos_theta * cos_theta * (alpha2 - 1.0) + 1.0) ** 2)
        sample_angle = 4.0 / (SAMPLES * d)
        lod = np.full(
            normals.shape[0], 0.5 * math.log2(sample_angle / source_texel) + 1.0
        )
        total += sample_cube(pyramid, light, lod) * n_dot_l
        weight += n_dot_l
    return (total / weight).reshape(6, size, size, 3)


def irradiance_harmonics(cube):
    size = cube.shape[1]
    directions = face_directions(size).reshape(-1, 3)
    angles = texel_solid_angles(size).reshape(-1, 1)
    radiance = cube.reshape(-1, 3)
    x, y, z = directions[:, 0], directions[:, 1], directions[:, 2]
    basis = [
        0.282095 * np.ones_like(x),
        0.488603 * y,
        0.488603 * z,
        0.488603 * x,
        1.092548 * x * y,
        1.092548 * y * z,
        0.315392 * (3.0 * z * z - 1.0),
        1.092548 * x * z,
        0.546274 * (x * x - y * y),
    ]
    # the convolution with the cosine, per band
    bands = [math.pi] + [2.0 * math.pi / 3.0] * 3 + [math.pi / 4.0] * 5
    return [
        band * (radiance * (function[:, None] * angles)).sum(axis=0)
        for band, function in zip(bands, basis)
    ]


def weighted_median(values, weights):
    order = np.argsort(values, axis=None)
    flat = values.ravel()[order]
    cumulative = np.cumsum(np.broadcast_to(weights, values.shape).ravel()[order])
    return float(flat[np.searchsorted(cumulative, cumulative[-1] * 0.5)])


def pack_r11g11b10(colors):
    half = (
        np.clip(colors, 0.0, 60000.0)
        .astype(np.float16)
        .view(np.uint16)
        .astype(np.uint32)
    )
    red = (half[..., 0] + 0x8) >> 4
    green = (half[..., 1] + 0x8) >> 4
    blue = (half[..., 2] + 0x10) >> 5
    return (red & 0x7FF) | ((green & 0x7FF) << 11) | ((blue & 0x3FF) << 22)


def turned(directions, degrees):
    """Where the unturned image is looked up, for `directions` of the sky
    turned by `degrees` about +Y, from +Z towards +X."""
    angle = math.radians(degrees)
    cos, sin = math.cos(angle), math.sin(angle)
    x, y, z = directions[..., 0], directions[..., 1], directions[..., 2]
    return np.stack([x * cos - z * sin, y, x * sin + z * cos], axis=-1)


def main():
    if len(sys.argv) not in (3, 4):
        print("\n\n".join(__doc__.strip().split("\n\n")[1:3]), file=sys.stderr)
        return 2
    try:
        rotation = float(sys.argv[3]) if len(sys.argv) == 4 else 0.0
    except ValueError:
        print(f"{sys.argv[3]}: not a number of degrees", file=sys.stderr)
        return 2
    started = time.monotonic()

    def took():
        return f"({time.monotonic() - started:.1f} s)"

    image = read_hdr(sys.argv[1])
    print(f"read {image.shape[1]}x{image.shape[0]}, peak {image.max():.1f} {took()}")

    # twice the resolution of the source cube, averaged down, so the
    # equirectangular image is not undersampled
    directions = turned(face_directions(SOURCE_SIZE * 2), rotation)
    cube = downsample(sample_equirect(image, directions))
    del directions
    del image

    # the average radiance over the sphere, by luminance, becomes 1
    angles = texel_solid_angles(SOURCE_SIZE)[..., None]
    luminance = cube @ np.array([0.2126, 0.7152, 0.0722])
    average = float((luminance[..., None] * angles).sum() / (4.0 * math.pi))
    cube /= average
    print(f"average radiance {average:.4f}, peak after scaling {cube.max():.1f}")
    median = weighted_median(luminance / average, angles[..., 0])
    print(f"median luminance {median:.4f}")

    pyramid = [cube]
    while pyramid[-1].shape[1] > 1:
        pyramid.append(downsample(pyramid[-1]))

    levels = []
    for level in range(LEVELS):
        size = SIZE >> level
        roughness = level / (LEVELS - 1)
        if level == 0:
            # the mirror: the source, averaged down to the size
            filtered = pyramid[int(math.log2(SOURCE_SIZE // SIZE))]
        else:
            filtered = prefilter(pyramid, size, roughness)
        levels.append(filtered)
        print(f"level {level}: {size}x{size}, roughness {roughness:.2f} {took()}")

    harmonics = irradiance_harmonics(pyramid[int(math.log2(SOURCE_SIZE // 64))])
    print(
        "irradiance DC:",
        " ".join(f"{value:.4f}" for value in harmonics[0] * 0.282095),
        "(pi on average)",
    )

    with open(sys.argv[2], "wb") as file:
        file.write(b"SKY1")
        file.write(struct.pack("<IIf", SIZE, LEVELS, median))
        for coefficient in harmonics:
            file.write(struct.pack("<4f", *coefficient, 0.0))
        for filtered in levels:
            file.write(pack_r11g11b10(filtered).astype("<u4").tobytes())
    print(f"wrote {sys.argv[2]} {took()}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
