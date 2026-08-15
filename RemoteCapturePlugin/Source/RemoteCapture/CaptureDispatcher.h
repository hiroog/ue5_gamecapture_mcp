// RemoteCapture
// vim:ts=4 sw=4 noet:

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "CaptureProtocol.h"
#include "CaptureResponseQueue.h"
#include "ICaptureBackend.h"
#include <atomic>

namespace RemoteCapture {

//-----------------------------------------------------------------------------
// Owns the request pipeline:
//
//   socket thread  Enqueue()
//        v
//   game thread    Tick() -> backend->BeginCapture()
//        v         (next frame) OnFrameCaptured
//   worker thread  resize + compress
//        v
//   socket thread  Responder->Wait() picks it up
//-----------------------------------------------------------------------------

class FCaptureDispatcher {
public:
	static FCaptureDispatcher&	Get();

	void	Start();
	void	Stop();

	// Called from a connection thread. Returns false if the queue is full.
	bool	Enqueue( const FCaptureRequest& Request, const FCaptureResponseQueuePtr& Responder );

private:
	struct FPendingRequest {
		FCaptureRequest				Request;
		FCaptureResponseQueuePtr	Responder;
	};

	bool	Tick( float DeltaTime );
	void	HandleFrameCaptured( int32 Width, int32 Height, const TArray<FColor>& Colors );
	void	HandleCaptureFailed( const FString& Message );
	void	FailInFlight( const FString& Message );
	static void	Respond( const FPendingRequest& Pending, const TSharedPtr<FCaptureResponse>& Response );

	//-------------------------------------------------------------------------
	FCriticalSection			PendingLock;
	TArray<FPendingRequest>		PendingArray;
	//-------------------------------------------------------------------------
	// Game thread only.
	TUniquePtr<ICaptureBackend>	Backend;
	FPendingRequest				InFlight;
	bool						bHasInFlight		= false;
	double						InFlightStartTime	= 0.0;
	//-------------------------------------------------------------------------
	FTSTicker::FDelegateHandle	TickHandle;
	std::atomic<bool>			bRunning			{ false };
};

} // namespace RemoteCapture
