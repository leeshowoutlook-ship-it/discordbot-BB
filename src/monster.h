#pragma once
#include "gacha.h"
#include "pet.h"
#include <random>
#include <string>
#include <vector>
#include <algorithm>

using HuntDropList = std::vector<std::pair<std::string,int>>; // {item_key, count}

// ─── Monster definitions ──────────────────────────────────────────────────────

struct MonsterDef {
    std::string key;
    std::string name;
    std::string difficulty; // "easy"/"normal"/"hard"/"king"
    int         atk;
    int         hp;
    int         def;
    int64_t     first_clear_reward; // chips
    int64_t     daily_min;
    int64_t     daily_max;
    int         drop_chance;  // % to drop an exp item
    std::string image_url;
};

static const std::vector<MonsterDef> MONSTERS = {
    // ── 簡單 ──
    {"easy_1", "練習用木頭人", "easy",  20, 100, 0, 500,  150, 300, 10, "assets/monster/easy_1.png"},
    {"easy_2", "綠水靈",       "easy",  25,  55, 5, 500,  150, 300, 10, "assets/monster/easy_2.png"},
    // ── 普通 ──
    {"norm_1", "黑斧木妖",     "normal",18,  60,15,1000,  350, 500, 10, "assets/monster/norm_1.png"},
    {"norm_2", "惡魔水靈",     "normal",10, 160,10,1000,  350, 500, 10, "assets/monster/norm_2.png"},
    {"norm_3", "小雪球",       "normal",30,  90, 0,1000,  350, 500, 10, "assets/monster/norm_3.png"},
    {"norm_4", "青龍",         "normal",40,  60, 5,1000,  350, 500, 10, "assets/monster/norm_4.png"},
    // ── 困難 ──
    {"hard_1", "咕咕鐘",       "hard",  18, 170, 3,1500,  500, 750, 10, "assets/monster/hard_1.png"},
    {"hard_2", "怨靈女巫",     "hard",  20, 200, 0,1500,  500, 750, 10, "assets/monster/hard_2.png"},
    {"hard_3", "巴洛古",       "hard",  60,  70, 1,1500,  500, 750, 10, "assets/monster/hard_3.png"},
    {"hard_4", "雪毛怪人",     "hard", 120,  30,10,1500,  500, 750, 10, "assets/monster/hard_4.png"},
    // ── 王 ──
    {"king_1", "地獄巴洛谷",   "king",  28, 140, 5,3000,  600,1000, 30, "assets/monster/king_1.png"},
    {"king_2", "噴火龍",       "king",  45, 100, 0,3000,  600,1000, 30, "assets/monster/king_2.png"},
    {"king_3", "天使綠水靈",   "king",  14, 200,10,3000,  600,1000, 30, "assets/monster/king_3.png"},
    {"king_4", "拉圖斯",       "king",  60,  20,25,3000,  600,1000, 30, "assets/monster/king_4.png"},
};

static const MonsterDef* find_monster(const std::string& key) {
    for (auto& m : MONSTERS) if (m.key == key) return &m;
    return nullptr;
}

static std::mt19937& hunt_rng() {
    static std::mt19937 g(std::random_device{}());
    return g;
}

// Exp items that can drop
static const std::vector<std::string> DROP_EXP_ITEMS = {
    "grow_1","grow_2","grow_3","grow_4","grow_5","grow_6"
};
static const std::vector<std::string> DROP_RECOVERY_ITEMS = {
    "recover_depress","recover_injury","recover_muscle","recover_fatigue"
};

// ─── HP bar helper ────────────────────────────────────────────────────────────

static std::string hp_bar(int cur, int max_hp, int len = 10) {
    int filled = (max_hp > 0) ? std::max(0, cur * len / max_hp) : 0;
    filled = std::max(0, std::min(len, filled));
    std::string bar;
    for (int i = 0; i < len; i++) bar += (i < filled) ? "█" : "░";
    return bar + " " + std::to_string(cur) + "/" + std::to_string(max_hp);
}

// ─── Difficulty helpers ───────────────────────────────────────────────────────

static std::string diff_label(const std::string& d) {
    if (d == "easy")   return "⭐ 簡單";
    if (d == "normal") return "⭐⭐ 普通";
    if (d == "hard")   return "⭐⭐⭐ 困難";
    if (d == "king")   return "👑 怪物之王";
    return d;
}

static bool diff_unlocked(dpp::snowflake uid, const std::string& diff) {
    if (diff == "easy") return true;
    std::string prereq;
    if      (diff == "normal") prereq = "easy";
    else if (diff == "hard")   prereq = "normal";
    else if (diff == "king")   prereq = "hard";
    else return false;

    std::lock_guard<std::mutex> lk(data_mutex);
    auto it = hunt_clear_data.find(uid);
    if (it == hunt_clear_data.end()) return false;
    // Check all monsters of prereq difficulty are cleared
    for (auto& m : MONSTERS)
        if (m.difficulty == prereq && !it->second.count(m.key)) return false;
    return true;
}

// ─── Hunt main page ───────────────────────────────────────────────────────────

static dpp::message make_hunt_main_msg(dpp::snowflake uid, const Pet& pet,
                                       const std::string& display_name,
                                       const std::string& avatar_url) {
    std::string uid_s = std::to_string((uint64_t)uid);
    int scrolls = 0;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto it = inventory_data.find(uid);
        if (it != inventory_data.end()) {
            auto sit = it->second.find("hunt_scroll");
            if (sit != it->second.end()) scrolls = sit->second;
        }
    }
    PetStats stats = calc_pet_stats(uid, pet);
    {
        int max_hp = stats.hp;
        std::lock_guard<std::mutex> lk(data_mutex);
        apply_pet_basic_set_bonus(uid, pet, stats.atk, stats.hp, max_hp, stats.def);
    }

    bool has_injured = false;
    for (auto& s : pet.statuses) if (s == "受傷") { has_injured = true; break; }

    std::string content = "## ⚔️ 怪物狩獵\n";
    if (has_injured)    content += "⚠️ 你的寵物**受傷**了，無法進行狩獵！\n請使用「高級傷藥」恢復後再來。\n";
    else if (pet.stage == 0) content += "❌ 需要已進化的寵物才能進行狩獵！\n";
    else                content += "選擇難度開始狩獵！\n";
    content += "\n📜 狩獵卷剩餘：**" + std::to_string(scrolls) + "** 張";
    if (pet.stage > 0)
        content += "　⚔️ 攻擊力：**" + std::to_string(stats.atk) + "**　❤️ 生命值：**" + std::to_string(stats.hp) + "**";
    content += "\n\n-# 👤 " + display_name;

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xC0, 0x39, 0x2B));
    container.add_component_v2(v2_section(content, avatar_url));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    bool can_hunt = !has_injured && pet.stage > 0 && scrolls > 0;
    dpp::component row; row.set_type(dpp::cot_action_row);
    for (auto& [lbl, diff] : std::vector<std::pair<std::string,std::string>>{
            {"⭐ 簡單","easy"},{"⭐⭐ 普通","normal"},
            {"⭐⭐⭐ 困難","hard"},{"👑 怪物之王","king"}}) {
        bool unlocked = diff_unlocked(uid, diff);
        dpp::component b;
        b.set_type(dpp::cot_button).set_label(lbl)
         .set_id("hunt_diff_" + uid_s + "_" + diff)
         .set_style(dpp::cos_primary)
         .set_disabled(!can_hunt || !unlocked);
        row.add_component(b);
    }
    msg.add_component_v2(row);

    dpp::component row2; row2.set_type(dpp::cot_action_row);
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🏘️ 怪物村落").set_id("hunt_village_" + uid_s).set_style(dpp::cos_secondary));
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("⚔️ 組隊遠征").set_id("hunt_team_" + uid_s).set_style(dpp::cos_success));
    msg.add_component_v2(row2);

    dpp::component nav; nav.set_type(dpp::cot_action_row);
    nav.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🏠 大廳").set_id("lobby_main_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(nav);
    return msg;
}

