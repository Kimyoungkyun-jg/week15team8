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
    ZombieMaxHealth = 30,
    ZombieAttackDamage = 3,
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

-- 특수 좀비별 수치. 거리 단위 m, WalkSpeed/능력 속도 단위 m/s, 시간 단위 초.
-- 서버가 적용하고 액터 상태를 클라이언트에 복제한다. 게임 중 저장하면 살아 있는 특수 좀비에도 다시 적용된다.
SpecialZombies = {
    Smoker = {
        MaxHealth = 100, DetectionRadius = 22, AttackRadius = 2.0, AttackCooldown = 1.6, WalkSpeed = 3.8,
        BulletHitLaunchStrength = 10, RagdollBulletImpulseStrength = 3,
        StalkMinRange = 10, StalkMaxRange = 15, StalkTimeMin = 1.5, StalkTimeMax = 3.5,
        StalkGiveUpTime = 7, StalkOpportunityDot = 0.5, EngageTimeout = 3, RetreatTime = 1.5, RetreatMaxTime = 5,
        TongueMinRange = 2.5, TongueMaxRange = 18, TongueBreakDistance = 22,
        TongueExtendSpeed = 16, TongueRetractSpeed = 24, TongueHitRadius = 0.24,
        TonguePullSpeed = 4.5, TongueCooldown = 6, TongueMissCooldown = 2.5,
        ChokeStartDistance = 1.7, DragDamageInterval = 1, ChokeDamageInterval = 0.5,
        DragDamage = 1, MeleeDamage = 1, GrabDamage = 1, GrabDamageInterval = 1.2,
    },
    Hunter = {
        MaxHealth = 120, DetectionRadius = 20, AttackRadius = 2.0, AttackCooldown = 1.4, WalkSpeed = 5.0,
        BulletHitLaunchStrength = 10, RagdollBulletImpulseStrength = 3,
        StalkMinRange = 7, StalkMaxRange = 11, StalkTimeMin = 1.5, StalkTimeMax = 3.5,
        StalkGiveUpTime = 7, StalkOpportunityDot = 0.5, EngageTimeout = 3, RetreatTime = 1.5, RetreatMaxTime = 5,
        PounceMinRange = 3.5, PounceMaxRange = 14, PounceLaunchStrength = 13.5,
        PounceHitRadius = 1.9, PounceCooldown = 5,
        PinDamage = 1, PinDamageInterval = 1.1, MeleeDamage = 1,
    },
    Spitter = {
        MaxHealth = 100, DetectionRadius = 22, AttackRadius = 2.0, AttackCooldown = 1.5, WalkSpeed = 4.2,
        BulletHitLaunchStrength = 10, RagdollBulletImpulseStrength = 3,
        StalkMinRange = 9, StalkMaxRange = 14, StalkTimeMin = 1.5, StalkTimeMax = 3.5,
        StalkGiveUpTime = 7, StalkOpportunityDot = 0.5, EngageTimeout = 3, RetreatTime = 1.5, RetreatMaxTime = 5,
        SpitMinRange = 3, SpitMaxRange = 18, SpitHorizontalSpeed = 10,
        SpitMinFlightTime = 0.55, SpitMaxFlightTime = 1.1, SpitGravityScale = 1,
        SpitCooldown = 7, DeathPoolRadius = 2.5, DeathPoolDuration = 6,
        DirectImpactDamage = 1, PoolRadius = 6, PoolDuration = 8,
        PoolDamagePerTick = 1, PoolDamageInterval = 0.65, MeleeDamage = 1,
    },
    Charger = {
        MaxHealth = 500, DetectionRadius = 22, AttackRadius = 2.2, AttackCooldown = 1.6, WalkSpeed = 4.4,
        BulletHitLaunchStrength = 2,
        RagdollBulletImpulseStrength = 3,
        StalkMinRange = 9, StalkMaxRange = 13, StalkTimeMin = 1.5, StalkTimeMax = 3.5,
        StalkGiveUpTime = 7, StalkOpportunityDot = 0.5, EngageTimeout = 3, RetreatTime = 1.5, RetreatMaxTime = 5,
        ChargeMinRange = 4, ChargeMaxRange = 16, ChargeSpeed = 9.5,
        MaxChargeDuration = 2, ChargeCooldown = 7,
        WallImpactDamage = 15, BowlDamage = 5, BowlLaunchStrength = 13,
        BowlStaggerTime = 1.6, BowlWallCheckDistance = 2.5,
        CarryDamage = 1, PummelDamage = 1, HeavyMeleeDamage = 2, PummelFallbackInterval = 2,
    },
    Tank = {
        MaxHealth = 2000, DetectionRadius = 26, AttackRadius = 2.8, AttackCooldown = 1.6, WalkSpeed = 5.2,
        BulletHitLaunchStrength = 500,
        RagdollBulletImpulseStrength = 50,
        RockMinRange = 10, RockMaxRange = 22, RockThrowSpeed = 20, RockCooldown = 6.5,
        MeleeHitRange = 5.4, MeleeKnockbackStrength = 30,
        MeleeDamage = 20, RockImpactDamage = 50, RockSplashRadius = 2.4, RockKnockbackStrength = 12,
    },
    Jockey = {
        MaxHealth = 70, DetectionRadius = 20, AttackRadius = 1.8, AttackCooldown = 1.2, WalkSpeed = 5.2,
        BulletHitLaunchStrength = 10, RagdollBulletImpulseStrength = 3,
        StalkMinRange = 5, StalkMaxRange = 8, StalkTimeMin = 1.5, StalkTimeMax = 3.5,
        StalkGiveUpTime = 7, StalkOpportunityDot = 0.5, EngageTimeout = 3, RetreatTime = 1.5, RetreatMaxTime = 5,
        LeapMinRange = 2.5, LeapMaxRange = 10, LeapLaunchStrength = 11,
        LeapHitRadius = 1.6, LeapCooldown = 6, RideDamageInterval = 1,
        SteerChangeMin = 0.6, SteerChangeMax = 1.4,
        RideRootBelowVictimNeck = 0.46, RideForwardOffset = 0,
        RideDamage = 1, MeleeDamage = 1,
    },
}

