#pragma once
#include "types.h"
#include "pet.h"
#include "maple_items.h"
#include <algorithm>

// ─── 道具 ID 查詢 ─────────────────────────────────────────────────────────────
// 純粹拿來查 item_id 用：輸入關鍵字，列出所有名稱含關鍵字的道具與 ID（不顯示說明）。
// 搜的範圍：寵物道具商店、轉蛋裝備、養成系統道具/卷軸——跟交易有關、玩家會想知道 ID 的幾個資料表。

struct ItemSearchHit { std::string name; int item_id; const char* category; };

// 比對時忽略英文大小寫（中文不受影響），找子字串
static bool item_search_match(const std::string& name, const std::string& query_lower) {
    std::string n = name;
    for (auto& c : n) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return n.find(query_lower) != std::string::npos;
}

static std::vector<ItemSearchHit> item_search_find(const std::string& query) {
    std::string q = query;
    for (auto& c : q) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');

    std::vector<ItemSearchHit> hits;
    for (auto& it : VIRTUAL_ITEMS)
        if (item_search_match(it.name, q)) hits.push_back({it.name, it.item_id, "寵物道具"});
    for (auto& it : GACHA_ITEMS)
        if (item_search_match(it.name, q)) hits.push_back({it.name, it.item_id, "轉蛋裝備"});
    for (auto& it : MAPLE_ITEMS)
        if (item_search_match(it.name, q)) hits.push_back({it.name, it.item_id, "養成裝備/道具"});
    for (auto& it : MAPLE_SCROLLS)
        if (item_search_match(it.name, q)) hits.push_back({it.name, it.item_id, "養成卷軸"});

    std::sort(hits.begin(), hits.end(), [](const ItemSearchHit& a, const ItemSearchHit& b) {
        return a.item_id < b.item_id;
    });
    return hits;
}

static const size_t ITEM_SEARCH_MAX_RESULTS = 40;

static dpp::message item_search_result_msg(const std::string& query) {
    auto hits = item_search_find(query);
    dpp::embed e;
    e.set_color(0x5865F2).set_title("🔍 道具 ID 查詢：「" + query + "」");
    if (hits.empty()) {
        e.set_description("找不到名稱包含這個關鍵字的道具。");
    } else {
        std::string body;
        size_t shown = std::min(hits.size(), ITEM_SEARCH_MAX_RESULTS);
        for (size_t i = 0; i < shown; i++) {
            body += "`" + std::to_string(hits[i].item_id) + "`　" + hits[i].name
                  + "　-# " + hits[i].category + "\n";
        }
        if (hits.size() > shown)
            body += "\n-# 還有 " + std::to_string(hits.size() - shown) + " 筆未顯示，請輸入更精確的關鍵字";
        e.set_description(body);
        e.set_footer(dpp::embed_footer().set_text("共 " + std::to_string(hits.size()) + " 筆"));
    }
    dpp::message m;
    m.add_embed(e);
    return m;
}

// 大廳按鈕／訊息指令／斜線指令共用。處理到了回傳 true
static bool item_search_handle_button(const dpp::button_click_t& ev) {
    const std::string& cid = ev.custom_id;
    if (cid.rfind("itemsearch_open_", 0) != 0) return false;
    dpp::interaction_modal_response modal("itemsearch_ask", "🔍 道具 ID 查詢");
    modal.add_component(dpp::component()
        .set_type(dpp::cot_text)
        .set_label("輸入道具名稱關鍵字")
        .set_id("itemsearch_q")
        .set_min_length(1).set_max_length(30)
        .set_placeholder("例如：濃縮液")
        .set_required(true).set_text_style(dpp::text_short));
    ev.dialog(modal);
    return true;
}

// 處理到了回傳 true
static bool item_search_handle_form(const dpp::form_submit_t& ev) {
    if (ev.custom_id != "itemsearch_ask") return false;
    std::string query;
    for (auto& row : ev.components) {
        if (std::holds_alternative<std::string>(row.value)) query = std::get<std::string>(row.value);
        for (auto& sub : row.components)
            if (std::holds_alternative<std::string>(sub.value)) query = std::get<std::string>(sub.value);
    }
    if (query.empty()) {
        ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 關鍵字不能是空的").set_flags(dpp::m_ephemeral)));
        return true;
    }
    dpp::message m = item_search_result_msg(query);
    m.set_flags(dpp::m_ephemeral);
    ev.reply(dpp::ir_channel_message_with_source, cm(m));
    return true;
}
