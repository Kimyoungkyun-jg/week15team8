#include "EnginePCH.h"
#include "Game/ItemTable.h"
#include "Game/ShotgunReloadTiming.h"

// 수치는 기본값이다. 게임이 시작되면 Content/Scripts/GameTuning.lua의 Items 표로 덮어쓴다 (GameTuningLua.cpp).
// 밸런스 조정은 Lua 파일에서 한다. 종류·슬롯·이름·메시처럼 수치가 아닌 칸만 여기서 정한다.
// MeshPath는 에셋이 정해지면 채운다.
namespace
{
	FItemDef GItemDefs[] =   // GameTuning.lua가 수치를 덮어쓰므로 const가 아니다
	{
		{ .Id = EItemId::None },

		// ---------------- 총기 ----------------
		{ .Id = EItemId::Pistol, .Kind = EItemKind::Gun, .Slot = ESlot::Secondary, .Name = "권총",
		  .MeshPath = "FBX/Weapon_P220/Weapon_P220_Static.fbx.bin",
		  .Damage = 34.0f, .FireRate = 4.0f, .bAuto = false, .MagSize = 15, .MaxReserve = -1,
		  .ReloadTime = 1.2f, .SpreadDeg = 1.5f, .Pellets = 1 },
		{ .Id = EItemId::SMG, .Kind = EItemKind::Gun, .Slot = ESlot::Primary, .Name = "SMG",
		  .MeshPath = "FBX/Weapon_Uzi/Weapon_Uzi_Static.fbx.bin",
		  .Damage = 25.0f, .FireRate = 12.0f, .bAuto = true, .MagSize = 50, .MaxReserve = 500,
		  .ReloadTime = 1.6f, .SpreadDeg = 2.5f, .Pellets = 1 },
		{ .Id = EItemId::AssaultRifle, .Kind = EItemKind::Gun, .Slot = ESlot::Primary, .Name = "돌격소총",
		  .MeshPath = "FBX/Weapon_M16/Weapon_M16_Static.fbx.bin",
		  .Damage = 34.0f, .FireRate = 10.0f, .bAuto = true, .MagSize = 40, .MaxReserve = 240,
		  .ReloadTime = 1.8f, .SpreadDeg = 2.0f, .Pellets = 1 },
		{ .Id = EItemId::Shotgun, .Kind = EItemKind::Gun, .Slot = ESlot::Primary, .Name = "샷건",
		  .MeshPath = "FBX/Weapon_SPAS/Weapon_SPAS_Static.fbx.bin",
		  .Damage = 20.0f, .FireRate = 1.2f, .bAuto = false, .MagSize = 8, .MaxReserve = 64,
		  .ReloadTime = ShotgunReloadTiming::ClipDuration, .SpreadDeg = 7.0f, .Pellets = 8 },
		{ .Id = EItemId::Sniper, .Kind = EItemKind::Gun, .Slot = ESlot::Primary, .Name = "저격소총",
		  .MeshPath = "FBX/Weapon_MilitarySniper/Weapon_MilitarySniper_Static.fbx.bin",
		  .Damage = 100.0f, .FireRate = 1.0f, .bAuto = false, .MagSize = 10, .MaxReserve = 60,
		  .ReloadTime = 2.4f, .SpreadDeg = 0.5f, .Pellets = 1, .bCanAim = true },

		// ---------------- 근접 ----------------
		{ .Id = EItemId::Axe, .Kind = EItemKind::Melee, .Slot = ESlot::Secondary, .Name = "도끼",
		  .MeshPath = "FBX/Weapon_FireAxe/Weapon_FireAxe_Static.fbx.bin",
		  .Damage = 100.0f, .SwingTime = 1.0f, .Range = 2.0f, .ArcDeg = 90.0f },
		{ .Id = EItemId::Katana, .Kind = EItemKind::Melee, .Slot = ESlot::Secondary, .Name = "카타나",
		  .MeshPath = "FBX/Weapon_Katana/Weapon_Katana_Static.fbx.bin",
		  .Damage = 100.0f, .SwingTime = 0.7f, .Range = 2.2f, .ArcDeg = 110.0f },
		{ .Id = EItemId::Machete, .Kind = EItemKind::Melee, .Slot = ESlot::Secondary, .Name = "마체테",
		  .MeshPath = "FBX/Weapon_Machete/Weapon_Machete_Static.fbx.bin",
		  .Damage = 100.0f, .SwingTime = 0.6f, .Range = 1.8f, .ArcDeg = 90.0f },

		// ---------------- 회복 아이템 ----------------
		{ .Id = EItemId::Medkit, .Kind = EItemKind::Medkit, .Slot = ESlot::MainHeal, .Name = "체력 회복 키트",
		  .MeshPath = "FBX/Weapon_FirstAidKit/Weapon_FirstAidKit_Static.fbx.bin",
		  .Heal = 70.0f, .UseTime = 5.0f },
		{ .Id = EItemId::Pills, .Kind = EItemKind::Pills, .Slot = ESlot::SubHeal, .Name = "진통제",
		  .MeshPath = "FBX/Weapon_PainPills/Weapon_PainPills_Static.fbx.bin",
		  .TempHeal = 80.0f, .UseTime = 0.0f },
		{ .Id = EItemId::Adrenaline, .Kind = EItemKind::Adrenaline, .Slot = ESlot::SubHeal, .Name = "아드레날린",
		  .MeshPath = "FBX/Weapon_Adrenaline/Weapon_Adrenaline_Static.fbx.bin",
		  .TempHeal = 30.0f, .UseTime = 0.0f },
	};

	static_assert(sizeof(GItemDefs) / sizeof(GItemDefs[0]) == static_cast<size_t>(EItemId::Count),
		"GItemDefs must have one entry per EItemId, in enum order");
}

const FItemDef& GetItemDef(EItemId Id)
{
	const size_t Index = static_cast<size_t>(Id);
	if (Index >= static_cast<size_t>(EItemId::Count)) return GItemDefs[0];
	return GItemDefs[Index];
}

FItemDef* GetMutableItemDef(EItemId Id)
{
	const size_t Index = static_cast<size_t>(Id);
	if (Id == EItemId::None || Index >= static_cast<size_t>(EItemId::Count)) return nullptr;
	return &GItemDefs[Index];
}

FInventorySlot MakeFullSlot(EItemId Id)
{
	const FItemDef& Def = GetItemDef(Id);
	FInventorySlot Slot;
	Slot.Id = Id;
	if (Def.IsGun())
	{
		Slot.Clip = Def.MagSize;
		Slot.Reserve = Def.HasInfiniteReserve() ? 0 : Def.MaxReserve;
	}
	return Slot;
}

EItemId FindItemIdByKey(const FString& Key)
{
	// EItemId 순서와 같아야 한다
	static const char* const Keys[] = {
		"None", "Pistol", "SMG", "AssaultRifle", "Shotgun", "Sniper",
		"Axe", "Katana", "Machete", "Medkit", "Pills", "Adrenaline",
	};
	static_assert(std::size(Keys) == static_cast<size_t>(EItemId::Count), "Keys must match EItemId");
	for (size_t i = 1; i < std::size(Keys); ++i)
		if (Key == Keys[i]) return static_cast<EItemId>(i);
	return EItemId::None;
}
