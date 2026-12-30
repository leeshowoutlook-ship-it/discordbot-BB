#include "types.h"
#include "chips.h"
#include "maple.h"
#include "handler_decls.h"
#include <cstdio>
#include <deque>

// ─── 野外首領擊殺紀錄（!擊殺紀錄）──────────────────────────────────────────────
// 每次有人成功擊殺就記一筆：時間、在哪個伺服器按的、誰、哪隻、第幾位、掉了什麼。只留最近 WB_KILL_LOG_MAX 筆。
struct WbKillLogEntry {
    time_t t = 0; std::string region; uint64_t guild = 0, uid = 0; int place = 0, max_winners = 0; std::string drops;
};
static std::deque<WbKillLogEntry> g_wb_kill_log; // 受 data_mutex 保護
static const std::string WB_KILL_LOG_FILE = "maple_wb_kill_log.json";
static const size_t WB_KILL_LOG_MAX = 3000;

static void save_wb_kill_log() {
    nlohmann::json arr = nlohmann::json::array();
    { std::lock_guard<std::mutex> lk(data_mutex);
      for (auto& e : g_wb_kill_log)
          arr.push_back({{"t", (int64_t)e.t}, {"region", e.region}, {"guild", std::to_string(e.guild)},
                         {"uid", std::to_string(e.uid)}, {"place", e.place}, {"max", e.max_winners}, {"drops", e.drops}}); }
    std::lock_guard<std::mutex> io_lk(io_mutex);
    atomic_write(WB_KILL_LOG_FILE, arr.dump(1));
}
static void load_wb_kill_log() {
    std::ifstream f(WB_KILL_LOG_FILE);
    if (!f.is_open()) return;
    try {
        nlohmann::json arr; f >> arr;
        std::lock_guard<std::mutex> lk(data_mutex);
        g_wb_kill_log.clear();
        for (auto& v : arr) {
            WbKillLogEntry e;
            e.t = (time_t)v.value("t", (int64_t)0);
            e.region = v.value("region", std::string());
            try { e.guild = std::stoull(v.value("guild", std::string("0"))); } catch (...) {}
            try { e.uid   = std::stoull(v.value("uid",   std::string("0"))); } catch (...) {}
            e.place = v.value("place", 0); e.max_winners = v.value("max", 0);
            e.drops = v.value("drops", std::string());
            g_wb_kill_log.push_back(e);
        }
    } catch (...) {}
}

// ─── 野王圖鑑：每隻首領「掉過的東西」──────────────────────────────────────────────
// key＝首領基本地區 key（全服／本伺服器版共用），value＝掉過的 scroll/item key。受 data_mutex 保護。
static std::map<std::string, std::set<std::string>> g_wb_seen_drops;
static const std::string WB_SEEN_DROPS_FILE = "maple_wb_seen_drops.json";

static std::string maple_wb_drop_key_name(const std::string& key) {
    if (const MapleScrollDef* sd = maple_find_scroll(key)) return sd->name;
    if (const MapleItemDef* it = maple_find_item(key)) return it->name;
    return key;
}
static void save_wb_seen_drops() {
    nlohmann::json j = nlohmann::json::object();
    { std::lock_guard<std::mutex> lk(data_mutex);
      for (auto& [r, s] : g_wb_seen_drops) j[r] = std::vector<std::string>(s.begin(), s.end()); }
    std::lock_guard<std::mutex> io_lk(io_mutex);
    atomic_write(WB_SEEN_DROPS_FILE, j.dump(1));
}
// 檔案不存在時，從擊殺紀錄（存的是道具名稱）反查回 key 補建一次
static void load_wb_seen_drops() {
    std::ifstream f(WB_SEEN_DROPS_FILE);
    if (f.is_open()) {
        try {
            nlohmann::json j; f >> j;
            std::lock_guard<std::mutex> lk(data_mutex);
            g_wb_seen_drops.clear();
            for (auto& [r, arr] : j.items()) for (auto& k : arr) g_wb_seen_drops[r].insert(k.get<std::string>());
        } catch (...) {}
        return;
    }
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& e : g_wb_kill_log) {
            if (e.drops.empty()) continue;
            std::string base = maple_wb_base_key(e.region);
            const MapleWbRegionDef* r = maple_find_wb_region(base);
            if (!r) continue;
            // drops 格式：「名稱 ×1、名稱 ×1」→ 拆成一項一項，名稱要完全相同才算（避免「雙刀」配到「夜梟雙刀」這種）
            std::set<std::string> got;
            const std::string SEP = "、";
            size_t pos = 0;
            while (pos <= e.drops.size()) {
                size_t nx = e.drops.find(SEP, pos);
                std::string tok = e.drops.substr(pos, nx == std::string::npos ? std::string::npos : nx - pos);
                size_t x = tok.rfind(" ×");
                if (x != std::string::npos) tok = tok.substr(0, x);
                if (!tok.empty()) got.insert(tok);
                if (nx == std::string::npos) break;
                pos = nx + SEP.size();
            }
            for (auto& d : r->boss.drops) for (auto& k : d.set)
                if (got.count(maple_wb_drop_key_name(k))) g_wb_seen_drops[base].insert(k);
        }
    }
    save_wb_seen_drops();
}

static const int MAPLE_WB_DEX_PAGE_SIZE = 5;
static dpp::message make_maple_wb_dex_msg(dpp::snowflake uid, int page) {
    std::string uid_s = std::to_string((uint64_t)uid);
    int total = (int)MAPLE_WB_REGIONS.size();
    int pages = std::max(1, (total + MAPLE_WB_DEX_PAGE_SIZE - 1) / MAPLE_WB_DEX_PAGE_SIZE);
    page = std::max(0, std::min(page, pages - 1));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x8E, 0x44, 0xAD));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## 📖 野王圖鑑\n掉落物只列出曾經有人打出來過的。　第 **"
                     + std::to_string(page + 1) + "/" + std::to_string(pages) + "** 頁"));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator).set_spacing(dpp::sep_small).set_divider(true));

    std::string body;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (int i = page * MAPLE_WB_DEX_PAGE_SIZE; i < std::min(total, (page + 1) * MAPLE_WB_DEX_PAGE_SIZE); i++) {
            auto& r = MAPLE_WB_REGIONS[i];
            std::string respawn_text = (r.respawn_min_lo == r.respawn_min_hi)
                ? std::to_string(r.respawn_min_lo)
                : std::to_string(r.respawn_min_lo) + "~" + std::to_string(r.respawn_min_hi);
            body += "### " + r.boss.name + "\n📍 " + r.name + "　Lv. **" + std::to_string(r.suggested_level)
                  + "**　❤️ HP **" + std::to_string(r.boss.hp) + "**　🔄重生間隔 **" + respawn_text + " 分鐘**\n";
            // 依掉落表順序列出掉過的
            std::vector<std::string> names;
            auto sit = g_wb_seen_drops.find(r.key);
            if (sit != g_wb_seen_drops.end())
                for (auto& d : r.boss.drops) for (auto& k : d.set)
                    if (sit->second.count(k)) {
                        std::string n = maple_wb_drop_key_name(k);
                        if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
                    }
            std::string list;
            for (auto& n : names) list += (list.empty() ? "" : "、") + n;
            body += "🎁 " + (list.empty() ? std::string("（還沒有人打出掉落物）") : list) + "\n\n";
        }
    }
    if (body.size() > 3900) body = body.substr(0, 3900) + "…";
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(body));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button).set_label("◀ 上一頁")
        .set_id("maple_wbdex_" + uid_s + "_" + std::to_string(page - 1)).set_style(dpp::cos_secondary).set_disabled(page <= 0));
    row.add_component(dpp::component().set_type(dpp::cot_button).set_label("▶ 下一頁")
        .set_id("maple_wbdex_" + uid_s + "_" + std::to_string(page + 1)).set_style(dpp::cos_secondary).set_disabled(page >= pages - 1));
    row.add_component(dpp::component().set_type(dpp::cot_button).set_label("↩ 野外首領")
        .set_id("maple_wbrefresh_" + uid_s + "_0").set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// !擊殺紀錄 畫面：只看最近 12 小時，最新的在最上面，每頁 WB_KLOG_PAGE_SIZE 筆，可以翻頁。
// 翻頁按鈕 maple_wbklog_<page>_<keyword>（keyword 可以是空的）
static const int    WB_KLOG_PAGE_SIZE = 8;
static const time_t WB_KLOG_WINDOW    = 12 * 3600;
dpp::message maple_wb_kill_log_msg(const std::string& keyword, int page) {
    time_t now = time(nullptr);
    std::vector<WbKillLogEntry> rows;
    { std::lock_guard<std::mutex> lk(data_mutex);
      for (auto it = g_wb_kill_log.rbegin(); it != g_wb_kill_log.rend(); ++it) {
          if (now - it->t > WB_KLOG_WINDOW) break; // 依時間順序存，超過 12 小時後面都更舊
          if (!keyword.empty()) {
              const MapleWbRegionDef* r = maple_find_wb_region(maple_wb_base_key(it->region));
              bool hit = r && (r->boss.name.find(keyword) != std::string::npos || r->name.find(keyword) != std::string::npos);
              if (!hit) continue;
          }
          rows.push_back(*it);
      } }
    int total = (int)rows.size();
    int pages = std::max(1, (total + WB_KLOG_PAGE_SIZE - 1) / WB_KLOG_PAGE_SIZE);
    page = std::max(0, std::min(page, pages - 1));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.set_allowed_mentions(false, false, false, false, {}, {}); // 列出玩家但不要 tag 到人
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE6, 0x7E, 0x22));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(
        "## 📜 野外首領擊殺紀錄" + (keyword.empty() ? std::string() : "（" + keyword + "）")
        + "\n最近 12 小時共 **" + std::to_string(total) + "** 筆　第 **" + std::to_string(page + 1) + "/" + std::to_string(pages) + "** 頁"));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator).set_spacing(dpp::sep_small).set_divider(true));

    std::string body;
    for (int i = page * WB_KLOG_PAGE_SIZE; i < std::min(total, (page + 1) * WB_KLOG_PAGE_SIZE); i++) {
        auto& e = rows[i];
        const MapleWbRegionDef* r = maple_find_wb_region(maple_wb_base_key(e.region));
        std::string gname = "未知伺服器";
        if (dpp::guild* g = dpp::find_guild(dpp::snowflake(e.guild))) gname = g->name;
        else if (e.guild) gname = std::to_string(e.guild);
        bool local = maple_wb_scope_guild(e.region) != 0;
        std::string ts = std::to_string((int64_t)e.t);
        body += "**" + (r ? r->boss.name : e.region) + "**　" + (local ? "🏠 本服" : "🌐 全服")
              + "　第 " + std::to_string(e.place) + "/" + std::to_string(e.max_winners) + " 位\n"
              + "🕐 <t:" + ts + ":t>（<t:" + ts + ":R>）　👤 <@" + std::to_string(e.uid) + ">\n"
              + "📍 " + gname + (r ? "　🗺️ " + r->name : std::string()) + "\n"
              + "🎁 " + (e.drops.empty() ? std::string("沒有掉落") : e.drops) + "\n\n";
    }
    if (body.empty()) body = "最近 12 小時沒有擊殺紀錄。";
    if (body.size() > 3700) body = body.substr(0, 3700) + "…";
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(body));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button).set_label("◀ 上一頁")
        .set_id("maple_wbklog_" + std::to_string(page - 1) + "_" + keyword).set_style(dpp::cos_secondary).set_disabled(page <= 0));
    row.add_component(dpp::component().set_type(dpp::cot_button).set_label("🔄 重新整理")
        .set_id("maple_wbklog_" + std::to_string(page) + "_" + keyword).set_style(dpp::cos_primary));
    row.add_component(dpp::component().set_type(dpp::cot_button).set_label("▶ 下一頁")
        .set_id("maple_wbklog_" + std::to_string(page + 1) + "_" + keyword).set_style(dpp::cos_secondary).set_disabled(page >= pages - 1));
    msg.add_component_v2(row);
    return msg;
}

// （舊版純文字，保留給其他地方呼叫）keyword 比對首領名／地區名（空＝全部），最新的在最上面，最多 limit 筆
std::string maple_wb_kill_log_text(const std::string& keyword, int limit) {
    std::vector<WbKillLogEntry> rows;
    size_t total_match = 0;
    { std::lock_guard<std::mutex> lk(data_mutex);
      for (auto it = g_wb_kill_log.rbegin(); it != g_wb_kill_log.rend(); ++it) {
          const MapleWbRegionDef* r = maple_find_wb_region(maple_wb_base_key(it->region));
          if (!keyword.empty()) {
              bool hit = r && (r->boss.name.find(keyword) != std::string::npos || r->name.find(keyword) != std::string::npos);
              if (!hit) continue;
          }
          total_match++;
          if ((int)rows.size() < limit) rows.push_back(*it);
      } }
    std::string head = "## 📜 野外首領擊殺紀錄" + (keyword.empty() ? std::string() : "（" + keyword + "）")
                     + "\n共 " + std::to_string(total_match) + " 筆，顯示最新 " + std::to_string(rows.size()) + " 筆\n";
    if (rows.empty()) return head + "（沒有紀錄）";
    std::string body;
    for (auto& e : rows) {
        const MapleWbRegionDef* r = maple_find_wb_region(maple_wb_base_key(e.region));
        std::string gname = "未知伺服器";
        if (dpp::guild* g = dpp::find_guild(dpp::snowflake(e.guild))) gname = g->name;
        else if (e.guild) gname = std::to_string(e.guild);
        bool local = maple_wb_scope_guild(e.region) != 0;
        std::string line = "<t:" + std::to_string((int64_t)e.t) + ":f>　**" + (r ? r->boss.name : e.region) + "**"
            + (r ? "（" + r->name + "）" : std::string()) + (local ? "🏠本服" : "🌐全服")
            + "\n　<@" + std::to_string(e.uid) + ">　第 " + std::to_string(e.place) + "/" + std::to_string(e.max_winners)
            + " 位　📍" + gname;
        if (!e.drops.empty()) line += "\n　-# 掉落：" + e.drops;
        line += "\n";
        if (head.size() + body.size() + line.size() > 1950) break;
        body += line;
    }
    return head + body;
}

void load_maple_all_data() {
    load_wb_kill_log();
    load_wb_seen_drops(); // 要在擊殺紀錄之後（第一次會從擊殺紀錄補建）
    load_maple_data();
    load_maple_wb_state();
    load_maple_raid_rooms();
    load_maple_exp_event();
    load_maple_personal_exp();
    load_maple_drop_event();
    load_maple_faction_state();
}

void maple_save_exp_event() { save_maple_exp_event(); }
void maple_save_personal_exp() { save_maple_personal_exp(); }
void maple_save_drop_event() { save_maple_drop_event(); }

// 換下一場活動、或手動提前結束前呼叫：把目前這場（如果真的曾經生效過）存進歷史，
// until 夾到「現在」避免超出實際生效時間；同時順手清掉超過30天的舊紀錄。呼叫前需持有 data_mutex。
void maple_exp_event_archive_current() {
    time_t now = time(nullptr);
    if (maple_exp_event.mult > 1.0 && maple_exp_event.start > 0) {
        time_t until = std::min(maple_exp_event.until, now);
        if (until > maple_exp_event.start)
            maple_exp_event_history.push_back({maple_exp_event.mult, maple_exp_event.start, until, maple_exp_event.tiers});
    }
    const time_t MAX_AGE = 30 * 86400;
    maple_exp_event_history.erase(
        std::remove_if(maple_exp_event_history.begin(), maple_exp_event_history.end(),
                        [&](const MapleExpEventWindow& w) { return w.until < now - MAX_AGE; }),
        maple_exp_event_history.end());
}

std::string maple_admin_give_exp(dpp::snowflake uid, int64_t amount) {
    if (amount == 0) return "";
    int level_ups = 0, new_level = 0;
    int64_t new_exp = 0, deducted = 0;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        if (amount < 0) {
            // 扣除：只扣目前這一級已累積的經驗，最低到 0，不會降級
            auto it = maple_data.find(uid);
            if (it == maple_data.end()) return "（這位玩家還沒有養成角色，沒有扣除）";
            deducted = std::min(-amount, it->second.exp);
            it->second.exp -= deducted;
            new_level = it->second.level;
            new_exp   = it->second.exp;
        } else {
            auto& c = maple_data[uid];
            level_ups = maple_apply_exp(c, amount); // 內部已經會處理陣營經驗（升每一級 +N），不用再呼叫一次
            new_level = c.level;
            new_exp   = c.exp;
        }
    }
    save_maple_data();
    if (level_ups > 0) save_maple_faction_state();
    std::string msg = "Lv." + std::to_string(new_level) + "，剩餘經驗 " + std::to_string(new_exp);
    if (level_ups > 0) msg += "（升了 **" + std::to_string(level_ups) + "** 級）";
    if (amount < 0) {
        msg = "實際扣除 **" + std::to_string(deducted) + "**，" + msg;
        if (deducted < -amount) msg += "（已扣到 0，不會降級）";
    }
    return msg;
}

// ─── 交易輔助（讓 !交易／/交易 支援楓之谷卷軸、裝備、強化實例與瘋幣）──────────────
// 純裝備（沒點過卷軸）：這裡的 mv_item_info/mv_is_item_key/mv_locked_has_item/mv_locked_transfer_item
// 負責，一樣要放在背包（未穿在身上）才能交易。
// 強化過的裝備（點過卷軸）：另外一套（mv_resolve_enh_item/mv_locked_has_enh_item/
// mv_locked_transfer_enh_item，往下看「強化裝備交易」區塊），因為每件強化實例有自己的加成，
// 不是靠數量計數，需要用交易用臨時ID（見 types.h 的 MV_ENH_TRADE_ID_BASE）指定是哪一件。

// 道具 key 對應到角色身上的哪個背包欄位：卷軸／野王寶箱／裝備
static std::map<std::string,int>& mv_bucket(MapleCharacter& c, const std::string& key) {
    if (maple_find_scroll(key)) return c.scrolls;
    if (maple_find_box(key))    return c.boxes;
    return c.equipment;
}

bool mv_item_info(int id, std::string& key_out, std::string& name_out) {
    if (const MapleScrollDef* s = maple_find_scroll_by_id(id)) {
        key_out = s->key; name_out = s->name; return true;
    }
    if (const MapleBoxDef* b = maple_find_box_by_id(id)) {
        key_out = b->key; name_out = b->name; return true;
    }
    if (const MapleItemDef* it = maple_find_item_by_id(id)) {
        if (!it->sellable) return false;            // 新手木劍等不可交易
        key_out = it->key; name_out = it->name; return true;
    }
    return false;
}
std::string mv_item_category(const std::string& key) {
    if (maple_find_scroll(key)) return "scroll";
    if (maple_find_box(key)) return "item";
    if (!maple_skill_book_item_target(key).first.empty()) return "book";
    if (const MapleItemDef* it = maple_find_item(key)) return it->slot == "material" ? "other" : "eq"; // 養成的雜物／材料（方塊濃縮液、象徵、膠囊等）歸「其他」
    return "";
}
bool mv_is_item_key(const std::string& key) {
    if (maple_find_scroll(key)) return true;
    if (maple_find_box(key)) return true;
    const MapleItemDef* it = maple_find_item(key);
    return it && it->sellable;
}

