#pragma once
#include <string>

#include "HudCanvas.h"

/**
 * @brief 場面の切り替えを、ゆがみの中を通り抜ける絵でつなぐ。
 *
 * - 出る側は Leave（か SetCover と Go）。覆いきった絵を描いたコマで切り替えるので、読み込みの間はその絵が残る
 * - 入る側は Initialize しただけで、同じ絵から開いていく
 * - 画面を覆うので、Draw は Draw2D のいちばん最後に呼ぶ
 */
class RiftPassage
{
public:
	/**
	 * @brief 絵の入れ物を作る。前の場面がこの絵で出てきていたら、開くところから始める。
	 * @param sceneManager 所有しない（シーンより長生き）
	 */
	void Initialize(KCE::SceneManager* sceneManager);

	/**
	 * @brief 覆ってから切り替える。二度目からは何もしない。
	 * @param sceneName 文字列リテラルを渡す（ポインタを持ち続ける）
	 */
	void Leave(const char* sceneName);

	/** @brief 覆う濃さを呼ぶ側で決める（0〜1）。吸い込みの動きに合わせるとき用 */
	void SetCover(float cover);

	/** @brief 覆いきった絵にして、すぐ切り替える */
	void Go(const char* sceneName);

	/** @brief 覆ったまま、中の流れだけ進める。読み込みの合間に絵を出す時に使う */
	void Drift(float dt);

	/** @brief 覆いきって切り替えを待っているか */
	bool IsGone() const { return state_ == State::Gone; }

	/** @brief 1フレーム進める。dt は実時間 */
	void Update(float dt);

	void Draw();

	/** @brief 出ていく途中か。true の間、呼ぶ側は操作と進行を止める */
	bool IsLeaving() const { return state_ == State::Leaving || state_ == State::Gone; }
	/** @brief 前の場面の絵から開いている途中か */
	bool IsArriving() const { return state_ == State::Arriving; }

private:
	enum class State
	{
		Idle,
		Leaving,
		Gone,
		Arriving,
	};

	void Submit(float cover, float burst);
	/** @brief 裂け目の向こうに見える遺跡。大きさは裂け目の半分の幅と高さ */
	void DrawBeyond(const KCE::Vector2& center, float halfW, float halfH, float alpha);

	// 次の場面が開くところから始めるための受け渡し
	static bool carried_;
	static float carriedFlow_;

	HudCanvas canvas_;
	// 所有しない（シーンより長生き）
	KCE::SceneManager* sceneManager_ = nullptr;
	const char* next_ = nullptr;
	State state_ = State::Idle;
	float age_ = 0.0f;
	// 中を進んだ量
	float flow_ = 0.0f;
	// SetCover で決めた濃さ
	float cover_ = 0.0f;
};
