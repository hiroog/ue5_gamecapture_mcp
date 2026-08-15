// RemoteCapture
// vim:ts=4 sw=4 noet:

#pragma once

#include "CoreMinimal.h"
#include "ICaptureBackend.h"

namespace RemoteCapture {

//-----------------------------------------------------------------------------
// Captures through the engine screenshot pipeline.
//
//   FScreenshotRequest::RequestScreenshot( bShowUI, bRestrictToGameViewport )
//
// bShowUI=true composites Slate/UMG on top, so we get exactly what the player
// sees. bRestrictToGameViewport=true keeps PIE from capturing the whole editor
// window, which is what makes this path usable in the editor at all.
//-----------------------------------------------------------------------------

class FScreenshotBackend : public ICaptureBackend {
public:
	virtual ~FScreenshotBackend();

	void	Initialize() override;
	void	Shutdown() override;
	bool	BeginCapture( const FCaptureRequest& Request, FString& OutError ) override;
	bool	IsCapturePending() const override	{ return bCapturePending; }
	void	CancelCapture() override			{ bCapturePending= false; }

private:
	void	HandleScreenshotCaptured( int32 Width, int32 Height, const TArray<FColor>& Colors );

	FDelegateHandle		RequestDelegateHandle;
	FDelegateHandle		ViewportDelegateHandle;
	bool				bCapturePending		= false;
	bool				bInitialized		= false;
};

} // namespace RemoteCapture
