#include "EnginePCH.h"
#include "Game/GameTuningLua.h"
#include "Game/GameTypes.h"
#include "Game/ItemTable.h"
#include "Game/World/ZombieWaveTrigger.h"
#include "Game/World/ZombieSpawnVolume.h"
#include "Engine/GameInstance.h"
#include "Engine/GameplayStatics.h"
#include "Engine/World.h"
#include "Core/Misc/Paths.h"
#include "Script/LuaScriptManager.h"
#include <sol/sol.hpp>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <fstream>
#include <limits>

namespace
{
	using FClock = std::chrono::steady_clock;
	constexpr auto CheckInterval = std::chrono::milliseconds(500);

	bool bTriedOnce = false;
	bool bMissingLogged = false;
	fs::file_time_type LastWriteTime;
	FClock::time_point NextCheck;
	uint32_t Version = 0;

	struct FWaveTriggerOverride
	{
		bool bHasWaveId = false;
		FString WaveId;
		bool bHasTotalZombies = false;
		int32 TotalZombies = 0;
		bool bHasSpawnPerSecond = false;
		float SpawnPerSecond = 0.0f;
		bool bHasRadius = false;
		float Radius = 0.0f;
		bool bHasSmokerCount = false;
		int32 SmokerCount = 0;
		bool bHasHunterCount = false;
		int32 HunterCount = 0;
		bool bHasSpitterCount = false;
		int32 SpitterCount = 0;
		bool bHasChargerCount = false;
		int32 ChargerCount = 0;
		bool bHasTankCount = false;
		int32 TankCount = 0;
		bool bHasJockeyCount = false;
		int32 JockeyCount = 0;
	};

	struct FSpawnVolumeOverride
	{
		bool bHasZombieCount = false;
		int32 ZombieCount = 0;
		bool bHasMinSpacing = false;
		float MinSpacing = 0.0f;
	};

	// 씬 이름 소문자 키별 트리거 및 스폰 볼륨 설정표
	TMap<FString, TMap<FString, FWaveTriggerOverride>> SceneWaveTriggers;
	TMap<FString, TMap<FString, FSpawnVolumeOverride>> SceneSpawnVolumes;
	TMap<FString, TMap<FString, float>> SpecialZombieValues;

	bool IsKnownSpecialZombieField(const FString& Name)
	{
		static constexpr const char* Fields[] = {
		"AttackCooldown", "AttackRadius", "BowlDamage", "BowlLaunchStrength", "BowlStaggerTime",
		"BowlWallCheckDistance", "BulletHitLaunchStrength", "CarryDamage", "ChargeCooldown", "ChargeMaxRange",
		"ChargeMinRange", "ChargeSpeed", "ChokeDamageInterval", "ChokeStartDistance", "DeathPoolDuration",
		"DeathPoolRadius", "DetectionRadius", "DirectImpactDamage", "DragDamage", "DragDamageInterval",
		"EngageTimeout", "GrabDamage", "GrabDamageInterval", "HeavyMeleeDamage", "LeapCooldown",
		"LeapHitRadius", "LeapLaunchStrength", "LeapMaxRange", "LeapMinRange", "MaxChargeDuration",
		"MaxHealth", "MeleeDamage", "MeleeHitRange", "MeleeKnockbackStrength", "PinDamage",
		"PinDamageInterval", "PoolDamageInterval", "PoolDamagePerTick", "PoolDuration", "PoolRadius",
		"PounceCooldown", "PounceHitRadius", "PounceLaunchStrength", "PounceMaxRange", "PounceMinRange",
		"PummelDamage", "PummelFallbackInterval", "RagdollBulletImpulseStrength", "RetreatMaxTime", "RetreatTime",
		"RideDamage", "RideDamageInterval", "RideForwardOffset", "RideRootBelowVictimNeck", "RockCooldown",
		"RockImpactDamage", "RockKnockbackStrength", "RockMaxRange", "RockMinRange", "RockSplashRadius",
		"RockThrowSpeed", "SpitCooldown", "SpitGravityScale", "SpitHorizontalSpeed", "SpitMaxFlightTime",
		"SpitMaxRange", "SpitMinFlightTime", "SpitMinRange", "StalkGiveUpTime", "StalkMaxRange",
		"StalkMinRange", "StalkOpportunityDot", "StalkTimeMax", "StalkTimeMin", "SteerChangeMax",
		"SteerChangeMin", "TongueBreakDistance", "TongueCooldown", "TongueExtendSpeed", "TongueHitRadius",
		"TongueMaxRange", "TongueMinRange", "TongueMissCooldown", "TonguePullSpeed", "TongueRetractSpeed",
		"WalkSpeed", "WallImpactDamage",
		};
		for (const char* Field : Fields) if (Name == Field) return true;
		return false;
	}