// 只算背包裡「純裝備」的份數（強化過的裝備走 mv_locked_has_enh_item，不是這個函式管）。
bool mv_locked_has_item(dpp::snowflake uid, const std::string& key, int64_t qty) {
    auto it = maple_data.find(uid);
    if (it == maple_data.end()) return false;
    auto& m = mv_bucket(it->second, key);
    auto mit = m.find(key);
    return mit != m.end() && mit->second >= qty;
}
bool mv_has_item(dpp::snowflake uid, const std::string& key, int64_t qty) {
    std::lock_guard<std::mutex> lk(data_mutex);
    return mv_locked_has_item(uid, key, qty);
}
void mv_locked_transfer_item(dpp::snowflake from, dpp::snowflake to, const std::string& key, int64_t qty) {
    auto& fm = mv_bucket(maple_data[from], key);
    auto& tm = mv_bucket(maple_data[to], key);
    fm[key] -= qty;
    if (fm[key] <= 0) fm.erase(key);
    tm[key] += qty;
}
int64_t mv_locked_get_coins(dpp::snowflake uid) {
    auto it = maple_data.find(uid);
    return it == maple_data.end() ? 0 : it->second.coins;
}
int64_t mv_get_coins(dpp::snowflake uid) {
    std::lock_guard<std::mutex> lk(data_mutex);
    return mv_locked_get_coins(uid);
}
void mv_locked_add_coins(dpp::snowflake uid, int64_t delta) {
    maple_data[uid].coins += delta;
    if (maple_data[uid].coins < 0) maple_data[uid].coins = 0;
}
void mv_save_data() { save_maple_data(); }

// ─── 強化裝備交易 ──────────────────────────────────────────────────────────────
// 共用：這個強化實例目前能不能交易（存在／沒穿在身上／底子本身可交易），呼叫前需持有 data_mutex。
// 可以的話把顯示名稱（含強化徽章與加成文字）填進 name_out，回傳該實例指標；不行回傳 nullptr。
static const MapleEnhItem* mv_enh_tradeable_locked(MapleCharacter& c, int enh_id, std::string* name_out = nullptr) {
    MapleEnhItem* e = maple_find_enh(c, enh_id);
    if (!e) return nullptr;
    if (maple_enh_is_equipped(c, enh_id)) return nullptr; // 穿在身上要先卸下才能交易，跟純裝備規則一致
    const MapleItemDef* def = maple_find_item(e->base_key);
    if (!def || !def->sellable) return nullptr; // 新手木劍等不可交易的底子，強化版也一樣不行
    if (name_out) {
        *name_out = def->name + maple_enh_badge(*e, def->slot);
        if (maple_enh_has_bonus(*e)) *name_out += "（" + maple_enh_bonus_text(*e) + "）";
    }
    return e;
}

bool mv_locked_has_enh_item(dpp::snowflake uid, int enh_id) {
    auto it = maple_data.find(uid);
    if (it == maple_data.end()) return false;
    return mv_enh_tradeable_locked(it->second, enh_id) != nullptr;
}

// 呼叫前必須持有 data_mutex（trade 執行流程在同一個鎖裡面驗證時用這個版本，避免重複上鎖死鎖）
bool mv_locked_resolve_enh_item(dpp::snowflake owner_uid, int enh_id, std::string& key_out, std::string& name_out) {
    auto it = maple_data.find(owner_uid);
    if (it == maple_data.end()) return false;
    std::string name;
    if (!mv_enh_tradeable_locked(it->second, enh_id, &name)) return false;
    key_out  = "mvenh:" + std::to_string(enh_id);
    name_out = name;
    return true;
}
bool mv_resolve_enh_item(dpp::snowflake owner_uid, int enh_id, std::string& key_out, std::string& name_out) {
    std::lock_guard<std::mutex> lk(data_mutex);
    return mv_locked_resolve_enh_item(owner_uid, enh_id, key_out, name_out);
}

// 轉移一件強化實例：從 from 的 enh_items 移除，用 to 的 enh_next_id 重新編號後加進 to 的 enh_items。
// 呼叫前必須持有 data_mutex。呼叫前應該已經用 mv_locked_has_enh_item 確認過存在且未裝備中。
void mv_locked_transfer_enh_item(dpp::snowflake from, dpp::snowflake to, int enh_id) {
    auto fit = maple_data.find(from);
    if (fit == maple_data.end()) return;
    auto& fvec = fit->second.enh_items;
    for (size_t i = 0; i < fvec.size(); i++) {
        if (fvec[i].id != enh_id) continue;
        MapleEnhItem moved = fvec[i];
        fvec.erase(fvec.begin() + i);
        auto& tc = maple_data[to];
        moved.id = tc.enh_next_id++;
        tc.enh_items.push_back(moved);
        break;
    }
}

// ─── 強化實例存檔格式（楓之谷存檔、拍賣行共用）──────────────────────────────────
nlohmann::json mv_enh_to_json(const MapleEnhItem& e) {
    return {{"id", e.id}, {"base_key", e.base_key},
            {"add_primary", e.add_primary}, {"add_secondary", e.add_secondary},
            {"add_atk", e.add_atk}, {"enh_count", e.enh_count},
            {"slots_used", e.slots_used},
            {"add_str", e.add_str}, {"add_dex", e.add_dex},
            {"add_int", e.add_int}, {"add_luk", e.add_luk},
            {"curse_shield", e.curse_shield},
            {"pot_grade", e.pot_grade},
            {"pot1_type", e.pot1_type}, {"pot1_value", e.pot1_value}, {"pot1_sub", e.pot1_sub}, {"pot1_locked", e.pot1_locked},
            {"pot2_type", e.pot2_type}, {"pot2_value", e.pot2_value}, {"pot2_sub", e.pot2_sub}, {"pot2_locked", e.pot2_locked},
            {"pot3_type", e.pot3_type}, {"pot3_value", e.pot3_value}, {"pot3_sub", e.pot3_sub}, {"pot3_locked", e.pot3_locked}};
}
MapleEnhItem mv_enh_from_json(const nlohmann::json& ej) {
    MapleEnhItem e;
    e.id            = ej.value("id", 0);
    e.base_key      = ej.value("base_key", std::string());
    e.add_primary   = ej.value("add_primary", 0);
    e.add_secondary = ej.value("add_secondary", 0);
    e.add_atk       = ej.value("add_atk", 0);
    e.enh_count     = ej.value("enh_count", 0);
    e.slots_used    = ej.value("slots_used", 0);
    e.add_str       = ej.value("add_str", 0);
    e.add_dex       = ej.value("add_dex", 0);
    e.add_int       = ej.value("add_int", 0);
    e.add_luk       = ej.value("add_luk", 0);
    e.curse_shield  = ej.value("curse_shield", false);
    e.pot_grade     = ej.value("pot_grade", 0);
    e.pot1_type     = ej.value("pot1_type", -1);
    e.pot1_value    = ej.value("pot1_value", 0.0);
    e.pot1_sub      = ej.value("pot1_sub", 0);
    e.pot1_locked   = ej.value("pot1_locked", false);
    e.pot2_type     = ej.value("pot2_type", -1);
    e.pot2_value    = ej.value("pot2_value", 0.0);
    e.pot2_sub      = ej.value("pot2_sub", 0);
    e.pot2_locked   = ej.value("pot2_locked", false);
    e.pot3_type     = ej.value("pot3_type", -1);
    e.pot3_value    = ej.value("pot3_value", 0.0);
    e.pot3_sub      = ej.value("pot3_sub", 0);
    e.pot3_locked   = ej.value("pot3_locked", false);
    return e;
}

// ─── 拍賣行：強化裝備託管 ───────────────────────────────────────────────────────
// 掛售強化裝備時，整件實例（含卷軸加成、潛能）從賣家身上拿出來，存在拍賣訂單裡；
// 成交給買家、取消／到期退回賣家時，再用 mv_locked_put_enh_item 放回去（重新編號）。呼叫前都要持有 data_mutex。
bool mv_locked_take_enh_item(dpp::snowflake uid, int enh_id, MapleEnhItem& out) {
    auto it = maple_data.find(uid);
    if (it == maple_data.end()) return false;
    if (!mv_enh_tradeable_locked(it->second, enh_id)) return false;
    auto& vec = it->second.enh_items;
    for (size_t i = 0; i < vec.size(); i++) {
        if (vec[i].id != enh_id) continue;
        out = vec[i];
        vec.erase(vec.begin() + i);
        return true;
    }
    return false;
}
void mv_locked_put_enh_item(dpp::snowflake uid, MapleEnhItem e) {
    auto& c = maple_data[uid];
    e.id = c.enh_next_id++;
    c.enh_items.push_back(e);
}

// 拍賣行顯示用：強化裝備的名稱（底子名＋強化徽章）與底子的道具ID
std::string mv_enh_display_name(const MapleEnhItem& e) {
    const MapleItemDef* def = maple_find_item(e.base_key);
    if (!def) return e.base_key;
    return def->name + maple_enh_badge(e, def->slot);
}
int mv_enh_base_item_id(const MapleEnhItem& e) {
    const MapleItemDef* def = maple_find_item(e.base_key);
    return def ? def->item_id : 0;
}
// 拍賣行顯示用：楓之谷道具的素質說明。enh 不是 nullptr 時，另外附上卷軸強化與潛能。
// 找不到（不是楓之谷道具）回傳空字串。
std::string mv_item_detail_text(const std::string& key, const MapleEnhItem* enh) {
    std::string base_key = enh ? enh->base_key : key;
    if (const MapleItemDef* it = maple_find_item(base_key)) {
        std::string t = maple_item_stat_text(*it);
        while (!t.empty() && t[0] == '\n') t.erase(0, 1);
        if (t.rfind("　", 0) == 0) t.erase(0, std::string("　").size());
        if (enh && maple_enh_has_bonus(*enh)) t += "\n強化：" + maple_enh_bonus_text(*enh);
        return t;
    }
    if (const MapleScrollDef* sc = maple_find_scroll(key)) {
        std::string t = "成功率 " + std::to_string(sc->rate) + "%　適用：" + sc->applies_to;
        if (sc->atk_bonus)       t += "　攻擊力+" + std::to_string(sc->atk_bonus);
        if (sc->primary_bonus)   t += "　主屬性+" + std::to_string(sc->primary_bonus);
        if (sc->secondary_bonus) t += "　副屬性+" + std::to_string(sc->secondary_bonus);
        if (sc->str_bonus)       t += "　力量+" + std::to_string(sc->str_bonus);
        if (sc->dex_bonus)       t += "　敏捷+" + std::to_string(sc->dex_bonus);
        if (sc->int_bonus)       t += "　智力+" + std::to_string(sc->int_bonus);
        if (sc->luk_bonus)       t += "　幸運+" + std::to_string(sc->luk_bonus);
        if (sc->explode_pct)     t += "　失敗時 " + std::to_string(sc->explode_pct) + "% 爆裝";
        return t;
    }
    return "";
}

// 管理員給道具用：接受道具ID（數字）或 key 字串，找楓之谷卷軸／裝備
bool mv_resolve_item(const std::string& raw, std::string& key_out, std::string& name_out) {
    try {
        int id = std::stoi(raw);
        if (mv_item_info(id, key_out, name_out)) return true;
    } catch (...) {}
    if (const MapleScrollDef* s = maple_find_scroll(raw)) { key_out = s->key; name_out = s->name; return true; }
    if (const MapleBoxDef* b = maple_find_box(raw))       { key_out = b->key; name_out = b->name; return true; }
    if (const MapleItemDef* it = maple_find_item(raw)) {
        if (!it->sellable) return false;
        key_out = it->key; name_out = it->name; return true;
    }
    return false;
}
// 管理員給道具用：直接給予（不扣除任何人），qty 可為負（沒收，下限0）；回傳實際變動量。呼叫前需持有 data_mutex。
int64_t mv_locked_give_item(dpp::snowflake uid, const std::string& key, int64_t qty) {
    auto& m = mv_bucket(maple_data[uid], key);
    int64_t before = m.count(key) ? m[key] : 0;
    int64_t after = before + qty;
    if (after < 0) after = 0;
    if (after <= 0) m.erase(key); else m[key] = after;
    return after - before;
}

std::vector<MvOwnedItem> mv_list_owned_items(dpp::snowflake uid) {
    std::vector<MvOwnedItem> out;
    std::lock_guard<std::mutex> lk(data_mutex);
    auto it = maple_data.find(uid);
    if (it == maple_data.end()) return out;
    for (auto& [key, qty] : it->second.scrolls) {
        if (qty <= 0) continue;
        if (auto* s = maple_find_scroll(key)) out.push_back({key, s->name, s->item_id, qty});
    }
    for (auto& [key, qty] : it->second.equipment) {
        if (qty <= 0) continue;
        if (auto* i = maple_find_item(key)) out.push_back({key, i->name, i->item_id, qty});
    }
    for (auto& [key, qty] : it->second.boxes) {
        if (qty <= 0) continue;
        if (auto* b = maple_find_box(key)) out.push_back({key, b->name, b->item_id, qty});
    }
    for (auto& e : it->second.enh_items) {
        std::string name;
        if (!mv_enh_tradeable_locked(it->second, e.id, &name)) continue; // 穿在身上的不會出現在這份清單
        out.push_back({"mvenh:" + std::to_string(e.id), name, mv_enh_trade_id(e.id), 1});
    }
    return out;
}

static std::string maple_display_name(const dpp::user& user, const std::string& nick) {
    return nick.empty() ? user.username : nick;
}

// ─── Message (!養成) ────────────────────────────────────────────────────────

void handle_maple_message(const dpp::message_create_t& ev, const std::string& content, dpp::snowflake uid, dpp::snowflake ch) {
    if (content == "!養成") {
        std::string dn = maple_display_name(ev.msg.author, ev.msg.member.get_nickname());
        std::string av = ev.msg.author.get_avatar_url();
        dpp::message m = make_maple_home_msg(uid, dn, av);
        m.channel_id = ch;
        g_bot->message_create(cm(m));
        return;
    }
}

// ─── Slash (/養成, /growth) ──────────────────────────────────────────────────

void handle_maple_slash(const dpp::slashcommand_t& ev, const std::string& cmd_name, dpp::snowflake uid, dpp::snowflake ch) {
    (void)cmd_name; (void)ch;
    dpp::user user = ev.command.get_issuing_user();
    std::string dn = maple_display_name(user, ev.command.member.get_nickname());
    std::string av = user.get_avatar_url();
    ev.reply(dpp::ir_channel_message_with_source, cm(make_maple_home_msg(uid, dn, av)));
}

// ─── Buttons ─────────────────────────────────────────────────────────────────

// 冒險結算（呼叫前需持有 data_mutex）
struct MapleAdvSettleResult {
    int64_t exp_gain = 0, coin_gain = 0, secs = 0, faction_exp_gained = 0;
    int level_ups = 0;
    std::string region_name, faction_name;
    std::string bonus_drop; // 長時間冒險額外掉落的道具名稱（空＝沒有）
};
static MapleAdvSettleResult maple_adv_settle_locked(MapleCharacter& c) {
    MapleAdvSettleResult r;
    const MapleAdvRegionDef* region = maple_find_adv_region(c.adv_region);
    r.region_name = region ? region->name : c.adv_region;
    maple_adv_progress(c, r.exp_gain, r.coin_gain, r.secs);
    c.coins += r.coin_gain;
    r.level_ups = maple_apply_exp(c, r.exp_gain);
    // 長時間冒險掉落：這一趟冒險滿 long_drop_secs 才結算的人額外拿 1 個
    if (region && !region->long_drop_key.empty() && r.secs >= region->long_drop_secs)
        if (const MapleItemDef* ld = maple_find_item(region->long_drop_key)) {
            c.equipment[region->long_drop_key]++;
            r.bonus_drop = ld->name;
        }
    // 技能書掉落：時數只算整數小時（分鐘捨去）×每小時機率%；全部骰完，中的全部收集起來，最後再從中隨機抽一本
    // （不是依序骰到第一個中的就停，這樣每本機率才是真的獨立、不會因為排在表格前面而吃到不成比例的優勢）
    if (region && r.bonus_drop.empty() && !region->book_drops.empty()) {
        int64_t hours = r.secs / 3600;
        if (hours > 0) {
            std::vector<std::string> hits;
            for (auto& [item_key, pct_per_hour] : region->book_drops) {
                double chance = hours * pct_per_hour;
                if (chance > 0 && std::uniform_real_distribution<double>(0.0, 100.0)(maple_wb_rng()) < chance)
                    hits.push_back(item_key);
            }
            if (!hits.empty()) {
                const std::string& item_key = hits[std::uniform_int_distribution<size_t>(0, hits.size() - 1)(maple_wb_rng())];
                if (const MapleItemDef* bi = maple_find_item(item_key)) {
                    c.equipment[item_key]++;
                    r.bonus_drop = bi->name;
                }
            }
        }
    }
    // 每升一級陣營+該等級經驗，這裡算出這次總共加了多少（等差級數）方便顯示
    if (r.level_ups > 0 && !c.faction_key.empty()) {
        r.faction_exp_gained = (int64_t)r.level_ups * (2 * c.level - r.level_ups + 1) / 2;
        const MapleFactionDef* fd = maple_find_faction(c.faction_key);
        r.faction_name = fd ? fd->name : c.faction_key;
    }
    c.adv_region.clear();
    c.adv_started_at = 0;
    return r;
}

// 冒險中被擋下的操作：記住原本按的按鈕，玩家確認結束冒險後直接執行（只存在記憶體，重開就失效）
static std::mutex g_maple_adv_endfor_mtx;
static std::map<uint64_t, std::string> g_maple_adv_endfor;

