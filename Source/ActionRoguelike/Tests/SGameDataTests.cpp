#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "SGameplayBalance.h"
#include "SAction.h"
#include "SGameModeBase.h"
#include "SMonsterData.h"
#include "SPowerup_Credits.h"
#include "SPowerup_HealthPotion.h"
#include "SSaveGame.h"
#include "Engine/AssetManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSBalanceTest, "ActionRoguelike.Data.Balance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSBalanceTest::RunTest(const FString& Parameters)
{
	const FConfigSection* Source = GConfig->GetSection(FSGameplayBalance::SectionName, false, GGameIni);
	FString Error;
	FSGameplayBalance Parsed;
	if (!FSGameplayBalance::TryRead(Source, Parsed, Error))
	{
		AddError(Error);
		return false;
	}

	TestEqual(TEXT("Startup snapshot"), FSGameplayBalance::Get().CreditsPerKill, Parsed.CreditsPerKill);
	auto Change = [](FConfigSection& Section, FName Key, const TCHAR* Value)
	{
		Section.Remove(Key);
		Section.Add(Key, FConfigValue(Value));
	};
	FConfigSection Good = *Source;
	Change(Good, TEXT("CreditsPerKill"), TEXT("37"));
	Change(Good, TEXT("MagicProjectileDamageScale"), TEXT("1.25"));
	TestTrue(TEXT("Valid edits"), FSGameplayBalance::TryRead(&Good, Parsed, Error));
	TestEqual(TEXT("Override applied"), Parsed.CreditsPerKill, 37);
	TestEqual(TEXT("Scale respects BP base"), Parsed.ScaleMagicDamage(40.0f), 50.0f);

	auto Reject = [&](const TCHAR* Key, const TCHAR* Value)
	{
		FConfigSection Bad = Good;
		Change(Bad, TEXT("CreditsPerKill"), TEXT("19"));
		Change(Bad, Key, Value);
		TestFalse(Key, FSGameplayBalance::TryRead(&Bad, Parsed, Error));
		TestFalse(TEXT("Failure has a reason"), Error.IsEmpty());
		TestEqual(TEXT("No partial application"), Parsed.CreditsPerKill, 37);
	};
	Reject(TEXT("SchemaVersion"), TEXT("2"));
	Reject(TEXT("SpawnTimerInterval"), TEXT("0"));
	Reject(TEXT("RespawnDelay"), TEXT("2s"));
	Reject(TEXT("CreditsPickup"), TEXT("-1"));
	Reject(TEXT("HealthPotionCost"), TEXT("39.5"));
	Reject(TEXT("FallbackMaxBots"), TEXT("99999999999999999999"));
	Reject(TEXT("MagicProjectileDamageScale"), TEXT("NaN"));
	Reject(TEXT("ThornsReflectFraction"), TEXT("1.2"));
	Reject(TEXT("UnexpectedKey"), TEXT("5"));
	Change(Good, TEXT("ProjectileAimRange"), TEXT("10"));
	Change(Good, TEXT("ProjectileAimRadius"), TEXT("11"));
	TestFalse(TEXT("Aim radius beyond range"), FSGameplayBalance::TryRead(&Good, Parsed, Error));
	Good.Remove(TEXT("SpawnTimerInterval"));
	TestFalse(TEXT("Missing key"), FSGameplayBalance::TryRead(&Good, Parsed, Error));
	TestFalse(TEXT("Missing section"), FSGameplayBalance::TryRead(nullptr, Parsed, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSBalanceDefaultsTest, "ActionRoguelike.Data.Defaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSBalanceDefaultsTest::RunTest(const FString& Parameters)
{
	const FSGameplayBalance& Data = FSGameplayBalance::Get();
	auto CheckInt = [&](const UObject* CDO, const TCHAR* Key, int32 Expected)
	{
		const FIntProperty* Property = FindFProperty<FIntProperty>(CDO->GetClass(), Key);
		if (TestNotNull(Key, Property))
		{
			TestEqual(Key, Property->GetPropertyValue_InContainer(CDO), Expected);
		}
	};
	CheckInt(GetDefault<ASGameModeBase>(), TEXT("CreditsPerKill"), Data.CreditsPerKill);
	CheckInt(GetDefault<ASPowerup_Credits>(), TEXT("CreditsAmount"), Data.CreditsPickup);
	CheckInt(GetDefault<ASPowerup_HealthPotion>(), TEXT("CreidtCost"), Data.HealthPotionCost);
	const FFloatProperty* Interval = FindFProperty<FFloatProperty>(ASGameModeBase::StaticClass(), TEXT("SpawnTimerInterval"));
	if (TestNotNull(TEXT("SpawnTimerInterval"), Interval))
	{
		TestEqual(TEXT("Native interval"), Interval->GetPropertyValue_InContainer(GetDefault<ASGameModeBase>()), Data.SpawnTimerInterval);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSBalanceMonstersTest, "ActionRoguelike.Data.Monsters",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSBalanceMonstersTest::RunTest(const FString& Parameters)
{
	const UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/ActionRoguelike/Monsters/DT_Monsters.DT_Monsters"));
	if (!TestNotNull(TEXT("DT_Monsters"), Table) || !TestTrue(TEXT("Expected row type"), Table->GetRowStruct() == FMonsterInfoRow::StaticStruct()))
	{
		return false;
	}
	TestFalse(TEXT("At least one monster"), Table->GetRowMap().IsEmpty());
	for (const FName Row : Table->GetRowNames())
	{
		const FMonsterInfoRow* Info = Table->FindRow<FMonsterInfoRow>(Row, TEXT("Data.Monsters"));
		if (!TestTrue(Row.ToString(), Info && Info->MonsterId.IsValid()))
		{
			continue;
		}
		const FSoftObjectPath Path = UAssetManager::Get().GetPrimaryAssetPath(Info->MonsterId);
		if (!TestTrue(Info->MonsterId.ToString(), Path.IsValid()))
		{
			continue;
		}
		const USMonsterData* Monster = Cast<USMonsterData>(Path.TryLoad());
		if (TestNotNull(Path.ToString(), Monster))
		{
			TestTrue(TEXT("ID matches primary asset"), Monster->GetPrimaryAssetId() == Info->MonsterId);
			TestNotNull(TEXT("MonsterClass"), Monster->MonsterClass.Get());
			for (const auto& Action : Monster->Actions)
			{
				TestNotNull(TEXT("Action class"), Action.Get());
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSBalanceSaveTest, "ActionRoguelike.Data.Save",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSBalanceSaveTest::RunTest(const FString& Parameters)
{
	// Simulate the exact missing property in a legacy tagged save, without touching slots.
	struct FLegacyWriter : FObjectAndNameAsStringProxyArchive
	{
		explicit FLegacyWriter(FArchive& Inner) : FObjectAndNameAsStringProxyArchive(Inner, false) {}
		virtual bool ShouldSkipProperty(const FProperty* Property) const override
		{
			return Property->GetFName() == GET_MEMBER_NAME_CHECKED(USSaveGame, DataVersion)
				|| FObjectAndNameAsStringProxyArchive::ShouldSkipProperty(Property);
		}
	};
	USSaveGame* Original = NewObject<USSaveGame>();
	Original->DataVersion = 99;
	Original->Credits = 123;
	FActorSaveData& Actor = Original->SavedActors.AddDefaulted_GetRef();
	Actor.ActorName = TEXT("Chest_A");
	Actor.ByteData = {1, 2, 3};
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes, true);
	FLegacyWriter Legacy(Writer);
	Original->Serialize(Legacy);
	USSaveGame* Loaded = NewObject<USSaveGame>();
	FMemoryReader Reader(Bytes, true);
	FObjectAndNameAsStringProxyArchive Archive(Reader, true);
	Loaded->Serialize(Archive);
	TestEqual(TEXT("Absent version defaults to zero"), Loaded->DataVersion, 0);
	TestTrue(TEXT("Upgrade legacy"), Loaded->UpgradeToCurrentVersion());
	TestTrue(TEXT("Repeat upgrade"), Loaded->UpgradeToCurrentVersion());
	TArray<uint8> Current;
	if (!TestTrue(TEXT("Serialize current"), UGameplayStatics::SaveGameToMemory(Loaded, Current)))
	{
		return false;
	}
	USSaveGame* Restored = Cast<USSaveGame>(UGameplayStatics::LoadGameFromMemory(Current));
	if (!TestNotNull(TEXT("Load current"), Restored))
	{
		return false;
	}
	TestEqual(TEXT("Version persisted"), Restored->DataVersion, USSaveGame::CurrentVersion);
	TestEqual(TEXT("Balance preserved"), Restored->Credits, Original->Credits);
	if (TestEqual(TEXT("Actor count"), Restored->SavedActors.Num(), 1))
	{
		TestEqual(TEXT("Actor ID"), Restored->SavedActors[0].ActorName, Actor.ActorName);
		TestTrue(TEXT("Actor bytes"), Restored->SavedActors[0].ByteData == Actor.ByteData);
	}
	Restored->DataVersion = USSaveGame::CurrentVersion + 1;
	TestFalse(TEXT("Reject future version"), Restored->UpgradeToCurrentVersion());
	TestEqual(TEXT("No downgrade"), Restored->DataVersion, USSaveGame::CurrentVersion + 1);
	return true;
}

#endif
