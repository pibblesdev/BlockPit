#include "PitView.h"
#include "PitLog.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Async/Async.h"
#include "CanvasItem.h"
#include "Components/AudioComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Sound/SoundWaveProcedural.h"
#include <exception>
#include "Fonts/CompositeFont.h"

DEFINE_LOG_CATEGORY_STATIC(LogPit, Log, All);

#if !PLATFORM_WINDOWS
#include "UnrealProspero/SaveData/Catalog.h"
struct FPadVibration { uint8 Strong, Light; };
extern "C" int sceUserServiceGetInitialUser(int* User);
extern "C" int scePadGetHandle(int User, int Type, int Index);
extern "C" int scePadSetVibrationMode(int Handle, int Mode);
extern "C" int scePadSetVibration(int Handle, const FPadVibration* Strength);
#endif

namespace
{
	using Rules::Cell; using Rules::D; using Rules::Top; using Rules::W;
	constexpr float ClearTime = .42f, SinkTime = .22f;
	const FVector NextPlace(120, 415, 1050);
	const FLinearColor Cyan(.25f, .9f, 1), White(1, 1, 1), Orange(1, .55f, .1f), Pink(1, .2f, .55f);

	struct FTrack { const TCHAR* File; const TCHAR* Title; int32 Root; };
	const FTrack TrackList[3] = {{TEXT("nightdrive"), TEXT("Chillwave Nightdrive by Bogart VGM (CC BY 3.0)"), 8},
		{TEXT("coldnight"), TEXT("Cold Night by Kim Lightyear (CC BY 3.0)"), 0}, {TEXT("calmrelax"), TEXT("Calm Relax 1 by The Cynic Project"), 0}};
	FString Raw(const FString& Name) { return FPaths::ProjectContentDir() / TEXT("Raw") / Name; }

	FVector Place(Cell C) { return FVector((C.x - 2) * 100, (C.y - 2) * 100, C.z * 100 + 50); }
	FVector Vec(Cell C) { return FVector(C.x, C.y, C.z); }
	FQuat Quat(const Rules::Turn& T) { return FQuat(FMatrix(Vec(T.x), Vec(T.y), Vec(T.z), FVector::ZeroVector)); }
	void Put(UStaticMeshComponent* C, const FVector& At, const FQuat& Turn, float Size)
	{
		if (!C) return;
		C->SetWorldTransform(FTransform(Turn, At, FVector(Size)));
		if (!C->IsVisible()) C->SetVisibility(true);
	}
	const TCHAR* SetNames[Rules::Sets] = {TEXT("FLAT"), TEXT("PIET HEIN"), TEXT("ANNOYING")};
	const TCHAR* SetHelp[Rules::Sets] = {TEXT("the five classic pieces"), TEXT("the seven pieces of the Soma cube"), TEXT("anything goes, up to five cubes")};
	void Hide(UStaticMeshComponent* C) { if (C && C->IsVisible()) C->SetVisibility(false); }
	template <class T> T* Load(const TCHAR* Name)
	{
		T* Object = LoadObject<T>(nullptr, *FString::Printf(TEXT("/Game/Neon/%s.%s"), Name, Name));
		if (!Object) PIT_LOG(LogPit, Error, "[BlockPit] missing %s", Name);
		return Object;
	}
}

FPitView::~FPitView()
{
	// The sound thread may be inside the wave's callback right now, so that stays connected; it keeps its own hold on the synth and the tracks.
	if (Speaker.IsValid()) Speaker->Stop();
	if (Saving.IsValid() && !Saving.Get()) Saved.Set = -1;
	if (bCanSave && Scores != Saved) Save(Slot, Scores);        // the last few points
}

void FPitView::StartSound()
{
	TArray64<uint8>* Tracks = Synth->Files;
	for (int32 I = 0; I < 3; ++I)
	{
		if (!FFileHelper::LoadFileToArray(Tracks[I], *Raw(FString(TrackList[I].File) + TEXT(".mp3")))) PIT_LOG(LogPit, Error, "[BlockPit] missing track %s", TrackList[I].File);
		Synth->Add({Tracks[I].GetData(), size_t(Tracks[I].Num()), TrackList[I].Root});
	}
	Wave.Reset(NewObject<USoundWaveProcedural>());
	Wave->SetSampleRate(Sound::Rate); Wave->NumChannels = 2; Wave->Duration = INDEFINITELY_LOOPING_DURATION; Wave->SoundGroup = SOUNDGROUP_Default; Wave->bLooping = false;
	Wave->OnSoundWaveProceduralUnderflow.BindLambda([Source = Synth](USoundWaveProcedural* To, int32 Samples)      // on the audio thread
	{
		int16 Buffer[2048];
		for (int32 Left = Samples; Left > 0; Left -= 2048) { Source->Render(Buffer, 1024); To->QueueAudio(reinterpret_cast<const uint8*>(Buffer), sizeof Buffer); }
	});
	Speaker.Reset(UGameplayStatics::SpawnSound2D(World.Get(), Wave.Get(), 1, 1, 0, nullptr, true, false));
	PIT_LOG(LogPit, Display, "[BlockPit] sound: %s, tracks %lld %lld %lld bytes", Speaker.IsValid() && Speaker->IsPlaying() ? TEXT("playing") : TEXT("NOT playing"), Tracks[0].Num(), Tracks[1].Num(), Tracks[2].Num());
}

