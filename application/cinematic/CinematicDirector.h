#pragma once
#include <string>

#include "math/Vector3.h"
#include "ui/HudCanvas.h"

namespace KCE
{
class SceneManager;
}

/** @brief 再生したい演出。データは Resources/json/sequence の下（タイムラインで編集できる） */
struct CinematicShot
{
	// ファイル名（json/sequence からの相対）
	std::string file;
	// 真なら origin と yaw を原点にして再生する（いまいる場所を中心に作った演出用）
	bool useOrigin = false;
	KCE::Vector3 origin = { 0.0f, 0.0f, 0.0f };
	float yaw = 0.0f;
	// 真なら、つながずに画を切り替えて始める。ほかの演出がカメラを戻している途中でも待たない
	bool cut = false;
	// 真なら、終わった後も最後の画を残す（Stop で手放す）
	bool holdCamera = false;
};

/**
 * @brief ゲーム中の短い演出の呼び出し役。再生そのものはエンジンの CutsceneManager。
 *
 * - 再生中はゲームの操作が止まる。進行を待たせるのは呼ぶ側（IsBusy を見る）
 * - スキップは Esc / Enter / START（エンジン）に加えて、Space / パッド A・B
 * - 上下の黒帯とスキップの案内もここで描く
 * - シーンの開始は暗い画面から明ける（読み込み直後の1コマを見せない）
 * - ほかの演出が再生中なら、割り込まずに終わるのを待つ
 */
class CinematicDirector
{
public:
	/**
	 * @brief 黒帯と案内を描く準備。シーンの Initialize で呼ぶ。
	 * @param sceneManager 所有しない（シーンより長生き）
	 */
	void Initialize(KCE::SceneManager* sceneManager);

	/** @brief 開始の暗い幕を使わない。前の場面からの絵でつなぐとき用。Initialize の後に呼ぶ */
	void DisableOpeningCover() { cover_ = 0.0f; }

	/** @brief 次の Update で再生する。読めなければログを出して、何もなかったことになる */
	void Request(const CinematicShot& shot);

	/** @brief 毎フレーム1回。予約の開始とスキップの受け付け */
	void Update();

	/** @brief 自分が頼んだ演出を止めて、予約も捨てる。シーンを出るときに呼ぶ */
	void Stop();

	/** @brief 予約中か再生中（ゲームのカメラへ戻る間も含む） */
	bool IsBusy() const;

	/**
	 * @brief 黒帯と案内を描く。Draw2D で呼ぶ。
	 * @return 予約中か再生中、または開始の幕が残っていれば true（ゲームの HUD は隠す）
	 */
	bool Draw();

private:
	HudCanvas canvas_;
	CinematicShot pending_;
	bool hasPending_ = false;
	// 自分が始めた再生が続いているか
	bool playing_ = false;
	// 最後の画を残す演出を始めたか。Stop で手放す
	bool holding_ = false;
	// 黒帯の出具合（0〜1）
	float barRate_ = 0.0f;
	// シーン開始の幕の濃さ（1 → 0）
	float cover_ = 1.0f;
};
