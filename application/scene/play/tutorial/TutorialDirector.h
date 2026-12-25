#pragma once
#include <cstddef>
#include <string>
#include <vector>

/**
 * @brief チュートリアルの手順が待つ「出来事」の種類。
 *
 * ゲーム側（シーン）は、起きたことを Notify で知らせるだけ。手順を数えるのは TutorialDirector。
 */
enum class TutorialEvent
{
	MoveReach,  // 光る床に着いた
	AttackHit,  // 攻撃が当たった
	Dodge,      // 敵の攻撃に対して回避が成立した
	JustDodge,  // ジャスト回避が成立した
	CounterHit, // 反撃の窓の間に攻撃が当たった
	Parry,      // パリィが成立した
	Defend,     // 光の色に合った操作で防いだ（金はパリィ、赤は回避）
	Dash,       // 抜刀突進が当たった
	CoreBreak,  // 縛ったボスの核を砕いた
	FinalHit,   // 必殺技が当たった
	ExitEnter,  // 開いた出口に入った
	Count
};

/** @brief 手順ごとに場に出す敵の種類 */
enum class TutorialEnemyKind
{
	None,    // 敵なし
	Dummy,   // 動かない的（壊れても復活する）
	Soldier, // 訓練用のノイズ兵（予兆が長く、攻撃が弱い）
	Rusher,  // 訓練用の突進型。パリィできない赤い攻撃をする
	Mixed,   // ノイズ兵と突進型を1体ずつ、入れ替えて出す
	Boss,    // 弱めたボス。パリィできる突進だけをしてくる
};

/** @brief 手順の途中で入れ替える指示。「弾け」→「縛れ」→「核を斬れ」のように続けてやることに使う */
struct TutorialPhaseDef
{
	std::string text;
	std::string action;
};

/**
 * @brief 手順1つの定義。JSON（tutorial_steps.json）の配列の1要素。
 */
struct TutorialStepDef
{
	// 手順の名前（ログ・ImGui 用）
	std::string id;
	// 画面の上に出す指示の文（日本語、短く）
	std::string text;
	// 成功したときに、指示と入れ替える短い言葉
	std::string successText;
	// 指示の横に出すボタン表示の種類（move / attack / dodge / parry / defend / bind / dash / final / 空）
	std::string action;
	// 途中で入れ替える指示。いつ入れ替えるかはシーンが決める（反撃できる・縛れる・縛っている）
	std::vector<TutorialPhaseDef> phases;
	// 待つ出来事（move / attack / dodge / just_dodge / counter / parry / defend / dash / core_break / final / exit）
	std::string event = "attack";
	// 必要な回数
	int count = 1;
	// 成功時の演出名（floor_glow / shatter / afterimage / slow / sparks / rift_glow）
	std::string effect;
	// 場に出す敵（none / dummy / soldier / rusher / mixed / boss）
	std::string enemy = "none";
	// 光る床の位置（event が move のときだけ使う。部屋の中心から。m）
	float x = 0.0f;
	float z = 0.0f;

	// 読み込み時に文字列から決めた値
	TutorialEvent eventKind = TutorialEvent::AttackHit;
	TutorialEnemyKind enemyKind = TutorialEnemyKind::None;
};

/**
 * @brief チュートリアルの手順の状態機械。ゲームのことは何も知らない。
 *
 * - 手順は JSON の配列。出来事は Notify で受けて、今の手順が待つ種類だけ数える
 * - 手順が満たされたら成功の間（successHold）を置いてから次へ進む。その間の出来事は数えない
 * - スキップは UpdateSkip に「押しているか」を渡す。ゲージが満ちたら出口の手順へ飛ぶ
 * - 時間は実時間で進める（ジャスト回避のスローに引きずられない）
 * - 毎フレームの確保なし
 */
class TutorialDirector
{
public:
	/** @brief 既定の手順（JSON が読めないときの保険）に差し替える */
	void SetDefaultSteps();

	/**
	 * @brief 手順の JSON を読む。読めなければ今の手順のまま。
	 * @param relativePath application/Resources からの相対パス
	 * @return 読めたら true
	 */
	bool LoadSteps(const std::string& relativePath);

