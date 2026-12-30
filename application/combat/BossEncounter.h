#pragma once
#include <array>
#include <cstddef>
#include <string>

#include "Boss.h"
#include "BossAttackTable.h"
#include "BossShowcase.h"
#include "BossTuning.h"
#include "feedback/HitFeedbackPlayer.h"
#include "feedback/HitFeedbackProfile.h"
#include "math/Vector3.h"
#include "ui/HudState.h"

class AttackCue;

namespace KCE
{
class Camera;
class GameObject;
class GameObjectManager;
} // namespace KCE

/**
 * @brief ボス戦のつなぎ役。ArenaScene が呼ぶ口を1か所にまとめる。
 *
 * 持っているもの: ボス本体（Boss）、調整値（boss.json）、攻撃の表（boss_attacks.json）、
 * 演出のプロファイル、撃破の演出（ヒットストップ → スロー → ズーム → 砕ける）、破片、体力バーと崩しゲージの HUD、ImGui。
 *
 * - ダメージを受けるのも、プレイヤーに当てるのも、結果はここで受け渡す（ArenaScene は呼ぶだけ）
 * - 撃破演出のスローは Enemy / Player の時計の倍率だけを触る（Game の時計・ポーズとは競合しない）
 * - 単一スレッド（メインスレッド）から使う
 */
class BossEncounter
{
public:
	// 同時に飛ぶ破片の数
	static constexpr size_t kMaxDebris = 96;

	/**
	 * @brief GameObject の枠・破片・調整値・演出を用意する（シーンの初期化で1回）。
	 * @param manager 所有者（GameObjectManager）
	 * @param feedback ヒット演出の実行側。所有しない（シーンのメンバ。このクラスより長く生きる）
	 * @param camera ズームを送るカメラ。所有しない（CameraManager が持つ）。nullptr ならズームなし
	 * @param player プレイヤー。所有しない（GameObjectManager が持つ。シーンの間は生きている）。ヒットストップの攻撃側に使う
	 * @param arenaLimit アリーナの端（中心から。m）
	 */
	void Initialize(KCE::GameObjectManager* manager, HitFeedbackPlayer* feedback, KCE::Camera* camera, KCE::GameObject* player, float arenaLimit);

	/** @brief スローを戻して、参照を手放す（シーン終了時） */
	void Finalize();

	/**
	 * @brief ボスを出す。既にいたら置き換える（撃破演出の最中でも止めて作り直す）。
	 * @param playIntro 登場の見せ場を流すか。練習では流さず、すぐ始める
	 * @param forcedAttack 最初の一手から、この行の技だけを出させる。-1 なら普通に選ぶ
	 */
	void Spawn(const KCE::Vector3& playerPosition, bool playIntro = true, int forcedAttack = -1);

	/** @brief ボスを消す。撃破演出も止めて、スローを戻す */
	void Despawn();

	/** @brief 真なら、撃破の破片を消さずに宙で止めておく（クリアの演出で使う） */
	void SetHoldDebris(bool hold) { holdDebris_ = hold; }

	/**
	 * @brief 止まっている破片を、次の画に収まるように並べ直す。画を切り替えた瞬間に呼ぶ。
	 * @param center 並べる中心（自機の足元）
	 * @param viewYaw カメラが見ている向き（ラジアン）。手前側には置かない
	 */
	void ArrangeDebris(const KCE::Vector3& center, float viewYaw);

	/**
	 * @brief 破片を光に変えて、1点へ吸い込む。ArrangeDebris の後で毎フレーム呼ぶ。
	 * @param target 吸い込む先
	 * @param progress 0 で始まり、1 で全部吸い終わる
	 */
	void AbsorbDebris(const KCE::Vector3& target, float progress);

	/** @brief 1フレーム進める（敵の更新の位置で呼ぶ）。ボス・破片・イベントの演出 */
	void Update(const KCE::Vector3& playerPosition);

	/** @brief 撃破演出を進める。実時間で数える。justDodge_.Update() より後で呼ぶ（スローの倍率を上書きするため） */
	void UpdateRealTime();

	/** @brief 見せ場（登場・フェーズ2・撃破）が始まった合図。1回読んだら消える（ジャスト回避のスローを止めるのに使う） */
	bool ConsumeCinematicStart();

	/** @brief 登場の最中か（操作と戦闘を止める） */
	bool IsIntroPlaying() const { return showcase_.IsIntroPlaying(); }
	/** @brief 登場を飛ばす */
	void SkipIntro() { showcase_.SkipIntro(); }

	/**
	 * @brief 見せ場のスローを掛ける。ほかのスローより後で呼ぶ。
	 */
	void ApplyCinematic();

