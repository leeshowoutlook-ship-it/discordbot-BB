#pragma once
// ─── 顯示數字自動加千分位逗點（10000000 → 10,000,000）────────────────────────────
// 所有送出訊息的呼叫（.reply / message_create / message_edit / edit_original_response / direct_message_create …）
// 的參數都包一層 cm(...)：字串、dpp::message 會把「看得到的文字」裡的整數加逗點，其他型別（callback、列舉）原樣傳過去。
// 不會動到：custom_id、value、網址（http 開頭整段）、Discord 標記 <@…> <#…> <t:…> <:emoji:…>、反引號 `…` 或 # 後面的數字（物品 ID）、
// 「ID」「編號」後面的數字、小數點後的數字、16 位以上的數字（Discord ID）、年份（後面接 - / 年）、
// 括號包住的 4 位數（股票代號）、前後緊貼英文字母的數字、已經有逗點的數字。重複套用也不會多加逗點。
#include <dpp/dpp.h>
#include <string>
#include <type_traits>
#include <utility>

static inline bool cm_is_alpha(char ch) { return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'); }
static inline bool cm_is_digit(char ch) { return ch >= '0' && ch <= '9'; }

// 數字前面（跳過空白、冒號、全形冒號）是不是「ID」或「編號」
static inline bool cm_after_id_label(const std::string& s, size_t pos) {
    size_t i = pos;
    while (i > 0) {
        char ch = s[i - 1];
        if (ch == ' ' || ch == ':') { i--; continue; }
        if (i >= 3 && s.compare(i - 3, 3, "\xEF\xBC\x9A") == 0) { i -= 3; continue; } // ：
        if (i >= 3 && s.compare(i - 3, 3, "\xE3\x80\x80") == 0) { i -= 3; continue; } // 全形空白
        break;
    }
    if (i >= 2 && (s.compare(i - 2, 2, "ID") == 0 || s.compare(i - 2, 2, "id") == 0 || s.compare(i - 2, 2, "Id") == 0)) return true;
    if (i >= 6 && s.compare(i - 6, 6, "\xE7\xB7\xA8\xE8\x99\x9F") == 0) return true; // 編號
    return false;
}

static std::string commafy_text(const std::string& s) {
    if (s.size() < 4) return s;
    std::string out;
    out.reserve(s.size() + 16);
    size_t i = 0, n = s.size();
    while (i < n) {
        char ch = s[i];
        // 網址：整段照抄到空白為止
        if ((ch == 'h' || ch == 'H') && (s.compare(i, 7, "http://") == 0 || s.compare(i, 8, "https://") == 0)) {
            size_t j = i;
            while (j < n && s[j] != ' ' && s[j] != '\n' && s[j] != '\t' && s[j] != ')' && s[j] != '>') j++;
            out.append(s, i, j - i); i = j; continue;
        }
        // Discord 標記 <@123> <@!123> <@&123> <#123> <t:123:R> <:name:123> <a:name:123> </cmd:123>：整段照抄
        if (ch == '<' && i + 1 < n && (s[i + 1] == '@' || s[i + 1] == '#' || s[i + 1] == ':' || s[i + 1] == '/'
                                       || (s[i + 1] == 't' && i + 2 < n && s[i + 2] == ':')
                                       || (s[i + 1] == 'a' && i + 2 < n && s[i + 2] == ':'))) {
            size_t close = s.find('>', i);
            if (close != std::string::npos && close - i <= 120) { out.append(s, i, close + 1 - i); i = close + 1; continue; }
        }
        // 反引號包住的行內程式碼：整段照抄（物品 ID 常這樣顯示）；``` 程式碼區塊不算，裡面照常處理
        if (ch == '`' && !(i + 2 < n && s[i + 1] == '`' && s[i + 2] == '`') && !(i > 0 && s[i - 1] == '`')) {
            size_t close = s.find('`', i + 1);
            size_t nl = s.find('\n', i + 1);
            if (close != std::string::npos && (nl == std::string::npos || close < nl)
                && !(close + 1 < n && s[close + 1] == '`')) {
                out.append(s, i, close + 1 - i); i = close + 1; continue;
            }
        }
        if (!cm_is_digit(ch)) { out.push_back(ch); i++; continue; }

        size_t j = i;
        while (j < n && cm_is_digit(s[j])) j++;
        size_t len = j - i;
        char prev = i > 0 ? s[i - 1] : ' ';
        char next = j < n ? s[j] : ' ';
        bool skip = len < 4 || len >= 16
            || cm_is_alpha(prev) || prev == '_' || prev == '.' || prev == ',' || prev == '#' || prev == '@'
            || prev == '&' || prev == '\\' || prev == '=' || prev == '$'
            || cm_is_alpha(next) || next == '_' || next == ','
            || (next == '.' && j + 1 < n && cm_is_alpha(s[j + 1]))                        // 2330.TW
            || (len == 4 && (next == '-' || next == '/'))                                // 年份 2026-12-23
            || (len == 4 && s.compare(j, 3, "\xE5\xB9\xB4") == 0)                        // 2026年
            || (len == 4 && prev == '(' && next == ')')                                  // (4540) 股票代號
            || (len == 4 && i >= 3 && s.compare(i - 3, 3, "\xEF\xBC\x88") == 0           // （4540）
                && s.compare(j, 3, "\xEF\xBC\x89") == 0)
            || cm_after_id_label(s, i);
        if (skip) { out.append(s, i, len); i = j; continue; }
        for (size_t k = 0; k < len; k++) {
            if (k > 0 && (len - k) % 3 == 0) out.push_back(',');
            out.push_back(s[i + k]);
        }
        i = j;
    }
    return out;
}

static void commafy_component(dpp::component& c) {
    c.label = commafy_text(c.label);
    c.content = commafy_text(c.content);
    c.placeholder = commafy_text(c.placeholder);
    c.description = commafy_text(c.description);
    for (auto& o : c.options) { o.label = commafy_text(o.label); o.description = commafy_text(o.description); }
    for (auto& sub : c.components) commafy_component(sub);
    if (c.accessory) { auto acc = std::make_shared<dpp::component>(*c.accessory); commafy_component(*acc); c.accessory = acc; }
}

static void commafy_embed(dpp::embed& e) {
    e.title = commafy_text(e.title);
    e.description = commafy_text(e.description);
    for (auto& f : e.fields) { f.name = commafy_text(f.name); f.value = commafy_text(f.value); }
    if (e.footer) e.footer->text = commafy_text(e.footer->text);
    if (e.author) e.author->name = commafy_text(e.author->name);
}

static dpp::message commafy_message(dpp::message m) {
    m.content = commafy_text(m.content);
    for (auto& e : m.embeds) commafy_embed(e);
    for (auto& c : m.components) commafy_component(c);
    return m;
}

// cm()：給送訊息的呼叫包參數用
static inline std::string cm(const std::string& s) { return commafy_text(s); }
static inline std::string cm(const char* s) { return commafy_text(s ? std::string(s) : std::string()); }
static inline dpp::message cm(const dpp::message& m) { return commafy_message(m); }
template <class T, class D = std::decay_t<T>,
          std::enable_if_t<!std::is_same_v<D, std::string> && !std::is_same_v<D, dpp::message>
                           && !std::is_same_v<D, const char*> && !std::is_same_v<D, char*>
                           && !std::is_array_v<std::remove_reference_t<T>>, int> = 0>
static inline T&& cm(T&& v) { return std::forward<T>(v); }