static void handle_maple_button_impl(const dpp::button_click_t& ev, const std::string& cid) {
    dpp::user user = ev.command.get_issuing_user();
    dpp::snowflake uid = user.id;
    std::string dn = maple_display_name(user, ev.command.member.get_nickname());
    std::string av = user.get_avatar_url();

    // 擊殺紀錄翻頁（只有 bot 擁有者能按）：maple_wbklog_<page>_<keyword>
    if (cid.rfind("maple_wbklog_", 0) == 0) {
        if (cfg.notify_user_id.empty() || std::to_string((uint64_t)uid) != cfg.notify_user_id) {
            ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral)));
            return;
        }
        std::string rest = cid.substr(std::string("maple_wbklog_").size());
        size_t sep = rest.find('_');
        int page = 0;
        try { page = std::stoi(rest.substr(0, sep)); } catch (...) {}
        std::string kw = sep == std::string::npos ? std::string() : rest.substr(sep + 1);
        ev.reply(dpp::ir_update_message, cm(maple_wb_kill_log_msg(kw, page)));
        return;
    }

    auto check_owner = [&](const std::string& prefix) -> bool {
        dpp::snowflake owner(std::stoull(cid.substr(prefix.size())));
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral)));
            return false;
        }
        return true;
    };

    // 冒險中不能做的事 → 改成詢問「要結束冒險並 XXX 嗎？」（不要在這之前鎖 g_maple_adv_endfor_mtx）
    auto ask_end_adv = [&](const MapleCharacter& c, const std::string& action) {
        {
            std::lock_guard<std::mutex> lk(g_maple_adv_endfor_mtx);
            g_maple_adv_endfor[(uint64_t)uid] = cid;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_adv_endfor_msg(uid, c, action)));
    };

    if (cid.rfind("maple_advendfor_", 0) == 0) {
        if (!check_owner("maple_advendfor_")) return;
        std::string next;
        {
            std::lock_guard<std::mutex> lk(g_maple_adv_endfor_mtx);
            auto it = g_maple_adv_endfor.find((uint64_t)uid);
            if (it != g_maple_adv_endfor.end()) { next = it->second; g_maple_adv_endfor.erase(it); }
        }
        if (next.empty() || next.rfind("maple_", 0) != 0 || next.rfind("maple_advendfor_", 0) == 0) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這個詢問已經過期了，請重新操作一次。").set_flags(dpp::m_ephemeral))); return;
        }
        bool settled = false;
        MapleAdvSettleResult r;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (maple_is_adventuring(c)) { r = maple_adv_settle_locked(c); settled = true; }
        }
        if (settled) {
            save_maple_data();
            if (r.level_ups > 0) save_maple_faction_state();
        }
        handle_maple_button_impl(ev, next); // 冒險已結束，直接執行原本想做的事
        return;
    }

    if (cid.rfind("maple_home_", 0) == 0) {
        if (!check_owner("maple_home_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_home_msg(uid, dn, av)));
        return;
    }

    if (cid.rfind("maple_calc_", 0) == 0) {
        if (!check_owner("maple_calc_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_calc_msg(uid)));
        return;
    }

    if (cid.rfind("maple_ap_", 0) == 0) {
        if (!check_owner("maple_ap_")) return;
        MapleCharacter c0 = maple_get_or_create(uid);
        if (maple_is_adventuring(c0)) { ask_end_adv(c0, "調整能力值"); return; }
        if (!maple_ap_unlocked(c0)) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 尚未點滿「能力值自由」，還不能使用！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_ap_msg(uid)));
        return;
    }

    if (cid.rfind("maple_eq_", 0) == 0) {
        if (!check_owner("maple_eq_")) return;
        MapleCharacter c0 = maple_get_or_create(uid);
        if (maple_is_adventuring(c0)) { ask_end_adv(c0, "調整裝備"); return; }
        if (!maple_equip_unlocked(c0)) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 尚未點滿「換裝自由」，還不能使用！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_equip_msg(uid)));
        return;
    }

    if (cid.rfind("maple_adv_", 0) == 0) {
        if (!check_owner("maple_adv_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_adventure_msg(uid)));
        return;
    }

    if (cid.rfind("maple_advopen_", 0) == 0) {
        std::string rest = cid.substr(14);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string region_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_adv_preview_msg(uid, region_key)));
        return;
    }

    if (cid.rfind("maple_advstart_", 0) == 0) {
        std::string rest = cid.substr(15);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string region_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        const MapleAdvRegionDef* region = maple_find_adv_region(region_key);
        if (!region || !region->open) return;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (maple_is_adventuring(c)) { ask_end_adv(c, "前往新地區冒險"); return; }
            if (maple_is_wb_fighting(c)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 正在挑戰野外首領，無法同時出發冒險！").set_flags(dpp::m_ephemeral))); return;
            }
            if (!c.raid_room_id.empty() && maple_find_raid_room(c.raid_room_id)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 正在突襲首領房間裡，無法同時出發冒險！").set_flags(dpp::m_ephemeral))); return;
            }
            c.adv_region = region_key;
            c.adv_started_at = time(nullptr);
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_adv_status_msg(uid)));
        return;
    }

    if (cid.rfind("maple_advstatus_", 0) == 0) {
        if (!check_owner("maple_advstatus_")) return;
        if (!maple_is_adventuring(maple_get_or_create(uid))) {
            ev.reply(dpp::ir_update_message, cm(make_maple_adv_region_list_msg(uid))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_adv_status_msg(uid)));
        return;
    }

    if (cid.rfind("maple_advsettle_", 0) == 0) {
        if (!check_owner("maple_advsettle_")) return;
        MapleAdvSettleResult r;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (!maple_is_adventuring(c)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 目前沒有進行中的冒險！").set_flags(dpp::m_ephemeral))); return;
            }
            r = maple_adv_settle_locked(c);
        }
        save_maple_data();
        if (r.level_ups > 0) save_maple_faction_state();
        ev.reply(dpp::ir_update_message, cm(make_maple_adv_settle_msg(uid, r.region_name, r.exp_gain, r.coin_gain, r.secs,
                                                                    r.level_ups, r.faction_name, r.faction_exp_gained, r.bonus_drop)));
        return;
    }

    if (cid.rfind("maple_advcancel_", 0) == 0) {
        if (!check_owner("maple_advcancel_")) return;
        if (!maple_is_adventuring(maple_get_or_create(uid))) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 目前沒有進行中的冒險！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_adv_cancel_confirm_msg(uid)));
        return;
    }

    if (cid.rfind("maple_advcancelok_", 0) == 0) {
        if (!check_owner("maple_advcancelok_")) return;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (!maple_is_adventuring(c)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 目前沒有進行中的冒險！").set_flags(dpp::m_ephemeral))); return;
            }
            c.adv_region.clear();
            c.adv_started_at = 0;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_adv_region_list_msg(uid)));
        return;
    }

    // ── 野外首領 ─────────────────────────────────────────────────────────
    if (cid.rfind("maple_wb_", 0) == 0) {
        if (!check_owner("maple_wb_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_wb_msg(uid)));
        return;
    }

    if (cid.rfind("maple_wbrefresh_", 0) == 0) {
        if (!check_owner("maple_wbrefresh_")) return;
        // maple_wbrefresh_<uid>_<page>（舊按鈕沒有頁碼就是第 1 頁）
        int page = 0;
        std::string rest = cid.substr(std::string("maple_wbrefresh_").size());
        size_t psep = rest.find('_');
        if (psep != std::string::npos) { try { page = std::stoi(rest.substr(psep + 1)); } catch (...) {} }
        ev.reply(dpp::ir_update_message, cm(make_maple_wb_region_list_msg(uid, page)));
        return;
    }

    // maple_wbdex_<uid>_<page>：野王圖鑑
    if (cid.rfind("maple_wbdex_", 0) == 0) {
        if (!check_owner("maple_wbdex_")) return;
        int page = 0;
        std::string rest = cid.substr(std::string("maple_wbdex_").size());
        size_t psep = rest.find('_');
        if (psep != std::string::npos) { try { page = std::stoi(rest.substr(psep + 1)); } catch (...) {} }
        ev.reply(dpp::ir_update_message, cm(make_maple_wb_dex_msg(uid, page)));
        return;
    }

    // maple_wbsrv_<uid>_<page>：本伺服器野外首領列表（看的是按下按鈕的這個伺服器）
    if (cid.rfind("maple_wbsrv_", 0) == 0) {
        if (!check_owner("maple_wbsrv_")) return;
        uint64_t gid = (uint64_t)ev.command.guild_id;
        if (!gid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 本伺服器首領只能在伺服器頻道裡使用。").set_flags(dpp::m_ephemeral))); return;
        }
        int page = 0;
        std::string rest = cid.substr(std::string("maple_wbsrv_").size());
        size_t psep = rest.find('_');
        if (psep != std::string::npos) { try { page = std::stoi(rest.substr(psep + 1)); } catch (...) {} }
        ev.reply(dpp::ir_update_message, cm(make_maple_wb_region_list_msg(uid, page, gid)));
        return;
    }

    if (cid.rfind("maple_ambush_", 0) == 0) {
        if (!check_owner("maple_ambush_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_ambush_msg(uid)));
        return;
    }

    // ── 突襲首領：選王／房間列表 ─────────────────────────────────────────────
    if (cid.rfind("maple_raidsel_", 0) == 0) {
        std::string rest = cid.substr(14);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string boss_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_room_list_msg(uid, boss_key)));
        return;
    }

    // maple_raidcreate_<uid>_<boss>：一般房；maple_raidcreate3_<uid>_<boss>：三人模式房（只有支援的首領）
    if (cid.rfind("maple_raidcreate_", 0) == 0 || cid.rfind("maple_raidcreate3_", 0) == 0) {
        const bool trio = cid.rfind("maple_raidcreate3_", 0) == 0;
        std::string rest = cid.substr(trio ? 18 : 17);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string boss_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        const MapleRaidBossDef* boss = maple_find_raid_boss(boss_key);
        if (!boss || !maple_raid_boss_open(*boss)) return;
        if (trio && !maple_raid_boss_has_trio(boss_key)) return;
        std::string room_id;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (!c.raid_room_id.empty() && maple_find_raid_room(c.raid_room_id)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 你已經在一個房間裡了！").set_flags(dpp::m_ephemeral))); return;
            }
            if (maple_is_adventuring(c)) { ask_end_adv(c, "開突襲房間"); return; }
            if (maple_is_wb_fighting(c)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 挑戰野外首領中無法開房間！").set_flags(dpp::m_ephemeral))); return;
            }
            if (c.level < boss->min_level) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 挑戰 " + boss->name + " 需要等級 " + std::to_string(boss->min_level) + " 以上！")
                        .set_flags(dpp::m_ephemeral))); return;
            }
            maple_raid_week_reset_if_needed(c);
            const bool unlimited = maple_raid_unlimited(uid);
            if (!unlimited && !maple_raid_week_has_attempt(c)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 本週的突襲首領次數已經用完了！（" + std::to_string(maple_raid_week_used(c))
                        + "/" + std::to_string(maple_raid_week_allowed(c)) + "，可以去特殊商店花瘋幣買額外次數）")
                        .set_flags(dpp::m_ephemeral))); return;
            }
            room_id = "r" + std::to_string(maple_raid_room_seq++);
            MapleRaidRoom room;
            room.id = room_id;
            room.boss_key = boss_key;
            room.leader_uid = uid;
            room.trio_mode = trio;
            room.channel_id = ev.command.channel_id;
            room.members.push_back({uid, dn, !unlimited || maple_raid_week_has_attempt(c)});
            room.created_at = time(nullptr);
            maple_raid_rooms[room_id] = room;
            c.raid_room_id = room_id;
        }
        save_maple_raid_rooms();
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_lobby_msg(uid, room_id)));
        return;
    }

    if (cid.rfind("maple_raidjoin_", 0) == 0) {
        std::string rest = cid.substr(15);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            maple_raid_week_reset_if_needed(c);
            const MapleRaidBossDef* boss = room ? maple_find_raid_boss(room->boss_key) : nullptr;
            if (!room || room->state != "waiting") err = "這間房間已經不能加入了。";
            else if (!c.raid_room_id.empty() && maple_find_raid_room(c.raid_room_id)) err = "你已經在一個房間裡了！";
            else if (maple_is_adventuring(c)) { ask_end_adv(c, "加入突襲房間"); return; }
            else if (maple_is_wb_fighting(c)) err = "挑戰野外首領中無法加入房間！";
            else if ((int)room->members.size() >= maple_raid_room_cap(*room) - (room->has_companion ? 1 : 0)) err = "這間房間已經滿了。";
            else if (boss && c.level < boss->min_level)
                err = "挑戰 " + boss->name + " 需要等級 " + std::to_string(boss->min_level) + " 以上！";
            else if (!maple_raid_unlimited(uid) && !maple_raid_week_has_attempt(c))
                err = "本週的突襲首領次數已經用完了！（" + std::to_string(maple_raid_week_used(c))
                    + "/" + std::to_string(maple_raid_week_allowed(c)) + "，可以去特殊商店花瘋幣買額外次數）";
            else {
                room->members.push_back({uid, dn, !maple_raid_unlimited(uid) || maple_raid_week_has_attempt(c)});
                c.raid_room_id = room_id;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_raid_rooms();
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_lobby_msg(uid, room_id)));
        return;
    }

    if (cid.rfind("maple_raidlobby_", 0) == 0) {
        std::string rest = cid.substr(16);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_lobby_msg(uid, room_id)));
        return;
    }

    // maple_raidclaim_<uid>_<room>：不限次數的玩家切換「這場領獎／只幫打」（只在招募中可以改）
    if (cid.rfind("maple_raidclaim_", 0) == 0) {
        std::string rest = cid.substr(16);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err;
        bool changed = false;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            auto& c = maple_data[uid];
            maple_raid_week_reset_if_needed(c);
            MapleRaidMember* me = nullptr;
            if (room) for (auto& m : room->members) if (m.uid == uid) me = &m;
            if (!maple_raid_unlimited(uid)) err = "你不能切換這個設定。";
            else if (!room || !me) err = "你不在這間房間裡。";
            else if (room->state != "waiting") err = "已經開始討伐，不能再更改了。";
            else if (!me->claim && !maple_raid_week_has_attempt(c)) err = "本週的領獎次數已經用完了！可以去特殊商店花瘋幣買額外次數。";
            else { me->claim = !me->claim; changed = true; }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        if (changed) save_maple_raid_rooms();
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_lobby_msg(uid, room_id)));
        return;
    }

    if (cid.rfind("maple_raidleave_", 0) == 0) {
        std::string rest = cid.substr(16);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            if (room && room->state == "waiting" && !maple_raid_room_is_leader(*room, uid)) {
                room->members.erase(std::remove_if(room->members.begin(), room->members.end(),
                    [&](const MapleRaidMember& m) { return m.uid == uid; }), room->members.end());
                maple_data[uid].raid_room_id.clear();
            }
        }
        save_maple_raid_rooms();
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_boss_list_msg(uid)));
        return;
    }

    if (cid.rfind("maple_raiddisband_", 0) == 0) {
        std::string rest = cid.substr(18);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            if (room && maple_raid_room_is_leader(*room, uid) && room->state == "waiting") {
                for (auto& m : room->members) maple_data[m.uid].raid_room_id.clear();
                maple_raid_rooms.erase(room_id);
            }
        }
        save_maple_raid_rooms();
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_boss_list_msg(uid)));
        return;
    }

    // ── maple_raidquitok_ / maple_raidquitcancel_：先檢查這兩個，避免被下面的 maple_raidquit_ 誤吃 ──
    if (cid.rfind("maple_raidquitok_", 0) == 0) {
        std::string rest = cid.substr(17);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        bool ok = false;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            if (room && maple_raid_room_is_leader(*room, uid) && room->state == "fighting") {
                for (auto& m : room->members) maple_data[m.uid].raid_room_id.clear();
                maple_raid_rooms.erase(room_id);
                ok = true;
            }
        }
        if (!ok) {
            ev.reply(dpp::ir_update_message, cm(dpp::message("❌ 這場討伐已經結束了！").set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_raid_rooms();
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(dpp::message("✅ 已放棄討伐。").set_flags(dpp::m_ephemeral)));
        return;
    }
    if (cid.rfind("maple_raidquitcancel_", 0) == 0) {
        ev.reply(dpp::ir_update_message, cm(dpp::message("❌ 已取消。").set_flags(dpp::m_ephemeral)));
        return;
    }

    // ── maple_raidquit_：隊長請求放棄討伐 → 顯示確認視窗 ───────────────────────
    if (cid.rfind("maple_raidquit_", 0) == 0) {
        std::string rest = cid.substr(15);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            if (!room || room->state != "fighting") {
                ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 找不到這場討伐！").set_flags(dpp::m_ephemeral))); return;
            }
            if (!maple_raid_room_is_leader(*room, uid)) {
                ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 只有隊長可以放棄討伐！").set_flags(dpp::m_ephemeral))); return;
            }
        }
        ev.reply(dpp::ir_channel_message_with_source, cm(make_maple_raid_quit_confirm_msg(uid, room_id)));
        return;
    }

    if (cid.rfind("maple_raidkickopen_", 0) == 0) {
        std::string rest = cid.substr(19);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_kick_pick_msg(uid, room_id)));
        return;
    }

    if (cid.rfind("maple_raidkickdo_", 0) == 0) {
        std::string rest = cid.substr(17);
        size_t sep1 = rest.find('_');
        if (sep1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep1)));
        std::string rest2 = rest.substr(sep1 + 1);
        size_t sep2 = rest2.rfind('_');
        if (sep2 == std::string::npos) return;
        std::string room_id = rest2.substr(0, sep2);
        dpp::snowflake target(std::stoull(rest2.substr(sep2 + 1)));
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            if (room && maple_raid_room_is_leader(*room, uid) && room->state == "waiting" && target != uid) {
                room->members.erase(std::remove_if(room->members.begin(), room->members.end(),
                    [&](const MapleRaidMember& m) { return m.uid == target; }), room->members.end());
                maple_data[target].raid_room_id.clear();
            }
        }
        save_maple_raid_rooms();
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_kick_pick_msg(uid, room_id)));
        return;
    }

    if (cid.rfind("maple_raidstart_", 0) == 0) {
        std::string rest = cid.substr(16);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            if (!room || !maple_raid_room_is_leader(*room, uid)) err = "找不到房間或你不是隊長。";
            else if (room->state != "waiting") err = "這場討伐已經開始了。";
            else {
                double dps = maple_raid_team_total_dps_locked(*room);
                room->team_dps_x100 = (int64_t)llround(dps * 100.0);
                room->accum_secs = 0;
                room->resume_at  = time(nullptr);
                room->checkin_turn = 0; // 輪流指定簽到：從隊長（members[0]）開始輪
                room->accum_dmg = 0.0;
                room->dmg_mult_x10 = 10;
                room->checkin_pending.clear();
                room->guess_active = false;
                room->guess_note.clear();
                const MapleRaidBossDef* boss = maple_find_raid_boss(room->boss_key);
                room->next_guess_secs = (boss && boss->guess_game) ? MAPLE_RAID_GUESS_INTERVAL_SEC : 0;
                room->state = "fighting";
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_raid_rooms();
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_status_msg(uid, room_id)));
        return;
    }

    if (cid.rfind("maple_raidbuff_", 0) == 0) {
        std::string rest = cid.substr(15);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        std::string room_id = rest.substr(sep + 1);
        ev.reply(dpp::ir_channel_message_with_source, cm(make_maple_raid_buff_detail_msg(room_id)));
        return;
    }

    if (cid.rfind("maple_raidstatus_", 0) == 0) {
        std::string rest = cid.substr(17);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        dpp::message m = make_maple_raid_status_msg(uid, room_id);
        save_maple_raid_rooms(); // 上面那次呼叫可能觸發了自動暫停或擊敗判定，存一下
        ev.reply(dpp::ir_update_message, cm(m));
        return;
    }

    if (cid.rfind("maple_raidroulette_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_raidroulette_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_roulette_msg(uid, room_id)));
        return;
    }

    if (cid.rfind("maple_raidrlfire_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_raidrlfire_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            if (room && room->rd_active && room->rd_uid == uid && room->rd_player_turn) {
                MapleRdFireResult res = maple_raid_rd_player_fire_locked(*room);
                if (res == RD_PLAYER_HIT) {
                    maple_raid_rd_handle_player_loss_locked(*room);
                } else if (res == RD_FORCED_PASS) {
                    room->rd_log.push_back("⚠️ 這發規則上不能自己開，強制過");
                    maple_raid_rd_end_player_turn_locked(*room);
                }
                if (!room->rd_active && room->checkin_pending.empty() && room->fullcheckin_pending.empty() && !room->guess_active)
                    room->resume_at = time(nullptr);
            }
        }
        save_maple_raid_rooms();
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_roulette_msg(uid, room_id)));
        return;
    }

    if (cid.rfind("maple_raidrlcall_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_raidrlcall_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            bool member = false;
            if (room) for (auto& m : room->members) if (m.uid == uid) member = true;
            if (room && member) maple_raid_rd_call_next_locked(*room);
        }
        save_maple_raid_rooms();
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_roulette_msg(uid, room_id)));
        return;
    }

    if (cid.rfind("maple_raidrlpass_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_raidrlpass_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            if (room && room->rd_active && room->rd_uid == uid && room->rd_player_turn && room->rd_shots_this_turn >= 1) {
                maple_raid_rd_end_player_turn_locked(*room);
                if (!room->rd_active && room->checkin_pending.empty() && room->fullcheckin_pending.empty() && !room->guess_active)
                    room->resume_at = time(nullptr);
            }
        }
        save_maple_raid_rooms();
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_roulette_msg(uid, room_id)));
        return;
    }

    // 輪盤對決「作弊！」：這一發改打炎魔（有子彈直接獲勝），每場對決一次，用完可以正常過
    if (cid.rfind("maple_raidrlcheat_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_raidrlcheat_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            if (room && room->rd_uid == uid && maple_raid_rd_cheat_locked(*room)) {
                if (!room->rd_active && room->checkin_pending.empty() && room->fullcheckin_pending.empty() && !room->guess_active)
                    room->resume_at = time(nullptr);
            }
        }
        save_maple_raid_rooms();
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_roulette_msg(uid, room_id)));
        return;
    }

    if (cid.rfind("maple_raidcheckin_", 0) == 0) {
        std::string rest = cid.substr(18);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            if (!room || room->state != "fighting" || room->resume_at > 0 || !maple_raid_room_has_member(*room, uid)) {
                // 房間不存在／沒在暫停中／不是隊員：靜默忽略，讓畫面刷新即可
            } else if (!maple_raid_can_checkin(*room, maple_find_raid_boss(room->boss_key), uid)) {
                err = "現在還沒輪到你簽到，換其他隊員試試。";
            } else {
                maple_raid_do_checkin_locked(*room, uid, time(nullptr));
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_raid_rooms();
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_status_msg(uid, room_id)));
        return;
    }

    // 猜數字：被指定的人按下後跳出輸入框（結果在 handle_maple_modal 處理）
    if (cid.rfind("maple_raidguess_", 0) == 0) {
        std::string rest = cid.substr(16);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        int tries = 0;
        bool ok = false;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            if (room && room->state == "fighting" && room->guess_active && room->guess_uid == uid) {
                ok = true; tries = (int)room->guess_history.size();
            }
        }
        if (!ok) {
            ev.reply(dpp::ir_update_message, cm(make_maple_raid_status_msg(uid, room_id))); return;
        }
        dpp::interaction_modal_response modal("maple_raidguessm_" + std::to_string((uint64_t)uid) + "_" + room_id, "猜數字（幾A幾B）");
        modal.add_component(dpp::component().set_type(dpp::cot_text)
            .set_label("4 個不重複數字（第 " + std::to_string(tries + 1)
                       + "/" + std::to_string(MAPLE_RAID_GUESS_MAX_TRIES) + " 次）")
            .set_id("guess").set_text_style(dpp::text_short)
            .set_min_length(4).set_max_length(4).set_placeholder("例如 0123"));
        ev.dialog(modal);
        return;
    }

    if (cid.rfind("maple_raidsettle_", 0) == 0) {
        std::string rest = cid.substr(17);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err, summary, boss_name;
        dpp::snowflake announce_ch = 0;
        std::vector<dpp::snowflake> member_uids; // 公告頻道發送失敗時，備援私訊每個隊員用
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            if (!room || !maple_raid_room_is_leader(*room, uid)) { err = "找不到房間或你不是隊長。"; }
            else {
                const MapleRaidBossDef* boss = maple_find_raid_boss(room->boss_key);
                int64_t hp = maple_raid_room_hp(*room, boss);
                int64_t dealt = maple_raid_damage_dealt_locked(*room, time(nullptr));
                if (dealt < hp) { err = "首領還沒被擊敗。"; }
                else {
                    boss_name = boss ? boss->name : room->boss_key;
                    announce_ch = room->channel_id;
                    for (auto& m : room->members) member_uids.push_back(m.uid);
                    std::mt19937& rng = maple_wb_rng();
                    summary = "## 🏆 " + boss_name + " 討伐成功！\n";
                    for (auto& m : room->members) {
                        auto& c = maple_data[m.uid];
                        maple_raid_week_reset_if_needed(c);
                        // 不限次數的玩家：沒勾領獎、或次數已經用完＝只幫打，什麼都拿不到也不扣次數
                        if (maple_raid_unlimited(m.uid) && (!m.claim || !maple_raid_week_has_attempt(c))) {
                            summary += "**" + m.display_name + "**：只幫打，沒有獎勵\n";
                            c.raid_room_id.clear();
                            continue;
                        }
                        c.raid_week_used++;
                        int64_t exp_gain = boss ? boss->exp : 0;
                        int64_t coin_gain = boss ? std::uniform_int_distribution<int64_t>(boss->coin_min, boss->coin_max)(rng) : 0;
                        c.coins += coin_gain;
                        c.monsters_defeated++;
                        int level_ups = maple_apply_exp(c, exp_gain);
                        if (boss && boss->faction_exp > 0) maple_faction_apply_exp(c.faction_key, boss->faction_exp);
                        std::vector<std::string> drops;
                        if (boss) {
                            for (auto& d : boss->drops) {
                                if (d.set.empty()) continue;
                                if (std::uniform_int_distribution<int>(0, 999)(rng) >= d.per_mille) continue;
                                const std::string& key = d.set.size() == 1 ? d.set[0]
                                    : d.set[std::uniform_int_distribution<int>(0, (int)d.set.size() - 1)(rng)];
                                int qty = d.qty_max > d.qty_min
                                    ? std::uniform_int_distribution<int>(d.qty_min, d.qty_max)(rng) : std::max(1, d.qty_min);
                                std::string qs = qty > 1 ? " ×" + std::to_string(qty) : "";
                                if (const MapleScrollDef* sd = maple_find_scroll(key)) { c.scrolls[key] += qty; drops.push_back(sd->name + qs); }
                                else if (const MapleItemDef* it = maple_find_item(key)) { c.equipment[key] += qty; drops.push_back(it->name + qs); }
                            }
                            c.raid_clears[boss->key]++;
                        }
                        summary += "**" + m.display_name + "**：+" + std::to_string(exp_gain) + " EXP、+"
                                 + std::to_string(coin_gain) + " 瘋幣" + (level_ups > 0 ? "（升級！）" : "");
                        if (boss && boss->faction_exp > 0 && !c.faction_key.empty()) {
                            const MapleFactionDef* fd = maple_find_faction(c.faction_key);
                            summary += "、陣營「" + (fd ? fd->name : c.faction_key) + "」+" + std::to_string(boss->faction_exp) + " 經驗";
                        }
                        if (!drops.empty()) {
                            summary += "\n　掉落：";
                            for (size_t i = 0; i < drops.size(); i++) summary += (i ? "、" : "") + drops[i];
                        }
                        summary += "\n";
                        c.raid_room_id.clear();
                    }
                    maple_raid_rooms.erase(room_id);
                }
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_raid_rooms();
        save_maple_data();
        save_maple_faction_state();
        dpp::message result;
        result.set_content(summary);
        if (announce_ch) result.channel_id = announce_ch;
        ev.reply(dpp::ir_update_message, cm(make_maple_ambush_msg(uid)));
        if (announce_ch) {
            g_bot->message_create(cm(result), [announce_ch, summary, member_uids](const dpp::confirmation_callback_t& cb) {
                if (cb.is_error()) {
                    auto err = cb.get_error();
                    fprintf(stderr, "[突襲結算] 公告發送失敗 ch=%llu http=%d code=%d msg=%s，改私訊每位隊員\n",
                        (unsigned long long)(uint64_t)announce_ch, cb.http_info.status, err.code, err.message.c_str());
                    fflush(stderr);
                    // 頻道發送失敗（權限／討論串被封存等），改私訊每個隊員，確保獎勵結果不會完全沒人看到
                    for (auto mu : member_uids) {
                        dpp::message dm(summary);
                        g_bot->direct_message_create(cm(mu), cm(dm));
                    }
                }
            });
        }
        return;
    }

    if (cid.rfind("maple_faction_", 0) == 0) {
        if (!check_owner("maple_faction_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_msg(uid)));
        return;
    }

    if (cid.rfind("maple_factionpick_", 0) == 0) {
        if (!check_owner("maple_factionpick_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_pick_msg(uid, (uint64_t)ev.command.guild_id)));
        return;
    }

    if (cid.rfind("maple_factionjoin_", 0) == 0) {
        std::string rest = cid.substr(18);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string fkey = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        if (!maple_find_faction(fkey)) return;
        if (!maple_faction_allowed_in_guild(fkey, (uint64_t)ev.command.guild_id)) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這個伺服器不能加入這個陣營。").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (c.faction_key == fkey) { err = "你已經在這個陣營了。"; }
            else {
                bool switching = !c.faction_key.empty();
                int64_t cost = switching ? (MAPLE_FACTION_JOIN_FEE + MAPLE_FACTION_LEAVE_FEE) : MAPLE_FACTION_JOIN_FEE;
                if (c.coins < cost) err = "瘋幣不足！";
                else {
                    c.coins -= cost;
                    c.faction_key = fkey;
                }
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_msg(uid)));
        return;
    }

    if (cid.rfind("maple_factionleaveconfirm_", 0) == 0) {
        if (!check_owner("maple_factionleaveconfirm_")) return;
        MapleCharacter c = maple_get_or_create(uid);
        if (c.faction_key.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 你目前沒有加入任何陣營！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_leave_confirm_msg(uid)));
        return;
    }

    if (cid.rfind("maple_factionleaveok_", 0) == 0) {
        if (!check_owner("maple_factionleaveok_")) return;
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (c.faction_key.empty()) err = "你目前沒有加入任何陣營！";
            else if (c.coins < MAPLE_FACTION_LEAVE_FEE) err = "瘋幣不足！";
            else {
                c.coins -= MAPLE_FACTION_LEAVE_FEE;
                c.faction_key.clear(); // 陣營本身的等級/經驗是全服共用，退出不影響
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_msg(uid)));
        return;
    }

    if (cid.rfind("maple_factionmembers_", 0) == 0) {
        if (!check_owner("maple_factionmembers_")) return;
        std::string rest = cid.substr(std::string("maple_factionmembers_").size());
        size_t sep = rest.find('_');
        int page = 0;
        if (sep != std::string::npos) { try { page = std::stoi(rest.substr(sep + 1)); } catch (...) {} }
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_members_msg(uid, page)));
        return;
    }

    if (cid.rfind("maple_factionbuff_", 0) == 0) {
        if (!check_owner("maple_factionbuff_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_buff_msg(uid)));
        return;
    }

    if (cid.rfind("maple_factiondonate_", 0) == 0) {
        if (!check_owner("maple_factiondonate_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_donate_msg(uid)));
        return;
    }

    if (cid.rfind("maple_factiondonateok_", 0) == 0) {
        if (!check_owner("maple_factiondonateok_")) return;
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            maple_faction_donate_week_reset_if_needed(c);
            if (c.faction_key.empty()) err = "你目前沒有加入任何陣營！";
            else if (maple_faction_donate_used_this_week(c)) err = "本週已經捐贈過了！";
            else if (c.coins < MAPLE_FACTION_DONATE_COST) err = "瘋幣不足！";
            else {
                c.coins -= MAPLE_FACTION_DONATE_COST;
                c.faction_donate_week_used++;
                maple_faction_apply_exp(c.faction_key, MAPLE_FACTION_DONATE_EXP);
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_update_message, cm(make_maple_faction_donate_msg(uid, "❌ " + err)));
            return;
        }
        save_maple_data();
        save_maple_faction_state();
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_donate_msg(uid, "✅ 捐贈成功！陣營 +" + std::to_string(MAPLE_FACTION_DONATE_EXP) + " 經驗")));
        return;
    }

    if (cid.rfind("maple_factionoverview_", 0) == 0) {
        if (!check_owner("maple_factionoverview_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_overview_msg(uid)));
        return;
    }

    if (cid.rfind("maple_factioncommander_", 0) == 0) {
        if (!check_owner("maple_factioncommander_")) return;
        std::string rest = cid.substr(std::string("maple_factioncommander_").size());
        size_t sep = rest.find('_');
        int page = 0;
        if (sep != std::string::npos) { try { page = std::stoi(rest.substr(sep + 1)); } catch (...) {} }
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_commander_msg(uid, page)));
        return;
    }

    if (cid.rfind("maple_factionvote_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_factionvote_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        dpp::snowflake target(std::stoull(rest.substr(sep + 1)));
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            auto tit = maple_data.find(target);
            if (c.faction_key.empty()) err = "你目前沒有加入任何陣營！";
            else if (tit == maple_data.end() || tit->second.faction_key != c.faction_key) err = "對方不是你陣營裡的成員。";
            else c.faction_vote_for = target;
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_update_message, cm(make_maple_faction_commander_msg(uid, 0, "❌ " + err)));
            return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_commander_msg(uid, 0, "✅ 已投票")));
        return;
    }

    if (cid.rfind("maple_factionptsadd_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_factionptsadd_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string type = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (c.faction_key.empty()) err = "你目前沒有加入任何陣營！";
            else if (maple_faction_commander_locked(c.faction_key) != uid) err = "只有統帥可以分配陣營技能點。";
            else {
                MapleFactionState& st = maple_faction_state[c.faction_key];
                int* pts = type == "atk" ? &st.atk_pts : type == "exp" ? &st.exp_pts : type == "coin" ? &st.coin_pts : nullptr;
                if (maple_faction_unspent_pts(st) <= 0) err = "沒有剩餘的陣營技能點了。";
                else if (!pts) err = "未知的類型。";
                else if (*pts >= MAPLE_FACTION_MAX_PTS) err = "這一項最多只能分配 " + std::to_string(MAPLE_FACTION_MAX_PTS) + " 點。";
                else (*pts)++;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_update_message, cm(make_maple_faction_commander_msg(uid, 0, "❌ " + err)));
            return;
        }
        save_maple_faction_state();
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_commander_msg(uid, 0, "✅ 已分配 1 點")));
        return;
    }

    if (cid.rfind("maple_factionptssub_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_factionptssub_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string type = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (c.faction_key.empty()) err = "你目前沒有加入任何陣營！";
            else if (maple_faction_commander_locked(c.faction_key) != uid) err = "只有統帥可以分配陣營技能點。";
            else {
                MapleFactionState& st = maple_faction_state[c.faction_key];
                int* pts = type == "atk" ? &st.atk_pts : type == "exp" ? &st.exp_pts : type == "coin" ? &st.coin_pts : nullptr;
                if (!pts) err = "未知的類型。";
                else if (*pts <= 0) err = "這一項已經是 0 點了。";
                else (*pts)--;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_update_message, cm(make_maple_faction_commander_msg(uid, 0, "❌ " + err)));
            return;
        }
        save_maple_faction_state();
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_commander_msg(uid, 0, "✅ 已收回 1 點")));
        return;
    }

    // 統帥輸入分配：跳出輸入框，三項直接填數字（預填目前的分配）
    if (cid.rfind("maple_factionptsinput_", 0) == 0) {
        if (!check_owner("maple_factionptsinput_")) return;
        MapleFactionState st; bool ok = false;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (!c.faction_key.empty() && maple_faction_commander_locked(c.faction_key) == uid) {
                st = maple_faction_state_of(c.faction_key); ok = true;
            }
        }
        if (!ok) {
            ev.reply(dpp::ir_update_message, cm(make_maple_faction_commander_msg(uid, 0, "❌ 只有統帥可以分配陣營技能點。")));
            return;
        }
        dpp::interaction_modal_response modal("maple_factionptsm_" + std::to_string((uint64_t)uid),
                                              "分配陣營技能點（共 " + std::to_string(st.level) + " 點）");
        // Discord 規定一行只能放一個輸入框，所以每個欄位之間換行（最後一個後面不能再多一個空行）
        auto field = [&](const std::string& id, const std::string& label, int cur) {
            modal.add_component(dpp::component().set_type(dpp::cot_text)
                .set_label(label).set_id(id).set_text_style(dpp::text_short)
                .set_min_length(1).set_max_length(4).set_default_value(std::to_string(cur)));
        };
        field("atk",  "⚔️ 武器攻擊力（每點 +1）", st.atk_pts);
        modal.add_row();
        field("exp",  "📈 經驗加成（每點 +1%）",  st.exp_pts);
        modal.add_row();
        field("coin", "🪙 瘋幣加成（每點 +1%）",  st.coin_pts);
        ev.dialog(modal);
        return;
    }

    if (cid.rfind("maple_factionptsreset_", 0) == 0) {
        if (!check_owner("maple_factionptsreset_")) return;
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (c.faction_key.empty()) err = "你目前沒有加入任何陣營！";
            else if (maple_faction_commander_locked(c.faction_key) != uid) err = "只有統帥可以分配陣營技能點。";
            else {
                MapleFactionState& st = maple_faction_state[c.faction_key];
                st.atk_pts = 0; st.exp_pts = 0; st.coin_pts = 0;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_update_message, cm(make_maple_faction_commander_msg(uid, 0, "❌ " + err)));
            return;
        }
        save_maple_faction_state();
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_commander_msg(uid, 0, "✅ 已重置陣營技能點")));
        return;
    }

    // maple_nmexplore_<uid>_<group_key>：探索型隱藏王入口，隨機抽群組底下某一個隱藏頻道、花1分鐘，
    // 時間到才能看那一邊有沒有邪惡的氣息（夜市徒步區、克雷塞爾莊園共用這一套）
    if (cid.rfind("maple_nmexplore_", 0) == 0) {
        if (!check_owner("maple_nmexplore_")) return;
        std::string rest = cid.substr(std::string("maple_nmexplore_").size());
        size_t sep = rest.find('_');
        std::string group_key = (sep != std::string::npos) ? rest.substr(sep + 1) : "night_market";
        uint64_t scope_gid = maple_wb_scope_guild(group_key);   // 本伺服器版：group_key 後面接 @伺服器ID
        group_key = maple_wb_base_key(group_key);
        const MapleWbExploreGroup* group = maple_wb_explore_group_by_key(group_key);
        if (!group || group->region_keys.empty()) return;
        if (scope_gid && scope_gid != (uint64_t)ev.command.guild_id) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這是別的伺服器的首領，只有在那個伺服器裡才能挑戰。").set_flags(dpp::m_ephemeral))); return;
        }
        time_t now = time(nullptr);
        std::string err;
        bool already = false;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            bool any_up = false;
            for (auto& rk : group->region_keys) if (maple_wb_is_up_locked(maple_wb_scoped_key(rk, scope_gid), now)) { any_up = true; break; }
            if (c.nm_explore_until > 0) already = true;
            else if (!any_up) err = group->label + "目前很平靜，所有首領都已經被討伐了，等重生後再來探索吧！";
            else if (maple_is_adventuring(c)) { ask_end_adv(c, "探索" + group->label); return; }
            else if (maple_is_wb_fighting(c)) err = "已經在挑戰野外首領了！";
            else if (!c.raid_room_id.empty() && maple_find_raid_room(c.raid_room_id)) err = "正在突襲首領房間裡，無法探索！";
            else {
                int idx = std::uniform_int_distribution<int>(0, (int)group->region_keys.size() - 1)(maple_wb_rng());
                c.nm_explore_region = maple_wb_scoped_key(group->region_keys[idx], scope_gid);
                c.nm_explore_until  = now + 60;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        if (!already) save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_nm_status_msg(uid)));
        return;
    }

    // maple_nmcheck_<uid>：查看夜市探索結果（還沒到時間就只是重新顯示倒數）
    if (cid.rfind("maple_nmcheck_", 0) == 0) {
        if (!check_owner("maple_nmcheck_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_nm_status_msg(uid)));
        return;
    }

    // maple_nmexit_<uid>：放棄這次夜市探索結果（不管有沒有氣息），回到野外首領列表
    if (cid.rfind("maple_nmexit_", 0) == 0) {
        if (!check_owner("maple_nmexit_")) return;
        uint64_t scope_gid = 0;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            scope_gid = maple_wb_scope_guild(c.nm_explore_region);
            c.nm_explore_until = 0;
            c.nm_explore_region.clear();
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_wb_region_list_msg(uid, 0, scope_gid)));
        return;
    }

    if (cid.rfind("maple_wbopen_", 0) == 0) {
        std::string rest = cid.substr(13);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string region_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        const MapleWbRegionDef* region = maple_find_wb_region(region_key);
        if (!region || !region->open) return;
        uint64_t scope_gid = maple_wb_scope_guild(region_key);
        if (scope_gid && scope_gid != (uint64_t)ev.command.guild_id) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這是別的伺服器的首領，只有在那個伺服器裡才能挑戰。").set_flags(dpp::m_ephemeral))); return;
        }
        time_t now = time(nullptr);
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            bool up_now = maple_wb_is_up_locked(region_key, now);
            if (!up_now) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 首領已經被討伐，還沒重生！").set_flags(dpp::m_ephemeral))); return;
            }
            auto& c = maple_data[uid];
            if (maple_is_adventuring(c)) { ask_end_adv(c, "挑戰野外首領"); return; }
            if (maple_is_wb_fighting(c)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 已經在挑戰野外首領了！").set_flags(dpp::m_ephemeral))); return;
            }
            if (!c.raid_room_id.empty() && maple_find_raid_room(c.raid_room_id)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 正在突襲首領房間裡，無法挑戰野外首領！").set_flags(dpp::m_ephemeral))); return;
            }
            // 隱藏王（夜市／克雷塞爾莊園）：必須是這次探索抽到的那一邊、而且1分鐘探索已經結束，
            // 不能拿以前探索結果訊息上的舊「戰鬥」按鈕直接開打
            if (region->hidden_in_list
                && (c.nm_explore_until <= 0 || now < c.nm_explore_until || c.nm_explore_region != region_key)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 要先探索並抽到這裡才能挑戰！請從野外首領列表重新探索。").set_flags(dpp::m_ephemeral))); return;
            }
            c.wb_region        = region_key;
            c.wb_started_at    = now;
            c.wb_required_secs = maple_wb_kill_secs(c, *region);
            c.wb_epoch         = maple_wb_dead_since_locked(region_key);
            c.nm_explore_until = 0; // 若是從夜市探索戰鬥進來的，一旦真正開打就清掉探索狀態
            c.nm_explore_region.clear();
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_wb_status_msg(uid)));
        return;
    }

    if (cid.rfind("maple_wbcheck_", 0) == 0) {
        if (!check_owner("maple_wbcheck_")) return;
        MapleCharacter snap = maple_get_or_create(uid);
        if (!maple_is_wb_fighting(snap)) {
            ev.reply(dpp::ir_update_message, cm(make_maple_wb_region_list_msg(uid))); return;
        }
        time_t now = time(nullptr);
        if (now - snap.wb_started_at < snap.wb_required_secs) {
            // 還沒打完，但這一輪已經被別人打光（本輪關閉）→ 不用等了，直接結束、無功而返
            bool round_closed = false;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto& c = maple_data[uid];
                if (maple_is_wb_fighting(c) && maple_wb_dead_since_locked(c.wb_region) != c.wb_epoch) {
                    round_closed = true;
                    c.wb_region.clear();
                    c.wb_started_at = 0;
                    c.wb_required_secs = 0;
                    c.wb_epoch = 0;
                }
            }
            if (!round_closed) { ev.reply(dpp::ir_update_message, cm(make_maple_wb_status_msg(uid))); return; }
            save_maple_data();
            const MapleWbRegionDef* rg = maple_find_wb_region(snap.wb_region);
            ev.reply(dpp::ir_update_message, cm(make_maple_wb_result_msg(uid, false, rg ? rg->boss.name : "野外首領",
                0, 0, 0, {}, 0, maple_wb_max_winners(snap.wb_region), maple_wb_scope_guild(snap.wb_region))));
            return;
        }
        const MapleWbRegionDef* region = maple_find_wb_region(snap.wb_region);
        std::string boss_name = region ? region->boss.name : "野外首領";
        int max_winners = maple_wb_max_winners(snap.wb_region); // 本伺服器版＝全服名額 ÷3 無條件進位
        uint64_t scope_gid = maple_wb_scope_guild(snap.wb_region);
        bool win = false;
        int place = 0; // 本輪第幾位擊殺成功（1~max_winners）
        int64_t exp_gain = 0, coin_gain = 0;
        int level_ups = 0;
        std::vector<std::string> drops;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (!maple_is_wb_fighting(c)) { ev.reply(dpp::ir_update_message, cm(make_maple_wb_region_list_msg(uid))); return; }
            auto& st = maple_wb_state[c.wb_region];
            // 這段期間本輪還沒關閉（沒人搶先湊滿名額）、而且本輪名額還沒滿，才算擊殺成功
            win = (st.dead_since == c.wb_epoch) && (st.round_kills < max_winners);
            if (win && region) {
                // 注意：這裡一定要用 std::mt19937+random_device，不能用裸的 rand()——
                // rand() 如果沒在「這條執行緒」上呼叫過 srand()，會從同一組固定序列開始跑，
                // 導致不同玩家/不同次結算全部拿到一模一樣的「隨機」結果（之前掉落物重複就是這個原因）。
                std::mt19937& wb_rng = maple_wb_rng();
                place = ++st.round_kills;
                if (st.round_kills >= max_winners) {
                    st.dead_since  = now; // 本輪湊滿名額，關閉本輪、開始算重生
                    st.round_kills = 0;   // 歸零給下一輪用
                    st.total_kills++;     // 這隻首領累計討伐數 +1（一輪關閉算一隻，不是每人+1）
                    int lo = region->respawn_min_lo, hi = region->respawn_min_hi;
                    int mins = (lo >= hi) ? lo : std::uniform_int_distribution<int>(lo, hi)(wb_rng);
                    st.respawn_secs = mins * 60; // 重生間隔在範圍內隨機決定，存起來給 maple_wb_is_up 判斷用
                }
                exp_gain  = region->boss.exp;
                coin_gain = maple_wb_coin_gain(region->boss, wb_rng);
                c.coins  += coin_gain;
                level_ups = maple_apply_exp(c, exp_gain);
                // 掉落活動：不擲掉落表，直接給 N 個這隻首領的寶箱
                int ev_boxes = maple_drop_event_boxes();
                const MapleBoxDef* ev_box = ev_boxes > 0 ? maple_box_for_wb_region(c.wb_region) : nullptr;
                if (ev_box) {
                    c.boxes[ev_box->key] += ev_boxes;
                    drops.push_back(ev_box->name + " ×" + std::to_string(ev_boxes) + "（掉落活動）");
                }
                // 掉落表：每一筆各自獨立擲一次機率，中的話從 set 裡隨機選一個（scroll/item key 都支援）
                if (!ev_box) for (auto& d : region->boss.drops) {
                    if (d.set.empty()) continue;
                    if (std::uniform_int_distribution<int>(0, 999)(wb_rng) >= d.per_mille) continue;
                    const std::string& key = d.set.size() == 1 ? d.set[0]
                        : d.set[std::uniform_int_distribution<int>(0, (int)d.set.size() - 1)(wb_rng)];
                    if (const MapleScrollDef* sd = maple_find_scroll(key)) {
                        c.scrolls[key]++;
                        drops.push_back(sd->name + " ×1");
                        g_wb_seen_drops[region->key].insert(key);
                    } else if (const MapleItemDef* it = maple_find_item(key)) {
                        c.equipment[key]++;
                        drops.push_back(it->name + " ×1");
                        g_wb_seen_drops[region->key].insert(key);
                    }
                }
                // 擊殺紀錄（!擊殺紀錄 查詢）
                WbKillLogEntry le;
                le.t = now; le.region = c.wb_region; le.guild = (uint64_t)ev.command.guild_id; le.uid = (uint64_t)uid;
                le.place = place; le.max_winners = max_winners;
                for (auto& d : drops) le.drops += (le.drops.empty() ? "" : "、") + d;
                g_wb_kill_log.push_back(le);
                while (g_wb_kill_log.size() > WB_KILL_LOG_MAX) g_wb_kill_log.pop_front();
            }
            c.wb_region.clear();
            c.wb_started_at = 0;
            c.wb_required_secs = 0;
            c.wb_epoch = 0;
        }
        if (win) { save_maple_wb_state(); save_wb_kill_log(); if (!drops.empty()) save_wb_seen_drops(); }
        save_maple_data();
        if (level_ups > 0) save_maple_faction_state();
        ev.reply(dpp::ir_update_message, cm(make_maple_wb_result_msg(uid, win, boss_name, exp_gain, coin_gain, level_ups, drops, place, max_winners, scope_gid)));
        return;
    }

    if (cid.rfind("maple_wbcancel_", 0) == 0) {
        if (!check_owner("maple_wbcancel_")) return;
        uint64_t scope_gid = 0;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (!maple_is_wb_fighting(c)) { ev.reply(dpp::ir_update_message, cm(make_maple_wb_region_list_msg(uid))); return; }
            scope_gid = maple_wb_scope_guild(c.wb_region);
            // 中斷不會結算戰果（沒有獎勵、不會標記王死亡），王會繼續開放給其他人挑戰
            c.wb_region.clear();
            c.wb_started_at = 0;
            c.wb_required_secs = 0;
            c.wb_epoch = 0;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_wb_region_list_msg(uid, 0, scope_gid)));
        return;
    }

    // ── 野王寶箱：maple_boxes_<uid>_<page>（分頁）／maple_boxopen_<uid>_<page>_<box_key>（開啟）────
    if (cid.rfind("maple_boxes_", 0) == 0) {
        std::string rest = cid.substr(12);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        int page = 0; try { page = std::stoi(rest.substr(sep + 1)); } catch (...) {}
        ev.reply(dpp::ir_update_message, cm(make_maple_box_msg(uid, page)));
        return;
    }
    if (cid.rfind("maple_boxopen_", 0) == 0) {
        std::string rest = cid.substr(14);
        size_t s1 = rest.find('_');
        if (s1 == std::string::npos) return;
        size_t s2 = rest.find('_', s1 + 1);
        if (s2 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, s1)));
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        int page = 0; try { page = std::stoi(rest.substr(s1 + 1, s2 - s1 - 1)); } catch (...) {}
        std::string box_key = rest.substr(s2 + 1);
        std::string result;
        bool ok = false;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            result = maple_box_open_locked(maple_data[uid], box_key, ok);
        }
        if (ok) save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_box_msg(uid, page, result)));
        return;
    }

    // ── 背包 ─────────────────────────────────────────────────────────────
    if (cid.rfind("maple_bag_", 0) == 0) {
        std::string rest = cid.substr(10);
        size_t sep = rest.rfind('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string tab = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_bag_msg(uid, tab)));
        return;
    }

    // 背包「其他」分頁翻頁：maple_bagpg_<uid>_<page>_<subcat>
    if (cid.rfind("maple_bagpg_", 0) == 0) {
        std::string rest = cid.substr(12);
        size_t sep1 = rest.find('_');
        if (sep1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep1)));
        std::string rem = rest.substr(sep1 + 1);
        size_t sep2 = rem.rfind('_');
        int page = 0; std::string subcat;
        if (sep2 == std::string::npos) { try { page = std::stoi(rem); } catch (...) {} }
        else {
            try { page = std::stoi(rem.substr(0, sep2)); } catch (...) {}
            subcat = rem.substr(sep2 + 1);
        }
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_bag_msg(uid, "other", page, subcat)));
        return;
    }

    // 背包「卷軸」分頁翻頁：maple_bagscrollpg_<uid>_<page>_<subcat>
    if (cid.rfind("maple_bagscrollpg_", 0) == 0) {
        std::string rest = cid.substr(18);
        size_t sep1 = rest.find('_');
        if (sep1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep1)));
        std::string rem = rest.substr(sep1 + 1);
        size_t sep2 = rem.rfind('_');
        int page = 0; std::string subcat;
        if (sep2 == std::string::npos) { try { page = std::stoi(rem); } catch (...) {} }
        else {
            try { page = std::stoi(rem.substr(0, sep2)); } catch (...) {}
            subcat = rem.substr(sep2 + 1);
        }
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_bag_msg(uid, "scroll", page, subcat)));
        return;
    }

    // 背包分類切換：maple_bagcat_<uid>_<tab>_<subcat>
    if (cid.rfind("maple_bagcat_", 0) == 0) {
        std::string rest = cid.substr(13);
        size_t sep1 = rest.find('_');
        if (sep1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep1)));
        std::string rem = rest.substr(sep1 + 1);
        size_t sep2 = rem.rfind('_');
        if (sep2 == std::string::npos) return;
        std::string tab = rem.substr(0, sep2);
        std::string subcat = rem.substr(sep2 + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_bag_msg(uid, tab, 0, subcat)));
        return;
    }

    // 售出裝備：maple_sellconfirm_<uid>_<kind>_<page>_<subcat>_<ref>（kind=item/enh/scroll），確認後 maple_sellok_ 才真的扣掉
    // page/subcat＝賣出前所在的背包頁碼／分類，賣出或取消後要帶回去，不能跳回第一頁（之前的bug）
    if (cid.rfind("maple_sellconfirm_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_sellconfirm_").size());
        size_t sep1 = rest.find('_');
        if (sep1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep1)));
        std::string after_uid = rest.substr(sep1 + 1);
        size_t sep2 = after_uid.find('_');
        if (sep2 == std::string::npos) return;
        std::string kind = after_uid.substr(0, sep2);
        std::string rem = after_uid.substr(sep2 + 1);
        size_t p1 = rem.find('_');
        if (p1 == std::string::npos) return;
        int page = 0; try { page = std::stoi(rem.substr(0, p1)); } catch (...) {}
        std::string rem2 = rem.substr(p1 + 1);
        size_t p2 = rem2.find('_');
        if (p2 == std::string::npos) return;
        std::string subcat = rem2.substr(0, p2);
        std::string ref = rem2.substr(p2 + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_sell_confirm_msg(uid, kind, page, subcat, ref)));
        return;
    }
    if (cid.rfind("maple_sellok_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_sellok_").size());
        size_t sep1 = rest.find('_');
        if (sep1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep1)));
        std::string after_uid = rest.substr(sep1 + 1);
        size_t sep2 = after_uid.find('_');
        if (sep2 == std::string::npos) return;
        std::string kind = after_uid.substr(0, sep2);
        std::string rem = after_uid.substr(sep2 + 1);
        size_t p1 = rem.find('_');
        if (p1 == std::string::npos) return;
        int page = 0; try { page = std::stoi(rem.substr(0, p1)); } catch (...) {}
        std::string rem2 = rem.substr(p1 + 1);
        size_t p2 = rem2.find('_');
        if (p2 == std::string::npos) return;
        std::string subcat = rem2.substr(0, p2);
        std::string ref = rem2.substr(p2 + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err, scroll_subcat;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            maple_sell_execute_locked(c, kind, ref, 1, err, scroll_subcat);
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_bag_msg(uid, kind == "scroll" ? "scroll" : "other", page, subcat)));
        return;
    }

    // maple_sellqty_<uid>_<kind>_<page>_<subcat>_<qty>_<ref>：賣出固定數量（item／scroll 可堆疊）
    if (cid.rfind("maple_sellqty_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_sellqty_").size());
        size_t sep1 = rest.find('_');
        if (sep1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep1)));
        std::string after_uid = rest.substr(sep1 + 1);
        size_t sep2 = after_uid.find('_');
        if (sep2 == std::string::npos) return;
        std::string kind = after_uid.substr(0, sep2);
        std::string after_kind = after_uid.substr(sep2 + 1);
        size_t q1 = after_kind.find('_');
        if (q1 == std::string::npos) return;
        int page = 0; try { page = std::stoi(after_kind.substr(0, q1)); } catch (...) {}
        std::string r1 = after_kind.substr(q1 + 1);
        size_t q2 = r1.find('_');
        if (q2 == std::string::npos) return;
        std::string subcat = r1.substr(0, q2);
        std::string r2 = r1.substr(q2 + 1);
        size_t q3 = r2.find('_');
        if (q3 == std::string::npos) return;
        int64_t qty = std::atoll(r2.substr(0, q3).c_str());
        std::string ref = r2.substr(q3 + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err, scroll_subcat;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            maple_sell_execute_locked(c, kind, ref, qty, err, scroll_subcat);
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_bag_msg(uid, kind == "scroll" ? "scroll" : "other", page, subcat)));
        return;
    }

    // maple_sellmax_<uid>_<kind>_<page>_<subcat>_<ref>：賣出目前持有的全部數量（item／scroll 可堆疊）
    if (cid.rfind("maple_sellmax_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_sellmax_").size());
        size_t sep1 = rest.find('_');
        if (sep1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep1)));
        std::string after_uid = rest.substr(sep1 + 1);
        size_t sep2 = after_uid.find('_');
        if (sep2 == std::string::npos) return;
        std::string kind = after_uid.substr(0, sep2);
        std::string rem = after_uid.substr(sep2 + 1);
        size_t p1 = rem.find('_');
        if (p1 == std::string::npos) return;
        int page = 0; try { page = std::stoi(rem.substr(0, p1)); } catch (...) {}
        std::string rem2 = rem.substr(p1 + 1);
        size_t p2 = rem2.find('_');
        if (p2 == std::string::npos) return;
        std::string subcat = rem2.substr(0, p2);
        std::string ref = rem2.substr(p2 + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err, scroll_subcat;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            maple_sell_execute_locked(c, kind, ref, (int64_t)999999, err, scroll_subcat);
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_bag_msg(uid, kind == "scroll" ? "scroll" : "other", page, subcat)));
        return;
    }

    // ── 商店 ─────────────────────────────────────────────────────────────
    if (cid.rfind("maple_shop_", 0) == 0) {
        if (!check_owner("maple_shop_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_shop_msg(uid)));
        return;
    }

    if (cid.rfind("maple_tokenshop_", 0) == 0) {
        if (!check_owner("maple_tokenshop_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_tokenshop_msg(uid)));
        return;
    }

    if (cid.rfind("maple_cubeexpage_", 0) == 0) {
        if (!check_owner("maple_cubeexpage_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_cubeex_msg(uid)));
        return;
    }

    // maple_tokenexmax_<uid>：顯示兌換上限二階段確認視窗（不直接執行）
    if (cid.rfind("maple_tokenexmax_", 0) == 0) {
        dpp::snowflake owner(std::stoull(cid.substr(17)));
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_tokenexmax_confirm_msg(uid)));
        return;
    }

    // maple_tokenexmaxok_<uid>：確認後真正執行兌換上限（金額伺服器端算）／maple_tokenex_<uid>_<amount>：固定金額
    if (cid.rfind("maple_tokenexmaxok_", 0) == 0 || cid.rfind("maple_tokenex_", 0) == 0) {
        bool is_max = cid.rfind("maple_tokenexmaxok_", 0) == 0;
        dpp::snowflake owner;
        int64_t amount = 0;
        if (is_max) {
            owner = dpp::snowflake(std::stoull(cid.substr(19)));
        } else {
            std::string rest = cid.substr(14);
            size_t sep = rest.rfind('_');
            if (sep == std::string::npos) return;
            owner  = dpp::snowflake(std::stoull(rest.substr(0, sep)));
            amount = std::atoll(rest.substr(sep + 1).c_str());
        }
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            int64_t wk = maple_token_week_now();
            if (c.token_week_id != wk) { c.token_week_id = wk; c.token_week_spent = 0; }
            int64_t remaining = MAPLE_TOKEN_WEEKLY_CAP - c.token_week_spent;
            int64_t have = chip_data.count(uid) ? chip_data[uid].chips : 0;
            if (is_max) amount = std::min(remaining, have);
            if (amount <= 0)             err = "沒有可兌換的額度或籌碼。";
            else if (amount > remaining) err = "本週兌換額度不足（剩 " + std::to_string(remaining < 0 ? 0 : remaining) + "）。";
            else if (amount > have)      err = "籌碼不足。";
            else {
                chip_data[uid].chips  -= amount;
                c.coins               += maple_token_coins_for(amount);
                c.token_week_spent    += amount;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_chips();
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_tokenshop_msg(uid)));
        return;
    }

    // maple_coinexmax_<uid>：顯示兌換上限二階段確認視窗（不直接執行）
    if (cid.rfind("maple_coinexmax_", 0) == 0) {
        dpp::snowflake owner(std::stoull(cid.substr(16)));
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_coinexmax_confirm_msg(uid)));
        return;
    }

    // maple_coinexmaxok_<uid>：確認後真正執行瘋幣換籌碼上限（金額伺服器端算）／maple_coinex_<uid>_<chips>：固定籌碼數
    if (cid.rfind("maple_coinexmaxok_", 0) == 0 || cid.rfind("maple_coinex_", 0) == 0) {
        bool is_max = cid.rfind("maple_coinexmaxok_", 0) == 0;
        dpp::snowflake owner;
        int64_t chips_wanted = 0;
        if (is_max) {
            owner = dpp::snowflake(std::stoull(cid.substr(18)));
        } else {
            std::string rest = cid.substr(13);
            size_t sep = rest.rfind('_');
            if (sep == std::string::npos) return;
            owner       = dpp::snowflake(std::stoull(rest.substr(0, sep)));
            chips_wanted = std::atoll(rest.substr(sep + 1).c_str());
        }
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (is_max) chips_wanted = c.coins / MAPLE_COIN_TO_CHIP_RATE;
            int64_t cost = maple_coins_for_chips(chips_wanted);
            if (chips_wanted <= 0) err = "沒有可兌換的瘋幣。";
            else if (cost > c.coins) err = "瘋幣不足。";
            else {
                c.coins -= cost;
                chip_data[uid].chips += chips_wanted;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_chips();
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_tokenshop_msg(uid)));
        return;
    }

    if (cid.rfind("maple_eqshop_", 0) == 0) {
        std::string rest = cid.substr(13);            // <uid>_<mode>_<cat>_<page>
        size_t s1 = rest.find('_');
        size_t s4 = rest.rfind('_');
        if (s1 == std::string::npos || s4 == s1) return;
        size_t s2 = rest.find('_', s1 + 1);
        if (s2 == std::string::npos || s2 >= s4) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, s1)));
        std::string mode = rest.substr(s1 + 1, s2 - s1 - 1);
        std::string cat  = rest.substr(s2 + 1, s4 - s2 - 1);
        int page = std::atoi(rest.substr(s4 + 1).c_str());
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_eqshop_msg(uid, mode, cat, page)));
        return;
    }

    // maple_eqbuymax_<uid>_<key>：顯示買到上限二階段確認視窗（不直接執行）
    if (cid.rfind("maple_eqbuymax_", 0) == 0) {
        std::string rest = cid.substr(15);
        size_t s1 = rest.find('_');
        if (s1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, s1)));
        std::string item_key = rest.substr(s1 + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_eqbuymax_confirm_msg(uid, item_key)));
        return;
    }

    // maple_eqbuyok_<uid>_<qty>_<key>：固定數量／maple_eqbuymaxok_<uid>_<key>：確認後真正買到上限（數量伺服器端算）
    // 相容舊格式 maple_eqbuyok_<uid>_<key>（舊訊息上的按鈕）：數量欄位不是純數字時當作買 1 件
    if (cid.rfind("maple_eqbuyok_", 0) == 0 || cid.rfind("maple_eqbuymaxok_", 0) == 0) {
        bool is_max = cid.rfind("maple_eqbuymaxok_", 0) == 0;
        std::string rest = cid.substr(is_max ? 17 : 14);
        size_t s1 = rest.find('_');
        if (s1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, s1)));
        std::string item_key = rest.substr(s1 + 1);
        int64_t qty = 1;
        if (!is_max) {
            size_t s2 = item_key.find('_');
            if (s2 != std::string::npos && s2 > 0 &&
                item_key.substr(0, s2).find_first_not_of("0123456789") == std::string::npos) {
                qty = std::atoll(item_key.substr(0, s2).c_str());
                item_key = item_key.substr(s2 + 1);
            }
        }
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        const MapleItemDef* it = maple_find_item(item_key);
        if (!it || it->price <= 0 || !it->shop) return;
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (is_max) qty = std::min((int64_t)999, c.coins / it->price);
            if (qty > 999) qty = 999;
            int64_t cost = qty * it->price;
            if (qty <= 0)          err = "數量不對。";
            else if (c.coins < cost) err = "瘋幣不足！";
            else {
                c.coins -= cost;
                c.equipment[item_key] += (int)qty;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message,
            cm(make_maple_eqshop_msg(uid, maple_eqshop_mode_of_item(*it), maple_cat_of_item(*it), 0)));
        return;
    }

    if (cid.rfind("maple_eqbuy_", 0) == 0) {
        std::string rest = cid.substr(12);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string item_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_eqbuy_confirm_msg(uid, item_key)));
        return;
    }

    if (cid.rfind("maple_scshop_", 0) == 0) {
        std::string rest = cid.substr(13);
        size_t sep = rest.rfind('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        int page = std::atoi(rest.substr(sep + 1).c_str());
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_scshop_msg(uid, page)));
        return;
    }

    // maple_scbuymax_<uid>_<key>：顯示買到上限二階段確認視窗（不直接執行）
    if (cid.rfind("maple_scbuymax_", 0) == 0) {
        std::string rest = cid.substr(15);          // <uid>_<key>
        size_t s1 = rest.find('_');
        if (s1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, s1)));
        std::string scroll_key = rest.substr(s1 + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_scbuymax_confirm_msg(uid, scroll_key)));
        return;
    }

    // maple_scbuyok_<uid>_<key>_<qty>：固定數量／maple_scbuymaxok_<uid>_<key>：確認後真正買到上限（數量伺服器端算）
    if (cid.rfind("maple_scbuyok_", 0) == 0 || cid.rfind("maple_scbuymaxok_", 0) == 0) {
        bool is_max = cid.rfind("maple_scbuymaxok_", 0) == 0;
        dpp::snowflake owner;
        std::string scroll_key;
        int64_t qty = 0;
        if (is_max) {
            std::string rest = cid.substr(17);          // <uid>_<key>
            size_t s1 = rest.find('_');
            if (s1 == std::string::npos) return;
            owner      = dpp::snowflake(std::stoull(rest.substr(0, s1)));
            scroll_key = rest.substr(s1 + 1);
        } else {
            std::string rest = cid.substr(14);           // <uid>_<key>_<qty>
            size_t s1 = rest.find('_');
            size_t s2 = rest.rfind('_');
            if (s1 == std::string::npos || s2 == std::string::npos || s2 <= s1) return;
            owner      = dpp::snowflake(std::stoull(rest.substr(0, s1)));
            scroll_key = rest.substr(s1 + 1, s2 - s1 - 1);
            qty        = std::atoll(rest.substr(s2 + 1).c_str());
        }
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        const MapleScrollDef* s = maple_find_scroll(scroll_key);
        if (!s || s->price <= 0) return;
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (is_max) qty = std::min((int64_t)999, c.coins / s->price);
            int64_t cost = qty * s->price;
            if (qty <= 0)          err = "數量不對。";
            else if (c.coins < cost) err = "瘋幣不足。";
            else {
                c.coins -= cost;
                c.scrolls[scroll_key] += (int)qty;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_scshop_msg(uid, 0)));
        return;
    }

    if (cid.rfind("maple_scbuy_", 0) == 0) {
        std::string rest = cid.substr(12);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string scroll_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_scbuy_confirm_msg(uid, scroll_key)));
        return;
    }

    if (cid.rfind("maple_skill_", 0) == 0) {
        if (!check_owner("maple_skill_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_skill_msg(uid)));
        return;
    }


    if (cid.rfind("maple_rank_", 0) == 0) {
        std::string rest = cid.substr(11);           // <uid>_<filter>_<subfilter>_<page>
        size_t sep3 = rest.rfind('_');
        if (sep3 == std::string::npos) return;
        int page = std::atoi(rest.substr(sep3 + 1).c_str());
        std::string rest3 = rest.substr(0, sep3);     // <uid>_<filter>_<subfilter>
        size_t sep2 = rest3.rfind('_');
        if (sep2 == std::string::npos) return;
        std::string subfilter = rest3.substr(sep2 + 1);
        std::string rest2 = rest3.substr(0, sep2);    // <uid>_<filter>
        size_t sep1 = rest2.rfind('_');
        if (sep1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest2.substr(0, sep1)));
        std::string filter = rest2.substr(sep1 + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_rank_msg(uid, page, filter, subfilter)));
        return;
    }

    if (cid.rfind("maple_atktype_", 0) == 0) {
        if (!check_owner("maple_atktype_")) return;
        MapleCharacter c0 = maple_get_or_create(uid);
        if (maple_is_adventuring(c0)) { ask_end_adv(c0, "調整攻擊方式"); return; }
        ev.reply(dpp::ir_update_message, cm(make_maple_atktype_msg(uid)));
        return;
    }

    if (cid.rfind("maple_atkpick_", 0) == 0) {
        std::string rest = cid.substr(14);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string skill_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (maple_is_adventuring(c)) { ask_end_adv(c, "調整攻擊方式"); return; }
            if (skill_key == "normal") {
                c.adv_atk_skill.clear();
            } else {
                const MapleSkillDef* sd = maple_find_skill(skill_key);
                if (!sd || (sd->type != "damage_fixed" && sd->type != "damage_coef")
                    || maple_skill_level(c, skill_key) <= 0) return;
                if (!maple_skill_weapon_ok(c, *sd)) {
                    ev.reply(dpp::ir_channel_message_with_source,
                        cm(dpp::message("❌ 武器不符，無法選用這個攻擊技能！").set_flags(dpp::m_ephemeral))); return;
                }
                c.adv_atk_skill = skill_key;
            }
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_atktype_msg(uid)));
        return;
    }

    if (cid.rfind("maple_enchpick_", 0) == 0) {
        std::string rest = cid.substr(15);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string choice_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (maple_is_adventuring(c)) { ask_end_adv(c, "調整附魔屬性"); return; }
            if (choice_key == "none") {
                c.knight4_enchant_choice.clear();
            } else {
                static const std::set<std::string> VALID_ENCHANTS = {
                    "knight_enchant_fire", "knight_enchant_ice", "knight_enchant_lightning", "knight4_holy_enchant"};
                if (!VALID_ENCHANTS.count(choice_key) || maple_skill_level(c, choice_key) <= 0) return;
                c.knight4_enchant_choice = choice_key;
            }
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_atktype_msg(uid)));
        return;
    }

    if (cid.rfind("maple_skreset_", 0) == 0) {
        if (!check_owner("maple_skreset_")) return;
        MapleCharacter c = maple_get_or_create(uid);
        if (c.skill_reset_used) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 你已經使用過重製技能點數了！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_skill_reset_confirm_msg(uid)));
        return;
    }

    if (cid.rfind("maple_skresetok_", 0) == 0) {
        if (!check_owner("maple_skresetok_")) return;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (c.skill_reset_used) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 你已經使用過重製技能點數了！").set_flags(dpp::m_ephemeral))); return;
            }
            c.skill_levels.clear();
            c.skill_reset_used = true;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_skill_msg(uid)));
        return;
    }

    if (cid.rfind("maple_skresetno_", 0) == 0) {
        if (!check_owner("maple_skresetno_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_skill_msg(uid)));
        return;
    }

    // 特殊商店：付費技能點數重製（10000 瘋幣，可重複）
    if (cid.rfind("maple_spbuyresetok_", 0) == 0) {
        if (!check_owner("maple_spbuyresetok_")) return;
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (c.coins < MAPLE_SP_BUYRESET_COST) err = "瘋幣不足！";
            else {
                c.coins -= MAPLE_SP_BUYRESET_COST;
                c.skill_levels.clear();
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_tokenshop_msg(uid)));
        return;
    }
    if (cid.rfind("maple_spbuyreset_", 0) == 0) {
        if (!check_owner("maple_spbuyreset_")) return;
        if (maple_get_or_create(uid).coins < MAPLE_SP_BUYRESET_COST) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 瘋幣不足！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_spbuyreset_confirm_msg(uid)));
        return;
    }

    if (cid.rfind("maple_skadd_", 0) == 0) {
        std::string rest = cid.substr(12);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string skill_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        const MapleSkillDef* sd = maple_find_skill(skill_key);
        if (!sd) return;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (!maple_skill_visible(c, sd->job)) return;
            int lvl = maple_skill_level(c, skill_key);
            if (maple_sp_unspent(c) > 0 && lvl < sd->max_level && maple_skill_unlockable(c, *sd))
                c.skill_levels[skill_key] = lvl + 1;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_skill_msg(uid, std::to_string(maple_skill_tab_of(*sd)))));
        return;
    }

    if (cid.rfind("maple_skmax_", 0) == 0) {
        std::string rest = cid.substr(12);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string skill_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        const MapleSkillDef* sd = maple_find_skill(skill_key);
        if (!sd) return;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (maple_skill_visible(c, sd->job) && maple_skill_unlockable(c, *sd)) {
                int lvl = maple_skill_level(c, skill_key);
                while (maple_sp_unspent(c) > 0 && lvl < sd->max_level) { lvl++; c.skill_levels[skill_key] = lvl; }
            }
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_skill_msg(uid, std::to_string(maple_skill_tab_of(*sd)))));
        return;
    }

    // 從背包「雜物」頁直接使用技能書：只給道具ID(item_key)，自己反查對應技能／階層再呼叫同一套解鎖邏輯
    if (cid.rfind("maple_bookuse_", 0) == 0) {
        std::string rest = cid.substr(14);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string item_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        if (maple_skill_book_item_target(item_key).first.empty()) return;
        std::string skill_key; int tier = 0;
        const MapleSkillDef* sd = nullptr;
        std::string err; bool success = false; bool is_tier_up = false;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            std::tie(skill_key, tier) = maple_skill_book_item_target(c, item_key);
            sd = maple_find_skill(skill_key);
            if (!sd) return;
            is_tier_up = (tier != 0);
            bool ok = is_tier_up ? maple_skill_book_tier_up_locked(c, skill_key, tier, success, err)
                                  : maple_skill_book_unlock_locked(c, skill_key, err);
            if (!ok) {
                ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral)));
                return;
            }
        }
        save_maple_data();
        std::string result = is_tier_up
            ? (success ? ("✅ 使用成功！「" + sd->name + "」上限提升到 " + std::to_string(tier) + " 級！")
                       : "💨 使用失敗，沒有任何損失（除了那本書），可以再找下一本試試。")
            : ("✅ 「" + sd->name + "」已解鎖，可以投入技能點數了！");
        ev.reply(dpp::ir_update_message, cm(make_maple_bag_msg(uid, "other", 0, "etc")));
        g_bot->direct_message_create(cm(uid), cm(dpp::message(result)));
        return;
    }

    if (cid.rfind("maple_bookunlock_", 0) == 0) {
        std::string rest = cid.substr(17);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string skill_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        const MapleSkillDef* sd = maple_find_skill(skill_key);
        if (!sd) return;
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (!maple_skill_book_unlock_locked(c, skill_key, err)) {
                ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral)));
                return;
            }
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_skill_msg(uid, std::to_string(maple_skill_tab_of(*sd)))));
        return;
    }

    if (cid.rfind("maple_booktierup_", 0) == 0) {
        std::string rest = cid.substr(17);
        size_t sep1 = rest.find('_');
        if (sep1 == std::string::npos) return;
        size_t sep2 = rest.rfind('_');
        if (sep2 == std::string::npos || sep2 <= sep1) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep1)));
        std::string skill_key = rest.substr(sep1 + 1, sep2 - sep1 - 1);
        int target_tier = 0;
        try { target_tier = std::stoi(rest.substr(sep2 + 1)); } catch (...) { return; }
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        const MapleSkillDef* sd = maple_find_skill(skill_key);
        if (!sd) return;
        std::string err; bool success = false;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (!maple_skill_book_tier_up_locked(c, skill_key, target_tier, success, err)) {
                ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral)));
                return;
            }
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_skill_msg(uid, std::to_string(maple_skill_tab_of(*sd)))));
        if (success)
            g_bot->direct_message_create(cm(uid), cm(dpp::message("✅ 技能書使用成功！「" + sd->name + "」上限提升到 " + std::to_string(target_tier) + " 級！")));
        else
            g_bot->direct_message_create(cm(uid), cm(dpp::message("💨 技能書使用失敗，沒有任何損失（除了那本書），可以再找下一本試試。")));
        return;
    }

    if (cid.rfind("maple_eqopen_", 0) == 0) {
        std::string rest = cid.substr(13);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string tail = rest.substr(sep + 1);
        std::string slot = tail;
        int page = 0;
        size_t psep = tail.rfind('_');
        if (psep != std::string::npos) {
            try { page = std::stoi(tail.substr(psep + 1)); slot = tail.substr(0, psep); } catch (...) {}
        }
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_equip_slot_msg(uid, slot, page)));
        return;
    }

    // 裝備「裸的」那份庫存：maple_eqpickraw_<uid>_<slot>_<item_key>
    if (cid.rfind("maple_eqpickraw_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_eqpickraw_").size());
        size_t sep1 = rest.find('_');
        if (sep1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep1)));
        std::string rest2 = rest.substr(sep1 + 1);
        size_t sep2 = rest2.find('_');
        if (sep2 == std::string::npos) return;
        std::string slot = rest2.substr(0, sep2);
        std::string item_key = rest2.substr(sep2 + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        const MapleItemDef* item = maple_find_item(item_key);
        if (!item || item->slot != maple_slot_item_kind(slot)) return;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (maple_is_adventuring(c)) { ask_end_adv(c, "調整裝備"); return; }
            bool worn_is_raw = (maple_equipped_raw(c, slot) == item_key);
            int qty = c.equipment.count(item_key) ? c.equipment.at(item_key) : 0;
            if (worn_is_raw) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 已經裝備這個了！").set_flags(dpp::m_ephemeral))); return;
            }
            if (qty <= 0) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 你沒有這件裝備的庫存！").set_flags(dpp::m_ephemeral))); return;
            }
            if (!maple_meets_requirement(c, *item, slot)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 條件不符，無法裝備！").set_flags(dpp::m_ephemeral))); return;
            }
            // 把目前這個部位的裝備放回去（純裝備回背包；強化實例不用處理，脫下來自動變成備用）
            std::string old_raw = maple_equipped_raw(c, slot);
            if (!maple_eq_is_enh(old_raw) && !old_raw.empty() && old_raw != "wooden_sword")
                c.equipment[old_raw]++;
            maple_set_equipped(c, slot, item_key);
            auto eqi = c.equipment.find(item_key);
            if (eqi != c.equipment.end() && eqi->second > 0) {
                eqi->second--;
                if (eqi->second <= 0) c.equipment.erase(eqi);
            }
            if (slot == "weapon") maple_auto_unequip_invalid_offhand_locked(c);
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_equip_slot_msg(uid, slot)));
        return;
    }

    // 裝備某個特定的強化實例：maple_eqpickenh_<uid>_<slot>_<enh_id>（同種類可能同時擁有好幾個不同強化結果的）
    if (cid.rfind("maple_eqpickenh_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_eqpickenh_").size());
        size_t sep1 = rest.find('_');
        if (sep1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep1)));
        std::string rest2 = rest.substr(sep1 + 1);
        size_t sep2 = rest2.find('_');
        if (sep2 == std::string::npos) return;
        std::string slot = rest2.substr(0, sep2);
        int enh_id = 0;
        try { enh_id = std::stoi(rest2.substr(sep2 + 1)); } catch (...) { return; }
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (maple_is_adventuring(c)) { ask_end_adv(c, "調整裝備"); return; }
            auto eit = std::find_if(c.enh_items.begin(), c.enh_items.end(),
                                    [&](const MapleEnhItem& e){ return e.id == enh_id; });
            if (eit == c.enh_items.end()) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 找不到這件強化裝備，可能已經賣掉了！").set_flags(dpp::m_ephemeral))); return;
            }
            const MapleItemDef* item = maple_find_item(eit->base_key);
            if (!item || item->slot != maple_slot_item_kind(slot)) return;
            if (maple_enh_is_equipped(c, enh_id)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 已經裝備這個了！").set_flags(dpp::m_ephemeral))); return;
            }
            if (!maple_meets_requirement(c, *item, slot)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 條件不符，無法裝備！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string old_raw = maple_equipped_raw(c, slot);
            if (!maple_eq_is_enh(old_raw) && !old_raw.empty() && old_raw != "wooden_sword")
                c.equipment[old_raw]++;
            maple_set_equipped(c, slot, "#" + std::to_string(enh_id));
            if (slot == "weapon") maple_auto_unequip_invalid_offhand_locked(c);
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_equip_slot_msg(uid, slot)));
        return;
    }

    if (cid.rfind("maple_equnequip_", 0) == 0) {
        std::string rest = cid.substr(16);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string slot = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (maple_is_adventuring(c)) { ask_end_adv(c, "調整裝備"); return; }
            std::string old_raw = maple_equipped_raw(c, slot);
            if (!maple_eq_is_enh(old_raw) && !old_raw.empty() && old_raw != "wooden_sword")
                c.equipment[old_raw]++;
            maple_set_equipped(c, slot, slot == "weapon" ? std::string("wooden_sword") : std::string());
            if (slot == "weapon") maple_auto_unequip_invalid_offhand_locked(c);
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_equip_slot_msg(uid, slot)));
        return;
    }

    if (cid.rfind("maple_potential_", 0) == 0) {
        if (!check_owner("maple_potential_")) return;
        MapleCharacter c0 = maple_get_or_create(uid);
        if (maple_is_adventuring(c0)) { ask_end_adv(c0, "洗潛能"); return; }
        ev.reply(dpp::ir_update_message, cm(make_maple_potential_pick_msg(uid)));
        return;
    }

    if (cid.rfind("maple_potentialopen_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_potentialopen_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string slot = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_potential_confirm_msg(uid, slot)));
        return;
    }

    // maple_potentialok_<uid>_<slot>：一般潛能方塊；maple_potentialadv_<uid>_<slot>：高級潛能方塊
    if (cid.rfind("maple_potentialok_", 0) == 0 || cid.rfind("maple_potentialadv_", 0) == 0) {
        const bool adv = cid.rfind("maple_potentialadv_", 0) == 0;
        std::string rest = cid.substr(std::string(adv ? "maple_potentialadv_" : "maple_potentialok_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string slot = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string result;
        bool ok = false;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (maple_is_adventuring(c)) {
                ask_end_adv(c, "洗潛能"); return;
            } else {
                result = maple_potential_reroll(c, slot, ok, adv);
                if (!ok) result = "❌ " + result;
            }
        }
        if (ok) save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_potential_confirm_msg(uid, slot, result)));
        return;
    }

    // maple_potentiallock_<uid>_<slot>_<line>：切換第line行（1/2/3）的鎖定狀態，最多鎖2行
    if (cid.rfind("maple_potentiallock_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_potentiallock_").size());
        size_t sep1 = rest.find('_');
        if (sep1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep1)));
        std::string after_uid = rest.substr(sep1 + 1);
        size_t sep2 = after_uid.rfind('_');
        if (sep2 == std::string::npos) return;
        std::string slot = after_uid.substr(0, sep2);
        int line = std::atoi(after_uid.substr(sep2 + 1).c_str());
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            std::string raw = maple_equipped_raw(c, slot);
            if (maple_eq_is_enh(raw)) {
                MapleEnhItem* e = maple_find_enh(c, maple_eq_enh_id(raw));
                if (e) {
                    bool* locked_f = line == 1 ? &e->pot1_locked : line == 2 ? &e->pot2_locked : line == 3 ? &e->pot3_locked : nullptr;
                    int   line_type = line == 1 ? e->pot1_type : line == 2 ? e->pot2_type : line == 3 ? e->pot3_type : -1;
                    if (locked_f && line_type >= 0) {
                        if (*locked_f) *locked_f = false;
                        else if (maple_pot_locked_count(*e) < 2) *locked_f = true;
                    }
                }
            }
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_potential_confirm_msg(uid, slot)));
        return;
    }

    if (cid.rfind("maple_companion_", 0) == 0) {
        if (!check_owner("maple_companion_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_companion_msg(uid)));
        return;
    }

    // maple_companionset_<uid>_<key>：每個buff各自購買、各自計時7天——
    // 沒買過（或已到期）＝付費購買並切換成這個；已買但沒在用＝免費切換；正在用＝付費續租（到期時間往後延7天）
    if (cid.rfind("maple_companionset_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_companionset_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string result;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            const MapleCompanionBuffDef* b = maple_find_companion_buff(key);
            if (!b) result = "❌ 找不到這個buff。";
            else if (!maple_companion_buff_allowed(c, key)) result = "❌ 你的職業不能租借這個buff。";
            else {
                time_t now = time(nullptr);
                bool owned = maple_companion_owns(c, key);
                if (owned && c.companion_buff != key) {
                    c.companion_buff = key; // 已購買、還沒到期：免費切換
                    result = "✅ 已切換成「" + b->name + "」";
                } else if (c.coins < b->price && !maple_companion_is_free(uid)) {
                    result = "❌ 瘋幣不足，需要 " + std::to_string(b->price) + " 瘋幣。";
                } else {
                    if (!maple_companion_is_free(uid)) c.coins -= b->price;
                    c.companion_owned[key] = (owned ? maple_companion_owned_until(c, key) : now) + MAPLE_COMPANION_RENT_SECS;
                    c.companion_buff = key;
                    result = owned ? "✅ 已續租「" + b->name + "」，到期時間延長 7 天！"
                                   : "✅ 已購買「" + b->name + "」7天，已切換成這個buff！";
                }
            }
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_companion_msg(uid, result)));
        return;
    }

    if (cid.rfind("maple_companionclear_", 0) == 0) {
        if (!check_owner("maple_companionclear_")) return;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            maple_data[uid].companion_buff.clear(); // 只是不使用，已購買的buff跟到期時間都保留
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_companion_msg(uid, "✅ 已暫停使用假人（已購買的buff還在，期限內隨時可以再切換回來）。")));
        return;
    }

    // maple_raidcompanion_<uid>_<room_id>：隊長切換是否帶上假人夥伴頂替一個位置
    if (cid.rfind("maple_raidcompanion_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_raidcompanion_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string room_id = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            MapleRaidRoom* room = maple_find_raid_room(room_id);
            if (!room || room->state != "waiting") err = "這間房間已經不能調整了。";
            else if (!maple_raid_room_is_leader(*room, uid)) err = "只有隊長可以操作假人夥伴。";
            else if (!room->has_companion) {
                auto lit = maple_data.find(uid);
                const MapleCompanionBuffDef* lb = (lit != maple_data.end()) ? maple_companion_active(lit->second) : nullptr;
                if (!lb) err = "你還沒有租借任何假人buff，先去冒險畫面租借一個吧。";
                else if ((int)room->members.size() >= maple_raid_room_cap(*room)) err = "房間已經滿了，沒有空位給假人。";
                else room->has_companion = true;
            } else {
                room->has_companion = false;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_raid_rooms();
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_lobby_msg(uid, room_id)));
        return;
    }

    if (cid.rfind("maple_enhpick_", 0) == 0) {
        if (!check_owner("maple_enhpick_")) return;
        MapleCharacter c0 = maple_get_or_create(uid);
        if (maple_is_adventuring(c0)) { ask_end_adv(c0, "強化裝備"); return; }
        ev.reply(dpp::ir_update_message, cm(make_maple_enh_pick_msg(uid)));
        return;
    }

    if (cid.rfind("maple_enhopen_", 0) == 0) {
        std::string rest = cid.substr(14);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string slot = rest.substr(sep + 1);
        // 結尾 _eq 標記是從「更換裝備」頁面進來的，強化頁的「返回」要回那裡
        bool from_equip = false;
        if (slot.size() > 3 && slot.compare(slot.size() - 3, 3, "_eq") == 0) {
            from_equip = true;
            slot = slot.substr(0, slot.size() - 3);
        }
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_enh_msg(uid, slot, "", from_equip)));
        return;
    }

    if (cid.rfind("maple_enhuse_", 0) == 0) {
        std::string rest = cid.substr(13);
        size_t sep1 = rest.find('_');
        if (sep1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep1)));
        std::string rest2 = rest.substr(sep1 + 1);
        size_t sep2 = rest2.find('_');
        if (sep2 == std::string::npos) return;
        std::string slot = rest2.substr(0, sep2);
        std::string tail = rest2.substr(sep2 + 1);
        bool from_equip = false;
        if (tail.rfind("eq_", 0) == 0) { from_equip = true; tail = tail.substr(3); }
        std::string scroll_key = tail;
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string result;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (maple_is_adventuring(c)) { ask_end_adv(c, "強化裝備"); return; }
            bool ok = false;
            result = maple_enh_apply(c, slot, scroll_key, ok);
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_enh_msg(uid, slot, result, from_equip)));
        return;
    }

    if (cid.rfind("maple_apadd_", 0) == 0) {
        std::string rest = cid.substr(12);
        size_t sep1 = rest.find('_');
        if (sep1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep1)));
        std::string rest2 = rest.substr(sep1 + 1);
        size_t sep2 = rest2.rfind('_');
        if (sep2 == std::string::npos) return;
        std::string stat = rest2.substr(0, sep2);
        int amount = std::stoi(rest2.substr(sep2 + 1));
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (maple_is_adventuring(c)) { ask_end_adv(c, "調整能力值"); return; }
            int add = std::min(amount, maple_unspent_ap(c));
            if (add > 0) {
                if      (stat == "str") c.str_stat += add;
                else if (stat == "dex") c.dex_stat += add;
                else if (stat == "int") c.int_stat += add;
                else if (stat == "luk") c.luk_stat += add;
            }
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_ap_msg(uid)));
        return;
    }

    if (cid.rfind("maple_apreset_", 0) == 0) {
        if (!check_owner("maple_apreset_")) return;
        MapleCharacter c = maple_get_or_create(uid);
        if (maple_is_adventuring(c)) { ask_end_adv(c, "調整能力值"); return; }
        if (c.ap_reset_used) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 你已經使用過重新配點了！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_ap_reset_confirm_msg(uid)));
        return;
    }

    if (cid.rfind("maple_apresetok_", 0) == 0) {
        if (!check_owner("maple_apresetok_")) return;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (maple_is_adventuring(c)) { ask_end_adv(c, "調整能力值"); return; }
            if (c.ap_reset_used) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 你已經使用過重新配點了！").set_flags(dpp::m_ephemeral))); return;
            }
            c.str_stat = 4; c.dex_stat = 4; c.int_stat = 4; c.luk_stat = 4;
            c.ap_reset_used = true;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_ap_msg(uid)));
        return;
    }

    if (cid.rfind("maple_apresetno_", 0) == 0) {
        if (!check_owner("maple_apresetno_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_ap_msg(uid)));
        return;
    }

    // 特殊商店：付費能力值重製（10000 瘋幣，可重複）
    if (cid.rfind("maple_apbuyresetok_", 0) == 0) {
        if (!check_owner("maple_apbuyresetok_")) return;
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (maple_is_adventuring(c)) { ask_end_adv(c, "重置能力值"); return; }
            else if (c.coins < MAPLE_AP_BUYRESET_COST) err = "瘋幣不足！";
            else {
                c.coins -= MAPLE_AP_BUYRESET_COST;
                c.str_stat = 4; c.dex_stat = 4; c.int_stat = 4; c.luk_stat = 4;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_tokenshop_msg(uid)));
        return;
    }
    if (cid.rfind("maple_raidbuyattempt_", 0) == 0) {
        if (!check_owner("maple_raidbuyattempt_")) return;
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            maple_raid_week_reset_if_needed(c);
            int64_t price = maple_raid_extra_attempt_price(c.raid_week_extra);
            if (c.raid_week_extra >= MAPLE_RAID_EXTRA_ATTEMPT_MAX_BUYS) err = "這週的額外次數已經買滿了！";
            else if (c.coins < price) err = "瘋幣不足！";
            else {
                c.coins -= price;
                c.raid_week_extra += 1;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_tokenshop_msg(uid)));
        return;
    }

    if (cid.rfind("maple_npcshop_", 0) == 0) {
        if (!check_owner("maple_npcshop_")) return;
        ev.reply(dpp::ir_update_message, cm(make_maple_npcshop_msg(uid)));
        return;
    }

    // maple_npcbuy_<uid>_<helmet|orb>：女神使徒商店，用炎魔硬幣兌換
    if (cid.rfind("maple_npcbuy_", 0) == 0) {
        if (!check_owner("maple_npcbuy_")) return;
        std::string what = cid.substr(cid.rfind('_') + 1);
        std::string err, ok_text;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            int cost = 0;
            if (what == "helmet")    cost = MAPLE_NPC_HELMET_COIN_COST;
            else if (what == "orb")  cost = MAPLE_NPC_ORB_COIN_COST;
            else err = "找不到這個商品。";
            if (err.empty() && maple_flame_coin_count(c) < cost) err = "炎魔硬幣不足！";
            if (err.empty()) {
                auto it = c.equipment.find("mat_flame_demon_coin");
                it->second -= cost;
                if (it->second <= 0) c.equipment.erase(it);
                if (what == "helmet") { c.equipment["arm_flame_demon_helmet"]++; ok_text = "✅ 兌換了 1 個 **殘暴炎魔頭盔**（-" + std::to_string(cost) + " 炎魔硬幣）"; }
                else                  { c.scrolls["sc_flame_orb"]++;             ok_text = "✅ 兌換了 1 個 **炎珠**（-" + std::to_string(cost) + " 炎魔硬幣）"; }
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_npcshop_msg(uid, ok_text)));
        return;
    }

    if (cid.rfind("maple_wolftokenex_", 0) == 0) {
        if (!check_owner("maple_wolftokenex_")) return;
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            auto it = c.equipment.find("mat_wolf_king_token");
            if (it == c.equipment.end() || it->second <= 0) err = "你沒有狼王象徵。";
            else {
                it->second--;
                if (it->second <= 0) c.equipment.erase(it);
                c.equipment["potential_cube"] += MAPLE_WOLF_TOKEN_CUBE_RATE;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_cubeex_msg(uid)));
        return;
    }

    if (cid.rfind("maple_empresstokenex_", 0) == 0) {
        if (!check_owner("maple_empresstokenex_")) return;
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            auto it = c.equipment.find("mat_empress_token");
            if (it == c.equipment.end() || it->second <= 0) err = "你沒有女皇象徵。";
            else {
                it->second--;
                if (it->second <= 0) c.equipment.erase(it);
                c.equipment["potential_cube"] += MAPLE_EMPRESS_TOKEN_CUBE_RATE;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_cubeex_msg(uid)));
        return;
    }

    if (cid.rfind("maple_flametokenex_", 0) == 0) {
        if (!check_owner("maple_flametokenex_")) return;
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            auto it = c.equipment.find("mat_flame_demon_token");
            if (it == c.equipment.end() || it->second <= 0) err = "你沒有炎魔象徵。";
            else {
                it->second--;
                if (it->second <= 0) c.equipment.erase(it);
                c.equipment["potential_cube"] += MAPLE_FLAME_TOKEN_CUBE_RATE;
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_cubeex_msg(uid)));
        return;
    }

    // maple_ohenhcube_<uid>_<enh_id>：有潛能／強化過的副武器換方塊 → 先顯示確認頁
    if (cid.rfind("maple_ohenhcube_", 0) == 0) {
        if (!check_owner("maple_ohenhcube_")) return;
        std::string rest = cid.substr(std::string("maple_ohenhcube_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        int enh_id = std::atoi(rest.c_str() + sep + 1);
        ev.reply(dpp::ir_update_message, cm(make_maple_ohenhcube_confirm_msg(uid, enh_id)));
        return;
    }
    // maple_ohenhcubeok_<uid>_<enh_id>：確認後才真的換（重新檢查還在、沒穿在身上）
    if (cid.rfind("maple_ohenhcubeok_", 0) == 0) {
        if (!check_owner("maple_ohenhcubeok_")) return;
        std::string rest = cid.substr(std::string("maple_ohenhcubeok_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        int enh_id = std::atoi(rest.c_str() + sep + 1);
        std::string result;
        bool ok = false;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            auto eit = std::find_if(c.enh_items.begin(), c.enh_items.end(),
                                    [&](const MapleEnhItem& e) { return e.id == enh_id; });
            const MapleItemDef* it = (eit != c.enh_items.end()) ? maple_find_item(eit->base_key) : nullptr;
            if (!it || it->slot != "offhand")          result = "❌ 找不到這件副武器（可能已經換掉或交易掉了）。";
            else if (maple_enh_is_equipped(c, enh_id)) result = "❌ 這件副武器正穿在身上，請先脫下來。";
            else {
                std::string label = maple_enh_offhand_label(*eit);
                int rate = maple_offhand_cube_rate(*it);
                c.enh_items.erase(eit);
                c.equipment["potential_cube"] += rate;
                result = "✅ 已把 **" + label + "** 換成 💎 " + std::to_string(rate) + " 顆潛能方塊。";
                ok = true;
            }
        }
        if (ok) save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_cubeex_msg(uid, result)));
        return;
    }

    // maple_ohcubeex_<uid>_<key>：備用副武器換潛能方塊（10等新手訓練用50顆／30等正式版100顆，每次消耗1個）
    if (cid.rfind("maple_ohcubeex_", 0) == 0) {
        std::string rest = cid.substr(std::string("maple_ohcubeex_").size());
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            const MapleItemDef* it = maple_find_item(key);
            auto eit = c.equipment.find(key);
            if (!it || it->slot != "offhand") err = "這不是副武器。";
            else if (eit == c.equipment.end() || eit->second <= 0) err = "你沒有「" + it->name + "」。";
            else {
                eit->second--;
                if (eit->second <= 0) c.equipment.erase(eit);
                c.equipment["potential_cube"] += maple_offhand_cube_rate(*it);
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_cubeex_msg(uid)));
        return;
    }

    if (cid.rfind("maple_apbuyreset_", 0) == 0) {
        if (!check_owner("maple_apbuyreset_")) return;
        MapleCharacter c = maple_get_or_create(uid);
        if (maple_is_adventuring(c)) { ask_end_adv(c, "調整能力值"); return; }
        if (c.coins < MAPLE_AP_BUYRESET_COST) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 瘋幣不足！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_apbuyreset_confirm_msg(uid)));
        return;
    }

    if (cid.rfind("maple_j1open_", 0) == 0) {
        if (!check_owner("maple_j1open_")) return;
        MapleCharacter c = maple_get_or_create(uid);
        if (!maple_can_first_job(c)) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 還不能轉職！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_job1_select_msg(uid)));
        return;
    }

    if (cid.rfind("maple_j1pick_", 0) == 0) {
        std::string rest = cid.substr(13);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string job_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        if (!maple_find_job(job_key) || maple_find_job(job_key)->tier != 1) return;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (!maple_can_first_job(c)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 還不能轉職！").set_flags(dpp::m_ephemeral))); return;
            }
            c.job = job_key;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_home_msg(uid, dn, av)));
        return;
    }

    if (cid.rfind("maple_j2open_", 0) == 0) {
        if (!check_owner("maple_j2open_")) return;
        MapleCharacter c = maple_get_or_create(uid);
        if (!maple_can_second_job(c)) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 還不能二轉！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_job2_select_msg(uid)));
        return;
    }

    if (cid.rfind("maple_j2pick_", 0) == 0) {
        std::string rest = cid.substr(13);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string job_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        const MapleJobDef* jd = maple_find_job(job_key);
        if (!jd || jd->tier != 2) return;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (!maple_can_second_job(c) || jd->parent != c.job) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 還不能二轉！").set_flags(dpp::m_ephemeral))); return;
            }
            c.job = job_key;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_home_msg(uid, dn, av)));
        return;
    }

    if (cid.rfind("maple_j3open_", 0) == 0) {
        if (!check_owner("maple_j3open_")) return;
        MapleCharacter c = maple_get_or_create(uid);
        if (!maple_can_third_job(c)) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 還不能三轉！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_job3_select_msg(uid)));
        return;
    }

    if (cid.rfind("maple_j4open_", 0) == 0) {
        if (!check_owner("maple_j4open_")) return;
        MapleCharacter c = maple_get_or_create(uid);
        if (!maple_can_fourth_job(c)) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 還不能四轉！").set_flags(dpp::m_ephemeral))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_job4_quest_msg(uid)));
        return;
    }

    if (cid.rfind("maple_j4visit_", 0) == 0) {
        if (!check_owner("maple_j4visit_")) return;
        MapleCharacter c = maple_get_or_create(uid);
        if (!maple_can_fourth_job(c) || c.job4_stage != 2) {
            ev.reply(dpp::ir_update_message, cm(make_maple_job4_quest_msg(uid))); return;
        }
        ev.reply(dpp::ir_update_message, cm(make_maple_job4_quest_msg(uid, true)));
        return;
    }

    // maple_j4pay_<uid>_<stage>：四轉任務第三階段，上交五百萬瘋幣給女神使徒
    if (cid.rfind("maple_j4pay_", 0) == 0) {
        std::string rest = cid.substr(12);
        size_t s1 = rest.find('_');
        if (s1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, s1)));
        int stage = 0;
        try { stage = std::stoi(rest.substr(s1 + 1)); } catch (...) { return; }
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (!maple_can_fourth_job(c)) err = "還不能四轉！";
            else if (stage != 2 || c.job4_stage != 2) err = "任務進度已經變動，請重新開啟四轉畫面。";
            else if (c.coins < MAPLE_JOB4_APOSTLE_FEE) err = "瘋幣不足！";
            else { c.coins -= MAPLE_JOB4_APOSTLE_FEE; c.job4_stage = 3; }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_job4_quest_msg(uid)));
        return;
    }

    // maple_j4give_<uid>_<stage>_<itemkey>：四轉任務上交道具（stage 用來擋重複點擊／舊訊息）
    if (cid.rfind("maple_j4give_", 0) == 0) {
        std::string rest = cid.substr(13);
        size_t s1 = rest.find('_');
        if (s1 == std::string::npos) return;
        size_t s2 = rest.find('_', s1 + 1);
        if (s2 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, s1)));
        int stage = 0;
        try { stage = std::stoi(rest.substr(s1 + 1, s2 - s1 - 1)); } catch (...) { return; }
        std::string key = rest.substr(s2 + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string err;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            int cur = c.job4_stage < 0 ? 0 : c.job4_stage;
            std::vector<std::string> allowed;
            if (cur == 0) allowed = {"etc_hunter_hat"};
            else if (cur == 1) allowed = maple_job4_mediums(c.job);
            else if (cur == 3) allowed = {"etc_cube_essence"};
            auto eit = c.equipment.find(key);
            if (!maple_can_fourth_job(c)) err = "還不能四轉！";
            else if (stage != cur || std::find(allowed.begin(), allowed.end(), key) == allowed.end())
                err = "任務進度已經變動，請重新開啟四轉畫面。";
            else if (eit == c.equipment.end() || eit->second <= 0) err = "你沒有這個道具。";
            else {
                eit->second--;
                if (eit->second <= 0) c.equipment.erase(eit);
                if (cur == 1) c.job4_medium = key;
                c.job4_stage = cur + 1;
                if (c.job4_stage == 4) {
                    c.bonus_sp += 5; c.bonus_ap += 5; // 完成四轉任務獎勵
                    if (c.job == "dagger_kid" && c.job4_medium == "etc_poison_shroom") {
                        c.equipment["oh_poison_vial_120"]++; // 蝮蛇專用副武器：毒藥瓶
                        maple_auto_unequip_invalid_offhand_locked(c); // 舊雙刀不再符合條件，自動卸下還給背包
                    }
                }
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_job4_quest_msg(uid)));
        return;
    }

    if (cid.rfind("maple_j3pick_", 0) == 0) {
        std::string rest = cid.substr(13);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
        std::string job_key = rest.substr(sep + 1);
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        const MapleJobDef* jd = maple_find_job(job_key);
        if (!jd || jd->tier != 3) return;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (!maple_can_third_job(c) || jd->parent != c.job) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 還不能三轉！").set_flags(dpp::m_ephemeral))); return;
            }
            c.job = job_key;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_home_msg(uid, dn, av)));
        return;
    }
}

