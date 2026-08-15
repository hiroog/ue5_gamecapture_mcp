// RemoteCapture
// vim:ts=4 sw=4 noet:

#pragma once

#include "CoreMinimal.h"
#include "CaptureProtocol.h"

namespace RemoteCapture {

//-----------------------------------------------------------------------------
// Resize + compress. Call this from a worker thread only -- a 4K PNG encode can
// take well over 100ms and would stall the game thread.
// Pixels is consumed (resized in place when possible).
//-----------------------------------------------------------------------------

void	EncodeCapture( TArray<FColor>&& Pixels, int32 Width, int32 Height,
					const FCaptureRequest& Request, FCaptureResponse& OutResponse );

} // namespace RemoteCapture