// Loads the best score once, then saves it whenever it grows. The console's save functions are slow and can throw, so they get their own thread.
void FPitView::KeepBest(float Seconds)
{
	if ((SoundCheck += Seconds) >= 30)
	{
		SoundCheck = 0;
		PIT_LOG(LogPit, Display, "[BlockPit] sound: %s, track %d", Speaker.IsValid() && Speaker->IsPlaying() ? TEXT("playing") : TEXT("NOT playing"), Synth->Playing());
	}
	if (Loading.IsValid())
	{
		if (!Loading.IsReady()) return;
		TOptional<FScores> Got; { const auto Result = Loading.Get(); Slot = Result.Key; Got = Result.Value; } Loading = {}; bCanSave = Got.IsSet();
		if (Got)
		{
			Saved = *Got;
			for (int32 I = 0; I < Rules::Sets; ++I) Scores.Best[I] = FMath::Max(Scores.Best[I], Saved.Best[I]);
			if (!bChosen && Mode == EMode::Title) { Scores.Set = Saved.Set; if (int32(Set) != Saved.Set) { Set = Rules::Set(Saved.Set); NewGame(EMode::Title); } }
		}
		PIT_LOG(LogPit, Display, "[BlockPit] best scores loaded from %s: %d, flat %d, Piet Hein %d, annoying %d, last played %d", *Slot, int32(bCanSave), Saved.Best[0], Saved.Best[1], Saved.Best[2], Saved.Set);
	}
	if (Saving.IsValid())
	{
		if (!Saving.IsReady()) return;
		if (!Saving.Get()) { Saved.Set = -1; SaveWait = 20; }
		Saving = {};
	}
	if (Mode != EMode::Title) Best() = FMath::Max(Best(), Game.score);
	if ((SaveWait -= Seconds) > 0 || !bCanSave || Scores == Saved) return;
	Saved = Scores; SaveWait = 5;
	Saving = Async(EAsyncExecution::Thread, [Slot = Slot, What = Scores] { return Save(Slot, What); });
}

bool FPitView::Save(const FString& Slot, const FScores& What)
{
	bool bDone = false;
	try { TArray<uint8> Data; Data.Append(reinterpret_cast<const uint8*>(&What), sizeof What); bDone = UGameplayStatics::SaveDataToSlot(Data, Slot, 0); }
	catch (const std::exception& E) { PIT_LOG(LogPit, Error, "[BlockPit] save failed: %s", UTF8_TO_TCHAR(E.what())); }
	PIT_LOG(LogPit, Display, "[BlockPit] best scores %d, %d, %d saved: %d", What.Best[0], What.Best[1], What.Best[2], bDone);
	return bDone;
}

// Circle on the title or pause screen, twice within three seconds.
void FPitView::AskQuit()
{
	if (QuitAsk <= 0) { QuitAsk = 3; return; }
	PIT_LOG(LogPit, Display, "[BlockPit] quit from the menu");
	FPlatformMisc::RequestExit(false, TEXT("BlockPit menu"));
}

