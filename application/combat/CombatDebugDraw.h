#pragma once
#include <cmath>
#include <numbers>

#include "manager/graphics/LineManager.h"
#include "math/Vector3.h"
#include "math/Vector4.h"

namespace CombatDebug
{
/**
 * @brief 球の範囲を、水平と縦の輪っか2本の線で描く（攻撃判定の確認用）。
 * @param center 中心
 * @param radius 半径（m）
 * @param color 線の色（HDR 可）
 */
inline void DrawWireSphere(const KCE::Vector3& center, float radius, const KCE::Vector4& color)
{
	// 輪っか1周を分ける数。粗くても範囲は分かる
	constexpr int kSegments = 16;
	constexpr float kStep = std::numbers::pi_v<float> * 2.0f / kSegments;
	KCE::LineManager* lines = KCE::LineManager::GetInstance();
	for (int i = 0; i < kSegments; ++i)
	{
		const float a0 = kStep * i;
		const float a1 = kStep * (i + 1);
		const float c0 = std::cos(a0) * radius;
		const float s0 = std::sin(a0) * radius;
		const float c1 = std::cos(a1) * radius;
		const float s1 = std::sin(a1) * radius;
		// 水平（XZ）
		lines->DrawLine({ center.x + c0, center.y, center.z + s0 }, { center.x + c1, center.y, center.z + s1 }, color);
		// 縦（XY）
		lines->DrawLine({ center.x + c0, center.y + s0, center.z }, { center.x + c1, center.y + s1, center.z }, color);
	}
}
} // namespace CombatDebug
