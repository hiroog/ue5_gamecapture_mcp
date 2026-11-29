// RemoteCapture
// vim:ts=4 sw=4 noet:

#pragma once

#include "CoreMinimal.h"
#include "HAL/Runnable.h"
#include "CaptureProtocol.h"
#include "CaptureResponseQueue.h"
#include <atomic>

class FSocket;
class FRunnableThread;

namespace RemoteCapture {

//-----------------------------------------------------------------------------
// One thread per connected client. Each connection handles requests serially:
// receive -> enqueue -> block on its own response queue -> send.
//-----------------------------------------------------------------------------

class FCaptureConnection : public FRunnable {
	FSocket*					Socket			= nullptr;
	FRunnableThread*			Thread			= nullptr;
	FCaptureResponseQueuePtr	Responder;
	std::atomic<bool>			bActive			{ true };
	std::atomic<bool>			bStopRequest	{ false };
	uint32						NextResultKey	= 1;
public:
	explicit FCaptureConnection( FSocket* InSocket );
	virtual ~FCaptureConnection();

	void	Start( const TCHAR* ThreadName );
	void	RequestStop();
	void	Join();
	bool	IsActive() const	{ return bActive.load(); }

	uint32	Run() override;

private:
	//! Safe while the connection thread runs: unblocks it, keeps the object.
	void	CloseSocket();
	//! Only once the connection thread is gone.
	void	DestroySocket();
	bool	RecvAll( uint8* Buffer, int32 DataSize );
	bool	SendAll( const uint8* Buffer, int32 DataSize );
	bool	HandleCaptureCommand( const FDataHeader& Header, const TArray<uint8>& Payload );
	bool	SendImage( uint32 ResultKey, const FCaptureResponse& Response );
	bool	SendError( uint32 ResultKey, const FString& Message );
};


//-----------------------------------------------------------------------------

class FCaptureServer : public FRunnable {
	FRunnableThread*				Thread		= nullptr;
	TArray<FCaptureConnection*>		Connections;
	int32							Port		= 10102;
	int32							IPv			= 4;
	std::atomic<bool>				bServerLoop	{ false };
public:
	FCaptureServer() {}
	virtual ~FCaptureServer();

	void	StartServer( int32 InPort, int32 InIPv );
	void	StopServer();

	uint32	Run() override;

private:
	void	ReleaseFinishedConnections();
	void	CloseAllConnections();
};

} // namespace RemoteCapture
