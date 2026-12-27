#pragma once
#include <array>
#include <memory>

#include "math/Vector3.h"
#include "ui/HudCanvas.h"

namespace KCE
{
class Camera;
class Object3d;
class Object3dCommon;
} // namespace KCE

/**
 * @brief 次の敵が出る場所の予告と、その間に流す台詞。
 *
 * - 操作は止めない。出る場所を先に決めて小さな裂け目を開き、敵はそこに出す
 * - 画面の外の分は、端の矢じりで方向を知らせる
 * - 面は半透明の描画（DrawSurfaces）、線は DrawLines、台詞と矢じりは Draw2D
 */
class WaveTelegraph
{
public:
	// 一度に予告できる数。いちばん多い波より大きくする
	static constexpr size_t kMaxMarks = 12;

	WaveTelegraph();
	~WaveTelegraph();

	/**
	 * @brief 面と文字を用意する。
	 * @param common 所有しない。シーンより長生き
	 * @param sceneManager 所有しない。シーンより長生き
	 */
	void Initialize(KCE::Object3dCommon* common, KCE::SceneManager* sceneManager);

	/** @brief 予告を始める前に、前の分を捨てる */
	void BeginPlan();
	/** @brief 出る場所を1つ足す。足した順に TakePosition で返す */
	void Add(const KCE::Vector3& position);
	bool IsPlanned() const { return planned_; }

	/**
	 * @brief 予告した場所を1つ取り出す。裂け目は閉じ始める。
	 * @return 残っていれば true
	 */
	bool TakePosition(KCE::Vector3& outPosition);

	/** @brief 台詞を下の方に少しのあいだ出す。文字列リテラルを渡す */
	void Say(const char* line);

	/** @brief 台詞と予告を全部消す */
	void Clear();

	/**
	 * @brief 進める。
	 * @param dt 経過秒（ポーズ中は呼ばない）
	 * @param camera 所有しない。呼び出しの間だけ使う
	 */
	void Update(float dt, const KCE::Camera* camera);

	void DrawSurfaces() const;
	void DrawLines() const;
	void Draw2D();

private:
	enum Layer
	{
		LayerRing,
		LayerGlow,
		LayerFill,
		LayerCrack,
		LayerEdgeCool,
		LayerEdgeWarm,
		LayerEdge,
		LayerCount,
	};
	struct Mark
	{
		KCE::Vector3 position;
		// 開き始めてからの秒
		float age = 0.0f;
		// 閉じ始めてからの秒。負ならまだ開いている
		float closing = -1.0f;
		bool used = false;
		std::array<std::unique_ptr<KCE::Object3d>, LayerCount> layers;
	};
	struct Arrow
	{
		KCE::Vector2 position;
		KCE::Vector2 direction;
	};

	std::array<Mark, kMaxMarks> marks_;
	std::array<Arrow, kMaxMarks> arrows_{};
	size_t arrowCount_ = 0;
	size_t count_ = 0;
	size_t taken_ = 0;
	bool planned_ = false;
	const char* line_ = nullptr;
	float lineAge_ = 0.0f;
	float time_ = 0.0f;
	HudCanvas canvas_;
};
