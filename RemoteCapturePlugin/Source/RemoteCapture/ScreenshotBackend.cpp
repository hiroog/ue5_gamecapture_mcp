// RemoteCapture
// vim:ts=4 sw=4 noet:

#include "ScreenshotBackend.h"
#include "RemoteCapturePlugin.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"


namespace RemoteCapture {

FScreenshotBackend::~FScreenshotBackend()
{
	Shutdown();
}


void	FScreenshotBackend::Initialize()
{
	if( bInitialized ){
		return;
	}
	// FScreenshotRequest and UGameViewportClient each own a static
	// FOnScreenshotCaptured. Which one the engine broadcasts is an
	// implementation detail we can't see from the installed headers, so bind
	// both -- bCapturePending makes the second one a no-op.
	RequestDelegateHandle= FScreenshotRequest::OnScreenshotCaptured().AddRaw(
			this, &FScreenshotBackend::HandleScreenshotCaptured );
	ViewportDelegateHandle= UGameViewportClient::OnScreenshotCaptured().AddRaw(
			this, &FScreenshotBackend::HandleScreenshotCaptured );
	bInitialized= true;
}


void	FScreenshotBackend::Shutdown()
{
	if( !bInitialized ){
		return;
	}
	FScreenshotRequest::OnScreenshotCaptured().Remove( RequestDelegateHandle );
	UGameViewportClient::OnScreenshotCaptured().Remove( ViewportDelegateHandle );
	RequestDelegateHandle.Reset();
	ViewportDelegateHandle.Reset();
	bCapturePending= false;
	bInitialized= false;
}


bool	FScreenshotBackend::BeginCapture( const FCaptureRequest& Request, FString& OutError )
{
	check( IsInGameThread() );

	if( bCapturePending ){
		OutError= TEXT("a capture is already in progress");
		return	false;
	}
	if( !GEngine || !GEngine->GameViewport ){
		OutError= TEXT("no game viewport (is the game running?)");
		return	false;
	}
	if( FScreenshotRequest::IsScreenshotRequested() ){
		OutError= TEXT("engine screenshot request already queued");
		return	false;
	}

	bCapturePending= true;
	FScreenshotRequest::RequestScreenshot( Request.bShowUI, /*bRestrictToGameViewport=*/true );
	return	true;
}


void	FScreenshotBackend::HandleScreenshotCaptured( int32 Width, int32 Height, const TArray<FColor>& Colors )
{
	if( !bCapturePending ){
		// Not ours -- either a screenshot someone else asked for, or the second
		// of the two delegates firing for the same frame.
		return;
	}
	bCapturePending= false;

	if( Width <= 0 || Height <= 0 || Colors.Num() < Width * Height ){
		OnCaptureFailed.ExecuteIfBound( FString::Printf(
				TEXT("screenshot returned an unusable buffer (%dx%d, %d pixels)"),
				Width, Height, Colors.Num() ) );
		return;
	}
	OnFrameCaptured.ExecuteIfBound( Width, Height, Colors );
}

} // namespace RemoteCapture