	FString NormalizeSceneKey(const FString& RawScene)
	{
		if (RawScene.empty()) return FString();
		FString Stem = FPaths::ToUtf8(FPaths::FromUtf8(RawScene).stem());
		if (Stem.empty()) Stem = RawScene;
		for (char& Ch : Stem)
			Ch = static_cast<char>(std::tolower(static_cast<unsigned char>(Ch)));
		return Stem;
	}

	FString ResolveWorldSceneKey(UWorld* World)
	{
		if (!World) return FString();
		UGameInstance* Instance = UGameplayStatics::GetGameInstance(World);
		return Instance ? NormalizeSceneKey(Instance->GetMapIdentifier()) : FString();
	}

	// Lua 이름 → C++ 값. 이름은 GameTypes.h의 GameTuning 이름과 같다
	struct FFloatField { const char* Name; float* Value; };
	const FFloatField TuningFields[] =
	{
#define TUNING_FIELD(N) { #N, &GameTuning::N },
		TUNING_FIELD(MoveSpeed) TUNING_FIELD(CrouchMoveSpeed) TUNING_FIELD(JumpHeight) TUNING_FIELD(CrouchSpreadBonus)
		TUNING_FIELD(LowHealthThreshold) TUNING_FIELD(LowHealthSpeedScale) TUNING_FIELD(ZombieHitSlowTime) TUNING_FIELD(ZombieHitSlowScale)
		TUNING_FIELD(DefaultMaxHealth) TUNING_FIELD(TempHealthDecayPerSec) TUNING_FIELD(TempHealthKeepHealth) TUNING_FIELD(FriendlyFireScale)
		TUNING_FIELD(FallDamageMinSpeed) TUNING_FIELD(FallDamagePerSpeed)
		TUNING_FIELD(ZombieMaxHealth) TUNING_FIELD(ZombieAttackDamage) TUNING_FIELD(ZombieDetectionRadius)
		TUNING_FIELD(ZombieSightRadius) TUNING_FIELD(ZombieSightHalfAngleDeg) TUNING_FIELD(ZombieGunNoiseRadius)
		TUNING_FIELD(ZombieAggroMemory) TUNING_FIELD(ZombieLoseRadius)
		TUNING_FIELD(ZombieAttackRadius) TUNING_FIELD(ZombieChaseStopDistance) TUNING_FIELD(ZombieAttackCooldown) TUNING_FIELD(ZombieWalkSpeed)
		TUNING_FIELD(DownedMaxHealth) TUNING_FIELD(DownedDecayPerSec) TUNING_FIELD(ReviveTime) TUNING_FIELD(ReviveHealth)
		TUNING_FIELD(ReviveTempHealth) TUNING_FIELD(RespawnDelay) TUNING_FIELD(SlotSwitchTime)
		TUNING_FIELD(ShoveRange) TUNING_FIELD(ShoveAngleDeg) TUNING_FIELD(ShoveStunTime) TUNING_FIELD(ShovePushDistance) TUNING_FIELD(ShoveCooldown)
		TUNING_FIELD(InteractTraceDistance) TUNING_FIELD(InteractCancelDistance) TUNING_FIELD(PickupOutlineRadius)
		TUNING_FIELD(AdrenalineDuration) TUNING_FIELD(AdrenalineMoveBonus) TUNING_FIELD(AdrenalineInteractBonus)
#undef TUNING_FIELD
	};

	bool ReadNumber(const sol::object& Value, const FString& Where, double& Out)
	{
		if (Value.get_type() != sol::type::number)
		{
			KRS_LOG(Warning, "[GameTuning] {} : 숫자가 아니어서 무시한다", Where);
			return false;
		}
		Out = Value.as<double>();
		if (!std::isfinite(Out))
		{
			KRS_LOG(Warning, "[GameTuning] {} : 유한한 숫자가 아니어서 무시한다", Where);
			return false;
		}
		return true;
	}

