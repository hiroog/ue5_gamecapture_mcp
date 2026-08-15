// RemoteCapture
// vim:ts=4 sw=4 noet:

#pragma once

#include "CoreMinimal.h"


//-----------------------------------------------------------------------------
// Wire format
//
//   [FDataHeader 16bytes] [payload DataSize bytes]
//
// CMD_CAPTURE_SCREEN  Client -> Game   Param1=ResultKey  payload=request JSON (may be empty)
// CMD_RETURN_IMAGE    Game -> Client   Param1=ResultKey  payload=FImageMeta + encoded image
// CMD_ERROR           Game -> Client   Param1=ResultKey  payload=UTF-8 message
//-----------------------------------------------------------------------------

namespace RemoteCapture {

static constexpr uint32		PROTOCOL_MAGIC			= 0x52434150;	// 'RCAP'
static constexpr int32		MAX_REQUEST_PAYLOAD		= 4096;
static constexpr int32		MAX_PENDING_REQUESTS	= 16;
static constexpr double		CAPTURE_TIMEOUT_SEC		= 10.0;

struct FDataHeader {
	uint32		Magic;
	uint16		Command;
	uint16		Param0;
	uint32		DataSize;
	uint32		Param1;			// ResultKey
};
static_assert( sizeof(FDataHeader) == 16, "FDataHeader must stay 16 bytes" );

enum : uint16 {
	CMD_NOP				= 0,
	CMD_CLOSE			= 1,
	CMD_ERROR			= 2,
	CMD_CAPTURE_SCREEN	= 256,
	CMD_RETURN_IMAGE	= 257,
};

// Head of the CMD_RETURN_IMAGE payload. The encoded image follows immediately.
struct FImageMeta {
	uint32		Width;
	uint32		Height;
	uint32		FrameNumber;
	uint32		Reserved;
	double		TimeSeconds;
};
static_assert( sizeof(FImageMeta) == 24, "FImageMeta must stay 24 bytes" );

enum class EImageFormatType : uint8 {
	Jpeg,
	Png,
};

struct FCaptureRequest {
	uint32				ResultKey	= 0;
	EImageFormatType	Format		= EImageFormatType::Jpeg;
	int32				Quality		= 85;
	int32				MaxSize		= 1568;		// long edge in pixels. 0 = keep native size
	bool				bShowUI		= true;
};

struct FCaptureResponse {
	uint32				ResultKey	= 0;
	bool				bSuccess	= false;
	FString				ErrorMessage;
	FImageMeta			Meta		= {};
	TArray64<uint8>		ImageData;
};

} // namespace RemoteCapture
