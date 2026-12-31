// i18n.h —— 界面多语言
//
// 照 Python 版 winsnip/i18n.py（593 行）的运行时部分。词典本体在
// i18n_data.h（由脚本从 i18n.py 自动生成，268 条）。
//
// ## 设计
//
// 键是**简体中文原文**，查不到就原样返回 —— 这样未翻译的字符串退化成中文，
// 而不是显示占位符。和 Python 版同一个策略。
//
// 支持：跟随系统 / 简体中文 / 繁體中文 / English / 日本語
//
// ## 语言代码归一化
//
// Windows 的 GetUserDefaultLocaleName 返回 "zh-CN"、"zh-Hant-TW"、"en-US" 之类，
// 这里归一到 i18n.py 里那套：system / zh-Hans / zh-Hant / en / ja。
#pragma once

#include <windows.h>

#include <string>

#include "i18n_data.h"

namespace app
{

namespace i18n
{

// 语言列表（顺序就是下拉框顺序，照 Python 版 LANGUAGES）
struct LanguageEntry
{
    wchar_t const* code;
    wchar_t const* label;
};

inline LanguageEntry const* languages(size_t& count)
{
    static LanguageEntry const kLangs[] = {
        { L"system", L"跟随系统" },
        { L"zh-Hans", L"简体中文" },
        { L"zh-Hant", L"繁體中文" },
        { L"en", L"English" },
        { L"ja", L"日本語" },
    };
    count = sizeof(kLangs) / sizeof(kLangs[0]);
    return kLangs;
}

// 把任意语言代码归一到受支持的那几个。
// 返回 "zh-Hant" / "en" / "ja" / "zh-Hans"（不返回 "system"）。
inline std::wstring normalise(std::wstring const& code)
{
    if (code.empty())
    {
        return L"zh-Hans";
    }
    std::wstring lower;
    lower.reserve(code.size());
    for (wchar_t ch : code)
    {
        lower += static_cast<wchar_t>(towlower(ch));
    }

    // 繁中：zh-tw / zh-hk / zh-mo / zh-hant
    if (lower.rfind(L"zh", 0) == 0)
    {
        if (lower.find(L"hant") != std::wstring::npos
            || lower.find(L"-tw") != std::wstring::npos
            || lower.find(L"-hk") != std::wstring::npos
            || lower.find(L"-mo") != std::wstring::npos)
        {
            return L"zh-Hant";
        }
        return L"zh-Hans";
    }
    if (lower.rfind(L"ja", 0) == 0)
    {
        return L"ja";
    }
    if (lower.rfind(L"en", 0) == 0)
    {
        return L"en";
    }
    return L"zh-Hans";
}

// 系统语言
inline std::wstring system_language()
{
    wchar_t buf[LOCALE_NAME_MAX_LENGTH]{};
    if (::GetUserDefaultLocaleName(buf, LOCALE_NAME_MAX_LENGTH) > 0)
    {
        return normalise(buf);
    }
    return L"zh-Hans";
}

// 解析设置里的 language 字段：system 走系统，其它走归一化
inline std::wstring resolve(std::wstring const& requested)
{
    if (requested.empty() || requested == L"system")
    {
        return system_language();
    }
    return normalise(requested);
}

// 当前生效的语言（启动时从 settings 算一次；改设置后调 set_language）
inline std::wstring& current()
{
    static std::wstring lang = []()
    {
        return system_language();
    }();
    return lang;
}

inline void set_language(std::wstring const& requested)
{
    current() = resolve(requested);
}

inline std::wstring const& language()
{
    return current();
}

// C++ 版特有的文案（Python 词典里没有的），格式同 i18n_data.h：
// 简体中文原文 -> (繁體中文, English, 日本語)。
inline std::unordered_map<std::wstring, Triplet> const& extra_table()
{
    static std::unordered_map<std::wstring, Triplet> const data = {
        { L"停止", { L"停止", L"Stop", L"停止" } },
        { L"矩形", { L"矩形", L"Rectangle", L"長方形" } },
        { L"自由形状", { L"自由形狀", L"Freeform", L"フリーフォーム" } },
        { L"系统声音", { L"系統音效", L"System audio", L"システム音" } },
        { L"设置…", { L"設定…", L"Settings…", L"設定…" } },
        { L"启动录制服务", { L"啟動錄製服務", L"Start recording service", L"録画サービスを開始" } },
        { L"都不录", { L"都不錄", L"Record neither", L"どちらも録音しない" } },
        { L"欢迎使用", { L"歡迎使用", L"Welcome", L"ようこそ" } },
        { L"光效", { L"光效", L"Pointer light", L"ポインター ライト" } },
        { L"材质", { L"材質", L"Material", L"素材" } },
        { L"语言", { L"語言", L"Language", L"言語" } },
        { L"窗口背景的材质效果", { L"視窗背景的材質效果", L"Material effect of the window background", L"ウィンドウ背景のマテリアル効果" } },
        { L"取消", { L"取消", L"Cancel", L"キャンセル" } },
        { L"另存为…", { L"另存為…", L"Save as…", L"名前を付けて保存…" } },
        { L"已开启", { L"已開啟", L"On", L"オン" } },
        { L"已关闭", { L"已關閉", L"Off", L"オフ" } },
        { L"跟随鼠标的高光强度，也用于按钮悬停边框", { L"跟隨滑鼠的高光強度，也用於按鈕懸停邊框", L"Pointer light strength; also used for button hover outlines", L"ポインターに追従する光の強さ。ボタンのホバー枠にも使用" } },
        { L"选好区域后先倒数几秒再开始录", { L"選好區域後先倒數幾秒再開始錄", L"Count down a few seconds after selecting the region before recording", L"範囲を選んでから数秒カウントダウンして録画を開始" } },
        { L"录制过程中生效", { L"錄製過程中生效", L"Takes effect while recording", L"録画中に有効" } },
        { L"任意界面按下即开始框选", { L"任意介面按下即開始框選", L"Press from any app to start selecting a region", L"どの画面でも押すと範囲選択を開始" } },
        { L"暂停 / 继续", { L"暫停 / 繼續", L"Pause / Resume", L"一時停止 / 再開" } },
        { L"最小化动画", { L"最小化動畫", L"Minimize animation", L"最小化アニメーション" } },
        { L"强制原生", { L"強制原生", L"Force native", L"ネイティブを強制" } },
        { L"自绘（带动画）", { L"自繪（帶動畫）", L"Drawn (animated)", L"自前描画（アニメーション付き）" } },
        { L"系统报告可播就用原生；原生播不出来时改「自绘」", { L"系統回報可播就用原生；原生播不出來時改「自繪」", L"Use native when Windows reports it is available; choose Drawn if native shows nothing", L"Windows が再生可能と報告したらネイティブを使用。表示されない場合は自前描画を選択" } },
        { L"启动动画、窗口淡入与滑动效果", { L"啟動動畫、視窗淡入與滑動效果", L"Startup animation, window fade-in and slide effects", L"起動アニメーション、ウィンドウのフェードインとスライド効果" } },
        { L"背景不透明度", { L"背景不透明度", L"Background opacity", L"背景の不透明度" } },
        { L"窗口背景的实心程度：越小越透，越能看清桌面内容", { L"視窗背景的實心程度：越小越透，越能看清桌面內容", L"How solid the window background is: lower is more transparent and shows more of the desktop", L"ウィンドウ背景の不透明度：小さいほど透けてデスクトップが見えます" } },
        { L"0 = 几乎全透，100 = 接近实心", { L"0 = 幾乎全透，100 = 接近實心", L"0 = almost fully transparent, 100 = nearly solid", L"0 = ほぼ透明、100 = ほぼ不透明" } },
        { L"配置文件", { L"設定檔", L"Config file", L"設定ファイル" } },
        { L"配置", { L"設定", L"Config", L"設定" } },
        { L"打开目录", { L"開啟目錄", L"Open folder", L"フォルダーを開く" } },
        { L"视频目录", { L"視訊目錄", L"Video folder", L"動画フォルダー" } },
        { L"图片目录", { L"圖片目錄", L"Pictures folder", L"画像フォルダー" } },
        { L"打开", { L"開啟", L"Open", L"開く" } },
        { L"录制鼠标光标", { L"錄製滑鼠游標", L"Record mouse cursor", L"マウス カーソルを録画" } },
        { L"录屏时把鼠标指针画进画面", { L"錄影時把滑鼠指標畫進畫面", L"Draw the mouse pointer in the recording", L"マウス ポインターを録画に含める" } },
        { L"开始前倒计时", { L"開始前倒數計時", L"Countdown before starting", L"開始前のカウントダウン" } },
        { L"不倒数", { L"不倒數", L"No countdown", L"カウントダウンなし" } },
        { L"3 秒", { L"3 秒", L"3 s", L"3 秒" } },
        { L"5 秒", { L"5 秒", L"5 s", L"5 秒" } },
        { L"10 秒", { L"10 秒", L"10 s", L"10 秒" } },
        { L"录制系统声音", { L"錄製系統音效", L"Record system audio", L"システム音を録音" } },
        { L"需要系统里有可用的立体声混音设备", { L"需要系統裡有可用的立體聲混音裝置", L"Requires an available Stereo Mix device", L"利用可能なステレオ ミックス デバイスが必要です" } },
        { L"麦克风", { L"麥克風", L"Microphone", L"マイク" } },
        { L"麦克风设备", { L"麥克風裝置", L"Microphone device", L"マイク デバイス" } },
        { L"录屏时同时录入麦克风", { L"錄影時同時錄入麥克風", L"Record the microphone along with the screen", L"画面録画時にマイクも録音" } },
        { L"留空使用系统默认设备", { L"留空使用系統預設裝置", L"Leave blank to use the system default device", L"空欄の場合はシステムの既定デバイスを使用" } },
        { L"系统默认", { L"系統預設", L"System default", L"システム既定" } },
        { L"（未检测到设备）", { L"（未偵測到裝置）", L"(No devices detected)", L"（デバイスが見つかりません）" } },
        { L"格式：Ctrl+Alt+S（修饰键 Ctrl/Alt/Shift/Win，主键 A-Z/0-9/F1-F24）", { L"格式：Ctrl+Alt+S（修飾鍵 Ctrl/Alt/Shift/Win，主鍵 A-Z/0-9/F1-F24）", L"Format: Ctrl+Alt+S (modifiers Ctrl/Alt/Shift/Win; key A-Z/0-9/F1-F24)", L"形式：Ctrl+Alt+S（修飾キー Ctrl/Alt/Shift/Win、キー A-Z/0-9/F1-F24）" } },
        { L"设置快捷键", { L"設定快速鍵", L"Set hotkey", L"ホットキーを設定" } },
        { L"热键还没注册（改键位后需重启程序）", { L"快速鍵還沒註冊（改按鍵後需重新啟動程式）", L"Hotkeys are not registered yet (restart after changing them)", L"ホットキーはまだ登録されていません（変更後は再起動が必要）" } },
        { L"改键位后需重启程序重新注册", { L"改按鍵後需重新啟動程式重新註冊", L"Restart the app to re-register after changing a hotkey", L"変更後は再起動して再登録が必要です" } },
        { L"下载镜像", { L"下載鏡像", L"Download mirror", L"ダウンロード ミラー" } },
        { L"GitHub 下载加速前缀，留空则直连", { L"GitHub 下載加速前綴，留空則直連", L"GitHub download acceleration prefix; leave blank to connect directly", L"GitHub ダウンロード高速化プレフィックス（空欄で直接接続）" } },
        { L"网络代理", { L"網路 Proxy", L"Network proxy", L"ネットワーク プロキシ" } },
        { L"留空跟随 Windows 系统代理；direct 强制直连", { L"留空跟隨 Windows 系統 Proxy；direct 強制直連", L"Leave blank to use the Windows system proxy; direct forces a direct connection", L"空欄で Windows のシステム プロキシを使用。direct で直接接続を強制" } },
        { L"留空跟随系统代理；direct 强制直连；也可填 http://127.0.0.1:7890", { L"留空跟隨系統 Proxy；direct 強制直連；也可填 http://127.0.0.1:7890", L"Leave blank for the system proxy; direct forces a direct connection; or enter http://127.0.0.1:7890", L"空欄でシステム プロキシ、direct で直接接続、または http://127.0.0.1:7890 を指定" } },
        { L"（直连）", { L"（直連）", L"(direct)", L"（直接接続）" } },
        { L"（跟随系统）", { L"（跟隨系統）", L"(Follow system)", L"（システムに従う）" } },
        { L"帧率", { L"影格率", L"Frame rate", L"フレーム レート" } },
        { L"60 fps 更顺滑，30 fps 体积更小", { L"60 fps 更順暢，30 fps 體積更小", L"60 fps is smoother; 30 fps produces smaller files", L"60 fps はより滑らか、30 fps はファイルが小さくなります" } },
        { L"画质", { L"畫質", L"Quality", L"画質" } },
        { L"CRF 越低越清晰，文件越大", { L"CRF 越低越清晰，檔案越大", L"Lower CRF means better quality and larger files", L"CRF が低いほど高画質で、ファイルサイズは大きくなります" } },
        { L"高（CRF 18）", { L"高（CRF 18）", L"High (CRF 18)", L"高（CRF 18）" } },
        { L"中（CRF 23）", { L"中（CRF 23）", L"Medium (CRF 23)", L"中（CRF 23）" } },
        { L"低（CRF 28）", { L"低（CRF 28）", L"Low (CRF 28)", L"低（CRF 28）" } },
        { L"从 GitHub Releases 查是否有新版本", { L"從 GitHub Releases 檢查是否有新版本", L"Check GitHub Releases for a newer version", L"GitHub Releases で新しいバージョンがあるか確認" } },
        { L"已是最新版本（", { L"已是最新版本（", L"You are on the latest version (", L"最新バージョンです（" } },
        { L"改动会立即保存到 settings.json", { L"變更會立即儲存到 settings.json", L"Changes are saved immediately to settings.json", L"変更はすぐに settings.json に保存されます" } },
        { L"配置保存失败", { L"設定儲存失敗", L"Couldn't save settings", L"設定を保存できませんでした" } },
        { L"没有写 settings.json 的权限", { L"沒有寫入 settings.json 的權限", L"No permission to write settings.json", L"settings.json に書き込む権限がありません" } },
        { L"选好区域后先倒数几秒再开始录", { L"選好區域後先倒數幾秒再開始錄", L"Count down a few seconds after selecting the region before recording", L"範囲を選んでから数秒カウントダウンして録画を開始" } },
        { L"4 条热键全部生效 ✓　改键位后需重启程序重新注册", { L"4 組快速鍵全部生效 ✓　改按鍵後需重新啟動程式重新註冊", L"All 4 hotkeys are active ✓  Restart to re-register after changing a hotkey", L"4 つのホットキーがすべて有効です ✓　変更後は再起動して再登録が必要です" } },
        { L"从 GitHub Releases 查是否有新版本", { L"從 GitHub Releases 檢查是否有新版本", L"Check GitHub Releases for a newer version", L"GitHub Releases で新しいバージョンがあるか確認" } },
        { L"启动失败：", { L"啟動失敗：", L"Failed to start: ", L"起動に失敗：" } },
        { L"录制服务已启动，可以用「新建」开始录屏。", { L"錄製服務已啟動，可以用「新建」開始錄屏。", L"Recording service started. Click New to start recording.", L"録画サービスを起動しました。「新規」から録画を開始できます。" } },
        { L"录制服务已经在跑了。", { L"錄製服務已經在執行中。", L"The recording service is already running.", L"録画サービスはすでに実行中です。" } },
        { L"设置复用同一份 settings.json。", { L"設定共用同一份 settings.json。", L"Settings share the same settings.json.", L"設定は同じ settings.json を共有します。" } },
    };
    return data;
}

// 查表。code 是已归一的语言（zh-Hans/zh-Hant/en/ja）。
inline std::wstring translate(std::wstring const& text, std::wstring const& lang)
{
    if (lang == L"zh-Hans" || text.empty())
    {
        return text;   // 源文就是简中，不用查
    }
    auto const& data = table();
    int column = 0;    // 0=繁中 1=English 2=日本語
    if (lang == L"en")
    {
        column = 1;
    }
    else if (lang == L"ja")
    {
        column = 2;
    }
    auto it = data.find(text);
    if (it != data.end())
    {
        return it->second[column];
    }
    auto const& extra = extra_table();
    auto it2 = extra.find(text);
    if (it2 != extra.end())
    {
        return it2->second[column];
    }
    return text;   // 未翻译 -> 退化到中文
}

// 用当前语言翻译
inline std::wstring t(std::wstring const& text)
{
    return translate(text, current());
}

// 便捷重载：字面量直接用
inline std::wstring t(wchar_t const* text)
{
    return translate(std::wstring(text), current());
}

// 设置页的「界面语言」下拉用：返回当前选中项的索引
inline int selected_index(std::wstring const& requested)
{
    size_t n = 0;
    auto const* langs = languages(n);
    for (size_t i = 0; i < n; ++i)
    {
        if (requested == langs[i].code)
        {
            return static_cast<int>(i);
        }
    }
    return 0;   // 缺省「跟随系统」
}

}  // namespace i18n
}  // namespace app
