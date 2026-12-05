"""Import selected L4D2 SMD clips using an already imported pistol animation as rig reference."""

import itertools
import math
import struct
from pathlib import Path


CONTENT = Path(__file__).resolve().parents[2] / "ZombieEscape" / "Content"
SOURCE = Path.home() / "Downloads" / "L4D2_Survivors" / "L4D2_Survivors"
FRAME_RATE = 30


def read_string(data, offset):
    size, = struct.unpack_from("<i", data, offset)
    offset += 4
    return data[offset:offset + size].decode("utf-8"), offset + size


def write_string(value):
    encoded = value.encode("utf-8")
    return struct.pack("<i", len(encoded)) + encoded


def read_animation(path):
    data = path.read_bytes()
    magic, version = struct.unpack_from("<II", data)
    assert (magic, version) == (0x4D494E41, 5), path
    offset = 8
    name, offset = read_string(data, offset)
    preview, offset = read_string(data, offset)
    flags = data[offset:offset + 3]
    offset += 3
    rate, denominator, length, track_count, key_count = struct.unpack_from("<iifii", data, offset)
    offset += 20
    tracks = {}
    for _ in range(track_count):
        bone, offset = read_string(data, offset)
        positions = list(struct.iter_unpack("<fff", data[offset:offset + key_count * 12]))
        offset += key_count * 12
        rotations = list(struct.iter_unpack("<ffff", data[offset:offset + key_count * 16]))
        offset += key_count * 16
        scales = list(struct.iter_unpack("<fff", data[offset:offset + key_count * 12]))
        offset += key_count * 12
        tracks[bone] = (positions, rotations, scales)
    return preview, rate, denominator, tracks


def read_smd(path):
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    names = {}
    frames = []
    section = ""
    for line in lines:
        value = line.strip()
        if value in ("nodes", "skeleton", "triangles"):
            section = value
            continue
        if value == "end":
            section = ""
            continue
        if section == "nodes":
            parts = value.split('"')
            if len(parts) >= 2:
                names[int(parts[0])] = parts[1]
        elif section == "skeleton":
            if value.startswith("time "):
                frames.append({})
            elif frames and value:
                parts = value.split()
                if len(parts) == 7:
                    frames[-1][names[int(parts[0])]] = tuple(map(float, parts[1:]))
    assert frames and all(len(frame) == len(names) for frame in frames), path
    return frames


def multiply(a, b):
    x, y, z, w = a
    u, v, t, s = b
    return (w*u + x*s + y*t - z*v,
            w*v - x*t + y*s + z*u,
            w*t + x*v - y*u + z*s,
            w*s - x*u - y*v - z*t)


def inverse(q):
    x, y, z, w = q
    return (-x, -y, -z, w)


def smd_rotation(values, order):
    angles = values[3:]
    rotations = []
    for axis, angle in enumerate(angles):
        xyz = [0.0, 0.0, 0.0]
        xyz[axis] = math.sin(angle / 2)
        rotations.append((*xyz, math.cos(angle / 2)))
    q = (0.0, 0.0, 0.0, 1.0)
    for index in order:
        q = multiply(q, rotations[index])
    x, y, z, w = q
    return (-z, x, -y, w)


def orientation_error(a, b):
    return 1.0 - min(1.0, abs(sum(x*y for x, y in zip(a, b))))