	void ApplyTuning(const sol::table& Table)
	{
		for (const auto& [Key, Value] : Table)
		{
			if (Key.get_type() != sol::type::string) continue;
			const FString Name = Key.as<FString>();
			const FFloatField* Field = nullptr;
			for (const FFloatField& Candidate : TuningFields)
				if (Name == Candidate.Name) { Field = &Candidate; break; }
			if (!Field)
			{
				KRS_LOG(Warning, "[GameTuning] Tuning.{} : 모르는 이름이다 (오타?)", Name);
				continue;
			}
			double Number = 0.0;
			if (ReadNumber(Value, "Tuning." + Name, Number))
				*Field->Value = static_cast<float>(Number);
		}
	}

	void ApplySpecialZombies(const sol::table& Table)
	{
		TMap<FString, TMap<FString, float>> Parsed;
		for (const auto& [KindKey, FieldsObject] : Table)
		{
			if (KindKey.get_type() != sol::type::string) continue;
			const FString Kind = KindKey.as<FString>();
			if (Kind != "Smoker" && Kind != "Hunter" && Kind != "Spitter" &&
				Kind != "Charger" && Kind != "Tank" && Kind != "Jockey")
			{
				KRS_LOG(Warning, "[GameTuning] SpecialZombies.{} : 모르는 좀비 종류", Kind);
				continue;
			}
			if (FieldsObject.get_type() != sol::type::table) continue;
			for (const auto& [FieldKey, Value] : FieldsObject.as<sol::table>())
			{
				if (FieldKey.get_type() != sol::type::string) continue;
				const FString Field = FieldKey.as<FString>();
				if (!IsKnownSpecialZombieField(Field))
				{
					KRS_LOG(Warning, "[GameTuning] SpecialZombies.{}.{} : 모르는 이름이다 (오타?)", Kind, Field);
					continue;
				}
				double Number = 0.0;
				const bool bSigned = Field == "StalkOpportunityDot" || Field == "RideForwardOffset";
				const bool bPositive = Field == "MaxHealth" || Field == "SpitHorizontalSpeed" ||
					Field.find("Interval") != FString::npos;
				const bool bInteger = Field == "MaxHealth" || Field.find("Damage") != FString::npos;
				if (ReadNumber(Value, "SpecialZombies." + Kind + "." + Field, Number) &&
					(bSigned || Number >= 0.0) && (!bPositive || Number > 0.0) &&
					(Field != "StalkOpportunityDot" || Number <= 1.0) &&
					std::abs(Number) <= static_cast<double>(std::numeric_limits<float>::max()) &&
					(!bInteger || Number <= static_cast<double>(std::numeric_limits<int32>::max())))
					Parsed.FindOrAdd(Kind).FindOrAdd(Field) = static_cast<float>(Number);
				else KRS_LOG(Warning, "[GameTuning] SpecialZombies.{}.{} : 범위를 벗어난 값이다", Kind, Field);
			}
		}
		SpecialZombieValues = std::move(Parsed);
	}

	// 아이템 칸 하나를 덮어쓴다. 모르는 이름이면 false
	bool ApplyItemField(FItemDef& Def, const FString& Name, const sol::object& Value, const FString& Where)
	{
		auto Float = [&](float& Target) { double N; if (ReadNumber(Value, Where, N)) Target = static_cast<float>(N); return true; };
		auto Int = [&](int32& Target) { double N; if (ReadNumber(Value, Where, N)) Target = static_cast<int32>(std::lround(N)); return true; };
		auto Bool = [&](bool& Target)
		{
			if (Value.get_type() == sol::type::boolean) Target = Value.as<bool>();
			else KRS_LOG(Warning, "[GameTuning] {} : true/false가 아니어서 무시한다", Where);
			return true;
		};

		if (Name == "Damage")     return Float(Def.Damage);
		if (Name == "FireRate")   return Float(Def.FireRate);
		if (Name == "Auto")       return Bool(Def.bAuto);
		if (Name == "MagSize")    return Int(Def.MagSize);
		if (Name == "MaxReserve") return Int(Def.MaxReserve);
		if (Name == "ReloadTime") return Float(Def.ReloadTime);
		if (Name == "SpreadDeg")  return Float(Def.SpreadDeg);
		if (Name == "Pellets")    return Int(Def.Pellets);
		if (Name == "CanAim")     return Bool(Def.bCanAim);
		if (Name == "SwingTime")  return Float(Def.SwingTime);
		if (Name == "Range")      return Float(Def.Range);
		if (Name == "ArcDeg")     return Float(Def.ArcDeg);
		if (Name == "Heal")       return Float(Def.Heal);
		if (Name == "TempHeal")   return Float(Def.TempHeal);
		if (Name == "UseTime")    return Float(Def.UseTime);
		return false;
	}

