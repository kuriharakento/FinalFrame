#include "ui/UIWidgetDesc.h"
#include <cassert>
#include <cmath>

using namespace KCE;

namespace
{
std::unique_ptr<UIWidgetDesc> Make(UIWidgetKind kind, const char* name)
{
	auto widget = std::make_unique<UIWidgetDesc>();
	widget->kind = kind;
	widget->name = name;
	return widget;
}
} // namespace

int main()
{
	UIWidgetTree tree;
	assert(tree.GetRoot().name == "root");

	// 追加。名前が重なれば付け直される
	assert(tree.Add("root", Make(UIWidgetKind::Image, "panel")) != nullptr);
	UIWidgetDesc* second = tree.Add("root", Make(UIWidgetKind::Image, "panel"));
	assert(second && second->name == "panel_2");
	assert(tree.Add("無い", Make(UIWidgetKind::Group, "x")) == nullptr);
	UIWidgetDesc* button = tree.Add("panel", Make(UIWidgetKind::Button, "start"));
	assert(button && tree.FindParent("start") == tree.Find("panel"));
	assert(tree.FindParent("root") == nullptr);
	// 空の名前には、種類の名前が付く
	UIWidgetDesc* unnamed = tree.Add("root", Make(UIWidgetKind::Label, ""));
	assert(unnamed && unnamed->name == "label");

	// 親の付け替え。自分の子孫の下へは移せない・根は移せない
	assert(!tree.Reparent("panel", "start"));
	assert(!tree.Reparent("panel", "panel"));
	assert(!tree.Reparent("root", "panel"));
	assert(tree.Reparent("start", "panel_2"));
	assert(tree.FindParent("start") == tree.Find("panel_2"));
	assert(tree.Find("panel")->children.empty());

	// 兄弟の中の順
	assert(tree.GetRoot().children[0]->name == "panel");
	assert(tree.MoveInSiblings("panel", 1));
	assert(tree.GetRoot().children[0]->name == "panel_2");
	assert(!tree.MoveInSiblings("label", 1));
	assert(!tree.MoveInSiblings("panel_2", -1));

	// 改名
	assert(tree.Rename("panel", "bg"));
	assert(!tree.Rename("bg", "panel_2"));
	assert(!tree.Rename("bg", ""));
	assert(!tree.Rename("root", "x"));
	assert(tree.Find("bg") && !tree.Find("panel"));

	// 設定を変えて JSON 往復。変えた物が戻る
	UIWidgetDesc* start = tree.Find("start");
	start->text = "つづきから";
	start->fontSize = 40.0f;
	start->rect = UIRect::Anchored({ 0.5f, 0.0f }, { 0.5f, 0.0f }, { 0.0f, 100.0f }, { 400.0f, 64.0f });
	start->border = { 16.0f, 16.0f, 16.0f, 16.0f };
	start->enabled = false;
	start->align = UIWidgetAlign::Left;
	UIWidgetDesc* gauge = tree.Add("bg", Make(UIWidgetKind::Gauge, "hp"));
	gauge->ratio = 0.25f;
	gauge->padding = 6.0f;
	gauge->fillColor = { 1.0f, 0.0f, 0.0f, 1.0f };

	const nlohmann::ordered_json json = tree.ToJson();
	UIWidgetTree loaded;
	assert(loaded.FromJson(json));
	assert(loaded.ToJson() == json);
	const UIWidgetDesc* loadedStart = loaded.Find("start");
	assert(loadedStart && loadedStart->text == "つづきから" && std::fabs(loadedStart->fontSize - 40.0f) < 0.001f);
	assert(!loadedStart->enabled && loadedStart->align == UIWidgetAlign::Left && loadedStart->border.x == 16.0f);
	assert(std::fabs(loadedStart->rect.offsetMax.x - 200.0f) < 0.001f);
	const UIWidgetDesc* loadedGauge = loaded.Find("hp");
	assert(loadedGauge && std::fabs(loadedGauge->ratio - 0.25f) < 0.001f && loadedGauge->fillColor.x == 1.0f);

	// 種類に関係ない項目は書かない（Group に text が出ない）
	assert(!UIWidgetToJson(*tree.Find("bg")).contains("text"));
	assert(!UIWidgetToJson(*tree.Find("root")).contains("texture"));

	// 不正な JSON は、何も変えずに偽
	UIWidgetTree keep;
	keep.Add("root", Make(UIWidgetKind::Image, "keep"));
	assert(!keep.FromJson(nlohmann::json::object()));
	assert(!keep.FromJson(nlohmann::json::parse(R"({"root":{"kind":"unknown"}})")));
	assert(keep.Find("keep") != nullptr);

	// 名前が空・重複の JSON は、名前が付け直される。根の名前は root に直る
	{
		UIWidgetTree fixedTree;
		const auto text = R"({"root":{"kind":"group","name":"abc","children":[
			{"kind":"image","name":"a"},{"kind":"image","name":"a"},{"kind":"label"},{"kind":"bogus","name":"z"}]}})";
		assert(fixedTree.FromJson(nlohmann::json::parse(text)));
		assert(fixedTree.GetRoot().name == "root");
		assert(fixedTree.GetRoot().children.size() == 3);
		assert(fixedTree.Find("a") && fixedTree.Find("a_2") && fixedTree.Find("label"));
	}

	// 削除。子孫ごと消える。根は消せない
	assert(tree.Remove("bg"));
	assert(!tree.Find("bg") && !tree.Find("hp") && tree.Find("start"));
	assert(tree.Remove("panel_2"));
	assert(!tree.Find("start"));
	assert(!tree.Remove("root"));
	assert(!tree.Remove("bg"));
	return 0;
}
