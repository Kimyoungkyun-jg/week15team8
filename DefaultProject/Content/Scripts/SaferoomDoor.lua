-- 세이프룸 철문: 가까이 가서 E 키를 누르면 열리고, 다시 누르면 닫힌다.
-- 문 액터의 원점은 경첩이고, Yaw만 돌린다(충돌도 함께 돈다).
-- 액터 이름에 설정을 담는다: SafeDoor<번호>_c<닫힌 Yaw>_o<열린 Yaw>_s<처음에 열림 0|1>
--   예) SafeDoor0_c-90.0_o0.0_s0  → 닫힌 채로 시작, 열면 Yaw 0
-- 맵 생성기(make_l4dcity*.py)가 이름과 위치를 만든다.

local USE_KEY = "E"
local USE_RANGE = 2.2   -- 문 가운데에서 이 거리(m) 안에 있어야 쓸 수 있다
local DOOR_HALF = 0.7   -- 경첩에서 문 가운데까지(m)
local SPEED = 220.0     -- 회전 속도(도/초)

local closedYaw, openYaw, curYaw, targetYaw, hinge, pawn

local function setYaw(yaw)
    local r = obj.Rotation
    r.yaw = yaw
    obj.Rotation = r
end

function BeginPlay()
    local c, o, s = string.match(obj.Name, "_c(%-?[%d%.]+)_o(%-?[%d%.]+)_s(%d)")
    if not c then
        print("[SaferoomDoor] 이름에서 설정을 못 읽음: " .. obj.Name)
        return
    end
    closedYaw = tonumber(c)
    openYaw = tonumber(o)
    curYaw = (s == "1") and openYaw or closedYaw
    targetYaw = curYaw
    hinge = obj.Location
    setYaw(curYaw)
end

local function playerInRange()
    if not pawn or not pawn:IsValid() then pawn = GetPlayerPawn() end
    if not pawn then return false end
    local a = math.rad(closedYaw)
    local cx = hinge.x + math.cos(a) * DOOR_HALF
    local cy = hinge.y + math.sin(a) * DOOR_HALF
    local p = pawn.Location
    local dx, dy = p.x - cx, p.y - cy
    return dx * dx + dy * dy < USE_RANGE * USE_RANGE and math.abs(p.z - hinge.z) < 2.5
end

function Tick(dt)
    if not closedYaw then return end

    if IsKeyPressed(USE_KEY) and playerInRange() then
        if targetYaw == openYaw then targetYaw = closedYaw else targetYaw = openYaw end
    end

    if curYaw ~= targetYaw then
        local step = SPEED * dt
        local d = targetYaw - curYaw
        if math.abs(d) <= step then curYaw = targetYaw
        elseif d > 0 then curYaw = curYaw + step
        else curYaw = curYaw - step end
        setYaw(curYaw)
    end
end
