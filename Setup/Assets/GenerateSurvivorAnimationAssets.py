"""Connect imported L4D2 survivor FBX clips to character-specific animation graphs."""

import json
from pathlib import Path


CONTENT = Path(__file__).resolve().parents[2] / "ZombieEscape" / "Content"
TEMPLATE = CONTENT / "Animations" / "Survivor"
CHARACTERS = ("Coach", "Rochelle", "Ellis")
BLENDSPACES = (
    "SurvivorLocomotion",
    "SurvivorCrouchLocomotion",
    "SurvivorPistolLocomotion",
    "SurvivorPistolCrouchLocomotion",
    "SurvivorSMGLocomotion",
    "SurvivorMeleeLocomotion",
    "SurvivorMeleeCrouchLocomotion",
    "SurvivorItemLocomotion",
    "SurvivorItemCrouchLocomotion",
)


def clip(character, weapon, stem):
    directory = CONTENT / "FBX" / f"{character}_{weapon}"
    matches = [path for path in directory.glob("*.anim.bin")
               if path.name.lower().startswith(f"{character}_{weapon}_{stem}".lower())]
    if len(matches) != 1:
        raise ValueError(f"Expected one {character} {weapon} {stem} clip, got {matches}")
    return matches[0].relative_to(CONTENT).as_posix()


def clips(character, weapon):
    directory = CONTENT / "FBX" / f"{character}_{weapon}"
    names = [path.name for path in directory.glob("*.anim.bin")]

    def exact(suffix):
        matches = [name for name in names if name.lower().endswith(suffix.lower() + ".anim.bin")]
        if len(matches) > 1:
            matches = [name for name in matches if not any(
                marker in name.lower() for marker in ("calmwalk", "calmrun", "crouchwalk", "limpwalk", "limprun"))]
        if len(matches) != 1:
            raise ValueError(f"Expected one {character} {weapon} {suffix} clip, got {matches}")
        return f"FBX/{character}_{weapon}/{matches[0]}"

    return {
        "Idle": exact(f"Idle_Standing_{weapon}"),
        "Walk": exact(f"Walk_{weapon}_N"),
        "Run": exact(f"Run_{weapon}_N"),
        "CrouchIdle": exact(f"Idle_Crouching_{weapon}"),
        "CrouchWalk": exact(f"CrouchWalk_{weapon}_N"),
    }


def generate(character):
    output = TEMPLATE / character
    output.mkdir(exist_ok=True)
    mesh = f"FBX/{character}_Pistol/{character}_Pistol.fbx.bin"
    if not (CONTENT / mesh).is_file():
        raise FileNotFoundError(mesh)
    pistol, smg, rifle = (clips(character, weapon) for weapon in ("Pistol", "SMG", "Rifle"))
    def imported(name):
        path = f"FBX/{character}_Pistol/{character}_{name}.anim.bin"
        if not (CONTENT / path).is_file():
            raise FileNotFoundError(path)
        return path
    melee = {
        "Idle": imported("MeleeIdle"),
        "Walk": imported("MeleeWalk"),
        "Run": imported("MeleeRun"),
        "CrouchIdle": imported("MeleeCrouchIdle"),
        "CrouchWalk": imported("MeleeCrouchWalk"),
    }
    families = {
        "SurvivorLocomotion": rifle,
        "SurvivorCrouchLocomotion": rifle,
        "SurvivorPistolLocomotion": pistol,
        "SurvivorPistolCrouchLocomotion": pistol,
        "SurvivorSMGLocomotion": smg,
        # The supplied FBX sets contain no melee or item animation stacks; melee SMD clips are imported separately.
        "SurvivorMeleeLocomotion": melee,
        "SurvivorMeleeCrouchLocomotion": melee,
        "SurvivorItemLocomotion": pistol,
        "SurvivorItemCrouchLocomotion": pistol,
    }
    for name in BLENDSPACES:
        source = TEMPLATE / f"{name}.blendspace"
        data = json.loads(source.read_text(encoding="utf-8"))
        data["PreviewMesh"] = mesh
        family = families[name]
        for sample in data["Samples"]:
            old = Path(sample["Animation"]).stem.removesuffix(".anim")
            key = old.removeprefix("Survivor_Nick_")
            for prefix in ("Pistol_", "SMG_", "Melee_", "Item_"):
                key = key.removeprefix(prefix)
            if key not in family:
                raise ValueError(f"Unknown sample: {sample['Animation']}")
            sample["Animation"] = family[key]
        (output / source.name).write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")

    graph = json.loads((TEMPLATE / "SurvivorAnimGraph.animblueprint").read_text(encoding="utf-8"))
    graph["PreviewMeshPath"] = mesh
    for subgraph in graph["Graphs"]:
        for node in subgraph["Nodes"]:
            path = node.get("BlendSpacePath", "")
            if path:
                node["BlendSpacePath"] = f"Animations/Survivor/{character}/{Path(path).name}"
            path = node.get("SequencePath", "")
            if path.endswith("_Jump.anim.bin"):
                node["SequencePath"] = clip(character, "Pistol", "Jump_Pistol_01_Jump_Center_Pistol")
            elif path.endswith("_Downed.anim.bin"):
                node["SequencePath"] = imported("Downed")
            elif path.endswith("_Dead.anim.bin"):
                node["SequencePath"] = pistol["CrouchIdle"]
    (output / "SurvivorAnimGraph.animblueprint").write_text(
        json.dumps(graph, indent=2) + "\n", encoding="utf-8")

    for weapon, clip_name in (("Katana", "KatanaSwing"), ("Axe", "AxeSwing")):
        montage = json.loads((TEMPLATE / "Swing.animmontage").read_text(encoding="utf-8"))
        montage["Sequence"] = imported(clip_name)
        montage["PreviewMesh"] = mesh
        (output / f"Swing_{weapon}.animmontage").write_text(
            json.dumps(montage, indent=2) + "\n", encoding="utf-8")


for survivor in CHARACTERS:
    generate(survivor)
