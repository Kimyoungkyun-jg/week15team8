"""Create animation graphs for the five imported special infected meshes."""

import json
import struct
from pathlib import Path


CONTENT = Path(__file__).resolve().parents[2] / "ZombieEscape" / "Content"
ANIMATIONS = CONTENT / "Animations"
CLIPS = {
    "Smoker": ("Idle_Upper_KNIFE", "a_Walk_Upper_KNIFEN", "a_RunN", "Melee_01", "Shoved_Forward", "deathpose_front"),
    "Hunter": ("Idle_Standing_01", "a_Walk_Upper_KnifeN", "a_RunN", "Melee_01", "Shoved_Forward", "Fall_Idle"),
    "Spitter": ("Standing_Idle", "a_WalkN", "a_RunN", "spitter_melee_01", "Shoved_Forward", "Standing_Idle"),
    "Charger": ("Idle_Upper_KNIFE", "a_WalkN", "a_RunN", "charger_melee_run_gest", "Shoved_Forward", "Idle_Upper_KNIFE"),
    "Tank": ("Idle", "a_WalkN", "a_RunN_4", "Attack_Moving", "Shoved_Forward", "Death"),
}
SPINE = {
    "Spitter": "bip_spine_0",
    "Charger": "bip_spine_0",
    "Tank": "ValveBiped.Bip01_Spine0",
}
MONTAGES = {
    "Smoker": (("TongueAntic", "tongue_attack_antic", "TongueFire", 0.55), ("TongueGrab", "tongue_attack_grab_survivor", "Grab", 0.5), ("TongueDrag", "tongue_attack_drag_survivor", "", 0), ("TongueRelease", "tongue_attack_to_idle", "Release", 0.5)),
    "Hunter": (("Pounce", "a_pounce_low_01", "PounceStart", 0.25), ("Land", "Lunge_Land_low_nav_01", "", 0), ("Pummel", "hunter_pummel", "PummelHit", 0.5)),
    "Spitter": (("Spit", "spitter_spitting", "SpitRelease", 0.55), ("Melee", "spitter_melee_01", "MeleeHit", 0.5)),
    "Charger": (("Charge", "a_charge", "ChargeStart", 0.2), ("Slam", "Charger_slam_ground", "SlamHit", 0.5), ("Pummel", "Charger_pummel", "PummelHit", 0.5)),
    "Tank": (("Melee", "a_HulkMeleeN", "MeleeHit", 0.5), ("ThrowRock", "a_HulkThrowN", "RockRelease", 0.65), ("Roar", "Idle_Rage", "Roar", 0.5)),
}


def clip(character, name):
    path = f"FBX/{character}_All/{character}_All_{name}.anim.bin"
    if not (CONTENT / path).is_file():
        raise FileNotFoundError(path)
    return path


def clip_duration(path):
    data = (CONTENT / path).read_bytes()
    if struct.unpack_from("<II", data) != (0x4D494E41, 5):
        raise ValueError(path)
    offset = 8
    for _ in range(2):
        size, = struct.unpack_from("<i", data, offset)
        offset += 4 + size
    length, = struct.unpack_from("<f", data, offset + 3 + 8)
    return length


def generate(character, names):
    mesh = f"FBX/{character}_All/{character}_All.fbx.bin"
    if not (CONTENT / mesh).is_file():
        raise FileNotFoundError(mesh)
    idle, walk, run, attack, hit, death = (clip(character, name) for name in names)
    blendspace = json.loads((ANIMATIONS / "zombie.blendspace").read_text(encoding="utf-8"))
    blendspace["PreviewMesh"] = mesh
    for sample, path in zip(blendspace["Samples"], (idle, walk, run)):
        sample["Animation"] = path
    (ANIMATIONS / f"{character}.blendspace").write_text(json.dumps(blendspace, indent=2) + "\n", encoding="utf-8")

    graph = json.loads((ANIMATIONS / "zombieanimgraph.animblueprint").read_text(encoding="utf-8"))
    graph["PreviewMeshPath"] = mesh
    old_clips = ["Skeleton_Attack", "Skeleton_Hit", "Skeleton_Death"]
    for subgraph in graph["Graphs"]:
        for node in subgraph["Nodes"]:
            if node.get("StartBoneName") == "ValveBiped.Bip01_Spine":
                node["StartBoneName"] = SPINE.get(character, "ValveBiped.Bip01_Spine")
            if node.get("BlendSpacePath") == "Animations/zombie.blendspace":
                node["BlendSpacePath"] = f"Animations/{character}.blendspace"
            old = node.get("SequencePath", "")
            for stem, replacement in zip(old_clips, (attack, hit, death)):
                if old.endswith(f"{stem}.anim.bin"):
                    node["SequencePath"] = replacement
    (ANIMATIONS / f"{character}.animblueprint").write_text(json.dumps(graph, indent=2) + "\n", encoding="utf-8")

    for label, stem, notify, phase in MONTAGES[character]:
        sequence = clip(character, stem)
        montage = {
            "Version": 1,
            "Sequence": sequence,
            "Slot": "UpperBody",
            "PlayRate": 1.0,
            "BlendInTime": 0.05,
            "BlendOutTime": 0.1,
            "Loop": label in ("TongueDrag", "Pummel"),
            "PreviewMesh": mesh,
            "Notifies": [{"Name": notify, "Time": round(clip_duration(sequence) * phase, 4)}] if notify else [],
        }
        (ANIMATIONS / f"{character}_{label}.animmontage").write_text(json.dumps(montage, indent=2) + "\n", encoding="utf-8")


for zombie, animations in CLIPS.items():
    generate(zombie, animations)