def choose_rotation_mapping(bone, source_frames, reference_rotations):
    choices = []
    count = min(len(source_frames), len(reference_rotations))
    samples = range(0, count, max(1, count // 12))
    for order in itertools.permutations(range(3)):
        base = smd_rotation(source_frames[0][bone], order)
        for side in ("left", "right"):
            if side == "left":
                fix = multiply(reference_rotations[0], inverse(base))
                convert = lambda q: multiply(fix, q)
            else:
                fix = multiply(inverse(base), reference_rotations[0])
                convert = lambda q: multiply(q, fix)
            error = sum(orientation_error(convert(smd_rotation(source_frames[i][bone], order)), reference_rotations[i])
                        for i in samples) / len(samples)
            choices.append((error, order, side, fix))
    return min(choices, key=lambda choice: choice[0])


def import_clip(character, source_path, output_name, reference_frames, reference_tracks, preview):
    frames = read_smd(source_path)
    output = bytearray(struct.pack("<II", 0x4D494E41, 5))
    output += write_string(output_name)
    output += write_string(preview)
    output += bytes((0, 1, 1))  # Force Root Lock, first frame.
    output += struct.pack("<iifii", FRAME_RATE, 1, (len(frames) - 1) / FRAME_RATE,
                          len(reference_tracks), len(frames))
    worst_error = 0.0
    for bone, (base_positions, base_rotations, base_scales) in reference_tracks.items():
        output += write_string(bone)
        if bone in frames[0] and bone in reference_frames[0]:
            for frame in frames:
                x, y, z = frame[bone][:3]
                output += struct.pack("<fff", z * 0.0254, -x * 0.0254, y * 0.0254)
            error, order, side, fix = choose_rotation_mapping(bone, reference_frames, base_rotations)
            worst_error = max(worst_error, error)
            for frame in frames:
                q = smd_rotation(frame[bone], order)
                output += struct.pack("<ffff", *(multiply(fix, q) if side == "left" else multiply(q, fix)))
        else:
            output += struct.pack("<fff", *base_positions[0]) * len(frames)
            output += struct.pack("<ffff", *base_rotations[0]) * len(frames)
        output += struct.pack("<fff", *base_scales[0]) * len(frames)
    output += struct.pack("<ii", 0, 0)  # Empty notify tracks and events.
    if worst_error > 0.02:
        raise ValueError(f"{character} reference orientation mismatch: {worst_error:.3f}")
    target = CONTENT / "FBX" / f"{character}_Pistol" / f"{character}_{output_name}.anim.bin"
    target.write_bytes(output)
    print(f"{target.relative_to(CONTENT)}: {len(frames)} frames, error={worst_error:.5f}")


def main():
    sources = {
        "Downed": "Incapacitated/Pistol/Idle_Incap_Pistol.smd",
        "MeleeIdle": "Idle/FireAxe/Idle_Standing_axe.smd",
        "MeleeWalk": "Walk/FireAxe/Walk_axe/a_WalkN_Rifle.smd",
        "MeleeRun": "Run/FireAxe/Run_Axe/a_RunN_Rifle.smd",
        "MeleeCrouchIdle": "Crouch/FireAxe/Idle_Crouching_axe.smd",
        "MeleeCrouchWalk": "Crouch/FireAxe/CrouchWalk_axe/a_CrouchWalkN_Rifle.smd",
        "KatanaSwing": "Melee/Katana/katana_swing_w2e_idle.smd",
        "AxeSwing": "Melee/FireAxe/axe_swing_ne_w_idle.smd",
    }
    for character in ("Coach", "Rochelle", "Ellis"):
        base = SOURCE / character / "SMD"
        reference = base / ("Idle/Pistol/idle_injured_pistol.smd" if character == "Rochelle"
                            else "Idle/Pistol/Idle_Standing_pistol.smd")
        reference_name = "idle_injured_pistol" if character == "Rochelle" else "Idle_Standing_pistol"
        imported = CONTENT / "FBX" / f"{character}_Pistol" / f"{character}_Pistol_{reference_name}.anim.bin"
        _, rate, denominator, tracks = read_animation(imported)
        preview = f"FBX/{character}_Pistol/{character}_Pistol.fbx.bin"
        frames = read_smd(reference)
        assert rate == FRAME_RATE and denominator == 1 and len(frames) == len(next(iter(tracks.values()))[0])
        for name, relative in sources.items():
            if character == "Rochelle" and name == "MeleeIdle":
                relative = "Walk/FireAxe/Walk_Axe/a_WalkZero_Axe.smd"
            source = base / relative
            if not source.is_file():
                raise FileNotFoundError(source)
            import_clip(character, source, name, frames, tracks, preview)


if __name__ == "__main__":
    main()