// ─── Difficulty selection (monster list) ─────────────────────────────────────

static dpp::message make_hunt_diff_msg(dpp::snowflake uid, const std::string& diff,
                                       const std::string& display_name,
                                       const std::string& avatar_url) {
    std::string uid_s = std::to_string((uint64_t)uid);
    std::set<std::string> cleared;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto it = hunt_clear_data.find(uid);
        if (it != hunt_clear_data.end()) cleared = it->second;
    }

    std::string content = "## ⚔️ " + diff_label(diff) + " — 選擇怪物\n";
    for (auto& m : MONSTERS) {
        if (m.difficulty != diff) continue;
        bool done = cleared.count(m.key) > 0;
        content += std::string(done ? "✅ " : "🔲 ") + "**" + m.name + "**"
                 + "　ATK:" + std::to_string(m.atk)
                 + " HP:" + std::to_string(m.hp)
                 + " DEF:" + std::to_string(m.def) + "\n";
        content += "　首通：" + std::to_string(m.first_clear_reward) + " 碼";
        content += (done ? " （已首通）" : " ⬅ 首通獎勵");
        content += "　通關：" + std::to_string(m.daily_min) + "~" + std::to_string(m.daily_max) + " 碼\n";
    }
    content += "\n-# 👤 " + display_name;

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xC0, 0x39, 0x2B));
    container.add_component_v2(v2_section(content, avatar_url));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    for (auto& m : MONSTERS) {
        if (m.difficulty != diff) continue;
        row.add_component(dpp::component().set_type(dpp::cot_button).set_label(m.name)
             .set_id("hunt_monster_" + uid_s + "_" + m.key).set_style(dpp::cos_danger));
    }
    msg.add_component_v2(row);

    dpp::component nav_row; nav_row.set_type(dpp::cot_action_row);
    nav_row.add_component(dpp::component().set_type(dpp::cot_button).set_label("↩ 返回")
        .set_id("hunt_main_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(nav_row);
    return msg;
}

// ─── Combat message ───────────────────────────────────────────────────────────

static dpp::message make_combat_msg(const MonsterHuntGame& g,
                                    const std::string& display_name,
                                    const std::string& avatar_url,
                                    bool resumed = false) {
    std::string uid_s = std::to_string((uint64_t)g.uid);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    std::string header;
    if (resumed) header += "⚔️ 目前已有進行中的狩獵，為你導向該場戰鬥！\n\n";
    header += "## ⚔️ 狩獵中：" + g.monster_name + "　回合 " + std::to_string(g.turn) + "\n";

    std::string monster_content = header;
    monster_content += "**👹 " + g.monster_name + "**\n";
    monster_content += "❤️ " + hp_bar(g.monster_hp, g.monster_max_hp) + "\n";
    if (g.atk_down_turns > 0)
        monster_content += "⬇️ 攻擊力削弱中（剩 **" + std::to_string(g.atk_down_turns) + "** 次）\n";

    std::string pet_content = "**🐾 你的寵物**\n";
    pet_content += "❤️ " + hp_bar(g.pet_hp, g.pet_max_hp) + "\n";
    pet_content += "⚔️ 攻擊力 " + std::to_string(g.pet_atk) + "　🛡️ 防禦力 " + std::to_string(g.pet_def) + "\n";
    if (g.orb_key == "EQ_K_VIKING") {
        double r = (g.pet_max_hp > 0) ? (double)g.pet_hp / g.pet_max_hp : 1.0;
        if (r < 0.25)      pet_content += "🔥 **狂暴爆發！** 傷害 ×1.7（HP≤25%）\n";
        else if (r < 0.50) pet_content += "⚡ **憤怒之力！** 傷害 ×1.4（HP≤50%）\n";
    } else if (g.orb_key == "EQ_K_VIKING_TRUE") {
        double r = (g.pet_max_hp > 0) ? (double)g.pet_hp / g.pet_max_hp : 1.0;
        if (r < 0.25)      pet_content += "🔥 **狂暴爆發！** 傷害 ×2.0（HP≤25%）\n";
        else if (r < 0.50) pet_content += "⚡ **憤怒之力！** 傷害 ×1.6（HP≤50%）\n";
    }
    if (!g.log_line.empty()) pet_content += "\n📋 " + g.log_line;
    pet_content += "\n\n-# 👤 " + display_name + "　|　限時 10 分鐘";

    auto* md = find_monster(g.monster_key);
    std::string monster_thumb = (md ? attach_local_image(msg, md->image_url) : "");

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xC0, 0x39, 0x2B));
    container.add_component_v2(v2_section(monster_content, monster_thumb));
    container.add_component_v2(v2_section(pet_content, avatar_url));

    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button).set_label("⚔️ 攻擊")
        .set_id("hunt_atk_" + uid_s).set_style(dpp::cos_primary));
    row.add_component(dpp::component().set_type(dpp::cot_button).set_label("💥 耗費氣力的攻擊")
        .set_id("hunt_pow_" + uid_s).set_style(dpp::cos_danger));
    if (g.orb_key == "EQ_K_BEAR" || g.orb_key == "EQ_K_BEAR_TRUE") {
        row.add_component(dpp::component().set_type(dpp::cot_button).set_label("🛡️ 防禦")
            .set_id("hunt_block_" + uid_s).set_style(dpp::cos_secondary));
    }
    if (g.orb_key == "EQ_K_LIFEGODDESS" || g.orb_key == "EQ_K_LIFEGODDESS_TRUE") {
        int max_uses = (g.orb_key == "EQ_K_LIFEGODDESS_TRUE") ? 4 : 3;
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("💗 生命女神 (" + std::to_string(max_uses - g.lifegoddess_uses) + ")")
            .set_id("hunt_heal_" + uid_s).set_style(dpp::cos_secondary)
            .set_disabled(g.lifegoddess_uses >= max_uses));
    }
    msg.add_component_v2(row);

    dpp::component ref_row; ref_row.set_type(dpp::cot_action_row);
    ref_row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🔄 刷新").set_id("hunt_refresh_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(ref_row);
    return msg;
}