	void ApplyItems(const sol::table& Table)
	{
		for (const auto& [Key, Value] : Table)
		{
			if (Key.get_type() != sol::type::string) continue;
			const FString ItemKey = Key.as<FString>();
			FItemDef* Def = GetMutableItemDef(FindItemIdByKey(ItemKey));
			if (!Def)
			{
				KRS_LOG(Warning, "[GameTuning] Items.{} : 모르는 아이템이다 (오타?)", ItemKey);
				continue;
			}
			if (Value.get_type() != sol::type::table)
			{
				KRS_LOG(Warning, "[GameTuning] Items.{} : 표가 아니어서 무시한다", ItemKey);
				continue;
			}
			for (const auto& [FieldKey, FieldValue] : Value.as<sol::table>())
			{
				if (FieldKey.get_type() != sol::type::string) continue;
				const FString FieldName = FieldKey.as<FString>();
				const FString Where = "Items." + ItemKey + "." + FieldName;
				if (!ApplyItemField(*Def, FieldName, FieldValue, Where))
					KRS_LOG(Warning, "[GameTuning] {} : 모르는 이름이다 (오타?)", Where);
			}
		}
	}

	bool ApplyWaveTriggerField(FWaveTriggerOverride& Out, const FString& Name, const sol::object& Value, const FString& Where)
	{
		if (Name == "WaveId")
		{
			if (Value.get_type() == sol::type::string)
			{
				Out.WaveId = Value.as<FString>();
				Out.bHasWaveId = true;
			}
			else
			{
				KRS_LOG(Warning, "[GameTuning] {} : 문자열이 아니어서 무시한다", Where);
			}
			return true;
		}
		if (Name == "SpawnPerSecond" || Name == "Radius")
		{
			double Number = 0.0;
			if (ReadNumber(Value, Where, Number))
			{
				const float FloatValue = static_cast<float>(Number);
				if (Name == "SpawnPerSecond") { Out.SpawnPerSecond = FloatValue; Out.bHasSpawnPerSecond = true; }
				else { Out.Radius = FloatValue; Out.bHasRadius = true; }
			}
			return true;
		}
		int32* IntTarget = nullptr;
		bool* IntFlag = nullptr;
		if (Name == "TotalZombies")      { IntTarget = &Out.TotalZombies; IntFlag = &Out.bHasTotalZombies; }
		else if (Name == "SmokerCount")  { IntTarget = &Out.SmokerCount;  IntFlag = &Out.bHasSmokerCount; }
		else if (Name == "HunterCount")  { IntTarget = &Out.HunterCount;  IntFlag = &Out.bHasHunterCount; }
		else if (Name == "SpitterCount") { IntTarget = &Out.SpitterCount; IntFlag = &Out.bHasSpitterCount; }
		else if (Name == "ChargerCount") { IntTarget = &Out.ChargerCount; IntFlag = &Out.bHasChargerCount; }
		else if (Name == "TankCount")    { IntTarget = &Out.TankCount;    IntFlag = &Out.bHasTankCount; }
		else if (Name == "JockeyCount")  { IntTarget = &Out.JockeyCount;  IntFlag = &Out.bHasJockeyCount; }
		if (IntTarget && IntFlag)
		{
			double Number = 0.0;
			if (ReadNumber(Value, Where, Number))
			{
				*IntTarget = std::max(0, static_cast<int32>(std::lround(Number)));
				*IntFlag = true;
			}
			return true;
		}
		return false;
	}

