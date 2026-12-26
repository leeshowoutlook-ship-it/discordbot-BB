#include "types.h"
#include "chips.h"
#include "blackjack.h"
#include "handler_decls.h"

// ─── !21 / /21 共用：開局邏輯 ────────────────────────────────────────────────

struct BJStartResult { BJGame game; std::string status; bool resumed = false; };

static BJStartResult bj_start_game(dpp::snowflake uid, dpp::snowflake ch, int64_t bet,
                                    const std::string& avatar, const std::string& uname)
{
    // 已經有一場「還在進行中」的 21 點：不要砍掉重開（砍掉的話那把下注就憑空消失了），
    // 直接把那一場現況回傳，讓呼叫端導向過去即可，不扣新的注、也不開新局。
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto it = user_bj.find(uid);
        if (it != user_bj.end()) {
            auto git = bj_games.find(it->second);
            if (git != bj_games.end() && !git->second.game_over) {
                return {git->second, "⚠️ 你已有進行中的 21 點，已為你導向該局！", true};
            }
        }
    }

    // Kill any existing（已結束或殘留的）game for this player
    BJGame old_g; bool had_old = false;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto it = user_bj.find(uid);
        if (it != user_bj.end()) {
            auto git = bj_games.find(it->second);
            if (git != bj_games.end()) { old_g = git->second; had_old = true; }
            bj_games.erase(it->second); user_bj.erase(it);
        }
    }
    if (had_old) bj_disable_old_msg(*g_bot, old_g);

    add_chips(uid, -bet);
    BJGame g = start_bj(uid, ch, bet, avatar, uname);

    std::string status;
    if (is_blackjack(g.main_hand.cards)) {
        bool dbj = is_blackjack(g.dealer_cards);
        g.game_over = true;
        if (dbj) {
            add_chips(uid, bet);
            status = "雙 BJ — 平局！";
            { std::lock_guard<std::mutex> lk(data_mutex); bj_stats_data[uid].pushes++; }
        } else {
            int64_t win = (int64_t)(bet * 1.5);
            add_chips(uid, bet + win);
            status = "🌟 Blackjack！贏得 **" + std::to_string(win) + "** 碼！";
            { std::lock_guard<std::mutex> lk(data_mutex); bj_stats_data[uid].wins++; bj_stats_data[uid].profit += win; }
        }
        save_bjstats();
    }
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        uint64_t gid = g.id;
        bj_games[gid] = g;
        user_bj[uid]  = gid;
    }
    save_bj_games();
    return {g, status};
}

// 已有進行中的 21 點時，直接把那場現況回傳，不要再驗證新的下注金額
static bool bj_resume_if_active(dpp::snowflake uid, dpp::message& out) {
    std::lock_guard<std::mutex> lk(data_mutex);
    auto it = user_bj.find(uid);
    if (it == user_bj.end()) return false;
    auto git = bj_games.find(it->second);
    if (git == bj_games.end() || git->second.game_over) return false;
    out = make_bj_msg(git->second, "⚠️ 你已有進行中的 21 點，已為你導向該局！");
    return true;
}

// ─── !21 訊息指令 ────────────────────────────────────────────────────────────

