#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "ArenaTuning.h"
#include "graphics/atmosphere/FogRenderer.h"
#include "light/DirectionalLight.h"
#include "math/Vector3.h"

namespace KCE
{
class GameObject;
class GameObjectManager;
class LightManager;
} // namespace KCE

/**
 * @brief ステージ1のフィールド（見た目）の調整値。ステージ2、3は JSON を差し替えるだけで色と飾りを変える。
 *
 * - 色は Vector3（1 超えの HDR 可）。ライトで暗くなるぶんを見込んで、少し明るめに置く
 * - 「数・形」の項目は Initialize で作るので、変えたら Save してシーンを開き直す
 * - 「色・光・粒」の項目は遊びながら変えられる（静的な物の色は ImGui の「色を反映」で塗り直す）
 */
class StageFieldTuning : public ArenaTuningBase
{
public:
	StageFieldTuning();

	// 飾り全体のオン / オフ。戦闘の確認で消す用（消すと旧グリッドの見た目に戻る）
	bool enabled = true;

	// --- 数・形（開き直しで反映）---
	// 石畳の同心円の数と、石 1 枚の長さ・すき間・厚み（m）
	int ringCount = 4;
	float tileLength = 3.2f;
	float tileGap = 0.14f;
	float tileHeight = 0.06f;
	// 石柱の数・外側への距離（広場の縁から）・太さ・高さの範囲・欠けている割合
	int pillarCount = 16;
	float pillarDistance = 3.0f;
	float pillarWidth = 1.6f;
	float pillarMinHeight = 5.0f;
	float pillarMaxHeight = 8.5f;
	float brokenRatio = 0.3f;
	// 柱の上の点光源の数（柱を等間隔に選ぶ。0 で無し）
	int pillarLightCount = 6;
	// 苔むした岩の数と、広場の縁から置く距離の範囲
	int rockCount = 14;
	float rockDistanceMin = 7.0f;
	float rockDistanceMax = 18.0f;
	// 門（+Z 側＝カメラの向こう）。広場の縁からの距離
	bool archEnabled = true;
	float archDistance = 9.0f;
	// 遠景の浮島の数と、プレイヤーからの距離（カメラの遠クリップ内に収める）
	int islandCount = 5;
	float islandDistance = 70.0f;
	// 星・光の欠片の数
	int starCount = 36;
	// 蛍の最大数と、魔法陣から立ち上る光の最大数
	int fireflyCount = 40;
	int riserCount = 14;

	// --- 色 ---
	KCE::Vector3 groundColor = { 0.03f, 0.06f, 0.06f };
	KCE::Vector3 tileColorA = { 0.20f, 0.24f, 0.26f };
	KCE::Vector3 tileColorB = { 0.14f, 0.19f, 0.22f };
	KCE::Vector3 pillarColor = { 0.22f, 0.26f, 0.28f };
	KCE::Vector3 mossColor = { 0.09f, 0.22f, 0.14f };
	KCE::Vector3 rockColor = { 0.14f, 0.18f, 0.18f };
	KCE::Vector3 islandColor = { 0.03f, 0.07f, 0.10f };
	// 魔法陣の線（HDR。足元の攻撃範囲の赤と離れた青緑）
	KCE::Vector3 runeColor = { 0.15f, 0.9f, 1.0f };
	KCE::Vector3 crackColor = { 0.10f, 0.15f, 0.16f };
	// 戦える範囲の縁の線
	KCE::Vector3 edgeColor = { 0.10f, 0.55f, 0.65f };
	KCE::Vector3 starColor = { 1.1f, 1.5f, 1.7f };
	KCE::Vector3 fireflyColor = { 0.5f, 1.4f, 1.6f };
	KCE::Vector3 riserColor = { 0.3f, 1.4f, 1.7f };

	// --- ライト・霧 ---
	KCE::Vector3 ambientColor = { 1.0f, 2.4f, 2.6f };
	KCE::Vector3 sunColor = { 0.55f, 0.85f, 1.0f };
	float sunIntensity = 0.8f;
	KCE::Vector3 runeLightColor = { 0.2f, 1.0f, 1.0f };
	float runeLightIntensity = 0.9f;
	float runeLightRadius = 16.0f;
	KCE::Vector3 pillarLightColor = { 0.2f, 0.9f, 0.9f };
	float pillarLightIntensity = 0.8f;
	float pillarLightRadius = 10.0f;
	// 霧（空の色も兼ねる）。density を上げると遠くが霞む
	bool fogEnabled = true;
	KCE::Vector3 fogColor = { 0.05f, 0.14f, 0.18f };
	float fogDensity = 0.007f;
	float fogSkyAmount = 0.9f;
	float fogMaxOpacity = 0.85f;

	// --- 動き ---
	// 魔法陣の線の強さ（HDR の倍率）と、脈打つ幅・速さ
	float runeIntensity = 1.0f;
	float runePulseAmount = 0.25f;
	float runePulseSpeed = 1.2f;
	// 蛍の大きさ・昇る速さ・漂う高さの上限
	float fireflySize = 0.14f;
	float fireflyRiseSpeed = 0.5f;
	float fireflyMaxHeight = 6.0f;
	// 立ち上る光の出る間隔（秒）・昇る速さ・高さ
	float riserIntervalSec = 0.35f;
	float riserRiseSpeed = 4.0f;
	float riserHeight = 3.5f;
};

/**
 * @brief ステージ1のフィールド。床の石畳・魔法陣・周囲の石柱・岩・門・遠景・光の粒・ライト・霧を作って動かす。
 *
 * - 図形（立方体）、線、ライト、霧だけで作る。外部の素材は使わない
 * - 飾りは全部、広場の外側かアリーナの床の上に薄く置く。当たり判定は持たない
 * - ArenaScene が Initialize / Update / DrawLines / Finalize を呼ぶ。広さは arenaHalfSize で決まる
 * - ライトと霧は共有の物を触るので、Finalize で元に戻す
 */
