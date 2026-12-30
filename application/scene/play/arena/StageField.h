#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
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
 * @brief 世界の壊れ具合で、ステージの光と霧をどう変えるか（WorldCorruption が作る）。weight が 0 なら何も変えない。
 */
struct StageGrade
{
	float weight = 0.0f;
	// 環境光・主光・燭台の明かり・床の線に掛ける倍率
	KCE::Vector3 ambientScale = { 1.0f, 1.0f, 1.0f };
	KCE::Vector3 sunScale = { 1.0f, 1.0f, 1.0f };
	float torchScale = 1.0f;
	float lineScale = 1.0f;
	// 寄せる先の霧の色と、濃さの倍率
	KCE::Vector3 fogColor = { 0.0f, 0.0f, 0.0f };
	float fogDensityScale = 1.0f;
	// 寄せる先の、空にかける霧の量（fogSkyAmount）
	float fogSkyAmount = 1.0f;
	// 寄せる先の水晶の色と、その明かりの色
	KCE::Vector3 crystalColor = { 0.0f, 0.0f, 0.0f };
	KCE::Vector3 crystalLightColor = { 0.0f, 0.0f, 0.0f };
};

/**
 * @brief ステージ1のフィールド（見た目）の調整値。ステージ2、3は JSON を差し替えるだけで色と飾りを変える。
 *
 * - 色は Vector3（1 超えの HDR 可）。ライトで暗くなるぶんを見込んで、少し明るめに置く
 * - 置き物の配置はここではなく、Level のファイル（json/level/field_<ステージ名>.json）をエディタで直す
 * - 「数」の項目は Initialize で作るので、変えたら Save してシーンを開き直す
 * - 「色・光・粒」の項目は遊びながら変えられる（静的な物の色は ImGui の「色を反映」で塗り直す）
 */
class StageFieldTuning : public ArenaTuningBase
{
public:
	StageFieldTuning();

	/**
	 * @brief 照明のプリセットを読んで、書いてある項目だけ今の値に上書きする。保存先（stage1.json）は変えない。
	 * @param relativePath application/Resources からの相対パス
	 * @return 読めたら true
	 */
	bool ApplyPreset(const std::string& relativePath);

	/**
	 * @brief 今の値でプリセットを上書き保存する。書き出すのは、プリセットに元からある項目だけ。
	 * @param relativePath application/Resources からの相対パス
	 * @return 書けたら true
	 */
	bool SavePreset(const std::string& relativePath) const;

	// 飾り全体のオン / オフ。戦闘の確認で消す用（消すと旧グリッドの見た目に戻る）
	bool enabled = true;

	// --- コードで作る粒の数（開き直しで反映）---
	// 星・光の欠片の数
	int starCount = 36;
	// 蛍の最大数と、魔法陣から立ち上る光の最大数
	int fireflyCount = 40;
	int riserCount = 14;
	// 星・蛍・割れ目と、草花の並びを決める乱数の種
	int skySeed = 12345;
	int flowerSeed = 12345;

	// --- 色 ---
	// モデルのときは、パレットの色にこの色が掛かる
	KCE::Vector3 groundColor = { 0.17f, 0.18f, 0.16f };
	KCE::Vector3 tileColorA = { 0.23f, 0.23f, 0.25f };
	KCE::Vector3 tileColorB = { 0.19f, 0.19f, 0.22f };
	KCE::Vector3 pillarColor = { 0.42f, 0.41f, 0.41f };
	KCE::Vector3 rockColor = { 0.3f, 0.3f, 0.32f };
	KCE::Vector3 woodColor = { 0.3f, 0.26f, 0.24f };
	KCE::Vector3 landmarkColor = { 1.0f, 1.0f, 1.0f };
	KCE::Vector3 foliageColor = { 0.3f, 0.26f, 0.24f };
	KCE::Vector3 islandColor = { 0.2f, 0.22f, 0.27f };
	// 魔法陣の線（HDR。足元の攻撃範囲の赤と離れた青緑）
	KCE::Vector3 runeColor = { 0.15f, 0.9f, 1.0f };
	KCE::Vector3 crackColor = { 0.1f, 0.15f, 0.16f };
	// 戦える範囲の縁の線
	KCE::Vector3 edgeColor = { 0.1f, 0.55f, 0.65f };
	KCE::Vector3 starColor = { 1.1f, 1.5f, 1.7f };
	KCE::Vector3 fireflyColor = { 0.5f, 1.4f, 1.6f };
	KCE::Vector3 riserColor = { 0.3f, 1.4f, 1.7f };
	// 炎と水晶（ライト無しでそのまま出る色）
	KCE::Vector3 flameColor = { 2.6f, 1.25f, 0.35f };
	KCE::Vector3 crystalColor = { 1.5f, 0.95f, 0.45f };