// ─── Process one combat round ─────────────────────────────────────────────────
// 稻荷神加成（套裝額外戰利品＋招財童子的寶珠加倍）。drops 內 [begin, end) 是這場剛骰出的掉落，
// 額外戰利品是把「成長／回復道具、寶珠碎片、未知的星星」依各自的掉落機率比例抽一個。回傳結算畫面用的說明，沒有加成回傳空字串
static std::string inari_apply_hunt_perks(dpp::snowflake uid, HuntDropList& drops, size_t begin,
                                          int growth_w, int shard_w, int shard_lo, int shard_hi, int star_w) {
    InariPerks pk = inari_perks(uid);
    if (pk.extra_pct <= 0 && !pk.dbl) return "";
    static const std::vector<std::string> GROW = {
        "grow_1","grow_2","grow_3","grow_4","grow_5","grow_6",
        "recover_depress","recover_injury","recover_muscle","recover_fatigue"
    };
    static const std::vector<std::string> SHARDS = {
        "orb_shard_speed","orb_shard_athena","orb_shard_bear","orb_shard_viking","orb_shard_wargod"
    };
    std::string note;
    if (pk.extra_pct > 0 && inari_roll_pct(pk.extra_pct)) {
        std::vector<InariExtraEntry> es = {
            {(double)growth_w, [&]{ return inari_random_of(GROW); },   1, 1, "🎁"},
            {(double)shard_w,  [&]{ return inari_random_of(SHARDS); }, shard_lo, shard_hi, "💎"},
            {(double)star_w,   []{ return std::string("star_unknown"); }, 1, 1, "⭐"},
        };
        InariExtraDrop d = inari_pick_extra(es);
        if (d.ok) {
            drops.push_back({d.key, d.cnt});
            note += "🦊 **稻荷神**額外戰利品：" + d.icon + " **" + inari_item_name(d.key) + "** ×" + std::to_string(d.cnt);
        }
    }
    if (pk.dbl) {
        int n = 0;
        for (size_t i = begin; i < drops.size(); i++)
            if (inari_coin_flip()) { drops[i].second *= 2; n++; }
        if (n > 0) note += std::string(note.empty() ? "" : "\n") + "🎎 **招財童子的寶珠**：" + std::to_string(n) + " 項掉落物數量 ×2";
    }
    return note;
}

// Returns true if game ended.
// Fills `win_out` with result and `reward_out` with chips reward.