void handle_maple_button(const dpp::button_click_t& ev) {
    try {
        handle_maple_button_impl(ev, ev.custom_id);
    } catch (const std::exception& e) {
        FILE* f = fopen("C:\\bot_debug.txt", "a");
        if (f) {
            fprintf(f, "[maple_button EXCEPTION] cid=%s what=%s\n",
                    ev.custom_id.c_str(), e.what());
            fclose(f);
        }
        try {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("⚠️ 這個操作發生錯誤，請稍後再試。").set_flags(dpp::m_ephemeral)));
        } catch (...) {}
    }
}

// ─── Select menus ────────────────────────────────────────────────────────────

void handle_maple_select(const dpp::select_click_t& ev, dpp::snowflake uid) {
    const std::string& cid = ev.custom_id;

    // maple_ranksel_<uid>　值＝選中的職業分類 key（排行榜職業篩選）
    if (cid.rfind("maple_ranksel_", 0) == 0) {
        dpp::snowflake owner(std::stoull(cid.substr(std::string("maple_ranksel_").size())));
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string filter = ev.values.empty() ? std::string("all") : ev.values[0];
        ev.reply(dpp::ir_update_message, cm(make_maple_rank_msg(uid, 0, filter)));
        return;
    }

    // maple_skillsel_<uid>　值＝選中的轉職層級（"0"/"1"/"2"）
    if (cid.rfind("maple_skillsel_", 0) == 0) {
        dpp::snowflake owner(std::stoull(cid.substr(std::string("maple_skillsel_").size())));
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string tab = ev.values.empty() ? std::string() : ev.values[0];
        ev.reply(dpp::ir_update_message, cm(make_maple_skill_msg(uid, tab)));
        return;
    }

    // maple_eqshopsel_<uid>_<mode>　值＝選中的分類 key
    if (cid.rfind("maple_eqshopsel_", 0) == 0) {
        std::string rest = cid.substr(16);
        size_t s1 = rest.find('_');
        if (s1 == std::string::npos) return;
        dpp::snowflake owner(std::stoull(rest.substr(0, s1)));
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::string mode = rest.substr(s1 + 1);
        std::string cat  = ev.values.empty() ? std::string() : ev.values[0];
        ev.reply(dpp::ir_update_message, cm(make_maple_eqshop_msg(uid, mode, cat, 0)));
        return;
    }

    // maple_advbracket_<uid>　值＝選中的等級區間 index
    if (cid.rfind("maple_advbracket_", 0) == 0) {
        dpp::snowflake owner(std::stoull(cid.substr(17)));
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        int bracket = 0;
        try { if (!ev.values.empty()) bracket = std::stoi(ev.values[0]); } catch (...) {}
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            maple_data[uid].adv_last_bracket = bracket;
        }
        save_maple_data();
        ev.reply(dpp::ir_update_message, cm(make_maple_adv_region_list_msg(uid, bracket)));
        return;
    }
}

