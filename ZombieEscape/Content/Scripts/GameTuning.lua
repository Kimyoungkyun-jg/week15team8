-- 밸런스 수치표. 게임이 시작되면 읽고, 에디터 플레이 중 이 파일을 저장하면 0.5초 안에 다시 읽는다.
-- 단위: 길이 m, 속도 m/s, 시간 초. 비율은 1 = 100%.
-- 지운 줄은 C++ 기본값(GameTypes.h, ItemTable.cpp)을 쓴다. 모르는 이름(오타)은 로그에 경고가 뜬다.
-- 다시 읽어도 이미 만들어진 것에는 적용되지 않는 값: DefaultMaxHealth(다음 부활부터)

Tuning = {
    -- 이동
    MoveSpeed = 5.0,              -- 호스트가 적용하고 실제 이동속도를 클라이언트에 복제
    CrouchMoveSpeed = 1.5,
    JumpHeight = 1.0,
    CrouchSpreadBonus = 0.5,        -- 앉으면 탄퍼짐 * (1 - 0.5)
    LowHealthThreshold = 40,        -- 체력 + 임시 체력이 이보다 낮으면
    LowHealthSpeedScale = 0.7,      -- 이동 속도 70%
    ZombieHitSlowTime = 1.5,        -- 좀비에게 맞으면 이 시간 동안 (중첩 없이 갱신)
    ZombieHitSlowScale = 0.4,       -- 이동 속도 40% (저체력 감속과 곱한다)

    -- 체력
    DefaultMaxHealth = 100,
    TempHealthDecayPerSec = 1,
    TempHealthKeepHealth = 1,       -- 임시 체력이 남아 있으면 체력은 이 값까지만 깎인다
    FriendlyFireScale = 0.05,       -- 아군 사격 95% 감소 (라이플 한 발 1.7, 샷건 한 발 8)
    FallDamageMinSpeed = 8.0,       -- 낙하 피해 = (착지 속도 - 이 값) * FallDamagePerSpeed. 8 = 약 3.3m
    FallDamagePerSpeed = 10,

    -- 좀비
    ZombieMaxHealth = 100,
    ZombieAttackDamage = 5,
    ZombieDetectionRadius = 15,     -- 이 안의 생존자는 보지 않아도 알아챈다 (기척)
    ZombieSightRadius = 35,         -- 앞쪽 시야각 안에서 가리는 것 없이 보이면 알아챈다
    ZombieSightHalfAngleDeg = 75,   -- 시야 반각
    ZombieGunNoiseRadius = 40,      -- 총소리가 이 안의 좀비를 쏜 사람에게 끌어온다
    ZombieAggroMemory = 5,          -- 놓친 뒤에도 이만큼(초)은 마지막 대상을 쫓는다
    ZombieLoseRadius = 50,          -- 이보다 멀어지면 추적을 그만둔다
    ZombieAttackRadius = 1.2,
    ZombieChaseStopDistance = 0.9,  -- 이보다 가까우면 멈춘다 (공격 중에도 이 거리까지 따라간다)
    ZombieAttackCooldown = 1.5,
    ZombieWalkSpeed = 6.0,

    -- 빈사·부활
    DownedMaxHealth = 100,
    DownedDecayPerSec = 2,
    ReviveTime = 5,
    ReviveHealth = 1,
    ReviveTempHealth = 19,
    RespawnDelay = 10,

    -- 인벤토리
    SlotSwitchTime = 0.5,

    -- 밀치기
    ShoveRange = 2.0,
    ShoveAngleDeg = 90,             -- 전방 부채꼴 전체 각도
    ShoveStunTime = 1.0,
    ShovePushDistance = 1.5,
    ShoveCooldown = 1.0,

    -- 상호작용
    InteractTraceDistance = 2.0,    -- 조준점 레이 길이
    InteractCancelDistance = 0.1,   -- 시작 위치에서 이만큼 밀려나면 취소
    PickupOutlineRadius = 8.0,     -- 내 캐릭터에서 이 거리(m) 안의 아이템만 아웃라인 표시

    -- 아이템 효과
    AdrenalineDuration = 30,
    AdrenalineMoveBonus = 0.2,
    AdrenalineInteractBonus = 1.0,  -- 상호작용 시간 / (1 + 1)
}

