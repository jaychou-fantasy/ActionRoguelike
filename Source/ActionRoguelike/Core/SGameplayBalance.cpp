#include "SGameplayBalance.h"
#include "Misc/ConfigCacheIni.h"
#include <type_traits>

const FSGameplayBalance& FSGameplayBalance::Get()
{
	// Native defaults are constructed before BeginPlay, after engine config initialization.
	static const FSGameplayBalance Balance = []()
	{
		FSGameplayBalance Result;
		FString Error;
		const FConfigSection* Section = GConfig ? GConfig->GetSection(SectionName, false, GGameIni) : nullptr;
		if (!TryRead(Section, Result, Error))
		{
			UE_LOG(LogTemp, Error, TEXT("DefaultGame.ini [%s] %s. Using the complete legacy preset."), SectionName, *Error);
		}
		return Result;
	}();
	return Balance;
}

bool FSGameplayBalance::TryRead(const FConfigSection* Section, FSGameplayBalance& Out, FString& Error)
{
	Error.Reset();
	if (!Section)
	{
		Error = TEXT("Missing section");
		return false;
	}

	// Parse into a temporary snapshot. Never mix valid overrides with failed fields.
	FSGameplayBalance Candidate;
	int32 NumRead = 0;
	auto Read = [&](const TCHAR* Key, auto& Target, double Minimum, double Maximum)
	{
		FString Value;
		if (!Section->GetString(Key, Value))
		{
			Error = FString::Printf(TEXT("Missing %s"), Key);
			return false;
		}

		// Plain unsigned decimal only. GetInt/GetFloat alone can accept numeric prefixes.
		using T = std::remove_reference_t<decltype(Target)>;
		constexpr bool bInteger = std::is_integral_v<T>;
		bool bDot = false;
		bool bValid = !Value.IsEmpty() && Value.Len() <= 15;
		for (TCHAR C : Value)
		{
			if (!bInteger && !bDot && C == '.')
			{
				bDot = true;
			}
			else if (C < '0' || C > '9')
			{
				bValid = false;
				break;
			}
		}
		const double Number = bValid ? FCString::Atod(*Value) : 0.0;
		if (!bValid || Value == TEXT(".") || !FMath::IsFinite(Number) || Number < Minimum || Number > Maximum)
		{
			Error = FString::Printf(TEXT("Invalid %s='%s', expected %s in [%g, %g]"),
				Key, *Value, bInteger ? TEXT("integer") : TEXT("decimal"), Minimum, Maximum);
			return false;
		}
		Target = static_cast<T>(Number);
		++NumRead;
		return true;
	};

	int32 SchemaVersion = 0;
	if (!Read(TEXT("SchemaVersion"), SchemaVersion, 1, 1)
		|| !Read(TEXT("SpawnTimerInterval"), Candidate.SpawnTimerInterval, 0.05, 3600)
		|| !Read(TEXT("FallbackMaxBots"), Candidate.FallbackMaxBots, 0, 10000)
		|| !Read(TEXT("CreditsPerKill"), Candidate.CreditsPerKill, 0, 1000000)
		|| !Read(TEXT("RespawnDelay"), Candidate.RespawnDelay, 0.01, 3600)
		|| !Read(TEXT("CreditsPickup"), Candidate.CreditsPickup, 0, 1000000)
		|| !Read(TEXT("HealthPotionCost"), Candidate.HealthPotionCost, 0, 1000000)
		|| !Read(TEXT("MagicProjectileDamageScale"), Candidate.MagicProjectileDamageScale, 0.01, 100)
		|| !Read(TEXT("ThornsReflectFraction"), Candidate.ThornsReflectFraction, 0, 1)
		|| !Read(TEXT("ProjectileAimRange"), Candidate.ProjectileAimRange, 1, 1000000)
		|| !Read(TEXT("ProjectileAimRadius"), Candidate.ProjectileAimRadius, 0.01, 100000))
	{
		return false;
	}
	if (NumRead != Section->Num())
	{
		Error = TEXT("Unexpected or duplicate key in merged config");
		return false;
	}
	if (Candidate.ProjectileAimRadius > Candidate.ProjectileAimRange)
	{
		Error = TEXT("ProjectileAimRadius must not exceed ProjectileAimRange");
		return false;
	}

	Out = Candidate;
	return true;
}