	/** @brief HUD に出す見せ場の飾り */
	HudCinematicState GetCinematicOverlay() const { return showcase_.GetOverlay(); }
	const BossShowcase& GetShowcase() const { return showcase_; }

	/** @brief プレイヤーの攻撃を受けられるか */
	bool CanBeHit() const { return boss_.IsAlive(); }

	/** @brief 球（プレイヤーの攻撃の判定）が体に重なっているか */
	bool OverlapsSphere(const KCE::Vector3& center, float radius) const;

	/**
	 * @brief プレイヤーの攻撃が当たった。ダメージ・崩しゲージ・ヒット演出・撃破の開始まで面倒を見る。
	 * @param damage 素のダメージ（倍率を掛ける前）
	 * @param counterMultiplier 反撃の窓の倍率。ダウン中や縛っている間は、そちらの倍率と比べて大きいほうだけ使う
	 * @param counterActive ジャスト回避かパリィの反撃の窓の最中か（崩しゲージが多く溜まる）
	 * @param context 誰が誰に当てたか（target はこちらで差し替える）
	 * @param profile 通常のヒット演出
	 */
	void ApplyPlayerHit(int damage, float counterMultiplier, bool counterActive, HitContext context, const HitFeedbackProfile& profile, float gaugeScale = 1.0f);

	/**
	 * @brief 硬い体（Boss::IsHardened）に弾かれた演出だけを出す。ダメージも崩しゲージも入らない。
	 * @param context 当たった位置と向き（target はこちらで差し替える）
	 * @param recoilDirection ボスが傾く向き（ワールド）
	 * @param recoilScale 攻撃の段ごとの、のけぞりの倍率。さらに deflectRecoilScale を掛ける
	 */
	void PlayDeflect(HitContext context, const KCE::Vector3& recoilDirection, float recoilScale);

	/** @brief お供がボスを縛る。口が開いて核が出る。縛れない状態なら false */
	bool StartBind();

	/**
	 * @brief お供の攻撃など、攻撃側が決まっていない当たり。
	 * @param damage ダメージ（反撃の窓の倍率は掛けない）
	 * @param context 演出の向き・強さ
	 * @param profile ヒット演出
	 */
	void ApplyOtherHit(int damage, HitContext context, const HitFeedbackProfile& profile);

	/**
	 * @brief ジャスト回避の判定。ボスの脅威が窓の中で、無敵のプレイヤーが範囲にいれば、その打撃を無効にする。
	 * @param playerPosition プレイヤーの位置
	 * @param margin 範囲に足す余白（m）
	 * @param windowBeforeSec 判定が出る何秒前から
	 * @param windowAfterSec 判定が出てから何秒後まで
	 * @return 成立したら true
	 */
	bool ProcessJustDodge(const KCE::Vector3& playerPosition, float margin, float windowBeforeSec, float windowAfterSec);

	/**
	 * @brief パリィの判定。窓の中で構えが範囲に重なれば、ボスを崩して崩しゲージを溜める。
	 * @param perfectBeforeSec 判定が出るまでの残りがこの秒以内なら「ぎりぎり」
	 * @param earlyStaggerScale 早めに受けたときに、溜まる崩しゲージへ掛ける倍率
	 * @param outDirection プレイヤーからボスへの向き（水平）
	 * @param outObject 受け止めたボス。所有しない
	 * @param outPerfect ぎりぎりで受けたか
	 * @return 成立したら true
	 */
	bool ProcessParry(const KCE::Vector3& playerPosition, float margin, float windowBeforeSec, float windowAfterSec, float perfectBeforeSec,
		float earlyStaggerScale, KCE::Vector3& outDirection, KCE::GameObject*& outObject, bool& outPerfect);

	/**
	 * @brief プレイヤーに届いたボスの攻撃を1件取り出す。
	 * @param outDirection ボスからプレイヤーへの向き
	 * @param outDef 攻撃の表の行（ダメージ・演出名。所有しない。表が生きている間だけ有効）
	 */
	bool PopPlayerHit(KCE::Vector3& outDirection, const BossAttackDef*& outDef);

	/** @brief 予兆の地面の表示とデバッグ表示を描く */
	void DrawLines(bool showHitbox) const;

	/** @brief 攻撃の合図・縮む輪・足元の範囲を描く（AttackCue 経由） */
	void DrawCue(const AttackCue& cue) const;

	/** @brief 画面上部の体力バーと崩しゲージ（ImGui の前景描画）。ボスが出ていないときは何も出さない */
	void DrawHud() const;

	/**
	 * @brief 新しい HUD（GameHud）に渡す、ボスの体力・崩しゲージの状態を埋める。
	 * @param out 出力。ボスが出ていないとき（や撃破で体が消えているとき）は active = false
	 */
	void FillHudState(HudBossState& out) const;