	void ApplyZombieTriggers(const sol::table& Table)
	{
		SceneWaveTriggers.Empty();
		for (const auto& [SceneKeyObj, SceneValue] : Table)
		{
			if (SceneKeyObj.get_type() != sol::type::string || SceneValue.get_type() != sol::type::table) continue;
			const FString RawSceneName = SceneKeyObj.as<FString>();
			const FString SceneKey = NormalizeSceneKey(RawSceneName);
			if (SceneKey.empty()) continue;

			TMap<FString, FWaveTriggerOverride>& TriggerMap = SceneWaveTriggers.FindOrAdd(SceneKey);
			for (const auto& [TriggerKeyObj, TriggerValue] : SceneValue.as<sol::table>())
			{
				if (TriggerKeyObj.get_type() != sol::type::string) continue;
				const FString TriggerKey = TriggerKeyObj.as<FString>();
				if (TriggerValue.get_type() != sol::type::table)
				{
					KRS_LOG(Warning, "[GameTuning] ZombieTriggers.{}.{} : 표가 아니어서 무시한다", RawSceneName, TriggerKey);
					continue;
				}
				FWaveTriggerOverride Override;
				for (const auto& [FieldKey, FieldValue] : TriggerValue.as<sol::table>())
				{
					if (FieldKey.get_type() != sol::type::string) continue;
					const FString FieldName = FieldKey.as<FString>();
					const FString Where = "ZombieTriggers." + RawSceneName + "." + TriggerKey + "." + FieldName;
					if (!ApplyWaveTriggerField(Override, FieldName, FieldValue, Where))
						KRS_LOG(Warning, "[GameTuning] {} : 모르는 이름이다 (오타?)", Where);
				}
				TriggerMap.FindOrAdd(TriggerKey) = Override;
			}
		}
	}

	void ApplyZombieSpawnVolumes(const sol::table& Table)
	{
		SceneSpawnVolumes.Empty();
		for (const auto& [SceneKeyObj, SceneValue] : Table)
		{
			if (SceneKeyObj.get_type() != sol::type::string || SceneValue.get_type() != sol::type::table) continue;
			const FString RawSceneName = SceneKeyObj.as<FString>();
			const FString SceneKey = NormalizeSceneKey(RawSceneName);
			if (SceneKey.empty()) continue;

			TMap<FString, FSpawnVolumeOverride>& VolumeMap = SceneSpawnVolumes.FindOrAdd(SceneKey);
			for (const auto& [VolumeKeyObj, VolumeValue] : SceneValue.as<sol::table>())
			{
				if (VolumeKeyObj.get_type() != sol::type::string) continue;
				const FString VolumeKey = VolumeKeyObj.as<FString>();
				if (VolumeValue.get_type() != sol::type::table)
				{
					KRS_LOG(Warning, "[GameTuning] ZombieSpawnVolumes.{}.{} : 표가 아니어서 무시한다", RawSceneName, VolumeKey);
					continue;
				}
				FSpawnVolumeOverride Override;
				for (const auto& [FieldKey, FieldValue] : VolumeValue.as<sol::table>())
				{
					if (FieldKey.get_type() != sol::type::string) continue;
					const FString FieldName = FieldKey.as<FString>();
					const FString Where = "ZombieSpawnVolumes." + RawSceneName + "." + VolumeKey + "." + FieldName;
					double Number = 0.0;
					if (FieldName == "ZombieCount")
					{
						if (ReadNumber(FieldValue, Where, Number))
						{
							Override.ZombieCount = std::max(0, static_cast<int32>(std::lround(Number)));
							Override.bHasZombieCount = true;
						}
					}
					else if (FieldName == "MinSpacing")
					{
						if (ReadNumber(FieldValue, Where, Number))
						{
							Override.MinSpacing = std::max(0.0f, static_cast<float>(Number));
							Override.bHasMinSpacing = true;
						}
					}
					else
					{
						KRS_LOG(Warning, "[GameTuning] {} : 모르는 이름이다 (오타?)", Where);
					}
				}
				VolumeMap.FindOrAdd(VolumeKey) = Override;
			}
		}
	}

	void Load()
	{
		std::ifstream File(FLuaScriptManager::ToPath(GameTuningLua::ScriptPath), std::ios::binary);
		if (!File)
		{
			KRS_LOG(Error, "[GameTuning] {} 을 열 수 없다. C++ 기본값을 쓴다", GameTuningLua::ScriptPath);
			return;
		}
		const FString Code{ std::istreambuf_iterator<char>(File), std::istreambuf_iterator<char>() };

		sol::state& Lua = FLuaScriptManager::Get().GetState();
		sol::environment Env(Lua, sol::create, Lua.globals());
		sol::protected_function_result Result = Lua.safe_script(Code, Env, sol::script_pass_on_error,
			FString("@") + GameTuningLua::ScriptPath);
		if (!Result.valid())
		{
			sol::error Err = Result;
			KRS_LOG(Error, "[GameTuning] {} 오류. 값을 바꾸지 않는다\n{}", GameTuningLua::ScriptPath, Err.what());
			return;
		}

		if (sol::optional<sol::table> Tuning = Env["Tuning"]) ApplyTuning(*Tuning);
		if (sol::optional<sol::table> Specials = Env["SpecialZombies"]) ApplySpecialZombies(*Specials);
		else SpecialZombieValues.Empty();
		if (sol::optional<sol::table> Items = Env["Items"]) ApplyItems(*Items);
		if (sol::optional<sol::table> Triggers = Env["ZombieTriggers"]) ApplyZombieTriggers(*Triggers);
		else SceneWaveTriggers.Empty();
		if (sol::optional<sol::table> Volumes = Env["ZombieSpawnVolumes"]) ApplyZombieSpawnVolumes(*Volumes);
		else SceneSpawnVolumes.Empty();
		++Version;
		KRS_LOG(Info, "[GameTuning] {} 적용 (버전 {})", GameTuningLua::ScriptPath, Version);
	}
}

