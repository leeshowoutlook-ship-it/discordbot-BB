#ifdef _WIN32
#include <process.h> // _getpid()：用來幫 srand() 加一點熵，避免短時間內連續重啟拿到同一個 seed
#else
#include <unistd.h>  // getpid()：非 Windows 平台的對應函式
#define _getpid getpid
#endif
#include <fstream>
#include <filesystem>
#include <thread> // 記錄 slash command 註冊結果用（guild_bulk_command_create 本身沒有掛 callback 會靜默失敗）
#include "helpers.h"
#include "giveaway.h"
#include "redpacket.h"
#include "bjstats.h"
// blackjack.h → moved to handlers_bj.cpp
#include "dice.h"
#include "pet.h"
#include "shop.h"
#include "help.h"
#include "warn.h"
#include "persistence.h"
#include "auction.h"
#include "wolfplayerstats.h"
#include "onwstats.h"
// monster.h moved to handlers_hunt.cpp
#include "shoot.h"
#include "rocket.h"
#include "scroll.h"
#include "scratch.h"
#include "roulette_eu.h"
#include "wallet.h"
#include "bank.h"
// raid.h, darkdragon.h, undercover.h → moved to handlers_raid.cpp / handlers_uc.cpp
#include "ucstats.h"
#include "guess.h"
#include "rl_stats.h"
#include "adventure.h"
#include "rps.h"
#include "enhance.h"
#include "stock.h"
#include "stockroom.h"
#include "announcement.h"
#include "devmsg.h"
#include "itemsearch.h"
#include "officer.h"
#include "signin.h"
#include "settings.h"
#include "handler_decls.h"

// ─── 楓之谷世界養成系統：經驗活動 helpers ───────────────────────────────────────
static std::string fmt_exp_mult(double v) {
    char buf[32]; snprintf(buf, sizeof(buf), "%.2f", v);
    std::string s(buf);
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}
// 開啟新經驗活動前的確認視窗：會覆蓋掉上一次（不管是還在進行中還是已結束）的設定，先確認一次。
static dpp::message make_expevent_start_confirm_msg(double mult, time_t until, bool was_active,
                                                     const std::vector<std::pair<int, double>>& tiers = {}) {
    std::string warn = was_active
        ? "⚠️ **目前有正在進行的經驗活動！** 開啟新的活動會覆蓋掉目前的設定，確定要這麼做嗎？"
        : "⚠️ 開啟新的經驗活動會覆蓋掉上一次的設定，確定要開啟嗎？";
    warn += "\n倍率 " + exp_tiers_desc(tiers, mult) + "，持續到 <t:" + std::to_string((int64_t)until) + ":f>（<t:"
          + std::to_string((int64_t)until) + ":R>）";
    dpp::message m; m.set_content(warn);
    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("✅ 確定開啟").set_id("expevent_startok_" + std::to_string((int64_t)llround(mult * 100))
            + "_" + std::to_string((int64_t)until) + (tiers.empty() ? "" : "_" + exp_tiers_encode(tiers))).set_style(dpp::cos_success));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("❌ 取消").set_id("expevent_startno").set_style(dpp::cos_secondary));
    m.add_component(row);
    return m;
}

// ─── 楓之谷世界養成系統：掉落活動 ───────────────────────────────────────────────
// 日期參數：支援 parse_si_deadline 的所有格式（HH:MM／Xm／Xh／M/D HH:MM），另外只寫 M/D 代表那天 23:59:59 結束。
static time_t parse_drop_event_until(std::string s) {
    while (!s.empty() && s.front() == ' ') s.erase(0, 1);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    if (s.find('/') != std::string::npos && s.find(' ') == std::string::npos) s += " 23:59:59";
    return parse_si_deadline(s);
}
static std::string drop_event_status_text() {
    if (maple_drop_event.until > time(nullptr) && maple_drop_event.mult > 0)
        return "📅 掉落活動進行中：野外首領每次擊殺掉 **" + std::to_string(maple_drop_event.mult)
             + "** 個該首領寶箱，到 <t:" + std::to_string((int64_t)maple_drop_event.until) + ":f>（<t:"
             + std::to_string((int64_t)maple_drop_event.until) + ":R>）";
    return "目前沒有進行中的掉落活動。";
}
// 設定掉落活動：mult 0＝結束；2／3＝每次擊殺給幾個寶箱。回傳要回覆的文字。
static std::string drop_event_apply(int mult, const std::string& date_arg) {
    if (mult == 0) {
        bool was = maple_drop_event.until > time(nullptr);
        { std::lock_guard<std::mutex> lk(data_mutex); maple_drop_event.mult = 0; maple_drop_event.until = 0; }
        maple_save_drop_event();
        return was ? "✅ 掉落活動已結束。" : "目前沒有進行中的掉落活動。";
    }
    if (mult != 2 && mult != 3) return "❌ 倍率只能填 0（結束）、2 或 3！";
    if (date_arg.empty()) return "❌ 請填結束日期，例：`!掉落活動 2 11/10`（11/10 當天結束）或 `!掉落活動 3 11/10 22:00`";
    time_t until = parse_drop_event_until(date_arg);
    if (until <= time(nullptr)) return "❌ 日期格式錯誤或已經過去。格式：M/D、M/D HH:MM、HH:MM、Xh、Xm";
    { std::lock_guard<std::mutex> lk(data_mutex); maple_drop_event.mult = mult; maple_drop_event.until = until; }
    maple_save_drop_event();
    return "✅ 掉落活動開始！養成「野外首領」每次擊殺改為掉落 **" + std::to_string(mult)
         + "** 個該首領的寶箱（瘋幣、經驗值照常），持續到 <t:" + std::to_string((int64_t)until) + ":f>（<t:"
         + std::to_string((int64_t)until) + ":R>）";
}

// ─── 禁止領取的討論串 ──────────────────────────────────────────────────────────
// 這個討論串裡 !領取／/領取 直接拒絕，而且自動記一次警告。回傳 true 代表已經擋下來，
// out_msg 填好要回覆的訊息；呼叫端收到 true 就不要再呼叫 handle_claim()。
// 停用警告的伺服器：不能新增警告（!警告、/警告、禁止領取討論串的自動警告都不記），警告榜單照常可以看
static bool warn_disabled_guild(dpp::snowflake gid) {
    static const std::set<uint64_t> DISABLED = { 1383364102826496000ULL }; // 一起瘋之谷
    return DISABLED.count((uint64_t)gid) > 0;
}
static const char* WARN_DISABLED_MSG = "🔒 本伺服器未開放警告功能";

static bool claim_blocked_warn(dpp::snowflake uid, dpp::snowflake ch, dpp::message& out_msg, dpp::snowflake gid = 0) {
    if (cfg.claim_blocked_thread_id.empty() || std::to_string((uint64_t)ch) != cfg.claim_blocked_thread_id)
        return false;
    if (warn_disabled_guild(gid)) { // 照樣擋下領取，但不記警告
        out_msg = dpp::message("❌ 這個討論串禁止使用 !領取／/領取");
        return true;
    }
    std::string target_name = "<@" + std::to_string((uint64_t)uid) + ">";
    out_msg = handle_warn(uid, target_name, "在禁止領取的討論串使用 !領取／/領取");
    return true;
}

// ─── Trade helpers ────────────────────────────────────────────────────────────

// 強化裝備的交易用假ID（MV_ENH_TRADE_ID_BASE + enh_items[].id）解析成 key 格式 "mvenh:<id>"。
// 這個 key 只在交易相關函式裡認得，用來跟一般「全域唯一道具ID」的 key 區分。
static bool mv_enh_key_id(const std::string& key, int& id_out) {
    if (key.rfind("mvenh:", 0) != 0) return false;
    try { id_out = std::stoi(key.substr(6)); } catch (...) { return false; }
    return true;
}

// Unified item lookup by numeric ID — checks virtual items, gacha equipment, stocks, then mv（卷軸／裝備／強化實例）。
// owner_uid：只有在 id 落在強化裝備交易ID區段時才需要（要知道是「誰」的第幾號強化實例）。
// already_locked：呼叫端是否已經持有 data_mutex（楓之谷交易確認流程在鎖內重新驗證時會是 true，避免自我死鎖）。
static std::pair<std::string,std::string> trade_item_info(int id, dpp::snowflake owner_uid = 0, bool already_locked = false) {
    if (!id) return {"",""};
    if (mv_is_enh_trade_id(id)) {
        if (!owner_uid) return {"",""};
        std::string k, n;
        int enh_id = mv_enh_id_from_trade_id(id);
        bool ok = already_locked ? mv_locked_resolve_enh_item(owner_uid, enh_id, k, n)
                                  : mv_resolve_enh_item(owner_uid, enh_id, k, n);
        return ok ? std::make_pair(k, n) : std::make_pair(std::string(), std::string());
    }
    if (auto* vi = find_virtual_item_by_id(id)) return {vi->key, vi->name};
    if (auto* gi = find_gacha_item_by_id(id))   return {gi->key, gi->name};
    if (auto* sd = find_stock_def_by_id(id))    return {sd->key, sd->name};
    { std::string k, n; if (mv_item_info(id, k, n)) return {k, n}; }
    return {"",""};
}

static bool trade_is_stock(const std::string& key) { return key.rfind("stock_", 0) == 0; }
static bool trade_is_mv(const std::string& key) { return mv_is_item_key(key) || key.rfind("mvenh:", 0) == 0; }

// 是否持有至少 qty 個道具／股數。呼叫前不可持有 data_mutex（自己上鎖）。
static bool trade_has_item(dpp::snowflake uid, const std::string& key, int64_t qty) {
    { int enh_id; if (mv_enh_key_id(key, enh_id)) {
        std::lock_guard<std::mutex> lk(data_mutex);
        return mv_locked_has_enh_item(uid, enh_id);
    } }
    if (trade_is_mv(key)) return mv_has_item(uid, key, qty);
    std::lock_guard<std::mutex> lk(data_mutex);
    if (trade_is_stock(key)) {
        auto pit = player_stocks.find(uid);
        if (pit == player_stocks.end()) return false;
        auto hit = pit->second.find(key);
        return hit != pit->second.end() && hit->second.shares >= qty;
    }
    auto it = inventory_data.find(uid);
    return it != inventory_data.end() && it->second.count(key) && it->second.at(key) >= qty;
}

// 執行道具／股票的轉移。呼叫前必須持有 data_mutex。
static void trade_transfer_item(dpp::snowflake from_uid, dpp::snowflake to_uid, const std::string& key, int64_t qty) {
    { int enh_id; if (mv_enh_key_id(key, enh_id)) { mv_locked_transfer_enh_item(from_uid, to_uid, enh_id); return; } }
    if (trade_is_mv(key)) { mv_locked_transfer_item(from_uid, to_uid, key, qty); return; }
    if (trade_is_stock(key)) {
        auto& fh = player_stocks[from_uid][key];
        auto& th = player_stocks[to_uid][key];
        int64_t total_cost = th.avg_cost * th.shares + fh.avg_cost * qty;
        th.shares += qty;
        th.avg_cost = th.shares > 0 ? total_cost / th.shares : 0;
        fh.shares -= qty;
        if (fh.shares <= 0) { fh.shares = 0; fh.avg_cost = 0; }
        return;
    }
    inventory_data[from_uid][key] -= qty;
    inventory_data[to_uid][key]   += qty;
    if (key == "col_rd_lovebook") inventory_data[from_uid]["_lovebook_unlocked"] = 0;
    if (key == "recover_fatigue_cursed") { // 交易出去後變回一般高級強效咖啡
        inventory_data[to_uid]["recover_fatigue_cursed"] -= qty;
        inventory_data[to_uid]["recover_fatigue"]         += qty;
    }
}

// 是否禁止交易此道具。貓哥的戀愛教典預設不可交易，需先在背包「特殊」分頁付 2000 碼解鎖一次。
// 呼叫前不可持有 data_mutex（自己上鎖）。
static bool trade_item_blocked(dpp::snowflake uid, const std::string& key) {
    if (key == "orb_ticket") return true;
    if (key == "col_rd_lovebook") {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto it = inventory_data.find(uid);
        if (it != inventory_data.end()) {
            auto jt = it->second.find("_lovebook_unlocked");
            if (jt != it->second.end() && jt->second > 0) return false;
        }
        return true;
    }
    return false;
}

// ─── 拍賣行專用：一律要求呼叫前已經持有 data_mutex ─────────────────────────────
// (跟上面 trade_has_item/trade_transfer_item/trade_item_blocked 不同，那三個是「自己上鎖」，
//  拍賣成交/取消要在同一個鎖裡面判斷+扣款+給道具一次做完，不能呼叫會自己上鎖的版本，會自我死鎖。)
static bool auction_locked_item_blocked(dpp::snowflake uid, const std::string& key) {
    if (key == "orb_ticket") return true;
    if (key == "hunt_scroll" || key == "weekly_hunt_scroll") return true;
    if (key == "col_rd_lovebook") {
        auto it = inventory_data.find(uid);
        if (it != inventory_data.end()) {
            auto jt = it->second.find("_lovebook_unlocked");
            if (jt != it->second.end() && jt->second > 0) return false;
        }
        return true;
    }
    return false;
}
static bool auction_locked_has_item(dpp::snowflake uid, const std::string& key, int64_t qty) {
    if (trade_is_mv(key)) return mv_locked_has_item(uid, key, qty);
    if (trade_is_stock(key)) {
        auto pit = player_stocks.find(uid);
        if (pit == player_stocks.end()) return false;
        auto hit = pit->second.find(key);
        return hit != pit->second.end() && hit->second.shares >= qty;
    }
    auto it = inventory_data.find(uid);
    return it != inventory_data.end() && it->second.count(key) && it->second.at(key) >= qty;
}
static void auction_locked_take_item(dpp::snowflake uid, const std::string& key, int64_t qty) {
    if (trade_is_mv(key)) { mv_locked_give_item(uid, key, -qty); return; }
    if (trade_is_stock(key)) { player_stocks[uid][key].shares -= qty; return; }
    inventory_data[uid][key] -= qty;
}
static void auction_locked_give_item(dpp::snowflake uid, const std::string& key, int64_t qty) {
    if (trade_is_mv(key)) { mv_locked_give_item(uid, key, qty); return; }
    if (trade_is_stock(key)) { player_stocks[uid][key].shares += qty; return; }
    inventory_data[uid][key] += qty;
}
static int64_t auction_locked_get_currency(dpp::snowflake uid, const std::string& cur) {
    if (cur == "coins") return mv_locked_get_coins(uid);
    return chip_data.count(uid) ? chip_data[uid].chips : 0;
}
static void auction_locked_add_currency(dpp::snowflake uid, const std::string& cur, int64_t amt) {
    if (cur == "coins") mv_locked_add_coins(uid, amt);
    else chip_data[uid].chips += amt;
}
// 拍賣成交/取消統一存檔（保守全存，反正這種操作不會太頻繁）
static void auction_save_all() {
    save_auction();
    save_chips();
    save_inventory();
    mv_save_data();
}

// 退回一筆訂單：求售退款、掛售退道具（強化裝備整件放回）。呼叫前需持有 data_mutex。
static void auction_locked_refund(const AuctionListing& a) {
    if (a.is_buy)        auction_locked_add_currency(a.uid, a.currency, a.price);
    else if (a.has_enh)  mv_locked_put_enh_item(a.uid, a.enh);
    else                 auction_locked_give_item(a.uid, a.item_key, a.qty);
}
// 顯示名稱：強化裝備用託管中的實例算（含強化徽章），其他用刊登時的名稱
static std::string auction_item_name(const AuctionListing& a) {
    return a.has_enh ? mv_enh_display_name(a.enh) : a.item_name;
}
// 道具素質／效果說明：寵物裝備（含寶珠）、寵物道具、養成裝備（含強化與潛能）、卷軸。沒有可顯示的回傳空字串。
static std::string auction_item_detail(const AuctionListing& a) {
    if (a.has_enh) return mv_item_detail_text("", &a.enh);
    if (const GachaItem* gi = find_gacha_item(a.item_key)) {
        std::string t = rarity_label(gi->rarity) + "　" + slot_label(gi->slot);
        if (!gi->set_name.empty()) t += "　套裝：" + gi->set_name;
        std::string st = stat_label(*gi);
        if (!st.empty()) t += "\n" + st;
        return t;
    }
    for (auto& vi : VIRTUAL_ITEMS) if (vi.key == a.item_key) return vi.desc;
    if (trade_is_mv(a.item_key)) return mv_item_detail_text(a.item_key);
    return "";
}
// 每一行前面加 "-# "（Discord 小字）
static std::string auction_small_text(const std::string& t) {
    std::string out, line;
    for (size_t i = 0; i <= t.size(); i++) {
        if (i == t.size() || t[i] == '\n') {
            if (!line.empty()) out += (out.empty() ? "" : "\n") + std::string("-# ") + line;
            line.clear();
        } else line += t[i];
    }
    return out;
}
static std::string auction_time_left(const AuctionListing& a) {
    int64_t left = (int64_t)a.expires_at - (int64_t)time(nullptr);
    if (left <= 0) return "⏳ 即將下架";
    int64_t d = left / 86400, h = (left % 86400) / 3600;
    if (d > 0) return "⏳ 剩 " + std::to_string(d) + " 天 " + std::to_string(h) + " 小時";
    if (h > 0) return "⏳ 剩 " + std::to_string(h) + " 小時";
    return "⏳ 剩 " + std::to_string(std::max<int64_t>(1, left / 60)) + " 分鐘";
}
// 到期自動下架：退回道具／金額，私訊通知刊登者。開機時與每 5 分鐘的計時器呼叫。
static void auction_expire_sweep() {
    time_t now = time(nullptr);
    std::vector<AuctionListing> expired;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto it = auction_listings.begin(); it != auction_listings.end(); ) {
            if (it->second.expires_at > 0 && it->second.expires_at <= now) {
                auction_locked_refund(it->second);
                expired.push_back(it->second);
                it = auction_listings.erase(it);
            } else ++it;
        }
    }
    if (expired.empty()) return;
    auction_save_all();
    for (auto& a : expired) {
        std::string cur = a.currency == "coins" ? "瘋幣" : "籌碼";
        std::string text = "🏛️ 你在拍賣行的" + std::string(a.is_buy ? "求售" : "掛售") + "「" + auction_item_name(a)
                         + "」×" + std::to_string(a.qty) + " 已刊登滿 7 天，自動下架了。\n"
                         + (a.is_buy ? "先扣的 " + std::to_string(a.price) + " " + cur + " 已經退回。"
                                     : std::string("道具已經退回給你。"));
        g_bot->direct_message_create(cm(a.uid), cm(dpp::message(text)));
    }
}

// ─── 拍賣行：畫面 ───────────────────────────────────────────────────────────────

static dpp::message make_auction_home_msg(dpp::snowflake uid) {
    std::string uid_s = std::to_string((uint64_t)uid);
    int64_t my_listings = 0;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [id, a] : auction_listings) if (a.uid == uid) my_listings++;
    }
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xF1, 0xC4, 0x0F));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## 🏛️ 拍賣行\n"
                     "**💰 掛售**：把你的道具刊登出去賣，刊登當下道具會先扣起來，成交才會給對方\n"
                     "**🙋 求售**：出價收購道具，刊登當下籌碼/瘋幣會先扣起來，等別人賣給你\n"
                     "**🔍 逛拍**：看看大家在賣/在收什麼，點進去可以直接成交\n"
                     "-# 每筆訂單刊登 7 天，到期沒成交會自動下架，道具／金額退回給你\n\n"
                     "你目前刊登中：**" + std::to_string(my_listings) + "** 筆（逛拍裡找得到，可以取消）"));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("💰 掛售").set_id("auction_sell_" + uid_s).set_style(dpp::cos_success));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🙋 求售").set_id("auction_buy_" + uid_s).set_style(dpp::cos_primary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🔍 逛拍").set_id("auction_browse_" + uid_s + "_all_all_0").set_style(dpp::cos_secondary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("📋 查看自己訂單").set_id("auction_myorders_" + uid_s + "_0").set_style(dpp::cos_secondary));
    msg.add_component_v2(row);

    dpp::component nav; nav.set_type(dpp::cot_action_row);
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回大廳").set_id("lobby_main_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(nav);
    return msg;
}

static const int AUCTION_PAGE_SIZE = 5;

static dpp::message make_auction_myorders_msg(dpp::snowflake uid, int page) {
    std::string uid_s = std::to_string((uint64_t)uid);
    std::vector<AuctionListing> mine;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [id, a] : auction_listings) if (a.uid == uid) mine.push_back(a);
    }
    std::sort(mine.begin(), mine.end(), [](const AuctionListing& a, const AuctionListing& b) { return a.id > b.id; });
    int total = (int)mine.size();
    int pages = std::max(1, (total + AUCTION_PAGE_SIZE - 1) / AUCTION_PAGE_SIZE);
    if (page < 0) page = 0;
    if (page >= pages) page = pages - 1;
    int start = page * AUCTION_PAGE_SIZE;
    int end   = std::min(start + AUCTION_PAGE_SIZE, total);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xF1, 0xC4, 0x0F));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## 📋 我的訂單（" + std::to_string(page + 1) + "/" + std::to_string(pages) + "）\n共 "
                     + std::to_string(total) + " 筆刊登中"));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    if (total == 0) {
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content("你目前沒有刊登中的訂單。"));
    }
    for (int i = start; i < end; i++) {
        auto& a = mine[i];
        std::string cur = a.currency == "coins" ? "瘋幣" : "籌碼";
        std::string text = std::string(a.is_buy ? "🙋 求售" : "💰 掛售") + "　**" + auction_item_name(a) + "**　ID:`"
                          + std::to_string(a.item_id) + "`　×" + std::to_string(a.qty) + "\n"
                          + (a.is_buy ? "願付：" : "要價：") + std::to_string(a.price) + " " + cur
                          + "　" + auction_time_left(a);
        { std::string d = auction_item_detail(a); if (!d.empty()) text += "\n" + auction_small_text(d); }
        container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label("查看").set_id("auction_view_" + uid_s + "_" + std::to_string(a.id))
                .set_style(dpp::cos_primary)));
    }
    msg.add_component_v2(container);

    dpp::component nav; nav.set_type(dpp::cot_action_row);
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("◀ 上一頁").set_id("auction_myorders_" + uid_s + "_" + std::to_string(page - 1))
        .set_style(dpp::cos_secondary).set_disabled(page <= 0));
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("▶ 下一頁").set_id("auction_myorders_" + uid_s + "_" + std::to_string(page + 1))
        .set_style(dpp::cos_secondary).set_disabled(page >= pages - 1));
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("auction_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(nav);
    return msg;
}

// ─── 逛拍：分類／種類篩選 ───────────────────────────────────────────────────────
// 分類只在顯示時依 item_key 判斷，不存進訂單，所以舊訂單也有分類。id 不可含底線（會塞進 custom_id）。
struct AuctionCat { const char* id; const char* label; };
static const std::vector<AuctionCat> AUCTION_CATS = {
    {"all",    "🔍 全部"},
    {"eq",     "🛡️ 養成裝備"},
    {"scroll", "📜 卷軸"},
    {"book",   "📕 技能書"},
    {"pet",    "⚔️ 轉蛋裝備／寶珠"},
    {"mat",    "💎 碎片／星星"},
    {"col",    "📚 收藏品"},
    {"item",   "🧪 一般道具"},
    {"other",  "📦 其他"},
};
static std::string auction_category(const AuctionListing& a) {
    if (a.has_enh) return "eq";
    const std::string& k = a.item_key;
    { std::string mc = mv_item_category(k); if (!mc.empty()) return mc; }
    if (find_gacha_item(k)) return "pet";
    if (k.rfind("col_", 0) == 0) return "col";
    if (k.find("shard") != std::string::npos || k == "oracle_fragment" || k == "star_unknown") return "mat";
    if (find_virtual_item(k)) return "item";
    return "other";
}
// 每個玩家上次逛拍選的篩選（只是介面狀態，重開機回到「全部」，不需要存檔）。從詳情頁「返回逛拍」時沿用。
struct AuctionBrowseFilter { std::string cat = "all"; std::string kind = "all"; }; // kind: all／sell／buy
static std::map<dpp::snowflake, AuctionBrowseFilter> auction_browse_filters;
static AuctionBrowseFilter auction_get_filter(dpp::snowflake uid) {
    std::lock_guard<std::mutex> lk(data_mutex);
    auto it = auction_browse_filters.find(uid);
    return it == auction_browse_filters.end() ? AuctionBrowseFilter{} : it->second;
}
static void auction_set_filter(dpp::snowflake uid, const std::string& cat, const std::string& kind) {
    bool cat_ok = false;
    for (auto& c : AUCTION_CATS) if (cat == c.id) cat_ok = true;
    std::lock_guard<std::mutex> lk(data_mutex);
    auto& f = auction_browse_filters[uid];
    f.cat  = cat_ok ? cat : "all";
    f.kind = (kind == "sell" || kind == "buy") ? kind : "all";
}

static dpp::message make_auction_browse_msg(dpp::snowflake uid, int page) {
    std::string uid_s = std::to_string((uint64_t)uid);
    AuctionBrowseFilter flt = auction_get_filter(uid);
    std::vector<AuctionListing> all;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [id, a] : auction_listings) {
            if (flt.kind == "sell" && a.is_buy) continue;
            if (flt.kind == "buy"  && !a.is_buy) continue;
            if (flt.cat != "all" && auction_category(a) != flt.cat) continue;
            all.push_back(a);
        }
    }
    std::sort(all.begin(), all.end(), [](const AuctionListing& a, const AuctionListing& b) { return a.id > b.id; });
    int total = (int)all.size();
    int pages = std::max(1, (total + AUCTION_PAGE_SIZE - 1) / AUCTION_PAGE_SIZE);
    if (page < 0) page = 0;
    if (page >= pages) page = pages - 1;
    int start = page * AUCTION_PAGE_SIZE;
    int end   = std::min(start + AUCTION_PAGE_SIZE, total);

    std::string cat_label = "全部";
    for (auto& c : AUCTION_CATS) if (flt.cat == c.id) cat_label = c.label;
    std::string kind_label = flt.kind == "sell" ? "💰 只看掛售" : flt.kind == "buy" ? "🙋 只看求售" : "掛售＋求售";

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xF1, 0xC4, 0x0F));
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
        .set_content("## 🔍 逛拍（" + std::to_string(page + 1) + "/" + std::to_string(pages) + "）\n"
                     + "分類：**" + cat_label + "**　顯示：**" + kind_label + "**　共 " + std::to_string(total) + " 筆刊登中"));
    container.add_component_v2(dpp::component().set_type(dpp::cot_separator)
        .set_spacing(dpp::sep_small).set_divider(true));

    if (total == 0) {
        bool filtered = flt.cat != "all" || flt.kind != "all";
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content(filtered ? "這個分類目前沒有刊登，換個分類看看，或去掛售/求售第一筆吧！"
                                  : "目前沒有人刊登，去掛售/求售第一筆吧！"));
    }
    for (int i = start; i < end; i++) {
        auto& a = all[i];
        std::string cur = a.currency == "coins" ? "瘋幣" : "籌碼";
        std::string text = std::string(a.is_buy ? "🙋 求售" : "💰 掛售") + "　**" + auction_item_name(a) + "**　ID:`"
                          + std::to_string(a.item_id) + "`　×" + std::to_string(a.qty) + "\n"
                          + (a.is_buy ? "願付：" : "要價：") + std::to_string(a.price) + " " + cur
                          + "　刊登者：<@" + std::to_string((uint64_t)a.uid) + ">"
                          + (a.uid == uid ? "（你的）" : "") + "　" + auction_time_left(a);
        { std::string d = auction_item_detail(a); if (!d.empty()) text += "\n" + auction_small_text(d); }
        container.add_component_v2(dpp::component()
            .set_type(dpp::cot_section)
            .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(text))
            .set_accessory(dpp::component().set_type(dpp::cot_button)
                .set_label("查看").set_id("auction_view_" + uid_s + "_" + std::to_string(a.id))
                .set_style(dpp::cos_primary)));
    }
    msg.add_component_v2(container);

    // 分類下拉選單（選了之後回到第 1 頁，種類沿用目前的設定）
    dpp::component sel_row; sel_row.set_type(dpp::cot_action_row);
    dpp::component sel;
    sel.set_type(dpp::cot_selectmenu).set_id("auction_cat_" + uid_s).set_placeholder("選擇分類");
    for (auto& c : AUCTION_CATS)
        sel.add_select_option(dpp::select_option(c.label, c.id).set_default(flt.cat == c.id));
    sel_row.add_component(sel);
    msg.add_component_v2(sel_row);

    // 篩選種類（全部→只看掛售→只看求售→全部）＋翻頁
    std::string next_kind = flt.kind == "all" ? "sell" : flt.kind == "sell" ? "buy" : "all";
    auto bid = [&](const std::string& cat, const std::string& kind, int pg) {
        return "auction_browse_" + uid_s + "_" + cat + "_" + kind + "_" + std::to_string(pg);
    };
    dpp::component nav; nav.set_type(dpp::cot_action_row);
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("◀ 上一頁").set_id(bid(flt.cat, flt.kind, page - 1))
        .set_style(dpp::cos_secondary).set_disabled(page <= 0));
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("▶ 下一頁").set_id(bid(flt.cat, flt.kind, page + 1))
        .set_style(dpp::cos_secondary).set_disabled(page >= pages - 1));
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🔀 " + kind_label).set_id(bid(flt.cat, next_kind, 0)).set_style(dpp::cos_primary));
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("auction_home_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(nav);
    return msg;
}

static dpp::message make_auction_detail_msg(dpp::snowflake uid, uint64_t listing_id, const std::string& notice = "") {
    std::string uid_s = std::to_string((uint64_t)uid);
    AuctionListing a; bool found = false;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto it = auction_listings.find(listing_id);
        if (it != auction_listings.end()) { a = it->second; found = true; }
    }
    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(found ? 0xF1 : 0x95, found ? 0xC4 : 0x95, found ? 0x0F : 0x95));

    if (!found) {
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("## ❌ 找不到這筆訂單\n可能已經成交或被取消了。"));
        msg.add_component_v2(container);
        dpp::component row; row.set_type(dpp::cot_action_row);
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("↩ 返回逛拍").set_id("auction_browse_" + uid_s + "_0").set_style(dpp::cos_secondary));
        msg.add_component_v2(row);
        return msg;
    }

    std::string cur = a.currency == "coins" ? "瘋幣" : "籌碼";
    bool mine = (a.uid == uid);
    std::string content = "## 🔍 訂單詳情\n";
    if (!notice.empty()) content += notice + "\n\n";
    content += std::string(a.is_buy ? "🙋 **求售**（對方要收購這個道具）\n" : "💰 **掛售**（對方要賣這個道具）\n");
    std::string iname = auction_item_name(a);
    content += "道具：**" + iname + "**　ID:`" + std::to_string(a.item_id) + "`　數量 ×" + std::to_string(a.qty) + "\n";
    { std::string d = auction_item_detail(a); if (!d.empty()) content += "📋 素質：\n" + d + "\n"; }
    content += std::string(a.is_buy ? "對方付款：**" : "要價：**") + std::to_string(a.price) + "** " + cur + "\n";
    content += "刊登者：<@" + std::to_string((uint64_t)a.uid) + ">" + (mine ? "（你自己的）" : "") + "\n";
    content += auction_time_left(a) + std::string("（到期自動下架，") + (a.is_buy ? "金額" : "道具") + "退回刊登者）\n";
    if (!mine) {
        content += a.is_buy
            ? "-# 成交後：你的「" + iname + "」×" + std::to_string(a.qty) + " 會給對方，你收到 " + std::to_string(a.price) + " " + cur
            : "-# 成交後：你付出 " + std::to_string(a.price) + " " + cur + "，「" + iname + "」×" + std::to_string(a.qty) + " 直接進你的背包";
    }
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(content));
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    if (mine) {
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🗑️ 取消這筆訂單").set_id("auction_cancel_" + uid_s + "_" + std::to_string(a.id)).set_style(dpp::cos_danger));
        // 刊登完可以直接再掛一筆，不用回主選單
        if (a.is_buy)
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("➕ 新增求售").set_id("auction_buy_" + uid_s).set_style(dpp::cos_primary));
        else
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("➕ 新增掛售").set_id("auction_sell_" + uid_s).set_style(dpp::cos_success));
    } else {
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("✅ 確定成交").set_id("auction_accept_" + uid_s + "_" + std::to_string(a.id)).set_style(dpp::cos_success));
    }
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回逛拍").set_id("auction_browse_" + uid_s + "_0").set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

static dpp::message make_trade_msg(const TradeOffer& t,
                                   const std::string& from_name,
                                   const std::string& to_name,
                                   const std::string& status = "") {
    auto item_desc = [](int id, int64_t qty, dpp::snowflake owner_uid) -> std::string {
        auto [key, name] = trade_item_info(id, owner_uid);
        std::string s = mv_is_enh_trade_id(id)
            ? (name.empty() ? "（強化裝備已不存在或正穿在身上）" : name) // 強化裝備：編號是交易用臨時ID，顯示沒有意義
            : std::string("`") + std::to_string(id) + "` " + (name.empty() ? "未知道具" : name);
        if (qty > 1) s += " ×" + std::to_string(qty);
        return s;
    };

    std::string desc;
    desc += from_name + " 向 " + to_name + " 提出交易\n\n";

    auto chips_with_fee = [](int64_t chips, dpp::snowflake payer_uid) -> std::string {
        if (chips <= 0) return "";
        bool has_lovebook = false;
        { std::lock_guard<std::mutex> lk(data_mutex); has_lovebook = col_has_lovebook(payer_uid); }
        if (has_lovebook)
            return "• 💰 " + std::to_string(chips) + " 籌碼（戀愛教典：免手續費）\n";
        int64_t fee = (chips + 99) / 100;
        return "• 💰 " + std::to_string(chips) + " 籌碼（含 1% 手續費 " + std::to_string(fee) + " 碼，實付 " + std::to_string(chips + fee) + " 碼）\n";
    };

    desc += "**" + from_name + " 提供：**\n";
    bool from_empty = (!t.from_item_id && t.from_chips <= 0 && t.from_coins <= 0);
    if (t.from_item_id) {
        desc += "• " + item_desc(t.from_item_id, t.from_qty, t.from_uid) + "\n";
        auto [from_key, from_iname2] = trade_item_info(t.from_item_id, t.from_uid);
        if (col_would_break_set(t.from_uid, from_key))
            desc += "　⚠️ 交易後 " + from_name + " 的收藏套組加成將會失效！\n";
    }
    if (t.from_chips > 0) desc += chips_with_fee(t.from_chips, t.from_uid);
    if (t.from_coins > 0) desc += "• 🪙 " + std::to_string(t.from_coins) + " 瘋幣\n";
    if (from_empty) desc += "• （無）\n";

    desc += "\n**" + to_name + " 提供：**\n";
    bool to_empty = (!t.to_item_id && t.to_chips <= 0 && t.to_coins <= 0);
    if (t.to_item_id) {
        desc += "• " + item_desc(t.to_item_id, t.to_qty, t.to_uid) + "\n";
        auto [to_key, to_iname2] = trade_item_info(t.to_item_id, t.to_uid);
        if (col_would_break_set(t.to_uid, to_key))
            desc += "　⚠️ 交易後 " + to_name + " 的收藏套組加成將會失效！\n";
    }
    if (t.to_chips > 0) desc += chips_with_fee(t.to_chips, t.to_uid);
    if (t.to_coins > 0) desc += "• 🪙 " + std::to_string(t.to_coins) + " 瘋幣\n";
    if (to_empty) desc += "• （無）\n";

    if (status.empty()) desc += "\n⏳ 等待 " + to_name + " 確認...";
    else if (status == "ok") desc += "\n✅ 交易完成！";
    else if (status == "rej") desc += "\n❌ 交易已拒絕。";
    else if (!status.empty()) desc += "\n❌ " + status;

    uint32_t color = status.empty() ? 0x3498DB : (status == "ok" ? 0x2ECC71 : 0xE74C3C);

    dpp::embed e;
    e.set_title("🔄  交易提案").set_color(color).set_description(desc);
    dpp::message msg; msg.add_embed(e);

    if (status.empty()) {
        dpp::component row; row.set_type(dpp::cot_action_row);
        std::string tid_s = std::to_string(t.id);
        dpp::component acc, rej;
        acc.set_type(dpp::cot_button).set_label("✅ 接受")
           .set_id("trade_acc_" + tid_s).set_style(dpp::cos_success);
        rej.set_type(dpp::cot_button).set_label("❌ 拒絕")
           .set_id("trade_rej_" + tid_s).set_style(dpp::cos_danger);
        row.add_component(acc); row.add_component(rej);
        msg.add_component(row);
    }
    return msg;
}

