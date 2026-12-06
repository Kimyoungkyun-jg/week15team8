-- Generated from PowerUpCatalog.data by Tools/BuildPowerUpIcons.ps1.
return {
    ["categories"] = {
        ["enhancement"] = {
            ["name"] = "강화",
            ["ownership"] = "multiple",
            ["badgeBackground"] = "CircleFrame",
            ["identityColor"] = "#FFBE55",
        },
        ["soul_sync"] = {
            ["name"] = "영혼 동기화",
            ["ownership"] = "exclusive",
            ["badgeBackground"] = "HexagonFrame",
            ["identityColor"] = "#FF6058",
        },
    },
    ["powerUps"] = {
        {
            ["id"] = "human_shield",
            ["category"] = "enhancement",
            ["name"] = "인간 방패",
            ["icon"] = "01_HumanShield",
            ["description"] = "체력 1000% 증가, 팀원이 받는 피해 40% 흡수",
            ["stats"] = {
                {
                    ["stat"] = "max_health",
                    ["operation"] = "multiply",
                },
                {
                    ["stat"] = "ally_damage_absorption",
                    ["operation"] = "set",
                },
            },
            ["lines"] = {
                "체력 1000% 증가, 팀원이 받는",
                "피해 40% 흡수",
            },
        },
        {
            ["id"] = "healing_factor",
            ["category"] = "enhancement",
            ["name"] = "힐링 팩터",
            ["icon"] = "02_HealingFactor",
            ["description"] = "1초당 체력 10 증가",
            ["stats"] = {
                {
                    ["stat"] = "health_regeneration_per_second",
                    ["operation"] = "add",
                },
            },
            ["lines"] = {
                "1초당 체력 10 증가",
            },
        },
        {
            ["id"] = "special_forces",
            ["category"] = "enhancement",
            ["name"] = "특전사",
            ["icon"] = "03_SpecialForces",
            ["description"] = "재장전 속도 50% 증가, 탄퍼짐 100% 감소",
            ["stats"] = {
                {
                    ["stat"] = "reload_speed",
                    ["operation"] = "multiply",
                },
                {
                    ["stat"] = "bullet_spread",
                    ["operation"] = "multiply",
                },
            },
            ["lines"] = {
                "재장전 속도 50% 증가, 탄퍼짐",
                "100% 감소",
            },
        },
        {
            ["id"] = "strong_strong",
            ["category"] = "enhancement",
            ["name"] = "스트롱 스트롱",
            ["icon"] = "05_StrongStrong",
            ["description"] = "밀치는 힘 4배 증가",
            ["stats"] = {
                {
                    ["stat"] = "push_force",
                    ["operation"] = "multiply",
                },
            },
            ["lines"] = {
                "밀치는 힘 4배 증가",
            },
        },
        {
            ["id"] = "ammo_supply",
            ["category"] = "enhancement",
            ["name"] = "탄약 보급",
            ["icon"] = "06_AmmoSupply",
            ["description"] = "2초당 주무기 30발 충전",
            ["stats"] = {
                {
                    ["stat"] = "primary_ammo_refill",
                    ["operation"] = "add",
                },
                {
                    ["stat"] = "primary_ammo_refill_interval",
                    ["operation"] = "set",
                },
            },
            ["lines"] = {
                "2초당 주무기 30발 충전",
            },
        },
        {
            ["id"] = "double_jump",
            ["category"] = "enhancement",
            ["name"] = "더블 점프",
            ["icon"] = "07_DoubleJump",
            ["description"] = "더블 점프가 가능해집니다.",
            ["stats"] = {
                {
                    ["stat"] = "air_jumps",
                    ["operation"] = "add",
                },
            },
            ["lines"] = {
                "더블 점프가 가능해집니다.",
            },
        },
        {
            ["id"] = "self_revive",
            ["category"] = "enhancement",
            ["name"] = "자가 소생",
            ["icon"] = "08_SelfRevive",
            ["description"] = "자가 소생을 할 수 있습니다.\n사용시 폐기 됩니다.",
            ["stats"] = {
                {
                    ["stat"] = "self_revive_charges",
                    ["operation"] = "add",
                },
            },
            ["lines"] = {
                "자가 소생을 할 수 있습니다.",
                "사용시 폐기 됩니다.",
            },
        },
        {
            ["id"] = "shotgun_supply",
            ["category"] = "enhancement",
            ["name"] = "샷건 보급",
            ["icon"] = "01_ShotgunSupply",
            ["description"] = "샷건을 획득합니다.",
            ["stats"] = {},
            ["lines"] = {
                "샷건을 획득합니다.",
            },
        },
        {
            ["id"] = "assault_rifle_supply",
            ["category"] = "enhancement",
            ["name"] = "소총 보급",
            ["icon"] = "02_AssaultRifleSupply",
            ["description"] = "돌격소총을 획득합니다.",
            ["stats"] = {},
            ["lines"] = {
                "돌격소총을 획득합니다.",
            },
        },
        {
            ["id"] = "sniper_rifle_supply",
            ["category"] = "enhancement",
            ["name"] = "저격소총 보급",
            ["icon"] = "03_SniperRifleSupply",
            ["description"] = "저격소총을 획득합니다.",
            ["stats"] = {},
            ["lines"] = {
                "저격소총을 획득합니다.",
            },
        },
        {
            ["id"] = "smg_supply",
            ["category"] = "enhancement",
            ["name"] = "SMG 보급",
            ["icon"] = "04_SMGSupply",
            ["description"] = "SMG를 획득합니다.",
            ["stats"] = {},
            ["lines"] = {
                "SMG를 획득합니다.",
            },
        },
        {
            ["id"] = "grenade_supply",
            ["category"] = "enhancement",
            ["name"] = "수류탄 보급",
            ["icon"] = "05_GrenadeSupply",
            ["description"] = "수류탄을 획득합니다.",
            ["stats"] = {},
            ["lines"] = {
                "수류탄을 획득합니다.",
            },
        },
        {
            ["id"] = "and_then_there_were_none",
            ["category"] = "enhancement",
            ["name"] = "그리고 아무도 없었다",
            ["icon"] = "06_AndThenThereWereNone",
            ["description"] = "아무런 효과가 없습니다.",
            ["stats"] = {},
            ["lines"] = {
                "아무런 효과가 없습니다.",
            },
        },
        {
            ["id"] = "glass_cannon",
            ["category"] = "enhancement",
            ["name"] = "외강내유",
            ["icon"] = "07_GlassCannon",
            ["description"] = "데미지가 100% 증가합니다.\n받는 피해가 50% 증가합니다.",
            ["stats"] = {
                {
                    ["stat"] = "damage",
                    ["operation"] = "multiply",
                },
                {
                    ["stat"] = "damage_taken",
                    ["operation"] = "multiply",
                },
            },
            ["lines"] = {
                "데미지가 100% 증가합니다.",
                "받는 피해가 50% 증가합니다.",
            },
        },
        {
            ["id"] = "glass_knife",
            ["category"] = "enhancement",
            ["name"] = "유리칼",
            ["icon"] = "08_GlassKnife",
            ["description"] = "근접무기의 데미지가 100% 증가합니다.\n공격할때마다 피해 1 받습니다.",
            ["stats"] = {
                {
                    ["stat"] = "melee_damage",
                    ["operation"] = "multiply",
                },
                {
                    ["stat"] = "self_damage_per_attack",
                    ["operation"] = "set",
                },
            },
            ["lines"] = {
                "근접무기의 데미지가 100%",
                "증가합니다.",
                "공격할때마다 피해 1 받습니다.",
            },
        },
        {
            ["id"] = "better_luck_next_time",
            ["category"] = "enhancement",
            ["name"] = "꽝!",
            ["icon"] = "01_BetterLuckNextTime",
            ["description"] = "다음 기회에",
            ["stats"] = {},
            ["lines"] = {
                "다음 기회에",
            },
        },
        {
            ["id"] = "doomguy",
            ["category"] = "soul_sync",
            ["name"] = "둠가이",
            ["icon"] = "Doomguy",
            ["description"] = "샷건을 들고 있을 때\n이동 및 사격 속도 50% 증가\n피해량 100% 증가\n재장전 속도 50% 증가",
            ["stats"] = {
                {
                    ["stat"] = "shotgun_move_speed",
                    ["operation"] = "multiply",
                    ["value"] = 1.5,
                },
                {
                    ["stat"] = "shotgun_fire_rate",
                    ["operation"] = "multiply",
                    ["value"] = 1.5,
                },
                {
                    ["stat"] = "shotgun_damage",
                    ["operation"] = "multiply",
                },
                {
                    ["stat"] = "shotgun_reload_speed",
                    ["operation"] = "multiply",
                },
            },
            ["lines"] = {
                "샷건을 들고 있을 때",
                "이동 및 사격 속도 50% 증가",
                "피해량 100% 증가",
                "재장전 속도 50% 증가",
            },
        },
        {
            ["id"] = "john_wick",
            ["category"] = "soul_sync",
            ["name"] = "존윅",
            ["icon"] = "JohnWick",
            ["description"] = "권총을 들고 있을 때\n이동 및 사격 속도 50% 증가\n피해량 100% 증가\n재장전 속도 50% 증가\n탄창 +20발, 꾹 눌러 연사",
            ["stats"] = {
                {
                    ["stat"] = "pistol_move_speed",
                    ["operation"] = "multiply",
                    ["value"] = 1.5,
                },
                {
                    ["stat"] = "pistol_fire_rate",
                    ["operation"] = "multiply",
                    ["value"] = 1.5,
                },
                {
                    ["stat"] = "pistol_damage",
                    ["operation"] = "multiply",
                },
                {
                    ["stat"] = "pistol_reload_speed",
                    ["operation"] = "multiply",
                },
                {
                    ["stat"] = "pistol_magazine_capacity",
                    ["operation"] = "add",
                },
            },
            ["lines"] = {
                "권총을 들고 있을 때",
                "이동 및 사격 속도 50% 증가",
                "피해량 100% 증가",
                "재장전 속도 50% 증가",
                "탄창 +20발, 꾹 눌러 연사",
            },
        },
        {
            ["id"] = "fuze",
            ["category"] = "soul_sync",
            ["name"] = "퓨즈",
            ["icon"] = "Fuze_NoFlag",
            ["description"] = "투척물을 던질때 3개를 던집니다.",
            ["stats"] = {
                {
                    ["stat"] = "throwable_count",
                    ["operation"] = "set",
                },
            },
            ["lines"] = {
                "투척물을 던질때 3개를 던집니다.",
            },
        },
        {
            ["id"] = "mercy",
            ["category"] = "soul_sync",
            ["name"] = "메르시",
            ["icon"] = "03_Mercy",
            ["description"] = "팀원을 1초만에 소생시킬 수 있습니다.",
            ["stats"] = {
                {
                    ["stat"] = "ally_revive_time",
                    ["operation"] = "set",
                },
            },
            ["lines"] = {
                "팀원을 1초만에 소생시킬 수",
                "있습니다.",
            },
        },
        {
            ["id"] = "genji",
            ["category"] = "soul_sync",
            ["name"] = "겐지",
            ["icon"] = "04_Genji",
            ["description"] = "근접 무기 처치당 1스택\n공격 속도, 이동 속도, 피해량\n스택당 각각 1% 증가\n최대 100스택",
            ["stats"] = {
                {
                    ["stat"] = "melee_kill_stacks",
                    ["operation"] = "add",
                },
                {
                    ["stat"] = "max_melee_kill_stacks",
                    ["operation"] = "set",
                    ["value"] = 100,
                },
                {
                    ["stat"] = "attack_speed_per_stack",
                    ["operation"] = "multiply",
                },
                {
                    ["stat"] = "move_speed_per_stack",
                    ["operation"] = "multiply",
                },
                {
                    ["stat"] = "attack_power_per_stack",
                    ["operation"] = "multiply",
                },
            },
            ["lines"] = {
                "근접 무기 처치당 1스택",
                "공격 속도, 이동 속도, 피해량",
                "스택당 각각 1% 증가",
                "최대 100스택",
            },
        },
        {
            ["id"] = "push_away",
            ["category"] = "enhancement",
            ["name"] = "저리가!",
            ["icon"] = "09_PushAway",
            ["description"] = "밀치기(우클릭) 쿨타임\n50% 감소",
            ["stats"] = {
                {
                    ["stat"] = "shove_cooldown",
                    ["operation"] = "multiply",
                },
            },
            ["lines"] = {
                "밀치기(우클릭) 쿨타임",
                "50% 감소",
            },
        },
        {
            ["id"] = "quick_reflexes",
            ["category"] = "enhancement",
            ["name"] = "순발력",
            ["icon"] = "09_QuickReflexes",
            ["description"] = "샷건 장전 도중에도\n한 발만 들어가면\n바로 사격 가능",
            ["stats"] = {
                {
                    ["stat"] = "shotgun_fire_while_reloading",
                    ["operation"] = "set",
                },
            },
            ["lines"] = {
                "샷건 장전 도중에도",
                "한 발만 들어가면",
                "바로 사격 가능",
            },
        },
        {
            ["id"] = "big_magazine",
            ["category"] = "enhancement",
            ["name"] = "큰 탄알집",
            ["icon"] = "09_BigMagazine",
            ["description"] = "장전 가능한 탄알 수\n2배 증가",
            ["stats"] = {
                {
                    ["stat"] = "magazine_capacity",
                    ["operation"] = "multiply",
                    ["value"] = 2.0,
                },
            },
            ["lines"] = {
                "장전 가능한 탄알 수",
                "2배 증가",
            },
        },
        {
            ["id"] = "rapid_fire",
            ["category"] = "enhancement",
            ["name"] = "속사",
            ["icon"] = "09_RapidFire",
            ["description"] = "총 연사 속도\n2배 증가",
            ["stats"] = {
                {
                    ["stat"] = "fire_rate",
                    ["operation"] = "multiply",
                    ["value"] = 2.0,
                },
            },
            ["lines"] = {
                "총 연사 속도",
                "2배 증가",
            },
        },
        {
            ["id"] = "fleet_foot",
            ["category"] = "enhancement",
            ["name"] = "빠른발",
            ["icon"] = "09_FleetFoot",
            ["description"] = "이동 속도\n2배 증가",
            ["stats"] = {
                {
                    ["stat"] = "move_speed",
                    ["operation"] = "multiply",
                    ["value"] = 2.0,
                },
            },
            ["lines"] = {
                "이동 속도",
                "2배 증가",
            },
        },
        {
            ["id"] = "vampire_mag",
            ["category"] = "enhancement",
            ["name"] = "흡혈 탄창",
            ["icon"] = "09_VampireMag",
            ["description"] = "총으로 좀비 처치 시\n장전된 탄알 회복\n(특수 좀비 5발, 일반 2발)",
            ["stats"] = {
                {
                    ["stat"] = "clip_refill_on_kill",
                    ["operation"] = "add",
                    ["value"] = 1,
                },
            },
            ["lines"] = {
                "총으로 좀비 처치 시",
                "장전된 탄알 회복",
                "(특수 좀비 5발, 일반 2발)",
            },
        },
    },
}