namespace GameTuningLua
{
	void Update()
	{
		const FClock::time_point Now = FClock::now();
		if (bTriedOnce && Now < NextCheck) return;
		NextCheck = Now + CheckInterval;

		std::error_code Ec;
		const fs::file_time_type WriteTime = fs::last_write_time(FLuaScriptManager::ToPath(ScriptPath), Ec);
		if (Ec)
		{
			if (!bMissingLogged)
				KRS_LOG(Warning, "[GameTuning] {} 이 없다. C++ 기본값을 쓴다", ScriptPath);
			bMissingLogged = true;
			bTriedOnce = true;
			return;
		}
		if (bTriedOnce && WriteTime == LastWriteTime) return;
		bTriedOnce = true;
		bMissingLogged = false;
		LastWriteTime = WriteTime;
		Load();
	}

	uint32_t GetVersion()
	{
		return Version;
	}

	float GetSpecialZombieValue(const FString& Kind, const FString& Field, float DefaultValue)
	{
		const TMap<FString, float>* Values = SpecialZombieValues.Find(Kind);
		const float* Value = Values ? Values->Find(Field) : nullptr;
		return Value ? *Value : DefaultValue;
	}

	bool ApplyToWaveTrigger(AZombieWaveTrigger& Trigger)
	{
		const FString SceneKey = ResolveWorldSceneKey(Trigger.GetWorld());
		if (SceneKey.empty()) return false;
		const TMap<FString, FWaveTriggerOverride>* TriggerMap = SceneWaveTriggers.Find(SceneKey);
		if (!TriggerMap) return false;

		const FWaveTriggerOverride* Override = TriggerMap->Find(Trigger.GetName());
		if (!Override && !Trigger.WaveId.empty())
			Override = TriggerMap->Find(Trigger.WaveId);
		if (!Override) return false;

		if (Override->bHasWaveId)         Trigger.WaveId = Override->WaveId;
		if (Override->bHasTotalZombies)   Trigger.TotalZombies = Override->TotalZombies;
		if (Override->bHasSpawnPerSecond) Trigger.SpawnPerSecond = Override->SpawnPerSecond;
		if (Override->bHasRadius)         Trigger.SetTriggerRadius(Override->Radius);
		if (Override->bHasSmokerCount)    Trigger.SmokerCount = Override->SmokerCount;
		if (Override->bHasHunterCount)    Trigger.HunterCount = Override->HunterCount;
		if (Override->bHasSpitterCount)   Trigger.SpitterCount = Override->SpitterCount;
		if (Override->bHasChargerCount)   Trigger.ChargerCount = Override->ChargerCount;
		if (Override->bHasTankCount)      Trigger.TankCount = Override->TankCount;
		if (Override->bHasJockeyCount)    Trigger.JockeyCount = Override->JockeyCount;
		return true;
	}

	bool ApplyToSpawnVolume(AZombieSpawnVolume& Volume)
	{
		const FString SceneKey = ResolveWorldSceneKey(Volume.GetWorld());
		if (SceneKey.empty()) return false;
		const TMap<FString, FSpawnVolumeOverride>* VolumeMap = SceneSpawnVolumes.Find(SceneKey);
		if (!VolumeMap) return false;

		const FSpawnVolumeOverride* Override = VolumeMap->Find(Volume.GetName());
		if (!Override) return false;

		if (Override->bHasZombieCount) Volume.ZombieCount = Override->ZombieCount;
		if (Override->bHasMinSpacing)  Volume.MinSpacing = Override->MinSpacing;
		return true;
	}
}