static bool process_combat(MonsterHuntGame& g, bool power_attack,
                            bool has_muscle_tense,
                            bool& win_out, int64_t& reward_out,
                            HuntDropList& drops_out,
                            bool is_block = false,
                            bool is_battlecry = false,
                            bool is_heal = false) {
    auto randint = [&](int a, int b) {
        return std::uniform_int_distribution<int>(a, b)(hunt_rng());
    };
    static const std::vector<std::string> SHARD_TYPES = {
        "orb_shard_speed","orb_shard_athena","orb_shard_bear","orb_shard_viking","orb_shard_wargod"
    };

    std::string log;

    // ── 雅典娜寶珠：每回合 30% 機率恢復 8 HP ─────────────────────────────────
    if (g.orb_key == "EQ_K_ATHENA" && randint(1, 10) <= 3) {
        int heal = std::min(8, g.pet_max_hp - g.pet_hp);
        if (heal > 0) {
            g.pet_hp += heal;
            log += "💚 雅典娜的祝福！恢復 **" + std::to_string(heal) + "** HP！\n";
        }
    }

    // ── Player attacks ────────────────────────────────────────────────────────
    bool atk_failed = has_muscle_tense && randint(1, 100) <= 30;
    int pet_dmg = 0;
    if (!is_block && !is_battlecry && !is_heal) {
        if (!atk_failed) {
            // 維京寶珠：狂暴被動 — HP 越低傷害越高（加算）；真名維京王拉格納：+60%/+100%
            double viking_bonus = 0.0;
            if (g.orb_key == "EQ_K_VIKING" && g.pet_max_hp > 0) {
                double hp_r = (double)g.pet_hp / g.pet_max_hp;
                if (hp_r < 0.25)      { viking_bonus = 0.7; log += "🔥 **狂暴爆發**！+70%\n"; }
                else if (hp_r < 0.50) { viking_bonus = 0.4; log += "⚡ **憤怒之力**！+40%\n"; }
            } else if (g.orb_key == "EQ_K_VIKING_TRUE" && g.pet_max_hp > 0) {
                double hp_r = (double)g.pet_hp / g.pet_max_hp;
                if (hp_r < 0.25)      { viking_bonus = 1.0; log += "🔥 **狂暴爆發**！+100%\n"; }
                else if (hp_r < 0.50) { viking_bonus = 0.6; log += "⚡ **憤怒之力**！+60%\n"; }
            }
            // 龍血戒：一進入戰鬥即持續狂暴（無HP門檻），攻擊力+100%（加算），代價是受到傷害+50%（在受擊處理）
            if (g.ring_key == "EQ_R_DRAGONBLOOD") {
                viking_bonus += 1.0;
                log += "🩸 **龍血戒狂暴**！+100%\n";
            }
            // BB博物館限定：觀觀遺失的胖次 — 本場戰鬥第一次攻擊 +5 攻擊力
            int effective_pet_atk = g.pet_atk;
            if (!g.underwear_first_atk_used) {
                std::lock_guard<std::mutex> lk(data_mutex);
                auto wi = inventory_data.find(g.uid);
                if (wi != inventory_data.end() && wi->second.count("col_bb_lost_underwear") && wi->second.at("col_bb_lost_underwear") > 0) {
                    effective_pet_atk += 5;
                    log += "🩲 **胖次加持**！首次攻擊 +5 攻擊力\n";
                }
                g.underwear_first_atk_used = true;
            }
            // 赫耳墨斯套裝＋江湖套裝：raw_base（尚未套用爆擊/赫耳墨斯）拆成1或2下獨立結算，
            // 每下各自骰爆擊、各自扣防禦。赫耳墨斯的攻擊力-40%是套用在最終raw上的獨立乘區，
            // 不併入 viking_bonus 加算池，不會被維京疊乘放大
            auto resolve_hits = [&](int raw_base) -> std::vector<std::pair<int,bool>> {
                int hits = 1;
                if (g.pet_hermes_double_pct > 0 && randint(1, 100) <= g.pet_hermes_double_pct) hits = 2;
                std::vector<std::pair<int,bool>> results;
                for (int i = 0; i < hits; i++) {
                    int raw = raw_base;
                    if (g.pet_hermes_atk_pct != 100) raw = raw * g.pet_hermes_atk_pct / 100;
                    bool crit_i = g.pet_crit > 0 && randint(1, 100) <= g.pet_crit;
                    if (crit_i) raw = raw * (200 + g.pet_hermes_crit_dmg_pct) / 100;
                    results.push_back({std::max(0, raw - g.monster_def), crit_i});
                }
                return results;
            };
            std::vector<std::pair<int,bool>> hit_results;
            if (power_attack) {
                double mult = 0.1 + std::uniform_real_distribution<double>(0.0, 1.9)(hunt_rng());
                int raw_base = (int)(effective_pet_atk * (mult + viking_bonus));
                hit_results = resolve_hits(raw_base);
            } else {
                int raw_base = (int)(effective_pet_atk * (1.0 + viking_bonus));
                hit_results = resolve_hits(raw_base);
            }
            pet_dmg = 0;
            for (size_t i = 0; i < hit_results.size(); i++) {
                int d = hit_results[i].first; pet_dmg += d;
                std::string tag = hit_results.size() == 2 ? (i == 0 ? "（第一擊）" : "（第二擊）") : "";
                if (i > 0) log += "\n";
                if (power_attack) log += "💥 氣力攻擊對 **" + g.monster_name + "** 造成 **" + std::to_string(d) + "** 傷害" + tag + "！";
                else              log += "⚔️ 攻擊對 **" + g.monster_name + "** 造成 **" + std::to_string(d) + "** 傷害" + tag + "！";
                if (hit_results[i].second) log += " 🗡️**爆擊！**";
            }
            if (hit_results.size() == 2) log += "\n⚡**赫耳墨斯雙擊！**";
            g.monster_hp -= pet_dmg;
            // 大蛇丸靈魂寶珠：攻擊命中時給怪物劇毒debuff（10%自身攻擊力，持續5回合，重新命中直接覆蓋不疊加）
            if (g.orb_key == "EQ_K_SNAKE" && pet_dmg > 0) {
                g.poison_turns = 5;
                g.poison_dmg = std::max(1, (int)(effective_pet_atk * 0.10));
                log += " 🐍（劇毒附著！）";
            }
            // 暗黑龍王寶珠：攻擊後回復傷害的 1/10（最多 10 HP）
            if (g.orb_key == "EQ_K_DARKDRAGON" && pet_dmg > 0) {
                int heal = std::min(pet_dmg / 10, 10);
                if (heal > 0) {
                    g.pet_hp = std::min(g.pet_hp + heal, g.pet_max_hp);
                    log += " 🌑（+" + std::to_string(heal) + " HP）";
                }
            }
            // 綠水靈洞窟限定：李秀的金箍棒 — 1% 機率攻擊時額外多打一下
            {
                bool has_staff = false;
                { std::lock_guard<std::mutex> lk(data_mutex);
                  auto wi = inventory_data.find(g.uid);
                  has_staff = wi != inventory_data.end() && wi->second.count("col_golden_staff") && wi->second.at("col_golden_staff") > 0;
                }
                if (has_staff && randint(1, 100) <= 1) {
                    int extra_dmg = std::max(0, (int)(effective_pet_atk * (1.0 + viking_bonus)) - g.monster_def);
                    g.monster_hp -= extra_dmg;
                    log += "\n🥢 **金箍棒**！額外多打一下，追加 **" + std::to_string(extra_dmg) + "** 傷害！";
                }
            }
        } else {
            log += "😓 **肌肉緊繃**！攻擊失敗了！";
        }
    } else if (is_block) {
        g.atk_down_turns = 2;
        g.atk_down_pct = (g.orb_key == "EQ_K_BEAR_TRUE") ? 75 : 60;
        log += "🛡️ **防禦！** 怪物下兩次攻擊降低 **" + std::to_string(g.atk_down_pct) + "%**！";
    } else if (is_heal) {
        g.lifegoddess_uses++;
        double heal_pct = (g.orb_key == "EQ_K_LIFEGODDESS_TRUE") ? 0.25 : 0.2;
        int heal = std::min((int)std::ceil(g.pet_max_hp * heal_pct), g.pet_max_hp - g.pet_hp);
        if (heal > 0) {
            g.pet_hp += heal;
            log += "💗 **生命女神的祝福！** 回復 **" + std::to_string(heal) + "** HP！";
        } else {
            log += "💗 **生命女神的祝福！** HP已滿，未回復。";
        }
    }

    // 大蛇丸靈魂寶珠：劇毒debuff每回合造成傷害（不論這回合做什麼動作都會跳）
    if (g.poison_turns > 0 && g.monster_hp > 0) {
        g.monster_hp -= g.poison_dmg;
        g.poison_turns--;
        log += "\n🐍 劇毒發作，對 **" + g.monster_name + "** 造成 **" + std::to_string(g.poison_dmg) + "** 傷害！";
    }

    if (g.monster_hp <= 0) {
        g.monster_hp = 0;
        win_out = true;
        const MonsterDef* md = find_monster(g.monster_key);
        if (md) reward_out = randint((int)md->daily_min, (int)md->daily_max);
        // BB自然博物館中級套組：狩獵／王團獎勵籌碼 +3%
        { std::lock_guard<std::mutex> lk(data_mutex);
          if (col_set_bb_mid(g.uid)) reward_out = (int64_t)std::ceil(reward_out * 1.03); }
        // 各掉落獨立判定
        size_t drop_begin = drops_out.size();
        // 成長道具 / 回復道具共用機率，各半機率
        if (md && randint(1, 100) <= md->drop_chance) {
            static const std::vector<std::string> ALL_HUNT_DROPS = {
                "grow_1","grow_2","grow_3","grow_4","grow_5","grow_6",
                "recover_depress","recover_injury","recover_muscle","recover_fatigue"
            };
            drops_out.push_back({ALL_HUNT_DROPS[randint(0,(int)ALL_HUNT_DROPS.size()-1)], 1});
        }
        // 寶珠碎片 — 王級 30% 掉 1-3 片，一般怪 10% 掉 1 片
        {
            bool is_king = md && md->difficulty == "king";
            if (randint(1, 100) <= (is_king ? 30 : 10))
                drops_out.push_back({SHARD_TYPES[randint(0,(int)SHARD_TYPES.size()-1)],
                                     is_king ? randint(1, 3) : 1});
        }
        // 未知的星星 5%
        if (randint(1, 100) <= 5)
            drops_out.push_back({"star_unknown", 1});
        { bool is_king2 = md && md->difficulty == "king";
          g.inari_note = inari_apply_hunt_perks(g.uid, drops_out, drop_begin, md ? (int)md->drop_chance : 0,
                                                is_king2 ? 30 : 10, 1, is_king2 ? 3 : 1, 5); }
        g.log_line = log + "\n🎉 **怪物倒下了！勝利！**";
        return true;
    }

    // ── Monster attacks ───────────────────────────────────────────────────────
    int effective_mon_atk = g.monster_atk;
    bool debuff_active = g.atk_down_turns > 0;
    if (debuff_active) {
        effective_mon_atk = (int)(effective_mon_atk * (100 - g.atk_down_pct) / 100.0); // 巨山狂熊60%／真名熊王貝奧武夫75%
        g.atk_down_turns--;
    }
    // BB博物館限定：Sian的隱形斗篷 — 1% 機率完全閃避怪物攻擊
    bool dodged = false;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto wi = inventory_data.find(g.uid);
        if (wi != inventory_data.end() && wi->second.count("col_bb_sian_cloak") && wi->second.at("col_bb_sian_cloak") > 0)
            dodged = (randint(1, 100) <= 1);
    }
    int mon_dmg = dodged ? 0 : std::max(0, effective_mon_atk - g.pet_def);
    bool dragonblood_berserk = (!dodged && g.ring_key == "EQ_R_DRAGONBLOOD");
    if (dragonblood_berserk) mon_dmg = (int)(mon_dmg * 1.5);
    g.pet_hp -= mon_dmg;
    if (dodged) {
        log += "　💨 **完全閃避了怪物攻擊！**（隱形斗篷）";
    } else {
        log += "　👹 **" + g.monster_name + "** 反擊造成 **" + std::to_string(mon_dmg) + "** 傷害！";
        if (debuff_active) log += "（削弱-" + std::to_string(g.atk_down_pct) + "%）";
        if (dragonblood_berserk) log += "（龍血戒狂暴：受到傷害+50%）";
        // 綠水靈洞窟限定：貓哥的眼淚 — 受到傷害時 5% 機率恢復 5 點血量
        if (g.pet_hp > 0) {
            bool has_tears = false;
            { std::lock_guard<std::mutex> lk(data_mutex);
              auto wi = inventory_data.find(g.uid);
              has_tears = wi != inventory_data.end() && wi->second.count("col_cat_tears") && wi->second.at("col_cat_tears") > 0;
            }
            if (has_tears && randint(1, 100) <= 5) {
                int heal = std::min(5, g.pet_max_hp - g.pet_hp);
                if (heal > 0) { g.pet_hp += heal; log += " 💧（貓哥的眼淚：恢復" + std::to_string(heal) + "HP）"; }
            }
        }
    }

    // 拉圖斯寶珠：HP≤20% 回復至 50%（每場一次）
    if (g.pet_hp > 0 && g.orb_key == "EQ_K_LATUS" && !g.latus_orb_triggered && g.pet_hp <= g.pet_max_hp / 5) {
        g.latus_orb_triggered = true;
        g.pet_hp = g.pet_max_hp / 2;
        log += " 🔶（拉圖斯寶珠發動！回復至50%）";
    }

    if (g.pet_hp <= 0) {
        g.pet_hp = 0;
        win_out = false;
        g.log_line = log + "\n💀 **寵物倒下了！失敗！**";
        return true;
    }

    g.log_line = log;
    g.turn++;
    return false;
}

