#pragma once
// 發紅包：!發紅包 籌碼 [秒數]
// 發的人先扣籌碼，大家按「搶紅包」從剩餘金額中隨機拿 1~剩餘；時間到（或搶完）結束，剩下的退還給發的人。
// 持久化：redpackets.json（重開後由計時器接手結算，扣掉的籌碼不會消失）
#include "helpers.h"
#include "chips.h"
#include <fstream>
#include <random>
#include <nlohmann/json.hpp>

struct RedPacket {
    uint64_t id = 0;
    dpp::snowflake sender = 0;
    int64_t total = 0;
    int64_t remaining = 0;
    time_t  end_time = 0;
    dpp::snowflake channel_id = 0;
    dpp::snowflake msg_id = 0;
    std::vector<std::pair<dpp::snowflake, int64_t>> claims;
};

static const std::string REDPACKET_FILE = "redpackets.json";
inline std::map<uint64_t, RedPacket> red_packets;      // 由 data_mutex 保護
inline std::atomic<uint64_t> red_packet_counter{1};

static void save_red_packets() {
    nlohmann::json j = nlohmann::json::array();
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [id, r] : red_packets) {
            nlohmann::json c = nlohmann::json::array();
            for (auto& [u, a] : r.claims) c.push_back({{"u", (uint64_t)u}, {"a", a}});
            j.push_back({{"id", r.id}, {"sender", (uint64_t)r.sender}, {"total", r.total},
                         {"remaining", r.remaining}, {"end", (int64_t)r.end_time},
                         {"ch", (uint64_t)r.channel_id}, {"msg", (uint64_t)r.msg_id}, {"claims", c}});
        }
    }
    std::lock_guard<std::mutex> io_lk(io_mutex);
    atomic_write(REDPACKET_FILE, j.dump(2));
}

static void load_red_packets() {
    try {
        std::ifstream f(REDPACKET_FILE);
        if (!f) return;
        nlohmann::json j; f >> j;
        std::lock_guard<std::mutex> lk(data_mutex);
        red_packets.clear();
        uint64_t max_id = 0;
        for (auto& v : j) {
            RedPacket r;
            r.id = v.value("id", (uint64_t)0);
            r.sender = v.value("sender", (uint64_t)0);
            r.total = v.value("total", (int64_t)0);
            r.remaining = v.value("remaining", (int64_t)0);
            r.end_time = (time_t)v.value("end", (int64_t)0);
            r.channel_id = v.value("ch", (uint64_t)0);
            r.msg_id = v.value("msg", (uint64_t)0);
            if (v.contains("claims"))
                for (auto& c : v["claims"])
                    r.claims.push_back({c.value("u", (uint64_t)0), c.value("a", (int64_t)0)});
            if (!r.id) continue;
            max_id = std::max(max_id, r.id);
            red_packets[r.id] = r;
        }
        if (max_id >= red_packet_counter.load()) red_packet_counter.store(max_id + 1);
    } catch (...) {}
}

// ─── 訊息 ─────────────────────────────────────────────────────────────────────

static dpp::message make_red_packet_msg(const RedPacket& r, bool ended) {
    dpp::embed e;
    e.set_title(ended ? "🧧 紅包已結束" : "🧧 紅包").set_color(ended ? 0x808080 : 0xE74C3C);
    std::ostringstream d;
    d << "<@" << (uint64_t)r.sender << "> 發了 **" << r.total << "** 碼的紅包！\n";
    if (ended) {
        int64_t got = r.total - r.remaining;
        d << "已領取 **" << got << "** 碼（" << r.claims.size() << " 人）";
        if (r.remaining > 0) d << "，剩下 **" << r.remaining << "** 碼退還給發紅包的人";
    } else {
        d << "剩餘 **" << r.remaining << "** 碼　⏰ <t:" << (int64_t)r.end_time << ":R> 結束";
    }
    e.set_description(d.str());
    if (!r.claims.empty()) {
        std::ostringstream c;
        size_t from = r.claims.size() > 15 ? r.claims.size() - 15 : 0;
        if (from > 0) c << "…（只顯示最近 15 位）\n";
        for (size_t i = from; i < r.claims.size(); ++i)
            c << "<@" << (uint64_t)r.claims[i].first << "> 搶到 **" << r.claims[i].second << "** 碼\n";
        e.add_field("領取紀錄", c.str(), false);
    }
    e.set_footer(dpp::embed_footer().set_text(ended ? "紅包已關閉" : "每人限搶一次，金額隨機"));

    dpp::message msg(r.channel_id, "");
    msg.add_embed(e);
    dpp::component row; row.set_type(dpp::cot_action_row);
    dpp::component b;
    b.set_type(dpp::cot_button).set_label(ended ? "🧧 已結束" : "🧧 搶紅包")
     .set_id(ended ? "redpacket_ended" : "redpacket_" + std::to_string(r.id))
     .set_style(ended ? dpp::cos_secondary : dpp::cos_danger).set_disabled(ended);
    row.add_component(b);
    msg.add_component(row);
    return msg;
}

