#include "EnginePCH.h"
#include "Game/WeaponSoundTable.h"

// 소리 원본: Left 4 Dead 2 sound/weapons (사운드 이벤트 Pistol.Fire, Rifle.ClipIn 등).
// 무기 메시(ItemTable의 MeshPath)와 같은 총의 소리를 고른다.
//   권총 P220 → Pistol.*, SMG Uzi → SMG.*, 돌격소총 M16 → Rifle.*,
//   샷건 SPAS → AutoShotgun_Spas.*, 저격소총 → Sniper_Military.*
// 재장전 Progress는 WeaponFeelComponent의 재장전 자세(중반 탄창 체결, 후반 노리쇠 킥)에 맞췄다.
namespace
{
#define W "Sounds/Weapons/"

	const FWeaponSounds GNoSounds{};

	const FWeaponSounds GPistol
	{
		.Fire = { .Paths = { W "Pistol/pistol_fire.wav" }, .Volume = 0.7f },
		.DryFire = { .Paths = { W "Pistol/clipempty_pistol.wav" } },
		.Deploy = { .Paths = { W "Pistol/pistol_deploy_1.wav" }, .Volume = 0.8f },
		.Reload =
		{
			{ 0.10f, { .Paths = { W "Pistol/pistol_clip_out_1.wav" } } },
			{ 0.50f, { .Paths = { W "Pistol/pistol_clip_in_1.wav" } } },
			{ 0.62f, { .Paths = { W "Pistol/pistol_clip_locked_1.wav" } } },
			{ 0.86f, { .Paths = { W "Pistol/pistol_slideforward_1.wav" } } },
		},
	};

	const FWeaponSounds GSMG
	{
		.Fire = { .Paths = { W "SMG/smg_fire_1.wav" }, .Volume = 0.75f },
		.DryFire = { .Paths = { W "Rifle/clipempty_rifle.wav" } },
		.Deploy = { .Paths = { W "SMG/smg_deploy_1.wav" }, .Volume = 0.8f },
		.Reload =
		{
			{ 0.10f, { .Paths = { W "SMG/smg_clip_out_1.wav" } } },
			{ 0.48f, { .Paths = { W "SMG/smg_clip_in_1.wav" } } },
			{ 0.58f, { .Paths = { W "SMG/smg_clip_locked_1.wav" } } },
			{ 0.78f, { .Paths = { W "SMG/smg_slideback_1.wav" } } },
			{ 0.88f, { .Paths = { W "SMG/smg_slideforward_1.wav" } } },
		},
	};

	const FWeaponSounds GRifle
	{
		.Fire = { .Paths = { W "Rifle/rifle_fire_1.wav" }, .Volume = 0.8f },
		.DryFire = { .Paths = { W "Rifle/clipempty_rifle.wav" } },
		.Deploy = { .Paths = { W "Rifle/rifle_deploy_1.wav" }, .Volume = 0.8f },
		.Reload =
		{
			{ 0.10f, { .Paths = { W "Rifle/rifle_clip_out_1.wav" } } },
			{ 0.48f, { .Paths = { W "Rifle/rifle_clip_in_1.wav" } } },
			{ 0.58f, { .Paths = { W "Rifle/rifle_clip_locked_1.wav" } } },
			{ 0.78f, { .Paths = { W "Rifle/rifle_slideback_1.wav" } } },
			{ 0.88f, { .Paths = { W "Rifle/rifle_slideforward_1.wav" }, .Volume = 0.6f } },
		},
	};

	// 원작 샷건은 한 발씩 넣지만 여기서는 한 번에 장전하므로, 장전 시간 동안 탄 넣는 소리를 여러 번 낸다
#define SHELL { .Paths = { W "Shotgun/auto_shotgun_load_shell_2.wav", W "Shotgun/auto_shotgun_load_shell_4.wav" }, .Volume = 0.7f }
	const FWeaponSounds GShotgun
	{
		.Fire = { .Paths = { W "Shotgun/shotgun_fire_1.wav" } },
		.DryFire = { .Paths = { W "Rifle/clipempty_rifle.wav" } },
		.Deploy = { .Paths = { W "Shotgun/autoshotgun_deploy_1.wav" }, .Volume = 0.8f },
		.Reload =
		{
			{ 0.12f, SHELL },
			{ 0.26f, SHELL },
			{ 0.40f, SHELL },
			{ 0.54f, SHELL },
			{ 0.68f, SHELL },
			{ 0.80f, { .Paths = { W "Shotgun/autoshotgun_boltback.wav" } } },
			{ 0.90f, { .Paths = { W "Shotgun/autoshotgun_boltforward.wav" } } },
		},
	};
#undef SHELL

