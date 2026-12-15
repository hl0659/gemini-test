// Copyright Ashen Spire. All Rights Reserved.

#include "AshenPIEViewportPin.h"
#include "AshenEditorModule.h"
#include "Containers/Ticker.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Misc/App.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"

// Automation PIE captures (AshenPIE.*, AshenAudit.*, visual_harness, vt2) are graded against references taken at a
// 1280x722 game viewport. PIE's window size is not a reliable way to get that: offscreen (-RenderOffscreen) Slate draws
// its own title bar inside the window (1280x722 window -> 1280x690 viewport), and PIE saves the last window size to
// EditorPerProjectUserSettings, so the 2-client co-op test leaves later sessions at its 640x480 client window.
// While an automation test runs, every PIE game viewport is resized until the viewport itself is exactly 1280x722.
namespace AshenPIEViewportPin
{
	static const FIntPoint Target(1280, 722);
	static constexpr double TimeoutSeconds = 10.0;
	static FDelegateHandle PostPIEStartedHandle;
	static FTSTicker::FDelegateHandle TickHandle;

	static void StopTicking()
	{
		if (TickHandle.IsValid())
		{
			FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
			TickHandle.Reset();
		}
	}

	// Returns true when every PIE game viewport is at Target. Resizes any that are not: the window grows/shrinks by the
	// measured viewport error, so the size of the window chrome (title bar, border) does not need to be known.
	static bool PinAll(int32& OutViewports, FString& OutSizes)
	{
		bool bAllPinned = true;
		OutViewports = 0;
		for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
		{
			UGameViewportClient* Client = Ctx.WorldType == EWorldType::PIE ? Ctx.GameViewport.Get() : nullptr;
			if (!Client || !Client->Viewport)
			{
				continue;
			}
			++OutViewports;
			const FIntPoint Size = Client->Viewport->GetSizeXY();
			OutSizes += FString::Printf(TEXT(" %dx%d"), Size.X, Size.Y);
			if (Size == Target)
			{
				continue;
			}
			bAllPinned = false;
			const TSharedPtr<SWindow> Window = Client->GetWindow();
			if (Window.IsValid() && Size.X > 0 && Size.Y > 0)
			{
				const FVector2f Client2D = FVector2f(Window->GetClientSizeInScreen());
				Window->Resize(Client2D + FVector2f(float(Target.X - Size.X), float(Target.Y - Size.Y)));
			}
		}
		return bAllPinned && OutViewports > 0;
	}

	static void OnPostPIEStarted(bool /*bIsSimulating*/)
	{
		if (!GIsAutomationTesting)
		{
			return; // Interactive PIE keeps whatever window size the user chose.
		}
		StopTicking();
		const double Deadline = FPlatformTime::Seconds() + TimeoutSeconds;
		TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Deadline](float) -> bool
		{
			if (!GEditor || !GEditor->IsPlayingSessionInEditor())
			{
				TickHandle.Reset();
				return false; // PIE ended before the viewport was pinned; the next session starts a new ticker.
			}
			int32 NumViewports = 0;
			FString Sizes;
			if (PinAll(NumViewports, Sizes))
			{
				UE_LOG(LogAshenEditor, Display, TEXT("[PIE_VIEWPORT] pinned %d PIE viewport(s) to %dx%d"), NumViewports, Target.X, Target.Y);
				TickHandle.Reset();
				return false;
			}
			if (FPlatformTime::Seconds() > Deadline)
			{
				UE_LOG(LogAshenEditor, Error, TEXT("[PIE_VIEWPORT] could not pin PIE viewport(s) to %dx%d within %.0f s (sizes:%s)"),
					Target.X, Target.Y, TimeoutSeconds, *Sizes);
				TickHandle.Reset();
				return false;
			}
			return true;
		}));
	}

	void Register()
	{
		PostPIEStartedHandle = FEditorDelegates::PostPIEStarted.AddStatic(&OnPostPIEStarted);
	}

	void Unregister()
	{
		FEditorDelegates::PostPIEStarted.Remove(PostPIEStartedHandle);
		StopTicking();
	}
}
