#pragma once

#include "Commandlets/Commandlet.h"
#include "UExplorerAuditCommandlet.generated.h"

/**
 * Headless HLSL audit commandlet:
 *   UnrealEditor-Cmd.exe <Project.uproject> -run=UExplorerAudit -Materials=M_UI_MoleCirclePulse,M_NewMole_AquariumGlass,... -unattended -nop4 -nosplash -NullRHI
 * Clears Plugins/UExplorer/Saved/HLSLReports, mounts paks via UExplorer.Host, exports & imports each
 * requested material, compiles it, and writes <MatName>_hlslreport.txt for automated HLSL comparison.
 */
UCLASS()
class UUExplorerAuditCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UUExplorerAuditCommandlet();
	virtual int32 Main(const FString& Params) override;
};
