#pragma once

// scene
#include "engine/scene/interface/BaseScene.h"

/**
 * @brief 最初に表示されるタイトルシーン（空）。
 *
 * ゲームの最初の画面に差し替えて使う。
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
};
