#pragma once

// scene
#include "engine/scene/interface/BaseScene.h"

/**
 * @brief 最初に表示されるタイトルシーン。簡素なメニューで、はじめから（チュートリアル）かアリーナ（デバッグ）を選ぶ。
 *
 * - 上下キー / W・S / 十字キー / 左スティックで選んで、Select（スペース / パッド A）で決定
 */
class TitleScene : public KCE::BaseScene
{
public:
	/** @brief 初期化。 */
	void Initialize() override;

	/** @brief 3D描画。 */
	void Draw3D() override;

	/** @brief 2D描画。 */
	void Draw2D() override;

protected:
	void OnFinalize() override;
	void CommonUpdate() override;

private:
	// メニューの項目数と、選んでいる項目（0: はじめから / 1: アリーナ（デバッグ））
	static constexpr int kMenuCount = 2;
	int cursor_ = 0;
	// スティックを倒しっぱなしで連続して動かないように、前フレームに倒していた向き（-1:下 / 0:なし / 1:上）
	int lastStickDirection_ = 0;
};
