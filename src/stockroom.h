#pragma once
// 股票房：顯示 stocksim（70 隻當沖鼠模擬，Python 另一支程式）的狀態。
// 資料來源：<STOCKSIM_DIR>/data/rats/bot_view.json（摘要）、rats.json（策略說明）、data/rats/trades/<編號>.json（買賣明細）
// STOCKSIM_DIR 預設 C:\Users\USER2021\stocksim，可用環境變數覆蓋。
#include <dpp/dpp.h>
#include <nlohmann/json.hpp>
#include <fstream>
#include <sstream>
#include <string>
#include <ctime>
#include <algorithm>
#include <map>
#include <cmath>
#include <thread>
#include <chrono>

static std::string sr_dir() {
    const char* e = std::getenv("STOCKSIM_DIR");
    return (e && *e) ? std::string(e) : std::string("C:\\Users\\USER2021\\stocksim");
}

static bool sr_read_json(const std::string& path, nlohmann::json& out) {
    for (int i = 0; i < 3; i++) {               // Python 正在換檔時可能讀到一半，重試
        try {
            std::ifstream f(path, std::ios::binary);
            if (!f) return false;
            std::stringstream ss; ss << f.rdbuf();
            std::string s = ss.str();
            if (s.size() >= 3 && (unsigned char)s[0] == 0xEF) s = s.substr(3);   // BOM
            out = nlohmann::json::parse(s);
            return true;
        } catch (...) { std::this_thread::sleep_for(std::chrono::milliseconds(60)); }
    }
    return false;
}

static std::string sr_money(int64_t v, bool sign = true) {
    std::string n = std::to_string(v < 0 ? -v : v), r;
    int c = 0;
    for (int i = (int)n.size() - 1; i >= 0; i--) { r.insert(r.begin(), n[i]); if (++c % 3 == 0 && i > 0) r.insert(r.begin(), ','); }
    if (v < 0) return "-" + r;
    return (sign && v > 0 ? "+" : "") + r;
}

// 依位元組截斷但不切斷 UTF-8 字元
static std::string sr_cut(const std::string& s, size_t max_bytes) {
    if (s.size() <= max_bytes) return s;
    size_t n = max_bytes - 3;
    while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    return s.substr(0, n) + "…";
}

// 策略規則欄位：跟 0 號（基本版）不一樣的行用紅字（ansi 程式碼區塊）標出來；沒有不同就照原本純文字
static std::string sr_rule_field(const std::string& text, const nlohmann::json& diff) {
    if (text.empty()) return "（尚未設定）";
    std::vector<int> d;
    if (diff.is_array()) for (auto& x : diff) if (x.is_number_integer()) d.push_back(x.get<int>());
    if (d.empty()) return sr_cut(text, 1020);
    std::string out = "```ansi\n", plain;
    size_t pos = 0; int n = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        bool red = std::find(d.begin(), d.end(), n) != d.end();
        out += red ? "\x1b[1;31m" + line + "\x1b[0m\n" : line + "\n";
        plain += (red ? "🔴 " : "") + line + "\n";
        if (nl == std::string::npos) break;
        pos = nl + 1; n++;
    }
    out += "```";
    if (out.size() <= 1020) return out;
    return sr_cut(plain, 1020); // 太長放不下程式碼區塊：改用 🔴 標記
}

static std::string sr_pnl(int64_t v) {   // 紅漲綠跌 emoji
    return std::string(v > 0 ? "🔺" : v < 0 ? "🔻" : "▫️") + sr_money(v);
}

static std::string sr_today_ymd() {      // 台灣日期 YYYYMMDD
    time_t t = time(nullptr) + 8 * 3600;
    std::tm g{};
#ifdef _WIN32
    gmtime_s(&g, &t);
#else
    gmtime_r(&t, &g);
#endif
    char b[16]; strftime(b, sizeof b, "%Y%m%d", &g);
    return b;
}

static std::string sr_md(const std::string& ymd) {
    return ymd.size() == 8 ? ymd.substr(4, 2) + "/" + ymd.substr(6, 2) : "--";
}

