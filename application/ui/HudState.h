#pragma once
#include "combat/PlayerSkills.h"

/**
 * @brief HUD に渡す「いまの状態」。シーンが毎フレーム埋める。
 *
 * - HUD は戦闘やチュートリアルの中身（クラス）を知らない。数字と文字を受け取るだけ
 * - 文字列のポインタは、その Update 呼び出しの間だけ有効でいい（HUD は中身をコピーして持つ）
 */

/** @brief プレイヤーの体力 */
struct HudPlayerState
{
	// 出すか。HP の部品がまだ無いシーンでは false
	bool visible = false;
	int hp = 0;
	int maxHp = 1;
};

/** @brief ボスの体力と崩しゲージ */
struct HudBossState
{
	// 反撃の窓が開いている。合図を控えめにする
	bool quiet = false;
	// ボスが場にいるか。false なら何も出さない
	bool active = false;
	// 名前と体力バーを出すか。練習では、縛る合図だけを使う
	bool showBar = true;
	int hp = 0;
	int maxHp = 1;
	bool phase2 = false;
	// フェーズ2へ移る体力の割合（体力バーの目印の位置）
	float phase2HpRatio = 0.5f;
	// 崩しゲージ（0〜1）
	float stagger01 = 0.0f;
	bool down = false;
	// ダウンの残り（1 → 0）
	float downRemain01 = 0.0f;
	// ダウンの経過秒（DOWN! の点滅用）
	float downElapsed = 0.0f;
	// 復帰の予兆の間
	bool riseWarning = false;
	// お供に縛られているか、解けるまでの秒と割合（1 → 0）
	bool bound = false;
	float bindRemainingSec = 0.0f;
	float bindRemain01 = 0.0f;
	// 核の残り（1 → 0）。砕けた後は、次に縛るまで 0 のまま
	float core01 = 1.0f;
	// 核が砕けたのを合体攻撃で見せる。画面の花と文字は重ねない
	bool breakInWorld = false;
	// 画面のどこにいるか（仮想画面の px）。画面の外なら、近い方の端の外
	float screenX = 0.0f;
	float screenY = 0.0f;
};

/** @brief お供の支援スキル */
struct HudAssistState
{
	bool visible = false;
	// クールダウンの残り秒。0 以下で READY
	float remainingSec = 0.0f;
	// クールダウンの残りの割合（1 → 0）
	float remain01 = 0.0f;
	// 成功の回数でためる場面なら、必要な数（1以上）と今の数。0 なら時間で回復する
	int chargeMax = 0;
	int charge = 0;
	// 今呼べばボスを縛れる。その残りの秒と割合（1 → 0）
	bool bindReady = false;
	float windowSec = 0.0f;
	float window01 = 0.0f;
};

/** @brief プレイヤーのスキルゲージ */
struct HudSkillState
{
	bool visible = false;
	// 0〜1
	float gauge01 = 0.0f;
	bool dashReady = false;
	bool finalReady = false;
	// 使えるようになったときに出す、必殺技の名前
	const char* finalName = kUltimateName;
};

/** @brief 必殺の見せ場の飾り。出ている間は、普段の HUD を全部隠す */
struct HudFinalState
{
	bool active = false;
	// 題字の濃さ（0〜1）
	float titleAlpha = 0.0f;
};

/** @brief ジャスト回避やパリィの後の、反撃の窓 */
struct HudCounterState
{
	bool active = false;
	float multiplier = 1.0f;
	float remainingSec = 0.0f;
};

/** @brief チュートリアルの指示（画面の上） */
struct HudTutorialState
{
	bool visible = false;
	// 指示の文（UTF-8）
	const char* text = "";
	// 操作の種類（"move" / "attack" / "dodge" / "parry" / "defend" / "bind" / "dash" / "final" / 空）。ボタン表示の選択に使う
	const char* action = "";
	// 成功したときに、指示と入れ替える短い言葉（UTF-8）。空なら出さない
	const char* successText = "";
	// 間違えたときの短い文（UTF-8）。空なら出さない
	const char* hint = "";
	// 何手順目か（0 始まり）。切り替わりを見るのに使う
	int stepIndex = 0;
	// 手順の途中で指示が変わる段階（0 始まり）
	int phase = 0;
	// 必要な回数と、いまの回数
	int requiredCount = 1;
	int progress = 0;
	// 成功の間
	bool holding = false;
	// この手順が始まってからの秒と、成功の間の経過秒（フェード用）
	float stepElapsed = 0.0f;
	float holdElapsed = 0.0f;
	// フェードの長さと成功の間の長さ（秒）
	float fadeSec = 0.35f;
	float holdSec = 1.0f;
	// スキップの長押しの進み（0〜1）と、案内を出すか
	float skip01 = 0.0f;
	bool showSkipHint = false;
	// パッドを使っているか（ボタン表示の切り替え）
	bool usingGamepad = false;
};

/** @brief 行き先の目印。画面の外にあれば、近い方の端に矢印を出す */
struct HudGuideState
{
	bool active = false;
	// 画面のどこにあるか（仮想画面の px）
	float screenX = 0.0f;
	float screenY = 0.0f;
	// 目印の下に書く文字。空なら矢印だけ
	const char* label = "";
};

/** @brief 「今！」で何をさせるか。金の攻撃はパリィ、赤い攻撃は回避 */
enum class DefendCue
{
	None,
	Parry,
	Dodge,
};

/** @brief ボスの見せ場の飾り（上下の帯・見出し・閃光） */
struct HudCinematicState
{
	// 帯の出具合（0〜1）。0 より大きい間は、普段の HUD を隠す
	float letterbox01 = 0.0f;
	// 見出し。文字列リテラルを指す
	const char* title = "";
	const char* subTitle = "";
	float titleAlpha = 0.0f;
	// 画面全体の白い閃光の濃さ（0〜1）
	float flash01 = 0.0f;
	bool showSkipHint = false;
};

/** @brief 1フレーム分の HUD の入力 */
struct HudFrame
{
	HudPlayerState player;
	HudBossState boss;
	HudAssistState assist;
	HudSkillState skill;
	// 敵の攻撃が、いま防げる範囲にあるときの指示（「今！」を出す）
	DefendCue defendCue = DefendCue::None;
	// もう慣れた。文字を出さず、キーの絵だけにする
	bool defendCueCompact = false;
	// 押すまで敵を止めて待っている。合図を大きく出す
	bool defendCueWaiting = false;
	// 演出中で HUD を隠している。明けたら滑り込みからやり直す
	bool hidden = false;
	// 体力が尽きた。指示や技の表示は消して、暗くする
	bool defeated = false;
	float defeat01 = 0.0f;
	// ボスが崩れている。斬り始めるまでに途切れないように、連撃の残り時間を止める
	bool keepCombo = false;
	// 決着がついた。見せ場の飾りだけ残して、もう出さない
	bool finished = false;
	HudCounterState counter;
	HudTutorialState tutorial;
	HudGuideState guide;
	HudCinematicState cinematic;
	HudFinalState finalShow;
};
