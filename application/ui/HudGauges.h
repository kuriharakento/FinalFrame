#pragma once
#include <array>

#include "HudCanvas.h"
#include "HudTuning.h"

/**
 * @brief 自分の体力・ボスの体力・必殺技のたまり。壊れ方と直り方の動きを持つ。
 *
 * - 自分の体力: 減った所が割れて落ち、元の形が点線で残る。回復した時だけ、つるが縫う
 * - ボスの体力: 大きく減った時に、右端が噛みちぎられて四角いデータがこぼれる
 * - 必殺技: 剣の形がたまる。たまっていない所は設計図の線
 */
class HudGauges
{
public:
	/** @brief 動きを全部止めて、最初の状態に戻す */
	void Reset();

	/**
	 * @brief 自分の体力の変化を受け取る。
	 * @param hp 今の体力。前回より減っていれば割れ、増えていればつるが縫う
	 * @param dt UI の時計の秒
	 */
	void UpdatePlayer(const HudTuning& tuning, int hp, int maxHp, float dt);

	/**
	 * @brief 自分の体力を描く。
	 * @param origin バーの左上
	 * @param low 残りが少ない
	 * @param blink01 残りが少ない時の点滅（0〜1）
	 */
	void DrawPlayer(HudCanvas& canvas, const HudTuning& tuning, const KCE::Vector2& origin, bool low, float blink01) const;

	/** @brief ボスの体力の変化を受け取る。割合で渡す */
	void UpdateBoss(const HudTuning& tuning, float ratio, float dt);
	/** @brief ボスがいなくなった。次に出た時に噛まれないようにする */
	void ResetBoss();

	/**
	 * @brief ボスの体力を描く。
	 * @param trail 遅れて減る白い残り（割合）
	 * @param markRatio 目印の割合。負なら出さない
	 */
	void DrawBoss(HudCanvas& canvas, const HudTuning& tuning, const KCE::Vector2& origin, float width, float height, float slant, float trail, float markRatio) const;

	/**
	 * @brief 剣の形のたまりを描く。
	 * @param hilt 柄の位置
	 * @param gauge01 たまり
	 * @param markRatio 目印の割合（突進に足りる所）
	 * @param ready いっぱいで使える
	 * @param time 光の揺れに使う秒
	 */
	void DrawBlade(HudCanvas& canvas, const KCE::Vector2& hilt, float scale, float gauge01, float markRatio, bool ready, float time) const;

private:
	/** @brief 割れて落ちる1かけら */
	struct Shard
	{
		// バーの中の位置（割合）
		float from = 0.0f;
		float to = 0.0f;
		// 割れてからの秒。負なら、まだ落ちていない
		float age = 0.0f;
		bool active = false;
	};
	static constexpr size_t kMaxShards = 24;

	std::array<Shard, kMaxShards> shards_{};
	size_t nextShard_ = 0;
	// 前の体力。負なら、まだ受け取っていない
	int prevHp_ = -1;
	float playerRatio_ = 1.0f;
	// 縫い始めの割合と、縫い始めてからの秒
	float healFrom_ = 0.0f;
	float healAge_ = 1000.0f;

	float bossRatio_ = 1.0f;
	bool bossKnown_ = false;
	// 噛まれてからの秒と、噛みちぎられた幅（割合）
	float biteAge_ = 1000.0f;
	float biteWidth_ = 0.0f;
	int biteCount_ = 0;
};
