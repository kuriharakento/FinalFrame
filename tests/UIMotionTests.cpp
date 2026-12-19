#include "ui/UIMotion.h"
#include "ui/UIWidgetDesc.h"
#include <cassert>
#include <cmath>
#include <memory>

using namespace KCE;

namespace
{
constexpr float kEpsilon = 0.001f;
bool Near(float a, float b) { return std::fabs(a - b) < kEpsilon; }
} // namespace

int main()
{
	// カーブ: どの種類も、端は 0 と 1。名前の文字列も、全部の種類で往復できる
	{
		for (int i = 0; i < kUIMotionEaseCount; ++i)
		{
			const UIMotionEase ease = static_cast<UIMotionEase>(i);
			assert(Near(ApplyUIMotionEase(ease, 0.0f), 0.0f));
			assert(Near(ApplyUIMotionEase(ease, 1.0f), 1.0f));
			UIMotionEase parsed = UIMotionEase::Linear;
			assert(UIMotionEaseFromKey(UIMotionEaseKey(ease), parsed) && parsed == ease);
		}
		assert(Near(ApplyUIMotionEase(UIMotionEase::Linear, 0.25f), 0.25f));
		// Out は中間で一定より先、In は手前。InOut は真ん中で 0.5
		assert(ApplyUIMotionEase(UIMotionEase::CubicOut, 0.5f) > 0.5f);
		assert(ApplyUIMotionEase(UIMotionEase::CubicIn, 0.5f) < 0.5f);
		assert(Near(ApplyUIMotionEase(UIMotionEase::CubicInOut, 0.5f), 0.5f));
		assert(Near(ApplyUIMotionEase(UIMotionEase::QuadIn, 0.5f), 0.25f));
		assert(Near(ApplyUIMotionEase(UIMotionEase::SineInOut, 0.5f), 0.5f));
		// Back は行き過ぎる。Bounce は弾んでも 1 を超えない
		assert(ApplyUIMotionEase(UIMotionEase::BackOut, 0.7f) > 1.0f);
		assert(ApplyUIMotionEase(UIMotionEase::BounceOut, 0.9f) <= 1.0f);
		// 範囲外は端に収める
		assert(Near(ApplyUIMotionEase(UIMotionEase::Linear, 2.0f), 1.0f));
	}

	// ベジェ: 制御点を直線上に置けば一定の速さ。CSS の ease (0.25, 0.1, 0.25, 1) は中間で先に進む
	{
		const Vector4 straight{ 1.0f / 3.0f, 1.0f / 3.0f, 2.0f / 3.0f, 2.0f / 3.0f };
		assert(Near(ApplyUIMotionEase(UIMotionEase::CubicBezier, 0.3f, straight), 0.3f));
		assert(Near(ApplyUIMotionEase(UIMotionEase::CubicBezier, 0.8f, straight), 0.8f));
		const Vector4 cssEase{ 0.25f, 0.1f, 0.25f, 1.0f };
		assert(ApplyUIMotionEase(UIMotionEase::CubicBezier, 0.5f, cssEase) > 0.7f);
		// y を 1 より上に置くと、行き過ぎる
		const Vector4 overshoot{ 0.3f, 1.8f, 0.7f, 1.0f };
		assert(ApplyUIMotionEase(UIMotionEase::CubicBezier, 0.4f, overshoot) > 1.0f);
	}

	// フェード: 待ちの間は開始の透明度、終わったら終了の透明度のまま
	{
		UIMotionDesc motion;
		motion.kind = UIMotionKind::Fade;
		motion.duration = 1.0f;
		motion.delay = 0.5f;
		motion.ease = UIMotionEase::Linear;
		motion.fromAlpha = 0.0f;
		motion.toAlpha = 1.0f;
		assert(Near(GetUIMotionTotalTime(motion), 1.5f));

		UIAnimation animation;
		ApplyUIMotion(motion, 0.2f, animation);
		assert(Near(animation.tint.w, 0.0f));
		ApplyUIMotion(motion, 1.0f, animation);
		assert(Near(animation.tint.w, 0.5f));
		ApplyUIMotion(motion, 5.0f, animation);
		assert(Near(animation.tint.w, 1.0f));
		// 色は触らない
		assert(Near(animation.tint.x, 1.0f));
	}

	// スライド: 開始から終了へ動く。担当外の項目は変えない
	{
		UIMotionDesc motion;
		motion.kind = UIMotionKind::Slide;
		motion.duration = 2.0f;
		motion.ease = UIMotionEase::Linear;
		motion.fromOffset = { -100.0f, 0.0f };
		motion.toOffset = { 0.0f, 50.0f };
		UIAnimation animation;
		animation.scale = { 3.0f, 3.0f };
		ApplyUIMotion(motion, 1.0f, animation);
		assert(Near(animation.offset.x, -50.0f) && Near(animation.offset.y, 25.0f));
		assert(Near(animation.scale.x, 3.0f));
	}

	// ポップ: 途中で大きくなり、終わりで元に戻る
	{
		UIMotionDesc motion;
		motion.kind = UIMotionKind::Pop;
		motion.duration = 1.0f;
		motion.ease = UIMotionEase::Linear;
		motion.popScale = 0.5f;
		UIAnimation animation;
		ApplyUIMotion(motion, 0.5f, animation);
		assert(Near(animation.scale.x, 1.5f) && Near(animation.scale.y, 1.5f));
		ApplyUIMotion(motion, 1.0f, animation);
		assert(Near(animation.scale.x, 1.0f));
	}

	// 揺れ: 終わりでぴたりと止まる
	{
		UIMotionDesc motion;
		motion.kind = UIMotionKind::Shake;
		motion.duration = 1.0f;
		UIAnimation animation;
		ApplyUIMotion(motion, 0.1f, animation);
		assert(animation.offset.x != 0.0f);
		ApplyUIMotion(motion, 1.0f, animation);
		assert(animation.offset.x == 0.0f);
	}

	// 再生: 時間とともに進み、終わったら通知が来る。通知の中で次の動きをつなげられる
	{
		UIElement root;
		UIElement* target = root.AddChild(std::make_unique<UIElement>());
		UIMotionPlayer player;

		UIMotionDesc fade;
		fade.kind = UIMotionKind::Fade;
		fade.duration = 1.0f;
		fade.ease = UIMotionEase::Linear;
		UIMotionDesc slide;
		slide.kind = UIMotionKind::Slide;
		slide.duration = 1.0f;
		slide.ease = UIMotionEase::Linear;
		slide.fromOffset = { 0.0f, 0.0f };
		slide.toOffset = { 100.0f, 0.0f };

		int finishedCount = 0;
		player.Play(*target, fade, [&]()
		{
			++finishedCount;
			player.Play(*target, slide);
		});
		assert(player.IsPlaying(*target));

		player.Update(root, 0.5f);
		assert(Near(target->GetAnimation().tint.w, 0.5f));
		assert(finishedCount == 0);

		player.Update(root, 0.6f);
		assert(finishedCount == 1);
		assert(Near(target->GetAnimation().tint.w, 1.0f));
		// 通知の中で再生したスライドが、続けて動く
		assert(player.IsPlaying(*target));
		player.Update(root, 0.5f);
		assert(Near(target->GetAnimation().offset.x, 50.0f));
		player.Update(root, 1.0f);
		assert(Near(target->GetAnimation().offset.x, 100.0f));
		assert(!player.IsAnyPlaying());
	}

	// 再生中に、同じ部品へ別の動きを再生すると置き換わる（前の通知は呼ばれない）
	{
		UIElement root;
		UIElement* target = root.AddChild(std::make_unique<UIElement>());
		UIMotionPlayer player;
		UIMotionDesc fade;
		fade.kind = UIMotionKind::Fade;
		int calls = 0;
		player.Play(*target, fade, [&]() { ++calls; });
		player.Play(*target, fade);
		player.Update(root, 10.0f);
		assert(calls == 0);
	}

	// 木から消えた部品の動きは、止めて外す
	{
		UIElement root;
		UIElement* target = root.AddChild(std::make_unique<UIElement>());
		UIMotionPlayer player;
		UIMotionDesc fade;
		fade.kind = UIMotionKind::Fade;
		fade.duration = 10.0f;
		player.Play(*target, fade);
		UIElement stray;
		// 別の木の根で更新すると、target はその木に無いので外れる
		player.Update(stray, 0.1f);
		assert(!player.IsAnyPlaying());
	}

	// 設計図の保存・読み込み。種類ごとに必要な項目だけ出て、読み直すと同じになる
	{
		UIWidgetTree tree;
		UIWidgetDesc* widget = tree.Add("root", std::make_unique<UIWidgetDesc>());
		assert(widget);
		UIMotionDesc slide;
		slide.name = "show";
		slide.kind = UIMotionKind::Slide;
		slide.duration = 0.4f;
		slide.delay = 0.1f;
		slide.ease = UIMotionEase::CubicBezier;
		slide.bezier = { 0.1f, 0.2f, 0.3f, 1.4f };
		slide.fromOffset = { -300.0f, 20.0f };
		slide.toOffset = { 0.0f, 0.0f };
		UIMotionDesc pop;
		pop.name = "press";
		pop.kind = UIMotionKind::Pop;
		pop.popScale = 0.35f;
		widget->motions = { slide, pop };

		const nlohmann::ordered_json json = tree.ToJson();
		UIWidgetTree loaded;
		assert(loaded.FromJson(json));
		const UIWidgetDesc* back = loaded.GetRoot().children.empty() ? nullptr : loaded.GetRoot().children[0].get();
		assert(back && back->motions.size() == 2);
		assert(back->motions[0].name == "show" && back->motions[0].kind == UIMotionKind::Slide);
		assert(Near(back->motions[0].delay, 0.1f) && back->motions[0].ease == UIMotionEase::CubicBezier);
		assert(Near(back->motions[0].bezier.x, 0.1f) && Near(back->motions[0].bezier.w, 1.4f));
		// ベジェを使わない動きには、制御点を保存しない
		assert(!UIMotionToJson(pop).contains("bezier"));
		assert(Near(back->motions[0].fromOffset.x, -300.0f) && Near(back->motions[0].fromOffset.y, 20.0f));
		assert(back->motions[1].kind == UIMotionKind::Pop && Near(back->motions[1].popScale, 0.35f));

		// 不正な動き（種類が無い・不明）は読み飛ばす。動きの無い部品は、motions を保存しない
		nlohmann::ordered_json broken = json;
		broken["root"]["children"][0]["motions"].push_back({ { "name", "x" }, { "kind", "unknown" } });
		UIWidgetTree loadedBroken;
		assert(loadedBroken.FromJson(broken));
		assert(loadedBroken.GetRoot().children[0]->motions.size() == 2);
		assert(!json["root"].contains("motions"));
	}
	return 0;
}
