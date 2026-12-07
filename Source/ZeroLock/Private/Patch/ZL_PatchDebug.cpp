// Copyright Preetham Mukundan (C) 2026


#include "Patch/ZL_PatchDebug.h"

#include "Debug/ZL_DebugDraw.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> CVarPatchDebug(
		TEXT("ZL.Debug.Patch"),
		1,
		TEXT("Patch (glitch hero) debug: 1 = on-screen messages and world shapes for every ability, 0 = off."),
		ECVF_Default);

	FString MachineTag(const AActor* Context)
	{
		const UWorld* World = Context ? Context->GetWorld() : nullptr;
		if (!World)
		{
			return TEXT("[?]");
		}
		switch (World->GetNetMode())
		{
		case NM_ListenServer: return TEXT("[Host]");
		case NM_DedicatedServer: return TEXT("[Server]");
		case NM_Client: return TEXT("[Client]");
		default: return TEXT("[Local]");
		}
	}
}

bool ZLPatchDebug::IsOn(bool bForce)
{
	return bForce || CVarPatchDebug.GetValueOnGameThread() != 0;
}

FString ZLPatchDebug::Name(const AActor* Actor)
{
	if (!Actor)
	{
		return TEXT("None");
	}
#if WITH_EDITOR
	return Actor->GetActorLabel();
#else
	return Actor->GetName();
#endif
}

void ZLPatchDebug::Msg(const AActor* Context, const FString& Text, const FColor& Color, bool bForce)
{
	if (!IsOn(bForce))
	{
		return;
	}
	const FString Line = FString::Printf(TEXT("%s Patch: %s"), *MachineTag(Context), *Text);
	UE_LOG(LogTemp, Log, TEXT("%s"), *Line);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, Time, Color, Line);
	}
}

void ZLPatchDebug::Sphere(const UWorld* World, const FVector& Center, float Radius, const FColor& Color, bool bForce, float LifeTime)
{
	if (IsOn(bForce))
	{
		ZLDebugDraw::Sphere(World, Center, Radius, Color, LifeTime);
	}
}

void ZLPatchDebug::Line(const UWorld* World, const FVector& Start, const FVector& End, const FColor& Color, bool bForce, float LifeTime)
{
	if (IsOn(bForce))
	{
		ZLDebugDraw::Line(World, Start, End, Color, LifeTime);
	}
}

void ZLPatchDebug::Text(const UWorld* World, const FVector& Location, const FString& Text, const FColor& Color, bool bForce, float LifeTime)
{
	if (IsOn(bForce))
	{
		ZLDebugDraw::String(World, Location, Text, Color, LifeTime);
	}
}