void handle_bj_message(const dpp::message_create_t& ev, const std::string& content,
                        dpp::snowflake uid, dpp::snowflake ch)
{
    {
        dpp::message resume_msg;
        if (bj_resume_if_active(uid, resume_msg)) {
            resume_msg.set_reference(ev.msg.id); resume_msg.channel_id = ch;
            g_bot->message_create(cm(resume_msg)); return;
        }
    }
    std::string rest = content.size() > 4 ? content.substr(4) : "";
    std::string rest_lo = rest; for (auto& c2 : rest_lo) c2 = (char)std::tolower((unsigned char)c2);
    bool is_all = (rest_lo == "all");
    int64_t bet = is_all ? get_chips(uid) : (rest.empty() ? 0 : std::atoll(rest.c_str()));

    {
        BetRoomCheck r = resolve_bet_room(uid, ch, bet);
        if (r != BetRoomCheck::OK) {
            dpp::message m; m.set_content(bet_room_check_msg(r, "用法：`!21 <籌碼量>`  例：`!21 100` 或 `!21 ALL`"));
            m.set_reference(ev.msg.id); m.channel_id = ch; g_bot->message_create(cm(m)); return;
        }
    }
    int64_t bal = get_chips(uid);
    if (bal < bet) {
        dpp::embed e; e.set_title("❌  籌碼不足").set_color(0xE74C3C);
        e.set_description("你持有 **" + std::to_string(bal) + "** 碼，無法下注 **" + std::to_string(bet) + "** 碼。");
        dpp::message m; m.add_embed(e);
        m.set_reference(ev.msg.id); m.channel_id = ch;
        g_bot->message_create(cm(m)); return;
    }

    auto [g, status, resumed] = bj_start_game(uid, ch, bet, ev.msg.author.get_avatar_url(), ev.msg.author.username);
    dpp::message bj_msg = make_bj_msg(g, status);
    bj_msg.set_reference(ev.msg.id); bj_msg.channel_id = ch;
    if (resumed) { g_bot->message_create(cm(bj_msg)); return; } // 導向既有的那場，不是新開的局，不用更新 msg_id
    g_bot->message_create(cm(bj_msg), [uid, gid = g.id](const dpp::confirmation_callback_t& cb) {
        if (!cb.is_error()) {
            auto& m = std::get<dpp::message>(cb.value);
            { std::lock_guard<std::mutex> lk(data_mutex);
              auto it = bj_games.find(gid);
              if (it != bj_games.end()) it->second.msg_id = m.id; }
            save_bj_games();
        }
    });
}

// ─── BJ 按鈕 ─────────────────────────────────────────────────────────────────

void handle_bj_button(const dpp::button_click_t& ev)
{
    const std::string& cid = ev.custom_id;
    dpp::snowflake uid = ev.command.get_issuing_user().id;

    // ── 再來一局 ─────────────────────────────────────────────────────────────
    if (cid.rfind("bj_again_", 0) == 0) {
        std::string rest = cid.substr(9);
        size_t sep = rest.find('_');
        if (sep == std::string::npos) return;
        dpp::snowflake orig_uid(std::stoull(rest.substr(0, sep)));
        std::string bet_s = rest.substr(sep + 1);
        bool all_in = (bet_s == "all");
        if (uid != orig_uid) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 不是你的遊戲！").set_flags(dpp::m_ephemeral))); return;
        }
        int64_t bet = all_in ? get_chips(uid) : std::stoll(bet_s);
        if (bet <= 0) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message(all_in ? "❌ 籌碼不足，沒有籌碼不能 ALL！" : "❌ 無效下注！").set_flags(dpp::m_ephemeral))); return;
        }
        {
            BetRoomCheck r = resolve_bet_room(uid, ev.command.channel_id, bet);
            if (r != BetRoomCheck::OK) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message(bet_room_check_msg(r, "")).set_flags(dpp::m_ephemeral))); return;
            }
            if (get_chips(uid) < bet) {
                ev.reply(dpp::ir_channel_message_with_source,
                    cm(dpp::message("❌ 籌碼不足 " + std::to_string(bet) + " 碼！").set_flags(dpp::m_ephemeral))); return;
            }
        }
        const dpp::user& u = ev.command.get_issuing_user();
        auto [g, status, resumed] = bj_start_game(uid, ev.command.channel_id, bet, u.get_avatar_url(), u.username);
        (void)resumed; // 理論上這裡不會發生（舊局在 game_over 時已被清掉），保留只是為了讓回傳值照常導向現況
        ev.reply(dpp::ir_channel_message_with_source, cm(make_bj_msg(g, status)));
        ev.get_original_response([uid, gid = g.id](const dpp::confirmation_callback_t& cb) {
            if (!cb.is_error()) {
                auto& m = std::get<dpp::message>(cb.value);
                { std::lock_guard<std::mutex> lk(data_mutex);
                  auto it = bj_games.find(gid);
                  if (it != bj_games.end()) it->second.msg_id = m.id;
                  msg_owner[m.id] = uid; }
                save_bj_games();
            }
        });
        return;
    }

    // ── 遊戲操作（要牌/停牌/加倍/分牌）──────────────────────────────────────
    if (cid.rfind("bj_", 0) == 0) {
        size_t p1 = cid.find('_', 3);
        if (p1 == std::string::npos) return;
        std::string action = cid.substr(3, p1 - 3);
        uint64_t gid = std::stoull(cid.substr(p1 + 1));
        int check = 0; // 0=ok 1=not_found 2=not_owner
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto it = bj_games.find(gid);
            if (it == bj_games.end()) check = 1;
            else if (it->second.user_id != uid) check = 2;
        }
        // reply（網路呼叫）移到鎖外，避免持有 data_mutex 期間卡住其他人的操作
        if (check == 1) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("⚠️ 遊戲已結束。").set_flags(dpp::m_ephemeral))); return;
        }
        if (check == 2) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message("❌ 這不是你的遊戲！").set_flags(dpp::m_ephemeral))); return;
        }
        // 先 ack 避免 Discord 3 秒 timeout（存檔 I/O 可能耗時）
        ev.reply(dpp::ir_deferred_update_message, cm(dpp::message()));
        dpp::message updated = handle_bj_button(action, gid, uid);
        if (updated.embeds.empty()) {
            ev.edit_original_response(cm(dpp::message("⚠️ 遊戲不存在。"))); return;
        }
        {
            std::lock_guard<std::mutex> lk(data_mutex);
            auto it = bj_games.find(gid);
            if (it != bj_games.end() && it->second.game_over) {
                user_bj.erase(it->second.user_id);
                bj_games.erase(it);
            }
        }
        ev.edit_original_response(cm(updated));
    }
}

