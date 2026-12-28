#pragma once

namespace UW::Anomalies
{
	// 编辑器首次打开旧路灯时，将蓝图上的配置迁移到独立数据资产。
	void MigrateFeedingLampDefinition(double StartupSeconds);
}
