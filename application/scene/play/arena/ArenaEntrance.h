#pragma once
#include "feedback/SpaceRift.h"
#include "math/Vector3.h"

/**
 * @brief 本編の入場。空間のゆがみが開いて、自機とお供が飛び出して着地する。
 *
 * - カメラと字幕はシーケンス（arena_intro.json / arena_retry.json）。ここは裂け目と、体の位置だけ決める
 * - 秒はシーケンスの頭から数える。カメラの動きとそろえてある
 * - スキップされたら、すぐ着地した位置にする
 */
class ArenaEntrance
{
public:
	/** @brief 裂け目を用意する。引数の寿命は SpaceRift と同じ */
	void Initialize(KCE::Object3dCommon* common, KCE::LightManager* lights);
	void Finalize();
	/** @brief 裂け目の歪みに使う。所有しない（シーンより長生き） */
	void SetPostProcess(KCE::PostProcessManager* postProcess) { rift_.SetPostProcess(postProcess); }

	/**
	 * @brief 入場を始める。
	 * @param landing 着地したときの自機の位置
	 * @param quick 「もう一度」用の短い入場か
	 */
	void Start(const KCE::Vector3& landing, bool quick);

	/**
	 * @brief 進める。
	 * @param playing シーケンスが流れているか。途中で false になったらスキップとみなす
	 * @param dt 実時間の経過秒
	 */
	void Update(bool playing, float dt);

	void DrawSurfaces() const { rift_.DrawSurfaces(); }
	void DrawLines() const;

	/** @brief 自機の位置をこちらで決めているか */
	bool IsActive() const { return active_; }
	/** @brief 自機が飛び出した瞬間に1回だけ true */
	bool ConsumeLeap();
	/** @brief 飛び出してから立ち上がるまでの秒 */
	float GetLeapSec() const;

	KCE::Vector3 GetPlayerPosition() const;
	/** @brief お供が裂け目から出ている途中か。false になったら、いつもの動きに任せる */
	bool HoldsCompanion() const;
	KCE::Vector3 GetCompanionPosition() const;

private:
	// 入場の区切り（秒）
	struct Timing
	{
		float openSec;
		float leapSec;
		float landSec;
		float companionSec;
		float companionEndSec;
		float closeSec;
	};
	static const Timing kFull;
	static const Timing kQuick;

	SpaceRift rift_;
	const Timing* timing_ = &kFull;
	KCE::Vector3 landing_ = { 0.0f, 0.0f, 0.0f };
	bool active_ = false;
	bool opened_ = false;
	bool leapPending_ = false;
	bool leapt_ = false;
	float time_ = 0.0f;
};