// ─── /21 slash 指令 ──────────────────────────────────────────────────────────

void handle_bj_slash(const dpp::slashcommand_t& ev, const std::string& cmd_name,
                     dpp::snowflake uid, dpp::snowflake ch)
{
    (void)cmd_name;
    {
        dpp::message resume_msg;
        if (bj_resume_if_active(uid, resume_msg)) {
            ev.reply(dpp::ir_channel_message_with_source, cm(resume_msg)); return;
        }
    }
    int64_t bet = 0;
    auto bp = ev.get_parameter("籌碼");
    std::string bet_str = std::holds_alternative<std::string>(bp) ? std::get<std::string>(bp) : "";
    std::string bet_lo = bet_str; for (auto& c2 : bet_lo) c2 = (char)std::tolower((unsigned char)c2);
    bool is_all = (bet_lo == "all");
    bet = is_all ? get_chips(uid) : (bet_str.empty() ? 0 : std::atoll(bet_str.c_str()));

    {
        BetRoomCheck r = resolve_bet_room(uid, ch, bet);
        if (r != BetRoomCheck::OK) {
            ev.reply(dpp::ir_channel_message_with_source,
                cm(dpp::message(bet_room_check_msg(r, "用法：`/21 籌碼:100` 或 `/21 籌碼:ALL`")).set_flags(dpp::m_ephemeral))); return;
        }
    }
    int64_t bal = get_chips(uid);
    if (bal < bet) {
        dpp::embed e; e.set_title("❌  籌碼不足").set_color(0xE74C3C);
        e.set_description("你持有 **" + std::to_string(bal) + "** 碼，無法下注 **" + std::to_string(bet) + "** 碼。");
        ev.reply(dpp::ir_channel_message_with_source,
            cm(dpp::message().add_embed(e).set_flags(dpp::m_ephemeral))); return;
    }

    const dpp::user& u = ev.command.get_issuing_user();
    auto [g, status, resumed] = bj_start_game(uid, ch, bet, u.get_avatar_url(), u.username);
    (void)resumed; // 已經在上面先檢查過進行中的局了，這裡實際上不會是 true
    ev.reply(dpp::ir_channel_message_with_source, cm(make_bj_msg(g, status)));
    ev.get_original_response([uid, gid = g.id](const dpp::confirmation_callback_t& cb) {
        if (!cb.is_error()) {
            auto& m = std::get<dpp::message>(cb.value);
            { std::lock_guard<std::mutex> lk(data_mutex);
              auto it = bj_games.find(gid);
              if (it != bj_games.end()) it->second.msg_id = m.id; }
            save_bj_games();
        }
    });
}