// ─── Combat end embed ─────────────────────────────────────────────────────────

static dpp::message make_combat_end_msg(bool win, const MonsterHuntGame& g,
                                        int64_t reward, bool first_clear,
                                        const HuntDropList& drops,
                                        const std::string& display_name,
                                        const std::string& avatar_url) {
    std::string uid_s = std::to_string((uint64_t)g.uid);
    uint32_t accent = win ? dpp::utility::rgb(0x2E, 0xCC, 0x71) : dpp::utility::rgb(0xE7, 0x4C, 0x3C);
    std::string content;
    if (win) {
        content = "## 🎉 狩獵成功！\n你擊敗了 **" + g.monster_name + "**！\n";
        if (first_clear) content += "⭐ **首次通關！額外獎勵！**\n";
        content += "💰 獲得 **" + std::to_string(reward) + "** 籌碼！";
        for (auto& [key, cnt] : drops) {
            std::string nm = key;
            for (auto& vi : VIRTUAL_ITEMS) if (vi.key == key) { nm = vi.name; break; }
            std::string icon = key.find("shard") != std::string::npos ? "💎"
                             : key == "star_unknown" ? "⭐" : "🎁";
            content += "\n" + icon + " 掉落：**" + nm + "** ×" + std::to_string(cnt) + "！";
        }
        if (!g.inari_note.empty()) content += "\n" + g.inari_note;
    } else {
        content = "## 💀 狩獵失敗\n**" + g.monster_name + "** 打倒了你的寵物...\n"
                  "💔 寵物獲得了「**受傷**」狀態，需要高級傷藥才能再次狩獵。";
    }
    content += "\n\n-# 👤 " + display_name;

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(accent);
    container.add_component_v2(v2_section(content, avatar_url));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button).set_label("↩ 返回狩獵頁面")
        .set_id("hunt_main_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// ─── Village definitions ──────────────────────────────────────────────────────

struct VillageSpiritDef { std::string name; int hp; int atk; int def; int count; };
struct VillageGroupDef {
    std::string key, name, description;
    std::vector<VillageSpiritDef> spirit_types;
    int64_t first_clear_reward, daily_min, daily_max;
    int drop_chance;
    std::string image_url;
};

static const std::vector<VillageGroupDef> VILLAGE_GROUPS = {
    {"water_spirits", "綠水靈們",
     "五隻綠水靈一齊出現！全體同時反擊，消滅越多傷害越低。建議使用高防禦裝備。",
     {{"嫩芽水靈",30,8,0,2},{"水靈衛兵",50,10,3,2},{"水靈首領",70,15,5,1}},
     3000, 600, 1000, 30,
     "assets/monster/village_water_spirits.png"},
    {"mushroom_village", "菇菇村落",
     "四隻菇菇佔據村落！防禦力高，消滅越多反擊傷害越低。建議使用高攻擊力裝備。",
     {{"胖菇菇",30,6,8,2},{"毒菇衛兵",60,9,13,1},{"菇菇族長",80,12,15,1}},
     3000, 700, 1200, 30,
     "assets/monster/village_mushroom.png"},
};

static const VillageGroupDef* find_village_group(const std::string& key) {
    for (auto& g : VILLAGE_GROUPS) if (g.key == key) return &g;
    return nullptr;
}

static std::vector<VillageSpirit> build_village_spirits(const VillageGroupDef& gd) {
    std::vector<VillageSpirit> out;
    for (auto& sd : gd.spirit_types)
        for (int i = 0; i < sd.count; i++)
            out.push_back({sd.name, sd.hp, sd.hp, sd.atk, sd.def});
    return out;
}

// ─── Village group selection message ─────────────────────────────────────────

static dpp::message make_village_select_msg(dpp::snowflake uid,
                                             const std::string& display_name,
                                             const std::string& avatar_url) {
    std::string uid_s = std::to_string((uint64_t)uid);
    std::string content = "## 🏘️ 選擇目標村落\n選擇要挑戰的怪物村落：\n\n";
    for (auto& g : VILLAGE_GROUPS)
        content += "**" + g.name + "**\n" + g.description + "\n\n";
    content += "-# 👤 " + display_name + "　|　消耗 1 張狩獵卷";

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x34, 0x98, 0xDB));
    container.add_component_v2(v2_section(content, avatar_url));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    for (auto& grp : VILLAGE_GROUPS) {
        row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label(grp.name)
            .set_id("village_start_" + uid_s + "_" + grp.key)
            .set_style(dpp::cos_primary));
    }
    msg.add_component_v2(row);

    dpp::component row2; row2.set_type(dpp::cot_action_row);
    row2.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回").set_id("hunt_main_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row2);
    return msg;
}

// ─── Village combat message ───────────────────────────────────────────────────