-- 무기·회복 아이템. 이름은 픽업의 PickupKey와 같다.
--   총:   Damage(한 발, 샷건은 펠릿 하나), FireRate(발/초), Auto(연사), MagSize(장탄), MaxReserve(최대 탄약, -1 = 무제한),
--         ReloadTime, SpreadDeg(탄퍼짐 원뿔 반각), Pellets, CanAim(정조준)
--   근접: Damage, SwingTime, Range, ArcDeg(부채꼴 전체 각도)
--   회복: Heal(체력), TempHeal(임시 체력), UseTime(꾹 누르는 시간, 0 = 즉시)
Items = {
    Pistol       = { Damage = 34,  FireRate = 4,   Auto = false, MagSize = 15, MaxReserve = -1,  ReloadTime = 1.2, SpreadDeg = 1.5, Pellets = 1 },
    SMG          = { Damage = 25,  FireRate = 12,  Auto = true,  MagSize = 50, MaxReserve = 500, ReloadTime = 1.6, SpreadDeg = 2.5, Pellets = 1 },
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
		WaveTrigger_CityHorde = { WaveId = "CityHorde", TotalZombies = 100, SpawnPerSecond = 100.0, Radius = 18.0, SmokerCount = 1, HunterCount = 1, SpitterCount = 1, ChargerCount = 1, TankCount = 0, JockeyCount = 0 },
		WaveTrigger_Wave2     = { WaveId = "Wave2",     TotalZombies = 100, SpawnPerSecond = 100.0, Radius = 18.0, SmokerCount = 0, HunterCount = 1, SpitterCount = 1, ChargerCount = 1, TankCount = 0, JockeyCount = 1 },
		WaveTrigger_Wave2_1   = { WaveId = "Wave3",     TotalZombies = 100, SpawnPerSecond = 100.0, Radius = 18.0, SmokerCount = 1, HunterCount = 0, SpitterCount = 1, ChargerCount = 0, TankCount = 1, JockeyCount = 0 },
		AZombieWaveTrigger_0 = { WaveId = "Wave4",     TotalZombies = 200, SpawnPerSecond = 30.0, Radius = 18.0, SmokerCount = 0, HunterCount = 0, SpitterCount = 2, ChargerCount = 0, TankCount = 1, JockeyCount = 1 },
		WaveTrigger_Wave5     = { WaveId = "Wave5",     TotalZombies = 100,  SpawnPerSecond = 10.0, Radius = 9.0,  SmokerCount = 2, HunterCount = 0, SpitterCount = 1, ChargerCount = 0, TankCount = 1, JockeyCount = 1 },
	},
	L4DCity2 = {
		AZombieWaveTrigger_0 = { WaveId = "Finale", TotalZombies = 1000, SpawnPerSecond = 10.0, Radius = 18.0, SmokerCount = 3, HunterCount = 3, SpitterCount = 5, ChargerCount = 5, TankCount = 5, JockeyCount = 3 },
		AZombieWaveTrigger_1 = { WaveId = "Wave1",  TotalZombies = 100,  SpawnPerSecond = 100.0, Radius = 18.0, SmokerCount = 0, HunterCount = 2, SpitterCount = 1, ChargerCount = 0, TankCount = 0, JockeyCount = 1 },
	},
}

-- 씬별 좀비 스폰 볼륨 설정 (AZombieSpawnVolume).
-- 바깥 키는 씬 이름(확장자 제외, 대소문자 무시), 안쪽 키는 액터 이름.
-- 항목: ZombieCount, MinSpacing(m)
ZombieSpawnVolumes = {
	CombatTest = {
		AZombieSpawnVolume_0 = { ZombieCount = 200, MinSpacing = 0.8 },
	},
}