static int64_t sr_i(const nlohmann::json& j, const char* k) {
    if (!j.contains(k) || j[k].is_null()) return 0;
    return j[k].is_number() ? (int64_t)std::llround(j[k].get<double>()) : 0;
}
static std::string sr_s(const nlohmann::json& j, const char* k) {
    return (j.contains(k) && j[k].is_string()) ? j[k].get<std::string>() : std::string();
}
static std::string sr_px(const nlohmann::json& v) {
    if (!v.is_number()) return "--";
    std::ostringstream o; o << v.get<double>(); return o.str();
}

static const int SR_PAGE = 10;

// 目前的網頁網址（Cloudflare 快速通道，每次重開會變）：stocksim\tunnel\url.txt，沒有就回空字串
static std::string sr_web_url() {
    std::ifstream f(sr_dir() + "\\tunnel\\url.txt");
    std::string u;
    if (!f || !std::getline(f, u)) return "";
    while (!u.empty() && (u.back() == '\r' || u.back() == '\n' || u.back() == ' ')) u.pop_back();
    return u.rfind("https://", 0) == 0 ? u : "";
}

static dpp::message sr_error_msg(const std::string& why) {
    dpp::embed e; e.set_title("🐹 股票房").set_color(0x95A5A6).set_description(why);
    dpp::message m; m.add_embed(e); return m;
}

// ── 列表：10 隻一頁 ─────────────────────────────────────────────
static dpp::message make_stockroom_page(int page) {
    nlohmann::json v;
    if (!sr_read_json(sr_dir() + "\\data\\rats\\bot_view.json", v) || !v.contains("rats"))
        return sr_error_msg("❌ 讀不到股票房資料（模擬程式可能還沒開）。");
    auto& rats = v["rats"];
    int total = (int)rats.size();
    int pages = std::max(1, (total + SR_PAGE - 1) / SR_PAGE);
    page = std::max(0, std::min(page, pages - 1));
    std::string today = sr_today_ymd();

    // 名次（依累計已實現）
    std::vector<std::pair<int64_t, int>> order;
    for (auto& r : rats) order.push_back({ sr_i(r, "realized"), (int)sr_i(r, "id") });
    std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    std::map<int, int> rank;
    for (size_t i = 0; i < order.size(); i++) rank[order[i].second] = (int)i + 1;

    int alive = 0, dead = 0, active = 0;
    for (auto& r : rats) { if (!r["eliminated"].is_null()) dead++; else alive++; if (r.value("active", false)) active++; }

    std::ostringstream d;
    for (int i = page * SR_PAGE; i < std::min(total, (page + 1) * SR_PAGE); i++) {
        auto& r = rats[i];
        int id = (int)sr_i(r, "id");
        bool is_today = sr_s(r, "today_date") == today;
        int64_t tp = is_today ? sr_i(r, "today_pnl") + sr_i(r, "unrealized") : 0;
        int trips = is_today ? (int)sr_i(r, "today_trips") : 0;
        bool holding = is_today && r.contains("positions") && !r["positions"].empty();
        d << "**" << sr_s(r, "name") << "**　#" << rank[id];
        if (!r["eliminated"].is_null()) d << "　☠️ **已淘汰**";
        else if (!r.value("active", false)) d << "　💤 未設定策略";
        if (holding) d << "　📌持倉中";
        d << "\n　已實現 **" << sr_pnl(sr_i(r, "realized")) << "**"
          << "｜今日 " << sr_money(tp) << "（" << trips << "/3 筆）"
          << "\n　最高 " << sr_money(sr_i(r, "peak")) << "｜最低 " << sr_money(sr_i(r, "trough")) << "\n";
    }

    dpp::embed e;
    std::string url = sr_web_url();
    d << "\n🌐 **網頁版**：" << (url.empty() ? "目前無法連線（通道重建中，稍後再試）" : url);
    e.set_title("🐹 股票房 · " + std::to_string(total) + " 隻當沖鼠").set_color(0xFFD23F).set_description(d.str());
    std::string st = v.contains("status") ? sr_s(v["status"], "msg") : "";
    e.set_footer(dpp::embed_footer().set_text(
        "第 " + std::to_string(page + 1) + "/" + std::to_string(pages) + " 頁｜存活 " + std::to_string(alive) +
        "・已淘汰 " + std::to_string(dead) + "・啟用策略 " + std::to_string(active) +
        "｜最近結算 " + sr_md(v["last_settle"].is_string() ? v["last_settle"].get<std::string>() : "") +
        (st.empty() ? "" : "｜" + st) + "\n點下方編號看詳情（策略、買賣明細）"));

    dpp::message m; m.add_embed(e);
    // 兩排老鼠按鈕
    for (int row = 0; row < 2; row++) {
        dpp::component ar; ar.set_type(dpp::cot_action_row);
        int added = 0;
        for (int k = 0; k < 5; k++) {
            int i = page * SR_PAGE + row * 5 + k;
            if (i >= total) break;
            auto& r = rats[i];
            int id = (int)sr_i(r, "id");
            bool deadr = !r["eliminated"].is_null();
            int64_t rz = sr_i(r, "realized");
            ar.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label((deadr ? "☠️" : "🐹") + std::to_string(id) + "號")
                .set_style(deadr ? dpp::cos_secondary : rz > 0 ? dpp::cos_danger : rz < 0 ? dpp::cos_success : dpp::cos_primary)
                .set_id("sr_d_" + std::to_string(id) + "_" + std::to_string(page) + "_0"));
            added++;
        }
        if (added) m.add_component(ar);
    }
    dpp::component nav; nav.set_type(dpp::cot_action_row);
    nav.add_component(dpp::component().set_type(dpp::cot_button).set_label("◀ 上一頁")
        .set_style(dpp::cos_secondary).set_id("sr_p_" + std::to_string(std::max(0, page - 1)) + "_a").set_disabled(page == 0));
    nav.add_component(dpp::component().set_type(dpp::cot_button).set_label("🔄 重新整理")
        .set_style(dpp::cos_secondary).set_id("sr_p_" + std::to_string(page) + "_r"));
    nav.add_component(dpp::component().set_type(dpp::cot_button).set_label("下一頁 ▶")
        .set_style(dpp::cos_secondary).set_id("sr_p_" + std::to_string(std::min(pages - 1, page + 1)) + "_b").set_disabled(page >= pages - 1));
    m.add_component(nav);
    return m;
}

