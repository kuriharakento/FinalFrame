#pragma once
#include <string>
#include "jsonEditor/JsonEditableBase.h"

/**
 * @brief アリーナの調整値の入れ物。JSON の読み書きと ImGui の編集を持つ。
 *
 * - JsonEditableBase の LoadJson / SaveJson は "Resources/json/" をカレントからの相対で開く。
 *   このアプリは作業フォルダがソリューション直下なので届かない。だから Serialize / Deserialize だけ借りて、
 *   読み書きは PathManager で解決したパスで自前で行う
 * - 派生クラスはコンストラクタで Register する
 */
class ArenaTuningBase : public KCE::JsonEditableBase
{
public:
	/**
	 * @brief JSON から値を読む。ファイルが無いときは今の値のまま。
	 * @param relativePath application/Resources からの相対パス（例: "json/arena/player_move.json"）
	 * @return 読めたら true
	 */
	bool Load(const std::string& relativePath);

	/**
	 * @brief 今の値を JSON に書く。Load / 前回の Save のパスに書く。
	 * @return 書けたら true
	 */
	bool Save() const;

	/**
	 * @brief ImGui に編集 UI と Save / Load ボタンを描く。
	 */
	void DrawTuningImGui();

private:
	// 保存先（application/Resources からの相対）
	std::string path_;
};

/**
 * @brief プレイヤーの移動の調整値。
 */
class PlayerMoveTuning : public ArenaTuningBase
{
public:
	PlayerMoveTuning();

	// 最高速度（m/s）
	float maxSpeed = 7.0f;
	// 入力しているときの加速（m/s^2）。大きいほどすぐ最高速になる
	float acceleration = 40.0f;
	// 入力を離したときの減速（m/s^2）。大きいほどピタッと止まる
	float deceleration = 55.0f;
	// 向きを変える速さ（度/秒）
	float turnSpeedDegPerSec = 900.0f;
	// 切り返しのときの加速の倍率。1 で通常、大きいほど急に向きを変えられる
	float reverseAccelerationScale = 1.5f;
};

/**
 * @brief 三人称カメラの調整値。
 */
class FollowCameraTuning : public ArenaTuningBase
{
public:
	FollowCameraTuning();

	// プレイヤーの後ろ側への距離（m）
	float distance = 9.8f;
	// プレイヤーの足元からのカメラの高さ（m）
	float height = 5.4f;
	// 注視点の高さ（プレイヤーの足元から。m）
	float lookAtHeight = 1.5f;
	// 追従の速さ。大きいほどすぐ追いつく（lag が小さい）。0 以下は追いかけない
	float followSharpness = 6.0f;
	// カメラの向き（度）。0 で +Z 向き。移動はこの向きが「前」になる
	float yawDegrees = 0.0f;
	// 縦の視野角（度）。小さいと望遠になって映る範囲が狭い。大きいと広く映るが端が歪む
	float fovDegrees = 50.0f;

	// ---- カメラ操作（FollowCameraController） ----
	// パッド（右スティック・キーボード）の回す速さ（度/秒）。スティックを全部倒したとき
	float padSensitivityDegPerSec = 150.0f;
	// マウスの感度（度/ピクセル）
	float mouseSensitivityDegPerPixel = 0.12f;
	// 上下の反転。オンにすると、上へ倒すと下を向く
	bool invertYPad = false;
	bool invertYMouse = false;
	// pitch（カメラが注視点から見て上にある角度）の下限と上限（度）。既定の角度は distance と height で決まる
	float pitchMinDegrees = 5.0f;
	float pitchMaxDegrees = 75.0f;
	// 回転のなめらかさ。大きいほど入力にすぐ追いつく。0 でなめらかにしない
	float rotationSmoothing = 18.0f;
	// スティックを倒し続けると回転が速くなるか
	bool padAcceleration = true;
	// 加速しきったときの倍率
	float padAccelerationScale = 1.8f;
	// 倍率が最大になるまでの、倒し続ける時間（秒）
	float padAccelerationTime = 0.6f;
	// 前へ進んでいるとき、自動でカメラを背後へ回り込ませるか（既定はオフ）
	bool autoRecenter = false;
	// 自動の回り込みの速さ。大きいほど速い
	float autoRecenterSharpness = 1.5f;
	// リセット（R / R3）で背後へ戻る速さ。大きいほど速い
	float resetSharpness = 8.0f;
	// アリーナの半幅から、カメラの位置をこれだけ外まで許す（m）。今の distance なら届かない広さ
	float cameraBoundaryMargin = 12.0f;

	// ---- 敵を画面に収める ----
	bool focusEnabled = true;
	// 正面からこの角度（度）より外れた敵へ、カメラを回す
	float focusAngleDegrees = 24.0f;
	// 回す速さ。はみ出した角度に掛ける強さと、上限（度/秒）
	float focusSharpness = 3.5f;
	float focusMaxDegPerSec = 150.0f;
	// 自分でカメラを回したあと、この秒数は勝手に回さない
	float focusInputDelaySec = 1.0f;
	// この距離（m）までの敵を相手にする
	float focusRange = 16.0f;
	// 注視点を敵へ寄せる割合と、上限（m）
	float focusShiftRatio = 0.25f;
	float focusShiftMax = 1.8f;
	// 敵が少ない時に距離へ掛ける倍率（寄り）と、近くの敵が切れている時の倍率（引き）
	float nearDistanceScale = 0.8f;
	float farDistanceScale = 1.12f;
	// この距離（m）に crowdCount 体以上いたら寄らない
	float crowdRange = 8.0f;
	int crowdCount = 3;
	// 寄った後も、敵を画面の中心からこの割合より内側に残す（1 が端）
	float threatScreenEdge = 0.8f;
	// 寄る速さと引く速さ、倍率が1秒に変わる量の上限
	float zoomInSharpness = 1.2f;
	float zoomOutSharpness = 6.0f;
	float zoomMaxPerSec = 0.5f;
	// ボス戦で、カメラの距離に掛ける倍率
	float bossDistanceScale = 1.3f;
	// 寄せと引きの、なめらかさ
	float focusBlendSharpness = 3.0f;
};
