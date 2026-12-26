#pragma once

// scene
#include "combat/Companion.h"
#include "combat/CompanionTuning.h"
#include "combat/PlayerCombat.h"
#include "combat/PlayerDodge.h"
#include "combat/PlayerModel.h"
#include "combat/PlayerParry.h"
#include "engine/scene/interface/BaseScene.h"
#include "scene/play/arena/StageField.h"
#include "scene/play/arena/WorldCorruption.h"
#include "ui/HudCanvas.h"
#include "ui/MenuOverlay.h"
#include "ui/RiftPassage.h"

/**
 * @brief 最初に表示されるタイトルシーン。
 *
 * - はじめから（チュートリアル → 本編）/ 戦闘から（本編）/ アリーナ（デバッグ）
 * - 設定画面もここから開ける
 * - 上下キー / W・S / 十字キー / 左スティックで選んで、Select（スペース / パッド A）で決定
 * - 背景は本物のフィールドと主人公・お供で、カメラがゆっくり回る
 * - 題字の形は HudGlyphs。画面は HUD と同じ矩形と文字と斜めの形で描く（ImGui が無い Release でも出る）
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

	/** @brief 背景の3D（フィールド・主人公・お供）を作る */
	void BuildBackdrop();
	/** @brief 背景の3Dとカメラを動かす */
	void UpdateBackdrop(float dt);
	/** @brief 上下で項目を選ぶ。いちばん下の段は、左右でも選べる */
	void UpdateMenu();
	/** @brief 題字。線が走る → 止まる → 蝕が割り込んで、元の「世」を押しのける */
	void SubmitLogo();
	/** @brief 項目と説明と操作の案内 */
	void SubmitMenu();
	/** @brief 今の時刻の絵を canvas_ に置く */
	void Submit();
	/** @brief クレジット画面。タイトルの文字は一緒に出さない */
	void SubmitCredits();

	HudCanvas canvas_;
	// 場面の切り替えの絵
	RiftPassage passage_;
	// 背景の3D。GameObject の所有は GameObjectManager（シーンの切り替えで片付く）
	StageField stageField_;
	// 壊れた世界の見た目（ひび・欠け・暗さ）
	WorldCorruption corruption_;
	PlayerModel playerModel_;
	Companion companion_;
	CompanionTuning companionTuning_;
	// 主人公は立っているだけ。人型に「何もしていない」状態を渡すためのもの
	PlayerCombat idleCombat_;
	PlayerDodge idleDodge_;
	PlayerParry idleParry_;
	KCE::GameObject* hero_ = nullptr;
	KCE::Camera* camera_ = nullptr;
	MenuCursor menuCursor_;
	SettingsPanel settings_;
	int cursor_ = 0;
	// 今の項目を選んでからの秒。芽が伸びる動きに使う
	float selected_ = 0.0f;
	// 最後に触ったのがパッドか（アイコンの切り替え用）
	bool usingGamepad_ = false;
	// シーンに入ってからの秒
	float time_ = 0.0f;
	// 決定してからの秒。負なら未決定
	float decided_ = -1.0f;
	// クレジットを開いているか
	bool credits_ = false;
};
