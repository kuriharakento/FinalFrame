#pragma once
#include "feedback/ParrySlabs.h"
#include "feedback/SuccessLook.h"
#include "math/Vector3.h"
#include "scene/play/arena/ArenaTuning.h"

class HudCanvas;
class SuccessFeedbackTuning;

/** @brief パリィの見た目の試作で使う調整値。JSON は Resources/json/arena/parry_look_trial.json */
class ParryLookTrialTuning : public ArenaTuningBase
{
public:
	ParryLookTrialTuning();

	// 完璧に対する大きさ。連続の途中と、早め
	float chainSize = 0.42f;
	float earlySize = 0.2f;
	// 敵・自機・お供の輪郭が、はじけた後に残る秒
	float outlineSec = 0.42f;
	// 反撃まで敵の体に残る回路の濃さ
	float bodyGlow = 0.8f;
	// 案A: 回路の線の長さ（m）と消えるまでの秒、床の板の高さ（m）、データ片の数
	float traceReach = 8.5f;
	float traceSec = 0.55f;
	float tileLift = 2.0f;
	int dataPieces = 120;
	// 案B: 足元の魔法陣の半径（m）と消えるまでの秒、床の高さ（m）、結晶の数
	float circleRadius = 8.4f;
	float circleSec = 0.95f;
	float slabLift = 1.2f;
	int crystals = 64;
	// 飛び散る石のかけらの数。どちらの案も同じ
	int chunks = 34;
};

/**
 * @brief パリィの見た目を「今・案A・案B」で切り替えて比べる試作。決まったら、このクラスごと消す。
 *
 * - 見た目だけを変える。止め・カメラ・音・判定・敵の動きには触らない
 * - F6 で見た目、F7 で練習の相手（自由訓練だけ）を替える
 * - 消すとき: PARRY_LOOK_TRIAL で探して、その行とこのファイル、ParryTrial.hlsli、parry_look_trial.json を消す
 * - メインスレッドからだけ使う。毎フレームの確保はしない
 */
class ParryLookTrial
{
public:
	/** @brief 練習の相手 */
	enum class Practice
	{
		Soldier,
		Rusher,
		BossRush,
		BossCombo,
		Count,
	};

	static ParryLookTrial& GetInstance();

	/** @brief F6 を見る。毎フレーム1回 */
	void Update();
	/** @brief 自由訓練で毎フレーム呼ぶ。F7 を見て、相手が変わったら true */
	bool UpdatePractice();
	/** @brief 自由訓練に入ったとき・出たとき */
	void SetPracticing(bool practicing) { practicing_ = practicing; }
	Practice GetPractice() const { return practice_; }

	/** @brief パリィが成立した。以降は Apply が見た目を差し替える */
	void Start(bool perfect, bool finale, const KCE::Vector3& contact, const KCE::Vector3& direction, const KCE::Vector3& feet);
	/** @brief 今の案に合わせて、床のめくれ方を差し替える */
	void ApplyShape(ParrySlabs::Shape& shape) const;
	/**
	 * @brief 今の案に合わせて、画面の見せ方を差し替える。今の演出を選んでいたら何もしない。
	 * @param age パリィからの秒
	 * @param cracked 反撃を待って、敵の体に跡を残している間か
	 */
	void Apply(float age, bool cracked, const SuccessFeedbackTuning& tuning, SuccessLook::Look& look);

	/** @brief 今どれを見ているかを、画面の左上に出す */
	void DrawLabel(HudCanvas& canvas) const;
	ParryLookTrialTuning& GetTuning() { return tuning_; }

private:
	ParryLookTrial();

	ParryLookTrialTuning tuning_;
	int look_ = 0;
	Practice practice_ = Practice::Soldier;
	bool practicing_ = false;
	// 弾いた時の案。演出の途中で切り替えても、混ざらないように
	int playing_ = 0;
	bool perfect_ = false;
	bool finale_ = false;
	// 床をめくらない小さいパリィで、破片をまだ出していないか
	bool piecesPending_ = false;
	KCE::Vector3 contact_{};
	KCE::Vector3 direction_{};
	KCE::Vector3 feet_{};
	float seed_ = 0.0f;
};
