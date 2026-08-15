// RemoteCapture
// vim:ts=4 sw=4 noet:

using	UnrealBuildTool;

namespace UnrealBuildTool.Rules
{
	public class RemoteCapturePlugin : ModuleRules {

		public RemoteCapturePlugin( ReadOnlyTargetRules Target ) : base( Target )
		{
			PublicDependencyModuleNames.AddRange( new string[] {
					"Core",
					"CoreUObject",
					"Engine",
				});
			PrivateDependencyModuleNames.AddRange( new string[] {
					"Sockets",
					"Networking",
					"ImageCore",
					"ImageWrapper",
					"Json",
				});
		}
	}
}
