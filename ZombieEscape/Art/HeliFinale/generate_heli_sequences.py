# L4DCity2 헬기 피날레 기본 시퀀스 생성기.
#   Sequences/L4DCity2_HeliArrive.sequence  헬기 도착 (카메라 컷 없음, 플레이어는 계속 조작)
#   Sequences/L4DCity2_HeliEscape.sequence  탈출 컷씬 (카메라 컷 + 페이드)
# 에디터 시퀀서에서 열어 키를 고쳐도 된다. 다시 생성하면 덮어쓴다.
# 이 엔진의 FRotator는 Pitch +가 아래(기수 숙임)다 (FRotator::LookDirection).
# 사용: python generate_heli_sequences.py <Content 폴더>
import json, math, os, sys, hashlib

CONTENT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "..", "Content")
TICK = 24000
HOVER = (77.5, 73.0, 7.0)          # 광장 중앙 위 (헬기 원점 = 메인 로터 축 아래 지면)

def guid(name):
    return hashlib.md5(name.encode()).hexdigest().upper()

def look(frm, to):
    dx, dy, dz = (to[i] - frm[i] for i in range(3))
    return math.degrees(math.atan2(-dz, math.hypot(dx, dy))), math.degrees(math.atan2(dy, dx))

def channel(keys, interp=2):
    return {"Keys": [{"Time": int(round(t * TICK)), "Value": float(v), "Interp": interp, "TangentMode": 0,
                      "Arrive": 0.0, "Leave": 0.0} for t, v in keys]}

def transform_track(keys, end):
    # keys: [(t, (x,y,z), (pitch,yaw,roll))]
    chans = []
    for i in range(3): chans.append(channel([(t, p[i]) for t, p, r in keys]))
    for i in range(3): chans.append(channel([(t, r[i]) for t, p, r in keys]))
    for i in range(3): chans.append({"Keys": []})
    return {"Class": "UMovieScene3DTransformTrack", "EvalDisabled": False, "Sections": [
        {"Class": "UMovieScene3DTransformSection", "Active": True, "Completion": 0,
         "Start": 0, "End": int(end * TICK), "Channels": chans}]}

def sequence(length, bindings, tracks=None, camera_cuts=None):
    scene = {"TickResolution": [TICK, 1], "DisplayRate": [30, 1], "PlaybackStart": 0,
             "PlaybackEnd": int(length * TICK), "Bindings": [], "Tracks": tracks or []}
    refs = []
    for name, cls, track in bindings:
        g = guid(name)
        scene["Bindings"].append({"Guid": g, "Name": name, "Class": cls, "Tracks": [track]})
        refs.append({"Guid": g, "Actor": name})
    if camera_cuts:
        scene["CameraCutTrack"] = {"Class": "UMovieSceneCameraCutTrack", "EvalDisabled": False,
            "CanBlend": False, "BlendTime": 0.5, "Sections": [
                {"Class": "UMovieSceneCameraCutSection", "Active": True, "Completion": 0,
                 "Start": int(s * TICK), "End": int(e * TICK), "Channels": [], "Camera": guid(cam)}
                for cam, s, e in camera_cuts]}
    return {"Type": "LevelSequence", "MovieScene": scene, "BindingReferences": refs}

def write(name, data):
    path = os.path.join(CONTENT, "Sequences", name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f: json.dump(data, f, indent=2, ensure_ascii=False)
    print("wrote", path)

# ---- 도착: 동쪽 하늘에서 날아와 감속(기수 들기) 후 광장 위에 정지 ----
arrive_len = 14.0
arrive = [
    (0.0,  (297.5, 133.0, 75.0), (8.0, -165.0, 0.0)),
    (6.0,  (160.0, 96.0, 42.0),  (10.0, -168.0, -3.0)),
    (10.0, (96.0, 78.0, 16.0),   (-7.0, -176.0, 0.0)),
    (13.0, HOVER,                (0.0, -180.0, 0.0)),
    (14.0, HOVER,                (0.0, -180.0, 0.0)),
]
write("L4DCity2_HeliArrive.sequence",
      sequence(arrive_len, [("EscapeHeli", "ASkeletalMeshActor", transform_track(arrive, arrive_len))]))

# ---- 탈출: 떠오름 → 남서쪽으로 기수를 돌려 떠남. 카메라 2컷, 앞뒤 페이드 ----
escape_len = 12.0
d = (-math.cos(math.radians(30)), -0.5)   # 떠나는 방향 (Yaw -150)
def along(dist, z): return (HOVER[0] + d[0] * dist, HOVER[1] + d[1] * dist, z)
heli = [
    (0.0,  HOVER,           (0.0, -180.0, 0.0)),
    (2.5,  along(0, 13.0),  (0.0, -170.0, 0.0)),
    (5.0,  along(15, 22.0), (8.0, -155.0, 4.0)),
    (8.0,  along(60, 45.0), (12.0, -150.0, 0.0)),
    (12.0, along(200, 95.0),(12.0, -150.0, 0.0)),
]
def heli_at(t):
    for (t0, p0, _), (t1, p1, _) in zip(heli, heli[1:]):
        if t0 <= t <= t1:
            a = (t - t0) / (t1 - t0)
            return tuple(p0[i] + (p1[i] - p0[i]) * a for i in range(3))
    return heli[-1][1]

def tracking_camera(positions, times, aim_offset=(0, 0, 2.0)):
    keys = []
    for t, pos in zip(times, positions):
        target = tuple(heli_at(t)[i] + aim_offset[i] for i in range(3))
        pitch, yaw = look(pos, target)
        keys.append((t, pos, (pitch, yaw, 0.0)))
    return keys

# 컷 A: 광장 남서쪽 바닥에서 올려다보며 천천히 다가간다 (0~5초)
cam_a_times = [0.0, 2.5, 5.0]
cam_a_pos = [(60.0, 58.0, 1.7), (61.5, 59.5, 1.9), (63.0, 61.0, 2.1)]
# 컷 B: 광장 북동쪽 높은 곳에서 떠나는 헬기를 따라 본다 (5~12초)
cam_b_times = [5.0, 8.0, 12.0]
cam_b_pos = [(102.0, 96.0, 24.0), (101.0, 95.0, 25.0), (100.0, 94.0, 26.0)]

fade = {"Class": "UMovieSceneFadeTrack", "EvalDisabled": False, "Sections": [
    {"Class": "UMovieSceneFadeSection", "Active": True, "Completion": 0, "Start": 0, "End": int(escape_len * TICK),
     "Channels": [channel([(0.0, 1.0), (0.8, 0.0), (10.3, 0.0), (12.0, 1.0)], interp=0)],
     "FadeColor": [0.0, 0.0, 0.0, 1.0], "FadeAudio": False}]}

write("L4DCity2_HeliEscape.sequence", sequence(escape_len, [
    ("EscapeHeli", "ASkeletalMeshActor", transform_track(heli, escape_len)),
    ("FinaleCam_A", "ACameraActor", transform_track(tracking_camera(cam_a_pos, cam_a_times), escape_len)),
    ("FinaleCam_B", "ACameraActor", transform_track(tracking_camera(cam_b_pos, cam_b_times), escape_len)),
], tracks=[fade], camera_cuts=[("FinaleCam_A", 0.0, 5.0), ("FinaleCam_B", 5.0, escape_len)]))