// ─── 管理員：查詢／強制中斷玩家卡住的遊戲 ───────────────────────────────────────
// 掃過幾個比較容易卡住的長時遊戲系統（怪物狩獵、村落挑戰、探險、組隊房間/戰鬥、暗黑龍王）。
// 不含 21點/骰子/刮刮樂/猜拳等單次互動就會結束的小遊戲——那些不太會卡住，暫時不列入。
static dpp::message make_admin_panel_msg(dpp::snowflake channel_id = 0) {
    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("💰 調整碼數").set_id("admin_chip_modal_btn").set_style(dpp::cos_primary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🎒 給道具").set_id("admin_item_btn").set_style(dpp::cos_secondary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🪙 給瘋幣").set_id("admin_maplecoin_btn").set_style(dpp::cos_secondary));
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🛑 中斷遊戲").set_id("admin_kill_btn").set_style(dpp::cos_danger));
    dpp::component row2; row2.set_type(dpp::cot_action_row);
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🎓 給／扣養成經驗").set_id("admin_mapleexp_btn").set_style(dpp::cos_secondary));
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🧹 清除本頻道遊戲").set_id("admin_clear_channel_btn").set_style(dpp::cos_danger));
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🧨 清除全部遊戲").set_id("admin_clear_all_btn").set_style(dpp::cos_danger));
    dpp::component row3; row3.set_type(dpp::cot_action_row);
    row3.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label(g_claim_verify_enabled ? "🔒 領取驗證：開啟中" : "🔓 領取驗證：已關閉")
        .set_id("admin_toggle_verify_btn")
        .set_style(g_claim_verify_enabled ? dpp::cos_success : dpp::cos_secondary));
    row3.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label(g_owner_raid_auto ? "123：開啟中" : "123：已關閉")
        .set_id("admin_toggle_123_btn")
        .set_style(g_owner_raid_auto ? dpp::cos_success : dpp::cos_secondary));
    dpp::message m;
    m.set_content("🔑 **管理員面板**\n請選擇操作：");
    m.add_component(row); m.add_component(row2); m.add_component(row3);
    if ((uint64_t)channel_id != 0) m.channel_id = channel_id;
    return m;
}

static dpp::message make_admin_kill_report_msg(dpp::snowflake target, const std::string& notice = "") {
    std::string uid_s = std::to_string((uint64_t)target);
    struct Found { std::string btn_id, desc; };
    std::vector<Found> found;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto hit = monster_hunt_games.find(target);
        if (hit != monster_hunt_games.end())
            found.push_back({"adminkill_hunt_" + uid_s,
                "🗡️ 怪物狩獵：" + hit->second.monster_name + "（" + hit->second.difficulty + "）"});
        auto vit = village_games.find(target);
        if (vit != village_games.end())
            found.push_back({"adminkill_village_" + uid_s, "🏘️ 村落挑戰：" + vit->second.group_key});
        // 探險不列入：跟寵物打工一樣是背景進行，沒有卡住的互動視窗，不需要強制中斷
        for (auto& [rch, room] : raid_rooms) {
            bool in_room = room.host_uid == target ||
                std::find(room.member_uids.begin(), room.member_uids.end(), target) != room.member_uids.end();
            if (in_room)
                found.push_back({"adminkill_raidroom_" + uid_s + "_" + std::to_string((uint64_t)rch),
                    "🚪 組隊房間（" + room.boss_key + "），頻道 <#" + std::to_string((uint64_t)rch) + ">"});
        }
        for (auto& [rch, g] : raid_games) {
            bool in = false; for (auto& p : g.players) if (p.uid == target) { in = true; break; }
            if (in) found.push_back({"adminkill_raid_" + uid_s + "_" + std::to_string((uint64_t)rch),
                "⚔️ 組隊戰鬥（" + g.boss_name + "），頻道 <#" + std::to_string((uint64_t)rch) + ">"});
        }
        for (auto& [rch, g] : dd_games) {
            bool in = false; for (auto& p : g.players) if (p.uid == target) { in = true; break; }
            if (in) found.push_back({"adminkill_dd_" + uid_s + "_" + std::to_string((uint64_t)rch),
                "🐉 暗黑龍王戰鬥，頻道 <#" + std::to_string((uint64_t)rch) + ">"});
        }
        // 小遊戲：單次互動很快結束，但沒有逾時清理機制，放著不理一樣會累積成沒人在用的視窗
        if (auto ubj = user_bj.find(target); ubj != user_bj.end()) {
            auto git = bj_games.find(ubj->second);
            if (git != bj_games.end())
                found.push_back({"adminkill_bj_" + uid_s, "🃏 21點，賭注 " + std::to_string(git->second.bet) + " 碼"});
        }
        if (auto udc = user_dice.find(target); udc != user_dice.end()) {
            auto git = dice_games.find(udc->second);
            if (git != dice_games.end())
                found.push_back({"adminkill_dice_" + uid_s, "🎲 骰子，賭注 " + std::to_string(git->second.bet) + " 碼"});
        }
        if (auto sit = shoot_games.find(target); sit != shoot_games.end())
            found.push_back({"adminkill_shoot_" + uid_s, "🎯 射龍門，賭注 " + std::to_string(sit->second.bet) + " 碼"});
        if (auto rit = rocket_games.find(target); rit != rocket_games.end())
            found.push_back({"adminkill_rocket_" + uid_s, "🚀 火箭升空，賭注 " + std::to_string(rit->second.bet) + " 碼"});
        if (auto scit = scratch_games.find(target); scit != scratch_games.end())
            found.push_back({"adminkill_scratch_" + uid_s, "🎫 刮刮樂，花費 " + std::to_string(scit->second.total_paid) + " 碼"});
        if (auto git = guess_games.find(target); git != guess_games.end())
            found.push_back({"adminkill_guess_" + uid_s, "🔢 猜數字，已猜 " + std::to_string(git->second.attempts) + " 次"});
        for (auto& [rch, g] : rps_games) {
            if (g.players.count(target))
                found.push_back({"adminkill_rps_" + uid_s + "_" + std::to_string((uint64_t)rch),
                    "✊ 猜拳，頻道 <#" + std::to_string((uint64_t)rch) + ">"});
        }
        for (auto& [rch, room] : roulette_rooms) {
            if (room.p1_uid == target || room.p2_uid == target || room.invited_uid == target)
                found.push_back({"adminkill_roulette_" + uid_s + "_" + std::to_string((uint64_t)rch),
                    "🔫 俄羅斯輪盤，頻道 <#" + std::to_string((uint64_t)rch) + ">"});
        }
        for (auto& [rch, gid] : channel_onw_game) {
            auto git = onw_games.find(gid); if (git == onw_games.end()) continue;
            bool in = git->second.host_id == target;
            for (auto& p : git->second.players) if (p.uid == target) { in = true; break; }
            if (in) found.push_back({"adminkill_onw_" + uid_s + "_" + std::to_string((uint64_t)rch),
                "🐺 一夜狼人，頻道 <#" + std::to_string((uint64_t)rch) + ">"});
        }
        for (auto& [rch, gid] : channel_uc_game) {
            auto git = uc_games.find(gid); if (git == uc_games.end()) continue;
            bool in = git->second.host_id == target;
            for (auto& p : git->second.players) if (p.uid == target) { in = true; break; }
            if (in) found.push_back({"adminkill_uc_" + uid_s + "_" + std::to_string((uint64_t)rch),
                "🕵️ 誰是臥底，頻道 <#" + std::to_string((uint64_t)rch) + ">"});
        }
    }

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    std::string header = "## 🔍 <@" + uid_s + "> 目前的遊戲狀態";
    if (!notice.empty()) header = "✅ " + notice + "\n\n" + header;
    container.add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(header));

    dpp::message m; m.set_flags(dpp::m_using_components_v2);
    if (found.empty()) {
        container.add_component_v2(dpp::component().set_type(dpp::cot_text_display)
            .set_content("沒有找到任何進行中的遊戲。"));
    } else {
        for (auto& f : found) {
            container.add_component_v2(dpp::component()
                .set_type(dpp::cot_section)
                .add_component_v2(dpp::component().set_type(dpp::cot_text_display).set_content(f.desc))
                .set_accessory(dpp::component().set_type(dpp::cot_button)
                    .set_label("🛑 中斷").set_id(f.btn_id).set_style(dpp::cos_danger)));
        }
    }
    m.add_component_v2(container);
    return m;
}

// 清掉某頻道／討論串裡全部進行中的遊戲（怪物狩獵、村落挑戰、組隊房間、組隊戰鬥、暗黑龍王、
// 21點、骰子、射龍門、火箭升空、刮刮樂、猜數字、猜拳、俄羅斯輪盤、一夜狼人、誰是臥底），回傳清了幾筆。
// 只清「進行中的那一局」，不會動到累計勝負/籌碼盈虧等統計資料。
// 探險不列入：跟寵物打工一樣是背景進行、沒有卡住的互動視窗，讓它繼續跑。
static int admin_kill_channel(dpp::snowflake ch) {
    int n = 0;
    std::vector<dpp::timer> timers;
    bool touched_scratch = false;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto it = monster_hunt_games.begin(); it != monster_hunt_games.end(); ) {
            if (it->second.channel_id == ch) {
                if (it->second.timer_id) timers.push_back(it->second.timer_id);
                it = monster_hunt_games.erase(it); n++;
            } else ++it;
        }
        for (auto it = village_games.begin(); it != village_games.end(); ) {
            if (it->second.channel_id == ch) {
                if (it->second.timer_id) timers.push_back(it->second.timer_id);
                it = village_games.erase(it); n++;
            } else ++it;
        }
        if (auto it = raid_rooms.find(ch); it != raid_rooms.end()) {
            if (it->second.timer_id) timers.push_back(it->second.timer_id);
            raid_rooms.erase(it); n++;
        }
        if (auto it = raid_games.find(ch); it != raid_games.end()) {
            if (it->second.timer_id) timers.push_back(it->second.timer_id);
            raid_games.erase(it); n++;
        }
        if (auto it = dd_games.find(ch); it != dd_games.end()) {
            if (it->second.timer_id) timers.push_back(it->second.timer_id);
            dd_games.erase(it); n++;
        }
        for (auto it = bj_games.begin(); it != bj_games.end(); ) {
            if (it->second.channel_id == ch) { user_bj.erase(it->second.user_id); it = bj_games.erase(it); n++; }
            else ++it;
        }
        for (auto it = dice_games.begin(); it != dice_games.end(); ) {
            if (it->second.ch == ch) { user_dice.erase(it->second.uid); it = dice_games.erase(it); n++; }
            else ++it;
        }
        for (auto it = shoot_games.begin(); it != shoot_games.end(); ) {
            if (it->second.channel_id == ch) { it = shoot_games.erase(it); n++; } else ++it;
        }
        for (auto it = rocket_games.begin(); it != rocket_games.end(); ) {
            if (it->second.channel_id == ch) { it = rocket_games.erase(it); n++; } else ++it;
        }
        for (auto it = scratch_games.begin(); it != scratch_games.end(); ) {
            if (it->second.channel_id == ch) { chip_data[it->first].chips += it->second.charged; it = scratch_games.erase(it); n++; touched_scratch = true; } else ++it;
        }
        for (auto it = guess_games.begin(); it != guess_games.end(); ) {
            if (it->second.channel_id == ch) { it = guess_games.erase(it); n++; } else ++it;
        }
        if (rps_games.erase(ch)) n++;
        if (auto it = roulette_rooms.find(ch); it != roulette_rooms.end()) {
            if (it->second.timer_id) timers.push_back(it->second.timer_id);
            roulette_rooms.erase(it); n++;
        }
        if (auto it = channel_onw_game.find(ch); it != channel_onw_game.end()) {
            onw_games.erase(it->second); channel_onw_game.erase(it); n++;
        }
        if (auto it = channel_uc_game.find(ch); it != channel_uc_game.end()) {
            uc_games.erase(it->second); channel_uc_game.erase(it); n++;
        }
    }
    for (auto t : timers) g_bot->stop_timer(t);
    if (touched_scratch) { save_scratch_games(); save_chips(); }
    return n;
}

// 清掉全伺服器、每個人正在進行的遊戲，回傳清了幾筆。範圍跟 admin_kill_channel 一樣，只是不限頻道。
// 同樣只清「進行中的那一局」，不會動到累計勝負/籌碼盈虧等統計資料。
// 探險不列入：跟寵物打工一樣是背景進行、沒有卡住的互動視窗，讓它繼續跑。
static int admin_kill_everything() {
    int n = 0;
    std::vector<dpp::timer> timers;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [k, g] : monster_hunt_games) if (g.timer_id) timers.push_back(g.timer_id);
        n += (int)monster_hunt_games.size(); monster_hunt_games.clear();
        for (auto& [k, g] : village_games) if (g.timer_id) timers.push_back(g.timer_id);
        n += (int)village_games.size(); village_games.clear();
        for (auto& [k, room] : raid_rooms) if (room.timer_id) timers.push_back(room.timer_id);
        n += (int)raid_rooms.size(); raid_rooms.clear();
        for (auto& [k, g] : raid_games) if (g.timer_id) timers.push_back(g.timer_id);
        n += (int)raid_games.size(); raid_games.clear();
        for (auto& [k, g] : dd_games) if (g.timer_id) timers.push_back(g.timer_id);
        n += (int)dd_games.size(); dd_games.clear();
        n += (int)bj_games.size(); bj_games.clear(); user_bj.clear();
        n += (int)dice_games.size(); dice_games.clear(); user_dice.clear();
        n += (int)shoot_games.size(); shoot_games.clear();
        n += (int)rocket_games.size(); rocket_games.clear();
        for (auto& [suid, sg] : scratch_games) chip_data[suid].chips += sg.charged; // 退回已先扣的押注
        n += (int)scratch_games.size(); scratch_games.clear();
        n += (int)guess_games.size(); guess_games.clear();
        n += (int)rps_games.size(); rps_games.clear();
        for (auto& [k, room] : roulette_rooms) if (room.timer_id) timers.push_back(room.timer_id);
        n += (int)roulette_rooms.size(); roulette_rooms.clear();
        n += (int)channel_onw_game.size(); channel_onw_game.clear(); onw_games.clear();
        n += (int)channel_uc_game.size(); channel_uc_game.clear(); uc_games.clear();
    }
    for (auto t : timers) g_bot->stop_timer(t);
    save_scratch_games(); // 刮刮樂有落地存檔，清空後要記得存檔
    save_chips();         // 刮刮樂押注已退回
    return n;
}

// ─── 伺服器頻道限制 ───────────────────────────────────────────────────────────
// 某些伺服器只接受指定文字頻道（以及開在那個頻道底下的討論串）的指令，其他頻道一律不理。
static const std::map<uint64_t, std::set<uint64_t>> GUILD_ONLY_CHANNEL = {
    {1392583413717930174ULL, {1521890393002872952ULL, 1567504573571014727ULL, 1569335485677969529ULL}},
};
static bool channel_allowed(dpp::snowflake guild_id, dpp::snowflake channel_id) {
    auto it = GUILD_ONLY_CHANNEL.find((uint64_t)guild_id);
    if (it == GUILD_ONLY_CHANNEL.end()) return true;
    if (it->second.count((uint64_t)channel_id)) return true;
    const dpp::channel* c = dpp::find_channel(channel_id); // 討論串：看它的上層頻道
    return c && it->second.count((uint64_t)c->parent_id); // 一般頻道的上層是分類，只有討論串的上層會是這些文字頻道
}

// ─── 黑名單 ───────────────────────────────────────────────────────────────────
// blacklist.json（使用者 ID 陣列）裡的玩家：所有指令、按鈕、選單、表單一律不理。
// 啟動時載入一次，之後只讀，不需要鎖。
static std::set<uint64_t> g_blacklist;
static void load_blacklist() {
    try {
        std::ifstream f("blacklist.json");
        if (!f) return;
        nlohmann::json j = nlohmann::json::parse(f);
        for (auto& v : j) g_blacklist.insert(v.is_string() ? std::stoull(v.get<std::string>()) : v.get<uint64_t>());
    } catch (const std::exception& e) {
        fprintf(stderr, "[blacklist] 載入失敗：%s\n", e.what()); fflush(stderr);
    }
}
static bool is_blacklisted(dpp::snowflake uid) { return g_blacklist.count((uint64_t)uid) > 0; }

// ─── main ─────────────────────────────────────────────────────────────────────