static dpp::message make_village_combat_msg(const VillageGame& g,
                                             const std::string& display_name,
                                             const std::string& avatar_url) {
    std::string uid_s = std::to_string((uint64_t)g.uid);
    const VillageGroupDef* gd = find_village_group(g.group_key);

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);

    std::string enemy_content = "## 🏘️ " + (gd ? gd->name : "怪物村落") + "　回合 " + std::to_string(g.turn) + "\n";
    enemy_content += "**👹 敵方**\n";
    for (auto& s : g.spirits)
        enemy_content += "• **" + s.name + "**　" + hp_bar(s.hp, s.max_hp, 8) + "\n";
    int total_atk = 0, alive_count = 0;
    for (auto& s : g.spirits) if (s.hp > 0) { total_atk += s.atk; alive_count++; }
    enemy_content += "（存活 " + std::to_string(alive_count) + " 隻，合計攻擊 " + std::to_string(total_atk) + "）\n";

    std::string pet_content = "**🐾 你的寵物**\n";
    pet_content += "❤️ " + hp_bar(g.pet_hp, g.pet_max_hp) + "\n";
    pet_content += "⚔️ 攻擊力 " + std::to_string(g.pet_atk) + "　🛡️ 防禦力 " + std::to_string(g.pet_def) + "\n";
    if (g.orb_key == "EQ_K_VIKING") {
        double r = (g.pet_max_hp > 0) ? (double)g.pet_hp / g.pet_max_hp : 1.0;
        if (r < 0.25)      pet_content += "🔥 **狂暴爆發！** 傷害 ×1.7（HP≤25%）\n";
        else if (r < 0.50) pet_content += "⚡ **憤怒之力！** 傷害 ×1.4（HP≤50%）\n";
    } else if (g.orb_key == "EQ_K_VIKING_TRUE") {
        double r = (g.pet_max_hp > 0) ? (double)g.pet_hp / g.pet_max_hp : 1.0;
        if (r < 0.25)      pet_content += "🔥 **狂暴爆發！** 傷害 ×2.0（HP≤25%）\n";
        else if (r < 0.50) pet_content += "⚡ **憤怒之力！** 傷害 ×1.6（HP≤50%）\n";
    }
    if (!g.log_line.empty()) pet_content += "\n📋 " + g.log_line;
    pet_content += "\n\n-# 👤 " + display_name + "　|　限時 10 分鐘";

    std::string group_thumb = (gd ? attach_local_image(msg, gd->image_url) : "");

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0x1A, 0xBC, 0x9C));
    container.add_component_v2(v2_section(enemy_content, group_thumb));
    container.add_component_v2(v2_section(pet_content, avatar_url));

    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    for (int i = 0; i < (int)g.spirits.size(); i++) {
        auto& s = g.spirits[i];
        bool is_selected = (i == g.selected_target);
        row.add_component(dpp::component().set_type(dpp::cot_button)
             .set_label(s.hp <= 0 ? "💀 " + s.name : (is_selected ? "🎯 " : "") + s.name)
             .set_id("village_atk_" + uid_s + "_" + std::to_string(i))
             .set_style(s.hp <= 0 ? dpp::cos_secondary : is_selected ? dpp::cos_success : dpp::cos_danger)
             .set_disabled(s.hp <= 0));
    }
    msg.add_component_v2(row);

    if (g.selected_target >= 0 && g.selected_target < (int)g.spirits.size() && g.spirits[g.selected_target].hp > 0) {
        dpp::component exec_row; exec_row.set_type(dpp::cot_action_row);
        exec_row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("⚔️ 一般攻擊").set_id("village_exec_" + uid_s + "_n").set_style(dpp::cos_primary));
        exec_row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🎲 氣力攻擊（×0.1~2.0）").set_id("village_exec_" + uid_s + "_p").set_style(dpp::cos_danger));
        exec_row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("↩ 返回").set_id("village_back_" + uid_s).set_style(dpp::cos_secondary));
        msg.add_component_v2(exec_row);
    }

    if (g.orb_key == "EQ_K_BEAR" || g.orb_key == "EQ_K_BEAR_TRUE") {
        dpp::component bear_row; bear_row.set_type(dpp::cot_action_row);
        bear_row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("🛡️ 防禦").set_id("village_block_" + uid_s).set_style(dpp::cos_secondary));
        msg.add_component_v2(bear_row);
    }
    if (g.orb_key == "EQ_K_LIFEGODDESS" || g.orb_key == "EQ_K_LIFEGODDESS_TRUE") {
        int max_uses = (g.orb_key == "EQ_K_LIFEGODDESS_TRUE") ? 4 : 3;
        dpp::component heal_row; heal_row.set_type(dpp::cot_action_row);
        heal_row.add_component(dpp::component().set_type(dpp::cot_button)
            .set_label("💗 生命女神 (" + std::to_string(max_uses - g.lifegoddess_uses) + ")")
            .set_id("village_heal_" + uid_s).set_style(dpp::cos_secondary)
            .set_disabled(g.lifegoddess_uses >= max_uses));
        msg.add_component_v2(heal_row);
    }
    dpp::component ref_row; ref_row.set_type(dpp::cot_action_row);
    ref_row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("🔄 刷新").set_id("village_refresh_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(ref_row);
    return msg;
}

// ─── Village process one attack ───────────────────────────────────────────────