// ─── 輸入框（目前只有突襲首領猜數字）─────────────────────────────────────────
void handle_maple_modal(const dpp::form_submit_t& ev)
{
    const std::string& cid = ev.custom_id;
    dpp::snowflake uid = ev.command.get_issuing_user().id;

    // 統帥輸入分配陣營技能點：maple_factionptsm_<uid>，欄位 atk / exp / coin
    if (cid.rfind("maple_factionptsm_", 0) == 0) {
        dpp::snowflake owner(std::stoull(cid.substr(std::string("maple_factionptsm_").size())));
        if (owner != uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
        }
        std::map<std::string, std::string> vals;
        for (auto& row : ev.components) {
            if (std::holds_alternative<std::string>(row.value)) vals[row.custom_id] = std::get<std::string>(row.value);
            for (auto& sub : row.components)
                if (std::holds_alternative<std::string>(sub.value)) vals[sub.custom_id] = std::get<std::string>(sub.value);
        }
        auto parse = [&](const std::string& k, int& out) -> bool {
            auto it = vals.find(k);
            if (it == vals.end()) return false;
            try { size_t pos = 0; out = std::stoi(it->second, &pos); return pos == it->second.size() && out >= 0; }
            catch (...) { return false; }
        };
        int atk = 0, exp = 0, coin = 0;
        std::string err;
        if (!parse("atk", atk) || !parse("exp", exp) || !parse("coin", coin)) err = "請在三格都填 0 以上的整數。";
        else {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto& c = maple_data[uid];
            if (c.faction_key.empty()) err = "你目前沒有加入任何陣營！";
            else if (maple_faction_commander_locked(c.faction_key) != uid) err = "只有統帥可以分配陣營技能點。";
            else {
                MapleFactionState& st = maple_faction_state[c.faction_key];
                if (atk > MAPLE_FACTION_MAX_PTS || exp > MAPLE_FACTION_MAX_PTS || coin > MAPLE_FACTION_MAX_PTS)
                    err = "每一項最多只能分配 " + std::to_string(MAPLE_FACTION_MAX_PTS) + " 點。";
                else if ((int64_t)atk + exp + coin > st.level)
                    err = "總共只有 " + std::to_string(st.level) + " 點，你填了 " + std::to_string(atk + exp + coin) + " 點。";
                else { st.atk_pts = atk; st.exp_pts = exp; st.coin_pts = coin; }
            }
        }
        if (!err.empty()) {
            ev.reply(dpp::ir_update_message, cm(make_maple_faction_commander_msg(uid, 0, "❌ " + err)));
            return;
        }
        save_maple_faction_state();
        ev.reply(dpp::ir_update_message, cm(make_maple_faction_commander_msg(uid, 0, "✅ 已更新陣營技能點分配")));
        return;
    }

    if (cid.rfind("maple_raidguessm_", 0) != 0) return;
    std::string rest = cid.substr(17);
    size_t sep = rest.find('_');
    if (sep == std::string::npos) return;
    dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
    std::string room_id = rest.substr(sep + 1);
    if (owner != uid) {
        ev.reply(dpp::ir_channel_message_with_source,
            cm(dpp::message("❌ 這不是你的角色！").set_flags(dpp::m_ephemeral))); return;
    }
    std::string input;
    for (auto& row : ev.components) {
        if (std::holds_alternative<std::string>(row.value)) input = std::get<std::string>(row.value);
        for (auto& sub : row.components)
            if (std::holds_alternative<std::string>(sub.value)) input = std::get<std::string>(sub.value);
    }
    input.erase(std::remove_if(input.begin(), input.end(), [](unsigned char ch){ return std::isspace(ch); }), input.end());
    if (!guess_valid(input)) {
        ev.reply(dpp::ir_channel_message_with_source,
            cm(dpp::message("❌ 請輸入 4 個不重複的數字，例如 `0123`（這次不算次數）").set_flags(dpp::m_ephemeral))); return;
    }

    bool failed = false;
    std::string fail_text;
    dpp::snowflake announce_ch = 0;
    std::vector<dpp::snowflake> member_uids;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        MapleRaidRoom* room = maple_find_raid_room(room_id);
        if (room && maple_raid_apply_guess_locked(*room, uid, input, time(nullptr)) == MRG_FAILED) {
            const MapleRaidBossDef* boss = maple_find_raid_boss(room->boss_key);
            failed = true;
            announce_ch = room->channel_id;
            fail_text = "## 💥 突襲失敗 — " + (boss ? boss->name : room->boss_key) + "\n<@"
                      + std::to_string((uint64_t)uid) + "> " + std::to_string(MAPLE_RAID_GUESS_MAX_TRIES)
                      + " 次都沒有猜中（答案是 `" + room->guess_secret + "`），隊伍被擊退了。\n"
                      + "本次不消耗突襲次數，可以重新組隊挑戰。\n隊員：";
            for (auto& m : room->members) {
                member_uids.push_back(m.uid);
                fail_text += m.display_name + " ";
                auto it = maple_data.find(m.uid);
                if (it != maple_data.end()) it->second.raid_room_id.clear();
            }
            maple_raid_rooms.erase(room_id);
        }
    }
    save_maple_raid_rooms();
    if (!failed) {
        ev.reply(dpp::ir_update_message, cm(make_maple_raid_status_msg(uid, room_id)));
        return;
    }
    save_maple_data();
    ev.reply(dpp::ir_update_message, cm(make_maple_ambush_msg(uid)));
    auto dm_all = [fail_text, member_uids]() {
        for (auto mu : member_uids) g_bot->direct_message_create(cm(mu), cm(dpp::message(fail_text)));
    };
    if (!announce_ch) { dm_all(); return; }
    dpp::message msg(announce_ch, fail_text);
    g_bot->message_create(cm(msg), [dm_all](const dpp::confirmation_callback_t& cb) { if (cb.is_error()) dm_all(); });
}