int main(int argc, char* argv[]) {
    std::remove("dcbot_old.exe"); // 上次 !更新 留下的舊執行檔（舊行程已結束才刪得掉，失敗就算了）
    // 全域只在這裡呼叫一次 srand()：整支程式沒有任何地方 seed 過 rand()，
    // 沒下這行的話每次重啟 rand() 都會從同一組固定序列開始跑，等於每次重啟後
    // 前面幾次抽獎/掉落/機率判定都是「可預期、會重複」的假隨機，不是真的隨機。
    srand((unsigned)time(nullptr) ^ (unsigned)_getpid());
    // Always use the exe's directory so data files go to the same place regardless of launch path
    if (argc > 0) std::filesystem::current_path(std::filesystem::path(argv[0]).parent_path());

    cfg = load_config();
    if (cfg.token.empty()) { fprintf(stderr, "找不到 BOT_TOKEN\n"); return 1; }
    static std::string g_recover_report = recover_corrupt_data_files();
    try { daily_snapshot_data_files(); } catch (...) {}
    load_chips();
    load_bank();
    load_warns();
    load_bjstats();
    load_dicestats();
    load_shootstats();
    load_rocketstats();
    load_scratchstats();
    load_euroulettestats();
    load_wolf_player_stats();
    load_onw_stats();
    load_bj_games();
    load_dice_games();
    load_purchases();
    load_pet_data();
    load_inventory();
    load_giveaways();
    load_red_packets();
    load_auction();
    load_equipped();
    load_hunt_clear();
    load_adv_games();
    load_dogbook();
    load_gacha_pity();
    load_gacha_hero_pity();
    load_gacha_mystery_pity();
    load_gacha_inari_pity();
    load_uc_stats();
    load_guess_stats();
    load_roulettestats();
    load_rps_stats();
    load_scratch_games();
    load_euroulette_games();
    load_euroulette_multi_games();
    fprintf(stderr, "[STARTUP] before load_maple_all_data\n"); fflush(stderr);
    load_maple_all_data();
    fprintf(stderr, "[STARTUP] after load_maple_all_data\n"); fflush(stderr);
    load_stock_market();
    load_stock_holdings();
    load_announcement();
    load_signin();
    load_dev_questions();
    load_settings();
    load_nn_stats();
    load_numbomb();
    load_blacklist();
    fprintf(stderr, "[STARTUP] all loads complete\n"); fflush(stderr);

    dpp::cluster bot(cfg.token, dpp::i_default_intents | dpp::i_message_content);
    g_bot = &bot;
    bot.on_log(dpp::utility::cout_logger());
    fprintf(stderr, "[STARTUP] cluster constructed, entering handler setup\n"); fflush(stderr);

    // ── 訊息指令 ──────────────────────────────────────────────────────────────
    bot.on_message_create([&bot](const dpp::message_create_t& ev) {
        // 擋掉所有機器人帳號（含其他 bot／webhook），避免被拿來自動洗 !領取 等指令
        if (ev.msg.author.is_bot()) return;
        if (is_blacklisted(ev.msg.author.id)) return;
        if (!channel_allowed(ev.msg.guild_id, ev.msg.channel_id)) return;

        // Normalize full-width ！ (U+FF01, UTF-8: EF BC 81) to ASCII !
        std::string content = ev.msg.content;
        { const std::string fw = "\xEF\xBC\x81"; size_t p;
          while ((p = content.find(fw)) != std::string::npos) content.replace(p, 3, "!"); }
        dpp::snowflake     uid     = ev.msg.author.id;
        dpp::snowflake     ch      = ev.msg.channel_id;

        if (content.empty() || content[0] != '!') return;

        // Only delete messages that are recognized bot commands
        auto is_our_cmd = [&]() -> bool {
            static const std::vector<std::string> EXACT = {
                "!富豪榜","!虧損榜","!領取","!每週領取",
                "!錢包","!幫助","!help","!寵物","!背包","!寵物圖鑑","!商店","!大廳","!搜索",
                "!管理員權限","!警告榜單","!記帳","!狼人殺","!狼人殺榜單","!銀行",
                "!一夜狼人","!一夜狼人規則","!狼人殺規則",
                "!臥底","!誰是臥底",
                "!臥底 遊玩成人內容","!誰是臥底 遊玩成人內容",
                "!貓","!笑話","!轉蛋","!裝備","!怪物狩獵","!狩獵規則","!養成",
                "!道具圖鑑","!裝備圖鑑","!合成","!收藏","!輪盤","!探險","!猜拳","！猜拳","!強化","!股票",
                "!拍賣","！拍賣",
                "!公告","！公告","!小黑屋","！小黑屋",
                "!簽到","！簽到","!簽到名單","！簽到名單","!結束簽到","！結束簽到",
                "!簽到重整","！簽到重整",
                "!經驗活動","！經驗活動",
                "!掉落活動","！掉落活動","!擊殺紀錄","！擊殺紀錄",
                "!抽獎","！抽獎",
                "!猜數字",
                "!妞妞","!數字炸彈","!發紅包",
                "!股票房",
            };
            for (auto& s : EXACT) if (content == s) return true;
            // Secret owner-only command
            if (content == "!偷看" && !cfg.notify_user_id.empty() &&
                std::to_string(uid) == cfg.notify_user_id) return true;
            // 擁有者限定：!更新（pull + 編譯 + 重開）
            if (content == "!更新" && !cfg.notify_user_id.empty() && std::to_string(uid) == cfg.notify_user_id) return true;
            // 隱藏的擁有者指令：個人經驗倍率（其他人打這個指令完全沒有反應，訊息也不會被刪，看起來就像不存在）
            if ((content == "!個人經驗" || content == "！個人經驗" ||
                 content.rfind("!個人經驗 ", 0) == 0 || content.rfind("！個人經驗 ", 0) == 0) &&
                !cfg.notify_user_id.empty() && std::to_string(uid) == cfg.notify_user_id) return true;
            // Prefix-match commands (with args)
            static const std::vector<std::string> PREFIX = {
                "!21 ","!骰子 ","!射 ","!火箭 ","!刮 ","!猜 ","!轉 ",
                "!幸運頻道 ","!警告 ","!轉帳 ","!交易 ","!卷軸使用 ","!輪盤 ","!猜拳 ","！猜拳 ","!搜索 ",
                "!公告 ","！公告 ",
                "!簽到 ","！簽到 ",
                "!經驗活動 ","！經驗活動 ",
                "!掉落活動 ","！掉落活動 ","!擊殺紀錄 ","！擊殺紀錄 ",
                "!抽獎 ","！抽獎 ",
                "!妞妞 ","!數字炸彈 ","!發紅包 ",
            };
            for (auto& s : PREFIX) if (content.rfind(s, 0) == 0) return true;
            // standalone (no args)
            if (content == "!21" || content == "!骰子" || content == "!射" ||
                content == "!火箭" || content == "!刮" || content == "!猜" || content == "!轉" ||
                content == "!幸運頻道" || content == "!警告" || content == "!轉帳" ||
                content == "!交易" || content == "!卷軸使用") return true;
            return false;
        };
        if (!is_our_cmd()) return;
        if (ev.msg.guild_id != 0) bot.message_delete(ev.msg.id, ch); // 隱藏使用者輸入的 ! 指令（DM 不刪）

        if (content == "!ping") {
            ev.reply(cm("Pong! 🏓"));
        }
        else if (content == "!emoji偵錯") {
            std::ostringstream oss;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                oss << "emoji_tag_map 共 **" << emoji_tag_map.size() << "** 筆\n";
                int shown = 0;
                for (auto& [id, tag] : emoji_tag_map) {
                    if (shown++ >= 20) { oss << "...（只顯示前20筆）"; break; }
                    oss << "`" << tag << "`\n";
                }
            }
            dpp::message m; m.set_content(oss.str());
            m.set_reference(ev.msg.id); m.channel_id = ch;
            bot.message_create(cm(m));
        }
        else if (content == "!幫助" || content == "!help") {
            dpp::message m = make_help_msg(0);
            m.set_reference(ev.msg.id); m.channel_id = ch;
            bot.message_create(cm(m));
        }
        else if (content == "!錢包") {
            dpp::message m = make_wallet_home_msg(uid);
            m.channel_id = ch;
            bot.message_create(cm(m));
        }
        else if (content == "!股票房") {
            dpp::message m = make_stockroom_page(0);
            m.channel_id = ch;
            bot.message_create(cm(m), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (content == "!富豪榜") {
            dpp::message m = handle_leaderboard(0, 0, ev.msg.guild_id);
            m.channel_id = ch;
            bot.message_create(cm(m), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        // ── 妞妞 ───────────────────────────────────────────────────────────────
        else if (content == "!妞妞" || content.rfind("!妞妞 ", 0) == 0) {
            std::string arg = content.size() > std::string("!妞妞 ").size() ? content.substr(std::string("!妞妞 ").size()) : "";
            std::string name = ev.msg.member.get_nickname();
            if (name.empty()) name = ev.msg.author.global_name;
            if (name.empty()) name = ev.msg.author.username;
            bool err = false;
            dpp::message m = nn_play(uid, ch, arg, ev.msg.author.get_avatar_url(), name, err);
            m.channel_id = ch; m.set_reference(ev.msg.id);
            bot.message_create(cm(m));
        }
        // ── 數字炸彈 ───────────────────────────────────────────────────────────
        else if (content == "!數字炸彈" || content.rfind("!數字炸彈 ", 0) == 0) {
            std::string arg = content.size() > std::string("!數字炸彈 ").size() ? content.substr(std::string("!數字炸彈 ").size()) : "";
            int64_t fee = arg.empty() ? 0 : std::atoll(arg.c_str());
            std::string name = ev.msg.member.get_nickname();
            if (name.empty()) name = ev.msg.author.global_name;
            if (name.empty()) name = ev.msg.author.username;
            dpp::message m;
            bool ok = nb_create(ch, uid, fee, name, ev.msg.author.get_avatar_url(), m);
            m.channel_id = ch;
            uint64_t chu = (uint64_t)ch;
            bot.message_create(cm(m), [ok, chu](const dpp::confirmation_callback_t& cb) {
                if (ok && !cb.is_error()) nb_set_msg_id(chu, std::get<dpp::message>(cb.value).id);
            });
        }
        else if (content == "!虧損榜") {
            dpp::message m = handle_losers_board(0, "", true, 0, ev.msg.guild_id);
            m.channel_id = ch;
            bot.message_create(cm(m), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (content == "!銀行") {
            dpp::message m = make_bank_msg(uid);
            m.channel_id = ch;
            bot.message_create(cm(m), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (content == "!領取") {
            dpp::message blocked_msg;
            if (claim_blocked_warn(uid, ch, blocked_msg, ev.msg.guild_id)) {
                blocked_msg.set_reference(ev.msg.id); blocked_msg.channel_id = ch;
                bot.message_create(cm(blocked_msg)); return;
            }
            bool claimed = false, challenged = false; uint64_t claim_token = 0;
            dpp::message m = handle_claim(uid, &claimed, &challenged, &claim_token);
            if (claimed) {
                int64_t repaid = bank_auto_repay(uid, CLAIM_AMOUNT / 2);
                if (repaid > 0) {
                    save_chips(); save_bank();
                    if (!m.embeds.empty())
                        m.embeds[0].add_field("💳 自動還款", std::to_string(repaid) + " 碼已從本次領取扣除", false);
                }
            }
            // Daily hunt scroll grant — independent of chip claim result
            {
                bool gave_scrolls = false;
                bool updated_daily = false;
                {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    auto& cd = chip_data[uid];
                    time_t now2 = time(nullptr);
                    struct tm now_tm{}, last_tm{};
                    localtime_s(&now_tm, &now2);
                    localtime_s(&last_tm, &cd.last_hunt_daily);
                    bool new_day = (now_tm.tm_year != last_tm.tm_year || now_tm.tm_yday != last_tm.tm_yday);
                    if (new_day) {
                        int cur_scrolls = inventory_data[uid].count("hunt_scroll")
                                          ? inventory_data[uid]["hunt_scroll"] : 0;
                        int max_scrolls = 2;
                        // 呀呀的懸賞令：每日+1狩獵卷上限
                        if (inventory_data[uid].count("col_yaya_bounty") && inventory_data[uid]["col_yaya_bounty"] > 0)
                            max_scrolls = 3;
                        int to_give = std::max(0, max_scrolls - cur_scrolls);
                        if (to_give > 0) {
                            inventory_data[uid]["hunt_scroll"] += to_give;
                            gave_scrolls = true;
                        }
                        cd.last_hunt_daily = now2;
                        updated_daily = true;
                    }
                }
                if (gave_scrolls) {
                    save_chips(); save_inventory();
                    int cur_after = 0;
                    { std::lock_guard<std::mutex> lk2(data_mutex);
                      cur_after = inventory_data[uid].count("hunt_scroll") ? inventory_data[uid]["hunt_scroll"] : 0; }
                    std::string scroll_msg = "已補滿至 **2 張**（上限）";
                    if (!m.embeds.empty()) {
                        m.embeds[0].add_field("📜 每日狩獵卷", scroll_msg, false);
                    } else {
                        dpp::embed se; se.set_color(0x27AE60);
                        se.set_description("📜 " + scroll_msg);
                        m.embeds.push_back(se);
                    }
                } else if (updated_daily) {
                    save_chips(); // persist last_hunt_daily even when player already had max scrolls
                }
            }
            m.channel_id = ch;
            if (challenged) {
                // 驗證按鈕還沒按，先不要自動刪除訊息；改排一個逾時鎖定計時器
                bot.message_create(cm(m), [uid, ch, claim_token](const dpp::confirmation_callback_t& cb) {
                    if (!cb.is_error()) {
                        dpp::snowflake mid = std::get<dpp::message>(cb.value).id;
                        { std::lock_guard<std::mutex> lk(data_mutex); msg_owner[mid] = uid; }
                        schedule_claim_verify_timeout(uid, ch, mid, claim_token);
                    }
                });
            } else {
                bot.message_create(cm(m), [&bot, ch](const dpp::confirmation_callback_t& cb) {
                    if (!cb.is_error()) {
                        dpp::snowflake mid = std::get<dpp::message>(cb.value).id;
                        bot.start_timer([&bot, mid, ch](dpp::timer t) {
                            bot.message_delete(mid, ch); bot.stop_timer(t);
                        }, 15);
                    }
                });
            }
        }
        else if (content == "!每週領取") {
            bool claimed = false;
            dpp::message m = handle_weekly_claim(uid, &claimed);
            if (claimed) {
                int64_t repaid = bank_auto_repay(uid, WEEKLY_AMOUNT / 2);
                if (repaid > 0) {
                    save_chips(); save_bank();
                    if (!m.embeds.empty())
                        m.embeds[0].add_field("💳 自動還款", std::to_string(repaid) + " 碼已從本次領取扣除", false);
                }
            }
            m.channel_id = ch;
            bot.message_create(cm(m), [&bot, ch](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    dpp::snowflake mid = std::get<dpp::message>(cb.value).id;
                    bot.start_timer([&bot, mid, ch](dpp::timer t) {
                        bot.message_delete(mid, ch); bot.stop_timer(t);
                    }, 15);
                }
            });
        }
        else if (content == "!商店") {
            dpp::message m = make_shop_main_msg(std::to_string((uint64_t)uid));
            m.channel_id = ch;
            bot.message_create(cm(m), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (content == "!記帳") {
            bool is_adm = is_draw_authorized_msg(uid, ev.msg.member.get_roles());
            dpp::message m = is_adm ? make_ledger_msg(0) : make_my_ledger_msg(uid);
            m.channel_id = ch;
            bot.message_create(cm(m), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (content == "!寵物") {
            dpp::message msg = make_pet_view_msg(uid,
                ev.msg.author.get_avatar_url(),
                ev.msg.member.get_nickname());
            msg.channel_id = ch;
            bot.message_create(cm(msg), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (content == "!大廳") {
            dpp::message msg = make_lobby_msg(uid,
                ev.msg.author.get_avatar_url(),
                ev.msg.member.get_nickname());
            msg.channel_id = ch;
            bot.message_create(cm(msg), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (content == "!搜索" || content.rfind("!搜索 ", 0) == 0) {
            std::string kw = content == "!搜索" ? "" : content.substr(std::string("!搜索 ").size());
            dpp::message m = kw.empty()
                ? dpp::message("請輸入關鍵字，例如：!搜索 濃縮液")
                : item_search_result_msg(kw);
            m.channel_id = ch;
            bot.message_create(cm(m));
        }
        else if (content == "!收藏") {
            std::string dn_ = ev.msg.member.get_nickname().empty() ? ev.msg.author.global_name : ev.msg.member.get_nickname();
            std::string av_ = ev.msg.author.get_avatar_url();
            dpp::message cm = make_collection_msg(uid, dn_, av_);
            cm.channel_id = ch;
            bot.message_create(::cm(cm), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) { std::lock_guard<std::mutex> lk(data_mutex); msg_owner[std::get<dpp::message>(cb.value).id] = uid; }
            });
        }
        else if (content == "!探險" || content == "！探險") {
            std::string dn_ = ev.msg.member.get_nickname().empty() ? ev.msg.author.global_name : ev.msg.member.get_nickname();
            std::string av_ = ev.msg.author.get_avatar_url();
            dpp::message am = make_adv_main_msg(uid, dn_, av_);
            am.channel_id = ch;
            bot.message_create(cm(am), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) { std::lock_guard<std::mutex> lk(data_mutex); msg_owner[std::get<dpp::message>(cb.value).id] = uid; }
            });
        }
        else if (content == "!強化") {
            std::string dn_ = ev.msg.member.get_nickname().empty() ? ev.msg.author.global_name : ev.msg.member.get_nickname();
            std::string av_ = ev.msg.author.get_avatar_url();
            dpp::message em = make_enhance_main_msg(uid, dn_, av_);
            em.channel_id = ch;
            bot.message_create(cm(em), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) { std::lock_guard<std::mutex> lk(data_mutex); msg_owner[std::get<dpp::message>(cb.value).id] = uid; }
            });
        }
        else if (content == "!股票") {
            std::string dn_ = ev.msg.member.get_nickname().empty() ? ev.msg.author.global_name : ev.msg.member.get_nickname();
            std::string av_ = ev.msg.author.get_avatar_url();
            dpp::message sm = make_stock_home_msg(uid, dn_, av_);
            sm.channel_id = ch;
            bot.message_create(cm(sm), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) { std::lock_guard<std::mutex> lk(data_mutex); msg_owner[std::get<dpp::message>(cb.value).id] = uid; }
            });
        }
        else if (content == "!拍賣" || content == "！拍賣") {
            dpp::message am = make_auction_home_msg(uid);
            am.channel_id = ch;
            bot.message_create(cm(am), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) { std::lock_guard<std::mutex> lk(data_mutex); msg_owner[std::get<dpp::message>(cb.value).id] = uid; }
            });
        }
        else if (content == "!背包") {
            std::string dn_ = ev.msg.member.get_nickname();
            dpp::message msg = make_bag_home_msg(uid, dn_, ev.msg.author.get_avatar_url());
            msg.channel_id = ch;
            bot.message_create(cm(msg), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (content == "!寵物圖鑑") {
            dpp::message msg = make_petdex_msg("嫩寶");
            msg.channel_id = ch;
            bot.message_create(cm(msg), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (content == "!管理員權限") {
            if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                dpp::message m; m.set_content("❌ 沒有權限！"); m.channel_id = ch;
                bot.message_create(cm(m)); return;
            }
            bot.message_create(cm(make_admin_panel_msg(ch)));
        }
        // !小黑屋／！小黑屋：查看／解除領取驗證的鎖定（限管理員）
        else if (content == "!小黑屋" || content == "！小黑屋") {
            if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                dpp::message m; m.set_content("❌ 沒有權限！"); m.channel_id = ch;
                bot.message_create(cm(m)); return;
            }
            dpp::message m = make_claim_jail_msg();
            m.channel_id = ch;
            bot.message_create(cm(m));
        }
        // !公告／！公告：不帶參數＝查看，帶參數＝設定（限管理員/副會長）
        else if (content == "!公告" || content == "！公告" ||
                 content.rfind("!公告 ", 0) == 0 || content.rfind("！公告 ", 0) == 0) {
            size_t sp = content.find(' ');
            std::string text = (sp == std::string::npos) ? "" : content.substr(sp + 1);
            dpp::message m;
            if (text.empty()) {
                m = make_announcement_view_msg();
            } else if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                m.set_content("❌ 沒有權限設定公告！");
            } else {
                std::string dn = ev.msg.member.get_nickname().empty()
                               ? ev.msg.author.username : ev.msg.member.get_nickname();
                m.set_content(set_announcement(text, dn));
            }
            m.channel_id = ch; bot.message_create(cm(m));
        }
        // !簽到 / ！簽到 [時間]：開始全體簽到（副會長/會長/管理員）
        // 時間格式：HH:MM 或 Xm（分鐘）或 Xh（小時）
        else if (content == "!簽到" || content == "！簽到" ||
                 content.rfind("!簽到 ", 0) == 0 || content.rfind("！簽到 ", 0) == 0) {
            if (!si_perm(uid, ev.msg.member.get_roles())) {
                dpp::message m; m.set_content("❌ 只有副會長、會長或管理員才能開始簽到！"); m.channel_id = ch;
                bot.message_create(cm(m)); return;
            }
            // 解析可選的截止時間
            std::string time_arg;
            { size_t sp = content.find(' '); if (sp != std::string::npos) time_arg = content.substr(sp + 1); }
            time_t deadline = parse_si_deadline(time_arg);
            bool was_active; { std::lock_guard<std::mutex> lk(data_mutex); was_active = g_signin.active; }
            dpp::message m = make_si_start_confirm_msg(deadline, was_active);
            m.channel_id = ch;
            bot.message_create(cm(m));
        }
        // !簽到名單 / ！簽到名單：查看目前簽到狀況（副會長/會長/管理員）
        else if (content == "!簽到名單" || content == "！簽到名單") {
            if (!si_perm(uid, ev.msg.member.get_roles())) {
                dpp::message m; m.set_content("❌ 只有副會長、會長或管理員才能查看簽到名單！"); m.channel_id = ch;
                bot.message_create(cm(m)); return;
            }
            dpp::message msg;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                if (!g_signin.active && g_signin.signed_in.empty() && g_signin.not_signed.empty()) {
                    dpp::message m; m.set_content("❌ 目前沒有進行中的簽到！"); m.channel_id = ch;
                    bot.message_create(cm(m)); return;
                }
                msg = make_si_overview_msg();
            }
            msg.channel_id = ch;
            bot.message_create(cm(msg));
        }
        // !結束簽到 / ！結束簽到：強制中斷目前簽到（副會長/會長/管理員）
        else if (content == "!結束簽到" || content == "！結束簽到") {
            if (!si_perm(uid, ev.msg.member.get_roles())) {
                dpp::message m; m.set_content("❌ 只有副會長、會長或管理員才能結束簽到！"); m.channel_id = ch;
                bot.message_create(cm(m)); return;
            }
            dpp::snowflake m_id = 0, m_ch = 0;
            dpp::message closed;
            bool had_session = false;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                if (!g_signin.active && g_signin.signed_in.empty() && g_signin.not_signed.empty()) {
                    dpp::message m; m.set_content("❌ 目前沒有進行中的簽到！"); m.channel_id = ch;
                    bot.message_create(cm(m)); return;
                }
                had_session = true;
                if (g_signin.timer_id != 0) { bot.stop_timer(g_signin.timer_id); g_signin.timer_id = 0; }
                g_signin.active = false;
                m_id = g_signin.message_id;
                m_ch = g_signin.channel_id;
                closed = make_si_closed_msg();
            }
            save_signin();
            if (m_id != 0) { closed.id = m_id; closed.channel_id = m_ch; bot.message_edit(cm(closed)); }
            dpp::message conf; conf.set_content("✅ 簽到已強制結束。"); conf.channel_id = ch;
            bot.message_create(cm(conf));
        }
        // !簽到重整 / ！簽到重整：踢人失敗（權限不足）卻誤刪名單時，用現在的伺服器成員重新補回未簽到名單（副會長/會長/管理員）
        else if (content == "!簽到重整" || content == "！簽到重整") {
            if (!si_perm(uid, ev.msg.member.get_roles())) {
                dpp::message m; m.set_content("❌ 只有副會長、會長或管理員才能重整簽到名單！"); m.channel_id = ch;
                bot.message_create(cm(m)); return;
            }
            dpp::snowflake gid = ev.msg.guild_id;
            bot.guild_get_members(gid, 1000, 0, [&bot, ch, gid](const dpp::confirmation_callback_t& cc) {
                if (cc.is_error()) {
                    bot.message_create(cm(dpp::message(ch, "❌ 無法取得伺服器成員列表！")));
                    return;
                }
                auto& gmap = std::get<dpp::guild_member_map>(cc.value);
                int added = 0;
                {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    for (auto& [muid, gm] : gmap) {
                        if (g_signin.signed_in.count(muid)) continue;
                        if (g_signin.not_signed.count(muid)) continue;
                        const dpp::user* user = dpp::find_user(muid);
                        if (user && user->is_bot()) continue;
                        std::string name;
                        if (!gm.get_nickname().empty()) name = gm.get_nickname();
                        else if (user) name = user->global_name.empty() ? user->username : user->global_name;
                        else name = "<@" + std::to_string((uint64_t)muid) + ">";
                        g_signin.not_signed[muid] = name;
                        added++;
                    }
                }
                save_signin();
                grant_unsigned_role_to_all(bot, gid, [&bot, ch, added](int granted) {
                    std::string note = granted < 0
                        ? "\n⚠️ 「未簽到人員」身分組建立/發放失敗，請確認機器人有「管理身分組」權限。"
                        : "，並補發「未簽到人員」身分組給 " + std::to_string(granted) + " 人。";
                    bot.message_create(cm(dpp::message(ch,
                        "✅ 已用目前伺服器成員名單重新比對，補回 **" + std::to_string(added) + "** 位未簽到成員" + note)));
                });
            });
        }
        // !經驗活動 <倍率> <持續時間>：開啟楓之谷世界養成系統「冒險」限時經驗活動；<倍率> 填 0 或 "結束" 可提前結束
        else if (content == "!經驗活動" || content == "！經驗活動" ||
                 content.rfind("!經驗活動 ", 0) == 0 || content.rfind("！經驗活動 ", 0) == 0) {
            if (!si_perm(uid, ev.msg.member.get_roles())) {
                dpp::message m; m.set_content("❌ 只有副會長、會長或管理員才能設定經驗活動！"); m.channel_id = ch;
                bot.message_create(cm(m)); return;
            }
            std::string args;
            { size_t sp = content.find(' '); if (sp != std::string::npos) args = content.substr(sp + 1); }
            bool active = maple_exp_event.until > time(nullptr);
            if (args.empty()) {
                dpp::message m;
                m.set_content(active
                    ? ("📅 經驗活動進行中：冒險經驗值 " + exp_tiers_desc(maple_exp_event.tiers, maple_exp_event.mult)
                       + "，到 <t:" + std::to_string((int64_t)maple_exp_event.until) + ":f>（<t:"
                       + std::to_string((int64_t)maple_exp_event.until) + ":R>）")
                    : "目前沒有進行中的經驗活動。\n用法：`!經驗活動 <倍率> <持續時間>`　例：`!經驗活動 2 3h`（時間格式：HH:MM／Xm／Xh）\n依等級分段：`!經驗活動 70:4,120:3,130:2.5,2 3h`（70級以下4倍、120級以下3倍、130級以下2.5倍、其餘2倍）\n提前結束：`!經驗活動 0`");
                m.channel_id = ch; bot.message_create(cm(m)); return;
            }
            std::istringstream iss(args);
            std::string mult_str, time_str;
            iss >> mult_str >> time_str;
            std::vector<std::pair<int, double>> tiers; double mult = 0; std::string tier_err;
            if (!exp_tiers_parse(mult_str, tiers, mult, tier_err)) {
                dpp::message m; m.set_content("❌ 等級分段倍率格式錯誤：" + tier_err + "\n例：`!經驗活動 70:4,120:3,130:2.5,2 3h`");
                m.channel_id = ch; bot.message_create(cm(m)); return;
            }
            if (mult <= 0 || mult_str == "結束") {
                { std::lock_guard<std::mutex> lk(data_mutex);
                  maple_exp_event_archive_current();
                  if (maple_exp_event.until > time(nullptr)) maple_exp_event.until = time(nullptr); }
                maple_save_exp_event();
                dpp::message m; m.set_content("✅ 經驗活動已結束。"); m.channel_id = ch; bot.message_create(cm(m)); return;
            }
            if (time_str.empty()) {
                dpp::message m; m.set_content("❌ 用法：`!經驗活動 <倍率> <持續時間>`　例：`!經驗活動 2 3h`");
                m.channel_id = ch; bot.message_create(cm(m)); return;
            }
            time_t until = parse_si_deadline(time_str);
            if (until <= time(nullptr)) {
                dpp::message m; m.set_content("❌ 時間格式錯誤或已經過去，格式：HH:MM／Xm／Xh／M/D HH:MM");
                m.channel_id = ch; bot.message_create(cm(m)); return;
            }
            dpp::message m = make_expevent_start_confirm_msg(mult, until, active, tiers);
            m.channel_id = ch; bot.message_create(cm(m));
        }
        // !個人經驗 [玩家ID或@ <倍率> <持續時間>]：擁有者私下給單一玩家冒險經驗倍率。
        // 只有擁有者能用（is_our_cmd 已擋），在伺服器打的話指令訊息會被刪掉，所有回覆一律私訊擁有者，不在任何畫面顯示。
        else if (content == "!個人經驗" || content == "！個人經驗" ||
                 content.rfind("!個人經驗 ", 0) == 0 || content.rfind("！個人經驗 ", 0) == 0) {
            auto dm_owner = [&](const std::string& t) { bot.direct_message_create(cm(uid), cm(dpp::message(t))); };
            std::string args;
            { size_t sp = content.find(' '); if (sp != std::string::npos) args = content.substr(sp + 1); }
            std::istringstream iss(args);
            std::string who, mult_str, time_str;
            iss >> who >> mult_str >> time_str;
            time_t now_t = time(nullptr);
            if (who.empty()) {
                std::string t = "🤫 **個人經驗倍率**（只有你看得到）\n";
                int n = 0;
                {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    for (auto& [pu, w] : maple_personal_exp) {
                        if (w.until <= now_t) continue;
                        n++;
                        t += "• <@" + std::to_string(pu) + ">（" + std::to_string(pu) + "）×" + fmt_exp_mult(w.mult)
                           + "，到 <t:" + std::to_string((int64_t)w.until) + ":f>（<t:" + std::to_string((int64_t)w.until) + ":R>）\n";
                    }
                }
                if (n == 0) t += "目前沒有生效中的個人倍率。\n";
                t += "\n用法：`!個人經驗 <玩家ID或@> <倍率> <持續時間>`　例：`!個人經驗 123456789 2 3h`\n"
                     "結束：`!個人經驗 <玩家ID> 0`　時間格式：HH:MM／Xm／Xh／M/D HH:MM\n"
                     "-# 只影響冒險經驗，乘在所有加成之後；預估畫面不會顯示，其他人看不到。";
                dm_owner(t); return;
            }
            std::string digits; for (char ch2 : who) if (ch2 >= '0' && ch2 <= '9') digits += ch2;
            uint64_t target = 0; try { target = std::stoull(digits); } catch (...) {}
            if (target == 0) { dm_owner("❌ 找不到玩家ID，請輸入數字ID或 @玩家。"); return; }
            double mult = 0; try { mult = std::stod(mult_str); } catch (...) {}
            if (mult <= 1.0 || mult_str == "結束") {
                bool had = false;
                {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    auto it = maple_personal_exp.find(target);
                    if (it != maple_personal_exp.end()) {
                        had = it->second.until > now_t;
                        // 不直接刪掉：把結束時間設成現在，冒險還沒結算的話，前面已經跑掉的那段倍率還是算數
                        if (it->second.until > now_t) it->second.until = now_t;
                    }
                }
                maple_save_personal_exp();
                dm_owner(had ? "✅ 已結束 <@" + std::to_string(target) + "> 的個人經驗倍率。"
                             : "ℹ️ <@" + std::to_string(target) + "> 目前沒有生效中的個人經驗倍率。");
                return;
            }
            if (mult > 100) { dm_owner("❌ 倍率太大了（上限 ×100）。"); return; }
            if (time_str.empty()) { dm_owner("❌ 用法：`!個人經驗 <玩家ID或@> <倍率> <持續時間>`　例：`!個人經驗 123456789 2 3h`"); return; }
            time_t until = parse_si_deadline(time_str);
            if (until <= now_t) { dm_owner("❌ 時間格式錯誤或已經過去，格式：HH:MM／Xm／Xh／M/D HH:MM"); return; }
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                maple_personal_exp[target] = MapleExpEventWindow{mult, now_t, until};
            }
            maple_save_personal_exp();
            dm_owner("🤫 已私下給 <@" + std::to_string(target) + "> 冒險經驗 ×" + fmt_exp_mult(mult)
                     + "，到 <t:" + std::to_string((int64_t)until) + ":f>（<t:" + std::to_string((int64_t)until) + ":R>）。\n"
                     "-# 不會通知對方，也不會在任何畫面顯示。重新設定會直接覆蓋。");
        }
        // !擊殺紀錄 [首領或地區關鍵字]：野外首領擊殺紀錄（時間／伺服器／誰）
        else if (content == "!擊殺紀錄" || content == "！擊殺紀錄" ||
                 content.rfind("!擊殺紀錄 ", 0) == 0 || content.rfind("！擊殺紀錄 ", 0) == 0) {
            dpp::message m; m.channel_id = ch;
            if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                m.set_content("❌ 沒有權限！"); bot.message_create(cm(m)); return;
            }
            std::string kw;
            { size_t sp = content.find(' '); if (sp != std::string::npos) kw = content.substr(sp + 1); }
            while (!kw.empty() && kw.front() == ' ') kw.erase(0, 1);
            while (!kw.empty() && kw.back() == ' ') kw.pop_back();
            dpp::message km = maple_wb_kill_log_msg(kw, 0);
            km.channel_id = ch;
            bot.message_create(cm(km)); return;
        }
        // !掉落活動 <倍率 0/2/3> <日期>：野外首領擊殺改掉 N 個寶箱；倍率 0 結束
        else if (content == "!掉落活動" || content == "！掉落活動" ||
                 content.rfind("!掉落活動 ", 0) == 0 || content.rfind("！掉落活動 ", 0) == 0) {
            dpp::message m; m.channel_id = ch;
            if (!si_perm(uid, ev.msg.member.get_roles())) {
                m.set_content("❌ 只有副會長、會長或管理員才能設定掉落活動！"); bot.message_create(cm(m)); return;
            }
            std::string args;
            { size_t sp = content.find(' '); if (sp != std::string::npos) args = content.substr(sp + 1); }
            while (!args.empty() && args.front() == ' ') args.erase(0, 1);
            if (args.empty()) {
                m.set_content(drop_event_status_text()
                    + "\n用法：`!掉落活動 <倍率> <日期>`　倍率 2／3＝野外首領每次擊殺掉 2／3 個該首領寶箱"
                      "\n例：`!掉落活動 2 11/10`（到 11/10 當天結束）、`!掉落活動 3 11/10 22:00`；提前結束：`!掉落活動 0`");
                bot.message_create(cm(m)); return;
            }
            std::string mult_str = args, date_arg;
            { size_t sp = args.find(' '); if (sp != std::string::npos) { mult_str = args.substr(0, sp); date_arg = args.substr(sp + 1); } }
            int mult = -1; try { mult = std::stoi(mult_str); } catch (...) {}
            if (mult_str == "結束") mult = 0;
            m.set_content(drop_event_apply(mult, date_arg)); bot.message_create(cm(m)); return;
        }
        // ── 骰子/射/火箭/卷軸/刮刮樂/猜數字 → handlers_games.cpp ───────────
        else if (content.rfind("!骰子", 0) == 0 ||
                 (content.rfind("!射", 0) == 0 && (content.size() == 4 || content[4] == ' ')) ||
                 (content.rfind("!火箭", 0) == 0 && (content.size() == 7 || content[7] == ' ')) ||
                 (content.rfind("!卷軸使用", 0) == 0 && (content.size() == 13 || content[13] == ' ')) ||
                 (content.rfind("!刮", 0) == 0 && (content.size() == 4 || content[4] == ' ')) ||
                 (content.rfind("!轉", 0) == 0 && (content.size() == 4 || content[4] == ' ')) ||
                 ((content.rfind("!猜", 0) == 0 || content.rfind("！猜", 0) == 0)
                  && content.rfind("!猜拳", 0) != 0 && content.rfind("！猜拳", 0) != 0)) {
            handle_games_message(ev, content, uid, ch); return;
        }
        // !更新：擁有者限定。git pull（有衝突就放棄）→ 編譯 → 成功才結束，由看門狗重開新版
        else if (content == "!更新") {
            static std::atomic<bool> updating{false};
            auto dm_owner = [&bot, uid](const std::string& t) { bot.direct_message_create(cm(uid), cm(dpp::message(t))); };
#ifndef _WIN32
            dm_owner("❌ 自動更新只支援 Windows（看門狗＋PowerShell 流程）。");
#else
            if (updating.exchange(true)) { dm_owner("⏳ 已經在更新中了。"); }
            else {
                dm_owner("🔄 開始更新：pull → 編譯（要幾分鐘，這段時間 bot 照常運作）…");
                std::thread([&bot, dm_owner]() {
                    namespace fs = std::filesystem;
                    fs::path root = fs::current_path().parent_path().parent_path(); // cwd = <repo>\build\Release
                    std::string cmd = "powershell -NoProfile -ExecutionPolicy Bypass -File \"" + (root / "update_bot.ps1").string()
                                    + "\" -Root \"" + root.string() + "\" > update_log.txt 2>&1";
                    int rc = std::system(("\"" + cmd + "\"").c_str());
                    std::string log;
                    { std::ifstream f("update_log.txt"); std::stringstream ss; ss << f.rdbuf(); log = ss.str(); }
                    if (log.size() > 1500) log = "…" + log.substr(log.size() - 1500);
                    if (rc == 0) {
                        dm_owner("✅ 更新完成，bot 即將重開（約 15 秒）。\n```\n" + log + "\n```");
                        std::this_thread::sleep_for(std::chrono::seconds(3));
                        std::_Exit(0);
                    }
                    std::string why = rc == 2 ? "ℹ️ 沒有新版本。" : rc == 3 ? "❌ 編譯失敗，已還原舊版，bot 沒有重開。" : "❌ 沒有更新（pull 失敗／有衝突／本機有未提交修改）。";
                    dm_owner(why + "\n```\n" + log + "\n```");
                    updating = false;
                }).detach();
            }
#endif
        }
        // !發紅包 籌碼 [秒數]
        else if (content == "!發紅包" || content.rfind("!發紅包 ", 0) == 0) {
            int64_t amt = 0, secs = 30;
            { std::istringstream is(content.substr(std::string("!發紅包").size())); is >> amt; int64_t s2; if (is >> s2) secs = s2; }
            dpp::message m;
            RedPacket rp;
            std::string err = amt <= 0 ? "用法：`!發紅包 籌碼 秒數`  例：`!發紅包 1000 30`（秒數可省略，預設 30，範圍 5～600）"
                                       : create_red_packet(uid, ch, amt, secs, rp);
            if (!err.empty()) { m.set_content(err); m.channel_id = ch; bot.message_create(cm(m)); }
            else {
                dpp::message rm = make_red_packet_msg(rp, false); rm.channel_id = ch;
                uint64_t rid = rp.id;
                bot.message_create(cm(rm), [rid, ch](const dpp::confirmation_callback_t& cb) {
                    if (!cb.is_error()) red_packet_set_msg(rid, std::get<dpp::message>(cb.value).id, ch);
                });
            }
        }
        // !轉帳 @mention <碼>
        else if (content.rfind("!轉帳", 0) == 0 && content.size() > 7) {
            std::string rest = content.substr(content.find(' ') + 1);
            dpp::snowflake to_uid = parse_mention(rest);
            size_t gt = rest.find('>');
            int64_t amount = 0;
            if (gt != std::string::npos) {
                try { amount = std::stoll(rest.substr(gt + 1)); } catch (...) {}
            }
            if (!to_uid || amount <= 0) {
                dpp::message m; m.set_content("用法：`!轉帳 @對象 籌碼量`  例：`!轉帳 @王小明 200`");
                m.channel_id = ch; bot.message_create(cm(m));
            } else {
                bool has_loan_block = false;
                {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    auto it = bank_data.find(uid);
                    has_loan_block = (it != bank_data.end() && it->second.loan > 0);
                }
                if (has_loan_block) {
                    dpp::message m; m.set_content("❌ 你有未還清的借款，無法轉帳！請先至 `!銀行` 還清借款。");
                    m.channel_id = ch; bot.message_create(cm(m));
                } else {
                    std::string from_name = "<@" + std::to_string((uint64_t)uid)    + ">";
                    std::string to_name   = "<@" + std::to_string((uint64_t)to_uid) + ">";
                    dpp::message m = handle_transfer_request(uid, from_name, to_uid, to_name, amount);
                    m.channel_id = ch; bot.message_create(cm(m));
                }
            }
        }
        // !警告 @mention [原因]
        else if (content.rfind("!警告", 0) == 0 && content.find('@') != std::string::npos) {
            dpp::snowflake target = parse_mention(content);
            if (warn_disabled_guild(ev.msg.guild_id)) {
                dpp::message m; m.set_content(WARN_DISABLED_MSG);
                m.set_reference(ev.msg.id); m.channel_id = ch; bot.message_create(cm(m));
            } else if (!target) {
                dpp::message m; m.set_content("用法：`!警告 @對象`  或  `!警告 @對象 原因`");
                m.set_reference(ev.msg.id); m.channel_id = ch; bot.message_create(cm(m));
            } else {
                size_t gt = content.find('>');
                std::string reason;
                if (gt != std::string::npos && gt + 2 < content.size())
                    reason = content.substr(gt + 2);
                std::string target_name = "<@" + std::to_string((uint64_t)target) + ">";
                dpp::message m = handle_warn(target, target_name, reason);
                m.set_reference(ev.msg.id); m.channel_id = ch; bot.message_create(cm(m));
            }
        }
        else if (content == "!警告榜單") {
            dpp::message m = handle_warn_board(0, ev.msg.guild_id);
            m.set_reference(ev.msg.id); m.channel_id = ch; bot.message_create(cm(m));
        }
        // !幸運頻道 <最大頻道數>
        else if (content.rfind("!幸運頻道", 0) == 0) {
            std::string rest = content.size() > 9 ? content.substr(content.find(' ') + 1) : "";
            int max_ch = rest.empty() ? 0 : std::atoi(rest.c_str());
            if (max_ch < 1) {
                dpp::message m; m.set_content("用法：`!幸運頻道 最大頻道數`  例：`!幸運頻道 8`");
                m.set_reference(ev.msg.id); m.channel_id = ch; bot.message_create(cm(m));
            } else {
                std::mt19937 rng(std::random_device{}());
                int lucky = std::uniform_int_distribution<int>(1, max_ch)(rng);
                dpp::embed e;
                e.set_title("🎰  幸運頻道").set_color(0xF39C12);
                e.set_description("🍀  本次幸運頻道是 **頻道 " + std::to_string(lucky) + "**！");
                dpp::message m; m.add_embed(e);
                m.set_reference(ev.msg.id); m.channel_id = ch; bot.message_create(cm(m));
            }
        }
        // ── 21點 → handlers_bj.cpp ──────────────────────────────────────────
        else if (content.rfind("!21", 0) == 0 && (content.size() == 3 || content[3] == ' ')) {
            handle_bj_message(ev, content, uid, ch); return;
        }
        // ── 狼人殺 / 一夜狼人 → handlers_wolf.cpp
        else if (content == "!狼人殺" || content == "!偷看" || content == "!狼人殺榜單" ||
                 content == "!一夜狼人" || content == "!一夜狼人規則" || content == "!狼人殺規則") {
            handle_wolf_message(ev, content, uid, ch); return;
        }
        // !交易 @對象 我的道具ID 我的道具數量 我的籌碼 對方道具ID 對方道具數量 對方籌碼  (ID=0 表示不出，數量預設1)
        else if (content.rfind("!交易", 0) == 0) {
            auto trade_usage = [&]() {
                dpp::message m; m.channel_id = ch;
                m.set_content("用法：`!交易 @對象 我的道具ID 數量 我出的籌碼 我出的瘋幣 對方道具ID 數量 對方出的籌碼 對方出的瘋幣`（不出填 0，數量預設1）\n例：`!交易 @小明 50001 1 0 0 50002 1 500 0`");
                bot.message_create(cm(m));
            };
            dpp::snowflake target = parse_mention(content);
            size_t gt = content.find('>');
            if (!target || gt == std::string::npos) { trade_usage(); return; }
            if (target == uid) {
                dpp::message m; m.channel_id = ch;
                m.set_content("❌ 不能和自己交易！");
                bot.message_create(cm(m)); return;
            }
            std::istringstream iss(content.substr(gt + 1));
            int from_item_id = 0, to_item_id = 0;
            int64_t from_qty = 1, to_qty = 1, from_chips = 0, to_chips = 0, from_coins = 0, to_coins = 0;
            iss >> from_item_id >> from_qty >> from_chips >> from_coins >> to_item_id >> to_qty >> to_chips >> to_coins;
            if (from_qty <= 0) from_qty = 1;
            if (to_qty   <= 0) to_qty   = 1;
            if (from_coins < 0) from_coins = 0;
            if (to_coins   < 0) to_coins   = 0;
            if (from_coins > 0 && mv_get_coins(uid) < from_coins) {
                dpp::message m; m.channel_id = ch;
                m.set_content("❌ 你的瘋幣不足（需 " + std::to_string(from_coins) + "）！");
                bot.message_create(cm(m)); return;
            }

            // Validate sender's side
            if (mv_is_enh_trade_id(from_item_id)) from_qty = 1; // 強化裝備是唯一實例，數量固定1
            auto [from_key, from_iname] = trade_item_info(from_item_id, uid);
            if (from_item_id && from_key.empty()) {
                dpp::message m; m.channel_id = ch;
                m.set_content(mv_is_enh_trade_id(from_item_id)
                    ? "❌ 找不到這件強化裝備，可能已經不存在或正穿在身上（要先卸下才能交易）！"
                    : "❌ 道具 ID `" + std::to_string(from_item_id) + "` 不存在！");
                bot.message_create(cm(m)); return;
            }
            if (!from_key.empty()) {
                if (trade_item_blocked(uid, from_key)) {
                    dpp::message m; m.channel_id = ch;
                    m.set_content("❌ **" + from_iname + "** 不可交易！");
                    bot.message_create(cm(m)); return;
                }
                if (!trade_has_item(uid, from_key, from_qty)) {
                    dpp::message m; m.channel_id = ch;
                    m.set_content("❌ 你沒有 **" + std::to_string(from_qty) + "** 個/股 **" + from_iname + "**！");
                    bot.message_create(cm(m)); return;
                }
            }
            if (from_chips < 0) from_chips = 0;
            if (from_chips > 0) {
                bool has_lovebook_chk = false;
                { std::lock_guard<std::mutex> lk(data_mutex); has_lovebook_chk = col_has_lovebook(uid); }
                int64_t from_fee_chk = has_lovebook_chk ? 0 : (from_chips + 99) / 100;
                if (get_chips(uid) < from_chips + from_fee_chk) {
                    dpp::message m; m.channel_id = ch;
                    m.set_content("❌ 你的籌碼不足（含 1% 手續費 " + std::to_string(from_fee_chk) + " 碼，需 " + std::to_string(from_chips + from_fee_chk) + " 碼）！");
                    bot.message_create(cm(m)); return;
                }
            }
            if (to_chips < 0) to_chips = 0;
            if (mv_is_enh_trade_id(to_item_id)) {
                dpp::message m; m.channel_id = ch;
                m.set_content("❌ 沒辦法指定要求對方特定的強化裝備（看不到對方的編號），只能請對方自己發起交易！");
                bot.message_create(cm(m)); return;
            }
            auto [to_key_chk, to_iname_chk] = trade_item_info(to_item_id, target);
            if (to_item_id && to_key_chk.empty()) {
                dpp::message m; m.channel_id = ch;
                m.set_content("❌ 對方道具 ID `" + std::to_string(to_item_id) + "` 不存在！");
                bot.message_create(cm(m)); return;
            }
            if (!to_key_chk.empty()) {
                if (trade_item_blocked(target, to_key_chk)) {
                    dpp::message m; m.channel_id = ch;
                    m.set_content("❌ **" + to_iname_chk + "** 不可交易！");
                    bot.message_create(cm(m)); return;
                }
            }

            TradeOffer t;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                t.id = trade_counter++;
                t.from_uid = uid; t.to_uid = target; t.channel_id = ch;
                t.from_item_id = from_item_id; t.from_qty = from_qty; t.from_chips = from_chips; t.from_coins = from_coins;
                t.to_item_id   = to_item_id;   t.to_qty   = to_qty;   t.to_chips   = to_chips;   t.to_coins   = to_coins;
                t.created_at   = time(nullptr);
                trade_offers[t.id] = t;
            }
            std::string from_name = ev.msg.author.username;
            std::string to_name = "<@" + std::to_string((uint64_t)target) + ">";
            dpp::message m = make_trade_msg(t, from_name, to_name);
            m.channel_id = ch;
            bot.message_create(cm(m), [uid, tid = t.id](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        // ── 誰是臥底 → handlers_uc.cpp
        else if (content == "!臥底" || content == "！臥底" ||
                 content == "!誰是臥底" || content == "！誰是臥底" ||
                 content == "!臥底 遊玩成人內容" || content == "！臥底 遊玩成人內容" ||
                 content == "!誰是臥底 遊玩成人內容" || content == "！誰是臥底 遊玩成人內容") {
            handle_uc_message(ev, content, uid, ch); return;
        }
        else if (content == "!轉蛋") {
            std::string dn = ev.msg.member.get_nickname().empty()
                           ? ev.msg.author.username : ev.msg.member.get_nickname();
            std::string av = ev.msg.author.get_avatar_url();
            dpp::message m = make_gacha_main_msg(uid, dn, av);
            m.channel_id = ch;
            bot.message_create(cm(m), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (content == "!裝備") {
            std::string dn = ev.msg.member.get_nickname().empty()
                           ? ev.msg.author.username : ev.msg.member.get_nickname();
            std::string av = ev.msg.author.get_avatar_url();
            Pet pet;
            { std::lock_guard<std::mutex> lk(data_mutex);
              auto it = pet_data.find(uid); if (it != pet_data.end()) pet = it->second; }
            dpp::message m = make_equip_msg(uid, pet, dn, av);
            m.channel_id = ch;
            bot.message_create(cm(m), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        // ── 怪物狩獵 → handlers_hunt.cpp
        else if (content == "!怪物狩獵" || content == "!狩獵規則") {
            handle_hunt_message(ev, content, uid, ch); return;
        }
        // ── 楓之谷世界養成 → handlers_maple.cpp
        else if (content == "!養成") {
            handle_maple_message(ev, content, uid, ch); return;
        }
        else if (content == "!道具圖鑑") {
            dpp::message m = make_itemdex_main_msg(uid);
            m.channel_id = ch;
            bot.message_create(cm(m), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (content == "!裝備圖鑑") {
            dpp::message m = make_equipdex_main_msg(uid);
            m.channel_id = ch;
            bot.message_create(cm(m), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        // ── 輪盤 → handlers_roulette.cpp
        else if (content.rfind("!輪盤", 0) == 0) {
            handle_roulette_message(ev, content, uid, ch); return;
        }
        // ── 猜拳
        else if (content.rfind("!猜拳", 0) == 0 || content.rfind("！猜拳", 0) == 0) {
            handle_rps_message(ev, content, uid, ch); return;
        }
        else if (content == "!合成") {
            dpp::message msg = make_craft_msg(uid);
            msg.channel_id = ch;
            bot.message_create(cm(msg), [uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) { std::lock_guard<std::mutex> lk(data_mutex); msg_owner[std::get<dpp::message>(cb.value).id] = uid; }
            });
        }
        else if (content == "!貓") {
            bot.request("https://api.thecatapi.com/v1/images/search", dpp::m_get,
                [&bot, ch](const dpp::http_request_completion_t& res) {
                    auto fail = [&]() {
                        dpp::message m; m.channel_id = ch;
                        m.set_content("❌ 抓不到貓貓 QQ 請稍後再試");
                        bot.message_create(cm(m));
                    };
                    if (res.status != 200) { fail(); return; }
                    try {
                        auto j = nlohmann::json::parse(res.body);
                        std::string url = j[0]["url"].get<std::string>();
                        dpp::embed e;
                        e.set_title("🐱 隨機貓貓").set_color(0xFFB6C1).set_image(url);
                        dpp::message m; m.channel_id = ch; m.add_embed(e);
                        bot.message_create(cm(m));
                    } catch (...) { fail(); }
                });
        }
        else if (content == "!笑話") {
            bot.request("https://v2.jokeapi.dev/joke/Any?safe-mode", dpp::m_get,
                [&bot, ch](const dpp::http_request_completion_t& res) {
                    auto fail = [&]() {
                        dpp::message m; m.channel_id = ch;
                        m.set_content("❌ 抓不到笑話 QQ 請稍後再試");
                        bot.message_create(cm(m));
                    };
                    if (res.status != 200) { fail(); return; }
                    try {
                        auto j = nlohmann::json::parse(res.body);
                        if (j.value("error", false)) { fail(); return; }
                        std::string type     = j["type"].get<std::string>();
                        std::string category = j["category"].get<std::string>();
                        dpp::embed e;
                        e.set_title("😂 隨機笑話").set_color(0xF1C40F);
                        e.set_footer(dpp::embed_footer().set_text("分類：" + category + "　|　來源：JokeAPI (safe-mode)"));
                        if (type == "single") {
                            e.set_description(j["joke"].get<std::string>());
                        } else {
                            std::string setup    = j["setup"].get<std::string>();
                            std::string delivery = j["delivery"].get<std::string>();
                            e.set_description("**" + setup + "**\n\n||" + delivery + "||");
                        }
                        dpp::message m; m.channel_id = ch; m.add_embed(e);
                        bot.message_create(cm(m));
                    } catch (...) { fail(); }
                });
        }
        // !抽獎／！抽獎 時間 人數 獎品
        else {
            std::string prefix;
            if      (content.rfind("!抽獎", 0) == 0) prefix = "!抽獎";
            else if (content.rfind("！抽獎", 0) == 0) prefix = "！抽獎";
            if (!prefix.empty()) {
                bool authorized = is_draw_authorized_msg(uid, ev.msg.member.get_roles());
                if (!authorized) {
                    ev.reply(cm("❌ 只有管理員或副會長才能開抽獎！"));
                    return;
                }
                std::string rest = content.size() > prefix.size()
                                   ? content.substr(prefix.size() + 1) : "";
                if (rest.empty()) {
                    ev.reply(cm("用法：`!抽獎 時間 人數 獎品`　例：`!抽獎 5h 4 3張突襲`"));
                    return;
                }
                // Parse:  time_str  count  prize...
                std::istringstream iss(rest);
                std::string time_str, count_str;
                iss >> time_str >> count_str;
                std::string prize;
                std::getline(iss >> std::ws, prize);
                if (prize.empty() || count_str.empty()) {
                    ev.reply(cm("用法：`!抽獎 時間 人數 獎品`　例：`!抽獎 5h 4 3張突襲`"));
                    return;
                }
                int duration = parse_duration(time_str);
                int winner_count = std::max(1, std::atoi(count_str.c_str()));

                Giveaway gw;
                {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    gw.id           = giveaway_counter++;
                    gw.channel_id   = ch;
                    gw.host_id      = uid;
                    gw.prize        = prize;
                    gw.winner_count = winner_count;
                    gw.end_time     = time(nullptr) + duration;
                    giveaways[gw.id] = gw;
                }
                save_giveaways();
                dpp::message gw_msg = make_giveaway_msg(gw);
                gw_msg.set_reference(ev.msg.id);
                bot.message_create(cm(gw_msg), [gid = gw.id](const dpp::confirmation_callback_t& cb) {
                    if (!cb.is_error()) {
                        auto& m = std::get<dpp::message>(cb.value);
                        std::lock_guard<std::mutex> lk(data_mutex);
                        giveaways[gid].msg_id     = m.id;
                        giveaways[gid].channel_id = m.channel_id;
                    }
                    save_giveaways();
                });
            }
        }
    });

    // ── 按鈕 ──────────────────────────────────────────────────────────────────
    bot.on_button_click([&bot](const dpp::button_click_t& ev) {
        if (is_blacklisted(ev.command.get_issuing_user().id)) return;
        if (!channel_allowed(ev.command.guild_id, ev.command.channel_id)) return;
        const std::string& cid  = ev.custom_id;
        const dpp::user&   user = ev.command.get_issuing_user();
        dpp::snowflake     uid  = user.id;
        bool               adm  = is_admin(ev.command);

      try {
        if (devmsg_handle_button(ev)) return;
        if (item_search_handle_button(ev)) return;
        if (nn_handle_button(ev)) return;
        if (nb_handle_button(ev)) return;
        // ── 幫助翻頁 ──────────────────────────────────────────────────────────
        if (cid.rfind("help_prev_", 0) == 0 || cid.rfind("help_next_", 0) == 0) {
            bool is_prev = cid.rfind("help_prev_", 0) == 0;
            int cur_page = std::stoi(cid.substr(is_prev ? 10 : 10));
            int new_page = is_prev ? cur_page - 1 : cur_page + 1;
            ev.reply(dpp::ir_update_message, cm(make_help_msg(new_page)));
        }
        // ── 領取驗證按鈕 ─────────────────────────────────────────────────────
        else if (cid.rfind("claim_verify_", 0) == 0) {
            std::string rest = cid.substr(13);
            size_t sep = rest.find('_'); if (sep == std::string::npos) return;
            dpp::snowflake bu(std::stoull(rest.substr(0, sep)));
            if (uid != bu) { ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的驗證！").set_flags(dpp::m_ephemeral))); return; }
            int idx = 0;
            try { idx = std::stoi(rest.substr(sep + 1)); } catch (...) {}
            bool granted = false;
            dpp::message m = handle_claim_verify(uid, idx, &granted);
            if (granted) {
                int64_t repaid = bank_auto_repay(uid, CLAIM_AMOUNT / 2);
                if (repaid > 0) {
                    save_chips(); save_bank();
                    if (!m.embeds.empty())
                        m.embeds[0].add_field("💳 自動還款", std::to_string(repaid) + " 碼已從本次領取扣除", false);
                }
            }
            ev.reply(dpp::ir_update_message, cm(m));
        }
        // ── 小黑屋按鈕（限管理員）────────────────────────────────────────────────
        else if (cid.rfind("claimjail_", 0) == 0) {
            if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
            }
            if (cid == "claimjail_home") {
                ev.reply(dpp::ir_update_message, cm(make_claim_jail_msg()));
            } else if (cid == "claimjail_list") {
                ev.reply(dpp::ir_update_message, cm(make_claim_jail_list_msg()));
            } else if (cid.rfind("claimjail_unlock_", 0) == 0) {
                dpp::snowflake target(std::stoull(cid.substr(std::string("claimjail_unlock_").size())));
                claim_jail_unlock(target);
                ev.reply(dpp::ir_update_message, cm(make_claim_jail_msg()));
            }
        }
        // ── 中斷卡住的遊戲（限管理員）────────────────────────────────────────────
        else if (cid.rfind("adminkill_", 0) == 0) {
            if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
            }
            dpp::snowflake target = 0;
            std::string notice;
            if (cid.rfind("adminkill_hunt_", 0) == 0) {
                target = dpp::snowflake(std::stoull(cid.substr(std::string("adminkill_hunt_").size())));
                dpp::timer tid = 0;
                { std::lock_guard<std::mutex> lk(data_mutex);
                  auto it = monster_hunt_games.find(target);
                  if (it != monster_hunt_games.end()) { tid = it->second.timer_id; monster_hunt_games.erase(it); }
                }
                if (tid) g_bot->stop_timer(tid);
                notice = "已中斷怪物狩獵";
            } else if (cid.rfind("adminkill_village_", 0) == 0) {
                target = dpp::snowflake(std::stoull(cid.substr(std::string("adminkill_village_").size())));
                dpp::timer tid = 0;
                { std::lock_guard<std::mutex> lk(data_mutex);
                  auto it = village_games.find(target);
                  if (it != village_games.end()) { tid = it->second.timer_id; village_games.erase(it); }
                }
                if (tid) g_bot->stop_timer(tid);
                notice = "已中斷村落挑戰";
            } else if (cid.rfind("adminkill_raidroom_", 0) == 0) {
                std::string rest = cid.substr(std::string("adminkill_raidroom_").size());
                size_t sep = rest.find('_'); if (sep == std::string::npos) return;
                target = dpp::snowflake(std::stoull(rest.substr(0, sep)));
                dpp::snowflake rch(std::stoull(rest.substr(sep + 1)));
                dpp::timer rtid = 0;
                { std::lock_guard<std::mutex> lk(data_mutex);
                  auto it = raid_rooms.find(rch);
                  if (it != raid_rooms.end()) { rtid = it->second.timer_id; raid_rooms.erase(it); }
                }
                if (rtid) g_bot->stop_timer(rtid);
                notice = "已解散組隊房間";
            } else if (cid.rfind("adminkill_raid_", 0) == 0) {
                std::string rest = cid.substr(std::string("adminkill_raid_").size());
                size_t sep = rest.find('_'); if (sep == std::string::npos) return;
                target = dpp::snowflake(std::stoull(rest.substr(0, sep)));
                dpp::snowflake rch(std::stoull(rest.substr(sep + 1)));
                dpp::timer tid = 0;
                { std::lock_guard<std::mutex> lk(data_mutex);
                  auto it = raid_games.find(rch);
                  if (it != raid_games.end()) { tid = it->second.timer_id; raid_games.erase(it); }
                }
                if (tid) g_bot->stop_timer(tid);
                notice = "已中斷組隊戰鬥";
            } else if (cid.rfind("adminkill_dd_", 0) == 0) {
                std::string rest = cid.substr(std::string("adminkill_dd_").size());
                size_t sep = rest.find('_'); if (sep == std::string::npos) return;
                target = dpp::snowflake(std::stoull(rest.substr(0, sep)));
                dpp::snowflake rch(std::stoull(rest.substr(sep + 1)));
                dpp::timer tid = 0;
                { std::lock_guard<std::mutex> lk(data_mutex);
                  auto it = dd_games.find(rch);
                  if (it != dd_games.end()) { tid = it->second.timer_id; dd_games.erase(it); }
                }
                if (tid) g_bot->stop_timer(tid);
                notice = "已中斷暗黑龍王戰鬥";
            } else if (cid.rfind("adminkill_bj_", 0) == 0) {
                target = dpp::snowflake(std::stoull(cid.substr(std::string("adminkill_bj_").size())));
                { std::lock_guard<std::mutex> lk(data_mutex);
                  auto uit = user_bj.find(target);
                  if (uit != user_bj.end()) { bj_games.erase(uit->second); user_bj.erase(uit); }
                }
                notice = "已中斷21點";
            } else if (cid.rfind("adminkill_dice_", 0) == 0) {
                target = dpp::snowflake(std::stoull(cid.substr(std::string("adminkill_dice_").size())));
                { std::lock_guard<std::mutex> lk(data_mutex);
                  auto uit = user_dice.find(target);
                  if (uit != user_dice.end()) { dice_games.erase(uit->second); user_dice.erase(uit); }
                }
                notice = "已中斷骰子";
            } else if (cid.rfind("adminkill_shoot_", 0) == 0) {
                target = dpp::snowflake(std::stoull(cid.substr(std::string("adminkill_shoot_").size())));
                { std::lock_guard<std::mutex> lk(data_mutex); shoot_games.erase(target); }
                notice = "已中斷射龍門";
            } else if (cid.rfind("adminkill_rocket_", 0) == 0) {
                target = dpp::snowflake(std::stoull(cid.substr(std::string("adminkill_rocket_").size())));
                { std::lock_guard<std::mutex> lk(data_mutex); rocket_games.erase(target); }
                notice = "已中斷火箭升空";
            } else if (cid.rfind("adminkill_scratch_", 0) == 0) {
                target = dpp::snowflake(std::stoull(cid.substr(std::string("adminkill_scratch_").size())));
                sk_cancel_refund(target); // 退回已先扣的押注並存檔
                notice = "已中斷刮刮樂";
            } else if (cid.rfind("adminkill_guess_", 0) == 0) {
                target = dpp::snowflake(std::stoull(cid.substr(std::string("adminkill_guess_").size())));
                { std::lock_guard<std::mutex> lk(data_mutex); guess_games.erase(target); }
                notice = "已中斷猜數字";
            } else if (cid.rfind("adminkill_rps_", 0) == 0) {
                std::string rest = cid.substr(std::string("adminkill_rps_").size());
                size_t sep = rest.find('_'); if (sep == std::string::npos) return;
                target = dpp::snowflake(std::stoull(rest.substr(0, sep)));
                dpp::snowflake rch(std::stoull(rest.substr(sep + 1)));
                { std::lock_guard<std::mutex> lk(data_mutex); rps_games.erase(rch); }
                notice = "已中斷猜拳";
            } else if (cid.rfind("adminkill_roulette_", 0) == 0) {
                std::string rest = cid.substr(std::string("adminkill_roulette_").size());
                size_t sep = rest.find('_'); if (sep == std::string::npos) return;
                target = dpp::snowflake(std::stoull(rest.substr(0, sep)));
                dpp::snowflake rch(std::stoull(rest.substr(sep + 1)));
                dpp::timer tid = 0;
                { std::lock_guard<std::mutex> lk(data_mutex);
                  auto it = roulette_rooms.find(rch);
                  if (it != roulette_rooms.end()) { tid = it->second.timer_id; roulette_rooms.erase(it); }
                }
                if (tid) g_bot->stop_timer(tid);
                notice = "已中斷俄羅斯輪盤";
            } else if (cid.rfind("adminkill_onw_", 0) == 0) {
                std::string rest = cid.substr(std::string("adminkill_onw_").size());
                size_t sep = rest.find('_'); if (sep == std::string::npos) return;
                target = dpp::snowflake(std::stoull(rest.substr(0, sep)));
                dpp::snowflake rch(std::stoull(rest.substr(sep + 1)));
                { std::lock_guard<std::mutex> lk(data_mutex);
                  auto it = channel_onw_game.find(rch);
                  if (it != channel_onw_game.end()) { onw_games.erase(it->second); channel_onw_game.erase(it); }
                }
                notice = "已中斷一夜狼人";
            } else if (cid.rfind("adminkill_uc_", 0) == 0) {
                std::string rest = cid.substr(std::string("adminkill_uc_").size());
                size_t sep = rest.find('_'); if (sep == std::string::npos) return;
                target = dpp::snowflake(std::stoull(rest.substr(0, sep)));
                dpp::snowflake rch(std::stoull(rest.substr(sep + 1)));
                { std::lock_guard<std::mutex> lk(data_mutex);
                  auto it = channel_uc_game.find(rch);
                  if (it != channel_uc_game.end()) { uc_games.erase(it->second); channel_uc_game.erase(it); }
                }
                notice = "已中斷誰是臥底";
            } else return;
            ev.reply(dpp::ir_update_message, cm(make_admin_kill_report_msg(target, notice)));
        }
        // ── 清除本頻道／清除全部進行中的遊戲（限管理員）─────────────────────────
        else if (cid == "admin_clear_channel_btn") {
            if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
            }
            int n = admin_kill_channel(ev.command.channel_id);
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("✅ 已清除本頻道 **" + std::to_string(n) + "** 筆進行中的遊戲。").set_flags(dpp::m_ephemeral)));
        }
        else if (cid == "admin_clear_all_btn") {
            if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
            }
            dpp::component row; row.set_type(dpp::cot_action_row);
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("✅ 確認清除全部").set_id("admin_clear_all_confirm").set_style(dpp::cos_danger));
            row.add_component(dpp::component().set_type(dpp::cot_button)
                .set_label("❌ 取消").set_id("admin_clear_all_cancel").set_style(dpp::cos_secondary));
            dpp::message m("⚠️ 這會清除**全伺服器、每個人**正在進行的怪物狩獵／村落挑戰／組隊房間／組隊戰鬥／暗黑龍王／21點／骰子／射龍門／火箭升空／刮刮樂／猜數字／猜拳／俄羅斯輪盤／一夜狼人／誰是臥底，直接中斷、不補償，且無法復原（不會動到累計勝負等統計資料）。\n（探險不受影響，會繼續在背景進行，跟寵物打工一樣）確定嗎？");
            m.add_component(row);
            ev.reply(dpp::ir_channel_message_with_source, cm(m.set_flags(dpp::m_ephemeral)));
        }
        else if (cid == "admin_clear_all_confirm") {
            if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
            }
            int n = admin_kill_everything();
            ev.reply(dpp::ir_update_message,
                cm(dpp::message("✅ 已清除全伺服器 **" + std::to_string(n) + "** 筆進行中的遊戲。").set_flags(dpp::m_ephemeral)));
        }
        else if (cid == "admin_clear_all_cancel") {
            ev.reply(dpp::ir_update_message, cm(dpp::message("已取消。").set_flags(dpp::m_ephemeral)));
        }
        else if (cid == "admin_toggle_verify_btn") {
            if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
            }
            g_claim_verify_enabled = !g_claim_verify_enabled;
            save_settings();
            ev.reply(dpp::ir_update_message, cm(make_admin_panel_msg()));
        }
        else if (cid == "admin_toggle_123_btn") {
            if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
            }
            g_owner_raid_auto = !g_owner_raid_auto;
            save_settings();
            ev.reply(dpp::ir_update_message, cm(make_admin_panel_msg()));
        }
        // ── 簽到系統按鈕 ──────────────────────────────────────────────────────
        // si_btn：任何人點擊「我要簽到」→ 直接簽到
        else if (cid == "si_btn") {
            std::string display_name;
            bool was_unsigned = false;
            bool session_still_active = false;
            dpp::snowflake si_ch = 0, si_mid = 0, si_gid = 0;
            dpp::message updated_main;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                session_still_active = g_signin.active;
                auto it = g_signin.not_signed.find(uid);
                if (it != g_signin.not_signed.end()) {
                    display_name = it->second;
                    if (session_still_active) {
                        g_signin.signed_in[uid] = display_name;
                        g_signin.not_signed.erase(it);
                        was_unsigned = true;
                        updated_main = make_si_status_msg();
                    }
                } else {
                    display_name = g_signin.signed_in.count(uid) ? g_signin.signed_in[uid] : "";
                }
                si_ch  = g_signin.channel_id;
                si_mid = g_signin.message_id;
                si_gid = g_signin.guild_id;
            }
            if (was_unsigned) remove_unsigned_role(bot, si_gid, uid);
            if (!was_unsigned) {
                std::string msg;
                if (!session_still_active)
                    msg = "❌ 簽到已結束！";
                else if (!display_name.empty())
                    msg = "✅ 你已完成簽到！";
                else
                    msg = "❌ 你不在這次簽到名單中！（簽到開始後才加入伺服器）";
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message(msg).set_flags(dpp::m_ephemeral)));
                return;
            }
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("✅ 簽到成功！歡迎 **" + display_name + "**！").set_flags(dpp::m_ephemeral)));
            if (si_mid != 0) {
                save_signin();
                updated_main.id = si_mid; updated_main.channel_id = si_ch;
                bot.message_edit(cm(updated_main));
            }
        }
        // si_checked：查看已簽到名單（副會長/會長/管理員）
        else if (cid == "si_checked") {
            if (!si_perm(uid, ev.command.member.get_roles())) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
            }
            dpp::message m;
            { std::lock_guard<std::mutex> lk(data_mutex); m = make_si_checked_msg(); }
            ev.reply(dpp::ir_update_message, cm(m));
        }
        // si_unc_{page}：查看未簽到名單分頁
        else if (cid.rfind("si_unc_", 0) == 0) {
            if (!si_perm(uid, ev.command.member.get_roles())) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
            }
            int page = 0;
            try { page = std::stoi(cid.substr(7)); } catch (...) {}
            dpp::message m;
            { std::lock_guard<std::mutex> lk(data_mutex); m = make_si_unchecked_msg(page); }
            ev.reply(dpp::ir_update_message, cm(m));
        }
        // si_back：返回名單總覽
        else if (cid == "si_back") {
            if (!si_perm(uid, ev.command.member.get_roles())) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
            }
            dpp::message m;
            { std::lock_guard<std::mutex> lk(data_mutex); m = make_si_overview_msg(); }
            ev.reply(dpp::ir_update_message, cm(m));
        }
        // si_kick_{tuid}_{page}：踢出確認
        else if (cid.rfind("si_kick_", 0) == 0) {
            if (!si_perm(uid, ev.command.member.get_roles())) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string rest = cid.substr(8);
            auto sep = rest.rfind('_');
            if (sep == std::string::npos) return;
            dpp::snowflake tuid(std::stoull(rest.substr(0, sep)));
            int page = 0;
            try { page = std::stoi(rest.substr(sep + 1)); } catch (...) {}
            std::string name;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto it = g_signin.not_signed.find(tuid);
                if (it == g_signin.not_signed.end()) {
                    dpp::message m; { m = make_si_unchecked_msg(page); }
                    ev.reply(dpp::ir_update_message, cm(m)); return;
                }
                name = it->second;
            }
            dpp::message m;
            { std::lock_guard<std::mutex> lk(data_mutex); m = make_si_kick_confirm_msg(tuid, name, page); }
            ev.reply(dpp::ir_update_message, cm(m));
        }
        // si_kcf_{tuid}_{page}：確認踢出
        else if (cid.rfind("si_kcf_", 0) == 0) {
            if (!si_perm(uid, ev.command.member.get_roles())) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string rest = cid.substr(7);
            auto sep = rest.rfind('_');
            if (sep == std::string::npos) return;
            dpp::snowflake tuid(std::stoull(rest.substr(0, sep)));
            int page = 0;
            try { page = std::stoi(rest.substr(sep + 1)); } catch (...) {}
            std::string name;
            dpp::snowflake gid = 0;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto it = g_signin.not_signed.find(tuid);
                if (it != g_signin.not_signed.end()) name = it->second;
                gid = g_signin.guild_id;
            }
            if (name.empty() || gid == 0 || tuid == 0) {
                dpp::message m;
                { std::lock_guard<std::mutex> lk(data_mutex); m = make_si_unchecked_msg(page); }
                if (name.empty()) {
                    // 名單裡已經沒有這個人了，維持原樣顯示
                } else {
                    m.content = "❌ 找不到伺服器資訊，無法踢出 **" + name + "**。";
                }
                ev.reply(dpp::ir_update_message, cm(m));
                return;
            }
            // 踢人是非同步 API 呼叫，先 ACK 避免逾時，等 Discord 真的回應成功/失敗後才更新畫面，
            // 不然權限不足或身分組層級不夠時，Discord 端會靜默失敗，卻顯示「已踢出」誤導管理員。
            ev.reply(dpp::ir_deferred_update_message, cm(dpp::message()));
            std::string itoken = ev.command.token;
            bot.guild_member_kick(gid, tuid, [&bot, itoken, tuid, name, page](const dpp::confirmation_callback_t& cb) {
                std::string result;
                if (!cb.is_error()) {
                    { std::lock_guard<std::mutex> lk(data_mutex); g_signin.not_signed.erase(tuid); }
                    save_signin();
                    result = "✅ 已踢出 **" + name + "**。";
                } else {
                    auto err = cb.get_error();
                    std::string reason = !err.human_readable.empty() ? err.human_readable
                                        : (!err.message.empty() ? err.message : "未知錯誤");
                    result = "❌ 踢出失敗（HTTP " + std::to_string(cb.http_info.status)
                           + (err.code ? "，錯誤碼 " + std::to_string(err.code) : "")
                           + "）：" + reason
                           + "\n請確認機器人有「踢出成員」權限，且身分組高於對方。";
                }
                dpp::message m;
                { std::lock_guard<std::mutex> lk(data_mutex); m = make_si_unchecked_msg(page); }
                m.content = result;
                bot.interaction_response_edit(itoken, m);
            });
        }
        // si_kno_{page}：取消踢出
        else if (cid.rfind("si_kno_", 0) == 0) {
            int page = 0;
            try { page = std::stoi(cid.substr(7)); } catch (...) {}
            dpp::message m;
            { std::lock_guard<std::mutex> lk(data_mutex); m = make_si_unchecked_msg(page); }
            ev.reply(dpp::ir_update_message, cm(m));
        }
        // si_startok_{deadline}：確認開啟新的簽到（會覆蓋掉上一場紀錄，見 si_startno 的確認視窗）
        else if (cid.rfind("si_startok_", 0) == 0) {
            if (!si_perm(uid, ev.command.member.get_roles())) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 只有副會長、會長或管理員才能開始簽到！").set_flags(dpp::m_ephemeral))); return;
            }
            time_t deadline = 0;
            try { deadline = (time_t)std::stoll(cid.substr(std::string("si_startok_").size())); } catch (...) {}
            ev.reply(dpp::ir_deferred_update_message, cm(dpp::message()));
            dpp::snowflake gid = ev.command.guild_id;
            dpp::snowflake sch = ev.command.channel_id;
            si_do_start(bot, gid, sch, deadline,
                [ev, deadline](int total) {
                    std::string dl_note = deadline > 0
                        ? "，截止 <t:" + std::to_string((int64_t)deadline) + ":t>" : "";
                    ev.edit_original_response(cm(dpp::message(
                        "✅ 簽到已開始！共 **" + std::to_string(total) + "** 位成員需要簽到" + dl_note + "。")));
                },
                [ev](const std::string& err) { ev.edit_original_response(cm(dpp::message(err))); });
        }
        else if (cid == "si_startno") {
            dpp::message m; m.set_content("❌ 已取消，沒有開始新的簽到。");
            ev.reply(dpp::ir_update_message, cm(m));
        }
        // expevent_startok_{mult×100}_{until}：確認開啟新的經驗活動（會覆蓋掉上一次的設定）
        else if (cid.rfind("expevent_startok_", 0) == 0) {
            if (!si_perm(uid, ev.command.member.get_roles())) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 只有副會長、會長或管理員才能設定經驗活動！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string rest = cid.substr(std::string("expevent_startok_").size());
            size_t sep = rest.find('_');
            double mult = 0; time_t until = 0;
            std::vector<std::pair<int, double>> tiers;
            if (sep != std::string::npos) {
                try {
                    mult  = std::stoll(rest.substr(0, sep)) / 100.0;
                    std::string tail = rest.substr(sep + 1);
                    size_t sep2 = tail.find('_');
                    until = (time_t)std::stoll(sep2 == std::string::npos ? tail : tail.substr(0, sep2));
                    if (sep2 != std::string::npos) tiers = exp_tiers_decode(tail.substr(sep2 + 1));
                } catch (...) {}
            }
            if (mult <= 0 || until <= time(nullptr)) {
                ev.reply(dpp::ir_update_message, cm(dpp::message("❌ 這個確認視窗已經過期了，請重新下一次 `!經驗活動`。")));
                return;
            }
            { std::lock_guard<std::mutex> lk(data_mutex);
              maple_exp_event_archive_current();
              maple_exp_event.mult = mult; maple_exp_event.tiers = tiers; maple_exp_event.start = time(nullptr); maple_exp_event.until = until; }
            maple_save_exp_event();
            dpp::message m; m.set_content("✅ 經驗活動開始！養成系統「冒險」經驗值 " + exp_tiers_desc(tiers, mult)
                + "，持續到 <t:" + std::to_string((int64_t)until) + ":f>（<t:" + std::to_string((int64_t)until) + ":R>）");
            ev.reply(dpp::ir_update_message, cm(m));
        }
        else if (cid == "expevent_startno") {
            dpp::message m; m.set_content("❌ 已取消，沒有開始新的經驗活動。");
            ev.reply(dpp::ir_update_message, cm(m));
        }
        // ── 富豪榜翻頁 ────────────────────────────────────────────────────────
        else if (cid.rfind("sr_p_", 0) == 0 || cid.rfind("sr_d_", 0) == 0) {
            if (!page_is_mine(ev.command.message_id, uid)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的頁面！自己打 !股票房 開一個吧").set_flags(dpp::m_ephemeral))); return;
            }
            dpp::message m;
            if (stockroom_button(cid, m)) ev.reply(dpp::ir_update_message, cm(m));
        }
        else if (cid.rfind("lb_", 0) == 0) {
            if (!page_is_mine(ev.command.message_id, uid)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的頁面！").set_flags(dpp::m_ephemeral))); return;
            }
            int page = std::stoi(cid.substr(3));
            ev.reply(dpp::ir_update_message, cm(handle_leaderboard(page, 0, ev.command.guild_id)));
        }
        // ── 富豪榜（本伺服器）翻頁：lbg_<伺服器>_<頁> ─────────────────────────
        else if (cid.rfind("lbg_", 0) == 0) {
            if (!page_is_mine(ev.command.message_id, uid)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的頁面！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string rest = cid.substr(4);
            size_t sep = rest.find('_');
            if (sep == std::string::npos) return;
            dpp::snowflake gid(std::stoull(rest.substr(0, sep)));
            int page = 0; try { page = std::stoi(rest.substr(sep + 1)); } catch (...) {}
            ev.reply(dpp::ir_update_message, cm(handle_leaderboard(page, gid, ev.command.guild_id)));
        }
        // ── 富豪榜 全部／本伺服器 切換：lbsc_all 或 lbsc_g_<伺服器> ─────────────
        else if (cid.rfind("lbsc_", 0) == 0) {
            if (!page_is_mine(ev.command.message_id, uid)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的頁面！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string rest = cid.substr(5);
            if (rest == "all") {
                ev.reply(dpp::ir_update_message, cm(handle_leaderboard(0, 0, ev.command.guild_id)));
            } else if (rest.rfind("g_", 0) == 0) {
                dpp::snowflake gid(std::stoull(rest.substr(2)));
                ev.reply(dpp::ir_update_message, cm(handle_leaderboard(0, gid, ev.command.guild_id)));
            }
        }
        // ── 虧損榜翻頁 ───────────────────────────────────────────────────────
        else if (cid.rfind("losers_", 0) == 0) {
            if (!page_is_mine(ev.command.message_id, uid)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的頁面！").set_flags(dpp::m_ephemeral))); return;
            }
            // id format: losers_{page}_{dir}_{game}  dir='a'|'d'
            std::string rest = cid.substr(7);
            size_t p1 = rest.find('_');
            int page = p1 != std::string::npos ? std::stoi(rest.substr(0, p1)) : 0;
            size_t p2 = (p1 != std::string::npos) ? rest.find('_', p1+1) : std::string::npos;
            char dch = (p1 != std::string::npos && p1+1 < rest.size()) ? rest[p1+1] : 'a';
            bool asc = (dch == 'a' || dch == 'A');
            bool scoped = (dch == 'A' || dch == 'D');
            std::string game = (p2 != std::string::npos) ? rest.substr(p2+1) : "";
            ev.reply(dpp::ir_update_message, cm(handle_losers_board(page, game, asc,
                scoped ? ev.command.guild_id : dpp::snowflake(0), ev.command.guild_id)));
        }
        // ── 虧損榜 全部／本伺服器 切換：lsc_{dir}_{game}  dir='a'|'d'|'A'|'D' ──
        else if (cid.rfind("lsc_", 0) == 0) {
            if (!page_is_mine(ev.command.message_id, uid)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的頁面！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string rest = cid.substr(4);
            char dch = rest.empty() ? 'a' : rest[0];
            bool asc = (dch == 'a' || dch == 'A');
            bool scoped = (dch == 'A' || dch == 'D');
            std::string game = (rest.size() > 2) ? rest.substr(2) : "";
            ev.reply(dpp::ir_update_message, cm(handle_losers_board(0, game, asc,
                scoped ? ev.command.guild_id : dpp::snowflake(0), ev.command.guild_id)));
        }
        // ── 轉帳確認/取消 ─────────────────────────────────────────────────────
        // 不是發起人按的：只回私人提示，原訊息（含按鈕）保持不動，發起人仍可確認／取消
        else if ((cid.rfind("xfer_ok_", 0) == 0 || cid.rfind("xfer_free_", 0) == 0 || cid.rfind("xfer_cancel_", 0) == 0)
                 && [&]{
                     uint64_t tid = 0;
                     try { tid = std::stoull(cid.substr(cid.rfind('_') + 1)); } catch (...) { return false; }
                     std::lock_guard<std::mutex> lk(data_mutex);
                     auto it = pending_transfers.find(tid);
                     return it != pending_transfers.end() && it->second.from_uid != uid;
                 }()) {
            ev.reply(cm(dpp::message("❌ 只有發起轉帳的人才能按這些按鈕。").set_flags(dpp::m_ephemeral)));
        }
        else if (cid.rfind("xfer_ok_", 0) == 0) {
            uint64_t tid = std::stoull(cid.substr(8));
            ev.reply(dpp::ir_update_message, cm(handle_transfer_confirm(tid, uid, false)));
        }
        else if (cid.rfind("xfer_free_", 0) == 0) {
            uint64_t tid = std::stoull(cid.substr(10));
            ev.reply(dpp::ir_update_message, cm(handle_transfer_confirm(tid, uid, true)));
        }
        else if (cid.rfind("xfer_cancel_", 0) == 0) {
            uint64_t tid = std::stoull(cid.substr(12));
            ev.reply(dpp::ir_update_message, cm(handle_transfer_cancel(tid, uid)));
        }
        // ── 交易按鈕 ─────────────────────────────────────────────────────────
        else if (cid.rfind("trade_", 0) == 0) {
            bool accepting = (cid.rfind("trade_acc_", 0) == 0);
            uint64_t tid = std::stoull(cid.substr(cid.rfind('_') + 1));

            TradeOffer t;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto it = trade_offers.find(tid);
                if (it == trade_offers.end()) {
                    ev.reply(dpp::ir_channel_message_with_source,
                        cm(dpp::message("❌ 交易已過期或不存在！").set_flags(dpp::m_ephemeral))); return;
                }
                t = it->second;
            }
            std::string from_name = "<@" + std::to_string((uint64_t)t.from_uid) + ">";
            std::string to_name   = "<@" + std::to_string((uint64_t)t.to_uid)   + ">";

            if (accepting && uid != t.to_uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 只有 " + to_name + " 才能接受這筆交易！").set_flags(dpp::m_ephemeral))); return;
            }
            if (!accepting && uid != t.from_uid && uid != t.to_uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 你不是這筆交易的一方！").set_flags(dpp::m_ephemeral))); return;
            }

            if (!accepting) {
                { std::lock_guard<std::mutex> lk(data_mutex); trade_offers.erase(tid); }
                ev.reply(dpp::ir_update_message, cm(make_trade_msg(t, from_name, to_name, "rej"))); return;
            }

            // Accept: validate + execute under lock（fail_reason 決定後才在鎖外呼叫 make_trade_msg，
            // 避免 make_trade_msg 內部的 col_would_break_set 再次鎖 data_mutex 造成死鎖）
            std::string fail_reason;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto [fkey, fname2] = trade_item_info(t.from_item_id, t.from_uid, true);
                auto [tkey, tname2] = trade_item_info(t.to_item_id, t.to_uid, true);
                auto has_enough = [](dpp::snowflake u, const std::string& key, int64_t qty) {
                    if (key.empty()) return true;
                    { int enh_id; if (mv_enh_key_id(key, enh_id)) return mv_locked_has_enh_item(u, enh_id); }
                    if (trade_is_stock(key)) {
                        auto pit = player_stocks.find(u);
                        if (pit == player_stocks.end()) return false;
                        auto hit = pit->second.find(key);
                        return hit != pit->second.end() && hit->second.shares >= qty;
                    }
                    if (trade_is_mv(key)) return mv_locked_has_item(u, key, qty); // 楓之谷卷軸／裝備
                    auto it2 = inventory_data[u].find(key);
                    return it2 != inventory_data[u].end() && it2->second >= qty;
                };
                if (!has_enough(t.from_uid, fkey, t.from_qty))
                    fail_reason = "提案方已沒有足夠的該道具！交易取消。";
                int64_t from_fee = (t.from_chips > 0 && !col_has_lovebook(t.from_uid)) ? (t.from_chips + 99) / 100 : 0;
                int64_t to_fee   = (t.to_chips   > 0 && !col_has_lovebook(t.to_uid))   ? (t.to_chips   + 99) / 100 : 0;
                if (fail_reason.empty() && t.from_chips > 0 && chip_data[t.from_uid].chips < t.from_chips + from_fee)
                    fail_reason = "提案方籌碼不足（含手續費）！交易取消。";
                if (fail_reason.empty() && !has_enough(t.to_uid, tkey, t.to_qty))
                    fail_reason = "你沒有足夠的對方要求的道具！交易取消。";
                if (fail_reason.empty() && t.to_chips > 0 && chip_data[t.to_uid].chips < t.to_chips + to_fee)
                    fail_reason = "你的籌碼不足（含手續費）！交易取消。";
                if (fail_reason.empty() && t.from_coins > 0 && mv_locked_get_coins(t.from_uid) < t.from_coins)
                    fail_reason = "提案方瘋幣不足！交易取消。";
                if (fail_reason.empty() && t.to_coins > 0 && mv_locked_get_coins(t.to_uid) < t.to_coins)
                    fail_reason = "你的瘋幣不足！交易取消。";

                if (!fail_reason.empty()) {
                    trade_offers.erase(tid);
                } else {
                    // Execute
                    if (!fkey.empty()) trade_transfer_item(t.from_uid, t.to_uid, fkey, t.from_qty);
                    if (!tkey.empty()) trade_transfer_item(t.to_uid, t.from_uid, tkey, t.to_qty);
                    if (t.from_chips > 0) {
                        chip_data[t.from_uid].chips -= t.from_chips + from_fee;  // 手續費燒掉
                        chip_data[t.to_uid].chips   += t.from_chips;
                    }
                    if (t.to_chips > 0) {
                        chip_data[t.to_uid].chips   -= t.to_chips + to_fee;      // 手續費燒掉
                        chip_data[t.from_uid].chips += t.to_chips;
                    }
                    if (t.from_coins > 0) {  // 瘋幣無手續費
                        mv_locked_add_coins(t.from_uid, -t.from_coins);
                        mv_locked_add_coins(t.to_uid,    t.from_coins);
                    }
                    if (t.to_coins > 0) {
                        mv_locked_add_coins(t.to_uid,   -t.to_coins);
                        mv_locked_add_coins(t.from_uid,  t.to_coins);
                    }
                    trade_offers.erase(tid);
                }
            }
            if (!fail_reason.empty()) {
                ev.reply(dpp::ir_update_message, cm(make_trade_msg(t, from_name, to_name, fail_reason))); return;
            }
            save_chips();
            save_inventory();
            // 注意：強化裝備交易後，道具已經從原本的擁有者身上移走、換了新編號，不能再用
            // trade_item_info(舊id, 舊uid) 回頭查「這是不是 mv 道具」（查不到會回傳空字串，誤判沒交易
            // 到 mv 道具）。mv_is_enh_trade_id() 只是看 id 落在哪個區段，跟目前還查不查得到無關，穩定可靠。
            if (t.from_coins > 0 || t.to_coins > 0
                || mv_is_enh_trade_id(t.from_item_id) || mv_is_enh_trade_id(t.to_item_id)
                || trade_is_mv(trade_item_info(t.from_item_id, t.from_uid).first)
                || trade_is_mv(trade_item_info(t.to_item_id, t.to_uid).first))
                mv_save_data();
            if (trade_is_stock(trade_item_info(t.from_item_id, t.from_uid).first)
                || trade_is_stock(trade_item_info(t.to_item_id, t.to_uid).first))
                save_stock_holdings();
            ev.reply(dpp::ir_update_message, cm(make_trade_msg(t, from_name, to_name, "ok")));
        }
        // ── 組隊房間開始：依 boss 分流 ────────────────────────────────────────
        else if (cid.rfind("rroom_start_", 0) == 0) {
            dpp::snowflake rch(std::stoull(cid.substr(12)));
            bool is_dd = false;
            { std::lock_guard<std::mutex> lk(data_mutex);
              auto it = raid_rooms.find(rch);
              if (it != raid_rooms.end() && it->second.boss_key == "dark_dragon") is_dd = true;
            }
            if (is_dd) handle_dd_button(ev); else handle_raid_button(ev); return;
        }
        // ── 組隊 / 多人 Raid → handlers_raid.cpp ─────────────────────────────
        else if (cid.rfind("hunt_team_", 0) == 0 || cid.rfind("hunt_boss_", 0) == 0 ||
                 cid.rfind("rroom_", 0) == 0 || cid.rfind("raid_", 0) == 0) {
            handle_raid_button(ev); return;
        }
        // ── 暗黑龍王 → handlers_dd.cpp ───────────────────────────────────────
        else if (cid.rfind("dd_", 0) == 0) {
            handle_dd_button(ev); return;
        }
        // ── 探險系統 ──────────────────────────────────────────────────────────
        else if (cid.rfind("adv_", 0) == 0) {
            handle_adv_button(ev); return;
        }
        // ── 寵物強化 ──────────────────────────────────────────────────────────
        else if (cid.rfind("enh_", 0) == 0) {
            handle_enhance_button(ev); return;
        }
        // ── 股票市場 ──────────────────────────────────────────────────────────
        else if (cid.rfind("stock_", 0) == 0) {
            handle_stock_button(ev); return;
        }
        // ── 單人怪物狩獵 / 村落按鈕 → handlers_hunt.cpp ──────────────────────
        else if (cid.rfind("hunt_", 0) == 0 || cid.rfind("village_", 0) == 0) {
            handle_hunt_button(ev); return;
        }
        // ── 楓之谷世界養成按鈕 → handlers_maple.cpp ───────────────────────────
        else if (cid.rfind("maple_", 0) == 0) {
            handle_maple_button(ev); return;
        }
        // ── 21點按鈕 → handlers_bj.cpp ──────────────────────────────────────
        else if (cid.rfind("bj_", 0) == 0) {
            handle_bj_button(ev); return;
        }
        // ── 這局不算 ──────────────────────────────────────────────────────────
        else if (cid.rfind("game_cancel_", 0) == 0) {
            // game_cancel_{uid}_{type}_{refund}
            std::string rest = cid.substr(12);
            size_t s1 = rest.find('_');
            if (s1 == std::string::npos) return;
            dpp::snowflake gc_uid(std::stoull(rest.substr(0, s1)));
            if (uid != gc_uid) { ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 這不是你的道具！").set_flags(dpp::m_ephemeral))); return; }
            std::string after = rest.substr(s1+1);
            size_t s2 = after.find('_');
            if (s2 == std::string::npos) return;
            std::string gc_type = after.substr(0, s2);
            int64_t gc_refund = std::stoll(after.substr(s2+1));
            // Consume item
            { std::lock_guard<std::mutex> lk(data_mutex);
              auto it = inventory_data.find(uid);
              if (it == inventory_data.end() || it->second.count("game_cancel") == 0 || it->second.at("game_cancel") <= 0) {
                  ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 你沒有這局不算道具！").set_flags(dpp::m_ephemeral))); return;
              }
              it->second["game_cancel"]--;
            }
            // Refund chips
            add_chips(uid, gc_refund);
            // Undo stats
            if (gc_type == "rk") {
                { std::lock_guard<std::mutex> lk(data_mutex); auto& s = rocket_stats_data[uid]; if (s.losses > 0) s.losses--; s.profit += gc_refund; }
                save_rocketstats();
            } else if (gc_type == "di") {
                { std::lock_guard<std::mutex> lk(data_mutex); auto& s = dice_stats_data[uid]; if (s.losses > 0) s.losses--; s.profit += gc_refund; }
                save_dicestats();
            } else if (gc_type == "shl") {
                { std::lock_guard<std::mutex> lk(data_mutex); auto& s = shoot_stats_data[uid]; if (s.losses > 0) s.losses--; s.profit += gc_refund; }
                save_shootstats();
            } else if (gc_type == "shb") {
                { std::lock_guard<std::mutex> lk(data_mutex); auto& s = shoot_stats_data[uid]; if (s.bumps > 0) s.bumps--; s.profit += gc_refund; }
                save_shootstats();
            } else if (gc_type == "bj") {
                { std::lock_guard<std::mutex> lk(data_mutex); auto& s = bj_stats_data[uid]; if (s.losses > 0) s.losses--; s.profit += gc_refund; }
                save_bjstats();
            }
            save_inventory(); save_chips();
            dpp::embed ge;
            ge.set_title("🎴  這局不算！！").set_color(0x2ECC71);
            ge.set_description("已消耗 **這局不算** ×1\n退還 **+" + std::to_string(gc_refund) + "** 碼\n本局結果取消！");
            ev.reply(dpp::ir_update_message, cm(dpp::message().add_embed(ge)));
        }
        // ── 對不起我錯了 ──────────────────────────────────────────────────────────
        else if (cid.rfind("half_refund_", 0) == 0) {
            // half_refund_{uid}_{type}_{loss}
            std::string rest = cid.substr(12);
            size_t s1 = rest.find('_');
            if (s1 == std::string::npos) return;
            dpp::snowflake hr_uid(std::stoull(rest.substr(0, s1)));
            if (uid != hr_uid) { ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 這不是你的道具！").set_flags(dpp::m_ephemeral))); return; }
            std::string after = rest.substr(s1+1);
            size_t s2 = after.find('_');
            if (s2 == std::string::npos) return;
            int64_t hr_loss = std::stoll(after.substr(s2+1));
            int64_t hr_refund = hr_loss / 2;
            { std::lock_guard<std::mutex> lk(data_mutex);
              auto it = inventory_data.find(uid);
              if (it == inventory_data.end() || it->second.count("half_refund") == 0 || it->second.at("half_refund") <= 0) {
                  ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 你沒有對不起我錯了道具！").set_flags(dpp::m_ephemeral))); return;
              }
              it->second["half_refund"]--;
            }
            add_chips(uid, hr_refund);
            save_inventory(); save_chips();
            dpp::embed he;
            he.set_title("💸  對不起我錯了！！").set_color(0x3498DB);
            he.set_description("已消耗 **對不起我錯了** ×1\n退還損失的一半 **+" + std::to_string(hr_refund) + "** 碼");
            ev.reply(dpp::ir_update_message, cm(dpp::message().add_embed(he)));
        }
        // ── 寶珠合成 ──────────────────────────────────────────────────────────
        else if (cid.rfind("craft_orb_", 0) == 0) {
            // craft_orb_{type}_{uid}
            std::string rest = cid.substr(10);
            size_t s1 = rest.find('_');
            if (s1 == std::string::npos) { ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 無效合成請求").set_flags(dpp::m_ephemeral))); return; }
            std::string orb_type = rest.substr(0, s1);
            dpp::snowflake bu(std::stoull(rest.substr(s1 + 1)));
            if (uid != bu) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的視窗！").set_flags(dpp::m_ephemeral))); return;
            }
            struct OrbCraftInfo { std::string shard_key, orb_key, name; };
            static const std::map<std::string, OrbCraftInfo> CRAFT_MAP = {
                {"speed",      {"orb_shard_speed",      "EQ_K_SPEED",      "迅捷狼王的寶珠"}},
                {"athena",     {"orb_shard_athena",     "EQ_K_ATHENA",     "雅典娜的寶珠"}},
                {"bear",       {"orb_shard_bear",       "EQ_K_BEAR",       "巨山狂熊的寶珠"}},
                {"viking",     {"orb_shard_viking",     "EQ_K_VIKING",     "維京的寶珠"}},
                {"wargod",     {"orb_shard_wargod",     "EQ_K_WARGOD",     "狂怒戰神的寶珠"}},
                {"latus",      {"orb_shard_latus",      "EQ_K_LATUS",      "拉圖斯的寶珠"}},
                {"darkdragon", {"orb_shard_darkdragon", "EQ_K_DARKDRAGON", "暗黑龍王的寶珠"}},
            };
            auto cit = CRAFT_MAP.find(orb_type);
            if (cit == CRAFT_MAP.end()) { ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 未知寶珠類型").set_flags(dpp::m_ephemeral))); return; }
            const auto& ci = cit->second;
            bool ok = false;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto& inv = inventory_data[uid];
                if (inv.count(ci.shard_key) && inv[ci.shard_key] >= 10) {
                    inv[ci.shard_key] -= 10;
                    if (inv[ci.shard_key] == 0) inv.erase(ci.shard_key);
                    inv[ci.orb_key]++;
                    ok = true;
                }
            }
            if (!ok) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 碎片不足！需要 10 個才能合成。").set_flags(dpp::m_ephemeral))); return;
            }
            save_inventory();
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("✅ 合成成功！獲得 **" + ci.name + "** ×1！\n"
                             "前往 `!裝備` → 靈魂寶珠欄位裝備它。").set_flags(dpp::m_ephemeral)));
        }
        // ── 神名解放 ──────────────────────────────────────────────────────────
        else if (cid.rfind("craft_awaken_", 0) == 0) {
            std::string rest = cid.substr(13);
            size_t s1 = rest.find('_');
            if (s1 == std::string::npos) { ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 無效解放請求").set_flags(dpp::m_ephemeral))); return; }
            std::string awaken_type = rest.substr(0, s1);
            dpp::snowflake bu(std::stoull(rest.substr(s1 + 1)));
            if (uid != bu) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的視窗！").set_flags(dpp::m_ephemeral))); return;
            }
            const AwakenInfo* ai = nullptr;
            for (auto& a : AWAKEN_LIST) if (a.type == awaken_type) { ai = &a; break; }
            if (!ai) { ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 未知解放類型").set_flags(dpp::m_ephemeral))); return; }
            bool ok = false;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto& inv = inventory_data[uid];
                if (inv.count(ai->base_key) && inv[ai->base_key] >= 1 &&
                    inv.count("oracle_fragment") && inv["oracle_fragment"] >= AWAKEN_MATERIAL_NEED) {
                    inv[ai->base_key] -= 1;
                    if (inv[ai->base_key] == 0) inv.erase(ai->base_key);
                    inv["oracle_fragment"] -= AWAKEN_MATERIAL_NEED;
                    if (inv["oracle_fragment"] == 0) inv.erase("oracle_fragment");
                    inv[ai->true_key]++;
                    ok = true;
                }
            }
            if (!ok) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 材料不足！需要「" + ai->base_name + "」×1 ＋「神諭殘片」×" + std::to_string(AWAKEN_MATERIAL_NEED) + "。").set_flags(dpp::m_ephemeral))); return;
            }
            save_inventory();
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("✨ 神名解放成功！**" + ai->base_name + "** 解放為 **" + ai->true_name + "** ×1！\n"
                             "前往 `!裝備` → 靈魂寶珠欄位裝備它。").set_flags(dpp::m_ephemeral)));
        }
        else if (cid.rfind("craft_bb_wig_", 0) == 0 || cid.rfind("craft_bb_undies_", 0) == 0 || cid.rfind("craft_yaya_", 0) == 0) {
            bool is_wig = cid.rfind("craft_bb_wig_", 0) == 0;
            bool is_undies = cid.rfind("craft_bb_undies_", 0) == 0;
            size_t prefix_len = is_wig ? 13 : is_undies ? 16 : 11;
            dpp::snowflake bu(std::stoull(cid.substr(prefix_len)));
            if (uid != bu) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的視窗！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string broken_key = is_wig ? "col_bb_wig_broken" : is_undies ? "col_bb_undies_broken" : "col_yaya_torn_cloth";
            std::string full_key   = is_wig ? "col_bb_wig_full"   : is_undies ? "col_bb_undies_full"   : "col_yaya_starlight_dress";
            std::string full_name  = is_wig ? "Zoey散發氣味的秀髮" : is_undies ? "皮包遺失的粉紅內衣" : "呀呀的星輝霓裳";
            bool ok = false;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto& inv = inventory_data[uid];
                if (inv.count(broken_key) && inv[broken_key] >= 5) {
                    inv[broken_key] -= 5;
                    if (inv[broken_key] == 0) inv.erase(broken_key);
                    inv[full_key]++;
                    ok = true;
                }
            }
            if (!ok) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 戰損版數量不足！需要 5 個才能合成。").set_flags(dpp::m_ephemeral))); return;
            }
            save_inventory();
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("✅ 合成成功！獲得 **" + full_name + "** ×1！").set_flags(dpp::m_ephemeral)));
        }
        else if (cid.rfind("craft_main_", 0) == 0) {
            dpp::snowflake bu(std::stoull(cid.substr(11)));
            if (uid != bu) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的視窗！").set_flags(dpp::m_ephemeral))); return;
            }
            ev.reply(dpp::ir_update_message, cm(make_craft_msg(uid)));
        }
        // ── 背包 / 商店 / 轉蛋 / 裝備按鈕 → handlers_shop.cpp ──────────────
        else if (cid.rfind("shop_", 0) == 0 || cid.rfind("gacha_", 0) == 0 ||
                 cid.rfind("equip_", 0) == 0 || cid.rfind("bag_", 0) == 0) {
            handle_shop_button(ev); return;
        }
        // ── 寵物 / 大廳 / 天賦按鈕 ────────────────────────────────────────────
        else if (cid.rfind("lobby_", 0) == 0 || cid.rfind("pet_", 0) == 0 || cid.rfind("talent_pick_", 0) == 0 || cid.rfind("talent_slot_", 0) == 0) {
            handle_pet_button(ev); return;
        }
        // ── 銀行按鈕 ──────────────────────────────────────────────────────────
        else if (cid.rfind("bank_refresh_", 0) == 0) {
            dpp::snowflake btn_uid(std::stoull(cid.substr(13)));
            if (uid != btn_uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的銀行！").set_flags(dpp::m_ephemeral))); return;
            }
            ev.reply(dpp::ir_update_message, cm(make_bank_msg(uid)));
        }
        else if (cid.rfind("bank_deposit_", 0) == 0) {
            dpp::snowflake btn_uid(std::stoull(cid.substr(13)));
            if (uid != btn_uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的銀行！").set_flags(dpp::m_ephemeral))); return;
            }
            int64_t chips;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                chips = chip_data[uid].chips;
            }
            dpp::interaction_modal_response modal(
                "bank_deposit_modal_" + std::to_string((uint64_t)uid), "💰 存款");
            modal.add_component(dpp::component().set_type(dpp::cot_text)
                .set_label("存款金額（錢包 " + std::to_string(chips) + " 碼）")
                .set_id("amount").set_text_style(dpp::text_short)
                .set_min_length(1).set_max_length(15)
                .set_placeholder("輸入要存入的碼數"));
            ev.dialog(modal);
        }
        else if (cid.rfind("bank_withdraw_", 0) == 0) {
            dpp::snowflake btn_uid(std::stoull(cid.substr(14)));
            if (uid != btn_uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的銀行！").set_flags(dpp::m_ephemeral))); return;
            }
            int64_t dep_total;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                dep_total = bank_data[uid].deposited;
            }
            dpp::interaction_modal_response modal(
                "bank_withdraw_modal_" + std::to_string((uint64_t)uid), "📤 提款");
            modal.add_component(dpp::component().set_type(dpp::cot_text)
                .set_label("提款金額（最多 " + std::to_string(dep_total) + " 碼）")
                .set_id("amount").set_text_style(dpp::text_short)
                .set_min_length(1).set_max_length(15)
                .set_placeholder("輸入要提出的碼數（或 all）"));
            ev.dialog(modal);
        }
        else if (cid.rfind("bank_borrow_", 0) == 0) {
            dpp::snowflake btn_uid(std::stoull(cid.substr(12)));
            if (uid != btn_uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的銀行！").set_flags(dpp::m_ephemeral))); return;
            }
            dpp::interaction_modal_response modal(
                "bank_borrow_modal_" + std::to_string((uint64_t)uid), "💸 借款");
            modal.add_component(dpp::component().set_type(dpp::cot_text)
                .set_label("借款金額（上限 " + std::to_string(effective_max_loan(uid)) + " 碼，利率 " + std::to_string((int)(effective_loan_rate(uid)*100)) + "%/天）")
                .set_id("amount").set_text_style(dpp::text_short)
                .set_min_length(1).set_max_length(15)
                .set_placeholder("輸入要借的碼數"));
            ev.dialog(modal);
        }
        else if (cid.rfind("bank_repay_", 0) == 0) {
            dpp::snowflake btn_uid(std::stoull(cid.substr(11)));
            if (uid != btn_uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的銀行！").set_flags(dpp::m_ephemeral))); return;
            }
            int64_t total_owed;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto& bd = bank_data[uid];
                total_owed = calc_loan_with_interest(bd.loan, bd.loan_time);
            }
            dpp::interaction_modal_response modal(
                "bank_repay_modal_" + std::to_string((uint64_t)uid), "💳 還款");
            modal.add_component(dpp::component().set_type(dpp::cot_text)
                .set_label("還款金額（欠款 " + std::to_string(total_owed) + " 碼，可分次還）")
                .set_id("amount").set_text_style(dpp::text_short)
                .set_min_length(1).set_max_length(15)
                .set_placeholder("輸入要還的碼數（或 all 全額還款）"));
            ev.dialog(modal);
        }
        // ── 誰是臥底按鈕 → handlers_uc.cpp ──────────────────────────────────
        else if (cid.rfind("uc_", 0) == 0) {
            handle_uc_button(ev); return;
        }
        // ── onw / wolf buttons → handlers_wolf.cpp ────────────────────────────
        else if (cid.rfind("onw_again_", 0) == 0 || cid.rfind("onw_", 0) == 0 ||
                 cid.rfind("wolf_", 0) == 0) {
            handle_wolf_button(ev); return;
        }
        // ── 警告榜單按鈕 ──────────────────────────────────────────────────────
        else if (cid == "warn_board") {
            ev.reply(dpp::ir_update_message, cm(handle_warn_board(0, ev.command.guild_id)));
        }
        else if (cid == "warn_boardg") { // 本伺服器
            ev.reply(dpp::ir_update_message, cm(handle_warn_board(ev.command.guild_id, ev.command.guild_id)));
        }
        else if (cid.rfind("warn_detail_", 0) == 0) {
            std::string rest = cid.substr(12);
            bool scoped = rest.size() > 2 && rest.compare(rest.size() - 2, 2, "_g") == 0;
            if (scoped) rest.resize(rest.size() - 2);
            dpp::snowflake target(std::stoull(rest));
            ev.reply(dpp::ir_update_message, cm(handle_warn_detail(target, scoped)));
        }
        // ── 管理員面板 Modal 觸發 ─────────────────────────────────────────────
        else if (cid == "admin_chip_modal_btn" || cid == "admin_item_btn" || cid == "admin_maplecoin_btn" || cid == "admin_mapleexp_btn" || cid == "admin_kill_btn") {
            if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
            }
            if (cid == "admin_chip_modal_btn") {
                dpp::interaction_modal_response modal("admin_chips_modal", "管理員調整碼數");
                modal.add_component(dpp::component().set_type(dpp::cot_text)
                    .set_label("目標 User ID").set_id("target_uid")
                    .set_text_style(dpp::text_short).set_min_length(1).set_max_length(20)
                    .set_placeholder("例：457478323665240065"));
                modal.add_component(dpp::component().set_type(dpp::cot_text)
                    .set_label("碼數（負數可扣除）").set_id("chip_amount")
                    .set_text_style(dpp::text_short).set_min_length(1).set_max_length(15));
                ev.dialog(modal);
            } else if (cid == "admin_item_btn") {
                dpp::interaction_modal_response modal("admin_item_modal", "管理員給道具");
                modal.add_component(dpp::component().set_type(dpp::cot_text)
                    .set_label("目標 User ID").set_id("target_uid")
                    .set_text_style(dpp::text_short).set_min_length(1).set_max_length(20)
                    .set_placeholder("例：457478323665240065"));
                modal.add_component(dpp::component().set_type(dpp::cot_text)
                    .set_label("道具代碼").set_id("item_key")
                    .set_text_style(dpp::text_short).set_min_length(1).set_max_length(20)
                    .set_placeholder("inc_100 / grow_1 / evo_1 ..."));
                modal.add_component(dpp::component().set_type(dpp::cot_text)
                    .set_label("數量（負數＝沒收）").set_id("item_qty")
                    .set_text_style(dpp::text_short).set_min_length(1).set_max_length(5)
                    .set_placeholder("1"));
                ev.dialog(modal);
            } else if (cid == "admin_maplecoin_btn") {
                dpp::interaction_modal_response modal("admin_maplecoin_modal", "管理員給瘋幣");
                modal.add_component(dpp::component().set_type(dpp::cot_text)
                    .set_label("目標 User ID").set_id("target_uid")
                    .set_text_style(dpp::text_short).set_min_length(1).set_max_length(20)
                    .set_placeholder("例：457478323665240065"));
                modal.add_component(dpp::component().set_type(dpp::cot_text)
                    .set_label("瘋幣數量（負數可扣除）").set_id("coin_amount")
                    .set_text_style(dpp::text_short).set_min_length(1).set_max_length(15));
                ev.dialog(modal);
            } else if (cid == "admin_mapleexp_btn") {
                dpp::interaction_modal_response modal("admin_mapleexp_modal", "管理員給／扣養成經驗");
                modal.add_component(dpp::component().set_type(dpp::cot_text)
                    .set_label("目標 User ID").set_id("target_uid")
                    .set_text_style(dpp::text_short).set_min_length(1).set_max_length(20)
                    .set_placeholder("例：457478323665240065"));
                modal.add_component(dpp::component().set_type(dpp::cot_text)
                    .set_label("經驗值（負數扣除，最低扣到 0 不降級）").set_id("exp_amount")
                    .set_text_style(dpp::text_short).set_min_length(1).set_max_length(15));
                ev.dialog(modal);
            } else { // admin_kill_btn
                dpp::interaction_modal_response modal("admin_kill_lookup_modal", "查詢／中斷玩家遊戲");
                modal.add_component(dpp::component().set_type(dpp::cot_text)
                    .set_label("目標 User ID").set_id("target_uid")
                    .set_text_style(dpp::text_short).set_min_length(1).set_max_length(20)
                    .set_placeholder("例：457478323665240065"));
                ev.dialog(modal);
            }
        }
        // ── 記帳：Tab 切換 ────────────────────────────────────────────────────
        else if (cid.rfind("ledger_tab_", 0) == 0) {
            if (!adm) { ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 只有管理員可以使用記帳本！").set_flags(dpp::m_ephemeral))); return; }
            std::string filter = cid.substr(11);
            ev.reply(dpp::ir_update_message, cm(make_ledger_msg(0, filter)));
        }
        // ── 記帳：刪除單筆 ────────────────────────────────────────────────────
        else if (cid.rfind("ledger_del_", 0) == 0) {
            if (!page_is_mine(ev.command.message_id, uid)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的頁面！").set_flags(dpp::m_ephemeral))); return;
            }
            if (!adm) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 只有管理員可以刪除帳單！").set_flags(dpp::m_ephemeral))); return;
            }
            // format: ledger_del_{filter}_{page}_{record_id}
            std::string rest = cid.substr(11);
            size_t s1 = rest.find('_');
            if (s1 == std::string::npos) return;
            std::string filter = rest.substr(0, s1);
            rest = rest.substr(s1 + 1);
            size_t s2 = rest.find('_');
            if (s2 == std::string::npos) return;
            int page        = std::stoi(rest.substr(0, s2));
            uint64_t rec_id = std::stoull(rest.substr(s2 + 1));
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto it = std::find_if(purchase_records.begin(), purchase_records.end(),
                    [rec_id](const PurchaseRecord& r){ return r.id == rec_id; });
                if (it != purchase_records.end()) purchase_records.erase(it);
            }
            save_purchases();
            ev.reply(dpp::ir_update_message, cm(make_ledger_msg(page, filter)));
        }
        // ── 記帳：翻頁 ────────────────────────────────────────────────────────
        else if (cid.rfind("ledger_page_", 0) == 0) {
            if (!page_is_mine(ev.command.message_id, uid)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的頁面！").set_flags(dpp::m_ephemeral))); return;
            }
            if (!adm) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 只有管理員可以使用記帳本！").set_flags(dpp::m_ephemeral))); return;
            }
            // format: ledger_page_{filter}_{page}
            std::string rest = cid.substr(12);
            size_t sep = rest.rfind('_');
            if (sep == std::string::npos) return;
            std::string filter = rest.substr(0, sep);
            int page = std::stoi(rest.substr(sep + 1));
            ev.reply(dpp::ir_update_message, cm(make_ledger_msg(page, filter)));
        }
        // ── 個人記帳：Tab 切換 ────────────────────────────────────────────────
        else if (cid.rfind("my_ledger_tab_", 0) == 0) {
            // my_ledger_tab_{uid}_{filter}
            std::string rest = cid.substr(14);
            size_t sep = rest.find('_');
            if (sep == std::string::npos) return;
            dpp::snowflake btn_uid(std::stoull(rest.substr(0, sep)));
            if (uid != btn_uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的帳本！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string filter = rest.substr(sep + 1);
            ev.reply(dpp::ir_update_message, cm(make_my_ledger_msg(uid, 0, filter)));
        }
        // ── 個人記帳：翻頁 ────────────────────────────────────────────────────
        else if (cid.rfind("my_ledger_page_", 0) == 0) {
            // my_ledger_page_{uid}_{filter}_{page}
            std::string rest = cid.substr(15);
            size_t s1 = rest.find('_');
            if (s1 == std::string::npos) return;
            dpp::snowflake btn_uid(std::stoull(rest.substr(0, s1)));
            if (uid != btn_uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的帳本！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string rest2 = rest.substr(s1 + 1);
            size_t s2 = rest2.rfind('_');
            if (s2 == std::string::npos) return;
            std::string filter = rest2.substr(0, s2);
            int page = std::stoi(rest2.substr(s2 + 1));
            ev.reply(dpp::ir_update_message, cm(make_my_ledger_msg(uid, page, filter)));
        }
        // ── 遊戲按鈕 (骰子/猜數字/射/火箭/卷軸/刮刮樂) → handlers_games.cpp ─
        else if (cid.rfind("dc_", 0) == 0 || cid.rfind("guess_", 0) == 0 ||
                 cid.rfind("shoot_", 0) == 0 || cid.rfind("rocket_", 0) == 0 ||
                 cid.rfind("scroll_", 0) == 0 || cid.rfind("sc9_", 0) == 0 ||
                 cid.rfind("er_", 0) == 0) {
            handle_games_button(ev); return;
        }
        // ── 錢包分頁按鈕 ──────────────────────────────────────────────────────
        else if (cid.rfind("wallet_home_", 0) == 0 || cid.rfind("wallet_games_", 0) == 0 ||
                 cid.rfind("wallet_wolf_", 0) == 0 || cid.rfind("wallet_onw_", 0) == 0 ||
                 cid.rfind("wallet_bank_", 0) == 0) {
            dpp::snowflake owner(std::stoull(cid.substr(cid.rfind('_') + 1)));
            if (uid != owner) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的錢包！").set_flags(dpp::m_ephemeral))); return;
            }
            if (cid.rfind("wallet_games_", 0) == 0)
                ev.reply(dpp::ir_update_message, cm(make_wallet_games_msg(uid)));
            else if (cid.rfind("wallet_onw_", 0) == 0)
                ev.reply(dpp::ir_update_message, cm(make_wallet_onw_msg(uid)));
            else if (cid.rfind("wallet_wolf_", 0) == 0)
                ev.reply(dpp::ir_update_message, cm(make_wallet_wolf_msg(uid)));
            else if (cid.rfind("wallet_bank_", 0) == 0)
                ev.reply(dpp::ir_update_message, cm(make_bank_msg(uid)));
            else
                ev.reply(dpp::ir_update_message, cm(make_wallet_home_msg(uid)));
        }
        // ── 拍賣行 ────────────────────────────────────────────────────────────
        else if (cid.rfind("auction_home_", 0) == 0) {
            dpp::snowflake owner(std::stoull(cid.substr(std::string("auction_home_").size())));
            if (uid != owner) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的拍賣行！").set_flags(dpp::m_ephemeral))); return;
            }
            ev.reply(dpp::ir_update_message, cm(make_auction_home_msg(uid)));
        }
        else if (cid.rfind("auction_sell_", 0) == 0) {
            dpp::snowflake owner(std::stoull(cid.substr(std::string("auction_sell_").size())));
            if (uid != owner) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的拍賣行！").set_flags(dpp::m_ephemeral))); return;
            }
            dpp::interaction_modal_response modal("auction_sell_modal_" + std::to_string((uint64_t)uid), "掛售道具");
            modal.add_component(dpp::component().set_type(dpp::cot_text)
                .set_label("道具ID").set_id("item_id")
                .set_text_style(dpp::text_short).set_min_length(1).set_max_length(10));
            modal.add_component(dpp::component().set_type(dpp::cot_text)
                .set_label("數量").set_id("qty")
                .set_text_style(dpp::text_short).set_min_length(1).set_max_length(6).set_placeholder("1"));
            modal.add_component(dpp::component().set_type(dpp::cot_text)
                .set_label("要收的籌碼（不用籌碼就填0）").set_id("chips_price")
                .set_text_style(dpp::text_short).set_min_length(1).set_max_length(15).set_placeholder("0"));
            modal.add_component(dpp::component().set_type(dpp::cot_text)
                .set_label("要收的瘋幣（不用瘋幣就填0）").set_id("coins_price")
                .set_text_style(dpp::text_short).set_min_length(1).set_max_length(15).set_placeholder("0"));
            ev.dialog(modal);
        }
        else if (cid.rfind("auction_buy_", 0) == 0) {
            dpp::snowflake owner(std::stoull(cid.substr(std::string("auction_buy_").size())));
            if (uid != owner) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的拍賣行！").set_flags(dpp::m_ephemeral))); return;
            }
            dpp::interaction_modal_response modal("auction_buy_modal_" + std::to_string((uint64_t)uid), "求售道具（先付款）");
            modal.add_component(dpp::component().set_type(dpp::cot_text)
                .set_label("道具ID").set_id("item_id")
                .set_text_style(dpp::text_short).set_min_length(1).set_max_length(10));
            modal.add_component(dpp::component().set_type(dpp::cot_text)
                .set_label("數量").set_id("qty")
                .set_text_style(dpp::text_short).set_min_length(1).set_max_length(6).set_placeholder("1"));
            modal.add_component(dpp::component().set_type(dpp::cot_text)
                .set_label("要付的籌碼（不用籌碼就填0）").set_id("chips_price")
                .set_text_style(dpp::text_short).set_min_length(1).set_max_length(15).set_placeholder("0"));
            modal.add_component(dpp::component().set_type(dpp::cot_text)
                .set_label("要付的瘋幣（不用瘋幣就填0）").set_id("coins_price")
                .set_text_style(dpp::text_short).set_min_length(1).set_max_length(15).set_placeholder("0"));
            ev.dialog(modal);
        }
        else if (cid.rfind("auction_browse_", 0) == 0) {
            // 格式：auction_browse_<uid>_<頁>（舊格式，沿用上次的篩選）
            //   或 auction_browse_<uid>_<分類>_<種類>_<頁>（帶篩選）
            std::string rest = cid.substr(std::string("auction_browse_").size());
            std::vector<std::string> tok;
            { std::string t; for (char ch : rest) { if (ch == '_') { tok.push_back(t); t.clear(); } else t += ch; } tok.push_back(t); }
            if (tok.size() != 2 && tok.size() != 4) return;
            dpp::snowflake owner(0);
            try { owner = dpp::snowflake(std::stoull(tok[0])); } catch (...) { return; }
            int page = 0;
            try { page = std::stoi(tok.back()); } catch (...) {}
            if (uid != owner) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的拍賣行！").set_flags(dpp::m_ephemeral))); return;
            }
            if (tok.size() == 4) auction_set_filter(uid, tok[1], tok[2]);
            ev.reply(dpp::ir_update_message, cm(make_auction_browse_msg(uid, page)));
        }
        else if (cid.rfind("auction_myorders_", 0) == 0) {
            std::string rest = cid.substr(std::string("auction_myorders_").size());
            size_t sep = rest.rfind('_');
            if (sep == std::string::npos) return;
            dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
            int page = 0;
            try { page = std::stoi(rest.substr(sep + 1)); } catch (...) {}
            if (uid != owner) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的拍賣行！").set_flags(dpp::m_ephemeral))); return;
            }
            ev.reply(dpp::ir_update_message, cm(make_auction_myorders_msg(uid, page)));
        }
        else if (cid.rfind("auction_view_", 0) == 0) {
            std::string rest = cid.substr(std::string("auction_view_").size());
            size_t sep = rest.find('_');
            if (sep == std::string::npos) return;
            dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
            uint64_t lid = 0;
            try { lid = std::stoull(rest.substr(sep + 1)); } catch (...) {}
            if (uid != owner) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的拍賣行！").set_flags(dpp::m_ephemeral))); return;
            }
            ev.reply(dpp::ir_update_message, cm(make_auction_detail_msg(uid, lid)));
        }
        else if (cid.rfind("auction_cancel_", 0) == 0) {
            std::string rest = cid.substr(std::string("auction_cancel_").size());
            size_t sep = rest.find('_');
            if (sep == std::string::npos) return;
            dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
            uint64_t lid = 0;
            try { lid = std::stoull(rest.substr(sep + 1)); } catch (...) {}
            if (uid != owner) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的拍賣行！").set_flags(dpp::m_ephemeral))); return;
            }
            bool ok = false;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto it = auction_listings.find(lid);
                if (it != auction_listings.end() && it->second.uid == uid) {
                    auction_locked_refund(it->second); // 求售退款／掛售退道具
                    auction_listings.erase(it);
                    ok = true;
                }
            }
            if (!ok) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 找不到這筆訂單，或不是你的。").set_flags(dpp::m_ephemeral))); return;
            }
            auction_save_all();
            ev.reply(dpp::ir_update_message, cm(make_auction_browse_msg(uid, 0)));
        }
        else if (cid.rfind("auction_accept_", 0) == 0) {
            std::string rest = cid.substr(std::string("auction_accept_").size());
            size_t sep = rest.find('_');
            if (sep == std::string::npos) return;
            dpp::snowflake owner(std::stoull(rest.substr(0, sep)));
            uint64_t lid = 0;
            try { lid = std::stoull(rest.substr(sep + 1)); } catch (...) {}
            if (uid != owner) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的拍賣行！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string err;
            AuctionListing done; // 成交的訂單（成交後私訊通知刊登者用）
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto it = auction_listings.find(lid);
                if (it == auction_listings.end()) {
                    err = "這筆訂單已經不存在了，可能被別人搶先成交或取消了。";
                } else if (it->second.uid == uid) {
                    err = "不能自己成交自己刊登的訂單！";
                } else {
                    AuctionListing a = it->second;
                    if (a.is_buy) {
                        // 對方求售：我要把道具交出去，換取對方刊登時已經扣起來的錢
                        if (!auction_locked_has_item(uid, a.item_key, a.qty))
                            err = "你沒有足夠的「" + a.item_name + "」可以賣給對方！";
                        else if (auction_locked_item_blocked(uid, a.item_key))
                            err = "這個道具目前不可交易。";
                        else {
                            auction_locked_take_item(uid, a.item_key, a.qty);
                            auction_locked_give_item(a.uid, a.item_key, a.qty);
                            auction_locked_add_currency(uid, a.currency, a.price);
                            done = a;
                            auction_listings.erase(it);
                        }
                    } else {
                        // 對方掛售：我要付錢，換取對方刊登時已經扣起來的道具
                        int64_t have = auction_locked_get_currency(uid, a.currency);
                        if (have < a.price)
                            err = std::string("你的") + (a.currency == "coins" ? "瘋幣" : "籌碼") + "不夠！";
                        else {
                            auction_locked_add_currency(uid, a.currency, -a.price);
                            auction_locked_add_currency(a.uid, a.currency, a.price);
                            if (a.has_enh) mv_locked_put_enh_item(uid, a.enh); // 強化裝備整件交給買家（重新編號）
                            else           auction_locked_give_item(uid, a.item_key, a.qty);
                            done = a;
                            auction_listings.erase(it);
                        }
                    }
                }
            }
            if (!err.empty()) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
            }
            auction_save_all();
            ev.reply(dpp::ir_update_message, cm(make_auction_browse_msg(uid, 0)));
            {
                // 私訊通知刊登者：誰跟他成交、拿到什麼
                std::string buyer = ev.command.usr.global_name.empty() ? ev.command.usr.username : ev.command.usr.global_name;
                std::string cur = done.currency == "coins" ? "瘋幣" : "籌碼";
                std::string text = "🏛️ 你在拍賣行的" + std::string(done.is_buy ? "求售" : "掛售") + "「" + auction_item_name(done)
                                 + "」×" + std::to_string(done.qty) + " 成交了！\n"
                                 + "成交對象：**" + buyer + "**\n"
                                 + (done.is_buy ? "道具已經放進你的背包。"
                                                : std::to_string(done.price) + " " + cur + " 已經入帳。");
                g_bot->direct_message_create(cm(done.uid), cm(dpp::message(text)));
            }
        }
        // ── 紅包：搶 ──────────────────────────────────────────────────────────
        else if (cid.rfind("redpacket_", 0) == 0 && cid != "redpacket_ended") {
            uint64_t rid = std::stoull(cid.substr(10));
            bool ok; int64_t got; RedPacket snap;
            std::string err = claim_red_packet(rid, uid, ok, got, snap);
            if (!ok) {
                ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message(err).set_flags(dpp::m_ephemeral)));
            } else {
                if (!snap.msg_id) red_packet_set_msg(rid, ev.command.message_id, ev.command.channel_id);
                dpp::message upd = make_red_packet_msg(snap, false);
                ev.reply(dpp::ir_update_message, cm(upd));
                ev.follow_up(cm(dpp::message("🧧 你搶到了 **" + std::to_string(got) + "** 碼！").set_flags(dpp::m_ephemeral)));
                if (snap.remaining <= 0) end_red_packet(*g_bot, rid);
            }
        }
        // ── 抽獎：加入 ────────────────────────────────────────────────────────
        else if (cid.rfind("giveaway_join_", 0) == 0 || cid.rfind("giveaway_leave_", 0) == 0) {
            bool is_join = cid.rfind("giveaway_join_", 0) == 0;
            uint64_t gid = std::stoull(cid.substr(is_join ? 14 : 15));
            bool role_ok = true, over = false, already_in = false, no_chips = false;
            int64_t entry_cost = 0;
            Giveaway gw;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto it = giveaways.find(gid);
                if (it == giveaways.end()) {
                    dpp::embed e; e.set_title("⚠️  抽獎不存在").set_color(0x808080);
                    ev.reply(dpp::ir_channel_message_with_source,
                        cm(dpp::message().add_embed(e).set_flags(dpp::m_ephemeral))); return;
                }
                if (it->second.ended) { over = true; }
                else {
                    entry_cost = it->second.entry_cost;
                    if (it->second.role_restriction) {
                        role_ok = false;
                        for (auto& rid : ev.command.member.get_roles())
                            if (rid == it->second.role_restriction) { role_ok = true; break; }
                    }
                    if (role_ok) {
                        auto& p = it->second.participants;
                        already_in = p.count(uid) > 0;
                        if (is_join && !already_in) {
                            // Check chips
                            if (entry_cost > 0 && chip_data[uid].chips < entry_cost) {
                                no_chips = true;
                            } else {
                                if (entry_cost > 0) chip_data[uid].chips -= entry_cost;
                                p.insert(uid);
                                gw = it->second;
                            }
                        } else if (!is_join && already_in) {
                            p.erase(uid);
                            if (entry_cost > 0) chip_data[uid].chips += entry_cost;
                            gw = it->second;
                        } else {
                            gw = it->second;
                        }
                    }
                }
            }
            if (over) {
                dpp::embed e; e.set_title("⚠️  抽獎已結束").set_color(0x808080);
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message().add_embed(e).set_flags(dpp::m_ephemeral))); return;
            }
            if (!role_ok) {
                dpp::embed e; e.set_title("❌  你沒有參加此抽獎的資格").set_color(0xE74C3C);
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message().add_embed(e).set_flags(dpp::m_ephemeral))); return;
            }
            if (no_chips) {
                dpp::embed e; e.set_title("❌  籌碼不足").set_color(0xE74C3C);
                e.set_description("報名此抽獎需要 **" + std::to_string(entry_cost) + "** 碼，你的餘額不足。");
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message().add_embed(e).set_flags(dpp::m_ephemeral))); return;
            }
            if (is_join && already_in) {
                dpp::embed e; e.set_title("ℹ️  你已在報名名單中").set_color(0x3498DB);
                e.set_description("如要取消報名請按 **↩ 取消報名** 按鈕。");
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message().add_embed(e).set_flags(dpp::m_ephemeral))); return;
            }
            if (!is_join && !already_in) {
                dpp::embed e; e.set_title("ℹ️  你尚未報名此抽獎").set_color(0x3498DB);
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message().add_embed(e).set_flags(dpp::m_ephemeral))); return;
            }
            if (entry_cost > 0) save_chips();
            save_giveaways();
            dpp::message updated = make_giveaway_msg(gw);
            updated.id = gw.msg_id; updated.channel_id = gw.channel_id;
            bot.message_edit(cm(updated));
            dpp::embed fb;
            if (is_join) {
                fb.set_title("✅  報名成功！").set_color(0x2ECC71);
                std::string desc = "你已加入抽獎 **" + gw.prize + "**！";
                if (entry_cost > 0) desc += "\n已扣除報名費 **" + std::to_string(entry_cost) + "** 碼。";
                desc += "\n抽獎結束時會 @通知中獎者。";
                fb.set_description(desc);
            } else {
                fb.set_title("↩  已取消報名").set_color(0x808080);
                std::string desc = "你已從抽獎 **" + gw.prize + "** 中退出。";
                if (entry_cost > 0) desc += "\n已退還報名費 **" + std::to_string(entry_cost) + "** 碼。";
                fb.set_description(desc);
            }
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message().add_embed(fb).set_flags(dpp::m_ephemeral)));
        }
        // ── 輪盤賭 → handlers_roulette.cpp ────────────────────────────────────
        else if (cid.rfind("rl_", 0) == 0) {
            handle_roulette_button(ev); return;
        }
        // ── 猜拳 ────────────────────────────────────────────────────────────────
        else if (cid.rfind("rps_", 0) == 0) {
            handle_rps_button(ev); return;
        }
        else {
            // Unknown / unhandled button — must still reply to prevent Discord 3-second timeout
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 按鈕已失效（可能在 bot 重啟前建立）").set_flags(dpp::m_ephemeral)));
        }
      } catch (const std::exception& e) {
          fprintf(stderr, "[EXCEPTION] on_button_click cid=%s what=%s\n", cid.c_str(), e.what());
          fflush(stderr);
          ev.reply(dpp::ir_channel_message_with_source,
              cm(dpp::message("❌ 系統發生錯誤，請稍後再試（已記錄，若持續發生請回報）").set_flags(dpp::m_ephemeral)));
      } catch (...) {
          fprintf(stderr, "[EXCEPTION] on_button_click cid=%s unknown exception\n", cid.c_str());
          fflush(stderr);
          ev.reply(dpp::ir_channel_message_with_source,
              cm(dpp::message("❌ 系統發生錯誤，請稍後再試（已記錄，若持續發生請回報）").set_flags(dpp::m_ephemeral)));
      }
    });

    // ── Modal 送出（管理員操作）─────────────────────────────────────────────
    bot.on_form_submit([](const dpp::form_submit_t& ev) {
        if (is_blacklisted(ev.command.get_issuing_user().id)) return;
        if (!channel_allowed(ev.command.guild_id, ev.command.channel_id)) return;
        const std::string& cid = ev.custom_id;
        dpp::snowflake issuer = ev.command.get_issuing_user().id;

        if (cid.rfind("maple_raidguessm_", 0) == 0 || cid.rfind("maple_factionptsm_", 0) == 0) { handle_maple_modal(ev); return; }
        if (nb_handle_form(ev)) return;
        if (devmsg_handle_form(ev)) return;
        if (item_search_handle_form(ev)) return;

        // Pet rename modal
        if (cid.rfind("pet_rename_modal_", 0) == 0 || cid.rfind("pet_release_modal_", 0) == 0) {
            handle_pet_modal(ev); return;
        }

        // Bank deposit modal
        if (cid.rfind("bank_deposit_modal_", 0) == 0) {
            dpp::snowflake modal_uid(std::stoull(cid.substr(19)));
            if (issuer != modal_uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的銀行！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string input;
            for (auto& row : ev.components) {
                if (std::holds_alternative<std::string>(row.value))
                    input = std::get<std::string>(row.value);
                for (auto& sub : row.components)
                    if (std::holds_alternative<std::string>(sub.value))
                        input = std::get<std::string>(sub.value);
            }
            int64_t amount = 0;
            try { amount = std::stoll(input); } catch (...) {}
            std::string notice; bool saved = false;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto& bd = bank_data[modal_uid];
                if (amount <= 0) {
                    notice = "❌ 請輸入有效的碼數！";
                } else if (bd.loan > 0) {
                    notice = "❌ 有未還清的借款，無法存款！";
                } else if (chip_data[modal_uid].chips < amount) {
                    notice = "❌ 錢包餘額不足！";
                } else {
                    // daily_min 是「今天最低存款」，0 也是合法值（今天曾經是 0），不能拿 0 當成未初始化
                    if (bd.last_interest_day == 0) bd.last_interest_day = utc8_day_number();
                    chip_data[modal_uid].chips -= amount;
                    bd.deposited += amount;
                    // 存款增加餘額，daily_min 不變（min 不可能因增加而降低）
                    notice = "✅ 已存入 **" + std::to_string(amount) + "** 碼！";
                    saved = true;
                }
            }
            if (saved) { save_chips(); save_bank(); }
            ev.reply(dpp::ir_update_message, cm(make_bank_msg(modal_uid, notice)));
            return;
        }

        // Bank withdraw modal
        if (cid.rfind("bank_withdraw_modal_", 0) == 0) {
            dpp::snowflake modal_uid(std::stoull(cid.substr(20)));
            if (issuer != modal_uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的銀行！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string input;
            for (auto& row : ev.components) {
                if (std::holds_alternative<std::string>(row.value))
                    input = std::get<std::string>(row.value);
                for (auto& sub : row.components)
                    if (std::holds_alternative<std::string>(sub.value))
                        input = std::get<std::string>(sub.value);
            }
            std::string lo = input;
            for (auto& c2 : lo) c2 = (char)std::tolower((unsigned char)c2);
            bool all_flag = (lo == "all" || lo == "全部");
            int64_t amount = 0;
            if (!all_flag) { try { amount = std::stoll(input); } catch (...) {} }
            std::string notice; bool saved = false;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto& bd = bank_data[modal_uid];
                int64_t dep_total = bd.deposited;
                if (dep_total <= 0) {
                    notice = "❌ 沒有存款可提！";
                } else {
                    if (all_flag) amount = dep_total;
                    if (amount <= 0 || amount > dep_total) {
                        notice = "❌ 金額無效！存款餘額為 " + std::to_string(dep_total) + " 碼。";
                    } else {
                        chip_data[modal_uid].chips += amount;
                        bd.deposited -= amount;
                        // 提款降低餘額，更新 daily_min
                        bd.daily_min = std::min(bd.daily_min, bd.deposited);
                        if (bd.deposited <= 0) {
                            bd.daily_min = 0; bd.last_interest_day = 0;
                        }
                        notice = "✅ 已提款 **" + std::to_string(amount) + "** 碼！";
                        saved = true;
                    }
                }
            }
            if (saved) { save_chips(); save_bank(); }
            ev.reply(dpp::ir_update_message, cm(make_bank_msg(modal_uid, notice)));
            return;
        }

        // 拍賣行：掛售／求售 modal（欄位都一樣：道具ID / 數量 / 籌碼 / 瘋幣）
        if (cid.rfind("auction_sell_modal_", 0) == 0 || cid.rfind("auction_buy_modal_", 0) == 0) {
            bool is_buy = cid.rfind("auction_buy_modal_", 0) == 0;
            dpp::snowflake modal_uid(std::stoull(cid.substr(cid.rfind('_') + 1)));
            if (issuer != modal_uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的拍賣行！").set_flags(dpp::m_ephemeral))); return;
            }
            std::vector<std::string> fields;
            for (auto& row : ev.components) {
                if (std::holds_alternative<std::string>(row.value))
                    fields.push_back(std::get<std::string>(row.value));
                for (auto& sub : row.components)
                    if (std::holds_alternative<std::string>(sub.value))
                        fields.push_back(std::get<std::string>(sub.value));
            }
            if (fields.size() < 4) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 請填寫所有欄位！").set_flags(dpp::m_ephemeral))); return;
            }
            int item_id = 0; int64_t qty = 1, chips_amt = 0, coins_amt = 0;
            try { item_id   = std::stoi(fields[0]); } catch (...) {}
            try { qty       = std::stoll(fields[1]); } catch (...) {}
            try { chips_amt = std::stoll(fields[2]); } catch (...) {}
            try { coins_amt = std::stoll(fields[3]); } catch (...) {}

            bool is_enh = mv_is_enh_trade_id(item_id);
            if (is_enh && is_buy) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 強化過的裝備每件都不一樣，只能掛售，不能求售！").set_flags(dpp::m_ephemeral))); return;
            }
            if (is_enh) qty = 1; // 強化裝備是唯一實例
            auto [key, name] = trade_item_info(item_id, modal_uid);
            if (key.empty() && is_enh) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 找不到這件強化裝備，或它正穿在身上（要先卸下才能掛售）！").set_flags(dpp::m_ephemeral))); return;
            }
            if (key.empty()) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 找不到道具 ID `" + std::to_string(item_id) + "`！").set_flags(dpp::m_ephemeral))); return;
            }
            if (qty <= 0) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 數量要大於0！").set_flags(dpp::m_ephemeral))); return;
            }
            if ((chips_amt <= 0) == (coins_amt <= 0)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 籌碼／瘋幣要恰好填一種金額（另一個填0）！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string currency = coins_amt > 0 ? "coins" : "chips";
            int64_t price = coins_amt > 0 ? coins_amt : chips_amt;

            std::string err;
            uint64_t new_id = 0;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                if (auction_locked_item_blocked(modal_uid, key)) {
                    err = "這個道具目前不可交易，沒辦法上架拍賣行。";
                } else if (is_buy) {
                    if (auction_locked_get_currency(modal_uid, currency) < price)
                        err = std::string("你的") + (currency == "coins" ? "瘋幣" : "籌碼") + "不夠付這個金額！";
                    else {
                        auction_locked_add_currency(modal_uid, currency, -price); // 先扣款，等人賣給你
                        new_id = auction_counter++;
                        auction_listings[new_id] = AuctionListing{
                            new_id, modal_uid, true, item_id, key, name, qty, currency, price,
                            time(nullptr), time(nullptr) + AUCTION_EXPIRE_SECS
                        };
                    }
                } else if (is_enh) {
                    // 強化裝備：整件實例（卷軸加成、潛能）從身上拿出來託管在訂單裡
                    MapleEnhItem e;
                    if (!mv_locked_take_enh_item(modal_uid, mv_enh_id_from_trade_id(item_id), e))
                        err = "找不到這件強化裝備，或它正穿在身上（要先卸下才能掛售）！";
                    else {
                        new_id = auction_counter++;
                        AuctionListing a{
                            new_id, modal_uid, false, mv_enh_base_item_id(e), e.base_key, mv_enh_display_name(e), 1,
                            currency, price, time(nullptr), time(nullptr) + AUCTION_EXPIRE_SECS
                        };
                        a.has_enh = true; a.enh = e;
                        auction_listings[new_id] = a;
                    }
                } else {
                    if (!auction_locked_has_item(modal_uid, key, qty))
                        err = "你沒有這麼多「" + name + "」可以賣！";
                    else {
                        auction_locked_take_item(modal_uid, key, qty); // 先扣道具，暫時不能用
                        new_id = auction_counter++;
                        auction_listings[new_id] = AuctionListing{
                            new_id, modal_uid, false, item_id, key, name, qty, currency, price,
                            time(nullptr), time(nullptr) + AUCTION_EXPIRE_SECS
                        };
                    }
                }
            }
            if (!err.empty()) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ " + err).set_flags(dpp::m_ephemeral))); return;
            }
            auction_save_all();
            ev.reply(dpp::ir_update_message, cm(make_auction_detail_msg(modal_uid, new_id,
                is_buy ? "✅ 已刊登求售，金額已經先扣起來了！" : "✅ 已刊登掛售，道具已經先扣起來了！")));
            return;
        }

        // Bank borrow modal
        if (cid.rfind("bank_borrow_modal_", 0) == 0) {
            dpp::snowflake modal_uid(std::stoull(cid.substr(18)));
            if (issuer != modal_uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的銀行！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string input;
            for (auto& row : ev.components) {
                if (std::holds_alternative<std::string>(row.value))
                    input = std::get<std::string>(row.value);
                for (auto& sub : row.components)
                    if (std::holds_alternative<std::string>(sub.value))
                        input = std::get<std::string>(sub.value);
            }
            int64_t amount = 0;
            try { amount = std::stoll(input); } catch (...) {}
            int64_t mloan = effective_max_loan(modal_uid);
            double  mrate = effective_loan_rate(modal_uid);
            std::string notice; bool saved = false;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto& bd = bank_data[modal_uid];
                if (bd.loan > 0) {
                    notice = "❌ 已有未還清的借款！請先還款。";
                } else if (bd.deposited > 0) {
                    notice = "❌ 有存款時不可借款！請先提款。";
                } else {
                    if (amount <= 0 || amount > mloan) {
                        notice = "❌ 借款金額需在 1 ~ " + std::to_string(mloan) + " 碼之間！";
                    } else {
                    chip_data[modal_uid].chips += amount;
                    bd.loan      = (int64_t)(amount * (1.0 + mrate) + 0.5);
                    bd.loan_time = time(nullptr);
                    int rate_pct = (int)(mrate * 100);
                    notice = "✅ 已借入 **" + std::to_string(amount) + "** 碼！（立即計息，需還款 **" + std::to_string(bd.loan) + "** 碼起）每日再加 " + std::to_string(rate_pct) + "% 利息。";
                    saved = true;
                    } // inner else
                } // outer else
            }
            if (saved) { save_chips(); save_bank(); }
            ev.reply(dpp::ir_update_message, cm(make_bank_msg(modal_uid, notice)));
            return;
        }

        // Bank repay modal
        if (cid.rfind("bank_repay_modal_", 0) == 0) {
            dpp::snowflake modal_uid(std::stoull(cid.substr(17)));
            if (issuer != modal_uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的銀行！").set_flags(dpp::m_ephemeral))); return;
            }
            std::string input;
            for (auto& row : ev.components) {
                if (std::holds_alternative<std::string>(row.value))
                    input = std::get<std::string>(row.value);
                for (auto& sub : row.components)
                    if (std::holds_alternative<std::string>(sub.value))
                        input = std::get<std::string>(sub.value);
            }
            std::string notice; bool saved = false;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto& bd = bank_data[modal_uid];
                auto& cd = chip_data[modal_uid];
                int64_t total_owed = calc_loan_with_interest(bd.loan, bd.loan_time);
                if (total_owed <= 0) {
                    notice = "❌ 你目前沒有借款！";
                } else {
                    int64_t amount = 0;
                    std::string inp_lower = input;
                    for (auto& c : inp_lower) c = (char)std::tolower((unsigned char)c);
                    if (inp_lower == "all") {
                        amount = std::min(cd.chips, total_owed);
                    } else {
                        try { amount = std::stoll(input); } catch (...) {}
                    }
                    if (amount <= 0) {
                        notice = "❌ 請輸入有效金額！";
                    } else if (amount > cd.chips) {
                        notice = "❌ 錢包餘額不足！（目前 " + std::to_string(cd.chips) + " 碼）";
                    } else if (amount > total_owed) {
                        notice = "❌ 還款金額超過欠款！（欠款 " + std::to_string(total_owed) + " 碼）";
                    } else {
                        int64_t days_elapsed = (time(nullptr) - bd.loan_time) / 86400;
                        cd.chips -= amount;
                        total_owed -= amount;
                        if (total_owed <= 0) {
                            bd.loan = 0; bd.loan_time = 0;
                            notice = "✅ 已全額還款 **" + std::to_string(amount) + "** 碼！借款已清零。";
                        } else {
                            bd.loan = total_owed;
                            bd.loan_time += days_elapsed * 86400;
                            notice = "✅ 已還款 **" + std::to_string(amount) + "** 碼，尚餘欠款 **" + std::to_string(total_owed) + "** 碼。";
                        }
                        saved = true;
                    }
                }
            }
            if (saved) { save_chips(); save_bank(); }
            ev.reply(dpp::ir_update_message, cm(make_bank_msg(modal_uid, notice)));
            return;
        }

        // 猜數字／多人輪盤加入下注 modal → handlers_games.cpp
        if (cid.rfind("guess_modal_", 0) == 0 || cid.rfind("er_mjoin_modal_", 0) == 0) {
            handle_games_modal(ev); return;
        }

        // Undercover modals → handlers_uc.cpp
        if (cid.rfind("uc_answer_modal_", 0) == 0 || cid.rfind("uc_guess_modal_", 0) == 0) {
            handle_uc_modal(ev); return;
        }

        // ── 輪盤賭 Modal → handlers_roulette.cpp ──────────────────────────────
        if (cid.rfind("rl_stake_m_", 0) == 0 || cid.rfind("rl_bet_m_", 0) == 0) {
            handle_roulette_modal(ev); return;
        }

        // Adventure funds modal
        if (cid.rfind("adv_funds_modal_", 0) == 0) {
            handle_adv_modal(ev); return;
        }

        // Stock buy/sell/mood modal
        if (cid.rfind("stock_", 0) == 0) {
            handle_stock_modal(ev); return;
        }

        if (cid != "admin_chips_modal" && cid != "admin_item_modal" && cid != "admin_maplecoin_modal" && cid != "admin_mapleexp_modal" && cid != "admin_kill_lookup_modal") return;
        if (cfg.notify_user_id.empty() || std::to_string(issuer) != cfg.notify_user_id) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
        }
        // Extract all string fields in order
        auto trim = [](std::string s) {
            while (!s.empty() && (s.front()==' '||s.front()=='\t')) s.erase(s.begin());
            while (!s.empty() && (s.back()==' '||s.back()=='\r'||s.back()=='\n')) s.pop_back();
            return s;
        };
        std::vector<std::string> fields;
        for (auto& row : ev.components) {
            if (std::holds_alternative<std::string>(row.value))
                fields.push_back(trim(std::get<std::string>(row.value)));
            for (auto& sub : row.components)
                if (std::holds_alternative<std::string>(sub.value))
                    fields.push_back(trim(std::get<std::string>(sub.value)));
        }
        // Parse target user ID (first field)
        if (fields.empty()) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 請填寫所有欄位！").set_flags(dpp::m_ephemeral))); return;
        }
        dpp::snowflake target_uid = 0;
        try { target_uid = dpp::snowflake(std::stoull(fields[0])); } catch (...) {}
        if (target_uid == 0) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ User ID 格式錯誤！").set_flags(dpp::m_ephemeral))); return;
        }

        if (cid == "admin_chips_modal") {
            // fields: [target_uid, amount]
            if (fields.size() < 2) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 請填寫碼數！").set_flags(dpp::m_ephemeral))); return;
            }
            int64_t amount = 0;
            try { amount = std::stoll(fields[1]); } catch (...) {}
            if (amount == 0) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 請輸入有效數字！").set_flags(dpp::m_ephemeral))); return;
            }
            add_chips(target_uid, amount);
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message(
                    "✅ 已為 <@" + std::to_string((uint64_t)target_uid) + "> " +
                    (amount > 0 ? "新增" : "扣除") + " **" + std::to_string(std::abs(amount)) +
                    "** 碼！\n目前餘額：**" + std::to_string(get_chips(target_uid)) + "** 碼。"
                ).set_flags(dpp::m_ephemeral)));

        } else if (cid == "admin_item_modal") {
            // fields: [target_uid, item_key_or_id, qty]（qty 負數＝沒收）
            if (fields.size() < 3) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 請填寫道具代碼和數量！").set_flags(dpp::m_ephemeral))); return;
            }
            // Accept item_id (numeric) or key (string)：先查虛擬商店道具，找不到再查轉蛋裝備，最後查楓之谷卷軸／裝備
            const std::string& raw = fields[1];
            bool is_num = !raw.empty() && std::all_of(raw.begin(), raw.end(), ::isdigit);
            std::string key, item_name;
            bool is_mv = false;
            if (const VirtualShopItem* vi = is_num ? find_virtual_item_by_id(std::stoi(raw)) : find_virtual_item(raw)) {
                key = vi->key; item_name = vi->name;
            } else if (const GachaItem* gi = is_num ? find_gacha_item_by_id(std::stoi(raw)) : find_gacha_item(raw)) {
                key = gi->key; item_name = gi->name;
            } else if (mv_resolve_item(raw, key, item_name)) {
                is_mv = true;
            }
            if (key.empty()) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 找不到道具：`" + raw + "`\n可輸入道具／裝備 ID 數字（如 80002、94009、96515）或 key（如 weekly_hunt_scroll、EQ_K_BEAR、earring_snail）").set_flags(dpp::m_ephemeral))); return;
            }
            int qty = 1;
            try { qty = std::stoi(fields[2]); } catch (...) {}
            if (qty == 0 || qty < -999 || qty > 999) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 數量必須在 -999~999 之間（不可為 0，負數＝沒收）！").set_flags(dpp::m_ephemeral))); return;
            }
            int64_t actual = 0;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                if (is_mv) {
                    actual = mv_locked_give_item(target_uid, key, qty);
                } else {
                    auto& cur = inventory_data[target_uid][key];
                    int64_t before = cur;
                    cur += qty;
                    if (cur < 0) cur = 0; // 沒收上限就是玩家現有的數量，不會扣成負的
                    actual = cur - before;
                }
            }
            if (is_mv) mv_save_data(); else save_inventory();
            std::string verb = actual >= 0 ? "給予" : "沒收";
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("✅ 已" + verb + " <@" + std::to_string((uint64_t)target_uid) +
                    "> **" + item_name + "** × " + std::to_string(std::abs(actual)) + "！").set_flags(dpp::m_ephemeral)));

        } else if (cid == "admin_maplecoin_modal") {
            // fields: [target_uid, amount]（負數＝扣除，扣到0為止）
            if (fields.size() < 2) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 請填寫瘋幣數量！").set_flags(dpp::m_ephemeral))); return;
            }
            int64_t amount = 0;
            try { amount = std::stoll(fields[1]); } catch (...) {}
            if (amount == 0) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 請輸入有效數字！").set_flags(dpp::m_ephemeral))); return;
            }
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                mv_locked_add_coins(target_uid, amount);
            }
            mv_save_data();
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message(
                    "✅ 已為 <@" + std::to_string((uint64_t)target_uid) + "> " +
                    (amount > 0 ? "新增" : "扣除") + " **" + std::to_string(std::abs(amount)) +
                    "** 瘋幣！\n目前餘額：**" + std::to_string(mv_get_coins(target_uid)) + "** 瘋幣。"
                ).set_flags(dpp::m_ephemeral)));

        } else if (cid == "admin_mapleexp_modal") {
            // fields: [target_uid, exp_amount]（正數＝補發；負數＝扣除，最低扣到這一級的 0，不會降級）
            if (fields.size() < 2) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 請填寫經驗值數量！").set_flags(dpp::m_ephemeral))); return;
            }
            int64_t amount = 0;
            try { amount = std::stoll(fields[1]); } catch (...) {}
            if (amount == 0) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 請輸入有效數字！（負數＝扣除）").set_flags(dpp::m_ephemeral))); return;
            }
            std::string result = maple_admin_give_exp(target_uid, amount);
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("✅ 已為 <@" + std::to_string((uint64_t)target_uid) + "> " +
                    (amount > 0 ? "補發養成經驗 **" + std::to_string(amount) + "**！目前 " : "扣除養成經驗：") +
                    result).set_flags(dpp::m_ephemeral)));

        } else if (cid == "admin_kill_lookup_modal") {
            ev.reply(dpp::ir_channel_message_with_source, cm(make_admin_kill_report_msg(target_uid)));
        }
    });

    // ── 選單 ──────────────────────────────────────────────────────────────────
    bot.on_select_click([](const dpp::select_click_t& ev) {
        if (is_blacklisted(ev.command.get_issuing_user().id)) return;
        if (!channel_allowed(ev.command.guild_id, ev.command.channel_id)) return;
        const std::string& cid  = ev.custom_id;
        const dpp::user&   user = ev.command.get_issuing_user();
        dpp::snowflake     uid  = user.id;

        if (cid == "losers_game_sel") {
            if (!page_is_mine(ev.command.message_id, uid)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的頁面！").set_flags(dpp::m_ephemeral))); return;
            }
            // value format: losers_{page}_{dir}_{game}
            std::string val = ev.values[0];
            std::string rest = val.substr(7);
            size_t p1 = rest.find('_');
            int page = p1 != std::string::npos ? std::stoi(rest.substr(0, p1)) : 0;
            size_t p2 = (p1 != std::string::npos) ? rest.find('_', p1+1) : std::string::npos;
            char dch = (p1 != std::string::npos && p1+1 < rest.size()) ? rest[p1+1] : 'a';
            bool asc = (dch == 'a' || dch == 'A');
            bool scoped = (dch == 'A' || dch == 'D');
            std::string game = (p2 != std::string::npos) ? rest.substr(p2+1) : "";
            ev.reply(dpp::ir_update_message, cm(handle_losers_board(page, game, asc,
                scoped ? ev.command.guild_id : dpp::snowflake(0), ev.command.guild_id)));
        }
        else if (cid == "petdex_chain_sel") {
            ev.reply(dpp::ir_update_message, cm(make_petdex_msg(ev.values[0])));
        }
        // ── 誰是臥底 select → handlers_uc.cpp ───────────────────────────────
        else if (cid.rfind("uc_pool_", 0) == 0) {
            handle_uc_select(ev, uid); return;
        }
        else if (cid.rfind("itemdex_cat_", 0) == 0) {
            if (ev.values.empty()) return;
            dpp::snowflake bu(std::stoull(cid.substr(12)));
            if (uid != bu) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的圖鑑！").set_flags(dpp::m_ephemeral)));
                return;
            }
            ev.reply(dpp::ir_update_message, cm(make_itemdex_cat_msg(uid, ev.values[0])));
        }
        else if (cid.rfind("auction_cat_", 0) == 0) {
            if (ev.values.empty()) return;
            dpp::snowflake bu(0);
            try { bu = dpp::snowflake(std::stoull(cid.substr(std::string("auction_cat_").size()))); } catch (...) { return; }
            if (uid != bu) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的拍賣行！").set_flags(dpp::m_ephemeral))); return;
            }
            AuctionBrowseFilter cur = auction_get_filter(uid);
            auction_set_filter(uid, ev.values[0], cur.kind);
            ev.reply(dpp::ir_update_message, cm(make_auction_browse_msg(uid, 0)));
        }
        else if (cid.rfind("equipdex_set_", 0) == 0) {
            if (ev.values.empty()) return;
            dpp::snowflake bu(std::stoull(cid.substr(13)));
            if (uid != bu) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的圖鑑！").set_flags(dpp::m_ephemeral)));
                return;
            }
            ev.reply(dpp::ir_update_message, cm(make_equipdex_set_msg(uid, ev.values[0])));
        }
        // ── 一般收藏地區下拉選單 → adventure.h ─────────────────────────────────
        else if (cid.rfind("adv_col_sel_", 0) == 0) {
            if (ev.values.empty()) return;
            dpp::snowflake bu(std::stoull(cid.substr(12)));
            if (uid != bu) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 這不是你的視窗！").set_flags(dpp::m_ephemeral)));
                return;
            }
            int page = std::stoi(ev.values[0]);
            std::string dn = ev.command.member.get_nickname().empty() ? user.username : ev.command.member.get_nickname();
            ev.reply(dpp::ir_update_message, cm(make_normal_col_msg(uid, dn, user.get_avatar_url(), page)));
        }
        // ── 輪盤賭 select → handlers_roulette.cpp ─────────────────────────────
        else if (cid.rfind("rl_ch_sel_", 0) == 0) {
            handle_roulette_select(ev); return;
        }
        // ── 楓之谷裝備商店／排行榜職業篩選／技能轉職階段 select → handlers_maple.cpp ─────────
        else if (cid.rfind("maple_eqshopsel_", 0) == 0 || cid.rfind("maple_ranksel_", 0) == 0 ||
                 cid.rfind("maple_skillsel_", 0) == 0) {
            handle_maple_select(ev, uid); return;
        }
        // ── 楓之谷冒險等級區間 select → handlers_maple.cpp ─────────────────────
        else if (cid.rfind("maple_advbracket_", 0) == 0) {
            handle_maple_select(ev, uid); return;
        }
    });

    // ── Autocomplete ──────────────────────────────────────────────────────────
    bot.on_autocomplete([](const dpp::autocomplete_t& ev) {
        std::string cmd = ev.name;
        if (cmd != "交易" && cmd != "trade") return;
        dpp::snowflake uid = ev.command.get_issuing_user().id;
        for (auto& opt : ev.options) {
            if (opt.name != "我的道具" || !opt.focused) continue;
            std::string filter;
            if (opt.value.index() != 0) try { filter = std::get<std::string>(opt.value); } catch (...) {}
            std::map<std::string,int> inv;
            std::map<std::string,StockHolding> holdings;
            { std::lock_guard<std::mutex> lk(data_mutex);
              auto it = inventory_data.find(uid);
              if (it != inventory_data.end()) inv = it->second;
              auto sit = player_stocks.find(uid);
              if (sit != player_stocks.end()) holdings = sit->second;
            }
            std::vector<dpp::command_option_choice> choices;
            for (auto& [key, cnt] : inv) {
                if (cnt <= 0 || key.empty() || key[0] == '_') continue;
                std::string name; int item_id = 0;
                if (auto* vi = find_virtual_item(key))  { name = vi->name; item_id = vi->item_id; }
                else if (auto* gi = find_gacha_item(key)) { name = gi->name; item_id = gi->item_id; }
                else continue;
                if (item_id == 0) continue;
                std::string label = name + " ×" + std::to_string(cnt) + "（ID: " + std::to_string(item_id) + "）";
                if (!filter.empty()) {
                    // match by name or ID
                    if (label.find(filter) == std::string::npos &&
                        std::to_string(item_id).find(filter) == std::string::npos) continue;
                }
                choices.push_back(dpp::command_option_choice(label, std::to_string(item_id)));
                if (choices.size() >= 25) break;
            }
            for (auto& [key, h] : holdings) {
                if (h.shares <= 0 || choices.size() >= 25) continue;
                auto* sd = find_stock_def(key);
                if (!sd || sd->item_id == 0) continue;
                std::string label = sd->name + " ×" + std::to_string(h.shares) + " 股（ID: " + std::to_string(sd->item_id) + "）";
                if (!filter.empty()) {
                    if (label.find(filter) == std::string::npos &&
                        std::to_string(sd->item_id).find(filter) == std::string::npos) continue;
                }
                choices.push_back(dpp::command_option_choice(label, std::to_string(sd->item_id)));
            }
            // 楓之谷世界：卷軸／未強化裝備（強化過的實例穿在身上、不會出現在這份背包清單）
            for (auto& mi : mv_list_owned_items(uid)) {
                if (mi.item_id == 0 || choices.size() >= 25) continue;
                std::string label = mi.name + " ×" + std::to_string(mi.qty) + "（ID: " + std::to_string(mi.item_id) + "）";
                if (!filter.empty()) {
                    if (label.find(filter) == std::string::npos &&
                        std::to_string(mi.item_id).find(filter) == std::string::npos) continue;
                }
                choices.push_back(dpp::command_option_choice(label, std::to_string(mi.item_id)));
            }
            dpp::interaction_response res(dpp::ir_autocomplete_reply);
            for (auto& c : choices) res.add_autocomplete_choice(c);
            ev.from()->creator->interaction_response_create(cm(ev.command.id), cm(ev.command.token), cm(res));
            return;
        }
    });

    // ── 斜線指令 ──────────────────────────────────────────────────────────────
    bot.on_slashcommand([&bot](const dpp::slashcommand_t& ev) {
        if (is_blacklisted(ev.command.get_issuing_user().id)) return;
        if (!channel_allowed(ev.command.guild_id, ev.command.channel_id)) return;
        const std::string  cmd_name = ev.command.get_command_name();
        const dpp::user&   user     = ev.command.get_issuing_user();
        dpp::snowflake     uid      = user.id;
        dpp::snowflake     ch       = ev.command.channel_id;

      try {
        if (cmd_name == "ping") {
            ev.reply(cm("Pong! 🏓"));
        }
        else if (cmd_name == "公告" || cmd_name == "announcement") {
            std::string text;
            auto tp = ev.get_parameter("內容");
            if (std::holds_alternative<std::string>(tp)) text = std::get<std::string>(tp);
            if (text.empty()) {
                ev.reply(dpp::ir_channel_message_with_source, cm(make_announcement_view_msg()));
            } else if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限設定公告！").set_flags(dpp::m_ephemeral)));
            } else {
                std::string dn = ev.command.member.get_nickname().empty() ? user.username : ev.command.member.get_nickname();
                ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message(set_announcement(text, dn))));
            }
        }
        else if (cmd_name == "小黑屋") {
            if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral))); return;
            }
            ev.reply(dpp::ir_channel_message_with_source, cm(make_claim_jail_msg()));
        }
        else if (cmd_name == "簽到" || cmd_name == "signin") {
            if (!si_perm(ev.command)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 只有副會長、會長或管理員才能開始簽到！").set_flags(dpp::m_ephemeral)));
                return;
            }
            // 解析截止時間 option
            std::string time_arg;
            auto tp = ev.get_parameter("截止時間"); if (std::holds_alternative<std::string>(tp)) time_arg = std::get<std::string>(tp);
            auto tp2 = ev.get_parameter("deadline");  if (std::holds_alternative<std::string>(tp2)) time_arg = std::get<std::string>(tp2);
            time_t deadline = parse_si_deadline(time_arg);
            bool was_active; { std::lock_guard<std::mutex> lk(data_mutex); was_active = g_signin.active; }
            ev.reply(dpp::ir_channel_message_with_source, cm(make_si_start_confirm_msg(deadline, was_active)));
        }
        else if (cmd_name == "簽到名單" || cmd_name == "signinlist") {
            if (!si_perm(ev.command)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 只有副會長、會長或管理員才能查看簽到名單！").set_flags(dpp::m_ephemeral)));
                return;
            }
            dpp::message msg;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                if (!g_signin.active && g_signin.signed_in.empty() && g_signin.not_signed.empty()) {
                    ev.reply(dpp::ir_channel_message_with_source,
                        cm(dpp::message("❌ 目前沒有進行中的簽到！").set_flags(dpp::m_ephemeral)));
                    return;
                }
                msg = make_si_overview_msg();
            }
            ev.reply(dpp::ir_channel_message_with_source, cm(msg));
        }
        else if (cmd_name == "結束簽到" || cmd_name == "endsignin") {
            if (!si_perm(ev.command)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 只有副會長、會長或管理員才能結束簽到！").set_flags(dpp::m_ephemeral)));
                return;
            }
            dpp::snowflake m_id = 0, m_ch = 0;
            dpp::message closed;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                if (!g_signin.active && g_signin.signed_in.empty() && g_signin.not_signed.empty()) {
                    ev.reply(dpp::ir_channel_message_with_source,
                        cm(dpp::message("❌ 目前沒有進行中的簽到！").set_flags(dpp::m_ephemeral)));
                    return;
                }
                if (g_signin.timer_id != 0) { bot.stop_timer(g_signin.timer_id); g_signin.timer_id = 0; }
                g_signin.active = false;
                m_id = g_signin.message_id;
                m_ch = g_signin.channel_id;
                closed = make_si_closed_msg();
            }
            save_signin();
            if (m_id != 0) { closed.id = m_id; closed.channel_id = m_ch; bot.message_edit(cm(closed)); }
            ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("✅ 簽到已強制結束。")));
        }
        else if (cmd_name == "簽到重整" || cmd_name == "resyncsignin") {
            if (!si_perm(ev.command)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 只有副會長、會長或管理員才能重整簽到名單！").set_flags(dpp::m_ephemeral)));
                return;
            }
            ev.thinking(true);
            dpp::snowflake gid = ev.command.guild_id;
            bot.guild_get_members(gid, 1000, 0, [&bot, ev, gid](const dpp::confirmation_callback_t& cc) {
                if (cc.is_error()) {
                    ev.edit_original_response(cm(dpp::message("❌ 無法取得伺服器成員列表！")));
                    return;
                }
                auto& gmap = std::get<dpp::guild_member_map>(cc.value);
                int added = 0;
                {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    for (auto& [muid, gm] : gmap) {
                        if (g_signin.signed_in.count(muid)) continue;
                        if (g_signin.not_signed.count(muid)) continue;
                        const dpp::user* user = dpp::find_user(muid);
                        if (user && user->is_bot()) continue;
                        std::string name;
                        if (!gm.get_nickname().empty()) name = gm.get_nickname();
                        else if (user) name = user->global_name.empty() ? user->username : user->global_name;
                        else name = "<@" + std::to_string((uint64_t)muid) + ">";
                        g_signin.not_signed[muid] = name;
                        added++;
                    }
                }
                save_signin();
                grant_unsigned_role_to_all(bot, gid, [ev, added](int granted) {
                    std::string note = granted < 0
                        ? "\n⚠️ 「未簽到人員」身分組建立/發放失敗，請確認機器人有「管理身分組」權限。"
                        : "，並補發「未簽到人員」身分組給 " + std::to_string(granted) + " 人。";
                    ev.edit_original_response(cm(dpp::message(
                        "✅ 已用目前伺服器成員名單重新比對，補回 **" + std::to_string(added) + "** 位未簽到成員" + note)));
                });
            });
        }
        else if (cmd_name == "擊殺紀錄") {
            if (cfg.notify_user_id.empty() || std::to_string(uid) != cfg.notify_user_id) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒有權限！").set_flags(dpp::m_ephemeral)));
                return;
            }
            std::string kw;
            auto kp = ev.get_parameter("首領"); if (std::holds_alternative<std::string>(kp)) kw = std::get<std::string>(kp);
            ev.reply(dpp::ir_channel_message_with_source,
                cm(maple_wb_kill_log_msg(kw, 0).set_flags(dpp::m_ephemeral | dpp::m_using_components_v2)));
        }
        else if (cmd_name == "掉落活動" || cmd_name == "dropevent") {
            if (!si_perm(ev.command)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 只有副會長、會長或管理員才能設定掉落活動！").set_flags(dpp::m_ephemeral)));
                return;
            }
            int64_t mult = -1;
            auto mp = ev.get_parameter("倍率"); if (std::holds_alternative<int64_t>(mp)) mult = std::get<int64_t>(mp);
            std::string date_arg;
            auto dp = ev.get_parameter("日期"); if (std::holds_alternative<std::string>(dp)) date_arg = std::get<std::string>(dp);
            if (mult < 0) {
                ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message(drop_event_status_text())));
                return;
            }
            std::string res = drop_event_apply((int)mult, date_arg);
            dpp::message m(res);
            if (res.rfind("❌", 0) == 0) m.set_flags(dpp::m_ephemeral);
            ev.reply(dpp::ir_channel_message_with_source, cm(m));
        }
        else if (cmd_name == "經驗活動" || cmd_name == "expevent") {
            if (!si_perm(ev.command)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 只有副會長、會長或管理員才能設定經驗活動！").set_flags(dpp::m_ephemeral)));
                return;
            }
            double mult = 0;
            auto mp = ev.get_parameter("倍率"); if (std::holds_alternative<double>(mp)) mult = std::get<double>(mp);
            auto mp2 = ev.get_parameter("multiplier"); if (std::holds_alternative<double>(mp2)) mult = std::get<double>(mp2);
            if (mult == 0) {
                auto mi = ev.get_parameter("倍率"); if (std::holds_alternative<int64_t>(mi)) mult = (double)std::get<int64_t>(mi);
                auto mi2 = ev.get_parameter("multiplier"); if (std::holds_alternative<int64_t>(mi2)) mult = (double)std::get<int64_t>(mi2);
            }
            std::vector<std::pair<int, double>> tiers;
            { std::string tier_str;
              auto ts = ev.get_parameter("等級倍率"); if (std::holds_alternative<std::string>(ts)) tier_str = std::get<std::string>(ts);
              auto ts2 = ev.get_parameter("level_tiers"); if (std::holds_alternative<std::string>(ts2)) tier_str = std::get<std::string>(ts2);
              if (!tier_str.empty()) {
                  std::string terr; double tm = 0;
                  if (!exp_tiers_parse(tier_str, tiers, tm, terr)) {
                      ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 等級倍率格式錯誤：" + terr + "\n例：70:4,120:3,130:2.5,2").set_flags(dpp::m_ephemeral)));
                      return;
                  }
                  mult = tm;
              } }
            std::string time_arg;
            auto tp = ev.get_parameter("持續時間"); if (std::holds_alternative<std::string>(tp)) time_arg = std::get<std::string>(tp);
            auto tp2 = ev.get_parameter("duration");  if (std::holds_alternative<std::string>(tp2)) time_arg = std::get<std::string>(tp2);

            bool active = maple_exp_event.until > time(nullptr);
            if (mult == 0 && time_arg.empty() && tiers.empty()) {
                ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message(active
                    ? ("📅 經驗活動進行中：冒險經驗值 " + exp_tiers_desc(maple_exp_event.tiers, maple_exp_event.mult)
                       + "，到 <t:" + std::to_string((int64_t)maple_exp_event.until) + ":f>（<t:"
                       + std::to_string((int64_t)maple_exp_event.until) + ":R>）")
                    : "目前沒有進行中的經驗活動。填「倍率」與「持續時間」開始一場（例：倍率2、持續時間3h）；倍率填0可提前結束。")));
                return;
            }
            if (mult <= 0) {
                { std::lock_guard<std::mutex> lk(data_mutex);
                  maple_exp_event_archive_current();
                  if (maple_exp_event.until > time(nullptr)) maple_exp_event.until = time(nullptr); }
                maple_save_exp_event();
                ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("✅ 經驗活動已結束。")));
                return;
            }
            time_t until = parse_si_deadline(time_arg);
            if (until <= time(nullptr)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 「持續時間」格式錯誤或已經過去，格式：HH:MM／Xm／Xh／M/D HH:MM")
                        .set_flags(dpp::m_ephemeral)));
                return;
            }
            ev.reply(dpp::ir_channel_message_with_source, cm(make_expevent_start_confirm_msg(mult, until, active, tiers)));
        }
        else if (cmd_name == "幫助" || cmd_name == "help") {
            ev.reply(dpp::ir_channel_message_with_source, cm(make_help_msg(0)));
        }
        else if (cmd_name == "領取" || cmd_name == "claim") {
            dpp::message blocked_msg;
            if (claim_blocked_warn(uid, ch, blocked_msg, ev.command.guild_id)) {
                ev.reply(dpp::ir_channel_message_with_source, cm(blocked_msg)); return;
            }
            bool claimed = false, challenged = false; uint64_t claim_token = 0;
            dpp::message m = handle_claim(uid, &claimed, &challenged, &claim_token);
            if (claimed) {
                int64_t repaid = bank_auto_repay(uid, CLAIM_AMOUNT / 2);
                if (repaid > 0) {
                    save_chips(); save_bank();
                    if (!m.embeds.empty())
                        m.embeds[0].add_field("💳 自動還款", std::to_string(repaid) + " 碼已從本次領取扣除", false);
                }
            }
            // Daily hunt scroll grant — same logic as !領取
            {
                bool gave_scrolls = false;
                {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    auto& cd = chip_data[uid];
                    time_t now2 = time(nullptr);
                    struct tm now_tm{}, last_tm{};
                    localtime_s(&now_tm, &now2);
                    localtime_s(&last_tm, &cd.last_hunt_daily);
                    bool new_day = (now_tm.tm_year != last_tm.tm_year || now_tm.tm_yday != last_tm.tm_yday);
                    if (new_day) {
                        int cur_scrolls = inventory_data[uid].count("hunt_scroll")
                                          ? inventory_data[uid]["hunt_scroll"] : 0;
                        int to_give = std::max(0, 2 - cur_scrolls);
                        if (to_give > 0) {
                            inventory_data[uid]["hunt_scroll"] += to_give;
                            gave_scrolls = true;
                        }
                        cd.last_hunt_daily = now2;
                    }
                }
                if (gave_scrolls) {
                    save_chips(); save_inventory();
                    if (!m.embeds.empty())
                        m.embeds[0].add_field("📜 每日狩獵卷", "已補滿至 **2 張**（上限）", false);
                }
            }
            ev.reply(dpp::ir_channel_message_with_source, cm(m.set_flags(dpp::m_ephemeral)));
            if (challenged) schedule_claim_verify_timeout_interaction(uid, ev.command.token, claim_token);
        }
        else if (cmd_name == "每週領取" || cmd_name == "weekly") {
            bool claimed = false;
            dpp::message m = handle_weekly_claim(uid, &claimed);
            if (claimed) {
                int64_t repaid = bank_auto_repay(uid, WEEKLY_AMOUNT / 2);
                if (repaid > 0) {
                    save_chips(); save_bank();
                    if (!m.embeds.empty())
                        m.embeds[0].add_field("💳 自動還款", std::to_string(repaid) + " 碼已從本次領取扣除", false);
                }
            }
            ev.reply(dpp::ir_channel_message_with_source, cm(m.set_flags(dpp::m_ephemeral)));
        }
        else if (cmd_name == "銀行" || cmd_name == "bank") {
            ev.reply(dpp::ir_channel_message_with_source, cm(make_bank_msg(uid)));
            ev.get_original_response([uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (cmd_name == "錢包" || cmd_name == "wallet") {
            ev.reply(dpp::ir_channel_message_with_source, cm(make_wallet_home_msg(uid)));
        }
        else if (cmd_name == "股票房" || cmd_name == "stockroom") {
            ev.reply(dpp::ir_channel_message_with_source, cm(make_stockroom_page(0)));
            ev.get_original_response([uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (cmd_name == "富豪榜" || cmd_name == "leaderboard") {
            ev.reply(dpp::ir_channel_message_with_source, cm(handle_leaderboard(0, 0, ev.command.guild_id)));
            ev.get_original_response([uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (cmd_name == "商店" || cmd_name == "shop") {
            ev.reply(dpp::ir_channel_message_with_source, cm(make_shop_main_msg(std::to_string((uint64_t)uid))));
            ev.get_original_response([uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (cmd_name == "記帳" || cmd_name == "ledger") {
            bool adm_ledger = is_admin(ev.command);
            ev.reply(dpp::ir_channel_message_with_source,
                cm(adm_ledger ? make_ledger_msg(0) : make_my_ledger_msg(uid)));
            ev.get_original_response([uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (cmd_name == "大廳" || cmd_name == "lobby" || cmd_name == "寵物" || cmd_name == "pet") {
            handle_pet_slash(ev, cmd_name);
        }
        else if (cmd_name == "收藏" || cmd_name == "collect" ||
                 cmd_name == "探險" || cmd_name == "adventure" ||
                 cmd_name == "強化" || cmd_name == "enhance") {
            handle_adv_slash(ev, cmd_name, uid, ch); return;
        }
        else if (cmd_name == "猜拳" || cmd_name == "janken") {
            handle_rps_slash(ev, uid, ch);
        }
        else if (cmd_name == "股票" || cmd_name == "stock") {
            std::string dn = ev.command.member.get_nickname();
            ev.reply(dpp::ir_channel_message_with_source,
                cm(make_stock_home_msg(uid, dn, user.get_avatar_url())));
        }
        else if (cmd_name == "拍賣" || cmd_name == "auction") {
            ev.reply(dpp::ir_channel_message_with_source, cm(make_auction_home_msg(uid)));
        }
        else if (cmd_name == "搜索" || cmd_name == "search") {
            auto kp = ev.get_parameter("關鍵字");
            if (!std::holds_alternative<std::string>(kp)) kp = ev.get_parameter("keyword");
            std::string kw = std::holds_alternative<std::string>(kp) ? std::get<std::string>(kp) : "";
            ev.reply(dpp::ir_channel_message_with_source, cm(item_search_result_msg(kw)));
        }
        else if (cmd_name == "背包" || cmd_name == "bag" || cmd_name == "petuse" || cmd_name == "寵物圖鑑" || cmd_name == "petdex") {
            handle_pet_slash(ev, cmd_name);
        }
        else if (cmd_name == "妞妞" || cmd_name == "niuniu") {
            auto bp = ev.get_parameter("籌碼");
            std::string arg = std::holds_alternative<std::string>(bp) ? std::get<std::string>(bp) : "";
            bool err = false;
            dpp::message m = nn_play(uid, ch, arg, user.get_avatar_url(), nb_display_name(ev.command), err);
            if (err) m.set_flags(dpp::m_ephemeral);
            ev.reply(dpp::ir_channel_message_with_source, cm(m));
        }
        else if (cmd_name == "數字炸彈" || cmd_name == "numberbomb") {
            int64_t fee = 0;
            auto fp = ev.get_parameter("入場費");
            if (std::holds_alternative<int64_t>(fp)) fee = std::get<int64_t>(fp);
            dpp::message m;
            if (!nb_create(ch, uid, fee, nb_display_name(ev.command), user.get_avatar_url(), m)) {
                ev.reply(dpp::ir_channel_message_with_source, cm(m.set_flags(dpp::m_ephemeral))); return;
            }
            ev.reply(dpp::ir_channel_message_with_source, cm(m));
            uint64_t chu = (uint64_t)ch;
            ev.get_original_response([chu](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) nb_set_msg_id(chu, std::get<dpp::message>(cb.value).id);
            });
        }
        else if (cmd_name == "虧損榜" || cmd_name == "lossboard") {
            ev.reply(dpp::ir_channel_message_with_source, cm(handle_losers_board(0, "", true, 0, ev.command.guild_id)));
            ev.get_original_response([uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (cmd_name == "射" || cmd_name == "inbetween" ||
                 cmd_name == "火箭" || cmd_name == "rocket" ||
                 cmd_name == "刮刮樂" || cmd_name == "scratch" ||
                 cmd_name == "骰子" || cmd_name == "dice" ||
                 cmd_name == "轉" || cmd_name == "spin") {
            handle_games_slash(ev, cmd_name, uid, ch); return;
        }
        // ── 21點 slash → handlers_bj.cpp ─────────────────────────────────────
        else if (cmd_name == "21" || cmd_name == "blackjack") {
            handle_bj_slash(ev, cmd_name, uid, ch); return;
        }
        else if (cmd_name == "警告" || cmd_name == "warn") {
            if (warn_disabled_guild(ev.command.guild_id)) {
                ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message(WARN_DISABLED_MSG).set_flags(dpp::m_ephemeral)));
                return;
            }
            dpp::snowflake target = std::get<dpp::snowflake>(ev.get_parameter("對象"));
            std::string reason;
            auto rp = ev.get_parameter("原因");
            if (std::holds_alternative<std::string>(rp)) reason = std::get<std::string>(rp);
            std::string target_name = "<@" + std::to_string((uint64_t)target) + ">";
            ev.reply(dpp::ir_channel_message_with_source, cm(handle_warn(target, target_name, reason)));
        }
        else if (cmd_name == "警告榜單" || cmd_name == "warnboard") {
            ev.reply(dpp::ir_channel_message_with_source, cm(handle_warn_board(0, ev.command.guild_id)));
        }
        else if (cmd_name == "幸運頻道" || cmd_name == "lucky") {
            int64_t max_ch = std::get<int64_t>(ev.get_parameter("最大頻道數"));
            if (max_ch < 1) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 最大頻道數必須大於 0").set_flags(dpp::m_ephemeral)));
                return;
            }
            std::mt19937 rng(std::random_device{}());
            int lucky = std::uniform_int_distribution<int>(1, (int)max_ch)(rng);
            dpp::embed e;
            e.set_title("🎰  幸運頻道").set_color(0xF39C12);
            e.set_description("🍀  本次幸運頻道是 **頻道 " + std::to_string(lucky) + "**！");
            ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message().add_embed(e)));
        }
        else if (cmd_name == "發紅包" || cmd_name == "redpacket") {
            int64_t amt = std::get<int64_t>(ev.get_parameter("籌碼"));
            auto sp = ev.get_parameter("秒數");
            int64_t secs = sp.index() == 0 ? 30 : std::get<int64_t>(sp);
            RedPacket rp;
            std::string err = create_red_packet(uid, ch, amt, secs, rp);
            if (!err.empty()) {
                ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message(err).set_flags(dpp::m_ephemeral)));
            } else {
                ev.reply(dpp::ir_channel_message_with_source, cm(make_red_packet_msg(rp, false)));
                uint64_t rid = rp.id;
                ev.get_original_response([rid, ch](const dpp::confirmation_callback_t& cb) {
                    if (!cb.is_error()) red_packet_set_msg(rid, std::get<dpp::message>(cb.value).id, ch);
                });
            }
        }
        else if (cmd_name == "轉帳" || cmd_name == "transfer") {
            dpp::snowflake to_uid = std::get<dpp::snowflake>(ev.get_parameter("對象"));
            int64_t amount        = std::get<int64_t>(ev.get_parameter("金額"));
            bool has_loan_block = false;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto it = bank_data.find(uid);
                has_loan_block = (it != bank_data.end() && it->second.loan > 0);
            }
            if (has_loan_block) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 你有未還清的借款，無法轉帳！請先至 `!銀行` 還清借款。").set_flags(dpp::m_ephemeral)));
            } else {
                std::string from_name = "<@" + std::to_string((uint64_t)uid)    + ">";
                std::string to_name   = "<@" + std::to_string((uint64_t)to_uid) + ">";
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(handle_transfer_request(uid, from_name, to_uid, to_name, amount)));
            }
        }
        else if (cmd_name == "交易" || cmd_name == "trade") {
            dpp::snowflake target = std::get<dpp::snowflake>(ev.get_parameter("對象"));
            auto get_int = [&](const std::string& name) -> int64_t {
                auto p = ev.get_parameter(name);
                return p.index() == 0 ? 0 : std::get<int64_t>(p);
            };
            // 我的道具 is now string (autocomplete) — parse as integer ID
            int from_item_id = 0;
            { auto p = ev.get_parameter("我的道具");
              if (p.index() != 0) try { from_item_id = std::stoi(std::get<std::string>(p)); } catch (...) {} }
            int64_t from_qty   = get_int("我的道具數量"); if (from_qty <= 0) from_qty = 1;
            int64_t from_chips = get_int("我的籌碼");
            int64_t from_coins = get_int("我的瘋幣"); if (from_coins < 0) from_coins = 0;
            int to_item_id   = (int)get_int("對方道具");
            int64_t to_qty   = get_int("對方道具數量"); if (to_qty <= 0) to_qty = 1;
            int64_t to_chips = get_int("對方籌碼");
            int64_t to_coins = get_int("對方瘋幣"); if (to_coins < 0) to_coins = 0;
            if (target == uid) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 不能和自己交易！").set_flags(dpp::m_ephemeral))); return;
            }
            if (from_coins > 0 && mv_get_coins(uid) < from_coins) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 你的瘋幣不足（需 " + std::to_string(from_coins) + "）！").set_flags(dpp::m_ephemeral))); return;
            }
            if (mv_is_enh_trade_id(from_item_id)) from_qty = 1; // 強化裝備是唯一實例，數量固定1
            auto [from_key2, from_iname2] = trade_item_info(from_item_id, uid);
            if (from_item_id && from_key2.empty()) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message(mv_is_enh_trade_id(from_item_id)
                        ? "❌ 找不到這件強化裝備，可能已經不存在或正穿在身上（要先卸下才能交易）！"
                        : "❌ 道具 ID `" + std::to_string(from_item_id) + "` 不存在！").set_flags(dpp::m_ephemeral))); return;
            }
            if (!from_key2.empty()) {
                if (trade_item_blocked(uid, from_key2)) {
                    ev.reply(dpp::ir_channel_message_with_source,
                        cm(dpp::message("❌ **" + from_iname2 + "** 不可交易！").set_flags(dpp::m_ephemeral))); return;
                }
                if (!trade_has_item(uid, from_key2, from_qty)) {
                    ev.reply(dpp::ir_channel_message_with_source,
                        cm(dpp::message("❌ 你沒有 **" + std::to_string(from_qty) + "** 個/股 **" + from_iname2 + "**！").set_flags(dpp::m_ephemeral))); return;
                }
            }
            if (from_chips < 0) from_chips = 0;
            if (from_chips > 0) {
                bool has_lovebook_chk2 = false;
                { std::lock_guard<std::mutex> lk(data_mutex); has_lovebook_chk2 = col_has_lovebook(uid); }
                int64_t from_fee_chk2 = has_lovebook_chk2 ? 0 : (from_chips + 99) / 100;
                if (get_chips(uid) < from_chips + from_fee_chk2) {
                    ev.reply(dpp::ir_channel_message_with_source,
                        cm(dpp::message("❌ 你的籌碼不足（含 1% 手續費 " + std::to_string(from_fee_chk2) + " 碼，需 " + std::to_string(from_chips + from_fee_chk2) + " 碼）！").set_flags(dpp::m_ephemeral))); return;
                }
            }
            if (to_chips < 0) to_chips = 0;
            if (mv_is_enh_trade_id(to_item_id)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 沒辦法指定要求對方特定的強化裝備（看不到對方的編號），只能請對方自己發起交易！").set_flags(dpp::m_ephemeral))); return;
            }
            auto [to_key2, to_iname2] = trade_item_info(to_item_id, target);
            if (to_item_id && to_key2.empty()) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 對方道具 ID `" + std::to_string(to_item_id) + "` 不存在！").set_flags(dpp::m_ephemeral))); return;
            }
            if (!to_key2.empty() && trade_item_blocked(target, to_key2)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ **" + to_iname2 + "** 不可交易！").set_flags(dpp::m_ephemeral))); return;
            }
            TradeOffer t;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                t.id = trade_counter++;
                t.from_uid = uid; t.to_uid = target; t.channel_id = ch;
                t.from_item_id = from_item_id; t.from_qty = from_qty; t.from_chips = from_chips; t.from_coins = from_coins;
                t.to_item_id   = to_item_id;   t.to_qty   = to_qty;   t.to_chips   = to_chips;   t.to_coins   = to_coins;
                t.created_at   = time(nullptr);
                trade_offers[t.id] = t;
            }
            std::string from_name = ev.command.get_issuing_user().username;
            std::string to_name   = "<@" + std::to_string((uint64_t)target) + ">";
            ev.reply(dpp::ir_channel_message_with_source, cm(make_trade_msg(t, from_name, to_name)));
            ev.get_original_response([tid = t.id, uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    msg_owner[std::get<dpp::message>(cb.value).id] = uid;
                }
            });
        }
        else if (cmd_name == "輪盤" || cmd_name == "roulette") {
            handle_roulette_slash(ev, uid, ch); return;
        }
        // ── wolf/onenight slash → handlers_wolf.cpp ───────────────────────────
        else if (cmd_name == "狼人殺" || cmd_name == "werewolf" ||
                 cmd_name == "一夜狼人" || cmd_name == "onenight") {
            handle_wolf_slash(ev, cmd_name, uid, ch); return;
        }
        // ── 誰是臥底 slash → handlers_uc.cpp ─────────────────────────────────
        else if (cmd_name == "臥底" || cmd_name == "誰是臥底" || cmd_name == "undercover") {
            handle_uc_slash(ev, cmd_name, uid, ch); return;
        }
        else if (cmd_name == "抽獎" || cmd_name == "giveaway") {
            if (!is_draw_authorized(ev.command)) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 只有管理員或副會長才能開抽獎！").set_flags(dpp::m_ephemeral)));
                return;
            }

            // Required parameters
            std::string time_str    = std::get<std::string>(ev.get_parameter("時間"));
            int64_t     winner_cnt  = std::get<int64_t>(ev.get_parameter("獲獎人數"));
            std::string prize       = std::get<std::string>(ev.get_parameter("獎品名稱"));

            // Target channel (defaults to current channel)
            dpp::snowflake target_ch = ch;
            auto ch_param = ev.get_parameter("抽獎頻道");
            if (std::holds_alternative<dpp::snowflake>(ch_param))
                target_ch = std::get<dpp::snowflake>(ch_param);

            // Optional parameters
            std::string provider, mention, note;
            dpp::snowflake role_restriction = 0;
            std::string role_name;

            auto prov = ev.get_parameter("提供者");
            if (std::holds_alternative<dpp::snowflake>(prov))
                provider = "<@" + std::to_string(std::get<dpp::snowflake>(prov)) + ">";

            auto ment = ev.get_parameter("提及");
            if (std::holds_alternative<dpp::snowflake>(ment))
                mention = "<@" + std::to_string(std::get<dpp::snowflake>(ment)) + ">";

            auto note_p = ev.get_parameter("備註");
            if (std::holds_alternative<std::string>(note_p))
                note = std::get<std::string>(note_p);

            auto role_p = ev.get_parameter("限制身分組");
            if (std::holds_alternative<dpp::snowflake>(role_p)) {
                role_restriction = std::get<dpp::snowflake>(role_p);
                const dpp::role* r = dpp::find_role(role_restriction);
                role_name = r ? ("<@&" + std::to_string(role_restriction) + ">")
                              : std::to_string(role_restriction);
            }

            int64_t entry_cost = 0;
            auto cost_p = ev.get_parameter("報名費");
            if (std::holds_alternative<int64_t>(cost_p))
                entry_cost = std::max(int64_t(0), std::get<int64_t>(cost_p));

            Giveaway gw;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                gw.id               = giveaway_counter++;
                gw.channel_id       = target_ch;
                gw.host_id          = uid;
                gw.prize            = prize;
                gw.winner_count     = (int)std::max(int64_t(1), winner_cnt);
                gw.provider         = provider;
                gw.mention          = mention;
                gw.note             = note;
                gw.role_restriction = role_restriction;
                gw.role_name        = role_name;
                gw.end_time         = time(nullptr) + parse_duration(time_str);
                gw.entry_cost       = entry_cost;
                giveaways[gw.id]    = gw;
            }

            // Confirm to caller (ephemeral)
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("✅ 抽獎已建立！").set_flags(dpp::m_ephemeral)));

            // Post the giveaway in the target channel
            save_giveaways();
            bot.message_create(cm(make_giveaway_msg(gw)),
                [gid = gw.id](const dpp::confirmation_callback_t& cb) {
                    if (!cb.is_error()) {
                        auto& m = std::get<dpp::message>(cb.value);
                        std::lock_guard<std::mutex> lk(data_mutex);
                        giveaways[gid].msg_id     = m.id;
                        giveaways[gid].channel_id = m.channel_id;
                    }
                    save_giveaways();
                });
        }
        else if (cmd_name == "合成" || cmd_name == "craft") {
            ev.reply(dpp::ir_channel_message_with_source, cm(make_craft_msg(uid)));
        }
        // ── 怪物狩獵 slash → handlers_hunt.cpp ───────────────────────────────
        else if (cmd_name == "怪物狩獵" || cmd_name == "hunt" ||
                 cmd_name == "狩獵規則" || cmd_name == "huntrules") {
            handle_hunt_slash(ev, cmd_name, uid, ch); return;
        }
        // ── 楓之谷世界養成 slash → handlers_maple.cpp ────────────────────────
        else if (cmd_name == "養成" || cmd_name == "growth") {
            handle_maple_slash(ev, cmd_name, uid, ch); return;
        }
        else if (cmd_name == "裝備" || cmd_name == "equip") {
            Pet pet2;
            { std::lock_guard<std::mutex> lk(data_mutex);
              auto it = pet_data.find(uid); if (it != pet_data.end()) pet2 = it->second; }
            std::string _dn = ev.command.member.get_nickname().empty() ? user.username : ev.command.member.get_nickname();
            std::string _av = user.get_avatar_url();
            ev.reply(dpp::ir_channel_message_with_source, cm(make_equip_msg(uid, pet2, _dn, _av)));
        }
        else if (cmd_name == "裝備圖鑑" || cmd_name == "equipdex") {
            ev.reply(dpp::ir_channel_message_with_source, cm(make_equipdex_main_msg(uid)));
        }
        else if (cmd_name == "道具圖鑑" || cmd_name == "itemdex") {
            ev.reply(dpp::ir_channel_message_with_source, cm(make_itemdex_main_msg(uid)));
        }
        else if (cmd_name == "轉蛋" || cmd_name == "gacha") {
            std::string _dn = ev.command.member.get_nickname().empty() ? user.username : ev.command.member.get_nickname();
            std::string _av = user.get_avatar_url();
            ev.reply(dpp::ir_channel_message_with_source, cm(make_gacha_main_msg(uid, _dn, _av)));
        }
        else if (cmd_name == "卷軸使用" || cmd_name == "scroll") {
            int pct = 0, cnt = 1;
            auto pp = ev.get_parameter("成功率");
            auto cp2 = ev.get_parameter("張數");
            if (std::holds_alternative<int64_t>(pp)) pct = (int)std::get<int64_t>(pp);
            if (std::holds_alternative<int64_t>(cp2)) cnt = (int)std::get<int64_t>(cp2);
            if (pct != 10 && pct != 30 && pct != 60 && pct != 70) pct = 0;
            if (cnt <= 0) cnt = 1; if (cnt > 100) cnt = 100;
            if (pct == 0)
                ev.reply(dpp::ir_channel_message_with_source, cm(make_scroll_sel_msg(uid)));
            else
                ev.reply(dpp::ir_channel_message_with_source, cm(make_scroll_result_msg(uid, pct, cnt)));
        }
        else if (cmd_name == "一夜狼人規則" || cmd_name == "onwrules") {
            dpp::embed e;
            e.set_title("🌙  一夜終極狼人 — 規則").set_color(0x2C3E50);
            e.set_description("3～8 人遊玩。每人有一張身份牌，另有 3 張中央牌（不屬於任何人）。\n"
                "遊戲分為**夜晚階段**（依序行動）和**白天階段**（討論+投票）。");
            e.add_field("🌙 夜晚行動順序",
                "1️⃣ **狼人**：互相確認身份（有頭狼時可換中央牌）\n"
                "2️⃣ **預言家**：查驗 1 名玩家，或翻 2 張中央牌\n"
                "3️⃣ **盜賊**：與另一名玩家換牌\n"
                "4️⃣ **捣蛋鬼**：交換兩名其他玩家的牌\n"
                "5️⃣ **村莊白痴**：查看自己的牌（確認是白痴）\n"
                "6️⃣ **女巫**：偷看 1 張中央牌，可選擇與任意玩家交換\n"
                "7️⃣ **醉漢**：與中央牌盲換（不看新牌）\n"
                "8️⃣ **失眠者**：確認自己的牌是否被換", false);
            e.add_field("☀️ 白天", "所有人討論後投票，得票最多者出局（平票則無人出局）。", false);
            e.add_field("🏆 勝負", "狼人出局 → 好人勝｜好人出局 → 狼人勝｜丹寧匠被投死 → 丹寧匠勝", false);
            e.add_field("💰 獎勵", "獲勝方 **+300** 碼，落敗方 **+100** 碼", false);
            e.set_footer(dpp::embed_footer().set_text("使用 !一夜狼人 開始遊戲"));
            ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message().add_embed(e)));
        }
        else if (cmd_name == "狼人殺規則" || cmd_name == "wwrules") {
            dpp::embed e;
            e.set_title("🐺  狼人殺 — 規則").set_color(0x8B0000);
            e.set_description("**固定 9 人**遊玩。角色：狼人×3、村民×3、預言家×1、女巫×1、獵人×1。");
            e.add_field("🐺 狼人 ×3", "夜晚商議投票，目標：狼人數 ≥ 好人或屠滅所有村民/神職。", false);
            e.add_field("🏘️ 村民 ×3", "無特殊技能，靠白天討論推理。目標：活到狼人全滅。", false);
            e.add_field("🔮 預言家 ×1", "每夜查驗一名玩家，獲知其陣營。", false);
            e.add_field("🧪 女巫 ×1", "解藥×1（救今晚被殺的人）、毒藥×1（毒死任意一人），各用一次。被女巫毒死的獵人不能開槍。", false);
            e.add_field("🏹 獵人 ×1", "死亡時帶走一名玩家（被女巫毒死時不能開槍）。", false);
            e.add_field("🌙 夜晚", "狼人投票 → 預言家查驗 → 女巫選擇", false);
            e.add_field("☀️ 白天", "公布死亡 → 討論 → 投票放逐（平票 PK）", false);
            e.add_field("🏆 勝負", "好人勝：所有狼人死亡 ｜ 狼人勝：狼數≥好人 或 屠滅村民/神職", false);
            e.set_footer(dpp::embed_footer().set_text("使用 !狼人殺 開始遊戲（需滿 9 人）"));
            ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message().add_embed(e)));
        }
        else if (cmd_name == "狼人殺榜單" || cmd_name == "wwboard") {
            ev.reply(dpp::ir_channel_message_with_source, cm(make_wolf_leaderboard_msg()));
        }
        else if (cmd_name == "猜數字" || cmd_name == "guess") {
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                if (guess_games.count(uid)) {
                    ev.reply(dpp::ir_channel_message_with_source,
                        cm(dpp::message("❌ 你已有進行中的猜數字遊戲！").set_flags(dpp::m_ephemeral))); return;
                }
                GuessGame g;
                g.uid          = uid;
                g.channel_id   = ch;
                g.secret       = guess_gen_secret();
                g.avatar_url   = user.get_avatar_url();
                g.display_name = ev.command.member.get_nickname().empty()
                                 ? user.username : ev.command.member.get_nickname();
                guess_games[uid] = g;
            }
            GuessGame snap; { std::lock_guard<std::mutex> lk(data_mutex); snap = guess_games[uid]; }
            ev.reply(dpp::ir_channel_message_with_source, cm(make_guess_msg(snap)));
            ev.get_original_response([uid](const dpp::confirmation_callback_t& cb) {
                if (!cb.is_error()) {
                    std::lock_guard<std::mutex> lk(data_mutex);
                    if (guess_games.count(uid))
                        guess_games[uid].msg_id = std::get<dpp::message>(cb.value).id;
                }
            });
        }
      } catch (const std::exception& e) {
          fprintf(stderr, "[EXCEPTION] on_slashcommand cmd=%s what=%s\n", cmd_name.c_str(), e.what());
          fflush(stderr);
          ev.reply(dpp::ir_channel_message_with_source,
              cm(dpp::message("❌ 系統發生錯誤，請稍後再試（已記錄，若持續發生請回報）").set_flags(dpp::m_ephemeral)));
      } catch (...) {
          fprintf(stderr, "[EXCEPTION] on_slashcommand cmd=%s unknown exception\n", cmd_name.c_str());
          fflush(stderr);
          ev.reply(dpp::ir_channel_message_with_source,
              cm(dpp::message("❌ 系統發生錯誤，請稍後再試（已記錄，若持續發生請回報）").set_flags(dpp::m_ephemeral)));
      }
    });

    // ── 伺服器連線：抓 emoji 名稱 + 即時註冊 guild slash 指令 ────────────────
    bot.on_guild_create([&bot](const dpp::guild_create_t& ev) {
        dpp::snowflake gid = ev.created.id;
        fprintf(stderr, "[STARTUP] on_guild_create fired, gid=%llu\n", (unsigned long long)gid); fflush(stderr);
        refresh_guild_members(bot, gid); // 富豪榜「本伺服器」與限定收藏用的成員名單

        // 抓 emoji（try-catch 防止型別不符崩潰）
        bot.guild_emojis_get(gid, [](const dpp::confirmation_callback_t& cb) {
            if (cb.is_error()) return;
            try {
                auto& emojis = std::get<dpp::emoji_map>(cb.value);
                std::lock_guard<std::mutex> lk(data_mutex);
                for (auto& [id, emoji] : emojis) {
                    std::string tag = "<:" + emoji.name + ":" + std::to_string(id) + ">";
                    emoji_tag_map[id]          = tag;
                    emoji_name_map[emoji.name] = tag;
                }
            } catch (...) {}
        });

        // 用 bulk_create 一次取代所有 guild commands（自動移除舊指令如 /狀態）
        if (dpp::run_once<struct register_guild_cmds>()) {
            fprintf(stderr, "[STARTUP] entering register_guild_cmds run_once block\n"); fflush(stderr);
            dpp::slashcommand bj("21", "用籌碼玩 21 點", bot.me.id);
            bj.add_option(dpp::command_option(dpp::co_string, "籌碼", "下注籌碼量（數字 或 ALL）", true));

            dpp::slashcommand warn_cmd("警告", "警告成員並記錄次數", bot.me.id);
            warn_cmd.add_option(dpp::command_option(dpp::co_user,   "對象", "要警告的成員",       true))
                    .add_option(dpp::command_option(dpp::co_string, "原因", "警告原因（可省略）", false));

            // 公告/小黑屋不註冊 slash（低頻或管理員專用，保留 !/！ 訊息指令）；抽獎因為選項較多改註冊 slash 方便填寫
            dpp::slashcommand giveaway_cmd("抽獎", "開一場抽獎（管理員/副會長）", bot.me.id);
            giveaway_cmd.add_option(dpp::command_option(dpp::co_string,  "時間",     "持續時間，格式：HH:MM／Xm／Xh", true))
                        .add_option(dpp::command_option(dpp::co_integer, "獲獎人數", "中獎人數", true))
                        .add_option(dpp::command_option(dpp::co_string,  "獎品名稱", "獎品內容", true))
                        .add_option(dpp::command_option(dpp::co_channel, "抽獎頻道", "公告抽獎的頻道（預設本頻道）", false))
                        .add_option(dpp::command_option(dpp::co_user,    "提供者",   "獎品提供者（顯示用）", false))
                        .add_option(dpp::command_option(dpp::co_user,    "提及",     "開獎公告時要 tag 的對象", false))
                        .add_option(dpp::command_option(dpp::co_string,  "備註",     "額外備註", false))
                        .add_option(dpp::command_option(dpp::co_role,    "限制身分組", "限定某身分組才能參加", false))
                        .add_option(dpp::command_option(dpp::co_integer, "報名費",   "參加需先扣的籌碼（預設0，退出可退還）", false));
            dpp::slashcommand giveaway_en("giveaway", "Start a giveaway (admin/officer)", bot.me.id);
            giveaway_en.add_option(dpp::command_option(dpp::co_string,  "時間",     "持續時間，格式：HH:MM／Xm／Xh", true))
                       .add_option(dpp::command_option(dpp::co_integer, "獲獎人數", "中獎人數", true))
                       .add_option(dpp::command_option(dpp::co_string,  "獎品名稱", "獎品內容", true))
                       .add_option(dpp::command_option(dpp::co_channel, "抽獎頻道", "公告抽獎的頻道（預設本頻道）", false))
                       .add_option(dpp::command_option(dpp::co_user,    "提供者",   "獎品提供者（顯示用）", false))
                       .add_option(dpp::command_option(dpp::co_user,    "提及",     "開獎公告時要 tag 的對象", false))
                       .add_option(dpp::command_option(dpp::co_string,  "備註",     "額外備註", false))
                       .add_option(dpp::command_option(dpp::co_role,    "限制身分組", "限定某身分組才能參加", false))
                       .add_option(dpp::command_option(dpp::co_integer, "報名費",   "參加需先扣的籌碼（預設0，退出可退還）", false));

            dpp::slashcommand lucky("幸運頻道", "隨機抽出幸運頻道號碼", bot.me.id);
            lucky.add_option(dpp::command_option(dpp::co_integer, "最大頻道數", "頻道總數（抽 1 到此數）", true));

            dpp::slashcommand transfer("轉帳", "轉移籌碼給其他人", bot.me.id);
            transfer.add_option(dpp::command_option(dpp::co_user,    "對象", "收款人",   true))
                    .add_option(dpp::command_option(dpp::co_integer, "金額", "轉帳碼數", true));

            dpp::slashcommand dice_cmd("骰子", "擲骰子押注", bot.me.id);
            dice_cmd.add_option(dpp::command_option(dpp::co_string, "籌碼", "下注碼數（數字 或 ALL）", true));

            dpp::slashcommand dice_en("dice", "Roll dice to bet chips", bot.me.id);
            dice_en.add_option(dpp::command_option(dpp::co_string, "籌碼", "Bet amount (number or ALL)", true));

            dpp::slashcommand bj_en("blackjack", "Play 21/Blackjack with chips", bot.me.id);
            bj_en.add_option(dpp::command_option(dpp::co_string, "籌碼", "Bet amount (number or ALL)", true));

            dpp::slashcommand shoot_cmd("射", "射龍門 — 猜中間牌贏籌碼", bot.me.id);
            shoot_cmd.add_option(dpp::command_option(dpp::co_string, "籌碼", "下柱碼數（數字 或 ALL）", true));

            dpp::slashcommand shoot_en("inbetween", "In-Between card game", bot.me.id);
            shoot_en.add_option(dpp::command_option(dpp::co_string, "籌碼", "Bet amount (number or ALL)", true));

            dpp::slashcommand rocket_cmd("火箭", "火箭升空 — 每次 1.35x，小心爆炸！", bot.me.id);
            rocket_cmd.add_option(dpp::command_option(dpp::co_string, "籌碼", "下注碼數（數字 或 ALL）", true));

            dpp::slashcommand rocket_en("rocket", "Rocket Launch — each press x1.35, beware of explosion!", bot.me.id);
            rocket_en.add_option(dpp::command_option(dpp::co_string, "籌碼", "Bet amount (number or ALL)", true));

            dpp::slashcommand scratch_cmd("刮刮樂", "九格刮刮樂 — 刮開格子找倍率，小心炸彈！", bot.me.id);
            scratch_cmd.add_option(dpp::command_option(dpp::co_string, "籌碼", "下注碼數（數字 或 ALL）", true));

            dpp::slashcommand scratch_en("scratch", "Scratch Card — reveal squares for multipliers, avoid bombs!", bot.me.id);
            scratch_en.add_option(dpp::command_option(dpp::co_string, "籌碼", "Bet amount (number or ALL)", true));

            dpp::slashcommand euroulette_cmd("轉", "迷你輪盤 — 押紅/黑/黃，轉動揭曉結果，撞炸彈全輸！", bot.me.id);
            euroulette_cmd.add_option(dpp::command_option(dpp::co_string, "籌碼", "下注碼數（數字 或 ALL）", true));

            dpp::slashcommand euroulette_en("spin", "Mini Roulette — bet red/black/yellow, spin to reveal the result!", bot.me.id);
            euroulette_en.add_option(dpp::command_option(dpp::co_string, "籌碼", "Bet amount (number or ALL)", true));

            // English aliases with parameters
            dpp::slashcommand warn_en("warn", "Warn a member", bot.me.id);
            warn_en.add_option(dpp::command_option(dpp::co_user,   "對象", "Target member", true))
                   .add_option(dpp::command_option(dpp::co_string, "原因", "Reason (optional)", false));

            dpp::slashcommand lucky_en("lucky", "Draw a lucky channel number", bot.me.id);
            lucky_en.add_option(dpp::command_option(dpp::co_integer, "最大頻道數", "Max channel count", true));

            dpp::slashcommand transfer_en("transfer", "Transfer chips to another user", bot.me.id);
            transfer_en.add_option(dpp::command_option(dpp::co_user,    "對象", "Recipient",       true))
                       .add_option(dpp::command_option(dpp::co_integer, "金額", "Amount to send",  true));

            dpp::slashcommand scroll_cmd("卷軸使用", "使用成長卷軸（不帶參數=選擇介面）", bot.me.id);
            scroll_cmd.add_option(dpp::command_option(dpp::co_integer, "成功率", "卷軸成功率：10/30/60/70", false))
                      .add_option(dpp::command_option(dpp::co_integer, "張數",   "要使用幾張（最多100）",   false));

            dpp::slashcommand scroll_en("scroll", "Use growth scrolls", bot.me.id);
            scroll_en.add_option(dpp::command_option(dpp::co_integer, "成功率", "Scroll success rate: 10/30/60/70", false))
                     .add_option(dpp::command_option(dpp::co_integer, "張數",   "How many to use (max 100)",         false));

            dpp::slashcommand trade_cmd("交易", "向另一名玩家發起道具/籌碼交易", bot.me.id);
            trade_cmd.add_option(dpp::command_option(dpp::co_user, "對象", "交易對象", true));
            { auto p = dpp::command_option(dpp::co_string, "我的道具", "我出的道具（從清單選擇或手動輸入ID）", false);
              p.set_auto_complete(true); trade_cmd.add_option(p); }
            trade_cmd.add_option(dpp::command_option(dpp::co_integer, "我的道具數量", "我出的道具數量（預設1，股票可填股數）", false))
                     .add_option(dpp::command_option(dpp::co_integer, "我的籌碼", "我出的籌碼（0=無）",  false))
                     .add_option(dpp::command_option(dpp::co_integer, "我的瘋幣", "我出的瘋幣（瘋子谷世界貨幣，0=無）",  false))
                     .add_option(dpp::command_option(dpp::co_integer, "對方道具", "要對方出的道具ID（0=無）", false))
                     .add_option(dpp::command_option(dpp::co_integer, "對方道具數量", "要對方出的道具數量（預設1）", false))
                     .add_option(dpp::command_option(dpp::co_integer, "對方籌碼", "要對方出的籌碼（0=無）",  false))
                     .add_option(dpp::command_option(dpp::co_integer, "對方瘋幣", "要對方出的瘋幣（0=無）",  false));

            dpp::slashcommand trade_en("trade", "Propose an item/chip trade with another player", bot.me.id);
            trade_en.add_option(dpp::command_option(dpp::co_user, "對象", "Trade target", true));
            { auto p = dpp::command_option(dpp::co_string, "我的道具", "Your item (pick from list or type ID)", false);
              p.set_auto_complete(true); trade_en.add_option(p); }
            trade_en.add_option(dpp::command_option(dpp::co_integer, "我的道具數量", "Your item quantity (default 1, shares for stocks)", false))
                    .add_option(dpp::command_option(dpp::co_integer, "我的籌碼", "Your chips (0=none)",   false))
                    .add_option(dpp::command_option(dpp::co_integer, "我的瘋幣", "Your Maple coins (0=none)", false))
                    .add_option(dpp::command_option(dpp::co_integer, "對方道具", "Their item ID (0=none)",false))
                    .add_option(dpp::command_option(dpp::co_integer, "對方道具數量", "Their item quantity (default 1)", false))
                    .add_option(dpp::command_option(dpp::co_integer, "對方籌碼", "Their chips (0=none)",  false))
                    .add_option(dpp::command_option(dpp::co_integer, "對方瘋幣", "Their Maple coins (0=none)", false));

            dpp::slashcommand roulette_cmd("輪盤", "向玩家發起俄羅斯輪盤（賭注輸贏）", bot.me.id);
            roulette_cmd.add_option(dpp::command_option(dpp::co_integer, "籌碼", "下注籌碼數量", true))
                        .add_option(dpp::command_option(dpp::co_user,    "對象", "邀請特定玩家（選填）", false));

            dpp::slashcommand roulette_en("roulette", "Challenge someone to a roulette duel", bot.me.id);
            roulette_en.add_option(dpp::command_option(dpp::co_integer, "籌碼", "Bet amount", true))
                       .add_option(dpp::command_option(dpp::co_user,    "對象", "Invite a specific player (optional)", false));

            dpp::slashcommand rps_cmd("猜拳", "開 2~5 人猜拳房間，同時出拳結算", bot.me.id);
            rps_cmd.add_option(dpp::command_option(dpp::co_integer, "籌碼", "下注籌碼數量", true));

            dpp::slashcommand rps_en("janken", "Open a 2–5 player rock-paper-scissors room", bot.me.id);
            rps_en.add_option(dpp::command_option(dpp::co_integer, "籌碼", "Bet amount", true));

            fprintf(stderr, "[STARTUP] about to call guild_bulk_command_create\n"); fflush(stderr);
            bot.guild_bulk_command_create({
                dpp::slashcommand("幫助",      "查看所有指令說明",              bot.me.id),
                dpp::slashcommand("領取",      "每整點領取 500 碼",             bot.me.id),
                dpp::slashcommand("每週領取",  "每週二可領取 2000 碼",          bot.me.id),
                dpp::slashcommand("錢包",      "查看籌碼量與21點統計",          bot.me.id),
                dpp::slashcommand("富豪榜",    "查看全伺服器籌碼排行榜",        bot.me.id),
                dpp::slashcommand("商店",      "瀏覽並購買道具",                bot.me.id),
                // 記帳/警告榜單/小黑屋/寵物圖鑑/裝備圖鑑/道具圖鑑/規則類/抽獎/公告 一律不註冊 slash，
                // 保留 !/！ 訊息指令即可（低頻或管理員專用，Discord 每伺服器 slash 指令上限 100 個）
                dpp::slashcommand("大廳",      "進入大廳（寵物/背包/裝備/商店）",bot.me.id),
                dpp::slashcommand("寵物",      "查看你的寵物狀態",              bot.me.id),
                dpp::slashcommand("背包",      "查看背包道具，點選使用",         bot.me.id),
                dpp::slashcommand("虧損榜",    "查看全伺服器虧損排行榜",        bot.me.id),
                dpp::slashcommand("狼人殺",    "開始狼人殺遊戲（需要9名玩家）", bot.me.id),
                dpp::slashcommand("銀行",      "存款/借款/還款，查看利息",      bot.me.id),
                // English aliases (no-parameter ones)
                dpp::slashcommand("shop",      "Open the shop",                 bot.me.id),
                dpp::slashcommand("wallet",    "Check your chip balance",       bot.me.id),
                dpp::slashcommand("leaderboard","View chip leaderboard",        bot.me.id),
                dpp::slashcommand("股票房",    "70 隻當沖鼠模擬：狀態、策略與買賣明細", bot.me.id),
                dpp::slashcommand("stockroom", "60 day-trading hamsters: status, strategies, trades", bot.me.id),
                dpp::slashcommand("lossboard", "View loss leaderboard",         bot.me.id),
                dpp::slashcommand("claim",     "Claim hourly 500 chips",        bot.me.id),
                dpp::slashcommand("weekly",    "Claim weekly 2000 chips",       bot.me.id),
                dpp::slashcommand("help",      "Show command list",             bot.me.id),
                dpp::slashcommand("lobby",     "Open lobby (pet/bag/equip/shop)",bot.me.id),
                dpp::slashcommand("pet",       "View your pet status",          bot.me.id),
                dpp::slashcommand("bag",       "View backpack and use items",   bot.me.id),
                dpp::slashcommand("werewolf",  "Start a werewolf game",         bot.me.id),
                dpp::slashcommand("一夜狼人",  "開始一夜終極狼人遊戲",            bot.me.id),
                dpp::slashcommand("誰是臥底",  "開始誰是臥底遊戲",                bot.me.id),
                dpp::slashcommand("bank",      "Deposit/borrow/repay chips",    bot.me.id),
                dpp::slashcommand("合成",      "查看並合成寶珠（需要碎片×10）", bot.me.id),
                dpp::slashcommand("craft",     "Craft orbs from shards (×10)",  bot.me.id),
                dpp::slashcommand("怪物狩獵",  "開始怪物狩獵",                  bot.me.id),
                dpp::slashcommand("hunt",      "Start monster hunt",             bot.me.id),
                dpp::slashcommand("養成",      "開啟瘋子谷世界養成系統",          bot.me.id),
                dpp::slashcommand("growth",    "Open Maple Valley growth system",bot.me.id),
                dpp::slashcommand("裝備",      "查看並管理裝備",                 bot.me.id),
                dpp::slashcommand("equip",     "View and manage equipment",      bot.me.id),
                dpp::slashcommand("轉蛋",      "開啟轉蛋（抽裝備）",             bot.me.id),
                dpp::slashcommand("gacha",     "Open gacha (draw equipment)",    bot.me.id),
                dpp::slashcommand("狼人殺榜單", "查看狼人殺勝率排行",            bot.me.id),
                dpp::slashcommand("wwboard",   "View Werewolf leaderboard",      bot.me.id),
                dpp::slashcommand("收藏",      "查看收藏",                        bot.me.id),
                dpp::slashcommand("collect",   "View collection",                bot.me.id),
                dpp::slashcommand("探險",      "前往探險頁面",                    bot.me.id),
                dpp::slashcommand("adventure", "Go to adventure page",           bot.me.id),
                dpp::slashcommand("強化",      "強化寵物攻擊力／防禦力／生命值", bot.me.id),
                dpp::slashcommand("enhance",   "Enhance pet ATK/DEF/HP",         bot.me.id),
                dpp::slashcommand("股票",      "查看並買賣股票",                 bot.me.id),
                dpp::slashcommand("stock",     "View and trade stocks",          bot.me.id),
                dpp::slashcommand("拍賣",      "拍賣行：掛售／求售／逛拍",        bot.me.id),
                dpp::slashcommand("auction",   "Auction house: sell / buy / browse", bot.me.id),
                dpp::slashcommand("onenight",  "Start One Night Werewolf game",  bot.me.id),
                dpp::slashcommand("undercover","Start Undercover (Who is spy?)", bot.me.id),
                dpp::slashcommand("猜數字",    "猜四位不重複數字（1A2B）",       bot.me.id),
                dpp::slashcommand("guess",     "Guess the 4-digit number (1A2B)",bot.me.id),
                dpp::slashcommand("搜索", "查詢道具 ID（輸入名稱關鍵字，不顯示說明）", bot.me.id)
                    .add_option(dpp::command_option(dpp::co_string, "關鍵字", "道具名稱關鍵字", true)),
                dpp::slashcommand("search", "Look up item IDs by name keyword (no descriptions shown)", bot.me.id)
                    .add_option(dpp::command_option(dpp::co_string, "keyword", "Item name keyword", true)),
                dpp::slashcommand("妞妞", "妞妞 — 跟莊家比牛（輸贏都照牌型倍數）", bot.me.id)
                    .add_option(dpp::command_option(dpp::co_string, "籌碼", "下注碼數（數字 或 ALL）", true)),
                dpp::slashcommand("niuniu", "Niu Niu card game vs the dealer", bot.me.id)
                    .add_option(dpp::command_option(dpp::co_string, "籌碼", "Bet amount (number or ALL)", true)),
                dpp::slashcommand("數字炸彈", "團康：輪流猜數字，踩到炸彈的人輸", bot.me.id)
                    .add_option(dpp::command_option(dpp::co_integer, "入場費", "每人入場費（不填＝0，純娛樂）", false).set_min_value(0)),
                dpp::slashcommand("numberbomb", "Party game: guess numbers, avoid the bomb", bot.me.id)
                    .add_option(dpp::command_option(dpp::co_integer, "入場費", "Entry fee per player (default 0)", false).set_min_value(0)),
                dpp::slashcommand("發紅包", "發紅包給大家搶（從你的籌碼扣）", bot.me.id)
                    .add_option(dpp::command_option(dpp::co_integer, "籌碼", "紅包總碼數（至少 10）", true).set_min_value(10))
                    .add_option(dpp::command_option(dpp::co_integer, "秒數", "幾秒後結束（5～600，預設 30）", false).set_min_value(5).set_max_value(600)),
                dpp::slashcommand("redpacket", "Send a red packet for others to grab", bot.me.id)
                    .add_option(dpp::command_option(dpp::co_integer, "籌碼", "Total chips (min 10)", true).set_min_value(10))
                    .add_option(dpp::command_option(dpp::co_integer, "秒數", "Seconds until it closes (5-600, default 30)", false).set_min_value(5).set_max_value(600)),
                giveaway_cmd, giveaway_en,
                bj, warn_cmd, lucky, transfer, dice_cmd, shoot_cmd, shoot_en,
                rocket_cmd, rocket_en, scratch_cmd, scratch_en,
                euroulette_cmd, euroulette_en,
                warn_en, lucky_en, transfer_en, trade_cmd, trade_en,
                scroll_cmd, scroll_en,
                dice_en, bj_en,
                roulette_cmd, roulette_en,
                rps_cmd, rps_en,
                [&]() {
                    dpp::slashcommand c("擊殺紀錄", "查看野外首領擊殺紀錄：時間／伺服器／誰（擁有者限定）", bot.me.id);
                    c.add_option(dpp::command_option(dpp::co_string, "首領", "只看某隻首領或地區，例：黑輪王（不填＝全部）", false));
                    return c;
                }(),
                [&]() {
                    dpp::slashcommand c("掉落活動", "野外首領掉落活動：擊殺改掉 2／3 個該首領寶箱（副會長/會長/管理員）", bot.me.id);
                    c.add_option(dpp::command_option(dpp::co_integer, "倍率", "每次擊殺掉幾個寶箱；0＝結束目前活動（不填則查看目前狀態）", false)
                        .add_choice(dpp::command_option_choice("0（結束活動）", (int64_t)0))
                        .add_choice(dpp::command_option_choice("2 個寶箱", (int64_t)2))
                        .add_choice(dpp::command_option_choice("3 個寶箱", (int64_t)3)));
                    c.add_option(dpp::command_option(dpp::co_string, "日期", "結束日期，例：11/10（當天結束）、11/10 22:00、3h", false));
                    return c;
                }(),
                [&]() {
                    dpp::slashcommand c("經驗活動", "設定楓之谷世界養成系統「冒險」限時經驗倍率（副會長/會長/管理員）", bot.me.id);
                    c.add_option(dpp::command_option(dpp::co_number, "倍率", "冒險經驗值倍率，例：2；填0可提前結束目前活動（不填則查看目前狀態）", false));
                    c.add_option(dpp::command_option(dpp::co_string, "持續時間", "例：22:30、30m、3h（設定倍率時必填）", false));
                    c.add_option(dpp::command_option(dpp::co_string, "等級倍率", "依等級分段（填了就不看「倍率」）：70:4,120:3,130:2.5,2＝70級以下4倍、120級以下3倍、130級以下2.5倍、其餘2倍", false));
                    return c;
                }(),
            }, gid, [](const dpp::confirmation_callback_t& cb) {
                std::ofstream lf("cmd_register_log.txt", std::ios::app);
                if (cb.is_error()) {
                    auto err = cb.get_error();
                    lf << "[" << time(nullptr) << "] guild_bulk_command_create 失敗！HTTP "
                       << cb.http_info.status << "，code=" << err.code
                       << "，message=" << err.message
                       << "，human_readable=" << err.human_readable << "\n";
                } else {
                    lf << "[" << time(nullptr) << "] guild_bulk_command_create 成功，共註冊 "
                       << std::get<dpp::slashcommand_map>(cb.value).size() << " 個指令。\n";
                }
            });
            fprintf(stderr, "[STARTUP] guild_bulk_command_create call returned (async, callback pending)\n"); fflush(stderr);
        }
        fprintf(stderr, "[STARTUP] on_guild_create handler returning\n"); fflush(stderr);
    });

    // ── on_ready ──────────────────────────────────────────────────────────────
    // 斷線後若 session 過期（無法 resume），DPP 會重新 IDENTIFY，on_ready 會再次觸發。
    // 整個 body 用 run_once 包起來，避免 timer（股價、抽獎、備份...）被重複註冊。
    bot.on_ready([&bot](const dpp::ready_t& event) {
      fprintf(stderr, "[STARTUP] on_ready fired\n"); fflush(stderr);
      if (dpp::run_once<struct on_ready_once>()) {
        fprintf(stderr, "[STARTUP] entering on_ready_once block\n"); fflush(stderr);
        if (!g_recover_report.empty() && !cfg.notify_user_id.empty()) {
            try {
                bot.direct_message_create(cm(dpp::snowflake(std::stoull(cfg.notify_user_id))),
                                          cm(dpp::message(g_recover_report.substr(0, 1900))));
            } catch (...) {}
        }
        // 清除舊的 global commands（避免與 guild commands 重複顯示）
        bot.global_bulk_command_create({});

        // 從 bot 應用程式抓 application emoji（需手動帶 Authorization header）
        std::string app_id   = std::to_string((uint64_t)bot.me.id);
        std::string auth_hdr = "Bot " + bot.token;
        bot.request(
            "https://discord.com/api/v10/applications/" + app_id + "/emojis",
            dpp::m_get,
            [](const dpp::http_request_completion_t& result) {
                { FILE* f = fopen("C:\\bot_debug.txt","a");
                  if (f) { fprintf(f,"app_emoji status=%d\n", result.status); fclose(f); } }
                if (result.status != 200) {
                    FILE* f = fopen("C:\\bot_debug.txt","a");
                    if (f) { fprintf(f,"app_emoji error body=%.500s\n", result.body.c_str()); fclose(f); }
                    return;
                }
                try {
                    auto j = nlohmann::json::parse(result.body);
                    if (!j.contains("items")) return;
                    { FILE* f = fopen("C:\\bot_debug.txt","a");
                      if (f) { fprintf(f,"app_emoji loaded %zu items:\n", j["items"].size());
                               for (auto& ej : j["items"])
                                   fprintf(f,"  id=%-22s name=%s\n",
                                           ej["id"].get<std::string>().c_str(),
                                           ej["name"].get<std::string>().c_str());
                               fclose(f); } }
                    std::lock_guard<std::mutex> lk(data_mutex);
                    for (auto& ej : j["items"]) {
                        uint64_t eid = std::stoull(ej["id"].get<std::string>());
                        std::string name = ej["name"].get<std::string>();
                        bool animated   = ej.value("animated", false);
                        emoji_tag_map[eid] = (animated ? "<a:" : "<:")
                                           + name + ":" + std::to_string(eid) + ">";
                        emoji_name_map[name] = emoji_tag_map[eid];
                    }
                } catch (...) {}
            },
            "", "application/json",
            { {"Authorization", auth_hdr} });

        fprintf(stderr, "[STARTUP] before cleanup_expired\n"); fflush(stderr);
        cleanup_expired();
        fprintf(stderr, "[STARTUP] before apply_daily_interest\n"); fflush(stderr);
        apply_daily_interest(); // 啟動時補算可能錯過的利息
        fprintf(stderr, "[STARTUP] before start_stock_price_timer\n"); fflush(stderr);
        bot.start_timer([](dpp::timer)     { cleanup_expired(); },  3600);
        // 限定收藏只給本家伺服器成員：開機抓一次成員名單，之後每 10 分鐘更新
        // 各伺服器成員名單：on_guild_create 抓第一次，這裡每 10 分鐘全部更新（富豪榜本伺服器篩選、限定收藏）
        bot.start_timer([&bot](dpp::timer) { refresh_all_guild_members(bot); }, 600);
        nb_resume_all(); // 數字炸彈：重開後把回合計時器／大廳逾時掛回去
        bot.start_timer([&bot](dpp::timer) { check_giveaways(bot); save_giveaways(); }, 30);
        bot.start_timer([&bot](dpp::timer) { check_red_packets(bot); }, 3); // 紅包到時結算（重開後也由這裡接手）
        bot.start_timer([](dpp::timer)     { apply_daily_interest(); }, 300); // 每 5 分鐘檢查是否跨日
        start_stock_price_timer(); // 開機立即抓一次股價，之後每 5 分鐘更新
        fprintf(stderr, "[STARTUP] after start_stock_price_timer\n"); fflush(stderr);

        // ── 重啟後恢復簽到截止 timer ──────────────────────────────────────────
        {
            bool need_timer = false;
            time_t dl = 0;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                if (g_signin.active && g_signin.deadline > 0) {
                    dl = g_signin.deadline;
                    long long secs = (long long)dl - (long long)time(nullptr);
                    if (secs <= 0) {
                        // 停機期間截止時間已過 → 直接關閉
                        g_signin.active = false;
                    } else {
                        need_timer = true;
                    }
                }
            }
            if (!need_timer && dl > 0) save_signin(); // 儲存 active=false
            if (need_timer) {
                long long secs = (long long)dl - (long long)time(nullptr);
                dpp::timer tid = bot.start_timer([&bot](dpp::timer t) {
                    dpp::snowflake m_id = 0, m_ch = 0;
                    dpp::message closed;
                    {
                        std::lock_guard<std::mutex> lk(data_mutex);
                        if (!g_signin.active) { bot.stop_timer(t); return; }
                        g_signin.active = false;
                        m_id = g_signin.message_id;
                        m_ch = g_signin.channel_id;
                        closed = make_si_closed_msg();
                    }
                    save_signin();
                    if (m_id != 0) { closed.id = m_id; closed.channel_id = m_ch; bot.message_edit(cm(closed)); }
                    bot.stop_timer(t);
                }, (uint64_t)secs);
                { std::lock_guard<std::mutex> lk(data_mutex); g_signin.timer_id = tid; }
            }
        }


        // ── 每小時自動備份所有 JSON 資料（覆蓋同一份，不累積） ──────────────
        bot.start_timer([](dpp::timer) {
            try { backup_data_files(); } catch (...) {}
            try { daily_snapshot_data_files(); } catch (...) {}
        }, 3600);

        // ── 管理員面板「123」：擁有者的突襲自動簽到＋私訊提醒（每 3 秒） ──────────
        bot.start_timer([](dpp::timer) {
            if (!g_owner_raid_auto || cfg.notify_user_id.empty()) return;
            try { maple_owner_raid_auto_tick(dpp::snowflake(std::stoull(cfg.notify_user_id))); } catch (...) {}
        }, 3);

        // ── 拍賣行到期自動下架（開機先掃一次，之後每 5 分鐘掃一次） ────────────
        try { auction_expire_sweep(); } catch (...) {}
        bot.start_timer([](dpp::timer) {
            try { auction_expire_sweep(); } catch (...) {}
        }, 300);

        // ── 尊爵VIP 自動領取 (每 5 分鐘掃一次) ──────────────────────────────
        bot.start_timer([](dpp::timer) {
            time_t now = time(nullptr);
            int64_t now_hour = now / 3600;
            // 這些玩家的自動領取也順便補每日怪物狩獵卷（規則同 !領取）
            static const std::set<uint64_t> AUTO_HUNT_SCROLL_UIDS = { 1036953796007448606ULL };
            bool changed = false, inv_changed = false;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                for (auto& [uid, cd] : chip_data) {
                    if (cd.vip_until <= now) continue;       // VIP 未啟用或已過期
                    int64_t last_hour = cd.vip_last_claim / 3600;
                    int64_t hours_missed = std::min(now_hour - last_hour, (int64_t)24);
                    if (hours_missed > 0) {
                        cd.chips          += CLAIM_AMOUNT * hours_missed;
                        cd.vip_last_claim  = now;
                        cd.last_claim      = now; // 防止同小時重複手動領取
                        changed            = true;
                    }
                    if (AUTO_HUNT_SCROLL_UIDS.count((uint64_t)uid)) {
                        struct tm now_tm{}, last_tm{};
                        localtime_s(&now_tm, &now);
                        localtime_s(&last_tm, &cd.last_hunt_daily);
                        if (now_tm.tm_year != last_tm.tm_year || now_tm.tm_yday != last_tm.tm_yday) {
                            auto& inv = inventory_data[uid];
                            int cur = inv.count("hunt_scroll") ? inv["hunt_scroll"] : 0;
                            int max_scrolls = (inv.count("col_yaya_bounty") && inv["col_yaya_bounty"] > 0) ? 3 : 2;
                            if (cur < max_scrolls) { inv["hunt_scroll"] = max_scrolls; inv_changed = true; }
                            cd.last_hunt_daily = now;
                            changed = true;
                        }
                    }
                }
            }
            if (changed) save_chips();
            if (inv_changed) save_inventory();
        }, 300);

        // ── 寵物監工 自動再派 (每 5 分鐘掃一次) ─────────────────────────────
        bot.start_timer([](dpp::timer) {
            time_t now = time(nullptr);
            bool changed_pet = false, changed_chips = false;
            std::vector<dpp::snowflake> to_redispatch;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                for (auto& [uid, pet] : pet_data) {
                    if (pet.stage == 0) continue;                           // 蛋不能打工
                    if (pet.work_task == 0 || pet.work_end > now) continue; // 無打工或打工中
                    if (pet.work_task == 24) continue;                      // 自願留營表：不觸發監工代打
                    // 探險中不自動再派
                    { auto ai = adv_games.find(uid); if (ai != adv_games.end() && ai->second.pet_along && ai->second.end_time > now) continue; }
                    if (pet.onsen_end > now) continue;                      // 泡溫泉中
                    auto ci = chip_data.find(uid);
                    if (ci == chip_data.end() || ci->second.supervisor_until <= now) continue;
                    // 打工完成超過 10 分鐘才自動再派
                    if (now - pet.work_end < 600) continue;
                    to_redispatch.push_back(uid);
                }
                for (auto uid : to_redispatch) {
                    auto& pet = pet_data[uid];
                    int task = pet.work_task;
                    // 先自動領取上次打工報酬（全額）
                    auto opts = work_options(pet.stage);
                    int idx = (task == 1) ? 0 : (task == 4) ? 1 : 2;
                    int64_t reward   = opts[idx].pay;
                    int     exp_gain = opts[idx].exp_gain;
                    for (auto& s : pet.statuses) {
                        if (s == "受傷") reward = (int64_t)(reward * 0.9);
                        if (s == "憂鬱") reward = (int64_t)(reward * 0.8);
                    }
                    if (pet.talent == "招人喜歡" || (pet.talent2_unlocked && pet.talent2 == "招人喜歡")) reward = (int64_t)(reward * 1.1);
                    if (pet.is_supervisor_work) reward = (int64_t)(reward * 0.6);
                    chip_data[uid].chips += reward;
                    changed_chips = true;
                    if (pet.stage < 3)
                        pet.exp = std::min(pet.exp + exp_gain, exp_needed(pet.stage));
                    else
                        pet.exp += exp_gain;
                    // 再派（監工出勤，領取時收益 ×0.6）
                    int dur_sec = task * 3600;
                    if (pet.talent == "迅捷" || (pet.talent2_unlocked && pet.talent2 == "迅捷")) dur_sec = (int)(dur_sec * 0.9);
                    for (auto& s : pet.statuses) if (s == "疲勞") { dur_sec = (int)(dur_sec * 1.3); break; }
                    pet.work_end           = now + dur_sec;
                    pet.is_supervisor_work = true;
                    pet.work_notified      = false;  // 重派後重新計算通知
                    changed_pet = true;
                }
            }
            if (changed_pet)   save_pet_data();
            if (changed_chips) save_chips();

            // ── 打工完成通知（私訊）──────────────────────────────────────────
            std::vector<dpp::snowflake> to_notify_work;
            std::vector<dpp::snowflake> to_notify_onsen;
            bool any_onsen_resolved = false;
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                for (auto& [uid, pet] : pet_data) {
                    // 溫泉到期結算：不管有沒有開通知都先清掉負面狀態，不要只靠使用者自己打開寵物頁面才結算
                    // （不然泡完溫泉後先去打工/狩獵/探險，讀到的還是結算前的舊狀態）
                    bool onsen_just_resolved = pet_resolve_onsen_locked(uid);
                    if (onsen_just_resolved) any_onsen_resolved = true;
                    if (!pet.notify_after_work) continue;
                    // 打工完成
                    if (!pet.work_notified && pet.work_task != 0 && pet.work_end <= now) {
                        pet.work_notified = true;
                        to_notify_work.push_back(uid);
                    }
                    // 溫泉完成
                    if (onsen_just_resolved && !pet.onsen_notified) {
                        pet.onsen_notified = true;
                        to_notify_onsen.push_back(uid);
                    }
                }
            }
            if (!to_notify_work.empty() || !to_notify_onsen.empty() || any_onsen_resolved) {
                save_pet_data();
                for (auto nuid : to_notify_work)
                    g_bot->direct_message_create(cm(nuid), cm(dpp::message("🐾 你的寵物打工完成了！快輸入 `!寵物` 去領取獎勵吧！")));
                for (auto nuid : to_notify_onsen)
                    g_bot->direct_message_create(cm(nuid), cm(dpp::message("🛀 你的寵物溫泉回來了！負面狀態已全部清除，快輸入 `!寵物` 去看看牠吧！")));
            }

            // ── 探險完成通知（私訊，失敗時 fallback 至頻道）───────────────
            std::vector<std::pair<dpp::snowflake, dpp::snowflake>> to_notify_adv; // (uid, ch)
            {
                std::lock_guard<std::mutex> lk(data_mutex);
                for (auto& [auid, g] : adv_games) {
                    if (!g.notify_on_finish || g.finish_notified) continue;
                    if (g.end_time > now) continue;
                    g.finish_notified = true;
                    to_notify_adv.push_back({auid, g.ch});
                }
            }
            if (!to_notify_adv.empty()) {
                save_adv_games();
                for (auto [nuid, nch] : to_notify_adv) {
                    g_bot->direct_message_create(cm(nuid),
                        cm(dpp::message("🗺️ 你的探險完成了！快輸入 `!探險` 去收取結果吧！")),
                        [nuid, nch](const dpp::confirmation_callback_t& cb) {
                            if (cb.is_error() && nch != 0) {
                                dpp::message m;
                                m.set_content("<@" + std::to_string((uint64_t)nuid) +
                                    "> 🗺️ 你的探險完成了！快輸入 `!探險` 去收取結果吧！");
                                m.channel_id = nch;
                                g_bot->message_create(cm(m));
                            }
                        });
                }
            }
        }, 300);
      } // run_once<on_ready_once>

        printf("Bot 已上線：%s\n", bot.me.username.c_str());
        fflush(stdout);
    });

    fprintf(stderr, "[STARTUP] handler setup done, calling bot.start()\n"); fflush(stderr);
    bot.start(dpp::st_wait);
    return 0;
}
