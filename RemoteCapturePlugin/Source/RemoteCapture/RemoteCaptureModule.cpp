// RemoteCapture
// vim:ts=4 sw=4 noet:

#include "RemoteCapturePlugin.h"
#include "CaptureServer.h"
#include "CaptureDispatcher.h"
#include "Modules/ModuleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"


DEFINE_LOG_CATEGORY( LogRemoteCapturePlugin );


class FRemoteCaptureModule : public IModuleInterface {
	RemoteCapture::FCaptureServer	Server;
	bool							bStarted	= false;
public:
	void	StartupModule() override
	{
		// Opening a port in a shipping build is opt-in only.
#if UE_BUILD_SHIPPING
		bool	bEnabled= false;
#else
		bool	bEnabled= true;
#endif
		int32	Port= 10102;
		int32	IPv= 4;

		if( GConfig ){
			const TCHAR*	Section= TEXT("RemoteCapturePlugin");
			GConfig->GetBool( Section, TEXT("bEnabled"), bEnabled, GEngineIni );
			GConfig->GetInt( Section, TEXT("Port"), Port, GEngineIni );
			GConfig->GetInt( Section, TEXT("IPV"), IPv, GEngineIni );
		}

		const TCHAR*	CommandLine= FCommandLine::Get();
		if( FParse::Param( CommandLine, TEXT("remotecapture") ) ){
			bEnabled= true;
		}
		if( FParse::Param( CommandLine, TEXT("noremotecapture") ) ){
			bEnabled= false;
		}
		FParse::Value( CommandLine, TEXT("remotecaptureport="), Port );

		if( !bEnabled ){
			UE_LOG( LogRemoteCapturePlugin, Log, TEXT("RemoteCapture: disabled") );
			return;
		}

		RemoteCapture::FCaptureDispatcher::Get().Start();
		Server.StartServer( Port, IPv );
		bStarted= true;
	}

	void	ShutdownModule() override
	{
		if( !bStarted ){
			return;
		}
		Server.StopServer();
		RemoteCapture::FCaptureDispatcher::Get().Stop();
		bStarted= false;
	}
};


IMPLEMENT_MODULE( FRemoteCaptureModule, RemoteCapturePlugin )
