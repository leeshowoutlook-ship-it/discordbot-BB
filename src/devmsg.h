#pragma once
#include "types.h"
#include "helpers.h"
#include "chips.h"
#include <nlohmann/json.hpp>
#include <fstream>

// ─── 想跟開發者說的話 ─────────────────────────────────────────────────────────
// 大廳第四排按鈕 → 彈出表單讓玩家填問題 → 私訊給開發者（NOTIFY_USER_ID），附「回覆」按鈕
// → 開發者按回覆、填答案 → 私訊給提問的玩家（含回答時間、回答內容）。
// 提問紀錄存在 devmsg.json，bot 重開後舊私訊上的「回覆」按鈕照樣可以用。

struct DevQuestion {
    uint64_t    id = 0;
    uint64_t    uid = 0;
    std::string name;          // 提問當下的顯示名稱
    std::string source;        // 從哪個伺服器問的（私訊就是「私訊」）
    int64_t     asked_at = 0;
    std::string question;
    int64_t     answered_at = 0; // 0＝還沒回覆
    std::string answer;
};
inline std::map<uint64_t, DevQuestion> dev_questions;
inline uint64_t dev_question_next_id = 1;
inline std::map<uint64_t, int64_t> dev_question_last_ask; // 防洗版：每人上次送出的時間（不存檔）

static const std::string DEVMSG_FILE = "devmsg.json";
static const int64_t     DEVMSG_COOLDOWN_SEC = 60;
static const size_t      DEVMSG_MAX_LEN = 1000;
static const char*       DEVMSG_INTRO = "提出對遊戲的疑問或是任何問題給開發者 開發者若是有意願將會回答";

static void save_dev_questions() {
    nlohmann::json j;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        j["next_id"] = dev_question_next_id;
        j["questions"] = nlohmann::json::array();
        for (auto& [id, q] : dev_questions)
            j["questions"].push_back({
                {"id", q.id}, {"uid", q.uid}, {"name", q.name}, {"source", q.source},
                {"asked_at", q.asked_at}, {"question", q.question},
                {"answered_at", q.answered_at}, {"answer", q.answer},
            });
    }
    std::lock_guard<std::mutex> io_lk(io_mutex);
    atomic_write(DEVMSG_FILE, j.dump(2));
}

static void load_dev_questions() {
    std::ifstream f(DEVMSG_FILE);
    if (!f.is_open()) return;
    try {
        nlohmann::json j; f >> j;
        std::lock_guard<std::mutex> lk(data_mutex);
        dev_questions.clear();
        for (auto& v : j.value("questions", nlohmann::json::array())) {
            DevQuestion q;
            q.id          = v.value("id", (uint64_t)0);
            q.uid         = v.value("uid", (uint64_t)0);
            q.name        = v.value("name", std::string());
            q.source      = v.value("source", std::string());
            q.asked_at    = v.value("asked_at", (int64_t)0);
            q.question    = v.value("question", std::string());
            q.answered_at = v.value("answered_at", (int64_t)0);
            q.answer      = v.value("answer", std::string());
            if (q.id) dev_questions[q.id] = q;
        }
        dev_question_next_id = j.value("next_id", (uint64_t)1);
        for (auto& [id, q] : dev_questions) if (id >= dev_question_next_id) dev_question_next_id = id + 1;
    } catch (...) {}
}

// 一律用台灣時間顯示（伺服器在哪個時區都一樣）
static std::string devmsg_time_str(int64_t t) {
    time_t tw = (time_t)(t + 8 * 3600);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &tw);
#else
    gmtime_r(&tw, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tm);
    return buf;
}

// UTF-8 字數（Discord 的長度限制是算字數，不是位元組）
static size_t devmsg_u8_len(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) n++;
    return n;
}
// 取前 max_chars 個字，被截掉的話補「…」
static std::string devmsg_u8_cut(const std::string& s, size_t max_chars) {
    if (devmsg_u8_len(s) <= max_chars) return s;
    size_t n = 0, i = 0;
    for (; i < s.size(); i++) {
        if (((unsigned char)s[i] & 0xC0) != 0x80) { if (n == max_chars - 1) break; n++; }
    }
    return s.substr(0, i) + "…";
}

static uint64_t devmsg_owner_id() {
    if (cfg.notify_user_id.empty()) return 0;
    try { return std::stoull(cfg.notify_user_id); } catch (...) { return 0; }
}