// attack_type: 0=一般攻擊, 1=氣力攻擊（×0.1~2.0隨機）; is_block=true 時跳過攻擊、啟動熊寶珠防禦
static bool process_village_combat(VillageGame& g, int target_idx, int attack_type,
                                    bool& win_out, int64_t& reward_out,
                                    int& spirits_killed_out,
                                    HuntDropList& drops_out,
                                    bool is_block = false,
                                    bool is_heal = false) {
    static const std::vector<std::string> SHARD_TYPES = {
        "orb_shard_speed","orb_shard_athena","orb_shard_bear","orb_shard_viking","orb_shard_wargod"
    };
    auto randint = [&](int a, int b) {
        return std::uniform_int_distribution<int>(a, b)(hunt_rng());
    };
    std::string log;

    // Player attacks chosen spirit (skipped when blocking)
    if (is_block) {
        g.bear_block_turns = 2;
        g.bear_block_pct = (g.orb_key == "EQ_K_BEAR_TRUE") ? 75 : 60;
        log += "🛡️ **防禦！** 怪物下兩次攻擊降低 **" + std::to_string(g.bear_block_pct) + "%**！";
    }
    if (is_heal) {
        g.lifegoddess_uses++;
        double heal_pct = (g.orb_key == "EQ_K_LIFEGODDESS_TRUE") ? 0.25 : 0.2;
        int heal = std::min((int)std::ceil(g.pet_max_hp * heal_pct), g.pet_max_hp - g.pet_hp);
        if (heal > 0) {
            g.pet_hp += heal;
            log += "💗 **生命女神的祝福！** 回復 **" + std::to_string(heal) + "** HP！";
        } else {
            log += "💗 **生命女神的祝福！** HP已滿，未回復。";
        }
    }
    if (!is_block && !is_heal) {
    auto& tgt = g.spirits[target_idx];
    int dmg = 0;
    // BB博物館限定：觀觀遺失的胖次 — 本場戰鬥第一次攻擊 +5 攻擊力
    int effective_pet_atk = g.pet_atk;
    if (!g.underwear_first_atk_used) {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto wi = inventory_data.find(g.uid);
        if (wi != inventory_data.end() && wi->second.count("col_bb_lost_underwear") && wi->second.at("col_bb_lost_underwear") > 0) {
            effective_pet_atk += 5;
            log += "🩲 **胖次加持**！首次攻擊 +5 攻擊力 ";
        }
        g.underwear_first_atk_used = true;
    }
    // 維京寶珠：狂暴被動 — HP 越低傷害越高（加算）；真名維京王拉格納：+60%/+100%
    double ring_bonus = 0.0;
    if (g.orb_key == "EQ_K_VIKING" && g.pet_max_hp > 0) {
        double hp_r = (double)g.pet_hp / g.pet_max_hp;
        if (hp_r < 0.25)      { ring_bonus += 0.7; log += "🔥 **狂暴爆發**！+70% "; }
        else if (hp_r < 0.50) { ring_bonus += 0.4; log += "⚡ **憤怒之力**！+40% "; }
    } else if (g.orb_key == "EQ_K_VIKING_TRUE" && g.pet_max_hp > 0) {
        double hp_r = (double)g.pet_hp / g.pet_max_hp;
        if (hp_r < 0.25)      { ring_bonus += 1.0; log += "🔥 **狂暴爆發**！+100% "; }
        else if (hp_r < 0.50) { ring_bonus += 0.6; log += "⚡ **憤怒之力**！+60% "; }
    }
    // 龍血戒：一進入戰鬥即持續狂暴（無HP門檻），攻擊力+100%（加算），代價是受到傷害+50%（在受擊處理）
    if (g.ring_key == "EQ_R_DRAGONBLOOD") {
        ring_bonus += 1.0;
        log += "🩸 **龍血戒狂暴**！+100% ";
    }
    // 赫耳墨斯套裝＋江湖套裝：raw_base（尚未套用爆擊/赫耳墨斯）拆成1或2下獨立結算
    auto resolve_hits = [&](int raw_base) -> std::vector<std::pair<int,bool>> {
        int hits = 1;
        if (g.pet_hermes_double_pct > 0 && randint(1, 100) <= g.pet_hermes_double_pct) hits = 2;
        std::vector<std::pair<int,bool>> results;
        for (int i = 0; i < hits; i++) {
            int raw = raw_base;
            if (g.pet_hermes_atk_pct != 100) raw = raw * g.pet_hermes_atk_pct / 100;
            bool crit_i = g.pet_crit > 0 && randint(1, 100) <= g.pet_crit;
            if (crit_i) raw = raw * (200 + g.pet_hermes_crit_dmg_pct) / 100;
            results.push_back({std::max(0, raw - tgt.def), crit_i});
        }
        return results;
    };
    std::vector<std::pair<int,bool>> hit_results;
    if (attack_type == 1) {
        // 氣力攻擊：隨機 0.1~2.0× 有效傷害
        double mult = 0.1 + randint(0, 190) / 100.0;
        int raw_base = (int)(effective_pet_atk * (mult + ring_bonus));
        hit_results = resolve_hits(raw_base);
        char buf[8]; snprintf(buf, sizeof(buf), "%.1f", mult);
        log += "🎲 氣力攻擊（×" + std::string(buf) + "）";
    } else {
        int raw_base = (int)(effective_pet_atk * (1.0 + ring_bonus));
        hit_results = resolve_hits(raw_base);
    }
    dmg = 0;
    for (size_t i = 0; i < hit_results.size(); i++) {
        int d = hit_results[i].first; dmg += d;
        if (!log.empty()) log += "\n";
        std::string tag = hit_results.size() == 2 ? (i == 0 ? "第一擊 " : "第二擊 ") : "";
        log += "⚔️ " + tag + "造成 **" + std::to_string(d) + "** 傷害" + (hit_results[i].second ? "　🗡️**爆擊！**" : "");
    }
    if (hit_results.size() == 2) log += "\n⚡**赫耳墨斯雙擊！**";
    tgt.hp = std::max(0, tgt.hp - dmg);
    // 暗黑龍王寶珠：攻擊後回復傷害的 1/10（最多 10 HP）
    if (g.orb_key == "EQ_K_DARKDRAGON" && dmg > 0) {
        int heal = std::min(dmg / 10, 10);
        if (heal > 0) {
            g.pet_hp = std::min(g.pet_hp + heal, g.pet_max_hp);
            log += " 🌑（+" + std::to_string(heal) + " HP）";
        }
    }
    // 綠水靈洞窟限定：李秀的金箍棒 — 1% 機率攻擊時額外多打一下
    {
        bool has_staff = false;
        { std::lock_guard<std::mutex> lk(data_mutex);
          auto wi = inventory_data.find(g.uid);
          has_staff = wi != inventory_data.end() && wi->second.count("col_golden_staff") && wi->second.at("col_golden_staff") > 0;
        }
        if (has_staff && tgt.hp > 0 && randint(1, 100) <= 1) {
            int extra_dmg = std::max(0, effective_pet_atk - tgt.def);
            tgt.hp = std::max(0, tgt.hp - extra_dmg);
            log += " 🥢（金箍棒：追加" + std::to_string(extra_dmg) + "傷害）";
        }
    }
    if (!log.empty()) log += " ";
    if (tgt.hp == 0) {
        log += "💥 **" + tgt.name + "** 被擊倒！（" + std::to_string(dmg) + " 傷害）";
        spirits_killed_out++;
    } else {
        log += "⚔️ 攻擊 **" + tgt.name + "**（" + std::to_string(dmg) + " 傷害，剩 " + std::to_string(tgt.hp) + "/" + std::to_string(tgt.max_hp) + " HP）";
    }

    // Check win
    bool all_dead = true;
    for (auto& s : g.spirits) if (s.hp > 0) { all_dead = false; break; }
    if (all_dead) {
        win_out = true;
        const VillageGroupDef* gd = find_village_group(g.group_key);
        if (gd) reward_out = randint((int)gd->daily_min, (int)gd->daily_max);
        // BB自然博物館中級套組：狩獵／王團獎勵籌碼 +3%
        { std::lock_guard<std::mutex> lk(data_mutex);
          if (col_set_bb_mid(g.uid)) reward_out = (int64_t)std::ceil(reward_out * 1.03); }
        // 各掉落獨立判定
        size_t drop_begin = drops_out.size();
        // 成長道具 / 回復道具共用機率，各半機率
        if (gd && randint(1, 100) <= gd->drop_chance) {
            static const std::vector<std::string> ALL_HUNT_DROPS = {
                "grow_1","grow_2","grow_3","grow_4","grow_5","grow_6",
                "recover_depress","recover_injury","recover_muscle","recover_fatigue"
            };
            drops_out.push_back({ALL_HUNT_DROPS[randint(0,(int)ALL_HUNT_DROPS.size()-1)], 1});
        }
        if (randint(1, 100) <= 20)
            drops_out.push_back({SHARD_TYPES[randint(0,(int)SHARD_TYPES.size()-1)], randint(1, 2)});
        if (randint(1, 100) <= 5)
            drops_out.push_back({"star_unknown", 1});
        g.inari_note = inari_apply_hunt_perks(g.uid, drops_out, drop_begin, gd ? (int)gd->drop_chance : 0, 20, 1, 2, 5);
        g.log_line = log + "\n🎉 **所有敵人被消滅！勝利！**";
        return true;
    }
    } // end if (!is_block && !is_heal)

    // All alive spirits counter-attack
    int total_atk = 0;
    for (auto& s : g.spirits) if (s.hp > 0) total_atk += s.atk;
    bool block_active = g.bear_block_turns > 0;
    int effective_atk = block_active ? (int)(total_atk * (100 - g.bear_block_pct) / 100.0) : total_atk;
    if (block_active) g.bear_block_turns--;
    // BB博物館限定：Sian的隱形斗篷 — 1% 機率完全閃避怪物攻擊
    bool dodged = false;
    {
        std::lock_guard<std::mutex> lk(data_mutex);
        auto wi = inventory_data.find(g.uid);
        if (wi != inventory_data.end() && wi->second.count("col_bb_sian_cloak") && wi->second.at("col_bb_sian_cloak") > 0)
            dodged = (randint(1, 100) <= 1);
    }
    int mon_dmg = dodged ? 0 : std::max(0, effective_atk - g.pet_def);
    bool dragonblood_berserk = (!dodged && g.ring_key == "EQ_R_DRAGONBLOOD");
    if (dragonblood_berserk) mon_dmg = (int)(mon_dmg * 1.5);
    g.pet_hp = std::max(0, g.pet_hp - mon_dmg);
    if (dodged) {
        log += "　💨 **全體攻擊被完全閃避了！**（隱形斗篷）";
    } else {
        log += "　👹 全體反擊 **" + std::to_string(mon_dmg) + "** 傷害（合計 " + std::to_string(total_atk) + "-防 " + std::to_string(g.pet_def) + "）";
        if (block_active) log += "（削弱-" + std::to_string(g.bear_block_pct) + "%）";
        if (dragonblood_berserk) log += "（龍血戒狂暴：受到傷害+50%）";
        // 綠水靈洞窟限定：貓哥的眼淚 — 受到傷害時 5% 機率恢復 5 點血量
        if (g.pet_hp > 0) {
            bool has_tears = false;
            { std::lock_guard<std::mutex> lk(data_mutex);
              auto wi = inventory_data.find(g.uid);
              has_tears = wi != inventory_data.end() && wi->second.count("col_cat_tears") && wi->second.at("col_cat_tears") > 0;
            }
            if (has_tears && randint(1, 100) <= 5) {
                int heal = std::min(5, g.pet_max_hp - g.pet_hp);
                if (heal > 0) { g.pet_hp += heal; log += " 💧（貓哥的眼淚：恢復" + std::to_string(heal) + "HP）"; }
            }
        }
    }

    // 拉圖斯寶珠：HP≤20% 回復至 50%（每場一次）
    if (g.pet_hp > 0 && g.orb_key == "EQ_K_LATUS" && !g.latus_orb_triggered && g.pet_hp <= g.pet_max_hp / 5) {
        g.latus_orb_triggered = true;
        g.pet_hp = g.pet_max_hp / 2;
        log += " 🔶（拉圖斯！）";
    }

    if (g.pet_hp <= 0) {
        win_out = false;
        g.log_line = log + "\n💀 **寵物倒下了！失敗！**";
        return true;
    }
    g.log_line = log;
    g.turn++;
    return false;
}