	const FWeaponSounds GSniper
	{
		.Fire = { .Paths = { W "Sniper/sniper_military_fire_1.wav" }, .Volume = 0.85f },
		.DryFire = { .Paths = { W "Rifle/clipempty_rifle.wav" } },
		.Deploy = { .Paths = { W "Sniper/sniper_military_deploy_1.wav" }, .Volume = 0.8f },
		.Zoom = { .Paths = { W "Sniper/sniper_military_zoom.wav" }, .Volume = 0.75f },
		.Reload =
		{
			{ 0.10f, { .Paths = { W "Sniper/sniper_military_clip_out_1.wav" } } },
			{ 0.48f, { .Paths = { W "Sniper/sniper_military_clip_in_1.wav" } } },
			{ 0.58f, { .Paths = { W "Sniper/sniper_military_clip_locked_1.wav" } } },
			{ 0.78f, { .Paths = { W "Sniper/sniper_military_slideback_1.wav" } } },
			{ 0.88f, { .Paths = { W "Sniper/sniper_military_slideforward_1.wav" } } },
		},
	};

	const FWeaponSounds GAxe
	{
		.Deploy = { .Paths = { W "Axe/axe_deploy_1.wav" }, .Volume = 0.8f },
		.Swing = { .Paths = { W "Axe/axe_swing_miss1.wav", W "Axe/axe_swing_miss2.wav" } },
		.HitFlesh = { .Paths = { W "Axe/axe_impact_flesh1.wav", W "Axe/axe_impact_flesh2.wav", W "Axe/axe_impact_flesh3.wav" }, .Volume = 0.8f },
	};

	const FWeaponSounds GKatana
	{
		.Deploy = { .Paths = { W "Katana/katana_deploy_1.wav" }, .Volume = 0.8f },
		.Swing = { .Paths = { W "Katana/katana_swing_miss1.wav", W "Katana/katana_swing_miss2.wav" } },
		.HitFlesh = { .Paths = { W "Katana/melee_katana_01.wav", W "Katana/melee_katana_02.wav", W "Katana/melee_katana_03.wav" }, .Volume = 0.8f },
	};

	const FWeaponSounds GMachete
	{
		.Deploy = { .Paths = { W "Machete/machete_deploy_1.wav" }, .Volume = 0.8f },
		.Swing = { .Paths = { W "Machete/machete_swing_miss1.wav", W "Machete/machete_swing_miss2.wav" } },
		.HitFlesh = { .Paths = { W "Machete/machete_impact_flesh1.wav", W "Machete/machete_impact_flesh2.wav" }, .Volume = 0.8f },
	};

	const FWeaponSounds GMedkit
	{
		.Use = { .Paths = { W "Items/bandaging_1.wav" }, .Volume = 0.6f },   // 5.3초, 사용 시간(5초)과 거의 같다
	};

	const FWeaponSounds GPills
	{
		.Deploy = { .Paths = { W "Items/pills_deploy_1.wav" } },
		.Use = { .Paths = { W "Items/pills_use_1.wav" } },
	};

	const FWeaponSounds GAdrenaline
	{
		.Deploy = { .Paths = { W "Items/adrenaline_cap_off.wav" } },
		.Use = { .Paths = { W "Items/adrenaline_needle_in.wav" } },
	};

#undef W
}

const FWeaponSounds& GetWeaponSounds(EItemId Id)
{
	switch (Id)
	{
	case EItemId::Pistol:       return GPistol;
	case EItemId::SMG:          return GSMG;
	case EItemId::AssaultRifle: return GRifle;
	case EItemId::Shotgun:      return GShotgun;
	case EItemId::Sniper:       return GSniper;
	case EItemId::Axe:          return GAxe;
	case EItemId::Katana:       return GKatana;
	case EItemId::Machete:      return GMachete;
	case EItemId::Medkit:       return GMedkit;
	case EItemId::Pills:        return GPills;
	case EItemId::Adrenaline:   return GAdrenaline;
	default:                    return GNoSounds;
	}
}

const FShoveSounds& GetShoveSounds()
{
	// 원본: L4D2 sound/player/survivor/swing/swish_weaponswing_swipe*, player/survivor/hit/rifle_swing_hit_infected*
	static const FShoveSounds Sounds
	{
		.Swing = { .Paths = { "Sounds/Weapons/Shove/swish_weaponswing_swipe5.wav", "Sounds/Weapons/Shove/swish_weaponswing_swipe6.wav" },
			.Volume = 0.7f },
		.Hit = { .Paths = {
			"Sounds/Weapons/Shove/rifle_swing_hit_infected7.wav", "Sounds/Weapons/Shove/rifle_swing_hit_infected8.wav",
			"Sounds/Weapons/Shove/rifle_swing_hit_infected9.wav", "Sounds/Weapons/Shove/rifle_swing_hit_infected10.wav",
			"Sounds/Weapons/Shove/rifle_swing_hit_infected11.wav", "Sounds/Weapons/Shove/rifle_swing_hit_infected12.wav" },
			.Volume = 0.8f },
	};
	return Sounds;
}
