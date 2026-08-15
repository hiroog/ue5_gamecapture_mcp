// RemoteCapture
// vim:ts=4 sw=4 noet:

#include "CaptureResponseQueue.h"
#include "HAL/Event.h"
#include "GenericPlatform/GenericPlatformProcess.h"


namespace RemoteCapture {

FCaptureResponseQueue::FCaptureResponseQueue()
{
	iEvent= FGenericPlatformProcess::GetSynchEventFromPool( true );
	iEvent->Reset();
}


FCaptureResponseQueue::~FCaptureResponseQueue()
{
	if( iEvent ){
		iEvent->Trigger();
		FGenericPlatformProcess::ReturnSynchEventToPool( iEvent );
		iEvent= nullptr;
	}
}


void	FCaptureResponseQueue::Push( const TSharedPtr<FCaptureResponse>& Response )
{
	FScopeLock	ScopeLock( &Lock );
	if( bClosed.load() ){
		return;
	}
	Queue.Add( Response );
	if( iEvent ){
		iEvent->Trigger();
	}
}


TSharedPtr<FCaptureResponse>	FCaptureResponseQueue::Wait( float TimeoutSec )
{
	if( iEvent && !bClosed.load() ){
		bool	bEmpty= false;
		{
			FScopeLock	ScopeLock( &Lock );
			bEmpty= (Queue.Num() == 0);
		}
		if( bEmpty ){
			iEvent->Wait( FTimespan::FromSeconds( TimeoutSec ) );
		}
	}

	FScopeLock	ScopeLock( &Lock );
	if( Queue.Num() == 0 ){
		if( iEvent ){
			iEvent->Reset();
		}
		return	nullptr;
	}
	TSharedPtr<FCaptureResponse>	Response= Queue[0];
	Queue.RemoveAt( 0 );
	if( Queue.Num() == 0 && iEvent ){
		iEvent->Reset();
	}
	return	Response;
}


void	FCaptureResponseQueue::Close()
{
	FScopeLock	ScopeLock( &Lock );
	bClosed.store( true );
	Queue.Reset();
	if( iEvent ){
		iEvent->Trigger();	// wake any waiter so it can bail out
	}
}

} // namespace RemoteCapture