// ─── Village end message ──────────────────────────────────────────────────────

static dpp::message make_village_end_msg(bool win, const VillageGame& g,
                                          int64_t reward, bool first_clear,
                                          const HuntDropList& drops,
                                          const std::string& display_name,
                                          const std::string& avatar_url,
                                          int spirits_killed) {
    std::string uid_s = std::to_string((uint64_t)g.uid);
    const VillageGroupDef* gd = find_village_group(g.group_key);
    uint32_t accent = win ? dpp::utility::rgb(0x2E, 0xCC, 0x71) : dpp::utility::rgb(0xE7, 0x4C, 0x3C);
    std::string content;
    if (win) {
        content = "## 🎉 全部消滅！\n全數擊敗 **" + (gd ? gd->name : "怪物") + "**！\n";
        if (first_clear) content += "⭐ **首次通關！額外獎勵 3000 碼！**\n";
        content += "💰 獲得 **" + std::to_string(reward) + "** 碼！";
        for (auto& [key, cnt] : drops) {
            std::string nm = key;
            for (auto& vi : VIRTUAL_ITEMS) if (vi.key == key) { nm = vi.name; break; }
            std::string icon = key.find("shard") != std::string::npos ? "💎"
                             : key == "star_unknown" ? "⭐" : "🎁";
            content += "\n" + icon + " 掉落：**" + nm + "** ×" + std::to_string(cnt) + "！";
        }
        if (!g.inari_note.empty()) content += "\n" + g.inari_note;
    } else {
        int total_spirits = gd ? (int)([&]{ int n=0; for(auto& sd:gd->spirit_types) n+=sd.count; return n; }()) : (int)g.spirits.size();
        content = "## 💀 挑戰失敗\n消滅了 **" + std::to_string(spirits_killed) + "/" + std::to_string(total_spirits) + "** 隻" + (gd ? gd->name : "怪物") + "。\n"
                  "💔 寵物獲得了「**受傷**」狀態，需要高級傷藥才能再次狩獵。";
    }
    content += "\n\n-# 👤 " + display_name;

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(accent);
    container.add_component_v2(v2_section(content, avatar_url));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回狩獵頁面").set_id("hunt_main_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// ─── Village timeout ──────────────────────────────────────────────────────────

static dpp::message make_village_timeout_msg(const VillageGame& g,
                                              const std::string& display_name,
                                              const std::string& avatar_url) {
    std::string uid_s = std::to_string((uint64_t)g.uid);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(v2_section("## ⏰ 時間到！\n10 分鐘限時到了！戰鬥自動判定失敗。\n💔 寵物獲得了「**受傷**」狀態。\n\n-# 👤 " + display_name, avatar_url));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button)
        .set_label("↩ 返回狩獵頁面").set_id("hunt_main_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}

// ─── Timeout combat end ───────────────────────────────────────────────────────

static dpp::message make_combat_timeout_msg(const MonsterHuntGame& g,
                                            const std::string& display_name,
                                            const std::string& avatar_url) {
    std::string uid_s = std::to_string((uint64_t)g.uid);

    dpp::component container;
    container.set_type(dpp::cot_container).set_accent(dpp::utility::rgb(0xE7, 0x4C, 0x3C));
    container.add_component_v2(v2_section("## ⏰ 時間到！\n10 分鐘限時到了！戰鬥自動判定失敗。\n"
                     "💔 寵物獲得了「**受傷**」狀態。\n\n-# 👤 " + display_name, avatar_url));

    dpp::message msg;
    msg.set_flags(dpp::m_using_components_v2);
    msg.add_component_v2(container);

    dpp::component row; row.set_type(dpp::cot_action_row);
    row.add_component(dpp::component().set_type(dpp::cot_button).set_label("↩ 返回狩獵頁面")
        .set_id("hunt_main_" + uid_s).set_style(dpp::cos_secondary));
    msg.add_component_v2(row);
    return msg;
}