// ─── 建立 ─────────────────────────────────────────────────────────────────────
// 成功回傳空字串（out 為新紅包，已扣款並存檔）；失敗回傳錯誤訊息
static std::string create_red_packet(dpp::snowflake uid, dpp::snowflake ch, int64_t amount, int64_t secs, RedPacket& out) {
    if (amount < 10) return "❌ 紅包至少 10 碼！";
    if (secs < 5 || secs > 600) return "❌ 秒數要在 5～600 之間！";
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto bi = bank_data.find(uid);
        if (bi != bank_data.end() && bi->second.loan > 0)
            return "❌ 你有未還清的借款，無法發紅包！請先至 `!銀行` 還清借款。";
        auto& cd = chip_data[uid];
        if (cd.chips < amount) return "❌ 籌碼不足！你只有 " + std::to_string(cd.chips) + " 碼。";
        cd.chips -= amount;
        RedPacket r;
        r.id = red_packet_counter++;
        r.sender = uid; r.total = amount; r.remaining = amount;
        r.end_time = time(nullptr) + secs; r.channel_id = ch;
        red_packets[r.id] = r;
        out = r;
    }
    save_chips();
    save_red_packets();
    return "";
}

// ─── 搶 ──────────────────────────────────────────────────────────────────────
// 回傳 ephemeral 提示；成功時 ok=true、got=拿到的金額、snapshot=最新紅包（remaining==0 表示搶完，呼叫端要結算）
static std::string claim_red_packet(uint64_t rid, dpp::snowflake uid, bool& ok, int64_t& got, RedPacket& snap) {
    ok = false; got = 0;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto it = red_packets.find(rid);
        if (it == red_packets.end() || time(nullptr) >= it->second.end_time || it->second.remaining <= 0)
            return "⌛ 這個紅包已經結束了。";
        RedPacket& r = it->second;
        if (r.sender == uid) return "❌ 自己發的紅包不能自己搶。";
        for (auto& c : r.claims) if (c.first == uid) return "❌ 你已經搶過這個紅包了。";
        static thread_local std::mt19937_64 rng{std::random_device{}()};
        // 每人只能拿剩餘金額的 30%~70%（至少 1 碼；剩很少時就給到不超過剩餘）
        int64_t lo = std::max<int64_t>(1, (r.remaining * 30 + 99) / 100);
        int64_t hi = std::max<int64_t>(lo, r.remaining * 70 / 100);
        if (hi > r.remaining) hi = r.remaining;
        if (lo > hi) lo = hi;
        got = std::uniform_int_distribution<int64_t>(lo, hi)(rng);
        r.remaining -= got;
        r.claims.push_back({uid, got});
        chip_data[uid].chips += got;
        snap = r;
        ok = true;
    }
    save_chips();
    save_red_packets();
    return "";
}

// ─── 結算（時間到或搶完）──────────────────────────────────────────────────────
static void end_red_packet(dpp::cluster& bot, uint64_t rid) {
    RedPacket r;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto it = red_packets.find(rid);
        if (it == red_packets.end()) return;
        r = it->second;
        red_packets.erase(it);
        if (r.remaining > 0) chip_data[r.sender].chips += r.remaining; // 沒搶完的退還
    }
    save_chips();
    save_red_packets();
    if (r.msg_id) {
        dpp::message m = make_red_packet_msg(r, true);
        m.id = r.msg_id; m.channel_id = r.channel_id;
        bot.message_edit(cm(m));
    } else {
        bot.message_create(cm(make_red_packet_msg(r, true)));
    }
}

static void check_red_packets(dpp::cluster& bot) {
    time_t now = time(nullptr);
    std::vector<uint64_t> due;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        for (auto& [id, r] : red_packets) if (now >= r.end_time || r.remaining <= 0) due.push_back(id);
    }
    for (auto id : due) end_red_packet(bot, id);
}

// 發紅包後把訊息 id 記起來（給結算時編輯用）
static void red_packet_set_msg(uint64_t rid, dpp::snowflake msg_id, dpp::snowflake ch) {
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto it = red_packets.find(rid);
        if (it == red_packets.end()) return;
        it->second.msg_id = msg_id; it->second.channel_id = ch;
    }
    save_red_packets();
}
