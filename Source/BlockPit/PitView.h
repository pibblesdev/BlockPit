// Shows the game (Rules.h) in the neon scene, and reads the controller.
#pragma once
#include "CoreMinimal.h"
#include "Engine/Font.h"
#include "Engine/StaticMesh.h"
#include "Components/AudioComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundWaveProcedural.h"
#include "UObject/StrongObjectPtr.h"
#include "Async/Future.h"
#include "Rules.h"
#include "Synth.h"

class UAudioComponent; struct FStandaloneCompositeFont; class AActor; class ACameraActor; class APlayerController; class UCanvas; class UMaterialInstanceDynamic; class UMaterialInterface; class UStaticMesh; class UStaticMeshComponent; class UWorld;

class FPitView
{
public:
	~FPitView();
	bool Start(UWorld* InWorld);            // false until the scene, camera and player are there
	void Tick(float Seconds);
	void Draw(UCanvas* Canvas);
	void Pause() { if (Mode == EMode::Play && !bAuto) { Mode = EMode::Paused; Say(Sound::Cue::Pause); } }
	UWorld* GetWorld() const { return World.Get(); }

private:
	enum class EMode { Title, Play, Paused, Over };
	enum EKey { Up, Down, Left, Right, Cross, Circle, Square, Triangle, L1, R1, Options, KeyCount };

	UStaticMeshComponent* Spawn(UMaterialInterface* Material, float Size, bool bShadow);
	void NewGame(EMode InMode);
	void ReadPad(float Seconds);
	void Play(float Seconds);
	void Demo(float Seconds);
	void React();
	void ShowPit();
	void ShowPiece(float Seconds);
	void MoveCamera(float Seconds);
	void Rumble(int32 Strong, int32 Light, float Seconds);
	void StopRumble();
	void StartSound();
	void Say(Sound::Cue Cue, int32 Amount = 1) { if (Mode != EMode::Title) Synth->Play(Cue, Amount); }      // the title plays itself, silently
	void KeepBest(float Seconds);
	struct FScores { int32 Best[Rules::Sets] = {}, Set = 0; bool operator==(const FScores&) const = default; };        // what is saved: a best score for each set, and the set last played
	static bool Save(const FString& Slot, const FScores& What);
	int32& Best() { return Scores.Best[int32(Set)]; }
	void AskQuit();
	void Text(UCanvas* Canvas, const FString& What, float X, float Y, int32 Size, FLinearColor Colour, bool bCentre = false, bool bSign = false);

	TWeakObjectPtr<UWorld> World; TWeakObjectPtr<APlayerController> Player; TWeakObjectPtr<ACameraActor> Camera;
	TStrongObjectPtr<UStaticMesh> Block; TStrongObjectPtr<UFont> Font;
	TStrongObjectPtr<UMaterialInterface> Layer[5], Piece, Ghost;
	TStrongObjectPtr<UMaterialInstanceDynamic> Burst, Flash;
	TWeakObjectPtr<UStaticMeshComponent> Pit[Rules::Top][Rules::W][Rules::W], Falling[Rules::Most], Shadow[Rules::Most], Landed[Rules::Most], Next[Rules::Most];
	struct FFollower { TWeakObjectPtr<AActor> Actor; FVector Offset; };
	TArray<FFollower> Lamps, Sparks;

	Rules::Game Game{1};
	Rules::Set Set = Rules::Set::Flat;
	Rules::Game::Plan Plan;
	EMode Mode = EMode::Title;
	bool bAuto = false, bFresh = true;
	bool bDown[KeyCount] = {}, bPressed[KeyCount] = {};
	int32 Heading = -1, PlannedFor = -1;
	float Repeat = 0, DemoWait = 0, Clock = 0, OverFor = 0;
	float Clearing = 0, Sinking = 0, LandedFor = 1, LevelFor = 9, Shake = 0, RumbleLeft = 0;
	FVector PiecePlace = FVector::ZeroVector, CameraPlace = FVector::ZeroVector;
	FQuat PieceTurn = FQuat::Identity, CameraTurn = FQuat::Identity;
	FVector2D Look = FVector2D::ZeroVector;
	float Zoom = 77, ZoomShown = 77;
	int32 Pad = -1;

	struct FSynth : Sound::Synth { TArray64<uint8> Files[3]; };         // the tracks live as long as the player that reads them
	TSharedPtr<FSynth, ESPMode::ThreadSafe> Synth = MakeShared<FSynth, ESPMode::ThreadSafe>();
	TStrongObjectPtr<USoundWaveProcedural> Wave; TStrongObjectPtr<UAudioComponent> Speaker;      // held firmly: nothing else does, and Unreal's cleanup after 61 s would stop the sound
	float SoundCheck = 0;
	TSharedPtr<FStandaloneCompositeFont> Letters, Sign;         // Tilt Neon for reading, Monoton for the big words
	FString Slot; TFuture<TPair<FString, TOptional<FScores>>> Loading; TFuture<bool> Saving;
	FScores Scores, Saved; float SaveWait = 0, QuitAsk = 0; bool bCanSave = false, bChosen = false;        // Saved: what is on the console
};