	/** @brief ImGui「戦闘」の中に出すボスの項目 */
	void DrawImGui();

	/** @brief 核が砕けた合図。1回読んだら消える */
	bool ConsumeCoreBreak();
	/** @brief 核が弾ける光と手応えを出す。合体攻撃があるときは、斬った瞬間にシーンが呼ぶ */
	void PlayCoreBreak();

	/** @brief ボスの見せ場（登場・フェーズ移行・撃破）の最中か。時計とカメラはその間ボス側が持つ */
	bool IsCinematicPlaying() const { return defeatPhase_ != DefeatPhase::None || showcase_.IsPlaying(); }
	Boss& GetBoss() { return boss_; }
	const Boss& GetBoss() const { return boss_; }
	BossTuning& GetTuning() { return tuning_; }
	// 攻撃の表。攻撃エディタが編集する（Boss は表を参照で読むので、変えるとそのまま反映される）
	BossAttackTable& GetAttackTable() { return table_; }

private:
	/** @brief 撃破演出の段階 */
	enum class DefeatPhase
	{
		None,
		HitStop, // 長いヒットストップ。ボスは震えている
		Slow,    // スロー＋ズーム
		Shatter, // 砕けた。スローが戻っていく
	};

	/** @brief 演出プロファイルの種類 */
	enum ProfileKind : size_t
	{
		kProfilePhase,
		kProfileDown,
		kProfileDefeat,
		kProfileBurst,
		kProfileDeflect,
		kProfileCoreBreak,
		kProfileCount,
	};

	/** @brief 破片1つ。GameObject は使い回す */
	struct Debris
	{
		bool active = false;
		// 所有は GameObjectManager。シーンの間は生きている
		KCE::GameObject* object = nullptr;
		KCE::Vector3 velocity = { 0.0f, 0.0f, 0.0f };
		KCE::Vector3 rotation = { 0.0f, 0.0f, 0.0f };
		KCE::Vector3 spin = { 0.0f, 0.0f, 0.0f };
		float life = 0.0f;
		float lifeMax = 1.0f;
		float size = 0.2f;
		// 種類ごとの落ちる速さと跳ね方
		float gravity = 0.0f;
		float bounce = 0.0f;
		// 吸い込みの始まりの位置と色、光の尾の端
		KCE::Vector3 start = { 0.0f, 0.0f, 0.0f };
		KCE::Vector4 startColor = { 1.0f, 1.0f, 1.0f, 1.0f };
		KCE::Vector3 tail = { 0.0f, 0.0f, 0.0f };
	};

	/** @brief ボスのイベント（フェーズ移行・ダウン）の演出を出す */
	void FlushEvents();
	void StartDefeat(const HitContext& context);
	void SpawnDebris(const KCE::Vector3& position);
	void UpdateDebris();
	void ApplySlowScale(float scale) const;
	void RestoreTimeScale();
	void PlayEventProfile(ProfileKind kind, float intensity);
	float RandRange(float lo, float hi);

	BossTuning tuning_;
	BossAttackTable table_;
	Boss boss_;

	// ヒット演出の実行側。所有しない（シーンのメンバ）
	HitFeedbackPlayer* feedback_ = nullptr;
	// ズームを送るカメラ。所有しない（CameraManager）。寿命はシーンより長い
	KCE::Camera* camera_ = nullptr;
	// プレイヤー。所有しない（GameObjectManager）。シーンの間は生きている
	KCE::GameObject* player_ = nullptr;
	float arenaLimit_ = 14.0f;

	// 演出のプロファイルと、読み書きするパス（ImGui で編集できる）
	static constexpr size_t kPathLength = 128;
	std::array<HitFeedbackProfile, kProfileCount> profiles_{};
	std::array<std::array<char, kPathLength>, kProfileCount> paths_{};

	DefeatPhase defeatPhase_ = DefeatPhase::None;
	// 今の段階に入ってからの実時間の秒
	float defeatTimer_ = 0.0f;
	bool cinematicStarted_ = false;
	bool coreBroken_ = false;
	BossShowcase showcase_;
	// 砕けたあと、体を隠した（HUD も消す）
	bool bodyHidden_ = false;
	// 撃破演出がスローを掛けているか（戻し忘れ防止）
	bool slowApplied_ = false;

	std::array<Debris, kMaxDebris> debris_{};
	unsigned int debrisSeed_ = 777u;
	// 破片を宙で止めておくか
	bool holdDebris_ = false;
	// 並べ直した後か（ここから先は AbsorbDebris が動かす）
	bool debrisArranged_ = false;
	// 吸い込みの進み（0〜1）
	float absorb_ = 0.0f;

	// ImGui 用。強制する攻撃の選択（-1 で通常）
	int debugForcedAttack_ = -1;
	int debugStartAttack_ = 0;
};