	// --- ライト・霧（照明のプリセットで切り替わる）---
	// 環境光。影の中の明るさと色を決める。シェーダーで 0.1 倍されるので、大きめの値を入れる
	KCE::Vector3 ambientColor = { 1.6f, 2.2f, 3.8f };
	// 主光（平行光源。影つき）。形と影を見せる
	KCE::Vector3 sunColor = { 1.0f, 0.74f, 0.46f };
	float sunIntensity = 2.1f;
	// 主光の来る方角（度。0 = 奥 +Z、90 = 右 +X、180 = 手前、270 = 左）と、高さ（度。低いほど影が長い）
	float sunAzimuthDeg = 245.0f;
	float sunElevationDeg = 25.0f;
	// 差し色（点光源）。魔法陣は青緑、燭台と水晶は暖色
	KCE::Vector3 runeLightColor = { 0.2f, 1.0f, 1.0f };
	float runeLightIntensity = 0.5f;
	float runeLightRadius = 15.0f;
	KCE::Vector3 torchLightColor = { 1.0f, 0.62f, 0.28f };
	float torchLightIntensity = 2.8f;
	float torchLightRadius = 10.0f;
	// 炎のゆらぎの幅（0 で揺れない）
	float torchFlicker = 0.25f;
	KCE::Vector3 crystalLightColor = { 1.0f, 0.72f, 0.4f };
	float crystalLightIntensity = 1.8f;
	float crystalLightRadius = 9.0f;
	// 霧（空の色も兼ねる）。density を上げると遠くが霞む
	bool fogEnabled = true;
	KCE::Vector3 fogColor = { 0.2f, 0.15f, 0.24f };
	float fogDensity = 0.005f;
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

	// --- 世界が動きだした後（クリア演出）---
	// 足元からの波が通った物から、この色と光に変わっていく
	KCE::Vector3 awakenFogColor = { 0.24f, 0.46f, 0.76f };
	float awakenFogDensity = 0.003f;
	KCE::Vector3 awakenAmbientColor = { 3.0f, 3.4f, 4.0f };
	KCE::Vector3 awakenSunColor = { 1.0f, 0.9f, 0.72f };
	float awakenSunIntensity = 2.9f;
	KCE::Vector3 awakenGroundColor = { 0.2f, 0.42f, 0.1f };
	KCE::Vector3 awakenTileColor = { 0.24f, 0.28f, 0.19f };
	KCE::Vector3 awakenPillarColor = { 0.5f, 0.48f, 0.42f };
	KCE::Vector3 awakenWoodColor = { 0.5f, 0.38f, 0.28f };
	KCE::Vector3 awakenFoliageColor = { 0.5f, 0.38f, 0.28f };
	KCE::Vector3 awakenIslandColor = { 0.34f, 0.46f, 0.26f };
	KCE::Vector3 awakenLandmarkColor = { 1.0f, 1.0f, 1.0f };
	KCE::Vector3 awakenMoteColor = { 1.2f, 2.3f, 1.5f };
	KCE::Vector3 blossomColor = { 0.95f, 0.62f, 0.75f };
	KCE::Vector3 flowerColor = { 0.85f, 0.85f, 0.85f };
	KCE::Vector3 petalColor = { 1.5f, 0.85f, 1.1f };
	// 枯れ木に花を咲かせるか（葉のある森では使わない）
	bool blossomEnabled = true;
	// 草花のかたまりと、舞う花びらの数（シーンを開き直すと反映）
	int flowerCount = 300;
	int petalCount = 70;
};

