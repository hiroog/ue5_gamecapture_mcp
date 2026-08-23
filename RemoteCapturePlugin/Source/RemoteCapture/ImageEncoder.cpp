// RemoteCapture
// vim:ts=4 sw=4 noet:

#include "ImageEncoder.h"
#include "RemoteCapturePlugin.h"
#include "ImageUtils.h"
#include "ImageCore.h"


namespace RemoteCapture {

void	EncodeCapture( TArray<FColor>&& Pixels, int32 Width, int32 Height,
					const FCaptureRequest& Request, FCaptureResponse& OutResponse )
{
	OutResponse.ResultKey= Request.ResultKey;
	OutResponse.bSuccess= false;

	if( Width <= 0 || Height <= 0 || Pixels.Num() < Width * Height ){
		OutResponse.ErrorMessage= FString::Printf(
				TEXT("invalid pixel buffer (%dx%d, %d pixels)"), Width, Height, Pixels.Num() );
		return;
	}

	//-------------------------------------------------------------------------
	// Fit the long edge into MaxSize.
	//-------------------------------------------------------------------------
	int32	DstWidth= Width;
	int32	DstHeight= Height;
	if( Request.MaxSize > 0 ){
		const int32	LongEdge= FMath::Max( Width, Height );
		if( LongEdge > Request.MaxSize ){
			const double	Scale= static_cast<double>(Request.MaxSize) / static_cast<double>(LongEdge);
			DstWidth=  FMath::Max( 1, FMath::RoundToInt( Width  * Scale ) );
			DstHeight= FMath::Max( 1, FMath::RoundToInt( Height * Scale ) );
		}
	}

	TArray<FColor>	Resized;
	TArray<FColor>*	Source= &Pixels;
	if( DstWidth != Width || DstHeight != Height ){
		// bResizeSRGBinLinearSpace=true : screenshot pixels are sRGB encoded, so
		// the filter has to run in linear light to avoid darkening the result.
		// bForceOpaqueOutput=true : JPEG has no alpha channel.
		FImageUtils::ImageResize( Width, Height, Pixels, DstWidth, DstHeight, Resized, true, true );
		Source= &Resized;
	}else{
		for( FColor& Color : Pixels ){
			Color.A= 255;
		}
	}

	//-------------------------------------------------------------------------
	// Compress.
	//-------------------------------------------------------------------------
	const bool		bPng= (Request.Format == EImageFormatType::Png);
	const TCHAR*	Extension= bPng ? TEXT("png") : TEXT("jpg");
	const int32		Quality= bPng ? 0 : FMath::Clamp( Request.Quality, 1, 100 );

	const FImageView	View( Source->GetData(), DstWidth, DstHeight, EGammaSpace::sRGB );

	TArray64<uint8>	Encoded;
	if( !FImageUtils::CompressImage( Encoded, Extension, View, Quality ) ){
		OutResponse.ErrorMessage= FString::Printf( TEXT("failed to encode image as %s"), Extension );
		return;
	}

	OutResponse.Meta.Width=  static_cast<uint32>( DstWidth );
	OutResponse.Meta.Height= static_cast<uint32>( DstHeight );
	OutResponse.Meta.SetSourceSize( Width, Height );
	OutResponse.ImageData=   MoveTemp( Encoded );
	OutResponse.bSuccess=    true;

	UE_LOG( LogRemoteCapturePlugin, Verbose, TEXT("RemoteCapture: encoded %dx%d -> %dx%d %s %lld bytes"),
			Width, Height, DstWidth, DstHeight, Extension, OutResponse.ImageData.Num() );
}

} // namespace RemoteCapture
