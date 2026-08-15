// RemoteCapture
// vim:ts=4 sw=4 noet:

#pragma once

#include "CoreMinimal.h"
#include "CaptureProtocol.h"
#include <atomic>

class FEvent;

namespace RemoteCapture {

//-----------------------------------------------------------------------------
// One queue per client connection. The connection thread blocks on Wait() while
// the game thread / encoder worker pushes the finished image in.
//-----------------------------------------------------------------------------

class FCaptureResponseQueue {
	TArray<TSharedPtr<FCaptureResponse>>	Queue;
	FCriticalSection						Lock;
	FEvent*									iEvent		= nullptr;
	std::atomic<bool>						bClosed		{ false };
public:
	FCaptureResponseQueue();
	~FCaptureResponseQueue();

	void	Push( const TSharedPtr<FCaptureResponse>& Response );

	// Returns nullptr on timeout or after Close().
	TSharedPtr<FCaptureResponse>	Wait( float TimeoutSec );

	void	Close();
	bool	IsClosed() const	{ return bClosed.load(); }
};

using FCaptureResponseQueuePtr = TSharedPtr<FCaptureResponseQueue, ESPMode::ThreadSafe>;

} // namespace RemoteCapture
