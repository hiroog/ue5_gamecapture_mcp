// RemoteCapture
// vim:ts=4 sw=4 noet:

#pragma once

#include "CoreMinimal.h"
#include "CaptureProtocol.h"

namespace RemoteCapture {

//-----------------------------------------------------------------------------
// The seam between "how do we get the pixels" and everything else.
//
// v1 ships FScreenshotBackend (engine screenshot pipeline). A backbuffer hook
// (FSlateRenderer::OnBackBufferReadyToPresent + async GPU readback) can be
// dropped in behind this interface when continuous streaming is needed.
//
// All methods are called on the game thread, and both delegates fire there too.
//-----------------------------------------------------------------------------

DECLARE_DELEGATE_ThreeParams( FOnFrameCaptured, int32 /*Width*/, int32 /*Height*/, const TArray<FColor>& /*Pixels*/ );
DECLARE_DELEGATE_OneParam( FOnCaptureFailed, const FString& /*Message*/ );

class ICaptureBackend {
public:
	virtual ~ICaptureBackend() {}

	virtual void	Initialize()	= 0;
	virtual void	Shutdown()		= 0;

	// Starts one capture. Returns false (and fills OutError) if it can't start
	// right now -- no game viewport, previous capture still running, etc.
	virtual bool	BeginCapture( const FCaptureRequest& Request, FString& OutError )	= 0;

	// True while a capture is in progress.
	virtual bool	IsCapturePending() const	= 0;

	// Drops any in-progress capture without firing a delegate.
	virtual void	CancelCapture()	= 0;

	FOnFrameCaptured	OnFrameCaptured;
	FOnCaptureFailed	OnCaptureFailed;
};

} // namespace RemoteCapture
