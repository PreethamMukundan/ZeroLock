// Copyright Preetham Mukundan (C) 2026

#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/**
 * Debug output for every Patch ability, toggled by the console variable ZL.Debug.Patch (1 = on, the default; 0 = off).
 * Msg prints an on-screen line tagged with the machine ([Server] / [Client] / [Host]) and also logs it (LogTemp).
 * Shapes go through ZLDebugDraw, so in PIE the server's areas and hits show in every client window too.
 * Each ability's own bDrawDebug forces its output on even with the console variable off.
 */
namespace ZLPatchDebug
{
	ZEROLOCK_API bool IsOn(bool bForce = false);

	/** Seconds shapes and messages stay up. */
	constexpr float Time = 3.0f;

	ZEROLOCK_API void Msg(const AActor* Context, const FString& Text, const FColor& Color = FColor::Magenta, bool bForce = false);
	ZEROLOCK_API void Sphere(const UWorld* World, const FVector& Center, float Radius, const FColor& Color, bool bForce = false, float LifeTime = Time);
	ZEROLOCK_API void Line(const UWorld* World, const FVector& Start, const FVector& End, const FColor& Color, bool bForce = false, float LifeTime = Time);
	ZEROLOCK_API void Text(const UWorld* World, const FVector& Location, const FString& Text, const FColor& Color, bool bForce = false, float LifeTime = Time);

	/** "Name" of an actor for messages (its label in the editor, else its name). */
	ZEROLOCK_API FString Name(const AActor* Actor);
}
