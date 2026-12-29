#include "GameFonts.h"

#include <string>

#include "base/PathManager.h"
#include "combat/PlayerSkills.h"

namespace
{
// 描いておく大きさ（px）。表示の 1〜2倍の絵を縮めて出すと、ぼやけもざらつきも出ない
const std::vector<uint32_t> kBodySizes = { 32, 64 };
const std::vector<uint32_t> kHeadingSizes = { 64, 128 };
const std::vector<uint32_t> kNumberSizes = { 32, 64, 128 };
// 同じ指定で見た目の大きさがそろうようにする倍率
constexpr float kBodyScale = 1.0f;
constexpr float kHeadingScale = 1.06f;
constexpr float kNumberScale = 1.14f;
// 行の上端からベースラインまで。UI は文字の高さを大きさの 1.2 倍として真ん中に置くので、漢字と数字の中心がそこに来る値
constexpr float kBodyAscent = 0.98f;
constexpr float kHeadingAscent = 1.0f;
constexpr float kNumberAscent = 0.99f;
constexpr float kLineHeight = 1.6f;

// 先に描いておく文字。漏れた文字も出るが、初めて出た時に描き足すので少し重い
// 英数字・かな・記号は本文の書体ならエンジンが描くので、本文は漢字だけでよい
constexpr const char* kBodyText =
	"一三上下世中二五今体作使供価倍倒停元光再出刀切初功効動勢反取受合君喰四回図場増壊声変夕夜奥好始字定届崩床度弱強"
	"後御感成戦戻所抜押拘振接撃操攻数敵文斬明時暮暴曲替最月期本材束果核森横次歌止歩決法波点無率生由画界的直盾着砕破付"
	"示移空突第素続編練縛群習脳自蝕表視訓設評試赤走起跡転込近返送途速連進違遠選遺避量金長開間闘防集難電面音題飛高魔";
constexpr const char* kHeadingText =
	// 戦闘
	"コマ喰い暴走撃破体勢が崩れた起き上がる縛れ核を斬れ核 破壊反撃今！連撃"
	"第一波第二波第三波第四波第五波盾はパリィかスキルで砕ける赤はパリィできない。よけろ敵が遠い"
	// 練習
	"光る輪まで走れ斬れ離れた敵へ突っ込め赤く光ったら回避当たる寸前に回避今だ、斬り返せ金に光ったらパリィ赤は回避、金はパリィ"
	"お供を呼んで縛れ口の中の核を斬れ必殺技で決めろゆがみへ飛び込め出口"
	"いい足だよし速いかわした見事その調子見切った核を砕いた準備はできた弾いた完璧"
	// ボス登場の小見出しとポーズ
	"警告第二形態修復完了ポーズ"
	"赤はパリィできない。回避しろ赤く光ってから、横へ回避もっと早くパリィもっと引きつけて回避回避したら、すぐ斬れ"
	"金は回避せずパリィ金に光ってから押せ消える前にお供を呼べ縛りが解ける前に斬り切れ"
	// メニューと設定
	"でんのうしょっかいはじめから戦闘から自由訓練フィールド：遺跡森設定クレジット"
	"つづけるやり直す最初からチュートリアルを飛ばすタイトルへ"
	"難しさBGM の音量効果音の音量カメラの感度視点の上下反転パッドの振動もどる"
	// 結果
	"世界の続きを、取り戻した。接続が途切れた開始直後ボスもう一度";
constexpr const char* kNumberText =
	" !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[]^_abcdefghijklmnopqrstuvwxyz倍";
} // namespace

std::vector<KCE::GlyphFontDesc> GameFonts::Create()
{
	using KCE::GlyphRole;
	const auto resolve = [](const char* path) { return KCE::PathManager::ResolveApplicationResource(path); };
	// 必殺技の名前は、定数を直すだけで済むようにここで足す
	const std::string body = std::string(kBodyText) + kUltimateName;
	const std::string heading = std::string(kHeadingText) + kUltimateName;
	return {
		{ GlyphRole::Body, resolve("fonts/ZenKakuGothicNew/ZenKakuGothicNew-Bold.ttf"), kBodySizes, kBodyScale, kBodyAscent, kLineHeight, body },
		{ GlyphRole::Heading, resolve("fonts/KaiseiTokumin/KaiseiTokumin-ExtraBold.ttf"), kHeadingSizes, kHeadingScale, kHeadingAscent, kLineHeight, heading },
		{ GlyphRole::Number, resolve("fonts/SairaCondensed/SairaCondensed-ExtraBold.ttf"), kNumberSizes, kNumberScale, kNumberAscent, kLineHeight, kNumberText },
	};
}