/**
 * @brief ステージ1のフィールド。置き物（床・柱・岩・門・木・燭台・水晶・浮島）の色と演出、魔法陣・光の粒・ライト・霧を受け持つ。
 *
 * - 置き物は Level の要素。GameObject のタグ "Stage:種類[:色ムラ[:立ち直る高さ]]" で扱いを決める
 * - Level の実物は描かずに置き場所の元にして、同じ姿の表示用を作る。色や位置を実行中に変えても、保存に混ざらない
 * - タグが種類に当てはまらない物は、Level の実物がそのまま出る
 * - 光の役割は 3 つ。主光（影つき）で形、環境光で影の中、点光源で差し色
 * - 置き物は戦える範囲の外側か床に置く。床の上面は、攻撃範囲の赤い塗り（y = 0.03）より下に収める。当たり判定は持たない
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

	/**
	 * @brief 光と霧の色を一時的に寄せる（ボスのフェーズ2）。次の Update から効く。
	 * @param lightTint 太陽光と環境光に掛ける色
	 * @param fogColor 寄せる先の霧の色
	 * @param weight 0 で通常、1 で寄せきる
	 */
	void SetMood(const KCE::Vector3& lightTint, const KCE::Vector3& fogColor, float weight)
	{
		moodLightTint_ = lightTint;
		moodFogColor_ = fogColor;
		moodWeight_ = weight;
	}

	/** @brief クリア演出で使う草花・木の花・花びらを、隠して作っておく。Initialize の後に1回呼ぶ。呼ばなければ何も増えない */
	void PrepareAwakening();
	/** @brief クリア演出で近い所から直せるように、切り分けた床と地面を隠して置いておく */
	void PrepareSplitFloor(size_t builtCount);
	/** @brief 切り分けた床を元の床の置き場所に合わせて、直り始めていれば入れ替える */
	void SyncSplitFloor();

	/**
	 * @brief 世界を直す準備をする。この時点では見た目は変わらない。SetRestoreProgress で進める。
	 * @param center 広がり始める場所（自機の足元）
	 */
	void StartAwakening(const KCE::Vector3& center);

	/**
	 * @brief 世界の直り具合。色・花・空・光・波の位置は、全部この値から決まる。戻る向きには動かない。
	 * @param progress 0 で直す前、1 で直りきった姿。StartAwakening の後に渡す
	 */
	void SetRestoreProgress(float progress);
	/** @brief 今の直り具合（0〜1） */
	float GetRestoreProgress() const { return restore_; }

	/** @brief 壊れ具合による光と霧の変え方を渡す。次の Update から効く。渡さなければ今までどおり */
	void SetGrade(const StageGrade& grade) { grade_ = grade; }

	/** @brief 空にかける霧の倍率。絵を描いた空は、霧で塗りつぶさないように下げる */
	void SetSkyFogScale(float scale) { skyFogScale_ = scale; }

	/**
	 * @brief 広場の外に立つ柱・木・門を集める（壊れた見た目を付ける相手）。
	 * @param out 足す先。中身の所有は GameObjectManager
	 */
	void CollectBackdrop(std::vector<KCE::GameObject*>& out) const;

	/** @brief 床の線（魔法陣・割れ目・縁）の明るさ。戦闘中は下げて、攻撃の範囲を見やすくする。なめらかに変わる */
	void SetLineBrightness(float brightness) { lineBrightnessTarget_ = brightness; }

	/**
	 * @brief カメラの位置を渡す。目の前を通る光の粒は、画面を塞ぐので消す。次の Update から効く。
	 */
	void SetViewPosition(const KCE::Vector3& position)
	{
		viewPosition_ = position;
		hasViewPosition_ = true;
	}

	/** @brief 魔法陣・割れ目・縁の線を描く。無効のときは何もしない。 */
	void DrawLines() const;

	/** @brief 飾りが有効か。無効なら呼び出し側は旧グリッドを描く。 */
	bool IsEnabled() const { return active_; }

	/** @brief ImGui（オン/オフ・調整値・Save/Load）。 */
	void DrawImGui();

