#include "BlockPit.h"
#include "Modules/ModuleManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Parse.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "GameFramework/HUD.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "PitView.h"
#include "PitLog.h"
#include <stdexcept>

DEFINE_LOG_CATEGORY_STATIC(LogBlockPit, Log, All);

#if !PLATFORM_WINDOWS
// Debugging aid: writes every C++ exception to the log at the moment it is thrown, with the callers' addresses.
// The linker sends all throws here (--wrap=__cxa_throw in BlockPit.Target.cs). Addresses are relative to BlockPitAnchor (see the .map file).
#include <typeinfo>
#include <unwind.h>
extern "C" void BlockPitAnchor() {}
extern "C" [[noreturn]] void __real___cxa_throw(void*, std::type_info*, void (*)(void*));
extern "C" [[noreturn]] void __wrap___cxa_throw(void* Object, std::type_info* Type, void (*Destroy)(void*))
{
	struct FTrace { int Count = 0; long long At[24]; } Trace;
	_Unwind_Backtrace([](_Unwind_Context* Context, void* Data)
	{
		FTrace& T = *static_cast<FTrace*>(Data);
		if (T.Count == 24) return _URC_END_OF_STACK;
		T.At[T.Count++] = (long long)_Unwind_GetIP(Context) - (long long)&BlockPitAnchor;
		return _URC_NO_REASON;
	}, &Trace);
	const char* Name = Type->name();
	const bool bStandard = !FCStringAnsi::Strncmp(Name, "St", 2) || FCStringAnsi::Strstr(Name, "UnrealProspero");
	FString Callers;
	for (int Index = 0; Index < Trace.Count; ++Index) Callers += FString::Printf(TEXT(" %lld"), Trace.At[Index]);
	FPlatformMisc::LowLevelOutputDebugStringf(TEXT("[BlockPit] THROWN on thread %u: %hs: %hs\n[BlockPit] THROWN from%s\n"), FPlatformTLS::GetCurrentThreadId(), Name, bStandard ? static_cast<std::exception*>(Object)->what() : "?", *Callers);
	__real___cxa_throw(Object, Type, Destroy);
}
#endif

// -BlockPitFailThread: a background thread that fails on purpose, to check that the log says so.
struct FFailingThread : FRunnable
{
	virtual uint32 Run() override { throw std::runtime_error("failed on purpose"); }
};

// The canvas that is part of the picture; Unreal hands out only the one for debug text.
struct FPeek : AHUD { static UCanvas* Get(AHUD* HUD) { return HUD->*(&FPeek::Canvas); } };

// Writes "[BlockPit] screen ready" once frames are being made. With -BlockPitQuitAfter=N, ends the game cleanly after N seconds.
class FBlockPitModule : public FDefaultGameModuleImpl
{
	virtual void StartupModule() override
	{
		if (GIsEditor || IsRunningCommandlet()) return;
		FParse::Value(FCommandLine::Get(), TEXT("BlockPitQuitAfter="), QuitAfter);
		FParse::Value(FCommandLine::Get(), TEXT("BlockPitShot="), Shot);
		Handle = FCoreDelegates::OnEndFrame.AddRaw(this, &FBlockPitModule::EndFrame);
		FWorldDelegates::OnWorldTickStart.AddLambda([this](UWorld* World, ELevelTick, float Seconds)
		{
			if (bEnded || !World->IsGameWorld() || !World->HasBegunPlay()) return;
			if (!View || View->GetWorld() != World) { View = MakeUnique<FPitView>(); if (!View->Start(World)) { View.Reset(); return; } }
			View->Tick(Seconds);
		});
		AHUD::OnHUDPostRender.AddLambda([this](AHUD* HUD, UCanvas*) { if (UCanvas* Canvas = FPeek::Get(HUD); View && Canvas) View->Draw(Canvas); });
		FCoreDelegates::OnEnginePreExit.AddLambda([this] { bEnded = true; View.Reset(); });      // while sound and saving still work
		FCoreDelegates::ApplicationWillDeactivateDelegate.AddLambda([this] { if (View) View->Pause(); });
	}
	virtual void ShutdownModule() override { FCoreDelegates::OnEndFrame.Remove(Handle); View.Reset(); }

	void EndFrame()
	{
		if (!GEngine || !GEngine->GameViewport || !GEngine->GameViewport->GetWorld()) return;
		const double Now = FPlatformTime::Seconds();
		if (++Frames == 10)
		{
			Start = Now;
			PIT_LOG(LogBlockPit, Display, "[BlockPit] screen ready");
			if (FParse::Param(FCommandLine::Get(), TEXT("BlockPitFailThread"))) FRunnableThread::Create(new FFailingThread, TEXT("BlockPitFailing"));
		}
		if (Frames > 10 && Shot > 0 && Now - Start > Shot * (Shots + 1))      // -BlockPitShot=N: saves a picture every N seconds
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("shot%d.png"), Shots++ % 8), false, false);
		if (Frames >= 10 && Now - Beat >= 5)
		{
			if (Beat > 0) PIT_LOG(LogBlockPit, Display, "[BlockPit] alive, frame %lld, %.1f frames per second", Frames, (Frames - BeatFrame) / (Now - Beat));
			Beat = Now;
			BeatFrame = Frames;
		}
		if (Frames > 10 && QuitAfter > 0 && !bQuitting && Now - Start > QuitAfter)
		{
			bQuitting = true;
			PIT_LOG(LogBlockPit, Display, "[BlockPit] quitting after %.0f s, %.1f frames per second", Now - Start, (Frames - 10) / (Now - Start));
			FPlatformMisc::RequestExit(false, TEXT("BlockPitQuitAfter"));
		}
	}

	FDelegateHandle Handle;
	double Start = 0;
	double Beat = 0;
	int64 BeatFrame = 0;
	float QuitAfter = 0;
	int64 Frames = 0;
	bool bQuitting = false, bEnded = false;
	float Shot = 0;
	int32 Shots = 0;
	TUniquePtr<FPitView> View;
};

IMPLEMENT_PRIMARY_GAME_MODULE(FBlockPitModule, BlockPit, "BlockPit");
