# L4DCity2.scene에 헬기 피날레 액터를 놓는다 (다시 실행하면 같은 이름 액터를 지우고 새로 놓는다).
#   FinaleRadio        AHeliFinaleRadio  중앙 석상 동쪽 받침 위 무전기
#   EscapeHeli         ASkeletalMeshActor 헬기 (게임에서는 도착 전까지 숨김). 위치 = 광장 위 정지 지점
#   FinaleCam_A/B      ACameraActor      탈출 컷씬 카메라
#   HeliEscapeZone     ASaferoomVolume   탈출 영역 (bEndSaferoom = false, 통계 → 로비)
#   FinaleHordeSpawn_* AActor            좀비 무리가 나오는 도로 지점
# 사용: python place_heli_finale.py <L4DCity2.scene>
import json, math, sys, copy

PATH = sys.argv[1]
HOVER = (77.5, 73.0, 7.0)
HORDE_POINTS = [(42.0, 58.0, 0.1), (42.0, 86.0, 0.1), (62.0, 103.0, 0.1), (96.0, 103.0, 0.1),
                (122.0, 61.0, 0.1), (130.0, 66.0, 0.1)]

with open(PATH, "rb") as f: scene = json.loads(f.read())
actors = scene["World"]["PersistentLevel"]["Actors"]
NAMES = {"FinaleRadio", "EscapeHeli", "FinaleCam_A", "FinaleCam_B", "HeliEscapeZone"}
actors[:] = [a for a in actors if a["Name"] not in NAMES and not a["Name"].startswith("FinaleHordeSpawn")]

def xform(loc, rot=(0.0, 0.0, 0.0), scale=1.0):
    return {"Location": {"X": loc[0], "Y": loc[1], "Z": loc[2]},
            "Rotation": {"Pitch": rot[0], "Roll": rot[2], "Yaw": rot[1]},
            "Scale": {"X": scale, "Y": scale, "Z": scale}}

def scene_root(loc, rot=(0.0, 0.0, 0.0)):
    return {"Class": "USceneComponent", "DefaultSubobjectName": "DefaultSceneRoot", "Name": "DefaultSceneRoot",
            "Parent": "", "Properties": {"AttachSocketName": "", "Transform": xform(loc, rot),
            "bAutoActivate": True, "bHiddenInGame": False, "bVisible": True}}

def body(enabled, object_type, block=True):
    resp = "Block" if block else "Ignore"
    return {"AngularDamping": 0.05000000074505806, "CollisionEnabled": enabled,
            "CollisionResponses": {k: resp for k in ["Camera", "Destructible", "Pawn", "PhysicsBody", "Vehicle",
                                                     "Visibility", "Weapon", "WorldDynamic", "WorldStatic"]},
            "LinearDamping": 0.009999999776482582, "MassInKgOverride": 0.0, "ObjectType": object_type,
            "bEnableGravity": True, "bSimulatePhysics": False, "bUseTriangleMesh": False}

# ---- 무전기: 석상 받침 동쪽 계단(높이 0.95) 위, 정면이 동쪽(+X) ----
radio_mesh = {"Class": "UStaticMeshComponent", "DefaultSubobjectName": "UStaticMeshComponent",
    "Name": "UStaticMeshComponent",
    "OverrideMaterials": [{}, {"Asset": "Materials/Props/M_MilitaryRadio.material"}],
    "Parent": "DefaultSceneRoot",
    "Properties": {"AttachSocketName": "", "BodyInstance": body("QueryAndPhysics", "WorldStatic"),
        "StaticMesh": "Meshes/Props/MilitaryRadio/MilitaryRadio.obj", "Transform": xform((0.0, 0.0, 0.0), scale=1.0),
        "bAutoActivate": True, "bCanEverAffectNavigation": False, "bCastShadow": True,
        "bGenerateOverlapEvents": True, "bHiddenInGame": False, "bReceiveShadow": True,
        "bReceivesDecals": True, "bUseComplexAsSimpleCollision": False, "bVisible": True}}
