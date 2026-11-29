// RemoteCapture
// vim:ts=4 sw=4 noet:

#include "CaptureServer.h"
#include "RemoteCapturePlugin.h"
#include "CaptureDispatcher.h"
#include "Sockets.h"
#include "SocketSubsystem.h"
#include "Networking.h"
#include "HAL/RunnableThread.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"


namespace RemoteCapture {

//-----------------------------------------------------------------------------
// Request JSON -> FCaptureRequest
//
//   { "format": "jpeg", "quality": 85, "max_size": 1568, "show_ui": true }
//
// Every field is optional; an empty payload means "all defaults".
//-----------------------------------------------------------------------------

static void	ParseRequestJson( const TArray<uint8>& Payload, FCaptureRequest& OutRequest )
{
	if( Payload.Num() == 0 ){
		return;
	}

	TArray<uint8>	Terminated( Payload );
	Terminated.Add( 0 );
	const FString	JsonString( reinterpret_cast<const UTF8CHAR*>( Terminated.GetData() ) );

	TSharedPtr<FJsonObject>		JsonObject;
	TSharedRef<TJsonReader<>>	Reader= TJsonReaderFactory<>::Create( JsonString );
	if( !FJsonSerializer::Deserialize( Reader, JsonObject ) || !JsonObject.IsValid() ){
		UE_LOG( LogRemoteCapturePlugin, Warning, TEXT("RemoteCapture: bad request JSON, using defaults: %s"), *JsonString );
		return;
	}

	FString	Format;
	if( JsonObject->TryGetStringField( TEXT("format"), Format ) ){
		OutRequest.Format= Format.Equals( TEXT("png"), ESearchCase::IgnoreCase )
				? EImageFormatType::Png : EImageFormatType::Jpeg;
	}
	int32	Quality= 0;
	if( JsonObject->TryGetNumberField( TEXT("quality"), Quality ) ){
		OutRequest.Quality= FMath::Clamp( Quality, 1, 100 );
	}
	int32	MaxSize= 0;
	if( JsonObject->TryGetNumberField( TEXT("max_size"), MaxSize ) ){
		OutRequest.MaxSize= FMath::Max( 0, MaxSize );
	}
	bool	bShowUI= true;
	if( JsonObject->TryGetBoolField( TEXT("show_ui"), bShowUI ) ){
		OutRequest.bShowUI= bShowUI;
	}
}


//-----------------------------------------------------------------------------
// FCaptureConnection
//-----------------------------------------------------------------------------

FCaptureConnection::FCaptureConnection( FSocket* InSocket )
	: Socket( InSocket )
{
	Responder= MakeShared<FCaptureResponseQueue, ESPMode::ThreadSafe>();
}


FCaptureConnection::~FCaptureConnection()
{
	Join();
}


void	FCaptureConnection::Start( const TCHAR* ThreadName )
{
	Thread= FRunnableThread::Create( this, ThreadName, 0, TPri_BelowNormal );
}


void	FCaptureConnection::RequestStop()
{
	bStopRequest.store( true );
	if( Responder.IsValid() ){
		Responder->Close();		// unblock a thread waiting on a capture
	}
	CloseSocket();				// unblock a thread waiting in Recv
}


void	FCaptureConnection::Join()
{
	if( Thread ){
		RequestStop();
		Thread->WaitForCompletion();
		delete Thread;
		Thread= nullptr;
	}
	DestroySocket();
}


void	FCaptureConnection::CloseSocket()
{
	if( Socket ){
		Socket->Shutdown( ESocketShutdownMode::ReadWrite );
		Socket->Close();
	}
}


void	FCaptureConnection::DestroySocket()
{
	if( Socket ){
		CloseSocket();
		if( ISocketSubsystem* SocketSubsystem= ISocketSubsystem::Get( PLATFORM_SOCKETSUBSYSTEM ) ){
			SocketSubsystem->DestroySocket( Socket );
		}
		Socket= nullptr;
	}
}


bool	FCaptureConnection::RecvAll( uint8* Buffer, int32 DataSize )
{
	uint8*	Ptr= Buffer;
	while( DataSize > 0 ){
		if( bStopRequest.load() || Socket == nullptr ){
			return	false;
		}
		int32	ReadSize= 0;
		if( !Socket->Recv( Ptr, DataSize, ReadSize ) ){
			return	false;
		}
		if( ReadSize <= 0 ){	// peer closed
			return	false;
		}
		DataSize-= ReadSize;
		Ptr+= ReadSize;
	}
	return	true;
}


bool	FCaptureConnection::SendAll( const uint8* Buffer, int32 DataSize )
{
	const uint8*	Ptr= Buffer;
	while( DataSize > 0 ){
		if( bStopRequest.load() || Socket == nullptr ){
			return	false;
		}
		int32	WroteSize= 0;
		if( !Socket->Send( Ptr, DataSize, WroteSize ) ){
			return	false;
		}
		if( WroteSize <= 0 ){
			return	false;
		}
		DataSize-= WroteSize;
		Ptr+= WroteSize;
	}
	return	true;
}


uint32	FCaptureConnection::Run()
{
	bool	bLoop= true;
	while( bLoop && !bStopRequest.load() ){
		FDataHeader	Header;
		if( !RecvAll( reinterpret_cast<uint8*>(&Header), sizeof(FDataHeader) ) ){
			break;
		}
		if( Header.Magic != PROTOCOL_MAGIC ){
			UE_LOG( LogRemoteCapturePlugin, Error, TEXT("RemoteCapture: invalid header magic %08x"), Header.Magic );
			break;
		}

		TArray<uint8>	Payload;
		if( Header.DataSize > 0 ){
			if( Header.DataSize > static_cast<uint32>(MAX_REQUEST_PAYLOAD) ){
				UE_LOG( LogRemoteCapturePlugin, Error, TEXT("RemoteCapture: payload too large (%u bytes)"), Header.DataSize );
				break;
			}
			Payload.SetNumUninitialized( static_cast<int32>( Header.DataSize ) );
			if( !RecvAll( Payload.GetData(), Payload.Num() ) ){
				break;
			}
		}

		switch( Header.Command ){
		case CMD_NOP:
			break;
		case CMD_CLOSE:
			bLoop= false;
			break;
		case CMD_CAPTURE_SCREEN:
			bLoop= HandleCaptureCommand( Header, Payload );
			break;
		default:
			UE_LOG( LogRemoteCapturePlugin, Error, TEXT("RemoteCapture: unknown command %d"), Header.Command );
			bLoop= SendError( Header.Param1, FString::Printf( TEXT("unknown command %d"), Header.Command ) );
			break;
		}
	}

	// The server thread notices this and joins, which closes the socket.
	bActive.store( false );
	return	0;
}


bool	FCaptureConnection::HandleCaptureCommand( const FDataHeader& Header, const TArray<uint8>& Payload )
{
	FCaptureRequest	Request;
	Request.ResultKey= (Header.Param1 != 0) ? Header.Param1 : NextResultKey++;
	ParseRequestJson( Payload, Request );

	if( !FCaptureDispatcher::Get().Enqueue( Request, Responder ) ){
		return	SendError( Request.ResultKey, TEXT("capture queue is full or the plugin is not running") );
	}

	// The dispatcher is the only producer for this queue and it always answers,
	// so a timeout here means something is genuinely wedged.
	TSharedPtr<FCaptureResponse>	Response= Responder->Wait( static_cast<float>( CAPTURE_TIMEOUT_SEC ) + 5.0f );
	if( !Response.IsValid() ){
		if( bStopRequest.load() ){
			return	false;
		}
		return	SendError( Request.ResultKey, TEXT("timed out waiting for the capture result") );
	}
	if( !Response->bSuccess ){
		return	SendError( Response->ResultKey, Response->ErrorMessage );
	}
	return	SendImage( Response->ResultKey, *Response );
}


bool	FCaptureConnection::SendImage( uint32 ResultKey, const FCaptureResponse& Response )
{
	const int64	PayloadSize= static_cast<int64>( sizeof(FImageMeta) ) + Response.ImageData.Num();
	if( PayloadSize > MAX_int32 ){
		return	SendError( ResultKey, TEXT("encoded image is too large to send") );
	}

	FDataHeader	Header;
	FMemory::Memzero( Header );
	Header.Magic= PROTOCOL_MAGIC;
	Header.Command= CMD_RETURN_IMAGE;
	Header.Param1= ResultKey;
	Header.DataSize= static_cast<uint32>( PayloadSize );

	if( !SendAll( reinterpret_cast<const uint8*>(&Header), sizeof(Header) ) ){
		return	false;
	}
	if( !SendAll( reinterpret_cast<const uint8*>(&Response.Meta), sizeof(FImageMeta) ) ){
		return	false;
	}
	// Send in chunks so a huge PNG doesn't hand a giant length to the socket at once.
	const uint8*	Ptr= Response.ImageData.GetData();
	int64			Remaining= Response.ImageData.Num();
	while( Remaining > 0 ){
		const int32	ChunkSize= static_cast<int32>( FMath::Min<int64>( Remaining, 64 * 1024 ) );
		if( !SendAll( Ptr, ChunkSize ) ){
			return	false;
		}
		Ptr+= ChunkSize;
		Remaining-= ChunkSize;
	}
	return	true;
}


bool	FCaptureConnection::SendError( uint32 ResultKey, const FString& Message )
{
	UE_LOG( LogRemoteCapturePlugin, Warning, TEXT("RemoteCapture: %s"), *Message );

	const FTCHARToUTF8	Converter( *Message );

	FDataHeader	Header;
	FMemory::Memzero( Header );
	Header.Magic= PROTOCOL_MAGIC;
	Header.Command= CMD_ERROR;
	Header.Param1= ResultKey;
	Header.DataSize= static_cast<uint32>( Converter.Length() );

	if( !SendAll( reinterpret_cast<const uint8*>(&Header), sizeof(Header) ) ){
		return	false;
	}
	if( Converter.Length() > 0 ){
		if( !SendAll( reinterpret_cast<const uint8*>( Converter.Get() ), Converter.Length() ) ){
			return	false;
		}
	}
	return	true;
}


//-----------------------------------------------------------------------------
// FCaptureServer
//-----------------------------------------------------------------------------

FCaptureServer::~FCaptureServer()
{
	StopServer();
}


void	FCaptureServer::StartServer( int32 InPort, int32 InIPv )
{
	if( Thread ){
		StopServer();
	}
	Port= InPort;
	IPv= InIPv;
	Thread= FRunnableThread::Create( this, TEXT("RemoteCaptureServer"), 0, TPri_BelowNormal );
}


void	FCaptureServer::StopServer()
{
	bServerLoop.store( false );
	if( Thread ){
		Thread->WaitForCompletion();
		delete Thread;
		Thread= nullptr;
	}
	CloseAllConnections();
}


uint32	FCaptureServer::Run()
{
	ISocketSubsystem*	SocketSubsystem= ISocketSubsystem::Get( PLATFORM_SOCKETSUBSYSTEM );
	if( !SocketSubsystem ){
		UE_LOG( LogRemoteCapturePlugin, Error, TEXT("RemoteCapture: no socket subsystem") );
		return	0;
	}

	const bool	bIPv6= (IPv == 6);
	FSocket*	ListenSocket= SocketSubsystem->CreateSocket( NAME_Stream, TEXT("RemoteCaptureListen"),
			bIPv6 ? FNetworkProtocolTypes::IPv6 : FNetworkProtocolTypes::IPv4 );
	if( !ListenSocket ){
		UE_LOG( LogRemoteCapturePlugin, Error, TEXT("RemoteCapture: failed to create the listen socket") );
		return	0;
	}

	TSharedPtr<FInternetAddr>	Addr= SocketSubsystem->CreateInternetAddr();
	bool	bValid= false;
	Addr->SetIp( bIPv6 ? TEXT("::") : TEXT("0.0.0.0"), bValid );
	Addr->SetPort( Port );

	if( !ListenSocket->Bind( *Addr ) || !ListenSocket->Listen( 5 ) ){
		UE_LOG( LogRemoteCapturePlugin, Error, TEXT("RemoteCapture: failed to listen on port %d"), Port );
		ListenSocket->Close();
		SocketSubsystem->DestroySocket( ListenSocket );
		return	0;
	}
	UE_LOG( LogRemoteCapturePlugin, Log, TEXT("RemoteCapture: listening on port %d (IPv%d)"), Port, IPv );

	bServerLoop.store( true );
	while( bServerLoop.load() ){
		bool	bPending= false;
		ListenSocket->HasPendingConnection( bPending );
		if( bPending ){
			TSharedPtr<FInternetAddr>	ClientAddr= SocketSubsystem->CreateInternetAddr();
			if( FSocket* ClientSocket= ListenSocket->Accept( *ClientAddr, TEXT("RemoteCaptureConnection") ) ){
				UE_LOG( LogRemoteCapturePlugin, Verbose, TEXT("RemoteCapture: client connected from %s"),
						*ClientAddr->ToString( true ) );
				FCaptureConnection*	Connection= new FCaptureConnection( ClientSocket );
				Connections.Add( Connection );
				Connection->Start( TEXT("RemoteCaptureConnection") );
			}
		}else{
			FPlatformProcess::Sleep( 0.05f );
		}
		ReleaseFinishedConnections();
	}

	CloseAllConnections();
	ListenSocket->Close();
	SocketSubsystem->DestroySocket( ListenSocket );
	UE_LOG( LogRemoteCapturePlugin, Log, TEXT("RemoteCapture: server stopped") );
	return	0;
}


void	FCaptureServer::ReleaseFinishedConnections()
{
	for( int32 Index= Connections.Num() - 1 ; Index >= 0 ; Index-- ){
		FCaptureConnection*	Connection= Connections[Index];
		if( Connection && !Connection->IsActive() ){
			Connection->Join();
			delete Connection;
			Connections.RemoveAtSwap( Index, EAllowShrinking::No );
		}
	}
}


void	FCaptureServer::CloseAllConnections()
{
	for( FCaptureConnection* Connection : Connections ){
		if( Connection ){
			Connection->Join();
			delete Connection;
		}
	}
	Connections.Reset();
}

} // namespace RemoteCapture