static std::string devmsg_form_text(const dpp::form_submit_t& ev) {
    std::string input;
    for (auto& row : ev.components) {
        if (std::holds_alternative<std::string>(row.value)) input = std::get<std::string>(row.value);
        for (auto& sub : row.components)
            if (std::holds_alternative<std::string>(sub.value)) input = std::get<std::string>(sub.value);
    }
    return input;
}

// 給開發者看的那則私訊（回覆後會改成「已回覆」版本，按鈕拿掉）
static dpp::message devmsg_owner_msg(const DevQuestion& q) {
    dpp::embed e;
    e.set_color(q.answered_at ? 0x2ECC71 : 0xE91E63)
     .set_title(std::string(q.answered_at ? "✅ 已回覆" : "💌 玩家提問") + "　#" + std::to_string(q.id))
     .add_field("提問者", q.name + "（<@" + std::to_string(q.uid) + ">）\n-# " + std::to_string(q.uid) + "・" + q.source, false)
     .add_field("提問時間", devmsg_time_str(q.asked_at), false)
     .add_field("提問內容", q.question, false);
    if (q.answered_at) {
        e.add_field("回答時間", devmsg_time_str(q.answered_at), false)
         .add_field("回答內容", q.answer, false);
    }
    dpp::message m;
    m.add_embed(e);
    if (!q.answered_at) {
        m.add_component(dpp::component().add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("✏️ 回覆").set_style(dpp::cos_primary)
            .set_id("devmsg_reply_" + std::to_string(q.id))));
    }
    return m;
}

// ─── 贊助 ─────────────────────────────────────────────────────────────────
// 大廳第四排按鈕 → 顯示贊助用轉帳 QR code 大圖 + 提醒文字，純資訊展示，沒有任何遊戲內效果。
static dpp::message make_donate_msg() {
    dpp::message msg;
    msg.set_flags(dpp::m_ephemeral);
    dpp::embed e;
    e.set_color(0x00635A).set_title("💰 贊助開發者");
    e.set_description(
        "*請注意：僅為單純贊助，不會影響到任何遊戲進度\n"
        "*與米米機器人不同，不保證使用年限、不保證更新頻率\n"
        "*贊助量力而為，切勿影響正常生活\n"
        "*我有點想換電腦跟租雲端伺服器了\n"
        "*加減補一點電腦 AI 電費，給一塊謝天謝地，給十塊你是我爹");
    std::string img = attach_local_image(msg, "assets/misc/donate_qr.png");
    if (!img.empty()) e.set_image(img);
    msg.add_embed(e);
    return msg;
}

// 大廳按鈕／開發者私訊上的回覆按鈕。處理到了回傳 true
static bool devmsg_handle_button(const dpp::button_click_t& ev) {
    const std::string& cid = ev.custom_id;
    dpp::snowflake uid = ev.command.get_issuing_user().id;

    if (cid.rfind("donate_open_", 0) == 0) {
        ev.reply(dpp::ir_channel_message_with_source, cm(make_donate_msg()));
        return true;
    }

    if (cid.rfind("devmsg_open_", 0) == 0) {
        dpp::interaction_modal_response modal("devmsg_ask", "💌 想跟開發者說的話");
        modal.add_component(dpp::component()
            .set_type(dpp::cot_text)
            .set_label(DEVMSG_INTRO)
            .set_id("devmsg_q")
            .set_min_length(2).set_max_length((uint32_t)DEVMSG_MAX_LEN)
            .set_placeholder("在這裡輸入你想說的話")
            .set_required(true).set_text_style(dpp::text_paragraph));
        ev.dialog(modal);
        return true;
    }

    if (cid.rfind("devmsg_reply_", 0) == 0) {
        if ((uint64_t)uid != devmsg_owner_id()) {
            ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 只有開發者可以回覆").set_flags(dpp::m_ephemeral)));
            return true;
        }
        uint64_t qid = 0;
        try { qid = std::stoull(cid.substr(13)); } catch (...) { return true; }
        DevQuestion q;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto it = dev_questions.find(qid);
            if (it == dev_questions.end()) {
                ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 找不到這則提問").set_flags(dpp::m_ephemeral)));
                return true;
            }
            q = it->second;
        }
        if (q.answered_at) {
            ev.reply(dpp::ir_update_message, cm(devmsg_owner_msg(q)));
            return true;
        }
        std::string title = devmsg_u8_cut("回覆給 " + q.name, 45);
        std::string ph = devmsg_u8_cut(q.question, 100);
        dpp::interaction_modal_response modal("devmsg_ans_" + std::to_string(qid), title);
        modal.add_component(dpp::component()
            .set_type(dpp::cot_text)
            .set_label("回答內容")
            .set_id("devmsg_a")
            .set_min_length(1).set_max_length((uint32_t)DEVMSG_MAX_LEN)
            .set_placeholder(ph)
            .set_required(true).set_text_style(dpp::text_paragraph));
        ev.dialog(modal);
        return true;
    }
    return false;
}