// ─── 擁有者專用「123」：自己參加的突襲，輪到自己簽到時 5~20 秒內自動簽到；其他機制（猜數字、輪盤）私訊提醒 ───
// 由 main.cpp 每 3 秒呼叫一次（只有 g_owner_raid_auto 開著才會叫）。自動簽到排程只放記憶體，重開後重新排即可。
void maple_owner_raid_auto_tick(dpp::snowflake owner) {
    static std::map<std::string, time_t> checkin_due;   // room_id → 預定自動簽到的時間
    static std::set<std::string> reminded;             // 已私訊過的「房間＋機制＋時間點」
    time_t now = time(nullptr);
    std::vector<std::string> dms;
    bool changed = false;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        std::set<std::string> alive;
        for (auto& [id, room] : maple_raid_rooms) {
            if (room.state != "fighting" || !maple_raid_room_has_member(room, owner)) continue;
            { int64_t a0 = room.accum_secs; time_t r0 = room.resume_at;
              maple_raid_progress_secs_locked(room, now); // 先把時鐘推到現在，才知道有沒有開新的關卡
              if (room.accum_secs != a0 || room.resume_at != r0) changed = true; }
            const MapleRaidBossDef* boss = maple_find_raid_boss(room.boss_key);
            std::string where = (boss ? boss->name : room.boss_key) + "（<#" + std::to_string((uint64_t)room.channel_id) + ">）";
            std::string stamp = id + "|" + std::to_string(room.accum_secs);

            // 簽到：輪到自己 → 隨機 5~20 秒後自動簽
            if (room.resume_at <= 0 && maple_raid_can_checkin(room, boss, owner)) {
                alive.insert(id);
                auto it = checkin_due.find(id);
                if (it == checkin_due.end()) {
                    checkin_due[id] = now + std::uniform_int_distribution<int>(5, 20)(maple_wb_rng());
                } else if (now >= it->second) {
                    if (maple_raid_do_checkin_locked(room, owner, now)) changed = true;
                    checkin_due.erase(it);
                    alive.erase(id);
                }
            }
            if (room.resume_at > 0) continue;
            // 猜數字輪到自己
            if (room.guess_active && room.guess_uid == owner && reminded.insert(stamp + "|guess").second)
                dms.push_back("🔢 " + where + " 輪到你**猜數字**了！");
            // 輪盤對決輪到自己
            if (room.rd_active && room.rd_call_uid == 0 && room.rd_uid == owner
                && reminded.insert(stamp + "|rd|" + std::to_string(room.rd_is_retry ? 2 : 1)).second)
                dms.push_back("🔫 " + where + " 輪到你**輪盤對決**了！");
            // 輪盤等人按「呼叫隊友」
            if (room.rd_active && room.rd_call_uid != 0 && reminded.insert(stamp + "|rdcall").second)
                dms.push_back("📣 " + where + " 輪盤對決輸了，等人按**呼叫隊友**"
                              + std::string(room.rd_call_uid == owner ? "（下一位是你）" : "") + "！");
        }
        for (auto it = checkin_due.begin(); it != checkin_due.end();) it = alive.count(it->first) ? std::next(it) : checkin_due.erase(it);
        if (reminded.size() > 2000) reminded.clear();
    }
    if (changed) save_maple_raid_rooms();
    for (auto& t : dms) g_bot->direct_message_create(cm(owner), cm(dpp::message(t)));
}