private:
	/** @brief 色の塗り直し用の分類。 */
	enum class Paint
	{
		Tile, Pillar, Rock, Island, Star, Firefly, Riser, Rune, Ground, Wood, Flame, Crystal, Landmark, Flower, Blossom, Petal
	};

	/** @brief 点光源の種類。 */
	enum class LightKind
	{
		Rune, Torch, Crystal
	};

	/** @brief 飾りの 1 個（所有は GameObjectManager）。 */
	struct Piece
	{
		// 所有は GameObjectManager。シーンの間は生きている（Destroy せず使い回す）
		KCE::GameObject* object = nullptr;
		Paint paint = Paint::Tile;
		// 石畳の色ムラ、または葉の色へ寄せる強さ（0〜1）
		float shade = 0.0f;
		// ライト無しで光る物
		bool emissive = false;
		// Level から外れた表示用は偽にして隠し、次に足された物に使い回す
		bool used = true;
		// Level の置き物の表示用なら真
		bool prop = false;
		// 別の物に入れ替わって隠れている（欠けた柱、切り分けた床と、その元の床）
		bool swapped = false;
		// 欠けた柱が立ち直ったときの、縦の倍率
		float wholeHeight = 0.0f;
		// Level で表示にしてある（入れ替えで隠す前の状態）
		bool shown = true;
		// クリア演出で切り分けた床と地面だけ持つ、面の中ほどの位置。波が届く順を決める
		KCE::Vector3 anchor;
		bool anchored = false;
		// 同じ位置を、元の床の置き場所と大きさを掛ける前の値で持つ
		KCE::Vector3 anchorLocal;
	};

	/** @brief 点光源の 1 個。実体は LightManager が持つので、名前で触る。 */
	struct StageLight
	{
		std::string name;
		LightKind kind = LightKind::Rune;
		// 炎のゆらぎをずらす量
		float phase = 0.0f;
		// 置き物が消えた明かりは、偽にして消しておく
		bool used = true;
	};

	/** @brief Level の 1 つの物と、その表示用の対応。 */
	struct Prop
	{
		// pieces_ の添字。種類の分からない物は kNoPiece（Level の実物がそのまま出る）
		size_t piece = 0;
		// この印が今回の番号でなければ、Level から消えた物
		uint32_t stamp = 0;
		// 作ったときのタグ。エディタで書き換えたら作り直す
		std::string tag;
		// 燭台。明かりと炎のゆらぎを持つ
		bool torch = false;
	};

	/** @brief 親までを合わせた置き場所。 */
	struct Pose
	{
		KCE::Vector3 position{ 0.0f, 0.0f, 0.0f };
		KCE::Vector3 rotation{ 0.0f, 0.0f, 0.0f };
		KCE::Vector3 scale{ 1.0f, 1.0f, 1.0f };
	};

	/** @brief 立方体を 1 つ置く。 */
	KCE::GameObject* MakeBox(const std::string& name, const KCE::Vector3& position, const KCE::Vector3& halfScale, float yaw, Paint paint, bool emissive);
	/** @brief 立方体とモデルの共通部分。modelName が空なら立方体のまま。 */
	KCE::GameObject* MakePiece(const std::string& name, const std::string& modelName, const KCE::Vector3& position, const KCE::Vector3& scale, float yaw, Paint paint, bool emissive);
	/** @brief 種類ごとの素材の設定（光り方と影）を当てる。 */
	void ApplyMaterial(const Piece& piece) const;
	/** @brief ステージの Level を読み、使うモデルを先に読み込む。 */
	void LoadLevel(const std::string& tuningPath);
	/**
	 * @brief Level の置き物を、表示用と明かりに写す。物の増減が無ければ確保しない。
	 * @param playerPosition 浮島を重ねる基準
	 */
	void SyncLevel(const KCE::Vector3& playerPosition);
	/** @brief 1 つの物と、その子を写す。 */
	void SyncNode(KCE::GameObject& source, const Pose& parent, float lightPhase, const KCE::Vector3& playerPosition);
	/** @brief タグから表示用を作る（使っていない物があれば使い回す）。分からないタグなら kNoPiece */
	size_t AcquirePiece(const KCE::GameObject& source, const std::string& tag);
	/** @brief 表示用を隠して、使い回せるようにする */
	void ReleasePiece(size_t index);
	/** @brief Level の物 1 つ分の対応を作り直す */
	void Bind(Prop& prop, const KCE::GameObject& source);
	/** @brief 置き物に付く点光源を、今の場所へ動かす。 */
	void PlaceLight(LightKind kind, size_t slot, const KCE::Vector3& position, float phase);
	/** @brief 今の直り具合まで含めた色を塗る。 */
	void PaintPiece(const Piece& piece) const;
	/** @brief 点光源を 1 つ足す。 */
	void AddLight(const std::string& name, LightKind kind, const KCE::Vector3& position, float phase);
	void BuildSky();
	void BuildParticles();
	void BuildCracks();
	void ApplyFogAndLights(bool on);
	void ApplyVisibility();
	/** @brief 床の色と高さを、飾りのオン / オフに合わせる。 */
	void ApplyBaseFloor();
	void ApplyColors();
	KCE::Vector3 ColorOf(const Piece& piece) const;
	float Rand01();

	/** @brief 動きだした世界を1フレーム進める（色・草花・花びら） */
	void UpdateAwakening(float dt);
	/** @brief 波が足元から distance の所をどれだけ通ったか（0〜1） */
	float AwakenAmount(float distance) const;
	/** @brief 動きだした後の色。変わらない物は元の色 */
	KCE::Vector3 AwakenColorOf(const Piece& piece) const;

	/** @brief 魔法陣の円を線で描く。 */
	void DrawCircle(float radius, float y, const KCE::Vector3& color, int segments) const;

	static constexpr size_t kNoPiece = static_cast<size_t>(-1);
	static constexpr size_t kMaxPieces = 900;
	static constexpr size_t kMaxCracks = 40;
	static constexpr size_t kMaxTorches = 8;
	static constexpr size_t kMaxCrystals = 6;

	StageFieldTuning tuning_;
	// 実際に効いているか（tuning_.enabled を ApplyVisibility で反映した結果）
	bool active_ = false;
	// 床の線の明るさと、その目標
	float lineBrightness_ = 1.0f;
	float lineBrightnessTarget_ = 1.0f;
	KCE::GameObjectManager* manager_ = nullptr;
	KCE::LightManager* lightManager_ = nullptr;
	KCE::GameObject* baseFloor_ = nullptr;
	float arenaHalf_ = 0.0f;
	// 広場（円）の半径。アリーナの正方形の外接円
	float plazaRadius_ = 0.0f;

	// 置き物を読む Level の名前
	std::string levelName_;
	// Level の物（所有は Level）から表示用への対応。キーは見分けるだけで、指す先は読まない
	std::unordered_map<const KCE::GameObject*, Prop> props_;
	uint32_t syncStamp_ = 0;
	// 今回数えた燭台・水晶・浮島
	size_t torchCount_ = 0;
	size_t crystalCount_ = 0;
	size_t islandCount_ = 0;
	// エディタでのタグの書き換えを、少しずつ調べ直すための番号
	size_t recheckCursor_ = 0;
	size_t visitCount_ = 0;
	// 飾り。作るときだけ確保して、あとは使い回す
	std::vector<Piece> pieces_;
	// 星の範囲（pieces_ の添字）。プレイヤーの XZ に付いてくる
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

	// 点光源（Finalize で外す）
	std::vector<StageLight> lights_;
	// 光の役割を見比べるための一時的な消灯（保存しない）
	bool muteSun_ = false;
	bool muteAmbient_ = false;
	bool muteAccent_ = false;
	// 最後に選んだプリセット（-1 は未選択）
	int presetIndex_ = -1;
	// 触る前の共有の状態（Finalize と無効化で戻す）
	KCE::DirectionalLight prevDirectional_{};
	bool hasPrevDirectional_ = false;
	KCE::FogRenderer::Settings prevFog_{};
	bool hasPrevFog_ = false;
	// 床の元の色（無効のときに戻す）
	KCE::Vector4 prevFloorColor_ = { 0.0f, 0.0f, 0.0f, 1.0f };
	KCE::Vector3 prevFloorPosition_ = { 0.0f, 0.0f, 0.0f };
	bool lightsApplied_ = false;

	// ボスのフェーズ2の色味（SetMood）
	KCE::Vector3 moodLightTint_ = { 1.0f, 1.0f, 1.0f };
	KCE::Vector3 moodFogColor_ = { 0.0f, 0.0f, 0.0f };
	float moodWeight_ = 0.0f;

	// 直り具合（0〜1）
	float restore_ = 0.0f;
	// 直り始めてからの秒（島や花びらの動き用）。負なら、StartAwakening の前
	float awakenSec_ = -1.0f;
	// 光と霧の変わり具合（0〜1）
	float awakenLight_ = 0.0f;
	// 色を塗り終わったか（終わったら毎フレーム塗らない）
	bool awakenPainted_ = false;
	KCE::Vector3 awakenCenter_ = { 0.0f, 0.0f, 0.0f };
	// 後から咲く物・立ち直る物。piece は pieces_ の添字、scale は咲ききった大きさ
	struct Bloom
	{
		size_t piece = 0;
		KCE::Vector3 scale;
		float distance = 0.0f;
		// 入れ替わりに隠す物（欠けた柱）の添字。無ければ負
		int replaced = -1;
		// 咲く場所の元になる置き物（木・欠けた柱）の添字。無ければ負
		int base = -1;
	};
	std::vector<Bloom> blooms_;
	/** @brief クリア演出で入れ替える、床か地面 1 枚ぶん（添字は pieces_） */
	struct SplitFloor
	{
		size_t whole = 0;
		size_t begin = 0;
		size_t count = 0;
		// 切り分けた元のモデル。元の床が消されて別の物に使い回されたら、入れ替えない
		std::string model;
	};
	std::vector<SplitFloor> splitFloors_;
	// 舞う花びら（pieces_ の添字の範囲）
	size_t petalBegin_ = 0;
	size_t petalEnd_ = 0;

	// 壊れ具合による光と霧の変え方（SetGrade）と、水晶に塗ってある分の重み
	StageGrade grade_;
	float paintedGradeWeight_ = 0.0f;
	// 空にかける霧の倍率（SetSkyFogScale）
	float skyFogScale_ = 1.0f;

	// カメラの位置（SetViewPosition）。渡されなければ粒は消さない
	KCE::Vector3 viewPosition_ = { 0.0f, 0.0f, 0.0f };
	bool hasViewPosition_ = false;
};