class StageField
{
public:
	/**
	 * @brief 飾りを作る。
	 * @param manager ゲームオブジェクトの管理。所有は呼び出し側（シーンの間は生きている）
	 * @param lightManager ライトの管理。非所有。シーンより長く生きる
	 * @param baseFloor アリーナの床。色だけ変える。非所有。シーンの間は生きている
	 * @param arenaHalfSize 戦える範囲の半幅（m）
	 * @param tuningPath 調整値の JSON（application/Resources からの相対）
	 */
	void Initialize(KCE::GameObjectManager* manager, KCE::LightManager* lightManager, KCE::GameObject* baseFloor, float arenaHalfSize, const std::string& tuningPath);

	/** @brief ライトと霧を元に戻す。 */
	void Finalize();

	/**
	 * @brief 毎フレームの更新（蛍・光の立ち上り・遠景の追従・魔法陣の脈動）。確保しない。
	 * @param playerPosition 遠景を重ねる基準（プレイヤーの位置）
	 * @param dt 経過秒（実時間。ヒットストップに止められない）
	 */
	void Update(const KCE::Vector3& playerPosition, float dt);

	/** @brief 魔法陣・割れ目・縁の線を描く。無効のときは何もしない。 */
	void DrawLines() const;

	/** @brief 飾りが有効か。無効なら呼び出し側は旧グリッドを描く。 */
	bool IsEnabled() const { return active_; }

	/** @brief ImGui（オン/オフ・調整値・Save/Load）。 */
	void DrawImGui();

private:
	/** @brief 飾りの 1 個（所有は GameObjectManager）。 */
	struct Piece
	{
		// 所有は GameObjectManager。シーンの間は生きている（Destroy せず使い回す）
		KCE::GameObject* object = nullptr;
		// 色の塗り直し用。0=石畳A/B 1=柱 2=苔 3=岩 4=浮島 5=星 6=蛍 7=光の立ち上り 8=発光（門）
		int colorKind = 0;
		// 石畳の色ムラ（0〜1）
		float shade = 0.0f;
	};

	/** @brief 立方体を 1 つ置く。 */
	KCE::GameObject* MakeBox(const std::string& name, const KCE::Vector3& position, const KCE::Vector3& halfScale, float yaw, int colorKind, bool emissive, float shade = 0.0f);
	void BuildFloor();
	void BuildPillars();
	void BuildRocks();
	void BuildArch();
	void BuildSky();
	void BuildParticles();
	void BuildCracks();
	void SetupLights();
	void ApplyFogAndLights(bool on);
	void ApplyVisibility();
	void ApplyColors();
	KCE::Vector3 ColorOf(const Piece& piece) const;
	float Rand01();

	/** @brief 魔法陣の円を線で描く。 */
	void DrawCircle(float radius, float y, const KCE::Vector3& color, int segments) const;

	static constexpr size_t kMaxPieces = 600;
	static constexpr size_t kMaxCracks = 40;
	static constexpr size_t kMaxLights = 8;

	StageFieldTuning tuning_;
	// 実際に効いているか（tuning_.enabled を ApplyVisibility で反映した結果）
	bool active_ = false;
	KCE::GameObjectManager* manager_ = nullptr;
	KCE::LightManager* lightManager_ = nullptr;
	KCE::GameObject* baseFloor_ = nullptr;
	float arenaHalf_ = 0.0f;
	// 広場（円）の半径。アリーナの正方形の外接円
	float plazaRadius_ = 0.0f;

	// 飾り（立方体）。作るときだけ確保して、あとは使い回す
	std::vector<Piece> pieces_;
	// 遠景の追従用の範囲（pieces_ の添字）。星・浮島はプレイヤーの XZ に付いてくる
	size_t skyBegin_ = 0;
	size_t skyEnd_ = 0;
	struct SkyOffset
	{
		KCE::Vector3 offset;
		float twinklePhase = 0.0f;
	};
	std::vector<SkyOffset> skyOffsets_;
	// 蛍と光の立ち上り（pieces_ の添字の範囲）
	size_t fireflyBegin_ = 0;
	size_t fireflyEnd_ = 0;
	size_t riserBegin_ = 0;
	size_t riserEnd_ = 0;
	struct Mote
	{
		KCE::Vector3 anchor;
		float phase = 0.0f;
		float speed = 1.0f;
		float height = 0.0f;
		float life = 0.0f;
	};
	std::vector<Mote> fireflies_;
	std::vector<Mote> risers_;
	float riserTimer_ = 0.0f;

	// 割れ目（線分の列）。作るときに決めて、毎フレーム線で描く
	struct Crack
	{
		KCE::Vector3 a;
		KCE::Vector3 b;
	};
	std::vector<Crack> cracks_;

	// 魔法陣の脈動の時間
	float time_ = 0.0f;
	// 乱数の種（作る位置が毎回同じになる）
	uint32_t seed_ = 12345u;

	// 点光源の名前（Finalize で外す）
	std::vector<std::string> lightNames_;
	// 触る前の共有の状態（Finalize と無効化で戻す）
	KCE::DirectionalLight prevDirectional_{};
	bool hasPrevDirectional_ = false;
	KCE::FogRenderer::Settings prevFog_{};
	bool hasPrevFog_ = false;
	// 床の元の色（無効のときに戻す）
	KCE::Vector4 prevFloorColor_ = { 0.0f, 0.0f, 0.0f, 1.0f };
	bool lightsApplied_ = false;
};
