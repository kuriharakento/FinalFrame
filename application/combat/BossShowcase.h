#pragma once
#include "math/Vector3.h"
#include "scene/play/arena/ArenaTuning.h"
#include "ui/HudState.h"

/**
 * @brief ボス戦の見せ場の調整値。JSON は Resources/json/arena/boss_showcase.json。時間はすべて実時間の秒。
 */
class BossShowcaseTuning : public ArenaTuningBase
{
public:
	BossShowcaseTuning();

	// カメラは Resources/json/sequence/boss/ のシーケンスが動かす（長さもそちら）
	// 演出のカメラへ移る時間（登場だけはカット）と、追従のカメラへ戻る時間
	float blendInSec = 0.25f;
	float blendOutSec = 0.45f;

	// これより早いスキップは受け付けない（押しっぱなしの暴発よけ）
	float introSkipDelaySec = 0.35f;
	// フェーズ2の Enemy と Player の時計の倍率。小さいほど止まって見える
	float phaseTimeScale = 0.08f;

	// --- 画面と光 ---
	float shockwaveSec = 0.8f;
	float shockwaveRadius = 16.0f;
	float flashSec = 0.45f;
	// 全画面の閃光のいちばん濃いとき（0〜1）
	float flashAlpha = 0.7f;
	// フェーズ2の光と霧の色へ移るまで
	float moodSec = 0.8f;
	// 太陽光と環境光に掛ける色。赤は攻撃の予兆の色なので、背景には使わない
	KCE::Vector3 moodLightTint = { 0.5f, 0.42f, 0.95f };
	KCE::Vector3 moodFogColor = { 0.05f, 0.02f, 0.14f };
};

/**
 * @brief ボス戦の見せ場（登場・フェーズ2・とどめ）の進行。カメラはシーケンサ（CutsceneManager）に任せて、画面の飾り、衝撃波と斬り跡、光の色の重みを持つ。
 *
 * - 戦闘の状態は持たない。BossEncounter が「始まった」「砕けた」を知らせる
 * - 時計の倍率は自分では触らない。GetTimeScale で欲しい値を返して、BossEncounter が掛ける
 * - 毎フレームの確保はしない。単一スレッド（メインスレッド）から使う
 */
class BossShowcase
{
public:
	/** @brief 調整値を読む（シーンの初期化で1回） */
	void Initialize();

	/** @brief 全部止める（ボスを消すとき・シーン終了時） */
	void Reset();

	/**
	 * @brief 登場を始める。
	 * @param boss ボスの位置
	 * @param player プレイヤーの位置（寄る向きに使う）
	 */
	void StartIntro(const KCE::Vector3& boss, const KCE::Vector3& player);
	void StartPhaseShift(const KCE::Vector3& boss, const KCE::Vector3& player);
	/**
	 * @brief とどめを始める。
	 * @param untilShatterSec 砕けるまでの秒（斬った傷が開ききる時間）
	 */
	void StartFinish(const KCE::Vector3& boss, const KCE::Vector3& player, float untilShatterSec);
	/** @brief 砕けた瞬間。閃光・衝撃波・見出しを出す */
	void Shatter();

	/** @brief 1フレーム進める（実時間） */
	void Update(float realDt);

	/** @brief どれかの見せ場の最中か（カメラの戻りも含む） */
	bool IsPlaying() const { return shot_ != Shot::None; }

	/** @brief 登場の最中で、操作と戦闘を止めておくべきか */
	bool IsIntroPlaying() const;
	/** @brief 登場を飛ばす。カメラはなめらかに戻る */
	void SkipIntro();

	/**
	 * @brief 時計に掛けたい倍率。
	 * @return 掛けたいものがあれば true
	 */
	bool GetTimeScale(float& outScale) const;

	/** @brief 衝撃波の線を積む（Draw3D で呼ぶ） */
	void DrawLines() const;

	/** @brief HUD に出す帯・見出し・閃光 */
	HudCinematicState GetOverlay() const;

	/** @brief フェーズ2の光と霧の重み（0〜1） */
	float GetMoodWeight() const { return mood_; }
	const BossShowcaseTuning& GetTuning() const { return tuning_; }
	BossShowcaseTuning& GetTuning() { return tuning_; }

private:
	enum class Shot
	{
		None,
		Intro,
		PhaseShift,
		Finish,
	};

	void Start(Shot shot, const char* sequencePath, float blendInSec, const KCE::Vector3& boss, const KCE::Vector3& player);
	void OnCutsceneFinished();
	void BeginEnding();
	void StartImpact();
	float Weight() const;

	BossShowcaseTuning tuning_;
	Shot shot_ = Shot::None;
	// 今の演出の経過
	float time_ = 0.0f;
	// カメラが戻りに入ったか、と、その時刻
	bool ending_ = false;
	float endTime_ = 0.0f;
	// とどめの斬り跡を出している途中か
	bool killCut_ = false;
	// とどめを刺した時の自機の足元。斬り跡の間も暗くしない
	KCE::Vector3 killPlayer_{};
	// 砕けるまでの秒
	float untilShatter_ = 0.0f;
	// 始めたときのボスの足元と、そこからプレイヤーへの向き
	KCE::Vector3 focus_ = { 0.0f, 0.0f, 0.0f };
	KCE::Vector3 toPlayer_ = { 0.0f, 0.0f, -1.0f };
	// 閃光と衝撃波の経過。大きいと出さない
	float impact_ = 1000.0f;
	bool shattered_ = false;
	float shatterTime_ = 0.0f;
	bool phase2_ = false;
	float mood_ = 0.0f;
};