	/** @brief 今の手順を JSON に書く。Load / 前回の Save のパスに書く */
	bool SaveSteps() const;

	/** @brief 最初の手順からやり直す */
	void Reset();

	/** @brief 指定の手順へ飛ぶ（数えた回数は 0 に戻る） */
	void JumpTo(size_t index);

	/** @brief 出口の手順へ飛ぶ（スキップ用）。出口の手順が無ければ最後の手順 */
	void SkipToExit();

	/**
	 * @brief 出来事を知らせる。今の手順が待つ種類なら数える。
	 * @param event 起きたこと
	 */
	void Notify(TutorialEvent event);

	/** @brief 今の手順を失敗した。続けて失敗した回数を数える（助けを出すかの判断に使う） */
	void NotifyFail();
	/** @brief 今の手順で続けて失敗した回数。成功するたびに1つ減る */
	int GetFailCount() const { return failCount_; }

	/**
	 * @brief 実時間で1フレーム進める。成功の間が終われば次の手順へ。
	 * @param realDt 実時間の秒
	 * @param successHoldSec 成功の間の長さ
	 */
	void Update(float realDt, float successHoldSec);

	/**
	 * @brief スキップの長押しを進める。
	 * @param held 押しているか
	 * @param realDt 実時間の秒
	 * @param holdSec 満ちるまでの秒。0 以下ならすぐ満ちる
	 */
	void UpdateSkip(bool held, float realDt, float holdSec);

	size_t GetStepCount() const { return steps_.size(); }
	const TutorialStepDef& GetStep(size_t index) const { return steps_[index]; }
	std::vector<TutorialStepDef>& GetStepsEditable() { return steps_; }
	/** @brief 編集した文字列から eventKind / enemyKind を決め直す */
	void ResolveAll();

	size_t GetIndex() const { return index_; }
	/** @brief 今の手順。手順が無いなら nullptr（所有しない） */
	const TutorialStepDef* GetCurrent() const;
	/** @brief 今の手順で数えた回数 */
	int GetProgress() const { return progress_; }
	/** @brief 今の手順の成功の間か */
	bool IsHolding() const { return holding_; }
	/** @brief 成功してからの経過（実時間の秒）。成功の間でなければ 0 */
	float GetHoldElapsed() const { return holding_ ? holdTimer_ : 0.0f; }
	/** @brief 今の手順に入ってからの経過（実時間の秒）。指示の文の出入りに使う */
	float GetStepElapsed() const { return stepTimer_; }
	/** @brief 全部の手順が終わったか（最後の手順の成功の間も終わった） */
	bool IsFinished() const { return finished_; }
	/** @brief 今の手順が出口か（出口の扉を開けるかの判断に使う） */
	bool IsExitStep() const;
	/** @brief スキップの長押しの進み具合（0〜1） */
	float GetSkipProgress() const { return skipProgress_; }

	/**
	 * @brief 手順が成功した合図。1回読んだら消える。
	 * @param outStep 成功した手順。所有しない（steps_ の要素）。次の読み込みまでの間だけ有効
	 */
	bool ConsumeSuccess(const TutorialStepDef*& outStep);

	/** @brief 手順が切り替わった合図。1回読んだら消える。敵の入れ替えに使う */
	bool ConsumeStepChanged();

	/** @brief 出来事の名前（ImGui 用） */
	static const char* GetEventName(TutorialEvent event);

private:
	void EnterStep(size_t index);
	void Resolve(TutorialStepDef& step) const;

	std::vector<TutorialStepDef> steps_;
	std::string path_;

	size_t index_ = 0;
	int progress_ = 0;
	int failCount_ = 0;
	bool holding_ = false;
	float holdTimer_ = 0.0f;
	float stepTimer_ = 0.0f;
	bool finished_ = false;
	float skipProgress_ = 0.0f;

	bool pendingSuccess_ = false;
	size_t successIndex_ = 0;
	bool stepChanged_ = false;
};