actors.append({"Class": "AHeliFinaleRadio", "Components": [scene_root((80.3, 73.0, 0.95)), radio_mesh],
    "Name": "FinaleRadio", "ParentActor": "", "ParentComponent": "",
    "Properties": {"ScriptPath": "", "bActorEnableCollision": True, "bReplicates": True},
    "RootComponentName": "DefaultSceneRoot"})

# ---- 헬기 ----
heli_mesh = {"BonePose": [], "Class": "USkeletalMeshComponent", "DefaultSubobjectName": "USkeletalMeshComponent",
    "Name": "USkeletalMeshComponent", "OverrideMaterials": [], "Parent": "DefaultSceneRoot",
    "Properties": {"AnimBlueprintPath": "", "AnimInstance": None, "AttachSocketName": "",
        "BlendSpaceInput": 0.0, "BlendSpaceInputY": 0.0, "BodyInstance": body("NoCollision", "PhysicsBody", False),
        "SkeletalMesh": "FBX/Heli_Mi17/Heli_Mi17.fbx.bin", "Transform": xform((0.0, 0.0, 0.0), scale=0.01),
        "bAutoActivate": True, "bCastShadow": True, "bGenerateOverlapEvents": False, "bHiddenInGame": False,
        "bReceiveShadow": True, "bReceivesDecals": False, "bStartRagdollOnBeginPlay": False, "bVisible": True},
    "SingleAnimation": {"Asset": "FBX/Heli_Mi17/Heli_Mi17.anim.bin", "Looping": True, "PlayRate": 1.0}}
actors.append({"Class": "ASkeletalMeshActor", "Components": [scene_root(HOVER, (0.0, -180.0, 0.0)), heli_mesh],
    "Name": "EscapeHeli", "ParentActor": "", "ParentComponent": "",
    "Properties": {"ScriptPath": "", "bActorEnableCollision": False}, "RootComponentName": "DefaultSceneRoot"})

# ---- 컷씬 카메라 (시작 위치. 시퀀스가 매 프레임 덮어쓴다) ----
def camera(name, loc, target):
    dx, dy, dz = (target[i] - loc[i] for i in range(3))
    pitch = math.degrees(math.atan2(-dz, math.hypot(dx, dy)))   # 이 엔진은 Pitch +가 아래
    yaw = math.degrees(math.atan2(dy, dx))
    return {"Class": "ACameraActor", "Name": name, "ParentActor": "", "ParentComponent": "",
        "RootComponentName": "CameraComponent", "Properties": {"bReplicates": False},
        "Components": [{"Class": "UCameraComponent", "DefaultSubobjectName": "CameraComponent",
            "Name": "CameraComponent", "Parent": "", "Properties": {"Transform": xform(loc, (pitch, yaw, 0.0)),
            "bExternalInputManaged": True}}]}
actors.append(camera("FinaleCam_A", (60.0, 58.0, 1.7), (HOVER[0], HOVER[1], HOVER[2] + 2.0)))
actors.append(camera("FinaleCam_B", (102.0, 96.0, 24.0), (HOVER[0], HOVER[1], 22.0)))

# ---- 탈출 영역: 기존 끝 세이프룸 볼륨을 복사해 피날레용으로 바꾼다 ----
end_room = next(a for a in actors if a["Class"] == "ASaferoomVolume")
zone = copy.deepcopy(end_room)
zone["Name"] = "HeliEscapeZone"
zone["Properties"].update({"BoxExtent": {"X": 8.0, "Y": 8.0, "Z": 3.0}, "NextMapPath": "Lobby",
                           "bCampaignFinale": True, "bEndSaferoom": False})
zone["Components"][0]["Properties"]["Transform"]["Location"] = {"X": 78.0, "Y": 73.0, "Z": 1.5}
actors.append(zone)

# ---- 좀비 무리 지점 ----
for i, p in enumerate(HORDE_POINTS):
    actors.append({"Class": "AActor", "Components": [scene_root(p)], "Name": "FinaleHordeSpawn_%d" % i,
        "ParentActor": "", "ParentComponent": "", "Properties": {"ScriptPath": "", "bActorEnableCollision": False},
        "RootComponentName": "DefaultSceneRoot"})

with open(PATH, "wb") as f: f.write(json.dumps(scene).encode())
print("actors:", len(actors))