-- 무기·회복 아이템. 이름은 픽업의 PickupKey와 같다.
--   총:   Damage(한 발, 샷건은 펠릿 하나), FireRate(발/초), Auto(연사), MagSize(장탄), MaxReserve(최대 탄약, -1 = 무제한),
--         ReloadTime, SpreadDeg(탄퍼짐 원뿔 반각), Pellets, CanAim(정조준)
--   근접: Damage, SwingTime, Range, ArcDeg(부채꼴 전체 각도)
--   회복: Heal(체력), TempHeal(임시 체력), UseTime(꾹 누르는 시간, 0 = 즉시)
Items = {
    Pistol       = { Damage = 34,  FireRate = 4,   Auto = false, MagSize = 15, MaxReserve = -1,  ReloadTime = 1.2, SpreadDeg = 1.5, Pellets = 1 },
    SMG          = { Damage = 25,  FireRate = 12,  Auto = true,  MagSize = 50, MaxReserve = 300, ReloadTime = 1.6, SpreadDeg = 2.5, Pellets = 1 },
    AssaultRifle = { Damage = 34,  FireRate = 10,  Auto = true,  MagSize = 40, MaxReserve = 240, ReloadTime = 1.8, SpreadDeg = 2.0, Pellets = 1 },
    Shotgun      = { Damage = 20,  FireRate = 1.2, Auto = false, MagSize = 8,  MaxReserve = 64,  ReloadTime = 2.4, SpreadDeg = 7.0, Pellets = 8 },
    Sniper       = { Damage = 100, FireRate = 1,   Auto = false, MagSize = 10, MaxReserve = 60,  ReloadTime = 2.4, SpreadDeg = 0.5, Pellets = 1, CanAim = true },

    Axe     = { Damage = 100, SwingTime = 1.0, Range = 2.0, ArcDeg = 90 },
    Katana  = { Damage = 100, SwingTime = 0.7, Range = 2.2, ArcDeg = 110 },
    Machete = { Damage = 100, SwingTime = 0.6, Range = 1.8, ArcDeg = 90 },

    Medkit     = { Heal = 70, UseTime = 5 },
    Pills      = { TempHeal = 80, UseTime = 0 },
    Adrenaline = { TempHeal = 30, UseTime = 0 },
}

-- 씬별 좀비 웨이브 트리거 설정 (AZombieWaveTrigger).
-- 바깥 키는 씬 이름(확장자 제외, 대소문자 무시), 안쪽 키는 액터 이름 또는 WaveId.
-- 항목: WaveId, TotalZombies, SpawnPerSecond, Radius(m), SmokerCount, HunterCount, SpitterCount, ChargerCount, TankCount, JockeyCount
ZombieTriggers = {
	L4DCity = {
		WaveTrigger_CityHorde = { WaveId = "CityHorde", TotalZombies = 50, SpawnPerSecond = 100.0, Radius = 18.0, SmokerCount = 1, HunterCount = 1, SpitterCount = 0, ChargerCount = 0, TankCount = 0, JockeyCount = 0 },
		WaveTrigger_Wave2     = { WaveId = "Wave2",     TotalZombies = 50, SpawnPerSecond = 100.0, Radius = 18.0, SmokerCount = 0, HunterCount = 0, SpitterCount = 0, ChargerCount = 0, TankCount = 0, JockeyCount = 0 },
		WaveTrigger_Wave2_1   = { WaveId = "Wave3",     TotalZombies = 50, SpawnPerSecond = 100.0, Radius = 18.0, SmokerCount = 0, HunterCount = 0, SpitterCount = 0, ChargerCount = 0, TankCount = 0, JockeyCount = 0 },
	},
}

-- 씬별 좀비 스폰 볼륨 설정 (AZombieSpawnVolume).
-- 바깥 키는 씬 이름(확장자 제외, 대소문자 무시), 안쪽 키는 액터 이름.
-- 항목: ZombieCount, MinSpacing(m)
ZombieSpawnVolumes = {
	L4DCity2 = {
		ZombieSpawn_00 = { ZombieCount = 4, MinSpacing = 3.0 },
		ZombieSpawn_01 = { ZombieCount = 5, MinSpacing = 3.0 },
		ZombieSpawn_02 = { ZombieCount = 5, MinSpacing = 3.0 },
		ZombieSpawn_03 = { ZombieCount = 5, MinSpacing = 3.0 },
		ZombieSpawn_04 = { ZombieCount = 3, MinSpacing = 3.0 },
		ZombieSpawn_05 = { ZombieCount = 2, MinSpacing = 3.0 },
		ZombieSpawn_06 = { ZombieCount = 3, MinSpacing = 3.0 },
		ZombieSpawn_07 = { ZombieCount = 5, MinSpacing = 3.0 },
		ZombieSpawn_08 = { ZombieCount = 5, MinSpacing = 3.0 },
		ZombieSpawn_09 = { ZombieCount = 5, MinSpacing = 3.0 },
	},
	CombatTest = {
		AZombieSpawnVolume_0 = { ZombieCount = 200, MinSpacing = 0.8 },
	},
}