// 玩家送出提問／開發者送出回覆。處理到了回傳 true
static bool devmsg_handle_form(const dpp::form_submit_t& ev) {
    const std::string& cid = ev.custom_id;
    const dpp::user& user = ev.command.get_issuing_user();
    dpp::snowflake uid = user.id;

    if (cid == "devmsg_ask") {
        std::string text = devmsg_form_text(ev);
        if (text.empty()) {
            ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 內容不能是空的").set_flags(dpp::m_ephemeral)));
            return true;
        }
        uint64_t owner = devmsg_owner_id();
        if (!owner) {
            ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 目前無法聯絡開發者").set_flags(dpp::m_ephemeral)));
            return true;
        }
        int64_t now = (int64_t)time(nullptr);
        DevQuestion q;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto lit = dev_question_last_ask.find((uint64_t)uid);
            if (lit != dev_question_last_ask.end() && now - lit->second < DEVMSG_COOLDOWN_SEC) {
                int64_t wait = DEVMSG_COOLDOWN_SEC - (now - lit->second);
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("⏳ 送太快了，請 " + std::to_string(wait) + " 秒後再送").set_flags(dpp::m_ephemeral)));
                return true;
            }
            dev_question_last_ask[(uint64_t)uid] = now;
            q.id = dev_question_next_id++;
            q.uid = (uint64_t)uid;
            std::string nick = ev.command.member.get_nickname();
            q.name = !nick.empty() ? nick : (!user.global_name.empty() ? user.global_name : user.username);
            if (ev.command.guild_id) {
                const dpp::guild* g = dpp::find_guild(ev.command.guild_id);
                q.source = g ? g->name : std::to_string((uint64_t)ev.command.guild_id);
            } else {
                q.source = "私訊";
            }
            q.asked_at = now;
            q.question = text;
            dev_questions[q.id] = q;
        }
        save_dev_questions();
        g_bot->direct_message_create(cm(owner), cm(devmsg_owner_msg(q)));
        ev.reply(dpp::ir_channel_message_with_source,
            cm(dpp::message("✅ 已經送給開發者了！開發者若是有意願將會回答，回答會用私訊傳給你。").set_flags(dpp::m_ephemeral)));
        return true;
    }

    if (cid.rfind("devmsg_ans_", 0) == 0) {
        if ((uint64_t)uid != devmsg_owner_id()) {
            ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 只有開發者可以回覆").set_flags(dpp::m_ephemeral)));
            return true;
        }
        uint64_t qid = 0;
        try { qid = std::stoull(cid.substr(11)); } catch (...) { return true; }
        std::string text = devmsg_form_text(ev);
        DevQuestion q;
        bool already = false, missing = false;
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto it = dev_questions.find(qid);
            if (it == dev_questions.end()) missing = true;
            else if (it->second.answered_at) { already = true; q = it->second; }
            else {
                it->second.answered_at = (int64_t)time(nullptr);
                it->second.answer = text;
                q = it->second;
            }
        }
        if (missing) {
            ev.reply(dpp::ir_channel_message_with_source, cm(dpp::message("❌ 找不到這則提問").set_flags(dpp::m_ephemeral)));
            return true;
        }
        if (already) {
            ev.reply(dpp::ir_update_message, cm(devmsg_owner_msg(q)));
            return true;
        }
        save_dev_questions();

        dpp::embed e;
        e.set_color(0x5865F2).set_title("💌 開發者的回覆")
         .add_field("你的提問（" + devmsg_time_str(q.asked_at) + "）", q.question, false)
         .add_field("回答時間", devmsg_time_str(q.answered_at), false)
         .add_field("回答內容", q.answer, false);
        dpp::message pm; pm.add_embed(e);
        uint64_t owner = devmsg_owner_id();
        uint64_t qid_copy = q.id;
        g_bot->direct_message_create(cm(q.uid), cm(pm), [owner, qid_copy](const dpp::confirmation_callback_t& cb) {
            if (!cb.is_error()) return;
            g_bot->direct_message_create(cm(owner), cm(dpp::message(
                "⚠️ 提問 #" + std::to_string(qid_copy) + " 的回覆私訊不出去（玩家可能關閉了私訊），回答內容已存檔。")));
        });
        ev.reply(dpp::ir_update_message, cm(devmsg_owner_msg(q)));
        return true;
    }
    return false;
}