bool FPitView::Start(UWorld* InWorld)
{
	Player = InWorld->GetFirstPlayerController();
	if (!Player.IsValid()) return false;
	TArray<AActor*> Remove;
	for (TActorIterator<AActor> It(InWorld); It; ++It)
	{
		if (ACameraActor* Found = Cast<ACameraActor>(*It)) Camera = Found;
		if (It->ActorHasTag(TEXT("Demo"))) Remove.Add(*It);
		if (It->ActorHasTag(TEXT("PieceLamp"))) Lamps.Add({*It, It->GetActorLocation() - Place({2, 3, 6})});
		if (It->ActorHasTag(TEXT("Spark"))) Sparks.Add({*It, It->GetActorLocation()});
	}
	if (!Camera.IsValid()) return false;
	World = InWorld;
	for (AActor* Actor : Remove) Actor->Destroy();
	if (APawn* Pawn = Player->GetPawn()) { Player->UnPossess(); Pawn->Destroy(); }
	Player->SetViewTarget(Camera.Get());
	CameraPlace = Camera->GetActorLocation(); CameraTurn = Camera->GetActorQuat();
	Zoom = ZoomShown = Camera->GetCameraComponent()->FieldOfView;

	Font.Reset(LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto")));
	PIT_LOG(LogPit, Display, "[BlockPit] font: %s, drawn at run time: %d", *GetNameSafe(Font.Get()), Font && Font->FontCacheType == EFontCacheType::Runtime);
	Block.Reset(Load<UStaticMesh>(TEXT("SM_Block")));
	for (int32 I = 0; I < 5; ++I) Layer[I].Reset(Load<UMaterialInterface>(*FString::Printf(TEXT("MI_Layer%d"), I)));
	Piece.Reset(Load<UMaterialInterface>(TEXT("MI_Piece")));
	Ghost.Reset(Load<UMaterialInterface>(TEXT("M_Ghost")));
	Burst.Reset(UMaterialInstanceDynamic::Create(Piece.Get(), InWorld));
	Burst->SetVectorParameterValue(TEXT("Color"), FLinearColor(.75f, .95f, 1));
	Flash.Reset(UMaterialInstanceDynamic::Create(Ghost.Get(), InWorld));

	for (int32 Z = 0; Z < Top; ++Z) for (int32 X = 0; X < W; ++X) for (int32 Y = 0; Y < W; ++Y) Pit[Z][X][Y] = Spawn(Layer[Z % 5].Get(), 1, true);
	for (int32 I = 0; I < Rules::Most; ++I)
	{
		Falling[I] = Spawn(Piece.Get(), 1, true); Shadow[I] = Spawn(Ghost.Get(), .98f, false);
		Landed[I] = Spawn(Flash.Get(), 1, false); Next[I] = Spawn(Piece.Get(), .4f, false);
	}
#if !PLATFORM_WINDOWS
	int User = 0;
	const int Got = sceUserServiceGetInitialUser(&User);
	Pad = scePadGetHandle(User, 0, 0);
	const int ModeSet = Pad >= 0 ? scePadSetVibrationMode(Pad, 2) : -1;      // 2: plain two-motor rumble
	PIT_LOG(LogPit, Display, "[BlockPit] rumble: user %x, controller %x, mode %x", Got, Pad, ModeSet);
#endif
	bAuto = FParse::Param(FCommandLine::Get(), TEXT("BlockPitAuto"));
	auto MakeFont = [](const TCHAR* Name) { return MakeShared<FStandaloneCompositeFont>(NAME_None, Raw(FString(Name) + TEXT(".ttf")), EFontHinting::Default, EFontLoadingPolicy::LazyLoad); };
	Letters = MakeFont(TEXT("TiltNeon")); Sign = MakeFont(TEXT("Monoton"));
	StartSound();
	Loading = Async(EAsyncExecution::Thread, [Name = FString(bAuto ? TEXT("BlockPitTest") : TEXT("BlockPit"))]() -> TPair<FString, TOptional<FScores>>      // tests must not touch the player's score
	{
#if !PLATFORM_WINDOWS
		// -BlockPitClean=<folder to keep>: deletes this app's other save folders (leftovers of tests).
		FString Keep;
		if (FParse::Value(FCommandLine::Get(), TEXT("BlockPitClean="), Keep)) try
		{
			int User = 0; sceUserServiceGetInitialUser(&User);
			const UnrealProspero::SaveData::Catalog Catalog(786432);
			for (const std::string& Folder : Catalog.List(User))
			{
				const bool bKeep = Keep == UTF8_TO_TCHAR(Folder.c_str());
				if (!bKeep) Catalog.Delete(User, Folder);
				PIT_LOG(LogPit, Display, "[BlockPit] save folder %hs: %s", Folder.c_str(), bKeep ? TEXT("kept") : TEXT("deleted"));
			}
		}
		catch (const std::exception& E) { PIT_LOG(LogPit, Error, "[BlockPit] cleaning failed: %s", UTF8_TO_TCHAR(E.what())); }
#endif
		// A save that broke halfway can't be read or replaced; then the next name is used.
		for (const TCHAR* Suffix : {TEXT(""), TEXT("2"), TEXT("3")}) try
		{
			TArray<uint8> Data; FScores Got;
			if (UGameplayStatics::LoadDataFromSlot(Data, Name + Suffix, 0))
			{
				if (Data.Num() == sizeof Got) FMemory::Memcpy(&Got, Data.GetData(), sizeof Got);
				else if (Data.Num() == sizeof(int32)) FMemory::Memcpy(&Got.Best[0], Data.GetData(), sizeof(int32));        // v0.1.0-beta.1 knew only the flat pieces
				for (int32& B : Got.Best) B = FMath::Max(0, B);
				Got.Set = FMath::Clamp(Got.Set, 0, Rules::Sets - 1);
			}
			return {Name + Suffix, TOptional<FScores>(Got)};
		}
		catch (const std::exception& E) { PIT_LOG(LogPit, Error, "[BlockPit] load of %s failed: %s", *(Name + Suffix), UTF8_TO_TCHAR(E.what())); }
		return {Name, TOptional<FScores>()};
	});
	if (int32 Asked = 0; FParse::Value(FCommandLine::Get(), TEXT("BlockPitSet="), Asked)) { Set = Rules::Set(FMath::Clamp(Asked, 0, Rules::Sets - 1)); bChosen = true; }      // -BlockPitSet=0..2: which pieces
	NewGame(bAuto ? EMode::Play : EMode::Title);
	PIT_LOG(LogPit, Display, "[BlockPit] game ready: %d lamps, %d sparks", Lamps.Num(), Sparks.Num());
	return true;
}

UStaticMeshComponent* FPitView::Spawn(UMaterialInterface* Material, float Size, bool bShadow)
{
	AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>();
	UStaticMeshComponent* C = Actor->GetStaticMeshComponent();
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(Block.Get());
	C->SetMaterial(0, Material);
	C->SetCastShadow(bShadow);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetWorldScale3D(FVector(Size));
	C->SetVisibility(false);
	return C;
}

void FPitView::NewGame(EMode InMode)
{
	Game = Rules::Game(FPlatformTime::Cycles() | 1, Set);
	if (InMode == EMode::Play) Scores.Set = int32(Set);
	Mode = InMode; PlannedFor = -1; Heading = -1; Clearing = Sinking = OverFor = 0; LandedFor = 1; LevelFor = 9; bFresh = true;
	ShowPit();
}

void FPitView::ReadPad(float Seconds)
{
	APlayerController* P = Player.Get();
	static const FKey Keys[KeyCount] = {EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_FaceButton_Right,
		EKeys::Gamepad_FaceButton_Left, EKeys::Gamepad_FaceButton_Top, EKeys::Gamepad_LeftShoulder, EKeys::Gamepad_RightShoulder, EKeys::Gamepad_Special_Right};
	const float SX = P->GetInputAnalogKeyState(EKeys::Gamepad_LeftX), SY = P->GetInputAnalogKeyState(EKeys::Gamepad_LeftY);
	for (int32 I = 0; I < KeyCount; ++I)
	{
		bool bNow = P->IsInputKeyDown(Keys[I]);
		// The left stick works like the d-pad, along whichever way it is pushed further. It lets go a little later than it takes hold.
		const float Hold = bDown[I] ? .4f : .55f;
		if (I == Up) bNow |= SY > Hold && SY > FMath::Abs(SX);
		if (I == Down) bNow |= -SY > Hold && -SY > FMath::Abs(SX);
		if (I == Left) bNow |= -SX > Hold && -SX >= FMath::Abs(SY);
		if (I == Right) bNow |= SX > Hold && SX >= FMath::Abs(SY);
		bPressed[I] = bNow && !bDown[I]; bDown[I] = bNow;
	}
	// Holding a direction repeats it.
	for (int32 I = Up; I <= Right; ++I) if (bPressed[I]) { Heading = I; Repeat = .2f; }
	if (Heading >= 0 && !bDown[Heading]) Heading = -1;
	if (Heading >= 0 && !bPressed[Heading] && (Repeat -= Seconds) <= 0) { bPressed[Heading] = true; Repeat = .075f; }
}

void FPitView::Tick(float Seconds)
{
	if (!Player.IsValid() || !Camera.IsValid()) return;
	Seconds = FMath::Min(Seconds, .1f); Clock += Seconds;
	ReadPad(Seconds);
	Synth->music = Mode == EMode::Paused ? .45f : 1;
	QuitAsk = Mode == EMode::Title || Mode == EMode::Paused ? QuitAsk - Seconds : 0;
	switch (Mode)
	{
	case EMode::Title:
		if (bPressed[Circle]) AskQuit();
		if (bPressed[Left] != bPressed[Right])
		{
			Set = Rules::Set((int32(Set) + (bPressed[Right] ? 1 : Rules::Sets - 1)) % Rules::Sets); bChosen = true;
			Synth->Play(Sound::Cue::Move, 1); NewGame(EMode::Title); break;
		}
		if (bPressed[Cross] || bPressed[Options]) { NewGame(EMode::Play); Say(Sound::Cue::Start); } else { Demo(Seconds); Play(Seconds); } break;
	case EMode::Play:
		if (bAuto) Demo(Seconds);
		else if (bPressed[Options]) { Pause(); break; }
		Play(Seconds); break;
	case EMode::Paused:
		if (bPressed[Options] || bPressed[Cross]) { Mode = EMode::Play; Say(Sound::Cue::Pause); }
		else if (bPressed[Square]) { NewGame(EMode::Play); Say(Sound::Cue::Start); }
		else if (bPressed[Circle]) AskQuit();
		else if (bPressed[L1]) Synth->Skip(-1);
		else if (bPressed[R1]) Synth->Skip(1);
		else if (bPressed[Triangle]) NewGame(EMode::Title);
		break;
	case EMode::Over:
		OverFor += Seconds;
		if (bAuto && OverFor > 3) NewGame(EMode::Play);
		else if (OverFor > .8f && bPressed[Cross]) { NewGame(EMode::Play); Say(Sound::Cue::Start); }
		else if (OverFor > .8f && bPressed[Triangle]) NewGame(EMode::Title);
		break;
	}
	KeepBest(Seconds);
	ShowPiece(Seconds);
	MoveCamera(Seconds);
	if (RumbleLeft > 0 && (RumbleLeft -= Seconds) <= 0) StopRumble();
	for (const FFollower& S : Sparks) if (S.Actor.IsValid())
	{
		const float Z = 100 + FMath::Fmod(S.Offset.Z + Clock * 14, 950.f);
		S.Actor->SetActorLocation(FVector(S.Offset.X + 12 * FMath::Sin(Clock * .7f + S.Offset.Y), S.Offset.Y + 12 * FMath::Cos(Clock * .6f + S.Offset.X), Z));
	}
}

void FPitView::Play(float Seconds)
{
	LandedFor += Seconds; LevelFor += Seconds;
	if (Clearing > 0)       // the full layers burst; the game waits
	{
		if ((Clearing -= Seconds) <= 0) { Clearing = 0; Sinking = SinkTime; }
		ShowPit(); return;
	}
	if (Sinking > 0) { Sinking = FMath::Max(0.f, Sinking - Seconds); ShowPit(); }
	Game.events = 0;
	if (Mode == EMode::Play && !bAuto)
	{
		bool bMoved = false, bTurned = false;
		if (bPressed[Up]) bMoved |= Game.Move(1, 0);
		if (bPressed[Down]) bMoved |= Game.Move(-1, 0);
		if (bPressed[Left]) bMoved |= Game.Move(0, -1);
		if (bPressed[Right]) bMoved |= Game.Move(0, 1);
		if (bPressed[Square]) bTurned |= Game.Rotate(Rules::TipLeft);
		if (bPressed[Circle]) bTurned |= Game.Rotate(Rules::TipRight);
		if (bPressed[Triangle]) bTurned |= Game.Rotate(Rules::TipAway);
		if (bPressed[L1]) bTurned |= Game.Rotate(Rules::SpinLeft);
		if (bPressed[R1]) bTurned |= Game.Rotate(Rules::SpinRight);
		if (bMoved) Say(Sound::Cue::Move);
		if (bTurned) Say(Sound::Cue::Turn);
		if (bPressed[Cross]) Game.Drop();
	}
	if (!(Game.events & Rules::Landed)) Game.Step(Seconds);
	React();
}

// The game plays itself: behind the title, and in tests (-BlockPitAuto).
void FPitView::Demo(float Seconds)
{
	if (Clearing > 0 || (DemoWait -= Seconds) > 0) return;
	DemoWait = .11f;
	if (PlannedFor != Game.pieces) { Plan = Game.Best(); PlannedFor = Game.pieces; DemoWait = .25f; return; }
	Game.events = 0;
	const bool bTurned = Game.turn.x == Plan.turn.x && Game.turn.y == Plan.turn.y;
	if (Plan.found && !bTurned && Game.Fits(Game.piece, Plan.turn, Game.pos)) { Game.turn = Plan.turn; DemoWait = .25f; return; }
	const int DX = FMath::Sign(Plan.x - Game.pos.x), DY = FMath::Sign(Plan.y - Game.pos.y);
	if (Plan.found && ((DX && Game.Move(DX, 0)) || (DY && Game.Move(0, DY)))) return;
	if (Plan.found && !bTurned && Game.Fits(Game.piece, Plan.turn, Game.pos)) { Game.turn = Plan.turn; return; }
	Game.Drop(); DemoWait = .3f; React();
}

void FPitView::React()
{
	const unsigned E = Game.events;
	if (E & Rules::Landed)
	{
		LandedFor = 0; bFresh = true;
		if (E & Rules::Dropped) Shake = 1;
		if (!(E & Rules::Over)) Say(E & Rules::Cleared ? Sound::Cue::Clear : E & Rules::Dropped ? Sound::Cue::Drop : Sound::Cue::Land, E & Rules::Cleared ? int32(Game.full.size()) : 1);
		if (E & Rules::Cleared) { Clearing = ClearTime; Shake = 1.6f; Rumble(0, 55, .12f); }
		if (E & Rules::LevelUp) { LevelFor = 0; Say(Sound::Cue::Level); }
		ShowPit();
	}
	if (E & Rules::Over)
	{
		if (Mode == EMode::Title) { NewGame(EMode::Title); return; }
		Best() = FMath::Max(Best(), Game.score); Mode = EMode::Over; OverFor = 0; Say(Sound::Cue::Over);
		PIT_LOG(LogPit, Display, "[BlockPit] game over: %d points, level %d, %d layers, %d pieces", Game.score, Game.level, Game.layers, Game.pieces);
	}
	else if (E & Rules::Cleared) PIT_LOG(LogPit, Display, "[BlockPit] cleared %d, total %d layers, level %d, %d points", int32(Game.full.size()), Game.layers, Game.level, Game.score);
	Game.events = 0;
}

void FPitView::ShowPit()
{
	const bool bBurst = Clearing > 0;
	const float T = 1 - Clearing / ClearTime;                                        // 0 to 1 while bursting
	const float Fall = FMath::Square(Sinking / SinkTime);                             // 1 to 0 while the rest sinks
	if (bBurst && Burst) Burst->SetScalarParameterValue(TEXT("Glow"), FMath::Lerp(16.f, 3.f, T));
	int32 Under[Top] = {};                                                           // how many layers went from below each layer
	if (Sinking > 0)
	{
		int32 To = 0, Gone = 0;
		for (int32 Z = 0; Z < Top; ++Z) { if (std::find(Game.full.begin(), Game.full.end(), Z) != Game.full.end()) ++Gone; else Under[To++] = Gone; }
	}
	for (int32 Z = 0; Z < Top; ++Z)
	{
		const bool bFull = bBurst && std::find(Game.full.begin(), Game.full.end(), Z) != Game.full.end();
		for (int32 X = 0; X < W; ++X) for (int32 Y = 0; Y < W; ++Y)
		{
			UStaticMeshComponent* C = Pit[Z][X][Y].Get();
			if (!C) continue;
			if (!(bBurst ? Game.before : Game.grid)[Z][X][Y]) { Hide(C); continue; }
			UMaterialInterface* M = bFull ? static_cast<UMaterialInterface*>(Burst.Get()) : Layer[Z % 5].Get();
			if (C->GetMaterial(0) != M) C->SetMaterial(0, M);
			FVector At = Place({X, Y, Z}); float Size = 1; FQuat Turn = FQuat::Identity;
			if (bFull)      // from the middle outwards, each block jumps up, spins and shrinks away
			{
				const float Late = FMath::Clamp((T - .09f * (FMath::Abs(X - 2) + FMath::Abs(Y - 2))) / .6f, 0.f, 1.f);
				At.Z += 90 * Late; Size = FMath::Max(.02f, 1 - Late * Late); Turn = FQuat(FVector(X - 2.1f, Y - 1.9f, .5f).GetSafeNormal(), Late * 2.5f);
			}
			else At.Z += Under[Z] * 100 * Fall;
			Put(C, At, Turn, Size);
		}
	}
}

void FPitView::ShowPiece(float Seconds)
{
	const bool bShow = !Game.over && Clearing <= 0;
	const FVector Goal = Place(Game.pos); const FQuat GoalTurn = Quat(Game.turn);
	if (bFresh) { PiecePlace = Goal + FVector(0, 0, 130); PieceTurn = GoalTurn; bFresh = Clearing > 0; }
	const float Rate = 1 - FMath::Exp(-20 * Seconds);
	PiecePlace = FMath::Lerp(PiecePlace, Goal, Rate); PieceTurn = FQuat::Slerp(PieceTurn, GoalTurn, Rate);
	const auto GhostCells = Game.Cells(Game.over ? Game.pos : Game.Ghost());
	const float Fade = FMath::Clamp(LandedFor / .35f, 0.f, 1.f);
	if (Flash) Flash->SetScalarParameterValue(TEXT("Glow"), 5 * FMath::Square(1 - Fade));
	const FQuat Spin(FRotator(0, Clock * 40, 0));
	FVector Middle = FVector::ZeroVector;
	for (Cell C : Game.next) Middle += Vec(C) / Game.next.n;
	for (int32 I = 0; I < Rules::Most; ++I)
	{
		const FVector Offset = Vec(Game.piece[I]) * 100;
		if (bShow && I < Game.piece.n)
		{
			Put(Falling[I].Get(), PiecePlace + PieceTurn.RotateVector(Offset), PieceTurn, 1);
			if (GhostCells[0] == Game.pos) Hide(Shadow[I].Get()); else Put(Shadow[I].Get(), Place(GhostCells[I]), FQuat::Identity, .98f);
		}
		else { Hide(Falling[I].Get()); Hide(Shadow[I].Get()); }
		if (Fade < 1 && Clearing <= 0 && I < Game.landed.n) Put(Landed[I].Get(), Place(Game.landed[I]), FQuat::Identity, 1.03f + .12f * Fade); else Hide(Landed[I].Get());
		if (I < Game.next.n) Put(Next[I].Get(), NextPlace + Spin.RotateVector((Vec(Game.next[I]) - Middle) * 40), Spin, .4f); else Hide(Next[I].Get());
	}
	if (bShow) for (const FFollower& L : Lamps) if (L.Actor.IsValid()) L.Actor->SetActorLocation(PiecePlace + L.Offset);
}

void FPitView::MoveCamera(float Seconds)
{
	APlayerController* P = Player.Get();
	auto Stick = [P](const FKey& Key) { const float V = P->GetInputAnalogKeyState(Key); return FMath::Abs(V) < .12f ? 0.f : V; };
	const FVector2D Goal(Stick(EKeys::Gamepad_RightX) * 7, Stick(EKeys::Gamepad_RightY) * 6);      // degrees: only a little
	Look = FMath::Lerp(Look, Goal, 1 - FMath::Exp(-7 * Seconds));
	Zoom = FMath::Clamp(Zoom + (Stick(EKeys::Gamepad_LeftTriggerAxis) - Stick(EKeys::Gamepad_RightTriggerAxis)) * 40 * Seconds, 52.f, 96.f);
	ZoomShown = FMath::Lerp(ZoomShown, Zoom, 1 - FMath::Exp(-10 * Seconds));
	Shake *= FMath::Exp(-9 * Seconds);
	const FQuat Turn = CameraTurn * FQuat(FRotator(Look.Y, Look.X, 0));
	Camera->SetActorLocationAndRotation(CameraPlace + FVector(0, 0, -14 * Shake * FMath::Cos(Clock * 38)), Turn);
	Camera->GetCameraComponent()->SetFieldOfView(ZoomShown);
}

void FPitView::Rumble(int32 Strong, int32 Light, float Seconds)
{
	if (Mode == EMode::Title) return;
#if !PLATFORM_WINDOWS
	if (Pad < 0) return;
	const FPadVibration V{uint8(Strong), uint8(Light)};
	const int Result = scePadSetVibration(Pad, &V);
	static int Said = 1; if (Result != Said) { Said = Result; PIT_LOG(LogPit, Display, "[BlockPit] rumble answer %x", Result); }
#endif
	RumbleLeft = Seconds;
}

void FPitView::StopRumble()
{
	RumbleLeft = 0;
#if !PLATFORM_WINDOWS
	const FPadVibration V{0, 0};
	if (Pad >= 0) scePadSetVibration(Pad, &V);
#endif
}

void FPitView::Text(UCanvas* Canvas, const FString& What, float X, float Y, int32 Size, FLinearColor Colour, bool bCentre, bool bSign)
{
	const float S = Canvas->SizeY / 1080.f, Alpha = Colour.A;
	FCanvasTextItem Item(FVector2D::ZeroVector, FText::FromString(What), FSlateFontInfo(TSharedPtr<const FCompositeFont>(bSign ? Sign : Letters), FMath::RoundToFloat(Size * S * .75f)), Colour);
	Item.Font = Font.Get();      // Unreal skips the text without it, though it draws with the font named above
	Item.bCentreX = bCentre;
	auto Put = [&](float DX, float DY, float A) { Item.Position = FVector2D(X * S + DX, Y * S + DY); Item.SetColor(Colour.CopyWithNewOpacity(A * Alpha)); Canvas->DrawItem(Item); };
	if (Size >= 100) for (int32 Ring = 1; Ring <= 3; ++Ring) for (int32 I = 0; I < 10; ++I)      // big words glow like a neon sign
	{
		const float Angle = (I + Ring * .5f) * UE_TWO_PI / 10, Far = Ring * Size * S * .028f;
		Put(FMath::Cos(Angle) * Far, FMath::Sin(Angle) * Far, .075f / Ring);
	}
	Put(0, 0, 1);
}

void FPitView::Draw(UCanvas* Canvas)
{
	if (!Font) return;
	const float Middle = Canvas->SizeX * 540.f / Canvas->SizeY;
	auto Shade = [&](float Alpha) { FCanvasTileItem Tile(FVector2D::ZeroVector, FVector2D(Canvas->SizeX, Canvas->SizeY), FLinearColor(0, 0, .02f, Alpha)); Tile.BlendMode = SE_BLEND_Translucent; Canvas->DrawItem(Tile); };
	const FLinearColor Quiet = White.CopyWithNewOpacity(.75f);
	if (Mode == EMode::Title)
	{
		Shade(.35f);
		Text(Canvas, TEXT("BLOCKPIT"), Middle, 290, 190, Cyan, true, true);
		if (FMath::Fmod(Clock, 1.2f) < .85f) Text(Canvas, TEXT("Press Cross to play"), Middle, 590, 50, White, true);
		Text(Canvas, FString::Printf(TEXT("<   %s   >"), SetNames[int32(Set)]), Middle, 672, 46, Orange, true);
		Text(Canvas, SetHelp[int32(Set)], Middle, 730, 26, White, true);
		if (Best() > 0) Text(Canvas, TEXT("Best ") + FString::FormatAsNumber(Best()), Middle, 768, 32, Orange, true);
		Text(Canvas, QuitAsk > 0 ? TEXT("Press Circle again to quit") : TEXT("Circle: quit"), Middle, 824, 30, QuitAsk > 0 ? Pink : Cyan, true);
		Text(Canvas, TEXT("A game by Pibbles     github.com/pibblesdev"), Middle, 880, 32, Orange, true);
		Text(Canvas, TEXT("v0.1.0-beta.2"), Middle, 925, 24, Quiet, true);
		Text(Canvas, TEXT("Music: Bogart VGM, Kim Lightyear, The Cynic Project     Fonts: Vernon Adams, The Tilt Project"), Middle, 968, 22, Quiet, true);
		Text(Canvas, TEXT("Runs on the PS5 thanks to UnrealProspero and AnyDevKit"), Middle, 995, 22, Quiet, true);
		// Epic's licence asks for these two lines, word for word.
		Text(Canvas, TEXT("BlockPit uses Unreal\u00AE Engine. Unreal\u00AE is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere."), Middle, 1024, 20, Quiet, true);
		Text(Canvas, TEXT("Unreal\u00AE Engine, Copyright 1998 \u2013 2026, Epic Games, Inc. All rights reserved."), Middle, 1049, 20, Quiet, true);
		return;
	}
	const TCHAR* Names[] = {TEXT("SCORE"), TEXT("LEVEL"), TEXT("LAYERS"), TEXT("BEST")};
	const int32 Values[] = {Game.score, Game.level, Game.layers, FMath::Max(Best(), Game.score)};
	for (int32 I = 0; I < 4; ++I)
	{
		Text(Canvas, Names[I], 90, 150 + I * 130, 30, Cyan);
		Text(Canvas, FString::FormatAsNumber(Values[I]), 90, 183 + I * 130, 58, White);
	}
	Text(Canvas, SetNames[int32(Set)], 90, 680, 30, Orange);
	const FVector At = Canvas->Project(NextPlace + FVector(105, 0, 0));
	if (At.Z > 0) Text(Canvas, TEXT("NEXT"), At.X * 1080 / Canvas->SizeY, At.Y * 1080 / Canvas->SizeY - 30, 30, Cyan, true);
	if (LevelFor < 1.6f && Mode == EMode::Play) Text(Canvas, FString::Printf(TEXT("LEVEL %d"), Game.level), Middle, 420 - LevelFor * 40, 110, Orange.CopyWithNewOpacity(FMath::Clamp((1.6f - LevelFor) * 2, 0.f, 1.f)), true);
	if (Mode == EMode::Paused)
	{
		Shade(.65f);
		Text(Canvas, TEXT("PAUSED"), Middle, 150, 120, Cyan, true, true);
		const TCHAR* Help[][2] = {{TEXT("D-pad / left stick"), TEXT("move")}, {TEXT("Square / Circle"), TEXT("tip left / right")}, {TEXT("Triangle"), TEXT("tip away")}, {TEXT("L1 / R1"), TEXT("spin")},
			{TEXT("Cross"), TEXT("drop")}, {TEXT("Right stick"), TEXT("look around")}, {TEXT("L2 / R2"), TEXT("zoom out / in")}};
		for (int32 I = 0; I < 7; ++I) { Text(Canvas, Help[I][0], Middle - 350, 370 + I * 52, 34, White); Text(Canvas, Help[I][1], Middle + 90, 370 + I * 52, 34, Cyan); }
		Text(Canvas, TEXT("Options: continue     Square: start again     Triangle: title"), Middle, 780, 38, Orange, true);
		Text(Canvas, QuitAsk > 0 ? TEXT("Press Circle again to quit") : TEXT("Circle: quit"), Middle, 950, 34, QuitAsk > 0 ? Pink : Orange, true);
		Text(Canvas, TEXT("BlockPit v0.1.0-beta.2     github.com/pibblesdev"), Middle, 1030, 24, Quiet, true);
		const int32 Track = Synth->Playing();
		if (Track >= 0) Text(Canvas, FString(TEXT("L1 / R1: change music     Now: ")) + TrackList[Track].Title, Middle, 870, 30, Pink, true);
	}
	if (Mode == EMode::Over)
	{
		Shade(FMath::Min(.6f, OverFor));
		Text(Canvas, TEXT("GAME OVER"), Middle, 280, 140, Pink, true, true);
		Text(Canvas, FString::FormatAsNumber(Game.score) + TEXT(" points"), Middle, 500, 64, White, true);
		if (Game.score > 0 && Game.score >= Best()) Text(Canvas, TEXT("NEW BEST!"), Middle, 580, 46, Cyan, true);
		if (OverFor > .8f) Text(Canvas, TEXT("Cross: play again     Triangle: title"), Middle, 670, 42, Orange, true);
	}
}