// ── 單隻詳情：第 1 頁統計＋規則；第 2 頁起是實際模擬買賣（每頁 6 筆，含進出場理由）──
static dpp::message make_stockroom_detail(int id, int back_page, int tpage) {
    nlohmann::json v;
    if (!sr_read_json(sr_dir() + "\\data\\rats\\bot_view.json", v) || !v.contains("rats"))
        return sr_error_msg("❌ 讀不到股票房資料（模擬程式可能還沒開）。");
    nlohmann::json r;
    for (auto& x : v["rats"]) if (sr_i(x, "id") == id) { r = x; break; }
    if (r.is_null()) return sr_error_msg("❌ 沒有這隻老鼠。");
    std::string today = sr_today_ymd();
    bool is_today = sr_s(r, "today_date") == today;

    // 策略說明（直接讀 rats.json）：標題／核心／做空條件／做多條件
    std::string s_title, s_core, s_short, s_long;
    nlohmann::json d_core, d_short, d_long;
    nlohmann::json cfg;
    if (sr_read_json(sr_dir() + "\\rats.json", cfg) && cfg.is_array())
        for (auto& c : cfg) if (sr_i(c, "id") == id) {
            s_title = sr_s(c, "title"); s_core = sr_s(c, "core");
            s_short = sr_s(c, "short_rule"); s_long = sr_s(c, "long_rule");
            if (s_core.empty()) s_core = sr_s(c, "strategy");
            if (c.contains("core_diff")) d_core = c["core_diff"];
            if (c.contains("short_rule_diff")) d_short = c["short_rule_diff"];
            if (c.contains("long_rule_diff")) d_long = c["long_rule_diff"];
            break;
        }

    nlohmann::json trades = nlohmann::json::array();
    sr_read_json(sr_dir() + "\\data\\rats\\trades\\" + std::to_string(id) + ".json", trades);
    if (!trades.is_array()) trades = nlohmann::json::array();
    int nt = (int)trades.size();
    const int TP = 6;                                       // 每頁 6 筆交易（含進出場理由）
    int trade_pages = std::max(1, (nt + TP - 1) / TP);
    int pages = 1 + trade_pages;                            // 第 1 頁：統計＋規則；之後：實際買賣
    tpage = std::max(0, std::min(tpage, pages - 1));

    bool dead = !r["eliminated"].is_null();
    dpp::embed e;
    e.set_title("🐹 " + sr_s(r, "name") + (s_title.empty() ? "" : "｜" + s_title) + (dead ? "　☠️ 已淘汰" : ""))
     .set_color(dead ? 0x636E72 : sr_i(r, "realized") >= 0 ? 0xE74C3C : 0x2ECC71);

    if (tpage == 0) {
        e.set_description(dead ? "**是否已淘汰：☠️ 已淘汰**（" + sr_md(sr_s(r, "eliminated")) + " 收盤，第 " + std::to_string(sr_i(r, "elim_rank")) + " 隻），仍照常操作中。"
                               : std::string("**是否已淘汰：** 否，存活中"));
        int64_t tp = is_today ? sr_i(r, "today_pnl") + sr_i(r, "unrealized") : 0;
        int wins = (int)sr_i(r, "wins"), losses = (int)sr_i(r, "losses");
        std::string wr = (wins + losses) ? (std::to_string((int)std::lround(wins * 1000.0 / (wins + losses)) / 10) + "." +
                                            std::to_string((int)std::lround(wins * 1000.0 / (wins + losses)) % 10) + "%") : "--";
        auto trade_line = [&](const char* k) -> std::string {
            if (!r.contains(k) || r[k].is_null()) return "--";
            auto& t = r[k];
            return sr_money(sr_i(t, "pnl")) + "\n" + sr_md(sr_s(t, "date")) + " " + sr_s(t, "name");
        };
        e.add_field("💰 累計已實現", sr_pnl(sr_i(r, "realized")), true);
        e.add_field("📅 今日（含未實現）", sr_money(tp) + "\n" + std::to_string(is_today ? sr_i(r, "today_trips") : 0) + "/3 筆・額度已用 " +
                    sr_money(is_today ? sr_i(r, "today_used") : 0, false), true);
        e.add_field("🎯 勝率", wr + "\n" + std::to_string(wins) + " 勝 " + std::to_string(losses) + " 敗", true);
        e.add_field("📈 累計最高點", sr_money(sr_i(r, "peak")), true);
        e.add_field("📉 累計最低點", sr_money(sr_i(r, "trough")), true);
        e.add_field("🧾 手續費＋稅", sr_money(sr_i(r, "fees_total"), false) + " + " + sr_money(sr_i(r, "tax_total"), false), true);
        e.add_field("🏆 單筆最大賺", trade_line("best_trade"), true);
        e.add_field("💀 單筆最大賠", trade_line("worst_trade"), true);
        e.add_field("​", "​", true);
        bool any_diff = (d_core.is_array() && !d_core.empty()) || (d_short.is_array() && !d_short.empty()) || (d_long.is_array() && !d_long.empty());
        e.add_field("🧠 核心" + std::string(any_diff ? "　（紅字＝跟 0 號基本版不一樣）" : ""), sr_rule_field(s_core, d_core), false);
        e.add_field("📉 做空條件", sr_rule_field(s_short, d_short), false);
        e.add_field("📈 做多條件", sr_rule_field(s_long, d_long), false);
        e.set_footer(dpp::embed_footer().set_text("第 1/" + std::to_string(pages) + " 頁：統計與規則｜下一頁起是實際模擬買賣（共 " + std::to_string(nt) + " 筆）"));
    } else {
        std::ostringstream d;
        // 第 2 頁最上面：今天還沒平倉的部位與今日委託
        if (tpage == 1) {
            std::ostringstream od;
            if (is_today && r.contains("positions"))
                for (auto& p : r["positions"])
                    od << "📌 持倉中：" << sr_s(p, "name") << "(" << sr_s(p, "code") << ") " << (sr_s(p, "side") == "long" ? "做多" : "做空")
                       << " " << sr_i(p, "lots") << " 張，進 " << sr_s(p, "t_in").substr(0, 5) << " @" << sr_px(p["entry"])
                       << "，現 " << sr_px(p["last"]) << "，未實現 **" << sr_money(sr_i(p, "unrealized")) << "**\n";
            std::string key = std::to_string(id);
            if (is_today && v.contains("orders") && v["orders"].contains(key))
                for (auto& o : v["orders"][key])
                    od << "`" << sr_s(o, "time").substr(0, 5) << "` " << sr_s(o, "msg") << "\n";
            std::string ods = od.str();
            d << "**⏱️ 今日動態**\n" << (ods.empty() ? "今天還沒動作\n" : sr_cut(ods, 1200)) << "\n**📒 已平倉交易（新→舊）**\n";
        }
        int start = (tpage - 1) * TP;
        if (nt == 0) d << "還沒有任何交易。";
        for (int k = 0; k < TP; k++) {
            int idx = nt - 1 - (start + k);
            if (idx < 0) break;
            auto& t = trades[idx];
            bool lg = sr_s(t, "side") == "long";
            bool partial = t.contains("partial") && t["partial"].is_boolean() && t["partial"].get<bool>();
            d << "**" << sr_md(sr_s(t, "date")) << "　" << sr_s(t, "name") << "(" << sr_s(t, "code") << ")　"
              << (lg ? "做多" : "做空") << " " << sr_i(t, "lots") << " 張" << (partial ? "（部分平倉）" : "")
              << "　" << sr_pnl(sr_i(t, "pnl")) << "**\n"
              << (lg ? "買進 " : "放空 ") << sr_s(t, "t_in").substr(0, 5) << " @" << sr_px(t["entry"])
              << "　→　" << (lg ? "賣出 " : "回補 ") << sr_s(t, "t_out").substr(0, 5) << " @" << sr_px(t["exit"])
              << "　｜費 " << sr_money(sr_i(t, "fee"), false) << "＋稅 " << sr_money(sr_i(t, "tax"), false) << "\n";
            std::string wi = sr_s(t, "why_in"), wo = sr_s(t, "why_out");
            if (!wi.empty()) d << "📥 " << sr_cut(wi, 300) << "\n";
            if (!wo.empty()) d << "📤 " << sr_cut(wo, 200) << "\n";
            d << "\n";
        }
        e.set_description(sr_cut(d.str(), 4000));
        int shown_from = nt ? start + 1 : 0, shown_to = std::min(nt, start + TP);
        e.set_footer(dpp::embed_footer().set_text("第 " + std::to_string(tpage + 1) + "/" + std::to_string(pages) + " 頁：實際模擬買賣 第 " +
            std::to_string(shown_from) + "~" + std::to_string(shown_to) + " 筆（共 " + std::to_string(nt) + " 筆）｜手續費四折＋當沖稅 0.15%（ETF 0.1%）"));
    }

    dpp::message m; m.add_embed(e);
    dpp::component nav; nav.set_type(dpp::cot_action_row);
    std::string base = "sr_d_" + std::to_string(id) + "_" + std::to_string(back_page) + "_";
    nav.add_component(dpp::component().set_type(dpp::cot_button).set_label("↩️ 回列表")
        .set_style(dpp::cos_primary).set_id("sr_p_" + std::to_string(back_page) + "_x"));
    nav.add_component(dpp::component().set_type(dpp::cot_button).set_label("◀ 上一頁")
        .set_style(dpp::cos_secondary).set_id(base + std::to_string(std::max(0, tpage - 1)) + "_a").set_disabled(tpage == 0));
    nav.add_component(dpp::component().set_type(dpp::cot_button).set_label("🔄")
        .set_style(dpp::cos_secondary).set_id(base + std::to_string(tpage) + "_r"));
    nav.add_component(dpp::component().set_type(dpp::cot_button).set_label("下一頁 ▶")
        .set_style(dpp::cos_secondary).set_id(base + std::to_string(std::min(pages - 1, tpage + 1)) + "_b").set_disabled(tpage >= pages - 1));
    m.add_component(nav);
    return m;
}

// 按鈕：sr_p_<頁>_<x>  或  sr_d_<編號>_<回列表頁>_<明細頁>[_<x>]
static bool stockroom_button(const std::string& cid, dpp::message& out) {
    if (cid.rfind("sr_", 0) != 0) return false;
    std::vector<int> nums; std::string cur;
    for (size_t i = 5; i <= cid.size(); i++) {
        if (i == cid.size() || cid[i] == '_') { try { if (!cur.empty()) nums.push_back(std::stoi(cur)); } catch (...) {} cur.clear(); }
        else cur += cid[i];
    }
    if (cid.rfind("sr_p_", 0) == 0 && nums.size() >= 1) { out = make_stockroom_page(nums[0]); return true; }
    if (cid.rfind("sr_d_", 0) == 0 && nums.size() >= 3) { out = make_stockroom_detail(nums[0], nums[1], nums[2]); return true; }
    return false;
}
