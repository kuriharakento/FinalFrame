#include "ui/UICanvas.h"
#include <cassert>
#include <memory>

using namespace KCE;

namespace
{
// GPU を使わずに、入力の振り分けだけを確かめるための部品
class TestButton : public UIElement
{
public:
	bool IsInteractive() const override { return true; }
	void Activate() override { ++activateCount; }
	int activateCount = 0;
};

// 縦に 3 つ並べる。1 つの大きさは 200x50、間は 20
struct Fixture
{
	UICanvas canvas;
	TestButton* buttons[3] = {};

	Fixture()
	{
		for (int i = 0; i < 3; ++i)
		{
			auto button = std::make_unique<TestButton>();
			button->SetRect(UIRect::Anchored({ 0.0f, 0.0f }, { 0.0f, 0.0f }, { 100.0f, 100.0f + i * 70.0f }, { 200.0f, 50.0f }));
			buttons[i] = canvas.GetRoot().AddChild(std::move(button));
		}
	}

	static UIInput Pointer(float x, float y)
	{
		UIInput input;
		input.pointerVisible = true;
		input.pointer = { x, y };
		return input;
	}
};

constexpr float kDeltaTime = 1.0f / 60.0f;
// ボタン i の中の点
Vector2 InsideOf(int i) { return { 150.0f, 120.0f + i * 70.0f }; }
Vector2 Outside() { return { 1000.0f, 900.0f }; }
} // namespace

