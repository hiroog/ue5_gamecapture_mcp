// RemoteCapture
// vim:ts=4 sw=4 noet:

#include "CaptureDispatcher.h"
#include "RemoteCapturePlugin.h"
#include "ScreenshotBackend.h"
#include "ImageEncoder.h"
#include "Async/Async.h"
#include "HAL/PlatformTime.h"


namespace RemoteCapture {

FCaptureDispatcher&	FCaptureDispatcher::Get()
{
	static FCaptureDispatcher	Instance;
	return	Instance;
}


void	FCaptureDispatcher::Start()
{
	check( IsInGameThread() );
	if( bRunning.load() ){
		return;
	}

	Backend= MakeUnique<FScreenshotBackend>();
	Backend->OnFrameCaptured.BindRaw( this, &FCaptureDispatcher::HandleFrameCaptured );
	Backend->OnCaptureFailed.BindRaw( this, &FCaptureDispatcher::HandleCaptureFailed );
	Backend->Initialize();

	TickHandle= FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateRaw( this, &FCaptureDispatcher::Tick ) );

	bRunning.store( true );
	UE_LOG( LogRemoteCapturePlugin, Log, TEXT("RemoteCapture: dispatcher started (ticker registered=%d)"),
			TickHandle.IsValid() ? 1 : 0 );
}


void	FCaptureDispatcher::Stop()
{
	check( IsInGameThread() );
	if( !bRunning.load() ){
		return;
	}
	bRunning.store( false );

	if( TickHandle.IsValid() ){
		FTSTicker::GetCoreTicker().RemoveTicker( TickHandle );
		TickHandle.Reset();
	}

	if( bHasInFlight ){
		FailInFlight( TEXT("plugin is shutting down") );
	}
	if( Backend ){
		Backend->Shutdown();
		Backend.Reset();
	}

	TArray<FPendingRequest>	Dropped;
	{
		FScopeLock	ScopeLock( &PendingLock );
		Dropped= MoveTemp( PendingArray );
		PendingArray.Reset();
	}
	for( const FPendingRequest& Pending : Dropped ){
		TSharedPtr<FCaptureResponse>	Response= MakeShared<FCaptureResponse>();
		Response->ResultKey= Pending.Request.ResultKey;
		Response->bSuccess= false;
		Response->ErrorMessage= TEXT("plugin is shutting down");
		Respond( Pending, Response );
	}

	UE_LOG( LogRemoteCapturePlugin, Verbose, TEXT("RemoteCapture: dispatcher stopped") );
}


bool	FCaptureDispatcher::Enqueue( const FCaptureRequest& Request, const FCaptureResponseQueuePtr& Responder )
{
	if( !bRunning.load() ){
		return	false;
	}
	FScopeLock	ScopeLock( &PendingLock );
	if( PendingArray.Num() >= MAX_PENDING_REQUESTS ){
		return	false;
	}
	PendingArray.Add( FPendingRequest{ Request, Responder } );
	UE_LOG( LogRemoteCapturePlugin, Verbose, TEXT("RemoteCapture: request enqueued (key=%u, pending=%d)"),
			Request.ResultKey, PendingArray.Num() );
	return	true;
}


//-----------------------------------------------------------------------------

bool	FCaptureDispatcher::Tick( float /*DeltaTime*/ )
{
	if( !bRunning.load() || !Backend ){
		return	true;
	}

	// A capture is already running: only watch for the callback never arriving.
	if( bHasInFlight ){
		if( FPlatformTime::Seconds() - InFlightStartTime > CAPTURE_TIMEOUT_SEC ){
			Backend->CancelCapture();
			FailInFlight( TEXT("capture timed out") );
		}
		return	true;
	}

	FPendingRequest	Pending;
	{
		FScopeLock	ScopeLock( &PendingLock );
		if( PendingArray.Num() == 0 ){
			return	true;
		}
		Pending= MoveTemp( PendingArray[0] );
		PendingArray.RemoveAt( 0 );
	}

	// Drop requests whose client already went away.
	if( !Pending.Responder.IsValid() || Pending.Responder->IsClosed() ){
		UE_LOG( LogRemoteCapturePlugin, Verbose, TEXT("RemoteCapture: dropped request (key=%u), client is gone"),
				Pending.Request.ResultKey );
		return	true;
	}

	FString	Error;
	if( !Backend->BeginCapture( Pending.Request, Error ) ){
		TSharedPtr<FCaptureResponse>	Response= MakeShared<FCaptureResponse>();
		Response->ResultKey= Pending.Request.ResultKey;
		Response->bSuccess= false;
		Response->ErrorMessage= Error;
		Respond( Pending, Response );
		return	true;
	}

	InFlight= MoveTemp( Pending );
	bHasInFlight= true;
	InFlightStartTime= FPlatformTime::Seconds();
	UE_LOG( LogRemoteCapturePlugin, Verbose, TEXT("RemoteCapture: capture started (key=%u)"), InFlight.Request.ResultKey );
	return	true;
}


void	FCaptureDispatcher::HandleFrameCaptured( int32 Width, int32 Height, const TArray<FColor>& Colors )
{
	check( IsInGameThread() );
	if( !bHasInFlight ){
		return;
	}

	FPendingRequest	Pending= MoveTemp( InFlight );
	bHasInFlight= false;

	UE_LOG( LogRemoteCapturePlugin, Verbose, TEXT("RemoteCapture: frame captured %dx%d (key=%u)"),
			Width, Height, Pending.Request.ResultKey );

	// One copy off the engine's buffer, then straight onto a worker -- resize
	// and compression must not run here.
	TArray<FColor>	Pixels( Colors );
	const uint32	FrameNumber= GFrameNumber;
	const double	TimeSeconds= FPlatformTime::Seconds();

	AsyncTask( ENamedThreads::AnyBackgroundThreadNormalTask,
		[ Pending, Pixels= MoveTemp( Pixels ), Width, Height, FrameNumber, TimeSeconds ]() mutable
		{
			TSharedPtr<FCaptureResponse>	Response= MakeShared<FCaptureResponse>();
			EncodeCapture( MoveTemp( Pixels ), Width, Height, Pending.Request, *Response );
			Response->Meta.FrameNumber= FrameNumber;
			Response->Meta.TimeSeconds= TimeSeconds;
			Respond( Pending, Response );
		} );
}


void	FCaptureDispatcher::HandleCaptureFailed( const FString& Message )
{
	check( IsInGameThread() );
	if( bHasInFlight ){
		FailInFlight( Message );
	}
}


void	FCaptureDispatcher::FailInFlight( const FString& Message )
{
	FPendingRequest	Pending= MoveTemp( InFlight );
	bHasInFlight= false;

	TSharedPtr<FCaptureResponse>	Response= MakeShared<FCaptureResponse>();
	Response->ResultKey= Pending.Request.ResultKey;
	Response->bSuccess= false;
	Response->ErrorMessage= Message;
	Respond( Pending, Response );

	UE_LOG( LogRemoteCapturePlugin, Warning, TEXT("RemoteCapture: %s"), *Message );
}


void	FCaptureDispatcher::Respond( const FPendingRequest& Pending, const TSharedPtr<FCaptureResponse>& Response )
{
	if( Pending.Responder.IsValid() ){
		Pending.Responder->Push( Response );
	}
}

} // namespace RemoteCapture
