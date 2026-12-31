// The game's own log lines. Release builds have no Unreal log, so there they go straight to the console's.
#pragma once
#include "CoreMinimal.h"
#if UE_BUILD_SHIPPING
#define PIT_LOG(Category, Level, Format, ...) FPlatformMisc::LowLevelOutputDebugStringf(TEXT(#Category ": " Format "\n"), ##__VA_ARGS__)
#else
#define PIT_LOG(Category, Level, Format, ...) UE_LOG(Category, Level, TEXT(Format), ##__VA_ARGS__)
#endif