int main()
{
	// マウスが乗ると、ホバーしてフォーカスが移る
	{
		Fixture f;
		f.canvas.Update(Fixture::Pointer(InsideOf(1).x, InsideOf(1).y), kDeltaTime);
		assert(f.canvas.GetHovered() == f.buttons[1]);
		assert(f.canvas.GetFocused() == f.buttons[1]);
		assert(f.buttons[1]->IsFocused() && !f.buttons[0]->IsFocused());
	}

	// 乗った部品の上で押して離すと、決定される
	{
		Fixture f;
		UIInput input = Fixture::Pointer(InsideOf(0).x, InsideOf(0).y);
		input.pointerPressed = true;
		f.canvas.Update(input, kDeltaTime);
		assert(f.buttons[0]->IsPressed() && f.buttons[0]->activateCount == 0);
		input.pointerPressed = false;
		input.pointerReleased = true;
		f.canvas.Update(input, kDeltaTime);
		assert(f.buttons[0]->activateCount == 1 && !f.buttons[0]->IsPressed());
	}

	// 押したまま、別の所で離しても、決定されない
	{
		Fixture f;
		UIInput input = Fixture::Pointer(InsideOf(0).x, InsideOf(0).y);
		input.pointerPressed = true;
		f.canvas.Update(input, kDeltaTime);
		input = Fixture::Pointer(Outside().x, Outside().y);
		input.pointerReleased = true;
		f.canvas.Update(input, kDeltaTime);
		assert(f.buttons[0]->activateCount == 0);
	}

	// 押したまま、別の部品の上で離しても、押した部品は決定されない（別の部品も決定されない）
	{
		Fixture f;
		UIInput input = Fixture::Pointer(InsideOf(0).x, InsideOf(0).y);
		input.pointerPressed = true;
		f.canvas.Update(input, kDeltaTime);
		input = Fixture::Pointer(InsideOf(1).x, InsideOf(1).y);
		input.pointerReleased = true;
		f.canvas.Update(input, kDeltaTime);
		assert(f.buttons[0]->activateCount == 0 && f.buttons[1]->activateCount == 0);
	}

	// 押している最中に、マウスが外へ出たら、押下の見た目は外れる
	{
		Fixture f;
		UIInput input = Fixture::Pointer(InsideOf(0).x, InsideOf(0).y);
		input.pointerPressed = true;
		f.canvas.Update(input, kDeltaTime);
		assert(f.buttons[0]->IsPressed());
		f.canvas.Update(Fixture::Pointer(Outside().x, Outside().y), kDeltaTime);
		assert(!f.buttons[0]->IsPressed());
	}

	// 方向キー。最初の押下で最初の部品、次から隣へ。端で止まる
	{
		Fixture f;
		UIInput input;
		input.navigation = UINavigation::Down;
		f.canvas.Update(input, kDeltaTime);
		assert(f.canvas.GetFocused() == f.buttons[0]);
		f.canvas.Update(input, kDeltaTime);
		assert(f.canvas.GetFocused() == f.buttons[1]);
		f.canvas.Update(input, kDeltaTime);
		f.canvas.Update(input, kDeltaTime);
		assert(f.canvas.GetFocused() == f.buttons[2]);
		input.navigation = UINavigation::Up;
		f.canvas.Update(input, kDeltaTime);
		assert(f.canvas.GetFocused() == f.buttons[1]);
	}

	// 決定ボタン。フォーカスが無いときは選ぶだけ。あるときは、その部品を決定する
	{
		Fixture f;
		UIInput input;
		input.submit = true;
		f.canvas.Update(input, kDeltaTime);
		assert(f.canvas.GetFocused() == f.buttons[0] && f.buttons[0]->activateCount == 0);
		f.canvas.Update(input, kDeltaTime);
		assert(f.buttons[0]->activateCount == 1);
	}

	// マウスが動かなければ、乗ったままの部品にフォーカスを奪われない（方向キーで選んでいるとき）
	{
		Fixture f;
		UIInput input = Fixture::Pointer(InsideOf(0).x, InsideOf(0).y);
		f.canvas.Update(input, kDeltaTime);
		assert(f.canvas.GetFocused() == f.buttons[0]);
		input.navigation = UINavigation::Down;
		f.canvas.Update(input, kDeltaTime);
		assert(f.canvas.GetFocused() == f.buttons[1]);
		input.navigation = UINavigation::None;
		f.canvas.Update(input, kDeltaTime);
		assert(f.canvas.GetFocused() == f.buttons[1]);
	}

	// 無効な部品は、マウスも方向キーも受けず、決定もされない
	{
		Fixture f;
		f.buttons[1]->SetEnabled(false);
		UIInput input = Fixture::Pointer(InsideOf(1).x, InsideOf(1).y);
		input.pointerPressed = true;
		f.canvas.Update(input, kDeltaTime);
		assert(f.canvas.GetHovered() == nullptr && f.buttons[1]->activateCount == 0);
		UIInput nav;
		nav.navigation = UINavigation::Down;
		f.canvas.SetFocus(f.buttons[0]);
		f.canvas.Update(nav, kDeltaTime);
		assert(f.canvas.GetFocused() == f.buttons[2]);
	}

	// 非表示は、子まで操作を受けない。見えるようになったら、また受ける
	{
		Fixture f;
		auto group = std::make_unique<UIElement>();
		auto inner = std::make_unique<TestButton>();
		inner->SetRect(UIRect::Anchored({ 0.0f, 0.0f }, { 0.0f, 0.0f }, { 600.0f, 100.0f }, { 100.0f, 50.0f }));
		TestButton* innerButton = group->AddChild(std::move(inner));
		UIElement* groupRaw = f.canvas.GetRoot().AddChild(std::move(group));
		groupRaw->SetVisible(false);
		UIInput input = Fixture::Pointer(620.0f, 120.0f);
		f.canvas.Update(input, kDeltaTime);
		assert(f.canvas.GetHovered() == nullptr);
		groupRaw->SetVisible(true);
		input.pointer = { 625.0f, 120.0f };
		f.canvas.Update(input, kDeltaTime);
		assert(f.canvas.GetHovered() == innerButton);
	}

	// 重なっているときは、あとの（上の）部品が先に受ける
	{
		UICanvas canvas;
		auto back = std::make_unique<TestButton>();
		back->SetRect(UIRect::Anchored({ 0.0f, 0.0f }, { 0.0f, 0.0f }, { 0.0f, 0.0f }, { 300.0f, 300.0f }));
		auto front = std::make_unique<TestButton>();
		front->SetRect(UIRect::Anchored({ 0.0f, 0.0f }, { 0.0f, 0.0f }, { 100.0f, 100.0f }, { 100.0f, 100.0f }));
		canvas.GetRoot().AddChild(std::move(back));
		TestButton* frontRaw = canvas.GetRoot().AddChild(std::move(front));
		canvas.Update(Fixture::Pointer(150.0f, 150.0f), kDeltaTime);
		assert(canvas.GetHovered() == frontRaw);
	}

	// 親の長方形が動くと、子の判定も動く（親子のレイアウトが入力にも効く）
	{
		UICanvas canvas;
		auto panel = std::make_unique<UIElement>();
		panel->SetRect(UIRect::Anchored({ 0.0f, 0.0f }, { 0.0f, 0.0f }, { 500.0f, 500.0f }, { 300.0f, 300.0f }));
		auto child = std::make_unique<TestButton>();
		child->SetRect(UIRect::Anchored({ 1.0f, 1.0f }, { 1.0f, 1.0f }, { -10.0f, -10.0f }, { 50.0f, 50.0f }));
		UIElement* panelRaw = canvas.GetRoot().AddChild(std::move(panel));
		TestButton* childRaw = panelRaw->AddChild(std::move(child));
		// 右下の角（800,800）から 10 内側 → 740..790
		canvas.Update(Fixture::Pointer(760.0f, 760.0f), kDeltaTime);
		assert(canvas.GetHovered() == childRaw);
		panelRaw->SetRect(UIRect::Anchored({ 0.0f, 0.0f }, { 0.0f, 0.0f }, { 500.0f, 500.0f }, { 600.0f, 600.0f }));
		canvas.Update(Fixture::Pointer(761.0f, 761.0f), kDeltaTime);
		assert(canvas.GetHovered() == nullptr);
		canvas.Update(Fixture::Pointer(1060.0f, 1060.0f), kDeltaTime);
		assert(canvas.GetHovered() == childRaw);
	}

	// 部品が木から消えても、ポインタが残って壊れない（親ごと壊す前に、フォーカスを外しておく使い方ではなく、次の Update で外れる）
	{
		Fixture f;
		f.canvas.SetFocus(f.buttons[1]);
		f.buttons[1]->SetVisible(false);
		f.canvas.Update(UIInput{}, kDeltaTime);
		assert(f.canvas.GetFocused() == nullptr);
	}
	return 0;
}
